#include "g2p.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <sstream>

namespace asaph {
namespace {

constexpr std::array kVowels{"AA", "AE", "AH", "AO", "AW", "AY", "EH", "ER", "EY", "IH",
                             "IY", "OW", "OY", "UH", "UW", "IX", "UX", "EE", "OO"};
constexpr std::array kConsonants{"B", "CH", "D", "DH", "F", "G", "HH", "JH", "K", "L", "M",
                                 "N", "NG", "P", "R", "S", "SH", "T", "TH", "V", "W", "Y",
                                 "Z", "ZH", "KY", "GY", "HY", "NY", "TW", "DW", "KW", "HW",
                                 "NW"};

struct Rule { const char* text; const char* phones; };

constexpr Rule kEnglishPairs[] = {
    {"ch", "CH"}, {"sh", "SH"}, {"th", "TH"}, {"ph", "F"}, {"wh", "W"}, {"ng", "NG"},
    {"ck", "K"}, {"qu", "K W"}, {"ee", "IY"}, {"oo", "UW"}, {"ea", "IY"}, {"ou", "AW"},
    {"ai", "EY"}, {"ay", "EY"}, {"oa", "OW"}, {"ow", "OW"}, {"oy", "OY"}, {"oi", "OY"},
    {"au", "AO"}, {"aw", "AO"}};
constexpr Rule kEnglishSingles[] = {
    {"a", "AE"}, {"b", "B"}, {"c", "K"}, {"d", "D"}, {"e", "EH"}, {"f", "F"}, {"g", "G"},
    {"h", "HH"}, {"i", "IH"}, {"j", "JH"}, {"k", "K"}, {"l", "L"}, {"m", "M"}, {"n", "N"},
    {"o", "AA"}, {"p", "P"}, {"r", "R"}, {"s", "S"}, {"t", "T"}, {"u", "AH"}, {"v", "V"},
    {"w", "W"}, {"x", "K S"}, {"y", "Y"}, {"z", "Z"}};
// Order matters: longest spelling first.
constexpr Rule kTwi[] = {
    {"kyer", "KY EH R"}, {"tw", "TW"}, {"dw", "DW"}, {"ky", "KY"}, {"gy", "GY"},
    {"hy", "HY"}, {"ny", "NY"}, {"kw", "KW"}, {"hw", "HW"}, {"nw", "NW"}, {"ng", "NG"},
    {"aa", "AA"}, {"ee", "EE"}, {"oo", "OO"}, {"\xC9\x9B", "EH"}, {"\xC9\x94", "AO"},
    {"a", "AA"}, {"e", "EE"}, {"i", "IX"}, {"o", "OO"}, {"u", "UX"}, {"b", "B"},
    {"d", "D"}, {"f", "F"}, {"g", "G"}, {"h", "HH"}, {"k", "K"}, {"l", "L"}, {"m", "M"},
    {"n", "N"}, {"p", "P"}, {"r", "R"}, {"s", "S"}, {"t", "T"}, {"w", "W"}, {"y", "Y"}};
constexpr Rule kTwiWords[] = {{"nyame", "NY AA|M EE"}, {"onyame", "OO|NY AA|M EE"},
                              {"twi", "TW IX"}, {"dwom", "DW OO M"}};

void appendPhones(Syllable& out, std::string_view phones) {
    std::istringstream in{std::string(phones)};
    for (std::string p; in >> p;) out.push_back(p);
}

std::vector<Syllable> parseSyllables(std::string_view text) {
    std::vector<Syllable> out;
    while (true) {
        const auto bar = text.find('|');
        appendPhones(out.emplace_back(), text.substr(0, bar));
        if (bar == std::string_view::npos) return out;
        text.remove_prefix(bar + 1);
    }
}

std::string normalise(std::string w) {
    for (size_t p; (p = w.find("\xE2\x80\x99")) != std::string::npos;) w.replace(p, 3, "'");
    // Twi capitals: open E / open O.
    for (size_t p; (p = w.find("\xC6\x90")) != std::string::npos;) w.replace(p, 2, "\xC9\x9B");
    for (size_t p; (p = w.find("\xC6\x86")) != std::string::npos;) w.replace(p, 2, "\xC9\x94");
    for (char& c : w) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    static const char* strip = ".,;:!?\"'()";
    const auto a = w.find_first_not_of(strip);
    if (a == std::string::npos) return {};
    return w.substr(a, w.find_last_not_of(strip) - a + 1);
}

std::vector<Syllable> syllabify(const Syllable& ph) {
    if (ph.empty()) return {};
    std::vector<size_t> nuclei;
    for (size_t i = 0; i < ph.size(); ++i) if (isVowel(ph[i])) nuclei.push_back(i);
    if (nuclei.empty()) return {ph};
    std::vector<Syllable> out;
    size_t start = 0;
    for (size_t k = 0; k + 1 < nuclei.size(); ++k) {
        const size_t a = nuclei[k], b = nuclei[k + 1];
        const size_t cut = a + 1 + (b - a >= 2 ? b - a - 2 : 0);
        out.emplace_back(ph.begin() + static_cast<long>(start), ph.begin() + static_cast<long>(cut));
        start = cut;
    }
    out.emplace_back(ph.begin() + static_cast<long>(start), ph.end());
    return out;
}

} // namespace

bool isVowel(std::string_view p) { return std::find(kVowels.begin(), kVowels.end(), p) != kVowels.end(); }
bool isPhoneme(std::string_view p) {
    return isVowel(p) || std::find(kConsonants.begin(), kConsonants.end(), p) != kConsonants.end();
}

void Lexicon::load(std::string_view data) {
    words_.clear();
    words_.reserve(130000);
    while (!data.empty()) {
        const auto eol = data.find('\n');
        const auto line = data.substr(0, eol);
        const auto tab = line.find('\t');
        if (tab != std::string_view::npos) words_.emplace(line.substr(0, tab), line.substr(tab + 1));
        if (eol == std::string_view::npos) break;
        data.remove_prefix(eol + 1);
    }
}

std::vector<Syllable> Lexicon::english(const std::string& raw) const {
    const std::string w = normalise(raw);
    if (auto it = words_.find(w); it != words_.end()) return parseSyllables(it->second);
    Syllable out;
    for (size_t i = 0; i < w.size();) {
        const Rule* hit = nullptr;
        for (const auto& r : kEnglishPairs) if (w.compare(i, 2, r.text) == 0) { hit = &r; break; }
        if (hit) { appendPhones(out, hit->phones); i += 2; continue; }
        for (const auto& r : kEnglishSingles) if (w[i] == r.text[0]) { hit = &r; break; }
        const bool silentE = w[i] == 'e' && i + 1 == w.size()
                             && w.find_first_of("aeiouy") < i;
        if (hit && !silentE) appendPhones(out, hit->phones);
        ++i;
    }
    return syllabify(out);
}

std::vector<Syllable> Lexicon::twi(const std::string& raw) {
    const std::string w = normalise(raw);
    for (const auto& r : kTwiWords) if (w == r.text) return parseSyllables(r.phones);
    Syllable out;
    for (size_t i = 0; i < w.size();) {
        size_t step = 1;
        for (const auto& r : kTwi) {
            const size_t n = std::strlen(r.text);
            if (w.compare(i, n, r.text) == 0) { appendPhones(out, r.phones); step = n; break; }
        }
        i += step;
    }
    return syllabify(out);
}

std::vector<Syllable> Lexicon::word(const std::string& w, const std::string& language) const {
    return language == "twi" ? twi(w) : english(w);
}

Distribution distribute(const Lexicon& lex, const std::string& lyric,
                        const std::vector<bool>& held, const std::string& language) {
    std::vector<NoteSyllable> queue;
    std::istringstream in(lyric);
    for (std::string tok; in >> tok;) {
        if (tok == "-") {
            queue.push_back({"-", 0, 1, {}, true});
        } else if (tok.find('+') != std::string::npos) {
            NoteSyllable joined{tok, 0, 1, {}, false};
            std::istringstream words(tok);
            for (std::string w; std::getline(words, w, '+');)
                for (auto& s : lex.word(w, language))
                    joined.phonemes.insert(joined.phonemes.end(), s.begin(), s.end());
            queue.push_back(std::move(joined));
        } else {
            auto sylls = lex.word(tok, language);
            if (sylls.empty()) sylls.emplace_back();
            for (size_t i = 0; i < sylls.size(); ++i)
                queue.push_back({tok, static_cast<int>(i), static_cast<int>(sylls.size()),
                                 std::move(sylls[i]), false});
        }
    }

    Distribution out;
    size_t next = 0;
    const Syllable* last = nullptr;
    out.notes.reserve(held.size());
    for (bool h : held) {
        const bool melisma = h || next >= queue.size() || queue[next].melisma;
        if (!melisma) {
            out.notes.push_back(queue[next]);
            last = &queue[next].phonemes;
        } else {
            NoteSyllable n{"-", 0, 1, {}, true};
            if (last)
                for (auto it = last->rbegin(); it != last->rend(); ++it)
                    if (isVowel(*it)) { n.phonemes = {*it}; break; }
            out.notes.push_back(std::move(n));
        }
        if (!h && next < queue.size()) ++next;
    }
    out.extraSyllables = static_cast<int>(queue.size() - next);
    return out;
}

} // namespace asaph
