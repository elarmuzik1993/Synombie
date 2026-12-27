"""Patch model: values + modulation routes + wavetable scripts, with
validated edits, diffs, transactional undo/redo and JSON presets.

Rules (all tested):
* Unknown parameter ids are rejected, with close-match suggestions so the
  LLM can correct itself on the next step.
* Numeric values out of range are clamped and reported as warnings (LLMs
  overshoot ranges often; clamping keeps the session moving).
* Wrong types / unknown enum options are rejected.
* A batch is atomic: if any change is rejected, nothing is applied.
* Every AI turn is one transaction = one undo step, and produces a diff the
  user can accept or reject as a whole.
"""
from __future__ import annotations

import copy
import difflib
import json
import math
from dataclasses import dataclass, field
from typing import Any

from . import schema

PRESET_FORMAT = "aisynth-preset"
PRESET_VERSION = 1


class PatchError(ValueError):
    pass


@dataclass
class ModRoute:
    source: str
    target: str
    amount: float

    def key(self) -> tuple[str, str]:
        return (self.source, self.target)


@dataclass
class PatchState:
    values: dict[str, Any] = field(default_factory=schema.defaults)
    mods: list[ModRoute] = field(default_factory=list)
    wt_scripts: dict[str, str] = field(default_factory=dict)  # "osc1" -> script
    lfo_points: dict[str, list[list[float]]] = field(default_factory=dict)  # "lfo1" -> [[x, y, bend], ...]
    meta: dict[str, Any] = field(default_factory=lambda: {"name": "Init", "tags": []})

    def clone(self) -> "PatchState":
        return copy.deepcopy(self)


def _suggest(pid: str) -> list[str]:
    return difflib.get_close_matches(pid, schema.BY_ID.keys(), n=3, cutoff=0.5)


def coerce(pid: str, value: Any) -> tuple[Any, str | None]:
    """Validate one value. Returns (value, warning) or raises PatchError."""
    p = schema.BY_ID.get(pid)
    if p is None:
        sug = _suggest(pid)
        hint = f" Did you mean: {', '.join(sug)}?" if sug else ""
        raise PatchError(f"Unknown parameter '{pid}'.{hint}")
    if p.kind == "bool":
        if isinstance(value, bool):
            return value, None
        if isinstance(value, str) and value.lower() in ("true", "false", "on", "off"):
            return value.lower() in ("true", "on"), None
        raise PatchError(f"{pid} expects true/false, got {value!r}")
    if p.kind == "enum":
        if value in p.options:
            return value, None
        sug = difflib.get_close_matches(str(value), p.options, n=1)
        hint = f" Did you mean '{sug[0]}'?" if sug else ""
        raise PatchError(f"{pid} must be one of {list(p.options)}, got {value!r}.{hint}")
    # numeric
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        try:
            value = float(value)
        except (TypeError, ValueError):
            raise PatchError(f"{pid} expects a number ({p.unit or 'unitless'}), got {value!r}") from None
    if not math.isfinite(value):
        raise PatchError(f"{pid} must be finite")
    warn = None
    if value < p.min or value > p.max:
        clamped = min(p.max, max(p.min, value))
        warn = f"{pid}={value:g} out of range [{p.min:g}, {p.max:g}] {p.unit}; clamped to {clamped:g}"
        value = clamped
    if p.kind == "int":
        value = int(round(value))
    else:
        value = float(value)
    return value, warn


def check_lfo_points(lfo: str, points: Any) -> tuple[list[list[float]], list[str]]:
    """A drawn LFO shape (ENG-20): [x, y] or [x, y, bend] points over one cycle. Returns them with every
    bend filled in, and warnings; raises PatchError."""
    if f"{lfo}.shape" not in schema.BY_ID:
        raise PatchError(f"Unknown LFO '{lfo}'")
    if not isinstance(points, list) or not 2 <= len(points) <= schema.MAX_LFO_POINTS:
        raise PatchError(f"points must be a list of 2 to {schema.MAX_LFO_POINTS} [x, y, bend]")
    out, clamped = [], False
    for n, p in enumerate(points, 1):
        if not isinstance(p, list) or not 2 <= len(p) <= 3 or not all(
                isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) for v in p):
            raise PatchError(f"point {n} must be [x, y] or [x, y, bend], all numbers")
        x, y, bend = [float(v) for v in p] + [0.0] * (3 - len(p))
        if not 0 <= x <= 1:
            raise PatchError(f"point {n}: x must be 0..1")
        if out and x < out[-1][0]:
            raise PatchError(f"point {n}: x must not be less than the point before's")
        held = [x, max(-1.0, min(1.0, y)), max(-1.0, min(1.0, bend))]
        clamped = clamped or held != [x, y, bend]
        out.append(held)
    if out[0][0] != 0 or out[-1][0] != 1:
        raise PatchError("the first point must be at x 0 and the last at x 1")
    return out, ["y and bend clamped to -1..1"] if clamped else []


class Patch:
    """Holds current state and history. All edits go through here."""

    def __init__(self, state: PatchState | None = None):
        self.state = state or PatchState()
        self._undo: list[tuple[str, PatchState]] = []
        self._redo: list[tuple[str, PatchState]] = []
        self._txn: tuple[str, PatchState] | None = None

    # ---------------- transactions
    def begin(self, label: str) -> None:
        if self._txn is None:
            self._txn = (label, self.state.clone())

    def commit(self) -> list[dict]:
        """Close the transaction; returns its diff (empty -> nothing recorded)."""
        if self._txn is None:
            return []
        label, before = self._txn
        self._txn = None
        d = diff(before, self.state)
        if d:
            self._undo.append((label, before))
            self._redo.clear()
        return d

    def reject(self) -> None:
        """Throw away the open transaction (user pressed Reject)."""
        if self._txn is not None:
            self.state = self._txn[1]
            self._txn = None

    def undo(self) -> str | None:
        if not self._undo:
            return None
        label, before = self._undo.pop()
        self._redo.append((label, self.state.clone()))
        self.state = before
        return label

    def redo(self) -> str | None:
        if not self._redo:
            return None
        label, after = self._redo.pop()
        self._undo.append((label, self.state.clone()))
        self.state = after
        return label

    # ---------------- edits
    def set_params(self, changes: list[dict]) -> dict:
        if not isinstance(changes, list) or not changes:
            raise PatchError("changes must be a non-empty list of {id, value}")
        staged: dict[str, Any] = {}
        warnings, errors = [], []
        for ch in changes:
            try:
                v, w = coerce(ch.get("id", ""), ch.get("value"))
                staged[ch["id"]] = v
                if w:
                    warnings.append(w)
            except PatchError as e:
                errors.append(str(e))
        if errors:  # atomic: nothing applied
            raise PatchError("No changes applied. " + " ".join(errors))
        applied = []
        for pid, v in staged.items():
            old = self.state.values[pid]
            if old != v:
                self.state.values[pid] = v
                applied.append({"id": pid, "from": old, "to": v})
        return {"applied": applied, "warnings": warnings}

    def add_modulation(self, source: str, target: str, amount: float) -> dict:
        if source not in schema.MOD_SOURCES:
            raise PatchError(f"Unknown mod source '{source}'. Sources: {list(schema.MOD_SOURCES)}")
        if target not in schema.MODULATABLE:
            sug = difflib.get_close_matches(target, schema.MODULATABLE, n=2)
            raise PatchError(f"'{target}' is not modulatable. Modulatable: {list(schema.MODULATABLE)}"
                             + (f". Did you mean {sug[0]}?" if sug else ""))
        if source.startswith("lfo") and target.startswith("lfo"):  # nothing can move itself in a circle
            free = [s for s in schema.MOD_SOURCES if not s.startswith("lfo")]
            raise PatchError(f"An LFO cannot move an LFO's depth. Sources that can: {free}")
        try:
            amount = float(amount)
        except (TypeError, ValueError):
            raise PatchError("amount must be a number in -1..1") from None
        warn = None
        if not -1 <= amount <= 1:
            warn = f"amount {amount:g} clamped to -1..1"
            amount = max(-1.0, min(1.0, amount))
        for r in self.state.mods:
            if r.key() == (source, target):
                old = r.amount
                r.amount = amount
                return {"updated": {"source": source, "target": target, "from": old, "to": amount}, "warnings": [warn] if warn else []}
        if len(self.state.mods) >= schema.MAX_MOD_ROUTES:
            raise PatchError(f"Mod matrix full ({schema.MAX_MOD_ROUTES} routes). Remove one first.")
        self.state.mods.append(ModRoute(source, target, amount))
        return {"added": {"source": source, "target": target, "amount": amount}, "warnings": [warn] if warn else []}

    def remove_modulation(self, source: str, target: str) -> dict:
        before = len(self.state.mods)
        self.state.mods = [r for r in self.state.mods if r.key() != (source, target)]
        if len(self.state.mods) == before:
            raise PatchError(f"No route {source} -> {target}")
        return {"removed": {"source": source, "target": target}}

    def set_wavetable_script(self, osc: str, script: str) -> None:
        if osc not in ("osc1", "osc2"):
            raise PatchError("osc must be osc1 or osc2")
        self.state.wt_scripts[osc] = script
        self.state.values[f"{osc}.wavetable"] = "custom"

    def set_lfo_points(self, lfo: str, points: Any) -> dict:
        """Draws an LFO's shape and switches the LFO to it."""
        checked, warnings = check_lfo_points(lfo, points)
        self.state.lfo_points[lfo] = checked
        self.state.values[f"{lfo}.shape"] = "drawn"
        return {"lfo": lfo, "points": checked, "warnings": warnings}


# ---------------- diff
def diff(a: PatchState, b: PatchState) -> list[dict]:
    out = []
    for pid in schema.BY_ID:
        if a.values[pid] != b.values[pid]:
            out.append({"kind": "param", "id": pid, "from": a.values[pid], "to": b.values[pid]})
    am = {r.key(): r.amount for r in a.mods}
    bm = {r.key(): r.amount for r in b.mods}
    for k in sorted(set(am) | set(bm)):
        if am.get(k) != bm.get(k):
            out.append({"kind": "mod", "id": f"{k[0]}->{k[1]}", "from": am.get(k), "to": bm.get(k)})
    for name in sorted(set(a.lfo_points) | set(b.lfo_points)):
        if a.lfo_points.get(name) != b.lfo_points.get(name):
            out.append({"kind": "lfo", "id": name, "from": a.lfo_points.get(name), "to": b.lfo_points.get(name)})
    for osc in sorted(set(a.wt_scripts) | set(b.wt_scripts)):
        if a.wt_scripts.get(osc) != b.wt_scripts.get(osc):
            out.append({"kind": "wavetable", "id": osc, "from": a.wt_scripts.get(osc), "to": b.wt_scripts.get(osc)})
    return out


def describe_diff(d: list[dict]) -> str:
    """Human line for the chat panel (PAT-04), e.g. 'filter.cutoff_hz 8000 → 1200 Hz'."""
    def fmt(v):
        if isinstance(v, bool):
            return "true" if v else "false"
        if isinstance(v, float):
            return f"{v:.4g}"
        return "none" if v is None else str(v)
    parts = []
    for c in d:
        if c["kind"] == "wavetable":
            parts.append(f"{c['id']} wavetable script {'set' if c['to'] else 'cleared'}")
        elif c["kind"] == "lfo":
            parts.append(f"{c['id']} shape {'drawn' if c['to'] else 'cleared'}")
        else:
            p = schema.BY_ID.get(c["id"]) if c["kind"] == "param" else None
            unit = f" {p.unit}" if p is not None and p.unit else ""
            parts.append(f"{c['id']} {fmt(c['from'])} → {fmt(c['to'])}{unit}")
    return "; ".join(parts)


# ---------------- presets
def to_json(state: PatchState) -> str:
    """Sparse preset: only non-default values are stored. Keeps files small,
    diffable, and robust to new parameters being added later."""
    d = schema.defaults()
    return json.dumps({
        "format": PRESET_FORMAT,
        "version": PRESET_VERSION,
        "meta": state.meta,
        "values": {k: v for k, v in state.values.items() if d[k] != v},
        "mods": [{"source": r.source, "target": r.target, "amount": r.amount} for r in state.mods],
        "wavetables": state.wt_scripts,
        **({"lfos": state.lfo_points} if state.lfo_points else {}),
    }, indent=1, sort_keys=True)


def from_json(text: str) -> tuple[PatchState, list[str]]:
    """Load a preset. Unknown params are skipped with a warning (forward
    compatibility, SCH-05: a newer version loads too); values are validated
    exactly like AI edits."""
    raw = json.loads(text)
    if not isinstance(raw, dict) or raw.get("format") != PRESET_FORMAT:
        raise PatchError("Not a preset file")
    warns = []
    version = raw.get("version", 0)
    if isinstance(version, bool) or not isinstance(version, int):
        raise PatchError("Preset version must be a whole number")
    if version > PRESET_VERSION:
        warns.append(f"preset version {version} is newer than this synth's {PRESET_VERSION}; unknown parameters skipped")
    st = PatchState()
    st.meta = raw.get("meta", st.meta)
    for k, v in raw.get("values", {}).items():
        if k not in schema.BY_ID:
            warns.append(f"skipped unknown parameter {k}")
            continue
        st.values[k], w = coerce(k, v)
        if w:
            warns.append(w)
    p = Patch(st)
    for m in raw.get("mods", []):
        p.add_modulation(m["source"], m["target"], m["amount"])
    st.wt_scripts = dict(raw.get("wavetables", {}))
    for name, points in raw.get("lfos", {}).items():
        st.lfo_points[name], w = check_lfo_points(name, points)
        warns += w
    return st, warns
