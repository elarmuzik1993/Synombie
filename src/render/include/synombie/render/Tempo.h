#pragma once

#include <string_view>

namespace synombie::render
{

/** The song's tempo and time signature, as the host tells them; the defaults are for a host that does not. */
struct Tempo
{
    double bpm = 120.0;       // quarter notes a minute
    double beatsPerBar = 4.0; // in quarter notes: 3 for 3/4 and 6/8
};

/** How long one cycle of a synced LFO lasts: an option of `lfo*.sync` (RDD ENG-17). Any thread. */
struct SyncLength
{
    double amount = 0.0; // 0 for "off"
    bool inBars = false; // else in quarter notes

    /** Reads an option: "off", "2bar", "1/8", dotted "1/8d", triplet "1/8t". Anything else is off. */
    static SyncLength from (std::string_view option) noexcept;

    [[nodiscard]] bool isOff() const noexcept { return ! (amount > 0.0); }
    [[nodiscard]] double beats (double beatsPerBar) const noexcept { return inBars ? amount * beatsPerBar : amount; }

    /** Cycles per second. Not for "off". */
    [[nodiscard]] double hertz (const Tempo& tempo) const noexcept
    {
        return tempo.bpm / 60.0 / beats (tempo.beatsPerBar);
    }
};

} // namespace synombie::render
