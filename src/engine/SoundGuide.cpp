#include "synombie/engine/SoundGuide.h"

namespace synombie::engine
{

namespace
{
// Every recipe is written against the defaults: what it leaves out must be at its default. The
// tests apply each one through the tools and render it.
constexpr const char* guide = R"json({
"steps": [
  "Pick the closest recipe below, or start from the words when none fits.",
  "Call get_patch. For a new sound, set every listed knob the recipe does not name back to its default and remove the old routes: recipes assume defaults. To change the current sound, skip the recipe and move only the knobs the words ask for.",
  "Send the recipe's knobs in one set_params call, then one add_modulation call per route [source, target, amount].",
  "Adapt it to the description before you finish: a recipe is a starting point, not the answer.",
  "Call render_and_analyze on a note the sound is played at (a bass 36, a pad 60 with hold_s 3) and check the numbers fit: centroid_hz under 900 is dark, 900 to 1800 warm, over 1800 bright; attack_ms under 10 is instant, over 300 a swell; stereo_width under 0.05 is mono, over 0.3 wide. Adjust and check again, two or three rounds at most. Detuned unison voices beat, which can read as a slow attack or level movement: that is not a fault.",
  "Say in a sentence or two what you made and which notes to play. Numbers are not ears: ask how it sounds and adjust."
],
"words": {
  "dark, warm, mellow": "lower filter.cutoff_hz (300 to 1200) with lp24 and little resonance",
  "bright, open, airy": "raise filter.cutoff_hz (5000 and up), use lp12, or add an octave with osc2.semitones 12",
  "fat, wide, huge": "unison_voices 5 to 7, unison_detune 15 to 30, stereo_spread near 1; osc2 an octave down",
  "clean, mono, tight": "unison_voices 1, short env1.release_ms, no delay",
  "sub, deep": "a sine oscillator an octave down, no unison, so the low end stays in the middle",
  "punchy, plucky": "env1.attack_ms under 5 and env1.sustain 0, with env2 to filter.cutoff_hz and a short env2.decay_ms",
  "soft, slow, swelling": "env1.attack_ms 500 to 2000 and a long env1.release_ms",
  "moving, evolving": "a slow lfo (0.1 to 0.5 Hz) to filter.cutoff_hz or osc1.wt_pos, amount 0.05 to 0.3",
  "wobble": "a faster lfo to filter.cutoff_hz; rate in Hz = BPM / 60 for quarter notes, x2 for eighths, x3 for triplets",
  "gritty, distorted, aggressive": "fx.drive 0.2 to 0.6 and more filter.resonance",
  "squelchy, acid": "filter.resonance 0.6 to 0.8 with env2 to filter.cutoff_hz",
  "spacious, dreamy": "fx.delay_mix 0.15 to 0.35 and a longer env1.release_ms",
  "expressive": "velocity to filter.cutoff_hz (0.1 to 0.3), or modwheel to filter.cutoff_hz or fx.drive"
},
"limits": "No noise source, reverb, chorus or glide, and no LFO to pitch: get close with unison detune, delay and filter movement, and say so. An amount is a fraction of the knob's whole travel: 0.1 on filter.cutoff_hz is about one octave.",
"recipes": [
  { "name": "Reese bass", "play": "C1 to C3",
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 4, "osc1.unison_detune": 22,
               "osc2.enabled": true, "osc2.wavetable": "saw", "osc2.semitones": -12, "osc2.level": 0.5,
               "filter.cutoff_hz": 420, "filter.resonance": 0.15, "env1.sustain": 1, "env1.release_ms": 150,
               "lfo1.rate_hz": 0.4, "fx.drive": 0.1 },
    "routes": [ [ "lfo1", "filter.cutoff_hz", 0.08 ] ] },
  { "name": "808 sub bass", "play": "C1 to C2",
    "knobs": { "osc1.wavetable": "sine", "filter.enabled": false, "env1.attack_ms": 2, "env1.decay_ms": 1800,
               "env1.sustain": 0, "env1.release_ms": 250, "fx.drive": 0.08 },
    "routes": [] },
  { "name": "Wobble bass", "play": "C1 to C3; the rate is eighth notes at 140 BPM",
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 3, "osc1.unison_detune": 12,
               "osc2.enabled": true, "osc2.wavetable": "square", "osc2.semitones": -12, "osc2.level": 0.5,
               "filter.cutoff_hz": 500, "filter.resonance": 0.35, "env1.sustain": 1, "env1.release_ms": 80,
               "lfo1.rate_hz": 4.67, "fx.drive": 0.2 },
    "routes": [ [ "lfo1", "filter.cutoff_hz", 0.25 ] ] },
  { "name": "Acid bass", "play": "C1 to C3",
    "knobs": { "osc1.wavetable": "saw", "filter.cutoff_hz": 200, "filter.resonance": 0.7, "env1.attack_ms": 2,
               "env1.sustain": 0.6, "env1.release_ms": 60, "env2.attack_ms": 1, "env2.decay_ms": 1000,
               "fx.drive": 0.1 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.5 ] ] },
  { "name": "Warm pad", "play": "chords, C3 to C5",
    "knobs": { "osc1.wavetable": "saw", "osc1.level": 0.5, "osc1.unison_voices": 5, "osc1.unison_detune": 15,
               "osc1.stereo_spread": 1, "osc2.enabled": true, "osc2.wt_pos": 0.33, "osc2.semitones": -12,
               "osc2.level": 0.4, "filter.cutoff_hz": 1100, "filter.resonance": 0.05, "env1.attack_ms": 900,
               "env1.decay_ms": 1500, "env1.sustain": 0.85, "env1.release_ms": 1500, "lfo1.rate_hz": 0.2,
               "fx.delay_mix": 0.15, "master.volume_db": -12 },
    "routes": [ [ "lfo1", "filter.cutoff_hz", 0.05 ] ] },
  { "name": "Supersaw lead", "play": "C4 to C6",
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 7, "osc1.unison_detune": 28, "osc1.stereo_spread": 1,
               "osc2.enabled": true, "osc2.wavetable": "saw", "osc2.semitones": 12, "osc2.level": 0.35,
               "osc2.unison_voices": 5, "filter.type": "lp12", "env1.attack_ms": 3, "env1.sustain": 0.9,
               "env1.release_ms": 250, "fx.delay_mix": 0.2, "master.volume_db": -9 },
    "routes": [] },
  { "name": "Pluck", "play": "C3 to C6",
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 3, "osc1.unison_detune": 8, "osc1.stereo_spread": 0.4,
               "filter.cutoff_hz": 900, "filter.resonance": 0.15, "env1.attack_ms": 1, "env1.decay_ms": 350,
               "env1.sustain": 0, "env2.attack_ms": 0.5, "env2.decay_ms": 200 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.4 ], [ "velocity", "filter.cutoff_hz", 0.1 ] ] },
  { "name": "Mellow keys", "play": "chords, C3 to C5",
    "knobs": { "osc1.wt_pos": 0.3, "osc2.enabled": true, "osc2.wavetable": "sine", "osc2.semitones": 12,
               "osc2.level": 0.3, "filter.type": "lp12", "filter.cutoff_hz": 1800, "filter.resonance": 0.05,
               "env1.attack_ms": 4, "env1.decay_ms": 1400, "env1.sustain": 0.25, "env1.release_ms": 350,
               "env2.decay_ms": 500, "master.volume_db": -9 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.15 ], [ "velocity", "filter.cutoff_hz", 0.15 ] ] },
  { "name": "Brass stab", "play": "chords, C3 to C5",
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 3, "osc1.unison_detune": 8, "osc1.stereo_spread": 0.9,
               "filter.cutoff_hz": 700, "filter.resonance": 0.1, "env1.attack_ms": 35, "env1.sustain": 0.7,
               "env1.release_ms": 120, "env2.attack_ms": 30, "env2.decay_ms": 350, "env2.sustain": 0.4,
               "master.volume_db": -12 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.3 ] ] },
  { "name": "Glass bell", "play": "C4 to C6",
    "knobs": { "osc1.wavetable": "sine", "osc1.level": 0.5, "osc2.enabled": true, "osc2.wt_pos": 0.5,
               "osc2.semitones": 31, "osc2.level": 0.3, "filter.enabled": false, "env1.attack_ms": 1,
               "env1.decay_ms": 3000, "env1.sustain": 0, "env1.release_ms": 2500, "env2.attack_ms": 0.5,
               "env2.decay_ms": 900, "fx.delay_mix": 0.2 },
    "routes": [ [ "env2", "osc2.level", 0.3 ] ] }
]
})json";
} // namespace

std::string soundGuide()
{
    return guide;
}

} // namespace synombie::engine
