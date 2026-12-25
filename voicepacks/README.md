# Voice packs

A voice pack is one file, `<name>.asaphvoices` (about 270 MB), holding every singer and the five
models that make them sing. It is never committed: the singers are real people and this repository
is public (`.gitignore` blocks it).

Making one, from trained models:
```
python voicelab/export/export_models.py DIFFSINGER_DIR ACOUSTIC_EXP VARIANCE_EXP MODELS_DIR
python voicelab/export/make_voice_pack.py MODELS_DIR parts.json "Asaph Voices 2.asaphvoices"
```
The last step is our own light vocoder: before packing, replace `MODELS_DIR/vocoder.onnx` with the one from
`python voicelab/training/small_vocoder.py export CHECKPOINT MODELS_DIR/vocoder.onnx`. It needs no graphics
card, and `"steps": 10` in `parts.json` halves the work before it.
`parts.json` says who sings which part, lead singer first; the format is at the top of
`make_voice_pack.py`, and the reader is `engine-core/src/singers.cpp`.

Where the app looks:
- Windows: `C:\Program Files\Aquarii Audio\Asaph Choir\Voices`. The installer copies any
  `.asaphvoices` file lying next to it, or in an `Asaph Voices` folder next to it. The last name in the alphabet wins if there are several.
- Linux checks: the folder in `ASAPH_VOICES`, which also needs `libonnxruntime.so` 1.24.4.

Without a pack the app sings with the placeholder ("Practice voice"). Finished takes are kept in the
user's local app data under `Aquarii Audio/Asaph Choir/Takes`, up to 2 GB.

Before a pack is sold, every singer in it needs a countersigned agreement in `legal/`.
