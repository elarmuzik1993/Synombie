// The schema against the prototype (reference/synthproto/schema.py) and the RDD's rules for it.
//
// The fixtures in tests/fixtures/schema/ are written by the prototype, so the C++ table is checked
// row by row against it. After an intended change to schema.py, regenerate them with
// `python -I tests/fixtures/schema/generate.py` and change the C++ table in the same commit
// (docs/ARCHITECTURE.md, "Ports match the prototype").
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

using namespace synombie::schema;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{
std::string readFixture (const std::string& name)
{
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/schema/" + name, std::ios::binary);
    REQUIRE (in.good());
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

bool endsWith (std::string_view s, std::string_view suffix)
{
    return s.size() >= suffix.size() && s.substr (s.size() - suffix.size()) == suffix;
}
} // namespace

TEST_CASE ("ids are unique and ranges valid", "[schema]") // test_schema_ids_unique_and_ranges_valid
{
    std::set<std::string_view> ids;

    for (const auto& p : parameters())
    {
        INFO (p.id);
        CHECK (ids.insert (p.id).second);
        CHECK (p.minimum < p.maximum);
        CHECK (p.minimum <= p.defaultValue);
        CHECK (p.defaultValue <= p.maximum);
        CHECK (p.snap (p.defaultValue) == p.defaultValue);

        if (p.scale == Scale::log)
            CHECK (p.minimum > 0.0);

        if (p.kind == Kind::choice)
            CHECK (p.maximum == static_cast<double> (p.options.size() - 1));
        else
            CHECK (p.options.empty());
    }
}

TEST_CASE ("normalised values round-trip, log and linear", "[schema]") // test_norm_roundtrip_log_and_linear
{
    for (const auto& p : parameters())
    {
        INFO (p.id);
        for (const auto v : { p.minimum, p.defaultValue, p.maximum })
            CHECK_THAT (p.fromNormalised (p.toNormalised (v)), WithinRel (v, 1e-9) || WithinAbs (v, 1e-9));
    }
}

TEST_CASE ("normalised mapping: log is geometric, steps are rounded, out of range is clamped", "[schema]")
{
    const auto& cutoff = *find ("filter.cutoff_hz");
    CHECK_THAT (cutoff.fromNormalised (0.5), WithinRel (std::sqrt (20.0 * 20000.0), 1e-9));
    CHECK (cutoff.toNormalised (1.0) == 0.0);
    CHECK (cutoff.toNormalised (1e6) == 1.0);

    const auto& voices = *find ("osc1.unison_voices");
    CHECK (voices.fromNormalised (0.49) == std::round (1.0 + 0.49 * 15.0));
    CHECK (voices.fromNormalised (0.5) == 8.0); // 8.5 halves to even, as the prototype's round()

    const auto& wavetable = *find ("osc1.wavetable");
    CHECK (wavetable.fromNormalised (0.75) == 4.0); // 4.5: pwm in the prototype

    const auto& type = *find ("filter.type");
    CHECK (type.fromNormalised (1.0) == 3.0);
    CHECK (type.toNormalised (1.0) == 1.0 / 3.0);

    const auto& enabled = *find ("osc2.enabled");
    CHECK (enabled.fromNormalised (0.49) == 0.0);
    CHECK (enabled.fromNormalised (0.5) == 1.0);
}

TEST_CASE ("ids with a unit end in its suffix (SCH-02)", "[schema]")
{
    for (const auto& p : parameters())
    {
        INFO (p.id);
        CHECK (p.id.find ('.') != std::string_view::npos);
        CHECK (! p.group().empty());
        CHECK (! p.description.empty());

        if (p.unit == "Hz")
            CHECK (endsWith (p.id, "_hz"));
        if (p.unit == "ms")
            CHECK (endsWith (p.id, "_ms"));
        if (p.group() == "voice") // the oscillators' tunes, saved in projects already, have no suffix
            CHECK (endsWith (p.id, p.unit == "st" ? "_st" : "_cents"));
        if (p.unit == "dB")
            CHECK (endsWith (p.id, "_db"));
    }
}

TEST_CASE ("find returns the row, or nothing", "[schema]")
{
    REQUIRE (find (ids::masterVolumeDb) != nullptr);
    CHECK (find (ids::masterVolumeDb)->defaultValue == -6.0);
    CHECK (find ("master.volume_db")->group() == "master");
    CHECK (find ("master.volume_db")->name() == "volume_db");
    CHECK (find ("filter.cutof_hz") == nullptr);
    CHECK (find ("") == nullptr);
}

TEST_CASE ("defaults match the prototype", "[schema][prototype]")
{
    std::istringstream lines (readFixture ("defaults.txt"));
    std::string id;
    double value = 0.0;
    size_t rows = 0;

    while (lines >> id >> value)
    {
        INFO (id);
        const auto* p = find (id);
        REQUIRE (p != nullptr);
        CHECK (p->defaultValue == value);
        CHECK (parameters()[rows].id == id); // same order: the knob page and LLM schema follow it
        ++rows;
    }

    CHECK (rows == parameters().size());
}

TEST_CASE ("the LLM schema writes groups that are alike once", "[schema]")
{
    const auto text = compactSchema();
    CHECK (text.find ("lfo1/lfo2/lfo3/lfo4.shape [sine|") != std::string::npos);
    CHECK (text.find ("env2/env3.attack_ms [") != std::string::npos);
    CHECK (text.find ("env1.attack_ms [") != std::string::npos); // the amp's says something else
    CHECK (text.find ("\nlfo2.") == std::string::npos);
}

TEST_CASE ("the compact LLM schema matches the prototype's", "[schema][prototype]")
{
    CHECK (compactSchema() + "\n" == readFixture ("compact_schema.txt"));
}
