"""Writes the schema fixtures from the Python prototype, so tests/unit/schema/ checks the C++
table row by row against reference/synthproto/schema.py.

Run after an intended change to schema.py, and change src/schema/Schema.cpp in the same commit:
    python -I tests/fixtures/schema/generate.py
"""
import pathlib
import sys

here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[2] / "reference"))

from synthproto import schema  # noqa: E402

(here / "compact_schema.txt").write_text(schema.compact_schema() + "\n", newline="\n")

with open(here / "defaults.txt", "w", newline="\n") as f:
    for p in schema.PARAMS:
        d = p.default
        if p.kind == "enum":
            d = p.options.index(d)  # the C++ table stores an enum's option index
        elif p.kind == "bool":
            d = int(d)
        f.write(f"{p.id} {d!r}\n")
