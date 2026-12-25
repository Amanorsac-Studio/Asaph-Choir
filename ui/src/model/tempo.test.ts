import { describe, expect, it } from "vitest";
import { demoProject, readProject } from "./project";
import { TempoMap } from "./tempo";

describe("tempo map", () => {
  it("agrees with the engine", () => {                       // same numbers in engine-core/tests/test_core.cpp
    const m = new TempoMap(120, [{ start: 8, bpm: 120, glide: true }, { start: 4, bpm: 60 }]);
    for (const [beat, sec] of [[-2, -1], [4, 2], [5, 2.892574], [8, 4.772589], [10, 5.772589]]) {
      expect(m.seconds(beat)).toBeCloseTo(sec, 5);
      expect(m.beats(sec)).toBeCloseTo(beat, 4);
    }
    expect(m.bpm(6)).toBe(90);
  });
  it("cleans tempo changes from files", () => {
    const p = readProject({ version: 1, tempo_changes: [{ start: 8, bpm: 1e9 }, { start: 4, bpm: 60, glide: "yes", x: "<script>" }, { start: 4, bpm: 70 }, { start: 0, bpm: 90 }, { start: 5, bpm: "fast" }, null] });
    expect(p.tempo_changes).toEqual([{ start: 4, bpm: 70, glide: false }, { start: 8, bpm: 240, glide: false }]);
    expect(readProject({ version: 1, tempo_changes: "x" }).tempo_changes).toEqual([]);
    expect(demoProject().tempo_changes).toEqual([]);
  });
});
