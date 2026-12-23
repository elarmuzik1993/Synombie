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
    std::string apiKey; // never logged, never stored (NFR-06)
};

} // namespace synombie::agent
