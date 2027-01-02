#pragma once

#include "synombie/storage/UserSettings.h"

#include <memory>

namespace synombie::test
{

/** Settings of a user who has switched the chat on, which is hidden until then (CHT-06). */
inline std::shared_ptr<storage::UserSettings> settingsWithChat()
{
    auto settings = std::make_shared<storage::UserSettings>();
    settings->setChatOn (true);
    return settings;
}

} // namespace synombie::test
