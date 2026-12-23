#pragma once

#include "synombie/agent/IHttpClient.h"

#include <nlohmann/json.hpp>

#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace synombie::test
{

/** A provider with a scripted model behind it, a port of the prototype's fake LLM. It speaks the wire
    each request comes in, and checks the request against that provider's conversation rules, so an
    adapter or loop that breaks one fails the test (it throws). */
class ScriptedModel final : public agent::IHttpClient
{
public:
    using Json = nlohmann::json;

    struct Call
    {
        std::string name;
        Json arguments; // text is sent as it is: for arguments that are not valid JSON
    };
    struct Says
    {
        std::string text;
        std::vector<Call> calls {};
    };
    struct Result
    {
        std::string text;
        bool isError = false;
    };

    /** The results of the model's last calls (none at first), and the number of this request, from 0. */
    using Brain = std::function<Says (const std::vector<Result>&, int)>;

    explicit ScriptedModel (Brain toUse, bool printsCalls = false)
        : brain (std::move (toUse)),
          callsAsText (printsCalls)
    {
    }

    agent::HttpResponse post (const agent::HttpRequest& request) override
    {
        const auto body = Json::parse (request.body);
        const bool anthropic = request.url.find ("/messages") != std::string::npos;
        anthropic ? checkAnthropic (body) : checkOpenAi (body);

        const auto step = static_cast<int> (requests.size());
        requests.push_back (body);
        const auto says = brain (anthropic ? anthropicResults (body) : openAiResults (body), step);
        return { 200, (anthropic ? anthropicReply (says, step) : openAiReply (says, step)).dump() };
    }

    void cancel() override {}

    std::vector<Json> requests;

private:
    static void require (bool ok, const char* rule)
    {
        if (! ok)
            throw std::runtime_error (std::string ("the provider would refuse this request: ") + rule);
    }

    static void checkAnthropic (const Json& body)
    {
        require (body["system"].is_string() && body["tools"][0].contains ("input_schema"), "system and tools");
        const auto& messages = body["messages"];
        require (messages[0]["role"] == "user", "the user speaks first");
        for (std::size_t i = 0; i < messages.size(); ++i)
        {
            const auto& message = messages[i];
            require (! message["content"].empty() && message["content"] != "", "no empty message");
            require (i == 0 || message["role"] != messages[i - 1]["role"], "roles alternate");
            if (message["role"] != "assistant" || ! message["content"].is_array())
                continue;
            std::vector<std::string> asked, answered;
            for (const auto& block : message["content"])
                if (block["type"] == "tool_use")
                    asked.push_back (block["id"]);
            require (i + 1 < messages.size(), "the last message is not the assistant's");
            for (const auto& block : messages[i + 1]["content"])
                answered.push_back (block["tool_use_id"]);
            require (asked == answered, "every tool_use has its tool_result");
        }
    }

    static void checkOpenAi (const Json& body)
    {
        require (body["messages"][0]["role"] == "system" && body["tools"][0]["type"] == "function", "system and tools");
        require (body["stream"] == false, "tool steps do not stream");
        const auto& messages = body["messages"];
        for (std::size_t i = 0; i < messages.size(); ++i)
        {
            if (! messages[i].contains ("tool_calls"))
                continue;
            for (const auto& call : messages[i]["tool_calls"])
            {
                require (call["function"]["arguments"].is_string(), "arguments are text");
                require (++i < messages.size() && messages[i]["role"] == "tool"
                             && messages[i]["tool_call_id"] == call["id"],
                         "tool messages follow, in order");
            }
        }
    }

    static std::vector<Result> anthropicResults (const Json& body)
    {
        std::vector<Result> out;
        if (const auto& content = body["messages"].back()["content"]; content.is_array())
            for (const auto& block : content)
                out.push_back ({ block["content"], block.value ("is_error", false) });
        return out;
    }

    static std::vector<Result> openAiResults (const Json& body)
    {
        std::vector<Result> out;
        for (const auto& message : body["messages"])
        {
            if (message["role"] != "tool")
            {
                out.clear();
                continue;
            }
            const std::string text = message["content"], mark = "ERROR: ";
            const bool isError = text.starts_with (mark);
            out.push_back ({ isError ? text.substr (mark.size()) : text, isError });
        }
        return out;
    }

    static Json anthropicReply (const Says& says, int step)
    {
        auto content = Json::array();
        if (! says.text.empty())
            content.push_back (Json { { "type", "text" }, { "text", says.text } });
        for (std::size_t i = 0; i < says.calls.size(); ++i)
            content.push_back (Json { { "type", "tool_use" },
                                      { "id", "toolu_" + std::to_string (step) + "_" + std::to_string (i) },
                                      { "name", says.calls[i].name },
                                      { "input", says.calls[i].arguments } });
        return { { "content", content },
                 { "stop_reason", says.calls.empty() ? "end_turn" : "tool_use" },
                 { "usage", { { "input_tokens", 1000 }, { "output_tokens", 50 } } } };
    }

    Json openAiReply (const Says& says, int step) const
    {
        const bool native = ! says.calls.empty() && ! callsAsText;
        Json message { { "role", "assistant" }, { "content", says.text } };
        if (native)
        {
            message["tool_calls"] = Json::array();
            for (std::size_t i = 0; i < says.calls.size(); ++i)
            {
                const auto& [name, arguments] = says.calls[i];
                const auto text = arguments.is_string() ? arguments.get<std::string>() : arguments.dump();
                message["tool_calls"].push_back (
                    Json { { "id", "call_" + std::to_string (step) + "_" + std::to_string (i) },
                           { "type", "function" },
                           { "function", Json { { "name", name }, { "arguments", text } } } });
            }
        }
        else if (! says.calls.empty())
        {
            std::string printed;
            for (const auto& call : says.calls)
                printed +=
                    "```json\n" + Json { { "name", call.name }, { "arguments", call.arguments } }.dump() + "\n```\n";
            message["content"] = printed;
        }
        const Json choice { { "message", message }, { "finish_reason", native ? "tool_calls" : "stop" } };
        return { { "choices", Json::array ({ choice }) },
                 { "usage", { { "prompt_tokens", 1000 }, { "completion_tokens", 50 } } } };
    }

    Brain brain;
    bool callsAsText;
};

} // namespace synombie::test
