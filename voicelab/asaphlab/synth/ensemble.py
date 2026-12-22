"""Ensemble engine, Python reference (PROJECT_BRIEF.md §5.5).

Section sound = N virtual singers per part: per-clone detune random walk,
onset scatter, formant-ish EQ tilt and seat panning. The C++ engine in
engine-dsp/src/ensemble/ implements the same design with its own deterministic
RNG and its own golden tests; parameter ranges must stay in sync with this file.
"""

import numpy as np

SR = 48000


def clone_params(part_seed: int, n_singers: int):
    """Deterministic per-clone parameter draws (matches engine-dsp EnsembleParams)."""
    rng = np.random.default_rng(part_seed)
    out = []
    for i in range(n_singers):
        out.append({
            "detune_cents": float(rng.uniform(5, 18)),       # wander amplitude
            "drift_hz": float(rng.uniform(0.15, 0.5)),
            "drift_phase": float(rng.uniform(0, 2 * np.pi)),
            "onset_ms": float(rng.uniform(-40, 40)),
            "formant_shift": float(rng.uniform(-0.03, 0.03)),
            "vibrato_rate_jitter": float(rng.uniform(-0.6, 0.6)),
            "pan": -1.0 + 2.0 * (i + 0.5) / n_singers,   # seats spread across the section
            "gain_db": float(rng.uniform(-1.5, 0.0)),
        })
    return out


def stack(mono: np.ndarray, params: list, sr: int = SR):
    """Cheap DSP stack of a rendered part: returns stereo (n, 2) float32.
    Neural renders stay capped (§5.5); these clones are pure DSP transforms."""
    n = len(mono)
    left = np.zeros(n, dtype=np.float64)
    right = np.zeros(n, dtype=np.float64)
    for p in params:
        sig = mono.astype(np.float64)
        # Pitch wanders around the true note (zero average), so a clone never
        # sits sharp or flat and never slides out of time over a long phrase.
        depth = p["detune_cents"] / 1200.0 * np.log(2)
        w = 2 * np.pi * p["drift_hz"] / sr
        idx = np.arange(n) + depth / w * np.sin(w * np.arange(n) + p["drift_phase"])
        sig = np.interp(np.clip(idx, 0, n - 1), np.arange(n), sig)
        # onset scatter
        shift = int(p["onset_ms"] / 1000.0 * sr)
        sig = np.roll(sig, shift)
        if shift > 0:
            sig[:shift] = 0
        elif shift < 0:
            sig[shift:] = 0
        g = 10.0 ** (p["gain_db"] / 20.0) / max(1, len(params)) ** 0.5
        pan = p["pan"]
        left += sig * g * np.sqrt((1 - pan) / 2)
        right += sig * g * np.sqrt((1 + pan) / 2)
    return np.stack([left, right], axis=1).astype(np.float32)
