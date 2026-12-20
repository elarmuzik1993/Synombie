// Offline-render regression: fixed notes and automation through the engine, compared with a
// reference render committed under tests/fixtures/.
//
// Regenerate the reference after an intended change to the sound:
//   SYNOMBIE_UPDATE_FIXTURES=1 ctest --preset release -R regression
// then listen to it, and commit it with the change that caused it.
#include "support/OfflineRenderer.h"
#include "support/WavFile.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>

using synombie::engine::SynthProcessor;
namespace params = synombie::engine::params;
using namespace synombie::test;

namespace
{
// Bit-exact across machines is not a goal: maths libraries and compilers differ in the last bits.
constexpr float tolerance = 1.0e-5f;

constexpr double sampleRate = 48000.0;

juce::AudioBuffer<float> renderReferenceScenario()
{
    SynthProcessor p;
    auto set = [&p] (std::string_view id, float value)
    {
        auto* param = p.getState().getParameter (params::idFor (id).getParamID());
        REQUIRE (param != nullptr);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    // A 3-voice saw unison with a short release: band-limited copies, detune, spread, envelope.
    set ("osc1.wavetable", 2.0f); // saw
    set ("osc1.unison_voices", 3.0f);
    set ("env1.release_ms", 80.0f);
    auto* volume = p.getState().getParameter (params::idFor (synombie::schema::ids::masterVolumeDb).getParamID());

    RenderSettings settings;
    settings.sampleRate = sampleRate;
    settings.blockSizes = { 512, 1, 333, 64 };
    settings.beforeBlock = [volume] (int firstSample)
    {
        const auto db = firstSample < 12000 ? -6.0f : firstSample < 30000 ? -18.0f : 0.0f;
        volume->setValueNotifyingHost (volume->convertTo0to1 (db));
    };

    // A C major chord, a top note joining, then releases in two steps.
    using Event = RenderSettings::MidiEvent;
    settings.midi = {
        Event { 0, juce::MidiMessage::noteOn (1, 60, 1.0f) }, Event { 0, juce::MidiMessage::noteOn (1, 64, 0.8f) },
        Event { 0, juce::MidiMessage::noteOn (1, 67, 0.6f) }, Event { 12000, juce::MidiMessage::noteOn (1, 72, 0.9f) },
        Event { 30000, juce::MidiMessage::noteOff (1, 60) },  Event { 30000, juce::MidiMessage::noteOff (1, 64) },
        Event { 40000, juce::MidiMessage::allNotesOff (1) }
    };

    auto result = renderOffline (p, silence (static_cast<int> (sampleRate)), settings);
    REQUIRE (result.allocationsInProcessBlock == 0);
    return std::move (result.output);
}
} // namespace

TEST_CASE ("regression: chord and automation render matches the reference", "[audio][regression]")
{
    const auto reference = juce::File (SYNOMBIE_FIXTURE_DIR).getChildFile ("synth_notes_48k.wav");
    const auto rendered = renderReferenceScenario();

    // JUCE's getter, not std::getenv: MSVC deprecates getenv (C4996), an error under /WX.
    if (juce::SystemStats::getEnvironmentVariable ("SYNOMBIE_UPDATE_FIXTURES", {}).isNotEmpty())
    {
        REQUIRE (writeWav (reference, rendered, sampleRate));
        WARN ("Reference rewritten: " << reference.getFullPathName());
        return;
    }

    const auto expected = readWav (reference);
    REQUIRE (expected.has_value());
    REQUIRE (expected->getNumChannels() == rendered.getNumChannels());
    REQUIRE (expected->getNumSamples() == rendered.getNumSamples());

    float maxError = 0.0f;
    int worstSample = 0, worstChannel = 0;

    for (int ch = 0; ch < rendered.getNumChannels(); ++ch)
        for (int i = 0; i < rendered.getNumSamples(); ++i)
            if (const auto e = std::abs (rendered.getSample (ch, i) - expected->getSample (ch, i)); e > maxError)
                maxError = e, worstSample = i, worstChannel = ch;

    INFO ("worst error " << maxError << " at channel " << worstChannel << ", sample " << worstSample);
    CHECK (maxError <= tolerance);
}
