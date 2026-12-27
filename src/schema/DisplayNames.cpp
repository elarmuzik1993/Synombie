#include "synombie/schema/DisplayNames.h"

#include "synombie/schema/Schema.h"

#include <array>
#include <cctype>
#include <span>

namespace synombie::schema
{

namespace
{
struct Named
{
    std::string_view id, name;
};

constexpr std::array groups {
    Named { "osc1", "Osc 1" },     Named { "osc2", "Osc 2" },     Named { "env1", "Amp env" },
    Named { "env2", "Mod env 1" }, Named { "env3", "Mod env 2" }, Named { "lfo1", "LFO 1" },
    Named { "lfo2", "LFO 2" },     Named { "lfo3", "LFO 3" },     Named { "lfo4", "LFO 4" },
    Named { "fx", "Effects" },
};

// By the part of the id after the dot, so the oscillators share a line, and so do the LFOs.
constexpr std::array names {
    Named { "enabled", "On" },           Named { "wt_pos", "Position" },      Named { "fine", "Fine tune" },
    Named { "unison_voices", "Unison" }, Named { "unison_detune", "Detune" }, Named { "stereo_spread", "Spread" },
    Named { "fade_ms", "Fade-in" },      Named { "delay_ms", "Delay time" },  Named { "tune_cents", "Fine tune" },
};

constexpr std::array options {
    Named { "pwm", "Pulse width" },
    Named { "lp12", "Low-pass 12 dB" },
    Named { "lp24", "Low-pass 24 dB" },
    Named { "hp12", "High-pass 12 dB" },
    Named { "bp12", "Band-pass 12 dB" },
    Named { "random_step", "Random steps" },
    Named { "random_smooth", "Random glide" },
    Named { "note", "Each note" },
    Named { "free", "With the song" },
    Named { "once", "Once per note" },
};

constexpr Named modWheel { "modwheel", "Mod wheel" };

std::string_view lookUp (std::span<const Named> table, std::string_view id)
{
    for (const auto& entry : table)
        if (entry.id == id)
            return entry.name;
    return {};
}

bool endsWith (std::string_view text, std::string_view end)
{
    return text.size() > end.size() && text.substr (text.size() - end.size()) == end;
}

/** "reverb_decay" -> "Reverb decay". */
std::string sentence (std::string_view id)
{
    std::string text (id);
    for (auto& c : text)
        if (c == '_')
            c = ' ';
    if (! text.empty())
        text.front() = static_cast<char> (std::toupper (static_cast<unsigned char> (text.front())));
    return text;
}

void replaceAll (std::string& text, std::string_view from, std::string_view to)
{
    for (auto at = text.find (from); at != std::string::npos; at = text.find (from, at + to.size()))
        text.replace (at, from.size(), to);
}
} // namespace

std::string groupName (std::string_view group)
{
    const auto name = lookUp (groups, group);
    return name.empty() ? sentence (group) : std::string (name);
}

std::string displayName (const ParamSpec& spec)
{
    auto id = spec.name();
    if (const auto name = lookUp (names, id); ! name.empty())
        return std::string (name);
    for (const auto* unit : { "_hz", "_ms", "_db", "_st" }) // the value shows it
        if (endsWith (id, unit))
            id.remove_suffix (3);
    return sentence (id);
}

std::string sectionOf (const ParamSpec& spec)
{
    const auto group = std::string (spec.group());
    return group == "fx" ? group + "." + std::string (spec.name().substr (0, spec.name().find ('_'))) : group;
}

std::string sectionName (const ParamSpec& spec)
{
    return spec.group() == "fx" ? sentence (spec.name().substr (0, spec.name().find ('_'))) : groupName (spec.group());
}

std::string shortName (const ParamSpec& spec)
{
    const auto name = displayName (spec), section = sectionName (spec);
    if (spec.group() != "fx" || name.size() < section.size() || name.compare (0, section.size(), section) != 0)
        return name;
    return name == section ? "Amount" : sentence (std::string_view (name).substr (section.size() + 1));
}

std::string fullName (const ParamSpec& spec)
{
    return spec.group() == "fx" ? displayName (spec) : groupName (spec.group()) + " " + displayName (spec);
}

std::string optionName (const ParamSpec& spec, std::size_t option)
{
    const auto id = spec.options[option];
    if (const auto name = lookUp (options, id); ! name.empty())
        return std::string (name);
    if (id.empty() || std::isdigit (static_cast<unsigned char> (id.front())) == 0)
        return sentence (id);

    // A length of lfo*.sync.
    if (endsWith (id, "bar"))
        return std::string (id.substr (0, id.size() - 3)) + (id == "1bar" ? " bar" : " bars");
    if (endsWith (id, "d"))
        return std::string (id.substr (0, id.size() - 1)) + " dotted";
    if (endsWith (id, "t"))
        return std::string (id.substr (0, id.size() - 1)) + " triplet";
    return std::string (id);
}

std::string sourceName (std::string_view source)
{
    return source == modWheel.id ? std::string (modWheel.name) : groupName (source);
}

std::string routeName (std::string_view source, std::string_view target)
{
    const auto* spec = find (target);
    return sourceName (source) + " \xE2\x86\x92 " + (spec != nullptr ? fullName (*spec) : std::string (target));
}

std::string displayDescription (const ParamSpec& spec)
{
    // Only what looks like an id: "saw" and "rate" are words too.
    const auto isId = [] (std::string_view text) { return text.find ('_') != std::string_view::npos; };
    std::string text (spec.description);
    for (std::size_t i = 0; i < spec.options.size(); ++i)
        if (isId (spec.options[i]))
            replaceAll (text, spec.options[i], optionName (spec, i));
    for (const auto& other : parameters())
        if (other.group() == spec.group() && isId (other.name()))
            replaceAll (text, other.name(), displayName (other));
    return text;
}

} // namespace synombie::schema
