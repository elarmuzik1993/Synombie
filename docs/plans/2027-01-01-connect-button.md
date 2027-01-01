# Connect Button Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A user connects Claude Code or Antigravity to SYNOMBIE with a button, without a terminal.

**Architecture:** `engine::AgentApps`, owned by `engine::McpHub`, finds each app's command and runs it on a worker of its
own through the contract `ICommandRunner`. What to run and how to read the answer are pure functions in
`engine/AgentCommands`. `ui::McpPanel` shows the state and passes presses on.

**Tech Stack:** C++20, JUCE (`juce::ChildProcess`), nlohmann/json, Catch2.

**Spec:** `docs/plans/2027-01-01-easy-setup.md`, part 1.

## Global Constraints

- One branch, `feat/connect-button`, and one PR. No AI attribution in commits or the PR.
- No test runs a real `claude` or `agy`, or touches the user's settings: without a runner, `AgentApps` finds nothing.
- The token appears in no label, tooltip, accessibility text, error, log or project; only on the clipboard, after Copy.
- Commands are argument lists, never a shell string. They run on the worker, never on the message or audio thread.
- Nothing is switched on or changed until the user confirms. Connect needs port 47800 (`net::McpServer::firstPort`).
- Warnings are errors; run `bash scripts/format.sh` before each commit. New sources go in `target_sources` and
  `synombie_add_own_sources` of `src/engine/CMakeLists.txt`; new tests in `tests/CMakeLists.txt`.
- Build: `cmake --build --preset release`. One group: `build/release` binaries through `ctest --preset release -R <name>`.

## Review Focus

1. The command hangs, waiting for something: it is ended after 20 s, and the row says so (task 2).
2. The editor or the DAW closes while a command runs: no crash, and closing waits under a second (task 2).
3. Connect again after the old Claude entry was removed but adding failed: the row says the app is no longer connected
   and to try again (task 2).
4. A home folder with a space or a non-English letter: the command is found and run, and the copied line is quoted (tasks 1, 2).
5. Another DAW has port 47800: Connect changes nothing and says why (task 4).

## Files

| File | Job |
|---|---|
| `src/engine/include/synombie/engine/AgentCommands.h`, `src/engine/AgentCommands.cpp` | Pure: where each command may be, its arguments, the line to copy, what an answer means |
| `src/engine/include/synombie/engine/ICommandRunner.h` | Contract: find a program, run it |
| `src/engine/include/synombie/engine/SystemCommandRunner.h`, `src/engine/SystemCommandRunner.cpp` | The real one |
| `src/engine/include/synombie/engine/AgentApps.h`, `src/engine/AgentApps.cpp` | Each app's state, and the worker |
| `src/net/IMcpTools.h`, `McpProtocol.cpp`; `src/engine/McpHub.*` | Who reached the server; the self-test |
| `src/ui/McpPanel.*` | The panel |
| `tests/fakes/FakeCommandRunner.h`, `tests/integration/AgentAppsTests.cpp` | The fake; tests of tasks 1 and 2 |

---

### Task 1: What to run

**Files:** create `AgentCommands.h/.cpp`, `tests/integration/AgentAppsTests.cpp`; modify both `CMakeLists.txt`.

**Interfaces, produces** (namespace `synombie::engine`):

```cpp
enum class AgentApp { claudeCode, antigravity };
inline constexpr std::array agentApps { AgentApp::claudeCode, AgentApp::antigravity };
enum class Platform { macOS, windows, other }; // not "linux": GCC defines that as a macro
using Command = std::vector<std::string>; // the program, then its arguments

std::string_view nameOf (AgentApp);                         // "Claude Code", "Antigravity"
std::vector<std::string> programsFor (AgentApp, Platform);  // in order; "~/" is the home folder, "*" any one folder
Command addCommand (AgentApp, const std::string& program, const std::string& url, const std::string& token);
std::optional<Command> removeCommand (AgentApp, const std::string& program); // none for Antigravity
Command lookCommand (AgentApp, const std::string& program);
bool isSetUp (AgentApp, int exitCode, const std::string& output, const std::string& url);
std::string lineToCopy (AgentApp, const std::string& program, Platform, const std::string& url, const std::string& token);
std::optional<AgentApp> appCalled (std::string_view clientName);
```

Values:

| | Claude Code | Antigravity |
|---|---|---|
| Programs, Mac | `~/.local/bin/claude`, `/opt/homebrew/bin/claude`, `/usr/local/bin/claude`, `~/Library/Application Support/Claude/claude-code/*/*/claude.app/Contents/MacOS/claude` | `~/.gemini/bin/agy`, `~/.local/bin/agy`, `/opt/homebrew/bin/agy`, `/usr/local/bin/agy` |
| Programs, Linux | `~/.local/bin/claude`, `/usr/local/bin/claude`, `/usr/bin/claude` | `~/.gemini/bin/agy`, `~/.local/bin/agy`, `/usr/local/bin/agy`, `/usr/bin/agy` |
| Programs, Windows | `~/.local/bin/claude.exe` | `~/.gemini/bin/agy.exe` |
| Add | `mcp add --scope user --transport http synombie <url> --header "Authorization: Bearer <token>"` | `mcp add --header "Authorization: Bearer <token>" synombie <url>` |
| Remove | `mcp remove --scope user synombie` | none |
| Look | `mcp get synombie` | `mcp list` |
| Set up when | exit 0, and the output has `User config`, the URL and `Connected` | exit 0, and one line has both `synombie` and the URL |
| Client name | `claude-code` | starts with `antigravity`, any case (a guess until task 5) |

- [ ] **Step 1: Write the failing tests** (`[agents]`)

```cpp
CHECK (addCommand (AgentApp::claudeCode, "/c", url, "T") == Command { "/c", "mcp", "add", "--scope", "user",
       "--transport", "http", "synombie", url, "--header", "Authorization: Bearer T" });
CHECK (addCommand (AgentApp::antigravity, "/a", url, "T")
       == Command { "/a", "mcp", "add", "--header", "Authorization: Bearer T", "synombie", url });
CHECK_FALSE (removeCommand (AgentApp::antigravity, "/a").has_value());
CHECK (isSetUp (AgentApp::claudeCode, 0, "Scope: User config\nStatus: Connected\nURL: " + url, url));
CHECK_FALSE (isSetUp (AgentApp::claudeCode, 0, "Scope: Local config\nStatus: Connected\nURL: " + url, url));
CHECK_FALSE (isSetUp (AgentApp::claudeCode, 1, "", url));
CHECK (isSetUp (AgentApp::antigravity, 0, "NAME TYPE\nsynombie  http  enabled  " + url, url));
CHECK_FALSE (isSetUp (AgentApp::antigravity, 0, "synombie  http  enabled  http://127.0.0.1:47801/mcp", url));
CHECK (lineToCopy (AgentApp::antigravity, "/Users/A B/.gemini/bin/agy", Platform::macOS, url, "T")
       == "\"/Users/A B/.gemini/bin/agy\" mcp add --header \"Authorization: Bearer T\" synombie " + url);
CHECK (lineToCopy (AgentApp::claudeCode, "/c", Platform::macOS, url, "T")
       == "/c mcp remove --scope user synombie; /c mcp add --scope user --transport http synombie " + url
              + " --header \"Authorization: Bearer T\"");
CHECK (appCalled ("claude-code") == AgentApp::claudeCode);
CHECK_FALSE (appCalled ("codex").has_value());
```

  Also: an empty `program` gives a line that starts with the bare `claude` or `agy`; on Windows a quoted program is
  preceded by `& ` (PowerShell).
- [ ] **Step 2: Build; expect it to fail** on the missing header.
- [ ] **Step 3: Implement** the functions above.
- [ ] **Step 4: Run** `ctest --preset release -R agents`; expect PASS.
- [ ] **Step 5: Commit** `Work out the command that connects each AI app (MCP-05)`.

### Task 2: Running it

**Files:** create `ICommandRunner.h`, `SystemCommandRunner.h/.cpp`, `AgentApps.h/.cpp`, `tests/fakes/FakeCommandRunner.h`;
modify `AgentAppsTests.cpp`, `docs/design/AUDIO-THREAD.md` §1 (row "App worker", one per process, reaches nothing).

**Interfaces, consumes:** task 1. **Produces:**

```cpp
class ICommandRunner
{
public:
    struct Result { bool started = false, timedOut = false; int exitCode = -1; std::string output; };
    virtual ~ICommandRunner() = default;
    /** The first of these that is there, as a full path; empty when none is. */
    virtual std::string find (const std::vector<std::string>& programs) = 0;
    /** Waits for the end, the timeout, or `stop`. */
    virtual Result run (const Command& command, int timeoutMs, const std::atomic<bool>& stop) = 0;
};

class AgentApps final
{
public:
    struct Status
    {
        enum class State { looking, notFound, found, working, setUp, connected };
        State state = State::notFound;
        std::string problem; // one plain sentence, never with the token
        bool operator== (const Status&) const = default;
    };
    explicit AgentApps (std::unique_ptr<ICommandRunner> runner = nullptr);
    ~AgentApps();                                   // sets `stop`, then waits for the worker
    Status status (AgentApp) const;                 // any thread but the audio thread, as all below; none waits
    std::string programOf (AgentApp) const;         // as found; may be empty
    void look (const std::string& url);             // finds both; runs lookCommand only when url is not empty
    void connect (AgentApp, const std::string& url, const std::string& token);
    void heardFrom (std::string_view clientName);   // state becomes connected
    void forget();                                  // a new token: setUp and connected become found
};
```

- `connect`: run `addCommand`. Only if it ends with an error whose output has `already exists`, and there is a
  `removeCommand`, run that, then add once more: any other failure leaves the old connection alone. 20 s each.
- A `heardFrom` while `working` is kept, and wins when the command ends well.
- `look` never lowers `connected`, and does nothing to an app that is `working`.
- `SystemCommandRunner`: `find` expands `~/` from `juce::File::userHomeDirectory` and, for `*`, takes the folder changed
  last. `run` uses `juce::ChildProcess` with `wantStdOut | wantStdErr`, polls every 50 ms, reads at most 64 KB and kills
  on timeout or `stop`. Read only what is there: `readAllProcessOutput` would wait for a hung program.

Problems, exactly:

| When | Sentence |
|---|---|
| Not started | `SYNOMBIE could not start Claude Code's setup. Copy the line below into a terminal instead.` |
| Timed out | `Claude Code did not answer within 20 s. Try again, or copy the line below.` |
| Add failed, nothing removed | `Claude Code refused the connection. Copy the line below into a terminal to see why.` |
| Removed, then add failed | `Claude Code is no longer connected: the old connection was removed, and the new one failed. Try again.` |

(The app's own name in each.) The app's own output is not shown, since it may hold anything.

- [ ] **Step 1: Write the failing tests** with `FakeCommandRunner` (what `find` gives, a queue of `Result`s, the commands it
  was given, and a switch that makes `run` wait for `stop`):
  - no runner: both are `notFound`, and `connect` changes nothing
  - Antigravity found, add exits 0: `setUp`, exactly one command run
  - Claude Code add exits 1 with `already exists`, remove 0, add 0: `setUp`, commands in that order
  - Claude Code add exits 1 with other words: `found`, the "refused" sentence, and no remove was run
  - Claude Code 1 with `already exists`, 0, 1: `found`, with the "no longer connected" sentence
  - timed out, and not started: `found`, with their sentences; no problem contains the token
  - `heardFrom ("claude-code")`: `connected`; then `forget()`: `found`
  - destroyed while `run` waits: returns in under 1 s
  - `SystemCommandRunner` (`[agents][process]`, not on Windows): finds a script in a temporary folder named `a b é` and
    returns its output and exit code 3; ends a script that sleeps 30 s within 1 s of a 200 ms timeout
- [ ] **Step 2: Build; expect it to fail** on the missing headers.
- [ ] **Step 3: Implement**, with a `storage::IoWorker` as `KeyRing` does.
- [ ] **Step 4: Run** `ctest --preset release -R agents`, then the same under `tsan`; expect PASS and no report.
- [ ] **Step 5: Commit** `Run an AI app's own setup command off the message thread (MCP-05)`.

### Task 3: Knowing that it works

**Files:** modify `IMcpTools.h`, `McpProtocol.cpp`, `McpHub.h/.cpp`; tests in `McpServerTests.cpp`, `McpHubTests.cpp`.

**Interfaces, consumes:** `AgentApps`. **Produces:**

```cpp
virtual void clientConnected (const std::string& clientName) {} // IMcpTools: on initialize, MCP worker
McpHub (settings, secret, std::shared_ptr<AgentApps> agentApps = std::make_shared<AgentApps>());
AgentApps& getApps() noexcept;                                  // McpHub
std::string testEndpoint (agent::IHttpClient&, int port, const std::string& token); // McpHub.h, free; waits
```

- `McpHub::shared()` gives `AgentApps` a `SystemCommandRunner`. `renewToken()` calls `forget()` when it went well.
- `testEndpoint` posts `tools/call` for `list_instances` to the real address and answers `Works: Bass, Lead`. Else: status 0,
  `SYNOMBIE is not answering. Turn it off and on again.`; 401, `The connection's token is out of date. Connect the app again.`;
  anything else, `Something else answers at SYNOMBIE's address. Close other DAWs and try again.`

- [ ] **Step 1: Write the failing tests:** `initialize` with `clientInfo.name` `claude-code` makes that app `connected`; with no
  `clientInfo`, or a name that is not text, it answers as before and nothing changes; `renewToken` puts it back to `found`;
  `testEndpoint` against a real hub with two named instances says `Works: ` and both names; with a wrong token and with
  the server stopped, their sentences.
- [ ] **Step 2: Run** `ctest --preset release -R mcp`; expect the new ones to FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run again;** expect PASS.
- [ ] **Step 5: Commit** `Show when an AI app has reached SYNOMBIE, and test the connection (MCP-05)`.

### Task 4: The panel

**Files:** modify `McpPanel.h/.cpp`; tests: a new `tests/ui/McpPanelTests.cpp`, and the token test in `SynthEditorTests.cpp`,
which read the lines that go away.

**Interfaces, consumes:** tasks 1 to 3. **Produces** component ids: `toggle`, `newToken`, `status`; per app, with `claudeCode` or
`antigravity` in front: `State`, `Connect`, `Test`, `Copy`. `claudeCodeLine` and `antigravityLine` go.

| State | Text | Buttons |
|---|---|---|
| `looking` | Looking... | - |
| `notFound` | Not found on this computer | Copy |
| `found` | Found on this computer | Connect, Copy |
| asked | Add SYNOMBIE to Antigravity? | Yes, add it |
| `working` | Connecting... | - |
| `setUp` | Added. Open a new chat in Antigravity. | Test, Copy |
| `connected` | Connected | Test, Copy |

- Under the rows, `status` shows a problem if there is one; after connecting: `Try asking: "Make a dark reese bass in
  SYNOMBIE." If the app does not know SYNOMBIE, restart it.`
- `reopen()` forgets a half-asked question and calls `look`, with a URL only when the server runs.
- Confirming calls `switchOn (true)`. If the port is not `firstPort`: no command, and `Another DAW already uses SYNOMBIE's
  address. Close SYNOMBIE there, then connect again.`; switch MCP off again if this press switched it on.
- Copy switches nothing on. With MCP off it says `Turn SYNOMBIE's connection on first.`
- Copy, then: `Copied. It holds a private code: paste it into a terminal only.`
- Test runs `testEndpoint` on `AgentApps`' worker, never the message thread, since `list_instances` waits for that thread.
  Add `void test (std::function<std::string()> job)` and `std::string testResult() const` to `AgentApps`.
- The word "MCP" stands in no text but the New token tooltip. The title is "Connect your AI app"; `toggle` reads
  "Turn on" or "Turn off".

- [ ] **Step 1: Write the failing tests**, with a hub on a fake runner: each row of the table; opening the panel runs no add
  and starts no server; one press runs nothing, the second runs the add; reopening between them forgets the first; port 47800
  taken by a socket of the test: no command, the sentence, MCP as it was; no component's text, title, tooltip or
  description holds the token, in any state; every child lies inside the panel, and the panel inside the editor, at 60%
  and 150%.
- [ ] **Step 2: Run** `ctest --preset release -R ui`; expect the new ones to FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run again;** expect PASS. Open the Standalone and look at the panel.
- [ ] **Step 5: Commit** `Connect Claude Code and Antigravity with a button (MCP-05)`.

### Task 5: Documents, then the real apps

**Files:** `README.md`, `docs/design/RDD.md` (MCP-05), `docs/design/TDD.md` ("Connect panel"), `docs/design/RUNBOOK.md` (agent
lines), `docs/ARCHITECTURE.md` (the `engine` row), `docs/ROADMAP.md` (M3), `.agents/STATE.md`.

- [ ] **Step 1:** Update them in present tense; the corrected lines stand in the runbook only.
- [ ] **Step 2:** `bash scripts/verify.sh`; expect it to pass. Install the VST3 as `AGENTS.md` says.
- [ ] **Step 3, with the user:** in the DAW, connect Antigravity and ask it for a sound; then Connect for Claude Code with its entry
  already there. Note the client name Antigravity sends and whether it needed a restart; correct `appCalled` and the texts.
- [ ] **Step 4:** Commit, show the diff, and open the PR once the user says so. CI then runs the process tests on macOS and
  Linux.

Windows stays unproven until someone with both apps there tries it: Copy is the way through until then.
