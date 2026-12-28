// The window (docs/plans/2026-12-26-usability-pass.md): it fits a laptop, scales as a whole, and
// keeps the size the user gave it. No window is opened.
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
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

TEST_CASE ("a new token is asked for twice, and changes the lines to paste (NFR-07)", "[ui][mcp]")
{
    engine::SynthProcessor p;
    SynthEditor editor (p);
    auto& panel = editor.getMcpPanel();
    const auto button = [&panel] (const char* id) -> juce::TextButton&
    {
        auto* b = dynamic_cast<juce::TextButton*> (panel.findChildWithID (id));
        REQUIRE (b != nullptr);
        return *b;
    };
    const auto line = [&panel] (const char* id)
    { return dynamic_cast<juce::TextEditor&> (*panel.findChildWithID (id)).getText(); };
    CHECK_FALSE (button ("newToken").isVisible()); // nothing to cut off
    CHECK (line ("claudeCode").isEmpty());

    button ("toggle").onClick();
    if (! p.getMcpHub().getServer().isRunning())
        SKIP ("ports 47800 to 47809 are all taken here");
    const juce::String first (p.getMcpHub().getToken());
    CHECK (line ("claudeCode").contains (first));
    CHECK (line ("antigravity").contains (first));
    CHECK (panel.getLocalBounds().contains (button ("newToken").getBounds()));
    CHECK_FALSE (button ("newToken").getBounds().intersects (button ("toggle").getBounds()));

    button ("newToken").onClick();
    CHECK (juce::String (p.getMcpHub().getToken()) == first); // only asked so far
    panel.reopen();
    button ("newToken").onClick(); // and forgotten when the panel is opened again
    CHECK (juce::String (p.getMcpHub().getToken()) == first);
    button ("newToken").onClick();
    const juce::String second (p.getMcpHub().getToken());
    CHECK (second != first);
    CHECK (line ("claudeCode").contains (second));
    CHECK_FALSE (line ("antigravity").contains (first));

    p.getMcpHub().renewToken(); // in another window
    panel.refresh();
    CHECK (line ("claudeCode").contains (juce::String (p.getMcpHub().getToken())));

    button ("toggle").onClick();
    CHECK_FALSE (p.getMcpHub().getServer().isRunning());
    CHECK (line ("claudeCode").isEmpty());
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
    name->setText ({}, juce::sendNotificationSync);
    CHECK (p.getInstanceName() == "SYNOMBIE");
    CHECK (name->getText() == "name it");
}
