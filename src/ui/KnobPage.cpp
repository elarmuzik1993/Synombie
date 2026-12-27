#include "synombie/ui/KnobPage.h"

#include "synombie/engine/Parameters.h"
#include "synombie/patch/Idle.h"
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"

namespace synombie::ui
{

namespace
{
constexpr int cellWidth = 72; // five rows at the window's own width
constexpr int labelHeight = 18;
constexpr int widgetHeight = 70;
constexpr int cellHeight = labelHeight + widgetHeight;
constexpr int groupHeader = 22;
constexpr int groupPadding = 6;
constexpr int gap = 8;
constexpr int tabWidth = 70;
constexpr int editWidth = 92;
constexpr int switchLeft = 52, switchWidth = 52; // after the box's name
constexpr int refreshHz = 15;
constexpr float idleAlpha = 0.4f;

juce::String toString (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

/** "lfo2" -> "lfo" for the groups that share a box, else empty. */
juce::String familyOf (const juce::String& group)
{
    const auto family = group.trimCharactersAtEnd ("0123456789");
    return family == "env" || family == "lfo" ? family : juce::String();
}

/** The switch of the whole box, which goes beside its name. */
bool isBoxSwitch (const schema::ParamSpec& spec)
{
    return spec.kind == schema::Kind::boolean && spec.name() == "enabled";
}

int cellsFor (const schema::ParamSpec& spec)
{
    if (isBoxSwitch (spec))
        return 0;
    return spec.kind == schema::Kind::choice ? 2 : 1; // a menu needs room for its option names
}
} // namespace

KnobPage::KnobPage (juce::AudioProcessorValueTreeState& state, engine::PatchBinding& patchBinding)
    : binding (patchBinding)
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
                c.slider =
                    std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *slider);
                c.widget = std::move (slider);
                break;
            }

            case schema::Kind::boolean:
            {
                auto toggle = std::make_unique<juce::ToggleButton>();
                if (isBoxSwitch (spec))
                    toggle->setButtonText ("On");
                c.button =
                    std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *toggle);
                c.widget = std::move (toggle);
                break;
            }

            case schema::Kind::choice:
            {
                auto menu = std::make_unique<juce::ComboBox>();
                for (std::size_t i = 0; i < spec.options.size(); ++i)
                    menu->addItem (toString (schema::optionName (spec, i)), static_cast<int> (i) + 1);
                c.comboBox =
                    std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, *menu);
                c.widget = std::move (menu);
                break;
            }
        }

        c.widget->setComponentID (toString (spec.id));
        c.widget->setTitle (toString (schema::fullName (spec))); // accessibility
        c.widget->setHelpText (toString (schema::displayDescription (spec)));
        if (auto* tooltipClient = dynamic_cast<juce::SettableTooltipClient*> (c.widget.get()))
            tooltipClient->setTooltip (toString (schema::displayDescription (spec)));

        c.label = std::make_unique<juce::Label> (juce::String(), toString (schema::shortName (spec)));
        c.label->setJustificationType (juce::Justification::centred);
        c.label->setFont (juce::FontOptions (13.0f));

        addChildComponent (*c.label);
        c.label->setVisible (! isBoxSwitch (spec));
        addAndMakeVisible (*c.widget);

        if (groups.empty() || groups.back().name != toString (schema::sectionOf (spec)))
        {
            Group group;
            group.name = toString (schema::sectionOf (spec));
            group.title = toString (schema::sectionName (spec));
            group.first = controls.size();
            group.family = familyOf (group.name);
            if (group.family.isNotEmpty())
                addTab (group);
            groups.push_back (std::move (group));
        }

        ++groups.back().count;
        controls.push_back (std::move (c));
    }

    for (size_t g = 0; g < groups.size(); ++g)
        if (groups[g].tab != nullptr && (g == 0 || groups[g - 1].family != groups[g].family))
            showGroup (groups[g].name);

    refresh();
    startTimerHz (refreshHz);
}

void KnobPage::refresh()
{
    const auto& patch = binding.patch().state();
    if (shown && *shown == patch)
        return;
    shown = patch;
    for (auto& c : controls)
    {
        const auto alpha = patch::isIdle (patch, *c.spec) ? idleAlpha : 1.0f;
        c.widget->setAlpha (alpha);
        c.label->setAlpha (alpha);
    }
}

bool KnobPage::isDimmed (std::string_view schemaId) const
{
    const auto* control = findControl (schemaId);
    return control != nullptr && control->getAlpha() < 1.0f;
}

void KnobPage::addTab (Group& group)
{
    group.tab = std::make_unique<juce::TextButton> (group.title);
    group.tab->setComponentID ("tab." + group.name);
    group.tab->setColour (juce::TextButton::buttonOnColourId, juce::Colours::steelblue);
    group.tab->onClick = [this, name = group.name] { showGroup (name); };
    addAndMakeVisible (*group.tab);
    if (group.family != "lfo")
        return;
    group.edit = std::make_unique<juce::TextButton> ("Edit shape");
    group.edit->setComponentID ("edit." + group.name);
    group.edit->setTooltip ("Draw this LFO's shape by hand");
    group.edit->onClick = [this, name = group.name]
    {
        if (onEditShape)
            onEditShape (name);
    };
    addChildComponent (*group.edit);
}

void KnobPage::showGroup (const juce::String& name)
{
    juce::String family;
    for (const auto& group : groups)
        if (group.name == name)
            family = group.family;
    if (family.isEmpty())
        return;

    for (auto& group : groups)
        if (group.family == family)
        {
            group.shown = group.name == name;
            group.tab->setToggleState (group.shown, juce::dontSendNotification);
            if (group.edit != nullptr)
                group.edit->setVisible (group.shown);
            for (size_t i = group.first; i < group.first + group.count; ++i)
            {
                controls[i].label->setVisible (group.shown);
                controls[i].widget->setVisible (group.shown);
            }
        }
    if (family == "lfo" && onLfoShown)
        onLfoShown (name);
}

juce::Rectangle<int> KnobPage::getGroupBounds (const juce::String& name) const
{
    for (const auto& group : groups)
        if (group.name == name)
            return group.bounds;
    return {};
}

KnobPage::~KnobPage()
{
    stopTimer();
}

int KnobPage::layout (int width, bool apply)
{
    constexpr auto boxHeight = groupHeader + cellHeight + groupPadding;
    int x = 0, y = 0;

    for (size_t first = 0; first < groups.size();)
    {
        // The groups of one box, which is as wide as its widest: one, or a family's, one per tab.
        auto end = first + 1;
        while (end < groups.size() && groups[first].family.isNotEmpty() && groups[end].family == groups[first].family)
            ++end;

        int widest = 0;
        for (size_t g = first; g < end; ++g)
        {
            int cells = 0;
            for (size_t i = groups[g].first; i < groups[g].first + groups[g].count; ++i)
                cells += cellsFor (*controls[i].spec);
            widest = juce::jmax (widest, cells);
        }
        const auto boxWidth = widest * cellWidth + 2 * groupPadding;

        if (x > 0 && x + boxWidth > width) // wrap to the next row
        {
            x = 0;
            y += boxHeight + gap;
        }

        for (size_t g = first; apply && g < end; ++g)
        {
            auto& group = groups[g];
            group.bounds = { x, y, boxWidth, boxHeight };
            if (group.tab != nullptr)
                group.tab->setBounds (x + groupPadding + static_cast<int> (g - first) * tabWidth, y + 2, tabWidth - 4,
                                      groupHeader - 4);
            if (group.edit != nullptr)
                group.edit->setBounds (x + boxWidth - groupPadding - editWidth, y + 2, editWidth, groupHeader - 4);
            auto cellX = x + groupPadding;
            const auto cellY = y + groupHeader;

            for (size_t i = group.first; i < group.first + group.count; ++i)
            {
                auto& c = controls[i];
                if (isBoxSwitch (*c.spec))
                {
                    c.widget->setBounds (x + switchLeft, y + 1, switchWidth, groupHeader - 2);
                    continue;
                }
                const auto w = cellsFor (*c.spec) * cellWidth;
                juce::Rectangle<int> cell { cellX, cellY, w, cellHeight };
                c.label->setBounds (cell.removeFromTop (labelHeight));

                if (c.spec->kind == schema::Kind::floating || c.spec->kind == schema::Kind::integer)
                    c.widget->setBounds (cell);
                else
                    c.widget->setBounds (
                        cell.withSizeKeepingCentre (c.spec->kind == schema::Kind::choice ? w - 8 : 28, 24));
                cellX += w;
            }
        }

        x += boxWidth + gap;
        first = end;
    }

    return y + boxHeight;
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
        if (! group.shown)
            continue;

        const auto box = group.bounds.toFloat().reduced (0.5f);
        g.setColour (outline.withMultipliedAlpha (0.5f));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        if (group.tab != nullptr)
            continue; // its tab has its name

        g.setColour (text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (group.title, group.bounds.withHeight (groupHeader).reduced (groupPadding, 0),
                    juce::Justification::centredLeft);
    }
}

void KnobPage::resized()
{
    layout (getWidth(), true);
}

} // namespace synombie::ui
