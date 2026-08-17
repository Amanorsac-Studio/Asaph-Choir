# Asaph Choir — build & test commands

## Python (voicelab — reference implementation)
```
pip install -r voicelab/requirements.txt
python -m pytest voicelab/tests -q            # theory / g2p / autovoice tests
python voicelab/render_cli.py corpus/examples/amazing_grace_sat.json out.wav   # stub-synth SAT render
python voicelab/autovoice_proto.py corpus/examples/melody_chords.json          # melody+chords -> SAT JSON
python corpus/coverage_report.py corpus/repertoire.md                          # phoneme coverage
```

## C++ (theory + DSP engines — pure libs, no JUCE needed)
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## C++ plugin (Windows, requires JUCE — Phase 3+)
```
cmake -B build-plugin -DASAPH_BUILD_PLUGIN=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-plugin --config Release
# Validate (Phase 4+): tools/run_pluginval.ps1
```

## UI (React piano roll)
```
cd ui && npm install && npm test && npm run dev
```

## Fixture regeneration
The C++ theory tests consume fixtures generated from the Python reference:
```
python voicelab/export/make_fixtures.py    # regenerates engine-theory/tests/fixtures_generated.h
```
Never hand-edit `fixtures_generated.h`. Python is the source of truth for Auto-Voice behavior.

## Rules
- PROJECT_BRIEF.md §3 working agreement applies to every session.
- Real-time audio rules are law: no allocation, locks, file I/O, or logging on the audio thread.
- Any third-party asset (weights, voicebanks, datasets) gets a row in `legal/license_inventory.md` BEFORE it is used.
- New ideas outside §1 scope go to `BACKLOG.md`, not into code.
