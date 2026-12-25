// Piano roll with chord track, ruler and playhead. Drags preview locally and
// commit once on release, so one drag is one undo step.
import { memo, useCallback, useEffect, useLayoutEffect, useMemo, useRef, useState } from "react";
import type { Status, Syllable } from "../engine/types";
import { inScale, newNoteOk, outOfRange, PART_RANGES, pitchName, settle, snapToScale, type Note, type PartName } from "../model/notes";
import type { TempoChange } from "../model/tempo";
import { newId, PARTS, songBeats, type Project } from "../model/project";

const TOP = 84, LOW = 36, ROW = 15, KEYS = 46, RULER = 22, TEMPO = 22, CHORDS = 30;
const BAR = RULER + TEMPO, HEAD = BAR + CHORDS;
export type Tool = "select" | "draw";

interface Props {
  project: Project;
  part: PartName;
  tool: Tool;
  grid: number;
  snapKey: boolean;
  zoom: number;
  selected: ReadonlySet<string>;
  syllables: Partial<Record<PartName, Syllable[]>>;
  status: { current: Status };
  follow: boolean;
  onSelect: (ids: Set<string>) => void;
  onPart: (p: PartName) => void;
  onNotes: (part: PartName, notes: Note[]) => void;
  onSeek: (beat: number) => void;
  tempos: readonly TempoChange[];        // starting tempo first
  onTempo: (beat: number, at: { x: number; y: number }) => void;
  onChord: (beat: number, at: { x: number; y: number }) => void;
}

type Drag =
  | { kind: "move" | "resize"; x: number; y: number; note: Note; ids: Set<string>; moved: boolean; toggle: boolean }
  | { kind: "new"; note: Note }
  | { kind: "box"; x: number; y: number; x2: number; y2: number; keep: Set<string> };

const KeyRows = memo(function KeyRows({ width, tonic, mode, range, height }: { width: number; tonic: string; mode: string; range: [number, number]; height: number }) {
  const rows = [];
  for (let p = TOP; p >= LOW; p--) {
    const y = HEAD + (TOP - p) * ROW;
    rows.push(<rect key={p} x={0} y={y} width={width} height={ROW} className={inScale(p, tonic, mode) ? "row in" : "row"} />);
  }
  const y1 = HEAD + (TOP - range[1]) * ROW, y2 = HEAD + (TOP - range[0] + 1) * ROW;
  return <g>{rows}
    <rect className="beyond" x={0} y={HEAD} width={width} height={y1 - HEAD} />
    <rect className="beyond" x={0} y={y2} width={width} height={height - y2} />
  </g>;
});

export function Roll(props: Props) {
  const { project, part, tool, grid, zoom, selected } = props;
  const scroller = useRef<HTMLDivElement>(null), svg = useRef<SVGSVGElement>(null), head = useRef<SVGLineElement>(null), pinned = useRef<SVGGElement>(null);
  const [drag, setDrag] = useState<Drag | null>(null);
  const [draft, setDraft] = useState<Note[] | null>(null);
  const beats = songBeats(project), width = beats * zoom, height = HEAD + (TOP - LOW + 1) * ROW;
  const { tonic, mode } = project.key;
  const notes = draft ?? project.parts[part].notes;

  // Open on the notes, not on empty rows above them.
  useLayoutEffect(() => {
    const el = scroller.current!;
    const [lo, hi] = PART_RANGES[part];
    const all = project.parts[part].notes.map((n) => n.pitch);
    const mid = all.length ? (Math.min(...all) + Math.max(...all)) / 2 : (lo + hi) / 2;
    el.scrollTop = (TOP - mid) * ROW - (el.clientHeight - HEAD) / 2;
  }, [part]);

  useEffect(() => {
    let frame = 0;
    const tick = () => {
      const s = props.status.current, x = s.beat * zoom;
      head.current?.setAttribute("transform", `translate(${x} 0)`);
      const el = scroller.current;
      if (el && s.playing && props.follow) {
        const view = el.clientWidth - KEYS;
        if (x < el.scrollLeft || x > el.scrollLeft + view * 0.9) el.scrollLeft = Math.max(0, x - view * 0.1);
      }
      frame = requestAnimationFrame(tick);
    };
    tick();
    return () => cancelAnimationFrame(frame);
  }, [zoom, props.follow, props.status]);

  const at = useCallback((e: { clientX: number; clientY: number }) => {
    const r = svg.current!.getBoundingClientRect();
    return { x: e.clientX - r.left, y: e.clientY - r.top };
  }, []);
  const snap = (b: number) => Math.round(b / grid) * grid;
  const pitchAt = (y: number) => Math.min(TOP, Math.max(LOW, TOP - Math.floor((y - HEAD) / ROW)));
  const tune = (p: number) => { const q = props.snapKey ? snapToScale(p, tonic, mode) : p; return Math.min(TOP, Math.max(LOW, q)); };

  const down = (e: React.PointerEvent<SVGSVGElement>) => {
    if (e.button !== 0) return;
    const { x, y } = at(e), beat = x / zoom, top = y - scroller.current!.scrollTop;
    if (top < RULER) return props.onSeek(Math.max(0, snap(beat)));
    if (top < BAR) return props.onTempo(Math.max(0, Math.floor(beat)), { x: e.clientX, y: e.clientY });
    if (top < HEAD) return props.onChord(Math.max(0, Math.floor(beat / 1) * 1), { x: e.clientX, y: e.clientY });
    const target = (e.target as Element).closest<SVGElement>("[data-note]");
    svg.current!.setPointerCapture(e.pointerId);
    if (target) {
      const owner = target.dataset.part as PartName, note = project.parts[owner].notes.find((n) => n.id === target.dataset.note)!;
      const adding = e.shiftKey || e.ctrlKey || e.metaKey;
      let ids = new Set(selected);
      if (owner !== part) { props.onPart(owner); ids = new Set([note.id]); }
      else if (!ids.has(note.id)) ids = adding ? ids.add(note.id) : new Set([note.id]);
      props.onSelect(ids);
      const right = (note.start + note.duration) * zoom;
      const edge = right - x < Math.min(e.pointerType === "touch" ? 16 : 8, note.duration * zoom * 0.35);
      setDrag({ kind: edge ? "resize" : "move", x, y, note, ids, moved: false, toggle: adding && selected.has(note.id) });
    } else if (tool === "draw") {
      const note: Note = { id: newId(), start: Math.max(0, Math.floor(beat / grid + 1e-6) * grid), duration: Math.max(grid, 1 / 4), pitch: tune(pitchAt(y)), velocity: 0.8 };
      setDrag({ kind: "new", note });
      setDraft(settle([...project.parts[part].notes, note], new Set([note.id])));
      props.onSelect(new Set([note.id]));
    } else {
      const keep = e.shiftKey ? new Set(selected) : new Set<string>();
      setDrag({ kind: "box", x, y, x2: x, y2: y, keep });
      if (!e.shiftKey) props.onSelect(new Set());
    }
  };

  const move = (e: React.PointerEvent<SVGSVGElement>) => {
    if (!drag) return;
    const { x, y } = at(e), base = project.parts[part].notes;
    if (drag.kind === "box") {
      setDrag({ ...drag, x2: x, y2: y });
      const [a, b] = [Math.min(drag.x, x) / zoom, Math.max(drag.x, x) / zoom], [lo, hi] = [pitchAt(Math.max(drag.y, y)), pitchAt(Math.min(drag.y, y))];
      props.onSelect(new Set([...drag.keep, ...base.filter((n) => n.start < b && n.start + n.duration > a && n.pitch >= lo && n.pitch <= hi).map((n) => n.id)]));
    } else if (drag.kind === "new") {
      const n = { ...drag.note, pitch: tune(pitchAt(y)), duration: Math.max(grid, snap(x / zoom) - drag.note.start) };
      setDraft(settle([...base, n], new Set([n.id])));
    } else {
      if (!drag.moved && Math.hypot(x - drag.x, y - drag.y) < 4) return;
      if (!drag.moved) setDrag({ ...drag, moved: true });
      if (drag.kind === "resize") {
        const d = snap(drag.note.start + drag.note.duration + (x - drag.x) / zoom) - drag.note.start - drag.note.duration;
        setDraft(settle(base.map((n) => (drag.ids.has(n.id) ? { ...n, duration: Math.max(Math.min(grid, n.duration), n.duration + d) } : n)), drag.ids));
      } else {
        const first = Math.min(...base.filter((n) => drag.ids.has(n.id)).map((n) => n.start));
        const dt = Math.max(-first, snap(drag.note.start + (x - drag.x) / zoom) - drag.note.start);
        const dp = Math.round((drag.y - y) / ROW);
        setDraft(settle(base.map((n) => (drag.ids.has(n.id) ? { ...n, start: n.start + dt, pitch: dp ? tune(n.pitch + dp) : n.pitch } : n)), drag.ids));
      }
    }
  };
  const up = (e: React.PointerEvent<SVGSVGElement>) => {
    if (drag && draft && (drag.kind === "new" || (drag.kind !== "box" && drag.moved))) props.onNotes(part, draft.filter(newNoteOk));
    else if (drag && "ids" in drag && !drag.moved) {
      if (drag.toggle) props.onSelect(new Set([...drag.ids].filter((i) => i !== drag.note.id)));
      else if (!(e.shiftKey || e.ctrlKey || e.metaKey)) props.onSelect(new Set([drag.note.id]));
    }
    setDrag(null);
    setDraft(null);
  };

  const lines = useMemo(() => {
    const out = [], step = zoom * grid < 7 ? 1 : grid;
    for (let b = 0; b <= beats + 1e-6; b += step) {
      const bar = Math.abs(b / project.beats_per_bar - Math.round(b / project.beats_per_bar)) < 1e-6;
      out.push(<line key={b} x1={b * zoom} x2={b * zoom} y1={bar ? 0 : HEAD} y2={height} className={bar ? "bar" : Number.isInteger(b) ? "beat" : "sub"} />);
    }
    return out;
  }, [beats, zoom, grid, project.beats_per_bar, height]);

  const barNumbers = useMemo(() => Array.from({ length: Math.round(beats / project.beats_per_bar) }, (_, i) =>
    <text key={i} x={i * project.beats_per_bar * zoom + 4} y={15} className="barno">{i + 1}</text>), [beats, zoom, project.beats_per_bar]);

  // A learned slide can hold hundreds of tiny steps: label only what fits.
  const tempoMarks = useMemo(() => {
    let free = -Infinity;
    return props.tempos.map((t, i) => {
      const x = t.start * zoom, last = i === props.tempos.length - 1, roomy = x >= free;
      if (!roomy && !last) return null;
      if (roomy) free = x + 48;
      return <g key={t.start} className="tempo"><line x1={x + 0.5} x2={x + 0.5} y1={RULER + 3} y2={BAR - 2} />{roomy && <text x={x + 4} y={RULER + 15}>{t.glide ? "↝ " : ""}{Math.round(t.bpm * 10) / 10}</text>}</g>;
    });
  }, [props.tempos, zoom]);

  const draw = (n: Note, p: PartName, active: boolean, syl?: Syllable) => {
    const x = n.start * zoom, w = Math.max(3, n.duration * zoom - 1.5), y = HEAD + (TOP - n.pitch) * ROW;
    const label = syl ? (syl.melisma ? "–" : syl.index === 0 && syl.count === 1 ? syl.word : `${syl.index ? "·" : ""}${syl.index === 0 ? syl.word : syl.index + 1}`) : "";
    return (
      <g key={n.id} data-note={n.id} data-part={p} className={`note ${p} ${active ? "" : "ghost"} ${selected.has(n.id) && active ? "sel" : ""} ${outOfRange(p, n.pitch) ? "far" : ""}`}>
        <rect x={x} y={y + 0.5} width={w} height={ROW - 1} rx={3} />
        {active && label && <svg x={x} y={y} width={w} height={ROW}><text x={5} y={11.5}>{label}</text></svg>}
        {active && n.breath && <text x={x + w - 1} y={y - 1} className="breath">’</text>}
      </g>
    );
  };

  return (
    <div className="roll" ref={scroller} onScroll={(e) => pinned.current?.setAttribute("transform", `translate(0 ${e.currentTarget.scrollTop})`)}>
      <div className="keys" style={{ height }}>
        <div className="corner"><span>Bar</span><span>Tempo</span><span>Chords</span></div>
        {Array.from({ length: TOP - LOW + 1 }, (_, i) => TOP - i).map((p) => (
          <div key={p} className={[1, 3, 6, 8, 10].includes(p % 12) ? "key black" : "key"}>{p % 12 === 0 || p === 69 ? pitchName(p) : ""}</div>
        ))}
      </div>
      <svg ref={svg} width={width} height={height} className={`sheet ${tool}`} role="application" aria-label={`Piano roll, ${beats / project.beats_per_bar} bars`}
        onPointerDown={down} onPointerMove={move} onPointerUp={up} onPointerCancel={() => { setDrag(null); setDraft(null); }}>
        <KeyRows width={width} tonic={tonic} mode={mode} range={PART_RANGES[part]} height={height} />
        {lines}
        {PARTS.filter((p) => p !== part).map((p) => <g key={p}>{project.parts[p].notes.map((n) => draw(n, p, false))}</g>)}
        <g>{notes.map((n, i) => draw(n, part, true, draft ? undefined : props.syllables[part]?.[i]))}</g>
        {drag?.kind === "box" && <rect className="box" x={Math.min(drag.x, drag.x2)} y={Math.min(drag.y, drag.y2)} width={Math.abs(drag.x2 - drag.x)} height={Math.abs(drag.y2 - drag.y)} />}
        <g ref={pinned}>
        <rect className="ruler" width={width} height={RULER} />
        <rect className="tempobar" y={RULER} width={width} height={TEMPO} />
        <rect className="chordbar" y={BAR} width={width} height={CHORDS} />
        {barNumbers}
        {tempoMarks}
        {project.chords.map((c, i) => {
          const next = project.chords[i + 1]?.start ?? beats;
          return <g key={c.start} className="chord"><rect x={c.start * zoom + 1} y={BAR + 3} width={Math.max(4, (next - c.start) * zoom - 2)} height={CHORDS - 6} rx={3} /><text x={c.start * zoom + 7} y={BAR + 20}>{c.symbol}</text></g>;
        })}
        </g>
        <line ref={head} className="playhead" y1={0} y2={height} />
      </svg>
    </div>
  );
}
