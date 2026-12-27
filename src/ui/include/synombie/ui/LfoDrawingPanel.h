#pragma once

#include "synombie/engine/PatchBinding.h"
#include "synombie/patch/PatchState.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace synombie::ui
{

/** Draws one LFO's shape by hand (ENG-20). Click to add a point, drag to move it, double-click to remove
    it; drag a line to bend it, a level one to move it. The first change switches the LFO to `drawn`.

    It is one component that knows nothing of where it is. What it draws is the patch's own list, so a
    change made elsewhere (the AI, a preset) shows here at once. Undo takes back what was drawn since it
    was opened, and nothing made elsewhere: such a change empties it. Component ids: lfoCanvas, lfoGrid,
    lfoStarters, lfoUndo, lfoClose, lfoHint. Message thread. */
class LfoDrawingPanel
    : public juce::Component
    , private juce::Timer
{
public:
    explicit LfoDrawingPanel (engine::PatchBinding& binding);
    ~LfoDrawingPanel() override;

    static constexpr int refreshHz = 15;

    /** Shows this LFO ("lfo2"), with nothing to undo. */
    void open (const juce::String& lfo);
    const std::string& getLfo() const noexcept { return lfo; }

    /** Takes in what changed elsewhere, and sends a drag under way; a timer calls it while it shows. */
    void refresh();

    /** Where a place in the cycle, 0 to 1, and a value, -1 to 1, are on the canvas, and back. */
    juce::Point<float> toCanvas (double x, double y) const;
    patch::LfoPoint fromCanvas (juce::Point<float> position) const;

    std::function<void()> onClose;

    void paint (juce::Graphics& g) override;
    void resized() override;
    void visibilityChanged() override;

private:
    using Points = std::vector<patch::LfoPoint>;

    /** The drawing area; what it is told goes to the panel. */
    struct Canvas : juce::Component
    {
        explicit Canvas (LfoDrawingPanel& p)
            : panel (p)
        {
        }
        void paint (juce::Graphics& g) override { panel.paintCanvas (g); }
        void mouseMove (const juce::MouseEvent& e) override { panel.showCursor (e.position); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            panel.beginGesture (e.position, e.getNumberOfClicks() > 1);
        }
        void mouseDrag (const juce::MouseEvent& e) override { panel.drag (e.position); }
        void mouseUp (const juce::MouseEvent& e) override { panel.endGesture (e.position); }
        void mouseDoubleClick (const juce::MouseEvent& e) override { panel.remove (e.position); }
        LfoDrawingPanel& panel;
    };

    /** What a button press holds on to. */
    struct Gesture
    {
        Points before;
        std::optional<std::size_t> point; // else the line after `line`
        std::optional<std::size_t> line;
        juce::Point<float> from;
        bool secondClick = false; // of a double click, which adds nothing
        bool moved = false;
    };

    /** What Undo goes back to. */
    struct Step
    {
        Points points;
        double shape = 0.0; // the LFO's shape then: the first drawing switched it
    };

    void timerCallback() override { refresh(); }
    void paintCanvas (juce::Graphics& g);
    void showCursor (juce::Point<float> position);
    void beginGesture (juce::Point<float> position, bool secondClick);
    void drag (juce::Point<float> position);
    void endGesture (juce::Point<float> position);
    void remove (juce::Point<float> position);

    std::optional<std::size_t> pointAt (juce::Point<float> position) const;
    std::optional<std::size_t> lineAt (juce::Point<float> position) const;
    std::optional<std::size_t> add (juce::Point<float> position);
    double snapped (double x) const;
    void startFrom (int choice);
    void change (Points next); // one step of its own
    void send();
    void undo();
    void showState();
    double shapeValue() const;

    engine::PatchBinding& binding;
    std::string lfo { "lfo1" };
    Points points;
    std::vector<Step> steps;
    std::optional<Gesture> gesture;
    double shapeBefore = 0.0;  // the gesture's, for its step
    bool unsent = false;       // a drag the patch has not been told of
    bool addedByClick = false; // so the second click of two does not take the new point away
    double beats = 0.0;        // in one cycle; 0 when it is not synced
    bool playing = false;      // the LFO is set to `drawn`

    juce::Label title, hint;
    juce::Label gridLabel { {}, "Grid" };
    juce::ComboBox grid, starters;
    juce::TextButton undoButton { "Undo" }, closeButton { "Close" };
    Canvas canvas { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LfoDrawingPanel)
};

} // namespace synombie::ui
