"""Offline reference engine (numpy). Renders one note of a patch.

It exists to test the "AI ears" loop and to act as the golden reference for
the C++ engine later (same patch -> features must match within tolerance).
Signal path mirrors the planned plugin:
  2 wavetable oscs (unison, stereo spread, per-note band-limiting)
  -> filter (biquad lp12/lp24/hp12/bp12, per-block modulated)
  -> amp env -> drive -> delay -> master
Modulation is applied in normalised parameter space (Vital-style), so an
amount of 0.25 on cutoff means "a quarter of the knob's travel".
"""
from __future__ import annotations

import math
from functools import lru_cache

import numpy as np
from scipy.signal import lfilter

from . import schema, wavescript
from .patch import PatchState

SR = 44100
BLOCK = 32


def midi_to_hz(n: float) -> float:
    return 440.0 * 2 ** ((n - 69) / 12)


def adsr(n_total: int, n_gate: int, a_ms, d_ms, s, r_ms, sr=SR) -> np.ndarray:
    a = max(1, int(a_ms * sr / 1000)); d = max(1, int(d_ms * sr / 1000)); r = max(1, int(r_ms * sr / 1000))
    env = np.empty(n_total, dtype=np.float64)
    i = np.arange(n_total)
    # attack (linear), decay (exponential-ish to sustain), sustain
    att = i / a
    dec_t = np.clip((i - a) / d, 0, None)
    dec = s + (1 - s) * np.exp(-5 * dec_t)
    env[:] = np.where(i < a, att, dec)
    # release from the level at gate-off
    lvl = env[min(n_gate, n_total - 1)] if n_gate < n_total else env[-1]
    rel_t = (i - n_gate) / r
    env = np.where(i >= n_gate, lvl * np.exp(-6.9 * np.clip(rel_t, 0, None)), env)  # -60 dB at r
    return env


def lfo(shape: str, rate: float, n: int, sr=SR) -> np.ndarray:
    ph = np.mod(np.arange(n) * rate / sr, 1.0)
    if shape == "sine":
        return np.sin(2 * np.pi * ph)
    if shape == "triangle":
        return 1 - 4 * np.abs(ph - 0.5)
    if shape == "saw":
        return 2 * ph - 1
    return np.where(ph < 0.5, 1.0, -1.0)


def norm_array(p: schema.Param, base, offs: np.ndarray) -> np.ndarray:
    n = np.clip(p.to_norm(base) + offs, 0, 1)
    lo, hi = float(p.min), float(p.max)
    if p.scale == "log":
        return np.exp(np.log(lo) + n * (np.log(hi) - np.log(lo)))
    return lo + n * (hi - lo)


@lru_cache(maxsize=32)
def _table(name: str, script: str | None) -> np.ndarray:
    if name == "custom" and script:
        return wavescript.render(script)
    return wavescript.builtin("sine" if name == "custom" else name)


def bandlimit(table: np.ndarray, f_max: float, sr=SR) -> np.ndarray:
    spec = np.fft.rfft(table, axis=1)
    kmax = max(1, int((0.45 * sr) / max(f_max, 1.0)))
    spec[:, kmax + 1:] = 0
    spec[:, 0] = 0
    return np.fft.irfft(spec, n=table.shape[1], axis=1)


def _biquad(kind: str, fc: float, q: float, sr=SR):
    fc = min(fc, 0.45 * sr)
    w0 = 2 * math.pi * fc / sr
    cw, sw = math.cos(w0), math.sin(w0)
    alpha = sw / (2 * q)
    if kind == "lp":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
    elif kind == "hp":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
    else:  # bp, constant 0 dB peak
        b = [alpha, 0.0, -alpha]
    a = [1 + alpha, -2 * cw, 1 - alpha]
    return np.array(b) / a[0], np.array(a) / a[0]


def render(state: PatchState, note: int = 48, velocity: float = 0.8,
           hold_s: float = 1.0, tail_s: float = 0.6, sr: int = SR,
           bend: float = 0.0, pedal_s: float = 0.0) -> np.ndarray:
    """One note. `bend` is the pitch wheel all through, -1..1 of voice.bend_range_st (ENG-10);
    the sustain pedal is down until `pedal_s`, so the release waits for it (ENG-11)."""
    v = state.values
    n_gate = int(max(hold_s, pedal_s) * sr)
    n = n_gate + int(tail_s * sr)
    f0 = midi_to_hz(note)

    # --- modulation sources
    src = {
        "env2": adsr(n, n_gate, v["env2.attack_ms"], v["env2.decay_ms"], v["env2.sustain"], v["env2.release_ms"], sr),
        "lfo1": lfo(v["lfo1.shape"], v["lfo1.rate_hz"], n, sr),
        "lfo2": lfo(v["lfo2.shape"], v["lfo2.rate_hz"], n, sr),
        "velocity": np.full(n, velocity),
        "modwheel": np.zeros(n),
    }

    def modded(pid: str) -> np.ndarray:
        offs = np.zeros(n)
        for r in state.mods:
            if r.target == pid:
                offs += r.amount * src[r.source]
        return norm_array(schema.BY_ID[pid], v[pid], offs)

    # --- oscillators
    out = np.zeros((2, n))
    rng = np.random.default_rng(1234)
    for o in ("osc1", "osc2"):
        if not v[f"{o}.enabled"]:
            continue
        voices = int(v[f"{o}.unison_voices"])
        det = float(v[f"{o}.unison_detune"])
        tune = v[f"{o}.semitones"] + v[f"{o}.fine"] / 100 + bend * v["voice.bend_range_st"]
        f_center = f0 * 2 ** (tune / 12)
        f_max = f_center * 2 ** ((det / 100) / 12)
        tab = bandlimit(_table(v[f"{o}.wavetable"], state.wt_scripts.get(o)), f_max, sr)
        F, L = tab.shape
        pos = modded(f"{o}.wt_pos") * (F - 1)
        i0 = np.clip(np.floor(pos).astype(int), 0, F - 2) if F > 1 else np.zeros(n, int)
        fr = pos - i0 if F > 1 else np.zeros(n)
        level = modded(f"{o}.level")
        spread = float(v[f"{o}.stereo_spread"])
        acc = np.zeros((2, n))
        for k in range(voices):
            u = 0.0 if voices == 1 else (2 * k / (voices - 1) - 1)  # -1..1
            f = f_center * 2 ** ((u * det / 100) / 12)
            ph = np.mod(rng.random() + np.arange(n) * (f / sr), 1.0) * L
            j0 = ph.astype(int) % L
            jf = ph - np.floor(ph)
            j1 = (j0 + 1) % L

            def s_at(fi):
                return tab[fi, j0] * (1 - jf) + tab[fi, j1] * jf

            sig = s_at(i0) * (1 - fr) + s_at(np.minimum(i0 + 1, F - 1)) * fr
            pan = 0.5 + 0.5 * u * spread
            acc[0] += sig * math.cos(pan * math.pi / 2)
            acc[1] += sig * math.sin(pan * math.pi / 2)
        out += acc * level / math.sqrt(voices) * math.sqrt(2)

    # --- filter (coefficients updated every BLOCK samples)
    if v["filter.enabled"]:
        cut = modded("filter.cutoff_hz")
        res = modded("filter.resonance")
        ftype = v["filter.type"]
        kind = ftype[:2]
        stages = 2 if ftype == "lp24" else 1
        zi = np.zeros((2, stages, 2))
        y = np.empty_like(out)
        for s in range(0, n, BLOCK):
            e = min(n, s + BLOCK)
            q = 0.707 + res[s] * (8 if stages == 2 else 14)
            b, a = _biquad(kind, cut[s], q, sr)
            for ch in range(2):
                seg = out[ch, s:e]
                for st in range(stages):
                    seg, zi[ch, st] = lfilter(b, a, seg, zi=zi[ch, st])
                y[ch, s:e] = seg
        out = y

    # --- amp env + velocity
    amp = adsr(n, n_gate, v["env1.attack_ms"], v["env1.decay_ms"], v["env1.sustain"], v["env1.release_ms"], sr)
    out *= amp * (0.3 + 0.7 * velocity)

    # --- drive
    drive = modded("fx.drive")
    if np.any(drive > 0):
        g = 1 + 20 * drive
        wet = np.tanh(out * g) / np.tanh(g)
        m = v["fx.drive_mix"]
        out = out * (1 - m) + wet * m

    # --- delay (feedback comb, processed in chunks of the delay length)
    if v["fx.delay_mix"] > 0:
        D = max(1, int(v["fx.delay_ms"] * sr / 1000))
        fb = v["fx.delay_feedback"]
        yb = np.zeros_like(out)
        for s in range(0, n, D):
            e = min(n, s + D)
            prev = yb[:, s - D:e - D] if s >= D else 0.0
            yb[:, s:e] = out[:, s:e] + fb * prev
        wet = np.zeros_like(out)
        wet[:, D:] = yb[:, :-D]
        m = v["fx.delay_mix"]
        out = out * (1 - m * 0.5) + wet * m

    out *= 10 ** (v["master.volume_db"] / 20)
    return out.astype(np.float32)
