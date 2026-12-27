"""One tool registry, two front doors: the in-plugin chat (via provider
adapters) and the optional MCP server. Each tool = name, description,
JSON Schema, handler(session, args) -> JSON-able dict.

Errors are returned to the model as tool errors (not exceptions) so it can
correct itself on the next step.
"""
from __future__ import annotations

import json
from dataclasses import dataclass, field
from typing import Any, Callable

from . import analysis, engine, schema, wavescript
from .patch import Patch, PatchError, describe_diff, from_json, to_json

VALUE_ANY = {"anyOf": [{"type": "number"}, {"type": "string"}, {"type": "boolean"}],
             "description": "Number in the parameter's unit, enum option, or true/false"}


@dataclass
class Session:
    patch: Patch = field(default_factory=Patch)
    presets: dict[str, str] = field(default_factory=dict)
    renders: int = 0


@dataclass
class Tool:
    name: str
    description: str
    input_schema: dict
    handler: Callable[[Session, dict], dict]


def _get_patch(s: Session, a: dict) -> dict:
    d = schema.defaults()
    st = s.patch.state
    return {
        "name": st.meta.get("name"),
        "non_default_values": {k: v for k, v in st.values.items() if d[k] != v},
        "modulation": [{"source": r.source, "target": r.target, "amount": r.amount} for r in st.mods],
        "wavetable_scripts": st.wt_scripts,
        **({"lfo_points": st.lfo_points} if st.lfo_points else {}),
        "note": "Parameters not listed are at their defaults (see schema in system prompt).",
    }


def _set_params(s: Session, a: dict) -> dict:
    r = s.patch.set_params(a.get("changes"))
    r["summary"] = describe_diff([{"kind": "param", **c} for c in r["applied"]]) or "no change"
    return r


def _add_mod(s: Session, a: dict) -> dict:
    return s.patch.add_modulation(a.get("source"), a.get("target"), a.get("amount"))


def _remove_mod(s: Session, a: dict) -> dict:
    return s.patch.remove_modulation(a.get("source"), a.get("target"))


def _draw_lfo(s: Session, a: dict) -> dict:
    points, steps = a.get("points"), a.get("steps")
    if (points is None) == (steps is None):
        raise PatchError("Give either points or steps")
    if steps is not None:
        if not isinstance(steps, list) or not 2 <= len(steps) <= schema.MAX_LFO_POINTS // 2:
            raise PatchError(f"steps must be a list of 2 to {schema.MAX_LFO_POINTS // 2} levels")
        n = len(steps)
        points = [[x / n, y] for i, y in enumerate(steps) for x in (i, i + 1)]
    return s.patch.set_lfo_points(a.get("lfo"), points)


def _set_wt(s: Session, a: dict) -> dict:
    script = a.get("script", "")
    frames = wavescript.render(script)  # validates; raises ScriptError
    s.patch.set_wavetable_script(a.get("osc"), script)
    engine._table.cache_clear()
    return {"ok": True, "frames": int(frames.shape[0]), "frame_size": int(frames.shape[1])}


def _render(s: Session, a: dict) -> dict:
    note = int(a.get("note", 48))
    vel = float(a.get("velocity", 0.8))
    hold = float(a.get("hold_s", 1.0))
    if not (12 <= note <= 108):
        raise PatchError("note must be 12..108")
    if not (0.1 <= hold <= 4):
        raise PatchError("hold_s must be 0.1..4")
    tail = min(4.0, max(0.3, 1.2 * s.patch.state.values["env1.release_ms"] / 1000))
    audio = engine.render(s.patch.state, note, vel, hold, tail)
    s.renders += 1
    timing = None
    if any(r.source.startswith("lfo") for r in s.patch.state.mods):
        muted = s.patch.state.clone()
        muted.mods = [r for r in muted.mods if not r.source.startswith("lfo")]
        timing = engine.render(muted, note, vel, hold, tail)
        s.renders += 1
    return analysis.analyze(audio, hold, timing_audio=timing)


def _save(s: Session, a: dict) -> dict:
    name = str(a.get("name", "")).strip()[:64]
    if not name:
        raise PatchError("name required")
    s.patch.state.meta = {"name": name, "tags": [str(t)[:24] for t in a.get("tags", [])][:8]}
    s.presets[name] = to_json(s.patch.state)
    return {"saved": name, "bytes": len(s.presets[name])}


TOOLS: list[Tool] = [
    Tool("get_patch", "Read the current patch: non-default parameter values, modulation routes and wavetable scripts.",
         {"type": "object", "properties": {}}, _get_patch),
    Tool("set_params",
         "Set one or more parameters atomically. Use exact ids from the schema. Out-of-range numbers are clamped and reported.",
         {"type": "object", "properties": {"changes": {"type": "array", "items": {
             "type": "object", "properties": {"id": {"type": "string"}, "value": VALUE_ANY},
             "required": ["id", "value"]}}}, "required": ["changes"]}, _set_params),
    Tool("add_modulation", "Route a modulation source to a modulatable parameter (or update the amount of an existing route).",
         {"type": "object", "properties": {
             "source": {"type": "string", "enum": list(schema.MOD_SOURCES)},
             "target": {"type": "string", "enum": list(schema.MODULATABLE)},
             "amount": {"type": "number", "description": "-1..1, fraction of the target's knob travel"}},
          "required": ["source", "target", "amount"]}, _add_mod),
    Tool("remove_modulation", "Remove a modulation route.",
         {"type": "object", "properties": {
             "source": {"type": "string", "enum": list(schema.MOD_SOURCES)},
             "target": {"type": "string", "enum": list(schema.MODULATABLE)}},
          "required": ["source", "target"]}, _remove_mod),
    Tool("draw_lfo",
         "Draw an LFO's shape, one cycle long, and switch the LFO to it (shape drawn). Give steps for a rhythm: 2 to "
         "16 levels, each held for an equal part of the cycle. Or give points: 2 to 32 [x, y, bend], x from 0 to 1 "
         "over the cycle, y -1..1, bend -1..1 curving the line to the next point (0 straight, above 0 fast then "
         "slow); two points at one x make a jump. Set its speed with rate_hz or sync, and route it to be heard.",
         {"type": "object", "properties": {
             "lfo": {"type": "string", "enum": ["lfo1", "lfo2", "lfo3", "lfo4"]},
             "steps": {"type": "array", "items": {"type": "number"}},
             "points": {"type": "array", "items": {"type": "array", "items": {"type": "number"}}}},
          "required": ["lfo"]}, _draw_lfo),
    Tool("set_wavetable",
         "Generate a custom wavetable from ONE expression in x (phase 0..1) and t (table position 0..1). "
         "Functions: sin cos tanh abs sign exp sqrt clip min max saw square tri noise fold; constants pi tau e. "
         "Example: sin(tau*x) + 0.5*t*sin(tau*3*x). Sets the oscillator's wavetable to 'custom'; sweep it with wt_pos.",
         {"type": "object", "properties": {"osc": {"type": "string", "enum": ["osc1", "osc2"]},
                                           "script": {"type": "string"}}, "required": ["osc", "script"]}, _set_wt),
    Tool("render_and_analyze",
         "Play a test note offline and measure it: brightness (spectral centroid), attack, release, stereo width, "
         "movement rate/depth, noisiness, clipping. Call after edits to check the result matches the request.",
         {"type": "object", "properties": {"note": {"type": "integer", "description": "MIDI note, default 48 (C3)"},
                                           "velocity": {"type": "number"}, "hold_s": {"type": "number"}}}, _render),
    Tool("save_preset", "Save the current patch as a preset with a name and up to 8 tags.",
         {"type": "object", "properties": {"name": {"type": "string"}, "tags": {"type": "array", "items": {"type": "string"}}},
          "required": ["name"]}, _save),
]
BY_NAME = {t.name: t for t in TOOLS}


def call(session: Session, name: str, args: Any) -> tuple[dict, bool]:
    """Execute a tool. Returns (result, is_error). Never raises for model
    mistakes; those come back as errors the model can read."""
    tool = BY_NAME.get(name)
    if tool is None:
        return {"error": f"Unknown tool '{name}'. Tools: {list(BY_NAME)}"}, True
    if isinstance(args, str):  # some providers/models send a JSON string
        try:
            args = json.loads(args) if args.strip() else {}
        except json.JSONDecodeError as e:
            return {"error": f"Arguments were not valid JSON: {e.msg}"}, True
    if not isinstance(args, dict):
        return {"error": "Arguments must be a JSON object"}, True
    try:
        return tool.handler(session, args), False
    except (PatchError, wavescript.ScriptError) as e:
        return {"error": str(e)}, True


def system_prompt(session: Session) -> str:
    return (
        "You are the sound-design assistant inside a wavetable synth plugin. You change the sound ONLY by calling "
        "tools. Work in small steps: make the edits, then call render_and_analyze and check the measurements match "
        "what the user asked for; adjust if not. Finish with one or two sentences describing what you changed.\n\n"
        "PARAMETERS (id [range/options] description; osc1/osc2.level is osc1.level and osc2.level):\n" + schema.compact_schema() +
        "\n\nREFERENCE PATCH (uses every module; copy its structure):\n" + REFERENCE_PATCH +
        "\n\nCURRENT PATCH:\n" + json.dumps(_get_patch(session, {}), separators=(",", ":"))
    )


REFERENCE_PATCH = json.dumps({
    "osc1.wavetable": "basic_shapes", "osc1.wt_pos": 0.66, "osc1.unison_voices": 7, "osc1.unison_detune": 25,
    "osc2.enabled": True, "osc2.wavetable": "square", "osc2.semitones": -12, "osc2.level": 0.5,
    "filter.type": "lp24", "filter.cutoff_hz": 1200, "filter.resonance": 0.35,
    "env2.attack_ms": 2, "env2.decay_ms": 350, "env2.sustain": 0.1,
    "lfo1.shape": "sine", "lfo1.rate_hz": 2,
    "mods": [["env2", "filter.cutoff_hz", 0.4], ["lfo1", "osc1.wt_pos", 0.2]],
    "fx.drive": 0.2, "fx.delay_mix": 0.15,
}, separators=(",", ":"))
