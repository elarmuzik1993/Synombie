#include "synombie/ui/SynthEditor.h"

namespace synombie::ui
{

namespace
{
constexpr int editorWidth = 980;
constexpr int margin = 16;
constexpr int headerHeight = 56;
} // namespace

SynthEditor::SynthEditor (engine::SynthProcessor& p)
    : AudioProcessorEditor (p),
      knobs (p.getState())
{
    title.setJustificationType (juce::Justification::centredLeft);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    hint.setJustificationType (juce::Justification::centredLeft);

    addAndMakeVisible (title);
    addAndMakeVisible (hint);
    addAndMakeVisible (knobs);

    // The page decides the height: a new schema row that wraps to a new row grows the editor.
    setSize (editorWidth, headerHeight + knobs.getHeightForWidth (editorWidth - 2 * margin) + 2 * margin);
}

void SynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void SynthEditor::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto header = area.removeFromTop (headerHeight);
    title.setBounds (header.removeFromTop (30));
    hint.setBounds (header.removeFromTop (20));
    knobs.setBounds (area);
}

} // namespace synombie::ui
