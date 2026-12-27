"""Pitch as a mod target (RDD ENG-22) in the prototype: vibrato, drops and jumps."""
import numpy as np
import pytest

from synthproto import engine
from synthproto.patch import Patch

SR = engine.SR


def sine(routes=(), **values):
    p = Patch()
    r = p.set_params([{"id": "osc1.wavetable", "value": "sine"}, {"id": "filter.enabled", "value": False},
                      {"id": "env1.sustain", "value": 1},
                      *({"id": k.replace("__", "."), "value": v} for k, v in values.items())])
    assert not r.get("rejected"), r
    for route in routes:
        p.add_modulation(*route)
    return p.state


def cents(state, note=93, velocity=0.8):
    """The pitch of each cycle against the note's, in cents, and when, in seconds."""
    x = engine.render(state, note, velocity, 1.0, 0.0)[0].astype(float)
    i = np.where((x[:-1] < 0) & (x[1:] >= 0))[0]
    t = (i + x[i] / (x[i] - x[i + 1])) / SR
    return (t[1:] + t[:-1]) / 2, 1200 * np.log2(1 / np.diff(t) / engine.midi_to_hz(note))


@pytest.mark.parametrize("oscillator", ["osc1", "osc2"])
def test_the_knobs_move_either_oscillator_and_add_up(oscillator):
    only = {"osc1__enabled": oscillator == "osc1", "osc2__enabled": oscillator == "osc2", "osc2__wavetable": "sine"}
    _, c = cents(sine(voice__pitch_st=-5, voice__tune_cents=30, **only))
    np.testing.assert_allclose(c[20:], -470, atol=1)


def test_an_lfo_gives_vibrato_of_its_depth_and_rate():
    t, c = cents(sine([("lfo2", "voice.tune_cents", 0.25)], lfo2__rate_hz=5))
    np.testing.assert_allclose(c, 50 * np.sin(2 * np.pi * 5 * t), atol=1)


def test_an_envelope_drops_the_pitch():
    t, c = cents(sine([("env3", "voice.pitch_st", 0.25)], env3__attack_ms=0.5, env3__decay_ms=100))
    assert 1100 < c[2] < 1200
    np.testing.assert_allclose(c[t > 0.7], 0, atol=1)


def test_a_route_stops_at_the_end_of_the_knob():
    _, c = cents(sine([("velocity", "voice.tune_cents", 1)], voice__tune_cents=50), velocity=1.0)
    np.testing.assert_allclose(c[20:], 100, atol=1)
