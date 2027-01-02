# Delete a sound from the library: build plan

> **For agentic workers:** use superpowers:executing-plans (or subagent-driven-development) task by task. Steps are
> checkboxes.

**Goal:** the user deletes a saved sound from the Library menu, and it goes to the system's trash (LIB-10).

**Architecture:** `PresetLibrary::remove()` checks the folder and hands it to an `ITrash`, which `engine` fills with the
system's. `ChatWorker::deletePreset()` runs it on the I/O worker. `LibraryButton` lists, asks and tells.

**Tech stack:** C++20, JUCE 9, Catch2; on Windows `IFileOperation`; CMake preset `release`.

**Spec:** part 2 of [the design](2027-01-01-names-delete-no-key-view-design.md).

## Global constraints

- Nothing is ever deleted for good. When the trash refuses, nothing is deleted and the header says so.
- Only a preset's own folder directly inside the library can go, checked again at the moment of deleting.
- The sound that is playing does not change, and deleting is no undo step.
- The AI gets no tool for this: `src/tools/` and the MCP tools stay as they are.
- "Trash" on macOS and Linux, "Recycle Bin" on Windows, in every text.
- No disk access on the message thread. Test first; warnings are errors.
- No test touches the user's library or trash, except the hidden `[.trash]` one, which is run by hand.
- Build with `cmake --build --preset release`. Below, `engine` is
  `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests`.

## What the code does today, and what follows

| Found | So |
|---|---|
| JUCE's `moveToTrash()` on Windows asks for the bin but turns off every question, so a drive without one would delete for good | Windows gets its own: `IFileOperation`, which says before each delete whether the item can be recycled (task 1) |
| `moveToTrash()` answers true for a folder that is not there | `remove()` looks first, and again afterwards |
| A History entry holds the folder it was saved in, and each window has its own History | One check, "is the preset still there", run after a delete and when History opens. It also covers a delete in another window, or in Finder |
| `TasteMemory` and the preset tools read the library folder anew each time | Nothing to build there; one test holds it |

**How Windows is told apart.** `IFileOperation` with `FOFX_RECYCLEONDELETE` calls a progress sink's `PreDeleteItem` before it
deletes. Its flags hold `TSF_DELETE_RECYCLE_IF_POSSIBLE` only when the item can be recycled; without it the sink answers
`E_ABORT`, and nothing is touched. This is meant to cover network drives, sticks without a bin, and a bin switched off.
It cannot be tried on the Mac: CI shows that it builds, the PC that it works (task 4).

## Review focus

Each has its test in the task named.

1. Between the list and the press on Delete, another preset took the folder: refused, nothing goes (task 1).
2. Two presets share a name, as after "Put Back": only the chosen one goes (task 1).
3. The preset was deleted in another window or by hand: History offers to save the sound again (task 2).
4. The window is closed while it deletes, or while the question is open: no crash (tasks 2 and 3).
5. A folder in the library that is a link to one elsewhere: refused (task 1).

---

### Task 1: the library and the trash

**Files:** create `src/storage/include/synombie/storage/ITrash.h`, `.../SystemTrash.h`, `src/storage/SystemTrash.cpp` (macOS,
Linux), `src/storage/SystemTrashWindows.cpp`, `tests/fakes/FakeTrash.h`; modify `PresetLibrary.{h,cpp}`,
`src/storage/CMakeLists.txt`. Test: `tests/integration/PresetLibraryTests.cpp`.

**Produces:**

```cpp
/** Where deleted folders go, so that the user can put them back. Any thread but the audio and message threads. */
class ITrash
{
public:
    enum class Moved { yes, wouldDelete /* there is no trash for it: nothing was done */, failed };
    virtual ~ITrash() = default;
    virtual Moved move (const juce::File& folder) = 0;
};
inline constexpr const char* trashName = "Trash"; // "Recycle Bin" when JUCE_WINDOWS

std::shared_ptr<ITrash> systemTrash();

// PresetLibrary
explicit PresetLibrary (juce::File libraryFolder, std::shared_ptr<ITrash> trash = nullptr); // without one, remove() refuses
/** Moves one of list() to the trash, its whole folder. Empty when done, else one plain sentence and nothing was moved. */
std::string remove (const Entry& entry) const;
/** Whether a folder a preset was saved in still holds one. */
bool holds (const juce::File& presetFolder) const;
```

`remove()` refuses unless `list()` has an entry with the same folder **and** name, read at that moment. Its sentences:

| Case | Sentence |
|---|---|
| Not in `list()` any more, or another preset is there | `'Ice' is no longer in the library.` |
| A link (macOS and Linux only: on Windows a OneDrive folder can look like one) | `'Ice' is a link to a folder elsewhere. Delete it by hand.` |
| `wouldDelete` | `There is no Recycle Bin for this drive, so it would be gone for good. Delete its folder by hand: <path>` |
| `failed`, no trash given, or the folder is still there after `yes` | `The system could not move it to the Trash.` |

- [ ] **Step 1:** `FakeTrash`: `ITrash::Moved answer = yes` and `juce::Array<juce::File> asked`; on `yes` it moves the folder into
  a `bin` folder given to its constructor.
- [ ] **Step 2: write the failing tests**, tagged `[storage][delete]`, in a `TemporaryFolder`:

```cpp
TEST_CASE ("a deleted preset goes to the trash whole, and only that one (LIB-10)", ...)
    // "Ice" and "Pad" saved; a copy of Ice's folder beside it as "Ice copy", so that two share a name
    CHECK (library.remove (firstIce).empty());
    CHECK (trash->asked == juce::Array<juce::File> { firstIce.folder });
    CHECK (bin.getChildFile (firstIce.folder.getFileName()).getChildFile ("preset.json").existsAsFile());
    CHECK (library.list().size() == 2);      // the other Ice, and Pad
    CHECK_FALSE (library.holds (firstIce.folder));
    CHECK (library.remove (firstIce) == "'Ice' is no longer in the library.");

TEST_CASE ("what is no preset of this library is never deleted (LIB-10)", ...)
    // entries made by hand: a preset folder outside the library, the library folder itself, a folder in it without
    // preset.json, a preset two levels down, and Ice's folder once its preset.json names another sound
    CHECK (library.remove (entry) == "'Ice' is no longer in the library.");
    // and a link to a preset outside, where the system lets the test make one
    CHECK (library.remove (link) == "'Ice' is a link to a folder elsewhere. Delete it by hand.");
    CHECK (trash->asked.isEmpty());

TEST_CASE ("a trash that refuses deletes nothing (LIB-10)", ...)
    // GENERATE wouldDelete, failed, and a library without a trash: the table's sentence, and list() is unchanged

TEST_CASE ("a deleted sound is no example of the user's taste any more (LIB-10, SND-05)", ...)
    // a preset with taste.liked = true: TasteMemory::sounds() has 1, and 0 after remove()

TEST_CASE ("the system's own trash takes a folder", "[.trash]")
    // a folder named "SYNOMBIE test, safe to delete" in the user's home: Moved::yes, and it is gone
```

- [ ] **Step 3:** build. Expected: fails, no `ITrash`.
- [ ] **Step 4:** implement. `SystemTrash.cpp` is `folder.moveToTrash()`, mapped to `yes` or `failed`.
  `SystemTrashWindows.cpp` is the operation above: `CoInitializeEx` (apartment-threaded) and its release in the call, as the
  I/O thread has none; flags `FOF_NO_UI | FOFX_ADDUNDORECORD | FOFX_RECYCLEONDELETE`; `wouldDelete` when the sink stopped
  it, `failed` for any other error or `GetAnyOperationsAborted`. Link `shell32` and `ole32` on Windows. Written from the
  Windows documentation, not copied from another project (`NOTICE`).
- [ ] **Step 5:** build, then `engine "[storage]~[.]"`. Expected: all pass. Then once `engine "[.trash]"` on this Mac. Expected:
  passes, and the folder is in the Trash.
- [ ] **Step 6:** commit: `Move a saved preset to the system's trash (LIB-10)`

---

### Task 2: the chat worker and History

**Files:** modify `src/engine/ChatWorker.{h,cpp}`, `src/engine/SynthProcessor.cpp` (its library gets `systemTrash()`),
`src/ui/HistoryButton.cpp`. Test: `tests/integration/SaveSoundTests.cpp`, whose `Synth` gets a `FakeTrash`.

**Consumes:** task 1. **Produces:**

```cpp
/** Moves one of them to the system's trash (LIB-10) on the I/O worker; `done` hears why not, or nothing when it is
    there, on the message thread, as saveResult()'s does. Not an edit: the sound that plays stays. */
void deletePreset (const storage::PresetLibrary::Entry& preset, std::function<void (const std::string& error)> done);

/** Looks on the I/O worker whether the presets History was saved as are still there. An entry whose preset is gone
    counts as unsaved again. Then `done`, on the message thread; at once when nothing was saved. */
void checkSaved (std::function<void()> done);
```

- [ ] **Step 1: write the failing tests**, tagged `[save][engine][delete]`:

```cpp
TEST_CASE ("a deleted sound plays on, and can be saved again from History (LIB-10)", ...)
    // turn ("dark bass"), save ("Mine"), then deletePreset (library.list().at (0))
    CHECK (error.empty());
    CHECK (s.binding.patch().state() /* values, mods, meta */ == before);
    CHECK (s.binding.patch().newestStep() == step);
    CHECK (s.chat->isUndecided());
    CHECK (entry.saving == Saving::no);
    CHECK (entry.savedAs.isEmpty());
    CHECK (s.chat->saveResult (entry.id, {})); // refused while it counts as saved

TEST_CASE ("a sound deleted by hand can be saved again too (LIB-10)", ...)
    // the same, but the test deletes the folder itself, then checkSaved(): unsaved. With the folder there: still saved.

TEST_CASE ("when the trash refuses, the sound still counts as saved (LIB-10)", ...)
    // FakeTrash answers failed: the error is told, entry.saving == Saving::done, library.list().size() == 1

TEST_CASE ("closing the synth during a delete finishes it (LIB-10)", ...)
    // as the save's test "closing the synth during a save finishes it": done is not called, the folder is in the bin
```

- [ ] **Step 2:** build. Expected: fails, no `deletePreset`.
- [ ] **Step 3:** implement. `deletePreset`'s callback runs `checkSaved`, then `done`. An entry made unsaved has `saving = no`, and
  `savedAs` and `savedIn` empty. `HistoryButton::onClick` opens its menu from `checkSaved`'s `done`, through a `SafePointer`.
- [ ] **Step 4:** build, then `engine "[save]~[.],[history]~[.],[storage]~[.]"`. Expected: all pass.
- [ ] **Step 5:** commit: `Let a deleted sound be saved again from History (LIB-10)`

---

### Task 3: the Library menu

**Files:** modify `src/ui/LibraryButton.{h,cpp}`, `src/ui/SynthEditor.cpp`. Test: `tests/ui/ChatPanelTests.cpp`, beside the
Library button's.

**Consumes:** task 2. **Produces**, in `LibraryButton`:

```cpp
/** Shows a question and hands back the button pressed, 0 for Cancel. A test answers it itself. */
using Ask = std::function<void (const juce::MessageBoxOptions&, std::function<void (int)>)>;
Ask ask; // juce::AlertWindow::showAsync unless a test sets it; "Forget my taste..." goes through it too
```

- The menu, after the saved sounds and a separator: `Delete a sound`, a submenu with the same lines. Not there when nothing
  is saved. `Forget my taste...` stays last.
- The question, buttons Cancel (0, the cancel role) then Delete (1): title `Delete "Midnight Reese"?`, message `It goes to the
  Trash, and you can put it back from there.`
- The header: `"Midnight Reese" is in the Trash.`, or `Not deleted. ` and the library's sentence. A sentence with a path is
  longer than the header's line, so `SynthEditor` also gives each message to the line as its tooltip.

- [ ] **Step 1: write the failing test** `"a sound is deleted from the Library menu once the user says so (LIB-10)"`,
  `[ui][storage][delete]`, over a temporary library with a `FakeTrash`:

```cpp
    // `ask` keeps the options and answers with `answer`; `deleteFirst` runs the submenu's first item
    answer = 0;
    deleteFirst();
    CHECK (asked.getTitle() == "Delete \"Ice\"?");
    CHECK (asked.getMessage() == "It goes to the " + juce::String (storage::trashName) + ", and you can put it back from there.");
    CHECK (library.list().size() == 2); // after the I/O worker has run
    CHECK (told.isEmpty());

    answer = 1;
    deleteFirst();
    CHECK (told == "\"Ice\" is in the " + juce::String (storage::trashName) + ".");
    CHECK (library.list().size() == 1);

    trash->answer = storage::ITrash::Moved::failed;
    // the other one: told starts with "Not deleted. ", list().size() == 1

    // last: keep the answer's function, destroy the button, then call it with 1: nothing happens, no crash
```

- [ ] **Step 2:** in the existing test `the Library button lists the saved presets`, count the new separator and line, and
  check that the empty library has no `Delete a sound`.
- [ ] **Step 3:** build. Expected: fails, no `ask`.
- [ ] **Step 4:** implement. Every callback holds a `SafePointer`, as `askToForget()` does.
- [ ] **Step 5:** build, then `engine "[ui]~[.]"`. Expected: all pass.
- [ ] **Step 6:** commit: `Delete a sound from the Library menu (LIB-10)`

---

### Task 4: documents, full check, install

**Files:** `docs/design/RDD.md` (LIB-10, after LIB-09), `docs/design/TDD.md` (after "Save button"; the Library and UI rows),
`docs/design/TEST-PLAN.md` (the library row), `docs/design/PLAN.md`, `docs/ARCHITECTURE.md` (`storage` owns `ITrash`),
`docs/ROADMAP.md`, `README.md` if it lists what the library can do, `.agents/STATE.md` (also its list of what the working
documents lack).

- [ ] **Step 1:** LIB-10: `The user deletes a saved sound from the Library menu; it goes to the system's trash` | `The folder is in
  the trash and gone from the list; the playing sound is unchanged; Cancel changes nothing; a trash that refuses deletes
  nothing; the chat's sound can be saved again`.
- [ ] **Step 2:** `bash scripts/format.sh`, then `bash scripts/verify.sh`, on its own line. Expected: all checks passed.
- [ ] **Step 3:** one review of the whole branch in a fresh context; fix what matters, test first; verify again.
- [ ] **Step 4:** commit, install the VST3, check that the files match, and say which commit it is.
- [ ] **Step 5, with the user in FL Studio on the Mac:** save a sound, delete it, and put it back from the Trash. Is it in
  Library again, and does it load?
- [ ] **Step 6, with the user on the Windows PC,** before a tester gets a Windows build: `engine "[.trash]"`, then delete a sound
  in the library: is it in the Recycle Bin? Then with the Recycle Bin switched off for that drive (its Properties): is it
  refused, and is the sound still there?
