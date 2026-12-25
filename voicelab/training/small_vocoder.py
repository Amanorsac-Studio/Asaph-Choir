#!/usr/bin/env python3
"""small_vocoder.py - our own light last step: mel and pitch in, audio out.

BigVGAN sounds good but takes several times real time on an ordinary PC. This one is about fifty
times lighter because it does not have to invent the pitch: it is handed a pulse train at the sung
pitch and some noise, and only learns how each voice colours them.

  python small_vocoder.py pack DATASET_DIR OUT.npz              our recordings with their pitch
  python small_vocoder.py teach MELS.npz BIGVGAN_DIR OUT.npz    BigVGAN sings the app's own mels
  python small_vocoder.py train OUT_DIR HOURS PACK.npz...       (graphics card; resumes by itself)
  python small_vocoder.py export CHECKPOINT OUT.onnx

Trained only on our own recordings, plus audio BigVGAN (MIT) made from our own models.
"""
import json
import math
import sys
import time
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F
from torch import nn

SR, HOP, BINS = 44100, 512, 128
N, STEP = 1024, 256                                     # the synthesis frames: two per mel frame


# --- the driving signal; engine-core/src/singers.cpp makes the same one ---------------------------
def pulses(f0, start=None):
    """f0 in Hz per mel frame [B, T] -> pulse train [B, T*HOP], flat in spectrum, one pulse per cycle."""
    b, t = f0.shape
    x = (torch.arange(t * HOP, device=f0.device, dtype=torch.float64) + .5) / HOP - .5
    i = x.floor().clamp(0, t - 1).long()
    w = (x - i).clamp(0, 1)
    f = f0.double()
    inc = (f[:, i] * (1 - w) + f[:, (i + 1).clamp(max=t - 1)] * w) / SR
    p = torch.cumsum(inc, 1) + (0 if start is None else start.double()[:, None])
    p = p - p.floor()
    saw = 2 * p - 1
    a, c = p / inc, (p - 1) / inc
    saw = saw - torch.where(p < inc, a + a - a * a - 1, torch.where(p > 1 - inc, c * c + c + c + 1, 0.))
    return (F.pad(saw, (1, 0))[:, :-1] - saw).float()


class Block(nn.Module):
    def __init__(self, d, k):
        super().__init__()
        self.c = nn.Conv1d(d, d, 7, padding=3, groups=d)
        self.n = nn.LayerNorm(d, eps=1e-6)
        self.a, self.b = nn.Linear(d, 3 * d), nn.Linear(3 * d, d)
        self.g = nn.Parameter(torch.full((d,), k))

    def forward(self, x):
        return x + (self.g * self.b(F.gelu(self.a(self.n(self.c(x).transpose(1, 2)))))).transpose(1, 2)


class SmallVocoder(nn.Module):
    def __init__(self, dim=512, layers=10):
        super().__init__()
        self.shape = dict(dim=dim, layers=layers)
        k = N // 2 + 1
        n = torch.arange(N) / N
        win = .5 - .5 * torch.cos(2 * math.pi * n)
        ang = 2 * math.pi * torch.arange(k)[:, None] * n
        self.register_buffer("ana", (torch.cat([torch.cos(ang), -torch.sin(ang)]) * win)[:, None], persistent=False)
        syn = torch.cat([torch.cos(ang), -torch.sin(ang)]) * win / N
        syn[1:k - 1] *= 2
        syn[k + 1:-1] *= 2
        self.register_buffer("syn", syn[:, None], persistent=False)
        self.mel = nn.Conv1d(BINS, dim, 7, padding=3)
        self.up = nn.Conv1d(dim, dim, 3, padding=1)
        self.drive = nn.Conv1d(4 * k, dim, 1)
        self.blocks = nn.ModuleList(Block(dim, 1 / layers) for _ in range(layers))
        self.n = nn.LayerNorm(dim, eps=1e-6)
        self.out = nn.Linear(dim, 5 * k + 1)
        nn.init.trunc_normal_(self.out.weight, std=.002)
        nn.init.zeros_(self.out.bias)

    def forward(self, mel, drive):
        """mel [B, BINS, T], drive [B, 2, T*HOP] (pulses, white noise) -> audio [B, 1, T*HOP]"""
        k = N // 2 + 1
        pad = (N - STEP) // 2
        d = F.pad(drive, (pad, pad))
        p, w = F.conv1d(d[:, :1], self.ana, stride=STEP), F.conv1d(d[:, 1:], self.ana, stride=STEP) / 20
        x = self.mel(mel / 5 + 1)
        x = self.up(F.interpolate(x, scale_factor=2.0, mode="nearest")) + self.drive(torch.cat([p, w], 1))
        for b in self.blocks:
            x = b(x)
        o = self.out(self.n(x.transpose(1, 2))).transpose(1, 2)
        hr, hi, g, r, loud = o[:, :k], o[:, k:2 * k], o[:, 2 * k:3 * k], o[:, 3 * k:5 * k], o[:, 5 * k:]
        # The mel already says how loud each band is; start from that and learn the rest.
        env = torch.exp(F.interpolate(mel, scale_factor=2.0, mode="nearest").transpose(1, 2) @ self.spread + loud.transpose(1, 2)).transpose(1, 2)
        pr, pi = p[:, :k], p[:, k:]
        sr = env * (pr * (1 + hr) - pi * hi + w[:, :k] * g + r[:, :k])
        si = env * (pr * hi + pi * (1 + hr) + w[:, k:] * g + r[:, k:])
        y = F.conv_transpose1d(torch.cat([sr, si], 1), self.syn, stride=STEP) / 2
        return y[..., pad:-pad]

    def set_bands(self, fb):
        """fb: the mel filterbank [BINS, bins of a 2048 FFT]; keeps, per output bin, a blend of mel bands."""
        centre = (fb * np.arange(fb.shape[1])).sum(1) / fb.sum(1) / 2      # in our FFT's bins
        s = np.zeros((BINS, N // 2 + 1), "f4")
        for j in range(N // 2 + 1):
            i = np.clip(np.searchsorted(centre, j), 1, BINS - 1)
            w = np.clip((j - centre[i - 1]) / (centre[i] - centre[i - 1]), 0, 1)
            s[i - 1, j], s[i, j] = 1 - w, w
        self.register_buffer("spread", torch.from_numpy(s))
        return self


def filterbank(n_fft=2048, bins=BINS):
    import librosa
    return librosa.filters.mel(sr=SR, n_fft=n_fft, n_mels=bins, fmin=0, fmax=SR / 2).astype("f4")


class Mel(nn.Module):
    """BigVGAN's mel (and, with other sizes, the training loss's rulers)."""
    def __init__(self, n_fft=2048, hop=HOP, bins=BINS):
        super().__init__()
        self.n, self.h = n_fft, hop
        self.register_buffer("fb", torch.from_numpy(filterbank(n_fft, bins)))
        self.register_buffer("w", torch.hann_window(n_fft))

    def forward(self, y):
        p = (self.n - self.h) // 2
        s = torch.stft(F.pad(y[:, None], (p, p), mode="reflect")[:, 0], self.n, self.h, window=self.w, center=False, return_complex=True)
        return torch.log(torch.clamp(self.fb @ torch.sqrt(s.real ** 2 + s.imag ** 2 + 1e-9), min=1e-5))


# --- judges, as in HiFi-GAN and UnivNet ----------------------------------------------------------
wn = nn.utils.parametrizations.weight_norm


class ByPeriod(nn.Module):
    def __init__(self, p):
        super().__init__()
        c = [1, 32, 128, 512, 1024]
        self.p = p
        self.l = nn.ModuleList([wn(nn.Conv2d(a, b, (5, 1), (3, 1), (2, 0))) for a, b in zip(c, c[1:])] + [wn(nn.Conv2d(1024, 1024, (5, 1), 1, (2, 0)))])
        self.o = wn(nn.Conv2d(1024, 1, (3, 1), 1, (1, 0)))

    def forward(self, x):
        x = F.pad(x, (0, -x.shape[-1] % self.p), mode="reflect")
        x = x.view(x.shape[0], 1, -1, self.p)
        return judge(self, x)


class BySpectrum(nn.Module):
    def __init__(self, n):
        super().__init__()
        self.n = n
        self.register_buffer("w", torch.hann_window(n))
        self.l = nn.ModuleList([wn(nn.Conv2d(2, 32, (7, 5), padding=(3, 2)))] + [wn(nn.Conv2d(32, 32, (5, 3), (2, s), (2, 1))) for s in (1, 2, 1, 2)])
        self.o = wn(nn.Conv2d(32, 1, 3, padding=1))

    def forward(self, x):
        s = torch.stft(x[:, 0].float(), self.n, self.n // 4, window=self.w, return_complex=True)
        m = s.abs().clamp(min=1e-5)
        z = s / m * m ** .3                              # quiet parts count too
        return judge(self, torch.stack([z.real, z.imag], 1))


def judge(d, x):
    seen = []
    for l in d.l:
        x = F.leaky_relu(l(x), .1)
        seen.append(x)
    return d.o(x), seen


class Judges(nn.Module):
    def __init__(self):
        super().__init__()
        self.d = nn.ModuleList([ByPeriod(p) for p in (2, 3, 5, 7, 11)] + [BySpectrum(n) for n in (512, 1024, 2048, 4096)])

    def forward(self, x):
        return [d(x) for d in self.d]


# --- data ----------------------------------------------------------------------------------------
def pitch(y):
    """Continuous pitch per mel frame; gaps are bridged, as the app's melody model does."""
    import parselmouth
    s = parselmouth.Sound(y.astype("f8"), SR).to_pitch_ac(time_step=HOP / SR, pitch_floor=65, pitch_ceiling=1100, voicing_threshold=.5)
    t, f = s.xs(), s.selected_array["frequency"]
    if (f > 0).sum() < 10:
        return None
    n = len(y) // HOP
    return np.exp(np.interp((np.arange(n) + .5) * HOP / SR, t[f > 0], np.log(f[f > 0]))).astype("f4")


def _one(path):
    import soundfile as sf
    y, r = sf.read(path, dtype="float32")
    assert r == SR and y.ndim == 1, path
    y = y[:len(y) // HOP * HOP]
    f = pitch(y)
    return None if f is None else ((y * 32767).round().astype("i2"), f)


def pack(dataset, out):
    from multiprocessing import Pool
    files = sorted(Path(dataset).glob("*/raw/wavs/*"))
    with Pool() as p:
        got = [g for g in p.imap(_one, files, 8) if g]
    save(out, got)


def save(out, got, mel=None):
    np.savez(out, audio=np.concatenate([a for a, _ in got]), f0=np.concatenate([f for _, f in got]),
             frames=np.array([len(f) for _, f in got]), **({} if mel is None else {"mel": np.concatenate(mel, 1).astype("f2")}))
    print(out, len(got), "phrases,", round(sum(len(f) for _, f in got) * HOP / SR / 60, 1), "minutes")


@torch.inference_mode()
def teach(mels, folder, out):
    sys.path.insert(0, folder)
    import bigvgan
    from env import AttrDict
    h = AttrDict(json.loads((Path(folder) / "config.json").read_text()))
    m = bigvgan.BigVGAN(h, use_cuda_kernel=False)
    m.load_state_dict(torch.load(Path(folder) / "bigvgan_generator.pt", map_location="cpu", weights_only=True)["generator"])
    m.eval().remove_weight_norm()
    m.cuda()
    z = np.load(mels)
    got, kept, at, big, f0 = [], [], 0, z["mel"], z["f0"]
    for n in z["frames"]:
        x = big[:, at:at + n].astype("f4")
        y = m(torch.from_numpy(x)[None].cuda())[0, 0].clamp(-1, 1).cpu().numpy()
        got.append(((y * 32767).round().astype("i2"), f0[at:at + n]))
        kept.append(x)
        at += n
    save(out, got, kept)


class Data:
    """Random cuts, all held on the graphics card. Every 40th phrase is kept back for checking."""
    def __init__(self, files, dev, frames=64):
        self.sets, self.t, self.dev = [], frames, dev
        for f in files:
            z = np.load(f)
            starts = np.cumsum(z["frames"]) - z["frames"]
            keep = [(s, n) for i, (s, n) in enumerate(zip(starts, z["frames"])) if n > frames + 2 and i % 40]
            held = [(s, n) for i, (s, n) in enumerate(zip(starts, z["frames"])) if n > frames + 2 and not i % 40]
            self.sets.append(dict(a=torch.from_numpy(z["audio"]).to(dev), f=torch.from_numpy(z["f0"]).to(dev),
                                  m=torch.from_numpy(z["mel"]).to(dev) if "mel" in z else None, held=held,
                                  s=torch.tensor([k[0] for k in keep]), n=torch.tensor([k[1] for k in keep]),
                                  p=torch.tensor([float(k[1]) for k in keep])))

    def cut(self, d, at, frames):
        i = at[:, None] + torch.arange(frames, device=self.dev)
        j = at[:, None] * HOP + torch.arange(frames * HOP, device=self.dev)
        return d["a"][j].float() / 32767, d["f"][i], None if d["m"] is None else d["m"][:, i].permute(1, 0, 2).float()

    def batch(self, size, mel):
        out = []
        for k, d in enumerate(self.sets):
            b = size // len(self.sets)
            c = torch.multinomial(d["p"], b, True)
            at = d["s"][c] + (torch.rand(b) * (d["n"][c] - self.t)).long()
            y, f, m = self.cut(d, at.to(self.dev), self.t)
            if m is None:
                y = y * (10 ** (torch.rand(b, 1, device=self.dev) * 1.2 - .9))       # quiet to loud
                y = y / y.abs().amax(1, keepdim=True).clamp(min=1)
                m = mel(y)
            out.append((y, f, m))
        y, f, m = (torch.cat(x) for x in zip(*out))
        rough = torch.rand(len(m), 1, 1, device=self.dev) * .12                      # the app's mels are not perfect
        return y[:, None], f, m + rough * torch.randn_like(m)


def drive(f0, gen=None, start=None):
    noise = torch.randn(f0.shape[0], f0.shape[1] * HOP, device=f0.device, generator=gen)
    return torch.stack([pulses(f0, start), noise], 1)


def train(out, hours, files, dev="cuda", batch=18, layers=10, dim=512, limit=10 ** 9, adversarial=3000):
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    torch.backends.cudnn.benchmark = True
    torch.manual_seed(1)
    data, mel = Data(files, dev), Mel().to(dev)
    g, d = SmallVocoder(dim, layers).set_bands(filterbank()).to(dev), Judges().to(dev)
    avg = SmallVocoder(dim, layers).set_bands(filterbank()).to(dev)
    avg.load_state_dict(g.state_dict())
    rulers = nn.ModuleList(Mel(n, n // 4, b) for n, b in ((128, 10), (256, 20), (512, 40), (1024, 80), (2048, 160), (4096, 320))).to(dev)
    og, od = (torch.optim.AdamW(m.parameters(), 2e-4, betas=(.8, .95), weight_decay=.01, fused=dev == "cuda") for m in (g, d))
    step, spent, last = 0, 0., out / "last.pt"
    if last.exists():
        z = torch.load(last, map_location=dev, weights_only=True)
        for a, b in ((g, "g"), (d, "d"), (avg, "avg"), (og, "og"), (od, "od")):
            a.load_state_dict(z[b])
        step, spent = z["step"], z["spent"]
    began, total = time.time() - spent, hours * 3600
    amp = lambda: torch.autocast(dev, torch.bfloat16, enabled=dev == "cuda")

    def store(p):
        torch.save(dict(g=g.state_dict(), d=d.state_dict(), avg=avg.state_dict(), og=og.state_dict(), od=od.state_dict(),
                        step=step, spent=time.time() - began, shape=g.shape), str(p) + ".part")
        Path(str(p) + ".part").replace(p)

    # The first `adversarial` steps learn the shape of the sound; then the judges sharpen the detail.
    while time.time() - began < total and step < limit:
        lr = 2e-4 * min(1, (step + 1) / 1000) * (.02 + .98 * .5 * (1 + math.cos(math.pi * min(1, (time.time() - began) / total))))
        for o in (og, od):
            for q in o.param_groups:
                q["lr"] = lr
        y, f, m = data.batch(batch, mel)
        x = drive(f, start=torch.rand(len(f), device=dev))
        with amp():
            y2 = g(m, x)
        y2 = y2.float()
        loud = {}
        if step >= adversarial:
            with amp():
                real, fake = d(y), d(y2.detach())
            ld = sum(F.relu(1 - a[0].float()).mean() + F.relu(1 + b[0].float()).mean() for a, b in zip(real, fake))
            od.zero_grad(set_to_none=True)
            ld.backward()
            nn.utils.clip_grad_norm_(d.parameters(), 100)
            od.step()
            for q in d.parameters():
                q.requires_grad_(False)
            with amp():
                with torch.no_grad():
                    real = d(y)
                fake = d(y2)
            for q in d.parameters():
                q.requires_grad_(True)
            adv = sum(-b[0].float().mean() for b in fake)
            fm = sum((p.detach().float() - q.float()).abs().mean() / p.detach().float().abs().mean().clamp(min=1e-3) for a, b in zip(real, fake) for p, q in zip(a[1], b[1])) / 5
            loud = dict(judge=ld, fool=adv, match=fm)
        else:
            adv = fm = 0.
        lm = sum((r(y[:, 0]) - r(y2[:, 0])).abs().mean() for r in rulers)
        lg = 5 * lm + adv + 2 * fm
        og.zero_grad(set_to_none=True)
        lg.backward()
        norm = nn.utils.clip_grad_norm_(g.parameters(), 50)
        if torch.isfinite(norm):
            og.step()
        with torch.no_grad():
            k = min(.9995, step / (step + 10))
            for a, b in zip(avg.parameters(), g.parameters()):
                a.lerp_(b, 1 - k)
        step += 1
        if step % 100 == 0 or step == limit:
            print(step, f"{(time.time() - began) / 3600:.2f}h mel {lm.item():.3f}", *(f"{k} {v.item():.2f}" for k, v in loud.items()), flush=True)
        if step % 5000 == 0 or step == limit:
            store(last)
            check(avg, data, mel, out, step)
    store(last)
    check(avg, data, mel, out, step)
    torch.save(dict(avg=avg.state_dict(), shape=avg.shape, step=step), out / "small_vocoder.pt")


@torch.inference_mode()
def check(g, data, mel, out, step):
    import soundfile as sf
    err = []
    for k, d in enumerate(data.sets):
        e = []
        for i, (s, n) in enumerate(d["held"][:24]):
            y, f, m = data.cut(d, torch.tensor([s], device=data.dev), min(n, 700))
            m = mel(y) if m is None else m
            gen = torch.Generator(data.dev).manual_seed(i)
            y2 = g(m, drive(f, gen))[:, 0]
            e.append((mel(y2) - mel(y)).abs().mean().item())
            if i in (0, 8, 16):
                sf.write(out / f"check{k}_{i}.flac", y2[0].float().clamp(-1, 1).cpu().numpy(), SR)
                sf.write(out / f"check{k}_{i}_true.flac", y[0].clamp(-1, 1).cpu().numpy(), SR)
        err.append(round(float(np.mean(e)), 4))
    print("CHECK", step, "mel error per set", err, flush=True)


def export(ckpt, out):
    z = torch.load(ckpt, map_location="cpu", weights_only=True)
    g = SmallVocoder(**z["shape"]).set_bands(filterbank())
    g.load_state_dict(z["avg"])
    g.eval()
    m, x = torch.randn(1, BINS, 40) - 5, torch.randn(1, 2, 40 * HOP)
    with torch.inference_mode():
        torch.onnx.export(g, (m, x), out, input_names=["mel", "drive"], output_names=["audio"], opset_version=17,
                          dynamic_axes={"mel": {2: "frames"}, "drive": {2: "samples"}, "audio": {2: "samples"}})
        import onnxruntime as ort
        m, x = torch.randn(1, BINS, 91) - 5, torch.randn(1, 2, 91 * HOP)
        a, b = g(m, x).numpy(), ort.InferenceSession(out).run(None, {"mel": m.numpy(), "drive": x.numpy()})[0]
    assert a.shape == b.shape and np.abs(a - b).max() < 1e-3 * max(1, np.abs(a).max()), "the exported model sounds different"


if __name__ == "__main__":
    what, *a = sys.argv[1:] or ["help"]
    if what == "pack":
        pack(*a)
    elif what == "teach":
        teach(*a)
    elif what == "train":
        train(a[0], float(a[1]), a[2:])
    elif what == "export":
        export(*a)
    else:
        raise SystemExit(__doc__)
