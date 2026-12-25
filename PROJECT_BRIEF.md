# ASAPH CHOIR — Project Brief & Build Plan

**Product (working title):** Asaph Choir — a local AI choir instrument plugin
**Company:** Aquarii Audio (Asaph house brand)
**Owner / Product Lead / Data Producer:** Nene (Stephen Amanor Sackey)
**Dev team:** Claude Code (roles defined in §3)
**Version:** 1.0 — August 2026
**How to use this document:** Place this file at the repo root as `PROJECT_BRIEF.md`. It is the founding brief for Claude Code. Every phase in §7 is written as an executable work order: what to build, exactly which steps, and **where** each step happens — `[LOCAL PC]`, `[CLOUD GPU]`, `[STUDIO]`, `[GITHUB]`, `[LEGAL]`, or `[DAW]`.

---

## 1. Product Vision

A VST3 instrument plugin (Windows first, macOS later) that generates **realistic AI choir vocals entirely on the user's machine** — no cloud, no subscription dependency for core rendering.

The user works in a piano-roll editor inside the plugin:

1. Sets a **key/scale** and optional **chord track**.
2. Enters or imports a melody, types **lyrics** (syllable-per-note, with melisma support).
3. Hits **Auto-Voice** to generate **SAT harmony parts** (Soprano / Alto / Tenor — the standard gospel choir voicing; optional Bass for SATB).
4. **Edits any harmony note by hand** — every generated note is fully editable, snapped to the key or free.
5. Each part renders through **trained neural singing voices** (2–3 distinct singers per part), stacked with a humanization/ensemble engine into a blended section sound.
6. Optionally enables **Congregation Mode (codename: MULTITUDE)** — a massive crowd-singing layer that recreates the sound of a full room singing along, in the style of modern live worship records (Elevation Worship, Maverick City live albums): hundreds of imperfect voices, washy consonants, big room, swelling dynamics.

### Why this wins

- **Nobody owns gospel.** Existing AI choir tools (Synthesizer V choir collections, Kits.AI) are built on pop/classical/anime-adjacent datasets. Voices trained on real gospel singers, with gospel SAT voicing rules built into the theory engine, is an unclaimed lane. V1 ships English lyric input, but the phoneme system is multilingual from day one (§5.3) — with **Twi/Akan lyric support as a v1.x fast-follow**, no vocal instrument on the market will sing Ghanaian gospel but this one.
- **Local-first.** Worship teams and producers get privacy, zero latency to iterate, and no per-render cost.
- **Congregation Mode is a genuine first.** No plugin on the market synthesizes the *crowd-singing-along* texture. It is the signature sound of the biggest worship records of the last decade, and producers currently fake it with sample libraries and stacked takes.
- **Direct pipeline into HarmonieMD.** The render engine doubles as a server-side service for HarmonieMD ("generate realistic rehearsal stems for your choir"), so every hour invested pays into both products.

### Explicit non-goals for v1

- Not a text-to-song generator (no Suno-style full-mix generation).
- Not real-time neural synthesis on the audio thread (rendering is background/offline; playback is real-time).
- No cloud rendering in v1 (architecture must not preclude it later).
- No AAX/Pro Tools, no Linux, in v1.

---

## 2. Feature Specification (v1)

### 2.1 Editor
- Piano-roll per part with part tabs/lanes: **S / A / T** (+ optional **B**), color-coded.
- Note operations: draw, drag, resize, split, glue, velocity/dynamics per note, slur (melisma) grouping, breath marks, rests.
- **Key & scale control:** global key signature + mode (major, minor, dorian, mixolydian at minimum). Toggle: *Snap to scale* / *chromatic free*.
- **Chord track:** chord symbols per region (e.g., `Bb`, `Gm7`, `Eb/G`). Drives Auto-Voice.
- **Auto-Voice (SAT generator):** melody lane → generated Alto and Tenor lanes using the theory engine (§5.4). Two style toggles: *Gospel parallel* (close-position, largely parallel motion under the melody — the default) and *Smooth voice-leading* (minimal motion, common tones held).
- Regenerate per region; **all generated notes remain hand-editable** and survive regeneration unless the user re-runs Auto-Voice on that region.
- **Lyrics entry:** type into a lyric lane; syllables auto-distribute across notes; `-` continues a syllable (melisma), `+` joins words. Per-syllable **phoneme override** popup for pronunciation fixes. Per-region **language tag** (v1 input: English; Twi/Akan planned for v1.x — the unified phoneme inventory supports it from day one).
- Transpose whole project or per part; per-part range guards with visual warnings (defaults: S A3–F5, A F3–C5, T A2–G4, B E2–D4 — configurable).

### 2.2 Voice engine
- 2–3 distinct trained voices per part shipped as **voice packs** (ONNX model bundles, ~100–300 MB each).
- Per-part **section size** (1–16 virtual singers) via the Ensemble engine (§5.5): per-clone micro-detune, timing scatter, formant variation, independent vibrato phase, stereo seat position.
- Expression parameters per part (rendered by the variance model where supported, DSP elsewhere): breathiness, vibrato depth/rate, dynamics, tension/brightness.

### 2.3 Congregation Mode — MULTITUDE (§8 has the full design)
- One master switch + a small panel: **Crowd Size** (50–1000 virtual voices), **Distance**, **Room** (venue size/decay), **Sloppiness** (pitch + timing), **Octave Mix** (low male doubling / upper doubling), **Swell** (dynamic surge following phrase energy), **Blend** (crowd vs. choir balance).
- Crowd sings the melody in unison/octaves by default; optional "follow harmony" percentage.

### 2.4 Rendering & playback
- Background render workers (ONNX Runtime); phrase-level rendering with region caching — editing one phrase re-renders only that phrase.
- Sample-accurate playback locked to host transport/tempo via the plugin timeline.
- **Multi-out buses:** S, A, T, (B), Congregation, and a stereo mix bus — so users mix stems in the DAW.
- Offline export: per-part stems + mix, WAV 48 kHz / 24-bit.

### 2.5 Project & state
- Project format `.asaph` (JSON: notes, lyrics, phonemes, chords, params) + sibling render cache folder.
- Full state serialized into the DAW session (plugin state chunk), cache rebuilt on demand if missing.

---

## 3. The Dev Team

Claude Code is the engineering team. Structure the work as the following roles — run them as focused sessions or subagents, each owning a directory and a test suite. One human role is load-bearing and cannot be delegated.

| Role | Owner | Owns | Primary phases |
|---|---|---|---|
| **Tech Lead / Architect** | Claude Code (orchestrator) | Overall design, interfaces between modules, code review, this brief's integrity | All |
| **ML / Voice Engineer** | Claude Code | Python training pipeline, dataset tooling, ONNX export, inference runtime integration | 1, 2, 3 |
| **Realtime / Plugin Engineer** | Claude Code | JUCE shell, audio thread, host sync, multi-out, state, installer | 3, 4, 6 |
| **DSP Engineer** | Claude Code | Ensemble engine, MULTITUDE crowd engine, humanization, spatial/room processing | 3, 5 |
| **Music Theory Engineer** | Claude Code | Key/scale system, chord parser, SAT Auto-Voice, G2P/lexicon | 1, 3 |
| **Frontend Engineer** | Claude Code | React piano-roll UI in JUCE WebView, lyric lane, parameter panels | 3, 4 |
| **QA / Release Engineer** | Claude Code | Test suites, golden renders, pluginval, DAW matrix, CI | 4, 5, 6 |
| **Data Producer & Vocal Contractor** | **Nene (human)** | Singer recruiting, contracts, recording sessions, listening QC, final voicing taste | 2, and sign-off everywhere |

### Working agreement for Claude Code
1. Keep a `CLAUDE.md` at repo root (template in §7, Phase 0) with build/test/run commands. Update it whenever commands change.
2. Work phase by phase. Do not start a phase before the previous phase's **Definition of Done** (§13) is met or the human owner explicitly waives it.
3. Tests first for the theory engine and DSP math; golden-render tests for audio output.
4. Real-time audio rules are law: no allocation, no locks, no file I/O, no logging on the audio thread. `AudioProcessor::processBlock` only reads from pre-rendered buffers via lock-free structures.
5. Every PR-sized change: build all targets, run unit tests, run pluginval (once Phase 4 begins) before declaring done.
6. When a third-party license is involved (model weights, vocoder, dataset, JUCE tier), stop and surface it to Nene — never silently adopt a dependency with unclear commercial terms.

---

## 4. Guiding Technical Decisions (locked unless revisited deliberately)

| Decision | Choice | Why |
|---|---|---|
| Plugin framework | **JUCE 8**, C++20, CMake | Industry standard; VST3 + Standalone + AU from one codebase; WebView UI support |
| UI | **React + TypeScript in JUCE WebView** | Nene's fastest stack; UI components reusable in HarmonieMD later |
| Synthesis family | **DiffSinger-family SVS** (openvpi ecosystem) | Proven local voicebank tech (OpenUtau runs it on consumer PCs); MIDI+lyrics→voice is exactly the control model we need; trainable on our own data |
| Inference runtime | **ONNX Runtime** — DirectML EP (any Windows GPU) with CPU fallback; CUDA EP optional | Vendor-neutral GPU acceleration on Windows; single deployment story |
| Rendering model | **Offline/background phrase rendering + cached playback** | Neural SVS is not audio-thread-safe; this is how Synthesizer V ships; removes all real-time ML constraints |
| Desktop app strategy | **JUCE Standalone target = the app** (no separate Electron build) | One codebase for standalone + VST3; avoids double maintenance |
| Training data | **Self-recorded sessions + rights-cleared legacy session vocals (any language); PD/traditional repertoire** | Clean commercial rights end to end (§10); the voices are the product moat |
| Training compute | **Rented cloud GPU** (RunPod / Lambda / Vast) | Consistent with rent-before-buy; total training budget is hundreds, not thousands, of dollars |

---

## 5. System Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│  JUCE Plugin / Standalone (C++)                                 │
│                                                                 │
│  ┌───────────────────┐    JSON bridge     ┌──────────────────┐  │
│  │ React UI (WebView)│◄──────────────────►│ Controller (C++) │  │
│  │ piano roll, lyrics│                    │ project model,   │  │
│  │ chords, params    │                    │ undo, dirty-     │  │
│  └───────────────────┘                    │ region tracking  │  │
│                                           └───────┬──────────┘  │
│                                                   │             │
│              ┌────────────────────────────────────┼───────────┐ │
│              │ Render Service (background threads)│           │ │
│              │  ┌───────────┐  ┌──────────────┐  ┌▼─────────┐ │ │
│              │  │ G2P +     │→ │ Theory Engine│→ │ Phrase   │ │ │
│              │  │ Lexicon   │  │ (key, chords,│  │ Compiler │ │ │
│              │  └───────────┘  │  Auto-Voice) │  └────┬─────┘ │ │
│              │                 └──────────────┘       │       │ │
│              │        ┌──────────────────────────────▼──────┐ │ │
│              │        │ ONNX Runtime: variance → acoustic → │ │ │
│              │        │ vocoder  (per part, per voice)      │ │ │
│              │        └──────────────────┬──────────────────┘ │ │
│              │        ┌──────────────────▼──────────────────┐ │ │
│              │        │ Ensemble Engine (section stacking)  │ │ │
│              │        │ MULTITUDE Engine (crowd layer)      │ │ │
│              │        └──────────────────┬──────────────────┘ │ │
│              │                    Render Cache (disk + RAM)  │ │
│              └───────────────────────────┼───────────────────┘ │
│                                          │ lock-free handoff   │
│  ┌───────────────────────────────────────▼───────────────────┐ │
│  │ Audio Thread: timeline playback of cached buffers,        │ │
│  │ host transport sync (AudioPlayHead), multi-out buses      │ │
│  └───────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────────┘
```

### 5.1 Threading model
- **Message thread:** UI bridge, project model mutations, undo.
- **Render worker pool (1–N background threads):** priority queue of dirty phrases (most recently edited first). Each job: notes+lyrics+params → phoneme timing → variance model (pitch curve, phoneme durations, breathiness, energy) → acoustic model (mel) → vocoder (audio) → ensemble processing → write to cache → publish buffer pointer lock-free.
- **Audio thread:** reads published buffers, sample-accurate placement against host timeline, crossfades (10–30 ms) at phrase boundaries, silence + "rendering…" UI badge for not-yet-ready regions.

### 5.2 Phrase model & caching
- A **phrase** = contiguous notes in one part bounded by rests/breath marks (target 2–15 s).
- Cache key = hash(part, voice pack id + version, note data, phonemes, expression params, engine version). Edits invalidate only intersecting phrases. Cache on disk beside the project; LRU RAM layer for playback.

### 5.3 G2P & lexicon (multilingual by design)
- **Unified phoneme inventory** covering English *and* Twi/Akan. Twi's vowel space overlaps English's heavily; its handful of extra consonants (the palatalized/labialized stops of Akan) enter the inventory as first-class phonemes. Every minute of training audio — in any language — is labeled in this one inventory, so all data trains the same models.
- **Per-language front-ends:** English lexicon seeded from CMUdict; Twi via rule-based G2P (Twi orthography is close to phonemic, so rules get far) plus an exceptions dictionary; shared custom-words file for worship/gospel vocabulary and proper nouns (`Hosanna`, `Yahweh`, `Emmanuel`, `Onyame`…).
- Deterministic rules for syllable→note distribution; melisma spreads the vowel, consonants bind to note edges.
- Per-syllable manual phoneme override stored in the project file (always wins) — also the escape hatch for any language the lexicon doesn't cover yet.

### 5.4 Theory engine (Auto-Voice)
- Key/scale constraint tables; chord parser (triads, 7ths, slash chords, sus).
- **Gospel parallel mode (default):** melody = soprano; alto takes the nearest chord tone a 3rd–4th below, tenor completes the triad below alto; contrary motion only to avoid range violations or repeated-note monotony.
- **Smooth mode:** classical-ish voice-leading — hold common tones, move by step where possible, avoid parallel 5ths/octaves *only* when smooth mode is on (gospel mode embraces parallels — that is the sound).
- Range guards per part; collision rules (no crossing above soprano; alto/tenor may cross by exception flag).
- Pure functions, exhaustively unit-tested. This module has zero dependencies on audio code.

### 5.5 Ensemble engine (section sound)
Per part, per virtual singer *i* of N:
- Voice pack rotation (cycle the 2–3 trained voices), per-clone **detune** (random walk, ±5–18 cents), **onset scatter** (±10–40 ms, consonants slightly tighter than vowels), **formant shift** (±3%), independent **vibrato phase/rate jitter**, per-clone **seat pan** across the section width, tiny per-clone EQ tilt.
- Neural renders are the expensive part, so N distinct neural renders are capped (default 3 per part = the trained voices); the remaining virtual singers are derived clones (cheap DSP transforms of those renders). This is how 16 singers stay affordable on CPU.

---

## 6. Repository Layout

```
asaph-choir/
├── PROJECT_BRIEF.md            # this document
├── CLAUDE.md                   # build/test commands, conventions (Phase 0)
├── CMakeLists.txt
├── plugin/                     # JUCE C++ (Realtime/Plugin Engineer)
│   ├── src/audio/              # processBlock, timeline, buses
│   ├── src/render/             # worker pool, cache, ONNX session mgmt
│   ├── src/bridge/             # WebView JSON bridge
│   └── src/state/              # project model, undo, serialization
├── engine-theory/              # pure C++ lib (Music Theory Engineer)
│   ├── src/                    # scales, chords, autovoice, g2p glue
│   └── tests/
├── engine-dsp/                 # pure C++ lib (DSP Engineer)
│   ├── src/ensemble/           # section stacking
│   ├── src/multitude/          # crowd engine
│   └── tests/                  # incl. golden-render tests
├── ui/                         # React + TS piano roll (Frontend Engineer)
├── voicelab/                   # Python (ML/Voice Engineer)
│   ├── dataprep/               # segmentation, SOFA alignment, QC reports
│   ├── training/               # DiffSinger configs per voice
│   ├── export/                 # ONNX export + validation
│   └── notebooks/
├── voicepacks/                 # built model bundles (git-lfs or release assets)
├── corpus/                     # recording scripts, session checklists (§14)
├── legal/                      # agreement templates, license inventory
└── tools/                      # pluginval scripts, CI, installer
```

---

## 7. Phase-by-Phase Build Plan

> Each step lists **where** it happens. Estimated durations assume Nene part-time with Claude Code doing the engineering. Phases 2 and 3 deliberately overlap.

### PHASE 0 — Environment & Repo (Week 1) `[LOCAL PC] [GITHUB]`

1. `[LOCAL PC]` Install: Visual Studio 2022 (Desktop C++ workload), CMake ≥3.28, Git + Git LFS, Node LTS, Python 3.11, Miniconda.
2. `[LOCAL PC]` Install JUCE 8 (clone `juce-framework/JUCE`); verify a stock CMake plugin example builds VST3 + Standalone.
3. `[LOCAL PC]` Create conda env `voicelab`: PyTorch (CUDA build if NVIDIA GPU present, else CPU), onnxruntime, librosa, soundfile, praat-parselmouth.
4. `[GITHUB]` Create private repo `aquarii-audio/asaph-choir` with the §6 layout; commit this brief as `PROJECT_BRIEF.md`.
5. `[GITHUB]` Write `CLAUDE.md`:
   ```
   # Build
   cmake --preset windows-release && cmake --build --preset windows-release
   # Test
   ctest --preset windows-release        # theory + dsp suites
   cd ui && npm test                     # UI
   # Validate plugin (Phase 4+)
   tools/run_pluginval.ps1
   # Rules: PROJECT_BRIEF.md §3 working agreement applies to every session.
   ```
6. `[DAW]` Confirm Studio One loads the stock example VST3 (sets up the debug loop early).

**DoD:** example plugin builds and loads in Studio One; `voicelab` env imports torch + onnxruntime; repo pushed.

### PHASE 1 — Proof of Sound, Python only (Weeks 2–4) `[LOCAL PC]`

Goal: hear a convincing SAT chord from the pipeline before writing any C++.

1. Clone the openvpi DiffSinger repo and OpenUtau. Download **one community English-capable voicebank strictly for testing** — tag it `NONCOMMERCIAL-TEST-ONLY` in `legal/license_inventory.md`. It never ships.
2. Build `voicelab/render_cli.py`: input = simple JSON score (notes, lyrics, key) → G2P → variance → acoustic → vocoder → WAV. This is the reference implementation the C++ render service will mirror.
3. Build `voicelab/autovoice_proto.py`: melody + chords → SAT per §5.4 (port later to C++; keep test vectors identical).
4. Render a known worship chorus in 3 parts; apply a quick ensemble stack (detune/scatter in Python) — **listening checkpoint with Nene**: does the blend pass the "would I put this under a rehearsal video" bar?
5. Export the test voicebank to ONNX; verify `render_cli.py --backend onnx` output matches PyTorch within tolerance. Record inference speed CPU vs. GPU (DirectML) — these numbers set the Phase 3 performance budget.

**DoD:** one command renders a 3-part harmonized phrase from JSON to WAV via ONNX; blend judged credible by Nene; license inventory started.

### PHASE 2 — Voice Data Program (Weeks 3–12, overlaps 1 & 3) `[STUDIO] [LEGAL] [CLOUD GPU]`

This is the product. The plugin is 30% of the work; **these voices are the other 70% and the entire moat.** Target for v1: **7 voices** — 3 sopranos, 2 altos, 2 tenors (add 1 bass if a strong candidate exists). A **bootstrap dataset already exists** (§2B): SAT stems from three produced songs, some non-English — those singers count toward the seven once their addendum is signed, and their banked minutes reduce their session targets.

#### 2A. Legal foundation first `[LEGAL]` — do not record before this is signed
1. Have an attorney adapt a **Voice Model License & Recording Agreement** covering: work-for-hire on the recordings; explicit grant to train, modify, and commercially exploit synthesized voice models derived from the sessions; naming rights (stage-name the packs, e.g. "Soprano V1 'Adjoa'", unless the singer opts into their real name); compensation (recommended: flat session fee $150–400 **plus** a small per-voice-pack royalty or revenue share — fair, and great for recruiting); term, territory, revocation limits; model-deletion terms if the agreement ever terminates.
2. `legal/license_inventory.md` tracks every third-party asset: voicebanks (test only), **vocoder weights** (see 2F — this is a known trap), datasets, fonts, sample content. Nothing ships without a "commercial OK" row.

#### 2B. Bootstrap dataset: the three produced songs `[LOCAL PC] [LEGAL]`
You already hold SAT vocals from three songs you produced, with permission — some not in English. That is a real head start, and the language mix is not a problem:

> **Why non-English data works (and helps):** DiffSinger doesn't model "languages," it models phonemes. Sung audio is mostly sustained vowels, and Twi/Akan's vowel space overlaps English's heavily — so every usable minute, in any language, trains the singer's timbre, vibrato, note transitions, and vowel color, all of which transfer directly to English output. The Twi-specific consonants become extra trained phonemes in the unified inventory (§5.3) — which is exactly the groundwork that unlocks Twi lyric input as the v1.x feature nobody else can ship.

1. `[LOCAL PC]` Inventory the session files for all three songs. For each singer, export **raw, untuned, unprocessed solo takes** — pre-Auto-Tune/Melodyne, pre-reverb, pre-compression. Tuned takes teach the model artificial pitch curves and effected takes bake in room/FX; both poison training. One singer per file only — group stacks (several singers printed to one track) cannot train a solo voice.
2. `[LEGAL]` Paper the permission: a one-page **retroactive addendum** to the §2A agreement, signed by each featured singer, explicitly granting AI model training and commercial synthesis rights. Production consent and model-training consent are different rights — "full permission" needs to say so in writing.
3. `[LOCAL PC]` Transcribe every phrase and **tag its language** (English / Twi / other); note dialect or pronunciation quirks worth preserving.
4. `[LOCAL PC]` Alignment routing: English phrases follow the standard SOFA path (§2E step 3). Non-English phrases go through the Twi G2P rules (§5.3) + **Montreal Forced Aligner** with a small custom model trained on this very data; budget heavier manual QC in vLabeler (~25–40% correction vs. 10–15% for English).
5. `[LOCAL PC]` Run the QC report, log **usable minutes per singer** in `corpus/session_log.csv`, and subtract from that singer's new-session target (§2D). Typical yield from three produced songs: **8–25 usable min per singer** — a genuine seed, not a substitute for sessions.

#### 2C. Repertoire design `[STUDIO prep]`
Record **public-domain repertoire only** (hymns, spirituals, folk melodies, vocalises) so no composition copyright ever touches the training set: e.g., *Amazing Grace, Great Is Thy Faithfulness*-era PD hymns (verify each is PD — pre-1930 US safe zone), *Wade in the Water, Down by the Riverside*, plus solfège exercises. Claude Code builds `corpus/coverage_report.py` to score the song list's phoneme coverage against the lexicon and flag gaps; add targeted "coverage verses" (singable sentences packed with missing phonemes). Traditional Ghanaian hymns and spirituals qualify too when the underlying song is traditional/PD — sing them straight rather than reproducing a specific copyrighted arrangement, and tag their language for the coverage report (which scores coverage per language).

#### 2D. Recording sessions `[STUDIO — home studio or any treated quiet space]`
Per singer, target **2–3 hours of raw tape → 60–120 min usable** (minus bootstrap minutes already banked in §2B):
1. Room: quietest available space, minimal reflections (blankets/gobos beat a live auditorium — do **not** record in a reverberant sanctuary or hall; a treated corner of a home studio wins every time).
2. Chain: LDC cardioid 6–10 in with pop filter → clean preamp → **48 kHz / 24-bit**, peaks ≈ −12 dBFS, **completely dry** (no comp, no verb anywhere, cans-only monitoring).
3. Session script (full checklist in §14): (a) sustained vowels A/E/I/O/U, chromatic across the singer's full range, straight-tone and vibrato takes; (b) scales + arpeggios on solfège and on vowels, soft and loud; (c) 12–20 PD songs/verses, mixed keys and tempos, legato and detached takes; (d) dynamics passes (pp and ff verses); (e) 5 min of natural "congregational" singing — relaxed, imperfect, singalong energy (this feeds MULTITUDE's sloppiness modeling).
4. Slate every take verbally; keep everything; log takes in `corpus/session_log.csv`.

#### 2E. Data prep `[LOCAL PC]`
1. Edit to clean phrases (2–15 s), trim silence, cut coughs/mistakes; normalize loudness (no limiting).
2. Transcribe lyrics per phrase (text files matching WAV names).
3. Auto-align phonemes with **SOFA** (singing-oriented forced aligner); spot-check/correct ~10–15% of labels in **vLabeler**, prioritizing worst-confidence phrases.
4. Run `voicelab/dataprep/qc_report.py` (Claude Code builds): pitch-range histogram, phoneme coverage, SNR per phrase, clipped-sample detection, alignment-confidence outliers. Fix or drop failures.
5. Assemble DiffSinger dataset format via the MakeDiffSinger-style prep scripts.

#### 2F. Training `[CLOUD GPU]`
1. Provider: RunPod / Lambda / Vast — one 24 GB-class GPU (RTX 4090 / A5000 / L4-tier). Budget ≈ **6–24 GPU-hours per voice** for first-pass acoustic + variance training; total program realistically **$150–600** including re-runs.
2. Per voice: config from a shared base (`voicelab/training/base.yaml` + per-voice overrides); train variance model (pitch, duration, energy, breathiness) and acoustic model; checkpoint every N steps; render a fixed **audition score** at each checkpoint so Nene can A/B progress by ear, not loss curves. Language-tagged data mixes freely inside one voice's dataset — the unified inventory (§5.3) makes English and Twi phrases equal citizens.
3. **Vocoder decision (flagged risk):** the common community NSF-HiFiGAN checkpoint carries a **non-commercial license** — it must not ship. Path A (default): fine-tune/train our own vocoder using permissively-licensed speech corpora (verify current terms of e.g. VCTK / LibriTTS, both historically CC-BY) + our own singing data. Path B: adopt a verified permissive-license vocoder if one exists at build time. ML Engineer verifies licenses **at build time** and records the decision in `legal/license_inventory.md`.
4. Export each finished voice to ONNX; validate ONNX vs. PyTorch parity; smoke-test in OpenUtau; package as a **voice pack** (`manifest.json`: name, part, range, license id, model hashes + ONNX files).

**DoD:** ≥7 consented, self-trained voice packs pass Nene's audition bar on the fixed audition score; license inventory shows a commercial-clean chain end to end; bootstrap addenda countersigned; raw sessions and legacy stems archived twice (local + cloud).


### PHASE 3 — Standalone App: editor + engine (Weeks 6–14) `[LOCAL PC]`

The JUCE **Standalone target is the app** — same codebase as the plugin, minus host complications.

1. **Bridge & shell:** JUCE 8 WebView hosting the React UI; JSON message bus (UI intent → C++ controller → state diff → UI). Hot-reload UI in dev.
2. **React piano roll:** part lanes, note editing, key/scale snap, chord track, lyric lane with syllable distribution + phoneme override popup, region selection, undo/redo (command pattern in C++, UI mirrors).
3. **Theory engine port:** port `autovoice_proto.py` to `engine-theory/` C++ with the *identical* test vectors from Phase 1 (Python outputs become the C++ test fixtures).
4. **Render service:** ONNX Runtime session pool (DirectML EP, CPU fallback), phrase compiler, worker queue with edit-priority, disk+RAM cache per §5.2.
5. **Ensemble engine v1** in `engine-dsp/`: section size, detune walks, onset scatter, formant shift, seat panning; golden-render tests (fixed seed ⇒ bit-tolerant output).
6. **Playback:** internal transport, phrase crossfades, per-part solo/mute, stem export.
7. Performance gate on Nene's machine: a 3-part, 3-voice-per-part, 32-bar chorus fully re-renders in **< 60 s GPU / < 4 min CPU**, and edited-phrase turnaround **< 5 s GPU**.

**DoD:** Nene composes a full SAT chorus with lyrics from scratch in the standalone, exports stems, and would genuinely use them in a rehearsal pack.

### PHASE 4 — Plugin Integration (Weeks 14–19) `[LOCAL PC] [DAW]`

1. VST3 target: host transport sync via `AudioPlayHead` (tempo, position, loop), sample-accurate phrase placement, latency reporting = 0 (playback-only path).
2. Multi-out buses: S/A/T/(B)/Congregation/Mix; bus config safe across hosts.
3. State: full project JSON in the plugin state chunk; cache re-render on session load if cache folder is missing.
4. `tools/run_pluginval.ps1` at strictness 10 in CI; fix everything it finds.
5. `[DAW]` Test matrix: **Studio One 7** (primary), REAPER, Ableton Live, FL Studio, Cubase trial. Automation of exposed params (section size, MULTITUDE controls, part levels).
6. Edge cases: tempo changes mid-phrase, loop-braced playback, offline/faster-than-realtime bounce (host bounce must consume cached audio deterministically).

**DoD:** pluginval-clean at strictness 10; full workflow (compose → edit → bounce stems) verified in Studio One + REAPER + Live.

### PHASE 5 — MULTITUDE: Congregation Mode (Weeks 18–22) `[LOCAL PC] [STUDIO]`

Full design in §8. Build order:
1. Seed-voice renderer: 8–16 additional neural renders of the melody line with deliberately "untrained singer" variance settings (§8.2) across timbres/octaves.
2. Scatter-clone engine: each seed × 8–32 cheap DSP clones (pitch-drift walks, onset scatter, formant randomization, distance filtering, per-clone pan).
3. Consonant wash + vowel emphasis processing; crowd swell follower; venue ER + long-tail reverb; width control.
4. `[STUDIO]` Source 10–15 min of room-tone / crowd ambience beds for the optional "air" layer: record at a venue where you hold documented permission (announced consent wherever voices are captured), license a commercially-cleared ambience library, or synthesize beds. Log the choice in `legal/license_inventory.md`.
5. Preset the four flagship looks: *Chapel*, *Sanctuary*, *Arena Worship*, *Stadium Night*.
6. CPU gate: full MULTITUDE at Crowd Size 500 adds **< 25% of one core** during playback (clones are DSP-only, so this is achievable).

**DoD:** blind A/B — a produced chorus with MULTITUDE under it vs. a real live-album crowd bed; 3 of 5 worship-producer listeners hesitate or can't call it.

### PHASE 6 — Beta, Hardening, Release (Weeks 22–28) `[LOCAL PC] [GITHUB] [DAW]`

1. Closed beta with 8–15 worship producers / MDs from your ministry and production network plus online worship-production communities; structured feedback form; two fix cycles.
2. Presets: 15–20 musical starting points (keys, styles, section sizes, MULTITUDE looks).
3. Licensing/activation: keep v1 simple — license-key + machine fingerprint, offline-friendly; no online DRM dependency for rendering.
4. Installer: signed Windows installer (code-signing cert, ~$100–400/yr); voice packs as separate downloads to keep the core installer small.
5. Docs: quick-start (< 5 min to first chord), lyric/phoneme guide, MULTITUDE cookbook.
6. JUCE license tier check against revenue expectations `[LEGAL]`; product name trademark search for "Asaph" in audio software class before public launch `[LEGAL]`.

**DoD:** beta exit criteria met (no crash reports across DAW matrix for 2 weeks; NPS-style "would you pay" ≥ 60%); v1.0 tagged.

---

## 8. MULTITUDE — Congregation Mode Design

**Target sound:** the moment on a modern live worship record where the mix opens up and thousands of ordinary voices carry the chorus — Elevation-style. Characteristics to reproduce: overwhelming unison + octaves (not tight harmony), pitch center that's *right on average but wide in variance*, smeared consonants (distance + crowd), enormous but soft room, dynamic swells into choruses, gender/octave layering, and a faint bed of room noise.

### 8.1 Architecture: seeds × clones
- **Seeds (neural, expensive, few):** 8–16 renders of the melody via existing voice packs with randomized "civilian singer" profiles — some down an octave (male congregation), some up, mixed timbres. Rendered once, cached like any phrase.
- **Clones (DSP, cheap, hundreds):** each seed multiplied 8–32× with per-clone: pitch random-walk (±25–70 cents, wander rate 0.3–2 Hz — congregations drift, they don't waver like bad vibrato), onset delay (40–160 ms, choruses tighter than verse entries), formant shift (±6%), distance low-pass + early-reflection send scaled by a per-clone distance draw, azimuth pan across ±100% width. Crowd Size = seeds × clones, so 500 voices ≈ 12 seeds × 40 clones ≈ trivial CPU.

### 8.2 "Civilian singer" variance profile (applied at the neural stage)
Expose a `sloppiness` macro that maps to variance-model conditioning + post curves: slower/late note transitions, scoop-into-pitch onsets (start 30–80 cents flat, settle over 60–150 ms), reduced consonant precision, breathier tone, occasional dropped word (clone-level mute on low-probability syllables at high sloppiness). This is what separates "crowd" from "big choir."

### 8.3 Consonant wash & vowel emphasis
Transient softening keyed to phoneme boundaries (we know exactly where consonants are — huge advantage over sample libraries), plus gentle 2–5 kHz dip that deepens with Distance. Result: words melt into vowels the way real distant crowds do, while the lead choir on top keeps the diction.

### 8.4 Space & swell
- Venue models (Chapel/Sanctuary/Arena/Stadium): paired early-reflection patterns + long-tail reverb (3.5–7 s for Arena/Stadium), pre-delay by Distance, mid-side width up to +120%.
- **Swell follower:** crowd gain and Crowd Size ride an envelope of the lead parts' phrase energy with slow attack (300–800 ms) — the congregation "finds" the chorus a beat late, exactly like real rooms. Manual swell automation lane overrides.
- Optional **Air** layer: a consented or licensed room-tone bed (or synthesized equivalent) at −30 to −20 dB under the crowd.

### 8.5 Controls (final)
`Crowd Size · Distance · Room · Sloppiness · Octave Mix · Swell · Air · Blend`

---

## 9. Testing & QA Plan

- **Unit:** theory engine (scales, chord parsing, Auto-Voice against fixture library — including gospel-parallel expectations), G2P/lexicon, phrase hashing/cache invalidation.
- **Golden renders:** fixed seeds + fixed models ⇒ reference WAVs; CI compares within perceptual tolerance (spectral + sample-level windows). Any engine change that shifts goldens requires an intentional golden update commit.
- **Realtime safety:** thread-sanitizer builds; assert-no-alloc guards on the audio thread; stress test with 64-sample buffers.
- **pluginval** strictness 10 in CI from Phase 4 on; DAW matrix per §7.4 before every release.
- **Listening QA (human):** Nene's fixed audition score per voice pack; MULTITUDE blind A/B per §7.5; beta feedback loop.
- **Performance budgets:** tracked per commit — phrase render time (GPU/CPU), playback CPU %, RAM ceiling (target < 1.5 GB with 7 packs loaded).

## 10. Legal & Licensing Checklist (not legal advice — attorney reviews all)

1. **Singer agreements** signed before any session (§7·2A). Legacy/bootstrap material enters training only after its retroactive addendum (§7·2B) is countersigned. Store countersigned PDFs in `legal/agreements/` (private).
2. **Training repertoire** is public-domain only; per-song PD verification note in `corpus/`.
3. **Vocoder + any pretrained weights:** commercial-clean or replaced (§7·2F is the known trap — community NSF-HiFiGAN checkpoints are typically non-commercial).
4. Community voicebanks: testing only, never shipped, deleted before release builds.
5. **JUCE** license tier vs. revenue; **ONNX Runtime** (MIT) fine; every dependency logged in `legal/license_inventory.md` with license + commercial status.
6. Trademark search for the shipping name; "Asaph Choir" is a working title until cleared.
7. Marketing may not name-drop Elevation Worship or any artist as an endorsement; "inspired by modern live worship records" phrasing only.
8. Ambience captures: documented venue permission and announced consent wherever voices are recorded — or use commercially-cleared/synthesized beds instead.

## 11. Budget & Timeline Summary

| Item | Estimate |
|---|---|
| Cloud GPU training (7 voices + re-runs + vocoder work) | $150–600 |
| Singer session fees (7 singers) | $1,000–2,800 |
| Attorney (agreement template + review) | $300–800 |
| Code-signing certificate | $100–400 / yr |
| JUCE license tier (if revenue threshold crossed) | $0–~900 / yr |
| Misc (mic consumables, storage, beta tooling) | ~$200 |
| **Cash total to v1** | **≈ $1,800–5,700** |
| **Time to v1** | **~6–8 months part-time** (28-week plan with overlap) |

## 12. Risk Register

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| English SVS quality below bar (G2P/phoneme gaps) | Med | High | Phase 1 proof-of-sound gate before C++ investment; coverage-driven corpus design; per-syllable phoneme overrides in product |
| Vocoder licensing blocks ship | Med | High | §7·2F Path A (own/permissive vocoder) planned from day one, not discovered at release |
| Voice quality plateaus with small data | Med | Med | Choir blend masks solo imperfections (working in our favor); add session hours per weakest voice; audition-score A/Bs each checkpoint |
| Non-English alignment gap (no off-the-shelf Twi aligner) | Med | Med | Rule-based Twi G2P (near-phonemic orthography) + MFA custom model; higher manual-QC budget for that subset; worst case the bootstrap set still contributes vowels/timbre under coarser labels |
| CPU-only users get slow renders | High | Med | DirectML covers most Windows GPUs; aggressive caching; honest system requirements; "render ahead" UX |
| Scope creep (SATB, ARA, macOS, marketplace…) | High | Med | §1 non-goals enforced; ideas parked in `BACKLOG.md` |
| Ecosystem/licensing terms change (JUCE, model repos) | Low | Med | License inventory re-verified at each phase gate |
| Solo-founder stall | Med | High | Phase DoDs are small and demoable; every phase ends with something Nene can *hear* |

## 13. Definition of Done — Master List

- **P0:** stock plugin builds + loads in Studio One; envs ready; repo live.
- **P1:** JSON→ONNX→WAV 3-part render passes Nene's ear test.
- **P2:** 7 commercial-clean voice packs pass the audition score.
- **P3:** full chorus authored + stems exported from the standalone; perf gates met.
- **P4:** pluginval-clean; 3-DAW workflow verified.
- **P5:** MULTITUDE blind A/B target met; CPU gate met.
- **P6:** beta exit criteria met; signed installer; v1.0 tagged.

## 14. Appendix A — Recording Session Checklist (print for each session)

**Before:** agreement countersigned · room treated & noise-checked (HVAC off) · 48 kHz/24-bit dry chain verified · session folder + `session_log.csv` created · water for the singer · keys chosen to the singer's comfortable range.
**Blocks (with 5-min breaks):** ① vowels A/E/I/O/U sustained, chromatic, straight-tone then vibrato (25 min) ② scales/arpeggios, solfège + vowels, pp and ff (20 min) ③ PD songs ×12–20, varied keys/tempos, legato + detached takes (60–75 min) ④ dynamics verses pp/ff (10 min) ⑤ relaxed congregational-style singalong (5–10 min).
**After:** verbal-slate audit · copy raw to two locations · log usable-minutes estimate · note retake needs · thank-you + payment same week.

## 15. Appendix B — Immediate Next Actions (this week)

1. `[LOCAL PC]` Phase 0 steps 1–3 (toolchain + envs).
2. `[GITHUB]` Create the repo, commit this brief, write `CLAUDE.md`.
3. `[LEGAL]` Send the singer-agreement outline **and the retroactive addendum** (§7·2A, §7·2B) to an attorney.
4. `[LOCAL PC]` Inventory the three songs' sessions: pull raw takes, log singers, languages, and rough usable minutes (§7·2B step 1).
5. `[STUDIO]` Shortlist top-up singers from your network for the remaining voices; hold session dates.
6. `[LOCAL PC]` Start Phase 1 step 1 with Claude Code: clone DiffSinger + OpenUtau, first test render.

*— End of brief. Claude Code: begin at §15, report at each Definition of Done.*
