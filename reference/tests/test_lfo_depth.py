"""Each LFO's depth, which every source but an LFO can move (RDD ENG-23), in the prototype."""
import numpy as np
import pytest

from synthproto import engine
from synthproto.patch import Patch, PatchError


def sound(depth, *routes):
    p = Patch()
    r = p.set_params([{"id": "lfo2.depth", "value": depth}, {"id": "lfo2.rate_hz", "value": 6},
                      {"id": "env2.attack_ms", "value": 0.5}, {"id": "env2.sustain", "value": 1}])
    assert not r.get("rejected"), r
    for route in routes:
        p.add_modulation(*route)
    return p.state


def play(state, **how):
    return engine.render(state, 60, hold_s=0.4, tail_s=0.1, **how)


VIBRATO = ("lfo2", "voice.tune_cents", 0.4)


def test_at_nothing_the_lfo_is_not_there():
    np.testing.assert_array_equal(play(sound(0, VIBRATO)), play(sound(1)))


def test_half_the_depth_is_half_the_amount():
    np.testing.assert_allclose(play(sound(0.5, VIBRATO)), play(sound(1, ("lfo2", "voice.tune_cents", 0.2))), atol=1e-9)


def test_the_wheel_brings_it_in_and_the_depth_stops_at_the_knobs_ends():
    routed = sound(0, VIBRATO, ("modwheel", "lfo2.depth", 1))
    np.testing.assert_array_equal(play(routed), play(sound(1)))
    np.testing.assert_allclose(play(routed, wheel=0.5), play(sound(0.5, VIBRATO)), atol=1e-9)
    np.testing.assert_array_equal(play(sound(0.6, VIBRATO, ("modwheel", "lfo2.depth", 1)), wheel=1),
                                  play(sound(1, VIBRATO)))
    np.testing.assert_array_equal(play(sound(0.6, VIBRATO, ("velocity", "lfo2.depth", -1))), play(sound(1)))


@pytest.mark.parametrize("source", ["lfo1", "lfo2"])
def test_an_lfo_cannot_move_a_depth(source):
    p = Patch()
    with pytest.raises(PatchError, match="An LFO cannot move an LFO's depth.*env2.*modwheel"):
        p.add_modulation(source, "lfo2.depth", 0.5)
    assert not p.state.mods
