#include "synombie/schema/Schema.h"

#include <array>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace synombie::schema
{

namespace
{
constexpr std::array<std::string_view, 7> wavetables { "basic_shapes", "sine",    "saw",   "square",
                                                       "pwm",          "formant", "custom" };
constexpr std::array<std::string_view, 4> filterTypes { "lp12", "lp24", "hp12", "bp12" };
constexpr std::array<std::string_view, 7> lfoShapes { "sine",        "triangle",      "saw",  "square",
                                                      "random_step", "random_smooth", "drawn" };
constexpr std::array<std::string_view, 3> lfoStarts { "note", "free", "once" };
constexpr std::array<std::string_view, 18> syncLengths { "off",  "8bar",  "4bar", "2bar", "1bar", "1/2",
                                                         "1/4",  "1/8",   "1/16", "1/32", "1/2d", "1/4d",
                                                         "1/8d", "1/16d", "1/2t", "1/4t", "1/8t", "1/16t" };
constexpr std::array<std::string_view, 8> sources { "env2", "env3", "lfo1",     "lfo2",
                                                    "lfo3", "lfo4", "velocity", "modwheel" };

constexpr ParamSpec floating (std::string_view id, double def, double lo, double hi, std::string_view unit, Scale scale,
                              std::string_view desc, bool mod = false)
{
    return { id, Kind::floating, def, lo, hi, unit, scale, {}, desc, mod };
}

constexpr ParamSpec integer (std::string_view id, double def, double lo, double hi, std::string_view unit,
                             std::string_view desc)
{
    return { id, Kind::integer, def, lo, hi, unit, Scale::linear, {}, desc, false };
}

constexpr ParamSpec boolean (std::string_view id, bool def, std::string_view desc)
{
    return { id, Kind::boolean, def ? 1.0 : 0.0, 0.0, 1.0, {}, Scale::linear, {}, desc, false };
}

constexpr ParamSpec choice (std::string_view id, double defIndex, std::span<const std::string_view> options,
                            std::string_view desc)
{
    return { id, Kind::choice,  defIndex, 0.0,  static_cast<double> (options.size() - 1),
             {}, Scale::linear, options,  desc, false };
}

/** A row that variations may move, by up to `nudge` of its travel (SND-03). */
constexpr ParamSpec varied (double nudge, ParamSpec spec)
{
    spec.nudge = nudge;
    return spec;
}

/** The same for a rate or a time that plays in tempo: moved by simple ratios only. */
constexpr ParamSpec rhythmic (double nudge, ParamSpec spec)
{
    spec.nudge = nudge;
    spec.rhythmic = true;
    return spec;
}

/** A row whose lowest value switches it off. */
constexpr ParamSpec offAtMinimum (ParamSpec spec)
{
    spec.offAtMinimum = true;
    return spec;
}

constexpr auto lin = Scale::linear;
constexpr auto lg = Scale::log;

// A port of reference/synthproto/schema.py, row for row and in its order. Ids are saved state and
// host automation (SCH-02): never rename one. A new parameter is one row here; host parameters,
// the knob page and the LLM schema pick it up with no other change (SCH-06). The nudges are ours:
// 0.2 on the cutoff, 0.14 on an envelope time and 0.17 on a rate are about two octaves.
// clang-format off
constexpr std::array table {
    boolean  ("osc1.enabled", true, "Oscillator on/off"),
    choice   ("osc1.wavetable", 0, wavetables, "Wavetable. basic_shapes morphs sine>triangle>saw>square across position"),
    varied (0.5, floating ("osc1.wt_pos", 0.0, 0, 1, {}, lin, "Wavetable position (frame)", true)),
    varied (0.4, floating ("osc1.level", 0.7, 0, 1, {}, lin, "Output level", true)),
    integer  ("osc1.semitones", 0, -36, 36, "st", "Coarse tune"),
    floating ("osc1.fine", 0.0, -100, 100, "cents", lin, "Fine tune"),
    varied (0.27, integer  ("osc1.unison_voices", 1, 1, 16, {}, "Unison voice count")),
    varied (0.3, floating ("osc1.unison_detune", 20.0, 0, 100, "cents", lin, "Max detune of outer unison voices")),
    varied (0.5, floating ("osc1.stereo_spread", 0.8, 0, 1, {}, lin, "Pan spread of unison voices")),

    boolean  ("osc2.enabled", false, "Oscillator on/off"),
    choice   ("osc2.wavetable", 0, wavetables, "Wavetable. basic_shapes morphs sine>triangle>saw>square across position"),
    varied (0.5, floating ("osc2.wt_pos", 0.0, 0, 1, {}, lin, "Wavetable position (frame)", true)),
    varied (0.4, floating ("osc2.level", 0.7, 0, 1, {}, lin, "Output level", true)),
    integer  ("osc2.semitones", 0, -36, 36, "st", "Coarse tune"),
    floating ("osc2.fine", 0.0, -100, 100, "cents", lin, "Fine tune"),
    varied (0.27, integer  ("osc2.unison_voices", 1, 1, 16, {}, "Unison voice count")),
    varied (0.3, floating ("osc2.unison_detune", 20.0, 0, 100, "cents", lin, "Max detune of outer unison voices")),
    varied (0.5, floating ("osc2.stereo_spread", 0.8, 0, 1, {}, lin, "Pan spread of unison voices")),

    boolean  ("filter.enabled", true, "Filter on/off"),
    choice   ("filter.type", 1, filterTypes, "Filter mode"),
    varied (0.2, floating ("filter.cutoff_hz", 8000.0, 20, 20000, "Hz", lg, "Cutoff frequency", true)),
    varied (0.3, floating ("filter.resonance", 0.2, 0, 1, {}, lin, "Resonance (1 = near self-oscillation)", true)),

    varied (0.14, floating ("env1.attack_ms", 5, 0.5, 10000, "ms", lg, "Amp envelope attack time")),
    varied (0.14, floating ("env1.decay_ms", 300, 1, 20000, "ms", lg, "Amp envelope decay time")),
    varied (0.4, floating ("env1.sustain", 0.8, 0, 1, {}, lin, "Amp envelope sustain level")),
    varied (0.14, floating ("env1.release_ms", 200, 1, 20000, "ms", lg, "Amp envelope release time")),

    varied (0.14, floating ("env2.attack_ms", 5, 0.5, 10000, "ms", lg, "Mod envelope (use as modulation source) attack time")),
    varied (0.14, floating ("env2.decay_ms", 400, 1, 20000, "ms", lg, "Mod envelope (use as modulation source) decay time")),
    varied (0.4, floating ("env2.sustain", 0.0, 0, 1, {}, lin, "Mod envelope (use as modulation source) sustain level")),
    varied (0.14, floating ("env2.release_ms", 300, 1, 20000, "ms", lg, "Mod envelope (use as modulation source) release time")),

    varied (0.14, floating ("env3.attack_ms", 5, 0.5, 10000, "ms", lg, "Mod envelope (use as modulation source) attack time")),
    varied (0.14, floating ("env3.decay_ms", 400, 1, 20000, "ms", lg, "Mod envelope (use as modulation source) decay time")),
    varied (0.4, floating ("env3.sustain", 0.0, 0, 1, {}, lin, "Mod envelope (use as modulation source) sustain level")),
    varied (0.14, floating ("env3.release_ms", 300, 1, 20000, "ms", lg, "Mod envelope (use as modulation source) release time")),

    choice   ("lfo1.shape", 0, lfoShapes, "LFO waveform"),
    rhythmic (0.17, floating ("lfo1.rate_hz", 1.0, 0.01, 40, "Hz", lg, "LFO rate")),
    rhythmic (0.17, choice ("lfo1.sync", 0, syncLengths, "One cycle in the song's tempo (d dotted, t triplet); off = rate_hz")),
    choice   ("lfo1.start", 0, lfoStarts, "Restart with each note, run on with the song, or play one cycle per note and hold its end"),
    floating ("lfo1.phase", 0.0, 0, 1, {}, lin, "Start point in the cycle"),
    offAtMinimum (varied (0.14, floating ("lfo1.fade_ms", 1, 1, 10000, "ms", lg, "Fade-in per note; 1 = none"))),
    floating ("lfo1.depth", 1.0, 0, 1, {}, lin, "How far this LFO moves its targets; every source but an LFO can move it", true),
    choice   ("lfo2.shape", 0, lfoShapes, "LFO waveform"),
    rhythmic (0.17, floating ("lfo2.rate_hz", 1.0, 0.01, 40, "Hz", lg, "LFO rate")),
    rhythmic (0.17, choice ("lfo2.sync", 0, syncLengths, "One cycle in the song's tempo (d dotted, t triplet); off = rate_hz")),
    choice   ("lfo2.start", 0, lfoStarts, "Restart with each note, run on with the song, or play one cycle per note and hold its end"),
    floating ("lfo2.phase", 0.0, 0, 1, {}, lin, "Start point in the cycle"),
    offAtMinimum (varied (0.14, floating ("lfo2.fade_ms", 1, 1, 10000, "ms", lg, "Fade-in per note; 1 = none"))),
    floating ("lfo2.depth", 1.0, 0, 1, {}, lin, "How far this LFO moves its targets; every source but an LFO can move it", true),
    choice   ("lfo3.shape", 0, lfoShapes, "LFO waveform"),
    rhythmic (0.17, floating ("lfo3.rate_hz", 1.0, 0.01, 40, "Hz", lg, "LFO rate")),
    rhythmic (0.17, choice ("lfo3.sync", 0, syncLengths, "One cycle in the song's tempo (d dotted, t triplet); off = rate_hz")),
    choice   ("lfo3.start", 0, lfoStarts, "Restart with each note, run on with the song, or play one cycle per note and hold its end"),
    floating ("lfo3.phase", 0.0, 0, 1, {}, lin, "Start point in the cycle"),
    offAtMinimum (varied (0.14, floating ("lfo3.fade_ms", 1, 1, 10000, "ms", lg, "Fade-in per note; 1 = none"))),
    floating ("lfo3.depth", 1.0, 0, 1, {}, lin, "How far this LFO moves its targets; every source but an LFO can move it", true),
    choice   ("lfo4.shape", 0, lfoShapes, "LFO waveform"),
    rhythmic (0.17, floating ("lfo4.rate_hz", 1.0, 0.01, 40, "Hz", lg, "LFO rate")),
    rhythmic (0.17, choice ("lfo4.sync", 0, syncLengths, "One cycle in the song's tempo (d dotted, t triplet); off = rate_hz")),
    choice   ("lfo4.start", 0, lfoStarts, "Restart with each note, run on with the song, or play one cycle per note and hold its end"),
    floating ("lfo4.phase", 0.0, 0, 1, {}, lin, "Start point in the cycle"),
    offAtMinimum (varied (0.14, floating ("lfo4.fade_ms", 1, 1, 10000, "ms", lg, "Fade-in per note; 1 = none"))),
    floating ("lfo4.depth", 1.0, 0, 1, {}, lin, "How far this LFO moves its targets; every source but an LFO can move it", true),

    varied (0.3, floating ("fx.drive", 0.0, 0, 1, {}, lin, "Distortion amount: warm up to 0.3, plainly dirty from 0.5", true)),
    floating ("fx.drive_mix", 1.0, 0, 1, {}, lin, "Distortion dry/wet"),
    rhythmic (0.19, floating ("fx.delay_ms", 375.0, 1, 2000, "ms", lg, "Delay time")),
    varied (0.3, floating ("fx.delay_feedback", 0.35, 0, 0.95, {}, lin, "Delay feedback")),
    varied (0.3, floating ("fx.delay_mix", 0.0, 0, 1, {}, lin, "Delay dry/wet (0 = off)")),

    varied (0.26, floating ("fx.reverb_decay_ms", 2000.0, 100, 20000, "ms", lg, "Reverb time to -60 dB; a large size rings 2 s at least")),
    varied (0.3, floating ("fx.reverb_size", 0.5, 0, 1, {}, lin, "Room size")),
    varied (0.3, floating ("fx.reverb_damping", 0.3, 0, 1, {}, lin, "Reverb highs die faster")),
    varied (0.3, floating ("fx.reverb_mix", 0.0, 0, 1, {}, lin, "Reverb dry/wet (0 = off)")),

    integer  ("voice.bend_range_st", 2, 0, 24, "st", "Pitch bend range, up and down"),
    floating ("voice.pitch_st", 0.0, -24, 24, "st", lin, "Pitch of both oscillators, for drops and jumps", true),
    floating ("voice.tune_cents", 0.0, -100, 100, "cents", lin, "Fine pitch of both oscillators, for vibrato", true),

    floating (ids::masterVolumeDb, -6.0, -60, 6, "dB", lin, "Master volume"),
};
// clang-format on

void appendNumber (std::string& out, double value)
{
    // A stream's default float format at precision 6 is printf's %g, as Python's f"{value:g}".
    // (Floating-point std::to_chars would do, but needs macOS 13.3; the build targets 11.)
    std::ostringstream text;
    text.imbue (std::locale::classic());
    text << std::setprecision (6) << value;
    out += text.str();
}
} // namespace

std::span<const ParamSpec> parameters() noexcept
{
    return table;
}

const ParamSpec* find (std::string_view id) noexcept
{
    for (const auto& p : table)
        if (p.id == id)
            return &p;

    return nullptr;
}

std::span<const std::string_view> modSources() noexcept
{
    return sources;
}

std::string compactSchema()
{
    struct Group
    {
        std::string names;              // "lfo1", or "lfo1/lfo2" for those that are alike
        std::vector<std::string> lines; // without the name
    };
    std::vector<Group> groups;
    std::string_view last;

    for (const auto& p : table)
    {
        if (p.group() != last)
            groups.push_back ({ std::string (last = p.group()), {} });
        std::string out = "." + std::string (p.name()) + " [";

        switch (p.kind)
        {
            case Kind::floating:
            case Kind::integer:
                appendNumber (out, p.minimum);
                out += "..";
                appendNumber (out, p.maximum);
                if (! p.unit.empty())
                    (out += ' ') += p.unit;
                if (p.scale == Scale::log)
                    out += " log";
                break;

            case Kind::choice:
                for (size_t i = 0; i < p.options.size(); ++i)
                    (out += (i == 0 ? "" : "|")) += p.options[i];
                break;

            case Kind::boolean:
                out += "true|false";
                break;
        }

        out += ']';
        if (p.modulatable)
            out += " (mod)";
        (out += ' ') += p.description;
        out += '\n';
        groups.back().lines.push_back (std::move (out));
    }

    std::string out;
    for (std::size_t i = 0; i < groups.size(); ++i)
    {
        auto names = groups[i].names;
        for (; i + 1 < groups.size() && groups[i + 1].lines == groups[i].lines; ++i)
            names += "/" + groups[i + 1].names;
        for (const auto& line : groups[i].lines)
            (out += names) += line;
    }

    out += "Mod sources: ";
    for (size_t i = 0; i < sources.size(); ++i)
        (out += (i == 0 ? "" : ", ")) += sources[i];
    out += ". Amount -1..1 in normalised target units.";

    return out;
}

} // namespace synombie::schema
