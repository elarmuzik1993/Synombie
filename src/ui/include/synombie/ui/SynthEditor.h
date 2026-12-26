#pragma once

#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/ChatPanel.h"
#include "synombie/ui/HistoryButton.h"
#include "synombie/ui/KnobPage.h"
#include "synombie/ui/LibraryButton.h"
#include "synombie/ui/McpPanel.h"
#include "synombie/ui/ModulationPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** The editor: a title, the knob page generated from the schema (RDD SCH-06), the mod routes
    beside it (ENG-05), the chat (CHT-01) and the M0 MCP strip (MCP-05), which the Connect panel of
    M3 replaces. The switch in the header (CHT-06, component id chatSwitch) hides the chat;
    History (LIB-02, component id history) and Library (LIB-04, library) beside it stay. Message thread. */
class SynthEditor
    : public juce::AudioProcessorEditor
    , private juce::Timer
{
public:
    explicit SynthEditor (engine::SynthProcessor& p);
    ~SynthEditor() override;

    /** Shows or hides the chat as the user's setting says; a timer calls it, for another instance may
        have changed it. The window is that much shorter with the chat off. */
    void followChatSwitch();

    KnobPage& getKnobPage() noexcept { return knobs; }
    ChatPanel& getChatPanel() noexcept { return chatPanel; }
    ModulationPanel& getModulationPanel() noexcept { return modulation; }
    McpPanel& getMcpPanel() noexcept { return mcpPanel; }

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override { followChatSwitch(); }
    int heightNow();

    engine::ChatWorker& chat;
    juce::Label title { {}, SYNOMBIE_PLUGIN_PRODUCT_NAME };
    juce::Label hint;
    juce::ToggleButton chatSwitch { "Chat" };
    HistoryButton historyButton;
    LibraryButton libraryButton;
    KnobPage knobs;
    ModulationPanel modulation;
    ChatPanel chatPanel;
    McpPanel mcpPanel;
    juce::TooltipWindow tooltips { this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditor)
};

} // namespace synombie::ui
