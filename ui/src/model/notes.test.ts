import { describe, expect, it } from "vitest";
import {
  addNote,
  glueNotes,
  moveNote,
  outOfRange,
  snapToScale,
  splitNote,
  type Note,
} from "./notes";

const n = (id: string, start: number, duration: number, pitch: number): Note => ({
  id,
  start,
  duration,
  pitch,
});

describe("addNote", () => {
  it("keeps non-overlapping notes and sorts", () => {
    const out = addNote([n("a", 2, 1, 60)], n("b", 0, 1, 62));
    expect(out.map((x) => x.id)).toEqual(["b", "a"]);
  });

  it("trims a note the new one lands inside", () => {
    const out = addNote([n("a", 0, 4, 60)], n("b", 2, 2, 64));
    const a = out.find((x) => x.id === "a")!;
    expect(a.duration).toBe(2);
  });

  it("consumes fully covered notes", () => {
    const out = addNote([n("a", 1, 1, 60)], n("b", 0, 4, 60));
    expect(out.map((x) => x.id)).toEqual(["b"]);
  });

  it("rejects non-positive duration", () => {
    expect(() => addNote([], n("x", 0, 0, 60))).toThrow();
  });
});

describe("splitNote / glueNotes", () => {
  it("split creates a melisma tail and glue restores", () => {
    const split = splitNote([n("a", 0, 4, 67)], "a", 1.5);
    expect(split).toHaveLength(2);
    expect(split[1].melisma).toBe(true);
    expect(split[1].start).toBe(1.5);
    const glued = glueNotes(split, "a");
    expect(glued).toHaveLength(1);
    expect(glued[0].duration).toBe(4);
  });

  it("glue refuses different pitches", () => {
    const notes = [n("a", 0, 1, 60), n("b", 1, 1, 62)];
    expect(glueNotes(notes, "a")).toHaveLength(2);
  });

  it("split outside the note is a no-op", () => {
    expect(splitNote([n("a", 0, 2, 60)], "a", 5)).toHaveLength(1);
  });
});

describe("moveNote", () => {
  it("re-sorts after moving", () => {
    const out = moveNote([n("a", 0, 1, 60), n("b", 2, 1, 62)], "a", 5, 64);
    expect(out.map((x) => x.id)).toEqual(["b", "a"]);
    expect(out[1].pitch).toBe(64);
  });
});

describe("range + scale helpers", () => {
  it("flags out-of-range pitches per part", () => {
    expect(outOfRange("S", 56)).toBe(true);
    expect(outOfRange("S", 60)).toBe(false);
    expect(outOfRange("T", 68)).toBe(true);
  });

  it("snapToScale matches the theory engine's tie-downward rule", () => {
    expect(snapToScale(68, "G", "major")).toBe(67);
    expect(snapToScale(66, "G", "major")).toBe(66);
    expect(snapToScale(61, "C", "major")).toBe(60);
  });

  it("rejects unknown modes", () => {
    expect(() => snapToScale(60, "C", "phrygian")).toThrow();
  });
});
