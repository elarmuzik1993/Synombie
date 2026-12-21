#pragma once

#include <cmath>
#include <numbers>

namespace synombie::dsp
{

/** The shapes of `lfo*.shape`. */
enum class LfoShape
{
    sine,
    triangle,
    saw,
    square
};

/** One LFO's knobs (RDD ENG-04), as the engine hands them over once per block. */
struct LfoSettings
{
    LfoShape shape = LfoShape::sine;
    double rateHz = 1.0; // 0.01 to 40 Hz
};

/** One LFO of one note, the prototype's lfo() shapes: -1 to 1, starting at phase 0 with the note.
    Only the phase is state, so a shape or rate change goes on from where it was (R15).
    Real-time safe. */
class Lfo
{
public:
    void reset() noexcept { phase = 0.0; }

    /** Moves on by a number of cycles. */
    void advance (double cycles) noexcept
    {
        phase += cycles;
        phase -= std::floor (phase);
    }

    [[nodiscard]] double value (LfoShape shape) const noexcept
    {
        switch (shape)
        {
            case LfoShape::sine:
                return std::sin (2.0 * std::numbers::pi * phase);
            case LfoShape::triangle:
                return 1.0 - 4.0 * std::abs (phase - 0.5);
            case LfoShape::saw:
                return 2.0 * phase - 1.0;
            case LfoShape::square:
                return phase < 0.5 ? 1.0 : -1.0;
        }
        return 0.0;
    }

private:
    double phase = 0.0; // 0 to 1
};

} // namespace synombie::dsp
