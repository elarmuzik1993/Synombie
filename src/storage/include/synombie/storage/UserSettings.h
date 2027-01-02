#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

namespace synombie::storage
{

/** What is shown in the chat's place. */
enum class ChatView
{
    automatic, // the user has not chosen: the AI apps while there is no API key
    apps,
    chat
};

/** The user's choices, which belong to no patch or DAW project (TDD "Chat off"): settings.json in the
    app data folder. Read once, when made; written when a choice changes. Without a file they last as
    long as the object: for tests and headless use. Reading a choice is safe on any thread. */
class UserSettings
{
public:
    explicit UserSettings (juce::File settingsFile = {});

    /** SYNOMBIE/settings.json in Application Support on macOS, AppData on Windows, ~/.config on Linux. */
    static juce::File defaultFile();

    /** The one every instance in this process shares, on defaultFile(). */
    static std::shared_ptr<UserSettings> shared();

    /** Whether the built-in chat is on (CHT-06); it is not until the user switches it on. */
    bool isChatOn() const noexcept { return chatOn.load(); }

    /** Message thread, which writes the few bytes itself until there is an I/O worker. Takes effect at
        once; false when it could not be written, and so will not be remembered. */
    bool setChatOn (bool on);

    /** What the user wants in the chat's place (CHT-07). */
    ChatView getChatView() const noexcept { return chatView.load(); }

    /** As setChatOn. */
    bool setChatView (ChatView view);

    /** Whether the user has answered the question of the first opening, which offers to connect the AI apps (MCP-05).
     */
    bool wasAskedToConnect() const noexcept { return askedToConnect.load(); }

    /** As setChatOn. */
    bool setAskedToConnect (bool asked);

    /** Whether the user has switched the MCP endpoint on; it is off until then (MCP-06). */
    bool isMcpOn() const noexcept { return mcpOn.load(); }

    /** As setChatOn. */
    bool setMcpOn (bool on);

    /** The size of the window, 1 being its designed one; what was written, whatever it was. */
    double getWindowScale() const noexcept { return windowScale.load(); }

    /** As setChatOn. */
    bool setWindowScale (double scale);

private:
    template<typename Value>
    bool write (const char* key, Value value) const;

    juce::File file;
    std::atomic<bool> chatOn { false };
    std::atomic<ChatView> chatView { ChatView::automatic };
    std::atomic<bool> askedToConnect { false };
    std::atomic<bool> mcpOn { false };
    std::atomic<double> windowScale { 1.0 };

    JUCE_DECLARE_NON_COPYABLE (UserSettings)
};

} // namespace synombie::storage
