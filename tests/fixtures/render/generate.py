"""Writes the built-in wavetable fixture from the Python prototype, so tests/unit/render/ checks
the C++ tables against reference/synthproto/wavescript.py's builtin().

builtin_tables.txt: one line per sampled frame, "name frame v0 v1 ... v31", the values at every
64th sample of that frame (float32, as builtin() returns them).

Run after an intended change to wavescript.py, and change src/render/ in the same commit:
    python -I tests/fixtures/render/generate.py
"""
import pathlib
import sys

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[2] / "reference"))

from synthproto import wavescript  # noqa: E402

NAMES = ["sine", "saw", "square", "pwm", "formant", "basic_shapes"]
FRAMES = [0, 1, 21, 22, 42, 43, 63]

with open(here / "builtin_tables.txt", "w", newline="\n") as f:
    for name in NAMES:
        table = wavescript.builtin(name)
        for frame in FRAMES:
            values = " ".join(f"{float(v):.9g}" for v in table[frame, ::64])
            f.write(f"{name} {frame} {values}\n")
