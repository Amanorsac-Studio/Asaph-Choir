"""Writes ui/src/demo.json: "Amazing Grace" (New Britain, 1829; words 1779 -
both public domain) with Auto-Voice alto and tenor from the reference engine."""
import json, sys
from pathlib import Path
ROOT = Path(__file__).parents[2]
sys.path.insert(0, str(ROOT / "voicelab"))
from render_cli import add_harmony

P = dict(D4=62, E4=64, G4=67, A4=69, B4=71, D5=74)
TUNE = """D4:1 G4:2 B4:.5 G4:.5h B4:2 A4:1 G4:2 E4:1 D4:2 D4:1 G4:2 B4:.5 G4:.5h B4:2 A4:1 D5:5b
B4:1 D5:2 B4:.5 G4:.5h B4:2 A4:1 G4:2 E4:1 D4:2b D4:1 G4:2 B4:.5 G4:.5h B4:2 A4:1 G4:5"""
WORDS = ("amazing grace how sweet the sound that saved a wretch like me "
         "i once was lost but now am found was blind but now i see")
CHORDS = [(0, "G"), (6, "G7"), (9, "C"), (12, "G"), (18, "Em7"), (21, "D"), (24, "D7"),
          (27, "G"), (30, "G7"), (33, "C"), (36, "G"), (39, "Em7"), (42, "D7"), (45, "G")]
t, notes = 2.0, []
for tok in TUNE.split():
    name, d = tok.split(":")
    dur = float(d.rstrip("hb"))
    n = dict(start=t, duration=dur, pitch=P[name], velocity=.8)
    if "h" in d: n["melisma"] = True
    if "b" in d: n["breath"] = True
    notes.append(n); t += dur
score = dict(version=1, title="Amazing Grace", tempo_bpm=76, beats_per_bar=3, language="en",
             key=dict(tonic="G", mode="major"), chords=[dict(start=s, symbol=c) for s, c in CHORDS],
             parts=dict(S=dict(lyric_line=WORDS, section_size=4, notes=notes)))
add_harmony(score, "gospel")
for p in "SATB":
    part = score["parts"].setdefault(p, {})
    part["lyric_line"], part["section_size"] = WORDS, 4
    part["notes"] = [dict({k: v for k, v in n.items() if k in ("start", "duration", "pitch", "velocity")},
                          id=f"{p}{i}", **{k: True for k in ("melisma", "breath") if notes[i].get(k)})
                     for i, n in enumerate(part.get("notes", []))]
(ROOT / "ui/src/demo.json").write_text(json.dumps(score, separators=(",", ":")) + "\n")
print({p: len(v["notes"]) for p, v in score["parts"].items()})
