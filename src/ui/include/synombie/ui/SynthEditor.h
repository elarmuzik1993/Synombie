#pragma once

#include "synombie/engine/SynthProcessor.h"
#include "synombie/ui/ChatArea.h"
#include "synombie/ui/ChatPanel.h"
#include "synombie/ui/HistoryButton.h"
#include "synombie/ui/KnobPage.h"
#include "synombie/ui/LfoDrawingPanel.h"
#include "synombie/ui/LibraryButton.h"
#include "synombie/ui/Look.h"
#include "synombie/ui/McpPanel.h"
#include "synombie/ui/ModulationPanel.h"
#include "synombie/ui/SavePanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace synombie::ui
{

/** The editor: a title, the sound's name beside it (SND-06, component id soundName; a click edits it), the knob page
    generated from the schema (RDD SCH-06), the mod routes under it (ENG-05) and the chat (CHT-01) as a column beside
   both. The switch in the header (CHT-06, component id chatSwitch) hides the chat, whose room the knobs and the routes
   take, with the first opening's question (MCP-05) over them; History (LIB-02, component id history), Save (LIB-09,
   saveSound), Library (LIB-04, library) and Connect (MCP-05, connect) beside it stay. Save and Connect each open a
   panel over the knobs, one at a time; a click elsewhere closes it. An LFO's Edit shape opens the drawing panel over
   what lies under the LFOs, whose knobs stay in reach; it follows the LFO tabs and stays until it is closed.

    At the foot are the status line (component id status) and the Monolit Beatz logo (logo).

    Everything lies on one component of a fixed size, which is scaled to the window: dragging the
    corner scales the whole editor, and the size is a user setting. Message thread. */
class SynthEditor
    : public juce::AudioProcessorEditor
    , private juce::Timer
{
public:
    explicit SynthEditor (engine::SynthProcessor& p);
    ~SynthEditor() override;

    static constexpr double smallestScale = 0.6, largestScale = 1.5;

    /** The scale to open at: the user's, or less when the window would not fit this screen area. */
    static double openingScale (double wanted, juce::Rectangle<int> designed, juce::Rectangle<int> screen);

    /** Shows or hides the chat as the user's setting says; a timer calls it, for another instance may
        have changed it. */
    void followChatSwitch();

    /** Keeps the size the user has given the window, once the mouse is let go; a timer calls it. */
    void rememberSize();

    /** 1 at the designed size. */
    double getScale() const noexcept { return static_cast<double> (getWidth()) / content.getWidth(); }

    /** What the window shows, at its designed size: the panels' bounds are in it. */
    juce::Component& getContent() noexcept { return content; }

    KnobPage& getKnobPage() noexcept { return knobs; }
    ChatArea& getChatArea() noexcept { return chatArea; }
    ChatPanel& getChatPanel() noexcept { return chatArea.getChatPanel(); }
    ModulationPanel& getModulationPanel() noexcept { return modulation; }
    McpPanel& getMcpPanel() noexcept { return mcpPanel; }
    SavePanel& getSavePanel() noexcept { return savePanel; }
    LfoDrawingPanel& getLfoDrawingPanel() noexcept { return drawing; }

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;

private:
    void timerCallback() override;
    void layOut();
    void tell (const juce::String& message);
    void showConnect (bool open);
    void showSave (bool open);
    void showName();

    const juce::SharedResourcePointer<SharedLook> sharedLook; // before every component
    engine::SynthProcessor& synth;
    engine::ChatWorker& chat;
    juce::Component content; // before what lies on it
    juce::Label title { {}, SYNOMBIE_PLUGIN_PRODUCT_NAME };
    juce::Label soundName;
    juce::Label hint; // the status line at the foot
    juce::ImageComponent logo;
    juce::ToggleButton chatSwitch { "Chat" };
    juce::TextButton connectButton { "Connect" };
    HistoryButton historyButton;
    juce::TextButton saveButton { "Save" };
    LibraryButton libraryButton;
    KnobPage knobs;
    ModulationPanel modulation;
    ChatArea chatArea;
    LfoDrawingPanel drawing;
    McpPanel mcpPanel;
    SavePanel savePanel;
    juce::TooltipWindow tooltips { &content };
    double rememberedScale = 1.0;
    bool chatIsOn = false; // as the editor is laid out

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthEditor)
};

} // namespace synombie::ui
