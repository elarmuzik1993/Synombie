"""LFOs in time with the song (RDD ENG-17) in the prototype's render."""
import numpy as np
import pytest

from synthproto import engine, schema
from synthproto.patch import Patch


@pytest.mark.parametrize("length,beats", [("1bar", 4), ("8bar", 32), ("1/4", 1), ("1/8", 0.5), ("1/32", 0.125),
                                          ("1/2d", 3), ("1/16d", 0.375), ("1/4t", 2 / 3), ("1/16t", 1 / 6)])
@pytest.mark.parametrize("bpm", [60, 120, 174])
def test_a_cycle_lasts_its_length(length, beats, bpm):
    assert engine.sync_hz(length, bpm) == pytest.approx(bpm / 60 / beats)


def test_bars_follow_the_time_signature():
    assert engine.sync_hz("1bar", 120, beats_per_bar=3) == pytest.approx(2 / 3)
    assert engine.sync_hz("1/4", 120, beats_per_bar=3) == pytest.approx(2)


def test_every_length_has_a_rate():
    assert all(engine.sync_hz(x, 120) > 0 for x in schema.BY_ID["lfo1.sync"].options if x != "off")


def patch(**values):
    p = Patch()
    p.set_params([{"id": "osc1.wavetable", "value": "sine"},
                  *({"id": k.replace("__", "."), "value": v} for k, v in values.items())])
    p.add_modulation("lfo1", "filter.cutoff_hz", 0.3)
    return p.state


def test_a_synced_lfo_plays_as_one_at_that_rate():
    synced = engine.render(patch(lfo1__sync="1/8", lfo1__rate_hz=0.3), bpm=140)
    by_hand = engine.render(patch(lfo1__rate_hz=140 / 30), bpm=90)
    np.testing.assert_allclose(synced, by_hand, atol=1e-9)
