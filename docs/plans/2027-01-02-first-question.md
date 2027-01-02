# View Without a Key and First-Opening Question Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** With no API key the chat's area shows the AI apps (CHT-07), and the first opening asks one question that connects
every app found (MCP-05).

**Architecture:** The rows of `McpPanel` move into `ui::AgentRows`, used by the panel and by the new `ui::AiAppsView`. A new
`ui::ChatArea` takes `ChatPanel`'s place in the editor and shows the chat, the apps or the question, as a pure function decides.
What the user chose and answered is in `storage::UserSettings`.

**Tech Stack:** C++20, JUCE 9, Catch2.

**Spec:** [2027-01-02-first-question-design.md](2027-01-02-first-question-design.md), and part 3 of
[2027-01-01-names-delete-no-key-view-design.md](2027-01-01-names-delete-no-key-view-design.md)

## Global Constraints

- Two PRs: tasks 1 to 4 on `feat/no-key-view`, task 5 on `feat/first-question`, cut from `main` once the first is merged. Show the
  diff before each commit; push only when asked. No AI attribution.
- No app's settings change before a yes: in the rows the second press, in the question the one Connect.
- No test touches the user's apps, clipboard, keychain or settings: `FakeCommandRunner`, `FakeKeyStore`, `onCopy`, a free port.
- Looking for a key uses `KeyRing::check()` only, which never makes macOS ask for a password.
- No user-visible text says "MCP" or "token", except the New token button and its tooltip, as now.
- All logic is on the message thread; nothing here touches the audio thread.
- Warnings are errors; `bash scripts/format.sh` before each commit. New sources go in both lists of `src/ui/CMakeLists.txt`, new
  tests in `tests/CMakeLists.txt`.
- Build: `cmake --build --preset release`. Run a group:
  `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests "[connect]"`.

## Review Focus

1. Two windows open: the second one's look sets the apps to `looking` again; the question in the first must not blink (task 5).
2. The question must not replace a chat in which the user is typing (task 5).
3. A key saved or removed in another window while this one shows the apps: the area follows (task 4).
4. An app that is found but signed out is connected by the question too, and its row then offers `Sign in` (task 5).
5. The window closed while apps are being connected: safe, and the commands finish (task 5).

---

### Task 1: The rows become a component of their own

**Files:**
- Create: `src/ui/include/synombie/ui/AgentRows.h`, `src/ui/AgentRows.cpp`
- Modify: `src/ui/include/synombie/ui/McpPanel.h`, `src/ui/McpPanel.cpp`, `src/engine/AgentApps.cpp` (the messages),
  `src/ui/CMakeLists.txt`
- Test: `tests/ui/McpPanelTests.cpp`, `tests/integration/AgentAppsTests.cpp`

**Interfaces:**
- Produces, in `synombie::ui`:

```cpp
class AgentRows : public juce::Component
{
public:
    enum class Layout { wide, narrow }; // the Connect panel's, and the chat column's
    AgentRows (engine::McpHub& hub, Layout layout);
    static int heightFor (Layout layout);
    void refresh();
    void reopen();                    // startAfresh(), forget opened pages, hub.lookForApps()
    void startAfresh();               // forgets what was asked and said
    void say (const juce::String& words);
    juce::String message() const;     // McpPanel::statusText() without its New token question
    std::function<void()> onPress;    // before any row button acts
    std::function<void (const juce::URL&)> onOpen;
};
```

- The children keep their ids: `claudeCodeName`, `claudeCodeState`, `claudeCodeFirst`, `claudeCodeSecond`, and so on.
- `McpPanel` keeps the title, toggle, New token, the Copy buttons and `status`; its `onOpen` is passed on to the rows.

- [ ] **Step 1:** In `McpPanelTests.cpp`, make `Panel::button` and `Panel::text` search all descendants for the id. Run `"[connect]"`:
  PASS, as nothing else has changed.
- [ ] **Step 2: Write the failing tests**

```cpp
TEST_CASE ("the rows fit the chat's column (CHT-07)", "[ui][connect]")
```
  For `Layout::narrow` at width `ModulationPanel::preferredWidth - 12`, over every status in `AgentRowTests.cpp`'s table: no
  two visible children overlap, all lie inside, and each state line fits its label in at most two lines at scale 1.0.

  In `AgentAppsTests.cpp`: after a setup command that fails, one that times out and one that does not start,
  `status (app).problem` does not contain `"below"`, and contains `"Connect panel"`.
- [ ] **Step 3:** Run `"[connect]"`: the build fails, as `AgentRows` is missing.
- [ ] **Step 4:** Move the rows, `press`, `connect`, `showRow`, the dots, `asked`, `last`, `waitsForSignIn`, `showsTest` and `note` into
  `AgentRows`. Wide layout: as now. Narrow: 52 px a row, 8 apart; the name (18) over the state line (34) on the left, the two
  buttons (110 x 24) under each other on the right. `RowAction::turnOn` switches the hub on and looks again.
  Replace "Copy the line below into a terminal" in every `AgentApps.cpp` message with "Copy its line from the Connect panel
  into a terminal", keeping each sentence's ending, and "or copy the line below" with "or copy its line from the Connect panel".
- [ ] **Step 5:** Run `"[connect]"` and `"[agents]"`: PASS, with no other assertion of `McpPanelTests.cpp` changed but that wording.
- [ ] **Step 6:** Commit: `Move the AI apps' rows into a component of their own`.

### Task 2: The choice of view is remembered

**Files:**
- Modify: `src/storage/include/synombie/storage/UserSettings.h`, `src/storage/UserSettings.cpp`
- Test: `tests/integration/ChatSwitchTests.cpp`

**Interfaces:**
- Produces, in `synombie::storage`: `enum class ChatView { automatic, apps, chat };` and on `UserSettings`
  `ChatView getChatView() const noexcept; bool setChatView (ChatView view);`
- In `settings.json`: `"chatView": "apps"` or `"chat"`; absent or anything else is `automatic`.

- [ ] **Step 1: Write the failing test** `"the choice between the chat and the AI apps is remembered (CHT-07)"`, `[storage][chat]`, on a
  temporary file: new settings give `automatic`; after `setChatView (apps)` a second object on the file gives `apps`, and `chat`
  likewise; `"chatView": 7` and `"chatView": "x"` give `automatic`; the file's `"chat": false` is still there after the write.
- [ ] **Step 2:** Run it: the build fails. **Step 3:** Implement, as `setChatOn` does. **Step 4:** Run `"[storage]"`: PASS.
- [ ] **Step 5:** Commit: `Remember whether the chat or the AI apps are shown`.

### Task 3: The view of the AI apps

**Files:**
- Create: `src/ui/include/synombie/ui/AiAppsView.h`, `src/ui/AiAppsView.cpp`
- Test: `tests/ui/AiAppsViewTests.cpp` (new)

**Interfaces:**
- Consumes: `AgentRows` (task 1).
- Produces:

```cpp
class AiAppsView : public juce::Component // as large as ChatPanel
{
public:
    explicit AiAppsView (engine::McpHub& hub);
    void refresh();
    void reopen(); // looks for the apps
    AgentRows& getRows() noexcept;
    std::function<void()> onSave, onLibrary, onUseChat;
    std::function<void (const juce::String&)> onCopy; // the clipboard, unless a test sets another
};
```

- Ids and exact words: title `Make sounds with your AI app`; `appsStatus` (the rows' `message()`, two lines); `example`:
  `Open your AI app and describe your sound there.`, a new line, `Example: "Make a dark reese bass in SYNOMBIE"`; `copyExample`: `Copy`; `appsSave`: `Save this sound`; `appsLibrary`:
  `Library`; `useChat`: `Use the built-in chat (needs an API key)`.

- [ ] **Step 1: Write the failing tests**
  - `"the AI apps' view offers the next step and a first sound (CHT-07)"`: with the fake runner, `reopen()` and settling give
    `claudeCodeState == "Ready. Press Connect"` and run no `add`; one press of `claudeCodeFirst` runs none, the second runs one;
    `copyExample` hands `onCopy` exactly `Make a dark reese bass in SYNOMBIE`; the three other buttons call their callbacks once.
  - `"the AI apps' view fits the chat's place (CHT-07)"`: at `ModulationPanel::preferredWidth` x `ChatPanel::preferredHeight` nothing
    overlaps or sticks out, and no text contains `MCP` or `token`.
- [ ] **Step 2:** Run `"[connect]"`: the build fails. **Step 3:** Implement. **Step 4:** Run it: PASS.
- [ ] **Step 5:** Commit: `Add a view of the AI apps for the chat's place`.

### Task 4: The chat's area shows the chat or the apps

**Files:**
- Create: `src/ui/include/synombie/ui/ChatArea.h`, `src/ui/ChatArea.cpp`
- Modify: `src/ui/include/synombie/ui/ChatPanel.h`, `src/ui/ChatPanel.cpp`, `src/ui/include/synombie/ui/SynthEditor.h`, `src/ui/SynthEditor.cpp`
- Test: `tests/ui/ChatAreaTests.cpp` (new), `tests/ui/ChatPanelTests.cpp`, `tests/ui/SynthEditorTests.cpp`
- Docs: `docs/design/RDD.md` (CHT-07), `docs/ROADMAP.md`, `.agents/STATE.md`

**Interfaces:**
- Consumes: `UserSettings::getChatView/setChatView`, `AiAppsView`.
- Produces:

```cpp
enum class Shows { nothingYet, apps, chat };
enum class KeyKnown { unknown, none, some };
struct AreaFacts
{
    std::optional<storage::ChatView> pressedHere; // in this window, since it opened
    bool hasConversation = false;
    storage::ChatView chosen = storage::ChatView::automatic;
    KeyKnown key = KeyKnown::unknown;
};
Shows whatToShow (const AreaFacts& facts);
KeyKnown anyKey (const std::vector<engine::ProviderChoice>& choices, const engine::KeyRing& keys);

class ChatArea : public juce::Component
{
public:
    explicit ChatArea (engine::SynthProcessor& processor,
                       std::vector<engine::ProviderChoice> choices = engine::providerChoices());
    void refresh(); // the editor's timer calls it
    ChatPanel& getChatPanel() noexcept;
    AiAppsView& getAppsView() noexcept;
    std::function<void (const juce::String&)> onMessage; // for the header's line
};
```

- `ChatPanel` gets `std::function<void()> onUseApps`, and a button with id `useApps`, `Use an AI app instead`, shown while the provider's
  settings are open and disabled while `chat.isBusy()` or `chat.isUndecided()`.
- Order in `whatToShow`: `pressedHere`, then a conversation (chat), then `chosen`, then a key (`some`: chat, `unknown`:
  `nothingYet`, `none`: apps).
- `anyKey`: `some` if any choice has `keyIsSet` or a saved key; else `unknown` if any that needs a key is still unknown; else `none`.

- [ ] **Step 1: Write the failing tests** in `ChatAreaTests.cpp`, tag `[ui][chat][connect]`:
  - `"what the chat's area shows (CHT-07)"`: a table over `whatToShow`, one line for each case of the spec's table, and these two:
    a conversation with `chosen == apps` shows the chat; the same with `pressedHere == apps` shows the apps.
  - `"a local model is no key (CHT-07)"`: `anyKey` with only Ollama's choice and an empty `KeyRing` is `none`; with a `FakeKeyStore`
    holding any one provider's key it becomes `some` after `check()`, and the store's `reads` stays 0.
  - `"the area follows a key saved elsewhere (CHT-07)"`: choices with `keyIsSet` false and an empty store show the apps; after
    `keys.save ("openrouter", "k")` on the shared ring the chat shows, and after `remove` the apps again.
  - `"the two links switch the view and are remembered (CHT-07)"`: `useChat` gives the chat and `getChatView() == chat`; `useApps` gives
    the apps and `apps`; a second editor on the same settings opens on that one.
  - `"the apps are looked for once each time the view appears (CHT-07)"`: 20 calls of `refresh()` run each app's look command once.
  - `"Save and Library in the apps' view do what the header's do (CHT-07)"`: `appsSave` opens the editor's `SavePanel`.
- [ ] **Step 2:** Run `"[connect]"`: the build fails.
- [ ] **Step 3:** Implement. The constructor calls `check()` for every choice that needs a key. In `SynthEditor`, `chatArea` takes
  `chatPanel`'s place in the layout, the visibility and `followChatSwitch()`; `getChatPanel()` returns the area's.
  `appsLibrary` calls `libraryButton.onClick`. With the chat switched off the area looks for nothing, and both it and the
  `ChatPanel` in it are set invisible, which the tests of CHT-06 check.
- [ ] **Step 4:** Existing editor tests that expect the chat call `setChatView (storage::ChatView::chat)` on their settings first. Change nothing
  else in them. Run `"[ui]"`: PASS.
- [ ] **Step 5:** RDD: CHT-07 after CHT-06, with the spec's cases. Tick the roadmap's item; `STATE.md` lists CHT-07 among what the working
  documents lack. Run `bash scripts/verify.sh`: PASS.
- [ ] **Step 6:** Commit: `Show the AI apps in the chat's place when there is no key (CHT-07)`. Install the release VST3 and compare the files.
- [ ] **Step 7, with the user in FL Studio:** is it clear what to press? Do both links work, and does macOS ask for no password?

### Task 5: The question at the first opening (second PR)

**Files:**
- Create: `src/ui/include/synombie/ui/ConnectQuestion.h`, `src/ui/ConnectQuestion.cpp`
- Modify: `ChatArea`, `ChatPanel` (`bool isInUse() const`), `UserSettings`, `docs/design/RDD.md` (MCP-05), `docs/ROADMAP.md`, `.agents/STATE.md`
- Test: `tests/ui/ConnectQuestionTests.cpp` (new), `tests/integration/ChatSwitchTests.cpp`

**Interfaces:**
- Consumes: everything of task 4; `McpHub::connectApp (AgentApp)`, which returns why not, or nothing.
- Produces:
  - `UserSettings`: `bool wasAskedToConnect() const noexcept; bool setAskedToConnect (bool asked);`, in the file `"askedToConnect"`.
  - `Shows::question`.
  - `std::vector<engine::AgentApp> appsToOffer (const engine::McpHub& hub);`: those whose state is `found`; empty while any is
    `looking` or `working`, and when the endpoint runs without its usual port.
  - `juce::String foundWords (const std::vector<engine::AgentApp>& apps)`: `Claude Code, Antigravity and Codex`.
  - `juce::String connectWords (const std::vector<engine::AgentApp>& apps)`: `Connect Codex`, `Connect both`, `Connect all 3`.
  - `class ConnectQuestion : public juce::Component` with `void ask (std::vector<engine::AgentApp> apps)`, `void say (const juce::String& why)`,
    `std::function<void()> onConnect, onNotNow`; ids `found`, `connectAll`, `notNow`, `questionStatus`; the spec's words, with `Add
    SYNOMBIE to it, so that you can ask it for sounds?` for one app.
- `ChatPanel::isInUse()`: the message or the key field holds text, a turn runs, or the panel has the keyboard focus.

- [ ] **Step 1: Write the failing tests**, tag `[ui][connect][question]`:
  - `"the question's words fit the apps found (MCP-05)"`: `foundWords` and `connectWords` for one, two and three apps.
  - `"one Connect adds SYNOMBIE to every app found (MCP-05)"`: before the press no `add` ran and the endpoint is off; after it
    exactly one `add` for each app, the endpoint is on, the rows show, and `wasAskedToConnect()`.
  - `"only apps that are not connected are offered (MCP-05)"`: with Claude Code set up, `found` lacks it, the button says `Connect both`,
    and no command that changes anything runs for it.
  - `"an app that fails does not stop the others (MCP-05)"`: the first `add` exits 1; the other two still run, its row says
    `Could not connect`.
  - `"an app that is signed out is connected too (MCP-05)"`: its `add` runs, and its row then offers `Sign in`.
  - `"Not now changes nothing and is remembered (MCP-05)"`: no `add`, the endpoint off, the rows show; a new editor on the same
    settings does not ask. An editor closed without an answer does ask again.
  - `"when the question is not asked (MCP-05)"`: a section each for no app found, all set up, chat off, a conversation, and the endpoint
    on another port; each leaves `wasAskedToConnect()` false.
  - `"with the address taken the question stays and says why (MCP-05)"`: as the `McpPanelTests.cpp` case; no `add`, the endpoint off,
    not remembered.
  - `"the question does not interrupt (MCP-05)"`: a hanging look, a saved key and text in `prompt`; when the look ends the chat
    still shows. The same with a row's button pressed in the apps' view.
  - `"a second window does not make the question blink (MCP-05)"`: the question shows; `hub.lookForApps()` with a hanging runner; it
    still shows after `refresh()`, and goes in both windows once one is answered.
  - `"with a key the chat follows the answer (MCP-05)"`: a saved key; after either answer the chat shows; after Connect `onMessage`
    got `Connecting your AI apps. Press Connect to see how they are doing.`
  - `"closing the window while the apps are connected is safe (MCP-05)"`: delete the editor during a hanging `add`, let it go on: all
    three `add` commands run.
  - In `ChatSwitchTests.cpp`: `"askedToConnect"` survives a new `UserSettings` on the file; anything but `true` counts as not asked.
- [ ] **Step 2:** Run `"[question]"`: the build fails.
- [ ] **Step 3:** Implement. While it has not been asked, `ChatArea` looks for the apps on opening, whatever it shows. It turns to the question when
  `appsToOffer()` is not empty and the user has not begun (`isInUse()`, or `AgentRows::onPress` since opening); once shown the
  question stays until it is answered, here or in another window. Connect goes through the apps that were offered and stops at the
  first reason `connectApp` returns. If an answer cannot be saved, `onMessage` gets the chat switch's sentence.
- [ ] **Step 4:** Run `"[question]"`, then `"[ui]"`: PASS. Look at the question at 60, 100 and 150%.
- [ ] **Step 5:** MCP-05 in the RDD: one question at the first opening may stand for the second press. Tick the roadmap; rewrite `STATE.md`.
  Run `bash scripts/verify.sh`: PASS.
- [ ] **Step 6:** Commit: `Ask once at the first opening to connect the AI apps (MCP-05)`. Install the release VST3 and compare the files.
- [ ] **Step 7, with the user in FL Studio on the Mac:** quit it, remove `askedToConnect` from `settings.json` and, in a terminal, SYNOMBIE from
  the apps that have it (the user's yes first). Open it: how long until the question comes, does one Connect do, and does an app
  then make a sound?

---

## Left over from the review of tasks 1 to 4

Decided by the user and built with task 5: a `Cancel` beside an armed `Yes, add it`, in the Connect panel too; the link reads
`Use the built-in chat (API key or local model)`.

Not fixed, smallest harm last:

- What the last press came to ("Works: ...", "Another DAW...") stays under the rows until the next press, though the connection has
  changed since.
- A key store that never answers leaves the place empty (Linux only, as far as is known).
- `a key is pasted once...` in `ChatPanelTests.cpp` fails with `OPENROUTER_API_KEY` set; it did before. `ChatPanel` now takes its
  providers, so the test can bring its own.
- Untested: an undecided turn in a real `ChatArea`, and the message when the choice cannot be saved.

Decided while building task 5:

- `AgentApps::connect` takes an app that is being looked for again: else a second window's look would swallow the one Connect.
- The question goes, unanswered, once every app it offers was connected from the Connect panel.
- Pressing the link to the chat or to the apps counts as having begun something: the question waits for the next opening.
