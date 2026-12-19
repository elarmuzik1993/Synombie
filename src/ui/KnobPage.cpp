#include "synombie/ui/KnobPage.h"

#include "synombie/engine/Parameters.h"
#include "synombie/schema/Schema.h"

namespace synombie::ui
{

namespace
{
constexpr int cellWidth = 76;
constexpr int labelHeight = 18;
constexpr int widgetHeight = 70;
constexpr int cellHeight = labelHeight + widgetHeight;
constexpr int groupHeader = 22;
constexpr int groupPadding = 6;
constexpr int gap = 8;

juce::String toString (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

/** "cutoff_hz" -> "cutoff", "unison_voices" -> "unison voices": the unit is on the value. */
juce::String labelFor (const schema::ParamSpec& spec)
{
    auto text = toString (spec.name());

    for (const auto* suffix : { "_hz", "_ms", "_db" })
        if (text.endsWith (suffix))
            text = text.dropLastCharacters (3);

    return text.replaceCharacter ('_', ' ');
}

int cellsFor (const schema::ParamSpec& spec)
{
    return spec.kind == schema::Kind::choice ? 2 : 1;   // a menu needs room for its option names
}
} // namespace

KnobPage::KnobPage (juce::AudioProcessorValueTreeState& state)
{
    for (const auto& spec : schema::parameters())
    {
        const auto paramId = engine::params::idFor (spec.id).getParamID();
        Control c;
        c.spec = &spec;

        switch (spec.kind)
        {
            case schema::Kind::floating:
            case schema::Kind::integer:
            {
                auto slider = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag,
                                                              juce::Slider::TextBoxBelow);
                slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, cellWidth - 4, 16);
                if (! spec.unit.empty())
                    slider->setTextValueSuffix (" " + toString (spec.unit));
                c.slider = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId,
                                                                                                   *slider);
                c.widget = std::move (slider);
                break;
            }

            case schema::Kind::boolean:
            {
                auto toggle = std::make_unique<juce::ToggleButton>();
                c.button = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId,
                                                                                                   *toggle);
                c.widget = std::move (toggle);
                break;
            }

            case schema::Kind::choice:
            {
                auto menu = std::make_unique<juce::ComboBox>();
                int itemId = 1;
                for (const auto option : spec.options)
                    menu->addItem (toString (option), itemId++);
                c.comboBox = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId,
                                                                                                       *menu);
                c.widget = std::move (menu);
                break;
            }
        }

        c.widget->setComponentID (toString (spec.id));
        c.widget->setTitle (toString (spec.id));   // accessibility
        c.widget->setHelpText (toString (spec.description));
        if (auto* tooltipClient = dynamic_cast<juce::SettableTooltipClient*> (c.widget.get()))
            tooltipClient->setTooltip (toString (spec.description));

        c.label = std::make_unique<juce::Label> (juce::String(), labelFor (spec));
        c.label->setJustificationType (juce::Justification::centred);
        c.label->setFont (juce::FontOptions (13.0f));

        addAndMakeVisible (*c.label);
        addAndMakeVisible (*c.widget);

        if (groups.empty() || groups.back().name != toString (spec.group()))
            groups.push_back ({ toString (spec.group()), controls.size(), 0, {} });

        ++groups.back().count;
        controls.push_back (std::move (c));
    }
}

KnobPage::~KnobPage() = default;

int KnobPage::layout (int width, bool apply)
{
    int x = 0, y = 0;

    for (auto& group : groups)
    {
        int cells = 0;
        for (size_t i = group.first; i < group.first + group.count; ++i)
            cells += cellsFor (*controls[i].spec);

        const auto boxWidth = cells * cellWidth + 2 * groupPadding;
        const auto boxHeight = groupHeader + cellHeight + groupPadding;

        if (x > 0 && x + boxWidth > width)   // wrap to the next row
        {
            x = 0;
            y += boxHeight + gap;
        }

        if (apply)
        {
            group.bounds = { x, y, boxWidth, boxHeight };
            auto cellX = x + groupPadding;
            const auto cellY = y + groupHeader;

            for (size_t i = group.first; i < group.first + group.count; ++i)
            {
                auto& c = controls[i];
                const auto w = cellsFor (*c.spec) * cellWidth;
                juce::Rectangle<int> cell { cellX, cellY, w, cellHeight };
                c.label->setBounds (cell.removeFromTop (labelHeight));

                if (c.spec->kind == schema::Kind::floating || c.spec->kind == schema::Kind::integer)
                    c.widget->setBounds (cell);
                else
                    c.widget->setBounds (cell.withSizeKeepingCentre (c.spec->kind == schema::Kind::choice ? w - 8 : 28,
                                                                     24));
                cellX += w;
            }
        }

        x += boxWidth + gap;
        if (&group == &groups.back())
            y += boxHeight;
    }

    return y;
}

int KnobPage::getHeightForWidth (int width)
{
    return layout (width, false);
}

juce::Component* KnobPage::findControl (std::string_view schemaId) const
{
    for (const auto& c : controls)
        if (c.spec->id == schemaId)
            return c.widget.get();

    return nullptr;
}

void KnobPage::paint (juce::Graphics& g)
{
    const auto outline = getLookAndFeel().findColour (juce::GroupComponent::outlineColourId);
    const auto text = getLookAndFeel().findColour (juce::GroupComponent::textColourId);

    for (const auto& group : groups)
    {
        const auto box = group.bounds.toFloat().reduced (0.5f);
        g.setColour (outline.withMultipliedAlpha (0.5f));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        g.setColour (text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (group.name, group.bounds.withHeight (groupHeader).reduced (groupPadding, 0),
                    juce::Justification::centredLeft);
    }
}

void KnobPage::resized()
{
    layout (getWidth(), true);
}

} // namespace synombie::ui
