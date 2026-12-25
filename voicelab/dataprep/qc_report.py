#!/usr/bin/env python3
"""qc_report.py — dataset QC (PROJECT_BRIEF.md §7·2E step 4).

Scans a directory of phrase WAVs (+ matching .txt transcriptions) and reports:
pitch-range histogram, SNR per phrase, clipped-sample detection, duration
outliers, missing transcriptions, and per-language phoneme coverage.

  python voicelab/dataprep/qc_report.py path/to/phrases --language en -o qc.md
"""

import argparse
import sys
import wave
from collections import Counter
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parents[1]))
from asaphlab.g2p.english import g2p_word
from asaphlab.g2p.twi import g2p_word_twi


def read_wav(path):
    with wave.open(str(path)) as w:
        sr = w.getframerate()
        n = w.getnframes()
        raw = w.readframes(n)
        width = w.getsampwidth()
        ch = w.getnchannels()
    if width == 2:
        data = np.frombuffer(raw, dtype=np.int16).astype(np.float32) / 32768
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        ints = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8)
                | (b[:, 2].astype(np.int32) << 16))
        ints = np.where(ints >= 1 << 23, ints - (1 << 24), ints)
        data = ints.astype(np.float32) / (1 << 23)
    else:
        raise ValueError(f"{path}: unsupported sample width {width}")
    if ch > 1:
        data = data.reshape(-1, ch).mean(axis=1)
    return data, sr


def estimate_f0(data, sr, fmin=60, fmax=1200):
    """Coarse autocorrelation F0 on the phrase midpoint (QC-grade, not training-grade)."""
    mid = len(data) // 2
    win = data[mid: mid + int(0.1 * sr)]
    if len(win) < int(0.05 * sr) or np.max(np.abs(win)) < 1e-3:
        return None
    win = win - np.mean(win)
    ac = np.correlate(win, win, "full")[len(win) - 1:]
    lo, hi = int(sr / fmax), int(sr / fmin)
    if hi >= len(ac):
        return None
    lag = lo + int(np.argmax(ac[lo:hi]))
    return sr / lag if ac[lag] > 0.3 * ac[0] else None


def snr_db(data, sr):
    """Rough SNR: loudest vs quietest 100 ms RMS windows."""
    w = int(0.1 * sr)
    if len(data) < 3 * w:
        return None
    rms = np.array([np.sqrt(np.mean(data[i:i + w] ** 2) + 1e-12)
                    for i in range(0, len(data) - w, w)])
    return float(20 * np.log10(np.max(rms) / max(np.min(rms), 1e-9)))


def analyze(directory, language="en"):
    directory = Path(directory)
    rows, phoneme_counts = [], Counter()
    g2p = g2p_word_twi if language == "twi" else g2p_word
    for wav in sorted(directory.glob("*.wav")):
        data, sr = read_wav(wav)
        dur = len(data) / sr
        clipped = int(np.sum(np.abs(data) >= 0.999))
        f0 = estimate_f0(data, sr)
        snr = snr_db(data, sr)
        txt = wav.with_suffix(".txt")
        transcript = txt.read_text(encoding="utf-8").strip() if txt.exists() else None
        if transcript:
            for word in transcript.split():
                for syll in g2p(word):
                    phoneme_counts.update(syll)
        flags = []
        if not (2.0 <= dur <= 15.0):
            flags.append("duration-out-of-2-15s")
        if clipped:
            flags.append(f"clipped({clipped})")
        if snr is not None and snr < 30:
            flags.append(f"low-snr({snr:.0f}dB)")
        if sr != 48000:
            flags.append(f"sr={sr}")
        if transcript is None:
            flags.append("missing-transcript")
        rows.append({"file": wav.name, "dur": dur, "f0": f0, "snr": snr,
                     "flags": flags})
    return rows, phoneme_counts


def render_report(rows, phoneme_counts, language):
    lines = ["# Dataset QC report", ""]
    usable = sum(r["dur"] for r in rows if not r["flags"])
    lines.append(f"- phrases: {len(rows)}  |  clean: {sum(1 for r in rows if not r['flags'])}")
    lines.append(f"- usable minutes (clean phrases): **{usable / 60:.1f}**")
    lines.append(f"- language: {language}")
    lines.append("")
    lines.append("| file | dur (s) | ~F0 (Hz) | SNR (dB) | flags |")
    lines.append("|---|---|---|---|---|")
    for r in rows:
        f0 = f"{r['f0']:.0f}" if r["f0"] else "—"
        snr = f"{r['snr']:.0f}" if r["snr"] is not None else "—"
        lines.append(f"| {r['file']} | {r['dur']:.1f} | {f0} | {snr} | "
                     f"{', '.join(r['flags']) or 'OK'} |")
    if phoneme_counts:
        lines += ["", "## Phoneme counts (from transcripts)", ""]
        for ph, c in phoneme_counts.most_common():
            lines.append(f"- {ph}: {c}")
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("directory")
    ap.add_argument("--language", default="en", choices=["en", "twi"])
    ap.add_argument("-o", "--out")
    args = ap.parse_args()
    rows, counts = analyze(args.directory, args.language)
    report = render_report(rows, counts, args.language)
    if args.out:
        Path(args.out).write_text(report, encoding="utf-8")
        print(f"wrote {args.out}")
    else:
        print(report)


if __name__ == "__main__":
    main()
