import numpy as np
import pytest

from experiments.ears import measure


def test_cutoff_monotonic_in_centroid():
    c = [measure([{"id": "filter.cutoff_hz", "value": v}])["centroid_hz"] for v in (250, 1000, 4000)]
    assert c[0] < c[1] < c[2]


@pytest.mark.parametrize("a", [50, 200, 800])
def test_attack_measured_within_25pct(a):
    m = measure([{"id": "env1.attack_ms", "value": a}], hold=1.5)["attack_ms"]
    assert abs(m - a) / a < 0.25


@pytest.mark.parametrize("r", [0.5, 2, 6])
def test_lfo_rate_recovered(r):
    f = measure([{"id": "lfo1.rate_hz", "value": r}, {"id": "filter.cutoff_hz", "value": 1500}],
                mods=[("lfo1", "filter.cutoff_hz", 0.3)], hold=4.0)
    assert f["movement_rate_hz"] == pytest.approx(r, rel=0.1)


def test_lfo_does_not_fake_slow_attack():
    f = measure([{"id": "lfo1.rate_hz", "value": 2}, {"id": "filter.cutoff_hz", "value": 1500}],
                mods=[("lfo1", "filter.cutoff_hz", 0.3)], hold=2.0)
    assert f["attack_ms"] < 60


def test_unison_creates_width_and_mono_is_mono():
    assert measure([{"id": "osc1.unison_voices", "value": 1}])["stereo_width"] < 0.01
    assert measure([{"id": "osc1.unison_voices", "value": 5}, {"id": "osc1.unison_detune", "value": 25}])["stereo_width"] > 0.2


def test_pitch_correct():
    assert measure([], note=48)["pitch_hz"] == pytest.approx(130.8, rel=0.01)


def test_silence_reported():
    f = measure([{"id": "osc1.enabled", "value": False}])
    assert f.get("silent")
