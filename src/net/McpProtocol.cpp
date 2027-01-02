#include "synombie/net/McpProtocol.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace synombie::net
{

namespace
{
using json = nlohmann::json;

// JSON-RPC 2.0 error codes.
constexpr int parseError = -32700;
constexpr int invalidRequest = -32600;
constexpr int methodNotFound = -32601;
constexpr int invalidParams = -32602;

constexpr std::string_view hexDigits = "0123456789ABCDEF";

std::string encoded (std::string_view text)
{
    constexpr std::string_view plain = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
    std::string result;
    for (const auto c : text)
    {
        if (plain.find (c) != std::string_view::npos)
        {
            result += c;
            continue;
        }
        const auto byte = static_cast<unsigned char> (c);
        result += '%';
        result += hexDigits[byte >> 4];
        result += hexDigits[byte & 15];
    }
    return result;
}

/** What is no escape stays as it stands. */
std::string decoded (std::string_view text)
{
    const auto valueOf = [] (char c) { return hexDigits.find (c >= 'a' && c <= 'f' ? static_cast<char> (c - 32) : c); };
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '%' && i + 2 < text.size())
        {
            const auto high = valueOf (text[i + 1]);
            const auto low = valueOf (text[i + 2]);
            if (high != std::string_view::npos && low != std::string_view::npos)
            {
                result += static_cast<char> (high * 16 + low);
                i += 2;
                continue;
            }
        }
        result += text[i];
    }
    return result;
}

McpReply result (const json& id, json value)
{
    return { 200, json { { "jsonrpc", "2.0" }, { "id", id }, { "result", std::move (value) } }.dump() };
}

McpReply error (const json& id, int code, std::string message)
{
    return { 200,
             json { { "jsonrpc", "2.0" },
                    { "id", id },
                    { "error", { { "code", code }, { "message", std::move (message) } } } }
                 .dump() };
}

std::string_view negotiate (const json& params)
{
    if (const auto asked = params.find ("protocolVersion"); asked != params.end() && asked->is_string())
    {
        const auto known =
            std::find (mcpProtocolVersions.begin(), mcpProtocolVersions.end(), asked->get_ref<const std::string&>());
        if (known != mcpProtocolVersions.end())
            return *known;
    }
    return mcpProtocolVersions.front();
}

McpReply initialize (const json& id, const json& params, IMcpTools& tools, std::string_view serverVersion)
{
    if (const auto client = params.find ("clientInfo"); client != params.end() && client->is_object())
        if (const auto name = client->find ("name"); name != client->end() && name->is_string())
            tools.clientConnected (name->get_ref<const std::string&>());

    return result (id,
                   { { "protocolVersion", negotiate (params) },
                     { "capabilities", { { "tools", { { "listChanged", false } } } } },
                     { "serverInfo", { { "name", "synombie" }, { "version", serverVersion } } },
                     { "instructions", tools.instructions() } });
}

McpReply listTools (const json& id, IMcpTools& tools)
{
    auto list = json::array();
    for (const auto& tool : tools.list())
        list.push_back (
            { { "name", tool.name }, { "description", tool.description }, { "inputSchema", tool.inputSchema } });
    return result (id, { { "tools", std::move (list) } });
}

McpReply callTool (const json& id, const json& params, IMcpTools& tools)
{
    const auto name = params.find ("name");
    if (name == params.end() || ! name->is_string())
        return error (id, invalidParams, "tools/call needs a tool name.");

    const auto& toolName = name->get_ref<const std::string&>();
    const auto known = tools.list();
    if (std::none_of (known.begin(), known.end(), [&] (const tools::Tool& t) { return t.name == toolName; }))
        return error (id, invalidParams, "Unknown tool: " + toolName);

    auto arguments = json::object();
    if (const auto given = params.find ("arguments"); given != params.end() && ! given->is_null())
    {
        if (! given->is_object())
            return error (id, invalidParams, "tools/call arguments must be an object.");
        arguments = *given;
    }

    const auto called = tools.call (toolName, arguments.dump());
    return result (id,
                   { { "content", json::array ({ { { "type", "text" }, { "text", called.text } } }) },
                     { "isError", called.isError } });
}
} // namespace

std::string addressWith (const std::string& url, std::string_view token, std::string_view app)
{
    return url + "?token=" + encoded (token) + "&app=" + encoded (app);
}

McpTarget readTarget (std::string_view target)
{
    const auto mark = target.find ('?');
    McpTarget result { std::string (target.substr (0, mark)), {}, {} };
    auto rest = mark == std::string_view::npos ? std::string_view() : target.substr (mark + 1);
    const auto take = [] (std::string& into, std::string_view part, std::string_view name)
    {
        if (into.empty() && part.starts_with (name))
            into = decoded (part.substr (name.size()));
    };
    while (! rest.empty())
    {
        const auto part = rest.substr (0, rest.find ('&'));
        take (result.token, part, "token=");
        take (result.app, part, "app=");
        rest.remove_prefix (std::min (part.size() + 1, rest.size()));
    }
    return result;
}

McpReply handleMcpMessage (std::string_view body, IMcpTools& tools, std::string_view serverVersion)
{
    const auto message = json::parse (body, nullptr, false); // no exceptions: a bad body is a value
    if (message.is_discarded())
        return error (nullptr, parseError, "The request body is not JSON.");
    if (! message.is_object())
        return error (nullptr, invalidRequest, "Send one JSON-RPC message per request; batches are not supported.");

    const auto method = message.find ("method");
    const auto id = message.find ("id");

    if (method == message.end()) // a client's response to a server request: none are sent
        return { 202, {} };
    if (! method->is_string())
        return error (id == message.end() ? json (nullptr) : *id, invalidRequest, "method must be a string.");
    if (id == message.end()) // a notification, such as notifications/initialized
        return { 202, {} };
    if (! id->is_string() && ! id->is_number_integer())
        return error (nullptr, invalidRequest, "id must be a string or an integer.");

    auto params = json::object();
    if (const auto given = message.find ("params"); given != message.end() && given->is_object())
        params = *given;

    const auto& name = method->get_ref<const std::string&>();
    if (name == "initialize")
        return initialize (*id, params, tools, serverVersion);
    if (name == "ping")
        return result (*id, json::object());
    if (name == "tools/list")
        return listTools (*id, tools);
    if (name == "tools/call")
        return callTool (*id, params, tools);

    return error (*id, methodNotFound, "Method not found: " + name);
}

} // namespace synombie::net
