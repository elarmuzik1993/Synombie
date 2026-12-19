#pragma once

#include "synombie/agent/IHttpClient.h"
#include "synombie/providers/Preset.h"

#include <string>

namespace synombie::agent
{

/** What to send: a preset, with the base URL and model as the user edited them (PRV-02). */
struct PromptRequest
{
    const providers::Preset* preset = nullptr;
    std::string baseUrl;
    std::string model;
    std::string apiKey; // never logged, never stored (NFR-06)
    std::string prompt;
};

struct PromptResult
{
    bool ok = false;
    std::string text;  // the reply, when ok
    std::string error; // one plain sentence, when not (CHT-05)
};

/** The M0 spike (RDD PRV-02): one prompt, one reply, no tools and no history. The agent loop of
    M2 (CHT-02) grows from it. Blocks on `http`, so it runs on the chat worker. Makes no network
    call when the preset needs a key and none is set. */
PromptResult sendPrompt (IHttpClient& http, const PromptRequest& request);

} // namespace synombie::agent
