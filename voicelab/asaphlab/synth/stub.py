"""Stub vocal synthesizer — a formant-filtered additive 'choir-ish' voice.

NOT the product voice. This exists so the full pipeline (score -> G2P ->
Auto-Voice -> render -> WAV) is audible and testable before DiffSinger voices
are trained (Phase 1), and it remains the deterministic backend for golden
pipeline tests. The DiffSinger/ONNX backend plugs in behind the same
`render_note` interface (see voicelab/render_cli.py --backend).
"""

import numpy as np

SR = 48000

# Rough formant targets (F1, F2, F3 in Hz) per vowel phoneme.
FORMANTS = {
    "AA": (730, 1090, 2440), "AE": (660, 1720, 2410), "AH": (640, 1190, 2390),
    "AO": (570, 840, 2410),  "AW": (660, 1200, 2400), "AY": (660, 1700, 2400),
    "EH": (530, 1840, 2480), "ER": (490, 1350, 1690), "EY": (480, 1900, 2500),
    "IH": (390, 1990, 2550), "IY": (270, 2290, 3010), "OW": (450, 1000, 2400),
    "OY": (500, 1000, 2400), "UH": (440, 1020, 2240), "UW": (300, 870, 2240),
    "IX": (300, 2200, 2900), "UX": (330, 950, 2300),
    "EE": (400, 2100, 2700), "OO": (430, 900, 2350),
}
_DEFAULT_FORMANT = (500, 1500, 2500)


def midi_to_hz(midi: float) -> float:
    return 440.0 * 2.0 ** ((midi - 69.0) / 12.0)


def render_note(pitch_midi, dur_s, phonemes, sr=SR, vibrato_depth=0.25,
                vibrato_rate=5.0, detune_cents=0.0, seed=0):
    """Render one sung note to mono float32. Deterministic for a given seed."""
    rng = np.random.default_rng(seed)
    n = max(1, int(dur_s * sr))
    t = np.arange(n) / sr

    f0 = midi_to_hz(pitch_midi + detune_cents / 100.0)
    vib_onset = np.clip((t - 0.12) / 0.25, 0, 1)                 # vibrato fades in
    vib = vibrato_depth * vib_onset * np.sin(
        2 * np.pi * vibrato_rate * t + rng.uniform(0, 2 * np.pi))
    scoop = -0.35 * np.exp(-t / 0.045)                           # slight scoop into pitch
    freq = f0 * 2.0 ** ((vib + scoop) / 12.0)
    phase = 2 * np.pi * np.cumsum(freq) / sr

    vowels = [p for p in phonemes if p in FORMANTS]
    f1, f2, f3 = FORMANTS.get(vowels[-1] if vowels else "", _DEFAULT_FORMANT)

    # Additive harmonics weighted by proximity to the vowel formants.
    sig = np.zeros(n)
    for h in range(1, 24):
        fh = f0 * h
        if fh > sr / 2 - 2000:
            break
        w = 0.0
        for fc, g in ((f1, 1.0), (f2, 0.63), (f3, 0.35)):
            w += g * np.exp(-0.5 * ((fh - fc) / (0.18 * fc + 60.0)) ** 2)
        w += 0.22 / h                                            # glottal-ish rolloff floor
        sig += w * np.sin(h * phase)

    # Breath noise, stronger at onset
    noise = rng.standard_normal(n) * 0.015 * (1.0 + 2.0 * np.exp(-t / 0.05))
    sig += noise

    # ADSR-ish envelope with legato-friendly edges
    a, r = int(0.02 * sr), int(0.05 * sr)
    env = np.ones(n)
    env[:a] = np.linspace(0, 1, a) if a else 1
    if r and n > r:
        env[-r:] *= np.linspace(1, 0, r)
    sig *= env
    peak = np.max(np.abs(sig)) or 1.0
    return (sig / peak * 0.5).astype(np.float32)
