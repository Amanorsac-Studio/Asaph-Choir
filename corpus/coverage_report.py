#!/usr/bin/env python3
"""coverage_report.py — score the recording repertoire's phoneme coverage
(PROJECT_BRIEF.md §7·2C). Reads corpus/repertoire.md, runs every lyric line
through G2P per language tag, and flags inventory gaps.

  python corpus/coverage_report.py corpus/repertoire.md
"""

import argparse
import re
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1] / "voicelab"))
from asaphlab.g2p.inventory import INVENTORY, VOWELS
from asaphlab.g2p.english import g2p_word
from asaphlab.g2p.twi import g2p_word_twi

LYRIC_RE = re.compile(r"^>\s*\[(en|twi)\]\s*(.+)$")   # quoted lyric lines: > [en] text...


def scan(path):
    counts = {"en": Counter(), "twi": Counter()}
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        m = LYRIC_RE.match(line.strip())
        if not m:
            continue
        lang, text = m.groups()
        g2p = g2p_word_twi if lang == "twi" else g2p_word
        for word in re.findall(r"[\w'ɛɔ]+", text.lower()):
            for syll in g2p(word):
                counts[lang].update(syll)
    return counts


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("repertoire", nargs="?", default="corpus/repertoire.md")
    ap.add_argument("--min-count", type=int, default=5,
                    help="phonemes below this count are flagged as gaps")
    args = ap.parse_args()

    counts = scan(args.repertoire)
    combined = counts["en"] + counts["twi"]
    print(f"phonemes covered: {len(combined)} / {len(INVENTORY)}\n")
    for lang in ("en", "twi"):
        if counts[lang]:
            top = ", ".join(f"{p}:{c}" for p, c in counts[lang].most_common(8))
            print(f"[{lang}] {sum(counts[lang].values())} phoneme tokens — top: {top}")
    missing = sorted(INVENTORY - set(combined))
    weak = sorted(p for p, c in combined.items() if c < args.min_count)
    print(f"\nMISSING ({len(missing)}): {', '.join(missing) or '—'}")
    print(f"WEAK <{args.min_count} ({len(weak)}): {', '.join(weak) or '—'}")
    if missing:
        vowels_missing = [p for p in missing if p in VOWELS]
        print("\nAction: add coverage verses (§7·2C) hitting the missing phonemes."
              + (f" Prioritize vowels: {', '.join(vowels_missing)}" if vowels_missing else ""))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
