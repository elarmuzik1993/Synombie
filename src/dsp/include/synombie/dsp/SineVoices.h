#pragma once

#include <array>

namespace synombie::dsp
{

/** A small polyphonic sine source with short linear fades: the M0 placeholder sound, so the
    plugin is a working instrument end to end before the real engine lands in M1.

    Real-time safe: every voice lives in a fixed array, so noteOn(), noteOff() and process()
    never allocate, lock or throw. Call prepare() before processing and again whenever the
    sample rate changes.
*/
class SineVoices
{
public:
    static constexpr int maxVoices = 8;
    static constexpr double defaultFadeSeconds = 0.005;
    static constexpr float peakLevel = 0.2f; // one voice at full velocity

    void prepare (double sampleRate, double fadeSeconds = defaultFadeSeconds) noexcept;

    /** Silences every voice at once, with no fade. */
    void reset() noexcept;

    /** Starts a note; a note already sounding restarts on its own voice. When every voice is
        busy, the oldest one is taken. Velocity is 0 to 1; 0 is a note-off. */
    void noteOn (int midiNote, float velocity) noexcept;

    /** Fades the note out. Unknown notes are ignored. */
    void noteOff (int midiNote) noexcept;

    /** Fades every note out. */
    void allNotesOff() noexcept;

    [[nodiscard]] int getNumActiveVoices() const noexcept;

    /** Adds the voices into numChannels non-interleaved channels of numSamples each; every
        channel gets the same signal. Existing content is kept, not overwritten. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] static double noteToHertz (int midiNote) noexcept;

private:
    struct Voice
    {
        int note = -1;
        double phase = 0.0;     // 0 to 1
        double increment = 0.0; // cycles per sample
        float amplitude = 0.0f;
        float level = 0.0f;  // fade position, 0 to 1
        float target = 0.0f; // 1 while held, 0 while fading out
        unsigned age = 0;    // order of noteOn calls, for stealing the oldest

        [[nodiscard]] bool isActive() const noexcept { return level > 0.0f || target > 0.0f; }
    };

    std::array<Voice, maxVoices> voices {};
    double sampleRate = 48000.0;
    float fadeStep = 1.0f;
    unsigned nextAge = 0;
};

} // namespace synombie::dsp
