# SYNOMBIE

A cross-platform JUCE audio plugin workspace for Windows, Ubuntu Linux and macOS: Modern CMake,
a layered architecture, and CI (started by hand) that builds, tests and validates on every platform.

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
