#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace synombie::dsp
{

inline constexpr std::size_t numLfos = 4;

/** The shapes of `lfo*.shape`. */
enum class LfoShape
{
    sine,
    triangle,
    saw,
    square,
    randomStep,   // a new level each cycle, held (ENG-19)
    randomSmooth, // gliding from each level to the next
    drawn         // its LfoCurve (ENG-20)
};

/** A drawn shape (ENG-20): the line through a few points over one cycle, a triangle until one is drawn.
    Its size is fixed, so its cost has a limit (R07), and it is worked out from the points themselves, so
    a jump is one however long the cycle is. */
struct LfoCurve
{
    struct Point
    {
        double x = 0.0;    // 0 to 1, never less than the point before's; the first is 0, the last 1
        double y = 0.0;    // -1 to 1
        double bend = 0.0; // of the line to the next point: halfway there it has done 0.5 + 0.45 * bend of the way

        [[nodiscard]] bool operator== (const Point& other) const noexcept
        {
            const auto same = [] (double a, double b) { return ! (a < b || a > b); }; // exact: equal means unchanged
            return same (x, other.x) && same (y, other.y) && same (bend, other.bend);
        }
    };

    static constexpr std::size_t maxPoints = 32;
    std::array<Point, maxPoints> points { { { 0.0, -1.0 }, { 0.5, 1.0 }, { 1.0, -1.0 } } };
    std::size_t count = 3; // 2 to maxPoints

    /** At a place in the cycle, 0 to 1. Of points at the same x the last counts, so two are a jump. */
    [[nodiscard]] double value (double at) const noexcept
    {
        std::size_t next = 1;
        while (next + 1 < count && points[next].x <= at)
            ++next;
        const auto& a = points[next - 1];
        const auto& b = points[next];
        const auto width = b.x - a.x;
        if (width <= 0.0)
            return b.y;
        const auto t = std::clamp ((at - a.x) / width, 0.0, 1.0);
        const auto half = 0.5 + 0.45 * a.bend;
        return a.y + (b.y - a.y) * t / ((1.0 / half - 2.0) * (1.0 - t) + 1.0);
    }

    [[nodiscard]] bool operator== (const LfoCurve& other) const noexcept
    {
        return count == other.count
            && std::equal (points.begin(), points.begin() + static_cast<std::ptrdiff_t> (count), other.points.begin());
    }
};

/** What an LFO nobody has drawn plays: the triangle. */
inline constexpr LfoCurve undrawn {};

using LfoCurves = std::array<LfoCurve, numLfos>;

/** How an LFO starts, the options of `lfo*.start`. */
enum class LfoStart
{
    note, // at the start of its cycle with each note
    free, // it runs on, the same for every note (ENG-18)
    once  // with each note, for one cycle, and stays at its end (ENG-21)
};

/** One LFO's knobs (RDD ENG-04, ENG-18), as the engine hands them over once per block. */
struct LfoSettings
{
    LfoShape shape = LfoShape::sine;
    double rateHz = 1.0; // 0.01 to 40 Hz, or what a synced length comes to
    LfoStart start = LfoStart::note;
    double phase = 0.0;       // added to where it is in its cycle, 0 to 1
    double fadeSeconds = 0.0; // from nothing to its full depth, from the note's start; 0 is at once
    double depth = 1.0;       // how far it moves its targets, 0 to 1 (ENG-23)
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

    /** `offset` in cycles, 0 to 1; `curve` is the drawn shape's. */
    [[nodiscard]] double value (LfoShape shape, double offset = 0.0, const LfoCurve& curve = undrawn) const noexcept
    {
        const auto moved = phase + offset;
        const auto whole = std::floor (moved);
        return shapeAt (shape, moved - whole, cycle + whole, curve);
    }

    /** As value(), but past the end of cycle 0 it stays at the end: 1 for a saw, a drawn shape's last point. */
    [[nodiscard]] double valueOnce (LfoShape shape, double offset = 0.0, const LfoCurve& curve = undrawn) const noexcept
    {
        return shapeAt (shape, std::min (cycle + phase + offset, 1.0), 0.0, curve);
    }

private:
    /** A shape at a place in this cycle, 0 to 1; 1 is its end, not the next one's start. */
    [[nodiscard]] double shapeAt (LfoShape shape, double at, double number, const LfoCurve& curve) const noexcept
    {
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
                return level (number);
            case LfoShape::randomSmooth:
            {
                const auto from = level (number);
                return from + (level (number + 1.0) - from) * at * at * (3.0 - 2.0 * at);
            }
            case LfoShape::drawn:
                return curve.value (at);
        }
        return 0.0;
    }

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
