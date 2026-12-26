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

void History::decide (std::uint64_t id, Decision decision)
{
    for (auto& entry : kept)
        if (entry.id == id)
            entry.decision = decision;
}

void History::setSaving (std::uint64_t id, Entry::Saving saving, const juce::String& savedAs)
{
    for (auto& entry : kept)
        if (entry.id == id)
        {
            entry.saving = saving;
            entry.savedAs = savedAs;
        }
}

const History::Entry* History::find (std::uint64_t id) const noexcept
{
    const auto it = std::find_if (kept.begin(), kept.end(), [id] (const Entry& e) { return e.id == id; });
    return it == kept.end() ? nullptr : &*it;
}

} // namespace synombie::engine
