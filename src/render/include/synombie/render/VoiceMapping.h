#pragma once

#include "synombie/dsp/SignalPath.h"
#include "synombie/render/Tempo.h"

#include <array>
#include <cstddef>
#include <optional>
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

    /** `values` in schema order, as patch::PatchState holds them; the tempo is for synced LFOs (ENG-17).
        Real-time safe. */
    [[nodiscard]] dsp::VoiceSettings map (std::span<const double> values, const Tempo& tempo = {}) const noexcept;

    /** Where in its cycle a free LFO is at this point of the song, in cycles (ENG-18): `beats` are quarter
        notes from its start. Nothing for one that is not synced, which runs on a clock of its own.
        Real-time safe. */
    [[nodiscard]] std::optional<double> songCycles (std::span<const double> values, std::size_t lfo, double beats,
                                                    const Tempo& tempo) const noexcept;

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
        std::size_t shape, rate, sync, start, phase, fade, depth;
    };

    std::array<EnvelopeIndices, 3> envelopes {};
    std::array<LfoIndices, dsp::numLfos> lfos {};
    [[nodiscard]] const SyncLength& syncOf (std::span<const double> values, std::size_t lfo) const noexcept;
    std::size_t drive = 0, driveMix = 0, delayMs = 0, delayFeedback = 0, delayMix = 0;
    std::size_t reverbDecay = 0, reverbSize = 0, reverbDamping = 0, reverbMix = 0;
    std::size_t bendRange = 0, pitch = 0, fineTune = 0;
    double noFadeMs = 1.0;                          // lfo*.fade_ms at its lowest is no fade
    std::array<SyncLength, 18> syncLengths {};      // by option index of lfo*.sync
    std::array<const dsp::Wavetable*, 7> tables {}; // by option index of osc*.wavetable
};

} // namespace synombie::render
