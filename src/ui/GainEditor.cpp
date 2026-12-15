#include "synombie/ui/GainEditor.h"

namespace synombie::ui
{

GainEditor::GainEditor (engine::GainProcessor& p)
    : AudioProcessorEditor (p),
      gainAttachment (p.getState(), engine::params::gain.getParamID(), gainSlider)
{
    gainLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (gainLabel);
    addAndMakeVisible (gainSlider);
    setSize (240, 280);
}

void GainEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void GainEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    gainLabel.setBounds (area.removeFromTop (24));
    gainSlider.setBounds (area);
}

} // namespace synombie::ui
