// One instance's tools for a host that serves agents itself (docs/plans/2026-12-29-agents-through-protyv.md, 5a).
#include "synombie/engine/HostTools.h"
#include "synombie/engine/SynthProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>

using namespace synombie;
using json = nlohmann::json;
using Catch::Matchers::ContainsSubstring;

namespace
{
constexpr const char* cutoff700 = R"({"changes":[{"id":"filter.cutoff_hz","value":700}]})";

void onWorker (const std::function<void()>& job)
{
    std::atomic<bool> done { false };
    std::thread worker (
        [&]
        {
            job();
            done = true;
        });
    while (! done)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
    worker.join();
}
} // namespace

TEST_CASE ("a host is told of every tool but undo, with its kind", "[agents][engine]")
{
    engine::SynthProcessor p;
    const auto about = json::parse (p.getHostTools()->describe());
    CHECK (about["product"] == SYNOMBIE_PLUGIN_PRODUCT_NAME);
    json kinds;
    for (const auto& tool : about["tools"])
    {
        kinds[tool["name"].get<std::string>()] = tool["kind"];
        CHECK (tool["inputSchema"]["type"] == "object");
    }
    CHECK (kinds["get_patch"] == "reads");
    CHECK (kinds["set_params"] == "edits");
    CHECK (kinds["render_and_analyze"] == "measures");
    CHECK (kinds["save_preset"] == "saves");
    CHECK_FALSE (kinds.contains ("undo"));
    CHECK (json::parse (p.getHostTools()->call ("undo", "{}"))["isError"] == true);
}

TEST_CASE ("an edit says whether the sound changed and how", "[agents][engine]")
{
    engine::SynthProcessor p;
    const auto tools = p.getHostTools();
    auto& binding = p.getPatchBinding();
    const auto call = [&] (const char* name, const char* arguments)
    { return json::parse (tools->call (name, arguments)); };

    auto done = call ("set_params", cutoff700);
    CHECK (done["changed"] == true);
    CHECK_THAT (done["change"].get<std::string>(), ContainsSubstring ("filter.cutoff_hz"));
    CHECK (call ("set_params", cutoff700)["changed"] == false); // the same again
    const auto before = binding.toPresetJson();

    for (const auto* refused : { R"({"changes":[{"id":"no.such","value":1}]})", "not json", "\xff" })
    {
        done = call ("set_params", refused);
        CHECK (done["isError"] == true);
        CHECK (done["changed"] == false);
    }
    CHECK (call ("explode\xff", "{}")["isError"] == true);
    CHECK (binding.toPresetJson() == before);

    // A knob the user has just turned is not part of the agent's edit.
    p.getState().getParameter ("fx.drive")->setValueNotifyingHost (0.5f);
    done = call ("set_params", R"({"changes":[{"id":"filter.cutoff_hz","value":900}]})");
    CHECK_THAT (done["change"].get<std::string>(), ! ContainsSubstring ("fx.drive"));

    // The chat's open changes come first.
    binding.edit (
        [] (patch::Patch& patch)
        {
            patch.begin ("a turn");
            return true;
        });
    done = call ("set_params", cutoff700);
    CHECK (done["isError"] == true);
    CHECK_THAT (done["text"].get<std::string>(), ContainsSubstring ("chat"));
    binding.edit (
        [] (patch::Patch& patch)
        {
            patch.reject();
            return true;
        });

    // From a worker too, in one go on the message thread.
    onWorker ([&] { done = call ("set_params", cutoff700); });
    CHECK (done["changed"] == true);
}

TEST_CASE ("what takes long is refused on the message thread and changes nothing on a worker", "[agents][engine]")
{
    engine::SynthProcessor p;
    const auto tools = p.getHostTools();
    const auto before = p.getPatchBinding().toPresetJson();
    for (const auto* name : { "render_and_analyze", "make_variations", "save_preset" })
        CHECK_THAT (tools->call (name, "{}"), ContainsSubstring ("worker"));
    json done;
    onWorker ([&] { done = json::parse (tools->call ("render_and_analyze", R"({"hold_s":0.2})")); });
    CHECK (done["isError"] == false);
    CHECK (done["changed"] == false);
    CHECK (p.getPatchBinding().toPresetJson() == before);
}

TEST_CASE ("an instance whose host serves agents leaves the MCP list (5c)", "[agents][mcp][engine]")
{
    const auto hub = std::make_shared<engine::McpHub>();
    const auto make = [&]
    {
        return std::make_unique<engine::SynthProcessor> (std::make_shared<storage::UserSettings>(), nullptr, nullptr,
                                                         std::make_shared<engine::KeyRing>(), hub);
    };
    const auto hosted = make(), direct = make();
    hosted->getHostTools()->hostServesAgents();
    const auto list = json::parse (hub->call ("list_instances", "{}").text)["instances"];
    CHECK (list.size() == 1);
    CHECK_FALSE (hosted->getInstanceName().empty());
    CHECK (json::parse (hosted->getHostTools()->call ("set_params", cutoff700))["changed"] == true);
}

TEST_CASE ("closing during calls ends them, and the tools outlive the instance", "[agents][engine][threads]")
{
    for (const auto* name : { "set_params", "render_and_analyze" })
        for (int round = 0; round < 4; ++round)
        {
            auto p = std::make_unique<engine::SynthProcessor>();
            const auto tools = p->getHostTools();
            std::atomic<int> answered { 0 }, ended { 0 };
            const auto work = [&]
            {
                while (! json::parse (tools->call (name, name[0] == 's' ? cutoff700 : R"({"hold_s":0.1})"))["isError"]
                             .get<bool>())
                    ++answered;
                ++ended;
            };
            std::thread one (work), two (work);
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (30);
            while (answered < 2 && std::chrono::steady_clock::now() < until)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (1 + round);
            p.reset(); // on the message thread, which the calls may be waiting for
            while (ended < 2 && std::chrono::steady_clock::now() < until)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
            one.join();
            two.join();
            CHECK (answered >= 2);
            CHECK_THAT (tools->call (name, "{}"), ContainsSubstring ("closed"));
            tools->hostServesAgents(); // nothing left to leave
        }
}
