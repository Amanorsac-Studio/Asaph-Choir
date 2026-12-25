import { useCallback, useEffect, useMemo, useReducer, useRef, useState } from "react";
import { Btn, Field, Pick, Slider } from "./components/Controls";
import { Roll, type Tool } from "./components/Roll";
import { BrowserEngine } from "./engine/browser";
import { inPlugin, JuceEngine } from "./engine/juce";
import { IDLE, type Status, type Syllable } from "./engine/types";
import { glueNotes, MODE_NAMES, newNoteOk, settle, snapToScale, sortNotes, splitNote, TONICS, type Note, type PartName } from "./model/notes";
import {
  demoProject, emptyProject, historyReducer, LIMITS, newId, PARTS, readProject, startHistory, STRIP_LABELS, STRIPS,
  type Crowd, type Part, type Project, type StripName,
} from "./model/project";
import { TempoMap, type TempoChange } from "./model/tempo";

const GRIDS: [string, string][] = [["1", "1 beat"], ["0.5", "1/2 beat"], ["0.25", "1/4 beat"], ["0.125", "1/8 beat"], ["0.3333333333333333", "Triplet"]];
const PHONES = "AA AE AH AO AW AY B CH D DH EH ER EY F G HH IH IY JH K L M N NG OW OY P R S SH T TH UH UW V W Y Z ZH".split(" ");
const clock = (s: number) => `${Math.floor(s / 60)}:${(s % 60).toFixed(1).padStart(4, "0")}`;
type Voicing = "gospel" | "smooth";

// Real singers take a while: always say whether pressing Play will make a sound yet.
export function singing({ phrases, remaining }: Pick<Status, "phrases" | "remaining">): string {
  const parts = phrases.filter((p) => p.bus !== 5), heard = parts.filter((p) => p.ready || p.heard).length;
  if (!heard) return "Learning the first line… no sound yet";
  if (heard < parts.length) return `Learning line ${heard + 1} of ${parts.length}… you can play what is ready`;
  return `Ready to play. Adding more singers: ${phrases.length - remaining} of ${phrases.length}`;
}

export default function App() {
  const engine = useMemo(() => (inPlugin() ? new JuceEngine() : new BrowserEngine()), []);
  const [h, dispatch] = useReducer(historyReducer, null, () => startHistory(demoProject()));
  const project = h.now;
  const live = useRef<Status>(IDLE);                 // read every frame by the playhead
  const [status, setStatus] = useState<Status>(IDLE); // slower copy for the rest of the screen
  const [ready, setReady] = useState<"loading" | "ready" | "failed">("loading");
  const [plugin, setPlugin] = useState(inPlugin());
  const [part, setPart] = useState<PartName>("S");
  const [tool, setTool] = useState<Tool>("select");
  const [grid, setGrid] = useState("0.5");
  const [snapKey, setSnapKey] = useState(true);
  const [follow, setFollow] = useState(true);
  const [zoom, setZoom] = useState(44);
  const [selected, setSelected] = useState<Set<string>>(new Set());
  const [syllables, setSyllables] = useState<Partial<Record<PartName, Syllable[]>>>({});
  const [extra, setExtra] = useState<Partial<Record<PartName, number>>>({});
  const [voicing, setVoicing] = useState<Voicing>("gospel");
  const [note, setNote] = useState<{ text: string; bad?: boolean } | null>(null);
  const [chordAt, setChordAt] = useState<{ beat: number; x: number; y: number } | null>(null);
  const [tempoAt, setTempoAt] = useState<{ beat: number; x: number; y: number } | null>(null);
  const [track, setTrack] = useState<TempoChange[]>([]);   // the DAW's, as far as it has been heard
  const [cursor, setCursor] = useState(0);
  const [busy, setBusy] = useState("");

  const say = useCallback((text: string, bad = false) => setNote(text ? { text, bad } : null), []);
  useEffect(() => {
    if (!note) return;
    const t = setTimeout(() => setNote(null), note.bad ? 9000 : 4000);
    return () => clearTimeout(t);
  }, [note]);

  const edit = useCallback((change: (p: Project) => Project, tag?: string) => dispatch({ type: "edit", change, tag }), []);
  const setNotes = useCallback((p: PartName, notes: Note[]) =>
    edit((s) => ({ ...s, parts: { ...s.parts, [p]: { ...s.parts[p], notes: sortNotes(notes) } } })), [edit]);

  // ---- engine ----
  const loaded = useRef(false);
  useEffect(() => {
    if (loaded.current) return;
    loaded.current = true;
    let last = 0;
    engine.onStatus = (s) => {
      live.current = s;
      const now = performance.now();
      if (now - last > 66) { last = now; setStatus(s); }
    };
    engine.onTempo = setTrack;
    engine.onProject = (raw) => { try { dispatch({ type: "load", project: readProject(raw) }); } catch (e) { say((e as Error).message, true); } };
    engine.init().then(({ project: saved, plugin: p }) => {
      if (saved) dispatch({ type: "load", project: readProject(saved) });
      setPlugin(p);
      setReady("ready");
    }, (e: Error) => { setReady("failed"); say(e.message, true); });
  }, [engine, say]);

  useEffect(() => {
    if (ready !== "ready") return;
    let current = true;
    // Short pause so a slider drag does not re-render the choir at every step.
    const t = setTimeout(() => {
      void engine.setProject(project).then((r) => { if (r.error) say(r.error, true); });
      void engine.command({ cmd: "syllables", score: project }).then((r) => {
        if (!current || r.error) return;
        setSyllables(r.parts as typeof syllables);
        setExtra(r.extra as typeof extra);
      });
    }, 90);
    return () => { current = false; clearTimeout(t); };
  }, [project, ready, engine, say]);

  // ---- editing ----
  const notes = project.parts[part].notes;
  const chosen = notes.filter((n) => selected.has(n.id));
  const only = chosen.length === 1 ? chosen[0] : null;
  const change = (fn: (n: Note) => Note, tag?: string) => {
    if (!chosen.length) return;
    edit((s) => ({ ...s, parts: { ...s.parts, [part]: { ...s.parts[part], notes: settle(s.parts[part].notes.map((n) => (selected.has(n.id) ? fn(n) : n)), selected).filter(newNoteOk) } } }), tag);
  };
  const remove = () => { if (chosen.length) { setNotes(part, notes.filter((n) => !selected.has(n.id))); setSelected(new Set()); } };
  const split = () => {
    let out = notes;
    const mid = new Set(selected);
    for (const n of chosen) {
      const at = cursor > n.start + 1e-6 && cursor < n.start + n.duration - 1e-6 ? cursor : n.start + n.duration / 2;
      const before = new Set(out.map((x) => x.id));
      out = splitNote(out, n.id, at).map((x) => { if (before.has(x.id)) return x; const id = newId(); mid.add(id); return { ...x, id }; });
    }
    if (out !== notes) { setNotes(part, out); setSelected(mid); }
  };
  const join = () => {
    let out = notes;
    for (const n of chosen) {
      for (let before = -1; before !== out.length;) {
        before = out.length;
        const i = out.findIndex((x) => x.id === n.id), next = out[i + 1];
        if (i >= 0 && next && (chosen.length === 1 || selected.has(next.id))) out = glueNotes(out, n.id);
        if (chosen.length === 1) break;
      }
    }
    if (out.length === notes.length) say("Join needs two touching notes on the same pitch.", true);
    else setNotes(part, out);
  };
  const flag = (k: "melisma" | "breath") => { const on = !chosen.every((n) => n[k]); change((n) => ({ ...n, [k]: on })); };

  const autoVoice = async (mode: Voicing) => {
    const region = part === "S" && chosen.length > 1;
    const from = region ? chosen[0].start : 0;
    const to = region ? chosen[chosen.length - 1].start + chosen[chosen.length - 1].duration : 1e6;
    const r = await engine.command({ cmd: "autovoice", score: project, mode, from, to });
    if (r.error) return say(r.error, true);
    edit((s) => {
      const parts = { ...s.parts };
      for (const p of ["A", "T"] as const) {
        const fresh = (r[p] as Note[]).map((n) => ({ ...n, id: newId() }));
        const outside = parts[p].notes.filter((n) => n.start + n.duration <= from + 1e-6 || n.start >= to - 1e-6);
        parts[p] = { ...parts[p], notes: settle([...outside, ...fresh], new Set(fresh.map((n) => n.id))), lyric_line: s.lyrics_linked ? parts.S.lyric_line : parts[p].lyric_line };
      }
      return { ...s, parts };
    });
    say(`${mode === "gospel" ? "Gospel" : "Smooth"} alto and tenor written${region ? " for the selected notes" : ""}. Edit any note, or undo.`);
  };

  const setLyric = (text: string) => edit((s) => {
    const parts = { ...s.parts };
    for (const p of s.lyrics_linked ? PARTS : [part]) parts[p] = { ...parts[p], lyric_line: text.slice(0, LIMITS.lyric) };
    return { ...s, parts };
  }, `lyric-${part}`);
  const setVoice = (k: keyof Part, v: number) => edit((s) => ({ ...s, parts: { ...s.parts, [part]: { ...s.parts[part], [k]: v } } }), `voice-${part}-${k}`);
  const setCrowd = (k: keyof Crowd, v: number | boolean) => edit((s) => ({ ...s, crowd: { ...s.crowd, [k]: v } }), `crowd-${k}`);
  const setStrip = (n: StripName, v: Partial<Project["mixer"]["S"]>) => edit((s) => ({ ...s, mixer: { ...s.mixer, [n]: { ...s.mixer[n], ...v } } }), `mix-${n}-${Object.keys(v)[0]}`);

  const setChord = async (beat: number, symbol: string) => {
    const s = symbol.trim();
    if (s) {
      const r = await engine.command({ cmd: "chord", symbol: s });
      if (r.error) return say(`"${s}" is not a chord I know. Try G, Gm, G7, Gmaj7 or G/B.`, true);
    }
    edit((p) => ({ ...p, chords: [...p.chords.filter((c) => Math.abs(c.start - beat) > 1e-6), ...(s ? [{ start: beat, symbol: s }] : [])].sort((a, b) => a.start - b.start) }));
    setChordAt(null);
  };

  // ---- transport and files ----
  const fromHost = plugin && track.length > 0;
  const tempos = useMemo(() => (fromHost ? track : new TempoMap(project.tempo_bpm, project.tempo_changes).points), [fromHost, track, project.tempo_bpm, project.tempo_changes]);
  const setTempo = (beat: number, bpm: number, glide: boolean) => {
    if (!(bpm >= LIMITS.bpm[0] && bpm <= LIMITS.bpm[1])) return say(`Tempo must be between ${LIMITS.bpm[0]} and ${LIMITS.bpm[1]}.`, true);
    edit((s) => (beat <= 0 ? { ...s, tempo_bpm: bpm }
      : { ...s, tempo_changes: [...s.tempo_changes.filter((t) => t.start !== beat), { start: beat, bpm, glide }].sort((a, b) => a.start - b.start).slice(0, LIMITS.tempos) }));
    setTempoAt(null);
  };
  const seek = (beat: number) => { setCursor(beat); if (live.current.playing && !live.current.host) engine.play(beat); };
  const toggle = () => { if (live.current.host) return; live.current.playing ? engine.stop() : engine.play(cursor); };
  const file = async (label: string, job: () => Promise<string | void>) => {
    setBusy(label);
    try { const m = await job(); if (m) say(m); } catch (e) { say((e as Error).message, true); }
    setBusy("");
  };
  const open = () => file("Opening", async () => {
    const raw = await engine.open();
    if (raw) { dispatch({ type: "load", project: readProject(raw) }); setSelected(new Set()); return "Project opened."; }
  });

  const keys = useRef<(e: KeyboardEvent) => void>(() => {});
  keys.current = (e) => {
    const el = e.target as HTMLElement;
    if (el.closest("input:not([type=range]),textarea,select")) return;
    const mod = e.ctrlKey || e.metaKey, k = e.key.toLowerCase();
    const step = Number(grid);
    const run: Record<string, () => void> = mod
      ? { z: () => dispatch({ type: e.shiftKey ? "redo" : "undo" }), y: () => dispatch({ type: "redo" }), a: () => setSelected(new Set(notes.map((n) => n.id))), s: () => void file("Saving", () => engine.save(project)) }
      : {
        " ": toggle, delete: remove, backspace: remove, v: () => setTool("select"), d: () => setTool("draw"), s: split, j: join, h: () => flag("melisma"), b: () => flag("breath"),
        arrowup: () => change((n) => ({ ...n, pitch: Math.min(84, e.shiftKey ? n.pitch + 12 : up(n.pitch, 1)) }), "nudge"),
        arrowdown: () => change((n) => ({ ...n, pitch: Math.max(36, e.shiftKey ? n.pitch - 12 : up(n.pitch, -1)) }), "nudge"),
        arrowleft: () => { if (chosen.length && chosen[0].start >= step - 1e-6) change((n) => ({ ...n, start: n.start - step }), "nudge"); },
        arrowright: () => change((n) => ({ ...n, start: n.start + step }), "nudge"),
      };
    if (el.closest("input[type=range]") && k.startsWith("arrow")) return;
    if (el.closest("button") && k === " ") return;
    if (run[k]) { e.preventDefault(); run[k](); }
  };
  const up = (p: number, dir: 1 | -1) => {
    if (!snapKey) return p + dir;
    for (let i = 1; i < 4; i++) { const q = p + dir * i; if (snapToScale(q, project.key.tonic, project.key.mode) === q) return q; }
    return p + dir;
  };
  useEffect(() => {
    const f = (e: KeyboardEvent) => keys.current(e);
    window.addEventListener("keydown", f);
    return () => window.removeEventListener("keydown", f);
  }, []);

  const lyric = project.parts[part].lyric_line;
  const spare = extra[part] ?? 0;
  const voice = project.parts[part];
  const crowd = project.crowd;
  const onlySyllable = only ? syllables[part]?.[notes.indexOf(only)] : undefined;

  return (
    <div className="app">
      <header>
        <h1>Asaph Choir</h1>
        <div className="transport">
          <Btn className="play" onClick={toggle} disabled={ready !== "ready" || status.host}>{status.playing ? "Stop" : "Play"}</Btn>
          <Btn onClick={() => seek(0)} disabled={status.host}>To start</Btn>
          <output className="time" aria-label="Position">{clock(status.seconds)}</output>
          <span className="state" role="status">
            {ready === "loading" ? "Waking the choir…" : ready === "failed" ? "Engine unavailable" : status.remaining ? singing(status) : status.host ? "Following your DAW" : "Ready"}
          </span>
          {status.voices && <span className={status.voices.name ? "voices" : "voices missing"}
            title={status.voices.problem || (status.voices.device ? `Singing on your ${status.voices.device}.` : "The singers warm up on the first phrase.")}>
            {status.voices.name ? `${status.voices.name}${status.voices.device ? ` · ${status.voices.device}` : ""}` : `Practice voice: ${status.voices.problem}`}
          </span>}
        </div>
        <div className="files">
          <Btn onClick={() => dispatch({ type: "undo" })} disabled={!h.past.length}>Undo</Btn>
          <Btn onClick={() => dispatch({ type: "redo" })} disabled={!h.future.length}>Redo</Btn>
          <Btn onClick={() => { dispatch({ type: "load", project: emptyProject() }); setSelected(new Set()); seek(0); setTool("draw"); }}>New</Btn>
          <Btn onClick={open} disabled={!!busy}>Open</Btn>
          <Btn onClick={() => file("Saving", () => engine.save(project))} disabled={!!busy}>Save</Btn>
          <Btn onClick={() => file("Exporting", () => engine.exportStems(project))} disabled={!!busy || ready !== "ready"}>{busy === "Exporting" ? "Exporting…" : "Export WAVs"}</Btn>
        </div>
      </header>

      <section className="song" aria-label="Song settings">
        <Field id="title" label="Song" value={project.title} maxLength={LIMITS.title} className="wide" onCommit={(v) => edit((s) => ({ ...s, title: v.trim() || "Untitled" }))} />
        {plugin && status.hostTempo
          ? <div className="field"><span>Tempo</span><b title="The choir learns your DAW's tempo changes as the song plays, and saves them with the song.">{status.hostTempo.toFixed(1)} (DAW)</b></div>
          : <Field id="tempo" label={project.tempo_changes.length ? "Starting tempo" : "Tempo"} type="number" value={String(project.tempo_bpm)} maxLength={6} onCommit={(v) => setTempo(0, Number(v), false)} />}
        <Pick id="meter" label="Beats in a bar" value={String(project.beats_per_bar)} options={["2", "3", "4", "5", "6", "7", "9", "12"]} onChange={(v) => edit((s) => ({ ...s, beats_per_bar: Number(v) }))} />
        <Pick id="tonic" label="Key" value={project.key.tonic} options={TONICS.includes(project.key.tonic) ? TONICS : [project.key.tonic, ...TONICS]} onChange={(v) => edit((s) => ({ ...s, key: { ...s.key, tonic: v } }))} />
        <Pick id="mode" label="Scale" value={project.key.mode} options={MODE_NAMES.map((m) => [m, m[0].toUpperCase() + m.slice(1)])} onChange={(v) => edit((s) => ({ ...s, key: { ...s.key, mode: v } }))} />
        <Pick id="language" label="Words in" value={project.language} options={[["en", "English"], ["twi", "Twi (beta)"]]} onChange={(v) => edit((s) => ({ ...s, language: v as "en" | "twi" }))} />
      </section>

      <div className="body">
        <aside className="mixer" aria-label="Choir mixer">
          <h2>Choir</h2>
          {STRIPS.map((s, i) => {
            const m = project.mixer[s], peak = status.peaks[(i + 1) % 6] ?? 0, isPart = s !== "C" && s !== "M";
            const off = (s === "C" && !crowd.on) || (isPart && !project.parts[s].notes.length);
            return (
              <div key={s} className={`strip ${s} ${s === part ? "active" : ""}`}>
                {isPart ? <button type="button" className="name" aria-pressed={s === part} onClick={() => { setPart(s); setSelected(new Set()); }}>{STRIP_LABELS[s]}</button>
                  : <span className="name">{STRIP_LABELS[s]}</span>}
                <div className="toggles">
                  <Btn on={m.mute} aria-label={`Mute ${STRIP_LABELS[s]}`} title="Mute" onClick={() => setStrip(s, { mute: !m.mute })}>M</Btn>
                  {s !== "M" && <Btn on={m.solo} aria-label={`Solo ${STRIP_LABELS[s]}`} title="Solo" onClick={() => setStrip(s, { solo: !m.solo })}>S</Btn>}
                </div>
                <input id={`level-${s}`} type="range" min={0} max={1.25} step={0.01} value={m.level} aria-label={`${STRIP_LABELS[s]} volume`} onChange={(e) => setStrip(s, { level: Number(e.target.value) })} />
                <div className="meter"><i style={{ transform: `scaleX(${Math.min(1, Math.sqrt(peak))})` }} /></div>
                {off && <small>{s === "C" ? "Off" : "No notes yet"}</small>}
              </div>
            );
          })}
        </aside>

        <main>
          <div className="tools" role="toolbar" aria-label="Note tools">
            <div className="group">
              <Btn on={tool === "select"} title="V" onClick={() => setTool("select")}>Select</Btn>
              <Btn on={tool === "draw"} title="D" onClick={() => setTool("draw")}>Draw</Btn>
            </div>
            <div className="group">
              <Btn title="S" onClick={split} disabled={!chosen.length}>Split</Btn>
              <Btn title="J" onClick={join} disabled={!chosen.length}>Join</Btn>
              <Btn title="H: carry the last syllable over this note" on={chosen.length > 0 && chosen.every((n) => n.melisma)} onClick={() => flag("melisma")} disabled={!chosen.length}>Hold</Btn>
              <Btn title="B: breathe after this note" on={chosen.length > 0 && chosen.every((n) => n.breath)} onClick={() => flag("breath")} disabled={!chosen.length}>Breath</Btn>
              <Btn title="Delete" onClick={remove} disabled={!chosen.length}>Delete</Btn>
            </div>
            <Pick id="grid" label="Snap" value={grid} options={GRIDS} onChange={setGrid} />
            <label className="check"><input id="snapkey" type="checkbox" checked={snapKey} onChange={(e) => setSnapKey(e.target.checked)} />Stay in key</label>
            <label className="check"><input id="follow" type="checkbox" checked={follow} onChange={(e) => setFollow(e.target.checked)} />Follow</label>
            <div className="group"><Btn aria-label="Zoom out" onClick={() => setZoom((z) => Math.max(14, z / 1.3))}>−</Btn><Btn aria-label="Zoom in" onClick={() => setZoom((z) => Math.min(160, z * 1.3))}>+</Btn></div>
          </div>
          <Roll project={project} part={part} tool={tool} grid={Number(grid)} snapKey={snapKey} zoom={zoom} selected={selected} syllables={syllables} status={live} follow={follow}
            onSelect={setSelected} onPart={setPart} onNotes={setNotes} onSeek={seek} tempos={tempos}
            onTempo={(beat, p) => { setChordAt(null); if (fromHost) say("In a DAW, change the tempo in the DAW. Play through the change once and the choir learns it."); else setTempoAt({ beat: project.tempo_changes.find((t) => t.start >= beat && t.start < beat + 1)?.start ?? beat, ...p }); }}
            onChord={(beat, p) => { setTempoAt(null); setChordAt({ beat: project.chords.find((c) => c.start === beat)?.start ?? beat, ...p }); }} />
          <div className="words">
            <label htmlFor="lyrics">Words <small>one syllable per note; <b>-</b> holds a note, <b>+</b> joins syllables</small></label>
            <textarea id="lyrics" rows={2} value={lyric} maxLength={LIMITS.lyric} spellCheck={false} onChange={(e) => setLyric(e.target.value)} placeholder="Type the words here" />
            <div className="wordrow">
              <label className="check"><input id="linked" type="checkbox" checked={project.lyrics_linked} onChange={(e) => edit((s) => {
                const on = e.target.checked, parts = { ...s.parts };
                if (on) for (const p of PARTS) parts[p] = { ...parts[p], lyric_line: lyric };
                return { ...s, lyrics_linked: on, parts };
              })} />Every part sings the same words</label>
              {spare > 0 && <span className="warn" role="alert">{spare} more {spare === 1 ? "syllable" : "syllables"} than notes</span>}
            </div>
            {only && <div className="wordrow">
              <Field id="phones" label="Sounds for this note" maxLength={60} value={(only.phonemes ?? onlySyllable?.phonemes ?? []).join(" ")}
                onCommit={(v) => {
                  const list = v.toUpperCase().split(/\s+/).filter(Boolean).slice(0, 12), bad = list.find((x) => !PHONES.includes(x));
                  if (bad) return say(`"${bad}" is not a sound I know. Use sounds like G R EY S for "grace".`, true);
                  change(({ phonemes: _, ...n }) => (list.length ? { ...n, phonemes: list } : n));
                }} />
              {only.phonemes && <Btn onClick={() => change(({ phonemes: _, ...n }) => n)}>Back to dictionary</Btn>}
            </div>}
          </div>
        </main>

        <aside className="panels">
          <section>
            <h2>Auto-Voice</h2>
            <p>Writes alto and tenor under your soprano. Select soprano notes to redo just that stretch.</p>
            <Pick id="voicing" label="Style" value={voicing} options={[["gospel", "Gospel, close"], ["smooth", "Smooth, flowing"]]} onChange={(v) => setVoicing(v as Voicing)} />
            <Btn className="primary" onClick={() => void autoVoice(voicing)} disabled={ready !== "ready"}>Write alto and tenor</Btn>
          </section>
          <section>
            <h2>{STRIP_LABELS[part]} voice</h2>
            <Slider id="size" label="Singers" value={voice.section_size} min={1} max={16} step={1} show={(v) => (v === 1 ? "Solo" : String(v))} onChange={(v) => setVoice("section_size", v)} />
            <Slider id="breathiness" label="Breathiness" value={voice.breathiness} onChange={(v) => setVoice("breathiness", v)} />
            <Slider id="vibrato" label="Vibrato" value={voice.vibrato} onChange={(v) => setVoice("vibrato", v)} />
            <Slider id="brightness" label="Brightness" value={voice.brightness} onChange={(v) => setVoice("brightness", v)} />
            <Slider id="spread" label="Stereo spread" value={voice.spread} onChange={(v) => setVoice("spread", v)} />
          </section>
          <section className={crowd.on ? "crowd on" : "crowd"}>
            <h2>Congregation</h2>
            <label className="check"><input id="crowd" type="checkbox" checked={crowd.on} onChange={(e) => setCrowd("on", e.target.checked)} />A whole room sings the melody</label>
            <Slider id="c-size" label="People" value={crowd.size} min={50} max={1000} step={10} show={String} disabled={!crowd.on} onChange={(v) => setCrowd("size", v)} />
            <Slider id="c-blend" label="Blend: choir to crowd" value={crowd.blend} disabled={!crowd.on} onChange={(v) => setCrowd("blend", v)} />
            <Slider id="c-distance" label="Distance" value={crowd.distance} disabled={!crowd.on} onChange={(v) => setCrowd("distance", v)} />
            <Slider id="c-room" label="Room" value={crowd.room} disabled={!crowd.on} onChange={(v) => setCrowd("room", v)} />
            <Slider id="c-slop" label="Looseness" value={crowd.sloppiness} disabled={!crowd.on} onChange={(v) => setCrowd("sloppiness", v)} />
            <Slider id="c-octave" label="Octave mix" value={crowd.octave_mix} disabled={!crowd.on} onChange={(v) => setCrowd("octave_mix", v)} />
            <Slider id="c-swell" label="Swell" value={crowd.swell} disabled={!crowd.on} onChange={(v) => setCrowd("swell", v)} />
          </section>
        </aside>
      </div>
      <footer>The singers are a placeholder synthesiser, not recorded voices. “Amazing Grace” is public domain.</footer>

      {chordAt && <ChordBox key={chordAt.beat} at={chordAt} bar={Math.floor(chordAt.beat / project.beats_per_bar) + 1} beat={(chordAt.beat % project.beats_per_bar) + 1}
        value={project.chords.find((c) => c.start === chordAt.beat)?.symbol ?? ""} onDone={(v) => void setChord(chordAt.beat, v)} onClose={() => setChordAt(null)} />}
      {tempoAt && <TempoBox key={`t${tempoAt.beat}`} at={tempoAt} bar={Math.floor(tempoAt.beat / project.beats_per_bar) + 1} beat={(tempoAt.beat % project.beats_per_bar) + 1}
        bpm={Math.round(new TempoMap(project.tempo_bpm, project.tempo_changes).bpm(tempoAt.beat) * 10) / 10} now={project.tempo_changes.find((t) => t.start === tempoAt.beat)}
        onDone={(bpm, glide) => setTempo(tempoAt.beat, bpm, glide)} onClose={() => setTempoAt(null)}
        onRemove={() => { edit((s) => ({ ...s, tempo_changes: s.tempo_changes.filter((t) => t.start !== tempoAt.beat) })); setTempoAt(null); }} />}
      {note && <div className={note.bad ? "toast bad" : "toast"} role={note.bad ? "alert" : "status"}>{note.text}</div>}
    </div>
  );
}

const boxStyle = (at: { x: number; y: number }, tall: number) => ({ left: Math.max(16, Math.min(at.x - 20, window.innerWidth - 256)), top: Math.min(at.y + 14, window.innerHeight - tall) });

function TempoBox({ at, bar, beat, bpm, now, onDone, onRemove, onClose }: { at: { x: number; y: number; beat: number }; bar: number; beat: number; bpm: number; now?: TempoChange; onDone: (bpm: number, glide: boolean) => void; onRemove: () => void; onClose: () => void }) {
  const [v, setV] = useState(String(bpm)), [glide, setGlide] = useState(!!now?.glide);
  return (
    <form className="chordbox" style={boxStyle(at, 190)} onSubmit={(e) => { e.preventDefault(); onDone(Number(v), glide); }} onKeyDown={(e) => { if (e.key === "Escape") onClose(); }}>
      <label htmlFor="bpm">Tempo from bar {bar}, beat {beat}</label>
      <input id="bpm" autoFocus inputMode="decimal" value={v} maxLength={6} autoComplete="off" onFocus={(e) => e.target.select()} onChange={(e) => setV(e.target.value)} />
      {at.beat > 0 && <label className="check"><input id="glide" type="checkbox" checked={glide} onChange={(e) => setGlide(e.target.checked)} />Slide here from the tempo before</label>}
      <div><Btn className="primary" type="submit">Set</Btn>{now && <Btn onClick={onRemove}>Remove</Btn>}<Btn onClick={onClose}>Cancel</Btn></div>
    </form>
  );
}

function ChordBox({ at, bar, beat, value, onDone, onClose }: { at: { x: number; y: number }; bar: number; beat: number; value: string; onDone: (v: string) => void; onClose: () => void }) {
  const [v, setV] = useState(value);
  return (
    <form className="chordbox" style={boxStyle(at, 130)}
      onSubmit={(e) => { e.preventDefault(); onDone(v); }} onKeyDown={(e) => { if (e.key === "Escape") onClose(); }}>
      <label htmlFor="chord">Chord at bar {bar}, beat {beat}</label>
      <input id="chord" autoFocus value={v} maxLength={LIMITS.chord} autoComplete="off" onChange={(e) => setV(e.target.value)} placeholder="G, Em7, C/E" />
      <div><Btn className="primary" type="submit">Set</Btn>{value && <Btn onClick={() => onDone("")}>Remove</Btn>}<Btn onClick={onClose}>Cancel</Btn></div>
    </form>
  );
}
