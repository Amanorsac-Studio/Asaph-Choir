// Shell for the piano-roll editor (Phase 3 step 2). Rendered inside the JUCE
// WebView; talks to C++ through the JSON bridge (plugin/src/bridge/README.md).
import { useState } from "react";
import { PianoRoll } from "./components/PianoRoll";
import { PART_COLORS, type Note, type PartName } from "./model/notes";

export default function App() {
  const [activePart, setActivePart] = useState<PartName>("S");
  const [parts, setParts] = useState<Record<PartName, Note[]>>({
    S: [],
    A: [],
    T: [],
    B: [],
  });

  return (
    <div style={{ fontFamily: "system-ui", height: "100vh", display: "flex", flexDirection: "column" }}>
      <header style={{ display: "flex", gap: 8, padding: 8, alignItems: "center" }}>
        <strong>Asaph Choir</strong>
        {(Object.keys(parts) as PartName[]).map((p) => (
          <button
            key={p}
            onClick={() => setActivePart(p)}
            style={{
              background: activePart === p ? PART_COLORS[p] : "#eee",
              color: activePart === p ? "#fff" : "#333",
              border: "none",
              borderRadius: 4,
              padding: "4px 12px",
              cursor: "pointer",
            }}
          >
            {p}
          </button>
        ))}
      </header>
      <PianoRoll
        part={activePart}
        notes={parts[activePart]}
        onChange={(notes) => setParts({ ...parts, [activePart]: notes })}
      />
    </div>
  );
}
