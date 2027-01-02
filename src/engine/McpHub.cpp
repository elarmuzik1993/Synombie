#include "synombie/engine/McpHub.h"

#include "synombie/engine/SystemCommandRunner.h"
#include "synombie/net/LocalHttpClient.h"
#include "synombie/tools/Registry.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <optional>
#include <utility>

namespace synombie::engine
{

namespace
{
using json = nlohmann::json;

constexpr auto addressTaken = "Another DAW already uses SYNOMBIE's address. Close SYNOMBIE there, then connect again.";

juce::String readable (const std::string& text)
{
    return juce::String::fromUTF8 (text.c_str());
}
} // namespace

McpHub::McpHub (std::shared_ptr<storage::UserSettings> settings, std::shared_ptr<storage::McpToken> secret,
                std::shared_ptr<AgentApps> usersApps, int usualPort)
    : choices (std::move (settings)),
      token (std::move (secret)),
      apps (std::move (usersApps)),
      firstPort (usualPort)
{
}

McpHub::~McpHub()
{
    cancelPendingUpdate();
    stop();
}

std::shared_ptr<McpHub> McpHub::shared()
{
    struct OnUserFiles
    {
        McpHub hub { storage::UserSettings::shared(), storage::McpToken::shared(),
                     std::make_shared<AgentApps> (std::make_unique<SystemCommandRunner>()) };
    };
    // JUCE counts the holders under a lock, as a host may make instances on several threads, and
    // deletes the object with the last one.
    const auto holder = std::make_shared<juce::SharedResourcePointer<OnUserFiles>>();
    return { holder, &holder->get().hub };
}

std::string McpHub::join (McpTools& tools, std::function<Description()> describe)
{
    auto instance = std::make_shared<Instance>();
    instance->id = juce::Uuid().toString().substring (0, 8).toStdString();
    instance->tools = &tools;
    instance->describe = std::move (describe);
    {
        const std::lock_guard lock (mutex);
        if (stopping)
            tools.shutdown(); // stop() resumes it with the others
        instances.push_back (instance);
    }
    if (choices->isMcpOn())
        triggerAsyncUpdate(); // not here and now: a host may make instances on another thread, or only to look at them
    return instance->id;
}

void McpHub::leave (const std::string& id)
{
    std::shared_ptr<Instance> leaving;
    {
        const std::lock_guard lock (mutex);
        const auto found =
            std::find_if (instances.begin(), instances.end(), [&id] (const auto& one) { return one->id == id; });
        if (found == instances.end())
            return;
        leaving = *found;
        instances.erase (found);
        if (lastUsed == id)
            lastUsed.clear();
        leaving->tools->shutdown(); // a call waiting for the message thread returns now
    }
    const std::lock_guard finished (leaving->working);
    leaving->gone = true;
}

std::string McpHub::nameWhileLocked (Instance& instance, const std::string& wanted) const
{
    if (instance.name.empty() || instance.wanted != wanted)
    {
        const auto taken = [&] (const juce::String& name)
        {
            return std::any_of (instances.begin(), instances.end(), [&] (const auto& other)
                                { return other.get() != &instance && readable (other->name).equalsIgnoreCase (name); });
        };
        const auto first = readable (wanted);
        auto name = first;
        for (int number = 2; taken (name); ++number)
            name = first + " " + juce::String (number);
        instance.wanted = wanted;
        instance.name = name.toStdString();
    }
    return instance.name;
}

std::string McpHub::nameFor (const std::string& id, const std::string& wanted)
{
    const std::lock_guard lock (mutex);
    for (const auto& instance : instances)
        if (instance->id == id)
            return nameWhileLocked (*instance, wanted);
    return wanted;
}

void McpHub::windowUsed (const std::string& id)
{
    const std::lock_guard lock (mutex);
    lastUsed = id;
}

void McpHub::handleAsyncUpdate()
{
    if (choices->isMcpOn()) // still
        start();
}

void McpHub::switchOn (bool on)
{
    cancelPendingUpdate();
    problem.clear();
    if (on)
        start();
    else
        stop();
    if (server.isRunning() == on)
        choices->setMcpOn (on);
}

void McpHub::renewToken()
{
    problem = juce::String (token->renew());
    if (problem.isEmpty())
        apps->forget();
}

void McpHub::start()
{
    if (server.isRunning())
        return;
    const auto lastPort = firstPort + net::McpServer::lastPort - net::McpServer::firstPort;
    problem = juce::String (token->prepare());
    if (problem.isEmpty() && ! server.start ([secret = token] { return secret->current(); }, firstPort, lastPort))
        problem = "No free port from " + juce::String (firstPort) + " to " + juce::String (lastPort) + ".";
}

void McpHub::stop()
{
    {
        const std::lock_guard lock (mutex);
        stopping = true;
        for (const auto& instance : instances)
            instance->tools->shutdown(); // so the worker, waiting for the message thread, can stop
    }
    server.stop();
    const std::lock_guard lock (mutex);
    stopping = false;
    for (const auto& instance : instances)
        instance->tools->resume();
}

void McpHub::lookForApps()
{
    const bool isOn = server.isRunning();
    apps->look (endpointUrl (isOn ? server.getPort() : firstPort), isOn, token->current());
}

juce::String McpHub::getAddressProblem() const
{
    return server.isRunning() && ! hasUsualPort() ? addressTaken : "";
}

juce::String McpHub::connectApp (AgentApp app)
{
    const bool wasOn = server.isRunning();
    if (! wasOn)
        switchOn (true);
    if (! server.isRunning())
        return problem;
    if (! hasUsualPort())
    {
        if (! wasOn)
            switchOn (false);
        return addressTaken;
    }
    apps->connect (app, endpointUrl (server.getPort()), token->current());
    return {};
}

juce::String McpHub::lineFor (AgentApp app, juce::String& why) const
{
    why = ! server.isRunning() ? "Turn SYNOMBIE's connection on first." : ! hasUsualPort() ? addressTaken : "";
    if (why.isNotEmpty())
        return {};
    return readable (
        lineToCopy (app, apps->programOf (app), thisPlatform, endpointUrl (server.getPort()), token->current()));
}

void McpHub::testConnection()
{
    apps->test (
        [port = server.getPort(), secret = token->current()]
        {
            net::LocalHttpClient http;
            return testEndpoint (http, port, secret);
        });
}

std::string McpHub::instructions() const
{
    return tools::instructions();
}

std::vector<tools::Tool> McpHub::list() const
{
    return tools::forSeveralInstances (tools::toolsFor (tools::Client::mcp));
}

/** Each instance's name and patch now, without those that have closed meanwhile. */
std::vector<McpHub::Listed> McpHub::look (const Instances& at)
{
    std::vector<Listed> listed;
    for (const auto& instance : at)
    {
        const std::lock_guard working (instance->working);
        if (instance->gone)
            continue;
        // Shared, because the job may still be waiting when closing the instance ends the call.
        const auto seen = std::make_shared<Description>();
        const auto asked = instance->tools->onMessageThread (
            [seen, describe = instance->describe] (PatchBinding&)
            {
                *seen = describe();
                return tools::ToolResult {};
            });
        if (asked.isError)
            continue;
        const std::lock_guard lock (mutex);
        listed.push_back ({ instance, nameWhileLocked (*instance, seen->name), seen->patch, instance->id == lastUsed });
    }
    return listed;
}

std::string McpHub::tell (const std::vector<Listed>& listed)
{
    told.clear();
    auto all = json::array();
    for (const auto& one : listed)
    {
        told[readable (one.name).toLowerCase()] = one.instance->id;
        all.push_back ({ { "name", one.name },
                         { "id", one.instance->id },
                         { "patch", one.patch.empty() ? json (nullptr) : json (one.patch) },
                         { "used_last", one.usedLast } });
    }
    return json { { "instances", std::move (all) } }.dump();
}

tools::ToolResult McpHub::refuse (const std::string& why, const std::vector<Listed>& listed)
{
    return { true, why + " Nothing was done. Open now: " + tell (listed) };
}

tools::ToolResult McpHub::call (const std::string& name, const std::string& arguments)
{
    Instances open;
    {
        const std::lock_guard lock (mutex);
        open = instances;
    }
    if (name == tools::listInstances)
        return { false, tell (look (open)) };

    auto given = json::parse (arguments, nullptr, false);
    juce::String wanted;
    if (given.is_object())
        if (const auto it = given.find (tools::instanceArgument); it != given.end())
        {
            if (! it->is_string() && ! it->is_null())
                return { true, "instance must be a string: a name or an id from list_instances." };
            if (it->is_string())
                wanted = readable (it->get<std::string>()).trim();
            given.erase (it);
        }

    std::shared_ptr<Instance> target;
    if (open.size() == 1 && wanted.isEmpty())
        target = open.front();
    else if (! tools::needsInstance (name) && ! open.empty())
        target = open.front(); // they all answer the same
    else
    {
        const auto listed = look (open);
        if (wanted.isEmpty())
            return refuse ("Several SYNOMBIE instances are open: say which one with instance. If the user did not, "
                           "it is likely the one used last; ask when in doubt.",
                           listed);
        auto found = std::find_if (listed.begin(), listed.end(),
                                   [&] (const Listed& one) { return readable (one.instance->id) == wanted; });
        if (found == listed.end())
        {
            found = std::find_if (listed.begin(), listed.end(),
                                  [&] (const Listed& one) { return readable (one.name).equalsIgnoreCase (wanted); });
            if (found == listed.end())
                return refuse ("No open SYNOMBIE is called \"" + wanted.toStdString() + "\".", listed);
            // The name has moved to another instance since an agent was told it: that one was not meant.
            if (const auto before = told.find (wanted.toLowerCase());
                before != told.end() && before->second != found->instance->id)
                return refuse ("\"" + wanted.toStdString() + "\" is another instance now than when you were told.",
                               listed);
        }
        target = found->instance;
    }

    std::optional<tools::ToolResult> result;
    if (target != nullptr)
    {
        const std::lock_guard working (target->working);
        if (! target->gone)
            result = target->tools->call (name, given.is_discarded() ? arguments : given.dump());
    }
    if (! result)
        return { true, "That SYNOMBIE was closed. Nothing was done." };
    if (name == "name_sound" && ! result->isError)
        return withNewName (*result, target);
    return *result;
}

tools::ToolResult McpHub::withNewName (const tools::ToolResult& named, const std::shared_ptr<Instance>& instance)
{
    const auto now = look ({ instance });
    if (now.empty()) // closed meanwhile
        return named;
    told[readable (now.front().name).toLowerCase()] = instance->id;
    auto answer = json::parse (named.text);
    answer["instance"] = now.front().name;
    return { false, answer.dump() };
}

std::string endpointUrl (int port)
{
    return "http://127.0.0.1:" + std::to_string (port) + "/mcp";
}

std::string testEndpoint (agent::IHttpClient& http, int port, const std::string& token)
{
    agent::HttpRequest request;
    request.url = endpointUrl (port);
    request.headers = { { "Content-Type", "application/json" }, { "Authorization", "Bearer " + token } };
    request.body = json {
        { "jsonrpc", "2.0" },
        { "id", 1 },
        { "method", "tools/call" },
        { "params", { { "name", tools::listInstances } } }
    }.dump();
    request.timeoutMs = 10000;
    const auto response = http.post (request);
    if (response.timedOut)
        return "SYNOMBIE is busy, perhaps with another request from an AI app. Try again in a moment.";
    if (response.status == 0)
        return "SYNOMBIE is not answering. Turn it off and on again.";
    if (response.status == 401)
        return "The connection's token is out of date. Connect the app again.";

    std::string names;
    const auto textAt = json::json_pointer ("/result/content/0/text");
    if (const auto reply = json::parse (response.body, nullptr, false);
        response.status == 200 && reply.is_object() && reply.contains (textAt) && reply.at (textAt).is_string())
        if (const auto told = json::parse (reply.at (textAt).get<std::string>(), nullptr, false);
            told.is_object() && told.contains ("instances") && told["instances"].is_array())
            for (const auto& one : told["instances"])
                if (one.is_object() && one.contains ("name") && one["name"].is_string())
                    names += (names.empty() ? "" : ", ") + one["name"].get<std::string>();
    if (names.empty())
        return "Something else answers at SYNOMBIE's address. Close other DAWs and try again.";
    return "Works: " + names;
}

} // namespace synombie::engine
