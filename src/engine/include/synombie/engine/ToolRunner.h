#pragma once

#include "synombie/engine/PatchBinding.h"
#include "synombie/storage/PresetLibrary.h"
#include "synombie/tools/Tool.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace synombie::engine
{

/** Runs the tools of the registry (`tools`) on one processor, for the chat and for MCP: one copy of
    what each tool does. What needs only the patch model is done by `tools`; here is what needs the
    rest of the engine: the message thread, the offline renders of render_and_analyze and
    make_variations (SND-03), the preset library (LIB-08) and undo (MCP-07).

    run() is called on a worker: it edits the patch model on the message thread and waits for it; the
    binding sets the host parameters that changed, so a host sees an ordinary edit with a gesture.
    render_and_analyze and make_variations render on the worker itself, from a copy of the patch
    (AUDIO-THREAD.md R60). */
class ToolRunner final
{
public:
    /** Whose undo step an edit is (PAT-03). */
    enum class Edits
    {
        oneStepEach, // MCP: each is one step, refused while a chat turn is open or undecided
        partOfTurn   // the chat: all go in the open transaction, refused once that is gone
    };

    ToolRunner (PatchBinding& patchBinding, storage::PresetLibrary presets, Edits edits);
    ~ToolRunner();

    /** `args` comes from tools::parseArguments(). */
    tools::ToolResult run (const std::string& name, const nlohmann::json& args);

    /** Runs `job` on the message thread and waits for it, or gives an error once shut down. */
    using Job = std::function<tools::ToolResult (PatchBinding&)>;
    tools::ToolResult onMessageThread (const Job& job);

    /** Answers any call in progress, and every later one, with an error at once, so the worker can
        be stopped from the message thread. Message thread. */
    void shutdown();

    /** Serves calls again after shutdown(), once the worker has stopped; replies still on their
        way to the message thread stay dropped. Message thread. */
    void resume();

private:
    tools::ToolResult edit (PatchBinding& target, std::string label,
                            const std::function<tools::ToolResult (patch::Patch&)>& change) const;

    /** onMessageThread() for a tool that edits: the undo step it makes is remembered as the agent's. */
    tools::ToolResult editOnMessageThread (const Job& job);
    tools::ToolResult undo();
    tools::ToolResult copyPatch (const std::shared_ptr<patch::PatchState>& into);
    tools::ToolResult makeVariations (const nlohmann::json& args);
    tools::ToolResult applyVariation (const nlohmann::json& args);
    tools::ToolResult nameSound (const nlohmann::json& args);
    tools::ToolResult savePreset (const nlohmann::json& args);
    tools::ToolResult listPresets() const;
    tools::ToolResult loadPreset (const nlohmann::json& args);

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
    const Edits edits;
    const storage::PresetLibrary library; // read and written on the worker, never the message thread
    Variations variations;                // message thread
    std::vector<AgentStep> agentSteps;    // message thread; oldest first
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToolRunner)
};

} // namespace synombie::engine
