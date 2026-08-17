# WebView JSON bridge (Phase 3 step 1)

JUCE 8 `WebBrowserComponent` hosts the React UI in `ui/`. Message bus:
UI intent → C++ controller → state diff → UI.

Message envelope (both directions):
```json
{ "type": "note.add" | "note.edit" | "autovoice.run" | "state.diff" | ...,
  "requestId": 123,
  "payload": { } }
```

Rules:
- The C++ controller owns the project model and undo stack (command pattern);
  the UI is a mirror, never the source of truth.
- All bridge traffic happens on the message thread.
- Payload schema for notes/chords matches `voicelab/asaphlab/score.py`.
