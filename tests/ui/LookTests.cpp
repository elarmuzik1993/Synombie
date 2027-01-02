// The Monolit Beatz look (docs/plans/2027-01-02-monolit-look-design.md): its colours can be read, every window
// shares it, and it goes with the last one. No window is opened.
#include "synombie/ui/Look.h"
#include "synombie/ui/Palette.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

using namespace synombie;
namespace palette = ui::palette;

namespace
{
/** The contrast of two colours, 1 to 21 (WCAG 2). */
double contrast (juce::Colour a, juce::Colour b)
{
    const auto luminance = [] (juce::Colour c)
    {
        const auto linear = [] (float v)
        { return v <= 0.04045f ? v / 12.92 : std::pow ((static_cast<double> (v) + 0.055) / 1.055, 2.4); };
        return 0.2126 * linear (c.getFloatRed()) + 0.7152 * linear (c.getFloatGreen())
            + 0.0722 * linear (c.getFloatBlue());
    };
    const auto [dark, light] = std::minmax ({ luminance (a), luminance (b) });
    return (light + 0.05) / (dark + 0.05);
}

/** How many pixels of the slider's knob, not of its value, are as asked. */
template<typename IsSo>
int pixelsOfKnob (juce::Slider& slider, IsSo&& isSo)
{
    const auto picture = slider.createComponentSnapshot (slider.getLocalBounds().withTrimmedBottom (16), true, 1.0f);
    int found = 0;
    for (int y = 0; y < picture.getHeight(); ++y)
        for (int x = 0; x < picture.getWidth(); ++x)
            found += isSo (picture.getPixelAt (x, y)) ? 1 : 0;
    return found;
}

bool isRed (juce::Colour c)
{
    return c.getAlpha() > 128 && c.getRed() > 180 && c.getGreen() < 90 && c.getBlue() < 130;
}

bool isLit (juce::Colour c)
{
    return c.getAlpha() > 128 && c.getBrightness() > 0.55f;
}

struct Knob : juce::Slider
{
    Knob()
        : Slider (RotaryHorizontalVerticalDrag, TextBoxBelow)
    {
        setTextBoxStyle (TextBoxBelow, false, 55, 16);
        setRange (0.0, 1.0);
        setValue (1.0, juce::dontSendNotification);
        setSize (59, 66);
    }
};

bool isOurs (const juce::LookAndFeel& look)
{
    return dynamic_cast<const ui::Look*> (&look) != nullptr;
}
} // namespace

TEST_CASE ("text on its background can be read", "[ui][look]")
{
    for (const auto colour :
         { palette::text, palette::silver, palette::muted, palette::amber, palette::green, palette::redText })
    {
        INFO (colour.toDisplayString (false).toStdString());
        CHECK (contrast (colour, palette::card) >= 4.5);
        CHECK (contrast (colour, palette::window) >= 4.5);
    }
    CHECK (contrast (palette::window, palette::red) >= 4.5);    // a main button's words
    CHECK (contrast (palette::window, palette::silver) >= 4.5); // those of a button that is on
}

TEST_CASE ("every window shares one look, and the last one takes it away", "[ui][look]")
{
    engine::SynthProcessor p, q;
    REQUIRE_FALSE (isOurs (juce::LookAndFeel::getDefaultLookAndFeel()));
    auto first = std::make_unique<ui::SynthEditor> (p);
    auto second = std::make_unique<ui::SynthEditor> (q);
    const auto* look = &first->getLookAndFeel();
    CHECK (isOurs (*look));
    CHECK (&second->getLookAndFeel() == look);

    first.reset();
    CHECK (&second->getLookAndFeel() == look);
    CHECK (&juce::LookAndFeel::getDefaultLookAndFeel() == look); // menus and text ask this one

    second.reset();
    CHECK_FALSE (isOurs (juce::LookAndFeel::getDefaultLookAndFeel()));
}

TEST_CASE ("text is drawn in Inter", "[ui][look]")
{
    const juce::SharedResourcePointer<ui::SharedLook> look;
    const juce::Font regular (juce::FontOptions (13.0f)), bold (juce::FontOptions (13.0f, juce::Font::bold));
    REQUIRE (regular.getTypefacePtr() != nullptr);
    REQUIRE (bold.getTypefacePtr() != nullptr);
    CHECK (regular.getTypefacePtr()->getName() == "Inter");
    CHECK (bold.getTypefacePtr()->getName() == "Inter");
    // The bold file calls its own style Regular, so look at what it draws.
    const auto width = [] (const juce::Font& font)
    { return juce::GlyphArrangement::getStringWidth (font, "SYNOMBIE Resonance"); };
    CHECK (width (bold) > width (regular) * 1.02f);
}

TEST_CASE ("the logo is there", "[ui][look]")
{
    CHECK (ui::Look::logo().isValid());
    CHECK (ui::Look::logo().getWidth() == 960);
}

TEST_CASE ("a knob at rest has no red in it, a changed one does", "[ui][look]")
{
    const juce::SharedResourcePointer<ui::SharedLook> look;
    Knob knob;
    CHECK_FALSE (ui::isChanged (knob));
    CHECK (pixelsOfKnob (knob, isRed) == 0);
    CHECK (pixelsOfKnob (knob, isLit) > 40);

    ui::setChanged (knob, true);
    CHECK (ui::isChanged (knob));
    CHECK (pixelsOfKnob (knob, isRed) > 40);

    ui::setChanged (knob, false);
    CHECK_FALSE (ui::isChanged (knob));
    CHECK (pixelsOfKnob (knob, isRed) == 0);
}

TEST_CASE ("a changed knob differs in shape too", "[ui][look]")
{
    const juce::SharedResourcePointer<ui::SharedLook> look;
    Knob knob;
    const auto atRest = pixelsOfKnob (knob, isLit);
    ui::setChanged (knob, true);
    CHECK (pixelsOfKnob (knob, isLit) > atRest * 5 / 4);
}

TEST_CASE ("a main button has exactly the brand's red", "[ui][look]")
{
    const juce::SharedResourcePointer<ui::SharedLook> look;
    juce::TextButton button ("Send");
    button.setSize (80, 26);
    ui::setMain (button);
    const auto drawn = button.createComponentSnapshot (button.getLocalBounds(), true, 1.0f).getPixelAt (6, 13);
    INFO (drawn.toDisplayString (false).toStdString());
    CHECK (std::abs (drawn.getRed() - palette::red.getRed()) <= 1);
    CHECK (std::abs (drawn.getGreen() - palette::red.getGreen()) <= 1);
    CHECK (std::abs (drawn.getBlue() - palette::red.getBlue()) <= 1);
}

TEST_CASE ("no panel names a colour of its own", "[ui][look]")
{
    const auto files = juce::File (SYNOMBIE_UI_SOURCE_DIR).findChildFiles (juce::File::findFiles, true, "*.cpp;*.h");
    REQUIRE (files.size() > 20);
    for (const auto& file : files)
    {
        if (file.getFileName() == "Palette.h")
            continue;
        INFO (file.getFileName().toStdString());
        const auto source = file.loadFileAsString();
        CHECK_FALSE (source.contains ("juce::Colour (0x"));
        CHECK_FALSE (source.contains ("juce::Colour { 0x"));
        CHECK_FALSE (source.replace ("juce::Colours::transparentBlack", "").contains ("juce::Colours::"));
    }
}

// SYNOMBIE_LOOK_DIR=<folder> synombie_engine_tests "[.pictures]" writes what the editor looks like.
TEST_CASE ("pictures of the editor", "[.pictures]")
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("SYNOMBIE_LOOK_DIR", {});
    if (folder.isEmpty())
        SKIP ("SYNOMBIE_LOOK_DIR is not set");
    REQUIRE (juce::File (folder).createDirectory());

    for (const bool chatOn : { true, false })
    {
        const auto settings = std::make_shared<storage::UserSettings>();
        settings->setChatOn (chatOn);
        settings->setAskedToConnect (true);
        settings->setChatView (storage::ChatView::chat);
        engine::SynthProcessor p (settings);
        REQUIRE (p.getPatchBinding().addModulation ("lfo1", "filter.cutoff_hz", 0.35).ok());
        REQUIRE (p.getPatchBinding().addModulation ("env2", "osc1.wt_pos", -0.5).ok());
        ui::SynthEditor editor (p);
        const auto& content = editor.getContent();
        editor.setSize (content.getWidth(), content.getHeight());
        for (const auto scale : { 1.0f, 1.5f })
        {
            const auto name = juce::String (chatOn ? "chat-on" : "chat-off") + (scale > 1.0f ? "-150" : "-100");
            auto stream = juce::File (folder).getChildFile (name + ".png").createOutputStream();
            REQUIRE (stream != nullptr);
            REQUIRE (stream->setPosition (0));
            REQUIRE (stream->truncate().wasOk());
            CHECK (juce::PNGImageFormat().writeImageToStream (
                editor.createComponentSnapshot (editor.getLocalBounds(), true, scale), *stream));
        }
    }
}
