#include "synombie/ui/LfoDrawingPanel.h"

#include "synombie/engine/LfoDrawing.h"
#include "synombie/patch/LfoPoints.h"
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace synombie::ui
{

namespace
{
constexpr int padding = 8;
constexpr int row = 26;
constexpr int hintHeight = 20;
constexpr float edge = 10.0f;      // around the drawing, so a point at its end can be held
constexpr float pointReach = 9.0f; // how near a click has to be
constexpr float lineReach = 7.0f;
constexpr float clickSlack = 3.0f; // a press that moves less is a click
constexpr double level = 1.0e-3;   // a line that rises less has nothing to bend: it moves
constexpr std::size_t mostSteps = 200;
constexpr double mostBeats = 32.0; // more would be a fence

const std::array<int, 4> grids { 0, 4, 8, 16 };

enum Starter
{
    triangle = 1,
    rampDown,
    eightSteps,
    sixteenSteps
};

/** On and off by turns: each step is a level line, to be dragged where it should be. */
std::vector<patch::LfoPoint> gate (std::size_t steps)
{
    std::vector<double> levels;
    for (std::size_t i = 0; i < steps; ++i)
        levels.push_back (i % 2 == 0 ? 1.0 : -1.0);
    return patch::heldSteps (levels);
}
} // namespace

LfoDrawingPanel::LfoDrawingPanel (engine::PatchBinding& patchBinding)
    : binding (patchBinding)
{
    title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    hint.setFont (juce::FontOptions (13.0f));
    gridLabel.setJustificationType (juce::Justification::centredRight);

    for (std::size_t i = 0; i < grids.size(); ++i)
        grid.addItem (grids[i] == 0 ? juce::String ("Off") : juce::String (grids[i]), static_cast<int> (i) + 1);
    grid.setSelectedId (3, juce::dontSendNotification); // 8
    grid.setTitle ("Grid");
    grid.setTooltip ("New and moved points go to these parts of the cycle");
    grid.onChange = [this] { canvas.repaint(); };

    starters.setTextWhenNothingSelected ("Start from...");
    starters.addItem ("Triangle", triangle);
    starters.addItem ("Ramp down", rampDown);
    starters.addItem ("8 steps", eightSteps);
    starters.addItem ("16 steps", sixteenSteps);
    starters.setTitle ("Start from");
    starters.setTooltip ("Puts one of these in place of the drawing");
    starters.onChange = [this]
    {
        const auto choice = starters.getSelectedId();
        starters.setSelectedId (0, juce::dontSendNotification); // a menu of things to do, not a setting
        startFrom (choice);
    };

    undoButton.setTooltip ("Take back the last change drawn here");
    undoButton.onClick = [this] { undo(); };
    closeButton.onClick = [this]
    {
        if (onClose)
            onClose();
    };

    canvas.setTitle ("The LFO's shape");
    canvas.setComponentID ("lfoCanvas");
    grid.setComponentID ("lfoGrid");
    starters.setComponentID ("lfoStarters");
    undoButton.setComponentID ("lfoUndo");
    closeButton.setComponentID ("lfoClose");
    hint.setComponentID ("lfoHint");
    for (auto* child : std::initializer_list<juce::Component*> { &title, &gridLabel, &grid, &starters, &undoButton,
                                                                 &closeButton, &canvas, &hint })
        addAndMakeVisible (child);
    open ("lfo1");
}

LfoDrawingPanel::~LfoDrawingPanel()
{
    stopTimer();
}

void LfoDrawingPanel::open (const juce::String& name)
{
    if (gesture && unsent)
        send();
    gesture.reset();
    unsent = false;
    lfo = name.toStdString();
    title.setText (juce::String (schema::groupName (lfo)) + " shape", juce::dontSendNotification);
    steps.clear();
    points = engine::drawnShape (binding.patch().state(), lfo);
    showState();
}

void LfoDrawingPanel::visibilityChanged()
{
    if (isVisible())
        startTimerHz (refreshHz);
    else
        stopTimer();
}

double LfoDrawingPanel::shapeValue() const
{
    return binding.patch().state().value (lfo + ".shape");
}

void LfoDrawingPanel::refresh()
{
    if (gesture)
    {
        if (unsent)
            send();
    }
    else if (auto now = engine::drawnShape (binding.patch().state(), lfo); now != points)
    {
        points = std::move (now);
        steps.clear(); // Undo would take back what was made elsewhere
    }
    showState();
}

void LfoDrawingPanel::showState()
{
    const auto& state = binding.patch().state();
    const auto* shape = schema::find (lfo + ".shape");
    playing = shape != nullptr && patch::toJsonValue (*shape, shapeValue()) == "drawn";
    beats = engine::beatsPerCycle (state, lfo, binding.songTempo().beatsPerBar);
    undoButton.setEnabled (! steps.empty());

    juce::String text;
    if (points.size() >= schema::maxLfoPoints)
        text = "That is all the points there are: double-click one to remove it.";
    else if (! playing)
        text = "Not playing yet: changing it switches the LFO's shape to Drawn.";
    else
        text = "Click to add a point, drag to move it, double-click to remove it. Drag a line to bend it.";
    hint.setText (text + "  " + juce::String (points.size()) + "/" + juce::String (schema::maxLfoPoints),
                  juce::dontSendNotification);
    canvas.repaint();
}

juce::Point<float> LfoDrawingPanel::toCanvas (double x, double y) const
{
    const auto area = canvas.getLocalBounds().toFloat().reduced (edge);
    return { area.getX() + static_cast<float> (x) * area.getWidth(),
             area.getCentreY() - static_cast<float> (y) * area.getHeight() * 0.5f };
}

patch::LfoPoint LfoDrawingPanel::fromCanvas (juce::Point<float> position) const
{
    const auto area = canvas.getLocalBounds().toFloat().reduced (edge);
    if (area.isEmpty())
        return {};
    return { juce::jlimit (0.0, 1.0, static_cast<double> ((position.x - area.getX()) / area.getWidth())),
             juce::jlimit (-1.0, 1.0, static_cast<double> ((area.getCentreY() - position.y) / area.getHeight() * 2.0f)),
             0.0 };
}

double LfoDrawingPanel::snapped (double x) const
{
    const auto parts = grids[static_cast<std::size_t> (juce::jlimit (1, 4, grid.getSelectedId()) - 1)];
    return parts == 0 ? x : std::round (x * parts) / parts;
}

std::optional<std::size_t> LfoDrawingPanel::pointAt (juce::Point<float> position) const
{
    std::optional<std::size_t> nearest;
    auto reach = pointReach;
    for (std::size_t i = 0; i < points.size(); ++i)
        if (const auto away = toCanvas (points[i].x, points[i].y).getDistanceFrom (position); away <= reach)
        {
            nearest = i;
            reach = away;
        }
    return nearest;
}

std::optional<std::size_t> LfoDrawingPanel::lineAt (juce::Point<float> position) const
{
    std::optional<std::size_t> nearest;
    auto reach = lineReach;
    for (std::size_t i = 0; i + 1 < points.size(); ++i)
    {
        if (! (points[i + 1].x > points[i].x))
            continue; // a jump has no bend
        const auto line = engine::lineBetween (points[i], points[i + 1]);
        for (std::size_t p = 0; p + 1 < line.size(); ++p)
        {
            juce::Point<float> on;
            const juce::Line<float> part { toCanvas (line[p].x, line[p].y), toCanvas (line[p + 1].x, line[p + 1].y) };
            if (const auto away = part.getDistanceFromPoint (position, on); away <= reach)
            {
                nearest = i;
                reach = away;
            }
        }
    }
    return nearest;
}

std::optional<std::size_t> LfoDrawingPanel::add (juce::Point<float> position)
{
    if (points.size() >= schema::maxLfoPoints)
        return std::nullopt;
    auto point = fromCanvas (position);
    const auto after =
        std::find_if (points.begin() + 1, points.end() - 1, [&] (const auto& p) { return p.x > point.x; });
    point.x = juce::jlimit ((after - 1)->x, after->x, snapped (point.x));
    return static_cast<std::size_t> (points.insert (after, point) - points.begin());
}

void LfoDrawingPanel::showCursor (juce::Point<float> position)
{
    canvas.setMouseCursor (pointAt (position)      ? juce::MouseCursor::DraggingHandCursor
                               : lineAt (position) ? juce::MouseCursor::UpDownResizeCursor
                                                   : juce::MouseCursor::CrosshairCursor);
}

void LfoDrawingPanel::beginGesture (juce::Point<float> position, bool secondClick)
{
    refresh(); // so it starts from what the patch has now
    gesture = Gesture { points, pointAt (position), std::nullopt, position, secondClick };
    addedByClick = secondClick && addedByClick;
    shapeBefore = shapeValue();
    if (gesture->point)
        return;
    gesture->line = lineAt (position);
    if (gesture->line || secondClick)
        return; // a click adds a point to a line, once it is known to be one
    gesture->point = add (position);
    addedByClick = gesture->point.has_value();
    unsent = addedByClick;
    showState();
}

void LfoDrawingPanel::drag (juce::Point<float> position)
{
    if (! gesture || (! gesture->moved && position.getDistanceFrom (gesture->from) < clickSlack))
        return;
    gesture->moved = true;
    const auto to = fromCanvas (position);
    if (gesture->point)
    {
        const auto i = *gesture->point;
        auto& point = points[i];
        point.y = to.y;
        if (i > 0 && i + 1 < points.size()) // the ends stay at the ends
            point.x = juce::jlimit (points[i - 1].x, points[i + 1].x, snapped (to.x));
    }
    else if (gesture->line)
    {
        const auto i = *gesture->line;
        const auto from = fromCanvas (gesture->from);
        const auto& a = gesture->before[i];
        const auto& b = gesture->before[i + 1];
        const auto up = to.y - from.y;
        if (std::abs (b.y - a.y) < level)
        {
            points[i].y = juce::jlimit (-1.0, 1.0, a.y + up);
            points[i + 1].y = juce::jlimit (-1.0, 1.0, b.y + up);
        }
        else // its middle goes about as far as the mouse; no quicker on a line that hardly rises
        {
            const auto rise = std::copysign (std::max (std::abs (b.y - a.y), 0.2), b.y - a.y);
            points[i].bend = juce::jlimit (-1.0, 1.0, a.bend + 2.0 * up / rise);
        }
    }
    unsent = true;
    canvas.repaint();
}

void LfoDrawingPanel::endGesture (juce::Point<float> position)
{
    if (! gesture)
        return;
    if (! gesture->moved && gesture->line && ! gesture->secondClick)
        addedByClick = add (position).has_value();
    else if (gesture->moved)
        addedByClick = false;

    const auto before = std::move (gesture->before);
    gesture.reset();
    if (points != before)
    {
        if (steps.size() >= mostSteps)
            steps.erase (steps.begin());
        steps.push_back ({ before, shapeBefore });
        send();
    }
    unsent = false;
    showState();
}

void LfoDrawingPanel::remove (juce::Point<float> position)
{
    if (std::exchange (addedByClick, false))
        return; // the first click of these two made it
    const auto at = pointAt (position);
    if (! at || *at == 0 || *at + 1 >= points.size())
        return; // a shape keeps its ends
    auto fewer = points;
    fewer.erase (fewer.begin() + static_cast<std::ptrdiff_t> (*at));
    change (std::move (fewer));
}

void LfoDrawingPanel::startFrom (int choice)
{
    switch (choice)
    {
        case triangle:
            return change (engine::drawnShape (patch::PatchState(), lfo));
        case rampDown:
            return change ({ { 0.0, 1.0, 0.0 }, { 1.0, -1.0, 0.0 } });
        case eightSteps:
            return change (gate (8));
        case sixteenSteps:
            return change (gate (16));
        default:
            return;
    }
}

void LfoDrawingPanel::change (Points next)
{
    refresh();
    if (steps.size() >= mostSteps)
        steps.erase (steps.begin());
    steps.push_back ({ points, shapeValue() });
    points = std::move (next);
    send();
    showState();
}

void LfoDrawingPanel::send()
{
    unsent = false;
    const auto result = binding.setLfoPoints (lfo, points);
    jassertquiet (result.ok()); // the panel keeps its points as the patch wants them
}

void LfoDrawingPanel::undo()
{
    refresh();
    if (steps.empty())
        return;
    const auto step = std::move (steps.back());
    steps.pop_back();
    // The shape too, if a drawing is what plays: one chosen from the menu since is not taken back.
    const auto shape = playing ? step.shape : shapeValue();
    points = step.points;
    binding.setLfoPoints (lfo, points, shape);
    showState();
}

void LfoDrawingPanel::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId)); // it lies over the knobs
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::outlineColourId));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.0f, 1.0f);
}

void LfoDrawingPanel::paintCanvas (juce::Graphics& g)
{
    const auto text = getLookAndFeel().findColour (juce::GroupComponent::textColourId);
    const auto line =
        getLookAndFeel().findColour (juce::Slider::thumbColourId).withMultipliedAlpha (playing ? 1.0f : 0.5f);
    g.fillAll (getLookAndFeel().findColour (juce::TextEditor::backgroundColourId));

    const auto top = toCanvas (0.0, 1.0).y, bottom = toCanvas (0.0, -1.0).y;
    const auto upright = [&] (double x, float strength)
    {
        g.setColour (text.withAlpha (strength));
        g.drawVerticalLine (juce::roundToInt (toCanvas (x, 0.0).x), top, bottom);
    };
    const auto parts = grids[static_cast<std::size_t> (juce::jlimit (1, 4, grid.getSelectedId()) - 1)];
    for (int i = 0; i <= parts; ++i)
        if (parts > 0)
            upright (static_cast<double> (i) / parts, 0.12f);
    g.setColour (text.withAlpha (0.2f));
    g.drawHorizontalLine (juce::roundToInt (toCanvas (0.0, 0.0).y), toCanvas (0.0, 0.0).x, toCanvas (1.0, 0.0).x);
    if (beats > 1.0 && beats <= mostBeats)
    {
        g.setFont (juce::FontOptions (11.0f));
        for (int beat = 0; beat < beats; ++beat)
        {
            const auto x = beat / beats;
            upright (x, 0.35f);
            g.drawText (juce::String (beat + 1), juce::roundToInt (toCanvas (x, 0.0).x) + 3, juce::roundToInt (top) + 1,
                        20, 12, juce::Justification::centredLeft);
        }
    }

    juce::Path shape;
    shape.startNewSubPath (toCanvas (points.front().x, points.front().y));
    for (std::size_t i = 0; i + 1 < points.size(); ++i)
        for (const auto& place : engine::lineBetween (points[i], points[i + 1]))
            shape.lineTo (toCanvas (place.x, place.y));
    g.setColour (line);
    g.strokePath (shape, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
    for (const auto& point : points)
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (toCanvas (point.x, point.y)));
}

void LfoDrawingPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    auto top = area.removeFromTop (row);
    closeButton.setBounds (top.removeFromRight (64));
    top.removeFromRight (padding);
    undoButton.setBounds (top.removeFromRight (64));
    top.removeFromRight (padding);
    starters.setBounds (top.removeFromRight (130));
    top.removeFromRight (padding);
    grid.setBounds (top.removeFromRight (70));
    gridLabel.setBounds (top.removeFromRight (44));
    title.setBounds (top);
    hint.setBounds (area.removeFromBottom (hintHeight));
    canvas.setBounds (area.withTrimmedTop (padding / 2));
}

} // namespace synombie::ui
