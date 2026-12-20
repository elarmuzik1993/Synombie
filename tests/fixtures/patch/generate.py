"""Writes the patch fixtures from the Python prototype, so tests/unit/patch/ checks the C++ port
against reference/synthproto/patch.py and Python's difflib.

close_matches.txt: one line per case, "word|n|cutoff|match1,match2,..." with every schema id as
the candidates (n 3, cutoff 0.5, as unknown ids are suggested), or "word|n|cutoff|matches|id"
with that enum's options as the candidates (n 1, cutoff 0.6, as enum typos are suggested).

Run after an intended change to patch.py or schema.py, and change src/patch/ in the same commit:
    python -I tests/fixtures/patch/generate.py
"""
import difflib
import pathlib
import sys

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[2] / "reference"))

from synthproto import schema  # noqa: E402

ID_TYPOS = [
    "filter.cutof_hz", "filter.cutoff", "cutoff_hz", "filter.resonanse", "osc1.level_db",
    "osc3.level", "osc.wt_pos", "env1.atack_ms", "env2.release", "lfo1.rate", "lfo3.shape",
    "fx.delay_time_ms", "fx.drive_amount", "master.volume", "volume_db", "master.gain_db",
    "osc1.unison", "osc2.detune", "reverb.mix", "x", "", "filter.cutoff_hz",
]
ENUM_TYPOS = {
    "filter.type": ["lp-24", "lp", "lowpass", "hp", "bp12", "notch", "LP24"],
    "osc1.wavetable": ["saww", "sqare", "basic", "formants", "pwm1", "noise"],
    "lfo1.shape": ["tri", "triangel", "sin", "random"],
}

with open(here / "close_matches.txt", "w", newline="\n", encoding="utf-8") as f:
    ids = list(schema.BY_ID)
    for word in ID_TYPOS:
        f.write(f"{word}|3|0.5|{','.join(difflib.get_close_matches(word, ids, n=3, cutoff=0.5))}\n")
    for pid, words in ENUM_TYPOS.items():
        options = schema.BY_ID[pid].options
        for word in words:
            f.write(f"{word}|1|0.6|{','.join(difflib.get_close_matches(word, options, n=1))}|{pid}\n")
