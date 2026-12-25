import csv
import json
import sys
from pathlib import Path

import pytest

sys.path[:0] = [str(Path(__file__).parents[1] / d) for d in ("training", "dataprep", ".")]
import make_run  # noqa: E402
import score_to_ds  # noqa: E402

ROW = {"ph_seq": "SP G AO D SP", "ph_dur": "1 1 2 1 1", "ph_num": "2 2 1", "note_seq": "rest C4 rest",
       "note_dur": "2 3 1"}


def singer(root, label, count, **change):
    folder = root / label / "raw"
    folder.mkdir(parents=True)
    with open(folder / "transcriptions.csv", "w", newline="") as f:
        w = csv.DictWriter(f, ["name", *ROW])
        w.writeheader()
        w.writerows({"name": f"{label}_{i:04d}", **ROW, **change} for i in range(count))


def test_small_voices_sit_out_and_ids_have_no_gaps(tmp_path):
    singer(tmp_path / "d", "alto1", 40)
    singer(tmp_path / "d", "alto2", 5)
    singer(tmp_path / "d", "tenor1", 40)
    make_run.main([str(tmp_path / "d"), str(tmp_path / "o")])
    run = json.loads((tmp_path / "o/acoustic.yaml").read_text())
    assert [(d["speaker"], d["spk_id"]) for d in run["datasets"]] == [("alto1", 0), ("tenor1", 1)]
    assert run["num_spk"] == 2
    assert all(len(d["test_prefixes"]) == 1 for d in run["datasets"])
    assert (tmp_path / "o/dictionary.txt").read_text() == "AO\tAO\nD\tD\nG\tG\n"


def test_missing_notes_stop_the_run(tmp_path):
    singer(tmp_path / "d", "alto1", 40, note_seq="")
    with pytest.raises(SystemExit):
        make_run.main([str(tmp_path / "d"), str(tmp_path / "o")])


def test_score_becomes_note_groups():
    notes = [{"start": 0, "duration": 1, "pitch": 60, "phonemes": ["G", "L", "AO"]},
             {"start": 1, "duration": 1, "pitch": 62, "phonemes": ["AO"], "melisma": True},
             {"start": 3, "duration": 1, "pitch": 64, "phonemes": ["R", "IY"]}]
    d = score_to_ds.convert(notes, lambda beat: beat * 0.5)
    assert d["ph_seq"] == "SP G L AO SP R IY SP"
    assert d["ph_num"] == "3 1 2 1 1"
    assert d["note_seq"] == "rest C4 D4 rest E4 rest"
    assert d["note_slur"] == "0 0 1 0 0 0"
    assert [float(x) for x in d["note_dur"].split()] == pytest.approx([0.4, 0.5, 0.5, 0.5, 0.5, 0.4])
    assert sum(map(int, d["ph_num"].split())) == len(d["ph_seq"].split())
    assert len(d["ph_num"].split()) == d["note_slur"].split().count("0")


def test_a_note_without_a_vowel_is_refused():
    with pytest.raises(ValueError):
        score_to_ds.convert([{"start": 0, "duration": 1, "pitch": 60, "phonemes": ["M"]}], lambda b: b)
