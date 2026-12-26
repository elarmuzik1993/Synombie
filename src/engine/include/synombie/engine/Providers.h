#pragma once

#include "synombie/agent/Connection.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace synombie::engine
{

/** A provider preset as the editor shows it (PRV-02). */
struct ProviderChoice
{
    juce::String id, name, baseUrl, model;
    juce::String keyVariable; // empty when the preset needs no key
    bool keyIsSet = false;    // until the keychain (NFR-06) the key comes from this environment variable
};

/** Every preset, in menu order, with whether its key is set. */
std::vector<ProviderChoice> providerChoices();

/** Who to ask: the preset with this id, the URL and model as typed, and its key. No preset when the
    id is unknown. */
agent::Connection connectionTo (const juce::String& presetId, const juce::String& baseUrl, const juce::String& model);

} // namespace synombie::engine
