import type { Project } from "../model/project";
import type { TempoChange } from "../model/tempo";

export interface PhraseStatus { bus: number; start: number; end: number; ready: boolean; heard?: boolean } // heard: a first take can play already
export interface Status {
  playing: boolean;
  host: boolean;        // the DAW is in control of playback
  seconds: number;
  beat: number;
  hostTempo: number;    // 0 = not in a DAW
  remaining: number;
  phrases: PhraseStatus[];
  peaks: number[];      // by bus: mix, S, A, T, B, congregation
  voices?: { name: string; device: string; problem: string }; // app only; no name = the practice voice
}
export const IDLE: Status = { playing: false, host: false, seconds: 0, beat: 0, hostTempo: 0, remaining: 0, phrases: [], peaks: [0, 0, 0, 0, 0, 0] };

export interface Syllable { word: string; index: number; count: number; phonemes: string[]; melisma: boolean }
export interface Reply { error?: string; [key: string]: unknown }

export interface Engine {
  init(): Promise<{ project: unknown; plugin: boolean }>;
  setProject(p: Project): Promise<Reply>;
  command(request: Record<string, unknown>): Promise<Reply>;
  play(fromBeat: number): void;
  stop(): void;
  exportStems(p: Project): Promise<string>;   // message for the user; "" if cancelled
  save(p: Project): Promise<string>;
  open(): Promise<unknown | null>;            // null = cancelled
  onStatus: (s: Status) => void;
  onTempo: (track: TempoChange[]) => void;    // what the DAW's tempo track is known to do
  onProject: (raw: unknown) => void;          // the DAW restored a session
}
