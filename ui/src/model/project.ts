// The .asaph project (the same JSON the engine reads) plus undo history.
import demo from "../demo.json";
import { MODE_NAMES, sortNotes, tonicPc, type Note, type PartName } from "./notes";
import type { TempoChange } from "./tempo";

export const PARTS: PartName[] = ["S", "A", "T", "B"];
export type StripName = PartName | "C" | "M";
export const STRIPS: StripName[] = [...PARTS, "C", "M"];
export const STRIP_LABELS: Record<StripName, string> = { S: "Soprano", A: "Alto", T: "Tenor", B: "Bass", C: "Congregation", M: "Master" };

export interface Strip { level: number; mute: boolean; solo: boolean }
export interface Part {
  notes: Note[];
  lyric_line: string;
  section_size: number;
  breathiness: number;
  vibrato: number;
  brightness: number;
  spread: number;
}
export interface Crowd {
  on: boolean;
  size: number;
  distance: number;
  room: number;
  sloppiness: number;
  octave_mix: number;
  swell: number;
  blend: number;
}
export interface Chord { start: number; symbol: string }
export interface Project {
  version: 1;
  title: string;
  tempo_bpm: number;            // at the start
  tempo_changes: TempoChange[]; // after the start, in order
  beats_per_bar: number;
  language: "en" | "twi";
  key: { tonic: string; mode: string };
  chords: Chord[];
  parts: Record<PartName, Part>;
  crowd: Crowd;
  mixer: Record<StripName, Strip>;
  lyrics_linked: boolean;
}

export const LIMITS = { fileBytes: 4_000_000, notes: 4000, chords: 2000, lyric: 20000, title: 120, chord: 16, beats: 4000, tempos: 500, bpm: [30, 240] as const };

const num = (v: unknown, fallback: number, lo: number, hi: number) =>
  typeof v === "number" && Number.isFinite(v) ? Math.min(hi, Math.max(lo, v)) : fallback;
const obj = (v: unknown): Record<string, unknown> => (v && typeof v === "object" && !Array.isArray(v) ? (v as Record<string, unknown>) : {});
const text = (v: unknown, max: number) => (typeof v === "string" ? v.slice(0, max) : "");

let serial = 0;
export const newId = () => `n${Date.now().toString(36)}${(serial++).toString(36)}`;

/** Files are untrusted: keep only known fields, inside their ranges. */
export function readProject(raw: unknown): Project {
  const j = obj(raw);
  if (j.version !== 1) throw new Error("That is not an Asaph Choir project.");
  const key = obj(j.key);
  const tonic = text(key.tonic, 3) || "C";
  tonicPc(tonic);
  const mode = MODE_NAMES.includes(String(key.mode)) ? String(key.mode) : "major";
  const seen = new Set<string>();
  const parts = {} as Record<PartName, Part>;
  for (const p of PARTS) {
    const src = obj(obj(j.parts)[p]);
    const list = Array.isArray(src.notes) ? src.notes.slice(0, LIMITS.notes) : [];
    const notes = sortNotes(
      list.map(obj).map((n) => {
        let id = text(n.id, 40);
        if (!id || seen.has(id)) id = newId();
        seen.add(id);
        const phonemes = Array.isArray(n.phonemes) ? n.phonemes.filter((x): x is string => typeof x === "string" && /^[A-Z]{1,3}$/.test(x)).slice(0, 12) : [];
        return {
          id,
          start: num(n.start, 0, 0, LIMITS.beats),
          duration: num(n.duration, 1, 1 / 32, 64),
          pitch: Math.round(num(n.pitch, 60, 36, 84)),
          velocity: num(n.velocity, 0.8, 0, 1),
          melisma: n.melisma === true,
          breath: n.breath === true,
          ...(phonemes.length ? { phonemes } : {}),
        };
      }),
    );
    // Overlaps are not singable by one part; the later note wins.
    const clean = notes.map((n, i) => {
      const next = notes[i + 1];
      return next && n.start + n.duration > next.start ? { ...n, duration: next.start - n.start } : n;
    }).filter((n) => n.duration >= 1 / 64);
    parts[p] = {
      notes: clean,
      lyric_line: text(src.lyric_line, LIMITS.lyric),
      section_size: Math.round(num(src.section_size, 4, 1, 16)),
      breathiness: num(src.breathiness, 0.3, 0, 1),
      vibrato: num(src.vibrato, 0.5, 0, 1),
      brightness: num(src.brightness, 0.5, 0, 1),
      spread: num(src.spread, 0.7, 0, 1),
    };
  }
  const c = obj(j.crowd);
  const mixer = {} as Record<StripName, Strip>;
  for (const s of STRIPS) {
    const m = obj(obj(j.mixer)[s]);
    mixer[s] = { level: num(m.level, s === "S" ? 0.95 : 0.88, 0, 1.25), mute: m.mute === true, solo: m.solo === true };
  }
  return {
    version: 1,
    title: text(j.title, LIMITS.title) || "Untitled",
    tempo_bpm: num(j.tempo_bpm, 76, ...LIMITS.bpm),
    tempo_changes: (Array.isArray(j.tempo_changes) ? j.tempo_changes : [])
      .slice(0, LIMITS.tempos)
      .map(obj)
      .filter((x) => typeof x.bpm === "number" && typeof x.start === "number" && x.start > 0)
      .map((x) => ({ start: num(x.start, 0, 0, LIMITS.beats), bpm: num(x.bpm, 76, ...LIMITS.bpm), glide: x.glide === true }))
      .sort((a, b) => a.start - b.start)
      .filter((x, i, all) => all[i + 1]?.start !== x.start),
    beats_per_bar: Math.round(num(j.beats_per_bar, 4, 2, 12)),
    language: j.language === "twi" ? "twi" : "en",
    key: { tonic, mode },
    chords: (Array.isArray(j.chords) ? j.chords : [])
      .slice(0, LIMITS.chords)
      .map(obj)
      .map((x) => ({ start: num(x.start, 0, 0, LIMITS.beats), symbol: text(x.symbol, LIMITS.chord) }))
      .filter((x) => /^[A-G][#b]?[A-Za-z0-9+/#-]*$/.test(x.symbol))
      .sort((a, b) => a.start - b.start),
    parts,
    crowd: {
      on: c.on === true,
      size: Math.round(num(c.size, 200, 50, 1000)),
      distance: num(c.distance, 0.4, 0, 1),
      room: num(c.room, 0.6, 0, 1),
      sloppiness: num(c.sloppiness, 0.5, 0, 1),
      octave_mix: num(c.octave_mix, 0.4, 0, 1),
      swell: num(c.swell, 0.5, 0, 1),
      blend: num(c.blend, 0.4, 0, 1),
    },
    mixer,
    lyrics_linked: j.lyrics_linked !== false,
  };
}

export const demoProject = () => readProject(demo);
export const emptyProject = () => readProject({ version: 1, chords: [{ start: 0, symbol: "C" }] });

export function songBeats(p: Project): number {
  let end = 0;
  for (const part of Object.values(p.parts)) for (const n of part.notes) end = Math.max(end, n.start + n.duration);
  const bars = Math.max(16, Math.ceil(end / p.beats_per_bar) + 2);
  return bars * p.beats_per_bar;
}

// ---- undo history ----------------------------------------------------------
export interface History { past: Project[]; now: Project; future: Project[]; tag: string; at: number }
export type HistoryAction =
  | { type: "edit"; change: (p: Project) => Project; tag?: string; at?: number }  // same tag within a second = one step
  | { type: "undo" }
  | { type: "redo" }
  | { type: "load"; project: Project };

export const startHistory = (now: Project): History => ({ past: [], now, future: [], tag: "", at: 0 });

export function historyReducer(h: History, a: HistoryAction): History {
  switch (a.type) {
    case "edit": {
      const now = a.change(h.now);
      if (now === h.now) return h;
      const at = a.at ?? Date.now();
      const merge = !!a.tag && a.tag === h.tag && at - h.at < 1000;
      return { past: merge ? h.past : [...h.past.slice(-199), h.now], now, future: [], tag: a.tag ?? "", at };
    }
    case "undo":
      return h.past.length ? { past: h.past.slice(0, -1), now: h.past[h.past.length - 1], future: [h.now, ...h.future], tag: "", at: 0 } : h;
    case "redo":
      return h.future.length ? { past: [...h.past, h.now], now: h.future[0], future: h.future.slice(1), tag: "", at: 0 } : h;
    case "load":
      return { ...startHistory(a.project), past: [...h.past.slice(-199), h.now] };
  }
}
