"""Chord symbol parser (PROJECT_BRIEF.md §5.4): triads, 7ths, 6ths, sus, slash chords."""

import re
from .pitch import parse_pc

# Longest-match-first quality table: symbol suffix -> semitone offsets from root.
QUALITIES = [
    ("maj7", (0, 4, 7, 11)),
    ("M7", (0, 4, 7, 11)),
    ("mmaj7", (0, 3, 7, 11)),
    ("m7b5", (0, 3, 6, 10)),
    ("dim7", (0, 3, 6, 9)),
    ("dim", (0, 3, 6)),
    ("aug", (0, 4, 8)),
    ("7sus4", (0, 5, 7, 10)),
    ("sus4", (0, 5, 7)),
    ("sus2", (0, 2, 7)),
    ("sus", (0, 5, 7)),
    ("add9", (0, 2, 4, 7)),
    ("madd9", (0, 2, 3, 7)),
    ("m7", (0, 3, 7, 10)),
    ("m6", (0, 3, 7, 9)),
    ("min7", (0, 3, 7, 10)),
    ("min", (0, 3, 7)),
    ("m", (0, 3, 7)),
    ("-", (0, 3, 7)),
    ("6", (0, 4, 7, 9)),
    ("7", (0, 4, 7, 10)),
    ("+", (0, 4, 8)),
    ("", (0, 4, 7)),
]

_ROOT_RE = re.compile(r"^([A-Ga-g][#b♯♭]*)")


class Chord:
    def __init__(self, symbol: str, root_pc: int, tone_pcs, bass_pc: int):
        self.symbol = symbol
        self.root_pc = root_pc
        self.tone_pcs = tuple(tone_pcs)   # ordered: root, 3rd, 5th, [7th/6th/9th]
        self.bass_pc = bass_pc

    def __repr__(self):
        return f"Chord({self.symbol!r})"


def parse_chord(symbol: str) -> Chord:
    """'Gm7' / 'Eb/G' / 'Csus4' -> Chord. Raises ValueError on unknown symbols."""
    sym = symbol.strip()
    body, slash, bass = sym.partition("/")
    m = _ROOT_RE.match(body)
    if not m:
        raise ValueError(f"bad chord symbol: {symbol!r}")
    root_pc = parse_pc(m.group(1))
    quality = body[m.end():]
    for suffix, offsets in QUALITIES:
        if quality == suffix:
            tones = tuple((root_pc + o) % 12 for o in offsets)
            bass_pc = parse_pc(bass) if slash else root_pc
            return Chord(sym, root_pc, tones, bass_pc)
    raise ValueError(f"unknown chord quality {quality!r} in {symbol!r}")
