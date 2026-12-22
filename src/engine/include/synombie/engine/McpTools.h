#pragma once

#include "synombie/engine/PatchBinding.h"
#include "synombie/net/IMcpTools.h"
#include "synombie/storage/PresetLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace synombie::engine
{

/** The tools the MCP server serves, for one processor (MCP-01, MCP-05): the prototype's get_patch,
    set_params, add_modulation, remove_modulation and render_and_analyze, with its arguments and
    replies, get_sound_guide (SoundGuide.h), make_variations with apply_variation (SND-03), undo
    (MCP-07), and save_preset, list_presets and load_preset (LIB-08). An edit is one undo step, applied whole or refused
   with the reason; numbers out of range are clamped and reported. The tool registry of M2 (`tools`, PRV-04) replaces
   this, and with it the chat's instructions (MCP-02).

    call() runs on the MCP worker: it checks the arguments' shape there, then edits the patch
    model on the message thread and waits for it; the binding sets the host parameters that
    changed, so a host sees an ordinary edit with a gesture. render_and_analyze and
    make_variations render on the worker itself, from a copy of the patch (AUDIO-THREAD.md R60). */
class McpTools final : public net::IMcpTools
{
public:
    explicit McpTools (
        PatchBinding& patchBinding,
        storage::PresetLibrary presets = storage::PresetLibrary (storage::PresetLibrary::defaultFolder()));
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

    /** onMessageThread() for a tool that edits: the undo step it makes is remembered as the agent's. */
    net::McpToolResult editOnMessageThread (const Job& job);
    net::McpToolResult undo();
    net::McpToolResult copyPatch (const std::shared_ptr<patch::PatchState>& into);
    net::McpToolResult makeVariations (const std::string& arguments);
    net::McpToolResult applyVariation (const std::string& arguments);
    net::McpToolResult savePreset (const std::string& arguments);
    net::McpToolResult listPresets() const;
    net::McpToolResult loadPreset (const std::string& arguments);

    /** The last set make_variations returned, for apply_variation. */
    struct Variations
    {
        std::uint32_t seed = 0;
        patch::PatchState base;
        std::vector<patch::PatchState> versions;
    };

    /** An undo step an agent made, and the patch as it left it. */
    struct AgentStep
    {
        std::uint64_t number = 0;
        patch::PatchState after;
    };

    PatchBinding& binding;
    const storage::PresetLibrary library; // read and written on the MCP worker, never the message thread
    Variations variations;                // message thread
    std::vector<AgentStep> agentSteps;    // message thread; oldest first
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (McpTools)
};

} // namespace synombie::engine
