#pragma once

#include <juce_core/juce_core.h>

#include <memory>
#include <mutex>
#include <string>

namespace synombie::storage
{

/** The secret an agent shows the local MCP server (NFR-07): one per user and computer, kept in a file only this user
    can read, so that an agent set up once stays connected. Made when first needed. Without a file it lasts as
    long as the object: for tests and headless use.

    A problem is one plain sentence for the user, empty when it went well; it never holds the token. */
class McpToken
{
public:
    /** `fixedToken`, when it is long enough, is used instead of the file's, which is then left alone. */
    explicit McpToken (juce::File tokenFile = {}, std::string fixedToken = {});

    /** mcp-token beside UserSettings::defaultFile(), which a user may show others; this one never. */
    static juce::File defaultFile();

    /** The one every instance in this process shares, on defaultFile(). SYNOMBIE_MCP_TOKEN goes before it. */
    static std::shared_ptr<McpToken> shared();

    /** Reads the token, or makes and keeps one if there is none. Message thread. */
    std::string prepare();

    /** Replaces the token: no agent that has the old one gets in any more. Message thread. */
    std::string renew();

    /** The token, empty until prepare(). Any thread but the audio thread. */
    [[nodiscard]] std::string current() const;

private:
    std::string readOrMake (bool replace);

    const juce::File file;
    const bool isFixed;
    mutable std::mutex mutex; // of `token`
    std::string token;

    JUCE_DECLARE_NON_COPYABLE (McpToken)
};

} // namespace synombie::storage
