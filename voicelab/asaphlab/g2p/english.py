"""English G2P: hand-checked worship words, then the full CMUdict lexicon
(data/lexicon/en_lexicon.txt, built by voicelab/export/build_lexicon.py), then a
rule-based letter-to-sound fallback for words in neither.

Output: list of syllables, each a list of inventory phonemes with exactly one
vowel nucleus (melisma spreads the nucleus; consonants bind to note edges).
"""

from functools import lru_cache
from pathlib import Path

LEXICON_FILE = Path(__file__).parents[3] / "data" / "lexicon" / "en_lexicon.txt"


@lru_cache(maxsize=1)
def full_lexicon() -> dict:
    """word -> 'PH PH|PH PH'. Empty when the data file is absent."""
    if not LEXICON_FILE.exists():
        return {}
    with open(LEXICON_FILE, encoding="utf-8") as f:
        return dict(line.rstrip("\n").split("\t") for line in f)


# Syllabified seed lexicon: word -> list of syllables (phoneme lists).
LEXICON = {
    "amazing":    [["AH"], ["M", "EY"], ["Z", "IH", "NG"]],
    "grace":      [["G", "R", "EY", "S"]],
    "how":        [["HH", "AW"]],
    "sweet":      [["S", "W", "IY", "T"]],
    "the":        [["DH", "AH"]],
    "sound":      [["S", "AW", "N", "D"]],
    "that":       [["DH", "AE", "T"]],
    "saved":      [["S", "EY", "V", "D"]],
    "a":          [["AH"]],
    "wretch":     [["R", "EH", "CH"]],
    "like":       [["L", "AY", "K"]],
    "me":         [["M", "IY"]],
    "i":          [["AY"]],
    "once":       [["W", "AH", "N", "S"]],
    "was":        [["W", "AH", "Z"]],
    "lost":       [["L", "AO", "S", "T"]],
    "but":        [["B", "AH", "T"]],
    "now":        [["N", "AW"]],
    "am":         [["AE", "M"]],
    "found":      [["F", "AW", "N", "D"]],
    "blind":      [["B", "L", "AY", "N", "D"]],
    "see":        [["S", "IY"]],
    "holy":       [["HH", "OW"], ["L", "IY"]],
    "lord":       [["L", "AO", "R", "D"]],
    "god":        [["G", "AA", "D"]],
    "almighty":   [["AO", "L"], ["M", "AY"], ["T", "IY"]],
    "hosanna":    [["HH", "OW"], ["Z", "AE"], ["N", "AH"]],
    "hallelujah": [["HH", "AE"], ["L", "EY"], ["L", "UW"], ["Y", "AH"]],
    "yahweh":     [["Y", "AA"], ["W", "EY"]],
    "emmanuel":   [["IH"], ["M", "AE"], ["N", "Y", "UW"], ["EH", "L"]],
    "jesus":      [["JH", "IY"], ["Z", "AH", "S"]],
    "worthy":     [["W", "ER"], ["DH", "IY"]],
    "glory":      [["G", "L", "AO"], ["R", "IY"]],
    "praise":     [["P", "R", "EY", "Z"]],
    "redeemer": [['R', 'IH'], ['D', 'IY'], ['M', 'ER']],
    "saviour": [['S', 'EY'], ['V', 'Y', 'ER']],
    "yeshua": [['Y', 'EH'], ['SH', 'UW'], ['AH']],
    "elohim": [['EH'], ['L', 'OW'], ['HH', 'IY', 'M']],
    "adonai": [['AE'], ['D', 'OW'], ['N', 'AY']],
    "jireh": [['JH', 'AY'], ['R', 'AH']],
    "nissi": [['N', 'IY'], ['S', 'IY']],
    "wineskin":   [['W', 'AY', 'N'], ['S', 'K', 'IH', 'N']],
    "wineskins":  [['W', 'AY', 'N'], ['S', 'K', 'IH', 'N', 'Z']],
    "maranatha": [['M', 'AE'], ['R', 'AH'], ['N', 'AA'], ['TH', 'AH']],
    "halleluia": [['HH', 'AE'], ['L', 'EY'], ['L', 'UW'], ['Y', 'AH']],
    "anointing": [['AH'], ['N', 'OY', 'N'], ['T', 'IH', 'NG']],
    "gethsemane": [['G', 'EH', 'TH'], ['S', 'EH'], ['M', 'AH'], ['N', 'IY']],
    "golgotha": [['G', 'AA', 'L'], ['G', 'AH'], ['TH', 'AH']],
    "selah": [['S', 'EY'], ['L', 'AA']],
    "sanctified": [['S', 'AE', 'NG', 'K'], ['T', 'IH'], ['F', 'AY', 'D']],
    "forevermore": [['F', 'ER'], ['EH'], ['V', 'ER'], ['M', 'AO', 'R']],
    "o'er": [['AO', 'R']],
    "e'er": [['EH', 'R']],
    "ne'er": [['N', 'EH', 'R']],
    "tis": [['T', 'IH', 'Z']],
    "rapha": [['R', 'AA'], ['F', 'AA']],
    "shammah": [['SH', 'AA'], ['M', 'AA']],
    "cherubim": [['CH', 'EH'], ['R', 'AH'], ['B', 'IH', 'M']],
    "lovingkindness": [['L', 'AH'], ['V', 'IH', 'NG'], ['K', 'AY', 'N', 'D'], ['N', 'AH', 'S']],
    "onyame":     [["OO"], ["NY", "AA"], ["M", "EH"]],  # Twi name of God (unified inventory)
}

# Custom-words overlay (shared worship vocabulary file, §5.3) — merged at import.
CUSTOM_WORDS_FILE = "custom_words.tsv"   # word<TAB>syll|syll  phonemes space-separated

_VOWEL_LETTERS = "aeiouy"

_DIGRAPHS = {
    "ch": ["CH"], "sh": ["SH"], "th": ["TH"], "ph": ["F"], "wh": ["W"],
    "ng": ["NG"], "ck": ["K"], "qu": ["K", "W"], "ee": ["IY"], "oo": ["UW"],
    "ea": ["IY"], "ou": ["AW"], "ai": ["EY"], "ay": ["EY"], "oa": ["OW"],
    "ow": ["OW"], "oy": ["OY"], "oi": ["OY"], "au": ["AO"], "aw": ["AO"],
}

_SINGLE = {
    "a": ["AE"], "b": ["B"], "c": ["K"], "d": ["D"], "e": ["EH"], "f": ["F"],
    "g": ["G"], "h": ["HH"], "i": ["IH"], "j": ["JH"], "k": ["K"], "l": ["L"],
    "m": ["M"], "n": ["N"], "o": ["AA"], "p": ["P"], "r": ["R"], "s": ["S"],
    "t": ["T"], "u": ["AH"], "v": ["V"], "w": ["W"], "x": ["K", "S"],
    "y": ["Y"], "z": ["Z"],
}


def _fallback_phonemes(word: str):
    """Naive letter-to-sound. Good enough for QC tooling and coverage scoring;
    per-syllable manual override (§5.3) is the product escape hatch."""
    word = word.lower()
    out, i = [], 0
    while i < len(word):
        pair = word[i:i + 2]
        if pair in _DIGRAPHS:
            out.extend(_DIGRAPHS[pair])
            i += 2
        elif word[i] in _SINGLE:
            # terminal silent 'e'
            if word[i] == "e" and i == len(word) - 1 and any(
                c in _VOWEL_LETTERS for c in word[:i]
            ):
                i += 1
                continue
            out.extend(_SINGLE[word[i]])
            i += 1
        else:
            i += 1
    return out


def _syllabify(phonemes):
    """Split a flat phoneme run into syllables around vowel nuclei
    (onset-maximal: consonants attach to the following vowel)."""
    from .inventory import is_vowel
    if not phonemes:
        return []
    nuclei = [i for i, p in enumerate(phonemes) if is_vowel(p)]
    if not nuclei:
        return [list(phonemes)]
    sylls, start = [], 0
    for a, b in zip(nuclei, nuclei[1:]):
        cut = a + 1 + max(0, (b - a - 1) - 1)   # leave one onset consonant for next
        sylls.append(list(phonemes[start:cut]))
        start = cut
    sylls.append(list(phonemes[start:]))
    return sylls


def g2p_word(word: str, custom: dict | None = None):
    """word -> list of syllables (each a phoneme list)."""
    key = word.lower().replace("\u2019", "'").strip(".,;:!?\"'()")
    if custom and key in custom:
        return [list(s) for s in custom[key]]
    if key in LEXICON:
        return [list(s) for s in LEXICON[key]]
    if key in full_lexicon():
        return [s.split() for s in full_lexicon()[key].split("|")]
    return _syllabify(_fallback_phonemes(key))


def load_custom_words(path) -> dict:
    """TSV: word<TAB>SYLL PH ...|SYLL PH ...  ->  {word: [[ph...], ...]}"""
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            word, _, sylls = line.partition("\t")
            out[word.lower()] = [s.split() for s in sylls.split("|")]
    return out
