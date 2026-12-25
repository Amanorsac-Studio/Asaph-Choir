// Browser preview: the same C++ engine compiled to WebAssembly, run in workers,
// with Web Audio standing in for the plugin's player.
import type { Project } from "../model/project";
import { STRIP_LABELS } from "../model/project";
import { TempoMap } from "../model/tempo";
import { download, encodeWav, fileName, zip } from "./files";
import { IDLE, type Engine, type Reply } from "./types";

const RATE = 48000;
const BUS_NAMES = ["Mix", STRIP_LABELS.S, STRIP_LABELS.A, STRIP_LABELS.T, STRIP_LABELS.B, STRIP_LABELS.C];
interface Message { id: number; op: string; text?: string; rate?: number; index?: number }
interface Answer { id: number; reply?: Reply; left?: Float32Array; right?: Float32Array; failed?: string }

/** Talks to a worker, or runs the worker's own code on the page if workers are blocked. */
class Link {
  private next = 1;
  private waiting = new Map<number, { ok: (a: Answer) => void; bad: (e: Error) => void; message: Message }>();
  private post: (m: Message) => void = () => {};
  private fellBack = false;

  constructor() {
    try {
      const w = new Worker("engine-worker.js");
      w.onmessage = (e) => this.receive(e.data as Answer);
      w.onerror = (e) => { e.preventDefault(); w.terminate(); this.fallBack(); };
      this.post = (m) => w.postMessage(m);
    } catch { this.fallBack(); }
  }
  private receive(a: Answer) {
    const w = this.waiting.get(a.id);
    this.waiting.delete(a.id);
    if (a.failed) w?.bad(new Error(a.failed)); else w?.ok(a);
  }
  private fallBack() {
    if (this.fellBack) return;
    this.fellBack = true;
    const early: Message[] = [];
    this.post = (m) => early.push(m);
    void pageEngine().then((run) => {
      this.post = (m) => setTimeout(() => this.receive(run(m)), 0);
      const again = [...this.waiting.values()].map((w) => w.message);
      again.forEach(this.post);
    }, (e: Error) => { for (const w of this.waiting.values()) w.bad(e); this.post = (m) => this.receive({ id: m.id, failed: e.message }); });
  }
  ask(op: string, rest: Omit<Message, "id" | "op">): Promise<Answer> {
    return new Promise((ok, bad) => {
      const message = { id: this.next++, op, ...rest };
      this.waiting.set(message.id, { ok, bad, message });
      this.post(message);
    });
  }
}

interface Wasm {
  _asaph_render(i: number): number; _asaph_channel(c: number): number; _asaph_plan(p: number, r: number): number;
  _asaph_command(p: number): number; _free(p: number): void; stringToNewUTF8(s: string): number; UTF8ToString(p: number): string; HEAPF32: Float32Array;
}
const script = (src: string) => new Promise<void>((ok, bad) => {
  const s = document.createElement("script");
  s.src = src; s.onload = () => ok(); s.onerror = () => bad(new Error("The singing engine could not be loaded."));
  document.head.append(s);
});
let page: Promise<(m: Message) => Answer> | undefined;
const pageEngine = () => page ??= (async () => {
  const make = async (src: string) => { await script(src); return (window as unknown as { AsaphEngine(): Promise<Wasm> }).AsaphEngine(); };
  const e = await make("engine.js").catch(() => make("engine-plain.js"));
  return (m: Message): Answer => {
    try {
      if (m.op === "render") {
        const n = e._asaph_render(m.index!);
        const ch = (c: number) => { const p = e._asaph_channel(c) >> 2; return e.HEAPF32.slice(p, p + n); };
        return { id: m.id, left: ch(0), right: ch(1) };
      }
      const p = e.stringToNewUTF8(m.text!);
      const reply = JSON.parse(e.UTF8ToString(m.op === "plan" ? e._asaph_plan(p, m.rate!) : e._asaph_command(p))) as Reply;
      e._free(p);
      return { id: m.id, reply };
    } catch (x) { return { id: m.id, failed: String(x) }; }
  };
})();

interface Phrase { bus: number; start: number; end: number; key: string }
const CACHE_BYTES = 500e6;

export class BrowserEngine implements Engine {
  onStatus: Engine["onStatus"] = () => {};
  onProject: Engine["onProject"] = () => {};
  onTempo: Engine["onTempo"] = () => {};
  private links: Link[] = [];
  private busy: boolean[] = [];
  private running = new Set<string>();
  private plan: Phrase[] = [];
  private known = new Set<string>();
  private gains = [1, 1, 1, 1, 1, 1];
  private preroll = 0.25;
  private generation = 0;   // newest plan sent to the workers
  private adopted = 0;      // newest plan they have all confirmed
  private cache = new Map<string, AudioBuffer>();
  private bytes = 0;
  private ctx?: AudioContext;
  private strips: { gain: GainNode; meter: AnalyserNode }[] = [];
  private sounding = new Map<string, { node: AudioBufferSourceNode; fade: GainNode }>();
  private playing = false;
  private origin = 0;       // context time of song second 0
  private parked = 0;
  private tempo = new TempoMap(76);   // of the plan being played
  private failure = "";

  async init() {
    const count = Math.max(1, Math.min(4, (navigator.hardwareConcurrency || 2) - 1));
    for (let i = 0; i < count; i++) { this.links.push(new Link()); this.busy.push(false); }
    const tick = () => { this.report(); requestAnimationFrame(tick); };
    tick();
    await this.links[0].ask("command", { text: '{"cmd":"chord","symbol":"C"}' });
    return { project: null, plugin: false };
  }
  async command(request: Record<string, unknown>) {
    return (await this.links[0].ask("command", { text: JSON.stringify(request) })).reply ?? {};
  }
  async setProject(p: Project) {
    const mine = ++this.generation, text = JSON.stringify(p);
    // Every worker needs the plan, and messages stay in order, so renders that follow match it.
    const replies = await Promise.all(this.links.map((l) => l.ask("plan", { text, rate: RATE })));
    if (mine !== this.generation) return {};
    const r = replies[0].reply!;
    if (r.error) { this.adopted = mine; this.plan = []; return r; }
    this.adopted = mine;
    // A new tempo keeps the beat, not the clock time.
    const tempo = new TempoMap(p.tempo_bpm, p.tempo_changes), here = this.seconds(), there = tempo.seconds(this.tempo.beats(here));
    this.tempo = tempo;
    if (Math.abs(there - here) > 1e-4) { this.parked = there; this.origin -= there - here; if (this.playing) this.silence(); }
    this.known = new Set(this.plan.map((x) => x.key));
    this.plan = r.phrases as Phrase[];
    this.gains = r.gains as number[];
    this.preroll = r.preroll as number;
    this.applyGains();
    if (this.playing) this.schedule();
    this.pump();
    return {};
  }

  private pump() {
    // An index only means something against the plan the worker holds.
    if (this.adopted !== this.generation) return;
    const now = this.seconds();
    const rank = (p: Phrase) => (p.end >= now ? p.start - now : 1e5 + p.start) + (this.known.has(p.key) ? 1e6 : 0) + (p.bus === 5 ? 1e7 : 0);
    const todo = this.plan.map((p, index) => ({ p, index }))
      .filter(({ p }) => !this.cache.has(p.key) && !this.running.has(p.key)).sort((a, b) => rank(a.p) - rank(b.p));
    this.links.forEach((link, i) => {
      if (this.busy[i]) return;
      // Worker 0 also answers the buttons, so it skips the slow crowd renders.
      const at = !i && this.links.length > 1 ? todo.findIndex((t) => t.p.bus !== 5) : 0;
      const job = at < 0 ? undefined : todo.splice(at, 1)[0];
      if (!job) return;
      const { p, index } = job;
      this.busy[i] = true;
      this.running.add(p.key);
      link.ask("render", { index }).then((a) => {
        if (a.left?.length) this.store(p.key, a.left, a.right!);
      }, (e: Error) => { this.failure = e.message; }).finally(() => {
        this.busy[i] = false;
        this.running.delete(p.key);
        if (this.playing) this.schedule();
        if (!this.failure) this.pump();
      });
    });
  }
  private store(key: string, left: Float32Array, right: Float32Array) {
    const b = new AudioBuffer({ length: left.length, numberOfChannels: 2, sampleRate: RATE });
    b.copyToChannel(left as Float32Array<ArrayBuffer>, 0);
    b.copyToChannel(right as Float32Array<ArrayBuffer>, 1);
    this.cache.set(key, b);
    this.bytes += left.length * 8;
    const inUse = new Set(this.plan.map((p) => p.key));
    for (const [k, old] of this.cache) {
      if (this.bytes < CACHE_BYTES) break;
      if (inUse.has(k)) continue;
      this.cache.delete(k);
      this.bytes -= old.length * 8;
    }
  }

  private audio() {
    if (this.ctx) return this.ctx;
    const ctx = (this.ctx = new AudioContext({ sampleRate: RATE, latencyHint: "interactive" }));
    const limiter = ctx.createWaveShaper();
    limiter.curve = Float32Array.from({ length: 8193 }, (_, i) => { // same curve as the plugin, input range +/-4
      const x = (i / 4096 - 1) * 4, a = Math.abs(x);
      return a <= 0.8 ? x : Math.sign(x) * (0.8 + 0.2 * Math.tanh((a - 0.8) / 0.2));
    });
    const drive = ctx.createGain();
    drive.gain.value = 0.25;
    for (let b = 0; b < 6; b++) {
      const gain = ctx.createGain(), meter = ctx.createAnalyser();
      meter.fftSize = 1024;
      this.strips.push({ gain, meter });
      if (b) { gain.connect(meter); gain.connect(this.strips[0].gain); }
    }
    this.strips[0].gain.connect(drive).connect(limiter);
    limiter.connect(this.strips[0].meter);
    limiter.connect(ctx.destination);
    this.applyGains();
    return ctx;
  }
  private applyGains() {
    this.strips.forEach((s, b) => s.gain.gain.setTargetAtTime(this.gains[b], this.ctx!.currentTime, 0.015));
  }
  private seconds() { return this.playing && this.ctx ? Math.max(0, this.ctx.currentTime - this.origin) : this.parked; }

  play(beat: number) {
    const from = this.tempo.seconds(beat);
    const ctx = this.audio();
    void ctx.resume();
    this.silence();
    this.origin = ctx.currentTime + 0.06 - from;
    this.playing = true;
    this.schedule();
  }
  stop() { this.parked = this.seconds(); this.playing = false; this.silence(); }
  private silence() { for (const k of [...this.sounding.keys()]) this.drop(k); }
  private drop(k: string) {
    const s = this.sounding.get(k)!, t = this.ctx!.currentTime;
    s.fade.gain.setTargetAtTime(0, t, 0.006);
    s.node.stop(t + 0.05);
    this.sounding.delete(k);
  }
  private schedule() {
    const ctx = this.ctx!, now = ctx.currentTime, want = new Set<string>();
    for (const p of this.plan) {
      const audio = this.cache.get(p.key), begin = this.origin + p.start - this.preroll;
      if (!audio || begin + audio.duration <= now) continue;
      const id = `${p.bus}:${p.key}:${p.start.toFixed(4)}`;
      want.add(id);
      if (this.sounding.has(id)) continue;
      const node = ctx.createBufferSource(), fade = ctx.createGain();
      node.buffer = audio;
      node.connect(fade).connect(this.strips[p.bus].gain);
      const at = Math.max(now, begin);
      fade.gain.setValueAtTime(0, at);
      fade.gain.linearRampToValueAtTime(1, at + 0.012);
      node.start(at, Math.max(0, at - begin));
      this.sounding.set(id, { node, fade });
    }
    for (const k of [...this.sounding.keys()]) if (!want.has(k)) this.drop(k);
  }

  private wave = new Float32Array(1024);
  private report() {
    const seconds = this.seconds();
    const end = this.plan.reduce((m, p) => Math.max(m, p.end), 0) + (this.plan.some((p) => p.bus === 5) ? 4 : 1);
    if (this.playing && this.plan.length && seconds > end) { this.stop(); this.parked = 0; }
    const phrases = this.plan.map((p) => ({ bus: p.bus, start: p.start, end: p.end, ready: this.cache.has(p.key) }));
    this.onStatus({
      ...IDLE, playing: this.playing, seconds: this.seconds(), beat: this.tempo.beats(this.seconds()), phrases, remaining: phrases.filter((p) => !p.ready).length,
      peaks: this.strips.length && this.playing ? this.strips.map((s) => { s.meter.getFloatTimeDomainData(this.wave); let k = 0; for (const v of this.wave) k = Math.max(k, Math.abs(v)); return k; }) : IDLE.peaks,
    });
  }

  async exportStems(project: Project) {
    while (this.plan.some((p) => !this.cache.has(p.key))) {
      if (this.failure) throw new Error(this.failure);
      await new Promise((r) => setTimeout(r, 100));
    }
    if (!this.plan.length) throw new Error("There is nothing to export yet.");
    const clips = this.plan.map((p) => ({ p, a: this.cache.get(p.key)!, at: Math.round((p.start - this.preroll) * RATE) }));
    const length = Math.max(...clips.map((c) => c.at + c.a.length));
    const files: { name: string; data: Uint8Array }[] = [];
    for (let bus = 0; bus < 6; bus++) {
      const mine = clips.filter((c) => !bus || c.p.bus === bus);
      if (!mine.length) continue;
      const out = [new Float32Array(length), new Float32Array(length)];
      for (const c of mine) {
        const g = this.gains[c.p.bus] * (bus ? 1 : this.gains[0]);
        out.forEach((o, ch) => { const s = c.a.getChannelData(ch); for (let i = Math.max(0, -c.at); i < s.length; i++) o[c.at + i] += s[i] * g; });
      }
      if (!bus) {
        let peak = 0;
        for (const o of out) for (const v of o) peak = Math.max(peak, Math.abs(v));
        if (peak > 0.98) for (const o of out) for (let i = 0; i < o.length; i++) o[i] *= 0.98 / peak;
      }
      files.push({ name: `${BUS_NAMES[bus]}.wav`, data: encodeWav(out[0], out[1], RATE) });
    }
    return (await download(fileName(project.title, " stems.zip"), zip(files))) ? `Exported ${files.length} WAV files in one ZIP.` : "";
  }
  async save(p: Project) {
    return (await download(fileName(p.title, ".json"), new Blob([JSON.stringify(p)], { type: "application/json" }))) ? "Project saved." : "";
  }
  open(): Promise<unknown | null> {
    return new Promise((ok, bad) => {
      const input = document.createElement("input");
      input.type = "file";
      input.accept = ".json,.asaph";
      input.oncancel = () => ok(null);
      input.onchange = async () => {
        const f = input.files?.[0];
        if (!f) return ok(null);
        if (f.size > 4_000_000) return bad(new Error("That file is too large."));
        try { ok(JSON.parse(await f.text())); } catch { bad(new Error("That file is not an Asaph Choir project.")); }
      };
      input.click();
    });
  }
}
