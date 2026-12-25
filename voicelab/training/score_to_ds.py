#!/usr/bin/env python3
"""score_to_ds.py - a score's part as DiffSinger input, to hear a voice sing it.

  python voicelab/training/score_to_ds.py score.json PART out.ds [--transpose N]

PART is S, A or T; A and T are made by Auto-Voice when the score has none.
"""
import argparse
import json
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).parents[1]), str(Path(__file__).parents[1] / "dataprep")]
from asaphlab.g2p.inventory import is_vowel  # noqa: E402
from asaphlab.score import beats_to_seconds, load_score, tempo_points  # noqa: E402
from notes import name  # noqa: E402
from render_cli import add_harmony, attach_lyrics  # noqa: E402

REST = 0.4          # silence before and after, seconds


def convert(notes, seconds, transpose=0):
    """notes need phonemes; seconds(beat) -> time. Each sung group starts on a
    vowel and carries the consonants that lead into the next one."""
    phones, counts, names, durs, slurs = ["SP"], [1], ["rest"], [REST], [0]
    clock = seconds(notes[0]["start"])
    for n in notes:
        a, b = seconds(n["start"]), seconds(n["start"] + n["duration"])
        held = bool(n.get("melisma"))
        if a - clock > 0.02:
            phones.append("SP")
            counts.append(1)
            names.append("rest")
            durs.append(a - clock)
            slurs.append(0)
            held = False
        if not held:
            if sum(map(is_vowel, n["phonemes"])) != 1:
                raise ValueError(f"note at beat {n['start']} needs exactly one vowel: {n['phonemes']}")
            for p in n["phonemes"]:
                phones.append(p)
                if is_vowel(p):
                    counts.append(1)
                else:
                    counts[-1] += 1
        names.append(name(n["pitch"] + transpose))
        durs.append(b - max(a, clock) if a < clock else b - a)
        slurs.append(int(held))
        clock = b
    phones.append("SP")
    counts.append(1)
    names.append("rest")
    durs.append(REST)
    slurs.append(0)
    return {"offset": 0.0, "text": " ".join(phones), "ph_seq": " ".join(phones),
            "ph_num": " ".join(map(str, counts)), "note_seq": " ".join(names),
            "note_dur": " ".join(f"{d:.6f}" for d in durs), "note_slur": " ".join(map(str, slurs))}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("score")
    ap.add_argument("part", choices=["S", "A", "T"])
    ap.add_argument("out", type=Path)
    ap.add_argument("--transpose", type=int, default=0)
    o = ap.parse_args(argv)
    score = load_score(o.score)
    if o.part not in score["parts"]:
        add_harmony(score, "gospel")
    part = score["parts"][o.part]
    attach_lyrics(part["notes"], part.get("lyric_line", ""), score.get("language", "en"))
    tempo = tempo_points(score)
    o.out.write_text(json.dumps([convert(part["notes"], lambda b: beats_to_seconds(b, tempo), o.transpose)], indent=1))


if __name__ == "__main__":
    main()
