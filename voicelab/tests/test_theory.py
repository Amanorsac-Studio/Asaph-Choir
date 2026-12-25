import pytest

from asaphlab.theory.pitch import parse_pc, parse_note, midi_to_name
from asaphlab.theory.scales import Key
from asaphlab.theory.chords import parse_chord


def test_parse_pc():
    assert parse_pc("C") == 0
    assert parse_pc("Bb") == 10
    assert parse_pc("F#") == 6
    assert parse_pc("Cb") == 11
    with pytest.raises(ValueError):
        parse_pc("H")


def test_parse_note():
    assert parse_note("A4") == 69
    assert parse_note("C4") == 60
    assert parse_note("Bb3") == 58
    assert midi_to_name(58) == "Bb3"


def test_key_membership():
    g = Key("G", "major")
    assert g.contains(67) and g.contains(66)      # G, F#
    assert not g.contains(68)                      # G#
    assert Key("A", "minor").scale_pcs == Key("C", "major").scale_pcs


def test_key_snap_deterministic():
    g = Key("G", "major")
    assert g.snap(68) == 67                        # ties resolve downward
    assert g.snap(66) == 66


def test_modes():
    d_dorian = Key("D", "dorian")
    assert d_dorian.scale_pcs == Key("C", "major").scale_pcs
    g_mixo = Key("G", "mixolydian")
    assert 5 in g_mixo.scale_pcs and 6 not in g_mixo.scale_pcs   # F natural, no F#


@pytest.mark.parametrize("sym,root,tones,bass", [
    ("Bb", 10, {10, 2, 5}, 10),
    ("Gm7", 7, {7, 10, 2, 5}, 7),
    ("Eb/G", 3, {3, 7, 10}, 7),
    ("Csus4", 0, {0, 5, 7}, 0),
    ("F7sus4", 5, {5, 10, 0, 3}, 5),
    ("Dmaj7", 2, {2, 6, 9, 1}, 2),
    ("Adim", 9, {9, 0, 3}, 9),
    ("Eaug", 4, {4, 8, 0}, 4),
    ("Am7b5", 9, {9, 0, 3, 7}, 9),
    ("C6", 0, {0, 4, 7, 9}, 0),
])
def test_chord_parser(sym, root, tones, bass):
    c = parse_chord(sym)
    assert c.root_pc == root
    assert set(c.tone_pcs) == tones
    assert c.bass_pc == bass


def test_chord_parser_rejects_garbage():
    for bad in ("Hm", "Cxyz", ""):
        with pytest.raises(ValueError):
            parse_chord(bad)
