#!/usr/bin/env python3
"""make_run.py - settings for one training run.

  python voicelab/training/make_run.py dataset_dir out_dir [--min-minutes 3]

dataset_dir comes from ds_dataset.py + notes.py. Writes acoustic.yaml, variance.yaml
(both on top of the shared settings beside this file) and dictionary.txt into out_dir.
Singers with less than --min-minutes sit out. One phrase per singer is held back to
judge the result. Paths are written as they will be on the training machine:
data/<singer>/raw and asaph/<file>, inside the DiffSinger folder.
"""
import argparse
import csv
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1]))
from asaphlab.g2p.inventory import CONSONANTS, VOWELS  # noqa: E402

NEEDED = ("name", "ph_seq", "ph_dur", "ph_num", "note_seq", "note_dur")
HELD_BACK = (3.0, 8.0)      # seconds: long enough to judge


def read_singer(folder):
    with open(folder / "raw" / "transcriptions.csv", encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        if any(not r.get(k) for k in NEEDED):
            sys.exit(f"{folder.name}: {r.get('name')} is incomplete; run notes.py first")
        r["seconds"] = sum(map(float, r["ph_dur"].split()))
    return rows


def held_back(rows):
    """The phrase with the most different sounds among those of a good length."""
    fit = [r for r in rows if HELD_BACK[0] <= r["seconds"] <= HELD_BACK[1]] or rows
    return max(fit, key=lambda r: (len(set(r["ph_seq"].split())), r["name"]))["name"]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dataset", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--min-minutes", type=float, default=3.0)
    o = ap.parse_args(argv)
    data, used, total = [], set(), 0.0
    for folder in sorted(p.parent.parent for p in o.dataset.glob("*/raw/transcriptions.csv")):
        if not re.fullmatch(r"[A-Za-z0-9_-]{1,32}", folder.name):
            sys.exit(f"bad singer label {folder.name!r}")
        rows = read_singer(folder)
        minutes = sum(r["seconds"] for r in rows) / 60
        if minutes < o.min_minutes:
            print(f"sits out, {minutes:.1f} min: {folder.name}")
            continue
        total += minutes
        used |= {p for r in rows for p in r["ph_seq"].split()}
        data.append({"raw_data_dir": f"data/{folder.name}/raw", "speaker": folder.name, "spk_id": len(data),
                     "language": "en", "test_prefixes": [held_back(rows)]})
    if not data:
        sys.exit("no singer has enough material")
    if odd := used - VOWELS - CONSONANTS - {"SP", "AP"}:
        sys.exit(f"unknown sounds: {sorted(odd)}")
    o.out.mkdir(parents=True, exist_ok=True)
    (o.out / "dictionary.txt").write_text("".join(f"{p}\t{p}\n" for p in sorted(used - {"SP", "AP"})))
    # DiffSinger always expects breaths (AP); ours are not labelled, so they count as pauses
    shared = {"dictionaries": {"en": "asaph/dictionary.txt"}, "merged_phoneme_groups": [["AP", "SP"]],
              "num_spk": len(data),
              "datasets": data}
    for name, base in (("acoustic", "base"), ("variance", "variance_base")):
        # JSON is valid YAML, so no extra package is needed here
        (o.out / f"{name}.yaml").write_text(json.dumps(
            {"base_config": [f"asaph/{base}.yaml"], "binary_data_dir": f"data/binary_{name}", **shared}, indent=1))
    print(f"{len(data)} singers, {total:.0f} min, {len(used)} sounds")


if __name__ == "__main__":
    main()
