#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace synombie::agent
{

/** A sound the user liked or disliked, as it was remembered (RDD SND-04). */
struct RememberedSound
{
    bool liked = false;
    std::string name; // a liked preset's
    std::string prompt;
    std::vector<std::string> tags;
    std::string patch;   // a liked one's knobs and routes, as compact JSON
    std::string changes; // a disliked one's: what the turn had changed
    std::string note, tweaks;
};

/** What the model is told of the user's taste with one prompt, and what the user is shown of that. */
struct TasteBrief
{
    std::string text;                  // empty when nothing they judged is like the request
    std::vector<std::string> liked;    // the presets' names
    std::vector<std::string> disliked; // the prompts of the sounds to avoid
};

/** Up to 3 liked and 3 disliked sounds that share a kind of sound or a telling word with the prompt, closest
    first, then newest: `sounds` is newest first (SND-05). A bell gets no Reese for an example. Keys are
    masked (NFR-06), and the text stays under maxTasteText (NFR-05). Any thread. */
TasteBrief tasteFor (const std::string& prompt, const std::vector<RememberedSound>& sounds);

inline constexpr std::size_t maxTasteText = 4000; // bytes: about 1000 tokens

} // namespace synombie::agent
