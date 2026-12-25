# Asaph Choir

A local AI choir instrument plugin (VST3 + Standalone, Windows-first) by
Aquarii Audio. Gospel SAT voicing, trained neural singing voices, and
Congregation Mode (MULTITUDE). Full vision and build plan: [PROJECT_BRIEF.md](PROJECT_BRIEF.md).

## Status

Working prototype. The singers are a **placeholder synthesiser**, not trained voices.

| Area | State |
|---|---|
| Harmony engine (keys, chords, Auto-Voice) | Works. Python reference and C++ port, locked by fixtures |
| Words (125k English words, Twi beta) | Works. Python and C++ locked by fixtures |
| Choir sections and Congregation Mode | Works. All seven crowd controls change the sound |
| Phrase rendering, cache, playback, stem export | Works (memory cache only; no disk cache yet) |
| Editor | Works in the browser, the app and the plugin |
| VST3 + Standalone | Builds and passes pluginval 10 on Windows and Linux in CI. One-click installer. **Nene confirmed it works in their DAW on 2026-12-22**; sync, separate outputs and session reload not yet confirmed one by one |
| Tempo changes inside a song | Works. Tempo track in the app and browser; in a DAW the plugin learns the tempo track as the song plays and saves it with the song (confirmed by Nene, 2026-12-22) |
| Trained voices | Waiting on recordings and signed agreements ([NENE_TODO.md](NENE_TODO.md)) |

## Layout

`engine-theory` harmony, `engine-dsp` choir and crowd, `engine-core` words, singing, rendering
and playback, `plugin` JUCE shell, `ui` editor, `voicelab` Python reference and data tools.

## Quick start

```bash
python -m pytest voicelab/tests -q
cmake -B build && cmake --build build -j && ctest --test-dir build
./build/asaph-render ui/src/demo.json out.wav --crowd    # hear the engine
cd ui && npm ci && npm test && npm run dev                # editor (needs tools/build_wasm.sh once)
```

Build/test commands and conventions: [CLAUDE.md](CLAUDE.md).
Your (human) next actions: **[NENE_TODO.md](NENE_TODO.md)**.
