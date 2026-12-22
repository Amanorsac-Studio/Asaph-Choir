# Security: AMS-SEC-001 release gate

Checked 2026-12-22 on the prototype. Repeat before any public release.

| Rule | Result | Evidence |
|---|---|---|
| SEC-1 Validate input | Pass | Projects, DAW sessions and messages are checked twice (`ui/src/model/project.ts`, `engine-core/src/score.cpp`): known fields only, ranges, length caps, 8 MB limit. Tested with junk, oversized and deeply nested input |
| SEC-2 Parameterised queries | Not applicable | No database |
| SEC-3 Escape output | Pass | React text only, no banned patterns, strict content policy in the app. `<script>alert(1)</script>` in the words and `<img onerror>` in the title did not run |
| SEC-4 Lock the database | Not applicable | No database |
| SEC-5 Consent before tracking | Pass | No analytics, cookies or network calls in the app |
| SEC-6 Legal documents | **Not done** | Terms, privacy and cookie pages needed before sale. No accounts exist, so no account deletion yet |
| SEC-7 Secrets | Pass | Pattern search found none; the app needs none |
| Dependency audit | Pass | `npm audit`: 0 vulnerabilities. CI fails on high or critical |
| Signed installer | **Not done** | Builds are unsigned. Code-signing certificate needed before release |

## Before release
- [ ] Legal pages live and linked in the app (SEC-6)
- [ ] Windows build and installer signed
- [ ] Licence check uses a public key only
- [ ] Windows pluginval pass (prototype passed 2026-12-22) at strictness 10 on the release build
- [ ] This table re-checked
