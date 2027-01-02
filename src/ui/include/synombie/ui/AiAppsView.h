#pragma once

#include "synombie/engine/McpHub.h"
#include "synombie/ui/AgentRows.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace synombie::ui
{

/** What a user without an API key sees in the chat's place (CHT-07): their AI apps with the next step for each, a first
    sound to ask for, and the way to the built-in chat. As large as ChatPanel.

    Children carry component ids (appsTitle, apps for the rows, appsStatus, example, copyExample, appsSave, appsLibrary,
    useChat) for tests and accessibility. Message thread. */
class AiAppsView : public juce::Component
{
public:
    explicit AiAppsView (engine::McpHub& hub);

    /** Shows everything as it is now; called while the view is seen. */
    void refresh();

    /** Looks for the apps: called when the view appears. */
    void reopen();

    AgentRows& getRows() noexcept { return rows; }

    /** What the header's buttons of these names do, and the way to the chat. */
    std::function<void()> onSave, onLibrary, onUseChat;

    /** Called once a button of a row has done its work. */
    std::function<void()> onPress;

    /** Takes the example; the clipboard, unless a test sets another. */
    std::function<void (const juce::String&)> onCopy;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    AgentRows rows;
    juce::Label title, status, example;
    juce::TextButton copyButton { "Copy" }, saveButton { "Save this sound" }, libraryButton { "Library" },
        chatButton { "Use the built-in chat (API key or local model)" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AiAppsView)
};

} // namespace synombie::ui
