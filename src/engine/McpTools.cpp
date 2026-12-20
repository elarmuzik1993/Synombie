#include "synombie/engine/McpTools.h"

#include "synombie/patch/Diff.h"
#include "synombie/schema/Schema.h"

#include <nlohmann/json.hpp>

#include <string>
#include <utility>
#include <vector>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

/** One set_params call on the patch model, as the prototype's tool answers it. Message thread. */
net::McpToolResult setParams (PatchBinding& binding, const std::vector<patch::ParamEdit>& edits)
{
    const auto result = binding.edit ([&] (patch::Patch& p) { return p.setParams (edits); });
    if (! result.ok())
        return { true, result.error };

    auto applied = json::array();
    for (const auto& c : result.changes)
        applied.push_back ({ { "id", c.id }, { "from", c.from }, { "to", c.to } });

    const auto summary = patch::describeDiff (result.changes);
    return { false,
             json { { "applied", std::move (applied) },
                    { "summary", summary.empty() ? "no change" : summary },
                    { "warnings", result.warnings } }
                 .dump() };
}

constexpr const char* setParamsSchema = R"({
  "type": "object",
  "properties": {
    "changes": {
      "type": "array",
      "items": {
        "type": "object",
        "properties": {
          "id": { "type": "string" },
          "value": {
            "anyOf": [ { "type": "number" }, { "type": "string" }, { "type": "boolean" } ],
            "description": "Number in the parameter's unit, enum option, or true/false"
          }
        },
        "required": [ "id", "value" ]
      }
    }
  },
  "required": [ "changes" ]
})";
} // namespace

McpTools::McpTools (PatchBinding& patchBinding)
    : binding (patchBinding)
{
}

McpTools::~McpTools()
{
    shutdown();
}

void McpTools::shutdown()
{
    alive->store (false);
}

void McpTools::resume()
{
    alive = std::make_shared<std::atomic<bool>> (true);
}

std::string McpTools::instructions() const
{
    return "SYNOMBIE is a wavetable synth. Change its sound with set_params, using the exact ids "
           "below (id kind range default unit). This is an early build: only master.volume_db "
           "changes the sound yet; every other parameter moves its knob only.\n\n"
        + schema::compactSchema();
}

std::vector<net::McpTool> McpTools::list() const
{
    return { { "set_params",
               "Set one or more parameters atomically. Use exact ids from the schema. Out-of-range numbers "
               "are clamped and reported.",
               setParamsSchema } };
}

net::McpToolResult McpTools::call (const std::string& name, const std::string& arguments)
{
    if (name != "set_params")
        return { true, "Unknown tool: " + name };

    const auto args = json::parse (arguments, nullptr, false);
    const auto list = args.is_object() ? args.find ("changes") : args.end();
    if (! args.is_object() || list == args.end() || ! list->is_array() || list->empty())
        return { true, "changes must be a non-empty list of {id, value}." };

    // The shape is checked here; the values by the patch model, on the message thread.
    std::vector<patch::ParamEdit> edits;
    for (const auto& item : *list)
    {
        const auto id = item.is_object() ? item.find ("id") : item.end();
        const auto value = item.is_object() ? item.find ("value") : item.end();
        if (! item.is_object() || id == item.end() || ! id->is_string() || value == item.end())
            return { true, "No changes applied. Each change needs an id and a value." };
        edits.push_back ({ id->get<std::string>(), *value });
    }

    // The patch model lives on the message thread (TDD "Tool layer"): run there and wait.
    if (juce::MessageManager::existsAndIsCurrentThread())
        return setParams (binding, edits);

    struct Job
    {
        juce::WaitableEvent done { true }; // manual reset: stays signalled once set
        bool ran = false;
        net::McpToolResult result;
    };
    auto job = std::make_shared<Job>();
    auto token = alive;

    juce::MessageManager::callAsync (
        [this, job, token, edits]
        {
            if (token->load()) // checked on the message thread, where shutdown() runs
            {
                job->result = setParams (binding, edits);
                job->ran = true;
            }
            job->done.signal();
        });

    while (! job->done.wait (50))
        if (! alive->load())
            break;

    if (! job->done.wait (0) || ! job->ran)
        return { true, "SYNOMBIE is closing; nothing was changed." };
    return job->result;
}

} // namespace synombie::engine
