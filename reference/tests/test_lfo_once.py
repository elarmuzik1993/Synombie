"""An LFO that plays once per note (RDD ENG-21) in the prototype."""
import numpy as np
import pytest

from synthproto import engine
from synthproto.patch import Patch

SR = 48000


@pytest.mark.parametrize("shape,end", [("sine", 0), ("triangle", -1), ("saw", 1), ("square", -1), ("drawn", 0.25)])
def test_it_plays_one_cycle_and_stays_at_its_end(shape, end):
    points = [[0, 1, 0], [0.5, -1, 0.3], [1, 0.25, 0]]
    once = engine.lfo(shape, 4, SR, SR, points=points, once=True)
    ever = engine.lfo(shape, 4, SR, SR, points=points)
    np.testing.assert_allclose(once[:11968], ever[:11968], atol=1e-9)
    np.testing.assert_allclose(once[12032:], end, atol=1e-9)


def test_its_start_point_shortens_it():
    x = engine.lfo("saw", 1, SR, SR, phase=0.75, once=True)
    np.testing.assert_allclose([x[0], x[12032]], [0.5, 1], atol=1e-9)


def test_the_last_of_two_points_at_the_end_counts():
    assert engine.drawn([[0, 0, 0], [1, 1, 0], [1, -0.5, 0]], np.array([1.0]))[0] == -0.5


def test_the_start_option_reaches_the_sound():
    p = Patch()
    p.set_params([{"id": "lfo1.rate_hz", "value": 4}, {"id": "lfo1.shape", "value": "square"},
                  {"id": "lfo1.start", "value": "once"}, {"id": "env1.sustain", "value": 1},
                  {"id": "osc1.level", "value": 0.5}])
    p.add_modulation("lfo1", "osc1.level", 0.5)
    x = np.abs(engine.render(p.state, 48, 0.8, 1.0, 0.1)).max(axis=0)
    assert x[1000:5000].max() > 0.05 and x[6000:44000].max() < 0.001
