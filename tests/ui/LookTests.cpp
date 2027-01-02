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

bool isOurs (const juce::LookAndFeel& look)
{
    return dynamic_cast<const ui::Look*> (&look) != nullptr;
}
} // namespace

TEST_CASE ("text on its background can be read", "[ui][look]")
{
    for (const auto colour : { palette::text, palette::silver, palette::muted, palette::amber, palette::green,
                               palette::redText })
    {
        INFO (colour.toDisplayString (false).toStdString());
        CHECK (contrast (colour, palette::card) >= 4.5);
        CHECK (contrast (colour, palette::window) >= 4.5);
    }
    CHECK (contrast (palette::window, palette::red) >= 4.5); // a main button's words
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
