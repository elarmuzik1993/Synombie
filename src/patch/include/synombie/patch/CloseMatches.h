#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace synombie::patch
{

/** How alike two strings are, 0..1: Python's difflib.SequenceMatcher(None, a, b).ratio(),
    autojunk included, so suggestions match the prototype's exactly. */
double similarity (std::string_view a, std::string_view b);

/** Up to `n` candidates whose similarity to `word` is at least `cutoff`, best first, ties by
    the larger string first: Python's difflib.get_close_matches(word, candidates, n, cutoff).
    The suggestions an unknown id or option gets, so the LLM can correct itself (PAT-01). */
std::vector<std::string> closeMatches (std::string_view word,
                                       std::span<const std::string_view> candidates,
                                       int n = 3,
                                       double cutoff = 0.6);

} // namespace synombie::patch
