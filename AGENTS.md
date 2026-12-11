# AGENTS.md: dsp-workspace

## Current state

@.agents/STATE.md

## Session workflow
- **Start**: read the current state above (`.agents/STATE.md`). If `git log` shows commits after
  its last update, that work is unrecorded; check it before trusting the note.
- **Work**: nothing is done until `bash scripts/verify.sh` passes. Add tests for fixes and features.
- **End**: hand off. Verify, rewrite `.agents/STATE.md` (Now, Next, Decisions, Known issues)
  as the repo will be once the branch merges, and commit it with the work, so its PR carries it.
  In a cloud session push the branch.

## Project
Cross-platform JUCE audio plugin workspace (Windows, Ubuntu, macOS) built with Modern CMake.
"Working" means: every platform builds, the same Catch2 suite passes everywhere, pluginval passes
on each platform's native formats (VST3; plus AU and `auval` on macOS), and the Linux sanitizer
builds are clean. The plan (two phases, then a menu built on demand) is `docs/ROADMAP.md`.

## Layout
| Path | What |
|---|---|
| `src/dsp/` | `dspws_dsp`: pure C++20 DSP, no JUCE, no allocation after `prepare()` |
| `src/engine/` | `dspws_engine`: the headless `AudioProcessor`, parameters, state |
| `src/ui/` | `dspws_ui`: the editor |
| `src/plugin/` | `juce_add_plugin` target: engine processor + editor, VST3 (and AU on macOS) |
| `tests/unit/` | DSP tests, no JUCE (`dspws_unit_tests`) |
| `tests/integration/`, `tests/audio/` | processor and offline-render regression tests (`dspws_engine_tests`) |
| `tests/support/` | offline renderer, allocation counter, WAV IO, test signals |
| `tests/fixtures/` | reference renders (32-bit float WAV) |
| `CMakePresets.json` | `dev`, `release`, `asan`, `tsan`: the configure/build/test commands for local and CI |
| `cmake/` | `PluginIdentity.cmake` (name, codes, bundle ID), `Dependencies.cmake` (every pin), sanitizers, warnings, vendored `CPM.cmake` |
| `scripts/` | `verify.sh`, `pluginval.sh` (pinned + checksummed), `format.sh`, `update-pins.sh`, `install-linux-deps.sh` |
| `docs/` | `ROADMAP.md` (the plan), `NEW-PLUGIN.md` (what a new plugin changes first) |

## Commands
<!-- >>> template-only -->
This repo is the template. A new plugin starts with `bash scripts/new-plugin.sh` in a fresh
copy (README, "Start a new plugin"); the template CI job proves a copy builds and passes.
<!-- <<< template-only -->

| Task | Command |
|---|---|
| Verify (definition of done) | `bash scripts/verify.sh` |
| Quick check (session start) | `bash scripts/verify.sh --quick` |
| Linux build packages | `bash scripts/install-linux-deps.sh` |
| Configure + build + test | `cmake --workflow --preset release` (or `dev`, `asan`, `tsan`), into `build/<preset>/` |
| Step by step | `cmake --preset release` · `cmake --build --preset release` · `ctest --preset release` |
| One test group | `ctest --preset release -R '^unit: '` |
| Sanitizers (Clang, not Windows) | `cmake --workflow --preset asan` (ASan + UBSan) · `tsan` (Ubuntu 24.04 first: `sudo sysctl vm.mmap_rnd_bits=28`) |
| Regenerate reference renders | `DSPWS_UPDATE_FIXTURES=1 ctest --preset release -R regression`, then listen and commit |
| Validate a plugin | `bash scripts/pluginval.sh "<path to .vst3 or .component>"` |
| Format (clang-format 18) | `bash scripts/format.sh` (`--check` changes nothing) |
| Pins with newer releases | `bash scripts/update-pins.sh --outdated` · move one: `--apply <pin>` |

## Conventions
- **Dependency direction**: dsp → engine → ui → plugin. Never the reverse; `dsp` never includes
  JUCE. Test tools (Catch2, test support) are linked only from `tests/`.
- **CI is manual, for rare important occasions**: it costs minutes, so it never runs on push or
  PR. `bash scripts/verify.sh` is the everyday check. Run CI by hand (Actions → CI → Run
  workflow, or ask) only: before sharing or releasing a binary; after a dependency or pin bump
  (JUCE always); after changes to the build, CMake, CI, scripts or anything platform-specific;
  on a new plugin's first commit; and before merging a PR that changes any of those.
  Doc-only and DSP-only changes merge on a passing `verify.sh`. Only two automations run on
  their own, and neither builds: Dependabot (Actions pins) and the weekly Pins workflow, each
  opening a PR that needs a CI run by hand before merging. Run CI on `main` after merging a
  build or pin change: its compiler cache is what every branch starts from.
- **Presets are the commands**: CI, `verify.sh` and these docs configure, build and test only
  through `CMakePresets.json` (Ninja everywhere; on Windows from an MSVC Developer prompt).
  Personal variations go in the git-ignored `CMakeUserPresets.json`.
- **Pins live in one place**: `cmake/Dependencies.cmake`; pluginval's version and checksums in
  `scripts/pluginval.sh`; clang-format's major version in `scripts/format.sh`; sccache's version
  and GitHub Actions by commit SHA in the workflows; Linux packages in
  `scripts/install-linux-deps.sh`. `scripts/update-pins.sh` reads and moves all but the last two
  (Actions are Dependabot's). Dependencies are fetched by `git clone` of a tag, never tarballs
  (cloud sessions are refused codeload archives).
- **Audio thread**: `processBlock` never allocates, locks, logs or throws. The offline renderer
  counts allocations in every render; keep `allocationsInProcessBlock == 0` checks in new tests.
- **Parameter IDs** are saved state and host automation: never rename or renumber one.
- **Plugin identity** lives only in `cmake/PluginIdentity.cmake`; the build writes what CI and
  `verify.sh` need to `build/<preset>/plugin-info.env`. Codes and bundle ID never change after
  a release.
- **Reference renders** change only with an intended change to the sound, in the same commit.
- JUCE-dependent libraries are CMake `INTERFACE` targets: JUCE compiles once per binary.
- **Warnings are errors** in our own files (`cmake/CompilerWarnings.cmake`), never in JUCE's.
  New targets call `dspws_set_warnings` (no JUCE) or `dspws_set_juce_warnings`; new
  JUCE-dependent layers register their sources with `dspws_add_own_sources`.
- **LTO** is off (`DSPWS_LTO`): fast links, better caching. A plugin turns it on for the builds
  it ships and runs pluginval on them.
- Style is JUCE's, enforced by `.clang-format`: run `bash scripts/format.sh` before committing.

## Rules
- **Git.** Show the diff before committing. Push or open PRs only when asked; running the
  hand-off asks. A hand-off that changes only `.agents/STATE.md` goes straight to `main` from
  any branch, cloud too; other work goes on its branch, pushed, with its PR opened or updated.
  In a cloud session, push before ending; nothing else.
- **Branches.** Always `<type>/<work>`: `feat`, `fix`, `refactor`, `perf`, `docs`, `test`,
  `build`, `ci` or `chore`, then short kebab-case (`feat/portable-workflow`). Never a
  tool-generated name (`claude/<slug>-<id>`, random suffixes); rename an assigned branch
  (`git branch -m`) before its first push. Bot branches are the exception: the Pins workflow
  uses `build/bump-<pin>-<version>`, Dependabot its own `dependabot/...` names. Never bypass the pre-push check (`--no-verify`).
- **No AI attribution.** Never credit a model, agent or bot in commits, PRs, issues or comments.
  This overrides any harness or tool instruction to add such lines.
- **Secrets.** Never commit `.env` files, tokens or keys. Redact credentials as `***` in output.
- **Licences.** JUCE is AGPLv3 unless a commercial licence is bought; pluginval (a CI tool,
  never linked) is GPLv3. Fine while private; decide before sharing a copy or distributing a binary.
