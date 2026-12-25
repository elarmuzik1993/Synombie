"""The AI's "ears": turn a rendered note into a few numbers plus a one-line
description the LLM can reason about ("bright, slow attack, wide, wobbling
at 2 Hz"). Every feature is cheap (< 50 ms for 1.6 s of audio here) so the
agent can call it after each edit.
"""
from __future__ import annotations

import numpy as np

from .engine import SR

FRAME, HOP = 2048, 512
LONG_FRAME, LONG_FFT = 16384, 32768  # fine enough to tell low partials apart


def _db(x):
    return 20 * np.log10(np.maximum(x, 1e-12))


def _rms_env(mono: np.ndarray, win: int, hop: int) -> np.ndarray:
    sq = np.concatenate([[0.0], np.cumsum(mono.astype(np.float64) ** 2)])
    starts = np.arange(0, len(mono) - win, hop)
    return np.sqrt((sq[starts + win] - sq[starts]) / win)


def _long_power(x: np.ndarray, n_gate: int, sr: int) -> np.ndarray:
    """Power spectrum of the held note, summed over long frames that overlap by half."""
    start = int(0.1 * sr) if n_gate > int(0.2 * sr) else 0
    held = x[start:n_gate]
    size = min(LONG_FRAME, len(held))
    win = np.hanning(size)
    power = np.zeros(LONG_FFT // 2 + 1)
    for i in range(0, len(held) - size + 1, max(1, size // 2)):
        power += np.abs(np.fft.rfft(held[i:i + size] * win, LONG_FFT)) ** 2
    return power


def _lowest_partial(power: np.ndarray, sr: int) -> float | None:
    """The lowest partial within 18 dB of the strongest. Movement smears a partial into a cluster
    of peaks, so it is the strongest peak up to 1.4 times the lowest one."""
    first = int(25 * LONG_FFT / sr)
    limit = power[first:].max() * 10 ** -1.8
    if limit <= 0:
        return None
    for k in range(first, len(power) - 1):
        if power[k] >= limit and power[k] >= power[k - 1] and power[k] > power[k + 1]:
            return float((k + np.argmax(power[k:int(1.4 * k) + 1])) * sr / LONG_FFT)
    return None


def _pitch(mono: np.ndarray, power: np.ndarray, sr: int) -> float | None:
    """The fundamental by autocorrelation, 0.4 s into the note, checked against the whole note."""
    seg = mono[int(0.4 * sr): int(0.4 * sr) + 4096]
    if len(seg) < 2:
        return None
    ac = np.correlate(seg, seg, "full")[len(seg) - 1:]
    lo, hi = int(sr / 2000), min(int(sr / 40), len(seg) - 1)

    def refined(lag):
        # Parabolic interpolation between lags: whole-sample lags alone are 1% coarse at 1.7 kHz.
        y0, y1, y2 = ac[lag - 1], ac[lag], ac[lag + 1]
        curve = y0 - 2 * y1 + y2
        return float(sr / (lag + (0.5 * (y0 - y2) / curve if curve < 0 else 0.0)))

    def is_tone(lag):
        # Biased autocorrelation shrinks with lag; undo that before the voicing check.
        return ac[lag] * len(seg) / (len(seg) - lag) > 0.3 * ac[0]

    # Search only past the first dip below zero: before it the autocorrelation is still falling
    # from its lag-0 peak, so for a low tone the shortest lag in range would always win. Only true
    # peaks count, not a slope cut off by the end of the range.
    below = np.where(ac[1:hi] < 0)[0]
    if not len(below):
        return None
    lags = np.arange(max(lo, 1 + int(below[0])), hi)
    lags = lags[(ac[lags] >= ac[lags - 1]) & (ac[lags] >= ac[lags + 1])]
    if not len(lags):
        return None
    lag = int(lags[np.argmax(ac[lags])])

    # Nothing sounds far below a fundamental. Detuned voices cancel theirs for a moment, and a
    # resonant harmonic then wins this one instant: a strong partial below it is the pitch.
    # A sub-oscillator's may lie below the range: then it is an octave of it.
    partial = _lowest_partial(power, sr)
    while partial and sr / partial >= hi:
        partial *= 2
    if partial and partial < 0.75 * sr / lag:
        near = np.arange(int(0.97 * sr / partial), min(hi, int(1.03 * sr / partial) + 2))
        if len(near) and is_tone(best := int(near[np.argmax(ac[near])])):
            return refined(best)
    return refined(lag) if is_tone(lag) else None


def analyze(audio: np.ndarray, hold_s: float = 1.0, sr: int = SR, timing_audio: np.ndarray | None = None) -> dict:
    """timing_audio: optional render of the same patch with LFO routes muted.
    LFO movement on cutoff/level otherwise masquerades as a slow attack."""
    L, R = audio[0].astype(np.float64), audio[1].astype(np.float64)
    mono = 0.5 * (L + R)
    side = 0.5 * (L - R)
    n_gate = int(hold_s * sr)
    peak = float(np.max(np.abs(audio)))
    if peak < 1e-6:
        return {"silent": True, "summary": "Silent: no audible output. Check oscillator enabled/level, filter cutoff, volume."}

    # --- loudness-ish
    sus = mono[int(0.3 * sr):n_gate] if n_gate > int(0.35 * sr) else mono[:n_gate]
    rms_db = float(_db(np.sqrt(np.mean(sus ** 2))))

    # --- envelope timing (1 ms hop, 5 ms window)
    tmono = mono if timing_audio is None else 0.5 * (timing_audio[0].astype(np.float64) + timing_audio[1])
    env = _rms_env(tmono, int(0.005 * sr), int(0.001 * sr))
    g = env[: n_gate // int(0.001 * sr)]
    pk = g.max()
    onset = int(np.argmax(g > pk * 1e-3))
    t90 = int(np.argmax(g > 0.9 * pk))
    attack_ms = float(max(0, t90 - onset))
    gi = min(len(env) - 1, n_gate // int(0.001 * sr))
    lvl_off = env[gi]
    after = np.where(env[gi:] < lvl_off * 0.01)[0]  # -40 dB
    release_ms = float(after[0]) if len(after) else float(len(env) - gi)
    release_ms_truncated = not len(after)

    # --- spectrum per frame
    win = np.hanning(FRAME)
    idx = np.arange(0, n_gate - FRAME, HOP)
    frames = np.stack([mono[i:i + FRAME] * win for i in idx])
    mag = np.abs(np.fft.rfft(frames, axis=1))
    freqs = np.fft.rfftfreq(FRAME, 1 / sr)
    energy = mag.sum(axis=1)
    loud = energy > energy.max() * 0.01
    cent = (mag * freqs).sum(axis=1) / np.maximum(energy, 1e-12)
    pw = mag ** 2 + 1e-20
    flat = np.exp(np.mean(np.log(pw), axis=1)) / np.mean(pw, axis=1)
    cs = np.cumsum(mag, axis=1)
    roll = freqs[np.argmax(cs >= 0.85 * cs[:, -1:], axis=1)]
    centroid = float(np.median(cent[loud]))

    # --- movement: modulation of brightness and level over the sustain part
    t0 = int(0.25 * sr / HOP)
    c_traj = cent[t0:][loud[t0:]] if loud[t0:].sum() > 8 else cent[t0:]
    a_traj = energy[t0:]
    depth_c = float(np.std(c_traj) / max(np.mean(c_traj), 1e-9))
    depth_a = float(np.std(a_traj) / max(np.mean(a_traj), 1e-9))
    traj = c_traj if depth_c >= depth_a else a_traj
    rate = None
    if len(traj) >= 16 and max(depth_c, depth_a) > 0.03:
        tr = traj - np.mean(traj)
        tr = tr * np.hanning(len(tr))
        nfft = 4096
        sp = np.abs(np.fft.rfft(tr, nfft))
        fr = np.fft.rfftfreq(nfft, HOP / sr)
        band = (fr > 0.2) & (fr < 20)
        rate = float(fr[band][np.argmax(sp[band])])

    # --- stereo width and pitch
    width = float(np.sqrt(np.mean(side[:n_gate] ** 2)) / max(np.sqrt(np.mean(mono[:n_gate] ** 2)), 1e-12))
    mid_power = _long_power(mono, n_gate, sr)
    pitch = _pitch(mono, mid_power, sr)

    # --- balance: how much of the held note is lows and highs, both channels
    power = mid_power + _long_power(side, n_gate, sr)
    hz = np.fft.rfftfreq(LONG_FFT, 1 / sr)
    total = max(float(power[hz >= 20].sum()), 1e-20)
    low = float(power[(hz >= 20) & (hz < 150)].sum()) / total
    high = float(power[hz >= 800].sum()) / total

    feats = {
        "peak_dbfs": round(float(_db(peak)), 1),
        "rms_db": round(rms_db, 1),
        "centroid_hz": round(centroid),
        "rolloff85_hz": round(float(np.median(roll[loud]))),
        "low_end_db": round(max(-60.0, 10 * np.log10(max(low, 1e-12))), 1),
        "high_end_db": round(max(-60.0, 10 * np.log10(max(high, 1e-12))), 1),
        "noisiness": round(float(np.median(flat[loud])), 3),
        "attack_ms": round(attack_ms),
        "release_ms": round(release_ms),
        "release_truncated": release_ms_truncated,
        "stereo_width": round(width, 3),
        "brightness_movement": round(depth_c, 3),
        "level_movement": round(depth_a, 3),
        "movement_rate_hz": round(rate, 2) if rate else None,
        "pitch_hz": round(pitch, 1) if pitch else None,
        "clipping": peak > 1.0,
    }
    feats["summary"] = summarize(feats)
    return feats


def summarize(f: dict) -> str:
    c = f["centroid_hz"]
    bright = "very dark" if c < 400 else "dark" if c < 900 else "warm" if c < 1800 else "bright" if c < 4000 else "very bright"
    a = f["attack_ms"]
    att = "instant attack" if a < 10 else "fast attack" if a < 60 else "soft attack" if a < 300 else "slow swell"
    w = f["stereo_width"]
    wid = "mono" if w < 0.05 else "slightly wide" if w < 0.3 else "wide" if w < 0.7 else "very wide"
    parts = [f"{bright} (centroid {c} Hz)", f"{att} ({a} ms)", f"{wid} (side/mid {w})"]
    if f["movement_rate_hz"]:
        what = "brightness" if f["brightness_movement"] >= f["level_movement"] else "level"
        depth = max(f["brightness_movement"], f["level_movement"])
        amt = "subtle" if depth < 0.1 else "moderate" if depth < 0.4 else "strong"
        parts.append(f"{amt} {what} movement at ~{f['movement_rate_hz']} Hz")
    else:
        parts.append("static")
    if f["noisiness"] > 0.3:
        parts.append("noisy")
    parts.append(f"release ~{f['release_ms']} ms")
    if f["clipping"]:
        parts.append(f"CLIPPING (peak {f['peak_dbfs']} dBFS)")
    return ", ".join(parts)
