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

**Linux packages:** run bash scripts/install-linux-deps.sh. In M0, SYNOMBIE adds libcurl4-openssl-dev (HTTPS for the chat, JUCE\_USE\_CURL=1) and libsecret-1-dev (key storage) to that script.

## Repository

The code lives in [elarmuzik1993/Synombie](https://github.com/elarmuzik1993/Synombie), a copy of the dsp-workspace template. Checked on 2026-12-15 on Linux: bash scripts/verify.sh passed format, configure, build, tests and pluginval VST3 in about 4 minutes from cold.

The template's layout, commands and rules (AGENTS.md) win over anything in this runbook. SYNOMBIE's components map onto its four layers like this:

| Template layer | SYNOMBIE components (TDD) |
| --- | --- |
| dsp (pure C++20, no JUCE) | Engine DSP, wavetable expression sandbox, ears analysis maths |
| engine (headless AudioProcessor) | Schema, patch model, real-time handoff, tool registry, agent loop and adapters, MCP server, library |
| ui (editor) | Knob page, chat panel, diff card, History, Connect panel |
| plugin (juce\_add\_plugin) | Standalone, VST3 and AU wrappers |

**What M0 changes in the template copy**

| Template today | SYNOMBIE needs | Change |
| --- | --- | --- |
| Identity DSP Workspace Gain (Dspw, Dwgn) | SYNOMBIE identity | Run scripts/new-plugin.sh with name SYNOMBIE, prefix synombie, a new plugin code, and the manufacturer code used for Sledge Distortion |
| Effect plugin, VST3 and AU | Instrument with MIDI in; Standalone, VST3, AU (HST-01) | IS\_SYNTH TRUE, NEEDS\_MIDI\_INPUT TRUE, AU type MusicDevice and auval aumu, Standalone added to the formats |
| JUCE\_USE\_CURL=0 | HTTPS on Linux for the chat (PRV-02) | JUCE\_USE\_CURL=1 on the engine layer, libcurl in the Linux script |
| macOS builds arm64 only | Apple silicon and Intel (NFR-09) | Universal binary (template menu item) before any build leaves the M1 Mac |
| tsan preset fails to link | ThreadSanitizer clean (NFR-02) | Fix the allocation counter against TSan's operator new (template menu item), in M1 |
| Public repository, AGPLv3 through JUCE | Decided: open source under AGPLv3 (PO-06) | LICENSE.md holds AGPLv3; the repo stays public; keys are never committed |

Pins stay where the template keeps them: JUCE 9.0.3 and Catch2 v3 in cmake/Dependencies.cmake. The MCP library from the M0 spike (PO-03) is pinned there too.

## Build, test and CI

The template's presets are the only build commands: dev, release, asan and tsan.

| Task | Command |
| --- | --- |
| Everyday check (definition of done) | bash scripts/verify.sh |
| Quick check at session start | bash scripts/verify.sh --quick |
| Build and test | cmake --workflow --preset release |
| Sanitizers | cmake --workflow --preset asan (tsan after the M1 fix) |
| Validate a plugin | bash scripts/pluginval.sh "\<path to .vst3 or .component>" |
| Format | bash scripts/format.sh |
| Reference prototype | in reference/: pip install numpy scipy pytest mcp, then python -m pytest -q (52 tests) |

**CI is manual** (Actions, CI, Run workflow) to save minutes. It builds and tests on Windows (MSVC), Ubuntu (GCC) and macOS (AppleClang), runs pluginval on VST3 everywhere, AU with auval on macOS, and ASan plus UBSan on Ubuntu, and uploads the built plugins. Run it at every phase gate, before giving a build to anyone, and after any build, pin or platform change. Tester builds come from CI artifacts, so each one matches a commit.

## Test setups

Eight ways in, matching the provider matrix in the test plan. The Connect panel will generate the agent lines with the real port and token; the lines below are the expected shape, to be checked against each tool's docs in M0.

**Built-in chat**

| Way in | Setup |
| --- | --- |
| OpenRouter | Create a key at openrouter.ai, add a few dollars of credit, paste the key in the plugin's OpenRouter preset |
| Ollama | Install Ollama, run ollama pull with a model that supports tools, pick the Ollama preset (http://localhost:11434/v1) |
| LM Studio | Load a tool-capable model, start the local server, pick the LM Studio preset (http://localhost:1234/v1) |
| Claude API | Paste an Anthropic API key in the Claude preset |
| Gemini API | Paste a Gemini API key in the Gemini preset (OpenAI-compatible endpoint) |

**Agents over MCP** (switch MCP on in the plugin first; it is off by default)

```bash
# Claude Code
claude mcp add --transport http synombie http://127.0.0.1:47800/mcp \
  --header "Authorization: Bearer <token>"

# Codex
export SYNOMBIE_MCP_TOKEN=<token>
codex mcp add synombie --url http://127.0.0.1:47800/mcp \
  --bearer-token-env-var SYNOMBIE_MCP_TOKEN
```

```json
// Antigravity: ~/.gemini/config/mcp_config.json
{"mcpServers": {"synombie": {"serverUrl": "http://127.0.0.1:47800/mcp",
  "headers": {"Authorization": "Bearer <token>"}}}}
```

**Smoke test for each way in:** ask for "dark reese bass", check a diff card or live feed entry appears, press Undo, and confirm the turn is in the log.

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
- [ ] Turn on JUCE\_USE\_CURL and add libcurl and libsecret to the Linux script
- [ ] Add reference/ with the Python prototype and its 52 tests
- [ ] Run verify.sh, then CI by hand once: green on Windows, Ubuntu and macOS
- [ ] Load the empty synth in one DAW on the M1 Mac

**Day 2 onwards** follows the M0 checklist in the roadmap: knob page from the schema, the OpenRouter and Ollama calls, the MCP spike with Claude Code, then the host matrix.

If you want, I can write the starter CMake project, presets and CI workflow as code for day 1.
