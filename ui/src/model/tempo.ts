// Beats <-> seconds when the tempo changes. Same maths as engine-core/src/tempo.cpp.
export interface TempoChange { start: number; bpm: number; glide?: boolean }  // glide: slide here from the tempo before

export class TempoMap {
  readonly points: TempoChange[];
  private at = [0];
  constructor(base: number, changes: readonly TempoChange[] = []) {
    this.points = [{ start: 0, bpm: base }];
    for (const c of [...changes].sort((a, b) => a.start - b.start)) {
      if (c.start <= this.points[this.points.length - 1].start) this.points.pop();
      this.points.push(c);
    }
    for (let i = 1; i < this.points.length; i++) this.at.push(this.at[i - 1] + this.span(i - 1, this.points[i].start - this.points[i - 1].start));
  }
  private slope(i: number) {
    const a = this.points[i], b = this.points[i + 1];
    return b?.glide ? (b.bpm - a.bpm) / (b.start - a.start) : 0;
  }
  private span(i: number, beats: number) {
    const { bpm } = this.points[i], k = beats > 0 ? this.slope(i) : 0;
    return Math.abs(k) < 1e-9 ? (60 * beats) / bpm : (60 / k) * Math.log1p((k * beats) / bpm);
  }
  private find(list: (i: number) => number, v: number) {
    let lo = 0, hi = this.points.length - 1;
    while (lo < hi) { const m = (lo + hi + 1) >> 1; if (list(m) <= v) lo = m; else hi = m - 1; }
    return lo;
  }
  seconds(beat: number) {
    const i = this.find((n) => this.points[n].start, beat);
    return this.at[i] + this.span(i, beat - this.points[i].start);
  }
  beats(seconds: number) {
    const i = this.find((n) => this.at[n], seconds), { start, bpm } = this.points[i];
    const d = seconds - this.at[i], k = d > 0 ? this.slope(i) : 0;
    return start + (Math.abs(k) < 1e-9 ? (d * bpm) / 60 : (bpm / k) * Math.expm1((k * d) / 60));
  }
  bpm(beat: number) {
    const i = this.find((n) => this.points[n].start, beat);
    return this.points[i].bpm + this.slope(i) * Math.max(0, beat - this.points[i].start);
  }
}
