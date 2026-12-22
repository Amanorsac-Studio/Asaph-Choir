// WAV and ZIP encoders for the browser preview (the plugin writes files in C++).
export function encodeWav(left: Float32Array, right: Float32Array, rate: number): Uint8Array {
  const n = left.length;
  const out = new Uint8Array(44 + n * 6);
  const v = new DataView(out.buffer);
  const tag = (at: number, s: string) => { for (let i = 0; i < 4; i++) out[at + i] = s.charCodeAt(i); };
  tag(0, "RIFF"); v.setUint32(4, 36 + n * 6, true); tag(8, "WAVE"); tag(12, "fmt ");
  v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 2, true); v.setUint32(24, rate, true);
  v.setUint32(28, rate * 6, true); v.setUint16(32, 6, true); v.setUint16(34, 24, true); tag(36, "data"); v.setUint32(40, n * 6, true);
  let at = 44;
  for (let i = 0; i < n; i++)
    for (const ch of [left, right]) {
      const s = Math.round(Math.max(-1, Math.min(1, ch[i])) * 8388607);
      out[at++] = s; out[at++] = s >> 8; out[at++] = s >> 16;
    }
  return out;
}

const CRC = Uint32Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n; });
function crc32(d: Uint8Array) { let c = ~0; for (let i = 0; i < d.length; i++) c = CRC[(c ^ d[i]) & 255] ^ (c >>> 8); return ~c >>> 0; }

/** Uncompressed ZIP (audio does not shrink anyway). */
export function zip(files: { name: string; data: Uint8Array }[]): Blob {
  const chunks: Uint8Array[] = [], central: Uint8Array[] = [];
  let at = 0, dirSize = 0;
  for (const f of files) {
    const name = new TextEncoder().encode(f.name), crc = crc32(f.data);
    const head = (size: number, sig: number, base: number) => {
      const b = new Uint8Array(size + name.length), v = new DataView(b.buffer);
      v.setUint32(0, sig, true);
      v.setUint16(base, 20, true); v.setUint16(base + 2, 0x800, true); v.setUint16(base + 8, 0x21, true);
      v.setUint32(base + 10, crc, true); v.setUint32(base + 14, f.data.length, true); v.setUint32(base + 18, f.data.length, true);
      v.setUint16(base + 22, name.length, true);
      b.set(name, size);
      return [b, v] as const;
    };
    const [local] = head(30, 0x04034b50, 4);
    const [dir, dv] = head(46, 0x02014b50, 6);
    dv.setUint16(4, 20, true); dv.setUint32(42, at, true);
    chunks.push(local, f.data); central.push(dir);
    at += local.length + f.data.length; dirSize += dir.length;
  }
  const end = new Uint8Array(22), v = new DataView(end.buffer);
  v.setUint32(0, 0x06054b50, true); v.setUint16(8, files.length, true); v.setUint16(10, files.length, true);
  v.setUint32(12, dirSize, true); v.setUint32(16, at, true);
  return new Blob([...chunks, ...central, end] as BlobPart[], { type: "application/zip" });
}

interface Downloads { save(o: { filename: string; data: Blob }): Promise<unknown> }
declare global { interface Window { claude?: { use(name: string): Promise<unknown> } } }

export async function download(filename: string, data: Blob): Promise<boolean> {
  if (window.claude) {
    const d = (await window.claude.use("downloads")) as Downloads | null;
    if (!d) throw new Error("Saving files is not available in this view.");
    try { await d.save({ filename, data }); return true; } catch (e) {
      const { code, message } = e as { code?: string; message?: string };
      if (code === "declined") return false;
      throw new Error(message || "The file could not be saved.");
    }
  }
  const a = document.createElement("a");
  a.href = URL.createObjectURL(data);
  a.download = filename;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
  return true;
}
export const fileName = (title: string, ext: string) => `${title.replace(/[^A-Za-z0-9 _-]/g, "").trim().slice(0, 60) || "Untitled"}${ext}`;
