"""Parameter schema: the single source of truth shared by the engine, the UI,
the preset format and the LLM tools.

Every parameter has a stable, human-readable path id (ZynAddSubFX-style),
a unit, a range, a scale (linear/log) and a one-line description. The LLM
sees exactly this, so names and units matter more than anything else.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field
from typing import Any


@dataclass(frozen=True)
class Param:
    id: str
    kind: str  # "float" | "int" | "enum" | "bool"
    default: Any
    min: float | None = None
    max: float | None = None
    unit: str = ""
    scale: str = "linear"  # "linear" | "log"
    options: tuple[str, ...] = ()
    desc: str = ""
    modulatable: bool = False

    # --- normalised 0..1 mapping (used by modulation and by host automation)
    def to_norm(self, v: float) -> float:
        if self.kind in ("enum",):
            return self.options.index(v) / max(1, len(self.options) - 1)
        if self.kind == "bool":
            return 1.0 if v else 0.0
        lo, hi = float(self.min), float(self.max)
        if self.scale == "log":
            return (math.log(v) - math.log(lo)) / (math.log(hi) - math.log(lo))
        return (v - lo) / (hi - lo)

    def from_norm(self, n: float) -> Any:
        n = min(1.0, max(0.0, n))
        if self.kind == "enum":
            return self.options[round(n * (len(self.options) - 1))]
        if self.kind == "bool":
            return n >= 0.5
        lo, hi = float(self.min), float(self.max)
        if self.scale == "log":
            v = math.exp(math.log(lo) + n * (math.log(hi) - math.log(lo)))
        else:
            v = lo + n * (hi - lo)
        return round(v) if self.kind == "int" else v

    def describe(self) -> dict:
        d: dict[str, Any] = {"id": self.id, "type": self.kind, "default": self.default}
        if self.kind in ("float", "int"):
            d["range"] = [self.min, self.max]
            if self.unit:
                d["unit"] = self.unit
            if self.scale == "log":
                d["scale"] = "log"
        if self.kind == "enum":
            d["options"] = list(self.options)
        if self.modulatable:
            d["mod"] = True
        if self.desc:
            d["desc"] = self.desc
        return d


WAVETABLES = ("basic_shapes", "sine", "saw", "square", "pwm", "formant", "custom")
FILTER_TYPES = ("lp12", "lp24", "hp12", "bp12")
LFO_STARTS = ("note", "free", "once")
LFO_SHAPES = ("sine", "triangle", "saw", "square", "random_step", "random_smooth", "drawn")
MAX_LFO_POINTS = 32
SYNC_LENGTHS = ("off", "8bar", "4bar", "2bar", "1bar", "1/2", "1/4", "1/8", "1/16", "1/32",
                "1/2d", "1/4d", "1/8d", "1/16d", "1/2t", "1/4t", "1/8t", "1/16t")
MOD_SOURCES = ("env2", "env3", "lfo1", "lfo2", "lfo3", "lfo4", "velocity", "modwheel")


def _osc(n: int, enabled: bool) -> list[Param]:
    p = f"osc{n}"
    return [
        Param(f"{p}.enabled", "bool", enabled, desc="Oscillator on/off"),
        Param(f"{p}.wavetable", "enum", "basic_shapes", options=WAVETABLES,
              desc="Wavetable. basic_shapes morphs sine>triangle>saw>square across position"),
        Param(f"{p}.wt_pos", "float", 0.0, 0, 1, desc="Wavetable position (frame)", modulatable=True),
        Param(f"{p}.level", "float", 0.7, 0, 1, desc="Output level", modulatable=True),
        Param(f"{p}.semitones", "int", 0, -36, 36, "st", desc="Coarse tune"),
        Param(f"{p}.fine", "float", 0.0, -100, 100, "cents", desc="Fine tune"),
        Param(f"{p}.unison_voices", "int", 1, 1, 16, desc="Unison voice count"),
        Param(f"{p}.unison_detune", "float", 20.0, 0, 100, "cents", desc="Max detune of outer unison voices"),
        Param(f"{p}.stereo_spread", "float", 0.8, 0, 1, desc="Pan spread of unison voices"),
    ]


def _env(n: int, a: float, d: float, s: float, r: float, what: str) -> list[Param]:
    p = f"env{n}"
    return [
        Param(f"{p}.attack_ms", "float", a, 0.5, 10000, "ms", "log", desc=f"{what} attack time"),
        Param(f"{p}.decay_ms", "float", d, 1, 20000, "ms", "log", desc=f"{what} decay time"),
        Param(f"{p}.sustain", "float", s, 0, 1, desc=f"{what} sustain level"),
        Param(f"{p}.release_ms", "float", r, 1, 20000, "ms", "log", desc=f"{what} release time"),
    ]


def _lfo(n: int) -> list[Param]:
    p = f"lfo{n}"
    return [
        Param(f"{p}.shape", "enum", "sine", options=LFO_SHAPES, desc="LFO waveform"),
        Param(f"{p}.rate_hz", "float", 1.0, 0.01, 40, "Hz", "log", desc="LFO rate"),
        Param(f"{p}.sync", "enum", "off", options=SYNC_LENGTHS,
              desc="One cycle in the song's tempo (d dotted, t triplet); off = rate_hz"),
        Param(f"{p}.start", "enum", "note", options=LFO_STARTS,
              desc="Restart with each note, run on with the song, or play one cycle per note and hold its end"),
        Param(f"{p}.phase", "float", 0.0, 0, 1, desc="Start point in the cycle"),
        Param(f"{p}.fade_ms", "float", 1, 1, 10000, "ms", "log", desc="Fade-in per note; 1 = none"),
        Param(f"{p}.depth", "float", 1.0, 0, 1, desc="How far this LFO moves its targets; every source but an LFO can move it",
              modulatable=True),
    ]


PARAMS: list[Param] = [
    *_osc(1, True),
    *_osc(2, False),
    Param("filter.enabled", "bool", True, desc="Filter on/off"),
    Param("filter.type", "enum", "lp24", options=FILTER_TYPES, desc="Filter mode"),
    Param("filter.cutoff_hz", "float", 8000.0, 20, 20000, "Hz", "log", desc="Cutoff frequency", modulatable=True),
    Param("filter.resonance", "float", 0.2, 0, 1, desc="Resonance (1 = near self-oscillation)", modulatable=True),
    *_env(1, 5, 300, 0.8, 200, "Amp envelope"),
    *_env(2, 5, 400, 0.0, 300, "Mod envelope (use as modulation source)"),
    *_env(3, 5, 400, 0.0, 300, "Mod envelope (use as modulation source)"),
    *_lfo(1),
    *_lfo(2),
    *_lfo(3),
    *_lfo(4),
    Param("fx.drive", "float", 0.0, 0, 1, desc="Distortion amount: warm up to 0.3, plainly dirty from 0.5", modulatable=True),
    Param("fx.drive_mix", "float", 1.0, 0, 1, desc="Distortion dry/wet"),
    Param("fx.delay_ms", "float", 375.0, 1, 2000, "ms", "log", desc="Delay time"),
    Param("fx.delay_feedback", "float", 0.35, 0, 0.95, desc="Delay feedback"),
    Param("fx.delay_mix", "float", 0.0, 0, 1, desc="Delay dry/wet (0 = off)"),
    Param("fx.reverb_decay_ms", "float", 2000.0, 100, 20000, "ms", "log", desc="Reverb time to -60 dB; a large size rings 2 s at least"),
    Param("fx.reverb_size", "float", 0.5, 0, 1, desc="Room size"),
    Param("fx.reverb_damping", "float", 0.3, 0, 1, desc="Reverb highs die faster"),
    Param("fx.reverb_mix", "float", 0.0, 0, 1, desc="Reverb dry/wet (0 = off)"),
    Param("voice.bend_range_st", "int", 2, 0, 24, "st", desc="Pitch bend range, up and down"),
    Param("voice.pitch_st", "float", 0.0, -24, 24, "st", desc="Pitch of both oscillators, for drops and jumps", modulatable=True),
    Param("voice.tune_cents", "float", 0.0, -100, 100, "cents", desc="Fine pitch of both oscillators, for vibrato", modulatable=True),
    Param("master.volume_db", "float", -6.0, -60, 6, "dB", desc="Master volume"),
]

BY_ID: dict[str, Param] = {p.id: p for p in PARAMS}
MODULATABLE: tuple[str, ...] = tuple(p.id for p in PARAMS if p.modulatable)
MAX_MOD_ROUTES = 32


def defaults() -> dict[str, Any]:
    return {p.id: p.default for p in PARAMS}


def compact_schema() -> str:
    """One line per parameter, or for groups that are alike one for all of them: "osc1/osc2.level".
    This is what goes into the LLM's system prompt.
    Measured to stay small (see tests) so it fits any provider's context."""
    groups: list[tuple[list[str], list[str]]] = []  # names, lines without the name
    for p in PARAMS:
        if p.kind in ("float", "int"):
            rng = f"{p.min:g}..{p.max:g}{(' ' + p.unit) if p.unit else ''}{' log' if p.scale == 'log' else ''}"
        elif p.kind == "enum":
            rng = "|".join(p.options)
        else:
            rng = "true|false"
        group, name = p.id.split(".", 1)
        if not groups or groups[-1][0] != [group]:
            groups.append(([group], []))
        groups[-1][1].append(f".{name} [{rng}]{' (mod)' if p.modulatable else ''} {p.desc}")

    alike: list[tuple[list[str], list[str]]] = []
    for names, lines in groups:
        if alike and alike[-1][1] == lines:
            alike[-1][0].extend(names)
        else:
            alike.append((names, lines))
    lines = ["/".join(names) + line for names, group_lines in alike for line in group_lines]
    lines.append(f"Mod sources: {', '.join(MOD_SOURCES)}. Amount -1..1 in normalised target units.")
    return "\n".join(lines)
