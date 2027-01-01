# Save Button Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans
> to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** One button saves what is heard now to the library, whoever made it (LIB-09).

**Architecture:** `engine::saveToLibrary` already names, measures, previews and writes a History entry; it learns to take
the user's own name and tags. `engine::ChatWorker::saveSound` copies the live patch on the message thread and hands it to
the I/O worker. `ui::SavePanel` is the box; the editor gets the button.

**Tech Stack:** C++20, JUCE 9, nlohmann/json, Catch2.

**Spec:** [2027-01-01-save-button-design.md](2027-01-01-save-button-design.md)

## Global Constraints

- One branch, `feat/save-button`, cut from `feat/connect-button`, and one PR, after that one. No AI attribution.
- A preset is never replaced. Saving is no edit: same patch, same undo steps, same open transaction.
- Disk and rendering only on the I/O worker; the job holds copies, for the chat may be gone before it runs.
- No test writes to the user's library: panel tests build a `ChatWorker` with a library in a temporary folder, and editor
  tests never press the box's Save.
- Name: 1 to 64 characters, no control characters, trimmed. Tags: at most 8.
- Warnings are errors; `bash scripts/format.sh` before each commit. New sources go in the module's `CMakeLists.txt`, in
  `target_sources` and `synombie_add_own_sources`; new tests in `tests/CMakeLists.txt`.
- Run a group with the test binary and its tag, for `ctest -R` matches names:
  `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests "[save]"`.

## Review Focus

1. The window or the project closes while it saves: no crash, and the preset is whole (tasks 1, 2).
2. Save is pressed twice quickly: one preset (task 2).
3. The name is only spaces, has 65 characters, or has a slash or an emoji: refused in words, or saved and loaded under
   exactly that name (task 1).
4. The user turns a knob with the box half filled in: the text is there when it opens again (task 3).
5. Typing Space or Return in the box starts the DAW's transport instead: by hand in FL Studio (task 4).

---

### Task 1: Save the live sound

**Files:** modify `src/engine/include/synombie/engine/ResultSaver.h`, `src/engine/ResultSaver.cpp`,
`src/engine/include/synombie/engine/ChatWorker.h`, `src/engine/ChatWorker.cpp`, `src/engine/ToolRunner.cpp`;
create `tests/integration/SaveSoundTests.cpp`, tags `[save][engine]`.

**Interfaces, produces** (namespace `synombie::engine`):

```cpp
struct SavedResult { std::string name; juce::File folder; std::string error;
                     std::string freeName; }; // set when the name was taken: one that is not

/** What the user typed in the Save box. */
struct PresetLabel { juce::String name; juce::StringArray tags; };

bool isPresetName (const juce::String& trimmed);      // 1 to 64 characters, no control characters
juce::StringArray tagsIn (const juce::String& typed); // split at commas, trimmed, empty and double ones dropped

SavedResult saveToLibrary (const storage::PresetLibrary&, const History::Entry&, const render::Tempo& = {},
                           const std::optional<PresetLabel>& = {});

/** Saves what is heard now (LIB-09). `done` runs later on the message thread, unless this chat is gone by then. */
void ChatWorker::saveSound (PresetLabel label, std::function<void (const SavedResult&)> done);
```

**Decisions:**
- All refusals come out of `saveToLibrary`, before it renders. Their sentences:
  - name: `Give it a name of 1 to 64 characters.`
  - tags: `Use up to 8 tags.`
  - taken: `There is a sound named "<name>" already.`, with `freeName` from the existing `unusedName`.
- `ToolRunner`'s `presetNameIn` uses `isPresetName`; its own message and `PresetLibrary::save`'s refusal stay.
- `saveSound` takes in the host's values first. When `currentResult()` names an entry, that entry is saved, as
  `saveResult` does: both go through one private function. An entry that is `now` or `done` is saved again under the new
  name, its own `saving`, `savedAs` and `savedIn` left alone. After a refusal `saving` goes back to `no`.
- Otherwise the entry is made on the spot from the patch, without a prompt. `saveToLibrary` leaves `prompt`, `provider`,
  `model` and `taste` out of info.json when the prompt is empty; `created`, `measurements` and `parent` are always there.

- [ ] **Step 1: Write the failing tests.** A fixture like the one of `ChatWorkerTests.cpp`'s save test: a processor, a
  library in a temporary folder, a scripted model, and a `save (name, tags)` that waits for `done`.

```cpp
TEST_CASE ("a sound made by hand is saved as it is heard (LIB-09)", "[save][engine]")
// A knob moved on the host side and a route added, then save ("Dark Reese", { "bass", "dark" }):
//   no error; the loaded preset's values and mods == the live patch's; tags == { "bass", "dark" }
//   binding.toPresetJson() and patch().newestStep() are what they were: saving is no edit
//   info.json has created, measurements and a null parent, and no prompt, model or taste; preview.ogg exists

TEST_CASE ("a taken name is refused with a free one, and nothing is replaced (LIB-09)", "[save][engine]")
// "Dark Reese" saved, a knob moved, "dark reese" saved:
//   error == "There is a sound named \"dark reese\" already."; freeName == "dark reese 2"
//   library.list().size() == 1, and it loads with the first sound's values

TEST_CASE ("names and tags that will not do are told in words (LIB-09)", "[save][engine]")
// "", "   ", 65 letters, "a\nb": "Give it a name of 1 to 64 characters."; 9 tags: "Use up to 8 tags."; list() is empty
// "Bass/Lead", "Écho 🎛", 64 letters: saved, and library.load (name) finds each
// tagsIn (" bass, dark,, bass ") == { "bass", "dark" }; tagsIn ("") is empty

TEST_CASE ("a sound of the chat is saved with its prompt, and still waits for the user (LIB-09)", "[save][engine]")
// A scripted turn "dark bass", then save ("Mine", {}):
//   info prompt == "dark bass", model == "test-model"; isUndecided(); History's entry has savedAs == "Mine"
// Saved again as "Mine too": two presets, and savedAs is still "Mine"

TEST_CASE ("closing the synth during a save finishes it (LIB-09)", "[save][engine]")
// saveSound, then disk.reset() and chat.reset(): `done` never runs; list().size() == 1 and the preset loads
```

- [ ] **Step 2: Run them.** Build `synombie_engine_tests`. Expected: it does not compile, `saveSound` is not a member.
- [ ] **Step 3: Implement** the interfaces above.
- [ ] **Step 4: Run** `"[save]"`, then `"[chat],[storage],[mcp]"`. Expected: all pass.
- [ ] **Step 5: Commit** `Save the sound that is heard, whoever made it (LIB-09)`.

### Task 2: The box

**Files:** create `src/ui/include/synombie/ui/SavePanel.h`, `src/ui/SavePanel.cpp`, `tests/ui/SavePanelTests.cpp`, tags
`[save][ui]`; modify `src/ui/CMakeLists.txt`, `tests/CMakeLists.txt`.

**Interfaces, consumes:** `ChatWorker::saveSound`, `PresetLabel`, `tagsIn`. **Produces** (namespace `synombie::ui`):

```cpp
class SavePanel : public juce::Component, private juce::Timer
{
public:
    SavePanel (engine::ChatWorker& chat, engine::PatchBinding& binding);
    static constexpr int preferredWidth = 380, preferredHeight = 140;
    void open();                    // shows it, fills an empty Name from the patch, puts the cursor there
    std::function<void()> onClose;  // it wants to be hidden: after Cancel, Escape or a save
};
```

Component ids: `name`, `tags`, `status`, `save`, `cancel`.

**Decisions:**
- Name is filled from `patch().state().meta`'s `name`, unless that is the default patch's ("Init").
- While it saves: status `Saving...`, and the Save button and both fields are disabled.
- Saved: status `Saved as "<name>".`, both fields cleared, `onClose` after 2 s. A second `open()` stops that timer.
- Taken: the error, then ` Press Save to use this one.`, and `freeName` in Name, selected.
- The callback holds a `SafePointer`. Text goes from and to UTF-8 with `juce::String::fromUTF8`.

- [ ] **Step 1: Write the failing tests**, with a library in a temporary folder:

```cpp
TEST_CASE ("the Save box saves under the name typed, and closes (LIB-09)", "[save][ui]")
// name "Dark Reese", tags "bass, dark", Save: status "Saving...", save disabled; then `Saved as "Dark Reese".`,
// one preset with both tags, and onClose called once within 3 s
TEST_CASE ("two quick presses save one sound (LIB-09)", "[save][ui]")
// onClick() twice before the message loop runs: list().size() == 1, and no error in status
TEST_CASE ("a taken name is offered with a number, and a second press takes it (LIB-09)", "[save][ui]")
// status `There is a sound named "Dark Reese" already. Press Save to use this one.`; name "Dark Reese 2"; Save: 2 presets
TEST_CASE ("when it cannot be saved the text stays (LIB-09)", "[save][ui]")
// the library folder's place is taken by a file: status starts "The library folder cannot be written"; name and tags unchanged
TEST_CASE ("the Save box starts with the name of the preset the sound grew from (LIB-09)", "[save][ui]")
// default patch: empty; after a preset named "Warm Pad" is loaded: "Warm Pad"; a name already typed is kept by open()
TEST_CASE ("Cancel and Escape forget the text; closing the window while it saves is safe (LIB-09)", "[save][ui]")
// each: fields empty, onClose called, nothing saved; the panel deleted right after Save: one preset, no crash
```

- [ ] **Step 2: Run** `"[save]"`. Expected: it does not compile, `SavePanel.h` is missing.
- [ ] **Step 3: Implement** the panel, painted and laid out like `McpPanel`.
- [ ] **Step 4: Run** `"[save]"`. Expected: all pass.
- [ ] **Step 5: Commit** `Add a box to name and save a sound (LIB-09)`.

### Task 3: The button

**Files:** modify `src/ui/SynthEditor.cpp`, `src/ui/include/synombie/ui/SynthEditor.h`, `src/ui/LibraryButton.cpp`,
`tests/ui/SynthEditorTests.cpp`.

**Decisions:**
- `saveButton`, id `saveSound`, between History and Library. Tooltip: `Save the sound you hear now to your library.`
- The box lies over the knobs, its right edge under the button's. `showSave (bool)` mirrors `showConnect`; opening one
  closes the other, and `mouseDown` closes either by a click elsewhere.
- Library's empty line becomes `Nothing saved yet. Press Save to keep the sound you hear.`

- [ ] **Step 1: Write the failing tests:**

```cpp
TEST_CASE ("Save opens its box, and only one box is open (LIB-09)", "[save][ui][window]")
// saveSound: the box shows, inside the window; connect: the box goes, the Connect panel shows; saveSound: the reverse
TEST_CASE ("a click on a knob closes the Save box and keeps its text (LIB-09)", "[save][ui][window]")
// "Dark" typed, mouseDown with a knob as the event's component: hidden; saveSound: shown, and name is "Dark"
TEST_CASE ("Save is there with the chat off (LIB-09)", "[save][ui][window]")
// setOn (false): the button is visible and opens the box; no two header components overlap, with the chat on or off
```

- [ ] **Step 2: Run** `"[save]"`. Expected: the three fail, no component with id `saveSound`.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `"[save],[window],[connect]"`. Expected: all pass. Render the editor with the box open to a PNG at
  60% and 100% and look: nothing cut off.
- [ ] **Step 5: Commit** `Put Save beside Library (LIB-09)`.

### Task 4: Documents, check, install, try

- [ ] **Step 1: Documents.** `RDD.md`: LIB-09, "One button saves the sound heard now, whoever made it, under a name the user
  types", test "By hand, by an agent and by the chat: the saved preset loads identical; a taken name replaces nothing".
  `TDD.md`: the UI row, and a paragraph under "History and library storage". `PLAN.md`, `ROADMAP.md`, `ARCHITECTURE.md`
  (the `ui` row), `README.md` (how to save), `.agents/STATE.md` (LIB-09 joins the list of what the working documents lack).
- [ ] **Step 2: Check.** `bash scripts/verify.sh`. Expected: `verify: all checks passed`. Then `"[save]"` under `tsan`.
  Expected: no race reported.
- [ ] **Step 3: Review** of the whole branch by one fresh reviewer, with the Review Focus; one fix pass.
- [ ] **Step 4: Install** the VST3 over the one in `~/Library/Audio/Plug-Ins/VST3/`, compare the files, name the commit.
- [ ] **Step 5: With the user, in FL Studio:** a sound by Antigravity, Save, a name with a space in it, Return; does the
  song start playing? Is it in Library after a restart, and in a second project?
- [ ] **Step 6: Commit** `Describe the Save button (LIB-09)`. Push and open the PR only when the user says so.
