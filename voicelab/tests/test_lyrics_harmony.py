from pathlib import Path

import numpy as np
import pytest

import render_cli
from asaphlab.g2p.distribute import distribute
from asaphlab.g2p.english import full_lexicon, g2p_word
from asaphlab.score import load_score
from asaphlab.synth.ensemble import clone_params, stack

ROOT = Path(__file__).parents[2]


def test_harmony_sings_the_melody_words():
    score = load_score(ROOT / "corpus/examples/amazing_grace_sat.json")
    render_cli.add_harmony(score, "gospel")
    sop = [n["phonemes"] for n in score["parts"]["S"]["notes"]]
    assert all(sop), "every melody note has a syllable"
    for part in "AT":
        assert [n["phonemes"] for n in score["parts"][part]["notes"]] == sop


def test_full_lexicon():
    assert len(full_lexicon()) > 100_000
    assert g2p_word("wonderful") == [["W", "AH", "N"], ["D", "ER"], ["F", "AH", "L"]]
    assert g2p_word("redeemer") == [["R", "IH"], ["D", "IY"], ["M", "ER"]]
    assert g2p_word("grace") == [["G", "R", "EY", "S"]]


def test_held_notes_consume_no_syllable():
    out = distribute("sweet sound", 3, held=[False, True, False])
    assert [o["melisma"] for o in out] == [False, True, False]
    assert out[2]["syllable"] == "sound"
    with pytest.raises(ValueError):
        distribute("how sweet sound", 3, held=[False, True, False])


def test_section_is_centred_on_pitch():
    sr, f = 48000, 440.0
    tone = np.sin(2 * np.pi * f * np.arange(sr * 4) / sr).astype(np.float32)
    for p in clone_params(5, 8):
        p = {**p, "drift_hz": 0.5, "onset_ms": 0}
        x = stack(tone, [p])[:, 0] + stack(tone, [p])[:, 1]
        rises = np.sum((x[:-1] < 0) & (x[1:] >= 0)) / 4
        assert abs(1200 * np.log2(rises / f)) < 2


def test_notes_marked_held_do_not_take_a_syllable():
    from render_cli import add_harmony
    score = {"tempo_bpm": 80, "key": {"tonic": "G", "mode": "major"},
             "chords": [{"start": 0, "symbol": "G"}],
             "parts": {"S": {"lyric_line": "how sweet", "notes": [
                 {"start": 0, "duration": 1, "pitch": 67},
                 {"start": 1, "duration": 1, "pitch": 69, "melisma": True},
                 {"start": 2, "duration": 1, "pitch": 71}]}}}
    add_harmony(score, "gospel")
    for part in "SAT":
        assert [bool(n["melisma"]) for n in score["parts"][part]["notes"]] == [False, True, False]
        assert score["parts"][part]["notes"][2]["phonemes"][0] == "S"


def test_tempo_map_matches_the_engine():       # same numbers in engine-core/tests/test_core.cpp
    from asaphlab.score import beats_to_seconds, tempo_points
    points = tempo_points({"tempo_bpm": 120, "tempo_changes": [
        {"start": 8, "bpm": 120, "glide": True}, {"start": 4, "bpm": 60}]})
    for beat, seconds in [(-2, -1), (4, 2), (5, 2.892574), (8, 4.772589), (10, 5.772589)]:
        assert abs(beats_to_seconds(beat, points) - seconds) < 1e-6
