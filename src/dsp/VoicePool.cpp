#include "synombie/dsp/VoicePool.h"

#include <algorithm>
#include <cmath>

namespace synombie::dsp
{

void VoicePool::prepare (double rate) noexcept
{
    sampleRate = rate > 0.0 ? rate : 48000.0;
    fadeStep = static_cast<float> (1.0 / std::max (1.0, sampleRate * fadeSeconds));
    glideSamples = std::max (1, static_cast<int> (std::lround (sampleRate * glideSeconds)));
    for (auto& v : voices)
        for (auto& osc : v.oscillators)
            osc.prepare (sampleRate);
    filterControl.prepare (sampleRate);
    reset();
}

void VoicePool::reset() noexcept
{
    for (auto& v : voices)
    {
        v.amp.reset();
        v.env2.reset();
        v.env3.reset();
        v.filter.reset();
        v.note = -1;
        v.sustained = false;
        v.stolen = false;
        v.fade = 0.0f;
    }
    nextAge = 0;
    seedState = 0x2545f491u;
    glidesSet = false;
    for (std::size_t i = 0; i < numLfos; ++i)
        freeLfos[i].start (lfoSeed (0, i));
    freeBefore = freeLfos;
    freePlaced = {};
    wheelTarget = 0.0;
    bendTarget = 0.0;
    pedalDown = false;
    drive = {};
    driveBlend.jump (0.0);
    driveFollowing = false;
    filterControl.reset();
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
        // Steal: the oldest releasing note, else the oldest only the pedal holds, else the oldest
        // held one. It fades out on its slot.
        const auto keenness = [] (const Voice& v) { return v.amp.isReleasing() ? 2 : v.sustained ? 1 : 0; };
        Voice* victim = nullptr;
        for (const int wanted : { 2, 1, 0 })
        {
            for (auto& v : voices)
                if (counts (v) && keenness (v) == wanted && (victim == nullptr || v.age < victim->age))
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
        chosen->env2.reset();
        chosen->env3.reset();
        chosen->filter.reset();
        for (std::size_t i = 0; i < numLfos; ++i)
            chosen->lfos[i].start (lfoSeed (nextAge + 1, i));
        for (auto& jump : chosen->lfoJumps)
            jump.jump (0.0);
        for (auto& osc : chosen->oscillators)
            osc.start (noteToHertz (midiNote), nextSeed());
        chosen->offsets = {};
        chosen->fresh = true;
        chosen->ownFilter = false;
        chosen->again = false;
    }
    else
        chosen->again = true;

    chosen->sustained = false; // held again, whatever the pedal does
    chosen->stolen = false;
    chosen->fade = 1.0f;
    chosen->note = midiNote;
    chosen->velocity = static_cast<double> (std::min (velocity, 1.0f));
    chosen->velocityGain = 0.3f + 0.7f * std::min (velocity, 1.0f);
    chosen->amp.noteOn();
    chosen->env2.noteOn();
    chosen->env3.noteOn();
    chosen->age = nextAge++;
}

void VoicePool::noteOff (int midiNote) noexcept
{
    for (auto& v : voices)
        if (counts (v) && v.note == midiNote)
        {
            v.sustained = pedalDown;
            if (! pedalDown)
                v.release();
        }
}

void VoicePool::allNotesOff() noexcept
{
    pedalDown = false;
    for (auto& v : voices)
    {
        v.sustained = false;
        v.release();
    }
}

void VoicePool::setModWheel (float value) noexcept
{
    wheelTarget = std::clamp (static_cast<double> (value), 0.0, 1.0);
}

void VoicePool::setPitchBend (double value) noexcept
{
    bendTarget = std::clamp (value, -1.0, 1.0);
}

void VoicePool::setSustainPedal (bool down) noexcept
{
    pedalDown = down;
    if (down)
        return;
    for (auto& v : voices)
        if (v.sustained)
        {
            v.sustained = false;
            v.release();
        }
}

int VoicePool::getNumActiveVoices() const noexcept
{
    return static_cast<int> (
        std::count_if (voices.begin(), voices.end(), [this] (const Voice& v) { return counts (v); }));
}

void VoicePool::aimGlides (const VoiceSettings& targets) noexcept
{
    const auto send = [this] (LinearGlide& glide, double value)
    {
        if (glidesSet)
            glide.aim (value, glideSamples);
        else
            glide.jump (value);
    };

    for (std::size_t o = 0; o < numOscillators; ++o)
    {
        const auto& t = targets.oscillators[o];
        const double values[numGlides] = { std::clamp (t.settings.level, 0.0, 1.0),
                                           std::clamp (t.settings.position, 0.0, 1.0),
                                           t.settings.semitones * 100.0 + t.settings.fineCents,
                                           t.settings.unisonDetuneCents,
                                           std::clamp (t.settings.stereoSpread, 0.0, 1.0),
                                           t.enabled ? 1.0 : 0.0 };
        for (std::size_t i = 0; i < numGlides; ++i)
            send (glides[o][i], values[i]);
        if (! glidesSet)
            shapes[o] = { {}, { t.table, t.settings.unisonVoices }, 0 };
    }
    for (std::size_t i = 0; i < lfoOctaves.size(); ++i)
    {
        send (lfoOctaves[i], std::log2 (std::max (targets.lfos[i].rateHz, 1.0e-3)));
        send (lfoPhases[i], std::clamp (targets.lfos[i].phase, 0.0, 1.0));
        send (lfoDepths[i], std::clamp (targets.lfos[i].depth, 0.0, 1.0));
        if (! glidesSet)
            startedAs[i] = targets.lfos[i].start;
    }
    for (std::size_t s = 0; s < numModSources; ++s)
        for (std::size_t t = 0; t < numModTargets; ++t)
            send (amounts[s][t], targets.routes.amounts[s][t]);
    send (wheel, wheelTarget);
    send (pitch, targets.pitchSemitones);
    send (fineTune, targets.tuneCents);

    // Long bends take longer than a knob, so no sample steps further than maxBendStep.
    const auto semitones = bendTarget * std::max (targets.bendRangeSemitones, 0.0);
    if (glidesSet)
        bend.aim (
            semitones,
            std::max (glideSamples, static_cast<int> (std::ceil (std::abs (semitones - bend.value) / maxBendStep))));
    else
        bend.jump (semitones);
    glidesSet = true;
}

void VoicePool::readGlides (Chunk::End& out, const VoiceSettings& targets) const noexcept
{
    for (std::size_t o = 0; o < numOscillators; ++o)
    {
        const auto& g = glides[o];
        auto& s = out.oscillators[o];
        s = targets.oscillators[o].settings;
        s.level = g[level].value;
        s.position = g[position].value;
        s.semitones = 0;
        s.fineCents = g[tuneCents].value + 100.0 * bend.value;
        s.unisonDetuneCents = g[detuneCents].value;
        s.stereoSpread = g[spread].value;
        out.on[o] = g[on].value;
    }
    for (std::size_t s = 0; s < numModSources; ++s)
        for (std::size_t t = 0; t < numModTargets; ++t)
            out.routes.amounts[s][t] = amounts[s][t].value;
    out.wheel = wheel.value;
    out.pitch = pitch.value;
    out.fineTune = fineTune.value;
    out.freeLfos = freeLfos;
    for (std::size_t i = 0; i < numLfos; ++i)
    {
        out.lfoPhases[i] = lfoPhases[i].value;
        out.lfoDepths[i] = lfoDepths[i].value;
    }
}

WavetableOscillator::Fade VoicePool::nextShapes (std::size_t o, const VoiceSettings& targets, int n) noexcept
{
    auto& s = shapes[o];
    const auto& t = targets.oscillators[o];
    const WavetableOscillator::Shape wanted { t.table, t.settings.unisonVoices };
    const auto length = std::max (1, static_cast<int> (std::lround (sampleRate * fadeSeconds)));
    if (s.remaining == 0 && s.to != wanted)
        s = { s.to, wanted, length };
    if (s.remaining == 0)
        return { s.to, s.to };

    const auto progress = [&] { return 1.0 - static_cast<double> (s.remaining) / length; };
    WavetableOscillator::Fade fade { s.from, s.to, progress() };
    s.remaining = std::max (0, s.remaining - n);
    fade.end = progress();
    return fade;
}

void VoicePool::nextChunk (const VoiceSettings& targets, int n) noexcept
{
    current.numSamples = n;
    readGlides (current.from, targets);
    for (std::size_t o = 0; o < numOscillators; ++o)
        current.shapes[o] = nextShapes (o, targets, n);
    for (auto& oscillator : glides)
        for (auto& g : oscillator)
            g.advance (n);
    for (std::size_t i = 0; i < lfoOctaves.size(); ++i)
    {
        const auto before = std::exp2 (lfoOctaves[i].value);
        lfoOctaves[i].advance (n);
        current.lfoCycles[i] = 0.5 * (before + std::exp2 (lfoOctaves[i].value)) * n / sampleRate;
        lfoPhases[i].advance (n);
        lfoDepths[i].advance (n);
        freeLfos[i].advance (current.lfoCycles[i]);
        const auto start = targets.lfos[i].start;
        current.lfoJumped[i] = start != startedAs[i] || (start == LfoStart::free && freePlaced[i]) || redrawn[i];
    }
    for (auto& source : amounts)
        for (auto& g : source)
            g.advance (n);
    wheel.advance (n);
    bend.advance (n);
    pitch.advance (n);
    fineTune.advance (n);
    readGlides (current.to, targets);
    filterControl.plan (current.filter, n);

    current.routed = false;
    for (const auto* end : { &current.from, &current.to })
        for (const auto& source : end->routes.amounts)
            for (const auto amount : source)
                current.routed = current.routed || std::abs (amount) > 0.0;
}

void VoicePool::placeFreeLfo (std::size_t lfo, double cycles) noexcept
{
    if (std::isfinite (cycles) && freeLfos[lfo].place (cycles) > largestDrift)
        freePlaced[lfo] = true;
}

void VoicePool::startLfoJumps (Voice& v, const VoiceSettings& targets) const noexcept
{
    for (std::size_t i = 0; i < numLfos; ++i)
    {
        const auto& lfo = targets.lfos[i];
        const auto startOver = v.again && lfo.start == LfoStart::once;
        if (! current.lfoJumped[i] && ! startOver)
            continue;
        const auto offset = current.from.lfoPhases[i];
        const auto before = lfoValue (startedAs[i] == LfoStart::free ? freeBefore[i] : v.lfos[i], startedAs[i],
                                      lfo.shape, offset, curves[i]);
        if (startOver)
            v.lfos[i].start (lfoSeed (v.age + 1, i));
        const auto after = lfoValue (lfo.start == LfoStart::free ? current.from.freeLfos[i] : v.lfos[i], lfo.start,
                                     lfo.shape, offset, targets.curves[i]);
        v.lfoJumps[i].jump (v.lfoJumps[i].value + before - after);
        v.lfoJumps[i].aim (0.0, std::max (1, static_cast<int> (std::lround (sampleRate * fadeSeconds))));
    }
}

const VoicePool::Voice* VoicePool::newestVoice() const noexcept
{
    const Voice* newest = nullptr;
    for (const auto& v : voices)
        if (counts (v) && (newest == nullptr || v.age > newest->age))
            newest = &v;
    return newest;
}

void VoicePool::followDrive (const Voice* newest, int n) noexcept
{
    drive.routed = false;
    for (const auto* end : { &current.from, &current.to })
        for (const auto& source : end->routes.amounts)
            drive.routed = drive.routed || std::abs (source[static_cast<std::size_t> (ModTarget::drive)]) > 0.0;

    if (newest == nullptr)
    {
        drive.from = drive.to; // nothing drives it: it stays where the last note left it
        driveFollowing = false;
        return;
    }

    if (! driveFollowing)
        driveBlend.jump (0.0); // from silence there is nothing to blend from
    else if (newest->age != driveNote)
    {
        driveBlend.jump (drive.to - newest->driveStart);
        driveBlend.aim (0.0, std::max (1, static_cast<int> (std::lround (sampleRate * fadeSeconds))));
    }
    driveNote = newest->age;
    driveFollowing = true;

    drive.from = newest->driveStart + driveBlend.value;
    driveBlend.advance (n);
    drive.to = newest->offsets[static_cast<std::size_t> (ModTarget::drive)] + driveBlend.value;
}

double VoicePool::lfoDepth (const Voice& v, const Chunk::End& at, std::size_t lfo) noexcept
{
    const auto target = static_cast<ModTarget> (static_cast<std::size_t> (ModTarget::lfo1Depth) + lfo);
    return std::clamp (at.lfoDepths[lfo] + at.routes.at (ModSource::env2, target) * v.env2.value()
                           + at.routes.at (ModSource::env3, target) * v.env3.value()
                           + at.routes.at (ModSource::velocity, target) * v.velocity
                           + at.routes.at (ModSource::modWheel, target) * at.wheel,
                       0.0, 1.0);
}

VoicePool::ModOffsets VoicePool::offsetsOf (const Voice& v, const VoiceSettings& targets, const Chunk::End& at) noexcept
{
    const auto lfo = [&] (std::size_t i)
    {
        const auto& settings = targets.lfos[i];
        const auto& running = settings.start == LfoStart::free ? at.freeLfos[i] : v.lfos[i];
        return v.lfoFades[i] * lfoDepth (v, at, i)
            * (lfoValue (running, settings.start, settings.shape, at.lfoPhases[i], targets.curves[i])
               + v.lfoJumps[i].value);
    };
    const std::array<double, numModSources> sources { v.env2.value(), v.env3.value(), lfo (0),    lfo (1),
                                                      lfo (2),        lfo (3),        v.velocity, at.wheel };
    ModOffsets offsets {};
    for (std::size_t s = 0; s < numModSources; ++s)
        for (std::size_t t = 0; t < numModTargets; ++t)
            offsets[t] += at.routes.amounts[s][t] * sources[s];
    return offsets;
}

void VoicePool::process (const VoiceSettings& targets, float* left, float* right, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    aimGlides (targets);
    filterControl.aim (targets.filter);
    for (std::size_t i = 0; i < numLfos; ++i)
        redrawn[i] = targets.lfos[i].shape == LfoShape::drawn && ! (targets.curves[i] == curves[i]);
    current.amp = Adsr::coefficients (targets.amp, sampleRate);
    current.env2 = Adsr::coefficients (targets.env2, sampleRate);
    current.env3 = Adsr::coefficients (targets.env3, sampleRate);

    for (int start = 0; start < numSamples; start += maxChunk)
    {
        const auto n = std::min (maxChunk, numSamples - start);
        nextChunk (targets, n);
        const auto* newest = newestVoice(); // before rendering, which may end it
        for (auto& v : voices)
            if (v.isActive())
                renderVoice (v, targets, left + start, right + start);
        followDrive (newest, n);
        for (std::size_t i = 0; i < numLfos; ++i)
            startedAs[i] = targets.lfos[i].start;
        freeBefore = freeLfos;
        freePlaced = {};
        if (start == 0)
        {
            curves = targets.curves;
            redrawn = {};
        }
    }
}

double VoicePool::pitchCents (const Chunk::End& at, const ModOffsets& offsets) noexcept
{
    const auto semitones = at.pitch + offsets[static_cast<std::size_t> (ModTarget::pitch)];
    const auto cents = at.fineTune + offsets[static_cast<std::size_t> (ModTarget::fineTune)];
    return 100.0 * std::clamp (semitones, -maxPitchSemitones, maxPitchSemitones)
        + std::clamp (cents, -maxTuneCents, maxTuneCents);
}

void VoicePool::renderOscillators (Voice& v, const ModOffsets& from, const ModOffsets& to, float* left,
                                   float* right) noexcept
{
    static constexpr std::array<ModTarget, 2> positions { ModTarget::osc1Position, ModTarget::osc2Position };
    static constexpr std::array<ModTarget, 2> levels { ModTarget::osc1Level, ModTarget::osc2Level };

    for (std::size_t o = 0; o < numOscillators; ++o)
    {
        const auto modulated = [&] (const Chunk::End& end, const ModOffsets& offsets)
        {
            auto s = end.oscillators[o];
            s.fineCents += pitchCents (end, offsets);
            s.position = std::clamp (s.position + offsets[static_cast<std::size_t> (positions[o])], 0.0, 1.0);
            s.level = std::clamp (s.level + offsets[static_cast<std::size_t> (levels[o])], 0.0, 1.0) * end.on[o];
            return s;
        };
        const auto a = modulated (current.from, from);
        const auto b = modulated (current.to, to);
        if (a.level > 0.0 || b.level > 0.0)
            v.oscillators[o].process (current.shapes[o], a, b, left, right, current.numSamples);
    }
}

void VoicePool::filterVoice (Voice& v, const ModOffsets& from, const ModOffsets& to, float* left, float* right) noexcept
{
    constexpr auto cutoff = static_cast<std::size_t> (ModTarget::cutoff);
    constexpr auto resonance = static_cast<std::size_t> (ModTarget::resonance);
    const auto& shared = current.filter;
    const auto moved = [] (const ModOffsets& m) { return std::abs (m[cutoff]) > 0.0 || std::abs (m[resonance]) > 0.0; };

    if ((shared.from == FilterMode::off && shared.to == FilterMode::off) || ! (moved (from) || moved (to)))
    {
        v.ownFilter = false;
        v.filter.process (left, right, current.numSamples, shared);
        return;
    }

    const auto start = v.ownFilter ? v.gains : filterControl.modulated (shared.start, from[cutoff], from[resonance]);
    v.gains = filterControl.modulated (shared.end, to[cutoff], to[resonance]);
    v.ownFilter = true;
    FilterControl::planVoice (voicePlan, shared, start, v.gains, current.numSamples);
    v.filter.process (left, right, current.numSamples, voicePlan);
}

void VoicePool::renderVoice (Voice& v, const VoiceSettings& targets, float* left, float* right) noexcept
{
    const auto numSamples = current.numSamples;
    if (v.fresh)
        for (std::size_t i = 0; i < numLfos; ++i)
            v.lfoFades[i] = targets.lfos[i].fadeSeconds > 0.0 ? 0.0 : 1.0;
    else
        startLfoJumps (v, targets);
    const auto from = v.fresh && current.routed ? offsetsOf (v, targets, current.from) : v.offsets;
    v.env2.advance (current.env2, numSamples);
    v.env3.advance (current.env3, numSamples);
    for (std::size_t i = 0; i < v.lfos.size(); ++i)
    {
        v.lfos[i].advance (current.lfoCycles[i]);
        v.lfoJumps[i].advance (numSamples);
        // A shorter fade only rises faster, so turning the knob mid-note does not jump.
        const auto fade = std::max (targets.lfos[i].fadeSeconds, 0.001);
        v.lfoFades[i] = std::min (1.0, v.lfoFades[i] + numSamples / (fade * sampleRate));
    }
    const auto to = current.routed ? offsetsOf (v, targets, current.to) : ModOffsets {};
    v.driveStart = from[static_cast<std::size_t> (ModTarget::drive)];
    v.offsets = to;
    v.fresh = false;
    v.again = false;

    std::array<float, maxChunk> l {}, r {};
    renderOscillators (v, from, to, l.data(), r.data()); // the prototype's order: oscillators, filter, amp
    filterVoice (v, from, to, l.data(), r.data());

    float sum = 0.0f;
    for (std::size_t i = 0; i < static_cast<std::size_t> (numSamples); ++i)
    {
        const auto gain = v.amp.next (current.amp) * v.velocityGain * v.fade;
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
        v.filter.reset();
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
        v.sustained = false;
        v.stolen = false;
    }
}

double VoicePool::noteToHertz (int midiNote) noexcept
{
    return 440.0 * std::exp2 ((midiNote - 69) / 12.0);
}

} // namespace synombie::dsp
