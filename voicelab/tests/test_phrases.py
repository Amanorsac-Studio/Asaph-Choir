import struct
import sys
from pathlib import Path

import numpy as np
import pytest

sys.path.insert(0, str(Path(__file__).parents[1] / "dataprep"))
import phrases as ph  # noqa: E402

SR = 48000


def song(spans, total=20.0, level=0.3):
    t = np.arange(int(total * SR)) / SR
    x = np.random.default_rng(1).normal(0, 1e-4, len(t))
    for a, b in spans:
        m = (t >= a) & (t < b)
        x[m] += level * np.sin(2 * np.pi * 220 * t[m])
    return x.astype(np.float32)


def test_cuts_follow_each_singer_not_the_label(tmp_path):
    labels = [(2.0, 5.0, "en", "one"), (6.0, 9.0, "twi", "ɔyɛ")]
    rows = ph.cut_track(song([(2.3, 5.2), (5.8, 9.1)]), SR, labels, "x", tmp_path)
    assert [r[4] for r in rows] == ["ok", "ok"]
    assert rows[0][1] == pytest.approx(2.3 - ph.PAD_S, abs=0.03)
    assert rows[1][2] == pytest.approx(9.1 + ph.PAD_S, abs=0.03)
    y, sr = ph.read_wav(tmp_path / "x_0002.wav")
    assert sr == SR and np.abs(y).max() == pytest.approx(0.3, abs=0.01)
    assert (tmp_path / "x_0002.txt").read_text(encoding="utf-8").strip() == "ɔyɛ"


def test_silent_and_clipped_phrases_are_left_out(tmp_path):
    x = song([(2, 5), (10, 13)])
    x[int(11 * SR):int(11 * SR) + 10] = 1.0
    rows = ph.cut_track(x, SR, [(2, 5, "en", "a"), (6, 9, "en", "b"), (10, 13, "en", "c")], "x", tmp_path)
    assert [r[4] for r in rows] == ["ok", "not singing", "clipped"]
    assert len(list(tmp_path.glob("*.wav"))) == 1


def test_reads_float_wav_with_extra_chunks(tmp_path):
    d = np.array([0.5, -0.25], "<f4").tobytes()
    body = (b"WAVE" + b"JUNK" + struct.pack("<I", 3) + b"abc\0" + b"fmt " +
            struct.pack("<IHHIIHH", 16, 3, 1, SR, SR * 4, 4, 32) + b"data" + struct.pack("<I", len(d)) + d)
    p = tmp_path / "f.wav"
    p.write_bytes(b"RIFF" + struct.pack("<I", len(body)) + body)
    x, sr = ph.read_wav(p)
    assert sr == SR and x.tolist() == [0.5, -0.25]


@pytest.mark.parametrize("raw", [b"", b"RIFFxxxxWAVE", b"RIFFxxxxWAVEfmt \x02\0\0\0ab"])
def test_bad_files_are_refused(tmp_path, raw):
    p = tmp_path / "b.wav"
    p.write_bytes(raw)
    with pytest.raises(ValueError):
        ph.read_wav(p)


def test_bad_labels_are_refused(tmp_path):
    p = tmp_path / "l.tsv"
    p.write_text("1\t2\tfr\tbonjour\n", encoding="utf-8")
    with pytest.raises(ValueError):
        ph.read_labels(p)
