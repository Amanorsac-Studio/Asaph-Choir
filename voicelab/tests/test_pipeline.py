import json
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np
import pytest

ROOT = Path(__file__).parents[2]
from asaphlab.score import load_score, validate_score
from asaphlab.synth import stub
from asaphlab.synth.ensemble import clone_params, stack


def test_example_scores_validate():
    for name in ("amazing_grace_sat.json", "melody_chords.json"):
        load_score(ROOT / "corpus" / "examples" / name)


def test_score_rejects_overlaps():
    bad = {
        "version": 1, "key": {"tonic": "C"},
        "parts": {"S": {"notes": [
            {"start": 0.0, "duration": 2.0, "pitch": 60},
            {"start": 1.0, "duration": 1.0, "pitch": 62},
        ]}},
    }
    with pytest.raises(ValueError):
        validate_score(bad)


def test_stub_render_deterministic():
    a = stub.render_note(67, 0.5, ["AA"], seed=7)
    b = stub.render_note(67, 0.5, ["AA"], seed=7)
    assert np.array_equal(a, b)
    assert len(a) == int(0.5 * stub.SR)
    assert 0 < np.max(np.abs(a)) <= 0.5 + 1e-6


def test_ensemble_stack_stereo():
    mono = stub.render_note(60, 0.3, ["OW"], seed=1)
    st = stack(mono, clone_params(22, 4))
    assert st.shape == (len(mono), 2)
    assert not np.array_equal(st[:, 0], st[:, 1]), "seat panning decorrelates channels"


def test_render_cli_end_to_end(tmp_path):
    out = tmp_path / "out.wav"
    r = subprocess.run(
        [sys.executable, str(ROOT / "voicelab" / "render_cli.py"),
         str(ROOT / "corpus" / "examples" / "amazing_grace_sat.json"),
         str(out), "--autovoice", "gospel", "--stems-dir", str(tmp_path / "stems")],
        capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    with wave.open(str(out)) as w:
        assert w.getnchannels() == 2
        assert w.getframerate() == 48000
        assert w.getnframes() > 48000 * 5, "phrase should be several seconds long"
    for part in ("S", "A", "T"):
        assert (tmp_path / "stems" / f"{part}.wav").exists()


def test_autovoice_proto_cli(tmp_path):
    out = tmp_path / "sat.json"
    r = subprocess.run(
        [sys.executable, str(ROOT / "voicelab" / "autovoice_proto.py"),
         str(ROOT / "corpus" / "examples" / "melody_chords.json"),
         "-o", str(out), "--mode", "gospel"],
        capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    score = json.loads(out.read_text())
    assert "A" in score["parts"] and "T" in score["parts"]
    assert len(score["parts"]["A"]["notes"]) == len(score["parts"]["S"]["notes"])
