# New plugin checklist

What a plugin made from the workshop template changes first, in order. Tick these off in the
first commits; `.agents/STATE.md` records where you are.

## 1. Start green
- [x] `cmake/PluginIdentity.cmake` holds the right name, company, bundle ID and codes. The plugin
      code must differ from every other plugin of yours; the manufacturer code is the same for
      all of them. Never change either once the plugin is released.
- [ ] `bash scripts/verify.sh` passes, the copy is committed and pushed, and one CI run, started
      by hand (Actions → CI → Run workflow), is green on every job. Everything after this starts
      from a working plugin.
- [ ] Pin updates: on GitHub, Settings → Actions → General → "Allow GitHub Actions to create and
      approve pull requests", so the weekly Pins workflow can open its PRs. (Dependabot needs
      nothing.) Before the first CI run, `bash scripts/update-pins.sh` shows whether a pin is
      already behind.

## 2. Replace the example
- [x] DSP: replace `Gain` in `src/dsp/` with the plugin's own processing, pure C++ with no JUCE,
      and its unit tests in `tests/unit/dsp/`. Keep `prepare()` the only place that allocates.
- [x] Parameters: replace the IDs in `src/engine/include/synombie/engine/Parameters.h`. From the
      first release on, an ID is saved state and host automation: never rename or renumber one.
- [x] Processor: rename `GainProcessor` and wire the new DSP and parameters into it; keep the
      integration tests in `tests/integration/` passing, with `allocationsInProcessBlock == 0`.
- [x] Editor: replace `GainEditor` in `src/ui/`.
- [x] Reference render: once the sound is what you intend, replace `gain_automation_48k.wav`
      (`SYNOMBIE_UPDATE_FIXTURES=1 ctest --preset release -R regression`), listen to it, commit it.

## 3. If it is an instrument
- [x] In `src/plugin/CMakeLists.txt`: `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`,
      `AU_MAIN_TYPE kAudioUnitType_MusicDevice`, `AUVAL_TYPE=aumu`, `VST3_CATEGORIES Instrument`.
- [x] Processor: no input bus, `acceptsMidi()` true, a real `getTailLengthSeconds()`, and voices
      allocated in `prepareToPlay()`, never in `processBlock()`.

## 4. Before it leaves your machines
- [x] Licence: the copy is AGPLv3 through JUCE unless you buy a commercial JUCE licence. Decide
      before sharing the source or any binary.
- [ ] Link-time optimisation: configure the builds you ship with `-DSYNOMBIE_LTO=ON`, and run
      pluginval on those builds too (CI and `verify.sh` build without it, for speed).
- [ ] macOS: build universal (`arm64;x86_64`, the roadmap's R1). Today's builds are Apple
      Silicon only, which Intel and Rosetta hosts cannot load.
- [ ] Anything from the roadmap's menu that the plugin needs (threads, RTSan, saved-state tests;
      signing and installers are in the runbook). If any plugin would want it, add it to the workshop template too.
