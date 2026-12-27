// Random patches, anywhere the schema lets an agent go (AUDIO-THREAD.md R96): whatever it writes, the
// output is finite (R36) and the audio thread allocates nothing. What the heaviest patch costs is in
// PerformanceTests.cpp (R35).
#include "support/OfflineRenderer.h"
#include "synombie/engine/SynthProcessor.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace synombie;
using namespace synombie::test;

namespace
{
#if defined(NDEBUG) && ! defined(SYNOMBIE_SANITIZED)
constexpr unsigned patches = 200;
#else
constexpr unsigned patches = 24; // these builds run many times slower
#endif

/** 0 to 1 from the generator's own bits: the standard's distributions differ between platforms. */
double unit (std::mt19937& random)
{
    return static_cast<double> (random()) / 4294967295.0;
}

/** Every route there may be: an LFO cannot move an LFO's depth (ENG-23). */
std::vector<std::pair<std::string, std::string>> everyRoute()
{
    std::vector<std::pair<std::string, std::string>> all;
    for (const auto source : schema::modSources())
        for (const auto& target : schema::parameters())
            if (target.modulatable && ! (source.starts_with ("lfo") && target.group().starts_with ("lfo")))
                all.emplace_back (source, target.id);
    return all;
}

/** Every knob somewhere in its range, a third of them at an end, a drawn shape on one LFO, and as many routes as the
   matrix holds, half of them at full amount. Adds the routes it made to `seen`. */
void scramble (engine::SynthProcessor& p, std::mt19937& random, std::set<std::pair<std::string, std::string>>& seen)
{
    for (const auto& spec : schema::parameters())
    {
        const auto at = unit (random), where = unit (random);
        auto* knob = p.getState().getParameter (engine::params::idFor (spec.id).getParamID());
        REQUIRE (knob != nullptr);
        knob->setValueNotifyingHost (static_cast<float> (at < 1.0 / 6.0 ? 0.0 : at < 1.0 / 3.0 ? 1.0 : where));
    }

    auto& binding = p.getPatchBinding();
    std::vector<double> places { 0.0, 1.0 };
    for (auto more = random() % (schema::maxLfoPoints - 1); more > 0; --more)
        places.push_back (static_cast<double> (random() % 9) / 8.0); // some of them jumps
    std::sort (places.begin(), places.end());
    auto points = nlohmann::json::array();
    for (const auto x : places)
        points.push_back (nlohmann::json::array ({ x, 2.0 * unit (random) - 1.0, 2.0 * unit (random) - 1.0 }));
    const auto lfo = "lfo" + std::to_string (1 + random() % 4);
    REQUIRE (binding.edit ([&] (patch::Patch& model) { return model.setLfoPoints (lfo, points); }).ok());

    const auto old = binding.patch().state().mods;
    for (const auto& route : old)
        REQUIRE (binding.removeModulation (route.source, route.target).ok());

    auto all = everyRoute();
    for (int i = 0; i < schema::maxModRoutes; ++i)
    {
        const auto pick = static_cast<std::ptrdiff_t> (random() % all.size());
        const auto [source, target] = all[static_cast<std::size_t> (pick)];
        const auto sign = random() % 2 == 0 ? 1.0 : -1.0;
        REQUIRE (binding.addModulation (source, target, random() % 2 == 0 ? sign : sign * unit (random)).ok());
        seen.emplace (source, target);
        all.erase (all.begin() + pick);
    }
}
} // namespace

TEST_CASE ("random patches with every route stay finite and allocate nothing (R96)", "[audio][realtime][fuzz]")
{
    std::set<std::pair<std::string, std::string>> seen;
    for (unsigned seed = 1; seed <= patches; ++seed)
    {
        INFO ("seed " << seed);
        std::mt19937 random (seed);
        engine::SynthProcessor p;
        scramble (p, random, seen);

        // Ten notes, so voices are stolen, with the wheels and the pedal moving, and a jump to a second
        // random patch half way.
        const double rates[] { 44100.0, 48000.0, 96000.0 };
        RenderSettings settings;
        settings.sampleRate = rates[seed % 3];
        settings.blockSizes = { 128, 17, 512 };
        constexpr int length = 16384;
        for (int n = 0; n < 10; ++n)
            settings.midi.push_back (
                { n * 700, juce::MidiMessage::noteOn (1, static_cast<int> (random() % 128), 1.0f) });
        for (int n = 0; n < 8; ++n)
        {
            const auto value = static_cast<int> (random() % 128);
            settings.midi.push_back ({ n * 2000, juce::MidiMessage::controllerEvent (1, 1, value) });
            settings.midi.push_back ({ n * 2000 + 500, juce::MidiMessage::pitchWheel (1, value * 129) });
            settings.midi.push_back ({ n * 2000 + 900, juce::MidiMessage::controllerEvent (1, 64, value) });
        }
        settings.beforeBlock = [&, jumped = false] (int firstSample) mutable
        {
            if (! std::exchange (jumped, jumped || firstSample >= length / 2) && firstSample >= length / 2)
                scramble (p, random, seen);
        };

        const auto result = renderOffline (p, silence (length), settings);
        CHECK (result.allocationsInProcessBlock == 0);
        int broken = 0;
        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < length; ++i)
                broken += std::isfinite (result.output.getSample (channel, i)) ? 0 : 1;
        CHECK (broken == 0);
    }
    CHECK (seen.size() == everyRoute().size()); // all of them came up
}
