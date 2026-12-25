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

## Running it
```
voicelab/training/train.sh WORK_DIR DATASET_DIR RUN_NAME
```
Does everything: installs DiffSinger at a pinned commit and the BigVGAN voice engine, builds the settings
(`make_run.py`), trains the timing-and-pitch model and then the sound model, and sings Amazing Grace with every
voice (`score_to_ds.py`). Run it again after an interruption and it carries on from the last checkpoint. `STEP`
runs one part; the other settings are listed at the top of the script.

All voices share one model (`base.yaml`, `variance_base.yaml`), each singer labelled, so small voices borrow from
the others. Singers with under 3 minutes sit out. Judge by ear at 40,000 steps before paying for 100,000.

**Size of the job** (24 singers, 230 min, 7,879 phrases with augmentation): about 17 TFLOP per step for the sound
model and 3 for timing and pitch.

Measured on a rented RTX 4090 at $0.89 an hour (2026-12-23/24, 24 singer labels, 230 minutes):
- Sound model: 4 to 6.5 steps a second. Steps 40,000 to 100,000 took about 2 h 45 min, set-up and test singing included.
- Timing and pitch model: its test score was flat from step 4,000; stopped at 40,000.
- Cost: about $2.45 to the first listen and $2.41 for the rest, about $5 in all.
- 40,000 against 100,000 steps: tuning equally good, sudden clicks 0.83 to 0.60 a second, roughness (shimmer) 4.7% to 4.5%.
  A small gain, so better recordings or our own vocoder should help more than extra steps.

Keep the training data on the local disk, not a network disk: reading it over the network slows training down.
