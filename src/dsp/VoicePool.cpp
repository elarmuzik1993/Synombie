#include "synombie/dsp/VoicePool.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

void VoicePool::Glide::jump (double v) noexcept
{
    value = target = v;
    step = 0.0;
    remaining = 0;
}

void VoicePool::Glide::aim (double newTarget, int numSamples) noexcept
{
    if (! (newTarget < target || newTarget > target))
        return; // the same target: a glide under way carries on
    target = newTarget;
    remaining = std::max (1, numSamples);
    step = (target - value) / remaining;
}

void VoicePool::Glide::advance (int numSamples) noexcept
{
    if (remaining <= 0)
        return;
    if (numSamples >= remaining)
    {
        value = target;
        remaining = 0;
    }
    else
    {
        value += step * numSamples;
        remaining -= numSamples;
    }
}

void VoicePool::prepare (double rate) noexcept
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
    fadeStep = static_cast<float> (1.0 / std::max (1.0, sampleRate * fadeSeconds));
    glideSamples = std::max (1, static_cast<int> (std::lround (sampleRate * glideSeconds)));
    for (auto& v : voices)
        for (auto& osc : v.oscillators)
            osc.prepare (sampleRate);
    reset();
}

void VoicePool::reset() noexcept
{
    for (auto& v : voices)
    {
        v.amp.reset();
        v.note = -1;
        v.stolen = false;
        v.fade = 0.0f;
    }
    nextAge = 0;
    seedState = 0x2545f491u;
    glidesSet = false;
}

std::uint32_t VoicePool::nextSeed() noexcept
{
    seedState ^= seedState << 13;
    seedState ^= seedState >> 17;
    seedState ^= seedState << 5;
    return seedState;
}

void VoicePool::noteOn (int midiNote, float velocity) noexcept
{
    if (velocity <= 0.0f)
    {
        noteOff (midiNote);
        return;
    }

    Voice* chosen = nullptr;

    // A note already sounding attacks again on its own voice.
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
                if (counts (v) && v.amp.isReleasing() == released && (victim == nullptr || v.age < victim->age))
                    victim = &v;
            if (victim != nullptr)
                break;
        }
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
            if (v.stolen && (chosen == nullptr || v.fade < chosen->fade))
                chosen = &v;

    if (! chosen->isActive() || chosen->note != midiNote || chosen->stolen)
    {
        chosen->amp.reset();
        for (auto& osc : chosen->oscillators)
            osc.start (noteToHertz (midiNote), nextSeed());
    }

    chosen->stolen = false;
    chosen->fade = 1.0f;
    chosen->note = midiNote;
    chosen->velocityGain = 0.3f + 0.7f * std::min (velocity, 1.0f);
    chosen->amp.noteOn();
    chosen->age = nextAge++;
}

void VoicePool::noteOff (int midiNote) noexcept
{
    for (auto& v : voices)
        if (counts (v) && v.note == midiNote)
            v.amp.noteOff();
}

void VoicePool::allNotesOff() noexcept
{
    for (auto& v : voices)
        v.amp.noteOff();
}

int VoicePool::getNumActiveVoices() const noexcept
{
    return static_cast<int> (
        std::count_if (voices.begin(), voices.end(), [this] (const Voice& v) { return counts (v); }));
}

void VoicePool::aimGlides (const VoiceSettings& targets) noexcept
{
    for (int o = 0; o < numOscillators; ++o)
    {
        const auto& t = targets.oscillators[static_cast<std::size_t> (o)];
        const double values[numGlides] = { t.enabled ? std::clamp (t.settings.level, 0.0, 1.0) : 0.0,
                                           std::clamp (t.settings.position, 0.0, 1.0),
                                           t.settings.semitones * 100.0 + t.settings.fineCents,
                                           t.settings.unisonDetuneCents,
                                           std::clamp (t.settings.stereoSpread, 0.0, 1.0) };
        auto& g = glides[static_cast<std::size_t> (o)];
        for (int i = 0; i < numGlides; ++i)
        {
            if (glidesSet)
                g[static_cast<std::size_t> (i)].aim (values[i], glideSamples);
            else
                g[static_cast<std::size_t> (i)].jump (values[i]);
        }
    }
    glidesSet = true;
}

WavetableOscillator::Settings VoicePool::glided (const VoiceSettings& targets, int o) const noexcept
{
    const auto& g = glides[static_cast<std::size_t> (o)];
    auto s = targets.oscillators[static_cast<std::size_t> (o)].settings; // the unison count steps
    s.level = g[level].value;
    s.position = g[position].value;
    s.semitones = 0;
    s.fineCents = g[tuneCents].value;
    s.unisonDetuneCents = g[detuneCents].value;
    s.stereoSpread = g[spread].value;
    return s;
}

void VoicePool::process (const VoiceSettings& targets, float* left, float* right, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    aimGlides (targets);
    const auto amp = Adsr::coefficients (targets.amp, sampleRate);

    for (int start = 0; start < numSamples; start += chunk)
    {
        const auto n = std::min (chunk, numSamples - start);
        std::array<WavetableOscillator::Settings, numOscillators> from {}, to {};
        for (int o = 0; o < numOscillators; ++o)
        {
            from[static_cast<std::size_t> (o)] = glided (targets, o);
            for (auto& g : glides[static_cast<std::size_t> (o)])
                g.advance (n);
            to[static_cast<std::size_t> (o)] = glided (targets, o);
        }

        for (auto& v : voices)
            if (v.isActive())
                renderVoice (v, targets, from, to, amp, left + start, right + start, n);
    }
}

void VoicePool::renderVoice (Voice& v, const VoiceSettings& targets,
                             const std::array<WavetableOscillator::Settings, 2>& from,
                             const std::array<WavetableOscillator::Settings, 2>& to, const Adsr::Coefficients& amp,
                             float* left, float* right, int numSamples) noexcept
{
    std::array<float, chunk> l {}, r {};
    for (std::size_t o = 0; o < numOscillators; ++o)
        if (from[o].level > 0.0 || to[o].level > 0.0)
            v.oscillators[o].process (targets.oscillators[o].table, from[o], to[o], l.data(), r.data(), numSamples);

    float sum = 0.0f;
    for (std::size_t i = 0; i < static_cast<std::size_t> (numSamples); ++i)
    {
        const auto gain = v.amp.next (amp) * v.velocityGain * v.fade;
        if (v.stolen)
        {
            v.fade = std::max (0.0f, v.fade - fadeStep);
            if (v.fade <= 0.0f)
                v.amp.reset(); // the rest of the chunk is silent
        }
        l[i] *= gain;
        r[i] *= gain;
        sum += l[i] + r[i];
    }

    if (! std::isfinite (sum))
    {
        v.amp.reset(); // R36: a voice gone non-finite is silenced, never passed on
        sum = 0.0f;
    }
    else
        for (std::size_t i = 0; i < static_cast<std::size_t> (numSamples); ++i)
        {
            left[i] += l[i];
            right[i] += r[i];
        }

    if (! v.isActive())
    {
        v.note = -1;
        v.stolen = false;
    }
}

double VoicePool::noteToHertz (int midiNote) noexcept
{
    return 440.0 * std::exp2 ((midiNote - 69) / 12.0);
}

} // namespace synombie::dsp
