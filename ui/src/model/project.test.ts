import { describe, expect, it } from "vitest";
import { encodeWav, fileName, zip } from "../engine/files";
import { settle, type Note } from "./notes";
import { demoProject, historyReducer, readProject, songBeats, startHistory } from "./project";

const n = (id: string, start: number, duration: number, pitch = 60): Note => ({ id, start, duration, pitch });

describe("settle", () => {
  it("trims neighbours on both sides instead of deleting them", () => {
    const out = settle([n("a", 0, 2), n("x", 1, 2), n("b", 2, 2)], new Set(["x"]));
    expect(out.map((o) => [o.id, o.start, o.duration])).toEqual([["a", 0, 1], ["x", 1, 2], ["b", 3, 1]]);
  });
  it("removes covered notes and never leaves overlaps", () => {
    const out = settle([n("a", 1, 1), n("x", 0, 4), n("y", 3, 2)], new Set(["x", "y"]));
    expect(out.map((o) => [o.id, o.start, o.duration])).toEqual([["x", 0, 3], ["y", 3, 2]]);
  });
});

describe("readProject", () => {
  it("rejects things that are not projects", () => {
    for (const bad of [null, [], "x", {}, { version: 2 }, { version: 1, key: { tonic: "H" } }]) expect(() => readProject(bad)).toThrow();
  });
  it("clamps numbers, caps text, drops unknown fields and bad chords", () => {
    const p = readProject({
      version: 1, title: "x".repeat(999), tempo_bpm: 1e9, evil: "<script>", key: { tonic: "G", mode: "nope" },
      chords: [{ start: 0, symbol: "<img src=x>" }, { start: 1, symbol: "Gm7" }],
      parts: { S: { section_size: 99, notes: [{ start: 0, duration: 2, pitch: 999, phonemes: ["<b>", "AH"] }, { start: 1, duration: 1, pitch: 60 }] } },
    });
    expect(p.title).toHaveLength(120);
    expect(p.tempo_bpm).toBe(240);
    expect(p.key.mode).toBe("major");
    expect(p.chords.map((c) => c.symbol)).toEqual(["Gm7"]);
    expect("evil" in p).toBe(false);
    expect(p.parts.S.section_size).toBe(16);
    expect(p.parts.S.notes[0]).toMatchObject({ pitch: 84, duration: 1, phonemes: ["AH"] });
  });
  it("round-trips the demo", () => {
    const d = demoProject();
    expect(readProject(JSON.parse(JSON.stringify(d)))).toEqual(d);
    expect(songBeats(d) % d.beats_per_bar).toBe(0);
  });
});

describe("history", () => {
  const title = (t: string, tag?: string, at = 0) => ({ type: "edit" as const, change: (p: ReturnType<typeof demoProject>) => ({ ...p, title: t }), tag, at });
  it("undoes, redoes and merges one drag into one step", () => {
    let h = startHistory(demoProject());
    h = historyReducer(h, title("a", "t", 5000));
    h = historyReducer(h, title("b", "t", 5100));
    h = historyReducer(h, title("c"));
    h = historyReducer(h, { type: "undo" });
    expect(h.now.title).toBe("b");
    h = historyReducer(h, { type: "undo" });
    expect(h.now.title).toBe("Amazing Grace");
    h = historyReducer(h, { type: "redo" });
    expect(h.now.title).toBe("b");
  });
});

describe("export files", () => {
  it("writes 24-bit stereo WAV", () => {
    const w = encodeWav(Float32Array.of(1, -1), Float32Array.of(0, 2), 48000), v = new DataView(w.buffer);
    expect(w.length).toBe(56);
    expect([v.getUint16(34, true), v.getUint32(24, true)]).toEqual([24, 48000]);
    expect([...w.slice(44, 47)]).toEqual([255, 255, 127]);
  });
  it("makes a safe file name", () => expect(fileName("../a<b>:c", ".zip")).toBe("abc.zip"));
  it("makes a zip", async () => expect((await zip([{ name: "a", data: new Uint8Array(3) }]).arrayBuffer()).byteLength).toBe(30 + 1 + 3 + 46 + 1 + 22));
});
