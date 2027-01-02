#pragma once

#include "synombie/storage/ITrash.h"

#include <memory>

namespace synombie::storage
{

/** The user's own trash: the Trash on macOS and Linux, the Recycle Bin on Windows, where a drive that has none
    answers `wouldDelete`. */
std::shared_ptr<ITrash> systemTrash();

} // namespace synombie::storage
