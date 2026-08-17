# Voice packs

Built model bundles (~100–300 MB each) — distributed as release assets, not
committed. Layout per pack:

```
voicepacks/<pack-id>/
├── manifest.json
├── variance.onnx
├── acoustic.onnx
└── vocoder.onnx        # commercial-clean only (§7·2F)
```

`manifest.json` schema:
```json
{
  "id": "soprano-v1-adjoa",
  "name": "Soprano V1 'Adjoa'",
  "part": "S",
  "range": {"low": "A3", "high": "F5"},
  "license_id": "AGR-2026-001",
  "engine_version": 1,
  "model_hashes": {"variance": "sha256:...", "acoustic": "sha256:...", "vocoder": "sha256:..."},
  "languages": ["en", "twi"]
}
```

`license_id` must match a countersigned agreement row in `legal/` and a
commercial-OK chain in `legal/license_inventory.md`.
