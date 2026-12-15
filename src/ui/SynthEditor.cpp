#include "synombie/ui/SynthEditor.h"

namespace synombie::ui
{

SynthEditor::SynthEditor (engine::SynthProcessor& p)
    : AudioProcessorEditor (p),
      volumeAttachment (p.getState(), engine::params::masterVolume.getParamID(), volumeSlider)
{
    title.setJustificationType (juce::Justification::centred);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    hint.setJustificationType (juce::Justification::centred);
    volumeLabel.setJustificationType (juce::Justification::centred);

    addAndMakeVisible (title);
    addAndMakeVisible (hint);
    addAndMakeVisible (volumeLabel);
    addAndMakeVisible (volumeSlider);
    setSize (320, 340);
}

void SynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void SynthEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (32));
    hint.setBounds (area.removeFromTop (24));
    area.removeFromTop (8);
    volumeLabel.setBounds (area.removeFromTop (24));
    volumeSlider.setBounds (area);
}

} // namespace synombie::ui
