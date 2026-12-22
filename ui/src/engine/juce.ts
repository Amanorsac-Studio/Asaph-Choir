// Talks to the C++ engine through JUCE's WebView event bridge.
import type { Project } from "../model/project";
import type { TempoChange } from "../model/tempo";
import type { Engine, Reply, Status } from "./types";

interface Backend { addEventListener(id: string, fn: (v: unknown) => void): void; emitEvent(id: string, v: unknown): void }
declare global { interface Window { __JUCE__?: { backend: Backend } } }

export const inPlugin = () => !!window.__JUCE__?.backend;

export class JuceEngine implements Engine {
  onStatus: Engine["onStatus"] = () => {};
  onProject: Engine["onProject"] = () => {};
  onTempo: Engine["onTempo"] = () => {};
  private next = 1;
  private waiting = new Map<number, (r: Reply) => void>();
  private backend = window.__JUCE__!.backend;

  constructor() {
    this.backend.addEventListener("asaph", (raw) => {
      const m = raw as { id?: number; type?: string; data: unknown };
      if (m.type === "status") this.onStatus(m.data as Status);
      else if (m.type === "project") this.onProject(m.data);
      else if (m.type === "tempo") this.onTempo(m.data as TempoChange[]);
      else if (m.id) {
        this.waiting.get(m.id)?.((m.data ?? {}) as Reply);
        this.waiting.delete(m.id);
      }
    });
  }
  private send(type: string, data: unknown = {}): Promise<Reply> {
    const id = this.next++;
    return new Promise((done) => {
      this.waiting.set(id, done);
      this.backend.emitEvent("asaph", { id, type, data });
    });
  }
  async init() {
    const r = await this.send("ready");
    return { project: r.project, plugin: !r.standalone };
  }
  setProject(p: Project) { return this.send("project", p); }
  command(request: Record<string, unknown>) { return this.send("command", request); }
  play(beat: number) { void this.send("play", { beat }); }
  stop() { void this.send("stop"); }
  async exportStems() {
    const r = await this.send("export");
    if (r.error) throw new Error(r.error);
    return r.cancelled ? "" : `Saved ${r.files} WAV files to ${r.folder}.`;
  }
  async save(p: Project) {
    const r = await this.send("save", p);
    if (r.error) throw new Error(r.error);
    return r.cancelled ? "" : "Project saved.";
  }
  async open() {
    const r = await this.send("open");
    if (r.error) throw new Error(r.error);
    return r.cancelled ? null : r.project;
  }
}
