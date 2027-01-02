# Architecture: modules and housekeeping

How SYNOMBIE's code is split into modules, what each one owns, which may use which, and how a
new module, class or test is scaffolded. The components themselves are designed in
[design/TDD.md](design/TDD.md); what runs on the audio thread is
[design/AUDIO-THREAD.md](design/AUDIO-THREAD.md). This file decides **where code goes**.

Every module has one job. Logic lives in exactly one module; the others call it and never copy
it. `scripts/check-boundaries.sh` (run by `verify.sh`) reads the module table below and fails
on any dependency it does not allow; the rest is checked in review.

## Why this many modules

SYNOMBIE is a synth plus an AI tool layer: most of its code (schema, patch model, tools, agent,
provider adapters, wavetable sandbox, ears maths) is plain logic with no audio and no GUI. Kept
out of JUCE, each of those builds and tests in seconds, has the Python prototype in
`reference/` as its specification, and can be faked where another module meets it. JUCE is
only where the plugin meets the host, the OS or the screen.

## The modules

```
 pure C++20, no JUCE (STATIC)                          JUCE (INTERFACE)
 ───────────────────────────────────────────           ─────────────────────────────────
 dsp ──────────────────────► ears                      net ──┐
  │                                                    storage ─┤
  └──► render ◄── wavescript                                  ▼
         ▲                                             engine ──► ui ──► plugin
 schema ─┴──► patch ──► tools ──► agent ◄── providers    ▲
                                                          └── every pure module, net, storage
                                                 (ui also reads schema and patch value types)
```

An arrow means "may be used by". The table is the rule; `check-boundaries.sh` parses it, so
keep its shape: one row per module, the module in backticks, the *May use* cell a
comma-separated list of modules in backticks, or `-` for none.

<!-- modules:start -->
| Module | Kind | May use | Owns | Runs on | Port of |
|---|---|---|---|---|---|
| `dsp` | pure | - | Signal maths: oscillators and unison, wavetable playback and band-limiting, filter, envelopes, LFOs, mod matrix application, drive, delay, the voice pool, smoothing; the audio-thread structures (`ModRoutes`, `Wavetable`) as plain immutable data | audio (`process`), any other (`prepare`) | `engine.py` (DSP) |
| `schema` | pure | - | The parameter table (SCH-01): ids, types, ranges, scales, units, enum options, modulatable flags, mod sources; value parsing (`"2.1k"`, `"200ms"`); the names people see in place of ids (`DisplayNames.h`); the compact LLM schema text | any (immutable) | `schema.py` |
| `wavescript` | pure | - | The wavetable expression sandbox (WT-01, WT-02): parse, validate against the grammar and limits, evaluate to raw frames | build worker | `wavescript.py` |
| `patch` | pure | `schema` | The patch model (PAT-01 to PAT-06): values, mod routes, wavetable expressions, meta; batches, transactions, diff, undo; which knobs do nothing (`Idle.h`); the sparse preset JSON (SCH-04, SCH-05) | message | `patch.py` |
| `render` | pure | `dsp`, `schema`, `patch`, `wavescript` | Patch to sound, written once: schema values to `dsp` settings, `ModRoutes` and band-limited `Wavetable` sets built from a patch, the offline note render the ears and History previews use, and variations of a patch (SND-03), which need to know what is heard | message, build and analysis workers | `engine.py` (patch to engine) |
| `ears` | pure | `dsp` | Measurements of a rendered buffer (EAR-01, EAR-02): level, brightness, noisiness, attack, release, width, movement, pitch, the one-line summary | analysis worker | `analysis.py` |
| `tools` | pure | `schema`, `patch` | The tool registry (MCP-01, PRV-04): the tools, their JSON contracts, errors with hints, basic-schema coercion, the system prompt; the contracts it needs from above (`IAnalyser`, `IWavetableBuilder`, `IPresetStore`) | message (handlers); workers marshal to it | `tools.py` |
| `providers` | pure | - | Provider adapters (PRV-01 to PRV-05): `buildRequest` and `parseResponse` for OpenAI Chat Completions and Anthropic Messages, the text tool-call fallback. No network | chat worker | `providers.py` |
| `agent` | pure | `tools`, `providers` | One chat turn (CHT-02, CHT-04): the loop, its budgets, cancel, session history trimming, the turn log record; the contracts it needs (`IHttpClient`, `IToolHost`, `IClock`, `ITurnLog`, `IKeyStore`) | chat worker | `agent.py` |
| `net` | juce | `tools`, `agent` | Everything on a socket: the HTTPS client behind `IHttpClient` (`juce::URL`), the local MCP server (MCP-01, MCP-02, MCP-06, NFR-07) | chat worker, MCP worker | `mcp_server.py` |
| `storage` | juce | `patch`, `tools`, `agent` | Everything on disk or in the keychain: the library folder (LIB-01 to LIB-04) behind `IPresetStore`, the system's trash behind `ITrash` (LIB-10), what is remembered of the user's taste (SND-05), the turn and session logs behind `ITurnLog`, API keys behind `IKeyStore` (NFR-06), the user settings file (chat on or off, CHT-06; the chat or the AI apps, CHT-07; the first question answered, MCP-05; MCP on or off, MCP-06), the MCP token (NFR-07) | I/O worker; key worker | - |
| `engine` | juce | `dsp`, `schema`, `patch`, `render`, `ears`, `tools`, `providers`, `agent`, `net`, `storage` | One instance, headless: the `AudioProcessor` (thin `processBlock`), host parameters made from the schema, plugin state, the real-time hand-over, the patch publisher, the build and analysis workers; the process-wide MCP hub with its list of instances (MCP-03); the setup of the user's AI apps by their own commands, behind `ICommandRunner` (MCP-05); the composition root that builds every concrete collaborator | audio (`processBlock`), message, its workers | - |
| `ui` | juce | `engine`, `schema`, `patch` | The editor: knob page generated from the schema (SCH-06), chat panel, diff card, chat on/off toggle (CHT-06), the AI apps in the chat's place (CHT-07), the first opening's question there or over the knobs (MCP-05), History, Save box, Connect panel. Shows state and passes actions on | message | - |
| `plugin` | juce | `engine`, `ui` | Wiring: `juce_add_plugin`, formats, identity, the factory that makes the processor and editor | - | - |
<!-- modules:end -->

A row may name a module that does not exist yet: it is the plan, and the place a new module's
code goes. A module is created with its first class and test, never empty ahead of time. Today
`dsp`, `ears`, `schema`, `patch`, `render`, `tools`, `providers`, `agent`, `net`, `storage`, `engine`,
`ui` and `plugin` exist; M4 `wavescript`
([design/PLAN.md](design/PLAN.md)).

### What no module may contain

- **Pure modules**: JUCE in any form (headers, `juce::`, JUCE types in signatures), GUI, files,
  sockets, threads of their own. They take what they need through contracts (`IHttpClient`,
  `IClock`, ...) and are handed it by `engine`.
- **`dsp`**: anything on AUDIO-THREAD.md's never list (R01 to R08), plus parameter ids, schema
  or patch concepts: it gets plain values and indices from `render`. A `dsp` block never knows
  what comes before or after it.
- **`schema`**: behaviour. It is a table and the functions that read it.
- **`tools`, `agent`, `providers`**: threads, waits or retries on a clock of their own. Time
  comes from `IClock`, so a budget test runs instantly.
- **`engine`**: signal maths (that is `dsp`), the patch-to-sound mapping (that is `render`),
  GUI modules, painting.
- **`ui`**: DSP calls, parameter definitions, patch edits of its own (it calls the patch model
  or the tool registry through `engine`), audio buffers, network or disk. It may include
  `patch` for its value types only (the diff the diff card shows, a History entry), never to
  change a patch.
- **`plugin`**: any DSP, parameter, patch or drawing logic.
- **`tests/` tools** (Catch2, `tests/support`, fakes): never linked or included by `src/`.

## Contracts between modules

- **A collaborator with behaviour** that another module calls across a thread, the JUCE line or
  a test seam is reached through a small pure-virtual contract, `I<Name>.h`, in the public
  headers of the module that **needs** it (dependency inversion): `tools/IAnalyser.h`,
  `agent/IHttpClient.h`. The module that implements it may sit above (`net` implements
  `IHttpClient`). A contract has no data members, a virtual destructor and a protected
  constructor; pure contracts carry no JUCE types.
- **Value types** (a schema record, a patch snapshot, a tool result, a measurement set) are
  plain structs shared directly. They are not contracts and need no interface.
- **Concretes are built in composition roots only**: `engine` (one instance's collaborators,
  in its constructor or `prepareToPlay`, never on the audio thread) and `src/plugin` (processor
  and editor). Every other class receives its collaborators.
- **A new contract ships with a test that injects a fake** (`tests/fakes/`), next to the test
  of the real implementation.
- **Real time**: a virtual call per block is fine; per sample is not. Audio-thread contracts
  take blocks, and are `noexcept`.

## Where new things go

| New thing | Goes in | Note |
|---|---|---|
| A sound-making stage (oscillator mode, filter type, effect) | `dsp`, its settings mapped in `render` | Unit test in `tests/unit/dsp/`; its parameters in `schema` |
| A parameter | `schema` only | The id is saved state (SCH-02): never renamed. Host parameters, knob page, LLM schema and preset keys are generated from it; nothing else lists ids. Its name comes from the id unless `DisplayNames.cpp` has a better one |
| A mod source or target | `schema` (flag and source list), applied in `dsp`, resolved to indices in `render` | |
| A patch rule (validation, clamping, diff, undo) | `patch` | Tools and UI call it; never re-check in a tool |
| A tool, or a change to one | `tools`; the Python one in `reference/synthproto/tools.py` too | System prompt and MCP instructions are generated from the registry |
| A provider or wire format | `providers` (pure, tested with recorded replies in `tests/fixtures/providers/`) | Presets (base URL, model) are data, not code |
| A measurement | `ears`; its text in the summary there too | Accuracy case in `reference/tests/test_ears_accuracy.py` and the C++ port |
| A wavescript function | `wavescript` grammar and the TDD's allowed list together | Sandbox test for its misuse |
| Anything that waits on the network | `net`, behind a contract the caller owns | |
| Anything that reads or writes a file or the keychain | `storage`, on the I/O worker; the keychain on the key worker | |
| A worker thread | `engine` starts and owns it | AUDIO-THREAD.md §1 lists every thread; add it there first |
| A panel or widget | `ui` | Reads state through `engine`; never computes it |
| A new module | a row in the table above first | Steps below |

## Scaffolding

### Names

| Thing | Pattern | Example |
|---|---|---|
| Folder | `src/<module>/` | `src/patch/` |
| CMake target, alias | `synombie_<module>`, `synombie::<module>` | `synombie_patch`, `synombie::patch` |
| Namespace | `synombie::<module>` | `synombie::patch::PatchModel` |
| Public header | `src/<module>/include/synombie/<module>/<Class>.h` | `synombie/patch/PatchModel.h` |
| Private header | next to its `.cpp` in `src/<module>/` | |
| Source | one class per `<Class>.h` / `<Class>.cpp`, PascalCase | `PatchModel.cpp` |
| Contract | `I<Name>.h`, header only | `agent/IHttpClient.h` |
| Unit test | `tests/unit/<module>/<Class>Tests.cpp` | `tests/unit/patch/PatchModelTests.cpp` |
| Fake | `tests/fakes/Fake<Name>.h` | `FakeHttpClient.h` |
| Module fixtures | `tests/fixtures/<module>/` | `tests/fixtures/providers/anthropic_tool_use.json` |

Whole-instrument reference renders stay in `tests/fixtures/` (`synth_notes_48k.wav`).
Includes are always `#include "synombie/<module>/X.h"`; never `../` or `src/` paths
(`check-boundaries.sh` refuses both).

### A new module

1. Add its row to the table above (kind, *May use*, owns, thread, prototype file) and its arrow
   to the diagram. A module that fits no row is a design change: say why in the commit.
2. `src/<module>/CMakeLists.txt`, from the skeleton for its kind below, and
   `add_subdirectory(src/<module>)` in the root `CMakeLists.txt`, after everything it uses.
3. Its first class, with its public header under `include/synombie/<module>/`.
4. Tests: a pure module's in `tests/unit/<module>/`, added to `synombie_unit_tests`
   (`tests/CMakeLists.txt`), which also links the module; a JUCE module's in
   `tests/integration/`. A port carries the Python test cases of its prototype file.
5. The `Layout` table in `AGENTS.md` gets the module (one line).
6. `bash scripts/verify.sh`. The boundary check now covers the module.

**Pure module** (`src/<module>/CMakeLists.txt`):

```cmake
# <One line: what it owns>. Pure C++20: no JUCE (docs/ARCHITECTURE.md).
add_library(synombie_<module> STATIC
    <Class>.cpp)
add_library(synombie::<module> ALIAS synombie_<module>)

target_include_directories(synombie_<module> PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_<module> PUBLIC cxx_std_20)
target_link_libraries(synombie_<module> PUBLIC synombie::<used module>)   # each one it includes
set_target_properties(synombie_<module> PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_<module>)
```

**JUCE module**: an `INTERFACE` library, so JUCE compiles once per binary (see
`src/engine/CMakeLists.txt`):

```cmake
# <One line: what it owns>. JUCE-dependent: INTERFACE, compiled into each binary that links it.
add_library(synombie_<module> INTERFACE)
add_library(synombie::<module> ALIAS synombie_<module>)

target_sources(synombie_<module> INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/<Class>.cpp")
synombie_add_own_sources(<Class>.cpp)   # warnings as errors where it is compiled
target_include_directories(synombie_<module> INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(synombie_<module> INTERFACE
    synombie::<used module>
    juce::<each JUCE module it includes>)
```

### JSON

`patch`, `tools`, `providers`, `agent`, `net` and `storage` read and write JSON. They all use
one pinned JSON library, nlohmann/json from `cmake/Dependencies.cmake`. Pure modules cannot use `juce::JSON`; JUCE modules use the same library, so a
value never changes representation between modules.

## Rules for every module

1. **One responsibility.** If the *Owns* cell needs another "and", split the module.
2. **Small public surface.** `include/synombie/<module>/` is the API; everything else in the
   folder is private to it.
3. **Written once.** A rule a module owns (a range, a validation, a mapping, a prompt) lives
   there; another module that needs it calls it. Above all: parameter ids and ranges only in
   `schema`, patch rules only in `patch`, the patch-to-sound mapping only in `render`.
4. **No shared mutable state.** No mutable statics or globals (AUDIO-THREAD.md R62, R63: several
   instances share one process). There are five exceptions, all off the audio path:
   `engine::McpHub::shared()`, the one MCP endpoint and its list of instances (TDD, "Local MCP endpoint");
   `storage::UserSettings::shared()`, the user's choices, one for every instance (CHT-06);
   `storage::McpToken::shared()`, the secret agents show (NFR-07); `storage::IoWorker::shared()`, the one
   thread that writes to the disk; and `engine::KeyRing::shared()`, which keeps API keys on a thread of its
   own (NFR-06). All are held through `juce::SharedResourcePointer`.
5. **One thread per object.** Every class's header comment names the thread that may call it
   (the *Runs on* column). An object reached from another thread is reached by marshalling
   (tool calls to the message thread) or a lock-free hand-over (audio thread), never by sharing.
6. **Tests follow the boundary.** A pure module is tested in `tests/unit/<module>/` with no JUCE,
   its collaborators faked; `engine` through the offline renderer (`tests/integration`,
   `tests/audio`); `ui` against the engine's processor with no window, in `tests/ui/` (built into
   `synombie_engine_tests`). A test that must open one runs only where there is a display, as JUCE on
   Linux crashes without; CI runs it under `xvfb-run`.
   A fix gets a test at the level of the module it fixes.
7. **Ports match the prototype.** A module with a prototype file passes that file's test cases.
   When the C++ and the Python disagree, the wrong one is fixed and the case added to both
   suites, in the same commit. `reference/` changes only that way, or to try a design.

## CMake: target-based only

- **No directory-wide state**: no `include_directories`, `link_directories`, `link_libraries`,
  `add_definitions`, `add_compile_definitions`, `add_compile_options`, `add_link_options`, and
  no `CMAKE_<LANG>_FLAGS*` or `CMAKE_INCLUDE_PATH` assignments. One exception:
  `cmake/Sanitizers.cmake`, which instruments the whole build on purpose.
- **Explicit visibility on every `target_*` call** (`PUBLIC`, `PRIVATE`, `INTERFACE`).
- **Link what you include**: a target names every module and `juce::` module it includes from,
  as `synombie::<module>`, never through a transitive link by accident, never by path.
- Warnings per target: `synombie_set_warnings` (pure) or `synombie_set_juce_warnings`, and
  `synombie_add_own_sources` for JUCE modules' files.

`scripts/check-cmake.sh` (in `verify.sh`) enforces the first two points;
`scripts/check-boundaries.sh` the third, for module links (`synombie::<module>` and
`synombie_<module>` alike).

## Housekeeping

- **One home per fact.** Module boundaries: this file. Threads and the audio thread: AUDIO-THREAD.md.
  Requirements: RDD. Component design: TDD. Tasks: PLAN.md, progress: ROADMAP.md. Where we are:
  `.agents/STATE.md`. `git grep` before writing a fact; point to the copy that exists.
- **Moving code between modules** says so in the commit message and updates this file and the
  `Layout` table in `AGENTS.md` in the same commit.
- **Checks grow with the rules.** A new module or rule extends `scripts/check-boundaries.sh` in
  the same commit, with a violation it catches: a `plant` case in `scripts/test-checks.sh`
  (run by `verify.sh` and CI), which copies the repo, plants each violation and fails when a
  check lets one through. The checks read text, so they are a floor, not a proof: they skip
  comments and string literals, do not follow calls, and cannot tell `prepare()` from
  `process()`; the allocation counter (R90), RealtimeSanitizer (R91) and review cover the rest. Never weaken a check to get green: fix the
  dependency, or change the rule here first, with its reason.
- **Requirement IDs** go in commit messages and in the test names or comments that cover them,
  so `git grep PAT-05` finds the code and its test.
- **No dead code.** Prototype-only experiments stay in `reference/experiments/`; spikes that are
  not kept are deleted before merge, and their result written as a line in `ROADMAP.md`.
- **Borrowed code** (GPL-3.0 or AGPL-3.0 only) goes into the module that owns its job, adapted to
  its names, and is listed in `NOTICE` in the same commit.
