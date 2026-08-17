import pytest

from asaphlab.theory.autovoice import autovoice, DEFAULT_RANGES
from asaphlab.theory.chords import parse_chord

MELODY = [
    {"start": 0.0, "duration": 2.0, "pitch": 70},   # Bb4
    {"start": 2.0, "duration": 2.0, "pitch": 70},
    {"start": 4.0, "duration": 2.0, "pitch": 72},   # C5
    {"start": 6.0, "duration": 2.0, "pitch": 70},
]
CHORDS = [
    {"start": 0.0, "symbol": "Bb"},
    {"start": 2.0, "symbol": "Gm7"},
    {"start": 4.0, "symbol": "Eb/G"},
    {"start": 6.0, "symbol": "F7sus4"},
]


def _chord_at(t):
    sym = None
    for c in CHORDS:
        if c["start"] <= t:
            sym = c["symbol"]
    return parse_chord(sym)


@pytest.mark.parametrize("mode", ["gospel", "smooth"])
def test_voicing_invariants(mode):
    out = autovoice(MELODY, CHORDS, mode=mode)
    assert len(out["A"]) == len(out["T"]) == len(MELODY)
    for m, a, t in zip(MELODY, out["A"], out["T"]):
        ch = _chord_at(m["start"])
        assert a.pitch < m["pitch"], "alto stays below soprano"
        assert t.pitch < a.pitch, "tenor stays below alto"
        assert a.pitch % 12 in ch.tone_pcs, "alto sings a chord tone"
        assert t.pitch % 12 in ch.tone_pcs, "tenor sings a chord tone"
        assert (a.start, a.duration) == (m["start"], m["duration"])


def test_gospel_close_position():
    out = autovoice(MELODY, CHORDS, mode="gospel")
    for m, a in zip(MELODY, out["A"]):
        assert 3 <= m["pitch"] - a.pitch <= 12, "alto within an octave, at least a 3rd below"


def test_gospel_is_deterministic():
    a = autovoice(MELODY, CHORDS, mode="gospel")
    b = autovoice(MELODY, CHORDS, mode="gospel")
    assert [n.pitch for n in a["A"]] == [n.pitch for n in b["A"]]
    assert [n.pitch for n in a["T"]] == [n.pitch for n in b["T"]]


def test_smooth_moves_less_than_gospel():
    gospel = autovoice(MELODY, CHORDS, mode="gospel")
    smooth = autovoice(MELODY, CHORDS, mode="smooth")

    def motion(notes):
        return sum(abs(b.pitch - a.pitch) for a, b in zip(notes, notes[1:]))

    assert motion(smooth["A"]) <= motion(gospel["A"])
    assert motion(smooth["T"]) <= motion(gospel["T"])


def test_range_guard_flags_low_melody():
    low = [{"start": 0.0, "duration": 1.0, "pitch": 50}]   # D3 — forces trouble below
    out = autovoice(low, [{"start": 0.0, "symbol": "D"}])
    assert out["T"][0].pitch < out["A"][0].pitch < 50
    assert out["T"][0].warnings or out["A"][0].warnings


def test_ranges_respected_for_normal_material():
    out = autovoice(MELODY, CHORDS, mode="gospel")
    alo, ahi = DEFAULT_RANGES["A"]
    tlo, thi = DEFAULT_RANGES["T"]
    for a in out["A"]:
        assert alo <= a.pitch <= ahi
    for t in out["T"]:
        assert tlo <= t.pitch <= thi


def test_requires_chords():
    with pytest.raises(ValueError):
        autovoice(MELODY, [])
    with pytest.raises(ValueError):
        autovoice(MELODY, CHORDS, mode="jazz")
