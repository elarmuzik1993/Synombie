#include "synombie/ui/Look.h"

#include "synombie/ui/Palette.h"

#include <SynombieUiAssets.h>

#include <cstddef>
#include <initializer_list>

namespace synombie::ui
{

namespace
{
const juce::Identifier changedControl ("changed"), mainButton ("main");

/** Whether nothing is in the middle: a tuning, a route's amount. Its bar starts there. */
bool isTwoSided (const juce::Slider& slider)
{
    return slider.getMinimum() < 0.0 && juce::approximatelyEqual (slider.getMinimum(), -slider.getMaximum());
}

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
             Setting { juce::TextButton::buttonColourId, line },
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

juce::Font Look::getComboBoxFont (juce::ComboBox&)
{
    return juce::FontOptions (13.0f);
}

juce::Label* Look::createSliderTextBox (juce::Slider& slider)
{
    auto* box = LookAndFeel_V4::createSliderTextBox (slider);
    box->setFont (juce::FontOptions (12.0f));
    box->setBorderSize ({}); // a knob is hardly wider than its value
    return box;
}

juce::Font Look::getTextButtonFont (juce::TextButton& button, int height)
{
    const auto size = juce::jlimit (12.0f, 14.0f, static_cast<float> (height) * 0.55f);
    return juce::FontOptions (size,
                              button.getProperties().contains (mainButton) ? juce::Font::bold : juce::Font::plain);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& colour, bool isOver,
                                 bool isDown)
{
    // JUCE's own shifts the colour, so the brand's red would not be it.
    constexpr auto corner = 6.0f;
    const auto area = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto shown = isDown ? colour.darker (0.2f) : isOver ? colour.brighter (0.1f) : colour;
    g.setColour (shown.withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.fillRoundedRectangle (area, corner);
    const auto hasFocus = button.hasKeyboardFocus (true);
    g.setColour (hasFocus ? palette::text : button.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (area, corner, 1.0f);
}

void Look::drawComboBox (juce::Graphics& g, int width, int height, bool isDown, int buttonX, int buttonY,
                         int buttonWidth, int buttonHeight, juce::ComboBox& box)
{
    LookAndFeel_V4::drawComboBox (g, width, height, isDown, buttonX, buttonY, buttonWidth, buttonHeight, box);
    if (! box.hasKeyboardFocus (true))
        return;
    g.setColour (box.findColour (juce::ComboBox::focusedOutlineColourId));
    g.drawRoundedRectangle (box.getLocalBounds().toFloat().reduced (0.5f), 3.0f, 1.0f);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position, float startAngle,
                             float endAngle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 3.0f;
    const auto angleAt = [=] (float proportion) { return startAngle + proportion * (endAngle - startAngle); };
    const auto arc = [&] (float from, float to, float thickness)
    {
        juce::Path path;
        path.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, from, to, true);
        g.strokePath (path, { thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    };

    g.setColour (palette::window);
    g.fillEllipse (juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre));
    g.setColour (palette::muted.withAlpha (0.35f));
    arc (startAngle, endAngle, 2.0f);

    const auto now = angleAt (position);
    g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
    arc (isTwoSided (slider) ? angleAt (0.5f) : startAngle, now, isChanged (slider) ? 4.0f : 2.0f);
    g.drawLine (
        { centre.getPointOnCircumference (radius * 0.35f, now), centre.getPointOnCircumference (radius * 0.75f, now) },
        isChanged (slider) ? 3.0f : 2.0f);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float position, float smallest,
                             float largest, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, position, smallest, largest, style, slider);
        return;
    }
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto thickness = isChanged (slider) ? 6.0f : 4.0f;
    const auto bar = area.withSizeKeepingCentre (area.getWidth(), thickness);
    g.setColour (slider.findColour (juce::Slider::backgroundColourId));
    g.fillRoundedRectangle (bar, thickness * 0.5f);

    const auto from = isTwoSided (slider) ? bar.getCentreX() : bar.getX();
    g.setColour (slider.findColour (juce::Slider::trackColourId));
    g.fillRoundedRectangle (bar.withLeft (juce::jmin (from, position)).withRight (juce::jmax (from, position)),
                            thickness * 0.5f);
    g.setColour (slider.findColour (juce::Slider::thumbColourId));
    g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ position, area.getCentreY() }));
}

void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isOver, bool)
{
    const auto isOn = button.getToggleState();
    auto area = button.getLocalBounds().toFloat();
    const auto pill = area.removeFromLeft (26.0f).withSizeKeepingCentre (24.0f, 14.0f);
    g.setColour (isOn ? button.findColour (juce::ToggleButton::tickColourId) : palette::line);
    g.fillRoundedRectangle (pill, 7.0f);
    g.setColour (isOver || button.hasKeyboardFocus (true) ? palette::text : palette::muted);
    g.drawRoundedRectangle (pill.reduced (0.5f), 6.5f, 1.0f);
    g.setColour (isOn ? palette::window : palette::silver);
    g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f)
                       .withCentre ({ isOn ? pill.getRight() - 7.0f : pill.getX() + 7.0f, pill.getCentreY() }));

    g.setColour (
        button.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (button.getButtonText(), area.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
}

void setChanged (juce::Component& control, bool changed)
{
    if (changed == isChanged (control))
        return;
    struct Setting
    {
        int id;
        juce::Colour colour;
    };
    const auto colour = [&control, changed] (std::initializer_list<Setting> settings)
    {
        for (const auto& s : settings)
            if (changed)
                control.setColour (s.id, s.colour);
            else
                control.removeColour (s.id);
    };
    if (changed)
        control.getProperties().set (changedControl, true);
    else
        control.getProperties().remove (changedControl);

    using namespace palette;
    if (dynamic_cast<juce::Slider*> (&control) != nullptr)
        colour ({ { juce::Slider::rotarySliderFillColourId, red },
                  { juce::Slider::trackColourId, red },
                  { juce::Slider::thumbColourId, red },
                  { juce::Slider::textBoxTextColourId, redText } });
    else if (dynamic_cast<juce::ComboBox*> (&control) != nullptr)
        colour ({ { juce::ComboBox::outlineColourId, red }, { juce::ComboBox::textColourId, redText } });
    else if (dynamic_cast<juce::ToggleButton*> (&control) != nullptr)
        colour ({ { juce::ToggleButton::tickColourId, red }, { juce::ToggleButton::textColourId, redText } });
    else if (dynamic_cast<juce::TextButton*> (&control) != nullptr)
        colour ({ { juce::ComboBox::outlineColourId, red }, { juce::TextButton::textColourOffId, redText } });
    control.repaint();
}

bool isChanged (const juce::Component& control)
{
    return control.getProperties().contains (changedControl);
}

void setMain (juce::Button& button)
{
    button.getProperties().set (mainButton, true);
    button.setColour (juce::TextButton::buttonColourId, palette::red);
    button.setColour (juce::TextButton::textColourOffId, palette::window);
}

void drawCard (juce::Graphics& g, juce::Rectangle<float> bounds)
{
    constexpr auto corner = 6.0f;
    g.setColour (palette::card);
    g.fillRoundedRectangle (bounds, corner);
    g.setColour (palette::line);
    g.drawRoundedRectangle (bounds.reduced (0.5f), corner, 1.0f);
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
