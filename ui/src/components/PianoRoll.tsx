// Minimal interactive piano roll (Phase 3 step 2 starting point):
// click to draw, click a note to delete. Drag/resize/lyrics come next.
import { useRef } from "react";
import {
  addNote,
  outOfRange,
  PART_COLORS,
  type Note,
  type PartName,
} from "../model/notes";

const BEAT_W = 48;
const PITCH_H = 12;
const LOW = 36;
const HIGH = 84;

interface Props {
  part: PartName;
  notes: Note[];
  onChange: (notes: Note[]) => void;
}

export function PianoRoll({ part, notes, onChange }: Props) {
  const nextId = useRef(1);

  const handleClick = (e: React.MouseEvent<SVGSVGElement>) => {
    const rect = e.currentTarget.getBoundingClientRect();
    const beat = Math.floor(((e.clientX - rect.left) / BEAT_W) * 2) / 2;
    const pitch = HIGH - Math.floor((e.clientY - rect.top) / PITCH_H);
    onChange(
      addNote(notes, {
        id: `n${nextId.current++}`,
        start: beat,
        duration: 1,
        pitch,
      }),
    );
  };

  const height = (HIGH - LOW + 1) * PITCH_H;
  const width = 64 * BEAT_W;

  return (
    <div style={{ overflow: "auto", flex: 1, border: "1px solid #ccc" }}>
      <svg width={width} height={height} onClick={handleClick}>
        {Array.from({ length: HIGH - LOW + 1 }, (_, i) => {
          const pitch = HIGH - i;
          const black = [1, 3, 6, 8, 10].includes(pitch % 12);
          return (
            <rect
              key={pitch}
              x={0}
              y={i * PITCH_H}
              width={width}
              height={PITCH_H}
              fill={black ? "#f3f3f3" : "#fff"}
              stroke="#eee"
            />
          );
        })}
        {Array.from({ length: 65 }, (_, b) => (
          <line
            key={b}
            x1={b * BEAT_W}
            y1={0}
            x2={b * BEAT_W}
            y2={height}
            stroke={b % 4 === 0 ? "#bbb" : "#e8e8e8"}
          />
        ))}
        {notes.map((note) => (
          <rect
            key={note.id}
            x={note.start * BEAT_W}
            y={(HIGH - note.pitch) * PITCH_H + 1}
            width={note.duration * BEAT_W - 2}
            height={PITCH_H - 2}
            rx={2}
            fill={PART_COLORS[part]}
            opacity={outOfRange(part, note.pitch) ? 0.45 : 0.9}
            stroke={outOfRange(part, note.pitch) ? "#c00" : "none"}
            onClick={(e) => {
              e.stopPropagation();
              onChange(notes.filter((n) => n.id !== note.id));
            }}
          />
        ))}
      </svg>
    </div>
  );
}
