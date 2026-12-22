# NENE_TODO: Your Part (the things only you can do)

## Do these first

**A. GitHub billing: done.** Builds run on every change. The newest Windows build is under
[Actions](https://github.com/Amanorsac-Studio/Asaph-Choir/actions): open the latest run and download
`Asaph-Choir-Windows`.

**B. Harmony style: done.** Gospel and Smooth both approved on 2026-12-22. Gospel is the default;
Smooth is one click away. If you later hear a bar that sounds wrong, tell Claude which one.

**C. Windows test: plugin works in the DAW (2026-12-22).** Still worth a quick yes or no on each:
the choir follows start, stop and jumps; your work is there after saving and reopening the song; the
separate outputs work.

**D. Test tempo changes (10 minutes).** Install the newest build. In your DAW, add a tempo change halfway
through a song, play it once from the start, then play it again. The choir should stay on the beat both times.
Then save, close and reopen the song: it should be right straight away.

The steps below are for the real voices.

---

## Step 1 — Legal foundation (do this first; nothing gets recorded before it)
**Time: ~1 hour of your effort + attorney turnaround.**

1. Send [`legal/agreement_outline_voice_model.md`](legal/agreement_outline_voice_model.md)
   to an attorney and ask them to draft:
   - the **Voice Model License & Recording Agreement**, and
   - the one-page **retroactive addendum** for the three produced songs.
2. Budget: $300–800 (brief §11).
3. When drafts come back, store countersigned PDFs in `legal/agreements/`
   (that folder is gitignored — they stay private).

**Done when:** you hold a signable agreement + addendum.

---

## Step 2 — Inventory the three produced songs (your bootstrap dataset)
**Time: one evening. No attorney needed to start.**

1. Open each song's session and export, per singer, the **raw untuned,
   unprocessed solo takes** — before Auto-Tune/Melodyne, before reverb or
   compression. One singer per file. Group stacks can't be used.
2. Export as **48 kHz / 24-bit WAV**.
3. For each file, note: singer, part (S/A/T), song, language (English/Twi),
   rough usable minutes. Log rows in
   [`corpus/session_log.csv`](corpus/session_log.csv) (example rows inside).
4. Have each featured singer sign the retroactive addendum from Step 1
   **before** any of this audio is used for training.

**Done when:** raw stems are exported to two backup locations and logged.

---

## Step 3 — Recruit singers & book sessions
**Time: ongoing over the next few weeks.**

1. Target: **7 voices** — 3 sopranos, 2 altos, 2 tenors (+1 bass if a strong
   candidate exists). Bootstrap singers from Step 2 count toward the seven.
2. Shortlist from your ministry/production network; hold session dates.
3. Pay structure (recruiting pitch, brief §7·2A): flat session fee
   **$150–400** plus a small per-voice-pack royalty.
4. For each session, print [`corpus/session_checklist.md`](corpus/session_checklist.md)
   and follow it exactly — the key rules:
   - quiet treated room (a blanket-treated corner beats a reverberant hall),
   - 48 kHz / 24-bit, completely dry, peaks around −12 dBFS,
   - repertoire only from [`corpus/repertoire.md`](corpus/repertoire.md)
     (public domain — verify the two items marked **verify** before singing them),
   - 2–3 hours of tape per singer.

**Done when:** 7 singers have signed agreements and completed sessions.

---

## Step 4 — Set up your PC (Phase 0 toolchain)
**Only needed for voice training work. You do not need it to test the plugin.**
**Time: ~2 hours of installs, mostly unattended.**

On your Windows machine, install:
1. [Visual Studio 2022](https://visualstudio.microsoft.com/downloads/) with the
   "Desktop development with C++" workload
2. [CMake ≥ 3.28](https://cmake.org/download/) · [Git + Git LFS](https://git-scm.com/downloads)
3. [Node LTS](https://nodejs.org/) · [Miniconda](https://www.anaconda.com/download/success) (Python 3.11)
4. Clone [JUCE 8](https://github.com/juce-framework/JUCE) (optional — the build
   can also auto-download it)
5. Then verify, from the repo root:
   ```
   conda create -n voicelab python=3.11 -y
   conda activate voicelab
   pip install -r voicelab/requirements.txt
   python -m pytest voicelab/tests -q        # expect: all passed
   python voicelab/render_cli.py corpus/examples/amazing_grace_sat.json test.wav --autovoice gospel
   ```
   …and **listen to `test.wav`** — that's the whole pipeline singing a 3-part
   "Amazing Grace" phrase with placeholder synth voices.
6. Confirm Studio One can load a stock JUCE example VST3 (brief Phase 0 step 6).

**Done when:** tests pass on your machine and you've heard the test render.

---

## Step 5 — Listening checkpoints (your standing role)
You are the QA bar for everything audible:
- **Done:** both harmony styles approved (step B above).
- **Phase 1:** the same score through a real (test-only) DiffSinger voicebank —
  "would I put this under a rehearsal video?"
- **Phase 2:** per-voice audition renders at every training checkpoint.

---

## Step 6 — Cloud GPU account (needed at training time, not before)
Create an account at [RunPod](https://www.runpod.io/),
[Lambda](https://lambda.ai/) or [Vast.ai](https://vast.ai/) and add a payment
method. Budget for the whole program: **$150–600** (brief §11). Claude Code
prepares all configs; you launch the pod and paste credentials when Phase 2F starts.

---

## What Claude Code does next (once you report back)
| Your step done | Unblocks |
|---|---|
| Step 2 stems exported | Alignment + QC of bootstrap data (Phase 2B 3–5) |
| Step 4 toolchain ready | Phase 1: DiffSinger + OpenUtau integration, real proof-of-sound |
| Steps 1+3 signed + recorded | Phase 2: data prep + cloud training of the 7 voices |
| C Windows test | Fixes from what you find |

Questions or a step doesn't work as written → just reply in the session (or
open a GitHub issue on the repo) and I'll fix it.
