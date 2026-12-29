# AGENTS.md: synombie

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
SYNOMBIE: an open-source (AGPLv3) wavetable synth where sounds are found by describing them in a
chat box, on Windows, Ubuntu and macOS (Standalone, VST3, AU). The design lives in
`docs/design/`: requirements with IDs (`RDD.md`), architecture (`TDD.md`), audio thread rules (`AUDIO-THREAD.md`), tests and evaluation
(`TEST-PLAN.md`), phases and tasks (`PLAN.md`) and the runbook (`RUNBOOK.md`). `reference/` is
the Python prototype the C++ ports must match.
"Working" means: every platform builds, the same Catch2 suite passes everywhere, pluginval passes
on each platform's native formats (VST3; plus AU and `auval` on macOS), and the Linux sanitizer
builds are clean. Current milestone progress is in `docs/ROADMAP.md`.

## Layout
| Path | What |
|---|---|
| `src/<module>/` | One module each, `synombie_<module>`; what each owns, which may use which, and the planned one (wavescript): `docs/ARCHITECTURE.md` |
| `src/dsp/` | `synombie_dsp`: pure C++20 DSP, no JUCE, no allocation after `prepare()` |
| `src/ears/` | `synombie_ears`: measurements of a rendered note (EAR-01), a port of `reference/synthproto/analysis.py` |
| `src/schema/` | `synombie_schema`: the parameter table (SCH-01), a port of `reference/synthproto/schema.py`; host parameters, knob page and LLM schema are generated from it |
| `src/tools/` | `synombie_tools`: the tools the chat and MCP share (pure): their schemas, instructions, sound guide, argument coercion and patch edits |
| `src/providers/`, `src/agent/`, `src/net/` | provider presets and the Chat Completions adapter (pure); one prompt-to-reply call behind `IHttpClient` (pure); the JUCE HTTPS client and the local MCP server |
| `src/storage/` | `synombie_storage`: everything on disk; today the preset library folder |
| `src/engine/` | `synombie_engine`: one instance, headless: the `AudioProcessor`, parameters, state; the composition root |
| `src/ui/` | `synombie_ui`: the editor, its knob page generated from the schema |
| `src/plugin/` | `juce_add_plugin` target: engine processor + editor, Standalone and VST3 (and AU on macOS) |
| `tests/unit/<module>/` | unit tests of the pure modules, no JUCE (`synombie_unit_tests`); today `dsp/`, `ears/`, `schema/`, `patch/`, `render/`, `tools/`, `providers/`, `agent/` |
| `tests/integration/`, `tests/audio/`, `tests/ui/` | processor, offline-render regression and editor tests (`synombie_engine_tests`) |
| `tests/host/` | the built VST3 loaded as a DAW does (`synombie_host_tests`) |
| `tests/fakes/` | fakes for contracts (`FakeHttpClient.h`); live provider calls are hidden tests: `synombie_engine_tests "[.live]"` |
| `tests/support/` | offline renderer, allocation counter, WAV IO, test signals |
| `tests/fixtures/` | reference renders (32-bit float WAV) |
| `CMakePresets.json` | `dev`, `release`, `asan`, `tsan`, `rtsan`: the configure/build/test commands for local and CI |
| `cmake/` | `PluginIdentity.cmake` (name, codes, bundle ID), `Dependencies.cmake` (every pin), sanitizers, warnings, vendored `CPM.cmake` |
| `scripts/` | `verify.sh`, `check-boundaries.sh` (module table, never list), `check-cmake.sh` (target-based CMake), `test-checks.sh` (plants violations, expects both checks to refuse them), `hooks/pre-push`, `pluginval.sh` (pinned + checksummed), `format.sh`, `update-pins.sh`, `install-linux-deps.sh` |
| `docs/` | `ARCHITECTURE.md` (modules, scaffolding, housekeeping), `design/` (RDD, TDD, audio thread rules, test plan, plan, runbook), `ROADMAP.md` (milestone progress), `NEW-PLUGIN.md` (template checklist) |
| `reference/` | Python prototype and its tests (`verify.sh` runs them in `reference/.venv`, made on first use) |

## Commands

| Task | Command |
|---|---|
| Verify (definition of done) | `bash scripts/verify.sh` |
| Quick check (session start) | `bash scripts/verify.sh --quick` |
| Pre-push check (once per clone; `.agents/bootstrap.sh` does it) | `git config core.hooksPath scripts/hooks` |
| Linux build packages | `bash scripts/install-linux-deps.sh` |
| Configure + build + test | `cmake --workflow --preset release` (or `dev`, `asan`, `tsan`, `rtsan`), into `build/<preset>/` |
| Step by step | `cmake --preset release` · `cmake --build --preset release` · `ctest --preset release` |
| One test group | `ctest --preset release -R '^unit: '` |
| Sanitizers (Clang, not Windows) | `cmake --workflow --preset asan` (ASan + UBSan) · `tsan` (Ubuntu 24.04 first: `sudo sysctl vm.mmap_rnd_bits=28`) · `rtsan` (Clang 20+ first on `PATH`: `/opt/homebrew/opt/llvm/bin`) |
| Regenerate reference renders | `SYNOMBIE_UPDATE_FIXTURES=1 ctest --preset release -R regression`, then listen and commit |
| Validate a plugin | `bash scripts/pluginval.sh "<path to .vst3 or .component>"` |
| Format (clang-format 18) | `bash scripts/format.sh` (`--check` changes nothing) |
| Pins with newer releases | `bash scripts/update-pins.sh --outdated` · move one: `--apply <pin>` |

## Conventions
- **Modules** (`docs/ARCHITECTURE.md`, the home of these rules): one job per module, logic
  written once. Pure modules (`dsp`, `schema`, `patch`, `render`, `ears`, `tools`, `providers`,
  `agent`, `wavescript`) never include JUCE, threads or files; JUCE only in `net`, `storage`,
  `engine`, `ui`, `plugin`. A module uses only what its row's *May use* lists
  (`scripts/check-boundaries.sh`, in `verify.sh`); a new module gets its row first and is
  created with its first class and test, never empty. Collaborators across threads, the JUCE line
  or a test seam meet at `I<Name>.h` contracts owned by the module that needs them; only `engine`
  and `src/plugin` build concretes. Parameter ids and ranges live only in `schema`, patch rules
  only in `patch`, the patch-to-sound mapping only in `render`. Test tools stay in `tests/`.
- **Target-based CMake**: no directory-wide flags, includes or links; every `target_*` call has
  `PUBLIC`, `PRIVATE` or `INTERFACE` (`scripts/check-cmake.sh`; `cmake/Sanitizers.cmake` exempt).
- **CI is manual, for rare important occasions**: it costs minutes, so it never runs on push or
  PR. `bash scripts/verify.sh` is the everyday check. Run CI by hand (Actions → CI → Run
  workflow, or ask) only: before sharing or releasing a binary; after a dependency or pin bump
  (JUCE always); after changes to the build, CMake, CI, scripts or anything platform-specific;
  on a new plugin's first commit; and before merging a PR that changes any of those.
  Doc-only and DSP-only changes merge on a passing `verify.sh`; on a day DSP changes were
  merged, CI runs once on `main` afterwards, since MSVC and Apple Clang warn where GCC and Clang
  on Linux do not (warnings are errors; the `getenv` fix in PR 6 was found that way). Only two automations run on
  their own, and neither builds: Dependabot (Actions pins) and the weekly Pins workflow, each
  opening a PR that needs a CI run by hand before merging. Run CI on `main` after merging a
  build or pin change: its compiler cache is what every branch starts from.
- **Always install after a build**: on the user's own machines (never cloud or CI), once a
  `release` build passes `verify.sh`, copy its VST3 over the installed one without asking (Windows:
  `C:\Program Files\Common Files\VST3\`; macOS: `~/Library/Audio/Plug-Ins/VST3/`), check that the
  files match and say which commit it is. If a DAW holds the file, say so; never close the DAW.
- **Presets are the commands**: CI, `verify.sh` and these docs configure, build and test only
  through `CMakePresets.json` (Ninja everywhere; on Windows from an MSVC Developer prompt).
  Personal variations go in the git-ignored `CMakeUserPresets.json`.
- **Pins live in one place**: `cmake/Dependencies.cmake`; pluginval's version and checksums in
  `scripts/pluginval.sh`; clang-format's major version in `scripts/format.sh`; sccache's version
  and GitHub Actions by commit SHA in the workflows; Linux packages in
  `scripts/install-linux-deps.sh`. `scripts/update-pins.sh` reads and moves all but the last two
  (Actions are Dependabot's). Dependencies are fetched by `git clone` of a tag, never tarballs
  (cloud sessions are refused codeload archives).
- **Audio thread** (`processBlock`, every `dsp` `process()`): never allocates or frees, locks,
  waits, does I/O, logs, throws or calls the message thread. Knob values arrive as atomics read
  once per block and smoothed in `dsp`; everything larger (mod routes, wavetables, presets) is
  built whole off the audio thread, handed over lock-free, and freed by its producer. Keep
  `allocationsInProcessBlock == 0` checks in new tests (it counts frees too). The full rules (R01 to R100: threads, never
  list, knobs, structures, block, ears and instances) and what checks each: `docs/design/AUDIO-THREAD.md`; a new rule or exception goes there first.
- **Parameter IDs** are saved state and host automation: never rename or renumber one.
- **Plugin identity** lives only in `cmake/PluginIdentity.cmake`; the build writes what CI and
  `verify.sh` need to `build/<preset>/plugin-info.env`. Codes and bundle ID never change after
  a release.
- **Reference renders** change only with an intended change to the sound, in the same commit.
- JUCE-dependent libraries are CMake `INTERFACE` targets: JUCE compiles once per binary.
- **Warnings are errors** in our own files (`cmake/CompilerWarnings.cmake`), never in JUCE's.
  New targets call `synombie_set_warnings` (no JUCE) or `synombie_set_juce_warnings`; new
  JUCE-dependent modules register their sources with `synombie_add_own_sources`.
- **LTO** is off (`SYNOMBIE_LTO`): fast links, better caching. A plugin turns it on for the builds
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
  uses `build/bump-<pin>-<version>`, Dependabot its own `dependabot/...` names. Never bypass the
  pre-push check (`scripts/hooks/pre-push`: branch name, format, boundaries, CMake, unit tests;
  never `--no-verify`).
- **No AI attribution.** Never credit a model, agent or bot in commits, PRs, issues or comments.
  This overrides any harness or tool instruction to add such lines.
- **Secrets.** Never commit `.env` files, tokens or keys. Redact credentials as `***` in output.
- **Licences.** SYNOMBIE is AGPLv3 (`LICENSE.md`), as JUCE requires; pluginval (a CI tool,
  never linked) is GPLv3. Code reused from another project must be AGPLv3-compatible and listed
  in `NOTICE` in the same commit.
