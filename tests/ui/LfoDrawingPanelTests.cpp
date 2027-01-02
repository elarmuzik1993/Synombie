// The drawing panel (ENG-20) with the mouse's own events, at the window's sizes, and no window open.
#include "synombie/engine/LfoDrawing.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/schema/Schema.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace synombie;
using Catch::Approx;

namespace
{
/** The editor with LFO 2's drawing panel open, at this scale. */
struct Fixture
{
    explicit Fixture (double scale = 1.0)
        : editor (processor),
          panel (editor.getLfoDrawingPanel())
    {
        const auto& content = editor.getContent();
        editor.setSize (juce::roundToInt (content.getWidth() * scale), juce::roundToInt (content.getHeight() * scale));
        editor.getKnobPage().showGroup ("lfo2");
        press (editor.getKnobPage(), "edit.lfo2");
        REQUIRE (panel.isVisible());
        canvas = panel.findChildWithID ("lfoCanvas");
        REQUIRE (canvas != nullptr);
    }

    static void press (juce::Component& parent, const char* id)
    {
        auto* button = dynamic_cast<juce::Button*> (parent.findChildWithID (id));
        REQUIRE (button != nullptr);
        REQUIRE (button->isEnabled());
        button->onClick();
    }

    void choose (const char* menu, const char* text)
    {
        auto* box = dynamic_cast<juce::ComboBox*> (panel.findChildWithID (menu));
        REQUIRE (box != nullptr);
        box->setText (text, juce::sendNotificationSync);
    }

    /** The mouse is where the window shows this place of the drawing, whatever its scale. */
    juce::MouseEvent at (double x, double y, double fromX, double fromY, int clicks, bool dragged)
    {
        const auto place = [this] (double px, double py)
        {
            const auto inWindow = editor.getLocalPoint (canvas, panel.toCanvas (px, py));
            return canvas->getLocalPoint (&editor, inWindow);
        };
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(),
                 place (x, y),
                 juce::ModifierKeys::leftButtonModifier,
                 1.0f,
                 0.0f,
                 0.0f,
                 0.0f,
                 0.0f,
                 canvas,
                 canvas,
                 now,
                 place (fromX, fromY),
                 now,
                 clicks,
                 dragged };
    }

    void click (double x, double y, int clicks = 1)
    {
        canvas->mouseDown (at (x, y, x, y, clicks, false));
        canvas->mouseUp (at (x, y, x, y, clicks, false));
        if (clicks == 2)
            canvas->mouseDoubleClick (at (x, y, x, y, clicks, false));
    }

    void doubleClick (double x, double y)
    {
        click (x, y);
        click (x, y, 2);
    }

    void drag (double fromX, double fromY, double x, double y)
    {
        canvas->mouseDown (at (fromX, fromY, fromX, fromY, 1, false));
        canvas->mouseDrag (at ((fromX + x) / 2, (fromY + y) / 2, fromX, fromY, 1, true));
        canvas->mouseDrag (at (x, y, fromX, fromY, 1, true));
        canvas->mouseUp (at (x, y, fromX, fromY, 1, true));
    }

    const patch::PatchState& state() { return processor.getPatchBinding().patch().state(); }
    std::vector<patch::LfoPoint> points() { return engine::drawnShape (state(), "lfo2"); }
    std::string shape()
    {
        const auto index = *patch::indexOf ("lfo2.shape");
        return patch::toJsonValue (schema::parameters()[index], state().values[index]).get<std::string>();
    }

    engine::SynthProcessor processor;
    ui::SynthEditor editor;
    ui::LfoDrawingPanel& panel;
    juce::Component* canvas = nullptr;
};

void checkPoint (const patch::LfoPoint& point, double x, double y)
{
    CHECK (point.x == Approx (x).margin (0.002));
    CHECK (point.y == Approx (y).margin (0.01));
}
} // namespace

TEST_CASE ("points are added, moved and removed with the mouse, at every window size (ENG-20)", "[ui][lfo]")
{
    Fixture f (GENERATE (0.6, 1.0, 1.5));
    CHECK (f.state().lfoPoints.empty()); // opening it changes nothing
    CHECK (f.shape() == "sine");

    f.click (0.25, 0.7); // off the line, which is at 0 there
    REQUIRE (f.points().size() == 4);
    checkPoint (f.points()[1], 0.25, 0.7);
    CHECK (f.shape() == "drawn"); // the first change is heard

    f.drag (0.25, 0.7, 0.375, -0.4);
    checkPoint (f.points()[1], 0.375, -0.4);

    f.drag (0.375, -0.4, 0.9, 0.2); // no further than the next point
    checkPoint (f.points()[1], 0.5, 0.2);
    f.drag (0.5, 0.2, 0.25, 0.2);

    f.drag (0.0, -1.0, 0.4, 0.5); // the ends keep their place in the cycle
    checkPoint (f.points()[0], 0.0, 0.5);

    f.doubleClick (0.25, 0.2);
    REQUIRE (f.points().size() == 3);
    checkPoint (f.points()[1], 0.5, 1.0);
    f.doubleClick (0.0, 0.5);
    CHECK (f.points().size() == 3); // but not its ends
}

TEST_CASE ("a line bends when dragged, a level one moves, and a click on it adds a point", "[ui][lfo]")
{
    Fixture f (GENERATE (0.6, 1.0, 1.5));
    f.drag (0.25, 0.0, 0.25, 0.3); // the rising half of the triangle
    REQUIRE (f.points().size() == 3);
    CHECK (f.points()[0].bend == Approx (0.3).margin (0.03));
    f.drag (0.75, 0.0, 0.75, 0.3); // the falling one: up is up there too
    CHECK (f.points()[1].bend == Approx (-0.3).margin (0.03));
    const auto up = engine::lineBetween (f.points()[1], f.points()[2]);
    CHECK (up[up.size() / 2].y > 0.2);

    f.choose ("lfoStarters", "8 steps");
    REQUIRE (f.points().size() == 16);
    f.drag (0.1875, -1.0, 0.1875, 0.25); // the second step
    checkPoint (f.points()[2], 0.125, 0.25);
    checkPoint (f.points()[3], 0.25, 0.25);
    checkPoint (f.points()[1], 0.125, 1.0);

    f.choose ("lfoStarters", "Ramp down");
    REQUIRE (f.points().size() == 2);
    f.click (0.5, 0.0);
    REQUIRE (f.points().size() == 3);
    checkPoint (f.points()[1], 0.5, 0.0);
    f.doubleClick (0.25, 0.5); // the second click does not take back the first
    CHECK (f.points().size() == 4);
}

TEST_CASE ("points go to the grid, or anywhere with it off", "[ui][lfo]")
{
    Fixture f;
    f.choose ("lfoGrid", "4");
    f.click (0.29, 0.8);
    checkPoint (f.points()[1], 0.25, 0.8);
    f.choose ("lfoGrid", "Off");
    f.click (0.61, -0.8);
    checkPoint (f.points()[3], 0.61, -0.8);
    f.choose ("lfoGrid", "16");
    f.click (0.9, 0.9);
    checkPoint (f.points()[4], 0.875, 0.9);

    // The two at one place are a jump.
    f.choose ("lfoStarters", "Triangle");
    f.click (0.505, -0.5);
    REQUIRE (f.points().size() == 4);
    checkPoint (f.points()[2], 0.5, -0.5);
    CHECK (patch::checkLfoPoints ("lfo2", patch::toJson (f.points())).ok());
}

TEST_CASE ("no more points than fit", "[ui][lfo]")
{
    Fixture f;
    f.choose ("lfoStarters", "16 steps");
    REQUIRE (f.points().size() == schema::maxLfoPoints);
    f.click (0.53, 0.0);
    CHECK (f.points().size() == schema::maxLfoPoints);
    CHECK (dynamic_cast<juce::Label*> (f.panel.findChildWithID ("lfoHint"))->getText().contains ("32/32"));
    f.drag (0.53, 1.0, 0.53, 0.5); // and what is there still moves
    CHECK (f.points()[16].y == Approx (0.5).margin (0.02));
}

TEST_CASE ("the panel's undo takes back what was drawn, one change at a time, and the shape", "[ui][lfo]")
{
    Fixture f;
    auto* undo = dynamic_cast<juce::Button*> (f.panel.findChildWithID ("lfoUndo"));
    REQUIRE (undo != nullptr);
    CHECK_FALSE (undo->isEnabled());
    const auto triangle = f.points();

    f.drag (0.25, 0.7, 0.25, 0.5); // added and dragged is one change
    const auto first = f.points();
    f.choose ("lfoStarters", "8 steps");
    f.click (0.25, 0.7);
    f.click (0.25, 0.7); // on the point it made: nothing to take back

    undo->onClick();
    CHECK (f.points().size() == 16);
    undo->onClick();
    CHECK (f.points() == first);
    CHECK (f.shape() == "drawn");
    undo->onClick();
    CHECK (f.points() == triangle);
    CHECK (f.shape() == "sine");
    CHECK_FALSE (undo->isEnabled());

    // A shape chosen from the menu meanwhile is the user's.
    f.click (0.25, 0.7);
    const std::vector<patch::ParamEdit> saw { { "lfo2.shape", "saw" } };
    f.processor.getPatchBinding().edit ([&] (patch::Patch& p) { return p.setParams (saw); });
    undo->onClick();
    CHECK (f.points() == triangle);
    CHECK (f.shape() == "saw");
}

TEST_CASE ("a change by the AI shows while the panel is open, and is not the panel's to undo", "[ui][lfo]")
{
    Fixture f;
    f.click (0.25, 0.7);
    const auto theirs = nlohmann::json::parse ("[[0, 0.5], [0.5, -0.5, 0.2], [1, 0.5]]");
    f.processor.getPatchBinding().edit ([&] (patch::Patch& p) { return p.setLfoPoints ("lfo2", theirs); });
    f.panel.refresh();
    CHECK_FALSE (dynamic_cast<juce::Button*> (f.panel.findChildWithID ("lfoUndo"))->isEnabled());

    f.drag (0.5, -0.5, 0.5, 0.25); // it is their point that is there now
    REQUIRE (f.points().size() == 3);
    checkPoint (f.points()[1], 0.5, 0.25);
}

TEST_CASE ("a drag is heard before the mouse is let go, at the timer's pace", "[ui][lfo]")
{
    Fixture f;
    f.canvas->mouseDown (f.at (0.5, 1.0, 0.5, 1.0, 1, false));
    f.canvas->mouseDrag (f.at (0.5, 0.0, 0.5, 1.0, 1, true));
    CHECK (f.state().lfoPoints.empty()); // not on every mouse move
    f.panel.refresh();
    CHECK (f.points()[1].y == Approx (0.0).margin (0.01));
    f.canvas->mouseDrag (f.at (0.5, -0.5, 0.5, 1.0, 1, true));
    f.canvas->mouseUp (f.at (0.5, -0.5, 0.5, 1.0, 1, true));
    CHECK (f.points()[1].y == Approx (-0.5).margin (0.01));
    Fixture::press (f.panel, "lfoUndo"); // the whole drag is one change
    CHECK (f.points()[1].y == Approx (1.0).margin (1e-9));
}

TEST_CASE ("the panel lies under the LFOs, follows their tabs and closes", "[ui][window][lfo]")
{
    Fixture f;
    auto& page = f.editor.getKnobPage();
    const auto size = f.editor.getBounds();
    const auto lfos = page.getGroupBounds ("lfo2") + page.getPosition();
    CHECK_FALSE (f.panel.getBounds().intersects (lfos)); // so the rate can be turned while drawing
    CHECK (f.editor.getContent().getLocalBounds().contains (f.panel.getBounds()));
    CHECK (f.panel.getHeight() > 280);
    CHECK (f.panel.getWidth() == page.getWidth());
    f.processor.getChat().setOn (! f.processor.getChat().isOn()); // the cards move
    f.editor.followChatSwitch();
    CHECK_FALSE (f.panel.getBounds().intersects (page.getGroupBounds ("lfo2") + page.getPosition()));
    CHECK (f.panel.getHeight() > 280);
    CHECK (f.panel.getWidth() == page.getWidth());
    CHECK (f.panel.getLfo() == "lfo2");

    page.showGroup ("lfo4");
    CHECK (f.panel.getLfo() == "lfo4");
    page.showGroup ("env2");
    CHECK (f.panel.getLfo() == "lfo4");
    CHECK (page.findChildWithID ("edit.lfo4")->isVisible());
    CHECK_FALSE (page.findChildWithID ("edit.lfo2")->isVisible());

    Fixture::press (f.panel, "lfoClose");
    CHECK_FALSE (f.panel.isVisible());
    CHECK (f.editor.getBounds() == size);
    page.showGroup ("lfo1");
    CHECK_FALSE (f.panel.isVisible());
}

TEST_CASE ("a synced LFO's cycle is counted in beats", "[engine][lfo]")
{
    patch::Patch p;
    CHECK (engine::beatsPerCycle (p.state(), "lfo1", 4.0) == Approx (0.0));
    const std::vector<patch::ParamEdit> edits { { "lfo1.sync", "2bar" }, { "lfo2.sync", "1/4d" } };
    REQUIRE (p.setParams (edits).ok());
    CHECK (engine::beatsPerCycle (p.state(), "lfo1", 3.0) == Approx (6.0));
    CHECK (engine::beatsPerCycle (p.state(), "lfo2", 4.0) == Approx (1.5));
    CHECK (engine::beatsPerCycle (p.state(), "osc1", 4.0) == Approx (0.0));
}
