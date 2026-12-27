#include "synombie/render/NoteRender.h"

#include "synombie/dsp/Gain.h"
#include "synombie/dsp/SignalPath.h"
#include "synombie/render/Modulation.h"
#include "synombie/render/VoiceMapping.h"
#include "synombie/schema/Schema.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synombie::render
{

StereoBuffer renderNote (const patch::PatchState& state, const Note& note)
{
    constexpr std::size_t block = 128; // every offline render's block size (R37)

    const auto gate = static_cast<std::size_t> (std::max (0.0, note.holdSeconds * note.sampleRate));
    const auto lift = std::max (gate, static_cast<std::size_t> (std::max (0.0, note.pedalSeconds * note.sampleRate)));
    const auto length = lift + static_cast<std::size_t> (std::max (0.0, note.tailSeconds * note.sampleRate));

    StereoBuffer out;
    out.left.assign (length, 0.0f);
    out.right.assign (length, 0.0f);

    const VoiceMapping mapping;
    auto settings = mapping.map (state.values, note.tempo);
    const auto modulation = voiceModulation (state);
    settings.routes = modulation.routes;
    settings.curves = modulation.curves;
    const auto effects = mapping.mapEffects (state.values);
    dsp::SignalPath path;
    dsp::Gain volume;
    path.prepare (note.sampleRate);
    volume.prepare (note.sampleRate);
    volume.setGainDecibels (static_cast<float> (state.value (schema::ids::masterVolumeDb)));
    volume.reset();
    path.voices().setPitchBend (note.bend);
    path.voices().setSustainPedal (lift > gate);
    path.voices().noteOn (note.midiNote, note.velocity);
    if (gate == 0)
        path.voices().noteOff (note.midiNote);

    for (std::size_t start = 0; start < length;)
    {
        // A block never crosses the gate or the pedal's lift, so each lands on its exact sample.
        const auto next = start < gate ? gate : start < lift ? lift : length;
        const auto end = std::min (next, start + block);
        std::array<float*, 2> channels { out.left.data() + start, out.right.data() + start };
        const auto n = static_cast<int> (end - start);
        path.process (settings, effects, channels[0], channels[1], n);
        volume.process (channels.data(), 2, n);
        start = end;
        if (start == gate)
            path.voices().noteOff (note.midiNote);
        if (start == lift && lift > gate)
            path.voices().setSustainPedal (false);
    }
    return out;
}

} // namespace synombie::render
