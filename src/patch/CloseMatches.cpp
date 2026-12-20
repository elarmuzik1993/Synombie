#include "synombie/patch/CloseMatches.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <unordered_map>
#include <utility>

namespace synombie::patch
{
namespace
{
struct Match
{
    std::size_t a = 0, b = 0, size = 0;
};

/** A port of difflib.SequenceMatcher with no junk function, as similarity() needs it. */
class SequenceMatcher
{
public:
    SequenceMatcher (std::string_view first, std::string_view second) : a (first), b (second)
    {
        for (std::size_t j = 0; j < b.size(); ++j)
            positions[static_cast<unsigned char> (b[j])].push_back (j);

        // autojunk: in a long `b`, characters in more than 1% of it are dropped from the index.
        if (const auto n = b.size(); n >= 200)
            for (auto& list : positions)
                if (list.size() > n / 100 + 1)
                    list.clear();
    }

    std::size_t matchingCharacters() const { return matched (0, a.size(), 0, b.size()); }

private:
    std::string_view a, b;
    std::array<std::vector<std::size_t>, 256> positions {};

    // find_longest_match: the longest block, earliest in a, then earliest in b.
    Match longest (std::size_t alo, std::size_t ahi, std::size_t blo, std::size_t bhi) const
    {
        Match best { alo, blo, 0 };
        std::unordered_map<std::size_t, std::size_t> lengths, next; // block length ending at j

        for (auto i = alo; i < ahi; ++i)
        {
            next.clear();
            for (const auto j : positions[static_cast<unsigned char> (a[i])])
            {
                if (j < blo)
                    continue;
                if (j >= bhi)
                    break;
                const auto previous = j > 0 ? lengths.find (j - 1) : lengths.end();
                const auto k = (previous != lengths.end() ? previous->second : 0) + 1;
                next[j] = k;
                if (k > best.size)
                    best = { i + 1 - k, j + 1 - k, k };
            }
            std::swap (lengths, next);
        }

        // Grow the block over characters autojunk left out of the index.
        while (best.a > alo && best.b > blo && a[best.a - 1] == b[best.b - 1])
        {
            --best.a;
            --best.b;
            ++best.size;
        }
        while (best.a + best.size < ahi && best.b + best.size < bhi
               && a[best.a + best.size] == b[best.b + best.size])
            ++best.size;

        return best;
    }

    // get_matching_blocks, summed: the ratio needs only the total.
    std::size_t matched (std::size_t alo, std::size_t ahi, std::size_t blo, std::size_t bhi) const
    {
        const auto m = longest (alo, ahi, blo, bhi);
        if (m.size == 0)
            return 0;

        auto total = m.size;
        if (alo < m.a && blo < m.b)
            total += matched (alo, m.a, blo, m.b);
        if (m.a + m.size < ahi && m.b + m.size < bhi)
            total += matched (m.a + m.size, ahi, m.b + m.size, bhi);
        return total;
    }
};
} // namespace

double similarity (std::string_view a, std::string_view b)
{
    const auto length = a.size() + b.size();
    if (length == 0)
        return 1.0;
    return 2.0 * static_cast<double> (SequenceMatcher (a, b).matchingCharacters())
         / static_cast<double> (length);
}

std::vector<std::string> closeMatches (std::string_view word,
                                       std::span<const std::string_view> candidates,
                                       int n,
                                       double cutoff)
{
    std::vector<std::pair<double, std::string_view>> scored;
    for (const auto candidate : candidates)
        // get_close_matches compares SequenceMatcher(a = candidate, b = word).
        if (const auto score = similarity (candidate, word); score >= cutoff)
            scored.emplace_back (score, candidate);

    // heapq.nlargest on (score, candidate) tuples: higher score first, then the larger string.
    std::sort (scored.begin(), scored.end(), [] (const auto& x, const auto& y) { return x > y; });

    std::vector<std::string> best;
    for (const auto& [score, candidate] : scored)
    {
        if (static_cast<int> (best.size()) >= n)
            break;
        best.emplace_back (candidate);
    }
    return best;
}

} // namespace synombie::patch
