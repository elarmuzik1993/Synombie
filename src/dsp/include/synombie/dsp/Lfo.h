#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace synombie::dsp
{

inline constexpr std::size_t numLfos = 2;

/** The shapes of `lfo*.shape`. */
enum class LfoShape
{
    sine,
    triangle,
    saw,
    square
};

/** One LFO's knobs (RDD ENG-04, ENG-18), as the engine hands them over once per block. */
struct LfoSettings
{
    LfoShape shape = LfoShape::sine;
    double rateHz = 1.0;      // 0.01 to 40 Hz, or what a synced length comes to
    bool free = false;        // runs on, the same for every note, instead of starting with each
    double phase = 0.0;       // added to where it is in its cycle, 0 to 1
    double fadeSeconds = 0.0; // from nothing to its full depth, from the note's start; 0 is at once
};

/** Where an LFO is in its cycle, one note's own or the one every note shares, and the prototype's
    lfo() shapes there: -1 to 1.
    Only the phase is state, so a shape or rate change goes on from where it was (R15).
    Real-time safe. */
class Lfo
{
public:
    void reset() noexcept { phase = 0.0; }

    /** Moves on by a number of cycles. */
    void advance (double cycles) noexcept { phase = wrapped (phase + cycles); }

    /** Goes to this point, in cycles from the start of one; returns how far that was, at most half a cycle. */
    double place (double cycles) noexcept
    {
        const auto to = wrapped (cycles);
        const auto distance = std::abs (to - phase);
        phase = to;
        return std::min (distance, 1.0 - distance);
    }

    /** `offset` in cycles, 0 to 1. */
    [[nodiscard]] double value (LfoShape shape, double offset = 0.0) const noexcept
    {
        const auto at = wrapped (phase + offset);
        switch (shape)
        {
            case LfoShape::sine:
                return std::sin (2.0 * std::numbers::pi * at);
            case LfoShape::triangle:
                return 1.0 - 4.0 * std::abs (at - 0.5);
            case LfoShape::saw:
                return 2.0 * at - 1.0;
            case LfoShape::square:
                return at < 0.5 ? 1.0 : -1.0;
        }
        return 0.0;
    }

private:
    static double wrapped (double cycles) noexcept { return cycles - std::floor (cycles); }

    double phase = 0.0; // 0 to 1
};

} // namespace synombie::dsp
