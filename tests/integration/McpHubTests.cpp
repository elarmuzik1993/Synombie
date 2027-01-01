// Several instances on one MCP endpoint (MCP-03, HST-04): names, which one a call is for, and closing one.
#include "fakes/FakeCommandRunner.h"
#include "support/OfflineRenderer.h"
#include "synombie/engine/McpHub.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/net/LocalHttpClient.h"
#include "synombie/tools/Registry.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace synombie;
using Catch::Matchers::ContainsSubstring;
using json = nlohmann::json;

namespace
{
std::unique_ptr<engine::SynthProcessor> makeSynth (const std::shared_ptr<engine::McpHub>& hub)
{
    return std::make_unique<engine::SynthProcessor> (std::make_shared<storage::UserSettings>(), nullptr, nullptr,
                                                     std::make_shared<engine::KeyRing>(), hub);
}

double cutoff (engine::SynthProcessor& p)
{
    return static_cast<double> (p.getState().getRawParameterValue ("filter.cutoff_hz")->load());
}

/** Runs `job` on another thread, as the MCP worker does, while the message loop runs here. */
void onWorker (const std::function<void()>& job)
{
    std::atomic<bool> done { false };
    std::thread worker (
        [&]
        {
            job();
            done = true;
        });
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (10);
    while (! done && std::chrono::steady_clock::now() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
    worker.join();
}

tools::ToolResult callHub (engine::McpHub& hub, const std::string& name, const json& arguments = json::object())
{
    tools::ToolResult result;
    onWorker ([&] { result = hub.call (name, arguments.dump()); });
    return result;
}

json cutoffTo (double hz, const std::string& instance = {})
{
    json arguments { { "changes", json::array ({ { { "id", "filter.cutoff_hz" }, { "value", hz } } }) } };
    if (! instance.empty())
        arguments["instance"] = instance;
    return arguments;
}

json listed (engine::McpHub& hub)
{
    const auto result = callHub (hub, tools::listInstances);
    REQUIRE_FALSE (result.isError);
    return json::parse (result.text)["instances"];
}

void tellTrack (engine::SynthProcessor& p, const char* name)
{
    juce::AudioProcessor::TrackProperties track;
    track.name = juce::String (name);
    p.updateTrackProperties (track);
}
} // namespace

TEST_CASE ("two instances are edited separately, by name or id (MCP-03)", "[mcp][hub][engine]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    CHECK (hub->list().size() == tools::toolsFor (tools::Client::mcp).size() + 1);
    const auto bass = makeSynth (hub);
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (900)).isError); // one open: no name needed
    CHECK (cutoff (*bass) == Catch::Approx (900).epsilon (0.001));
    CHECK_THAT (callHub (*hub, "set_params", cutoffTo (500, "Lead")).text, ContainsSubstring ("called \"Lead\""));

    const auto lead = makeSynth (hub);
    tellTrack (*bass, "Bass");
    tellTrack (*lead, "Lead");

    lead->windowUsed();
    const auto refused = callHub (*hub, "set_params", cutoffTo (200));
    CHECK (refused.isError);
    CHECK_THAT (refused.text, ContainsSubstring ("\"Bass\"") && ContainsSubstring ("\"Lead\""));
    CHECK (cutoff (*bass) == Catch::Approx (900).epsilon (0.001));

    const auto all = listed (*hub);
    REQUIRE (all.size() == 2);
    CHECK (all[0]["name"] == "Bass");
    CHECK (all[0]["used_last"] == false);
    CHECK (all[1]["name"] == "Lead");
    CHECK (all[1]["used_last"] == true);

    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (300, "bass ")).isError);
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (4000, all[1]["id"].get<std::string>())).isError);
    CHECK (cutoff (*bass) == Catch::Approx (300).epsilon (0.001));
    CHECK (cutoff (*lead) == Catch::Approx (4000).epsilon (0.001));

    CHECK_FALSE (callHub (*hub, "undo", { { "instance", "Bass" } }).isError); // each has undo steps of its own
    CHECK (cutoff (*bass) == Catch::Approx (900).epsilon (0.001));
    CHECK (cutoff (*lead) == Catch::Approx (4000).epsilon (0.001));

    CHECK_FALSE (callHub (*hub, "get_sound_guide", { { "sound", "bass" } }).isError); // the same for all
    CHECK (callHub (*hub, "get_patch", { { "instance", 7 } }).isError);
    CHECK (callHub (*hub, "explode", { { "instance", "Bass" } }).isError);
}

TEST_CASE ("names are told apart, and one that moved is refused once (HST-04)", "[mcp][hub][engine]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    auto first = makeSynth (hub);
    const auto second = makeSynth (hub);
    CHECK (first->getInstanceName() == "SYNOMBIE");
    CHECK (second->getInstanceName() == "SYNOMBIE 2");
    tellTrack (*first, "Bass");
    tellTrack (*second, "bass");
    CHECK (first->getInstanceName() == "Bass");
    CHECK (second->getInstanceName() == "bass 2");
    CHECK (listed (*hub)[1]["name"] == "bass 2");

    first.reset();
    CHECK (second->getInstanceName() == "bass 2"); // a name does not change under the agent
    const auto third = makeSynth (hub);
    tellTrack (*third, "Bass");
    CHECK (third->getInstanceName() == "Bass");

    const auto moved = callHub (*hub, "set_params", cutoffTo (333, "Bass"));
    CHECK (moved.isError);
    CHECK_THAT (moved.text, ContainsSubstring ("another instance now"));
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (333, "Bass")).isError); // told now
    CHECK (cutoff (*third) == Catch::Approx (333).epsilon (0.001));
}

TEST_CASE ("a typed name wins, comes back with the project and survives a preset (HST-04)", "[mcp][hub][engine]")
{
    engine::SynthProcessor p;
    REQUIRE (p.getPatchBinding()
                 .loadPresetJson (R"({"format":"aisynth-preset","version":1,"meta":{"name":"Warm Pad"}})")
                 .ok());
    CHECK (p.getInstanceName() == "Warm Pad");
    juce::MemoryBlock unnamed;
    p.getStateInformation (unnamed);
    tellTrack (p, "Track 3");
    CHECK (p.getInstanceName() == "Track 3");
    p.renameInstance (juce::String::fromUTF8 ("  Sub \xc3\xbc\n1 "));
    CHECK (p.getInstanceName() == "Sub \xc3\xbc 1");

    juce::MemoryBlock project;
    p.getStateInformation (project);
    engine::SynthProcessor q;
    q.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
    CHECK (q.getInstanceName() == "Sub \xc3\xbc 1");
    CHECK (p.getPatchBinding().toPresetJson().find ("Sub") == std::string::npos); // not in the patch
    REQUIRE (
        q.getPatchBinding().loadPresetJson (R"({"format":"aisynth-preset","version":1,"meta":{"name":"Pluck"}})").ok());
    CHECK (q.getInstanceName() == "Sub \xc3\xbc 1");

    q.renameInstance ({});
    CHECK (q.getInstanceName() == "Pluck");
    p.setStateInformation (unnamed.getData(), static_cast<int> (unnamed.getSize())); // another project's
    CHECK (p.getInstanceName() == "Track 3");
}

TEST_CASE ("closing an instance during a call ends that call only", "[mcp][hub][engine][threads]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    const auto stays = makeSynth (hub);
    stays->renameInstance ("Stays");
    for (int round = 0; round < 6; ++round)
    {
        auto closes = makeSynth (hub);
        closes->renameInstance ("Closes");
        std::atomic<bool> stop { false }, ended { false };
        std::atomic<int> edits { 0 }, kept { 0 }, wrong { 0 };
        std::thread worker (
            [&]
            {
                while (! stop)
                {
                    if (! hub->call (round % 2 == 0 ? "set_params" : "render_and_analyze",
                                     round % 2 == 0 ? cutoffTo (700, "Closes").dump() : R"({"instance":"Closes"})")
                              .isError)
                        ++edits;
                    if (hub->call ("get_patch", R"({"instance":"Stays"})").isError)
                        ++wrong;
                    else
                        ++kept;
                }
                ended = true;
            });
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (20);
        while ((edits == 0 || kept == 0) && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (1 + round);
        closes.reset(); // on the message thread, which the worker may be waiting for
        const auto before = kept.load();
        while (kept < before + 2 && std::chrono::steady_clock::now() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        CHECK (kept >= before + 2);
        stop = true;
        while (! ended)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
        worker.join();
        CHECK (edits > 0);
        CHECK (wrong == 0);
    }
    CHECK (listed (*hub).size() == 1);
}

TEST_CASE ("the endpoint is one for all, and stays while any instance is open (MCP-03)", "[mcp][hub][engine]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    auto first = makeSynth (hub);
    first->getMcpHub().switchOn (true);
    if (! hub->getServer().isRunning())
        SKIP ("ports 47800 to 47809 are all taken here");
    const auto port = hub->getServer().getPort();
    auto second = makeSynth (hub);
    CHECK (second->getMcpHub().getServer().getPort() == port);
    first.reset();
    CHECK (hub->getServer().getPort() == port);
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (800)).isError);
    CHECK (cutoff (*second) == Catch::Approx (800).epsilon (0.001));
    second->getMcpHub().switchOn (false);
    CHECK_FALSE (hub->getServer().isRunning());
}

TEST_CASE ("four instances on four threads each match their solo render (R98)", "[mcp][hub][engine][threads]")
{
    constexpr int block = 128, blocks = 300;
    const auto hub = std::make_shared<engine::McpHub>();
    const std::array<double, 4> cutoffs { 250, 800, 2500, 9000 };
    test::RenderSettings settings;
    settings.blockSizes = { block };
    settings.midi = { { 0, juce::MidiMessage::noteOn (1, 45, 1.0f) } };

    const auto edit = [&] (engine::SynthProcessor& p, std::size_t i)
    {
        engine::McpTools tools (p.getPatchBinding()); // its own registry
        tools::ToolResult result;
        onWorker ([&] { result = tools.call ("set_params", cutoffTo (cutoffs[i]).dump()); });
        REQUIRE_FALSE (result.isError);
    };

    std::vector<juce::AudioBuffer<float>> solo;
    for (std::size_t i = 0; i < cutoffs.size(); ++i)
    {
        const auto p = makeSynth (std::make_shared<engine::McpHub>());
        edit (*p, i);
        solo.push_back (test::renderOffline (*p, test::silence (block * blocks), settings).output);
    }

    std::vector<std::unique_ptr<engine::SynthProcessor>> synths;
    for (std::size_t i = 0; i < cutoffs.size(); ++i)
    {
        synths.push_back (makeSynth (hub));
        synths.back()->renameInstance ("Synth " + juce::String (static_cast<int> (i)));
    }
    for (std::size_t i = 0; i < cutoffs.size(); ++i)
        REQUIRE_FALSE (callHub (*hub, "set_params", cutoffTo (cutoffs[i], "Synth " + std::to_string (i))).isError);

    // A fifth, edited all the while through the hub, must not be heard in the four.
    const auto fifth = makeSynth (hub);
    fifth->renameInstance ("Fifth");
    std::array<test::RenderResult, 4> together;
    std::array<std::thread, 4> threads;
    std::atomic<int> finished { 0 };
    for (std::size_t i = 0; i < threads.size(); ++i)
        threads[i] = std::thread (
            [&, i]
            {
                together[i] = test::renderOffline (*synths[i], test::silence (block * blocks), settings);
                ++finished;
            });
    int edits = 0;
    do
    {
        CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (300 + edits % 100, "Fifth")).isError);
        ++edits;
    } while (finished < 4);
    for (auto& thread : threads)
        thread.join();

    for (std::size_t i = 0; i < together.size(); ++i)
    {
        CAPTURE (i, edits);
        const auto& a = together[i].output;
        const auto& b = solo[i];
        REQUIRE (a.getNumSamples() == b.getNumSamples());
        auto difference = 0.0f;
        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int s = 0; s < a.getNumSamples(); ++s)
                difference = std::max (difference, std::abs (a.getSample (ch, s) - b.getSample (ch, s)));
        CHECK (difference <= 0.0f);
        CHECK (b.getMagnitude (0, b.getNumSamples()) > 0.01f);
    }
}

TEST_CASE ("the hub knows which AI app reached it, until a new token (MCP-05, NFR-07)", "[mcp][hub][engine]")
{
    using State = engine::AgentApps::Status::State;
    const auto apps = std::make_shared<engine::AgentApps> (
        std::make_unique<test::FakeCommandRunner> (std::make_shared<test::FakeCommandRunner::State>()));
    engine::McpHub hub (std::make_shared<storage::UserSettings>(), std::make_shared<storage::McpToken>(), apps);
    CHECK (&hub.getApps() == apps.get());
    apps->look ({}, false);
    const auto state = [&] { return apps->status (engine::AgentApp::claudeCode).state; };
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (state() == State::looking && std::chrono::steady_clock::now() < until)
        std::this_thread::sleep_for (std::chrono::milliseconds (1));

    hub.clientConnected ("claude-code");
    CHECK (state() == State::connected);
    hub.renewToken();
    REQUIRE (hub.getProblem().isEmpty());
    CHECK (state() == State::found);
}

TEST_CASE ("the connection is tested over the real address (MCP-05)", "[mcp][hub][engine]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    const auto bass = makeSynth (hub);
    const auto lead = makeSynth (hub);
    bass->renameInstance ("Bass");
    lead->renameInstance ("Lead");
    hub->switchOn (true);
    const auto port = hub->getServer().getPort();
    if (port == 0)
        SKIP ("ports 47800 to 47809 are all taken here");

    const auto test = [] (int at, const std::string& token)
    {
        std::string said;
        onWorker (
            [&]
            {
                net::LocalHttpClient http;
                said = engine::testEndpoint (http, at, token);
            });
        return said;
    };
    CHECK (test (port, hub->getToken()) == "Works: Bass, Lead");
    CHECK (test (port, "another") == "The connection's token is out of date. Connect the app again.");
    hub->switchOn (false);
    CHECK (test (port, hub->getToken()) == "SYNOMBIE is not answering. Turn it off and on again.");

    juce::StreamingSocket stranger;
    REQUIRE (stranger.createListener (0, "127.0.0.1"));
    std::thread answers (
        [&stranger]
        {
            const std::unique_ptr<juce::StreamingSocket> caller (stranger.waitForNextConnection());
            const std::string page = "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n<html>Hello</html>";
            char request[2048];
            if (caller != nullptr && caller->waitUntilReady (true, 2000) == 1
                && caller->read (request, sizeof (request), false) > 0)
                caller->write (page.data(), static_cast<int> (page.size()));
        });
    CHECK (test (stranger.getBoundPort(), "T")
           == "Something else answers at SYNOMBIE's address. Close other DAWs and try again.");
    answers.join();
}

TEST_CASE ("a SYNOMBIE that is busy is not said to be broken (MCP-05)", "[mcp][hub][engine]")
{
    struct Busy final : agent::IHttpClient
    {
        agent::HttpResponse post (const agent::HttpRequest&) override { return { 0, {}, true }; }
        void cancel() override {}
    } busy;
    CHECK (engine::testEndpoint (busy, 47800, "T")
           == "SYNOMBIE is busy, perhaps with another request from an AI app. Try again in a moment.");
}

TEST_CASE ("naming a sound tells the agent what the instance is called now (SND-06)", "[mcp][hub][engine][name]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    const auto first = makeSynth (hub), second = makeSynth (hub);
    const auto name = [&] (const std::string& instance, const std::string& sound)
    {
        const auto result = callHub (*hub, "name_sound", { { "instance", instance }, { "name", sound } });
        INFO (result.text);
        REQUIRE_FALSE (result.isError);
        return json::parse (result.text)["instance"].get<std::string>();
    };
    CHECK (name ("SYNOMBIE 2", "Reese") == "Reese");
    REQUIRE_FALSE (callHub (*hub, tools::listInstances).isError); // the agent is told whose "Reese" is
    CHECK (name ("SYNOMBIE", "Reese") == "Reese 2");
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (333, "Reese 2")).isError);
    CHECK (cutoff (*first) == Catch::Approx (333).epsilon (0.001));

    second->renameInstance ("Bass");
    CHECK (name ("Bass", "Glass") == "Bass"); // the user's own name stays
    CHECK (second->getInstanceName() == "Bass");

    // "Reese" was the second one's when the agent was told; now it is told that it is the first one's.
    CHECK (name ("Reese 2", "Choir") == "Choir");
    CHECK (name ("Choir", "Reese") == "Reese");
    CHECK_FALSE (callHub (*hub, "set_params", cutoffTo (444, "Reese")).isError);
    CHECK (cutoff (*first) == Catch::Approx (444).epsilon (0.001));
}
