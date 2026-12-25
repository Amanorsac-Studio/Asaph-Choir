#!/usr/bin/env python3
"""make_test_pack.py - a few-kilobyte voice file that hums, with the same model interfaces as the real one.

  python voicelab/export/make_test_pack.py engine-core/tests/data/test.asaphvoices
  python voicelab/export/make_test_pack.py "engine-core/tests/data/test 2.asaphvoices" driven   # with our own light last step

It holds nobody's voice, so automatic builds can test the whole singing path. Needs the `onnx` package.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
import onnx
from onnx import TensorProto as T
from onnx import helper as h
from onnx import numpy_helper as nh

HIDDEN, BINS, HOP = 16, 128, 512
SOUNDS = {"SP": 1, "AP": 2, **{p: i + 3 for i, p in enumerate(
    "AA AE AH AO AW AY B CH D DH EH ER EY F G HH IH IY JH K L M N NG OW OY P R S SH T TH UH UW V W Y Z".split())}}


def model(path, inputs, outputs, nodes, consts=()):
    kinds = {"i": T.INT64, "f": T.FLOAT, "b": T.BOOL}
    vi = lambda items: [h.make_tensor_value_info(n, kinds[k], s) for n, k, s in items]
    g = h.make_graph(nodes, "test", vi(inputs), vi(outputs), [nh.from_array(np.array(v), n) for n, v in consts])
    m = h.make_model(g, opset_imports=[h.make_opsetid("", 17)], ir_version=8)
    onnx.checker.check_model(m)
    onnx.save(m, str(path))


def main():
    out = Path(sys.argv[1])
    out.parent.mkdir(parents=True, exist_ok=True)
    n = h.make_node
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        va, ac = d / "variance", d / "acoustic"
        va.mkdir(), ac.mkdir()
        P, F = [1, "phones"], [1, "n_frames"]
        words = [("word_div", "i", [1, "words"]), ("word_dur", "i", [1, "words"])]
        enc = ("encoder_out", "f", [1, "phones", HIDDEN])
        model(va / "t.linguistic.onnx", [("tokens", "i", P), *words], [enc, ("x_masks", "b", P)], [
            n("Equal", ["tokens", "zero"], ["x_masks"]), n("Cast", ["tokens"], ["f"], to=T.FLOAT),
            n("Unsqueeze", ["f", "two"], ["u"]), n("Tile", ["u", "wide"], ["encoder_out"])],
            [("zero", np.int64(0)), ("two", np.array([2])), ("wide", np.array([1, 1, HIDDEN]))])
        model(va / "t.dur.onnx", [enc, ("x_masks", "b", P), ("ph_midi", "i", P), *words, ("spk_embed", "f", [1, "phones", HIDDEN])],
              [("ph_dur_pred", "f", P)], [n("Cast", ["ph_midi"], ["ph_dur_pred"], to=T.FLOAT)])
        notes = [1, "notes"]
        model(va / "t.pitch.onnx", [enc, ("ph_dur", "i", P), ("note_midi", "f", notes), ("note_rest", "b", notes), ("note_dur", "i", notes),
              ("pitch", "f", F), ("expr", "f", F), ("retake", "b", F), ("spk_embed", "f", [1, "n_frames", HIDDEN]), ("steps", "i", []),
              ("noise", "f", [1, 1, None, None])], [("pitch_pred", "f", F)],
              [n("ReduceMean", ["noise"], ["m"], axes=[1, 2], keepdims=0), n("Add", ["pitch", "m"], ["pitch_pred"])])
        model(ac / "t.onnx", [("tokens", "i", P), ("durations", "i", P), ("f0", "f", F), ("gender", "f", F), ("velocity", "f", F),
              ("spk_embed", "f", [1, "n_frames", HIDDEN]), ("depth", "f", []), ("steps", "i", []), ("noise", "f", [1, 1, None, None])],
              [("mel", "f", [1, "n_frames", BINS])],
              [n("Mul", ["f0", "k"], ["s"]), n("Unsqueeze", ["s", "two"], ["u"]), n("Tile", ["u", "wide"], ["mel"])],
              [("k", np.float32(.004)), ("two", np.array([2])), ("wide", np.array([1, 1, BINS]))])
        hum = (.1 * np.sin(2 * np.pi * 3 * np.arange(HOP) / HOP)).astype("f4").reshape(1, 1, -1)
        model(d / "vocoder.onnx", [("mel", "f", [1, BINS, "frames"])], [("audio", "f", [1, 1, "samples"])],
              [n("ReduceMean", ["mel"], ["m"], axes=[1], keepdims=1), n("ConvTranspose", ["m", "hum"], ["audio"], strides=[HOP])], [("hum", hum)])
        driven = sys.argv[2:] == ["driven"]
        if driven:                      # lets the pulses through, louder with the mel
            model(d / "vocoder.onnx", [("mel", "f", [1, BINS, "frames"]), ("drive", "f", [1, 2, "samples"])], [("audio", "f", [1, 1, "samples"])],
                  [n("ReduceMean", ["mel"], ["m"], axes=[1], keepdims=1), n("ConvTranspose", ["m", "flat"], ["level"], strides=[HOP]),
                   n("Split", ["drive"], ["pulses", "noise"], axis=1), n("Mul", ["pulses", "level"], ["audio"])],
                  [("flat", np.full((1, 1, HOP), .1, "f4"))])
        for f, s in ((va, "a"), (va, "b"), (ac, "a"), (ac, "b")):
            np.full(HIDDEN, .5, "<f4").tofile(f / f"t.{s}.emb")
        for f in (va, ac):
            (f / "t.phonemes.json").write_text(json.dumps(SOUNDS))
        (d / "parts.json").write_text(json.dumps({"id": "test", "name": "Test Choir 2" if driven else "Test Choir", "gain": {}, "parts": {p: ["a", "b"] for p in "SATB"}}))
        subprocess.run([sys.executable, str(Path(__file__).with_name("make_voice_pack.py")), str(d), str(d / "parts.json"), str(out)], check=True)


if __name__ == "__main__":
    main()
