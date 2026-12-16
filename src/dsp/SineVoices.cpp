#include "synombie/dsp/SineVoices.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

namespace
{
constexpr double twoPi = 6.283185307179586476925286766559;
}

void SineVoices::prepare (double newSampleRate, double fadeSeconds) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    const auto fadeSamples = std::max (1.0, sampleRate * fadeSeconds);
    fadeStep = static_cast<float> (1.0 / fadeSamples);
    reset();
}

void SineVoices::reset() noexcept
{
    voices = {};
    nextAge = 0;
}

void SineVoices::noteOn (int midiNote, float velocity) noexcept
{
    if (velocity <= 0.0f)
    {
        noteOff (midiNote);
        return;
    }

    Voice* chosen = nullptr;

    // A note already sounding restarts on its own voice, from where its fade is.
    for (auto& v : voices)
        if (counts (v) && v.note == midiNote)
            chosen = &v;

    if (chosen == nullptr && getNumActiveVoices() >= maxVoices)
    {
        // Steal: the oldest released note, else the oldest held one. It fades out on its slot.
        Voice* victim = nullptr;
        for (const bool released : { true, false })
        {
            for (auto& v : voices)
                if (counts (v) && (v.target == 0.0f) == released && (victim == nullptr || v.age < victim->age))
                    victim = &v;
            if (victim != nullptr)
                break;
        }
        victim->target = 0.0f;
        victim->stolen = true;
    }

    if (chosen == nullptr)
        for (auto& v : voices)
            if (! v.isActive())
            {
                chosen = &v;
                break;
            }

    // Every spare slot is still fading after a burst of steals (at least maxVoices of them, since
    // at most maxVoices count): cut the quietest stolen fade short.
    if (chosen == nullptr)
        for (auto& v : voices)
            if (v.stolen && (chosen == nullptr || v.level < chosen->level))
                chosen = &v;

    if (! chosen->isActive() || chosen->note != midiNote || chosen->stolen)
    {
        chosen->phase = 0.0;
        chosen->level = 0.0f;
    }

    chosen->stolen = false;
    chosen->note = midiNote;
    chosen->increment = noteToHertz (midiNote) / sampleRate;
    chosen->amplitude = peakLevel * std::min (velocity, 1.0f);
    chosen->target = 1.0f;
    chosen->age = nextAge++;
}

void SineVoices::noteOff (int midiNote) noexcept
{
    for (auto& v : voices)
        if (counts (v) && v.note == midiNote)
            v.target = 0.0f;
}

void SineVoices::allNotesOff() noexcept
{
    for (auto& v : voices)
        v.target = 0.0f;
}

int SineVoices::getNumActiveVoices() const noexcept
{
    return static_cast<int> (
        std::count_if (voices.begin(), voices.end(), [this] (const Voice& v) { return counts (v); }));
}

void SineVoices::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (numChannels <= 0 || numSamples <= 0)
        return;

    for (auto& v : voices)
    {
        if (! v.isActive())
            continue;

        for (int i = 0; i < numSamples; ++i)
        {
            if (v.level < v.target)
                v.level = std::min (v.target, v.level + fadeStep);
            else if (v.level > v.target)
                v.level = std::max (v.target, v.level - fadeStep);

            const auto sample = v.amplitude * v.level * static_cast<float> (std::sin (twoPi * v.phase));

            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] += sample;

            v.phase += v.increment;
            if (v.phase >= 1.0)
                v.phase -= 1.0;

            if (! v.isActive())
                break;
        }

        if (! v.isActive())
        {
            v.note = -1;
            v.stolen = false;
        }
    }
}

double SineVoices::noteToHertz (int midiNote) noexcept
{
    return 440.0 * std::pow (2.0, (midiNote - 69) / 12.0);
}

} // namespace synombie::dsp
