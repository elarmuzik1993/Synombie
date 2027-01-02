#include "synombie/ui/KnobPage.h"

#include "synombie/engine/Parameters.h"
#include "synombie/patch/Idle.h"
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/ui/Look.h"
#include "synombie/ui/Palette.h"

namespace synombie::ui
{

namespace
{
constexpr int cellWidth = 59; // both oscillators fit beside the chat
constexpr int labelHeight = 16;
constexpr int widgetHeight = 68;
constexpr int cellHeight = labelHeight + widgetHeight;
constexpr int groupHeader = 28;
constexpr int headerRow = 22; // the height of what is in it
constexpr int groupPadding = 6;
constexpr int gap = 8;
constexpr int envTabWidth = 70, lfoTabWidth = 52;
constexpr int editWidth = 80;
constexpr int menuWidth = 130;
constexpr int switchLeft = 52, switchWidth = 52; // after the box's name
constexpr int boxHeight = groupHeader + cellHeight + groupPadding;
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

/** The menu that says what the whole box is, which goes at the right of its header. */
bool isBoxMenu (const schema::ParamSpec& spec)
{
    return spec.kind == schema::Kind::choice
        && (spec.name() == "wavetable" || spec.name() == "type" || spec.name() == "shape");
}

int tabWidthOf (const juce::String& family)
{
    return family == "lfo" ? lfoTabWidth : envTabWidth;
}

int cellsFor (const schema::ParamSpec& spec)
{
    if (isBoxSwitch (spec) || isBoxMenu (spec))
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
                slider->setTextBoxStyle (juce::Slider::TextBoxBelow, false, cellWidth, 16);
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
        c.label->setFont (juce::FontOptions (12.0f));
        c.label->setBorderSize ({});

        addChildComponent (*c.label);
        c.label->setVisible (cellsFor (spec) > 0);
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
                controls[i].label->setVisible (group.shown && cellsFor (*controls[i].spec) > 0);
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

int KnobPage::leastWidthOf (const Box& box) const
{
    int cells = 0;
    bool hasMenu = false, hasEdit = false;
    for (size_t g = box.first; g < box.end; ++g)
    {
        int ofGroup = 0;
        for (size_t i = groups[g].first; i < groups[g].first + groups[g].count; ++i)
        {
            ofGroup += cellsFor (*controls[i].spec);
            hasMenu = hasMenu || isBoxMenu (*controls[i].spec);
        }
        cells = juce::jmax (cells, ofGroup);
        hasEdit = hasEdit || groups[g].edit != nullptr;
    }
    const auto& family = groups[box.first].family;
    const auto tabs = static_cast<int> (box.end - box.first) * tabWidthOf (family);
    const auto header = (family.isNotEmpty() ? tabs : switchLeft + switchWidth) + (hasMenu ? gap + menuWidth : 0)
        + (hasEdit ? gap + editWidth : 0);
    return juce::jmax (cells * cellWidth, hasMenu || hasEdit ? header : 0) + 2 * groupPadding;
}

std::vector<std::vector<KnobPage::Box>> KnobPage::rowsFor (int width) const
{
    std::vector<std::vector<Box>> rows;
    int used = 0;
    for (size_t first = 0; first < groups.size();)
    {
        Box box { first, first + 1, 0 };
        while (box.end < groups.size() && groups[first].family.isNotEmpty()
               && groups[box.end].family == groups[first].family)
            ++box.end;
        box.width = leastWidthOf (box);

        if (rows.empty() || used + gap + box.width > width)
        {
            rows.emplace_back();
            used = -gap;
        }
        used += gap + box.width;
        rows.back().push_back (box);
        first = box.end;
    }

    for (auto& row : rows) // what is left over goes to each by its size
    {
        int least = 0;
        for (const auto& box : row)
            least += box.width;
        auto toShare = width - static_cast<int> (row.size() - 1) * gap;
        for (auto& box : row)
        {
            const auto share = box.width * toShare / least;
            least -= box.width;
            toShare -= share;
            box.width = share;
        }
    }
    return rows;
}

void KnobPage::place (Group& group, int tabIndex, juce::Rectangle<int> box)
{
    group.bounds = box;
    auto area = box.reduced (groupPadding, 0);
    auto header = area.removeFromTop (groupHeader).withSizeKeepingCentre (area.getWidth(), headerRow);
    const auto tabWidth = tabWidthOf (group.family);
    if (group.tab != nullptr)
        group.tab->setBounds (header.getX() + tabIndex * tabWidth, header.getY(), tabWidth - 4, headerRow);
    if (group.edit != nullptr)
    {
        group.edit->setBounds (header.removeFromRight (editWidth));
        header.removeFromRight (gap);
    }

    for (size_t i = group.first; i < group.first + group.count; ++i)
    {
        auto& c = controls[i];
        if (isBoxSwitch (*c.spec))
        {
            c.widget->setBounds (box.getX() + switchLeft, header.getY(), switchWidth, headerRow);
            continue;
        }
        if (isBoxMenu (*c.spec))
        {
            c.widget->setBounds (header.removeFromRight (menuWidth));
            continue;
        }
        auto cell = area.removeFromLeft (cellsFor (*c.spec) * cellWidth).withHeight (cellHeight);
        const auto isMenu = c.spec->kind == schema::Kind::choice;
        c.label->setBounds (cell.removeFromTop (labelHeight));
        if (isMenu || c.spec->kind == schema::Kind::boolean)
            cell = cell.withSizeKeepingCentre (isMenu ? cell.getWidth() - 8 : 28, 24);
        c.widget->setBounds (cell);
    }
}

int KnobPage::getHeightForWidth (int width)
{
    return static_cast<int> (rowsFor (width).size()) * (boxHeight + gap) - gap;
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
    for (const auto& group : groups)
    {
        if (! group.shown)
            continue;

        drawCard (g, group.bounds.toFloat());
        if (group.tab != nullptr)
            continue; // its tab has its name

        g.setColour (palette::text);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (group.title, group.bounds.withHeight (groupHeader).reduced (groupPadding, 0),
                    juce::Justification::centredLeft);
    }
}

void KnobPage::resized()
{
    int y = 0;
    for (const auto& row : rowsFor (getWidth()))
    {
        int x = 0;
        for (const auto& box : row)
        {
            for (size_t g = box.first; g < box.end; ++g)
                place (groups[g], static_cast<int> (g - box.first), { x, y, box.width, boxHeight });
            x += box.width + gap;
        }
        y += boxHeight + gap;
    }
}

} // namespace synombie::ui
