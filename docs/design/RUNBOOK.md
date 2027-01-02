# SYNOMBIE build runbook

_Design document, last exported 2026-12-15. Requirement IDs are defined in [RDD.md](RDD.md)._

How to set up, build, test and ship each phase of SYNOMBIE. Requirement IDs refer to the RDD; tasks refer to the roadmap.

## Toolchain

The same CMake project builds on all three platforms. The Apple M1 Mac is the main machine and the reference for performance numbers (PO-02).

| Platform | Install | Formats built |
| --- | --- | --- |
| macOS 13+ (Apple M1 reference) | Xcode 15 or later with command-line tools, CMake 3.25+, Ninja, Git, Python 3.11+ (for the prototype reference) | Standalone, VST3, AU (universal binary: arm64 and x86\_64) |
| Windows 10+ x64 | Visual Studio 2022 with the "Desktop development with C++" workload, CMake 3.25+, Git | Standalone, VST3 |
| Linux x64 (Ubuntu 22.04+) | GCC 11+ or Clang 15+, CMake 3.25+, Ninja, Git, and the packages below | Standalone, VST3 |

**Testing tools on every machine:** [pluginval](https://github.com/Tracktion/pluginval) for plugin validation, and the DAWs from the host matrix in the test plan.

**Linux packages:** run bash scripts/install-linux-deps.sh. In M0, SYNOMBIE adds libcurl4-openssl-dev (HTTPS for the chat, JUCE\_USE\_CURL=1) to that script. Key storage needs no package to build: libsecret is loaded when the plugin runs.

## Repository

The code lives in [elarmuzik1993/Synombie](https://github.com/elarmuzik1993/Synombie), a copy of the dsp-workspace template. Checked on 2026-12-15 on Linux: bash scripts/verify.sh passed format, configure, build, tests and pluginval VST3 in about 4 minutes from cold.

The template's layout, commands and rules (AGENTS.md) win over anything in this runbook. Which module each SYNOMBIE component lives in (dsp, schema, patch, render, ears, tools, providers, agent, wavescript, net, storage, engine, ui, plugin), which may use which, and how a new module is scaffolded: [ARCHITECTURE.md](../ARCHITECTURE.md).

**What M0 changes in the template copy**

| Template today | SYNOMBIE needs | Change |
| --- | --- | --- |
| Identity DSP Workspace Gain (Dspw, Dwgn) | SYNOMBIE identity | Run scripts/new-plugin.sh with name SYNOMBIE, prefix synombie, a new plugin code, and the manufacturer code used for Sledge Distortion |
| Effect plugin, VST3 and AU | Instrument with MIDI in; Standalone, VST3, AU (HST-01) | IS\_SYNTH TRUE, NEEDS\_MIDI\_INPUT TRUE, AU type MusicDevice and auval aumu, Standalone added to the formats |
| JUCE\_USE\_CURL=0 | HTTPS on Linux for the chat (PRV-02) | JUCE\_USE\_CURL=1 on the engine layer, libcurl in the Linux script |
| macOS builds arm64 only | Apple silicon and Intel (NFR-09) | Universal binary, in R1, before any build leaves the M1 Mac |
| tsan preset fails to link | ThreadSanitizer clean (NFR-02) | Fix the allocation counter against TSan's operator new (template menu item), in M1 |
| Public repository, AGPLv3 through JUCE | Decided: open source under AGPLv3 (PO-06) | LICENSE.md holds AGPLv3; the repo stays public; keys are never committed |

Pins stay where the template keeps them: JUCE and Catch2 in cmake/Dependencies.cmake. The M0 spike chose no MCP library (PO-03): the server is hand-written in src/net, on nlohmann/json, which is pinned there.

## Build, test and CI

The template's presets are the only build commands: dev, release, asan, tsan and rtsan.

| Task | Command |
| --- | --- |
| Everyday check (definition of done) | bash scripts/verify.sh |
| Quick check at session start | bash scripts/verify.sh --quick |
| Build and test | cmake --workflow --preset release |
| Sanitizers | cmake --workflow --preset asan (tsan after the M1 fix) |
| Validate a plugin | bash scripts/pluginval.sh "\<path to .vst3 or .component>" |
| Format | bash scripts/format.sh |
| Reference prototype | in reference/: pip install numpy scipy pytest mcp, then python -m pytest -q (52 tests) |

**CI runs on every pull request**, without the builds and tests when only documents changed, and by hand (Actions, CI, Run workflow). It builds and tests on Windows (MSVC), Ubuntu (GCC) and macOS (AppleClang), runs pluginval on VST3 everywhere, AU with auval on macOS, and ASan plus UBSan on Ubuntu, and uploads the built plugins. Run it by hand at every phase gate, before giving a build to anyone, and on `main` after a build or pin change. Tester builds come from CI artifacts, so each one matches a commit.

**When a build or check trips:**

- Run one `verify.sh` at a time: it has tests that measure CPU. `git add` new files first, as some checks read tracked files only.
- CI's macOS job cancelled with no step run: GitHub had no Mac free. Rerun that job alone (`gh run rerun --job <id>`), half an hour apart.
- juceaide fails after the JUCE pin moved: delete `_deps/juce-build/tools` and `vst3_helpers` in `build/<preset>/`.
- Apple's Clang accepts `==` on floats (in tests use `Catch::Approx`) and missing standard includes; GCC and MSVC do not.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- Windows: builds, `verify.sh` and pushes run inside `vcvars64`. On the user's PC `python3` is the Store stub: run `python -m pytest` from `reference/` in a venv. `scripts/test-checks.sh` took about 35 min there before its speed-up; not measured since.

## Test setups

Eight ways in, matching the provider matrix in the test plan. Codex's commands were tried in an empty settings folder; the whole way from the panel to a sound is still to be tried.

**Built-in chat**

| Way in | Setup |
| --- | --- |
| OpenRouter | Create a key at openrouter.ai, add a few dollars of credit, paste the key in the plugin's OpenRouter preset |
| Ollama | Install Ollama, run ollama pull with a model that supports tools, pick the Ollama preset (http://localhost:11434/v1) |
| LM Studio | Load a tool-capable model, start the local server, pick the LM Studio preset (http://localhost:1234/v1) |
| Claude API | Paste an Anthropic API key in the Claude preset |
| Gemini API | Paste a Gemini API key in the Gemini preset (OpenAI-compatible endpoint) |

**Agents over MCP** (switch MCP on in the plugin first; it is off by default)

The Connect panel does this for all three. By hand, with the token that its Copy buttons fill in:

```bash
# Claude Code (--scope user: in every folder). It refuses a second entry, so remove the old one first
claude mcp remove --scope user synombie
claude mcp add --scope user --transport http synombie http://127.0.0.1:47800/mcp \
  --header "Authorization: Bearer <token>" --header "X-Synombie-App: claude-code"

# Antigravity. Its command is not on a terminal's PATH
~/.gemini/bin/agy mcp add --header "Authorization: Bearer <token>" --header "X-Synombie-App: antigravity" \
  synombie http://127.0.0.1:47800/mcp

# Codex. ChatGPT.app has the command inside it; the quotes are needed
/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex mcp add synombie \
  --url "http://127.0.0.1:47800/mcp?token=<token>&app=codex"

# Is anyone signed in? Sign in
claude auth status; claude auth login
~/.gemini/bin/agy login --status; ~/.gemini/bin/agy login
/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex login status # or: login
```

**Smoke test for each way in:** ask for "dark reese bass", check a diff card or live feed entry appears, press Undo, and confirm the turn is in the log.

## Installers and releases

Planned for R1 ([roadmap](../ROADMAP.md)); nothing here is built yet. The commands and file names are the intended shape, and are corrected as each part lands.

**Two kinds of release**

| | Test release (R1) | Public release (P3) |
| --- | --- | --- |
| For | Named testers, sent the files | Everyone, from the release's page |
| Version | 0.x, tag like `v0.2.0` | 1.0 and on |
| macOS | Ad hoc signature only until there is an Apple account (PO-10): the tester notes say how to open it | Signed and notarised |
| Windows | Unsigned: SmartScreen warns, so the tester notes say what to click | Signed (PO-10) |
| Needs first | NFR-06 and NFR-07 (built) | Go decision, trademark check (PO-09), REL-02 and REL-03 |

**What each installer holds**

| Platform | Made with | Puts |
| --- | --- | --- |
| macOS `.pkg`, universal | `pkgbuild` and `productbuild`, which come with Xcode's tools | VST3 and AU in `/Library/Audio/Plug-Ins/`, the app in `/Applications` |
| Windows `.exe` | Inno Setup, pinned like the other tools | VST3 in `C:\Program Files\Common Files\VST3`, the app in `C:\Program Files\SYNOMBIE`, and an uninstaller |
| Linux `.tar.gz` | `tar`, with an install script | VST3 in `~/.vst3`, the app in `~/.local/bin` |

Each also holds LICENSE.md, NOTICE and a link to the tagged source, as the AGPL asks. None touches the user's own files: the library folder and `settings.json` (`src/storage`). macOS has no uninstaller of its own, so the package comes with a small script for it.

**Making a release**

1. On a branch: set the version in `cmake/PluginIdentity.cmake`, write the release notes, add this version's saved states to the fixtures.
2. `bash scripts/verify.sh`, merge, then run CI by hand on `main`: all jobs green.
3. Tag the merge commit `v<version>` and push the tag.
4. Actions, Release, Run workflow on the tag. It builds with link-time optimisation on, runs the tests, pluginval and `auval` on those files, signs, packs, notarises, and drafts a GitHub release with checksums.
5. Download the draft's files and do the installer checks of the test plan on clean machines.
6. Test release: send the files to the testers yourself, as only the repository's collaborators can open a draft, and publishing it, even as a pre-release, makes it public. Public release: publish the draft. Record either as a dated line in the roadmap.

**When a release is bad:** never replace its files or move its tag. Mark it as withdrawn, fix, and release the next number.

**Signing**

- **macOS:** the plugins and the app are signed with a Developer ID Application certificate and the package with a Developer ID Installer one. Then `xcrun notarytool submit --wait` and `xcrun stapler staple`, so it also opens offline. All need a paid Apple Developer account.
- **Windows:** a cloud signing service or a certificate from an authority. Prices and who may apply change, so check both when PO-10 is decided.
- **Secrets:** certificates and passwords live only in GitHub's encrypted secrets, in an environment that asks for approval. The workflow runs without them too, and then names its files `unsigned`.

**On the developer's Mac:** remove the copy in `~/Library/Audio/Plug-Ins/VST3` before trying an installer, or a host may load that one instead.

## Working rules

**A task is done when** its code is merged with green CI on all three platforms, every requirement ID in the task has a passing test (or a manual check recorded in the test plan), and the roadmap box is ticked.

**A phase is done when** every task is done and its gate in the roadmap is met. Record the gate result as a dated line under the phase in the roadmap; do not start the next phase on a failed gate.

**Changing a requirement:** change the RDD first (same ID, new wording; or mark it Dropped), then the TDD, test plan and roadmap. A new requirement gets the next free ID in its area.

**Commits and branches:** one branch per roadmap task, named as AGENTS.md requires (feat/m1-filter, feat/m2-diff-card). Put the requirement IDs in the commit message.

**Real-time code review:** any change under src/dsp or src/engine gets checked against the never list in AUDIO-THREAD.md (no allocation, lock, I/O or logging on the audio thread) before merge.

**Borrowed code:** GPLv3 or AGPLv3 code from other synths may be reused; name the source, licence and files in NOTICE in the same commit (NFR-10).

## Day 1 of M0

By the end of day 1, an empty SYNOMBIE instrument builds on all three platforms and passes pluginval in one CI run.

- [x] Create the Synombie repository from the dsp-workspace template
- [x] Run bash scripts/verify.sh on Linux: all checks passed (2026-12-15)
- [ ] Run scripts/new-plugin.sh: name SYNOMBIE, prefix synombie, a new plugin code, the Monolit Beatz manufacturer code
- [ ] Make it an instrument with a Standalone target: IS\_SYNTH, MIDI in, AU MusicDevice, auval aumu
- [ ] Turn on JUCE\_USE\_CURL and add libcurl to the Linux script
- [ ] Add reference/ with the Python prototype and its 52 tests
- [ ] Run verify.sh, then CI by hand once: green on Windows, Ubuntu and macOS
- [ ] Load the empty synth in one DAW on the M1 Mac

**Day 2 onwards** follows the M0 checklist in the roadmap: knob page from the schema, the OpenRouter and Ollama calls, the MCP spike with Claude Code, then the host matrix.

If you want, I can write the starter CMake project, presets and CI workflow as code for day 1.
