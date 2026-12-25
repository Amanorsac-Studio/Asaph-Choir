"""Score JSON model — the interchange format between UI, theory engine and
render service, and the on-disk core of the .asaph project format (§2.5).

Schema (v1):
{
  "version": 1,
  "title": "...",
  "tempo_bpm": 72,
  "tempo_changes": [{"start": 16.0, "bpm": 60, "glide": false}, ...],  # beats; optional
  "key": {"tonic": "G", "mode": "major"},
  "chords": [{"start": 0.0, "symbol": "G"}, ...],          # beats
  "parts": {
    "S": {"notes": [{"start": 0.0, "duration": 1.0, "pitch": 67,
                      "lyric": "A-", "phonemes": ["AH"], "melisma": false}, ...]},
    "A": {...}, "T": {...}, "B": {...}
  },
  "language": "en"
}
"""

import json
import math
from .theory.scales import Key


def load_score(path):
    with open(path, encoding="utf-8") as f:
        score = json.load(f)
    validate_score(score)
    return score


def validate_score(score):
    if score.get("version") != 1:
        raise ValueError("score version must be 1")
    if "parts" not in score or not score["parts"]:
        raise ValueError("score has no parts")
    Key(score["key"]["tonic"], score["key"].get("mode", "major"))   # raises if bad
    for name, part in score["parts"].items():
        prev_end = -1e9
        for n in part.get("notes", []):
            for field in ("start", "duration", "pitch"):
                if field not in n:
                    raise ValueError(f"part {name}: note missing {field!r}")
            if n["duration"] <= 0:
                raise ValueError(f"part {name}: non-positive duration at {n['start']}")
            if n["start"] < prev_end - 1e-9:
                raise ValueError(f"part {name}: overlapping notes at {n['start']}")
            prev_end = n["start"] + n["duration"]
    return True


def save_score(score, path):
    validate_score(score)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(score, f, indent=2)


def tempo_points(score):
    """[(beat, bpm, glide)], the starting tempo first."""
    changes = {c["start"]: (c["start"], c["bpm"], bool(c.get("glide")))
               for c in score.get("tempo_changes", [])}
    points = {0: (0, score.get("tempo_bpm", 72), False), **changes}
    return [points[b] for b in sorted(points)]


def beats_to_seconds(beats, points):
    """Time of a beat; the same maths as engine-core/src/tempo.cpp."""
    total = 0.0
    for i, (start, bpm, _) in enumerate(points):
        after = points[i + 1] if i + 1 < len(points) else None
        if after is None or beats < after[0]:
            d = beats - start
        else:
            d = after[0] - start
        k = (after[1] - bpm) / (after[0] - start) if after and after[2] and d > 0 else 0
        total += 60 / k * math.log1p(k * d / bpm) if k else 60 * d / bpm
        if after is None or beats < after[0]:
            break
    return total
