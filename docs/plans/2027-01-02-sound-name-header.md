# One name in the header: design and build plan

_Approved by the user in chat, 2027-01-02, from a screenshot of the header in FL Studio: two names side by side (`Test · we wewe`)
and nothing that says which is which. It replaces the header part of
[the names design](2027-01-01-names-delete-no-key-view-design.md), part 1._

**Goal:** the header shows the sound's name only, and a click changes it. What AI apps call the window moves to the Connect panel.

## What the user sees

| Case | What happens |
|---|---|
| The sound has a name | `SYNOMBIE   Midnight Reese` |
| It has none | `name this sound`, dimmed |
| The user clicks it and types | The sound is renamed, and Save has the new name filled in |
| The user empties it | The sound has no name again |
| The AI names a sound, a preset is loaded | That name shows |
| Undo or Reject | The earlier name comes back with the earlier sound, also over one the user typed |
| The saved copy of the playing sound is deleted | The name stays; the header says `"Midnight Reese" is in the Trash. It still plays here.` |

In the Connect panel, under the apps: `AI apps call this window:  Test`. A click changes it, and empty gives the choice back: the
track's name, else the sound's, else SYNOMBIE, with a number when another window has it. Names typed before stay in their projects.

## Constraints

- A typed sound name is cleaned as a window's is: one line, 64 characters at most. It is no undo step, saves nothing, and marks the
  DAW project as changed.
- `grew_from` still says which preset a renamed sound came from.
- What agents call a window does not change, nor how it is stored (HST-04).
- A name being typed is never replaced by the timer.

## Task 1: the header and the sound's name

**Files:** `src/engine/SynthProcessor.{h,cpp}`, `src/engine/ChatWorker.{h,cpp}`, `src/ui/SynthEditor.{h,cpp}`,
`src/ui/LibraryButton.cpp`. Tests: `tests/ui/SynthEditorTests.cpp`, `tests/ui/ChatPanelTests.cpp`.

- `std::string SynthProcessor::getSoundName() const`: the sound's own name, empty when it has none.
- `void SynthProcessor::renameSound (const juce::String& name)`: through `PatchBinding::edit` and `Patch::setName`; empty is
  `patch::unnamed`; the same name again does nothing.
- `std::string ChatWorker::soundName() const`, for the delete message.
- The header's one label is `soundName`, editable. `instanceName` and its layout beside it go.

## Task 2: the Connect panel

**Files:** `src/ui/McpPanel.{h,cpp}`. Test: `tests/ui/McpPanelTests.cpp`. One more line, component id `instanceName`, over
`getInstanceName()` and `renameInstance()`; the panel grows by it.

## Task 3: documents, full check, review, install

RDD (HST-04, SND-06), TDD (names), README, the roadmap, `.agents/STATE.md`. Then with the user in FL Studio: is it clear now which
name is which?
