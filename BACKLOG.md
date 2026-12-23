# BACKLOG — ideas parked outside v1 scope (PROJECT_BRIEF.md §1 non-goals enforced)

- macOS / AU build
- AAX / Pro Tools
- ARA integration
- Cloud rendering service (HarmonieMD server-side path)
- Voice pack marketplace
- Full SATB default (Bass ships only if a strong candidate singer exists)
- Twi/Akan lyric input UI (v1.x fast-follow — phoneme inventory already supports it)
- Real-time neural synthesis on the audio thread
- On-disk render cache
- Per-region language tags and velocity editing in the piano roll
- "Follow harmony" percentage for the congregation
- "Studio Bleed" amount: mix each voice quietly, slightly late and duller, into the other singers' microphones, plus a shared room. Made from clean voices, never by training on leaky ones. The leaky Deeper / New Wine takes are the reference: measure their bleed level, delay and tone
- **Sing-to-choir** (requested by Nene 2026-12-23; first after the trained voices work in the app): drop in a dry solo vocal plus its lyrics, get an editable melody with words and timing, then Auto-Voice and the choir as usual. Starting points: note finding in `voicelab/dataprep/notes.py`, word timing by the aligner used for the data set. To settle: both must run on the user's computer with licences that allow selling (parselmouth is GPL and cannot ship), wrong notes must be easy to fix, tempo from the project or the take
