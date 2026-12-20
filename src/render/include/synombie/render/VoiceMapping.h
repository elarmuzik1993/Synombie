#pragma once

#include "synombie/dsp/VoicePool.h"

#include <array>
#include <cstddef>
#include <span>

namespace synombie::render
{

/** Schema values to the voice pool's settings: the one place the oscillator, filter and amp
    envelope parameters meet `dsp` (ENG-01 to ENG-03). The engine calls map() once per block on the audio
    thread with its parameter atomics' values; the offline render calls it with a patch's.

    Construct off the audio thread: the first construction in a process builds the built-in
    wavetables, which every instance then shares and nothing frees (R20, R21). `custom` plays
    sine until scripted tables arrive (WT-01, M4). */
class VoiceMapping
{
public:
    VoiceMapping();

    /** `values` in schema order, as patch::PatchState holds them. Real-time safe. */
    [[nodiscard]] dsp::VoiceSettings map (std::span<const double> values) const noexcept;

private:
    struct OscillatorIndices
    {
        std::size_t enabled, wavetable, position, level, semitones, fine, unisonVoices, unisonDetune, stereoSpread;
    };

    std::array<OscillatorIndices, 2> oscillators {};
    std::size_t filterEnabled = 0, filterType = 0, cutoff = 0, resonance = 0;
    std::size_t attack = 0, decay = 0, sustain = 0, release = 0;
    std::array<const dsp::Wavetable*, 7> tables {}; // by option index of osc*.wavetable
};

} // namespace synombie::render
