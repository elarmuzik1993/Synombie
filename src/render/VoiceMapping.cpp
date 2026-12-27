#include "synombie/render/VoiceMapping.h"

#include "synombie/patch/PatchState.h"
#include "synombie/render/BuiltinWavetables.h"
#include "synombie/schema/Schema.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>

namespace synombie::render
{
namespace
{
std::size_t indexFor (std::string_view id)
{
    const auto index = patch::indexOf (id);
    return index.value_or (0); // every id here is a schema row; SchemaTests pin them
}

/** The built-in tables, by name, built on first use and kept for the life of the process. */
const dsp::Wavetable* sharedBuiltin (std::string_view name)
{
    static constexpr std::array<std::string_view, 6> names {
        "basic_shapes", "sine", "saw", "square", "pwm", "formant"
    };
    static const auto tables = []
    {
        std::array<std::unique_ptr<const dsp::Wavetable>, names.size()> built;
        for (std::size_t i = 0; i < names.size(); ++i)
            built[i] = builtinWavetable (names[i]);
        return built;
    }();

    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i] == name)
            return tables[i].get();
    return tables[1].get(); // custom and unknown names: sine
}

double at (std::span<const double> values, std::size_t index) noexcept
{
    return index < values.size() ? values[index] : 0.0;
}

int whole (double v) noexcept
{
    return static_cast<int> (std::lround (v));
}
} // namespace

VoiceMapping::VoiceMapping()
{
    for (std::size_t o = 0; o < oscillators.size(); ++o)
    {
        const auto prefix = std::string ("osc") + std::to_string (o + 1) + ".";
        auto id = [&] (std::string_view name) { return indexFor (prefix + std::string (name)); };
        oscillators[o] = { id ("enabled"),       id ("wavetable"),     id ("wt_pos"),
                           id ("level"),         id ("semitones"),     id ("fine"),
                           id ("unison_voices"), id ("unison_detune"), id ("stereo_spread") };
    }
    filterEnabled = indexFor ("filter.enabled");
    filterType = indexFor ("filter.type");
    cutoff = indexFor ("filter.cutoff_hz");
    resonance = indexFor ("filter.resonance");
    for (std::size_t i = 0; i < envelopes.size(); ++i)
    {
        const auto prefix = "env" + std::to_string (i + 1) + ".";
        auto id = [&] (std::string_view name) { return indexFor (prefix + std::string (name)); };
        envelopes[i] = { id ("attack_ms"), id ("decay_ms"), id ("sustain"), id ("release_ms") };
    }
    for (std::size_t i = 0; i < lfos.size(); ++i)
    {
        const auto prefix = "lfo" + std::to_string (i + 1) + ".";
        auto id = [&] (std::string_view name) { return indexFor (prefix + std::string (name)); };
        lfos[i] = {
            id ("shape"), id ("rate_hz"), id ("sync"), id ("start"), id ("phase"), id ("fade_ms"), id ("depth")
        };
    }
    noFadeMs = schema::find ("lfo1.fade_ms")->minimum;
    drive = indexFor ("fx.drive");
    driveMix = indexFor ("fx.drive_mix");
    delayMs = indexFor ("fx.delay_ms");
    delayFeedback = indexFor ("fx.delay_feedback");
    delayMix = indexFor ("fx.delay_mix");
    reverbDecay = indexFor ("fx.reverb_decay_ms");
    reverbSize = indexFor ("fx.reverb_size");
    reverbDamping = indexFor ("fx.reverb_damping");
    reverbMix = indexFor ("fx.reverb_mix");
    bendRange = indexFor ("voice.bend_range_st");
    pitch = indexFor ("voice.pitch_st");
    fineTune = indexFor ("voice.tune_cents");

    const auto* sync = schema::find ("lfo1.sync");
    assert (sync != nullptr && sync->options.size() == syncLengths.size());
    for (std::size_t i = 0; sync != nullptr && i < std::min (syncLengths.size(), sync->options.size()); ++i)
        syncLengths[i] = SyncLength::from (sync->options[i]);

    const auto* spec = schema::find ("osc1.wavetable");
    for (std::size_t i = 0; i < tables.size(); ++i)
        tables[i] = sharedBuiltin (spec != nullptr && i < spec->options.size() ? spec->options[i] : "sine");
}

dsp::EffectSettings VoiceMapping::mapEffects (std::span<const double> values) const noexcept
{
    return { { at (values, drive), at (values, driveMix) },
             { at (values, delayMs), at (values, delayFeedback), at (values, delayMix) },
             { at (values, reverbDecay), at (values, reverbSize), at (values, reverbDamping),
               at (values, reverbMix) } };
}

const SyncLength& VoiceMapping::syncOf (std::span<const double> values, std::size_t lfo) const noexcept
{
    return syncLengths[static_cast<std::size_t> (
        std::clamp (whole (at (values, lfos[lfo].sync)), 0, static_cast<int> (syncLengths.size()) - 1))];
}

std::optional<double> VoiceMapping::songCycles (std::span<const double> values, std::size_t lfo, double beats,
                                                const Tempo& tempo) const noexcept
{
    const auto& length = syncOf (values, lfo);
    return length.isOff() ? std::nullopt : std::optional (beats / length.beats (tempo.beatsPerBar));
}

dsp::VoiceSettings VoiceMapping::map (std::span<const double> values, const Tempo& tempo) const noexcept
{
    dsp::VoiceSettings s;
    for (std::size_t o = 0; o < oscillators.size(); ++o)
    {
        const auto& i = oscillators[o];
        auto& osc = s.oscillators[o];
        osc.enabled = at (values, i.enabled) >= 0.5;
        osc.table = tables[static_cast<std::size_t> (
            std::clamp (whole (at (values, i.wavetable)), 0, static_cast<int> (tables.size()) - 1))];
        osc.settings.position = at (values, i.position);
        osc.settings.level = at (values, i.level);
        osc.settings.semitones = whole (at (values, i.semitones));
        osc.settings.fineCents = at (values, i.fine);
        osc.settings.unisonVoices = whole (at (values, i.unisonVoices));
        osc.settings.unisonDetuneCents = at (values, i.unisonDetune);
        osc.settings.stereoSpread = at (values, i.stereoSpread);
    }
    // filter.type's options in schema order: lp12, lp24, hp12, bp12 (FilterMode after `off`).
    static constexpr std::array<dsp::FilterMode, 4> modes { dsp::FilterMode::lp12, dsp::FilterMode::lp24,
                                                            dsp::FilterMode::hp12, dsp::FilterMode::bp12 };
    s.filter.enabled = at (values, filterEnabled) >= 0.5;
    s.filter.type = modes[static_cast<std::size_t> (std::clamp (whole (at (values, filterType)), 0, 3))];
    s.filter.cutoffHz = at (values, cutoff);
    s.filter.resonance = at (values, resonance);

    const auto envelope = [&] (const EnvelopeIndices& e) -> dsp::Adsr::Params
    { return { at (values, e.attack), at (values, e.decay), at (values, e.sustain), at (values, e.release) }; };
    s.amp = envelope (envelopes[0]);
    s.env2 = envelope (envelopes[1]);
    s.env3 = envelope (envelopes[2]);

    // lfo*.shape's options in schema order.
    static constexpr std::array<dsp::LfoShape, 7> shapes { dsp::LfoShape::sine,       dsp::LfoShape::triangle,
                                                           dsp::LfoShape::saw,        dsp::LfoShape::square,
                                                           dsp::LfoShape::randomStep, dsp::LfoShape::randomSmooth,
                                                           dsp::LfoShape::drawn };
    // lfo*.start's options in schema order.
    static constexpr std::array<dsp::LfoStart, 3> starts { dsp::LfoStart::note, dsp::LfoStart::free,
                                                           dsp::LfoStart::once };
    for (std::size_t i = 0; i < lfos.size(); ++i)
    {
        const auto& length = syncOf (values, i);
        const auto fadeMs = at (values, lfos[i].fade);
        s.lfos[i] = { shapes[static_cast<std::size_t> (std::clamp (whole (at (values, lfos[i].shape)), 0, 6))],
                      length.isOff() ? at (values, lfos[i].rate) : length.hertz (tempo),
                      starts[static_cast<std::size_t> (std::clamp (whole (at (values, lfos[i].start)), 0, 2))],
                      at (values, lfos[i].phase),
                      fadeMs > noFadeMs ? fadeMs / 1000.0 : 0.0,
                      at (values, lfos[i].depth) };
    }
    s.bendRangeSemitones = at (values, bendRange);
    s.pitchSemitones = at (values, pitch);
    s.tuneCents = at (values, fineTune);
    return s;
}

} // namespace synombie::render
