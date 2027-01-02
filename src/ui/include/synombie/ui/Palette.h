#pragma once

#include <juce_graphics/juce_graphics.h>

/** Every colour of the editor (docs/plans/2027-01-02-monolit-look-design.md), and the only place that names one. */
namespace synombie::ui::palette
{

inline const juce::Colour red { 0xffff0044 };     // the brand, what an AI changed, a main button; never a problem
inline const juce::Colour redText { 0xffff3366 }; // the same for small text, which needs more light on a card
inline const juce::Colour window { 0xff0a0a0a };
inline const juce::Colour card { 0xff1a1a1a };
inline const juce::Colour line { 0xff2e2e2e };
inline const juce::Colour text { 0xffffffff };
inline const juce::Colour silver { 0xffc0c0c0 }; // a knob at rest, and what is on
inline const juce::Colour muted { 0xff999999 };
inline const juce::Colour amber { 0xffe09b2d }; // a problem
inline const juce::Colour green { 0xff4ecf7a }; // connected

} // namespace synombie::ui::palette
