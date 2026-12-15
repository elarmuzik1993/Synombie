// Offline-render regression: a fixed signal and automation through the engine, compared with a
// reference render committed under tests/fixtures/.
//
// Regenerate the reference after an intended change to the sound:
//   SYNOMBIE_UPDATE_FIXTURES=1 ctest --preset release -R regression
// then listen to it, and commit it with the change that caused it.
#include "support/OfflineRenderer.h"
#include "support/Signals.h"
#include "support/WavFile.h"
#include "synombie/engine/GainProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>

using synombie::engine::GainProcessor;
namespace params = synombie::engine::params;
using namespace synombie::test;

namespace
{
// Bit-exact across machines is not a goal: maths libraries and compilers differ in the last bits.
constexpr float tolerance = 1.0e-5f;

constexpr double sampleRate = 48000.0;

juce::AudioBuffer<float> renderReferenceScenario()
{
    GainProcessor p;
    auto* gain = p.getState().getParameter (params::gain.getParamID());

    RenderSettings settings;
    settings.sampleRate = sampleRate;
    settings.blockSizes = { 512, 1, 333, 64 };
    settings.beforeBlock = [gain] (int firstSample)
    {
        const auto db = firstSample < 12000 ? 0.0f : firstSample < 30000 ? -12.0f : 6.0f;
        gain->setValueNotifyingHost (gain->convertTo0to1 (db));
    };

    auto result = renderOffline (p, makeTestSignal (static_cast<int> (sampleRate), sampleRate), settings);
    REQUIRE (result.allocationsInProcessBlock == 0);
    return std::move (result.output);
}
} // namespace

TEST_CASE ("regression: gain automation render matches the reference", "[audio][regression]")
{
    const auto reference = juce::File (SYNOMBIE_FIXTURE_DIR).getChildFile ("gain_automation_48k.wav");
    const auto rendered = renderReferenceScenario();

    if (std::getenv ("SYNOMBIE_UPDATE_FIXTURES") != nullptr)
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
