# License inventory (PROJECT_BRIEF.md §10.5 — nothing ships without a "commercial OK" row)

Every third-party asset gets a row BEFORE first use. ML Engineer re-verifies at
each phase gate; Nene signs off before release builds.

| Asset | Type | License | Commercial OK? | Ships? | Notes |
|---|---|---|---|---|---|
| JUCE 8 | framework | JUCE license (tiered) | ⚠ verify tier vs revenue at Phase 6 | yes (linked) | GPL/commercial dual; check revenue threshold before launch |
| ONNX Runtime 1.24.4 (DirectML build) | runtime + headers | MIT (package LICENSE read 2026-12-24, copy in `third_party/onnxruntime/LICENSE`) | ✅ | yes (`onnxruntime.dll`, installed in `Voices/`) | its third-party notices ship beside it |
| Microsoft DirectML 1.15.4 | runs the voices on the graphics card | Microsoft Software License Terms (read 2026-12-24) | ✅ section 1a allows distribution inside applications for Windows | yes (`DirectML.dll`, Windows only) | proprietary, not open source: never offer it on its own, keep its notices; ships with its licence |
| Asaph Voices 1 (24 trained singers) | voice pack | our own, trained on the owner's recordings | ⚠ written consent of every singer needed before any sale | separately, never in this repository | real people: labels only, no names |
| `engine-core/tests/data/test.asaphvoices` | test data | our own (made by `make_test_pack.py`) | ✅ | no | a hum, nobody's voice |
| React / Vite / Vitest | UI tooling | MIT | ✅ | build-time only | |
| numpy / pytest | Python tooling | BSD/MIT | ✅ | no (dev only) | |
| openvpi DiffSinger | training code | Apache-2.0 (LICENSE read 2026-12-22) | ✅ | no (training only; exported models are ours) | README forbids generating anyone's voice without their consent: keep the written permissions on file. Pinned commit `17d8140` (2026-11-19), checked end to end 2026-12-23. Its community pretrained files are separate and NOT cleared |
| praat-parselmouth 0.4.3 | pitch measuring tool | GPL-3.0-or-later (package metadata read 2026-12-23) | ✅ as a tool | **never** | used only while preparing and training; must not be bundled or linked into the app |
| PyTorch, torchaudio, lightning, librosa, pyworld, huggingface_hub | training tools | BSD / Apache-2.0 / ISC / MIT (package metadata read 2026-12-23; pyworld's own licence file to be read before release) | ✅ | no (training only) | installed on the training machine by `voicelab/training/train.sh` |
| OpenUtau | test harness | MIT (verify) | pending verification | no | smoke-testing voice packs only |
| Community test voicebank (TBD) | voicebank | **NONCOMMERCIAL-TEST-ONLY** | ❌ | **never** | delete before release builds (§10.4) |
| NSF-HiFiGAN community checkpoint | vocoder weights | **typically non-commercial** | ❌ | **never** | KNOWN TRAP (§7·2F): train/fine-tune our own (Path A) or verified-permissive alternative (Path B) |
| NVIDIA BigVGAN v2 code + `bigvgan_v2_44khz_128band_512x` weights | vocoder | MIT for code and weights (LICENSE and Hugging Face model card read 2026-12-22) | ✅ by licence | yes (converted weights inside the voice pack) | Path B, replaces the NSF-HiFiGAN trap. NVIDIA lists training data only as "Large-scale Compilation". Large (122M parameters): about 2.7 times slower than real time on 4 slow processor cores (measured 2026-12-24), so it wants a graphics card. Notice ships |
| Our own light vocoder (`voicelab/training/small_vocoder.py`) | vocoder weights | ours: own code, trained from scratch on our own recordings, plus audio BigVGAN (MIT) made from our own models | ✅ | yes (inside the voice pack, once approved) | No third-party weights inside. Same consent rules as the trained singers |
| openvpi SingingVocoders | vocoder training code | MIT (read 2026-12-22) | ✅ code only | no | its released weights are CC BY-NC-SA: never use |
| openvpi "vocoders" repo | vocoder weights / code | AGPL-3.0 LICENSE, weights non-commercial | ❌ | **never** | same trap as NSF-HiFiGAN |
| SOFA | word-to-sound aligner code | MIT (read 2026-12-22) | ✅ code | no (training only) | each pretrained aligner model needs its own check before use |
| Montreal Forced Aligner | aligner code | MIT-style (read 2026-12-22) | ✅ code | no (training only) | for English and Twi; installed from conda-forge for training work, never shipped |
| MFA `english_us_arpa` acoustic model v3.0.0 | pretrained aligner model | CC BY 4.0 (LICENSE and model card read 2026-12-23) | ✅ with credit | **never** | starting point for timing the English recordings: training only on our own songs failed (held notes were counted as silence). Used only to time sounds, never part of a voice. Credit: McAuliffe & Sonderegger, 2024 |
| MakeDiffSinger / dataset-tools | dataset scripts | BSD-3-Clause / Apache-2.0 (read 2026-12-22) | ✅ | no (training only) | |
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
