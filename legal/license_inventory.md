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
| CMUdict | lexicon | BSD-2-Clause style (read 2026-12-22, copy in `data/lexicon/CMUDICT_LICENSE`) | ✅ | yes (data) | the copyright notice must ship in the installer / About screen |
| nlohmann/json 3.11.3 | C++ library | MIT (copy in `third_party/nlohmann/LICENSE.MIT`) | ✅ | yes (compiled in) | notice must ship |
| Microsoft WebView2 SDK 1.0.2903.40 | Windows build dependency | BSD-3-Clause style per NuGet package (re-verify at release) | ✅ pending release check | loader is linked in | shows the editor inside the plugin; the runtime itself is part of Windows 11 |
| Emscripten 3.1.74 | compiler | MIT / NCSA | ✅ | no (browser preview only) | builds the browser prototype |
| pluginval | test tool | GPL-3.0 | ✅ as a tool | **never** | run in CI only; not linked or distributed |
| Inno Setup 6 | installer builder (CI) | Inno Setup License | ✅ free to use, commercial included; publisher asks commercial users to buy a licence, decide before launch | setup stub only | Notice kept inside the installer program |
| faster-whisper + Whisper base.en / small.en weights | speech recognition (analysis tool) | MIT (code and OpenAI weights) | ✅ as a tool | **never** | drafts lyrics and phrase times from the owner's recordings; output is checked by hand |
| Resemblyzer 0.1.x incl. bundled speaker-encoder weights | voice matching (analysis tool) | Apache-2.0 (licence file in the package read 2026-12-22) | ✅ as a tool | **never** | only tells which tracks sound like the same person; nothing from it goes into a voice |
| Crowd/room ambience beds (TBD) | audio | — | — | — | §7·5.4: consented recording, licensed library, or synthesized |

## Own assets (clean chain)
| Asset | Basis |
|---|---|
| Singer recordings (sessions) | §2A Voice Model License & Recording Agreement, countersigned before recording |
| Bootstrap stems (3 produced songs) | Nene stated on 2026-12-22 that they hold full permission. Cleared for preparation and training on that basis. No written permission is on file yet: §2B asks for one naming AI training and commercial synthesis, needed before a voice made from these stems is sold |
| Trained voice models | derived from the above under explicit training + commercial-synthesis grant |
