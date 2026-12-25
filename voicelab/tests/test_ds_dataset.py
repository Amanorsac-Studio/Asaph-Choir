import csv
import sys
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parents[1] / "dataprep"))
import ds_dataset as d  # noqa: E402
from phrases import read_wav, write_wav24  # noqa: E402

ROWS = [(0.0, 0.1, ""), (0.1, 0.2, "G"), (0.2, 0.3, "L"), (0.3, 0.6, "AO"), (0.6, 0.7, "R"), (0.7, 1.0, "IY")]


def grid(rows):
    return 'name = "words"\nxmin = 0\nxmax = 1\ntext = "glory"\nname = "phones"\n' + "\n".join(
        f'xmin = {a}\nxmax = {b}\ntext = "{p}"' for a, b, p in rows)


def test_durations_cover_the_whole_padded_phrase():
    seq, dur = d.to_sequence(ROWS, 1.2)
    assert seq == ["SP", "G", "L", "AO", "R", "IY", "SP"]
    assert sum(dur) == pytest.approx(1.2 + 2 * d.PAD)
    assert dur[0] == pytest.approx(d.PAD + 0.1)


def test_notes_start_on_vowels():
    num = d.phones_per_note(["SP", "G", "L", "AO", "R", "IY", "SP"])
    assert num == [3, 2, 1, 1]
    assert sum(num) == 7


def test_resampling_keeps_pitch_and_level():
    sr = 48000
    t = np.arange(sr) / sr
    x = np.sin(2 * np.pi * 1000 * t) * np.hanning(sr)
    t2 = np.arange(44100) / 44100
    want = np.sin(2 * np.pi * 1000 * t2) * np.interp(t2, t, np.hanning(sr))
    assert np.abs(d.resample(x, sr, 44100) - want).max() < 1e-3


def test_resampling_keeps_the_exact_length():
    for n in (48000, 48001, 48159):
        assert len(d.resample(np.zeros(n), 48000, 44100)) == round(n * 44100 / 48000)


def test_unknown_sound_is_refused():
    assert d.to_sequence([(0, 1, "spn")], 1) is None


def test_only_listed_tracks_are_used(tmp_path):
    sr = 48000
    tone = 0.3 * np.sin(2 * np.pi * 220 * np.arange(sr) / sr)
    for n in ("song_A1_0001", "song_A1_0002", "song_B1_0001"):
        (tmp_path / "p").mkdir(exist_ok=True)
        (tmp_path / "t").mkdir(exist_ok=True)
        write_wav24(tmp_path / "p" / f"{n}.wav", tone, sr)
        (tmp_path / "t" / f"{n}.TextGrid").write_text(grid(ROWS))
    (tmp_path / "s.tsv").write_text("song_A1\talto1\n")
    (tmp_path / "bad.txt").write_text("song_A1_0002\t0.5\n")
    d.main([str(tmp_path / k) for k in ("p", "t", "s.tsv", "out")] + ["--skip", str(tmp_path / "bad.txt")])
    assert [p.name for p in (tmp_path / "out").iterdir()] == ["alto1"]
    rows = list(csv.DictReader(open(tmp_path / "out/alto1/raw/transcriptions.csv")))
    assert [r["name"] for r in rows] == ["song_A1_0001"]
    x, rate = read_wav(tmp_path / "out/alto1/raw/wavs/song_A1_0001.wav")
    assert rate == 44100
    assert len(x) / rate == pytest.approx(sum(map(float, rows[0]["ph_dur"].split())), abs=1e-3)


def test_singer_label_cannot_leave_the_folder(tmp_path):
    (tmp_path / "s.tsv").write_text("song_A1\t../x\n")
    with pytest.raises(SystemExit):
        d.main([str(tmp_path)] * 2 + [str(tmp_path / "s.tsv"), str(tmp_path / "out")])
