# Asaph Choir

A local AI choir instrument plugin (VST3 + Standalone, Windows-first) by
Aquarii Audio. Gospel SAT voicing, trained neural singing voices, and
Congregation Mode (MULTITUDE). Full vision and build plan: [PROJECT_BRIEF.md](PROJECT_BRIEF.md).

## Status

| Area | State |
|---|---|
| Theory engine (key/scale, chords, Auto-Voice) | ✅ Python reference + C++ port, fixture-validated |
| G2P (unified EN+Twi inventory, distribution) | ✅ implemented + tested |
| Proof-of-sound pipeline (score → SAT → WAV) | ✅ working with stub synth (`voicelab/render_cli.py`) |
| Ensemble + MULTITUDE DSP engines (C++) | ✅ implemented + tested |
| Data tooling (QC report, coverage report, fixtures) | ✅ working |
| Piano-roll UI (React) | 🚧 model + basic editor scaffold |
| JUCE plugin shell | 🚧 scaffold (builds with `-DASAPH_BUILD_PLUGIN=ON` + JUCE) |
| Trained voices | ⏳ waiting on recordings + signed agreements (**NENE_TODO.md**) |

## Quick start

```bash
pip install -r voicelab/requirements.txt
python -m pytest voicelab/tests -q                       # 40 tests
cmake -B build && cmake --build build -j && ctest --test-dir build
cd ui && npm install && npm test

# Hear the pipeline (stub voices):
python voicelab/render_cli.py corpus/examples/amazing_grace_sat.json out.wav --autovoice gospel
```

Build/test commands and conventions: [CLAUDE.md](CLAUDE.md).
Your (human) next actions: **[NENE_TODO.md](NENE_TODO.md)**.
