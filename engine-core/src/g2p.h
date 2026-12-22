// Lyrics -> phonemes -> notes. C++ port of voicelab/asaphlab/g2p, checked
// against fixtures generated from it.
#pragma once
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace asaph {

using Syllable = std::vector<std::string>;

bool isVowel(std::string_view phoneme);
bool isPhoneme(std::string_view phoneme);

class Lexicon {
public:
    // `data` is data/lexicon/en_lexicon.txt; it must outlive the Lexicon.
    void load(std::string_view data);
    std::vector<Syllable> english(const std::string& word) const;
    static std::vector<Syllable> twi(const std::string& word);
    std::vector<Syllable> word(const std::string& w, const std::string& language) const;
    size_t size() const { return words_.size(); }
private:
    std::unordered_map<std::string_view, std::string_view> words_;
};

struct NoteSyllable {
    std::string word;          // the typed word ("-" when held)
    int index = 0, count = 1;  // syllable index within the word
    Syllable phonemes;
    bool melisma = false;
};

struct Distribution {
    std::vector<NoteSyllable> notes;
    int extraSyllables = 0;    // syllables that had no note left
};

Distribution distribute(const Lexicon&, const std::string& lyric,
                        const std::vector<bool>& held, const std::string& language);

} // namespace asaph
