#!/usr/bin/env python3
"""ds_dataset.py - timed phrases -> a DiffSinger data set, one folder per singer.

  python voicelab/dataprep/ds_dataset.py phrases_dir textgrid_dir singers.tsv out_dir [--skip bad.txt]

phrases_dir   phrase WAVs made by phrases.py (searched recursively)
textgrid_dir  Montreal Forced Aligner output with the same file names
singers.tsv   track <TAB> singer. A track is the phrase name without its last
              _number. Tracks that are not listed are left out, so nobody's
              voice is mixed into another person's by accident.
--skip        file whose first column names phrases to leave out

Writes out_dir/<singer>/raw/wavs/*.wav (44.1 kHz, 16-bit, mono) and
transcriptions.csv with name, ph_seq, ph_dur and ph_num. Recordings, lyrics and
these outputs stay outside this repository: it is public.
"""
import argparse
import csv
import re
import sys
import wave
from collections import Counter, defaultdict
from math import gcd
from pathlib import Path

import numpy as np

sys.path[:0] = [str(Path(__file__).parent), str(Path(__file__).parents[1])]
from asaphlab.g2p.inventory import INVENTORY, is_vowel  # noqa: E402
from phrases import read_wav  # noqa: E402

RATE = 44100
PAD = 0.15                      # silence added at both ends, seconds
PAUSE = "SP"
QUIET = {"", "sil", "sp", "SIL"}


def resample(x, sr, rate):
    """Exact-ratio FFT resampling. Expects silence at both ends (see PAD)."""
    if sr == rate:
        return x
    g = gcd(rate, sr)
    want = round(len(x) * rate / sr)
    x = np.concatenate([x, np.zeros(-len(x) % (sr // g))])
    n = len(x) // (sr // g) * (rate // g)
    spec = np.fft.rfft(x)
    out = np.zeros(n // 2 + 1, dtype=complex)
    k = min(len(spec), len(out)) - 1            # drop the Nyquist bin
    out[:k] = spec[:k]
    return (np.fft.irfft(out, n) * (n / len(x)))[:want]


def read_phones(path):
    """[(start, end, phone)] from the 'phones' tier of a TextGrid."""
    text = Path(path).read_text(encoding="utf-8")
    at = text.find('name = "phones"')
    if at < 0:
        raise ValueError(f"{path}: no phones tier")
    rows = re.findall(r'xmin = ([\d.]+)\s+xmax = ([\d.]+)\s+text = "([^"]*)"', text[at:])
    # MFA's English model marks stress on vowels (AH0, AH1); our sound list does not
    return [(float(a), float(b), re.sub(r"(?<=[A-Z])[012]$", "", p)) for a, b, p in rows]


def to_sequence(rows, length, pad=PAD):
    """Phones and durations covering the padded phrase exactly, or None when a
    phone was not recognised. Neighbouring pauses are merged."""
    seq, dur = [PAUSE], [pad]

    def add(phone, seconds):
        if seconds <= 1e-6:
            return
        if phone == PAUSE and seq[-1] == PAUSE:
            dur[-1] += seconds
        else:
            seq.append(phone)
            dur.append(seconds)

    now = 0.0
    for a, b, p in rows:
        b = min(b, length)
        phone = PAUSE if p in QUIET else p
        if phone != PAUSE and phone not in INVENTORY:
            return None
        add(PAUSE, a - now)
        add(phone, b - max(a, now))
        now = max(now, b)
    add(PAUSE, length - now)
    add(PAUSE, pad)
    return seq, dur


def phones_per_note(seq):
    """A note begins on its vowel, so each group starts at a vowel or a pause
    and also holds the consonants that lead into the next one."""
    out = []
    for p in seq:
        if p == PAUSE or is_vowel(p) or not out:
            out.append(1)
        else:
            out[-1] += 1
    return out


def convert(wav, grid, target):
    x, sr = read_wav(wav)
    got = to_sequence(read_phones(grid), len(x) / sr)
    if got is None or not any(is_vowel(p) for p in got[0]):
        return None
    silence = np.zeros(round(PAD * sr))
    y = np.clip(resample(np.concatenate([silence, x, silence]), sr, RATE), -1, 32767 / 32768)
    with wave.open(str(target), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(np.round(y * 32768).astype("<i2").tobytes())
    return got


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for a in ("phrases", "textgrids", "singers", "out"):
        ap.add_argument(a, type=Path)
    ap.add_argument("--skip", type=Path)
    o = ap.parse_args(argv)
    who = dict(line.split("\t")[:2] for line in o.singers.read_text(encoding="utf-8").splitlines() if "\t" in line)
    if bad := [s for s in who.values() if not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", s)]:
        sys.exit(f"singer labels may only use letters, numbers, _ and -: {bad[:3]}")
    skip = {line.split("\t")[0] for line in o.skip.read_text().splitlines()} if o.skip else set()
    grids = {p.stem: p for p in o.textgrids.rglob("*.TextGrid")}
    rows, why, minutes = defaultdict(list), Counter(), Counter()
    for wav in sorted(o.phrases.rglob("*.wav")):
        singer = who.get(wav.stem.rsplit("_", 1)[0])
        reason = ("singer not confirmed" if singer is None else "skipped" if wav.stem in skip
                  else "no timing" if wav.stem not in grids else None)
        if reason is None:
            folder = o.out / singer / "raw" / "wavs"
            folder.mkdir(parents=True, exist_ok=True)
            got = convert(wav, grids[wav.stem], folder / wav.name)
            reason = None if got else "unknown sound"
        if reason:
            why[reason] += 1
            continue
        seq, dur = got
        minutes[singer] += sum(dur) / 60
        rows[singer].append({"name": wav.stem, "ph_seq": " ".join(seq),
                             "ph_dur": " ".join(f"{d:.6f}" for d in dur),
                             "ph_num": " ".join(map(str, phones_per_note(seq)))})
    for singer, items in sorted(rows.items()):
        with open(o.out / singer / "raw" / "transcriptions.csv", "w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, ["name", "ph_seq", "ph_dur", "ph_num"])
            w.writeheader()
            w.writerows(items)
        print(f"{singer}: {len(items)} phrases, {minutes[singer]:.1f} min")
    for reason, n in why.items():
        print(f"left out, {reason}: {n}")


if __name__ == "__main__":
    main()
