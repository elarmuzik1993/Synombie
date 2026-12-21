#pragma once

#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/KnobPage.h"
#include "synombie/ui/McpPanel.h"
#include "synombie/ui/ModulationPanel.h"
#include "synombie/ui/ProviderPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** The editor: a title, the knob page generated from the schema (RDD SCH-06), the mod routes
    beside it (ENG-05), the M0 provider test (PRV-02) and the M0 MCP strip (MCP-05). The chat
    panel and its on/off toggle (CHT-06) replace the test in M2; the Connect panel replaces the
    strip in M3. Message thread. */
class SynthEditor : public juce::AudioProcessorEditor
{
public:
    explicit SynthEditor (engine::SynthProcessor& p);
    ~SynthEditor() override = default;

    KnobPage& getKnobPage() noexcept { return knobs; }
    ProviderPanel& getProviderPanel() noexcept { return providerPanel; }
    ModulationPanel& getModulationPanel() noexcept { return modulation; }
    McpPanel& getMcpPanel() noexcept { return mcpPanel; }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title { {}, SYNOMBIE_PLUGIN_PRODUCT_NAME };
    juce::Label hint { {}, "Play MIDI notes. Turn the knobs, or let an agent do it over MCP." };
    KnobPage knobs;
    ModulationPanel modulation;
    ProviderPanel providerPanel;
    McpPanel mcpPanel;
    juce::TooltipWindow tooltips { this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditor)
};

} // namespace synombie::ui
