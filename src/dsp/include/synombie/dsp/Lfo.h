#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
    square,
    randomStep,  // a new level each cycle, held (ENG-19)
    randomSmooth // gliding from each level to the next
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
    Only the phase, the cycle's number and the seed are state: a random level is worked out from the
    last two, so the same place always has the same one. A shape or rate change goes on from where it
    was (R15).
    Real-time safe. */
class Lfo
{
public:
    /** Goes to the start of cycle 0. The seed picks the random shapes' levels. */
    void start (std::uint32_t newSeed) noexcept
    {
        phase = 0.0;
        cycle = 0.0;
        seed = newSeed;
    }

    /** Moves on by a number of cycles. */
    void advance (double cycles) noexcept
    {
        phase += cycles;
        const auto whole = std::floor (phase);
        phase -= whole;
        cycle += whole;
    }

    /** Goes to this point, in cycles from the start of cycle 0; returns how far that was, in cycles. */
    double place (double cycles) noexcept
    {
        const auto whole = std::floor (cycles);
        const auto distance = std::abs ((whole - cycle) + (cycles - whole - phase));
        phase = cycles - whole;
        cycle = whole;
        return distance;
    }

    /** `offset` in cycles, 0 to 1. */
    [[nodiscard]] double value (LfoShape shape, double offset = 0.0) const noexcept
    {
        const auto moved = phase + offset;
        const auto whole = std::floor (moved);
        const auto at = moved - whole;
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
            case LfoShape::randomStep:
                return level (cycle + whole);
            case LfoShape::randomSmooth:
            {
                const auto from = level (cycle + whole);
                return from + (level (cycle + whole + 1.0) - from) * at * at * (3.0 - 2.0 * at);
            }
        }
        return 0.0;
    }

private:
    static std::uint32_t mix (std::uint32_t x) noexcept
    {
        x = (x ^ (x >> 16)) * 0x85ebca6bu;
        x = (x ^ (x >> 13)) * 0xc2b2ae35u;
        return x ^ (x >> 16);
    }

    /** A cycle's random level, -1 to 1, spread evenly: the prototype's random_level(). */
    [[nodiscard]] double level (double number) const noexcept
    {
        constexpr std::uint32_t golden = 0x9e3779b9u;
        const auto n = static_cast<std::uint32_t> (static_cast<std::int64_t> (std::fmod (number, 4294967296.0)));
        return mix (mix (seed + golden) + n * golden) / 2147483648.0 - 1.0;
    }

    double phase = 0.0; // 0 to 1
    double cycle = 0.0; // a whole number, below 0 in a song's lead-in
    std::uint32_t seed = 0;
};

} // namespace synombie::dsp
