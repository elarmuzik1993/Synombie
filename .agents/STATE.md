# State

_Updated 2026-12-15_

## Now
- SYNOMBIE, an open-source (AGPLv3) AI sound-design synth, made from the plugin workshop
  template. Design in `docs/design/` (RDD, TDD, test plan, plan, runbook); progress in
  `docs/ROADMAP.md`. Milestone M0 (shell and spikes) is in progress.
- The plugin is an instrument: MIDI in, no input bus, Standalone + VST3 (+ AU on macOS),
  identity in `cmake/PluginIdentity.cmake` (code Synb, manufacturer Mbds, bundle
  com.monolitbeatz.synombie). Sound: `dsp::SineVoices` (8 sine voices, 5 ms fades) through
  `dsp::Gain` as master volume; the only parameter is `master.volume_db` (schema id).
- `NEEDS_CURL` on the plugin and engine tests, so JUCE's URL classes work over HTTPS on Linux.
- `reference/`: the Python prototype (52 tests, pinned in `requirements.txt`); CI job `reference`.
- Verified locally (Linux, GCC 13): `verify.sh` passes (format, build, 30 tests, pluginval VST3);
  reference prototype 52/52. CI has not run on this branch yet.

## Next
1. Run CI by hand on this branch: Windows, Ubuntu, macOS, AU with `auval` (type aumu), reference.
2. Load the Standalone and VST3 on the M1 Mac and listen to the new reference render
   (`tests/fixtures/synth_notes_48k.wav`).
3. Rest of M0 (`docs/ROADMAP.md`): knob page from the schema, OpenRouter and Ollama calls,
   MCP spike with Claude Code, host matrix.

## Decisions
- Open source under AGPLv3 (RDD PO-06). GPLv3 code from other synths may be reused, listed in
  `NOTICE`.
- Parameter ids follow the TDD schema (dotted, unit suffix); `master.volume_db` is the first.
- Manufacturer code Mbds (the same as Sledge Distortion, so hosts list both under Monolit
  Beatz) and plugin code Synb; change them only before the first public build (hosts save them).
- Platforms: macOS, Windows and Linux; reference machine for timing: Apple M1 Mac.

## Known issues
- macOS builds are arm64 only; universal is needed before any build leaves the M1 Mac.
- `tsan` preset: `synombie_engine_tests` fails to link (allocation counter vs TSan's `operator new`).
- `docs/design/` is exported from the working documents; edit there and re-export, or edit
  here and say so in the commit.
