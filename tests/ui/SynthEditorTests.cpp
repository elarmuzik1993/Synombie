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

TEST_CASE ("the window is at most 720 px tall, with the chat on or off", "[ui][window]")
{
    engine::SynthProcessor p;
    REQUIRE (p.getChat().setOn (GENERATE (true, false)));
    SynthEditor editor (p);
    CHECK (editor.getContent().getHeight() <= 720);
    CHECK (editor.getContent().getWidth() <= 1360);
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

TEST_CASE ("the header shows the instance's name, and typing one keeps it (HST-04)", "[ui][mcp]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto* name = dynamic_cast<juce::Label*> (editor.getContent().findChildWithID ("instanceName"));
    REQUIRE (name != nullptr);
    CHECK (name->getText() == "name it"); // the title says SYNOMBIE already
    CHECK (editor.getContent().getLocalBounds().contains (name->getBounds()));

    name->setText ("Wobble", juce::sendNotificationSync);
    CHECK (p.getInstanceName() == "Wobble");
    CHECK (name->getText() == "Wobble");
    CHECK (name->getAlpha() == Catch::Approx (1.0f)); // no longer dimmed, as "name it" is
    name->setText ({}, juce::sendNotificationSync);
    CHECK (p.getInstanceName() == "SYNOMBIE");
    CHECK (name->getText() == "name it");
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

    const std::array ids { "instanceName", "connect", "history", "saveSound", "library", "chatSwitch" };
    for (std::size_t i = 1; i < ids.size(); ++i)
    {
        INFO (ids[i]);
        CHECK (child (content, ids[i]).isVisible());
        CHECK (child (content, ids[i - 1]).getRight() <= child (content, ids[i]).getX());
    }
}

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

    CHECK (own.getAlpha() == Catch::Approx (1.0f));
    own.setText ("Bass of the second verse", juce::sendNotificationSync); // typed: the label has it already
    const auto wide = own.getWidth();
    own.setText ("Bass", juce::sendNotificationSync);
    CHECK (own.getWidth() < wide);
    const auto narrow = own.getWidth();
    own.showEditor(); // room to type a longer one
    CHECK (own.getWidth() > narrow);
    CHECK_FALSE (sound.isVisible());
    own.hideEditor (true);
    CHECK (own.getWidth() == narrow);
    CHECK (sound.isVisible());

    own.setText (juce::String::repeatedString ("W", 64), juce::sendNotificationSync);
    CHECK (own.getRight() <= sound.getX());
    CHECK (sound.getWidth() > 0);
    CHECK (sound.getRight() <= child (content, "connect").getX());

    own.setText ("midnight reese", juce::sendNotificationSync);
    CHECK_FALSE (sound.isVisible());
}
