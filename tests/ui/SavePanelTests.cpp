// The box that saves the sound heard now under the user's own name for it (RDD LIB-09). No window is opened, and the
// library is a temporary folder, never the user's.
#include "fakes/ScriptedModel.h"
#include "support/ChatOn.h"
#include "synombie/engine/ChatWorker.h"
#include "synombie/engine/McpTools.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/SavePanel.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

using namespace synombie;
using namespace std::chrono_literals;

namespace
{
struct Box
{
    Box() { start (folder); }
    ~Box()
    {
        panel.reset();
        chat.reset();
        parent.deleteRecursively();
    }
    JUCE_DECLARE_NON_COPYABLE (Box)

    void start (const juce::File& libraryFolder)
    {
        panel.reset();
        chat = std::make_unique<engine::ChatWorker> (
            processor.getPatchBinding(),
            std::make_unique<test::ScriptedModel> ([] (const std::vector<test::ScriptedModel::Result>&, int)
                                                   { return test::ScriptedModel::Says { "Done." }; }),
            storage::PresetLibrary (libraryFolder), test::settingsWithChat());
        panel = std::make_unique<ui::SavePanel> (*chat, processor.getPatchBinding());
        panel->setSize (ui::SavePanel::preferredWidth, ui::SavePanel::preferredHeight);
        panel->onClose = [this]
        {
            ++closed;
            panel->setVisible (false);
        };
        panel->onMessage = [this] (const juce::String& message) { told = message; };
        open();
    }

    void open() const
    {
        panel->setVisible (true);
        panel->open();
    }

    template<typename Ready>
    void waitFor (Ready&& ready) const
    {
        const auto until = std::chrono::steady_clock::now() + 20s;
        while (! ready() && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        REQUIRE (ready());
    }

    juce::TextEditor& field (const char* id) const
    {
        return dynamic_cast<juce::TextEditor&> (*panel->findChildWithID (id));
    }
    juce::Button& button (const char* id) const { return dynamic_cast<juce::Button&> (*panel->findChildWithID (id)); }
    juce::String status() const { return dynamic_cast<juce::Label&> (*panel->findChildWithID ("status")).getText(); }

    void save (const juce::String& name)
    {
        field ("name").setText (name);
        button ("save").onClick();
        waitFor ([this] { return status() != "Saving..."; });
    }

    juce::File parent = juce::File::createTempFile ("box");
    juce::File folder = parent.getChildFile ("Library");
    storage::PresetLibrary library { folder };
    engine::SynthProcessor processor;
    std::unique_ptr<engine::ChatWorker> chat;
    std::unique_ptr<ui::SavePanel> panel;
    int closed = 0;
    juce::String told; // in the editor's header
};
} // namespace

TEST_CASE ("the Save box saves under the name typed, and closes (LIB-09)", "[save][ui]")
{
    Box b;
    CHECK (b.status().isEmpty());
    b.field ("name").setText ("Dark Reese");
    b.field ("tags").setText ("bass, dark");
    if (GENERATE (true, false))
        b.button ("save").onClick();
    else
        b.field ("tags").onReturnKey();
    CHECK (b.status() == "Saving...");
    CHECK_FALSE (b.button ("save").isEnabled());
    CHECK_FALSE (b.field ("name").isEnabled());

    b.waitFor ([&b] { return b.status() != "Saving..."; });
    CHECK (b.status() == "Saved as \"Dark Reese\".");
    REQUIRE (b.library.list().size() == 1);
    CHECK (b.library.list().at (0).tags == std::vector<std::string> { "bass", "dark" });
    CHECK (b.closed == 0); // time to read it
    b.waitFor ([&b] { return b.closed > 0; });

    b.open();
    CHECK (b.field ("name").isEmpty());
    CHECK (b.field ("tags").isEmpty());
    CHECK (b.status().isEmpty());
    CHECK (b.button ("save").isEnabled());
    CHECK (b.closed == 1);
}

TEST_CASE ("two quick presses save one sound (LIB-09)", "[save][ui]")
{
    Box b;
    b.field ("name").setText ("Once");
    b.button ("save").onClick();
    b.button ("save").onClick();
    b.waitFor ([&b] { return b.closed > 0; });
    CHECK (b.library.list().size() == 1);
    CHECK (b.status() == "Saved as \"Once\".");
}

TEST_CASE ("a taken name is offered with a number, and a second press takes it (LIB-09)", "[save][ui]")
{
    Box b;
    b.save ("Dark Reese");
    b.open();
    b.field ("tags").setText ("bass");
    b.save ("Dark Reese");
    CHECK (b.status() == "That name is taken. Press Save to use this one.");
    CHECK (b.field ("name").getText() == "Dark Reese 2");
    CHECK (b.field ("tags").getText() == "bass");
    b.save (b.field ("name").getText());
    CHECK (b.status() == "Saved as \"Dark Reese 2\".");
    CHECK (b.library.list().size() == 2);
}

TEST_CASE ("when it cannot be saved the text stays (LIB-09)", "[save][ui]")
{
    Box b;
    const auto file = b.parent.getChildFile ("a file");
    REQUIRE (b.parent.createDirectory());
    REQUIRE (file.replaceWithText ("not a folder"));
    b.start (file);
    b.field ("tags").setText ("bass");
    b.save ("Dark Reese");
    CHECK (b.status().startsWith ("The library folder cannot be written"));
    CHECK (b.field ("name").getText() == "Dark Reese");
    CHECK (b.field ("tags").getText() == "bass");
    CHECK (b.button ("save").isEnabled());
    CHECK (b.closed == 0);

    b.save ({});
    CHECK (b.status() == "Give it a name of 1 to 64 characters.");
}

TEST_CASE ("the Save box starts with the name of the preset the sound grew from (LIB-09)", "[save][ui]")
{
    Box b;
    CHECK (b.field ("name").isEmpty());
    auto preset = patch::PatchState();
    preset.meta = { { "name", "Warm Pad" }, { "tags", nlohmann::json::array() } };
    REQUIRE (b.processor.getPatchBinding().loadPresetJson (patch::toPresetJson (preset)).ok());
    b.open();
    CHECK (b.field ("name").getText() == "Warm Pad");
    b.field ("name").setText ("Mine");
    b.open();
    CHECK (b.field ("name").getText() == "Mine");
}

TEST_CASE ("the Save box starts with the name the AI gave the sound (SND-06)", "[save][ui][name]")
{
    Box b;
    engine::McpTools agent (b.processor.getPatchBinding());
    for (const auto* given : { "Midnight Reese", "Glass Choir" }) // a new name replaces one the user left alone
    {
        REQUIRE_FALSE (agent.call ("name_sound", nlohmann::json { { "name", given } }.dump()).isError);
        b.open();
        CHECK (b.field ("name").getText() == given);
    }
}

TEST_CASE ("Cancel and Escape forget the text (LIB-09)", "[save][ui]")
{
    Box b;
    b.field ("name").setText ("Dark");
    b.field ("tags").setText ("bass");
    if (GENERATE (true, false))
        b.button ("cancel").onClick();
    else
        b.field ("name").onEscapeKey();
    CHECK (b.closed == 1);
    CHECK (b.field ("name").isEmpty());
    CHECK (b.field ("tags").isEmpty());
    CHECK (b.library.list().empty());
}

TEST_CASE ("closing the window while it saves is safe, and the sound is saved (LIB-09)", "[save][ui]")
{
    Box b;
    b.field ("name").setText ("Last one");
    b.button ("save").onClick();
    b.panel.reset();
    b.waitFor ([&b] { return b.library.list().size() == 1; });
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50); // what is told to the box that is gone
    CHECK (b.closed == 0);
}

TEST_CASE ("what came of a save is told in the status line when the box was closed meanwhile (LIB-09)", "[save][ui]")
{
    Box b;
    b.save ("Dark Reese");
    CHECK (b.told.isEmpty()); // the box said it
    b.open();
    b.field ("name").setText (GENERATE (true, false) ? "Dark Reese" : "Other");
    const auto isTaken = b.field ("name").getText() == "Dark Reese";
    b.button ("save").onClick();
    b.panel->setVisible (false); // a click on a knob
    b.waitFor ([&b] { return b.told.isNotEmpty(); });
    CHECK (b.told
           == (isTaken ? "Not saved. There is a sound named \"Dark Reese\" already."
                       : "Saved to your library as \"Other\"."));
}

TEST_CASE ("a name the box put in itself goes when another preset is loaded (LIB-09)", "[save][ui]")
{
    Box b;
    const auto load = [&b] (const char* name)
    {
        auto preset = patch::PatchState();
        preset.meta = { { "name", name }, { "tags", nlohmann::json::array() } };
        REQUIRE (b.processor.getPatchBinding().loadPresetJson (patch::toPresetJson (preset)).ok());
        b.open();
    };
    load ("Warm Pad");
    load ("Dark Reese");
    CHECK (b.field ("name").getText() == "Dark Reese");

    b.save ("Dark Reese");
    b.open();
    b.save ("Dark Reese");
    REQUIRE (b.field ("name").getText() == "Dark Reese 2");
    b.open(); // the same sound: the offer stays
    CHECK (b.field ("name").getText() == "Dark Reese 2");
    load ("Init");
    CHECK (b.field ("name").isEmpty());
    CHECK (b.status().isEmpty());
}

TEST_CASE ("keys stay in the Save box while it saves (LIB-09)", "[save][ui]")
{
    Box b;
    CHECK (b.panel->getWantsKeyboardFocus());
    b.field ("name").setText ("Once");
    b.button ("save").onClick();
    CHECK (b.panel->keyPressed (juce::KeyPress (juce::KeyPress::returnKey))); // not the DAW's
    b.waitFor ([&b] { return b.status() != "Saving..."; });
    CHECK (b.panel->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (b.closed == 1);
    CHECK (b.library.list().size() == 1);
}
