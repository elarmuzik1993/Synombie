#pragma once

#include "synombie/providers/Preset.h"

#include <string>

namespace synombie::agent
{

/** Who to ask: a preset, with the base URL and model as the user edited them (PRV-02). */
struct Connection
{
    const providers::Preset* preset = nullptr;
    std::string baseUrl;
    std::string model;
    std::string apiKey {};     // never logged, kept only in the system's store (NFR-06)
    bool keyWasSaved = false;  // by the user, in that store; else it is the environment variable's
    bool canSaveKey = false;   // whether this system has a store for one
    std::string keyProblem {}; // why a saved key could not be read, one plain sentence
};

} // namespace synombie::agent
