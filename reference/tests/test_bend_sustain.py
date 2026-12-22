"""Pitch bend and the sustain pedal (RDD ENG-10, ENG-11) in the prototype's render."""
import math

import numpy as np
import pytest

from synthproto import engine
from synthproto.patch import Patch


def sine_patch(**values):
    p = Patch()
    p.set_params([{"id": "osc1.wavetable", "value": "sine"}, {"id": "filter.enabled", "value": False},
                  *({"id": k.replace("__", "."), "value": v} for k, v in values.items())])
    return p.state


def pitch_hz(audio, sr=engine.SR):
    """Rising zero crossings, interpolated, over the steady part."""
    x = audio[0][sr // 10: sr]
    i = np.where((x[:-1] < 0) & (x[1:] >= 0))[0]
    t = i + x[i] / (x[i] - x[i + 1])
    return (len(t) - 1) / (t[-1] - t[0]) * sr


@pytest.mark.parametrize("semitones", [0, 2, 24])
@pytest.mark.parametrize("bend", [-1.0, 0.5, 1.0])
def test_bend_lands_within_a_cent_of_its_range(semitones, bend):
    state = sine_patch(voice__bend_range_st=semitones)
    hz = pitch_hz(engine.render(state, note=69, bend=bend))
    assert abs(1200 * math.log2(hz / 440) - 100 * bend * semitones) < 1


def test_the_pedal_holds_the_note_until_it_lifts():
    state = sine_patch(env1__release_ms=20)
    held = engine.render(state, hold_s=1.0, tail_s=0.5)
    pedal = engine.render(state, hold_s=0.2, tail_s=0.5, pedal_s=1.0)
    assert np.array_equal(held, pedal)
