"""The random LFO shapes (RDD ENG-19) in the prototype."""
import numpy as np
import pytest

from synthproto import engine


def test_levels_spread_evenly_and_do_not_follow_each_other():
    level = engine.random_level(16, np.arange(20000))
    assert level.min() >= -1 and level.max() <= 1
    counts, _ = np.histogram(level, bins=10, range=(-1, 1))
    assert counts.min() > 1800 and counts.max() < 2200
    assert abs(np.corrcoef(level[:-1], level[1:])[0, 1]) < 0.03
    assert abs(np.corrcoef(level, engine.random_level(17, np.arange(20000)))[0, 1]) < 0.03


def test_a_step_holds_one_level_a_cycle():
    sr = 48000
    x = engine.lfo("random_step", 10, sr, sr, seed=3)
    for cycle in range(10):
        held = x[cycle * 4800 + engine.BLOCK:(cycle + 1) * 4800 - engine.BLOCK]
        np.testing.assert_allclose(held, engine.random_level(3, cycle))


def test_the_smooth_one_glides_between_the_same_levels():
    sr = 48000
    x = engine.lfo("random_smooth", 10, sr, sr, seed=3)
    np.testing.assert_allclose(x[::4800], engine.random_level(3, np.arange(10)), atol=1e-9)
    assert np.abs(np.diff(x)).max() <= 2 * 1.5 / 4800 + 1e-9  # the whole range at the curve's steepest


@pytest.mark.parametrize("shape", ["random_step", "random_smooth"])
def test_the_seed_decides(shape):
    a, b, c = (engine.lfo(shape, 5, 48000, seed=s) for s in (1, 1, 2))
    np.testing.assert_array_equal(a, b)
    assert np.abs(a - c).max() > 0.1
