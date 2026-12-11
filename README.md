# dsp-workspace

A cross-platform JUCE audio plugin workspace for Windows, Ubuntu Linux and macOS: Modern CMake,
a layered architecture, and CI (started by hand) that builds, tests and validates on every platform.
<!-- >>> template-only: scripts/new-plugin.sh removes this section from new plugins -->

## Start a new plugin

1. On GitHub, **Use this template** → **Create a new repository**, then clone the new repo.
2. Run `bash scripts/new-plugin.sh` in it. It asks for the plugin's name, a 4-character plugin
   code, your company and manufacturer code, then sets the identity, renames the code prefix
   and starts fresh project notes. It changes files only.
3. Run `bash scripts/verify.sh`, then commit and push. Run CI once by hand (Actions → CI → Run
   workflow): the first run proves the copy on Windows and macOS too.
4. Work through `docs/NEW-PLUGIN.md`: replace the example gain with your plugin.

Improvements any plugin would want go back into this template, so the next copy starts with them.
<!-- <<< template-only -->

| | Windows | Ubuntu | macOS |
|---|---|---|---|
| Build, Catch2 tests, offline renders | ✓ | ✓ | ✓ |
| pluginval VST3 | ✓ | ✓ | ✓ |
| AU: pluginval + `auval` | | | ✓ |
| ASan + UBSan | | ✓ | |
| Built plugins as CI artifacts | ✓ | ✓ | ✓ |

Every CI run also checks formatting (clang-format, JUCE style) and compiles our own code with
warnings as errors (never JUCE's), through a compiler cache (sccache). Pins stay current on
their own: Dependabot bumps the GitHub Actions, and a weekly workflow opens a PR for each newer
JUCE, Catch2, CPM, pluginval or sccache release.

This repo is a ready workshop: the build, test and validation setup, copied whenever a plugin
idea comes up. Its plugin, a smoothed gain, is an example that exercises the whole pipeline.
Real plugins live in their own copies, so nothing here is meant to ship. See `docs/ROADMAP.md`
for the plan, and `AGENTS.md` for layout, commands and conventions.

## Quick start

```bash
bash scripts/install-linux-deps.sh   # Linux only
bash scripts/verify.sh               # format check, configure, build, test, pluginval
bash scripts/format.sh               # format src/ and tests/ (clang-format 18)
cmake --workflow --preset dev        # Debug build + tests in build/dev/
```

Requirements: CMake 3.25+, Ninja, a C++20 compiler (MSVC 2022, GCC 11+, Clang 14+, Xcode 15+),
Git. On Windows, run from an x64 Native Tools (Developer) prompt so Ninja finds MSVC.
`CMakePresets.json` holds the `dev`, `release`, `asan` and `tsan` builds that CI uses too.
Dependencies (JUCE, Catch2) are cloned at configure time into `.cache/cpm/`, shared by every
build directory; set `CPM_SOURCE_CACHE` to put them elsewhere. The format check needs
clang-format 18; without it `verify.sh` skips that check and CI still runs it.
