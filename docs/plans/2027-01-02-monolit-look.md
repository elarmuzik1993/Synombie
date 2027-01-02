# The Monolit Beatz Look Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** SYNOMBIE gets the Monolit Beatz colours and logo, a card layout with the chat hidden until asked for, and red on
everything an AI just changed.

**Architecture:** One `ui::Look` (a `LookAndFeel_V4`), made the default look of the plugin's process, colours every panel; colours live in
one header. `KnobPage` stays generated from the schema and lays its groups out as cards that fill each row. `PatchBinding` keeps what
an AI changed last, and the knobs, menus and routes ask it.

**Tech Stack:** C++20, JUCE 9, Catch2, CMake presets.

**Spec:** [2027-01-02-monolit-look-design.md](2027-01-02-monolit-look-design.md)

## Global Constraints

- Three PRs, each from `main` once the one before is merged: `feat/monolit-look` (tasks 1 to 3), `feat/editor-layout` (4 to 7),
  `feat/ai-changes-in-red` (8 and 9). **#98 merges before task 1:** it rewrites the header that tasks 3 and 5 change.
- Colours, exactly: red `#FF0044`, small red text `#FF3366`, window `#0A0A0A`, card `#1A1A1A`, line `#2E2E2E`, text `#FFFFFF`, silver
  `#C0C0C0`, muted `#999999`, amber `#E09B2D`, green `#4ECF7A`. No `juce::Colour (0x...)` or `juce::Colours::` in `src/ui` outside `Palette.h`.
- Red means "changed by an AI", a main button, or the logo. A problem is amber. On is silver. Flat: no textures, gradients or metal.
- Main buttons (Send, Accept, the question's Connect) are red with bold `#0A0A0A` text (5:1).
- Knobs, names and menus come from the schema; no parameter id changes; nothing new on the audio thread.
- The content is 1268 x 780 at 100%, scaled 60 to 150%.
- Every component id that tests use today stays.
- Each task ends with `bash scripts/format.sh`, its tests and `bash scripts/verify.sh --quick`; each PR with `bash scripts/verify.sh` in
  full, then the VST3 is installed as AGENTS.md says. Commits and PRs credit no AI.
- Run one tag with `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests "[look]"` after
  `cmake --build --preset release`.

## Review Focus

1. Two SYNOMBIE windows, one closed: the other keeps its look and font, and closing the last leaves no dangling default look (task 1).
2. A user who never touched the chat switch, with a `settings.json` from before: hidden. One with `"chat": true`: shown (task 6).
3. The question must not appear under a dragged knob or over an open panel (task 7).
4. An AI changes a knob on a hidden tab (Mod env 2, LFO 3): the tab shows it (task 9).
5. A project or preset loaded after an AI's edit: nothing stays red (task 8).

---

## PR 1: colours, typeface, knobs, logo

### Task 1: The look and its assets

**Files:**
- Create: `src/ui/assets/{Inter-Regular.ttf,Inter-Bold.ttf,OFL-Inter.txt,monolit-beatz.png}`, `src/ui/include/synombie/ui/Palette.h`,
  `src/ui/include/synombie/ui/Look.h`, `src/ui/Look.cpp`
- Modify: `src/ui/CMakeLists.txt`, `src/ui/SynthEditor.cpp` and `.h`, `tests/CMakeLists.txt`, `NOTICE`
- Test: `tests/ui/LookTests.cpp` (new)

**Interfaces (produces):**
- `namespace synombie::ui::palette`: `inline const juce::Colour red, redText, window, card, line, text, silver, muted, amber, green;`
- `class Look : public juce::LookAndFeel_V4` with `static const juce::Image& logo();`
- `class SharedLook`: owns a `Look`, makes it the default look when built and puts JUCE's own back when destroyed. Held as
  `juce::SharedResourcePointer<SharedLook>`, the first member of `SynthEditor`.
- `void setMain (juce::Button&)`: marks a main button (property `"main"`).

- [ ] **Step 1: Bring in the files.** Inter and its licence from `~/Dev/Monolithub/fonts`. The logo: `images/logo.png` of
  `~/Dev/Official-Monolit-Beatz-Website` ("beatz"), by `sips -Z 960` (960 x 85, enough for 150% on a Retina screen).
  `juce_add_binary_data (synombie_ui_assets HEADER_NAME SynombieUiAssets.h NAMESPACE synombie::ui::assets SOURCES ...)`, linked by `synombie_ui`.
- [ ] **Step 2: `NOTICE`:** Inter, Copyright The Inter Project Authors, SIL Open Font License 1.1, `src/ui/assets/`. And: "The names
  SYNOMBIE and Monolit Beatz and the Monolit Beatz logo (`src/ui/assets/monolit-beatz.png`) are trademarks of Boris Miscenco. The AGPL
  covers the code; it gives no right to the names or the logo (section 7e)."
- [ ] **Step 3: Write the failing tests**, tag `[ui][look]`:
  - `"text on its background can be read"`: a local `contrast (a, b)` by WCAG; at least 4.5 for text, silver, muted, amber, green and `redText` on
    `card`, and for `window` on `red`.
  - `"every window shares one look, and the last one takes it away"`: with two editors open `&LookAndFeel::getDefaultLookAndFeel()` is a
    `Look`; after the first closes it still is; after the second it is not.
  - `"text is drawn in Inter"`: with an editor open, `juce::Font (juce::FontOptions (13.0f)).getTypefacePtr()->getName()` is `Inter`, and
    the bold one's style is `Bold`.
  - `"the logo is there"`: `Look::logo()` is valid, 960 wide.
  - Hidden, `[.pictures]`, `"pictures of the editor"`: writes the editor with `createComponentSnapshot` at scale 1 and 1.5 as PNG files into
    the folder in `SYNOMBIE_LOOK_DIR`; skipped without it. Later tasks look at their work with it.
- [ ] **Step 4:** Build: fails, `Look.h` is missing.
- [ ] **Step 5: Implement.** `Look` sets the colour ids of ResizableWindow, GroupComponent (outline `line`, text `text`), TextButton (off: `card`, text
  `silver`; on: `silver`, text `window`), ComboBox, TextEditor, Label, Slider, ToggleButton, PopupMenu, TooltipWindow, AlertWindow, ScrollBar and Caret from
  the palette, and gives its two typefaces in `getTypefaceForFont`. It must be the **default** look: JUCE asks only that one for the typeface of a
  plain `FontOptions`, whatever look a component has. Clear JUCE's typeface cache when it comes and when it goes.
- [ ] **Step 6:** Run `"[look]"`, then `"[ui]"`: PASS. Tests that measure text on a panel without an editor hold a
  `juce::SharedResourcePointer<ui::SharedLook>` in their fixture (`ConnectFixture.h`, and where a `[ui]` test fails on width).
- [ ] **Step 7: Commit** `Give the editor a look of its own, with Inter and the logo`

### Task 2: Knobs, switches, buttons and panels

**Files:**
- Modify: `src/ui/Look.cpp` and `.h`, every `src/ui/*.cpp` that names a colour (`AgentRows`, `AiAppsView`, `ChatPanel`, `ConnectQuestion`, `DiffCard`,
  `KnobPage`, `LfoDrawingPanel`, `McpPanel`, `ModulationPanel`, `SavePanel`, `SynthEditor`)
- Test: `tests/ui/LookTests.cpp`

**Interfaces (produces):**
- `void drawCard (juce::Graphics&, juce::Rectangle<float>)`: `card` filled, `line` around it, corners of 6. All panels and groups use it.
- `void setChanged (juce::Component&, bool)` and `bool isChanged (const juce::Component&)`: property `"changed"`; repaints only when it
  turns. `Look` draws a changed knob, menu, slider or switch in red. Task 9 is its first user.

- [ ] **Step 1: Write the failing tests**, tag `[ui][look]`, on snapshots of one slider of 59 x 66 in `Look`:
  - `"a knob at rest has no red in it, a changed one does"`: count pixels with red > 180, green < 90 and blue < 130: none, then more than 40.
  - `"a changed knob differs in shape too"`: the ring of a changed one covers more pixels than at rest (3 px wide, not 2).
  - `"no panel names a colour of its own"`: reads `src/ui/*.cpp` (path from a compile definition, as `SYNOMBIE_FIXTURE_DIR`) and finds no
    `juce::Colour (0x` nor `juce::Colours::` outside `Palette.h`; `transparentBlack` is allowed.
- [ ] **Step 2:** Run: they fail.
- [ ] **Step 3: Implement** `drawRotarySlider` (a dark disc, a silver arc from the start to the value, a silver pointer; from the middle when the
  range goes through 0), `drawLinearSlider` (a thin bar filled from 0), `drawToggleButton` (a pill; on is silver), `drawButtonBackground` and
  `getTextButtonFont` (main buttons), `drawComboBox`. Remove the four `steelblue`s. `AgentRows::colourOf`: idle `muted`, next `silver`,
  attention and bad `amber`, good `green`. `AiAppsView` and `ConnectQuestion` stop copying a colour in their constructors.
  `setMain` on `send`, `accept` and `connectAll`.
- [ ] **Step 4:** Run `"[ui]"`: PASS. Look at the pictures at 100 and 150%.
- [ ] **Step 5: Commit** `Draw the knobs, switches and panels in the Monolit Beatz colours`

### Task 3: The logo and the status line at the foot

**Files:** Modify `src/ui/SynthEditor.cpp` and `.h`, `docs/ROADMAP.md`, `docs/design/TDD.md` ("Window size"); test `tests/ui/SynthEditorTests.cpp`

**Interfaces (produces):** constants `footerHeight = 24`, `headerHeight = 48`; component id `logo`; `hint` keeps its place in the code, in the footer.

- [ ] **Step 1: Write the failing test** `"the foot of the window has the status line and the logo"`, `[ui][window]`: both lie in the lowest 24 + 12 px of the
  content, do not overlap, and the logo is 14 px high, 159 wide, at the right.
- [ ] **Step 2:** Run: fails. **Step 3:** Implement: an `ImageComponent` with mouse clicks off and the title `Monolit Beatz`. **Step 4:** Run `"[ui]"`: PASS.
- [ ] **Step 5:** ROADMAP: an item under M2 linking to this plan, with its three parts. Run `bash scripts/verify.sh`: exit 0.
- [ ] **Step 6: Commit** `Put the logo and the status line at the foot of the window`, install the VST3, open the PR when the user asks.
- [ ] **Step 7, with the user in FL Studio:** is it readable, and does the red fit Sledge beside it?

---

## PR 2: cards, chat column, hidden chat

### Task 4: Cards that fill their row

**Files:** Modify `src/ui/KnobPage.cpp` and `.h`; test `tests/ui/KnobPageTests.cpp`

**Interfaces (produces):** `getHeightForWidth`, `getGroupBounds`, `findControl`, `showGroup` unchanged. `cellWidth = 59`, `groupHeader = 28`, box height 118, gap 8.

- [ ] **Step 1: Write the failing tests**, `[ui]`; the last replaces the sizes in "each effect has its box...":
  - `"both oscillators stand side by side with the chat open"`: at 868 wide `osc1` and `osc2` have the same top.
  - `"a card's main menu is in its header"`: `osc1.wavetable`, `filter.type` and `lfo1.shape` end above `osc1.level`, `filter.cutoff_hz` and `lfo1.rate_hz`,
    and overlap neither the switch, the tabs nor `edit.lfo1`.
  - `"the cards fill each row"`: at 868 and 1236 the right-most card of every row ends at the page's width, and no two cards overlap.
  - `"every name and value has room"`: for each knob, the label's text and its value text at minimum, default and maximum are no wider than 59 in
    their own fonts.
  - Height: at most 496 at 868 (four rows), at most 370 at 1236 (three).
- [ ] **Step 2:** Run: they fail.
- [ ] **Step 3: Implement.** The main menu is a group's first `choice` when it is `wavetable`, `type` or `shape`; it takes no cell. A box is as wide
  as its cells or its header, whichever is wider. Once a row is full, its boxes share the width left over in proportion to their own, and the
  cells stay at the left of their box. If a text does not fit, lower the font to 11, never the cell.
- [ ] **Step 4:** Run `"[ui]"`: PASS. **Step 5: Commit** `Lay the knobs out as cards that fill their row`

### Task 5: Routes under the knobs, the chat as a column

**Files:** Modify `src/ui/SynthEditor.cpp`, `src/ui/ModulationPanel.cpp` and `.h`, `src/ui/ChatPanel.cpp`; tests `SynthEditorTests`, `ChatPanelTests`,
`ModulationPanelTests`, `LfoDrawingPanelTests`

**Interfaces (produces):** `SynthEditor::columnWidth = 360`, which takes over from `ModulationPanel::preferredWidth` where that means the chat's column.

- [ ] **Step 1: Change and add the tests:**
  - "the window is at most 720 px tall" becomes `"the window is 1268 x 780 with the chat on or off"`.
  - "the editor has room for the chat..." becomes `"the chat is a column beside the knobs and the routes"`: its top is the knobs', its bottom the routes',
    `panel.getX() >= ` both their right edges, 360 wide, at least `ChatPanel::preferredHeight` high.
  - "the editor shows the modulation panel beside the knobs" becomes `"... under the knobs"`: as wide as the knob page, room for 4 rows with the chat on.
  - "the switch in the header...": with the chat off the knob page is 1236 wide, the routes too; on again restores both bounds exactly.
  - `"a route is one line"`: name, amount and remove share a top; a name is not cut at 868.
  - "the panel lies over the knobs above the LFOs...": now below them: inside the content, no overlap with the LFO card, higher than 280, chat on and off.
- [ ] **Step 2:** Run `"[ui]"`: those fail.
- [ ] **Step 3: Implement.** Content 1268 x 780, margin 12 at top and bottom, 16 at the sides. The panel's first line holds its title, source, target, Add, the status
  and the count; each route is a line of 26. The drawing panel reaches from under the LFO card to the bottom of the routes. In the
  chat the conversation takes the added height.
- [ ] **Step 4:** Run `"[ui]"`: PASS. Look at the pictures, chat on and off. **Step 5: Commit** `Put the routes under the knobs and give the chat its own column`

### Task 6: The chat is hidden until asked for

**Files:** Modify `src/storage/include/synombie/storage/UserSettings.h`, `docs/design/RDD.md` (CHT-06, CHT-07), `docs/design/TDD.md` ("Chat off", "Window size"); test
`tests/integration/ChatSwitchTests.cpp` and the fixtures of every test that sends a prompt

- [ ] **Step 1: Write the failing tests** in `ChatSwitchTests.cpp`, `[storage][chat]`, `"the chat is hidden until the user asks for it (CHT-06)"`: a new settings file and
  one with only `"windowScale"` give `isChatOn() == false`; `{"chat": true}` gives true; `{"chat": "yes"}` gives false; after `setChatOn (true)` a new
  `UserSettings` on the file is on. In `SynthEditorTests.cpp`: a new editor shows no chat, and its status line is the one without the chat.
- [ ] **Step 2:** Run: fails. **Step 3:** `chatOn { false }`, and its comment.
- [ ] **Step 4:** Tests that use the chat fail now. Give their fixtures `setChatOn (true)`; change no assertion.
- [ ] **Step 5:** RDD CHT-06: "it is hidden until the user switches it on", and the cards take its width, not the routes its height. CHT-07: this is what shows once it
  is switched on. TDD likewise; 1268 x 780. Run `"[chat]"` and `"[storage]"`: PASS.
- [ ] **Step 6: Commit** `Hide the chat until the user asks for it (CHT-06)`

### Task 7: The first question over the cards

**Files:** Modify `src/ui/ChatArea.cpp` and `.h`, `src/ui/ConnectQuestion.cpp` and `.h`, `src/ui/SynthEditor.cpp`, `docs/design/RDD.md` (MCP-05),
`.agents/STATE.md`; test `tests/ui/ConnectQuestionTests.cpp`

**Interfaces (produces):** `bool ChatArea::isAsking() const`; `void ChatArea::noteBegun()`; `ConnectQuestion::preferredHeight = 260`.

- [ ] **Step 1: Write the failing tests**, `[ui][connect][question]`, each with the chat hidden and not yet asked:
  - `"with the chat hidden the question comes up over the cards (MCP-05)"`: once the apps are found the area is visible, 360 x 260, inside the content at the right,
    in front of the knob page, which keeps its 1236; the chat panel and the apps' view are not visible; `checkFits` holds.
  - `"its answer takes it away (MCP-05)"`: a section each for Connect and Not now: the area goes, the chat stays off, `wasAskedToConnect()`; after
    Connect one `add` ran for each app and the status line is `Connecting your AI apps. Press Connect to see how they are doing.`
  - `"it waits while the user is busy (MCP-05)"`: with the Save box, the Connect panel or the drawing panel opened first it does not come; a new editor asks.
  - `"switching the chat on moves the question into its column (MCP-05)"`: still asked, now in the column.
  - `"once asked, a hidden chat looks for nothing (CHT-06)"`: no command runs.
- [ ] **Step 2:** Run: they fail.
- [ ] **Step 3: Implement.** With the chat off `ChatArea::refresh` shows the question when `isToAsk()` says so, else nothing. `SynthEditor` shows the area when the chat
  is on or it is asking, and lays out when either changes. The editor calls `noteBegun()` when it opens a panel; the question
  does not appear while a mouse button is down. It fills its own background with `drawCard`.
- [ ] **Step 4:** Run `"[question]"`, then `"[ui]"`: PASS.
- [ ] **Step 5:** MCP-05: "in the chat's place, or over the cards while the chat is hidden". Tick the roadmap, rewrite `STATE.md`. `bash scripts/verify.sh`: exit 0.
- [ ] **Step 6: Commit** `Ask the first question over the cards while the chat is hidden (MCP-05)`, install the VST3.
- [ ] **Step 7, with the user in FL Studio:** quit it, take `chat` and `askedToConnect` out of `settings.json` (the user's yes first). Does the question come, and go? Is
  the Chat switch easy to find?

---

## PR 3: red for what an AI changed

### Task 8: The patch remembers what an AI changed last

**Files:** Create `src/engine/include/synombie/engine/AiMarks.h`, `src/engine/AiMarks.cpp`; modify `PatchBinding`, `ToolRunner`, `ChatWorker.cpp`,
`src/engine/CMakeLists.txt`, `tests/CMakeLists.txt`; test `tests/integration/AiMarksTests.cpp` (new)

**Interfaces (produces):**
- `class AiMarks`: `void add (std::vector<patch::Change> changes, std::chrono::milliseconds now); void clear();`
  `std::vector<patch::Change> current (const patch::PatchState& state);` and `static constexpr std::chrono::seconds sameSound { 60 };`
- `PatchBinding`: `void noteAiEdit (std::vector<patch::Change> changes);`, `void clearAiEdits();`, `std::vector<patch::Change> aiChanges();`. Message thread.

`aiChanges()` is `patch().pending()` while a transaction is open (the chat's turn, running or undecided), which already leaves out knobs the
user moved. Otherwise it is the marks. `add` starts afresh when the last edit is more than 60 s old, for an app makes one sound in several edits; else a later change to
the same id replaces the earlier one's `to`. `current` forgets for good each mark whose value in `state` is no longer its `to`.

- [ ] **Step 1: Write the failing tests**, tag `[engine][marks]`:
  - `"an app's edits are marked, and those close together count as one"`: two edits 30 s apart: both ids; a third 61 s later: only its own.
  - `"a knob the user turns loses its mark for good"`: turned away and back again: not marked; the others stay.
  - `"a chat turn is marked until it is decided"`: marked while undecided; after `accept()` and after `reject()` nothing is, earlier marks of an app neither.
  - `"a project, a preset or an undo leaves no marks"`: `loadPresetJson`, `ChatWorker::loadPreset`, and the app's own undo (MCP-07).
  - `"a refused edit marks nothing"`, and `"routes, drawn shapes and wavetables are marked"`, one of each `Change::Kind`.
- [ ] **Step 2:** Build: fails.
- [ ] **Step 3: Implement.** `ToolRunner::editOnMessageThread` calls `noteAiEdit` with the diff of the step it made when `edits` is `oneStepEach`, and `undo()` calls
  `clearAiEdits()`. `loadPresetJson` and `ChatWorker::replacePatch` clear; so does `aiChanges()` when it finds a transaction open.
- [ ] **Step 4:** Run `"[marks]"`, `"[mcp]"`, `"[chat]"`: PASS. **Step 5: Commit** `Remember what an AI changed last`

### Task 9: Changed knobs, menus, tabs and routes are red

**Files:** Modify `src/ui/KnobPage.cpp` and `.h`, `src/ui/ModulationPanel.cpp` and `.h`, `src/ui/DiffCard.cpp`, `docs/design/RDD.md` (a new PAT-07), `docs/design/TDD.md`,
`docs/ROADMAP.md`, `.agents/STATE.md`; tests `KnobPageTests`, `ModulationPanelTests`, `ChatPanelTests`

**Interfaces (consumes):** `PatchBinding::aiChanges()`, `ui::setChanged`, `ui::isChanged`.

- [ ] **Step 1: Write the failing tests**, `[ui][marks]`:
  - `"what an AI changed is red until it is decided or turned (PAT-07)"`: an edit by `ToolRunner` of `filter.cutoff_hz`: `isChanged` on its knob only; after the
    user turns it, on none.
  - `"a change on a hidden tab shows on the tab (PAT-07)"`: `lfo3.rate_hz`: `tab.lfo3` is changed while `lfo1` shows.
  - `"a drawn shape and a wavetable script mark their menus (PAT-07)"`: `lfo1.shape` and `osc1.wavetable`.
  - `"a route an AI made or changed is red (PAT-07)"`: its row's `amount`; a route added by hand is not.
  - `"marks go though the patch stays as it is (PAT-07)"`: after `accept()` a `refresh()` clears them.
- [ ] **Step 2:** Run: they fail.
- [ ] **Step 3: Finish `setChanged`** (found in the review of PR 1), with a failing test for each:
  - It rebuilds a slider's value box, so a value being typed is lost: a slider whose box is being edited is marked once that is over.
    Only the timers' `refresh()` calls it, never a control's own callback.
  - A changed menu, tab and switch differs by its colour alone: give it an outline of 2 px. Red text on a tab (`line`) has 3.8:1: make it 4.5.
- [ ] **Step 3b: Implement.** Both `refresh()`es compare the marks as well as the patch before they return early. The diff card draws the part after the arrow in `redText`.
- [ ] **Step 4:** Run `"[ui]"`: PASS.
- [ ] **Step 5:** RDD PAT-07: "What an AI changed last is marked on its knob, menu, tab and route until it is accepted, rejected or turned by hand; an app's edits less than
  60 s apart count as one". `bash scripts/verify.sh`: exit 0.
- [ ] **Step 6: Commit** `Mark in red what an AI changed (PAT-07)`, install the VST3.
- [ ] **Step 7, with the user in FL Studio:** have Claude Code make a dark reese bass, then "a bit brighter". Is the red right each time, and is 60 s?
