#pragma once

#include "synombie/agent/IHttpClient.h"
#include "synombie/engine/AgentApps.h"
#include "synombie/engine/McpTools.h"
#include "synombie/net/IMcpTools.h"
#include "synombie/net/McpServer.h"
#include "synombie/storage/McpToken.h"
#include "synombie/storage/UserSettings.h"

#include <juce_events/juce_events.h>

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace synombie::engine
{

/** The one MCP endpoint of a process and the instances agents reach through it (MCP-03, HST-04): the switch, the
    port and the token are the hub's, so every window shows the same. Instances join when made and leave when
    closed. With several open, a call that needs one must name it, and is told which window was used last.

    The server's worker calls instructions(), list() and call(). No lock is held while an instance works but its own,
    so closing one waits for its own call only. The audio thread never sees the hub (AUDIO-THREAD.md R63). */
class McpHub final
    : public net::IMcpTools
    , private juce::AsyncUpdater
{
public:
    /** Without the user's own settings, token and apps, none of them is ever touched. */
    explicit McpHub (std::shared_ptr<storage::UserSettings> settings = std::make_shared<storage::UserSettings>(),
                     std::shared_ptr<storage::McpToken> secret = std::make_shared<storage::McpToken>(),
                     std::shared_ptr<AgentApps> usersApps = std::make_shared<AgentApps>(),
                     int usualPort = net::McpServer::firstPort);
    ~McpHub() override;

    /** The one every instance in this process shares, on the user's settings and token. */
    static std::shared_ptr<McpHub> shared();

    /** What an instance would like to be called, and the name of its patch, which may be empty. */
    struct Description
    {
        std::string name, patch;
    };

    /** Lets agents reach an instance until leave(); returns its id. `describe` runs on the message thread. When the
        user left the switch on, the endpoint starts soon after. Any thread. */
    std::string join (McpTools& tools, std::function<Description()> describe);

    /** Ends the call the instance is in, if any, and forgets it: `tools` is not used once this returns. Any thread. */
    void leave (const std::string& id);

    /** The name an instance goes by, in its window and for agents: the one it would like, with a number when another
        has it. It keeps the number for as long as it would like the same name. Any thread. */
    std::string nameFor (const std::string& id, const std::string& wanted);

    /** The user is at this instance's window. Any thread. */
    void windowUsed (const std::string& id);

    /** The user's switch, remembered (MCP-06), and a new token, which lets no agent in that was set up before
        (NFR-07). Message thread, as are the getters. */
    void switchOn (bool on);
    void renewToken();
    const net::McpServer& getServer() const noexcept { return server; }
    std::string getToken() const { return token->current(); }

    /** The user's AI apps, and which of them have reached this endpoint (MCP-05). */
    AgentApps& getApps() const noexcept { return *apps; }

    /** Looks for the apps, and asks each whether anyone is signed in and whether it has this endpoint, which may be
        off. Message thread, as the next four. */
    void lookForApps();

    /** Switches the endpoint on and has the app's own command add it. Returns why not, for the user, and then
        leaves everything as it was; how the command went is in getApps(). */
    juce::String connectApp (AgentApp app);

    /** The line that does the same in a terminal, with the token: for the clipboard only. Empty, with the reason in
        `why`, when there is no endpoint to connect to. */
    juce::String lineFor (AgentApp app, juce::String& why) const;

    /** Tries the connection as an app would; the answer comes to getApps().testResult(). */
    void testConnection();

    /** Whether the endpoint is where apps are told to look, and not on a port that it took because another DAW had
        that one. */
    bool hasUsualPort() const noexcept { return server.getPort() == firstPort; }

    /** For the user, when the endpoint runs on another port; else empty. */
    juce::String getAddressProblem() const;

    /** Why the last switchOn() or renewToken() failed, for the user; empty when it went well. */
    const juce::String& getProblem() const noexcept { return problem; }

    std::string instructions() const override;
    std::vector<tools::Tool> list() const override;
    tools::ToolResult call (const std::string& name, const std::string& arguments) override;
    void clientConnected (const std::string& clientName) override { apps->heardFrom (clientName); }

private:
    struct Instance
    {
        std::string id;
        McpTools* tools = nullptr;
        std::function<Description()> describe;
        std::string wanted, name; // guarded by `mutex`
        std::mutex working;       // held by the worker during a call to `tools`
        bool gone = false;        // guarded by `working`
    };
    using Instances = std::vector<std::shared_ptr<Instance>>;

    struct Listed
    {
        std::shared_ptr<Instance> instance;
        std::string name, patch;
        bool usedLast = false;
    };

    void handleAsyncUpdate() override; // starts the endpoint the user left on
    void start();
    void stop();
    std::string nameWhileLocked (Instance& instance, const std::string& wanted) const;
    std::vector<Listed> look (const Instances& at);
    std::string tell (const std::vector<Listed>& listed);
    tools::ToolResult refuse (const std::string& why, const std::vector<Listed>& listed);

    /** name_sound's answer with what agents now call that instance: a sound's name may be its instance's. */
    tools::ToolResult withNewName (const tools::ToolResult& named, const std::shared_ptr<Instance>& instance);

    const std::shared_ptr<storage::UserSettings> choices;
    const std::shared_ptr<storage::McpToken> token;
    const std::shared_ptr<AgentApps> apps;
    const int firstPort;
    juce::String problem;

    mutable std::mutex mutex; // held for moments only, never while an instance works or the message thread is awaited
    Instances instances;      // in the order they joined
    std::string lastUsed;
    bool stopping = false;

    std::map<juce::String, std::string> told; // worker: the id each name stood for when an agent last saw the list
    net::McpServer server { *this, SYNOMBIE_PLUGIN_VERSION }; // last: stopped before the rest goes

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpHub)
};

/** Where AI apps reach the endpoint on this port. */
std::string endpointUrl (int port);

/** Asks the endpoint for its instances as an AI app would, and says in one sentence what came of it: "Works: Bass,
    Lead", or what is wrong. Waits, and the answer needs the message thread: a worker's job. */
std::string testEndpoint (agent::IHttpClient& http, int port, const std::string& token);

} // namespace synombie::engine
