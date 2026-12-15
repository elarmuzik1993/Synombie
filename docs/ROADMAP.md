# Roadmap: SYNOMBIE

Started from the plugin workshop template. Work through `docs/NEW-PLUGIN.md` first, then plan
the plugin's own milestones here.

## Milestones

- [ ] Template checklist (`docs/NEW-PLUGIN.md`) done; CI green with the identity of SYNOMBIE
- [ ] First version of the sound, with unit tests and a reference render

## Menu: built when a plugin needs it

Not scheduled. When a plugin needs one of these, build it in that plugin's repo; if any plugin
would want it, port it back to the workshop template so the next copy starts with it. Each keeps
the repo's rules: pinned, run through the presets, a CI job once added.

**Real-time and threads**
- Threading tests: automation and state save/restore from the message thread while another
  thread renders; editor open/close during render
- TSan job (Ubuntu Clang) with a reviewed `tsan.supp`, each entry with a reason; first solve
  the allocation counter's `operator new` colliding with TSan's runtime. Note: ubuntu-24.04
  runners need `sysctl vm.mmap_rnd_bits=28`
- RealtimeSanitizer job (Clang 20+, `-fsanitize=realtime`), with `processBlock` and the DSP
  `process()` marked `[[clang::nonblocking]]`: catches locks, syscalls and allocations the
  allocation counter cannot see (aligned new, malloc, mutexes)
- Lock-free parameter/state hand-off for non-trivial state (FIFO or double-buffered snapshot)
- Denormal and non-finite input tests (NaN/Inf in, silence after)

**Offline audio testing at scale**
- Render scenarios as data (signal, sample rate, block pattern, automation), one test each
- Failing renders upload actual vs. expected WAVs and a difference file as CI artifacts
- Metrics beyond max error: RMS error, null-test depth in dB, spectral comparison
- Chain tests with `juce::AudioProcessorGraph` (several instances in series, bypass)
- Latency and tail reporting checked against what the processor declares
- Saved-state compatibility: states saved by earlier versions are committed as fixtures and
  must still load with the expected values (parameter IDs never change)
- Sample-accurate automation: parameter changes inside a block (the renderer's automation
  hook works per block today), with a zipper-noise check on fast parameter moves

**Example variants**
- Instrument example: MIDI in, no input bus, tail length, voice allocation that never
  allocates on the audio thread, so a synth copy also starts green
- Side-chain and multi-bus layouts: a side-chain input bus in the example, with bus-layout
  tests for it (today's tests cover mono and stereo main buses only), so a compressor or
  ducker copy starts green
- Editor tests beyond pluginval's open/close: resizing and size limits, HiDPI scale factors,
  and screenshot comparison against committed images

**More checks and tooling**
- `clang-tidy` on `src/` with a short, agreed check list (presets already export
  `compile_commands.json`)
- macOS ASan + UBSan job (AppleClang); Windows MSVC ASan job (`/fsanitize=address`)
- Benchmark of the DSP (Catch2 `BENCHMARK`) and a CI job that flags slowdowns
- Code coverage from the Ubuntu job (gcov or llvm-cov), uploaded as a report artifact, to
  show the DSP paths the tests miss
- macOS universal binary: `CMAKE_OSX_ARCHITECTURES` `arm64;x86_64` for the builds a plugin
  ships (today's are Apple Silicon only, so Intel and Rosetta hosts cannot load them), with
  `lipo -archs` checking both slices in CI. Needed before any macOS release
- Signing and packaging, off by default and skipped without secrets: macOS Developer ID signing
  and notarization, Windows code signing, an installer, version from git tags

**Only if a plugin targets them**
- Windows on ARM (arm64 MSVC build and a CI job), once hosts there matter
- AAX for Pro Tools: Avid's AAX SDK (separate licence, not redistributable) and PACE
  signing; skipped without the SDK and secrets
