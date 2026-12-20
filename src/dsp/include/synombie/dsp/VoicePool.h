#pragma once

#include "synombie/dsp/Adsr.h"
#include "synombie/dsp/Filter.h"
#include "synombie/dsp/LinearGlide.h"
#include "synombie/dsp/WavetableOscillator.h"

#include <array>
#include <cstdint>

namespace synombie::dsp
{

/** What every voice plays, as the engine hands it over once per block (R34): plain values and
    borrowed tables, mapped from the patch by `render`. */
struct VoiceSettings
{
    struct Oscillator
    {
        bool enabled = false;
        const Wavetable* table = nullptr; // borrowed: its producer keeps it alive (R21)
        WavetableOscillator::Settings settings {};
    };

    std::array<Oscillator, 2> oscillators {};
    FilterSettings filter {};
    Adsr::Params amp {}; // env1, fixed to amplitude (ENG-03)
};

/** The instrument's voices (RDD ENG-01 to ENG-03): maxVoices notes, each two wavetable
    oscillators through the filter and the amp envelope, scaled by velocity as the prototype does
    (0.3 + 0.7 velocity).

    Real-time safe (AUDIO-THREAD.md): a fixed pool of 2 * maxVoices slots, so a steal fades the
    stolen voice out over 5 ms on its own slot while the new note starts on a spare one (R33).
    Continuous settings glide to their targets over 20 ms, per sample, whatever the block size
    (R13); a voice whose output turns non-finite is silenced (R36). Unison start phases come from
    a generator seeded in prepare() and reset() (R37). */
class VoicePool
{
public:
    static constexpr int maxVoices = 8; // R30: the NFR-03 count
    static constexpr double fadeSeconds = 0.005;
    static constexpr double glideSeconds = 0.02;

    void prepare (double sampleRate) noexcept;

    /** Silences every voice at once and restarts the phase generator; the next block's settings
        apply without a glide. */
    void reset() noexcept;

    /** Starts a note; a note already sounding attacks again on its own voice, keeping its phases.
        With every voice busy, the oldest released note is stolen, else the oldest held one.
        Velocity is 0 to 1; 0 is a note-off. */
    void noteOn (int midiNote, float velocity) noexcept;

    /** Releases the note. Unknown notes are ignored. */
    void noteOff (int midiNote) noexcept;

    /** Releases every note. */
    void allNotesOff() noexcept;

    /** Notes sounding, held or releasing, at most maxVoices; stolen voices fading out are not
        counted. */
    [[nodiscard]] int getNumActiveVoices() const noexcept;

    /** Adds numSamples of every voice into left and right, gliding towards `targets`. */
    void process (const VoiceSettings& targets, float* left, float* right, int numSamples) noexcept;

    [[nodiscard]] static double noteToHertz (int midiNote) noexcept;

private:
    static constexpr int chunk = FilterControl::maxChunk; // samples between glide points; glides are per sample
    static constexpr int poolSize = 2 * maxVoices;
    static constexpr int numOscillators = 2;

    struct Voice
    {
        int note = -1;
        bool stolen = false; // fading out after a steal: no longer counts as a voice
        unsigned age = 0;    // order of noteOn calls, for stealing the oldest
        float velocityGain = 0.0f;
        float fade = 0.0f; // 1, or falling to 0 once stolen
        Adsr amp;
        std::array<WavetableOscillator, numOscillators> oscillators;
        VoiceFilter filter;

        [[nodiscard]] bool isActive() const noexcept { return amp.isActive(); }
    };

    enum GlideIndex
    {
        level,
        position,
        tuneCents,
        detuneCents,
        spread,
        numGlides
    };

    [[nodiscard]] bool counts (const Voice& v) const noexcept { return v.isActive() && ! v.stolen; }
    [[nodiscard]] std::uint32_t nextSeed() noexcept;
    void aimGlides (const VoiceSettings& targets) noexcept;
    [[nodiscard]] WavetableOscillator::Settings glided (const VoiceSettings& targets, int osc) const noexcept;
    void renderVoice (Voice& v, const VoiceSettings& targets, const std::array<WavetableOscillator::Settings, 2>& from,
                      const std::array<WavetableOscillator::Settings, 2>& to, const FilterControl::Plan& filter,
                      const Adsr::Coefficients& amp, float* left, float* right, int numSamples) noexcept;

    std::array<Voice, poolSize> voices {};
    std::array<std::array<LinearGlide, numGlides>, numOscillators> glides {};
    FilterControl filterControl;
    bool glidesSet = false; // false until the first block after prepare() or reset()
    double sampleRate = 48000.0;
    float fadeStep = 1.0f;
    int glideSamples = 960;
    unsigned nextAge = 0;
    std::uint32_t seedState = 0;
};

} // namespace synombie::dsp
