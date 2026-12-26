#include "synombie/agent/TasteSignal.h"

#include "synombie/agent/TurnRecord.h"

#include <nlohmann/json.hpp>

#include <string_view>

namespace synombie::agent
{

namespace
{
std::string_view toString (TasteSignal::Kind kind)
{
    using Kind = TasteSignal::Kind;
    switch (kind)
    {
        case Kind::kept:
            return "kept";
        case Kind::rejected:
            return "rejected";
        case Kind::undone:
            return "undone";
        case Kind::tweaked:
            return "tweaked";
        case Kind::saved:
            return "saved";
        case Kind::reloaded:
            return "reloaded";
        case Kind::liked:
            return "liked";
        case Kind::disliked:
            return "disliked";
        case Kind::unrated:
            break;
    }
    return "unrated";
}
} // namespace

std::string toJsonLine (const TasteSignal& signal)
{
    using json = nlohmann::json;
    const json line { { "turn_id", signal.turnId },
                      { "time", signal.time },
                      { "signal", toString (signal.kind) },
                      { "detail", maskKeys (signal.detail) },
                      { "liked", signal.liked ? json (*signal.liked) : json() } };
    return line.dump (-1, ' ', false, json::error_handler_t::replace);
}

} // namespace synombie::agent
