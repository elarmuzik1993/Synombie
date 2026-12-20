import json

import pytest

from synthproto import schema, tools as T
from synthproto.patch import Patch, PatchError, PatchState, coerce, describe_diff, diff, from_json, to_json


def test_schema_ids_unique_and_ranges_valid():
    ids = [p.id for p in schema.PARAMS]
    assert len(ids) == len(set(ids))
    for p in schema.PARAMS:
        if p.kind in ("float", "int"):
            assert p.min < p.max and p.min <= p.default <= p.max, p.id
            if p.scale == "log":
                assert p.min > 0, p.id
        if p.kind == "enum":
            assert p.default in p.options


def test_norm_roundtrip_log_and_linear():
    for p in schema.PARAMS:
        if p.kind == "float":
            for v in (p.min, p.default, p.max):
                assert p.from_norm(p.to_norm(v)) == pytest.approx(v, rel=1e-9, abs=1e-9)


def test_unknown_param_rejected_with_suggestion():
    with pytest.raises(PatchError, match="Did you mean: filter.cutoff_hz"):
        coerce("filter.cutof_hz", 1000)


def test_out_of_range_clamped_with_warning():
    v, w = coerce("filter.cutoff_hz", 50000)
    assert v == 20000 and "clamped" in w


def test_string_numbers_and_bools_coerced():
    assert coerce("filter.cutoff_hz", "1200")[0] == 1200.0
    assert coerce("osc2.enabled", "true")[0] is True
    assert coerce("osc1.unison_voices", 6.6)[0] == 7


def test_enum_typo_rejected():
    with pytest.raises(PatchError, match="Did you mean 'lp24'"):
        coerce("filter.type", "lp-24")


def test_batch_is_atomic():
    p = Patch()
    with pytest.raises(PatchError):
        p.set_params([{"id": "filter.cutoff_hz", "value": 500}, {"id": "nope", "value": 1}])
    assert p.state.values["filter.cutoff_hz"] == 8000.0


def test_transaction_diff_reject_undo_redo():
    p = Patch()
    p.begin("darker")
    p.set_params([{"id": "filter.cutoff_hz", "value": 900}])
    p.add_modulation("lfo1", "filter.cutoff_hz", 0.3)
    p.reject()
    assert p.state.values["filter.cutoff_hz"] == 8000.0 and not p.state.mods

    p.begin("darker")
    p.set_params([{"id": "filter.cutoff_hz", "value": 900}])
    p.add_modulation("lfo1", "filter.cutoff_hz", 0.3)
    d = p.commit()
    assert {c["id"] for c in d} == {"filter.cutoff_hz", "lfo1->filter.cutoff_hz"}
    assert p.undo() == "darker"
    assert p.state.values["filter.cutoff_hz"] == 8000.0 and not p.state.mods
    p.redo()
    assert p.state.values["filter.cutoff_hz"] == 900.0 and len(p.state.mods) == 1


def test_mod_validation():
    p = Patch()
    with pytest.raises(PatchError, match="not modulatable"):
        p.add_modulation("lfo1", "filter.type", 0.5)
    r = p.add_modulation("lfo1", "osc1.wt_pos", 3)
    assert r["warnings"] and p.state.mods[0].amount == 1.0
    p.add_modulation("lfo1", "osc1.wt_pos", 0.2)  # update, not duplicate
    assert len(p.state.mods) == 1


def test_preset_roundtrip_sparse_and_forward_compatible():
    p = Patch()
    p.set_params([{"id": "filter.cutoff_hz", "value": 900}, {"id": "osc1.unison_voices", "value": 5}])
    p.add_modulation("env2", "filter.cutoff_hz", 0.4)
    p.set_wavetable_script("osc1", "sin(tau*x)")
    text = to_json(p.state)
    raw = json.loads(text)
    assert len(raw["values"]) == 3  # sparse: only non-defaults (incl. wavetable=custom)
    raw["values"]["future.param"] = 1  # from a newer version
    st, warns = from_json(json.dumps(raw))
    assert diff(p.state, st) == [] and any("future.param" in w for w in warns)


def test_newer_preset_version_loads_with_warning():  # SCH-05
    raw = json.loads(to_json(Patch().state))
    raw["version"] = 99
    raw["values"] = {"filter.cutoff_hz": 900, "future.param": 1}
    st, warns = from_json(json.dumps(raw))
    assert st.values["filter.cutoff_hz"] == 900.0
    assert any("version 99" in w for w in warns) and any("future.param" in w for w in warns)


def test_diff_text_has_units():  # PAT-04
    p = Patch()
    p.begin("darker")
    p.set_params([{"id": "filter.cutoff_hz", "value": 2100}, {"id": "filter.type", "value": "bp12"},
                  {"id": "osc2.enabled", "value": True}])
    p.add_modulation("lfo1", "filter.cutoff_hz", 0.25)
    assert describe_diff(p.commit()) == ("osc2.enabled false → true; filter.type lp24 → bp12; "
                                         "filter.cutoff_hz 8000 → 2100 Hz; lfo1->filter.cutoff_hz none → 0.25")


def test_tool_errors_returned_not_raised():
    s = T.Session()
    res, err = T.call(s, "set_params", {"changes": [{"id": "filter.cutof_hz", "value": 900}]})
    assert err and "filter.cutoff_hz" in res["error"]
    res, err = T.call(s, "set_params", '{"changes": [')  # malformed JSON string
    assert err and "not valid JSON" in res["error"]
    res, err = T.call(s, "explode", {})
    assert err


def test_prompt_size_budget():
    s = T.Session()
    sp = T.system_prompt(s)
    tools_json = json.dumps([{"name": t.name, "description": t.description, "input_schema": t.input_schema} for t in T.TOOLS])
    approx_tokens = (len(sp) + len(tools_json)) / 4
    assert approx_tokens < 4000  # fits small local models' context comfortably
