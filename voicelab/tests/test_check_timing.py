import sys
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parents[1] / "dataprep"))
import check_timing as c  # noqa: E402
from ds_dataset import read_phones  # noqa: E402
from phrases import write_wav24  # noqa: E402

SR = 16000
TONE = np.concatenate([np.zeros(SR // 2), 0.3 * np.sin(2 * np.pi * 220 * np.arange(SR) / SR), np.zeros(SR // 2)])
GOOD = [(0.0, 0.5, ""), (0.5, 0.6, "K"), (0.6, 1.4, "AH"), (1.4, 1.5, "M"), (1.5, 2.0, "")]
COLLAPSED = [(0.0, 0.5, ""), (0.5, 0.51, "K"), (0.51, 0.52, "AH"), (0.52, 0.53, "M"), (0.53, 2.0, "")]


def grid(rows):
    return 'name = "phones"\n' + "\n".join(f'xmin = {a}\nxmax = {b}\ntext = "{p}"' for a, b, p in rows)


def test_good_timing_passes_and_collapsed_timing_fails():
    assert c.judge(TONE, SR, GOOD) == (0.0, 0.0)
    silent, short = c.judge(TONE, SR, COLLAPSED)
    assert silent > 0.9 and short == 1.0


def test_a_phrase_without_vowels_fails():
    assert c.judge(TONE, SR, [(0.0, 2.0, "")]) == (1.0, 1.0)


def test_failures_are_listed_and_a_broken_aligner_stops_the_build(tmp_path):
    def run(rows_by_name):
        for n, rows in rows_by_name.items():
            write_wav24(tmp_path / f"{n}.wav", TONE, SR)
            (tmp_path / f"{n}.TextGrid").write_text(grid(rows))
        c.main([str(tmp_path), str(tmp_path), str(tmp_path / "skip.txt")])
    names = [f"a_{i}" for i in range(8)]
    run({n: COLLAPSED if n == "a_3" else GOOD for n in names})
    assert [r.split("\t")[0] for r in (tmp_path / "skip.txt").read_text().splitlines()] == ["a_3"]
    with pytest.raises(SystemExit):
        run({n: COLLAPSED for n in names})


def test_stress_marks_are_removed(tmp_path):
    f = tmp_path / "x.TextGrid"
    f.write_text(grid([(0, 1, "AH0"), (1, 2, "AO1"), (2, 3, "S")]))
    assert [p for *_, p in read_phones(f)] == ["AH", "AO", "S"]
