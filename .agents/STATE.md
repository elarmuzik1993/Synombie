# State

_Updated 2026-12-19_

## Now
- M0 (shell and spikes) in progress: done and left in `docs/ROADMAP.md`. Sound: 8 sine voices
  (`dsp::SineVoices`) through `dsp::Gain`; only `master.volume_db` changes it.
- `schema` holds the prototype's 40 parameters, checked row by row against
  `reference/synthproto/schema.py` through `tests/fixtures/schema/` (regenerate with its
  `generate.py`). Host parameters and the editor's knob page are generated from it (SCH-01,
  SCH-06); the editor grows with the page.
- Modules: `docs/ARCHITECTURE.md` (dsp, schema, engine, ui, plugin exist). Audio thread rules:
  `docs/design/AUDIO-THREAD.md`; R99 and R100 are built, R91, R92, R94 to R96 are for M1.
- Verified on Windows 11 (MSVC Build Tools 2026, from a `vcvars64` shell): build, 46 ctest
  tests, pluginval VST3, format, boundary and CMake checks, self-test (55 planted violations),
  reference 81/81 (in a venv, see Known issues). CI green on all 7 jobs (Windows, Ubuntu GCC,
  asan, tsan, macOS with `auval`, format and boundaries, reference) on 2026-12-19.

## Next
1. Run CI by hand on `main` (the schema work changed CMake): its compiler cache seeds branches.
2. Readable value text on the knob page: floats show 7 decimals and float error (`7999.99951`);
   give each float parameter a value-to-text function (3 significant digits plus unit).
3. On the M1 Mac: load the Standalone and VST3, listen to `tests/fixtures/synth_notes_48k.wav`.
4. Rest of M0 (`docs/ROADMAP.md`): OpenRouter and Ollama calls, MCP spike with Claude Code,
   host matrix.
5. M1: `schema` value parsing (`"2.1k"`, `"200ms"`); `patch` module, pinning the one shared
   JSON library in `cmake/Dependencies.cmake` (nlohmann/json is the candidate).
6. M1 engine port per AUDIO-THREAD.md: Model 51 X's `LockFreeHandOver.h` (list in `NOTICE`),
   band-limited wavetable copies (R24); pitch bend and sustain (ENG-10, ENG-11), in the
   prototype too.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids (`filter.cutoff_hz`) until the UI gets display names.
- Integer and enum values round halves to even, as the prototype's `round()` does.

## Known issues
- `verify.sh` on Windows: the reference step looks for `.venv/bin/python` (Windows has
  `Scripts\`) and, in a `vcvars64` shell, `python3` is the Microsoft Store stub. Run
  `python -m pytest` from `reference/` in a venv with `requirements.txt` instead.
- macOS builds are arm64 only; universal is needed before any build leaves the M1 Mac.
- The rule checks read text: they do not follow calls out of `processBlock`. RealtimeSanitizer
  (R91, M1) closes that.
- `docs/design/` is exported from the working documents; edit there and re-export, or edit
  here and say so in the commit.
