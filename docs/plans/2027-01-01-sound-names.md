# The AI names its sound: build plan

> **For agentic workers:** use superpowers:executing-plans (or subagent-driven-development) task by task. Steps are
> checkboxes.

**Goal:** a sound the AI finished shows its name in the header, and Save has it filled in (SND-06).

**Architecture:** the name lives in the patch's `meta`, where a loaded preset's name already is. One new tool, `name_sound`,
sets it for the chat and MCP through `ToolRunner::edit()`. The header shows it beside the instance's name.

**Tech stack:** C++20, JUCE 9, nlohmann/json, Catch2; CMake preset `release`.

**Spec:** part 1 of [the design](2027-01-01-names-delete-no-key-view-design.md).

## Global constraints

- A name follows the preset rule `isPresetName()`: 1 to 64 characters, no line breaks. It need not be unique.
- Naming is no undo step. It saves nothing to the library. SYNOMBIE never makes a name up.
- A name the user typed, or the DAW's track name, is never replaced.
- `tools::instructions()` stays within 4096 characters (3606 on 2027-01-01), the same text for the chat and MCP (MCP-02).
- Build with `cmake --build --preset release`. Below, `unit` is `build/release/tests/synombie_unit_tests` and `engine` is
  `build/release/tests/synombie_engine_tests_artefacts/Release/synombie_engine_tests`: they pick tests by tag, which
  `ctest -R` cannot. `~[.]` leaves out the hidden ones, which need keys.
- `patch` and `tools` stay free of JUCE. Parameter ids do not change. Test first; warnings are errors.

## What the code does today, and what follows

| Found | So |
|---|---|
| `Patch::commit()` makes no undo step when only `meta` changed, as `patch::diff()` ignores it | Naming needs no new rule for that; undoing the step before brings the old name back, since a step holds the whole patch |
| `ToolRunner::undo()` compares whole patches, `meta` too | After naming it would refuse: compare with `patch::diff()` instead |
| `saveToLibrary()` takes the patch's name for the preset it grew from | An AI's name would be written down as the "parent": the patch has to remember the real one |
| What "has no name" means (`Init`) is written in three places | One function, `patch::nameOf()` |

## Review focus

Each has its test in the task named.

1. An agent names the sound, then undoes: the sound goes back (task 2).
2. A loaded preset is renamed twice by the AI, then saved: its parent is still the preset (tasks 1 and 3).
3. Two instances without typed names, one renamed: the next call by its new name works (task 3).
4. A name with a line break, 65 characters, only spaces, or `Init`: refused, and the old name stays (task 2).
5. A 64-character name beside a typed one: nothing in the header overlaps (task 4).

---

### Task 1: the patch's name

**Files:** modify `src/patch/include/synombie/patch/PatchState.h`, `src/patch/PatchState.cpp`, `.../Patch.h`, `Patch.cpp`;
use `nameOf` in `src/engine/SynthProcessor.cpp` and `src/ui/SavePanel.cpp`. Test: `tests/unit/patch/PatchTests.cpp`.

**Produces:**

```cpp
/** The sound's name; empty when it has none, as every new patch ("Init"), or when meta holds no string. */
std::string nameOf (const PatchState& state);

/** The preset a sound grew from: its name, or what it was called before an AI named it. Empty for none. */
std::string originOf (const PatchState& state);

/** Names the sound (SND-06). No undo step; inside a transaction reject() takes it back. */
void Patch::setName (std::string name);
```

`setName` writes `meta["name"]` and `meta["grew_from"] = originOf (before)`. `originOf` is `meta["grew_from"]` when that key
is there, else `nameOf`. Loading and saving a preset replace `meta` whole, so the key ends with them.

- [ ] **Step 1: write the failing tests**

```cpp
TEST_CASE ("a sound is named without an undo step, and remembers what it grew from (SND-06)", "[patch][name]")
{
    Patch p;
    CHECK (nameOf (p.state()).empty());
    CHECK (originOf (p.state()).empty());

    SECTION ("a new sound")
    {
        p.setName ("Midnight Reese");
        CHECK (nameOf (p.state()) == "Midnight Reese");
        CHECK (originOf (p.state()).empty());
        CHECK_FALSE (p.newestStep().has_value());
    }
    SECTION ("a loaded preset, named twice")
    {
        auto preset = PatchState();
        preset.meta = { { "name", "Warm Pad" }, { "tags", Json::array() } };
        p.replace (preset);
        CHECK (originOf (p.state()) == "Warm Pad");
        p.setName ("Glass Pad");
        p.setName ("Ice Pad");
        CHECK (nameOf (p.state()) == "Ice Pad");
        CHECK (originOf (p.state()) == "Warm Pad");
    }
    SECTION ("reject and undo bring the earlier name back")
    {
        p.begin ("one");
        p.setName ("Rejected");
        p.reject();
        CHECK (nameOf (p.state()).empty());

        p.begin ("two");
        const std::vector<ParamEdit> edits { { "fx.drive", 0.3 } };
        REQUIRE (p.setParams (edits).ok());
        p.setName ("Kept");
        p.commit();
        CHECK (nameOf (p.state()) == "Kept");
        p.undo();
        CHECK (nameOf (p.state()).empty());
    }
    SECTION ("a meta that is no object, or a name that is no string, is no name")
    {
        auto odd = PatchState();
        odd.meta = Json::array();
        CHECK (nameOf (odd).empty());
        odd.meta = { { "name", 7 } };
        CHECK (nameOf (odd).empty());
        p.replace (odd);
        p.setName ("Fine");
        CHECK (nameOf (p.state()) == "Fine");
    }
}
```

- [ ] **Step 2:** `cmake --build --preset release --target synombie_unit_tests`. Expected: does not compile, no `nameOf`.
- [ ] **Step 3:** implement the three. A `meta` that is no object becomes one in `setName`.
- [ ] **Step 4:** use `nameOf` in `SynthProcessor::describe()` (still through `cleanName`) and for the "Init" test in
  `SavePanel::open()`; remove the comparisons it replaces.
- [ ] **Step 5:** build, then `unit "[patch]"` and `engine "[hub]~[.],[save]~[.]"`. Expected: all pass.
- [ ] **Step 6:** commit: `Give a sound a name of its own (SND-06)`

---

### Task 2: the tool `name_sound`

**Files:** modify `src/tools/Registry.cpp`, `src/engine/ToolRunner.{h,cpp}`. Tests: `tests/unit/tools/RegistryTests.cpp`,
`tests/integration/AgentUndoTests.cpp`, `tests/integration/SoundCheckTests.cpp`, `tests/integration/ChatWorkerTests.cpp`.

**Consumes:** task 1. **Produces:** the tool `name_sound {name}`, whose answer is `{"name": "<as set>"}`;
`ToolRunner::nameSound (const nlohmann::json& args)`.

Fixed texts:

- Tool: `Name the sound you made: the user sees it in SYNOMBIE's header and Save suggests it. 2 or 3 words that say how it
  sounds: Midnight Reese. Call it last, when a new sound is finished, or when a change made it another kind of sound; keep
  the name after a small change. It saves nothing.`
- Its argument `name`: `1 to 64 characters`
- Instructions, after "explore with make_variations.": `When a new sound is finished, name it with name_sound; after a small
  change keep its name.`
- Refusal: `name must be a string of 1 to 64 characters, with no line breaks, and not Init.`
- `render_and_analyze` gains `"name"`, the sound's name or null, and while it is null
  `"reminder": "This sound has no name yet. When it is finished, call name_sound."`

- [ ] **Step 1: write the failing tests**

```cpp
// RegistryTests.cpp
TEST_CASE ("the chat and MCP are told to name a finished sound (SND-06)", "[tools][name]")
{
    REQUIRE (tools::findTool ("name_sound") != nullptr);
    CHECK (tools::needsInstance ("name_sound"));
    CHECK_THAT (tools::instructions(), ContainsSubstring ("name_sound"));
}

// AgentUndoTests.cpp, a SECTION of the MCP-07 case
SECTION ("a name is no step, and the edit before it can still be undone (SND-06)")
{
    call ("set_params", R"({"changes":[{"id":"fx.drive","value":0.3}]})");
    CHECK (json::parse (call ("name_sound", R"({"name":" Midnight Reese "})"))["name"] == "Midnight Reese");
    CHECK (json::parse (call ("get_patch"))["name"] == "Midnight Reese");
    for (const auto* bad : { R"({"name":"   "})", R"({"name":"a\nb"})", R"({"name":7})", R"({"name":"Init"})", "{}" })
    {
        INFO (bad);
        CHECK (tools.call ("name_sound", bad).isError);
    }
    CHECK (tools.call ("name_sound", json { { "name", std::string (65, 'x') } }.dump()).isError);
    CHECK (json::parse (call ("get_patch"))["name"] == "Midnight Reese");
    REQUIRE_FALSE (undo().isError);
    CHECK (bytes() == start); // the name went with the sound
    CHECK (undo().isError);
}

// SoundCheckTests.cpp
TEST_CASE ("render_and_analyze reminds of a name until there is one (SND-06)", "[mcp][ears][engine][name]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    auto heard = nlohmann::json::parse (tools.call ("render_and_analyze", "{}").text);
    CHECK (heard["name"].is_null());
    CHECK (heard.contains ("reminder"));
    REQUIRE_FALSE (tools.call ("name_sound", R"({"name":"Plain Saw"})").isError);
    heard = nlohmann::json::parse (tools.call ("render_and_analyze", "{}").text);
    CHECK (heard["name"] == "Plain Saw");
    CHECK_FALSE (heard.contains ("reminder"));
}
```

In `ChatWorkerTests.cpp`, `"a turn names its sound, and Reject and Undo bring the old name back (SND-06)"`, tag
`[engine][chat][name]`: a `ScriptedModel` sets the cutoff and calls `name_sound` in one reply, then answers. Assert
`patch::nameOf()` is the new name while undecided and after `accept()`, and empty after `undo()`; in a second turn, empty
after `reject()`. While a turn is undecided, `McpTools::call ("name_sound", ...)` is refused and changes nothing.

- [ ] **Step 2:** build, then `unit "[name]"` and `engine "[name],[undo]"`. Expected: the new ones fail, no such tool.
- [ ] **Step 3:** implement. `nameSound` takes its name from `presetNameIn()` and calls `Patch::setName` through `edit()` on
  the message thread. In `undo()`, `now != last.after` becomes `! patch::diff (last.after, now).empty()`. The name and the
  reminder are added in `ToolRunner::run`, not in `renderAndAnalyze()`, whose measurements are also saved.
- [ ] **Step 4:** run the same, then `unit "[tools]"` and `engine "[mcp]~[.],[chat]~[.]"`. Expected: all pass, the 4096 test
  included.
- [ ] **Step 5:** commit: `Let the AI name the sound it made (SND-06)`

---

### Task 3: agents and saving

**Files:** modify `src/engine/McpHub.cpp`, `src/engine/ResultSaver.cpp`. Tests: `tests/integration/McpHubTests.cpp`,
`tests/integration/ChatWorkerTests.cpp`, `tests/integration/SaveSoundTests.cpp`.

**Consumes:** tasks 1 and 2. **Produces:** through the hub, a successful `name_sound` answer also has `"instance"`, what
agents now call it.

- [ ] **Step 1: write the failing tests**

```cpp
// McpHubTests.cpp
TEST_CASE ("naming a sound tells the agent what the instance is called now (SND-06)", "[mcp][hub][engine][name]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    const auto first = makeSynth (hub), second = makeSynth (hub);
    const auto name = [&] (const std::string& instance, const std::string& sound)
    {
        const auto result = callHub (*hub, "name_sound", { { "instance", instance }, { "name", sound } });
        INFO (result.text);
        REQUIRE_FALSE (result.isError);
        return json::parse (result.text)["instance"].get<std::string>();
    };
    CHECK (name ("SYNOMBIE 2", "Reese") == "Reese");
    CHECK (name ("SYNOMBIE", "Reese") == "Reese 2");
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (333, "Reese 2")).isError);
    CHECK (cutoff (*first) == Catch::Approx (333).epsilon (0.001));

    second->renameInstance ("Bass");
    CHECK (name ("Bass", "Glass") == "Bass"); // the user's own name stays
    CHECK (second->getInstanceName() == "Bass");
}
```

In `ChatWorkerTests.cpp`, beside the "names it as its parent" section: the preset `Darker` is loaded, the turn sets the
cutoff and names the sound `Ice`; saved from History its name is `Ice` and `info["parent"]` is `Darker`. Without a name from
the AI it is named after the prompt, as now. In `SaveSoundTests.cpp`: a sound made by `McpTools` and named `Ice` is saved
with the label `Ice`, and `info["parent"]` is null.

- [ ] **Step 2:** build, then `engine "[hub]~[.],[save]~[.],[chat]~[.]"`. Expected: the new ones fail.
- [ ] **Step 3:** in `McpHub::call`, once the target's `working` lock is released, a `name_sound` that succeeded looks at
  that one instance with `look()`, adds its name to the answer, and notes it in `told` so the next call may use it.
- [ ] **Step 4:** in `saveToLibrary`, `parent` is `patch::originOf()`, and a sound saved without a label takes the AI's name
  when it has one (`meta` has `grew_from`), else the prompt's, as now.
- [ ] **Step 5:** run the same, then `engine "[mcp]~[.],[storage]~[.]"`. Expected: all pass.
- [ ] **Step 6:** commit: `Keep a named sound's parent, and tell agents its new name (SND-06)`

---

### Task 4: the header

**Files:** modify `src/engine/SynthProcessor.{h,cpp}`, `src/ui/SynthEditor.{h,cpp}`. Test: `tests/ui/SynthEditorTests.cpp`.

**Consumes:** task 1. **Produces:** `std::string SynthProcessor::getSoundName()`: the sound's name when the instance goes by
another, typed or the track's; empty otherwise, or when both are the same but for case. A label with component id
`soundName`.

| Typed or track name | Sound's name | `instanceName` | `soundName` |
|---|---|---|---|
| none | none | `name it` | hidden |
| none | Midnight Reese | `Midnight Reese` | hidden |
| Bass | none | `Bass` | hidden |
| Bass | Midnight Reese | `Bass` | `· Midnight Reese` |

- [ ] **Step 1: write the failing test**

```cpp
TEST_CASE ("the header shows the sound's name, beside the user's own (SND-06)", "[ui][mcp][name]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    SynthEditor editor (p);
    auto& content = editor.getContent();
    auto& own = dynamic_cast<juce::Label&> (child (content, "instanceName"));
    auto& sound = dynamic_cast<juce::Label&> (child (content, "soundName"));
    CHECK_FALSE (sound.isVisible());

    REQUIRE_FALSE (tools.call ("name_sound", R"({"name":"Midnight Reese"})").isError);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300); // the header's timer
    CHECK (own.getText() == "Midnight Reese");
    CHECK_FALSE (sound.isVisible());

    juce::MemoryBlock project;
    p.getStateInformation (project);
    engine::SynthProcessor reopened;
    reopened.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (reopened.getInstanceName() == "Midnight Reese");

    own.setText ("Bass", juce::sendNotificationSync);
    CHECK (own.getText() == "Bass");
    CHECK (sound.isVisible());
    CHECK (sound.getText().endsWith ("Midnight Reese"));

    own.setText (juce::String::repeatedString ("W", 64), juce::sendNotificationSync);
    CHECK (own.getRight() <= sound.getX());
    CHECK (sound.getWidth() > 0);
    CHECK (sound.getRight() <= child (content, "connect").getX());

    own.setText ("midnight reese", juce::sendNotificationSync);
    CHECK_FALSE (sound.isVisible());
}
```

- [ ] **Step 2:** build, then `engine "[name]"`. Expected: fails, no child `soundName`.
- [ ] **Step 3:** implement in `showName()` and `layOut()`. With `soundName` hidden, `instanceName` keeps the whole width;
  else it takes what its text needs, half at most, and the rest is the sound's, cut with "..." and whole in its tooltip.
  `soundName` is not editable. Lay out again only when a text changed: the timer runs 10 times a second.
- [ ] **Step 4:** run the same, then `engine "[ui]~[.]"`. Expected: all pass.
- [ ] **Step 5:** commit: `Show the sound's name in the header (SND-06)`

---

### Task 5: documents, full check, install

**Files:** `docs/design/RDD.md` (SND-06, after SND-05), `docs/design/TDD.md` (the tool, and that undo ignores the name),
`docs/design/TEST-PLAN.md`, `docs/ROADMAP.md`, `README.md` if it lists what the AI can do, `.agents/STATE.md`.

- [ ] **Step 1:** SND-06: `The AI names a sound it finished; the name shows in the header and is suggested by Save` | `Scripted
  model: the header, Save and a reopened project show the name; Reject and Undo bring the old one back; an agent's undo works
  after naming; a typed name stays`. Add parts 2 and 3 of the design to the roadmap as open items.
- [ ] **Step 2:** `bash scripts/format.sh`, then `bash scripts/verify.sh`, on its own line. Expected: all checks passed.
- [ ] **Step 3:** one review of the whole branch in a fresh context; fix what matters, test first; verify again.
- [ ] **Step 4:** commit, install the VST3, check that the files match, and say which commit it is.
- [ ] **Step 5, with the user in FL Studio:** in a new chat, Antigravity or Claude Code is asked for a dark reese bass. Does a
  name appear without asking? Does "a bit brighter" keep it? Does Save have it filled in? If the AI forgets to name sounds,
  the tool's and the instructions' words are changed first, before anything else is built.
