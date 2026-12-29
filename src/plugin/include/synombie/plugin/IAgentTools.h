#pragma once

// The one file a host needs to let its agents use a plugin's own tools: a host keeps a copy. It needs only the VST3
// SDK. Design: docs/plans/2026-12-29-agents-through-protyv.md.
#include <pluginterfaces/base/funknown.h>

namespace synombie::plugin
{

/** Receives a text, UTF-8 and `size` bytes long, that is valid during the call only. */
using AgentTextSink = void (PLUGIN_API*) (void* context, const char* text, Steinberg::int32 size);

/** A plugin's tools for AI agents, for a host that serves the agents itself and so keeps its own rights, Stop and undo.
    Ask the plugin's IComponent for it with queryInterface (IAgentTools_iid). Any plugin may offer it. An incompatible
    version would have another id.

    Closing the plugin ends the calls in progress, each with an error, and waits for them; later calls are refused.
    Release the interface, and let every call return, before the plugin's module is unloaded. It leads back to no other
    interface of the plugin. Each function gives its text to `sink` once, before it returns, on the calling thread. */
class IAgentTools : public Steinberg::FUnknown
{
public:
    /** What the plugin offers, as JSON. Any thread.

        { "version": 1, "product": "...", "instructions": "what an agent should read first",
          "tools": [ { "name": "...", "description": "...", "inputSchema": { JSON Schema }, "kind": "..." } ] }

        | kind       | changes                      | call it on                                     |
        | "reads"    | nothing                      | any thread                                     |
        | "measures" | nothing; takes seconds       | a worker; refused on the message thread        |
        | "edits"    | the sound, whole or not      | the main thread, so nothing else comes between |
        | "saves"    | the user's files, no sound   | a worker; refused on the message thread        |

        Treat a kind you do not know as "edits". */
    virtual Steinberg::tresult PLUGIN_API describe (AgentTextSink sink, void* context) = 0;

    /** Uses a tool. `arguments` is a JSON object as text; null means none. The answer:

        { "text": "for the agent", "isError": false, "changed": true, "change": "for people, may be empty" }

        `changed` says whether the plugin's state is another one now: make an undo step then, and only then. A refusal
        is an answer with isError, not a failed result. */
    virtual Steinberg::tresult PLUGIN_API call (const char* tool, const char* arguments, AgentTextSink sink,
                                                void* context) = 0;

    /** The host serves agents for this instance from now on: the plugin takes it off any list of its own on which
        agents could reach it past the host. It cannot be taken back. Main thread. */
    virtual Steinberg::tresult PLUGIN_API hostServesAgents() = 0;
};

DECLARE_CLASS_IID (IAgentTools, 0x821D764B, 0xFB13435B, 0x99E3E10C, 0xFAFF2DF1)

} // namespace synombie::plugin
