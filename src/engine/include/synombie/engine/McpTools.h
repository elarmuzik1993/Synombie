#pragma once

#include "synombie/engine/PatchBinding.h"
#include "synombie/net/IMcpTools.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>

namespace synombie::engine
{

/** The tools the MCP server serves, for one processor (MCP-01, MCP-05): the prototype's get_patch,
    set_params, add_modulation, remove_modulation and render_and_analyze, with its arguments and
    replies, and get_sound_guide (SoundGuide.h). An edit is applied whole or refused with the
    reason; numbers out of range are clamped and reported. The tool registry of M2 (`tools`,
    PRV-04) replaces this, and with it the chat's instructions (MCP-02).

    call() runs on the MCP worker: it checks the arguments' shape there, then edits the patch
    model on the message thread and waits for it; the binding sets the host parameters that
    changed, so a host sees an ordinary edit with a gesture. render_and_analyze renders on the
    worker itself, from a copy of the patch (AUDIO-THREAD.md R60). */
class McpTools final : public net::IMcpTools
{
public:
    explicit McpTools (PatchBinding& patchBinding);
    ~McpTools() override;

    std::string instructions() const override;
    std::vector<net::McpTool> list() const override;
    net::McpToolResult call (const std::string& name, const std::string& arguments) override;

    /** Answers any call in progress, and every later one, with an error at once, so the MCP
        worker can be stopped from the message thread. Message thread. */
    void shutdown();

    /** Serves calls again after shutdown(), once the worker has stopped; replies still on their
        way to the message thread stay dropped. Message thread. */
    void resume();

private:
    using Job = std::function<net::McpToolResult (PatchBinding&)>;
    net::McpToolResult onMessageThread (const Job& job);

    PatchBinding& binding;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpTools)
};

} // namespace synombie::engine
