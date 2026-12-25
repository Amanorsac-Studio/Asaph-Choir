#include "commands.h"

namespace asaph {
using nlohmann::json;

static json autovoice(const json& req) {
    const Score s = scoreFromJson(req.at("score"));
    if (s.chords.empty()) throw std::invalid_argument("Add at least one chord first, so Auto-Voice knows the harmony.");
    const double from = req.value("from", 0.0), to = req.value("to", 1e9);
    std::vector<theory::NoteEvent> melody;
    std::vector<const Note*> source;
    if (const auto it = s.parts.find("S"); it != s.parts.end())
        for (const auto& n : it->second.notes)
            if (n.start >= from - 1e-6 && n.start < to - 1e-6) {
                melody.push_back({n.start, n.duration, n.pitch});
                source.push_back(&n);
            }
    if (melody.empty()) throw std::invalid_argument("Draw or select some soprano notes first.");
    const auto mode = req.value("mode", "gospel") == "smooth" ? theory::VoicingMode::Smooth : theory::VoicingMode::Gospel;
    const auto r = theory::autoVoice(melody, s.chords, mode);
    const auto notes = [&](const std::vector<theory::VoicedNote>& v) {
        json out = json::array();
        for (size_t i = 0; i < v.size(); ++i)
            out.push_back({{"start", v[i].start}, {"duration", v[i].duration}, {"pitch", v[i].pitch},
                           {"velocity", source[i]->velocity}, {"melisma", source[i]->melisma},
                           {"breath", source[i]->breath}});
        return out;
    };
    return {{"A", notes(r.alto)}, {"T", notes(r.tenor)}};
}

static json syllables(const json& req, const Lexicon& lex) {
    const Score s = scoreFromJson(req.at("score"));
    json out{{"parts", json::object()}, {"extra", json::object()}};
    for (const auto& [name, part] : s.parts) {
        std::vector<bool> held;
        for (const auto& n : part.notes) held.push_back(n.melisma);
        const auto d = distribute(lex, part.lyric, held, s.language);
        json list = json::array();
        for (const auto& n : d.notes)
            list.push_back({{"word", n.word}, {"index", n.index}, {"count", n.count},
                            {"phonemes", n.phonemes}, {"melisma", n.melisma}});
        out["parts"][name] = std::move(list);
        if (d.extraSyllables) out["extra"][name] = d.extraSyllables;
    }
    return out;
}

json runCommand(const json& req, const Lexicon& lex) {
    try {
        const std::string cmd = req.value("cmd", "");
        if (cmd == "autovoice") return autovoice(req);
        if (cmd == "syllables") return syllables(req, lex);
        if (cmd == "chord") {
            const auto sym = req.value("symbol", "");
            if (sym.size() > 16) throw std::invalid_argument("That chord name is too long.");
            theory::parseChord(sym);
            return {{"ok", true}};
        }
        return {{"error", "unknown request"}};
    } catch (const std::exception& e) {
        return {{"error", e.what()}};
    }
}

} // namespace asaph
