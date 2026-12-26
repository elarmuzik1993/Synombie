"""Writes the reverb fixture from the Python prototype, so tests/unit/dsp/ReverbTests.cpp checks the
C++ port against it: the wet sound of an impulse at 48 kHz, every 41st sample of 1.5 s.

Run after an intended change to the reverb, in both:
    python tests/fixtures/dsp/generate.py    (numpy and scipy, so not -I)
"""
import pathlib
import sys

import numpy as np

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[2] / "reference"))

from synthproto import engine  # noqa: E402

with open(here / "reverb.txt", "w", newline="\n") as f:
    for decay, size, damping in ((2000, 0.5, 0.3), (600, 0.0, 0.8), (8000, 1.0, 0.0)):
        x = np.zeros((2, 72000))
        x[:, 0] = 1.0
        wet = engine.reverb(x, decay, size, damping, 48000)
        f.write(f"case {decay} {size} {damping}\n")
        for i in range(0, 72000, 41):
            f.write(f"{i} {wet[0, i]:.7f} {wet[1, i]:.7f}\n")
