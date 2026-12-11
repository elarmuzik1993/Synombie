# State

_Updated 2026-11-02_

## Now
- Goal (`docs/ROADMAP.md`): a ready workshop, copied per plugin idea and green within minutes.
  The smoothed gain (VST3; AU on macOS 11.0+) is only the example. Both phases are built; the
  rest is a menu built when a real plugin needs it (now incl. universal macOS, side-chain,
  sample-accurate automation, editor tests, coverage; Windows on ARM and AAX only if targeted).
- Phase 1: sccache in every compiling CI job, warnings as errors in our files only (JUCE and
  Catch2 are SYSTEM), clang-format 18 (JUCE style) in CI and `verify.sh`, VST3/AU as CI
  artifacts, LTO off (`DSPWS_LTO`), Dependabot (Actions) and a weekly Pins workflow
  (`scripts/update-pins.sh`) for JUCE, Catch2, CPM, pluginval and sccache.
- Phase 2: GitHub marks the repo as a template. "Use this template", `bash scripts/new-plugin.sh` (renames, then reformats),
  `verify.sh`, `docs/NEW-PLUGIN.md`. Identity only in `cmake/PluginIdentity.cmake`.
- Pins: JUCE 9.0.3, Catch2 v3.16.0 (v3.16.1 out), CPM 0.43.2, pluginval v1.0.4, sccache v0.18.0,
  clang-format 18, Actions by SHA (incl. sccache-action v0.0.11).
- Verified locally (Linux): `verify.sh` at `2f98484` (GCC 13, 18/18, pluginval); at `e95bc93`
  the `asan` preset (Clang 18), a `new-plugin.sh` copy, sccache warm 6 s vs 274 s cold.
  CI last green at `75802f4`, before phase 1; phase 1 merged without a CI run (no minutes left).

## Next
1. When CI minutes are back: run CI by hand on `main` (Actions → CI → Run workflow); fix what
   MSVC/AppleClang raise under `/WX`/`-Werror` (likely first: `/external:templates-`). Run it
   again: the cached run must finish under 10 minutes.
2. Owner, on GitHub: Settings → Actions → General → "Allow GitHub Actions to create and approve
   pull requests" (Pins workflow; without it each bump fails visibly, its branch removed).
3. First Pins PR (Catch2 v3.16.1): run CI on it, merge, record the pin. Then phase 1 is done.
4. Start the first real plugin (a tube amp is planned); it proves a copy on Windows and macOS.
   Until CI has run, a copy can build with `-DDSPWS_WARNINGS_AS_ERRORS=OFF` if MSVC/AppleClang fail.

## Decisions
- Workshop, not product; menu items built in a copy that any plugin wants are ported back.
- CI manual (`workflow_dispatch`); only Dependabot and Pins run alone, building nothing.
- Pin bumps by Dependabot plus our script, not Renovate: it recomputes pluginval's checksums,
  and no third-party app gets write access.
- LTO off by default: fast links, better caching; a plugin enables it for what it ships.

## Known issues
- Phase 1 unproven in CI: MSVC/AppleClang warnings as errors, sccache hit rate in Actions.
- macOS builds are arm64 only; a copy builds universal before any macOS release (menu).
- `tsan` preset: `dspws_engine_tests` fails to link (allocation counter vs TSan's `operator new`).
- Local Ubuntu sanitizer builds need `libclang-rt-18-dev`. Vault note (local only) not made.
