#pragma once

namespace synombie::dsp
{

/** One ADSR envelope (RDD ENG-03: env1 and env2), the prototype's adsr() shapes run sample by sample: a linear
    attack, a decay that falls as exp(-5 t / decay) towards the sustain level, and a release that
    falls as exp(-6.9 t / release) from wherever the note was let go (-60 dB at the release time).
    A note played again attacks from its current level. The envelope ends at -80 dB.

    Real-time safe: every method is noexcept and allocation-free. Times can change while a note
    plays: the next sample follows the new slope. */
class Adsr
{
public:
    struct Params
    {
        double attackMs = 5.0;
        double decayMs = 300.0;
        double sustain = 0.8;
        double releaseMs = 200.0;
    };

    /** Per-sample steps for one sample rate, computed once per block for every voice. */
    struct Coefficients
    {
        double attackStep = 1.0;
        double decayFactor = 0.0;
        double sustain = 0.0;
        double releaseFactor = 0.0;
    };

    static constexpr double silence = 1.0e-4; // -80 dB: the voice is free

    [[nodiscard]] static Coefficients coefficients (const Params& params, double sampleRate) noexcept;

    void noteOn() noexcept;
    void noteOff() noexcept;
    void reset() noexcept;

    [[nodiscard]] bool isActive() const noexcept { return stage != Stage::idle; }
    [[nodiscard]] bool isReleasing() const noexcept { return stage == Stage::release; }

    /** This sample's level, then a step on. */
    float next (const Coefficients& c) noexcept;

    /** The level next() would give, without a step. */
    [[nodiscard]] double value() const noexcept { return level; }

    /** Steps numSamples on. */
    void advance (const Coefficients& c, int numSamples) noexcept
    {
        for (int i = 0; i < numSamples && isActive(); ++i)
            (void) next (c);
    }

private:
    enum class Stage
    {
        idle,
        attack,
        decay,
        release
    };

    Stage stage = Stage::idle;
    double level = 0.0;
};

} // namespace synombie::dsp
