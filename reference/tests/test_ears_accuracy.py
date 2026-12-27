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


@pytest.mark.parametrize("sr", [44100, 48000])
@pytest.mark.parametrize("freq", [41.2, 55, 65.4, 130.8, 220, 880, 1760])
def test_pitch_of_a_pure_tone(freq, sr):
    t = np.arange(2 * sr) / sr
    s = np.sin(2 * np.pi * freq * t)
    assert analyze(np.stack([s, s]), hold_s=HOLD, sr=sr)["pitch_hz"] == pytest.approx(freq, rel=0.01)


@pytest.mark.parametrize("rate", [0.5, 2.0, 6.0])
def test_movement_rate_of_amplitude_modulation(rate):
    t = np.arange(int(4.0 * SR)) / SR
    am = (1 + 0.5 * np.sin(2 * np.pi * rate * t)) * np.sin(2 * np.pi * 440 * t)
    f = analyze(stereo(am), hold_s=4.0, sr=SR)
    assert f["movement_rate_hz"] == pytest.approx(rate, rel=0.1)


def vibrato(freq, rate, cents, saw, seconds=2.0, sr=SR):
    t = np.arange(int(seconds * sr)) / sr
    phase = 2 * np.pi * np.cumsum(freq * 2 ** (cents * np.sin(2 * np.pi * rate * t) / 1200)) / sr
    return sum(np.sin(k * phase) / k for k in range(1, max(2, int(9000 / freq)) if saw else 2))


@pytest.mark.parametrize("saw", [False, True])
@pytest.mark.parametrize("freq", [65.4, 440, 1318.5, 1760])
@pytest.mark.parametrize("rate", [5, 6, 7])
def test_vibrato_reads_its_depth_and_rate(freq, rate, saw):
    for cents in (10, 30, 100):
        f = analyze(stereo(vibrato(freq, rate, cents, saw)), hold_s=HOLD, sr=SR)
        assert f["pitch_hz"] == pytest.approx(freq, rel=0.07)  # the right octave, wherever the swing is
        assert f["pitch_movement_cents"] == pytest.approx(cents, abs=3)
        assert f["pitch_movement_hz"] == pytest.approx(rate, rel=0.05)
        assert "cents each way" in f["summary"]


@pytest.mark.parametrize("freq", [65.4, 440, 1760])
def test_a_still_pitch_does_not_move(freq):
    t = np.arange(4 * SR) / SR
    wobble = (1 + 0.8 * np.sin(2 * np.pi * 5 * t)) * np.sin(2 * np.pi * freq * t)  # only the level
    fading = np.exp(-t / 0.05) * np.sin(2 * np.pi * freq * t)
    for x in (tone(freq), wobble):
        f = analyze(stereo(x), hold_s=HOLD, sr=SR)
        assert (f["pitch_movement_cents"], f["pitch_movement_hz"]) == (0, None)
    assert analyze(stereo(fading), hold_s=3.0, sr=SR)["pitch_movement_hz"] is None


@pytest.mark.parametrize("freq", [110, 220, 440, 880])
@pytest.mark.parametrize("voices,detune", [(2, 10), (3, 12), (5, 15), (7, 28)])
def test_detuned_voices_are_not_vibrato(freq, voices, detune):
    t = np.arange(3 * SR) / SR
    starts = np.random.default_rng(3).random(voices)
    x = sum(np.sin(2 * np.pi * (freq * 2 ** (detune * u / 1200) * t + p))
            for u, p in zip(np.linspace(-1, 1, voices), starts))
    for hold in (1.0, 2.0, 3.0):
        assert analyze(stereo(x / voices), hold_s=hold, sr=SR)["pitch_movement_hz"] is None


def test_width_ratio():
    assert analyze(stereo(tone()), hold_s=HOLD, sr=SR)["stereo_width"] < 1e-3
    # L = s, R = s / 2: side 0.25 s, mid 0.75 s, width 1/3.
    assert analyze(stereo(tone(), right_gain=0.5), hold_s=HOLD, sr=SR)["stereo_width"] == pytest.approx(1 / 3, rel=0.01)


def test_noisiness_separates_noise_from_tone():
    noise = np.random.default_rng(1).uniform(-0.5, 0.5, 2 * SR)
    assert analyze(stereo(noise), hold_s=HOLD, sr=SR)["noisiness"] > 0.3
    assert analyze(stereo(tone()), hold_s=HOLD, sr=SR)["noisiness"] < 0.05


@pytest.mark.parametrize("sr", [44100, 48000])
@pytest.mark.parametrize("freq", [41.2, 65.4, 73.4, 98.0])
def test_pitch_when_the_fundamental_is_cancelled_for_a_moment(freq, sr):
    # Two detuned voices whose fundamentals cancel right where the pitch is measured, under a
    # resonant eighth harmonic: what a Reese bass on C2 did (it read 546 Hz).
    t = np.arange(2 * sr) / sr
    beat = np.sin(np.pi * 1.0 * (t - 0.44))
    s = beat * np.sin(2 * np.pi * freq * t) + 0.35 * np.sin(2 * np.pi * 8 * freq * t)
    assert analyze(np.stack([s, s]), hold_s=1.5, sr=sr)["pitch_hz"] == pytest.approx(freq, rel=0.02)
    # With a saw an octave down, whose own fundamental is below the range of the search.
    s = s + 0.2 * np.sin(np.pi * freq * t) + 0.2 * np.sin(2 * np.pi * freq * t)
    pitch = analyze(np.stack([s, s]), hold_s=1.5, sr=sr)["pitch_hz"]
    assert min(abs(pitch / freq - 1), abs(2 * pitch / freq - 1)) < 0.02


def test_balance_of_lows_and_highs():
    # 60 Hz and 2 kHz at equal power: half each, 3 dB down. The high one only on the side.
    low, high = tone(60), tone(2000)
    f = analyze(np.stack([low + high, low - high]).astype(np.float32), hold_s=HOLD, sr=SR)
    assert f["low_end_db"] == pytest.approx(-3.0, abs=0.15)
    assert f["high_end_db"] == pytest.approx(-3.0, abs=0.15)
    f = analyze(stereo(tone(60)), hold_s=HOLD, sr=SR)
    assert f["low_end_db"] == pytest.approx(0, abs=0.05) and f["high_end_db"] < -40
