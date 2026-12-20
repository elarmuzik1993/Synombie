// closeMatches() against Python's difflib: tests/fixtures/patch/close_matches.txt is written by
// the prototype (`python -I tests/fixtures/patch/generate.py`), so the suggestions an LLM gets
// for a typo are the prototype's, ties and cutoffs included.
#include "synombie/patch/CloseMatches.h"
#include "synombie/schema/Schema.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace synombie;
using patch::closeMatches;
using patch::similarity;

namespace
{
std::vector<std::string> split (const std::string& s, char separator)
{
    std::vector<std::string> parts;
    std::string part;
    std::istringstream in (s);
    while (std::getline (in, part, separator))
        parts.push_back (part);
    if (! s.empty() && s.back() == separator)
        parts.emplace_back();
    return parts;
}
} // namespace

TEST_CASE ("similarity is difflib's ratio", "[patch]")
{
    using Catch::Matchers::WithinAbs;
    CHECK (similarity ("", "") == 1.0);
    CHECK (similarity ("abc", "") == 0.0);
    CHECK (similarity ("abcd", "abcd") == 1.0);
    CHECK_THAT (similarity ("abcd", "bcde"), WithinAbs (0.75, 1e-12)); // 2 * 3 / 8
    CHECK_THAT (similarity ("lp24", "lp-24"), WithinAbs (8.0 / 9.0, 1e-12));
}

TEST_CASE ("close matches equal the prototype's", "[patch]")
{
    std::ifstream in (std::string (SYNOMBIE_FIXTURE_DIR) + "/patch/close_matches.txt", std::ios::binary);
    REQUIRE (in.good());

    std::vector<std::string_view> ids;
    for (const auto& spec : schema::parameters())
        ids.push_back (spec.id);

    int cases = 0;
    std::string line;
    while (std::getline (in, line))
    {
        const auto fields = split (line, '|');
        REQUIRE ((fields.size() == 4 || fields.size() == 5));

        std::span<const std::string_view> candidates = ids;
        if (fields.size() == 5)
        {
            const auto* spec = schema::find (fields[4]);
            REQUIRE (spec != nullptr);
            candidates = spec->options;
        }

        const auto expected = fields[3].empty() ? std::vector<std::string>() : split (fields[3], ',');
        INFO ("word '" << fields[0] << "'");
        CHECK (closeMatches (fields[0], candidates, std::stoi (fields[1]), std::stod (fields[2])) == expected);
        ++cases;
    }
    CHECK (cases > 30);
}
