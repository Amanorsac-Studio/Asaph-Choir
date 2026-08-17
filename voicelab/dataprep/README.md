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
