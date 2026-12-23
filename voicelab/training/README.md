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
model and 3 for timing and pitch. On a 24 GB-class card that suggests 7-13 hours to the first listen and 17-33 for
the full run. This is an estimate: time the first 500 steps on the rented machine and work out the real figure.

Rehearsed on a processor only (2026-12-23): all steps, resume and playback work. Not yet run on a graphics card.
