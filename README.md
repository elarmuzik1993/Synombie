# SYNOMBIE

**Stop scrolling. Start describing.** SYNOMBIE is an open-source wavetable synth (Standalone,
VST3, AU) where you find a sound by describing it in a chat box instead of scrolling through
presets. The chat talks to the AI you choose: OpenRouter, a local model through Ollama or
LM Studio, Claude or Gemini. Coding agents (Claude Code, Codex, Antigravity) can drive it too,
through a local MCP endpoint. Every AI change shows on the knobs, can be undone, and can be saved
to your own preset library.

> **Status: early development (milestone M1).** The synth plays, with its knobs and modulation on
> screen, and coding agents can shape its sound over MCP. The built-in chat, its history, the preset
> library and learning your taste are in, but not yet tried with a real model. See the
> [roadmap](docs/ROADMAP.md).

## What the MVP will do

- A wavetable synth: 2 oscillators with unison, a filter, envelopes, LFOs, a mod matrix, drive, delay
- A chat panel inside the plugin, with a readable diff and Accept, Reject and Undo for every AI turn
- "Ears" for the AI: it renders a test note and measures brightness, attack, width and movement
- A local MCP endpoint (off by default) so agents can design sounds while you play
- History of every sound the chat made, and a Save button for whatever you hear, whoever made it
- An evaluation harness: 20 golden prompts and a blind listening sheet to compare models

## Saving a sound

Press **Save**, type a name and press Return. It saves the sound you hear now, made by you, the chat or an AI app, and
**Library** lists it in every project. Tags are optional. A name you have used before is never replaced: SYNOMBIE offers a
free one. **Delete a sound** in the Library menu moves one to your system's trash. The library is a folder of plain files:
`Music/SYNOMBIE/Library` on a Mac, `Documents\SYNOMBIE\Library` on Windows, `~/SYNOMBIE/Library` on Linux.

## What the chat keeps and sends

The chat is hidden until you turn on its switch at the top right. Without an API key, SYNOMBIE shows your AI apps there
instead. **Use the built-in chat** opens the chat, and **Use an AI app instead** in the chat's provider settings goes back.
SYNOMBIE remembers both choices.

Paste your provider's API key once in the chat's provider settings and press Save. It is kept in your Mac's keychain,
Windows Credential Manager or your Linux keyring (through libsecret), never in a project, preset or log. macOS may ask
before another DAW can use it. An environment variable such as `OPENROUTER_API_KEY` works too; a saved key goes first.

The first time SYNOMBIE opens, it offers to connect the AI apps it finds on your computer: Claude Code, Antigravity and
Codex. One press of **Connect** adds SYNOMBIE to all of them; **Not now** changes nothing.

To connect them later, or one at a time, open **Connect** in SYNOMBIE. The line beside each app says how it stands, and the
button next to it is the next step: get the app, sign in to it in your browser, then **Connect** and confirm, which has the
app's own command add SYNOMBIE. Then open a new chat there and ask for a sound. If the button does not do, **Copy** gives a
line to paste into a terminal. SYNOMBIE keeps its token in a file only your user account can read. **New token** there cuts off every agent set up before. Nothing outside your computer can
reach this connection, and it is off until you switch it on; from then on it opens with the plugin.

One line reaches every SYNOMBIE open in a DAW. Each shows its name beside the title: the track's, where the DAW tells it,
or the patch's. Click it to type your own, then ask your agent to "make the bass darker".
The AI names the sounds it makes; beside a name of your own, that name follows it: `Bass · Midnight Reese`.

Each chat message goes to the AI provider you chose, with the current sound. If you have liked or
disliked similar sounds before, up to three of each go with it: what you asked for, your notes, what
you changed by hand and, for a liked preset, its name and settings. The chat names them under your
message once the reply is there. **Forget my taste...** in the Library menu starts afresh, and the
chat's switch turns the chat off. Presets, chat logs and taste logs are plain files in your library
folder; forgetting deletes none of them.

## Design documents

| Document | What it covers |
|---|---|
| [RDD.md](docs/design/RDD.md) | Requirements with IDs and acceptance tests, scope, open decisions |
| [TDD.md](docs/design/TDD.md) | Architecture, parameter schema, tools, agent loop, MCP, threading |
| [TEST-PLAN.md](docs/design/TEST-PLAN.md) | Test levels, host and provider matrices, golden prompts, go/no-go |
| [PLAN.md](docs/design/PLAN.md) | Phases M0 to M4, the go/no-go gate, product phases, task checklists |
| [RUNBOOK.md](docs/design/RUNBOOK.md) | Toolchain, build, CI and day-to-day working rules |

`reference/` holds the Python prototype of the core (schema, patch model, tools, provider
adapters, ears, MCP server) with 52 tests: the behaviour the C++ ports must match.

## Build and test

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


```bash
bash scripts/install-linux-deps.sh   # Linux only
bash scripts/verify.sh               # format check, configure, build, test, pluginval
bash scripts/format.sh               # format src/ and tests/ (clang-format 18)
cmake --workflow --preset dev        # Debug build + tests in build/dev/
```

Requirements: CMake 3.25+, Ninja, a C++20 compiler (MSVC 2022, GCC 11+, Clang 14+, Xcode 15+),
Git. On Windows, run from an x64 Native Tools (Developer) prompt so Ninja finds MSVC.
`CMakePresets.json` holds the `dev`, `release`, `asan`, `tsan` and `rtsan` builds that CI uses too.
Dependencies (JUCE, Catch2) are cloned at configure time into `.cache/cpm/`, shared by every
build directory; set `CPM_SOURCE_CACHE` to put them elsewhere. The format check needs
clang-format 18; without it `verify.sh` skips that check and CI still runs it.

## Licence

SYNOMBIE is free software under the GNU Affero General Public License v3 ([LICENSE.md](LICENSE.md)),
the licence JUCE is used under. Code borrowed from other projects is listed in [NOTICE](NOTICE).
pluginval, used only as a CI tool and never linked, is GPLv3.

## Contributing

Issues and pull requests are welcome. Start with [AGENTS.md](AGENTS.md) for layout, commands and
conventions; `bash scripts/verify.sh` must pass before a change is done. Requirement IDs from
the RDD belong in commit messages.
