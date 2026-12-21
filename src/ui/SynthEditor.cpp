#include "synombie/ui/SynthEditor.h"

namespace synombie::ui
{

namespace
{
constexpr int mainWidth = 948; // the knobs and the strips below them
constexpr int margin = 16;
constexpr int headerHeight = 56;
constexpr int gap = 8;
} // namespace

SynthEditor::SynthEditor (engine::SynthProcessor& p)
    : AudioProcessorEditor (p),
      knobs (p.getState()),
      modulation (p.getPatchBinding()),
      providerPanel (p.getProviderCall()),
      mcpPanel (p)
{
    title.setJustificationType (juce::Justification::centredLeft);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    hint.setJustificationType (juce::Justification::centredLeft);

    addAndMakeVisible (title);
    addAndMakeVisible (hint);
    addAndMakeVisible (knobs);
    addAndMakeVisible (modulation);
    addAndMakeVisible (providerPanel);
    addAndMakeVisible (mcpPanel);

    // The page decides the height: a new schema row that wraps to a new row grows the editor.
    setSize (mainWidth + gap + ModulationPanel::preferredWidth + 2 * margin,
             headerHeight + knobs.getHeightForWidth (mainWidth) + gap + ProviderPanel::preferredHeight + gap
                 + McpPanel::preferredHeight + 2 * margin);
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
    modulation.setBounds (area.removeFromRight (ModulationPanel::preferredWidth));
    area.removeFromRight (gap);
    mcpPanel.setBounds (area.removeFromBottom (McpPanel::preferredHeight));
    area.removeFromBottom (gap);
    providerPanel.setBounds (area.removeFromBottom (ProviderPanel::preferredHeight));
    area.removeFromBottom (gap);
    knobs.setBounds (area);
}

} // namespace synombie::ui
