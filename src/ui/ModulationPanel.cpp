#include "synombie/ui/ModulationPanel.h"

#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/ui/Look.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>

namespace synombie::ui
{

namespace
{
constexpr int line = 24;
constexpr int gap = 4;
constexpr int padding = 6;
constexpr int rowHeight = 26;
constexpr int nameWidth = 230;
constexpr int titleWidth = 90;
constexpr int refreshHz = 15;

juce::String toJuce (const std::string& text)
{
    return juce::String::fromUTF8 (text.data(), static_cast<int> (text.size()));
}

const char* const emptyHint = "No routes yet. Pick a source and a target, then Add.";
} // namespace

/** One route: its name, a remove button and its amount. */
class ModulationPanel::Row : public juce::Component
{
public:
    Row (const patch::ModRoute& route, std::function<void (double)> onAmount, std::function<void()> onRemove)
        : name ({}, toJuce (schema::routeName (route.source, route.target)))
    {
        setComponentID (juce::String (route.source) + "->" + juce::String (route.target));

        name.setComponentID ("name");
        name.setFont (juce::FontOptions (13.0f));
        amount.setComponentID ("amount");
        amount.setTitle (name.getText() + " amount");
        amount.setRange (-1.0, 1.0, 0.01);
        amount.setNumDecimalPlacesToDisplay (2);
        amount.setDoubleClickReturnValue (true, 0.0);
        amount.setScrollWheelEnabled (false); // the wheel scrolls the list, it never changes a sound
        amount.setTooltip ("How far the source moves the target, as a fraction of the knob's travel");
        setAmount (route.amount);
        amount.onValueChange = [this, onAmount] { onAmount (amount.getValue()); };

        remove.setComponentID ("remove");
        remove.setTitle ("Remove " + name.getText());
        remove.setTooltip ("Remove this route");
        // The row goes at the next refresh, not here: a button must outlive its own click.
        remove.onClick = [this, onRemove]
        {
            setEnabled (false);
            onRemove();
        };

        addAndMakeVisible (name);
        addAndMakeVisible (amount);
        addAndMakeVisible (remove);
    }

    void setAmount (double value) { amount.setValue (value, juce::dontSendNotification); }

    void resized() override
    {
        auto area = getLocalBounds();
        remove.setBounds (area.removeFromRight (rowHeight).reduced (2));
        name.setBounds (area.removeFromLeft (nameWidth));
        amount.setBounds (area.withTrimmedRight (gap));
    }

private:
    juce::Label name;
    juce::Slider amount { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::TextButton remove { "x" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Row)
};

ModulationPanel::ModulationPanel (engine::PatchBinding& patchBinding)
    : binding (patchBinding)
{
    for (const auto id : schema::modSources())
    {
        sourceIds.emplace_back (id);
        source.addItem (toJuce (schema::sourceName (id)), static_cast<int> (sourceIds.size()));
    }
    for (const auto& spec : schema::parameters())
        if (spec.modulatable)
        {
            targetIds.emplace_back (spec.id);
            target.addItem (toJuce (schema::fullName (spec)), static_cast<int> (targetIds.size()));
        }
    source.setTextWhenNothingSelected ("Source");
    target.setTextWhenNothingSelected ("Target");
    source.setTitle ("Modulation source");
    target.setTitle ("Modulation target");

    const auto choose = [this] { addButton.setEnabled (source.getSelectedId() != 0 && target.getSelectedId() != 0); };
    source.onChange = choose;
    target.onChange = choose;
    choose();
    addButton.onClick = [this] { add(); };

    count.setJustificationType (juce::Justification::centredRight);
    status.setFont (juce::FontOptions (13.0f));
    status.setJustificationType (juce::Justification::centredLeft);

    struct Named
    {
        juce::Component& component;
        const char* id;
    };
    for (auto [component, id] :
         { Named { source, "modSource" }, Named { target, "modTarget" }, Named { addButton, "modAdd" },
           Named { count, "modCount" }, Named { status, "modStatus" } })
    {
        component.setComponentID (id);
        addAndMakeVisible (component);
    }
    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    count.setText ("0/" + juce::String (schema::maxModRoutes), juce::dontSendNotification);
    say (emptyHint);
    refresh();
    startTimerHz (refreshHz);
}

ModulationPanel::~ModulationPanel()
{
    stopTimer();
}

bool ModulationPanel::hasRoute (const std::string& from, const std::string& to) const
{
    const auto& routes = binding.patch().state().mods;
    return std::any_of (routes.begin(), routes.end(),
                        [&] (const patch::ModRoute& r) { return r.source == from && r.target == to; });
}

void ModulationPanel::add()
{
    if (source.getSelectedId() == 0 || target.getSelectedId() == 0)
        return;
    const auto& from = sourceIds[static_cast<std::size_t> (source.getSelectedItemIndex())];
    const auto& to = targetIds[static_cast<std::size_t> (target.getSelectedItemIndex())];
    if (hasRoute (from, to)) // adding it again would reset its amount
    {
        say ("That route is already there: change its amount below.");
        return;
    }

    const auto result = binding.addModulation (from, to, newRouteAmount);
    refresh();
    if (! result.ok())
        say (juce::String (result.error));
}

void ModulationPanel::refresh()
{
    const auto& routes = binding.patch().state().mods;
    if (routes == shown)
        return;

    const auto sameRoutes =
        std::equal (routes.begin(), routes.end(), shown.begin(), shown.end(),
                    [] (const auto& a, const auto& b) { return a.source == b.source && a.target == b.target; });
    shown = routes;

    if (sameRoutes) // only amounts moved: the rows stay, so a slider being dragged is not replaced
    {
        for (std::size_t i = 0; i < rows.size(); ++i)
            rows[i]->setAmount (shown[i].amount);
        return;
    }

    rows.clear();
    for (const auto& route : shown)
    {
        const auto from = route.source, to = route.target;
        rows.push_back (std::make_unique<Row> (
            route,
            [this, from, to] (double amount)
            {
                if (hasRoute (from, to)) // an agent may have just removed it: a drag must not bring it back
                    binding.addModulation (from, to, amount);
            },
            [this, from, to] { binding.removeModulation (from, to); }));
        list.addAndMakeVisible (*rows.back());
    }
    count.setText (juce::String (getNumRows()) + "/" + juce::String (schema::maxModRoutes), juce::dontSendNotification);
    say (rows.empty() ? emptyHint : "");
    layoutRows();
}

juce::Component* ModulationPanel::findRow (const juce::String& from, const juce::String& to) const
{
    return list.findChildWithID (from + "->" + to);
}

void ModulationPanel::layoutRows()
{
    const auto width = viewport.getWidth() - viewport.getScrollBarThickness();
    list.setSize (juce::jmax (0, width), getNumRows() * (rowHeight + gap));
    int y = 0;
    for (auto& row : rows)
    {
        row->setBounds (0, y, list.getWidth(), rowHeight);
        y += rowHeight + gap;
    }
}

void ModulationPanel::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat());
    g.setColour (getLookAndFeel().findColour (juce::GroupComponent::textColourId));
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText ("Modulation", getLocalBounds().reduced (padding).removeFromTop (line),
                juce::Justification::centredLeft);
}

void ModulationPanel::say (const juce::String& message)
{
    status.setText (message, juce::dontSendNotification);
    status.setTooltip (message); // the line cuts off a long one
}

void ModulationPanel::resized()
{
    auto area = getLocalBounds().reduced (padding);
    auto top = area.removeFromTop (line);
    top.removeFromLeft (titleWidth);
    for (auto [component, width] :
         { std::pair<juce::Component*, int> { &source, 110 }, { &target, 190 }, { &addButton, 50 } })
    {
        component->setBounds (top.removeFromLeft (width));
        top.removeFromLeft (gap);
    }
    count.setBounds (top.removeFromRight (50));
    status.setBounds (top);

    area.removeFromTop (gap);
    viewport.setBounds (area);
    layoutRows();
}

} // namespace synombie::ui
