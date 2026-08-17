# Render service (Phase 3 step 4)

Owns the background pipeline: dirty-phrase queue → G2P → theory engine →
phrase compiler → ONNX Runtime (variance → acoustic → vocoder) → ensemble /
MULTITUDE processing → disk+RAM cache → lock-free publish to the audio thread.

Reference behavior lives in `voicelab/render_cli.py`; this directory ports it
against ONNX Runtime (DirectML EP with CPU fallback) once Phase 1's exported
voice pack exists. Cache key definition: PROJECT_BRIEF.md §5.2.

Planned files:
- `RenderService.{h,cpp}` — worker pool, priority queue (most-recent-edit first)
- `PhraseCompiler.{h,cpp}` — notes+lyrics+params → model inputs
- `OnnxSessionPool.{h,cpp}` — per-voice session management, EP selection
- `RenderCache.{h,cpp}` — hash-keyed disk + LRU RAM cache
