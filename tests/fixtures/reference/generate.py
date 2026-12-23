"""Writes what the Python prototype measures on ten presets, so tests/audio/ReferenceTests.cpp
can hold the C++ engine to it (ENG-08).

presets.json is written by hand: the presets, in the preset file format, and the note each plays.
No note ends on an LFO's jump: the plugin's 32-sample chunks restart at the note-off.
features.txt: one "preset;field;value" line per measure of reference/synthproto/analysis.py, on the
prototype's own render. The unison voices start at the plugin's phases, not the prototype's random
ones, so the two renders differ only where the engines do.

Run after an intended change to presets.json or the prototype's sound:
    reference/.venv/bin/python tests/fixtures/reference/generate.py
"""
import json
import pathlib
import sys

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[2] / "reference"))

from synthproto import analysis, engine, patch  # noqa: E402

WORD = 0xFFFFFFFF


def xorshift(state: int) -> int:
    state ^= (state << 13) & WORD
    state ^= state >> 17
    return state ^ ((state << 5) & WORD)


def plugin_phases() -> dict[str, list[float]]:
    """The first note's start phases: a seed per oscillator from src/dsp/VoicePool.cpp, 16 phases
    from each in src/dsp/WavetableOscillator.cpp."""
    phases, seed = {}, 0x2545F491
    for osc in ("osc1", "osc2"):
        seed = state = xorshift(seed)
        phases[osc] = []
        for _ in range(16):
            state = xorshift(state)
            phases[osc].append(state / 2**32)
    return phases


def main() -> None:
    lines = []
    for entry in json.loads((here / "presets.json").read_text()):
        state, warnings = patch.from_json(json.dumps(entry["preset"]))
        assert not warnings, warnings
        note = dict(note=entry["note"], hold_s=entry["hold_s"], tail_s=entry["tail_s"], phases=plugin_phases())
        sound = engine.render(state, **note)
        still = state.clone()  # an LFO would read as a slow attack (EAR-02)
        still.mods = [r for r in still.mods if not r.source.startswith("lfo")]
        features = analysis.analyze(sound, entry["hold_s"], timing_audio=engine.render(still, **note))
        for field, value in features.items():
            if field != "summary":
                lines.append(f"{entry['name']};{field};{'none' if value is None else format(float(value), '.9g')}\n")
    with open(here / "features.txt", "w", newline="\n") as f:
        f.writelines(lines)


if __name__ == "__main__":
    main()
