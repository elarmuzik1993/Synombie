#pragma once

#include "synombie/agent/IKeyStore.h"

#include <memory>
#include <string>

namespace synombie::storage
{

/** The system's store of secrets (NFR-06): the login keychain on macOS. Null where there is none yet:
    Windows and Linux (docs/plans/2026-12-27-key-storage.md, step 3).

    macOS lets the program that saved a key read it, and asks the user before any other may. The program is
    the DAW, not the plugin. */
std::unique_ptr<agent::IKeyStore> systemKeyStore (std::string service = "SYNOMBIE");

} // namespace synombie::storage
