#include "synombie/ui/Look.h"

#include "synombie/ui/Palette.h"

#include <SynombieUiAssets.h>

#include <cstddef>

namespace synombie::ui
{

namespace
{
juce::LookAndFeel_V4::ColourScheme scheme()
{
    using namespace palette;
    return { window, card, card, line, text, silver, window, silver, text };
}

juce::Typeface::Ptr typeface (const char* data, int size)
{
    return juce::Typeface::createSystemTypefaceFor (data, static_cast<std::size_t> (size));
}
} // namespace

Look::Look()
    : LookAndFeel_V4 (scheme()),
      regular (typeface (assets::InterRegular_ttf, assets::InterRegular_ttfSize)),
      bold (typeface (assets::InterBold_ttf, assets::InterBold_ttfSize))
{
    using namespace palette;
    struct Setting
    {
        int id;
        juce::Colour colour;
    };
    for (const auto [id, colour] : {
             Setting { juce::GroupComponent::outlineColourId, line },
             Setting { juce::GroupComponent::textColourId, text },
             Setting { juce::Label::textColourId, silver },
             Setting { juce::TextButton::buttonColourId, card },
             Setting { juce::TextButton::buttonOnColourId, silver },
             Setting { juce::TextButton::textColourOffId, silver },
             Setting { juce::TextButton::textColourOnId, window },
             Setting { juce::ToggleButton::textColourId, silver },
             Setting { juce::ToggleButton::tickColourId, silver },
             Setting { juce::ToggleButton::tickDisabledColourId, muted },
             Setting { juce::ComboBox::backgroundColourId, window },
             Setting { juce::ComboBox::outlineColourId, line },
             Setting { juce::ComboBox::textColourId, text },
             Setting { juce::ComboBox::arrowColourId, muted },
             Setting { juce::ComboBox::focusedOutlineColourId, silver },
             Setting { juce::Slider::backgroundColourId, line },
             Setting { juce::Slider::trackColourId, silver },
             Setting { juce::Slider::thumbColourId, silver },
             Setting { juce::Slider::rotarySliderOutlineColourId, line },
             Setting { juce::Slider::rotarySliderFillColourId, silver },
             Setting { juce::Slider::textBoxTextColourId, text },
             Setting { juce::Slider::textBoxBackgroundColourId, juce::Colour() },
             Setting { juce::Slider::textBoxOutlineColourId, juce::Colour() },
             Setting { juce::TextEditor::backgroundColourId, window },
             Setting { juce::TextEditor::textColourId, text },
             Setting { juce::TextEditor::outlineColourId, line },
             Setting { juce::TextEditor::focusedOutlineColourId, silver },
             Setting { juce::TextEditor::highlightColourId, muted.withAlpha (0.4f) },
             Setting { juce::TextEditor::highlightedTextColourId, text },
             Setting { juce::CaretComponent::caretColourId, text },
             Setting { juce::PopupMenu::backgroundColourId, card },
             Setting { juce::PopupMenu::textColourId, text },
             Setting { juce::PopupMenu::headerTextColourId, muted },
             Setting { juce::PopupMenu::highlightedBackgroundColourId, line },
             Setting { juce::PopupMenu::highlightedTextColourId, text },
             Setting { juce::TooltipWindow::backgroundColourId, card },
             Setting { juce::TooltipWindow::textColourId, text },
             Setting { juce::TooltipWindow::outlineColourId, line },
             Setting { juce::AlertWindow::backgroundColourId, card },
             Setting { juce::AlertWindow::textColourId, text },
             Setting { juce::AlertWindow::outlineColourId, line },
             Setting { juce::ScrollBar::thumbColourId, muted },
         })
        setColour (id, colour);
}

juce::Image Look::logo()
{
    return juce::ImageCache::getFromMemory (assets::monolitbeatz_png, assets::monolitbeatz_pngSize);
}

juce::Typeface::Ptr Look::getTypefaceForFont (const juce::Font& font)
{
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return font.isBold() ? bold : regular;
    return LookAndFeel_V4::getTypefaceForFont (font);
}

SharedLook::SharedLook()
{
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    juce::Typeface::clearTypefaceCache(); // it may hold what the look before gave
}

SharedLook::~SharedLook()
{
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    juce::Typeface::clearTypefaceCache();
}

} // namespace synombie::ui
