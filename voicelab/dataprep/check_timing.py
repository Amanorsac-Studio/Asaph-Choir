#!/usr/bin/env python3
"""check_timing.py - does the aligner's timing make sense for singing?

  python voicelab/dataprep/check_timing.py phrases_dir textgrid_dir skip.txt

Judges every phrase by itself, because an aligner that fails makes the same
mistake for every singer, so comparing singers with each other cannot show it:
  - loud singing that was marked as silence
  - vowels squashed to almost nothing (sung vowels are long)
Phrases that fail are written to skip.txt for ds_dataset.py --skip. Exits with 1
when so many fail that the aligner itself must be wrong.
"""
import argparse
import sys
from pathlib import Path

import numpy as np

sys.path[:0] = [str(Path(__file__).parent), str(Path(__file__).parents[1])]
from asaphlab.g2p.inventory import is_vowel  # noqa: E402
from ds_dataset import QUIET, read_phones  # noqa: E402
from phrases import read_wav  # noqa: E402

FRAME = 0.01
LOUD_DB = 20            # within this many dB of the phrase's loud parts
SHORT_VOWEL = 0.035     # seconds; aligners cannot go much below 0.03
MAX_SILENT = 0.10
MAX_SHORT = 1 / 3
MAX_FAILED = 0.25


def judge(x, sr, rows):
    """(share of loud frames marked silent, share of vowels that are too short)"""
    step = round(sr * FRAME)
    n = len(x) // step
    vowels = [b - a for a, b, p in rows if is_vowel(p)]
    if not n or not vowels:
        return 1.0, 1.0
    level = 20 * np.log10(np.sqrt((x[:n * step].reshape(n, step) ** 2).mean(1)) + 1e-6)
    loud = level > np.percentile(level, 95) - LOUD_DB
    sung = np.zeros(n, bool)
    for a, b, p in rows:
        if p not in QUIET:
            sung[round(a / FRAME):round(b / FRAME)] = True
    return float((loud & ~sung).sum() / loud.sum()), float(np.mean(np.array(vowels) <= SHORT_VOWEL))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for a in ("phrases", "textgrids", "skip"):
        ap.add_argument(a, type=Path)
    o = ap.parse_args(argv)
    grids = {p.stem: p for p in o.textgrids.rglob("*.TextGrid")}
    failed, total = [], 0
    for wav in sorted(o.phrases.rglob("*.wav")):
        if wav.stem not in grids:
            continue
        total += 1
        silent, short = judge(*read_wav(wav), read_phones(grids[wav.stem]))
        if silent > MAX_SILENT or short >= MAX_SHORT:
            failed.append(f"{wav.stem}\t{silent:.2f}\t{short:.2f}")
    o.skip.write_text("".join(f"{line}\n" for line in failed))
    if not total:
        sys.exit("no phrase has a TextGrid with the same name")
    print(f"{total} phrases checked, {len(failed)} failed")
    if len(failed) > MAX_FAILED * total:
        sys.exit("too many failures: the aligner is not working on these recordings")


if __name__ == "__main__":
    main()
