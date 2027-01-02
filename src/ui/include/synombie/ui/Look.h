#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** How everything in the editor is drawn: the Monolit Beatz colours (Palette.h) and the Inter typeface. Message thread. */
class Look : public juce::LookAndFeel_V4
{
public:
    Look();

    /** The Monolit Beatz logo. */
    static juce::Image logo();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& font) override;

private:
    juce::Typeface::Ptr regular, bold;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Look)
};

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
