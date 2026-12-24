#pragma once

#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/ChatPanel.h"
#include "synombie/ui/KnobPage.h"
#include "synombie/ui/McpPanel.h"
#include "synombie/ui/ModulationPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** The editor: a title, the knob page generated from the schema (RDD SCH-06), the mod routes
    beside it (ENG-05), the chat (CHT-01) and the M0 MCP strip (MCP-05), which the Connect panel of
    M3 replaces. The chat's on/off toggle (CHT-06) is still to come. Message thread. */
class SynthEditor : public juce::AudioProcessorEditor
{
public:
    explicit SynthEditor (engine::SynthProcessor& p);
    ~SynthEditor() override = default;

    KnobPage& getKnobPage() noexcept { return knobs; }
    ChatPanel& getChatPanel() noexcept { return chatPanel; }
    ModulationPanel& getModulationPanel() noexcept { return modulation; }
    McpPanel& getMcpPanel() noexcept { return mcpPanel; }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title { {}, SYNOMBIE_PLUGIN_PRODUCT_NAME };
    juce::Label hint { {}, "Play MIDI notes. Turn the knobs, or describe a sound in the chat below." };
    KnobPage knobs;
    ModulationPanel modulation;
    ChatPanel chatPanel;
    McpPanel mcpPanel;
    juce::TooltipWindow tooltips { this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditor)
};

} // namespace synombie::ui
