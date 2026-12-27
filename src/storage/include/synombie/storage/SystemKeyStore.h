#pragma once

#include "synombie/agent/IKeyStore.h"

#include <memory>
#include <string>

namespace synombie::storage
{

/** The system's store of secrets (NFR-06), one file per system:

    - macOS: the login keychain. The program that saved a key may read it, and macOS asks the user before any
      other does. The program is the DAW, not the plugin.
    - Windows: Credential Manager. Any program of the same user can read a key.
    - Linux: the Secret Service, through `linuxLibrary`, loaded by the first call. Without the library or a keyring,
      reads are `unavailable` and saves say what is missing.

    Its calls come from one thread at a time. */
std::unique_ptr<agent::IKeyStore> systemKeyStore (std::string service = "SYNOMBIE",
                                                  std::string linuxLibrary = "libsecret-1.so.0");

} // namespace synombie::storage
