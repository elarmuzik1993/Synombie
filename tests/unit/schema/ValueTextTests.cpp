// Values as people read and type them: on the knob page, in hosts, and later in diffs (TDD
// "Parameter record": the unit is shown on the knob and in diffs).
#include "synombie/schema/Schema.h"
#include "synombie/schema/ValueText.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <optional>

using namespace synombie::schema;
using Catch::Matchers::WithinRel;

namespace
{
const ParamSpec& row (std::string_view id)
{
    const auto* p = find (id);
    REQUIRE (p != nullptr);
    return *p;
}
} // namespace

TEST_CASE ("values show 3 significant digits and their unit", "[schema][text]")
{
    CHECK (formatValue (row ("filter.cutoff_hz"), 7999.99951) == "8.00 kHz");
    CHECK (formatValue (row ("filter.cutoff_hz"), 440.0) == "440 Hz");
    CHECK (formatValue (row ("filter.cutoff_hz"), 20.0) == "20.0 Hz");
    CHECK (formatValue (row ("filter.cutoff_hz"), 20000.0) == "20.0 kHz");
    CHECK (formatValue (row ("lfo1.rate_hz"), 0.9999999) == "1.00 Hz");
    CHECK (formatValue (row ("lfo1.rate_hz"), 0.01) == "0.0100 Hz");

    CHECK (formatValue (row ("env1.attack_ms"), 5.0) == "5.00 ms");
    CHECK (formatValue (row ("env1.attack_ms"), 0.5) == "0.500 ms");
    CHECK (formatValue (row ("env1.decay_ms"), 299.99994) == "300 ms");
    CHECK (formatValue (row ("env1.release_ms"), 1200.0) == "1.20 s");
    CHECK (formatValue (row ("env1.release_ms"), 20000.0) == "20.0 s");

    CHECK (formatValue (row ("master.volume_db"), -6.0000005) == "-6.0 dB");
    CHECK (formatValue (row ("master.volume_db"), 0.0) == "0.0 dB");
    CHECK (formatValue (row ("master.volume_db"), -0.01) == "0.0 dB"); // never "-0.0"

    CHECK (formatValue (row ("osc1.fine"), 0.0) == "0.00 cents");
    CHECK (formatValue (row ("osc1.unison_detune"), 20.0000001) == "20.0 cents");
    CHECK (formatValue (row ("osc1.level"), 0.7000001) == "0.700");
    CHECK (formatValue (row ("osc1.wt_pos"), 0.0) == "0.00");
}

TEST_CASE ("ints, bools and enums show as whole steps, words and option names", "[schema][text]")
{
    CHECK (formatValue (row ("osc1.semitones"), -12.0) == "-12 st");
    CHECK (formatValue (row ("osc1.unison_voices"), 7.4) == "7");
    CHECK (formatValue (row ("osc1.enabled"), 1.0) == "on");
    CHECK (formatValue (row ("osc2.enabled"), 0.0) == "off");
    CHECK (formatValue (row ("filter.type"), 1.0) == "Low-pass 24 dB");
    CHECK (formatValue (row ("osc1.wavetable"), 4.0) == "Pulse width");
}

TEST_CASE ("typed values are read back, with or without their unit", "[schema][text]")
{
    const auto& cutoff = row ("filter.cutoff_hz");
    CHECK_THAT (parseValue (cutoff, "440").value(), WithinRel (440.0));
    CHECK_THAT (parseValue (cutoff, "440 Hz").value(), WithinRel (440.0));
    CHECK_THAT (parseValue (cutoff, "2.1k").value(), WithinRel (2100.0));
    CHECK_THAT (parseValue (cutoff, " 8.00 kHz ").value(), WithinRel (8000.0));

    const auto& release = row ("env1.release_ms");
    CHECK_THAT (parseValue (release, "200ms").value(), WithinRel (200.0));
    CHECK_THAT (parseValue (release, "1.2 s").value(), WithinRel (1200.0));

    CHECK_THAT (parseValue (row ("master.volume_db"), "-6 dB").value(), WithinRel (-6.0));
    CHECK (parseValue (row ("osc1.unison_voices"), "7").value() == 7);
    CHECK (parseValue (row ("osc1.enabled"), "off").value() == 0);
    CHECK (formatValue (row ("lfo1.fade_ms"), 1.0) == "off");
    CHECK (formatValue (row ("lfo1.fade_ms"), 20.0) == "20.0 ms");
    CHECK (parseValue (row ("lfo1.fade_ms"), "Off").value() == 1);
    CHECK_FALSE (parseValue (row ("env1.attack_ms"), "off").has_value());
    CHECK (parseValue (row ("osc1.enabled"), "On").value() == 1);
    CHECK (parseValue (row ("filter.type"), "bp12").value() == 3);
    CHECK (parseValue (row ("filter.type"), "band-pass 12 db").value() == 3);
}

TEST_CASE ("typed values are clamped to the range; text that is no value is refused", "[schema][text]")
{
    CHECK (parseValue (row ("filter.cutoff_hz"), "50k").value() == 20000);
    CHECK (parseValue (row ("osc1.unison_voices"), "8.5").value() == 8); // halves to even
    CHECK_FALSE (parseValue (row ("filter.cutoff_hz"), "bright").has_value());
    CHECK_FALSE (parseValue (row ("filter.cutoff_hz"), "").has_value());
    CHECK_FALSE (parseValue (row ("filter.type"), "lp36").has_value());
    CHECK_FALSE (parseValue (row ("osc1.enabled"), "maybe").has_value());
}

TEST_CASE ("every default reads back from its own text", "[schema][text]")
{
    for (const auto& p : parameters())
    {
        INFO (std::string (p.id));
        const auto text = formatValue (p, p.defaultValue);
        const auto back = parseValue (p, text);
        REQUIRE (back.has_value());
        CHECK_THAT (*back, WithinRel (p.defaultValue, 5e-3) || Catch::Matchers::WithinAbs (p.defaultValue, 1e-9));
    }
}
