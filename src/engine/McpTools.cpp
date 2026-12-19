#include "synombie/engine/McpTools.h"

#include "synombie/engine/Parameters.h"
#include "synombie/schema/Schema.h"
#include "synombie/schema/ValueText.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

struct Change
{
    const schema::ParamSpec* spec = nullptr;
    double value = 0.0;
};

std::string text (std::string_view s)
{
    return std::string (s);
}

std::string valueText (const schema::ParamSpec& spec, double value)
{
    return schema::formatValue (spec, value);
}

std::optional<double> fail (std::string& error, std::string message)
{
    error = std::move (message);
    return std::nullopt;
}

/** One requested value as the parameter's own value, or an error sentence; `warning` says when a
    number was clamped. The prototype's coerce(), for the kinds M0 has. */
std::optional<double> coerce (const schema::ParamSpec& spec, const json& given, std::string& error,
                              std::string& warning)
{
    const auto id = text (spec.id);

    if (given.is_boolean())
    {
        if (spec.kind != schema::Kind::boolean)
            return fail (error, id + " takes a number, not true or false.");
        return given.get<bool>() ? 1.0 : 0.0;
    }

    if (given.is_string())
    {
        const auto& typed = given.get_ref<const std::string&>();
        if (spec.kind == schema::Kind::choice)
        {
            for (size_t i = 0; i < spec.options.size(); ++i)
                if (juce::String (typed).equalsIgnoreCase (juce::String (text (spec.options[i]))))
                    return static_cast<double> (i);

            std::string options;
            for (const auto option : spec.options)
                options += (options.empty() ? "" : ", ") + text (option);
            return fail (error, id + " has no option '" + typed + "'. Options: " + options + ".");
        }
        if (const auto parsed = schema::parseValue (spec, typed))
            return *parsed;
        return fail (error, id + " cannot read '" + typed + "' as a value.");
    }

    if (! given.is_number())
        return fail (error, id + " needs a number, an option or true/false.");

    const auto number = given.get<double>();
    if (! std::isfinite (number))
        return fail (error, id + " needs a finite number.");

    const auto snapped = spec.snap (number);
    if (number < spec.minimum || number > spec.maximum)
        warning = id + ": " + valueText (spec, number) + " is out of range (" + valueText (spec, spec.minimum) + " to "
            + valueText (spec, spec.maximum) + "), set to " + valueText (spec, snapped) + ".";
    return snapped;
}

/** Sets the host parameters, one gesture each, and says what changed. Message thread. */
json applyChanges (juce::AudioProcessorValueTreeState& state, const std::vector<Change>& changes)
{
    auto applied = json::array();
    std::string summary;

    for (const auto& change : changes)
    {
        auto* parameter = state.getParameter (params::idFor (change.spec->id).getParamID());
        if (parameter == nullptr)
            continue;

        const auto before = static_cast<double> (parameter->convertFrom0to1 (parameter->getValue()));
        const auto target = parameter->convertTo0to1 (static_cast<float> (change.value));

        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (target);
        parameter->endChangeGesture();

        const auto after = static_cast<double> (parameter->convertFrom0to1 (parameter->getValue()));
        if (valueText (*change.spec, before) == valueText (*change.spec, after))
            continue;

        applied.push_back ({ { "id", text (change.spec->id) }, { "from", before }, { "to", after } });
        summary += (summary.empty() ? "" : "; ") + text (change.spec->id) + " " + valueText (*change.spec, before)
            + " -> " + valueText (*change.spec, after);
    }

    return { { "applied", std::move (applied) }, { "summary", summary.empty() ? "no change" : summary } };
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

McpTools::McpTools (juce::AudioProcessorValueTreeState& parameters)
    : state (parameters)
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

    // Check everything first: all applied or none (the prototype's set_params).
    std::vector<Change> changes;
    std::vector<std::string> errors, warnings;
    for (const auto& item : *list)
    {
        const auto id = item.is_object() ? item.find ("id") : item.end();
        const auto value = item.is_object() ? item.find ("value") : item.end();
        if (! item.is_object() || id == item.end() || ! id->is_string() || value == item.end())
        {
            errors.push_back ("Each change needs an id and a value.");
            continue;
        }

        const auto* spec = schema::find (id->get_ref<const std::string&>());
        if (spec == nullptr)
        {
            errors.push_back ("Unknown parameter '" + id->get<std::string>() + "'.");
            continue;
        }

        std::string error, warning;
        if (const auto coerced = coerce (*spec, *value, error, warning))
        {
            changes.push_back ({ spec, *coerced });
            if (! warning.empty())
                warnings.push_back (warning);
        }
        else
        {
            errors.push_back (error);
        }
    }

    if (! errors.empty())
    {
        std::string message = "No changes applied.";
        for (const auto& e : errors)
            message += " " + e;
        return { true, message };
    }

    // Set them on the message thread, as the knobs do, and wait for the result.
    json result;
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        result = applyChanges (state, changes);
    }
    else
    {
        struct Job
        {
            juce::WaitableEvent done { true }; // manual reset: stays signalled once set
            json result;
        };
        auto job = std::make_shared<Job>();
        auto token = alive;

        juce::MessageManager::callAsync (
            [this, job, token, changes]
            {
                if (token->load()) // checked on the message thread, where shutdown() runs
                    job->result = applyChanges (state, changes);
                job->done.signal();
            });

        while (! job->done.wait (50))
            if (! alive->load())
                break;

        if (! job->done.wait (0) || job->result.is_null())
            return { true, "SYNOMBIE is closing; nothing was changed." };
        result = std::move (job->result);
    }

    result["warnings"] = warnings;
    return { false, result.dump() };
}

} // namespace synombie::engine
