#include "synombie/engine/History.h"

#include <algorithm>
#include <utility>

namespace synombie::engine
{

std::uint64_t History::add (Entry entry)
{
    if (kept.size() >= maxEntries)
    {
        const auto unsaved =
            std::find_if (kept.begin(), kept.end(), [] (const Entry& e) { return e.saving == Entry::Saving::no; });
        kept.erase (unsaved == kept.end() ? kept.begin() : unsaved);
    }
    entry.id = ++added;
    kept.push_back (std::move (entry));
    return added;
}

History::Entry* History::find (std::uint64_t id) noexcept
{
    const auto it = std::find_if (kept.begin(), kept.end(), [id] (const Entry& e) { return e.id == id; });
    return it == kept.end() ? nullptr : &*it;
}

const History::Entry* History::find (std::uint64_t id) const noexcept
{
    const auto it = std::find_if (kept.begin(), kept.end(), [id] (const Entry& e) { return e.id == id; });
    return it == kept.end() ? nullptr : &*it;
}

} // namespace synombie::engine
