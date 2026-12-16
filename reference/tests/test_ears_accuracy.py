"""Accuracy of the ears on signals whose answer is known exactly.

test_ears.py checks that the ears respond to the synth's knobs. These tests check the
measurements themselves, before any synth is involved: the golden-prompt targets in
docs/design/TEST-PLAN.md are stated in these units, so each measure needs a known error.

Definitions the numbers follow (synthproto/analysis.py):
  attack_ms   onset (-60 dB of the peak) to 90 % of the peak, of a 5 ms RMS envelope
  release_ms  gate off to 40 dB below the level at gate off
  centroid_hz spectral centroid, median over loud frames
  width       RMS(side) / RMS(mid)
"""
import numpy as np
import pytest

from synthproto.analysis import analyze

SR = 48000
HOLD = 1.0


def tone(freq=440.0, seconds=2.0):
    t = np.arange(int(seconds * SR)) / SR
    return np.sin(2 * np.pi * freq * t)


def stereo(mono, right_gain=1.0):
    return np.stack([mono, right_gain * mono]).astype(np.float32)


def shaped(attack_ms=0.0, release_to_40db_ms=None, seconds=2.0, freq=440.0):
    """Linear attack from 0 to 1, sustain to HOLD, then an exponential fall that is
    exactly 40 dB down release_to_40db_ms after the gate."""
    n = int(seconds * SR)
    t = np.arange(n) / SR
    amp = np.ones(n)
    if attack_ms > 0:
        amp = np.minimum(1.0, t / (attack_ms / 1000))
    if release_to_40db_ms is not None:
        after = t >= HOLD
        tau = (release_to_40db_ms / 1000) / np.log(100)
        amp[after] *= np.exp(-(t[after] - HOLD) / tau)
    return amp * np.sin(2 * np.pi * freq * t)


@pytest.mark.parametrize("attack_ms", [20, 100, 400])
def test_attack_of_a_linear_ramp(attack_ms):
    # A linear ramp reaches 90 % at 0.9 * attack; the 5 ms window adds up to a few ms.
    m = analyze(stereo(shaped(attack_ms=attack_ms)), hold_s=HOLD, sr=SR)["attack_ms"]
    assert m == pytest.approx(0.9 * attack_ms, abs=5, rel=0.05)


def test_instant_attack_reads_under_10_ms():
    assert analyze(stereo(shaped(attack_ms=0)), hold_s=HOLD, sr=SR)["attack_ms"] < 10


@pytest.mark.parametrize("release_ms", [100, 500, 900])
def test_release_to_minus_40_db(release_ms):
    f = analyze(stereo(shaped(release_to_40db_ms=release_ms, seconds=2.2)), hold_s=HOLD, sr=SR)
    assert not f["release_truncated"]
    assert f["release_ms"] == pytest.approx(release_ms, abs=5, rel=0.05)


@pytest.mark.parametrize("freq", [250, 1000, 4000])
def test_centroid_of_a_pure_tone(freq):
    assert analyze(stereo(tone(freq)), hold_s=HOLD, sr=SR)["centroid_hz"] == pytest.approx(freq, rel=0.03)


# Known bug, kept visible: for pure low tones the biased autocorrelation is still highest at its
# shortest lag (2 kHz), so pitch reads 2000 Hz. It hits sub basses and sine leads (golden
# prompts 5 and 13). Fix it when the ears are ported (EAR-01), then drop the xfail marks.
LOW_PITCH_BUG = pytest.mark.xfail(strict=True, reason="pure low tones read 2000 Hz (autocorrelation edge)")


@pytest.mark.parametrize("freq", [pytest.param(55, marks=LOW_PITCH_BUG), pytest.param(130.8, marks=LOW_PITCH_BUG),
                                  220, 880])
def test_pitch_of_a_pure_tone(freq):
    assert analyze(stereo(tone(freq)), hold_s=HOLD, sr=SR)["pitch_hz"] == pytest.approx(freq, rel=0.01)


@pytest.mark.parametrize("rate", [0.5, 2.0, 6.0])
def test_movement_rate_of_amplitude_modulation(rate):
    t = np.arange(int(4.0 * SR)) / SR
    am = (1 + 0.5 * np.sin(2 * np.pi * rate * t)) * np.sin(2 * np.pi * 440 * t)
    f = analyze(stereo(am), hold_s=4.0, sr=SR)
    assert f["movement_rate_hz"] == pytest.approx(rate, rel=0.1)


def test_width_ratio():
    assert analyze(stereo(tone()), hold_s=HOLD, sr=SR)["stereo_width"] < 1e-3
    # L = s, R = s / 2: side 0.25 s, mid 0.75 s, width 1/3.
    assert analyze(stereo(tone(), right_gain=0.5), hold_s=HOLD, sr=SR)["stereo_width"] == pytest.approx(1 / 3, rel=0.01)


def test_noisiness_separates_noise_from_tone():
    noise = np.random.default_rng(1).uniform(-0.5, 0.5, 2 * SR)
    assert analyze(stereo(noise), hold_s=HOLD, sr=SR)["noisiness"] > 0.3
    assert analyze(stereo(tone()), hold_s=HOLD, sr=SR)["noisiness"] < 0.05
