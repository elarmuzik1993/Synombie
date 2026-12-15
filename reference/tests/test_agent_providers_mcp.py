"""End-to-end: agent loop + both wire formats + MCP, with a scripted fake
LLM (no network here). The fake LLM also checks every request it receives
against each provider's conversation rules, so adapter bugs fail loudly."""
import json

import anyio
import pytest

from synthproto import tools as T
from synthproto.agent import run_turn
from synthproto.providers import AnthropicAdapter, OpenAIAdapter, portable_schema

# ---------------------------------------------------------------- request checks

def check_anthropic(req):
    assert isinstance(req["system"], str) and req["tools"] and "input_schema" in req["tools"][0]
    msgs = req["messages"]
    assert msgs[0]["role"] == "user"
    for a, b in zip(msgs, msgs[1:]):
        assert a["role"] != b["role"], "roles must alternate"
        if a["role"] == "assistant":
            ids = {c["id"] for c in a["content"] if c["type"] == "tool_use"}
            if ids:
                got = {c["tool_use_id"] for c in b["content"] if c["type"] == "tool_result"}
                assert ids == got, "every tool_use needs a tool_result"


def check_openai(req):
    msgs = req["messages"]
    assert msgs[0]["role"] == "system" and req["tools"][0]["type"] == "function"
    for i, m in enumerate(msgs):
        if m["role"] == "assistant" and m.get("tool_calls"):
            ids = [c["id"] for c in m["tool_calls"]]
            assert all(isinstance(c["function"]["arguments"], str) for c in m["tool_calls"])
            following = [x["tool_call_id"] for x in msgs[i + 1:i + 1 + len(ids)] if x["role"] == "tool"]
            assert following == ids, "tool messages must follow, in order"


def last_results(req, fmt):
    if fmt == "anthropic":
        last = req["messages"][-1]
        if last["role"] == "user" and isinstance(last["content"], list):
            return [(c["content"], c.get("is_error", False)) for c in last["content"]]
        return []
    out = []
    for m in reversed(req["messages"]):
        if m["role"] != "tool":
            break
        out.insert(0, (m["content"].removeprefix("ERROR: "), m["content"].startswith("ERROR: ")))
    return out


# ---------------------------------------------------------------- fake LLM

def make_llm(fmt, brain, style="native"):
    n = {"i": 0}

    def wrap(text, calls):
        n["i"] += 1
        if fmt == "anthropic":
            content = ([{"type": "text", "text": text}] if text else []) + [
                {"type": "tool_use", "id": f"toolu_{n['i']}_{k}", "name": c[0], "input": c[1]} for k, c in enumerate(calls)]
            return {"type": "message", "role": "assistant", "content": content,
                    "stop_reason": "tool_use" if calls else "end_turn"}
        if style == "text_fallback" and calls:  # small local model printing JSON instead of tool_calls
            body = "\n".join(f"```json\n{json.dumps({'name': c[0], 'arguments': c[1]})}\n```" for c in calls)
            return {"choices": [{"message": {"role": "assistant", "content": body}, "finish_reason": "stop"}]}
        tc = [{"id": f"call_{n['i']}_{k}", "type": "function",
               "function": {"name": c[0], "arguments": c[1] if isinstance(c[1], str) else json.dumps(c[1])}}
              for k, c in enumerate(calls)]
        msg = {"role": "assistant", "content": text or None}
        if tc:
            msg["tool_calls"] = tc
        return {"choices": [{"message": msg, "finish_reason": "tool_calls" if tc else "stop"}]}

    def llm(req):
        (check_anthropic if fmt == "anthropic" else check_openai)(req)
        text, calls = brain(last_results(req, fmt), n["i"])
        return wrap(text, calls)

    return llm


def darker_wobble_brain(malformed_first=False):
    """Scripted 'model': makes a typo, reads the error, fixes it, checks the
    measurement, then answers."""
    def brain(results, step):
        if step == 0:
            if malformed_first:
                return "", [("set_params", '{"changes": [{"id": "filter.cutoff_hz", "value": 900}')]  # truncated JSON
            return "", [("get_patch", {}), ("set_params", {"changes": [
                {"id": "filter.cutof_hz", "value": 900}, {"id": "lfo1.rate_hz", "value": 0.5}]})]
        last = results[-1][0] if results else ""
        if "Did you mean: filter.cutoff_hz" in last or "not valid JSON" in last:
            return "", [("set_params", {"changes": [{"id": "filter.cutoff_hz", "value": 900},
                                                    {"id": "lfo1.rate_hz", "value": 0.5}]}),
                        ("add_modulation", {"source": "lfo1", "target": "filter.cutoff_hz", "amount": 0.3})]
        if '"applied"' in last or '"added"' in last:
            return "", [("render_and_analyze", {"note": 48, "hold_s": 4})]
        if "centroid_hz" in last:
            f = json.loads(last)
            assert f["movement_rate_hz"] == pytest.approx(0.5, rel=0.15)
            return f"Darker (centroid {f['centroid_hz']} Hz) with a 0.5 Hz filter wobble.", []
        raise AssertionError(f"unexpected state: {results}")
    return brain


EXPECTED = {("filter.cutoff_hz", 8000.0, 900.0), ("lfo1.rate_hz", 1.0, 0.5), ("lfo1->filter.cutoff_hz", None, 0.3)}


@pytest.mark.parametrize("fmt,adapter,style,malformed", [
    ("anthropic", AnthropicAdapter(), "native", False),
    ("openai", OpenAIAdapter(), "native", False),
    ("openai", OpenAIAdapter(), "native", True),          # malformed arguments JSON
    ("openai", OpenAIAdapter(), "text_fallback", False),  # tool call printed as text
    ("openai", OpenAIAdapter(schema_level="basic"), "native", False),
])
def test_turn_end_to_end(fmt, adapter, style, malformed):
    s = T.Session()
    res, hist = run_turn(s, adapter, make_llm(fmt, darker_wobble_brain(malformed), style), "Make it darker with a slow wobble")
    assert res.stopped == "done" and res.steps <= 5
    assert {(d["id"], d["from"], d["to"]) for d in res.pending_diff} == EXPECTED
    assert "0.5 Hz" in res.text
    # Reject restores everything
    s.patch.reject()
    assert s.patch.state.values["filter.cutoff_hz"] == 8000.0 and not s.patch.state.mods


def test_accept_then_undo():
    s = T.Session()
    run_turn(s, AnthropicAdapter(), make_llm("anthropic", darker_wobble_brain()), "darker wobble")
    s.patch.commit()
    assert s.patch.state.values["filter.cutoff_hz"] == 900.0
    s.patch.undo()
    assert s.patch.state.values["filter.cutoff_hz"] == 8000.0 and not s.patch.state.mods


def test_runaway_model_is_stopped():
    s = T.Session()
    loop = lambda results, step: ("", [("get_patch", {})] * 4)
    res, _ = run_turn(s, OpenAIAdapter(), make_llm("openai", loop), "x", max_steps=8, max_tool_calls=10)
    assert res.stopped == "max_steps"
    assert sum(1 for e in res.tool_log if e["error"]) == 32 - 10  # budget enforced


def test_basic_schema_has_no_unions():
    s = json.dumps([portable_schema(t.input_schema, "basic") for t in T.TOOLS])
    assert "anyOf" not in s and "oneOf" not in s


def test_provider_error_surfaces():
    with pytest.raises(RuntimeError, match="overloaded"):
        AnthropicAdapter().parse_response({"type": "error", "error": {"type": "overloaded_error", "message": "overloaded"}})
    with pytest.raises(RuntimeError, match="rate"):
        OpenAIAdapter().parse_response({"error": {"message": "rate limit"}})


# ---------------------------------------------------------------- MCP

def test_mcp_server_same_tools_and_undo():
    from mcp import Client
    from synthproto.mcp_server import build_server

    s = T.Session()

    async def main():
        async with Client(build_server(s)) as c:
            listed = await c.list_tools()
            names = sorted(t.name for t in listed.tools)
            ok = await c.call_tool("set_params", {"changes": [{"id": "filter.cutoff_hz", "value": 1200}]})
            bad = await c.call_tool("set_params", {"changes": [{"id": "filter.cutof_hz", "value": 1}]})
            ana = await c.call_tool("render_and_analyze", {"hold_s": 0.5})
            return names, ok, bad, ana

    names, ok, bad, ana = anyio.run(main)
    assert names == sorted(T.BY_NAME)
    assert not ok.is_error and bad.is_error and "Did you mean" in bad.content[0].text
    assert "centroid_hz" in ana.content[0].text
    assert s.patch.state.values["filter.cutoff_hz"] == 1200.0
    s.patch.undo()
    assert s.patch.state.values["filter.cutoff_hz"] == 8000.0
