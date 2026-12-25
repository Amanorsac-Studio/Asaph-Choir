import sys
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parents[1] / "dataprep"))
import notes as n  # noqa: E402

SEQ, DUR, NUM = ["SP", "G", "AO", "D", "SP"], [0.2, 0.1, 1.0, 0.1, 0.2], [2, 2, 1]


def phrase(sung):
    p = np.full(160, np.nan)
    p[30:130] = sung
    return p


def test_vibrato_stays_one_note():
    t = np.arange(100) * n.STEP
    names, durs = n.to_notes(SEQ, DUR, NUM, phrase(60 + 1.0 * np.sin(2 * np.pi * 5 * t)))
    assert names == ["rest", "C4", "rest"]
    assert durs == pytest.approx([0.3, 1.1, 0.2])


def test_a_run_on_one_vowel_becomes_several_notes():
    names, durs = n.to_notes(SEQ, DUR, NUM, phrase(np.repeat([64, 62, 60], [40, 30, 30])))
    assert names == ["rest", "E4", "D4", "C4", "rest"]
    assert sum(durs) == pytest.approx(sum(DUR))
    assert durs[1] == pytest.approx(0.4)


def test_singing_a_little_flat_keeps_the_intended_note():
    assert n.to_notes(SEQ, DUR, NUM, phrase(56.7))[0][1] == "A3"


def test_a_phrase_without_pitch_is_left_out():
    assert n.to_notes(SEQ, DUR, NUM, np.full(160, np.nan)) is None


def test_note_names():
    assert [n.name(m) for m in (60, 61, 69, 47)] == ["C4", "C#4", "A4", "B2"]


def test_two_measurements_that_disagree_are_noticed():
    a = np.full(100, 60.0)
    b = a.copy()
    b[:10] = 41
    b[50:] = np.nan
    assert n.clash(a, a) == 0
    assert n.clash(a, b) == pytest.approx(0.2)
    assert n.clash(a, np.full(100, np.nan)) == 1
