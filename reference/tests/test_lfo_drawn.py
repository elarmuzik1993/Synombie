"""The drawn LFO shape (RDD ENG-20) in the prototype."""
import numpy as np
import pytest

from synthproto import engine, tools
from synthproto.patch import Patch, PatchError, diff, from_json, to_json

POINTS = [[0, -1, 0.5], [0.25, 1, 0], [0.25, 0], [0.75, 0.5, -1], [1, -0.5]]


def test_the_shape_goes_through_its_points_and_jumps_between_two_at_one_x():
    at = lambda *x: engine.drawn([p + [0] * (3 - len(p)) for p in POINTS], np.array(x, dtype=float))
    np.testing.assert_allclose(at(0, 0.25, 0.5, 0.75), [-1, 0, 0.25, 0.5], atol=1e-12)
    np.testing.assert_allclose(at(0.125), [-1 + 2 * 0.725], atol=1e-12)  # halfway, 0.5 + 0.45 * 0.5 there
    np.testing.assert_allclose(at(0.875), [0.5 - 0.05], atol=1e-12)
    np.testing.assert_allclose(at(0.25 - 1e-9), [1], atol=1e-6)


def test_an_undrawn_one_is_a_triangle():
    np.testing.assert_allclose(engine.lfo("drawn", 3, 48000), engine.lfo("triangle", 3, 48000), atol=1e-12)


def test_points_are_checked_and_bends_filled_in():
    p = Patch()
    r = p.set_lfo_points("lfo2", [[0, -3], [1, 1, 0.5]])
    assert r["warnings"] and p.state.lfo_points["lfo2"] == [[0, -1, 0], [1, 1, 0.5]]
    assert p.state.values["lfo2.shape"] == "drawn"
    before = p.state.clone()
    for lfo, points in [("lfo9", [[0, 0], [1, 0]]), ("lfo1", [[0, 0]]), ("lfo1", [[0, 0]] * 33), ("lfo1", "saw"),
                        ("lfo1", [[0.1, 0], [1, 0]]), ("lfo1", [[0, 0], [0.9, 0]]), ("lfo1", [[0, 0], [1]]),
                        ("lfo1", [[0, 0], [0.6, 0], [0.5, 0], [1, 0]]), ("lfo1", [[0, float("nan")], [1, 0]])]:
        with pytest.raises(PatchError):
            p.set_lfo_points(lfo, points)
    assert p.state == before


def test_reject_undo_and_presets_bring_back_the_exact_points():
    p = Patch()
    p.begin("draw")
    p.set_lfo_points("lfo1", POINTS)
    drawn = p.state.clone()
    p.commit()
    p.begin("again")
    p.set_lfo_points("lfo1", [[0, 0.1], [1, 1 / 3]])
    p.reject()
    assert p.state == drawn
    p.undo()
    assert not p.state.lfo_points and p.state.values["lfo1.shape"] == "sine"
    p.redo()
    assert p.state == drawn
    loaded, warnings = from_json(to_json(p.state))
    assert not warnings and not diff(loaded, drawn) and loaded == drawn


def test_the_tool_takes_points_or_steps():
    s = tools.Session()
    out, bad = tools.call(s, "draw_lfo", {"lfo": "lfo1", "steps": [1, -1, 0.5, -1]})
    assert not bad and len(out["points"]) == 8
    x = engine.drawn(out["points"], np.array([0, 0.2, 0.25, 0.6, 0.99]))
    np.testing.assert_allclose(x, [1, 1, -1, 0.5, -1])
    assert tools.call(s, "get_patch", {})[0]["lfo_points"] == {"lfo1": out["points"]}
    for args in ({"lfo": "lfo1"}, {"lfo": "lfo1", "steps": [1] * 17}, {"lfo": "lfo1", "steps": [1, "x"]},
                 {"lfo": "lfo1", "steps": [0, 1], "points": [[0, 0], [1, 0]]}):
        assert tools.call(s, "draw_lfo", args)[1]


def test_a_drawn_gate_is_heard():
    p = Patch()
    p.set_params([{"id": "lfo1.rate_hz", "value": 2}, {"id": "env1.sustain", "value": 1},
                  {"id": "osc1.level", "value": 0.5}])
    p.add_modulation("lfo1", "osc1.level", 0.5)
    p.set_lfo_points("lfo1", [[0, 1], [0.5, 1], [0.5, -1], [1, -1]])
    x = np.abs(engine.render(p.state, 48, 0.8, 1.0, 0.1))
    x = x.max(axis=int(np.argmin(x.shape)))
    open_, shut = x[2000:11000].max(), x[11300:21900].max()  # the two halves of the first cycle
    assert open_ > 0.05 and shut < 0.02 * open_
