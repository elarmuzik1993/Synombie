// The knob page against the processor, with no window (docs/ARCHITECTURE.md: ui tests): every
// schema row has a control of its kind, attached to its host parameter both ways (RDD SCH-06).
#include "synombie/engine/Parameters.h"
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/ui/SynthEditor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <vector>

using namespace synombie;

namespace
{
juce::RangedAudioParameter& parameter (engine::SynthProcessor& p, std::string_view id)
{
    auto* param = p.getState().getParameter (engine::params::idFor (id).getParamID());
    REQUIRE (param != nullptr);
    return *param;
}

/** A page with the knobs laid out at this width. */
struct Page
{
    explicit Page (int width) { page.setSize (width, page.getHeightForWidth (width)); }

    juce::Rectangle<int> bounds (const char* id) const { return page.findControl (id)->getBounds(); }

    /** The cards, one for the groups that share one. */
    std::vector<juce::Rectangle<int>> cards() const
    {
        std::vector<juce::Rectangle<int>> found;
        for (const auto& spec : schema::parameters())
            if (const auto card = page.getGroupBounds (juce::String (schema::sectionOf (spec)));
                std::find (found.begin(), found.end(), card) == found.end())
                found.push_back (card);
        return found;
    }

    engine::SynthProcessor processor;
    ui::KnobPage page { processor.getState(), processor.getPatchBinding() };
};

const juce::Label* valueBoxOf (const juce::Slider& slider)
{
    for (const auto* child : slider.getChildren())
        if (const auto* label = dynamic_cast<const juce::Label*> (child))
            return label;
    return nullptr;
}
} // namespace

TEST_CASE ("the knob page has one control per schema row, of the row's kind", "[ui][schema]")
{
    engine::SynthProcessor p;
    ui::KnobPage page (p.getState(), p.getPatchBinding());

    CHECK (page.getNumControls() == static_cast<int> (schema::parameters().size()));

    for (const auto& spec : schema::parameters())
    {
        INFO (std::string (spec.id));
        auto* control = page.findControl (spec.id);
        REQUIRE (control != nullptr);
        CHECK (control->getComponentID() == juce::String (std::string (spec.id)));

        switch (spec.kind)
        {
            case schema::Kind::floating:
            case schema::Kind::integer:
                CHECK (dynamic_cast<juce::Slider*> (control) != nullptr);
                break;
            case schema::Kind::boolean:
                CHECK (dynamic_cast<juce::ToggleButton*> (control) != nullptr);
                break;
            case schema::Kind::choice:
                REQUIRE (dynamic_cast<juce::ComboBox*> (control) != nullptr);
                CHECK (dynamic_cast<juce::ComboBox*> (control)->getNumItems()
                       == static_cast<int> (spec.options.size()));
                break;
        }
    }

    CHECK (page.findControl ("filter.cutof_hz") == nullptr);
}

TEST_CASE ("controls follow their parameters and move them", "[ui][parameters]")
{
    engine::SynthProcessor p;
    ui::KnobPage page (p.getState(), p.getPatchBinding());

    SECTION ("a knob")
    {
        auto& cutoff = parameter (p, "filter.cutoff_hz");
        auto& knob = dynamic_cast<juce::Slider&> (*page.findControl ("filter.cutoff_hz"));

        CHECK (knob.getTextFromValue (knob.getValue()) == "8.00 kHz"); // the schema's text, not 7999.99951

        cutoff.setValueNotifyingHost (cutoff.convertTo0to1 (440.0f));
        CHECK_THAT (knob.getValue(), Catch::Matchers::WithinRel (440.0, 1e-4));
        CHECK (knob.getTextFromValue (knob.getValue()) == "440 Hz");
        CHECK_THAT (knob.getValueFromText ("2.1k"), Catch::Matchers::WithinRel (2100.0, 1e-4));

        knob.setValue (2000.0, juce::sendNotificationSync);
        CHECK_THAT (cutoff.convertFrom0to1 (cutoff.getValue()), Catch::Matchers::WithinRel (2000.0f, 1e-4f));
    }

    SECTION ("a toggle")
    {
        auto& enabled = parameter (p, "osc2.enabled");
        auto& toggle = dynamic_cast<juce::ToggleButton&> (*page.findControl ("osc2.enabled"));
        CHECK_FALSE (toggle.getToggleState());

        toggle.setToggleState (true, juce::sendNotificationSync);
        CHECK (enabled.getValue() > 0.5f);
    }

    SECTION ("a menu")
    {
        auto& type = parameter (p, "filter.type");
        auto& menu = dynamic_cast<juce::ComboBox&> (*page.findControl ("filter.type"));
        CHECK (menu.getText() == "Low-pass 24 dB");

        type.setValueNotifyingHost (type.convertTo0to1 (3.0f));
        CHECK (menu.getText() == "Band-pass 12 dB");
    }
}

TEST_CASE ("the editor is as tall as the page needs, and every control is on it", "[ui]")
{
    engine::SynthProcessor p;
    ui::SynthEditor editor (p);
    auto& page = editor.getKnobPage();

    CHECK (page.getHeight() >= page.getHeightForWidth (page.getWidth()));

    for (const auto& spec : schema::parameters())
    {
        INFO (std::string (spec.id));
        page.showGroup (juce::String (std::string (spec.group())));
        const auto* control = page.findControl (spec.id);
        CHECK (control->isVisible());
        CHECK (! control->getBounds().isEmpty());
        CHECK (page.getLocalBounds().contains (control->getBounds()));
    }
}

TEST_CASE ("the LFOs share a box with a tab each, and so do the envelopes", "[ui]")
{
    engine::SynthProcessor p;
    ui::KnobPage page (p.getState(), p.getPatchBinding());
    page.setSize (948, page.getHeightForWidth (948));
    auto* first = page.findControl ("lfo1.shape");
    auto* second = page.findControl ("lfo2.shape");

    CHECK (first->isVisible());
    CHECK_FALSE (second->isVisible());
    CHECK (first->getBounds() == second->getBounds());
    CHECK (page.findControl ("env1.attack_ms")->isVisible());
    CHECK_FALSE (page.findControl ("env2.attack_ms")->isVisible());
    CHECK (page.findControl ("osc2.level")->isVisible()); // the oscillators keep a box each
    for (const auto* id : { "lfo3.shape", "lfo4.shape" })
    {
        CHECK_FALSE (page.findControl (id)->isVisible());
        CHECK (page.findControl (id)->getBounds() == first->getBounds());
    }

    auto* tab = dynamic_cast<juce::TextButton*> (page.findChildWithID ("tab.lfo2"));
    REQUIRE (tab != nullptr);
    tab->onClick();
    CHECK_FALSE (first->isVisible());
    CHECK (second->isVisible());
    CHECK (page.findControl ("env1.attack_ms")->isVisible()); // the other box stays
}

TEST_CASE ("a knob that does nothing is dimmed, and still turns", "[ui][idle]")
{
    engine::SynthProcessor p;
    auto& binding = p.getPatchBinding();
    ui::KnobPage page (p.getState(), binding);
    const auto turn = [&] (const char* id, float value) // as a host or the page's own knob does
    {
        auto& moved = parameter (p, id);
        moved.setValueNotifyingHost (moved.convertTo0to1 (value));
        binding.pullFromHost(); // the timers' work
        page.refresh();
    };

    CHECK (page.isDimmed ("osc2.level"));
    CHECK_FALSE (page.isDimmed ("osc2.enabled"));
    CHECK_FALSE (page.isDimmed ("osc1.level"));
    CHECK (page.findControl ("osc2.level")->isEnabled());
    turn ("osc2.level", 0.2f);
    CHECK (page.isDimmed ("osc2.level"));
    turn ("osc2.enabled", 1.0f);
    CHECK_FALSE (page.isDimmed ("osc2.level"));
    turn ("osc2.enabled", 0.0f);
    CHECK (page.isDimmed ("osc2.level"));

    turn ("fx.delay_mix", 0.2f);
    CHECK_FALSE (page.isDimmed ("fx.delay_ms"));
    CHECK (page.isDimmed ("fx.reverb_size"));

    // The AI's edits and the mod panel's go through the patch.
    CHECK (page.isDimmed ("lfo1.rate_hz"));
    REQUIRE (binding.addModulation ("lfo1", "filter.cutoff_hz", 0.3).ok());
    page.refresh();
    CHECK_FALSE (page.isDimmed ("lfo1.rate_hz"));
    turn ("lfo1.sync", 6.0f); // the song sets the rate (ENG-17)
    CHECK (page.isDimmed ("lfo1.rate_hz"));
    CHECK_FALSE (page.isDimmed ("lfo1.sync"));
    binding.removeModulation ("lfo1", "filter.cutoff_hz");
    page.refresh();
    CHECK (page.isDimmed ("lfo1.sync"));
}

TEST_CASE ("each effect has its box, and a box's switch is beside its name", "[ui]")
{
    engine::SynthProcessor p;
    ui::KnobPage page (p.getState(), p.getPatchBinding());
    page.setSize (868, page.getHeightForWidth (868));

    const auto bounds = [&page] (const char* id) { return page.findControl (id)->getBounds(); };
    CHECK (bounds ("fx.delay_ms").getX() - bounds ("fx.drive_mix").getRight() > 10); // two boxes
    CHECK (bounds ("fx.delay_mix").getX() == bounds ("fx.delay_feedback").getRight());
    CHECK (bounds ("osc1.enabled").getBottom() <= bounds ("osc1.level").getY());
    CHECK (bounds ("filter.enabled").getBottom() <= bounds ("filter.cutoff_hz").getY());
}

TEST_CASE ("both oscillators stand side by side with the chat open", "[ui]")
{
    const Page p (868);
    CHECK (p.page.getGroupBounds ("osc1").getY() == p.page.getGroupBounds ("osc2").getY());
    CHECK (p.page.getHeight() <= 496);           // four rows
    CHECK (Page (1236).page.getHeight() <= 370); // three, with the chat hidden
}

TEST_CASE ("a card's main menu is in its header", "[ui]")
{
    const Page p (GENERATE (868, 1236));
    const auto isInHeader =
        [&p] (const char* menu, const char* knob, std::initializer_list<juce::Rectangle<int>> beside)
    {
        INFO (menu);
        const auto bounds = p.bounds (menu);
        CHECK (bounds.getWidth() >= 110);
        CHECK (bounds.getBottom() <= p.bounds (knob).getY());
        for (const auto& other : beside)
            CHECK_FALSE (bounds.intersects (other));
    };
    isInHeader ("osc1.wavetable", "osc1.level", { p.bounds ("osc1.enabled") });
    isInHeader ("filter.type", "filter.cutoff_hz", { p.bounds ("filter.enabled") });
    isInHeader ("lfo1.shape", "lfo1.rate_hz",
                { p.page.findChildWithID ("tab.lfo1")->getBounds(), p.page.findChildWithID ("tab.lfo4")->getBounds(),
                  p.page.findChildWithID ("edit.lfo1")->getBounds() });
}

TEST_CASE ("the cards fill each row", "[ui]")
{
    const auto width = GENERATE (868, 1236);
    const Page p (width);
    const auto cards = p.cards();
    for (const auto& card : cards)
    {
        INFO (card.toString().toStdString());
        int right = 0;
        for (const auto& other : cards)
        {
            if (other.getY() == card.getY())
                right = std::max (right, other.getRight());
            if (other != card)
                CHECK_FALSE (card.intersects (other));
        }
        CHECK (right == width);
    }
}

TEST_CASE ("every name and value has room", "[ui]")
{
    const juce::SharedResourcePointer<ui::SharedLook> look;
    Page p (868);
    for (const auto& spec : schema::parameters())
    {
        auto* slider = dynamic_cast<juce::Slider*> (p.page.findControl (spec.id));
        if (slider == nullptr)
            continue;
        INFO (std::string (spec.id));
        const auto fits = [] (const juce::Label& label, const juce::String& text)
        {
            INFO (text.toStdString());
            const auto room = label.getBorderSize().subtractedFrom (label.getLocalBounds()).getWidth();
            CHECK (juce::GlyphArrangement::getStringWidthInt (label.getFont(), text) <= room);
        };
        const auto* value = valueBoxOf (*slider);
        REQUIRE (value != nullptr);
        for (const auto v : { spec.minimum, spec.defaultValue, spec.maximum })
            fits (*value, slider->getTextFromValue (v));

        const juce::Label* name = nullptr;
        for (const auto* child : p.page.getChildren())
            if (const auto* label = dynamic_cast<const juce::Label*> (child);
                label != nullptr && label->getText() == juce::String (schema::shortName (spec)))
                name = label;
        REQUIRE (name != nullptr);
        fits (*name, name->getText());
    }
}
