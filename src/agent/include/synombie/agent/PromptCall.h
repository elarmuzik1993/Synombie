#pragma once

#include "synombie/agent/Connection.h"
#include "synombie/agent/IHttpClient.h"

#include <string>

namespace synombie::agent
{

/** What to send, and to whom. */
struct PromptRequest
{
    Connection connection;
    std::string prompt;
};

struct PromptResult
{
    bool ok = false;
    std::string text;  // the reply, when ok
    std::string error; // one plain sentence, when not (CHT-05)
};

/** The M0 spike (RDD PRV-02): one prompt, one reply, no tools and no history. ChatSession replaces
    it once the chat panel does the editor's test strip. Blocks on `http`, so it runs on the chat
    worker. Makes no network call when the preset needs a key and none is set. */
PromptResult sendPrompt (IHttpClient& http, const PromptRequest& request);

} // namespace synombie::agent
