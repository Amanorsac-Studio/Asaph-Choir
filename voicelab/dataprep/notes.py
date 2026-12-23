#!/usr/bin/env python3
"""notes.py - add the sung notes to a data set made by ds_dataset.py.

  python voicelab/dataprep/notes.py dataset_dir

Reads each singer's transcriptions.csv, measures the pitch of every phrase and
adds note_seq and note_dur, which the pitch model learns from. Notes are whole
semitones at A = 440 Hz: the singer's slides, vibrato and tuning stay in the
recording as the difference from the note. A held vowel becomes several notes
when the singer moves to a new pitch.

Phrases where another singer leaks into the microphone are left out. Two notes
at once make a pitch detector fall to a note far below both, so every phrase is
measured twice, the second time with low answers penalised: a clean voice gives
the same pitch both times. Training measures pitch the same way and would learn
the false notes. Runs on the training machine: it needs
praat-parselmouth, which is GPL and never ships.
"""
import csv
import sys
import wave
from collections import Counter
from multiprocessing import Pool
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parents[1]))
from asaphlab.g2p.inventory import is_vowel  # noqa: E402

STEP = 0.01             # seconds between pitch measurements
FLOOR, CEILING = 65, 1100
MOVE = 9.0              # cost of changing note inside a vowel; above what vibrato can earn
ENTRY = 1.5             # cost of changing note where a new vowel starts
SHORTEST = 0.09         # a shorter note is joined to its neighbour
PENALTY = (0.01, 0.12)  # Praat octave cost: its default, and one that avoids low answers
MAX_CLASH = 0.05        # share of the sung frames that may disagree
NAMES = "C C# D D# E F F# G G# A A# B".split()


def name(midi):
    return f"{NAMES[midi % 12]}{midi // 12 - 1}"


def groups(ph_seq, ph_dur, ph_num):
    """[(first phone, start, vowel end, end)] for each note group."""
    out, i, now = [], 0, 0.0
    for n in ph_num:
        end = now + sum(ph_dur[i:i + n])
        out.append((ph_seq[i], now, now + ph_dur[i], end))
        i, now = i + n, end
    return out


def find_path(pitch, weight, starts):
    """Best whole-semitone note for every frame. pitch is NaN where unvoiced;
    starts marks the frames where a new note may begin cheaply."""
    seen = pitch[~np.isnan(pitch)]
    low, high = int(np.floor(seen.min())), int(np.ceil(seen.max()))
    notes = np.arange(low, high + 1)
    off = np.minimum(np.abs(pitch[:, None] - notes), 3.0)
    cost = np.where(np.isnan(off), 0, off * weight[:, None])
    best, back = cost[0].copy(), np.zeros(cost.shape, int)
    for t in range(1, len(cost)):
        source = int(best.argmin())
        jump = best[source] + (ENTRY if starts[t] else MOVE)
        back[t] = np.where(best <= jump, np.arange(len(notes)), source)
        best = np.minimum(best, jump) + cost[t]
    path = np.zeros(len(cost), int)
    path[-1] = best.argmin()
    for t in range(len(cost) - 1, 0, -1):
        path[t - 1] = back[t, path[t]]
    return notes[path]


def to_notes(ph_seq, ph_dur, ph_num, pitch):
    """(note names, durations). Pauses are rests; the durations add up to the phrase."""
    parts = groups(ph_seq, ph_dur, ph_num)
    n = len(pitch)
    frame = lambda s: min(n, int(round(s / STEP)))  # noqa: E731
    weight, starts, sung = np.zeros(n), np.zeros(n, bool), np.zeros(n, bool)
    for phone, a, v, b in parts:
        if is_vowel(phone):
            weight[frame(a):frame(b)] = 0.2     # consonants bend the pitch
            weight[frame(a):frame(v)] = 1.0
            sung[frame(a):frame(b)] = True
        if frame(a) < n:
            starts[frame(a)] = True
    pitch = np.where(sung, pitch, np.nan)
    if np.isnan(pitch).all():
        return None
    path = find_path(pitch, weight, starts)
    names, durs = [], []
    for phone, a, v, b in parts:
        if not is_vowel(phone):
            names.append("rest")
            durs.append(b - a)
            continue
        i, j = frame(a), max(frame(b), frame(a) + 1)
        cuts = [i] + [t for t in range(i + 1, min(j, n)) if path[t] != path[t - 1]] + [j]
        notes = [[int(path[min(s, n - 1)]), (e - s) * STEP] for s, e in zip(cuts, cuts[1:])]
        while len(notes) > 1 and min(d for _, d in notes) < SHORTEST - 1e-9:
            k = min(range(len(notes)), key=lambda q: notes[q][1])
            near = k + 1 if k == 0 or (k + 1 < len(notes) and notes[k + 1][1] > notes[k - 1][1]) else k - 1
            notes[near][1] += notes[k][1]
            del notes[k]
        merged = [notes[0]]
        for m, d in notes[1:]:
            if m == merged[-1][0]:
                merged[-1][1] += d
            else:
                merged.append([m, d])
        merged[-1][1] += (b - a) - sum(d for _, d in merged)    # exact to the last decimal
        if merged[-1][1] <= 0:
            merged = [[merged[0][0], b - a]]
        names += [name(m) for m, _ in merged]
        durs += [d for _, d in merged]
    return names, durs


def clash(a, b):
    """Share of frames voiced in both measurements that are over 3 semitones apart."""
    both = ~np.isnan(a) & ~np.isnan(b)
    return float(np.mean(np.abs(a[both] - b[both]) > 3)) if both.any() else 1.0


def measure(path):
    """Both measurements in semitones every STEP seconds from time 0, NaN where unvoiced."""
    import parselmouth
    with wave.open(str(path)) as w:
        sr, n = w.getframerate(), w.getnframes()
        x = np.frombuffer(w.readframes(n), "<i2") / 32768
    out = []
    for octave_cost in PENALTY:
        got = parselmouth.Sound(x, sr).to_pitch_ac(time_step=STEP, pitch_floor=FLOOR, pitch_ceiling=CEILING,
                                                   voicing_threshold=0.6, octave_cost=octave_cost)
        hz, t = got.selected_array["frequency"], got.xs()
        semis = np.full(int(round(n / sr / STEP)), np.nan)
        at = np.round(t / STEP - 0.5).astype(int)
        ok = (hz > 0) & (at >= 0) & (at < len(semis))
        semis[at[ok]] = 69 + 12 * np.log2(hz[ok] / 440)
        out.append(semis)
    return out


def one(job):
    folder, row = job
    pitch, second = measure(folder / "wavs" / f"{row['name']}.wav")
    if clash(pitch, second) > MAX_CLASH:
        return None
    got = to_notes(row["ph_seq"].split(), [float(v) for v in row["ph_dur"].split()],
                   [int(v) for v in row["ph_num"].split()], pitch)
    return got and {**row, "note_seq": " ".join(got[0]), "note_dur": " ".join(f"{d:.6f}" for d in got[1])}


def main(argv=None):
    args = sys.argv[1:] if argv is None else argv
    if len(args) != 1:
        sys.exit(__doc__)
    tables = sorted(Path(args[0]).glob("*/raw/transcriptions.csv"))
    if not tables:
        sys.exit("no transcriptions.csv found")
    with Pool() as pool:
        for table in tables:
            with open(table, encoding="utf-8", newline="") as f:
                rows = list(csv.DictReader(f))
            done = pool.map(one, [(table.parent, r) for r in rows], 8)
            kept = [r for r in done if r]
            with open(table, "w", encoding="utf-8", newline="") as f:
                w = csv.DictWriter(f, ["name", "ph_seq", "ph_dur", "ph_num", "note_seq", "note_dur"])
                w.writeheader()
                w.writerows(kept)
            count = Counter(n for r in kept for n in r["note_seq"].split() if n != "rest")
            minutes = sum(float(d) for r in kept for d in r["ph_dur"].split()) / 60
            print(f"{table.parts[-3]}: {len(kept)} phrases, {minutes:.1f} min, {sum(count.values())} notes, "
                  f"most sung {', '.join(k for k, _ in count.most_common(3))}, two voices {len(rows) - len(kept)}")


if __name__ == "__main__":
    main()
