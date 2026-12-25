#!/usr/bin/env python3
"""render_cli.py — score JSON -> WAV (PROJECT_BRIEF.md Phase 1 step 2).

Reference implementation the C++ render service mirrors:
score -> G2P -> (optional Auto-Voice) -> per-part note render -> ensemble -> mix.

Backends:
  stub        deterministic formant synth (always available; golden tests)
  diffsinger  openvpi DiffSinger PyTorch inference   (requires trained voice pack)
  onnx        exported voice pack via onnxruntime    (requires trained voice pack)

Usage:
  python voicelab/render_cli.py score.json out.wav [--backend stub]
      [--autovoice gospel|smooth] [--section-size 3] [--stems-dir DIR]
"""

import argparse
import sys
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from asaphlab.score import beats_to_seconds, load_score, tempo_points
from asaphlab.g2p.distribute import distribute
from asaphlab.theory.autovoice import autovoice
from asaphlab.synth import stub
from asaphlab.synth.ensemble import clone_params, stack

SR = stub.SR
PART_SEEDS = {"S": 11, "A": 22, "T": 33, "B": 44}


def render_part(notes, tempo, language, seed, backend="stub"):
    if backend != "stub":
        raise SystemExit(
            f"backend {backend!r} requires a trained voice pack — see "
            "voicelab/training/README.md. The stub backend renders today.")
    if not notes:
        return np.zeros(1, dtype=np.float32)
    end_beats = max(n["start"] + n["duration"] for n in notes)
    total = int(beats_to_seconds(end_beats, tempo) * SR) + SR // 2
    buf = np.zeros(total, dtype=np.float32)
    for i, n in enumerate(notes):
        phs = n.get("phonemes") or []
        start = beats_to_seconds(n["start"], tempo)
        dur_s = beats_to_seconds(n["start"] + n["duration"], tempo) - start
        sig = stub.render_note(n["pitch"], dur_s, phs, seed=seed * 1000 + i)
        at = int(start * SR)
        buf[at:at + len(sig)] += sig[: max(0, total - at)]
    return buf


def attach_lyrics(notes, lyric, language):
    if not lyric:
        return
    syls = distribute(lyric, len(notes), language=language,
                      held=[bool(n.get("melisma")) for n in notes])
    for n, s in zip(notes, syls):
        n.setdefault("lyric", s["syllable"])
        n.setdefault("phonemes", s["phonemes"])
        n.setdefault("melisma", s["melisma"])


def add_harmony(score, mode):
    """Generate A/T from the S lane; the harmony sings the melody's words."""
    parts, language = score["parts"], score.get("language", "en")
    sop = parts["S"]["notes"]
    # Lyrics must be on the melody first: the harmony parts copy them.
    attach_lyrics(sop, parts["S"].get("lyric_line", ""), language)
    gen = autovoice(sop, score["chords"], mode=mode)
    for name in ("A", "T"):
        parts[name] = {"notes": [
            {"start": v.start, "duration": v.duration, "pitch": v.pitch}
            for v in gen[name]]}
        for n, s in zip(parts[name]["notes"], sop):
            n["phonemes"] = s.get("phonemes", [])
            n["lyric"] = s.get("lyric", "-")
            n["melisma"] = s.get("melisma", False)


def write_wav(path, data, sr=SR):
    if data.ndim == 1:
        data = np.stack([data, data], axis=1)
    peak = np.max(np.abs(data)) or 1.0
    if peak > 0.99:
        data = data / peak * 0.99
    pcm = (data * 32767).astype(np.int16)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("score")
    ap.add_argument("out")
    ap.add_argument("--backend", default="stub", choices=["stub", "diffsinger", "onnx"])
    ap.add_argument("--autovoice", choices=["gospel", "smooth"],
                    help="generate A/T from the S lane + chord track before rendering")
    ap.add_argument("--section-size", type=int, default=3)
    ap.add_argument("--stems-dir", help="also write one stereo stem per part")
    args = ap.parse_args()

    score = load_score(args.score)
    tempo = tempo_points(score)
    language = score.get("language", "en")
    parts = score["parts"]

    if args.autovoice:
        add_harmony(score, args.autovoice)

    stems, length = {}, 0
    for name, part in parts.items():
        notes = part["notes"]
        attach_lyrics(notes, part.get("lyric_line", ""), language)
        mono = render_part(notes, tempo, language, PART_SEEDS.get(name, 99),
                           backend=args.backend)
        stereo = stack(mono, clone_params(PART_SEEDS.get(name, 99),
                                          max(1, args.section_size)))
        stems[name] = stereo
        length = max(length, len(stereo))
        print(f"  part {name}: {len(notes)} notes, {len(stereo) / SR:.1f}s")

    mix = np.zeros((length, 2), dtype=np.float32)
    for name, s in stems.items():
        mix[: len(s)] += s / len(stems)
        if args.stems_dir:
            Path(args.stems_dir).mkdir(parents=True, exist_ok=True)
            write_wav(Path(args.stems_dir) / f"{name}.wav", s)

    write_wav(args.out, mix)
    print(f"wrote {args.out} ({length / SR:.1f}s, backend={args.backend})")


if __name__ == "__main__":
    main()
