#include "synombie/render/Variations.h"

#include "synombie/render/BuiltinWavetables.h"
#include "synombie/render/Tempo.h"
#include "synombie/schema/Schema.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <string>
#include <string_view>
#include <utility>

namespace synombie::render
{
namespace
{
using patch::PatchState;
using schema::ParamSpec;

/** What keeps a rhythm in time: half, two thirds, three quarters, and back. */
constexpr std::array<double, 6> simpleRatios { 1.0 / 2.0, 2.0 / 3.0, 3.0 / 4.0, 4.0 / 3.0, 3.0 / 2.0, 2.0 };

/** Random numbers that are the same on every platform, which the standard distributions are not. */
class Dice
{
public:
    explicit Dice (std::uint32_t seed)
        : engine (seed)
    {
    }

    double unit() { return static_cast<double> (engine()) / 4294967296.0; } // 0 up to, not including, 1
    std::size_t below (std::size_t n) { return static_cast<std::size_t> (unit() * static_cast<double> (n)); }

    /** From 0.4 to 1: no nudge is too small to hear. */
    double size() { return 0.4 + 0.6 * unit(); }
    double sign() { return unit() < 0.5 ? -1.0 : 1.0; }

private:
    std::mt19937 engine;
};

/** Three significant digits: values people can read, and no platform's last bits. */
double tidy (double value)
{
    if (! (std::abs (value) > 0.0))
        return value;
    const auto places = 2 - static_cast<int> (std::floor (std::log10 (std::abs (value))));
    const auto scale = std::pow (10.0, std::abs (places));
    return places >= 0 ? std::round (value * scale) / scale : std::round (value / scale) * scale;
}

bool isOn (const PatchState& state, std::string_view group)
{
    return state.value (std::string (group) + ".enabled") > 0.5;
}

/** Whether moving this knob changes the sound at all, leaving aside its own value. */
bool isHeard (const PatchState& state, const ParamSpec& spec);

/** An LFO at depth 0 moves nothing until a route lifts it, which the wheel at rest does not. */
bool lfoMoves (const PatchState& state, std::string_view lfo)
{
    const auto depth = std::string (lfo) + ".depth";
    return state.value (depth) > 0.0
        || std::any_of (state.mods.begin(), state.mods.end(), [&] (const patch::ModRoute& route)
                        { return route.target == depth && route.source != "modwheel" && route.amount > 0.0; });
}

/** A mod wheel route is not heard until someone moves the wheel, so it is left out. */
bool isHeard (const PatchState& state, const patch::ModRoute& route)
{
    const auto* target = schema::find (route.target);
    return target != nullptr && route.source != "modwheel" && std::abs (route.amount) > 0.0
        && (! route.source.starts_with ("lfo") || lfoMoves (state, route.source)) && isHeard (state, *target);
}

bool isHeard (const PatchState& state, const ParamSpec& spec)
{
    const auto group = spec.group(), name = spec.name();

    if (group == "osc1" || group == "osc2")
    {
        if (! isOn (state, group))
            return false;
        const auto prefix = std::string (group) + ".";
        if (name == "wt_pos")
        {
            const auto* table = schema::find (prefix + "wavetable");
            const auto option = static_cast<std::size_t> (state.value (prefix + "wavetable"));
            return table != nullptr && option < table->options.size() && builtinMorphs (table->options[option]);
        }
        if (name.starts_with ("unison") || name == "stereo_spread")
            return state.value (prefix + "unison_voices") > 1.5;
        return true;
    }
    if (group == "filter")
        return isOn (state, group);
    if (spec.id == "env1.decay_ms")
        return state.value ("env1.sustain") < 1.0;
    if (name == "rate_hz" && state.value (std::string (group) + ".sync") > 0.5)
        return false; // the song's tempo sets it
    const auto sources = schema::modSources();
    if (std::find (sources.begin(), sources.end(), group) != sources.end())
        return std::any_of (state.mods.begin(), state.mods.end(),
                            [&] (const auto& route) { return route.source == group && isHeard (state, route); });
    if (name == "delay_ms" || name == "delay_feedback")
        return state.value ("fx.delay_mix") > 0.0;
    if (name.starts_with ("reverb") && name != "reverb_mix")
        return state.value ("fx.reverb_mix") > 0.0;
    return true;
}

/** Whether this source sets how far the pitch jumps or falls, in semitones, itself or through an LFO's depth.
    Such a move is an interval: nudged, it is out of tune. */
bool setsInterval (const PatchState& state, std::string_view source)
{
    return std::any_of (state.mods.begin(), state.mods.end(),
                        [&] (const patch::ModRoute& route)
                        {
                            const auto* target = schema::find (route.target);
                            return route.source == source && target != nullptr
                                && (target->id == "voice.pitch_st"
                                    || (target->name() == "depth" && setsInterval (state, target->group())));
                        });
}

/** What a variation leaves alone to stay in tune: those routes, and the level such an envelope holds. */
bool keepsTune (const PatchState& state, const patch::ModRoute& route)
{
    const auto* target = schema::find (route.target);
    return target != nullptr
        && (target->id == "voice.pitch_st" || (target->name() == "depth" && setsInterval (state, target->group())));
}
bool keepsTune (const PatchState& state, const ParamSpec& spec)
{
    return spec.name() == "sustain" && setsInterval (state, spec.group());
}

/** Another length of lfo*.sync, by a simple ratio, at most two octaves times the strength away: as far
    as rate_hz moves. The old one when there is none. */
double nudgedLength (const ParamSpec& spec, double value, double strength, Dice& dice)
{
    const Tempo tempo; // the ratios do not depend on it, but a bar's to a note's take 4/4
    const auto length = [&] (std::size_t option) { return SyncLength::from (spec.options[option]); };
    const auto now = length (static_cast<std::size_t> (value));
    std::vector<double> allowed;
    for (std::size_t i = 0; i < spec.options.size(); ++i)
    {
        if (length (i).isOff() || now.isOff())
            continue;
        const auto ratio = length (i).hertz (tempo) / now.hertz (tempo);
        const auto simple = std::any_of (simpleRatios.begin(), simpleRatios.end(),
                                         [ratio] (double r) { return std::abs (ratio - r) < 1.0e-6; });
        if (simple && std::abs (std::log2 (ratio)) <= 2.0 * strength + 1.0e-6)
            allowed.push_back (static_cast<double> (i));
    }
    return allowed.empty() ? value : allowed[dice.below (allowed.size())];
}

/** The new value, or the old one when it cannot move. */
double nudged (const ParamSpec& spec, double value, double strength, Dice& dice)
{
    const auto reach = spec.nudge * strength;

    if (spec.rhythmic && spec.kind == schema::Kind::choice)
        return nudgedLength (spec, value, strength, dice);
    if (spec.rhythmic)
    {
        std::vector<double> allowed;
        for (const auto ratio : simpleRatios)
        {
            const auto moved = value * ratio;
            if (moved >= spec.minimum && moved <= spec.maximum
                && std::abs (spec.toNormalised (moved) - spec.toNormalised (value)) <= reach)
                allowed.push_back (moved);
        }
        return allowed.empty() ? value : spec.snap (tidy (allowed[dice.below (allowed.size())]));
    }

    const auto step = reach * dice.size() * dice.sign();
    const auto move = [&] (double by)
    {
        auto moved = spec.fromNormalised (spec.toNormalised (value) + by);
        if (spec.scale == schema::Scale::linear)
            moved = std::max (moved, value / 2.0); // softer, never gone
        if (spec.name() == "unison_voices")
            moved = std::max (moved, 2.0); // one voice would drop the width and the detune with it
        return spec.snap (tidy (moved));
    };
    const auto moved = move (step);
    return moved == value ? move (-step) : moved; // against the end of its range: the other way
}

double nudgedAmount (double amount, double strength, Dice& dice)
{
    return std::clamp (tidy (amount * (1.0 + 0.8 * strength * dice.size() * dice.sign())), -1.0, 1.0);
}
} // namespace

std::vector<PatchState> makeVariations (const PatchState& state, const VariationOptions& options)
{
    std::vector<PatchState> made;
    if (! isOn (state, "osc1") && ! isOn (state, "osc2"))
        return made;

    // What may move: parameters by index, then the routes after them.
    const auto specs = schema::parameters();
    std::vector<std::size_t> movable;
    for (std::size_t i = 0; i < specs.size(); ++i)
    {
        const auto& spec = specs[i];
        const auto leftOff =
            state.values[i] <= spec.minimum && spec.name() != "wt_pos"; // position 0 is a tone, not off
        if (spec.nudge > 0.0 && ! leftOff && isHeard (state, spec) && ! keepsTune (state, spec))
            movable.push_back (i);
    }
    for (std::size_t r = 0; r < state.mods.size(); ++r)
        if (isHeard (state, state.mods[r]) && ! keepsTune (state, state.mods[r]))
            movable.push_back (specs.size() + r);

    Dice dice (options.seed);
    const auto wanted = static_cast<std::size_t> (std::max (options.count, 0));
    for (std::size_t attempt = 0; made.size() < wanted && attempt < 32 * wanted; ++attempt)
    {
        auto next = state;
        const auto moves = std::min (3 + dice.below (3), movable.size());
        for (std::size_t m = 0; m < moves; ++m) // a shuffle of the first `moves`: none is picked twice
        {
            std::swap (movable[m], movable[m + dice.below (movable.size() - m)]);
            const auto pick = movable[m];
            if (pick < specs.size())
                next.values[pick] = nudged (specs[pick], state.values[pick], options.strength, dice);
            else
            {
                auto& amount = next.mods[pick - specs.size()].amount;
                amount = nudgedAmount (amount, options.strength, dice);
            }
        }
        if (next != state && std::find (made.begin(), made.end(), next) == made.end())
            made.push_back (std::move (next));
    }
    return made;
}

} // namespace synombie::render
