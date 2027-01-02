#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** How everything in the editor is drawn: the Monolit Beatz colours (Palette.h) and the Inter typeface. Message thread.
 */
class Look : public juce::LookAndFeel_V4
{
public:
    Look();

    /** The Monolit Beatz logo. */
    static juce::Image logo();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& font) override;
    juce::Font getComboBoxFont (juce::ComboBox& box) override;
    juce::Label* createSliderTextBox (juce::Slider& slider) override;
    juce::Font getTextButtonFont (juce::TextButton& button, int height) override;
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& colour, bool isOver,
                               bool isDown) override;
    void drawComboBox (juce::Graphics& g, int width, int height, bool isDown, int buttonX, int buttonY, int buttonWidth,
                       int buttonHeight, juce::ComboBox& box) override;
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position, float startAngle,
                           float endAngle, juce::Slider& slider) override;
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float position, float smallest,
                           float largest, juce::Slider::SliderStyle style, juce::Slider& slider) override;
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isOver, bool isDown) override;

private:
    juce::Typeface::Ptr regular, bold;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Look)
};

/** Marks what an AI changed last: its knob, menu, slider or tab is drawn in red, with a thicker ring. */
void setChanged (juce::Component& control, bool changed);
bool isChanged (const juce::Component& control);

/** Makes it a main button: red, with bold dark words. */
void setMain (juce::Button& button);

/** The box of a panel or of a group of knobs. */
void drawCard (juce::Graphics& g, juce::Rectangle<float> bounds);

/** The one Look of all open windows, for as long as one is open: hold it as a juce::SharedResourcePointer, before any
    component. It is JUCE's default look meanwhile, as JUCE asks only that one for the typeface of a plain font, and
    menus and tooltips have no other. */
class SharedLook
{
public:
    SharedLook();
    ~SharedLook();

private:
    Look look;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SharedLook)
};

} // namespace synombie::ui
