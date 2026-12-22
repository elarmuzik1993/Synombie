#pragma once

#include "synombie/dsp/SignalPath.h"

#include <array>
#include <cstddef>
#include <span>

namespace synombie::render
{

/** Schema values to the signal path's settings: the one place the oscillator, filter, envelope, LFO
    and effect parameters meet `dsp` (ENG-01 to ENG-06). The engine calls these once per block on the audio
    thread with its parameter atomics' values; the offline render calls it with a patch's. The mod
    routes are not values: the caller adds them (voiceRoutes()).

    Construct off the audio thread: the first construction in a process builds the built-in
    wavetables, which every instance then shares and nothing frees (R20, R21). `custom` plays
    sine until scripted tables arrive (WT-01, M4). */
class VoiceMapping
{
public:
    VoiceMapping();

    /** `values` in schema order, as patch::PatchState holds them. Real-time safe. */
    [[nodiscard]] dsp::VoiceSettings map (std::span<const double> values) const noexcept;

    /** The drive, delay and reverb, from the same values. Real-time safe. */
    [[nodiscard]] dsp::EffectSettings mapEffects (std::span<const double> values) const noexcept;

private:
    struct OscillatorIndices
    {
        std::size_t enabled, wavetable, position, level, semitones, fine, unisonVoices, unisonDetune, stereoSpread;
    };

    std::array<OscillatorIndices, 2> oscillators {};
    std::size_t filterEnabled = 0, filterType = 0, cutoff = 0, resonance = 0;
    struct EnvelopeIndices
    {
        std::size_t attack, decay, sustain, release;
    };
    struct LfoIndices
    {
        std::size_t shape, rate;
    };

    std::array<EnvelopeIndices, 2> envelopes {};
    std::array<LfoIndices, 2> lfos {};
    std::size_t drive = 0, driveMix = 0, delayMs = 0, delayFeedback = 0, delayMix = 0;
    std::size_t reverbDecay = 0, reverbSize = 0, reverbDamping = 0, reverbMix = 0;
    std::size_t bendRange = 0;
    std::array<const dsp::Wavetable*, 7> tables {}; // by option index of osc*.wavetable
};

} // namespace synombie::render
