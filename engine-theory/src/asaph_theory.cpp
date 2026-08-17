#include "asaph_theory.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace asaph::theory {

// ---- pitch ----------------------------------------------------------------
int parsePitchClass(const std::string& name) {
    static const std::map<char, int> base{{'C', 0}, {'D', 2}, {'E', 4}, {'F', 5},
                                          {'G', 7}, {'A', 9}, {'B', 11}};
    if (name.empty())
        throw std::invalid_argument("empty note name");
    auto it = base.find(static_cast<char>(std::toupper(name[0])));
    if (it == base.end())
        throw std::invalid_argument("bad note name: " + name);
    int pc = it->second;
    for (size_t i = 1; i < name.size(); ++i) {
        if (name[i] == '#') pc += 1;
        else if (name[i] == 'b') pc -= 1;
        else throw std::invalid_argument("bad accidental in: " + name);
    }
    return ((pc % 12) + 12) % 12;
}

// ---- key / scale ----------------------------------------------------------
Mode parseMode(const std::string& name) {
    if (name == "major") return Mode::Major;
    if (name == "minor") return Mode::Minor;
    if (name == "dorian") return Mode::Dorian;
    if (name == "mixolydian") return Mode::Mixolydian;
    throw std::invalid_argument("unsupported mode: " + name);
}

static const std::array<int, 7>& degrees(Mode m) {
    static const std::array<int, 7> major{0, 2, 4, 5, 7, 9, 11};
    static const std::array<int, 7> minor{0, 2, 3, 5, 7, 8, 10};
    static const std::array<int, 7> dorian{0, 2, 3, 5, 7, 9, 10};
    static const std::array<int, 7> mixo{0, 2, 4, 5, 7, 9, 10};
    switch (m) {
        case Mode::Minor: return minor;
        case Mode::Dorian: return dorian;
        case Mode::Mixolydian: return mixo;
        default: return major;
    }
}

Key::Key(const std::string& tonic, Mode mode) : tonicPc_(parsePitchClass(tonic)) {
    for (int d : degrees(mode))
        scalePcs_.insert((tonicPc_ + d) % 12);
}

bool Key::contains(int midi) const {
    return scalePcs_.count(((midi % 12) + 12) % 12) > 0;
}

int Key::snap(int midi) const {
    if (contains(midi)) return midi;
    for (int d = 1; d <= 6; ++d) {
        if (contains(midi - d)) return midi - d;   // ties resolve downward
        if (contains(midi + d)) return midi + d;
    }
    return midi;   // unreachable for real scales
}

// ---- chords ---------------------------------------------------------------
bool Chord::hasTone(int pc) const {
    return std::find(tonePcs.begin(), tonePcs.end(), ((pc % 12) + 12) % 12)
           != tonePcs.end();
}

Chord parseChord(const std::string& symbol) {
    // Quality table mirrors asaphlab/theory/chords.py QUALITIES exactly.
    static const std::vector<std::pair<std::string, std::vector<int>>> qualities{
        {"maj7", {0, 4, 7, 11}}, {"M7", {0, 4, 7, 11}}, {"mmaj7", {0, 3, 7, 11}},
        {"m7b5", {0, 3, 6, 10}}, {"dim7", {0, 3, 6, 9}}, {"dim", {0, 3, 6}},
        {"aug", {0, 4, 8}}, {"7sus4", {0, 5, 7, 10}}, {"sus4", {0, 5, 7}},
        {"sus2", {0, 2, 7}}, {"sus", {0, 5, 7}}, {"add9", {0, 2, 4, 7}},
        {"madd9", {0, 2, 3, 7}}, {"m7", {0, 3, 7, 10}}, {"m6", {0, 3, 7, 9}},
        {"min7", {0, 3, 7, 10}}, {"min", {0, 3, 7}}, {"m", {0, 3, 7}},
        {"-", {0, 3, 7}}, {"6", {0, 4, 7, 9}}, {"7", {0, 4, 7, 10}},
        {"+", {0, 4, 8}}, {"", {0, 4, 7}},
    };

    std::string sym = symbol;
    std::string bass;
    if (auto slash = sym.find('/'); slash != std::string::npos) {
        bass = sym.substr(slash + 1);
        sym = sym.substr(0, slash);
    }
    if (sym.empty())
        throw std::invalid_argument("bad chord symbol: " + symbol);
    size_t rootLen = 1;
    while (rootLen < sym.size() && (sym[rootLen] == '#' || sym[rootLen] == 'b'))
        ++rootLen;
    // A lone 'b' quality would be eaten as a flat — the Python regex behaves the
    // same way, so parity holds.
    const int rootPc = parsePitchClass(sym.substr(0, rootLen));
    const std::string quality = sym.substr(rootLen);

    for (const auto& [suffix, offsets] : qualities) {
        if (quality == suffix) {
            Chord c;
            c.symbol = symbol;
            c.rootPc = rootPc;
            for (int o : offsets)
                c.tonePcs.push_back((rootPc + o) % 12);
            c.bassPc = bass.empty() ? rootPc : parsePitchClass(bass);
            return c;
        }
    }
    throw std::invalid_argument("unknown chord quality '" + quality + "' in " + symbol);
}

// ---- Auto-Voice -----------------------------------------------------------
const RangeMap& defaultRanges() {
    static const RangeMap ranges{
        {"S", {57, 77}}, {"A", {53, 72}}, {"T", {45, 67}}, {"B", {40, 62}}};
    return ranges;
}

namespace {

std::optional<int> chordToneBelow(int pitch, const Chord& chord, int minGap,
                                  const std::vector<int>& avoidPcs) {
    std::optional<int> preferred, fallback;
    for (int p = pitch - minGap; p > pitch - minGap - 12; --p) {
        const int pc = ((p % 12) + 12) % 12;
        if (chord.hasTone(pc)) {
            if (!fallback) fallback = p;
            if (std::find(avoidPcs.begin(), avoidPcs.end(), pc) == avoidPcs.end()) {
                preferred = p;
                break;
            }
        }
    }
    return preferred ? preferred : fallback;
}

std::pair<int, std::vector<std::string>> guardRange(int pitch, int low, int high,
                                                    int ceiling) {
    std::vector<std::string> warnings;
    while (pitch < low && pitch + 12 < ceiling)
        pitch += 12;
    while (pitch > high) {
        pitch -= 12;
        if (pitch < low) break;
    }
    if (pitch < low || pitch > high)
        warnings.emplace_back("out-of-range");
    if (pitch >= ceiling) {
        pitch -= 12;
        warnings.emplace_back("ceiling-clamped");
    }
    return {pitch, warnings};
}

std::optional<int> nearestChordTone(int target, const Chord& chord, int lo, int hi) {
    std::optional<int> best;
    for (int p = lo + 1; p < hi; ++p) {
        if (!chord.hasTone(p)) continue;
        if (!best || std::abs(p - target) < std::abs(*best - target)
            || (std::abs(p - target) == std::abs(*best - target) && p < *best))
            best = p;
    }
    return best;
}

} // namespace

AutoVoiceResult autoVoice(const std::vector<NoteEvent>& melody,
                          const std::vector<std::pair<double, std::string>>& chordSyms,
                          VoicingMode mode, const RangeMap& ranges) {
    if (chordSyms.empty())
        throw std::invalid_argument("autoVoice requires at least one chord");

    std::vector<std::pair<double, Chord>> chords;
    chords.reserve(chordSyms.size());
    for (const auto& [start, sym] : chordSyms)
        chords.emplace_back(start, parseChord(sym));
    std::stable_sort(chords.begin(), chords.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });

    auto chordAt = [&](double t) -> const Chord& {
        const Chord* cur = &chords.front().second;
        for (const auto& [start, ch] : chords) {
            if (start <= t + 1e-9) cur = &ch;
            else break;
        }
        return *cur;
    };

    const PartRange aR = ranges.at("A");
    const PartRange tR = ranges.at("T");
    AutoVoiceResult out;
    std::optional<int> prevAlto, prevTenor;

    for (const auto& n : melody) {
        const int sop = n.pitch;
        const Chord& ch = chordAt(n.start);

        std::optional<int> altoOpt;
        if (mode == VoicingMode::Smooth && prevAlto)
            altoOpt = nearestChordTone(*prevAlto, ch, sop - 13, sop);
        if (!altoOpt)
            altoOpt = chordToneBelow(sop, ch, 3, {});
        auto [alto, altoWarn] = guardRange(*altoOpt, aR.low, aR.high, sop);

        const std::vector<int> avoid{((sop % 12) + 12) % 12, ((alto % 12) + 12) % 12};
        std::optional<int> tenorOpt;
        if (mode == VoicingMode::Smooth && prevTenor)
            tenorOpt = nearestChordTone(*prevTenor, ch, alto - 13, alto);
        if (!tenorOpt)
            tenorOpt = chordToneBelow(alto, ch, 1, avoid);
        auto [tenor, tenorWarn] = guardRange(*tenorOpt, tR.low, tR.high, alto);

        out.alto.push_back({n.start, n.duration, alto, altoWarn});
        out.tenor.push_back({n.start, n.duration, tenor, tenorWarn});
        prevAlto = alto;
        prevTenor = tenor;
    }
    return out;
}

} // namespace asaph::theory
