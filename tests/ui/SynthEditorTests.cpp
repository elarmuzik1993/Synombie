// The window (docs/plans/2026-12-26-usability-pass.md): it fits a laptop, scales as a whole, and
// keeps the size the user gave it. No window is opened.
#include "synombie/engine/McpTools.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

using namespace synombie;
using ui::SynthEditor;

TEST_CASE ("the window is 1268 x 780 with the chat on or off", "[ui][window]")
{
    engine::SynthProcessor p;
    REQUIRE (p.getChat().setOn (GENERATE (true, false)));
    SynthEditor editor (p);
    CHECK (editor.getContent().getHeight() == 780);
    CHECK (editor.getContent().getWidth() == 1268);
}

TEST_CASE ("a new editor shows no chat until its switch is pressed (CHT-06)", "[ui][chat][window]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto& content = editor.getContent();
    const auto* status = dynamic_cast<juce::Label*> (content.findChildWithID ("status"));
    auto* chatSwitch = dynamic_cast<juce::ToggleButton*> (content.findChildWithID ("chatSwitch"));
    REQUIRE (status != nullptr);
    REQUIRE (chatSwitch != nullptr);
    CHECK_FALSE (editor.getChatArea().isVisible());
    CHECK_FALSE (chatSwitch->getToggleState());
    CHECK (status->getText().contains ("Connect")); // a new user finds out that an AI can make the sounds
    CHECK (status->getText().contains ("Chat"));
    CHECK (status->getText().contains ("AI"));

    chatSwitch->setToggleState (true, juce::sendNotificationSync);
    CHECK (editor.getChatArea().isVisible());
    CHECK (status->getText().contains ("describe a sound"));
}

TEST_CASE ("the foot of the window has the status line and the logo", "[ui][window]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto& content = editor.getContent();
    const auto* logo = content.findChildWithID ("logo");
    const auto* status = content.findChildWithID ("status");
    REQUIRE (logo != nullptr);
    REQUIRE (status != nullptr);

    const auto foot = content.getLocalBounds().removeFromBottom (36);
    for (const auto* c : { logo, status })
    {
        CHECK (c->isVisible());
        CHECK (foot.contains (c->getBounds()));
        for (const auto* other : content.getChildren())
            if (other != c && other->isVisible())
            {
                INFO (other->getComponentID().toStdString());
                CHECK_FALSE (c->getBounds().intersects (other->getBounds()));
            }
    }
    CHECK (logo->getHeight() == 14);
    CHECK (std::abs (logo->getWidth() - 160) <= 1); // the picture's own shape
    // JUCE's resize corner keeps its 18 px in a small window, where they cover more of what is designed.
    const auto corner = juce::roundToInt (std::ceil (18.0 / SynthEditor::smallestScale));
    CHECK_FALSE (
        content.getLocalBounds().removeFromRight (corner).removeFromBottom (corner).intersects (logo->getBounds()));
    CHECK (logo->getTitle() == "Monolit Beatz");
}

TEST_CASE ("the whole editor scales with the window", "[ui][window]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    const auto scale = GENERATE (0.6, 1.0, 1.5);
    const auto& content = editor.getContent();
    editor.setSize (juce::roundToInt (content.getWidth() * scale), juce::roundToInt (content.getHeight() * scale));
    CHECK (editor.getScale() == Catch::Approx (scale).margin (0.001));

    for (auto* c : content.getChildren())
        if (c->isVisible())
        {
            INFO (c->getComponentID().toStdString());
            CHECK (editor.getLocalBounds().expanded (1).contains (editor.getLocalArea (&content, c->getBounds())));
        }
    CHECK (editor.getLocalArea (&content, content.getLocalBounds()).getHeight()
           == Catch::Approx (editor.getHeight()).margin (1.0));
}

TEST_CASE ("the window opens at the user's size, or as large as the screen allows", "[ui][window]")
{
    const juce::Rectangle<int> designed (0, 0, 1348, 720), none;
    CHECK (SynthEditor::openingScale (1.2, designed, none) == Catch::Approx (1.2));
    CHECK (SynthEditor::openingScale (1.0, designed, { 0, 0, 1440, 875 }) == Catch::Approx (1.0));
    const auto small = SynthEditor::openingScale (1.0, designed, { 0, 0, 1366, 728 });
    CHECK (small * 720 <= 728 - 80);
    CHECK (small > 0.85);
    CHECK (SynthEditor::openingScale (0.01, designed, none) == Catch::Approx (SynthEditor::smallestScale));
    CHECK (SynthEditor::openingScale (9.0, designed, none) == Catch::Approx (SynthEditor::largestScale));
    CHECK (SynthEditor::openingScale (std::numeric_limits<double>::quiet_NaN(), designed, none) == Catch::Approx (1.0));
}

TEST_CASE ("a new instance opens at the size the last one was given", "[ui][window]")
{
    const auto settings = std::make_shared<storage::UserSettings>();
    engine::SynthProcessor p (settings), q (settings);
    {
        SynthEditor editor (p);
        editor.rememberSize();
        CHECK (settings->getWindowScale() == Catch::Approx (1.0)); // opening is no choice
        editor.setSize (juce::roundToInt (editor.getContent().getWidth() * 0.62),
                        juce::roundToInt (editor.getContent().getHeight() * 0.62)); // fits any screen
        editor.rememberSize();
    }
    CHECK (SynthEditor (q).getScale() == Catch::Approx (0.62).margin (0.001));
}

TEST_CASE ("Connect opens the MCP panel over the knobs and closes it again (MCP-05)", "[ui][window][mcp]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto* connect = dynamic_cast<juce::TextButton*> (editor.getContent().findChildWithID ("connect"));
    REQUIRE (connect != nullptr);
    auto& panel = editor.getMcpPanel();
    CHECK_FALSE (panel.isVisible());

    connect->onClick();
    CHECK (panel.isVisible());
    CHECK (editor.getContent().getLocalBounds().contains (panel.getBounds()));
    CHECK (editor.getContent().getIndexOfChildComponent (&panel)
           > editor.getContent().getIndexOfChildComponent (&editor.getModulationPanel()));
    connect->onClick();
    CHECK_FALSE (panel.isVisible());
    CHECK_FALSE (p.getMcpHub().getServer().isRunning()); // looking starts nothing
}

namespace
{
juce::Component& child (juce::Component& of, const char* id)
{
    auto* found = of.findChildWithID (id);
    REQUIRE (found != nullptr);
    return *found;
}

void press (juce::Component& button)
{
    dynamic_cast<juce::Button&> (button).onClick();
}
} // namespace

TEST_CASE ("Save opens its box, and only one box is open (LIB-09)", "[save][ui][window]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto& content = editor.getContent();
    auto& box = editor.getSavePanel();
    CHECK_FALSE (box.isVisible());

    press (child (content, "saveSound"));
    CHECK (box.isVisible());
    CHECK (content.getLocalBounds().contains (box.getBounds()));
    CHECK (box.getY() >= child (content, "saveSound").getBottom());

    press (child (content, "connect"));
    CHECK_FALSE (box.isVisible());
    CHECK (editor.getMcpPanel().isVisible());

    press (child (content, "saveSound"));
    CHECK (box.isVisible());
    CHECK_FALSE (editor.getMcpPanel().isVisible());

    press (child (box, "cancel"));
    CHECK_FALSE (box.isVisible());
    press (child (content, "saveSound"));
    press (child (content, "saveSound"));
    CHECK_FALSE (box.isVisible());
}

TEST_CASE ("a click on a knob closes the Save box and keeps its text (LIB-09)", "[save][ui][window]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto& box = editor.getSavePanel();
    press (child (editor.getContent(), "saveSound"));
    auto& name = dynamic_cast<juce::TextEditor&> (child (box, "name"));
    name.setText ("Dark");

    const auto clickOn = [&editor] (juce::Component& at)
    {
        const auto now = juce::Time::getCurrentTime();
        editor.mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(),
                            {},
                            {},
                            0.0f,
                            0.0f,
                            0.0f,
                            0.0f,
                            0.0f,
                            &at,
                            &at,
                            now,
                            {},
                            now,
                            1,
                            false });
    };
    clickOn (name);
    CHECK (box.isVisible());
    clickOn (editor.getKnobPage());
    CHECK_FALSE (box.isVisible());

    press (child (editor.getContent(), "saveSound"));
    CHECK (box.isVisible());
    CHECK (name.getText() == "Dark");
}

TEST_CASE ("Save is there with the chat off, and the header has room for it (LIB-09)", "[save][ui][window]")
{
    engine::SynthProcessor p;
    REQUIRE (p.getChat().setOn (GENERATE (true, false)));
    SynthEditor editor (p);
    auto& content = editor.getContent();
    press (child (content, "saveSound"));
    CHECK (editor.getSavePanel().isVisible());

    const std::array ids { "soundName", "connect", "history", "saveSound", "library", "chatSwitch" };
    for (std::size_t i = 1; i < ids.size(); ++i)
    {
        INFO (ids[i]);
        CHECK (child (content, ids[i]).isVisible());
        CHECK (child (content, ids[i - 1]).getRight() <= child (content, ids[i]).getX());
    }
}

TEST_CASE ("the header shows the sound's name only, whatever the window is called (SND-06)", "[ui][mcp][name]")
{
    engine::SynthProcessor p;
    engine::McpTools tools (p.getPatchBinding());
    p.renameInstance ("Test");
    SynthEditor editor (p);
    auto& content = editor.getContent();
    auto& sound = dynamic_cast<juce::Label&> (child (content, "soundName"));
    CHECK (content.findChildWithID ("instanceName") == nullptr);
    CHECK (sound.getText() == "name this sound");
    CHECK (sound.getAlpha() < 1.0f);

    REQUIRE_FALSE (tools.call ("name_sound", R"({"name":"Midnight Reese"})").isError);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300); // the header's timer
    CHECK (sound.getText() == "Midnight Reese");
    CHECK (sound.getAlpha() == Catch::Approx (1.0f));
    CHECK (p.getInstanceName() == "Test");

    juce::MemoryBlock project;
    p.getStateInformation (project);
    engine::SynthProcessor reopened;
    reopened.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (reopened.getSoundName() == "Midnight Reese");
    CHECK (reopened.getInstanceName() == "Test");
}

TEST_CASE ("a name typed in the header is the sound's (SND-06)", "[ui][save][name]")
{
    engine::SynthProcessor p;
    auto& binding = p.getPatchBinding();
    REQUIRE (binding.loadPresetJson (R"({"format":"aisynth-preset","version":1,"meta":{"name":"Warm Pad"}})").ok());
    SynthEditor editor (p);
    auto& content = editor.getContent();
    auto& sound = dynamic_cast<juce::Label&> (child (content, "soundName"));
    REQUIRE (sound.getText() == "Warm Pad");
    const auto values = binding.patch().state().values;

    sound.setText ("  Cold\nPad ", juce::sendNotificationSync);
    CHECK (sound.getText() == "Cold Pad"); // one line
    CHECK (p.getSoundName() == "Cold Pad");
    CHECK (patch::originOf (binding.patch().state()) == "Warm Pad"); // what a save writes as the parent
    CHECK (binding.patch().state().values == values);
    CHECK_FALSE (binding.patch().newestStep().has_value());
    press (child (content, "saveSound"));
    CHECK (dynamic_cast<juce::TextEditor&> (child (editor.getSavePanel(), "name")).getText() == "Cold Pad");

    sound.setText (juce::String::repeatedString ("W", 80), juce::sendNotificationSync);
    CHECK (p.getSoundName() == std::string (64, 'W'));
    CHECK (sound.getRight() <= child (content, "connect").getX());

    sound.showEditor();
    sound.getCurrentTextEditor()->setText ("Half ty", false); // told, a label without a window's focus stops editing
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300); // the timer leaves it alone
    REQUIRE (sound.isBeingEdited());
    CHECK (sound.getCurrentTextEditor()->getText() == "Half ty");
    sound.hideEditor (true);

    sound.setText ({}, juce::sendNotificationSync);
    CHECK (p.getSoundName().empty());
    CHECK (sound.getText() == "name this sound");
    sound.showEditor(); // not to be typed over
    CHECK (sound.getCurrentTextEditor()->isEmpty());
    sound.hideEditor (false);
    CHECK (p.getSoundName().empty());
}

TEST_CASE ("Reject brings back the earlier name, also over a typed one (SND-06, PAT-05)", "[ui][name]")
{
    engine::SynthProcessor p;
    p.renameSound ("Before");
    const auto turn = [&p] (bool begins)
    {
        return p.getPatchBinding().edit (
            [begins] (patch::Patch& now)
            {
                begins ? now.begin ("a turn") : now.reject();
                return now.inTransaction();
            });
    };
    REQUIRE (turn (true));
    p.renameSound ("During");
    CHECK (p.getSoundName() == "During");
    REQUIRE_FALSE (turn (false));
    CHECK (p.getSoundName() == "Before");
}
