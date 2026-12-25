"""Unified phoneme inventory (PROJECT_BRIEF.md §5.3).

ARPAbet core for English plus first-class Twi/Akan additions. Every minute of
training audio, in any language, is labeled in this one inventory.
"""

VOWELS = {
    # ARPAbet
    "AA", "AE", "AH", "AO", "AW", "AY", "EH", "ER", "EY",
    "IH", "IY", "OW", "OY", "UH", "UW",
    # Twi/Akan additions (ATR vowel pairs beyond the English set)
    "IX",   # ɪ̘ advanced high front (Twi 'i' +ATR)
    "UX",   # ʊ̘ advanced high back (Twi 'u' +ATR)
    "EE",   # e̘ closed mid front
    "OO",   # o̘ closed mid back
}

CONSONANTS = {
    # ARPAbet
    "B", "CH", "D", "DH", "F", "G", "HH", "JH", "K", "L", "M", "N",
    "NG", "P", "R", "S", "SH", "T", "TH", "V", "W", "Y", "Z", "ZH",
    # Twi/Akan palatalized / labialized stops and extras
    "KY",   # tɕ  as in 'kyerɛ'
    "GY",   # dʑ  as in 'gye'
    "HY",   # ɕ   as in 'hyɛ'
    "NY",   # ɲ   as in 'nyame'
    "TW",   # tɕɥ as in 'twi'
    "DW",   # dɥ  as in 'dwom'
    "KW",   # kʷ
    "HW",   # ɥ/hʷ
    "NW",   # ŋʷ
}

INVENTORY = VOWELS | CONSONANTS

BREATH = "BR"       # breath-mark pseudo-phoneme
SILENCE = "SIL"


def is_vowel(ph: str) -> bool:
    return ph in VOWELS


def validate(phonemes) -> list:
    """Return the sublist of phonemes not in the inventory (empty == valid)."""
    return [p for p in phonemes if p not in INVENTORY and p not in (BREATH, SILENCE)]
