"""Twi/Akan rule-based G2P (PROJECT_BRIEF.md §5.3).

Twi orthography is close to phonemic, so ordered rewrite rules get far.
Digraphs are matched longest-first; an exceptions dictionary wins over rules.
v1 ships English lyric input; this module exists so the unified inventory and
the bootstrap-dataset alignment path (§7·2B step 4) work from day one.
"""

from .english import _syllabify

# Longest-match-first orthography -> phoneme rules.
RULES = [
    ("kyer", ["KY", "EH", "R"]),   # common cluster shortcut
    ("tw", ["TW"]),
    ("dw", ["DW"]),
    ("ky", ["KY"]),
    ("gy", ["GY"]),
    ("hy", ["HY"]),
    ("ny", ["NY"]),
    ("kw", ["KW"]),
    ("hw", ["HW"]),
    ("nw", ["NW"]),
    ("ng", ["NG"]),
    ("aa", ["AA"]),
    ("ee", ["EE"]),
    ("oo", ["OO"]),
    ("ɛ", ["EH"]),
    ("ɔ", ["AO"]),
    ("a", ["AA"]),
    ("e", ["EE"]),
    ("i", ["IX"]),
    ("o", ["OO"]),
    ("u", ["UX"]),
    ("b", ["B"]),
    ("d", ["D"]),
    ("f", ["F"]),
    ("g", ["G"]),
    ("h", ["HH"]),
    ("k", ["K"]),
    ("l", ["L"]),
    ("m", ["M"]),
    ("n", ["N"]),
    ("p", ["P"]),
    ("r", ["R"]),
    ("s", ["S"]),
    ("t", ["T"]),
    ("w", ["W"]),
    ("y", ["Y"]),
]

EXCEPTIONS = {
    "nyame":  [["NY", "AA"], ["M", "EE"]],
    "onyame": [["OO"], ["NY", "AA"], ["M", "EE"]],
    "twi":    [["TW", "IX"]],
    "dwom":   [["DW", "OO", "M"]],
}


def g2p_word_twi(word: str):
    key = word.lower().strip(".,;:!?\"'()")
    if key in EXCEPTIONS:
        return [list(s) for s in EXCEPTIONS[key]]
    phonemes, i = [], 0
    while i < len(key):
        for orth, phs in RULES:
            if key.startswith(orth, i):
                phonemes.extend(phs)
                i += len(orth)
                break
        else:
            i += 1   # skip characters we cannot map (diacritics etc.)
    return _syllabify(phonemes)
