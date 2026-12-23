# Training pipeline (Phase 2F — `[CLOUD GPU]`)

Per-voice DiffSinger training on a rented 24 GB-class GPU (RunPod / Lambda /
Vast). Budget ≈ 6–24 GPU-hours per voice; total program $150–600.

## Flow per voice
1. Dataset from `voicelab/dataprep/` (SOFA-aligned English + MFA-aligned Twi,
   unified inventory labels) in DiffSinger format.
2. Config = `base.yaml` + `voices/<name>.yaml` overrides.
3. Train **variance** model (pitch, duration, energy, breathiness), then
   **acoustic** model. Checkpoint every N steps.
4. At each checkpoint, render the fixed **audition score**
   (`corpus/examples/amazing_grace_sat.json`) — Nene A/Bs by ear, not loss curves.
5. Export ONNX (`voicelab/export/`), verify PyTorch↔ONNX parity, smoke-test in
   OpenUtau, package as a voice pack (see `voicepacks/README.md`).

## Vocoder (flagged risk — §7·2F)
The common community NSF-HiFiGAN checkpoint is **non-commercial: it must not
ship**. Path A (default): train/fine-tune our own on permissively-licensed
speech corpora (verify current VCTK / LibriTTS terms) + our singing data.
Path B: adopt a verified permissive vocoder if one exists at build time.
Record the decision in `legal/license_inventory.md` before export.

`base.yaml` holds the shared settings. It has not been run yet: pin the DiffSinger commit (and record it in
the licence inventory) on the first training run.
