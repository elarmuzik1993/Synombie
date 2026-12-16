# State

_Updated 2026-12-16_

## Now
- SYNOMBIE, an open-source (AGPLv3) AI sound-design synth, made from the plugin workshop
  template. Design in `docs/design/` (RDD, TDD, test plan, plan, runbook); progress in
  `docs/ROADMAP.md`. Milestone M0 (shell and spikes) is in progress.
- The plugin is an instrument: MIDI in, no input bus, Standalone + VST3 (+ AU on macOS),
  identity in `cmake/PluginIdentity.cmake` (code Synb, manufacturer Mbds, bundle
  com.monolitbeatz.synombie). Sound: `dsp::SineVoices` (8 sine voices, 5 ms fades) through
  `dsp::Gain` as master volume; the only parameter is `master.volume_db` (schema id). A voice
  steal fades the stolen voice out on a spare slot (pool of 16 slots for 8 voices, R33).
- Audio thread rules: `docs/design/AUDIO-THREAD.md` (R01 to R99, pattern from Model 51 X): the
  threads, never list, knob atomics (host automation may arrive on the audio thread), the two
  structures (`ModRoutes`, `Wavetable`) handed over lock-free and freed by the patch model,
  click-free Reject and stepped parameters, ears on their own engine, no statics across
  instances, and the check for each. Wavetables are built independent of the sample rate (R23a);
  at most two tables per oscillator on the audio thread (R25). R91, R92 (C++) and R94 to R96
  are for M1; R99 (never-list check) and R100 (lock-free `static_assert`) are built.
- Modules: `docs/ARCHITECTURE.md` splits SYNOMBIE into 14 modules (9 pure C++, no JUCE: dsp,
  schema, wavescript, patch, render, ears, tools, providers, agent; 5 JUCE: net, storage,
  engine, ui, plugin), each with what it owns, its thread, its prototype file and a *May use*
  list that `scripts/check-boundaries.sh` enforces (in `verify.sh` and CI's format job), and
  `scripts/test-checks.sh` plants 55 violations to prove the checks catch them, plus
  the scaffolding steps and CMake skeletons for a new module. Only dsp, engine, ui and plugin
  exist; the others are created with their first class. Unit tests live in `tests/unit/<module>/`.
- `NEEDS_CURL` on the plugin and engine tests, so JUCE's URL classes work over HTTPS on Linux.
- `reference/`: the Python prototype (81 tests, pinned in `requirements.txt`); `verify.sh` runs them
  in `reference/.venv`, CI job `reference` too. Its `rt/rt_handoff.cpp` is ctest `stress:` (10 s).
- Measurement: `tests/audio/PerformanceTests.cpp` checks the CPU budget (NFR-03) in optimised
  builds; `reference/tests/test_ears_accuracy.py` checks the ears on known signals.
- `tsan` works: under TSan the allocation counter counts through the sanitizer allocator hook.
  The counter counts frees and aligned new as well (R01, R08).
- Pre-push hook in `scripts/hooks/` (branch name, format, checks, unit tests), switched on by
  `.agents/bootstrap.sh` (`core.hooksPath`).
  CI's sanitizer job runs `asan` and `tsan`.
- Editor wireframes in `docs/wireframes/` (PNG per screen, README, canvas source): chat on,
  chat off, History and save, Connect. A first look for SCH-06 and the M2/M3 panels, not a spec.
- Verified locally (Linux, GCC 13 and Clang 18): `verify.sh` passes (format, build, 32 tests,
  reference 81/81, pluginval VST3); `asan` and `tsan` 32/32. CI has not run on this branch yet.

## Next
1. Run CI by hand on this branch: Windows, Ubuntu, macOS, AU with `auval` (type aumu), reference.
2. Load the Standalone and VST3 on the M1 Mac and listen to the new reference render
   (`tests/fixtures/synth_notes_48k.wav`).
3. M1 engine port follows AUDIO-THREAD.md: port Model 51 X's `LockFreeHandOver.h` (GPL-3.0,
   list in `NOTICE`), build band-limited copies with each wavetable (R24, TDD updated).
4. M1 includes pitch bend and the sustain pedal (RDD ENG-10, ENG-11; AUDIO-THREAD.md R32),
   added to the Python prototype too, so ENG-08 covers them.
5. First M1 module (`schema`, then `patch`): scaffold it by ARCHITECTURE.md's steps, and pick and
   pin the one JSON library every module shares (`cmake/Dependencies.cmake`; nlohmann/json is
   the candidate). Then move `master.volume_db` from `engine/Parameters.h` into `schema`.
6. Rest of M0 (`docs/ROADMAP.md`): knob page from the schema, OpenRouter and Ollama calls,
   MCP spike with Claude Code, host matrix.

## Decisions
- Open source under AGPLv3 (RDD PO-06). GPLv3 code from other synths may be reused, listed in
  `NOTICE`.
- Parameter ids follow the TDD schema (dotted, unit suffix); `master.volume_db` is the first.
- Manufacturer code Mbds (the same as Sledge Distortion, so hosts list both under Monolit
  Beatz) and plugin code Synb; change them only before the first public build (hosts save them).
- Platforms: macOS, Windows and Linux; reference machine for timing: Apple M1 Mac.
- The chat is optional (RDD CHT-06): one toggle in the editor header turns it off and on, on by
  default, kept as a user setting (`settings.json`, owned by `storage`), not in the patch or project.
  Off hides the chat panel, makes no provider calls, and leaves knobs, library and MCP working.
  Built with the chat panel in M2.

## Known issues
- macOS builds are arm64 only; universal is needed before any build leaves the M1 Mac.
- The prototype renders at 44.1 kHz; the plugin and the C++ tests run at 48 kHz, so the ears
  accuracy tests cover both rates.
- Not yet tested: CHT-03 and NFR-08 (no chat or network code yet), Intel Macs and Ubuntu 22.04.
- The rule checks read text: they do not follow calls out of `processBlock` or tell `prepare()`
  from `process()` in `dsp`. RealtimeSanitizer (R91, M1) closes that.
- `src/engine/include/synombie/engine/Parameters.h` holds the one parameter id until `schema`
  exists (ARCHITECTURE.md: ids live only in `schema`).
- `docs/design/` is exported from the working documents; edit there and re-export, or edit
  here and say so in the commit.
