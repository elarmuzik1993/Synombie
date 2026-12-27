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


def lfo(shape: str, rate: float, n: int, sr=SR, phase: float = 0.0, fade_ms: float = 1.0,
        seed: int = 0, points: list | None = None, once: bool = False) -> np.ndarray:
    """Worked out every BLOCK samples and a line between, as the plugin does, so a saw's or
    square's jump does not click. It starts at `phase` and reaches its full depth in `fade_ms`,
    1 being no fade (ENG-18). `seed` picks the levels of the random shapes (ENG-19),
    `points` are the drawn one's (ENG-20). With `once` it stays at the end of its first cycle (ENG-21)."""
    at = np.arange(0, n + BLOCK, BLOCK)
    depth = np.clip(at / (fade_ms / 1000 * sr), 0, 1) if fade_ms > 1 else 1.0
    return np.interp(np.arange(n), at, depth * _lfo_shape(shape, at * rate / sr + phase, seed, points, once))


def sync_hz(length: str, bpm: float, beats_per_bar: float = 4.0) -> float:
    """Cycles a second of an LFO whose cycle lasts `length`, an option of lfo*.sync but "off" (ENG-17).
    Beats are quarter notes, whatever the time signature."""
    if length.endswith("bar"):
        beats = float(length[:-3]) * beats_per_bar
    else:
        beats = 4 / float(length[2:].rstrip("dt")) * {"d": 1.5, "t": 2 / 3}.get(length[-1], 1.0)
    return bpm / 60 / beats


def random_level(seed: int, cycle: np.ndarray) -> np.ndarray:
    """The level of a random LFO's cycle, -1 to 1, spread evenly: from the seed and the cycle's number
    alone, so any place can be worked out again. 32-bit sums, the same in the plugin (ENG-19)."""
    def mix(x):
        x = ((x ^ (x >> 16)) * 0x85EBCA6B) & 0xFFFFFFFF
        x = ((x ^ (x >> 13)) * 0xC2B2AE35) & 0xFFFFFFFF
        return x ^ (x >> 16)
    n = np.mod(np.asarray(cycle, dtype=np.int64), 1 << 32).astype(np.uint64)
    start = np.uint64(mix((seed + 0x9E3779B9) & 0xFFFFFFFF))
    return mix((start + n * 0x9E3779B9) & 0xFFFFFFFF) / 2.0**31 - 1


UNDRAWN = ((0.0, -1.0, 0.0), (0.5, 1.0, 0.0), (1.0, -1.0, 0.0))  # a triangle


def drawn(points, ph: np.ndarray) -> np.ndarray:
    """The line through [x, y, bend] points at a phase 0..1 (ENG-20). A bend curves the line to the next
    point: halfway there it has done 0.5 + 0.45 * bend of the way. Of points at the same x the last
    counts, so two of them are a jump."""
    x, y, bend = np.array(points, dtype=float).T
    i = np.clip(np.searchsorted(x, ph, side="right") - 1, 0, len(x) - 2)
    wide = x[i + 1] > x[i]
    t = np.where(wide, (ph - x[i]) / np.where(wide, x[i + 1] - x[i], 1.0), 1.0)
    half = 0.5 + 0.45 * bend[i]
    return y[i] + (y[i + 1] - y[i]) * t / ((1 / half - 2) * (1 - t) + 1)


def _lfo_shape(shape: str, cycles: np.ndarray, seed: int, points=None, once: bool = False) -> np.ndarray:
    whole = np.floor(cycles)
    ph = cycles - whole
    if once:
        whole, ph = np.zeros_like(whole), np.minimum(cycles, 1.0)
    if shape == "drawn":
        return drawn(points or UNDRAWN, ph)
    if shape == "random_step":
        return random_level(seed, whole)
    if shape == "random_smooth":
        a, b = random_level(seed, whole), random_level(seed, whole + 1)
        return a + (b - a) * ph * ph * (3 - 2 * ph)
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


def reverb(x: np.ndarray, decay_ms: float, size: float, damping: float, sr=SR) -> np.ndarray:
    """The wet sound of Surge XT's Reverb 2 (sst-effects, GPL-3.0-or-later, see NOTICE), as
    src/dsp/Reverb.cpp plays it. Every delay in it is longer than STEP, so it runs STEP samples at a time."""
    STEP = 64
    n = x.shape[1]
    scale = 2.0 ** (2.0 * size - 1.0)
    ms = lambda v: max(1, int(v * scale * sr / 1000))  # noqa: E731
    pre = max(1, int(20.0 * sr / 1000))
    down = 0.001 ** (0.9173 * scale / (4.0 * decay_ms / 1000))
    high = min(0.99, max(0.01, 0.8 * damping)) ** (48000 / sr)
    low = 0.96 ** (48000 / sr)
    depth = 2.5 * sr / 1000

    pad = pre + ms(178.8) + int(depth) + 4  # silence before the sound, so no index is negative
    mono = np.concatenate([np.zeros(pad), x.mean(axis=0)])
    total = pad + n
    turn = 2 * np.pi * 0.25 / sr * (np.arange(total) - pad)
    sway = [np.sin(turn), -np.cos(turn), -np.sin(turn), np.cos(turn)]

    def all_pass(line, d, sig, s, e):
        old = line[s - d:e - d]
        line[s:e] = sig - 0.7 * old
        return old + 0.7 * line[s:e]

    diffusers = [(np.zeros(total), ms(v)) for v in (4.76, 6.81, 10.13, 16.72)]
    passes = [[(np.zeros(total), ms(v)) for v in pair]
              for pair in ((38.2, 53.4), (44.0, 41.0), (48.3, 60.5), (38.9, 42.2))]
    delays = [(np.zeros(total), ms(v)) for v in (178.8, 126.5, 106.1, 139.4)]
    left = [ms(v) for v in (80.3, 59.3, 97.7, 122.6)]
    right = [ms(v) for v in (35.5, 101.6, 73.9, 80.3)]
    states = [[np.zeros(1), np.zeros(1)] for _ in range(4)]
    wet = np.zeros((2, total))
    loop = 0.0
    for s in range(pad, total, STEP):
        e = min(total, s + STEP)
        sig = mono[s - pre:e - pre]
        for line, d in diffusers:
            sig = all_pass(line, d, sig, s, e)
        outs = []
        for (line, d), w in zip(delays, sway):  # all read before any is written: they are longer than STEP
            back = d - depth * w[s:e]
            whole = np.floor(back).astype(int)
            frac = back - whole
            at = np.arange(s, e) - whole
            outs.append((line[at] * (1 - frac) + line[at - 1] * frac) * down)
        for b in range(4):
            into = np.concatenate([[loop], outs[3][:-1]]) if b == 0 else outs[b - 1]
            y = into + sig
            for line, d in passes[b]:
                y = all_pass(line, d, y, s, e)
            y, states[b][0] = lfilter([1 - high], [1, -high], y, zi=states[b][0])
            lows, states[b][1] = lfilter([1 - low], [1, -low], y, zi=states[b][1])
            delays[b][0][s:e] = y - lows
            gain = (1.5, 1.2, 1.0, 0.8)[b] / 4
            wet[0, s:e] += delays[b][0][s - left[b]:e - left[b]] * gain
            wet[1, s:e] += delays[b][0][s - right[b]:e - right[b]] * gain
        loop = outs[3][-1]
    return wet[:, pad:]


def render(state: PatchState, note: int = 48, velocity: float = 0.8,
           hold_s: float = 1.0, tail_s: float = 0.6, sr: int = SR,
           bend: float = 0.0, pedal_s: float = 0.0, bpm: float = 120.0, beats_per_bar: float = 4.0,
           wheel: float = 0.0, phases: dict[str, list[float]] | None = None) -> np.ndarray:
    """One note. `bend` is the pitch wheel all through, -1..1 of voice.bend_range_st (ENG-10);
    the sustain pedal is down until `pedal_s`, so the release waits for it (ENG-11).
    `bpm` and `beats_per_bar` are the song's, for synced LFOs (ENG-17).
    The song starts with the note, so an LFO's start, "note" or "free", is the same here (ENG-18);
    "once" is not.
    `wheel` is the mod wheel all through, 0..1.
    `phases` sets each oscillator's unison start phases (0..1), random by default."""
    v = state.values
    n_gate = int(max(hold_s, pedal_s) * sr)
    n = n_gate + int(tail_s * sr)
    f0 = midi_to_hz(note)

    # --- modulation sources
    def rate(name: str) -> float:
        length = v[f"{name}.sync"]
        return v[f"{name}.rate_hz"] if length == "off" else sync_hz(length, bpm, beats_per_bar)

    src = {
        **{e: adsr(n, n_gate, v[f"{e}.attack_ms"], v[f"{e}.decay_ms"], v[f"{e}.sustain"], v[f"{e}.release_ms"], sr)
           for e in ("env2", "env3")},
        "velocity": np.full(n, velocity),
        "modwheel": np.full(n, wheel),
    }

    def modded(pid: str) -> np.ndarray:
        offs = np.zeros(n)
        for r in state.mods:
            if r.target == pid:
                offs += r.amount * src[r.source]
        return norm_array(schema.BY_ID[pid], v[pid], offs)

    # The LFOs last: their depths take every other source (ENG-23).
    src |= {f"lfo{i + 1}": lfo(v[f"lfo{i + 1}.shape"], rate(f"lfo{i + 1}"), n, sr, v[f"lfo{i + 1}.phase"],
                              v[f"lfo{i + 1}.fade_ms"], seed=16 + i,
                              points=state.lfo_points.get(f"lfo{i + 1}"),
                              once=v[f"lfo{i + 1}.start"] == "once") * modded(f"lfo{i + 1}.depth") for i in range(4)}

    # --- the voice's own pitch (ENG-22), as a ratio, and how far a cycle at 1 Hz per sample has gone
    ratio = 2 ** ((modded("voice.pitch_st") + modded("voice.tune_cents") / 100) / 12)
    if np.ptp(ratio) == 0:
        travelled = np.arange(n) * ratio[0]
    else:
        travelled = np.concatenate([[0.0], np.cumsum(ratio)[:-1]])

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
        f_max = f_center * 2 ** ((det / 100) / 12) * ratio.max()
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
            ph = np.mod((phases[o][k] if phases else rng.random()) + travelled * (f / sr), 1.0) * L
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
        # Equal ratios from 0.06 to 21: a bass of detuned saws arrives 10 dB over full scale, and a
        # touch of drive should warm it, not flatten it.
        g = 0.06 * (21 / 0.06) ** drive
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

    # --- reverb
    if v["fx.reverb_mix"] > 0:
        m = v["fx.reverb_mix"]
        out = out * (1 - m * 0.5) + m * reverb(out, v["fx.reverb_decay_ms"], v["fx.reverb_size"], v["fx.reverb_damping"], sr)

    out *= 10 ** (v["master.volume_db"] / 20)
    return out.astype(np.float32)
