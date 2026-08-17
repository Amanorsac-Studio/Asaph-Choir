# License inventory (PROJECT_BRIEF.md §10.5 — nothing ships without a "commercial OK" row)

Every third-party asset gets a row BEFORE first use. ML Engineer re-verifies at
each phase gate; Nene signs off before release builds.

| Asset | Type | License | Commercial OK? | Ships? | Notes |
|---|---|---|---|---|---|
| JUCE 8 | framework | JUCE license (tiered) | ⚠ verify tier vs revenue at Phase 6 | yes (linked) | GPL/commercial dual; check revenue threshold before launch |
| ONNX Runtime | runtime | MIT | ✅ | yes | vendor-neutral inference |
| React / Vite / Vitest | UI tooling | MIT | ✅ | build-time only | |
| numpy / pytest | Python tooling | BSD/MIT | ✅ | no (dev only) | |
| openvpi DiffSinger | training code | Apache-2.0 (verify at clone time) | pending verification | no (training only) | Phase 1 step 1 |
| OpenUtau | test harness | MIT (verify) | pending verification | no | smoke-testing voice packs only |
| Community test voicebank (TBD) | voicebank | **NONCOMMERCIAL-TEST-ONLY** | ❌ | **never** | delete before release builds (§10.4) |
| NSF-HiFiGAN community checkpoint | vocoder weights | **typically non-commercial** | ❌ | **never** | KNOWN TRAP (§7·2F): train/fine-tune our own (Path A) or verified-permissive alternative (Path B) |
| VCTK / LibriTTS (if used for vocoder) | speech corpus | CC-BY (verify current terms) | pending verification | no (training only) | attribution required |
| CMUdict (when adopted) | lexicon | BSD-like (verify) | pending verification | yes (data) | seed lexicon in-repo is original work |
| Crowd/room ambience beds (TBD) | audio | — | — | — | §7·5.4: consented recording, licensed library, or synthesized |

## Own assets (clean chain)
| Asset | Basis |
|---|---|
| Singer recordings (sessions) | §2A Voice Model License & Recording Agreement, countersigned before recording |
| Bootstrap stems (3 produced songs) | §2B retroactive addendum, countersigned before training |
| Trained voice models | derived from the above under explicit training + commercial-synthesis grant |
