#pragma once

#include "synombie/engine/McpHub.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace synombie::ui
{

/** The apps to offer: those that are found and not connected. None until all have been looked for, nor when this
    endpoint is not where apps are told to look. */
std::vector<engine::AgentApp> appsToOffer (const engine::McpHub& hub);

/** "Claude Code, Antigravity and Codex" */
juce::String foundWords (const std::vector<engine::AgentApp>& apps);

/** "Connect Codex", "Connect both", "Connect all 3" */
juce::String connectWords (const std::vector<engine::AgentApp>& apps);

/** The one question of the first opening (MCP-05): may SYNOMBIE be added to the AI apps on this computer? It changes
    nothing itself. As wide as ChatPanel.

    Children carry component ids (questionTitle, found, questionWords, connectAll, notNow, questionStatus) for tests and
    accessibility. Message thread. */
class ConnectQuestion : public juce::Component
{
public:
    ConnectQuestion();

    static constexpr int preferredHeight = 260; // over the cards, while the chat is hidden

    /** Asks about these, which are not none. */
    void ask (std::vector<engine::AgentApp> apps);

    /** The apps it asks about. */
    const std::vector<engine::AgentApp>& getApps() const noexcept { return offered; }

    /** Why connecting did not work, until it asks again. */
    void say (const juce::String& why);

    std::function<void()> onConnect, onNotNow;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    std::vector<engine::AgentApp> offered;
    juce::Label title, found, words, status;
    juce::TextButton connectButton, notNowButton { "Not now" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConnectQuestion)
};

} // namespace synombie::ui
