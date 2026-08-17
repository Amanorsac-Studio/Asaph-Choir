// Pure note-editing model for the piano roll (PROJECT_BRIEF.md §2.1).
// No React, no DOM — unit-tested in isolation; components render this state.

export interface Note {
  id: string;
  start: number;      // beats
  duration: number;   // beats
  pitch: number;      // MIDI
  lyric?: string;
  phonemes?: string[];
  melisma?: boolean;
  velocity?: number;  // 0..1
}

export type PartName = "S" | "A" | "T" | "B";

export const PART_COLORS: Record<PartName, string> = {
  S: "#e05c5c",
  A: "#e0a04c",
  T: "#4c8fe0",
  B: "#5cb87a",
};

export const PART_RANGES: Record<PartName, [number, number]> = {
  S: [57, 77],  // A3–F5
  A: [53, 72],  // F3–C5
  T: [45, 67],  // A2–G4
  B: [40, 62],  // E2–D4
};

const EPS = 1e-9;

export function sortNotes(notes: Note[]): Note[] {
  return [...notes].sort((a, b) => a.start - b.start || a.pitch - b.pitch);
}

/** Insert a note, trimming/removing overlapping notes in the same lane. */
export function addNote(notes: Note[], note: Note): Note[] {
  if (note.duration <= 0) throw new Error("duration must be positive");
  const end = note.start + note.duration;
  const out: Note[] = [];
  for (const n of notes) {
    const nEnd = n.start + n.duration;
    if (nEnd <= note.start + EPS || n.start >= end - EPS) {
      out.push(n);
    } else if (n.start < note.start && nEnd > note.start) {
      out.push({ ...n, duration: note.start - n.start });
    }
    // fully-covered notes and right-overlaps are consumed by the new note
  }
  out.push(note);
  return sortNotes(out);
}

export function resizeNote(notes: Note[], id: string, newDuration: number): Note[] {
  if (newDuration <= 0) throw new Error("duration must be positive");
  return notes.map((n) => (n.id === id ? { ...n, duration: newDuration } : n));
}

export function moveNote(notes: Note[], id: string, start: number, pitch: number): Note[] {
  return sortNotes(
    notes.map((n) => (n.id === id ? { ...n, start, pitch } : n)),
  );
}

/** Split a note at an absolute beat position inside it. */
export function splitNote(notes: Note[], id: string, atBeat: number): Note[] {
  const out: Note[] = [];
  for (const n of notes) {
    if (n.id !== id) {
      out.push(n);
      continue;
    }
    const end = n.start + n.duration;
    if (atBeat <= n.start + EPS || atBeat >= end - EPS) {
      out.push(n);
      continue;
    }
    out.push({ ...n, duration: atBeat - n.start });
    out.push({
      ...n,
      id: `${n.id}.b`,
      start: atBeat,
      duration: end - atBeat,
      lyric: "-",
      melisma: true,
    });
  }
  return sortNotes(out);
}

/** Glue a note to the next contiguous note at the same pitch. */
export function glueNotes(notes: Note[], id: string): Note[] {
  const sorted = sortNotes(notes);
  const i = sorted.findIndex((n) => n.id === id);
  if (i < 0 || i + 1 >= sorted.length) return sorted;
  const a = sorted[i];
  const b = sorted[i + 1];
  if (b.pitch !== a.pitch || Math.abs(b.start - (a.start + a.duration)) > EPS)
    return sorted;
  const merged = { ...a, duration: b.start + b.duration - a.start };
  return sorted.filter((n) => n.id !== b.id).map((n) => (n.id === a.id ? merged : n));
}

/** Range-guard check for visual warnings (§2.1). */
export function outOfRange(part: PartName, pitch: number): boolean {
  const [lo, hi] = PART_RANGES[part];
  return pitch < lo || pitch > hi;
}

const MODES: Record<string, number[]> = {
  major: [0, 2, 4, 5, 7, 9, 11],
  minor: [0, 2, 3, 5, 7, 8, 10],
  dorian: [0, 2, 3, 5, 7, 9, 10],
  mixolydian: [0, 2, 4, 5, 7, 9, 10],
};

const NOTE_PC: Record<string, number> = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };

export function tonicPc(tonic: string): number {
  let pc = NOTE_PC[tonic[0].toUpperCase()];
  if (pc === undefined) throw new Error(`bad tonic: ${tonic}`);
  for (const ch of tonic.slice(1)) {
    if (ch === "#") pc += 1;
    else if (ch === "b") pc -= 1;
    else throw new Error(`bad tonic: ${tonic}`);
  }
  return ((pc % 12) + 12) % 12;
}

/** Snap-to-scale mirror of the theory engine (ties resolve downward). */
export function snapToScale(pitch: number, tonic: string, mode: string): number {
  const degrees = MODES[mode];
  if (!degrees) throw new Error(`unsupported mode: ${mode}`);
  const t = tonicPc(tonic);
  const inScale = (p: number) => degrees.includes((((p - t) % 12) + 12) % 12);
  if (inScale(pitch)) return pitch;
  for (let d = 1; d <= 6; d++) {
    if (inScale(pitch - d)) return pitch - d;
    if (inScale(pitch + d)) return pitch + d;
  }
  return pitch;
}
