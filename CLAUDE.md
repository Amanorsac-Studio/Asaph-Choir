# Asaph Choir — build & test commands

## Python (voicelab — reference implementation)
```
pip install -r voicelab/requirements.txt
python -m pytest voicelab/tests -q            # theory / g2p / autovoice tests
python voicelab/render_cli.py corpus/examples/amazing_grace_sat.json out.wav   # stub-synth SAT render
python voicelab/autovoice_proto.py corpus/examples/melody_chords.json          # melody+chords -> SAT JSON
python corpus/coverage_report.py corpus/repertoire.md                          # phoneme coverage
python voicelab/dataprep/phrases.py labels.tsv out_dir S1=track.wav ...        # cut vocals into labelled phrases (keep outside the repo)
python voicelab/dataprep/check_timing.py phrases_dir textgrid_dir skip.txt        # find phrases with impossible timing
python voicelab/dataprep/ds_dataset.py phrases_dir textgrid_dir singers.tsv out_dir # timed phrases -> DiffSinger data set (keep outside the repo)
python voicelab/dataprep/notes.py dataset_dir                                  # add sung notes, drop phrases with two voices
voicelab/training/train.sh WORK_DIR DATASET_DIR RUN_NAME                       # whole training run (graphics card needed)
python voicelab/training/small_vocoder.py                                     # our own light vocoder: pack, teach, train, export
```

## C++ engines (no JUCE needed)
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/asaph-render ui/src/demo.json out.wav [--autovoice gospel|smooth] [--stems DIR] [--crowd] [--voices DIR]
```
Under AddressSanitizer set `ASAN_OPTIONS=alloc_dealloc_mismatch=0` (test_core counts allocations).

## Plugin + Standalone (Windows, or Linux for checks)
The editor bundle is embedded, so build it first.
```
cd ui && npm ci && npm run build && cd ..
cmake -B build-plugin -DASAPH_BUILD_PLUGIN=ON            # add -DASAPH_JUCE_DIR=path to skip the JUCE download
cmake --build build-plugin --config Release
ctest --test-dir build-plugin -C Release                 # includes a simulated DAW (plugin/tests/host_test.cpp)
tools/run_pluginval.ps1                                  # strictness 10; required before calling plugin work done
```
Windows also needs the WebView2 SDK: see the `plugin-windows` job in `.github/workflows/ci.yml`.

## Real singers
```
python voicelab/export/export_models.py DIFFSINGER_DIR ACOUSTIC_EXP VARIANCE_EXP OUT_DIR   # trained models -> ONNX (torch 2.5)
python voicelab/export/make_voice_pack.py MODELS_DIR parts.json OUT.asaphvoices            # one file for the app; keep outside the repo
python voicelab/export/make_test_pack.py engine-core/tests/data/test.asaphvoices           # the tiny humming pack the builds test with
```
`--voices DIR` needs a `.asaphvoices` file and ONNX Runtime 1.24.4 in DIR; `ASAPH_TAKES=DIR` keeps finished takes. See `voicepacks/README.md`.

## Editor (React)
```
tools/build_wasm.sh                                      # engine for the browser, once per engine change (emsdk 3.1.74)
cd ui && npm ci && npm test && npm run dev
```

## Generated files (never hand-edit)
```
python voicelab/export/make_fixtures.py                  # harmony and word fixtures for the C++ tests
python voicelab/export/build_lexicon.py cmudict.dict     # data/lexicon/en_lexicon.txt
python corpus/examples/make_demo.py                      # ui/src/demo.json
node docs/amanorsac/make_pdf.cjs                         # one-page brief, from brief.html
```
Python is the source of truth for Auto-Voice and word handling. Change a render's sound -> bump `kEngineVersion`.

## Architecture notes
- The editor owns the project and undo history and sends the whole project to C++, which validates it
  (`engine-core/src/score.cpp`). This replaces the brief's "C++ owns undo".
- Tempo: `engine-core/src/tempo.h`. A DAW never reveals its tempo track ahead of the playhead, so `TempoFollower`
  learns it during playback; it is saved in the DAW session as `host_tempo`, never in `.asaph` files. The audio thread
  places audio by beat, with the tempo map that travels inside each `Timeline`. The same maths lives in
  `ui/src/model/tempo.ts` and `voicelab/asaphlab/score.py`; tests in all three share one table of numbers.
- Singers: `engine-core/src/singers.cpp` loads ONNX Runtime at run time, so every build works without it and falls back to
  `voice.cpp`. One phrase at a time; edits raise a stop flag. Only the old BigVGAN vocoder (format 1 packs) runs on the graphics card; format 2 packs carry our own light one, fed the pitch as pulses.
  `RenderService` has one lead per part sing the whole song first (`heard`), then the full sections (`ready`).
- Messages: `ui/src/engine/juce.ts` <-> `plugin/src/PluginEditor.cpp`, event name `asaph`.
- The browser preview uses the same C++ through WebAssembly (`ui/src/engine/browser.ts`).

## Rules
- PROJECT_BRIEF.md §3 working agreement applies to every session.
- Real-time audio rules are law: no allocation, locks, file I/O, or logging on the audio thread.
- Any third-party asset (weights, voicebanks, datasets) gets a row in `legal/license_inventory.md` BEFORE it is used.
- New ideas outside §1 scope go to `BACKLOG.md`, not into code.
