import { useEffect, useState, type ReactNode } from "react";

export function Slider({ id, label, value, min = 0, max = 1, step = 0.01, show, onChange, disabled }: {
  id: string; label: string; value: number; min?: number; max?: number; step?: number;
  show?: (v: number) => string; onChange: (v: number) => void; disabled?: boolean;
}) {
  return (
    <label className="slider" htmlFor={id}>
      <span>{label}</span>
      <output>{show ? show(value) : `${Math.round((value - min) / (max - min) * 100)}%`}</output>
      <input id={id} type="range" min={min} max={max} step={step} value={value} disabled={disabled} onChange={(e) => onChange(Number(e.target.value))} />
    </label>
  );
}

/** Text field that applies on Enter or when you leave it, so half-typed values never reach the engine. */
export function Field({ id, label, value, onCommit, maxLength, className, type = "text", hideLabel }: {
  id: string; label: string; value: string; onCommit: (v: string) => void; maxLength: number; className?: string; type?: string; hideLabel?: boolean;
}) {
  const [draft, setDraft] = useState(value);
  useEffect(() => setDraft(value), [value]);
  const commit = () => { if (draft !== value) onCommit(draft); setDraft(value); };
  return (
    <label className={`field ${className ?? ""}`} htmlFor={id}>
      <span className={hideLabel ? "sr" : ""}>{label}</span>
      <input id={id} type={type} value={draft} maxLength={maxLength} autoComplete="off" spellCheck={false}
        onChange={(e) => setDraft(e.target.value)} onBlur={commit}
        onKeyDown={(e) => { if (e.key === "Enter") e.currentTarget.blur(); if (e.key === "Escape") { setDraft(value); } }} />
    </label>
  );
}

export function Pick({ id, label, value, options, onChange }: {
  id: string; label: string; value: string; options: (string | [string, string])[]; onChange: (v: string) => void;
}) {
  return (
    <label className="field" htmlFor={id}>
      <span>{label}</span>
      <select id={id} value={value} onChange={(e) => onChange(e.target.value)}>
        {options.map((o) => { const [v, t] = typeof o === "string" ? [o, o] : o; return <option key={v} value={v}>{t}</option>; })}
      </select>
    </label>
  );
}

export function Btn({ children, on, ...rest }: { children: ReactNode; on?: boolean } & React.ButtonHTMLAttributes<HTMLButtonElement>) {
  return <button type="button" aria-pressed={on} {...rest}>{children}</button>;
}
