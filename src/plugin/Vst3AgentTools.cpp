#include "synombie/plugin/IAgentTools.h"

#include "Vst3AgentTools.h"

#include <atomic>
#include <exception>
#include <string>
#include <utility>

namespace synombie::plugin
{

using namespace Steinberg;

class Vst3AgentTools::Interface final : public IAgentTools
{
public:
    explicit Interface (std::shared_ptr<engine::HostTools> hostTools)
        : tools (std::move (hostTools))
    {
    }
    virtual ~Interface() = default;

    tresult PLUGIN_API queryInterface (const TUID iid, void** object) override
    {
        if (object == nullptr)
            return kInvalidArgument;
        if (! FUnknownPrivate::iidEqual (iid, IAgentTools_iid) && ! FUnknownPrivate::iidEqual (iid, FUnknown_iid))
        {
            *object = nullptr;
            return kNoInterface;
        }
        addRef();
        *object = static_cast<IAgentTools*> (this);
        return kResultOk;
    }

    uint32 PLUGIN_API addRef() override { return ++references; }
    uint32 PLUGIN_API release() override
    {
        const auto left = --references;
        if (left == 0)
            delete this;
        return left;
    }

    tresult PLUGIN_API describe (AgentTextSink sink, void* context) override
    {
        return sink == nullptr ? kInvalidArgument : give (sink, context, [this] { return tools->describe(); });
    }

    tresult PLUGIN_API call (const char* tool, const char* arguments, AgentTextSink sink, void* context) override
    {
        if (tool == nullptr || sink == nullptr)
            return kInvalidArgument;
        return give (sink, context, [&] { return tools->call (tool, arguments == nullptr ? "" : arguments); });
    }

    tresult PLUGIN_API hostServesAgents() override
    {
        tools->hostServesAgents();
        return kResultOk;
    }

private:
    /** No exception may cross into the host. */
    template<typename Make>
    static tresult give (AgentTextSink sink, void* context, Make&& make)
    {
        std::string text;
        try
        {
            text = make();
        }
        catch (const std::exception&)
        {
            return kInternalError;
        }
        sink (context, text.data(), static_cast<int32> (text.size()));
        return kResultOk;
    }

    const std::shared_ptr<engine::HostTools> tools;
    std::atomic<uint32> references { 1 };
};

Vst3AgentTools::Vst3AgentTools (std::shared_ptr<engine::HostTools> tools)
    : offered (new Interface (std::move (tools)))
{
}

Vst3AgentTools::~Vst3AgentTools()
{
    offered->release();
}

std::int32_t Vst3AgentTools::queryIAudioProcessor (const TUID iid, void** object)
{
    // Only the one: FUnknown and the rest are the component's own.
    if (FUnknownPrivate::iidEqual (iid, IAgentTools_iid))
        return offered->queryInterface (iid, object);
    *object = nullptr;
    return kNoInterface;
}

} // namespace synombie::plugin
