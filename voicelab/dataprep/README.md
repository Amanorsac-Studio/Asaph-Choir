# Data prep (Phase 2E — `[LOCAL PC]`)

Raw session tape -> DiffSinger dataset:

1. **Edit** to clean phrases (2–15 s), trim silence, cut mistakes; loudness-
   normalize without limiting.
2. **Transcribe** per phrase: `phrase_0001.wav` + `phrase_0001.txt`, one
   language tag per file set (`en` / `twi`).
3. **Align**: English via SOFA; Twi/other via rule G2P (`asaphlab/g2p/twi.py`)
   + Montreal Forced Aligner custom model. Manual QC in vLabeler: ~10–15% of
   English labels, ~25–40% of Twi labels, worst-confidence first.
4. **QC**: `python voicelab/dataprep/qc_report.py <phrase_dir> --language en -o qc.md`
   — flags clipping, low SNR, duration outliers, missing transcripts; logs
   usable minutes for `corpus/session_log.csv`.
5. **Assemble** DiffSinger format via MakeDiffSinger-style scripts (added when
   the fork is pinned in Phase 1).

## Cutting long takes into phrases
Tracks of one song share a timeline, so the words are labelled once and reused for every singer:
```
python voicelab/dataprep/phrases.py labels.tsv out_dir S1=track.wav S2=track2.wav
```
`labels.tsv` rows: start, end, `en`/`twi`, words (tab separated). Reads 16/24-bit and 32-bit float WAV.
Every kept and skipped phrase is listed in `out_dir/manifest.tsv`. Keep recordings, lyrics and labels
outside this repository: it is public.

## From phrases to a training set
1. Time every sound with Montreal Forced Aligner (conda-forge) and its `english_us_arpa` model (CC BY 4.0). Its
   vowels need stress marks, so the dictionary lists `AH1` and so on. Put the folders before the options, or it
   reads `100` in `--beam 100` as a folder:
   `mfa align corpus dict.txt english_us_arpa.zip textgrids --config_path cfg.yaml --clean`
   Do not train an aligner from nothing on our songs: with this little material it learned to count held notes
   as silence (36% of all singing).
2. `python voicelab/dataprep/check_timing.py phrases textgrids bad.txt` lists the phrases with impossible timing
   and stops when the aligner itself is wrong.
3. `python voicelab/dataprep/ds_dataset.py phrases textgrids singers.tsv out_dir --skip bad.txt`

4. `python voicelab/dataprep/notes.py out_dir` adds the sung notes and removes phrases where a second singer
   leaks into the microphone. Needs praat-parselmouth. Then see `voicelab/training/README.md`.

`singers.tsv` says which person sings each track. Unlisted tracks are left out on purpose.
