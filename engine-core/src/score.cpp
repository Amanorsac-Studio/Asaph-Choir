#include "score.h"

#include <algorithm>
#include <cmath>
#include "g2p.h"

namespace asaph {
using nlohmann::json;
namespace {

[[noreturn]] void bad(const std::string& what) { throw std::invalid_argument(what); }

double num(const json& o, const char* key, double fallback, double lo, double hi) {
    const auto it = o.find(key);
    if (it == o.end() || it->is_null()) return fallback;
    if (!it->is_number()) bad(std::string(key) + " must be a number");
    const double v = it->get<double>();
    if (!std::isfinite(v)) bad(std::string(key) + " must be finite");
    return std::clamp(v, lo, hi);
}
std::string str(const json& o, const char* key, const std::string& fallback, size_t maxLen) {
    const auto it = o.find(key);
    if (it == o.end() || it->is_null()) return fallback;
    if (!it->is_string()) bad(std::string(key) + " must be text");
    auto s = it->get<std::string>();
    if (s.size() > maxLen) bad(std::string(key) + " is too long");
    return s;
}
bool flag(const json& o, const char* key) {
    const auto it = o.find(key);
    return it != o.end() && it->is_boolean() && it->get<bool>();
}

Part partFromJson(const json& j, const std::string& name) {
    if (!j.is_object()) bad("part " + name + " must be an object");
    Part p;
    p.lyric = str(j, "lyric_line", "", 40000);
    p.sectionSize = static_cast<int>(num(j, "section_size", 4, 1, 16));
    p.breathiness = num(j, "breathiness", 0.3, 0, 1);
    p.vibrato = num(j, "vibrato", 0.5, 0, 1);
    p.brightness = num(j, "brightness", 0.5, 0, 1);
    p.spread = num(j, "spread", 0.7, 0, 1);
    const auto notes = j.find("notes");
    if (notes == j.end()) return p;
    if (!notes->is_array() || notes->size() > 5000) bad("part " + name + ": bad note list");
    for (const auto& n : *notes) {
        if (!n.is_object() || !n.contains("start") || !n.contains("duration") || !n.contains("pitch"))
            bad("part " + name + ": a note needs start, duration and pitch");
        Note note;
        note.id = str(n, "id", "", 64);
        note.start = num(n, "start", 0, 0, 4096);
        note.duration = num(n, "duration", 1, 0, 256);
        if (note.duration <= 0) bad("part " + name + ": note length must be above zero");
        note.pitch = static_cast<int>(num(n, "pitch", 60, 24, 96));
        note.velocity = num(n, "velocity", 0.8, 0.05, 1);
        note.melisma = flag(n, "melisma");
        note.breath = flag(n, "breath");
        if (const auto ph = n.find("phonemes"); ph != n.end() && ph->is_array()) {
            if (ph->size() > 24) bad("too many phonemes on one note");
            for (const auto& x : *ph) {
                if (!x.is_string() || !isPhoneme(x.get<std::string>())) bad("unknown phoneme");
                note.phonemes.push_back(x.get<std::string>());
            }
        }
        p.notes.push_back(std::move(note));
    }
    std::stable_sort(p.notes.begin(), p.notes.end(),
                     [](const Note& a, const Note& b) { return a.start < b.start; });
    for (size_t i = 1; i < p.notes.size(); ++i)
        if (p.notes[i].start < p.notes[i - 1].start + p.notes[i - 1].duration - 1e-6)
            bad("part " + name + ": notes overlap");
    return p;
}

} // namespace

std::vector<TempoPoint> temposFromJson(const json& j, size_t maxPoints, double lo, double hi) {
    if (!j.is_array() || j.size() > maxPoints) bad("bad tempo list");
    std::vector<TempoPoint> out;
    for (const auto& x : j) {
        if (!x.is_object() || !x.contains("start") || !x.contains("bpm")) bad("a tempo change needs start and bpm");
        out.push_back({num(x, "start", 0, 0, 1e6), num(x, "bpm", 72, lo, hi), flag(x, "glide")});
    }
    return out;
}

json temposToJson(const std::vector<TempoPoint>& points) {
    json out = json::array();
    for (const auto& p : points) {
        out.push_back({{"start", p.beat}, {"bpm", p.bpm}});
        if (p.glide) out.back()["glide"] = true;
    }
    return out;
}

TempoMap tempoMap(const Score& s) {
    std::vector<TempoPoint> p{{0, s.tempo}};
    p.insert(p.end(), s.tempoChanges.begin(), s.tempoChanges.end());
    return TempoMap(std::move(p));
}

json parseJson(const std::string& text) {
    if (text.size() > kMaxJsonBytes) bad("project is too large");
    // Reject deep nesting: a project is at most a handful of levels.
    bool tooDeep = false;
    auto j = json::parse(text, [&](int depth, json::parse_event_t, json&) {
        if (depth > 12) tooDeep = true;
        return !tooDeep;
    }, false);
    if (tooDeep || j.is_discarded()) bad("not a valid project file");
    return j;
}

Score scoreFromJson(const json& j) {
    if (!j.is_object()) bad("not a project");
    if (const auto v = j.find("version"); v == j.end() || !v->is_number() || *v != 1)
        bad("unsupported project version");
    Score s;
    s.title = str(j, "title", "", 200);
    s.tempo = num(j, "tempo_bpm", 72, 30, 240);
    if (const auto t = j.find("tempo_changes"); t != j.end() && !t->is_null()) s.tempoChanges = temposFromJson(*t, 500, 30, 240);
    s.language = str(j, "language", "en", 8);
    if (s.language != "en" && s.language != "twi") bad("unsupported language");
    if (const auto k = j.find("key"); k != j.end() && k->is_object()) {
        s.tonic = str(*k, "tonic", "C", 3);
        s.mode = str(*k, "mode", "major", 16);
        theory::Key check(s.tonic, theory::parseMode(s.mode));
    }
    if (const auto c = j.find("chords"); c != j.end()) {
        if (!c->is_array() || c->size() > 2000) bad("bad chord list");
        for (const auto& x : *c) {
            if (!x.is_object()) bad("bad chord");
            const auto sym = str(x, "symbol", "", 16);
            theory::parseChord(sym);
            s.chords.emplace_back(num(x, "start", 0, 0, 4096), sym);
        }
    }
    if (const auto parts = j.find("parts"); parts != j.end()) {
        if (!parts->is_object()) bad("bad parts");
        for (const char* name : kPartNames)
            if (const auto p = parts->find(name); p != parts->end())
                s.parts[name] = partFromJson(*p, name);
    }
    if (const auto c = j.find("crowd"); c != j.end() && c->is_object()) {
        s.crowd.on = flag(*c, "on");
        s.crowd.size = static_cast<int>(num(*c, "size", 200, 50, 1000));
        s.crowd.distance = num(*c, "distance", 0.4, 0, 1);
        s.crowd.room = num(*c, "room", 0.6, 0, 1);
        s.crowd.sloppiness = num(*c, "sloppiness", 0.5, 0, 1);
        s.crowd.octaveMix = num(*c, "octave_mix", 0.4, 0, 1);
        s.crowd.swell = num(*c, "swell", 0.5, 0, 1);
        s.crowd.blend = num(*c, "blend", 0.4, 0, 1);
    }
    if (const auto m = j.find("mixer"); m != j.end() && m->is_object())
        for (const char* name : {"S", "A", "T", "B", "C", "M"})
            if (const auto c = m->find(name); c != m->end() && c->is_object())
                s.mixer[name] = {num(*c, "level", 0.8, 0, 1.25), flag(*c, "mute"), flag(*c, "solo")};
    return s;
}

} // namespace asaph
