#!/usr/bin/env python3
"""make_voice_pack.py - every trained singer in one file the app can open.

  python voicelab/export/make_voice_pack.py MODELS_DIR parts.json OUT.asaphvoices

MODELS_DIR comes from export_models.py. parts.json says who sings what:
  {"id": "...", "name": "...", "parts": {"S": ["label", ...], "A": ..., "T": ..., "B": ...}, "gain": {"label": 1.0}}
The voices are real people's: keep the file out of the repository.

Layout (little-endian; read by engine-core/src/singers.cpp):
  "ASAPHVOX", u32 format, u32 length of the JSON, JSON, zeros up to a multiple of 64, then the blobs.
Blob offsets count from the first blob. Weights are stored in half precision and widened when loaded.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np
import onnx
from onnx import TensorProto, helper, numpy_helper

FORMAT = 1                              # 2 when the last step is our own light one, which also takes "drive"


def fnv(data):                          # same quick damage check as the C++ side, on 8-byte words
    h = 14695981039346656037
    words = np.frombuffer(data[:len(data) // 8 * 8], "<u8")
    # folded by vector sums rather than one word at a time, so it stays fast on both sides
    a = int(np.add.reduce(words, dtype=np.uint64)) if len(words) else 0
    w = words * (np.arange(len(words), dtype=np.uint64) * np.uint64(2) + np.uint64(1))
    b = int(np.add.reduce(w, dtype=np.uint64)) if len(words) else 0
    for v in (a, b, len(data)):
        h = (h ^ v) * 1099511628211 % 2 ** 64
    return f"{h:016x}"


def halve(model):
    casts = []
    for t in model.graph.initializer:
        if t.data_type != TensorProto.FLOAT or np.prod(t.dims) < 256:
            continue
        v = numpy_helper.to_array(t)
        if np.abs(v).max() > 60000:
            continue
        name = t.name
        t.CopyFrom(numpy_helper.from_array(v.astype(np.float16), name + "/half"))
        casts.append(helper.make_node("Cast", [name + "/half"], [name], to=TensorProto.FLOAT))
    nodes = casts + list(model.graph.node)
    del model.graph.node[:]
    model.graph.node.extend(nodes)
    del model.metadata_props[:]
    model.doc_string = model.producer_name = ""
    onnx.checker.check_model(model)
    return model.SerializeToString()


def one(folder, pattern):
    (f,) = folder.glob(pattern)
    return f


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    src, cast, out = Path(sys.argv[1]), json.loads(Path(sys.argv[2]).read_text()), Path(sys.argv[3])
    va, ac = src / "variance", src / "acoustic"
    files = {"words": one(va, "*.linguistic.onnx"), "timing": one(va, "*.dur.onnx"), "melody": one(va, "*.pitch.onnx"),
             "sound": one(ac, "*.onnx"), "voice": src / "vocoder.onnx"}
    phonemes = json.loads(one(va, "*.phonemes.json").read_text())
    if phonemes != json.loads(one(ac, "*.phonemes.json").read_text()):
        raise SystemExit("the two models were trained with different sound lists")
    labels = sorted({s for part in cast["parts"].values() for s in part})
    looks = [np.stack([np.fromfile(one(d, f"*.{s}.emb"), "<f4") for s in labels]) for d in (va, ac)]
    models = {k: onnx.load(str(f)) for k, f in files.items()}
    fmt = 2 if any(i.name == "drive" for i in models["voice"].graph.input) else FORMAT
    blobs = {k: halve(m) for k, m in models.items()}
    blobs["looks"] = np.concatenate(looks).astype("<f4").tobytes()      # who is singing, for timing then for sound
    table, at = {}, 0
    for k, b in blobs.items():
        table[k] = {"offset": at, "size": len(b), "hash": fnv(b)}
        at += -(-len(b) // 64) * 64
    head = json.dumps({
        "id": cast["id"], "name": cast["name"], "sample_rate": 44100, "hop": 512, "mel_bins": 128,
        "hidden": int(looks[0].shape[1]), "depth": 0.6, "steps": cast.get("steps", 20), "melody_noise": 64, "phonemes": phonemes,
        "gain": [cast["gain"].get(s, 1.0) for s in labels],
        "parts": {p: [labels.index(s) for s in names] for p, names in cast["parts"].items()}, "blobs": table}).encode()
    with open(out, "wb") as f:
        f.write(b"ASAPHVOX" + struct.pack("<II", fmt, len(head)) + head)
        f.write(b"\0" * (-f.tell() % 64))
        for b in blobs.values():
            f.write(b + b"\0" * (-len(b) % 64))
    print(f"{out}: {out.stat().st_size / 1e6:.0f} MB, {len(labels)} singers")


if __name__ == "__main__":
    main()
