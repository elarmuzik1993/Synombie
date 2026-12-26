// The engine's AudioProcessor as a host drives it: parameters, state, bus layouts, MIDI,
// lifecycle, block sizes, sample rates and real-time safety.
#include "support/AllocationTracker.h"
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/schema/DisplayNames.h"
#include "synombie/schema/Schema.h"
#include "synombie/schema/ValueText.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstring>
#include <new>
#include <vector>

using synombie::engine::SynthProcessor;
namespace params = synombie::engine::params;
using namespace synombie::test;

namespace
{
// One note of the default patch at full velocity, once its envelope holds at full level: osc1's
// level (the prototype's velocity gain is 0.3 + 0.7 velocity, 1 here).
constexpr float noteLevel = 0.7f;

juce::RangedAudioParameter& parameter (SynthProcessor& p, std::string_view id)
{
    auto* param = p.getState().getParameter (params::idFor (id).getParamID());
    REQUIRE (param != nullptr);
    return *param;
}

juce::RangedAudioParameter& volumeParameter (SynthProcessor& p)
{
    return parameter (p, synombie::schema::ids::masterVolumeDb);
}

void setParameter (SynthProcessor& p, std::string_view id, float value)
{
    auto& param = parameter (p, id);
    param.setValueNotifyingHost (param.convertTo0to1 (value));
}

void setVolumeDb (SynthProcessor& p, float db)
{
    setParameter (p, synombie::schema::ids::masterVolumeDb, db);
}

// No filter and a flat amp envelope with short ends, so a note's level is noteLevel from the
// first ms on and a note-off is silent within 2 ms.
void plainSound (SynthProcessor& p)
{
    setParameter (p, "filter.enabled", 0.0f);
    setParameter (p, "env1.attack_ms", 0.5f);
    setParameter (p, "env1.sustain", 1.0f);
    setParameter (p, "env1.release_ms", 1.0f);
}

float peak (const juce::AudioBuffer<float>& b, int channel, int start, int num)
{
    return b.getMagnitude (channel, start, num);
}

float decibelsToGain (float db)
{
    return std::pow (10.0f, db / 20.0f);
}

RenderSettings::MidiEvent noteOn (int sample, int note, float velocity = 1.0f)
{
    return { sample, juce::MidiMessage::noteOn (1, note, velocity) };
}

RenderSettings::MidiEvent noteOff (int sample, int note)
{
    return { sample, juce::MidiMessage::noteOff (1, note) };
}

// Same machine, same build: renders must match to the bit.
bool bitIdentical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;

    for (int ch = 0; ch < a.getNumChannels(); ++ch)
        if (std::memcmp (a.getReadPointer (ch), b.getReadPointer (ch),
                         sizeof (float) * static_cast<size_t> (a.getNumSamples()))
            != 0)
            return false;

    return true;
}

bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;
    return true;
}

int firstNonZeroSample (const juce::AudioBuffer<float>& b, int channel)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (channel, i)) > 0.0f)
            return i;
    return -1;
}
} // namespace

TEST_CASE ("it is an instrument", "[engine][midi]")
{
    SynthProcessor p;
    CHECK (p.acceptsMidi());
    CHECK_FALSE (p.producesMidi());
    CHECK (p.getTotalNumInputChannels() == 0);
    CHECK (p.getTotalNumOutputChannels() == 2);
    CHECK (p.getTailLengthSeconds() > 0.0);
}

TEST_CASE ("every schema row is a host parameter with its id, range and default (SCH-01)", "[engine][parameters]")
{
    SynthProcessor p;
    namespace schema = synombie::schema;

    CHECK (p.getParameters().size() == static_cast<int> (schema::parameters().size()));

    for (const auto& spec : schema::parameters())
    {
        INFO (std::string (spec.id));
        auto* param = p.getState().getParameter (params::idFor (spec.id).getParamID());
        REQUIRE (param != nullptr);

        // The text is the schema's and carries the unit; no separate label (no "8.00 kHz Hz").
        CHECK (param->getLabel().isEmpty());
        CHECK (param->getName (64).toStdString() == synombie::schema::fullName (spec));
        CHECK (param->getCurrentValueAsText().toStdString() == synombie::schema::formatValue (spec, spec.defaultValue));
        CHECK_THAT (param->convertFrom0to1 (param->getDefaultValue()),
                    Catch::Matchers::WithinRel (spec.defaultValue, 1e-6)
                        || Catch::Matchers::WithinAbs (spec.defaultValue, 1e-6));
        CHECK_THAT (param->convertFrom0to1 (0.0f), Catch::Matchers::WithinAbs (spec.minimum, 1e-4));
        CHECK_THAT (param->convertFrom0to1 (1.0f), Catch::Matchers::WithinAbs (spec.maximum, 1e-4));

        // The host's 0..1 is the schema's: log for frequencies and times. Points off the half
        // steps of every int and enum, where float and double may round apart.
        for (const auto n : { 0.27, 0.61, 0.93 })
            CHECK_THAT (param->convertFrom0to1 (static_cast<float> (n)),
                        Catch::Matchers::WithinRel (spec.fromNormalised (n), 1e-4)
                            || Catch::Matchers::WithinAbs (spec.fromNormalised (n), 1e-4));
    }
}

TEST_CASE ("hosts show and read the schema's text", "[engine][parameters]")
{
    SynthProcessor p;
    auto* cutoff = p.getState().getParameter ("filter.cutoff_hz");
    REQUIRE (cutoff != nullptr);

    CHECK (cutoff->getText (cutoff->getDefaultValue(), 32) == "8.00 kHz");
    CHECK_THAT (cutoff->convertFrom0to1 (cutoff->getValueForText ("2.1k")),
                Catch::Matchers::WithinRel (2100.0f, 1e-4f));
    CHECK_THAT (cutoff->convertFrom0to1 (cutoff->getValueForText ("bright")),
                Catch::Matchers::WithinRel (8000.0f, 1e-4f));

    auto* type = p.getState().getParameter ("filter.type");
    CHECK (type->getText (type->getDefaultValue(), 32) == "Low-pass 24 dB");
    CHECK (p.getState().getParameter ("osc1.enabled")->getCurrentValueAsText() == "on");
}

TEST_CASE ("host parameters are grouped by the id's group, in table order", "[engine][parameters]")
{
    SynthProcessor p;
    const auto groups = p.getParameterTree().getSubgroups (false);

    REQUIRE (groups.size() == 10);
    CHECK (groups.getFirst()->getID() == "osc1");
    CHECK (groups.getLast()->getID() == "master");
    CHECK (p.getParameterTree().getParameters (true).getFirst()->getName (64) == "Osc 1 On");
    CHECK (groups.getFirst()->getName() == "Osc 1");
}

TEST_CASE ("state round-trips through get/setStateInformation", "[engine][state]")
{
    SynthProcessor source;
    setVolumeDb (source, -18.0f);

    juce::MemoryBlock saved;
    source.getStateInformation (saved);
    REQUIRE (saved.getSize() > 0);

    SynthProcessor restored;
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK_THAT (volumeParameter (restored).convertFrom0to1 (volumeParameter (restored).getValue()),
                Catch::Matchers::WithinAbs (-18.0, 0.01));

    SECTION ("garbage state is ignored")
    {
        const char junk[] = "not a plugin state";
        restored.setStateInformation (junk, static_cast<int> (sizeof (junk)));
        CHECK_THAT (volumeParameter (restored).convertFrom0to1 (volumeParameter (restored).getValue()),
                    Catch::Matchers::WithinAbs (-18.0, 0.01));
    }
}

TEST_CASE ("bus layouts: mono or stereo out, no input", "[engine][layout]")
{
    SynthProcessor p;
    using Set = juce::AudioChannelSet;

    auto layout = [] (Set out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.outputBuses.add (out);
        return l;
    };

    CHECK (p.checkBusesLayoutSupported (layout (Set::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::create5point1())));

    SECTION ("mono rendering works after a layout change")
    {
        REQUIRE (p.setBusesLayout (layout (Set::mono())));
        setVolumeDb (p, 0.0f);
        plainSound (p);

        RenderSettings settings;
        settings.midi = { noteOn (0, 69) };

        const auto result = renderOffline (p, silence (4800), settings);
        REQUIRE (result.output.getNumChannels() == 1);
        // A centred voice is the same on both sides, so their -6 dB sum is its level.
        CHECK_THAT (peak (result.output, 0, 2400, 2400), Catch::Matchers::WithinRel (noteLevel, 2e-3f));
    }
}

TEST_CASE ("silence without notes", "[engine][midi]")
{
    SynthProcessor p;
    const auto result = renderOffline (p, silence (4800));
    CHECK (result.output.getMagnitude (0, result.output.getNumSamples()) <= 0.0f);
}

TEST_CASE ("notes start on their exact sample and stop after note-off", "[engine][midi]")
{
    SynthProcessor p;
    setVolumeDb (p, 0.0f);
    plainSound (p);

    RenderSettings settings;
    settings.blockSizes = { 256 };
    settings.midi = { noteOn (1000, 60), noteOff (12000, 60) };

    const auto result = renderOffline (p, silence (24000), settings);
    // The note starts at sample 1000 with its envelope at 0, so 1001 is its first non-zero sample.
    CHECK (firstNonZeroSample (result.output, 0) == 1001);
    CHECK (peak (result.output, 0, 2000, 8000) > 0.9f * noteLevel);
    CHECK (peak (result.output, 0, 13000, 11000) <= 0.0f);
    // Both channels carry the same signal.
    CHECK (std::memcmp (result.output.getReadPointer (0), result.output.getReadPointer (1), sizeof (float) * 24000)
           == 0);
}

TEST_CASE ("processBlock is real-time safe and correct for any block size", "[engine][realtime]")
{
    const auto blockSize = GENERATE (1, 7, 64, 333, 512, 4096);
    CAPTURE (blockSize);

    SynthProcessor p;
    setVolumeDb (p, -6.0f);
    plainSound (p);

    RenderSettings settings;
    settings.blockSizes = { blockSize };
    settings.midi = { noteOn (0, 69), noteOn (10, 64, 0.5f), noteOff (6000, 64) };

    const auto result = renderOffline (p, silence (48000 / 4), settings);

    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (allFinite (result.output));
    CHECK_THAT (peak (result.output, 0, 7200, 4800),
                Catch::Matchers::WithinRel (noteLevel * decibelsToGain (-6.0f), 2e-3f));
}

TEST_CASE ("parameter automation and dense MIDI do not allocate on the audio thread", "[engine][realtime]")
{
    SynthProcessor p;

    RenderSettings settings;
    settings.blockSizes = { 128 };
    settings.beforeBlock = [&p] (int firstSample) { setVolumeDb (p, (firstSample / 128) % 2 == 0 ? -24.0f : 6.0f); };

    for (int i = 0; i < 200; ++i)
        settings.midi.push_back (i % 2 == 0 ? noteOn (i * 20, 40 + i % 40) : noteOff (i * 20, 40 + (i - 1) % 40));

    const auto result = renderOffline (p, silence (48000 / 10), settings);
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (allFinite (result.output));
}

TEST_CASE ("a long SysEx message is passed over without copying it (R01)", "[engine][realtime]")
{
    // JUCE copies a message of more than 8 bytes with malloc, which only the rtsan and tsan builds see.
    const std::vector<juce::uint8> dump (4096, 0x42);
    const auto play = [&] (bool withSysEx)
    {
        SynthProcessor p;
        RenderSettings settings;
        settings.midi = { noteOn (0, 60) };
        if (withSysEx)
            settings.midi.push_back (
                { 700, juce::MidiMessage::createSysExMessage (dump.data(), static_cast<int> (dump.size())) });
        const auto result = renderOffline (p, silence (4800), settings);
        CHECK (result.allocationsInProcessBlock == 0);
        return result.output;
    };
    CHECK (play (true).getMagnitude (0, 4800) > 0.1f);
}

TEST_CASE ("sample-rate changes re-prepare cleanly", "[engine][lifecycle]")
{
    SynthProcessor p;
    setVolumeDb (p, -6.0f);
    plainSound (p);

    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0, 22050.0 })
    {
        CAPTURE (rate);
        RenderSettings settings;
        settings.sampleRate = rate;
        settings.midi = { noteOn (0, 57) };

        const auto length = static_cast<int> (rate / 10);
        const auto result = renderOffline (p, silence (length), settings);
        CHECK (result.allocationsInProcessBlock == 0);
        CHECK_THAT (peak (result.output, 0, length / 2, length / 2),
                    Catch::Matchers::WithinRel (noteLevel * decibelsToGain (-6.0f), 3e-3f));
    }
}

TEST_CASE ("reset() and re-prepare give the same output as a fresh instance", "[engine][lifecycle]")
{
    RenderSettings settings;
    settings.midi = { noteOn (0, 60), noteOn (100, 67), noteOff (5000, 60) };

    SynthProcessor fresh;
    setVolumeDb (fresh, -3.0f);
    const auto expected = renderOffline (fresh, silence (8192), settings).output;

    SynthProcessor reused;
    setVolumeDb (reused, 3.0f);
    RenderSettings held;
    held.midi = { noteOn (0, 48) }; // left sounding: reset must silence it
    (void) renderOffline (reused, silence (8192), held);
    setVolumeDb (reused, -3.0f);
    reused.reset();
    const auto actual = renderOffline (reused, silence (8192), settings).output;

    REQUIRE (bitIdentical (actual, expected));
}

TEST_CASE ("rendering is deterministic", "[engine][determinism]")
{
    auto render = []
    {
        SynthProcessor p;
        RenderSettings settings;
        settings.blockSizes = { 256, 1, 97 };
        settings.midi = { noteOn (0, 60), noteOn (3000, 64), noteOff (9000, 60) };
        settings.beforeBlock = [&p] (int firstSample)
        {
            if (firstSample >= 4000)
                setVolumeDb (p, -9.0f);
        };
        return renderOffline (p, silence (16384), settings).output;
    };

    REQUIRE (bitIdentical (render(), render()));
}

TEST_CASE ("the allocation counter sees allocations", "[engine][realtime]")
{
    // Guards the real-time tests above: a counter that saw nothing would pass them vacuously.
    // Every result escapes through a volatile pointer: compilers may remove an allocation
    // whose result is never observed, and Apple Clang does.
    SECTION ("an explicit operator new call")
    {
        ScopedAllocationCounter allocations;
        void* volatile p = ::operator new (64);
        ::operator delete (p);
        CHECK (allocations.count() == 1);
        CHECK (allocations.frees() == 1);
    }

    SECTION ("a new-expression")
    {
        ScopedAllocationCounter allocations;
        int* volatile p = new int (42);
        delete p;
        CHECK (allocations.count() == 1);
    }

    SECTION ("a standard container")
    {
        ScopedAllocationCounter allocations;
        std::vector<float>* volatile v = new std::vector<float> (128);
        delete v;
        CHECK (allocations.count() == 2); // the vector object, then its storage
        CHECK (allocations.frees() == 2);
    }

    SECTION ("an over-aligned new-expression")
    {
        struct alignas (64) Block
        {
            float samples[16];
        };
        ScopedAllocationCounter allocations;
        Block* volatile p = new Block {};
        delete p;
        CHECK (allocations.count() == 1);
        CHECK (allocations.frees() == 1);
    }

    SECTION ("the nothrow forms, which std::stable_sort uses")
    {
        // Under AddressSanitizer this also fails if new and delete come from different allocators.
        ScopedAllocationCounter allocations;
        void* volatile one = ::operator new (64, std::nothrow);
        ::operator delete (one);
        void* volatile many = ::operator new[] (64, std::nothrow);
        ::operator delete[] (many);
        void* volatile aligned = ::operator new (64, std::align_val_t { 64 }, std::nothrow);
        ::operator delete (aligned, std::align_val_t { 64 });
        void* volatile alignedMany = ::operator new[] (64, std::align_val_t { 64 }, std::nothrow);
        ::operator delete[] (alignedMany, std::align_val_t { 64 });
        CHECK (allocations.count() == 4);
        CHECK (allocations.frees() == 4);
    }

    SECTION ("a free on its own, as when the last shared_ptr to a structure goes away (R01, R08)")
    {
        auto* p = new int (7);
        int* volatile q = p;
        ScopedAllocationCounter allocations;
        delete q;
        CHECK (allocations.count() == 0);
        CHECK (allocations.frees() == 1);
    }
}

TEST_CASE ("the pitch wheel and the sustain pedal reach the voices (ENG-10, ENG-11)", "[engine][bend][sustain]")
{
    const auto play = [] (std::vector<RenderSettings::MidiEvent> midi)
    {
        SynthProcessor p;
        const auto set = p.getPatchBinding().edit (
            [] (synombie::patch::Patch& patch)
            {
                return patch.setParams (std::vector<synombie::patch::ParamEdit> {
                    { "osc1.wavetable", "sine" }, { "filter.enabled", false }, { "env1.release_ms", 5 } });
            });
        REQUIRE (set.ok());
        RenderSettings settings;
        settings.blockSizes = { 128 };
        settings.midi = std::move (midi);
        const auto result = renderOffline (p, silence (48000), settings);
        CHECK (result.allocationsInProcessBlock == 0);
        return result.output;
    };
    const auto crossings = [] (const juce::AudioBuffer<float>& x)
    {
        int count = 0;
        for (int i = 24001; i < 48000; ++i)
            count += x.getSample (0, i - 1) < 0.0f && x.getSample (0, i) >= 0.0f ? 1 : 0;
        return count * 2; // half a second
    };
    const auto wheel = [] (int value) { return juce::MidiMessage::pitchWheel (1, value); };
    const auto on = juce::MidiMessage::noteOn (1, 69, 1.0f), off = juce::MidiMessage::noteOff (1, 69);

    CHECK (std::abs (crossings (play ({ { 0, on } })) - 440) <= 2);
    CHECK (std::abs (crossings (play ({ { 0, on }, { 4800, wheel (16383) } })) - 494) <= 2); // two semitones up
    CHECK (std::abs (crossings (play ({ { 0, on }, { 4800, wheel (0) } })) - 392) <= 2);
    CHECK (std::abs (crossings (play ({ { 0, on }, { 4800, wheel (0) }, { 9600, wheel (8192) } })) - 440) <= 2);

    const auto pedal = [] (int value) { return juce::MidiMessage::controllerEvent (1, 64, value); };
    const auto level = [] (const juce::AudioBuffer<float>& x, int from) { return x.getMagnitude (0, from, 4800); };
    const auto held = play ({ { 0, pedal (64) }, { 100, on }, { 4800, off }, { 24000, pedal (63) } });
    CHECK (level (held, 16000) > 0.1f);
    CHECK (level (held, 40000) < 1.0e-4f);
}
