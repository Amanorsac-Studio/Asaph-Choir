#!/usr/bin/env python3
"""phrases.py — cut long vocal tracks into labelled phrases (PROJECT_BRIEF.md §7·2E steps 1-2).

All tracks of one song share a timeline, so the words only need labelling once:

  labels.tsv   start<TAB>end<TAB>language<TAB>words      (seconds, one sung phrase per row)
  python voicelab/dataprep/phrases.py labels.tsv out_dir singer=track.wav [singer=track2.wav ...]

Writes out_dir/<singer>/<track>_0001.wav + .txt (48 kHz / 24-bit mono) and out_dir/manifest.tsv.
Cuts land in the quiet between phrases of each track; a phrase is skipped, with the reason in
the manifest, when that singer is silent, clipped or outside the usable length.
"""
import argparse
import csv
import struct
import wave
from pathlib import Path

import numpy as np

MIN_S, MAX_S = 1.0, 15.0
PAD_S = 0.12          # kept either side of the sung part
SEARCH_S = 0.6        # how far a singer may start early or finish late
GATE_DB = 26.0        # below the track's loud level = not singing
MAX_BYTES = 1 << 30


def read_wav(path):
    """Mono float32 from 16/24-bit PCM or 32-bit float WAV (the wave module cannot read float)."""
    if Path(path).stat().st_size > MAX_BYTES:
        raise ValueError(f"{path}: larger than 1 GB")
    fmt = data = None
    with open(path, "rb") as f:
        head = f.read(12)
        if head[:4] != b"RIFF" or head[8:] != b"WAVE":
            raise ValueError(f"{path}: not a WAV file")
        while data is None:
            chunk = f.read(8)
            if len(chunk) < 8:
                break
            size = struct.unpack("<I", chunk[4:])[0]
            if chunk[:4] == b"fmt ":
                fmt = f.read(size + (size & 1))
            elif chunk[:4] == b"data":
                data = f.read(size)
            else:
                f.seek(size + (size & 1), 1)
    if fmt is None or len(fmt) < 16 or data is None:
        raise ValueError(f"{path}: missing audio")
    tag, ch, sr, _, _, bits = struct.unpack("<HHIIHH", fmt[:16])
    if tag == 0xFFFE and len(fmt) >= 26:
        tag = struct.unpack("<H", fmt[24:26])[0]
    if not 1 <= ch <= 8:
        raise ValueError(f"{path}: {ch} channels")
    n = len(data) // (ch * bits // 8) * ch if bits >= 8 else 0
    if tag == 3 and bits == 32:
        x = np.frombuffer(data, "<f4", n).copy()
    elif tag == 1 and bits == 16:
        x = np.frombuffer(data, "<i2", n).astype(np.float32) / 32768
    elif tag == 1 and bits == 24:
        b = np.frombuffer(data, np.uint8, n * 3).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | b[:, 1] << 8 | b[:, 2] << 16
        x = np.where(v >= 1 << 23, v - (1 << 24), v).astype(np.float32) / (1 << 23)
    else:
        raise ValueError(f"{path}: unsupported format {tag}/{bits}")
    x = np.nan_to_num(x)
    return (x.reshape(-1, ch).mean(axis=1) if ch > 1 else x), sr


def write_wav24(path, x, sr):
    v = (np.clip(x, -1, 1) * ((1 << 23) - 1)).astype("<i4")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(sr)
        w.writeframes(v.view(np.uint8).reshape(-1, 4)[:, :3].tobytes())


def level_db(x, sr, hop=0.01):
    h = int(sr * hop)
    k = len(x) // h
    return 10 * np.log10((x[:k * h].reshape(k, h).astype(np.float64) ** 2).mean(axis=1) + 1e-12)


def find_bounds(db, start, end, gate, hop=0.01):
    """Sung span near [start, end] seconds, cut at the quietest point on each side. None = silent."""
    a, b, s = int(start / hop), int(end / hop), int(SEARCH_S / hop)
    a, b = max(a, 0), min(b, len(db))
    if b - a < 5 or (db[a:b] > gate).mean() < 0.3:
        return None
    lo, hi = max(a - s, 0), min(b + s, len(db))
    left = lo + int(np.argmin(db[lo:a + 1])) if a > lo else a
    right = b - 1 + int(np.argmin(db[b - 1:hi])) if hi > b else b
    sung = np.flatnonzero(db[left:right] > gate)
    pad = int(PAD_S / hop)
    return max(left, left + sung[0] - pad) * hop, min(right, left + sung[-1] + 1 + pad) * hop


def read_labels(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            if not line.strip() or line.startswith("#"):
                continue
            c = line.rstrip("\n").split("\t")
            if len(c) != 4 or c[2] not in ("en", "twi") or not c[3].strip():
                raise ValueError(f"{path}:{n}: expected start, end, en|twi, words")
            a, b = float(c[0]), float(c[1])
            if not 0 <= a < b:
                raise ValueError(f"{path}:{n}: bad times")
            rows.append((a, b, c[2], " ".join(c[3].split())))
    return rows


def cut_track(x, sr, labels, name, out):
    db = level_db(x, sr)
    live = db[db > -60]
    if not len(live):
        return [(name, a, b, lang, "silent track", words) for a, b, lang, words in labels]
    gate = np.percentile(live, 90) - GATE_DB
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    for i, (a, b, lang, words) in enumerate(labels, 1):
        got = find_bounds(db, a, b, gate)
        status = "ok"
        if got is None:
            status = "not singing"
        elif not MIN_S <= got[1] - got[0] <= MAX_S:
            status = "length"
        if status == "ok":
            y = x[int(got[0] * sr):int(got[1] * sr)]
            if (np.abs(y) >= 0.9999).sum() > 3:
                status = "clipped"
        a2, b2 = got or (a, b)
        if status == "ok":
            stem = out / f"{name}_{i:04d}"
            write_wav24(stem.with_suffix(".wav"), y, sr)
            stem.with_suffix(".txt").write_text(words + "\n", encoding="utf-8")
        rows.append((f"{name}_{i:04d}", round(a2, 2), round(b2, 2), lang, status, words))
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("labels")
    ap.add_argument("out")
    ap.add_argument("tracks", nargs="+", metavar="singer=track.wav")
    args = ap.parse_args()
    labels, out = read_labels(args.labels), Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    with open(out / "manifest.tsv", "a", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t")
        for t in args.tracks:
            singer, _, path = t.partition("=")
            if not path or not singer.replace("_", "").isalnum():
                ap.error(f"bad track {t!r}")
            x, sr = read_wav(path)
            rows = cut_track(x, sr, labels, Path(path).stem, out / singer)
            w.writerows((singer, *r) for r in rows)
            ok = [r for r in rows if r[4] == "ok"]
            print(f"{singer} {Path(path).stem}: {len(ok)}/{len(rows)} phrases, "
                  f"{sum(r[2] - r[1] for r in ok) / 60:.1f} min")


if __name__ == "__main__":
    main()
