#!/usr/bin/env python3
"""autovoice_proto.py — melody + chords -> SAT JSON (Phase 1 step 3).

Input: score JSON with an "S" part and a chord track. Output: same score with
generated "A" and "T" parts, printed to stdout or written with -o.

  python voicelab/autovoice_proto.py corpus/examples/melody_chords.json -o sat.json --mode gospel
"""

import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from asaphlab.score import load_score, validate_score
from asaphlab.theory.autovoice import autovoice


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("score")
    ap.add_argument("-o", "--out")
    ap.add_argument("--mode", default="gospel", choices=["gospel", "smooth"])
    args = ap.parse_args()

    score = load_score(args.score)
    gen = autovoice(score["parts"]["S"]["notes"], score["chords"], mode=args.mode)
    for name in ("A", "T"):
        score["parts"][name] = {"notes": [
            {"start": v.start, "duration": v.duration, "pitch": v.pitch,
             **({"warnings": v.warnings} if v.warnings else {})}
            for v in gen[name]]}
    validate_score(score)
    text = json.dumps(score, indent=2)
    if args.out:
        Path(args.out).write_text(text, encoding="utf-8")
        print(f"wrote {args.out}")
    else:
        print(text)


if __name__ == "__main__":
    main()
