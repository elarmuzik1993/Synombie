// The engine's AudioProcessor as a host drives it: parameters, state, bus layouts, lifecycle,
// block sizes, sample rates and real-time safety.
#include "support/AllocationTracker.h"
#include "support/OfflineRenderer.h"
#include "support/Signals.h"
#include "synombie/engine/GainProcessor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <cstring>
#include <vector>

using synombie::engine::GainProcessor;
namespace params = synombie::engine::params;
using namespace synombie::test;

namespace
{
juce::RangedAudioParameter& gainParameter (GainProcessor& p)
{
    auto* param = p.getState().getParameter (params::gain.getParamID());
    REQUIRE (param != nullptr);
    return *param;
}

void setGainDb (GainProcessor& p, float db)
{
    auto& param = gainParameter (p);
    param.setValueNotifyingHost (param.convertTo0to1 (db));
}

float peak (const juce::AudioBuffer<float>& b, int channel, int start, int num)
{
    return b.getMagnitude (channel, start, num);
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
} // namespace

TEST_CASE ("gain parameter has the documented range and default", "[engine][parameters]")
{
    GainProcessor p;
    auto& param = gainParameter (p);

    CHECK (param.getParameterID() == "gain");
    CHECK_THAT (param.convertFrom0to1 (param.getDefaultValue()),
                Catch::Matchers::WithinAbs (params::gainDefaultDb, 1e-4));
    CHECK_THAT (param.convertFrom0to1 (0.0f), Catch::Matchers::WithinAbs (params::gainMinDb, 1e-4));
    CHECK_THAT (param.convertFrom0to1 (1.0f), Catch::Matchers::WithinAbs (params::gainMaxDb, 1e-4));
}

TEST_CASE ("state round-trips through get/setStateInformation", "[engine][state]")
{
    GainProcessor source;
    setGainDb (source, -18.0f);

    juce::MemoryBlock saved;
    source.getStateInformation (saved);
    REQUIRE (saved.getSize() > 0);

    GainProcessor restored;
    restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
    CHECK_THAT (gainParameter (restored).convertFrom0to1 (gainParameter (restored).getValue()),
                Catch::Matchers::WithinAbs (-18.0, 0.01));

    SECTION ("garbage state is ignored")
    {
        const char junk[] = "not a plugin state";
        restored.setStateInformation (junk, static_cast<int> (sizeof (junk)));
        CHECK_THAT (gainParameter (restored).convertFrom0to1 (gainParameter (restored).getValue()),
                    Catch::Matchers::WithinAbs (-18.0, 0.01));
    }
}

TEST_CASE ("bus layouts: mono and stereo in = out only", "[engine][layout]")
{
    GainProcessor p;
    using Set = juce::AudioChannelSet;

    auto layout = [] (Set in, Set out)
    {
        juce::AudioProcessor::BusesLayout l;
        l.inputBuses.add (in);
        l.outputBuses.add (out);
        return l;
    };

    CHECK (p.checkBusesLayoutSupported (layout (Set::mono(), Set::mono())));
    CHECK (p.checkBusesLayoutSupported (layout (Set::stereo(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::mono(), Set::stereo())));
    CHECK_FALSE (p.checkBusesLayoutSupported (layout (Set::create5point1(), Set::create5point1())));

    SECTION ("mono processing works after a layout change")
    {
        REQUIRE (p.setBusesLayout (layout (Set::mono(), Set::mono())));
        setGainDb (p, -6.0f);

        const auto input = makeTestSignal (4096, 48000.0);
        juce::AudioBuffer<float> mono (1, input.getNumSamples());
        mono.copyFrom (0, 0, input, 0, 0, input.getNumSamples());

        const auto result = renderOffline (p, mono);
        REQUIRE (result.output.getNumChannels() == 1);
        CHECK_THAT (peak (result.output, 0, 2048, 2048), Catch::Matchers::WithinRel (0.5 * 0.501187, 1e-3));
    }
}

TEST_CASE ("processBlock is real-time safe and correct for any block size", "[engine][realtime]")
{
    const auto blockSize = GENERATE (1, 7, 64, 333, 512, 4096);
    CAPTURE (blockSize);

    GainProcessor p;
    setGainDb (p, -6.0f);

    RenderSettings settings;
    settings.blockSizes = { blockSize };

    const auto input = makeTestSignal (48000 / 4, 48000.0);
    const auto result = renderOffline (p, input, settings);

    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (allFinite (result.output));
    CHECK_THAT (peak (result.output, 0, 4800, 4800), Catch::Matchers::WithinRel (0.5 * 0.501187, 1e-3));
}

TEST_CASE ("parameter automation does not allocate on the audio thread", "[engine][realtime]")
{
    GainProcessor p;

    RenderSettings settings;
    settings.blockSizes = { 128 };
    settings.beforeBlock = [&p] (int firstSample) { setGainDb (p, (firstSample / 128) % 2 == 0 ? -24.0f : 6.0f); };

    const auto result = renderOffline (p, makeTestSignal (48000 / 10, 48000.0), settings);
    CHECK (result.allocationsInProcessBlock == 0);
    CHECK (allFinite (result.output));
}

TEST_CASE ("sample-rate changes re-prepare cleanly", "[engine][lifecycle]")
{
    GainProcessor p;
    setGainDb (p, -6.0f);

    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0, 22050.0 })
    {
        CAPTURE (rate);
        RenderSettings settings;
        settings.sampleRate = rate;

        const auto result = renderOffline (p, makeTestSignal (static_cast<int> (rate / 10), rate), settings);
        CHECK (result.allocationsInProcessBlock == 0);
        // A fresh prepare starts at the target: no ramp from a previous run's gain.
        CHECK_THAT (peak (result.output, 0, 0, static_cast<int> (rate / 10)),
                    Catch::Matchers::WithinRel (0.5 * 0.501187, 2e-3));
    }
}

TEST_CASE ("reset() and re-prepare give the same output as a fresh instance", "[engine][lifecycle]")
{
    const auto input = makeTestSignal (8192, 48000.0);

    GainProcessor fresh;
    setGainDb (fresh, -3.0f);
    const auto expected = renderOffline (fresh, input).output;

    GainProcessor reused;
    setGainDb (reused, 9.0f);
    (void) renderOffline (reused, input);
    setGainDb (reused, -3.0f);
    reused.reset();
    const auto actual = renderOffline (reused, input).output;

    REQUIRE (bitIdentical (actual, expected));
}

TEST_CASE ("rendering is deterministic", "[engine][determinism]")
{
    const auto input = makeTestSignal (16384, 48000.0);

    auto render = [&input]
    {
        GainProcessor p;
        RenderSettings settings;
        settings.blockSizes = { 256, 1, 97 };
        settings.beforeBlock = [&p] (int firstSample)
        {
            if (firstSample >= 4000)
                setGainDb (p, -9.0f);
        };
        return renderOffline (p, input, settings).output;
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
    }
}
