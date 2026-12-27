"""Writes the ears fixture from the Python prototype, so tests/unit/ears/ checks the C++ port against
reference/synthproto/analysis.py on a sound that exercises every measure at once.

measurements.txt: one "field value" pair per line. The signal is a formula, written out again in
MeasurementsTests.cpp (richNote): 20 harmonics of 110 Hz whose brightness moves at 2 Hz and pitch at 5 Hz, the right
channel out of phase, a 50 ms attack and an exponential release.

Run after an intended change to analysis.py, and change src/ears/ in the same commit:
    python tests/fixtures/ears/generate.py
"""
import pathlib
import sys

import numpy as np

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[2] / "reference"))

from synthproto.analysis import analyze  # noqa: E402

SR, HOLD, SECONDS = 48000, 2.0, 3.0

t = np.arange(int(SECONDS * SR)) / SR
tilt = 1.5 + 0.5 * np.sin(2 * np.pi * 2.0 * t)
amp = np.minimum(1.0, t / 0.05) * np.where(t >= HOLD, np.exp(-(t - HOLD) / 0.08), 1.0)
left, right = np.zeros_like(t), np.zeros_like(t)
cycles = 110 * t + 0.06 * np.sin(2 * np.pi * 5.0 * t)  # 29 cents each way
for k in range(1, 21):
    level = 0.3 * k ** -tilt
    left += level * np.sin(2 * np.pi * k * cycles)
    right += level * np.sin(2 * np.pi * k * cycles + 0.3 * k)

with open(here / "measurements.txt", "w", newline="\n") as f:
    for field, value in analyze(np.stack([left * amp, right * amp]), hold_s=HOLD, sr=SR).items():
        if field != "summary":
            f.write(f"{field} {float(value):.9g}\n")
