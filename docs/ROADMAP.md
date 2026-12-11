# Roadmap

The goal is a **ready workshop**: a repo to copy whenever a plugin idea comes up, that is green
on every platform within minutes of copying and still current when it is next opened. It holds
the build, test and validation stack for cross-platform JUCE plugins, proven on a deliberately
trivial example plugin (a smoothed gain). Nothing here ships; each plugin lives in its own copy.

Two phases finish the workshop. Everything else is a **menu**: built the first time a real
plugin needs it, not in advance. Keep `main` green and add one capability at a time; a phase is
done only when its **Done when** list is fully true in a CI run (CI is started by hand).

```
Plugin code (the example)            Test and validation (never shipped)
─────────────────────────            ───────────────────────────────────
dsp      pure C++20, no JUCE    ◄──  Catch2 unit tests
 ↓
engine   AudioProcessor, state  ◄──  Catch2 integration, offline renderer, allocation counter
 ↓
ui       editor                 ◄──  pluginval's editor tests
 ↓
plugin   VST3 · AU (macOS)      ◄──  pluginval (all OSes) · auval (macOS)
```

## Phase 0: Foundation ✓ (merged in #1)

Goal: the whole pipeline exists end to end, around a deliberately trivial plugin (smoothed gain).

- [x] Layered CMake: `dspws_dsp` (static, no JUCE) → `dspws_engine` → `dspws_ui` → plugin
- [x] Every dependency pinned in `cmake/Dependencies.cmake` (JUCE 9.0.3, Catch2 v3.16.0, CPM 0.43.2)
- [x] pluginval v1.0.4 pinned by version and SHA-256 per OS (`scripts/pluginval.sh`)
- [x] Catch2: DSP unit tests; processor tests for parameters, state, bus layouts, lifecycle,
      block sizes 1…4096, sample rates 22.05…192 kHz, determinism
- [x] Offline renderer: faster than real time, irregular block patterns, automation hook,
      counts heap allocations inside `processBlock`
- [x] Reference-render regression test against a committed 32-bit float WAV
- [x] CI: Windows (MSVC), Ubuntu (GCC), macOS (AppleClang): build, tests, pluginval VST3;
      macOS also AU via `auval -strict` and pluginval; Ubuntu Clang ASan + UBSan
- [x] Repo kit (AGENTS.md, STATE.md, verify.sh) connected to the dotfiles workflow

**Done when:** the first CI run is green on all four jobs, and the branch is merged.

## Phase 1: Fast and current ✓ (built; the cached-run time and the first bot PRs are pending)

Goal: every copy builds quickly, strictly and reproducibly, and its pins never go stale.

- [x] `CMakePresets.json` (dev, release, asan, tsan) so local and CI commands are identical;
      Ninja on every OS (Windows CI loads MSVC with `ilammy/msvc-dev-cmd`)
- [x] Compiler cache in CI: sccache (pinned), stored in the GitHub Actions cache, wrapping MSVC,
      GCC and Clang through `CMAKE_<LANG>_COMPILER_LAUNCHER`; MSVC debug info embedded (`/Z7`)
      so Debug objects are cacheable too
- [x] Warnings as errors on our own code only: `COMPILE_WARNING_AS_ERROR` on the pure targets,
      per-file `-Werror`/`/WX` on our files inside JUCE-compiling targets; never on JUCE's
      sources (`cmake/CompilerWarnings.cmake`, `DSPWS_WARNINGS_AS_ERRORS`)
- [x] `.clang-format` (JUCE style, clang-format 18 pinned in `scripts/format.sh`), a CI format
      job, and the same check in `verify.sh` (skipped without clang-format 18)
- [x] Built VST3/AU uploaded as CI artifacts (tarred, so bundles keep their executable bits)
- [x] Update PRs for every pin: Dependabot for the SHA-pinned Actions; the weekly Pins workflow
      (`scripts/update-pins.sh`) for JUCE, Catch2, CPM, pluginval (checksums recomputed) and
      sccache. Each bump is an ordinary PR; run CI on it by hand before merging
- [x] LTO decided: off by default (`DSPWS_LTO`), for fast links and better caching; a plugin
      turns it on for the builds it ships and validates those with pluginval

**Done when:** a cached CI run finishes in under 10 minutes, the format check is part of it, and a
pin bump arrives as a PR without anyone asking. Still to confirm: two CI runs by hand on `main`
after the merge (the second is the cached one to time), and the first Pins PR, once Actions may
open PRs (Settings → Actions → General).

## Phase 2: Make it a template ✓

Goal: a new plugin starts from this repo in minutes, with every check above already working.
Done ahead of the rest of phase 1, so the workshop is usable now; copies made before phase 1
finishes get its later checks only if ported by hand.

- [x] The identity in one file, `cmake/PluginIdentity.cmake`, read by the build, `verify.sh`
      and CI (through `build/<preset>/plugin-info.env`)
- [x] One rename step, `scripts/new-plugin.sh`: identity, code prefix (targets, namespaces,
      options, include paths), template-only parts removed, fresh STATE.md and roadmap
- [x] Checklist of what a new plugin changes first: `docs/NEW-PLUGIN.md`
- [x] "Start a new plugin" section at the top of the README
- [x] Licence note in the checklist: every copy starts under JUCE's AGPLv3
- [x] CI job that makes a plugin from a copy and runs `verify.sh` on it
- [x] Mark the GitHub repository as a template (Settings → General → Template repository)

**Done when:** a repo created from the template, with only the rename step applied, is green on
every CI job. Checked by the template CI job (Ubuntu) whenever CI runs; the first real copy checks
the other platforms.

<!-- menu:start -->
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
<!-- menu:end -->

## Dropped

- **Tracktion Engine test harness.** GPLv3, a heavy dependency, and it must move in lockstep with
  JUCE, so it would hold back JUCE upgrades. The offline renderer, pluginval and (from the menu)
  `AudioProcessorGraph` chain tests cover what a workshop needs. A plugin that needs host-like
  testing (tempo, transport, clips) can add it in its own copy.

After the roadmap, once a second plugin uses the template: a JUCE-specific skill in the
dotfiles `workflow` plugin, so the rules live in one place for all audio repos.
