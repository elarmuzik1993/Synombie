#include "synombie/engine/History.h"

#include <algorithm>
#include <utility>

namespace synombie::engine
{

std::uint64_t History::add (Entry entry)
{
    if (kept.size() >= maxEntries)
        kept.erase (kept.begin());
    entry.id = ++added;
    kept.push_back (std::move (entry));
    return added;
}

void History::decide (std::uint64_t id, Decision decision)
{
    for (auto& entry : kept)
        if (entry.id == id)
            entry.decision = decision;
}

const History::Entry* History::find (std::uint64_t id) const noexcept
{
    const auto it = std::find_if (kept.begin(), kept.end(), [id] (const Entry& e) { return e.id == id; });
    return it == kept.end() ? nullptr : &*it;
}

} // namespace synombie::engine
