#pragma once

#include "synombie/engine/PatchBinding.h"
#include "synombie/patch/PatchState.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace synombie::ui
{

/** The mod routes (RDD ENG-05): pick a source and a target and Add; one row per route with its
    amount and a remove button. The list follows the patch, so routes made by an agent, a preset
    or the DAW project show up too. Children carry component ids (modSource, modTarget, modAdd,
    modCount, modStatus; a row is "source->target", holding amount and remove) for tests and
    accessibility. Message thread. */
class ModulationPanel
    : public juce::Component
    , private juce::Timer
{
public:
    explicit ModulationPanel (engine::PatchBinding& binding);
    ~ModulationPanel() override;

    static constexpr int preferredWidth = 360;
    static constexpr double newRouteAmount = 0.25;

    /** Shows the patch's routes as they are now; a timer calls it, so a caller seldom has to. */
    void refresh();

    /** The row of this route, or nullptr. */
    juce::Component* findRow (const juce::String& source, const juce::String& target) const;

    int getNumRows() const noexcept { return static_cast<int> (rows.size()); }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    class Row;

    void timerCallback() override { refresh(); }
    void add();
    void layoutRows();
    bool hasRoute (const std::string& source, const std::string& target) const;

    engine::PatchBinding& binding;
    std::vector<patch::ModRoute> shown;

    juce::ComboBox source, target; // show names; the ids by item index:
    std::vector<std::string> sourceIds, targetIds;
    juce::TextButton addButton { "Add" };
    juce::Label count, status;
    juce::Component list;
    std::vector<std::unique_ptr<Row>> rows; // children of `list`
    juce::Viewport viewport;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulationPanel)
};

} // namespace synombie::ui
