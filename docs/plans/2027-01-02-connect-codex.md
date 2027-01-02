# Connect Codex Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Codex has a row in the Connect panel that works like those of Claude Code and Antigravity (MCP-05).

**Architecture:** Codex cannot store a header, so its token and name travel in the endpoint's address. `net/McpProtocol` writes
and reads that address (pure), and `net::McpServer` accepts it. `engine/AgentCommands` gets a third app;
`engine::AgentApps`, `McpHub` and `ui::McpPanel` already loop over `agentApps` and need little more than room for a row.

**Tech Stack:** C++20, JUCE 9, Catch2.

**Spec:** [2027-01-02-connect-codex-design.md](2027-01-02-connect-codex-design.md)

## Global Constraints

- Branch `feat/connect-codex`, cut from `main`; one PR. Show the diff before each commit; push only when asked. No AI attribution.
- The address is exactly `<url>?token=<token>&app=codex`, the token percent-encoded. The other two apps' commands do not change.
- `Host` and `Origin` are checked before the token. With an `Authorization` header, only that header counts.
- The token appears in no log, label, tooltip or error: only in the command, on the clipboard and in the app's own settings.
- No test runs a real `codex` or touches `~/.codex`: `FakeCommandRunner` only.
- No user-visible text says "MCP", except the New token tooltip, as now.
- Warnings are errors; `bash scripts/format.sh` before each commit.
- Build: `cmake --build --preset release`. Run a group:
  `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests "[agents]"`.

## Review Focus

1. The copied line holds `?` and `&`, which a shell would act on: the address is in quotes (task 2).
2. Codex's own probes while it is being added must not turn the row to `Connected` (task 1).
3. A wrong `Authorization` header with the right token in the address is refused (task 1).
4. A token that the user set may hold `&`, `%`, `+` or a space: it arrives unchanged (task 1).
5. After New token, an open Codex gets 401 and the row says `Connection expired. Connect again`, though Codex still lists the
   address (task 3).

---

### Task 1: The server takes the token and the app's name from the address

**Files:**
- Modify: `src/net/include/synombie/net/McpProtocol.h`, `src/net/McpProtocol.cpp`, `src/net/McpServer.cpp` (`serve`)
- Test: `tests/integration/McpServerTests.cpp`

**Interfaces:**
- Produces, in `synombie::net`:
  - `std::string addressWith (const std::string& url, std::string_view token, std::string_view app);`
  - `struct McpTarget { std::string path, token, app; };`
  - `McpTarget readTarget (std::string_view target);` (the request line's target; absent parts are empty)

- [ ] **Step 1: Write the failing tests**

```cpp
TEST_CASE ("the address carries a token and an app's name unchanged (MCP-05)", "[mcp]")
{
    const std::string url = "http://127.0.0.1:47800/mcp";
    CHECK (net::addressWith (url, "abc123", "codex") == url + "?token=abc123&app=codex");

    const std::string odd = "a&b=c%d+e f?#\xc3\xa9";
    const auto address = net::addressWith (url, odd, "codex");
    CHECK (address.find_first_of (" #") == std::string::npos);
    const auto read = net::readTarget (address.substr (address.find ("/mcp")));
    CHECK (read.path == "/mcp");
    CHECK (read.token == odd);
    CHECK (read.app == "codex");

    CHECK (net::readTarget ("/mcp").path == "/mcp");
    CHECK (net::readTarget ("/mcp").token.empty());
    CHECK (net::readTarget ("/mcp?mytoken=x&app").token.empty());
    CHECK (net::readTarget ("/mcp?token=a&token=b").token == "a"); // the first
    CHECK (net::readTarget ("/mcp?token=a%4").token == "a%4");     // not an escape: as it stands
}

TEST_CASE ("an app that can send no header is let in by its address (MCP-05, NFR-07)", "[mcp][net]")
{
    FakeTools tools;
    net::McpServer server (tools, "0.1.0");
    storage::McpToken secret;
    REQUIRE (secret.prepare().empty());
    REQUIRE (server.start ([&secret] { return secret.current(); }, testFirstPort, testLastPort));
    const auto port = server.getPort();
    const auto token = secret.current();
    const auto ask = [port] (const std::string& method, const std::string& target, const std::string& headers = {})
    {
        return sendRaw (port, method + " " + target + " HTTP/1.1\r\nHost: 127.0.0.1\r\n" + headers,
                        method == "POST" ? rpc ("tools/list") : std::string());
    };
    const auto right = "/mcp?token=" + token + "&app=codex";

    // What Codex sends while it is being added: nobody is at work yet
    CHECK_THAT (ask ("GET", right), ContainsSubstring ("HTTP/1.1 405"));
    CHECK_THAT (ask ("GET", "/.well-known/oauth-protected-resource/mcp"), ContainsSubstring ("HTTP/1.1 401"));
    CHECK_THAT (ask ("POST", "/mcp?token=wrong&app=codex"), ContainsSubstring ("HTTP/1.1 401"));
    CHECK_THAT (ask ("POST", "/mcp?token=&app=codex"), ContainsSubstring ("HTTP/1.1 401"));
    CHECK_THAT (ask ("POST", right, "Authorization: Bearer wrong\r\n"), ContainsSubstring ("HTTP/1.1 401"));
    CHECK_THAT (ask ("POST", right, "Origin: https://evil.example\r\n"), ContainsSubstring ("HTTP/1.1 403"));
    CHECK_THAT (ask ("POST", "/other?token=" + token), ContainsSubstring ("HTTP/1.1 404"));
    CHECK (tools.clients.empty());

    CHECK_THAT (ask ("POST", right), ContainsSubstring ("HTTP/1.1 200"));
    CHECK (tools.clients == std::vector<std::string> { "codex" });

    REQUIRE (secret.renew().empty());
    CHECK_THAT (ask ("POST", right), ContainsSubstring ("HTTP/1.1 401"));
}
```

- [ ] **Step 2: Build.** Expected: it fails to compile, `addressWith` and `readTarget` are not declared.
- [ ] **Step 3: Implement the two functions** in `McpProtocol.cpp`. Encode every byte except `A-Z a-z 0-9 - . _ ~` as `%XX`.
  Decode only `%` with two hex digits; leave `+` as it is.
- [ ] **Step 4: Use them in `McpServer::serve`.** Read the target once, after the `Origin` check. The given token is the `Bearer`
  value if there is an `Authorization` header, otherwise the target's. Compare with `sameSecret`; an empty expected token
  still refuses everybody. Compare `path` with `/mcp`. After the method check, `clientConnected` gets the `X-Synombie-App` header
  or, without one, the target's `app` unless it is empty.
- [ ] **Step 5: Build and run `"[mcp]"`.** Expected: all pass, the NFR-07 test unchanged among them.
- [ ] **Step 6: Commit** `Let an app that can send no header in by its address (MCP-05, NFR-07)`

### Task 2: Codex among the AI apps

**Files:**
- Modify: `src/engine/include/synombie/engine/AgentCommands.h`, `src/engine/AgentCommands.cpp`, `src/ui/McpPanel.cpp` (ids),
  `src/ui/include/synombie/ui/McpPanel.h` (height), `tests/fakes/FakeCommandRunner.h`
- Test: `tests/integration/AgentAppsTests.cpp`; `tests/ui/McpPanelTests.cpp` if step 6 needs it

**Interfaces:**
- Consumes: `net::addressWith` (task 1)
- Produces: `AgentApp::codex`, last in the enum and in `agentApps`; in `FakeCommandRunner::State`, `bool hasCodex = true` and
  `engine::SignIn codexSignIn = engine::SignIn::yes`, the program being `/fake/codex`; component ids `codexName`, `codexState`,
  `codexFirst`, `codexSecond`, `codexCopy`

- [ ] **Step 1: Write the failing tests,** each line in the test case that has the same check for the other apps:

```cpp
const auto codex = AgentApp::codex;
const auto address = url + "?token=T&app=codex";

// its own command
CHECK (addCommand (codex, "/x", url, "T") == Command { "/x", "mcp", "add", "synombie", "--url", address });
CHECK_FALSE (removeCommand (codex, "/x").has_value()); // adding replaces the old one
CHECK (lookCommand (codex, "/x") == Command { "/x", "mcp", "get", "synombie" });

// set up only for this address, and only when switched on
const auto entry = [] (const std::string& at, const std::string& on)
{ return "synombie\n  enabled: " + on + "\n  transport: streamable_http\n  url: " + at + "\n"; };
CHECK (isSetUp (codex, 0, entry (address, "true"), url, true));
CHECK (isSetUp (codex, 0, entry (address, "true"), url, false));
CHECK_FALSE (isSetUp (codex, 0, entry (address, "false"), url, true));
CHECK_FALSE (isSetUp (codex, 0, "synombie (disabled)\n", url, true));
CHECK_FALSE (isSetUp (codex, 0, entry ("http://127.0.0.1:47801/mcp?token=T&app=codex", "true"), url, true));
CHECK_FALSE (isSetUp (codex, 0, entry (url, "true"), url, true)); // by hand, without the token in it
CHECK_FALSE (isSetUp (codex, 1, "Error: No MCP server named 'synombie' found.", url, true));

// sign-in
CHECK (signInCheckCommand (codex, "/x") == Command { "/x", "login", "status" });
CHECK (signInCommand (codex, "/x") == Command { "/x", "login" });
CHECK (signInFrom (codex, 0, "Logged in using ChatGPT") == SignIn::yes);
CHECK (signInFrom (codex, 1, "Not logged in") == SignIn::no);
CHECK (signInFrom (codex, 1, "Error: failed to load bootstrap configuration") == SignIn::unknown);
CHECK (signInFrom (codex, 2, "error: unrecognized subcommand 'status'") == SignIn::unknown);

// the line to copy: a shell would act on ? and &
CHECK (lineToCopy (codex, "/x", Platform::macOS, url, "T") == "/x mcp add synombie --url \"" + address + "\"");
CHECK_THAT (lineToCopy (codex, {}, Platform::other, url, "T"), StartsWith ("codex mcp add"));

// its name; in place of the check that "codex" is nobody, which takes "cursor" instead
CHECK (appCalled ("codex") == codex);
CHECK (appCalled ("codex-mcp-client") == codex);
CHECK_FALSE (appCalled ("cursor").has_value());

// where it is
CHECK (programsFor (codex, Platform::macOS).front() == "/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex");
```

  In the same file: `heardFrom ("codex"); // not one of these` becomes `"cursor"`; `Connecting` also waits for `codex`; the test
  "looking for the apps changes nothing in them" expects `lookCommand (codex, "/fake/codex")` as the third command.

- [ ] **Step 2: Build.** Expected: it fails to compile, `codex` is no member of `AgentApp`.
- [ ] **Step 3: Implement in `AgentCommands`.** Replace each two-way choice by app with a `switch` that has no `default`, so that the
  compiler names every place a fourth app needs. The values that the tests do not give:
  - `nameOf`: `Codex`. `pageOf`: `https://openai.com/codex`. `lineToCopy` without a program: `codex`.
  - `isSetUp`: exit 0, `enabled: true`, and the address followed by `?token=`.
  - `signInFrom`: exit 0 is yes; exit 1 with `Not logged in` is no; the rest unknown.
  - `word()` puts quotes around a text with a space, `?` or `&`.
  - `programsFor`, in this order:

| Platform | Paths |
|---|---|
| macOS | `/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex`, `~/.vscode/extensions/*/bin/macos-aarch64/codex`, `~/.vscode/extensions/*/bin/macos-x86_64/codex`, `~/.local/bin/codex`, `/opt/homebrew/bin/codex`, `/usr/local/bin/codex` |
| Windows (a guess) | `~/.vscode/extensions/*/bin/windows-x86_64/codex.exe`, `~/.local/bin/codex.exe` |
| other (a guess) | `~/.vscode/extensions/*/bin/linux-x86_64/codex`, `~/.local/bin/codex`, `/usr/local/bin/codex`, `/usr/bin/codex` |

- [ ] **Step 4: Teach the fake.** `find` tells the app by `claude` or `codex` in the first path, otherwise Antigravity. Codex's sign-in
  answers are those of step 1; the signed-in one also holds `email`, as the others' do.
- [ ] **Step 5: Give the panel the row.** In `McpPanel.cpp` the id prefix comes from a `switch`: `claudeCode`, `antigravity`, `codex`. In
  `McpPanel.h` `preferredHeight` is 244, and the comments name three apps.
- [ ] **Step 6: Build and run `"[agents]"`, then `"[connect]"`.** Expected: both pass. If a `[connect]` test
  fails because it lists every app or command, add Codex to its list now and keep what it checks.
- [ ] **Step 7: Commit** `Know Codex as an AI app to connect (MCP-05)`

### Task 3: The panel with three apps

**Files:**
- Test: `tests/ui/McpPanelTests.cpp`
- Modify: `src/ui/McpPanel.cpp` only if a test shows a fault

**Interfaces:**
- Consumes: the fake's `hasCodex` and `codexSignIn`, and the `codex...` ids (task 2)

- [ ] **Step 1: Write the tests**

```cpp
TEST_CASE ("Codex is connected like the others, its token in the address (MCP-05, NFR-07)", "[ui][mcp][connect]")
{
    Panel p;
    CHECK (p.text ("codexState") == "Ready. Press Connect");
    p.button ("codexFirst").onClick();
    CHECK (p.text ("codexState") == "Add SYNOMBIE to Codex?");
    CHECK (p.changes().empty());
    p.button ("codexFirst").onClick();
    p.settle();
    if (! p.hub->hasUsualPort())
        SKIP ("the port was taken meanwhile");
    const auto url = engine::endpointUrl (p.port);
    const auto token = p.hub->getToken();
    CHECK (p.changes() == std::vector<engine::Command> { engine::addCommand (AgentApp::codex, "/fake/codex", url, token) });
    CHECK (p.text ("codexState") == "Almost done. Open a new chat in Codex and ask for a sound");

    p.hub->clientConnected ("codex");
    p.panel.refresh();
    CHECK (p.text ("codexState") == "Connected");
    p.button ("codexCopy").onClick();
    CHECK (p.copied.contains (juce::String (token)));
    CHECK_FALSE (allText (p.panel).contains (juce::String (token)));

    // A new token: Codex still lists the address, with the old one
    p.hub->renewToken();
    p.runner->answers = { {}, {}, { true, false, 0, "synombie\n  enabled: true\n  url: " + url + "?token=old&app=codex\n" } };
    p.open();
    CHECK (p.text ("codexState") == "Connection expired. Connect again");
}
```

- [ ] **Step 2: Extend an existing test.** In "fits at every size": set `hasCodex` and `codexSignIn` wherever the other two are set, add
  `"codex"` to the client names and `"codexState"` to the measured labels.
- [ ] **Step 3: Build and run `"[connect]"`, then `"[ui]"`.** Expected: all pass, at 60, 100 and 150% too. If a Copy button overlaps New
  token, lower `copyWidth`; do not shorten the words.
- [ ] **Step 4: Commit** `Show Codex in the Connect panel (MCP-05)`

### Task 4: Documents, the full check, and a real Codex

**Files:**
- Modify: `README.md`, `docs/ROADMAP.md`, `docs/design/RDD.md`, `docs/design/TDD.md`, `docs/design/PLAN.md`, `docs/design/RUNBOOK.md`,
  `docs/plans/2026-12-28-mcp-for-agents.md`; `docs/design/TEST-PLAN.md` and `.agents/STATE.md` last

- [ ] **Step 1: Correct each statement where it lives**
  - RDD MCP-05: three apps with a button; drop "Codex gets an entry to copy". NFR-07: the token comes in a header, or in the
    address from an app that can send none.
  - TDD "Connect panel": Codex, and why its token and name are in the address, linking to the design.
  - RUNBOOK: Codex's command as in the design, in quotes, with `codex login status; codex login`; drop "still to be tried with a
    real Codex" only after step 4.
  - PLAN line 92: three apps, ticked. ROADMAP: an item under M3 that links to this plan.
  - `2026-12-28-mcp-for-agents.md`: where it plans a block for `config.toml`, say that Connect does it since 2027-01-02.
  - README: "Claude Code, Codex or Antigravity".
  - STATE "Known issues": the working documents lack this change to MCP-05 and NFR-07 too.
- [ ] **Step 2: Run** `bash scripts/verify.sh`. Expected: exit 0.
- [ ] **Step 3: Commit** `Describe connecting Codex (MCP-05)`, then install the VST3 as AGENTS.md says.
- [ ] **Step 4: With the user, in FL Studio on the Mac.** The real `~/.codex/config.toml` changes here, by the user's own press of Connect.
  Note each answer in the design's "Unknown until tried":
  1. The row finds Codex and says `Ready. Press Connect`. `Get` is not seen here, so open `https://openai.com/codex` once by hand.
  2. Connect, then a new chat in ChatGPT.app's Codex: "Make a dark reese bass in SYNOMBIE." Does it need a restart? Does the row
     turn to `Connected`?
  3. The same by Copy, in a terminal.
  4. New token: Codex is refused, the row says so, and Connect again repairs it.
  5. Sign-in only if the user wants to sign out for it.
- [ ] **Step 5: Fill in** Codex's row in `TEST-PLAN.md` with what was seen, and commit. Windows stays "not tried".
