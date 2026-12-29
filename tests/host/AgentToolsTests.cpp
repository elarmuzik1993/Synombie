// The built VST3 as a DAW with agents of its own uses it: the tools interface found through JUCE's hosting, on the
// right instance, in step with what the host knows, and gone safely (docs/plans/2026-12-29-agents-through-protyv.md,
// 5a).
#include "synombie/plugin/IAgentTools.h"

#include <pluginterfaces/vst/ivstcomponent.h>

#include <juce_audio_processors/juce_audio_processors.h>
#include <nlohmann/json.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;
using synombie::plugin::IAgentTools;

namespace
{
struct Release
{
    void operator() (IAgentTools* tools) const { tools->release(); }
};
using ToolsPointer = std::unique_ptr<IAgentTools, Release>;

juce::String builtPlugin()
{
    juce::StringArray lines;
    juce::File (SYNOMBIE_PLUGIN_INFO).readLines (lines);
    for (const auto& line : lines)
        if (line.startsWith ("PLUGIN_VST3="))
            return line.fromFirstOccurrenceOf ("=", false, false);
    return {};
}

std::unique_ptr<juce::AudioPluginInstance> load (juce::VST3PluginFormat& format)
{
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, builtPlugin());
    REQUIRE (found.size() == 1);
    juce::String error;
    auto plugin = format.createInstanceFromDescription (*found[0], 48000.0, 256, error);
    INFO (error);
    REQUIRE (plugin != nullptr);
    return plugin;
}

ToolsPointer toolsOf (const juce::AudioPluginInstance& plugin)
{
    const auto* client = plugin.getVST3Client();
    REQUIRE (client != nullptr);
    void* object = nullptr;
    REQUIRE (client->getIComponentPtr()->queryInterface (synombie::plugin::IAgentTools_iid, &object)
             == Steinberg::kResultOk);
    return ToolsPointer (static_cast<IAgentTools*> (object));
}

void PLUGIN_API keep (void* context, const char* text, Steinberg::int32 size)
{
    static_cast<std::string*> (context)->assign (text, static_cast<std::size_t> (size));
}

json use (IAgentTools& tools, const char* name, const json& arguments = json::object())
{
    std::string text;
    if (tools.call (name, arguments.dump().c_str(), keep, &text) != Steinberg::kResultOk)
        return { { "text", "failed" }, { "isError", true }, { "changed", false } };
    return json::parse (text);
}

json cutoffTo (double hz)
{
    return { { "changes", json::array ({ { { "id", "filter.cutoff_hz" }, { "value", hz } } }) } };
}

double cutoffIn (IAgentTools& tools)
{
    return json::parse (use (tools, "get_patch")["text"].get<std::string>())["non_default_values"].value (
        "filter.cutoff_hz", -1.0);
}

juce::AudioProcessorParameter& hostsCutoff (juce::AudioPluginInstance& plugin)
{
    for (auto* parameter : plugin.getParameters())
        if (parameter->getName (64).containsIgnoreCase ("cutoff"))
            return *parameter;
    FAIL ("the host sees no cutoff");
    return *plugin.getParameters()[0];
}

juce::MemoryBlock stateOf (juce::AudioPluginInstance& plugin)
{
    juce::MemoryBlock state;
    plugin.getStateInformation (state);
    return state;
}

void pump (int milliseconds)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds);
}
} // namespace

TEST_CASE ("a host finds the tools of each instance and changes one of two", "[host][agents]")
{
    juce::VST3PluginFormat format;
    const auto bass = load (format), lead = load (format);
    const auto bassTools = toolsOf (*bass), leadTools = toolsOf (*lead);

    std::string text;
    REQUIRE (bassTools->describe (keep, &text) == Steinberg::kResultOk);
    const auto about = json::parse (text);
    CHECK (about["version"] == 1);
    CHECK (about["tools"].size() > 10);
    CHECK_FALSE (about["instructions"].get<std::string>().empty());

    const auto before = stateOf (*lead);
    const auto done = use (*bassTools, "set_params", cutoffTo (700));
    INFO (done.dump());
    CHECK (done["isError"] == false);
    CHECK (done["changed"] == true);
    CHECK_THAT (done["change"].get<std::string>(), ContainsSubstring ("filter.cutoff_hz"));
    CHECK (cutoffIn (*bassTools) == Catch::Approx (700).epsilon (0.001));
    CHECK (stateOf (*lead) == before);

    CHECK (bassTools->call (nullptr, "{}", keep, &text) == Steinberg::kInvalidArgument);
    CHECK (bassTools->call ("get_patch", nullptr, keep, &text) == Steinberg::kResultOk);
    CHECK (bassTools->hostServesAgents() == Steinberg::kResultOk);
}

TEST_CASE ("the host and the plugin stay in step, in both directions", "[host][agents]")
{
    juce::VST3PluginFormat format;
    const auto plugin = load (format);
    const auto tools = toolsOf (*plugin);
    auto& knob = hostsCutoff (*plugin);
    REQUIRE (use (*tools, "set_params", cutoffTo (700))["changed"] == true);
    pump (100);
    const auto before = stateOf (*plugin);
    const auto valueBefore = knob.getValue();

    // The agent's edit, then the host: its knob and its saved state have it.
    const auto done = use (*tools, "set_params", cutoffTo (5000));
    REQUIRE (done["changed"] == true);
    const auto after = stateOf (*plugin); // at once: this is the undo step's second half
    CHECK (after != before);
    pump (100);
    const auto valueAfter = knob.getValue();
    CHECK (valueAfter > valueBefore + 0.05f);

    // The host's Undo and Redo, then the agent: it reads what the user hears.
    plugin->setStateInformation (before.getData(), static_cast<int> (before.getSize()));
    CHECK (cutoffIn (*tools) == Catch::Approx (700).epsilon (0.001));
    pump (100);
    CHECK (knob.getValue() == Catch::Approx (valueBefore).margin (0.001));
    plugin->setStateInformation (after.getData(), static_cast<int> (after.getSize()));
    CHECK (cutoffIn (*tools) == Catch::Approx (5000).epsilon (0.001));
    pump (100);
    CHECK (knob.getValue() == Catch::Approx (valueAfter).margin (0.001));

    // A route is no knob: only the state carries it.
    const json route { { "source", "lfo1" }, { "target", "filter.cutoff_hz" }, { "amount", 0.2 } };
    CHECK (use (*tools, "add_modulation", route)["changed"] == true);
    CHECK (stateOf (*plugin) != after);
    plugin->setStateInformation (after.getData(), static_cast<int> (after.getSize()));
    CHECK_THAT (use (*tools, "get_patch")["text"].get<std::string>(), ! ContainsSubstring ("lfo1"));
}

TEST_CASE ("closing the plugin ends a long call and leaves the interface safe to hold", "[host][agents]")
{
    juce::VST3PluginFormat format;
    const auto other = load (format); // keeps the module loaded
    auto closes = load (format);
    const auto tools = toolsOf (*closes);
    std::atomic<bool> stopped { false };
    std::atomic<int> measured { 0 };
    std::string last;
    std::thread worker (
        [&]
        {
            for (;;)
            {
                const auto result = use (*tools, "make_variations", { { "count", 8 }, { "hold_s", 4 } });
                last = result["text"];
                if (result["isError"] == true)
                    break;
                ++measured;
            }
            stopped = true;
        });
    pump (50); // into the first call
    closes.reset();
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (20);
    while (! stopped && std::chrono::steady_clock::now() < until)
        pump (5);
    worker.join();
    CHECK_THAT (last, ContainsSubstring ("clos"));
    CHECK (use (*tools, "set_params", cutoffTo (300))["isError"] == true);
    CHECK (use (*tools, "get_patch")["isError"] == true);
    CHECK (tools->hostServesAgents() == Steinberg::kResultOk);
    CHECK (use (*toolsOf (*other), "get_patch")["isError"] == false);
}
