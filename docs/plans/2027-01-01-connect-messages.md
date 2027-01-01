# Connect Messages Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In the Connect panel each app has one line that says how things stand, sign-in included, and a button for the
next step (MCP-05).

**Architecture:** `engine/AgentCommands` gets the sign-in commands and reads their answers (pure). `engine::AgentApps` keeps
each app's sign-in beside its state, and signs in on a second worker. A pure function in `ui` turns that status into the
line, the dot and the buttons; `ui::McpPanel` only draws it and acts on presses.

**Tech Stack:** C++20, JUCE 9, nlohmann/json, Catch2.

**Spec:** [2027-01-01-connect-messages-design.md](2027-01-01-connect-messages-design.md). Its table is the exact wording.

## Global Constraints

- Branch `feat/connect-messages`, cut from `main`; one PR. No AI attribution.
- An app's settings change only after the second press. Opening the panel runs only commands that read.
- An app's output is never kept, shown or logged: Claude Code's holds the email address. No test holds a real one.
- No test runs the user's own apps or opens a browser: `FakeCommandRunner`, and a replaced `onOpen`.
- No user-visible text says "MCP", except the New token tooltip, as now.
- Warnings are errors; `bash scripts/format.sh` before each commit. New sources go in the module's `CMakeLists.txt` (both
  lists), new tests in `tests/CMakeLists.txt`.
- Build with `cmake --build --preset release`; run a group with
  `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests "[agents]"`.

## Review Focus

1. The plugin closes while a sign-in waits for the browser: it closes at once (task 2).
2. Someone signed in only in the desktop app is told `Sign-in needed`: they can connect all the same (tasks 3, 4).
3. An old version of an app answers the check with an error: `unknown`, never "signed out" (task 1).
4. The app reaches SYNOMBIE during its sign-in or its check: it ends as `Connected` (task 2).
5. The browser is closed without signing in: Cancel works, and so does a second Sign in (task 2).

---

### Task 1: Sign-in commands and what their answers mean

**Files:** modify `src/engine/include/synombie/engine/AgentCommands.h`, `src/engine/AgentCommands.cpp`; test
`tests/integration/AgentAppsTests.cpp`.

**Interfaces, produces** (namespace `synombie::engine`):

```cpp
enum class SignIn { unknown, no, yes };
Command signInCheckCommand (AgentApp app, const std::string& program); // claude auth status | agy login --status
SignIn signInFrom (AgentApp app, int exitCode, const std::string& output);
Command signInCommand (AgentApp app, const std::string& program);      // claude auth login | agy login
std::string_view pageOf (AgentApp app);                                // where to get it, https
/** With `isOn` false the app cannot have tried the token: then having the address is enough. */
bool isSetUp (AgentApp app, int exitCode, const std::string& output, const std::string& url, bool isOn);
```

- [ ] **Step 1: Trial, with the user told first, since a browser page opens.** Run each sign-in command in an empty
  throwaway home, with `/dev/null` as its input, as `SystemCommandRunner` does. Expected: the page opens and the command
  still runs after 10 s. End it; **do not sign in**, so that no stored sign-in of the user changes. If one ends by itself,
  stop and ask the user: for that app the button could only name what to do inside the app.
- [ ] **Step 2: Write the failing tests.** `signInFrom`:

| App | Exit | Output | Is |
|---|---|---|---|
| Claude Code | 0 | `{"loggedIn": true, "email": "someone@example.com"}` | `yes` |
| Claude Code | 1 | `{"loggedIn": false, "authMethod": "none"}` | `no` |
| Claude Code | 0 | `a warning` + newline + `{"loggedIn": true}` | `yes` |
| Claude Code | 1 | `error: unknown command 'auth'` | `unknown` |
| Claude Code | 0 | `{"loggedIn": "true"}` and `{"loggedIn": tr` | `unknown` |
| Antigravity | 0 | anything | `yes` |
| Antigravity | 1 | `Error: not signed in; run 'agy login' to sign in` | `no` |
| Antigravity | 1 | `Error: no network` | `unknown` |
| Antigravity | 2 | `Usage: agy login [flags]` | `unknown` |

  Also: the four commands exactly; `pageOf` starts with `https://`; `isSetUp` for Claude Code, with `User config` and the
  address but without `Connected`, is false when on and true when off.
- [ ] **Step 3: Run `[agents]`.** Expected: it does not compile, the functions are missing.
- [ ] **Step 4: Implement.** Claude Code's answer: parse from the first `{` to the last `}` with the non-throwing
  `json::parse`; only a boolean `loggedIn` counts. Open both pages in a browser before writing them down.
- [ ] **Step 5: Run `[agents]`.** Expected: PASS.
- [ ] **Step 6: Commit** `Ask an AI app whether anyone is signed in (MCP-05)`.

### Task 2: Know and change the sign-in

**Files:** modify `AgentApps.h/.cpp`, `McpHub.h/.cpp`, `ICommandRunner.h` (its comment: now called on two threads at once),
`tests/fakes/FakeCommandRunner.h`; test `tests/integration/AgentAppsTests.cpp`.

**Interfaces, produces:**

```cpp
struct AgentApps::Status { State state; std::string problem;
                           SignIn signIn = SignIn::unknown;
                           bool signingIn = false;   // its sign-in command runs
                           bool expired = false; };  // it was set up, and there is a new token since
void AgentApps::look (const std::string& url, bool isOn);
void AgentApps::signIn (AgentApp app); // nothing when not found, being connected, or while any sign-in runs
void AgentApps::cancelSignIn();
```

**Decisions:**
- `look` runs the sign-in check, then `lookCommand`. `McpHub::lookForApps` always passes an address: the server's while it
  runs, else the usual port's, so that an app set up earlier is known with the endpoint off.
- Sign-in has an `IoWorker` and a stop flag of its own; the destructor sets both flags. Limit: 5 minutes. When the command
  ends, for whatever reason, the check runs again and decides. Not `yes`, and not cancelled: `problem` is
  `Sign-in did not finish. Try again, or sign in inside <name>.` Cancelled: no problem text.
- Set fields of `Status` one by one: the present `a.status = { ... }` would wipe the sign-in.
- `expired` is set by `forget()` for an app that was `setUp` or `connected`, and when a connection ends with an old token.
  `connect` and `heardFrom` clear it.
- The fake answers sign-in commands from fields of their own (`claudeSignIn`, `antigravitySignIn`, both signed in by
  default, and `signInHangs`) and lists them in `signInCommands`, so that `answers` and `commands()` keep their meaning.

- [ ] **Step 1: Write the failing tests** `[agents]`:
  - after `look`, each of the three sign-in answers is in `status().signIn`; no command that changes anything ran
  - signing in: `signingIn` while it runs; then `signIn == yes` and no problem
  - it ends and nobody is signed in: the sentence above; a second `signIn` runs the command again
  - `cancelSignIn` ends it within 1 s, without a problem text
  - while one app signs in, `connect` for the other ends as `setUp`, and `test` answers
  - the destructor returns within 1 s while a sign-in hangs
  - `heardFrom` during a sign-in: `connected` when it ends
  - `forget`: `expired` for an app that was set up, not for one only found; `connect` clears it
  - with `isOn` false, an app that lists the address is `setUp`
  - no `problem` ever holds the text of the command's output (`someone@example.com` in the fake's answer)
- [ ] **Step 2: Run `[agents]`.** Expected: it does not compile.
- [ ] **Step 3: Implement,** and adapt older tests that compare a whole `Status` or expect no command from `look`.
- [ ] **Step 4: Run `[agents]` and `[connect]`.** Expected: PASS. Panel tests that only expected no command on opening now
  check that none of them is an `add` or `remove`.
- [ ] **Step 5: Run the same under `tsan`** (two workers are new): `cmake --build --preset tsan`, then its test binary with
  `"[agents]"`. Expected: PASS, no report. `build/tsan` may have to be configured first.
- [ ] **Step 6: Commit** `Sign in to an AI app from SYNOMBIE (MCP-05)`.

### Task 3: One line and its buttons, as a pure function

**Files:** create `src/ui/include/synombie/ui/AgentRow.h`, `src/ui/AgentRow.cpp`, `tests/ui/AgentRowTests.cpp`, tag
`[ui][connect]`.

**Interfaces, produces** (namespace `synombie::ui`):

```cpp
enum class Tone { idle, next, attention, good, bad }; // grey, blue, yellow, green, red
enum class RowAction { none, get, checkAgain, signIn, cancelSignIn, connect, test, turnOn };
struct RowButton { RowAction action = RowAction::none; juce::String text; };
struct AgentRow { juce::String line; Tone tone = Tone::idle; RowButton first, second; };

/** @param gotPage  its page was opened from here: the button looks again */
AgentRow rowFor (const juce::String& appName, const engine::AgentApps::Status&, bool isOn, bool gotPage);
```

- [ ] **Step 1: Write the failing test:** one case per line of the design's table, with its exact text, tone and both
  buttons. Then the order where two fit:
  - connected, sign-in `no` -> `Connected`
  - set up, sign-in `no` -> `Sign-in needed`
  - set up, endpoint off, sign-in `no` -> `SYNOMBIE is turned off`
  - expired, endpoint off -> `Connection expired. Connect again`
  - a problem from connecting, sign-in `no` -> `Sign-in needed`
  - `notFound` with `gotPage` -> `Not installed`, button `Check again`
- [ ] **Step 2: Run `[connect]`.** Expected: it does not compile.
- [ ] **Step 3: Implement** the table from top to bottom. `Could not connect` is `found` with a problem.
- [ ] **Step 4: Run `[connect]`.** Expected: PASS.
- [ ] **Step 5: Commit** `Say in one line how each AI app stands (MCP-05)`.

### Task 4: The panel

**Files:** modify `src/ui/include/synombie/ui/McpPanel.h`, `src/ui/McpPanel.cpp`; test `tests/ui/McpPanelTests.cpp`.

**Interfaces, consumes:** `rowFor` (task 3), `signIn` and `cancelSignIn` (task 2), `pageOf` (task 1).
**Produces:** `std::function<void (const juce::URL&)> McpPanel::onOpen`, the system's browser unless a test sets another.

**Decisions:**
- Component ids stay: `<app>Connect` is the first button, `<app>Test` the second. `press (app, RowAction)` does either.
- The question for the second press stays in the panel, for `connect` alone: both buttons can ask it, and the first then
  says `Yes, add it` or `Yes, connect`, while the second is hidden.
- App rows are 40 pixels high with the line wrapped to two; both buttons are 110 wide; the panel is 200 high. The dot is
  painted, 8 pixels wide, left of the line.
- A button's title for screen readers is its text and the app's name, as `Sign in: Claude Code`; the row's line is its
  description.
- The bottom line keeps its job: why connecting or signing in failed, what Test found, what to ask for.

- [ ] **Step 1: Write the failing tests** `[ui][mcp][connect]`:
  - signed out: `Sign-in needed`, `Sign in` and `Connect anyway`. Sign in, then `Finish signing in in your browser` and
    `Cancel`; when it ends well, `Ready. Press Connect`
  - signed out, `Connect anyway`, `Yes, add it`: the add command runs once
  - `Get Claude Code` passes `pageOf` to `onOpen` once and runs nothing; then `Check again` finds it
  - set up, then off: `SYNOMBIE is turned off`; its `Turn on` turns the endpoint on
  - a new token: `Connection expired. Connect again`
  - the layout test, for every state in the table and all three sizes: nothing overlaps, and each line fits its label in
    two lines without being cut
  - `allText` of the editor never holds the fake's `someone@example.com`
- [ ] **Step 2: Run `[connect]`.** Expected: FAIL on the new texts.
- [ ] **Step 3: Implement,** and change the old texts in the older tests to the design's.
- [ ] **Step 4: Run `[connect]`, then the whole binary.** Expected: PASS.
- [ ] **Step 5: Commit** `Show the next step for each AI app in the Connect panel (MCP-05)`.

### Task 5: Documents, full check, by hand

**Files:** `README.md` (the Connect paragraph), `docs/design/RDD.md` (MCP-05), `docs/design/TDD.md` ("Connect panel"),
`docs/design/AUDIO-THREAD.md` (the App worker row: now two), `docs/design/RUNBOOK.md` (the sign-in commands by hand),
`docs/ROADMAP.md`, `.agents/STATE.md`.

- [ ] **Step 1: Update them,** each fact in its one home. STATE.md: drop what is fixed, add what is untried.
- [ ] **Step 2: Run** `bash scripts/verify.sh`. Expected: all checks passed.
- [ ] **Step 3: One review of the whole branch** by a fresh reviewer, with the design and Review Focus; fix what matters,
  test first, and run `verify.sh` again.
- [ ] **Step 4: Install the VST3,** check that the files match, name the commit.
- [ ] **Step 5: With the user in FL Studio:** the rows at opening, and Turn off and on. Signing out to see
  `Sign-in needed` only if the user wants to: it signs them out of that app everywhere on the Mac.
- [ ] **Step 6: Commit** `Document the Connect panel's messages (MCP-05)`. Push and PR only when the user asks.
