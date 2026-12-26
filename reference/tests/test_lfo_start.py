"""Where an LFO starts and how it fades in (RDD ENG-18) in the prototype."""
import numpy as np
import pytest

from synthproto import engine


@pytest.mark.parametrize("phase,first", [(0, 0), (0.25, 1), (0.75, -1), (1, 0)])
def test_it_starts_at_its_phase(phase, first):
    assert engine.lfo("sine", 2, 1000, phase=phase)[0] == pytest.approx(first, abs=1e-12)


def test_it_reaches_full_depth_when_the_fade_ends():
    sr = 48000
    depth = np.abs(engine.lfo("square", 0.01, sr, sr, fade_ms=500))
    assert depth[0] == 0
    assert depth[sr // 4] == pytest.approx(0.5, abs=0.002)
    np.testing.assert_allclose(depth[sr // 2 + engine.BLOCK:], 1)


def test_the_defaults_are_the_plain_lfo():
    np.testing.assert_array_equal(engine.lfo("saw", 3, 5000), engine.lfo("saw", 3, 5000, phase=0.0, fade_ms=1))
