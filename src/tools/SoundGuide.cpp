#include "synombie/tools/SoundGuide.h"

#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace synombie::tools
{

namespace
{
using json = nlohmann::json;
using OrderedJson = nlohmann::ordered_json; // keeps the guide's reading order

// Every recipe is written against the defaults: what it leaves out must be at its default. The
// tests apply each one through the tools and render it. `kinds` (the nouns that ask for it, plurals
// understood) and `suits` (the techniques that fit it) choose what is sent and are never sent.
constexpr const char* guide = R"json({
"steps": [
  "Pick the closest recipe below, or start from the words when none fits.",
  "Call get_patch. For a new sound, set every listed knob the recipe does not name back to its default and remove the old routes: recipes assume defaults. To change the current sound, skip the recipe and move only the knobs the words ask for. A bit, slightly or a touch is a small step: a cutoff moves by a fifth to a third, never by half or more, and the measure by 10 to 25 percent.",
  "Send the recipe's knobs in one set_params call, then one add_modulation call per route [source, target, amount].",
  "Adapt it to the description: a recipe is a starting point, not the answer.",
  "Then make one deliberate move beyond what was asked, to surprise: pick a technique below that suits this sound and is not the obvious one, apply it (its knobs, its draw with draw_lfo, then its routes; add_modulation also changes an existing route's amount), and name it in your reply so it can be kept or taken out. It must still fit the request: a Reese stays a bass, a pad stays soft. Techniques leave lfo1 and env2 to the recipe: rhythms use lfo2, slow movement lfo3, random lfo4, swells env3. One is enough for a small request; when movement, depth or a surprise is asked for, add a second with another source and target. If the sound already uses a technique's source, use a free one throughout.",
  "When the request is open (surprise me, like this but different) or the user wants a choice, call make_variations once the sound is close: it measures several nudged versions and says which kept the style, which turned experimental, and how each drifted. Apply the most interesting kept one, even for a surprise: a surprising Reese is still a Reese. Name an experimental one by its number and say what it became, and apply it only when the user asks to leave the style or says yes. If none was kept, call it again with a lower strength. They only nudge knobs already in use: for a surprise, also add a technique the sound does not have yet to the version you applied, and check it still meets its style's words. Say what moved and that there are others to hear.",
  "Listen and fix: call render_and_analyze on a note the sound is played at (a recipe's check says which; a bass 36, a pad 60 with hold_s 3) and compare it with the targets of the words asked for ([low, high], null for no bound; a recipe's is lists the words it meets). On a miss, move the knobs the words section names and check again, three rounds at most; if it still misses, say which and by how much. Words with no target (gritty, expressive) are judged by ear. Detuned voices beat, which can read as a slow attack or level movement: no fault.",
  "Experimental is not a wah: resonance over 0.3 swept through a formant table or a bp12 filter quacks. Unless a wah or a talking sound is asked for, move the table slowly (under 0.2 Hz), pulse the level instead of the cutoff, and keep resonance low.",
  "A bass must stay a bass: when you brighten, widen or vary one, compare low_end_db and high_end_db with before. high_end_db is its roar: if it rises by more than 2 dB for a bit brighter, lower filter.resonance and any route to it, then fx.drive, before giving up the cutoff. Keep basses clean: no fx.drive and next to no resonance unless dirt, grit or growl is asked for. If clipping is true or peak_dbfs is above -3, lower master.volume_db.",
  "Say in a sentence or two what you made and which notes to play. Ask how it sounds and adjust."
],
"words": {
  "dark, warm, mellow": "lower filter.cutoff_hz (300 to 1200) with lp24 and little resonance",
  "bright, open, airy": "raise filter.cutoff_hz (5000 and up), use lp12, or add an octave with osc2.semitones 12",
  "fat, wide, huge": "unison_voices 5 to 7, unison_detune 15 to 30, stereo_spread near 1; osc2 an octave down",
  "clean, mono, tight": "unison_voices 1, short env1.release_ms, no delay",
  "reese": "two or more detuned saws under lp24, dark and clean (filter.cutoff_hz 600 to 1000, filter.resonance 0, no drive), moving slowly; over its high_end_db target, do as the step on basses says",
  "sub, deep": "a sine oscillator an octave down, no unison, so the low end stays in the middle",
  "punchy, plucky": "env1.attack_ms under 5 and env1.sustain 0, with env2 to filter.cutoff_hz and a short env2.decay_ms",
  "short, staccato": "env1.release_ms under 150 and no delay tail; a stab also wants env1.sustain under 0.8",
  "soft, slow, swelling": "env1.attack_ms 500 to 2000 and a long env1.release_ms",
  "moving, evolving": "a slow lfo (0.1 to 0.5 Hz) to filter.cutoff_hz or osc1.wt_pos, amount 0.05 to 0.3; its start at free moves a chord as one, at note gives each note its own",
  "random, restless, unpredictable": "an lfo with shape random_smooth (wanders) or random_step (jumps, best with sync) to filter.cutoff_hz, osc1.wt_pos or a level, amount 0.1 to 0.25",
  "vibrato": "an lfo at 5 to 6 Hz to voice.tune_cents, amount 0.05 to 0.2, fade_ms 300 to 1000. For the mod wheel: check it, then set that lfo's depth to 0 and route modwheel to its depth, amount 1",
  "wobble": "a faster lfo to filter.cutoff_hz, in time with the song: its sync at 1/4, 1/8 or 1/8t. For another BPM they name, sync off and rate_hz = BPM / 60 for quarter notes, x2 for eighths",
  "gritty, distorted, aggressive": "fx.drive 0.4 to 0.7 and more filter.resonance; 0.1 to 0.3 only warms",
  "squelchy, acid": "filter.resonance 0.6 to 0.8 with env2 to filter.cutoff_hz",
  "spacious, dreamy": "fx.reverb_mix 0.2 to 0.4 with fx.reverb_decay_ms 2000 to 6000, or fx.delay_mix 0.15 to 0.35, and a longer env1.release_ms; keep basses dry",
  "expressive": "velocity to filter.cutoff_hz (0.1 to 0.3), or modwheel to filter.cutoff_hz or fx.drive"
},
"targets": {
  "dark": { "centroid_hz": [ null, 900 ] },
  "warm": { "centroid_hz": [ 400, 1800 ] },
  "mellow": { "centroid_hz": [ null, 1500 ] },
  "bright": { "centroid_hz": [ 1800, null ] },
  "reese": { "low_end_db": [ -6, null ], "high_end_db": [ null, -12 ] },
  "sub": { "centroid_hz": [ null, 250 ] },
  "wide": { "stereo_width": [ 0.3, null ] },
  "mono": { "stereo_width": [ null, 0.05 ] },
  "punchy": { "attack_ms": [ null, 10 ] },
  "plucky": { "attack_ms": [ null, 10 ] },
  "soft": { "attack_ms": [ 300, null ] },
  "moving": { "movement_rate_hz": [ 0.1, 1 ] },
  "vibrato": { "pitch_movement_hz": [ 4.5, 7.5 ], "pitch_movement_cents": [ 8, 50 ] },
  "wobble": { "movement_rate_hz": [ 2, 10 ], "brightness_movement": [ 0.2, null ] },
  "squelchy": { "brightness_movement": [ 0.3, null ] },
  "spacious": { "release_ms": [ 800, null ] },
  "short": { "release_ms": [ null, 300 ] }
},
"limits": "No noise source, chorus or glide: get close with unison detune, delay and filter movement, and say so. An amount is a fraction of the knob's whole travel: 0.1 on filter.cutoff_hz is about one octave.",
"techniques": [
  { "name": "Wavetable drift", "hear": "the tone slowly changes colour while a note holds, between triangle, saw and square",
    "when": "saw sounds; it moves osc1 to basic_shapes at the saw. On pwm or formant keep the table and route only (sine, saw and square are one shape: position does nothing)",
    "knobs": { "osc1.wavetable": "basic_shapes", "osc1.wt_pos": 0.67, "lfo3.rate_hz": 0.15 },
    "routes": [ [ "lfo3", "osc1.wt_pos", 0.15 ] ] },
  { "name": "Pulse-width shimmer", "hear": "a hollow, chorus-like shimmer under the sound",
    "when": "osc2 is free; pads, leads and basses that sound static",
    "knobs": { "osc2.enabled": true, "osc2.wavetable": "pwm", "osc2.level": 0.35, "lfo3.shape": "triangle", "lfo3.rate_hz": 0.3 },
    "routes": [ [ "lfo3", "osc2.wt_pos", 0.35 ] ] },
  { "name": "Vowel opening", "hear": "each note opens like a voice saying \"wow\"",
    "when": "osc2 is free; plucks, stabs and basses",
    "knobs": { "osc2.enabled": true, "osc2.wavetable": "formant", "osc2.level": 0.4, "env3.attack_ms": 120, "env3.decay_ms": 600 },
    "routes": [ [ "env3", "osc2.wt_pos", 0.5 ] ] },
  { "name": "Trading layers", "hear": "two timbres slowly swap places, one fading as the other rises",
    "when": "both oscillators on, on different tables or octaves",
    "knobs": { "osc2.enabled": true, "lfo3.rate_hz": 0.2 },
    "routes": [ [ "lfo3", "osc1.level", 0.3 ], [ "lfo3", "osc2.level", -0.3 ] ] },
  { "name": "Singing resonance", "hear": "a whistling peak in the filter that comes and goes",
    "when": "the filter is on and its cutoff is below about 3000 Hz; on a bass it is a growl, so only when dirt is asked for",
    "knobs": { "filter.resonance": 0.3, "lfo3.rate_hz": 0.25, "master.volume_db": -16 },
    "routes": [ [ "lfo3", "filter.resonance", 0.2 ] ] },
  { "name": "Octave-fifth halo", "hear": "a faint, airy halo an octave and a fifth above the note",
    "when": "osc2 is free; pads, keys and leads",
    "knobs": { "osc2.enabled": true, "osc2.semitones": 19, "osc2.level": 0.15, "osc2.unison_voices": 3, "osc2.unison_detune": 12, "osc2.stereo_spread": 1 },
    "routes": [] },
  { "name": "Rhythmic gate", "hear": "the sound chops in a pulse, like a trance gate",
    "when": "held pads and chords; 1/16 is busier, 1/8t rolls",
    "knobs": { "lfo2.shape": "square", "lfo2.sync": "1/8" },
    "routes": [ [ "lfo2", "osc1.level", -0.4 ] ] },
  { "name": "Accented gate", "hear": "a one-bar chop with three louder hits",
    "when": "held chords, pads and leads; move the 0.3s for another rhythm",
    "knobs": { "lfo2.sync": "1bar" },
    "draw": { "lfo": "lfo2", "steps": [ 0.3, -1, -0.4, -1, -0.4, -1, 0.3, -1, -0.4, -1, -0.4, -1, 0.3, -1, -0.4, -1 ] },
    "routes": [ [ "lfo2", "osc1.level", 0.5 ] ] },
  { "name": "Patterned wobble", "hear": "each bar the filter opens twice fast, then once long",
    "when": "basses, for a wobble",
    "knobs": { "lfo2.sync": "1bar" },
    "draw": { "lfo": "lfo2", "points": [ [ 0, -1 ], [ 0.125, 1 ], [ 0.25, -1 ], [ 0.375, 1 ], [ 0.5, -1 ], [ 0.75, 1 ], [ 1, -1 ] ] },
    "routes": [ [ "lfo2", "filter.cutoff_hz", 0.2 ] ] },
  { "name": "Pumping", "hear": "the top layer dips and swells in time while the lower one holds, like a sidechain",
    "when": "held basses and pads with osc2 below osc1",
    "knobs": { "lfo2.sync": "1/4" },
    "routes": [ [ "lfo2", "osc1.level", -0.35 ] ] },
  { "name": "Late bloom", "hear": "each note starts still, then a pulse in its level fades in",
    "when": "notes held for a second or more; leads, keys and pads",
    "knobs": { "lfo2.rate_hz": 5, "lfo2.fade_ms": 1500 },
    "routes": [ [ "lfo2", "osc1.level", 0.2 ] ] },
  { "name": "Singer's vibrato", "hear": "a held note settles, then its pitch starts to sway",
    "when": "leads and keys, one note at a time; hard to hear on wide unison",
    "knobs": { "lfo2.rate_hz": 5.5, "lfo2.fade_ms": 800 },
    "routes": [ [ "lfo2", "voice.tune_cents", 0.15 ] ] },
  { "name": "Pitch drop", "hear": "each note falls an octave onto its pitch, like a drum",
    "when": "808s, kicks and plucks, not chords",
    "knobs": { "env3.attack_ms": 0.5, "env3.decay_ms": 120 },
    "routes": [ [ "env3", "voice.pitch_st", 0.25 ] ] },
  { "name": "Restless filter", "hear": "the brightness wanders and never repeats",
    "when": "held pads and other rich sounds, with the filter on and closed enough to hear",
    "knobs": { "lfo4.shape": "random_smooth", "lfo4.rate_hz": 0.8, "lfo4.start": "free" },
    "routes": [ [ "lfo4", "filter.cutoff_hz", 0.12 ] ] },
  { "name": "Sample and hold", "hear": "the filter jumps to a new brightness on every eighth note",
    "when": "held notes with the filter on; not a sound that should stay soft",
    "knobs": { "lfo4.shape": "random_step", "lfo4.sync": "1/8", "lfo4.start": "free" },
    "routes": [ [ "lfo4", "filter.cutoff_hz", 0.2 ] ] },
  { "name": "Growing from the sub", "hear": "each note starts almost bare, then its top layer swells in",
    "when": "notes held for a second or more, with osc2 below osc1",
    "knobs": { "osc1.level": 0.12, "env3.attack_ms": 900, "env3.decay_ms": 3000, "env3.sustain": 1 },
    "routes": [ [ "env3", "osc1.level", 0.65 ] ] },
  { "name": "Hollow underside", "hear": "the lower layer turns hollow and slowly changes shape under the sound",
    "when": "osc2 is already an octave below, as in a Reese",
    "knobs": { "osc2.enabled": true, "osc2.wavetable": "pwm", "osc2.wt_pos": 0.5, "osc2.level": 0.65, "lfo3.rate_hz": 0.3 },
    "routes": [ [ "lfo3", "osc2.wt_pos", 0.4 ] ] },
  { "name": "Dub echoes", "hear": "echoes trail behind each note, a dotted rhythm at 120 BPM",
    "when": "plucks, stabs and short notes, with space between them",
    "knobs": { "fx.delay_ms": 375, "fx.delay_feedback": 0.55, "fx.delay_mix": 0.25 },
    "routes": [] },
  { "name": "Velocity colour", "hear": "hard notes come out brighter and dirtier, soft ones darker",
    "when": "anything played by hand",
    "knobs": {},
    "routes": [ [ "velocity", "filter.cutoff_hz", 0.2 ], [ "velocity", "fx.drive", 0.4 ] ] },
  { "name": "Mod wheel lift", "hear": "pushing the mod wheel opens the filter and adds grit",
    "when": "leads and basses played live; silent until the wheel moves, so say so",
    "knobs": {},
    "routes": [ [ "modwheel", "filter.cutoff_hz", 0.25 ], [ "modwheel", "fx.drive", 0.5 ] ] }
],
"recipes": [
  { "name": "Reese bass",
    "kinds": [ "reese", "bass", "bassline", "neuro", "neurofunk", "dnb" ],
    "suits": [ "Wavetable drift", "Trading layers", "Pumping", "Growing from the sub", "Hollow underside" ],
    "play": "C1 to C3", "check": { "note": 36, "hold_s": 4 }, "is": [ "reese", "dark", "wide", "moving" ],
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 4, "osc1.unison_detune": 22,
               "osc2.enabled": true, "osc2.wavetable": "saw", "osc2.semitones": -12, "osc2.level": 0.5,
               "filter.cutoff_hz": 900, "filter.resonance": 0, "env1.sustain": 1, "env1.release_ms": 150,
               "lfo1.rate_hz": 0.4 },
    "routes": [ [ "lfo1", "filter.cutoff_hz", 0.08 ] ] },
  { "name": "808 sub bass",
    "kinds": [ "808", "sub", "bass", "bassline", "trap" ],
    "suits": [ "Pitch drop", "Pulse-width shimmer", "Vowel opening", "Velocity colour", "Mod wheel lift" ],
    "play": "C1 to C2", "check": { "note": 36, "hold_s": 1 }, "is": [ "sub", "mono", "punchy" ],
    "knobs": { "osc1.wavetable": "sine", "filter.enabled": false, "env1.attack_ms": 2, "env1.decay_ms": 1800,
               "env1.sustain": 0, "env1.release_ms": 250, "fx.drive": 0.5 },
    "routes": [] },
  { "name": "Wobble bass",
    "kinds": [ "wobble", "wobbly", "wub", "dubstep", "growl", "bass", "bassline" ],
    "suits": [ "Patterned wobble", "Wavetable drift", "Growing from the sub", "Hollow underside", "Mod wheel lift" ],
    "play": "C1 to C3; eighth notes in the song's tempo", "check": { "note": 36, "hold_s": 2 }, "is": [ "wobble" ],
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 3, "osc1.unison_detune": 12,
               "osc2.enabled": true, "osc2.wavetable": "square", "osc2.semitones": -12, "osc2.level": 0.5,
               "filter.cutoff_hz": 500, "filter.resonance": 0.35, "env1.sustain": 1, "env1.release_ms": 80,
               "lfo1.sync": "1/8", "fx.drive": 0.45, "master.volume_db": -12 },
    "routes": [ [ "lfo1", "filter.cutoff_hz", 0.25 ] ] },
  { "name": "Acid bass",
    "kinds": [ "acid", "squelch", "squelchy", "303", "bass", "bassline" ],
    "suits": [ "Wavetable drift", "Sample and hold", "Vowel opening", "Velocity colour", "Mod wheel lift" ],
    "play": "C1 to C3", "check": { "note": 36, "hold_s": 1 }, "is": [ "squelchy" ],
    "knobs": { "osc1.wavetable": "saw", "filter.cutoff_hz": 200, "filter.resonance": 0.7, "env1.attack_ms": 2,
               "env1.sustain": 0.6, "env1.release_ms": 60, "env2.attack_ms": 1, "env2.decay_ms": 1000,
               "fx.drive": 0.6, "master.volume_db": -9 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.6 ] ] },
  { "name": "Warm pad",
    "kinds": [ "pad", "ambient", "drone", "string", "choir", "atmosphere", "texture", "chord" ],
    "suits": [ "Late bloom", "Restless filter", "Trading layers", "Pumping", "Growing from the sub" ],
    "play": "chords, C3 to C5", "check": { "note": 60, "hold_s": 3 }, "is": [ "warm", "soft", "wide" ],
    "knobs": { "osc1.wavetable": "saw", "osc1.level": 0.5, "osc1.unison_voices": 5, "osc1.unison_detune": 15,
               "osc1.stereo_spread": 1, "osc2.enabled": true, "osc2.wt_pos": 0.33, "osc2.semitones": -12,
               "osc2.level": 0.4, "filter.cutoff_hz": 1100, "filter.resonance": 0.05, "env1.attack_ms": 900,
               "env1.decay_ms": 1500, "env1.sustain": 0.85, "env1.release_ms": 1500, "lfo1.rate_hz": 0.2,
               "fx.delay_mix": 0.15, "master.volume_db": -12 },
    "routes": [ [ "lfo1", "filter.cutoff_hz", 0.05 ] ] },
  { "name": "Supersaw lead",
    "kinds": [ "supersaw", "lead", "trance" ],
    "suits": [ "Singer's vibrato", "Wavetable drift", "Accented gate", "Dub echoes", "Mod wheel lift" ],
    "play": "C4 to C6", "check": { "note": 72, "hold_s": 1 }, "is": [ "bright", "wide" ],
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 7, "osc1.unison_detune": 28, "osc1.stereo_spread": 1,
               "osc2.enabled": true, "osc2.wavetable": "saw", "osc2.semitones": 12, "osc2.level": 0.35,
               "osc2.unison_voices": 5, "filter.type": "lp12", "env1.attack_ms": 3, "env1.sustain": 0.9,
               "env1.release_ms": 250, "fx.delay_mix": 0.2, "master.volume_db": -9 },
    "routes": [] },
  { "name": "Pluck",
    "kinds": [ "pluck", "plucky", "plucked", "arp", "arpeggio" ],
    "suits": [ "Pitch drop", "Pulse-width shimmer", "Octave-fifth halo", "Dub echoes", "Velocity colour" ],
    "play": "C3 to C6", "check": { "note": 60, "hold_s": 1 }, "is": [ "plucky" ],
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 3, "osc1.unison_detune": 8, "osc1.stereo_spread": 0.4,
               "filter.cutoff_hz": 900, "filter.resonance": 0.15, "env1.attack_ms": 1, "env1.decay_ms": 350,
               "env1.sustain": 0, "env2.attack_ms": 0.5, "env2.decay_ms": 200 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.4 ], [ "velocity", "filter.cutoff_hz", 0.1 ] ] },
  { "name": "Mellow keys",
    "kinds": [ "keys", "keyboard", "piano", "organ", "rhodes", "chord" ],
    "suits": [ "Singer's vibrato", "Late bloom", "Trading layers", "Singing resonance", "Dub echoes" ],
    "play": "chords, C3 to C5", "check": { "note": 60, "hold_s": 1 }, "is": [ "mellow" ],
    "knobs": { "osc1.wt_pos": 0.3, "osc2.enabled": true, "osc2.wavetable": "sine", "osc2.semitones": 12,
               "osc2.level": 0.3, "filter.type": "lp12", "filter.cutoff_hz": 1800, "filter.resonance": 0.05,
               "env1.attack_ms": 4, "env1.decay_ms": 1400, "env1.sustain": 0.25, "env1.release_ms": 350,
               "env2.decay_ms": 500, "master.volume_db": -9 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.15 ], [ "velocity", "filter.cutoff_hz", 0.15 ] ] },
  { "name": "Brass stab",
    "kinds": [ "brass", "stab", "horn", "trumpet", "chord" ],
    "suits": [ "Pulse-width shimmer", "Vowel opening", "Octave-fifth halo", "Dub echoes", "Velocity colour" ],
    "play": "chords, C3 to C5", "check": { "note": 60, "hold_s": 1 }, "is": [ "wide", "short" ],
    "knobs": { "osc1.wavetable": "saw", "osc1.unison_voices": 3, "osc1.unison_detune": 8, "osc1.stereo_spread": 0.9,
               "filter.cutoff_hz": 700, "filter.resonance": 0.1, "env1.attack_ms": 35, "env1.sustain": 0.7,
               "env1.release_ms": 120, "env2.attack_ms": 30, "env2.decay_ms": 350, "env2.sustain": 0.4,
               "master.volume_db": -12 },
    "routes": [ [ "env2", "filter.cutoff_hz", 0.3 ] ] },
  { "name": "Glass bell",
    "kinds": [ "bell", "glass", "glassy", "chime", "mallet" ],
    "suits": [ "Trading layers", "Rhythmic gate", "Accented gate", "Dub echoes" ],
    "play": "C4 to C6", "check": { "note": 72, "hold_s": 1 }, "is": [ "bright", "spacious" ],
    "knobs": { "osc1.wavetable": "sine", "osc1.level": 0.5, "osc2.enabled": true, "osc2.wt_pos": 0.5,
               "osc2.semitones": 31, "osc2.level": 0.3, "filter.enabled": false, "env1.attack_ms": 1,
               "env1.decay_ms": 3000, "env1.sustain": 0, "env1.release_ms": 2500, "env2.attack_ms": 0.5,
               "env2.decay_ms": 900, "fx.delay_mix": 0.2 },
    "routes": [ [ "env2", "osc2.level", 0.3 ] ] }
]
})json";

const OrderedJson& parsedGuide()
{
    static const auto parsed = OrderedJson::parse (guide);
    return parsed;
}

OrderedJson asSent (OrderedJson entry)
{
    entry.erase ("kinds");
    entry.erase ("suits");
    return entry;
}

std::string lowerCase (std::string text)
{
    for (auto& c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char> (c - 'A' + 'a');
    return text;
}

/** The words of a description, lower case: runs of letters and digits. */
std::set<std::string> wordsIn (const std::string& text)
{
    std::set<std::string> words;
    std::string word;
    for (const char c : lowerCase (text) + ' ')
    {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            word += c;
        else if (! word.empty())
            words.insert (std::exchange (word, {}));
    }
    return words;
}

/** The recipe's kinds that the words name, in the singular or the plural. */
std::set<std::string> kindsNamed (const OrderedJson& recipe, const std::set<std::string>& words)
{
    std::set<std::string> named;
    for (const auto& entry : recipe["kinds"])
    {
        const auto kind = entry.get<std::string>();
        if (words.contains (kind) || words.contains (kind + "s") || words.contains (kind + "es"))
            named.insert (kind);
    }
    return named;
}

/** The recipes a description asks for. One is left out when another meets the same words and more:
    "reese bass" is the Reese, not every bass, while "a reese and a pad" is both. */
std::vector<const OrderedJson*> recipesFor (const std::string& sound)
{
    const auto words = wordsIn (sound);
    std::vector<std::pair<const OrderedJson*, std::set<std::string>>> candidates;
    for (const auto& recipe : parsedGuide()["recipes"])
        if (auto named = kindsNamed (recipe, words); ! named.empty())
            candidates.emplace_back (&recipe, std::move (named));

    std::vector<const OrderedJson*> chosen;
    for (const auto& [recipe, named] : candidates)
    {
        const auto& mine = named;
        const auto outdone =
            std::any_of (candidates.begin(), candidates.end(),
                         [&mine] (const auto& other)
                         {
                             return other.second.size() > mine.size()
                                 && std::includes (other.second.begin(), other.second.end(), mine.begin(), mine.end());
                         });
        if (! outdone)
            chosen.push_back (recipe);
    }
    return chosen;
}

std::string guideFor (const std::string& sound)
{
    const auto chosen = recipesFor (sound);
    if (chosen.empty())
        return soundGuide();

    std::set<std::string> suited;
    for (const auto* recipe : chosen)
        for (const auto& technique : (*recipe)["suits"])
            suited.insert (technique.get<std::string>());

    const auto& whole = parsedGuide();
    auto techniques = OrderedJson::array(), recipes = OrderedJson::array(), otherRecipes = OrderedJson::array();
    auto otherTechniques = OrderedJson::object();
    const auto asked = lowerCase (sound);
    for (const auto& technique : whole["techniques"])
    {
        const auto name = technique["name"].get<std::string>();
        if (suited.contains (name) || asked.find (lowerCase (name)) != std::string::npos)
            techniques.push_back (technique);
        else
            otherTechniques[name] = technique["hear"];
    }
    for (const auto& recipe : whole["recipes"])
    {
        if (std::find (chosen.begin(), chosen.end(), &recipe) != chosen.end())
            recipes.push_back (asSent (recipe));
        else
            otherRecipes.push_back (recipe["name"]);
    }

    auto answer = whole;
    answer["techniques"] = std::move (techniques);
    answer["recipes"] = std::move (recipes);
    answer["more"] = {
        { "how",
          "Not shown in full: call get_sound_guide with names, a list of these. A less expected technique can "
          "surprise more, if it still fits the sound." },
        { "techniques", std::move (otherTechniques) },
        { "recipes", std::move (otherRecipes) }
    };
    return answer.dump();
}

ToolResult entriesNamed (const json& names)
{
    const auto& whole = parsedGuide();
    auto answer = OrderedJson::object();
    for (const auto& entry : names)
    {
        const auto name = entry.is_string() ? entry.get<std::string>() : entry.dump();
        bool found = false;
        for (const auto* section : { "techniques", "recipes" })
            for (const auto& candidate : whole[section])
                if (lowerCase (candidate["name"].get<std::string>()) == lowerCase (name))
                {
                    answer[section].push_back (asSent (candidate));
                    found = true;
                }
        if (found)
            continue;

        std::string known;
        for (const auto* section : { "techniques", "recipes" })
            for (const auto& candidate : whole[section])
                known += (known.empty() ? "" : ", ") + candidate["name"].get<std::string>();
        return { true, "The sound guide has no entry named " + name + ". It has: " + known + "." };
    }
    return { false, answer.dump() };
}
} // namespace

std::string soundGuide()
{
    auto whole = parsedGuide();
    for (auto& recipe : whole["recipes"])
        recipe = asSent (recipe);
    return whole.dump();
}

std::vector<std::string> tagsFor (const std::string& prompt, const nlohmann::json& measurements)
{
    constexpr std::size_t mostTags = 8;
    const auto& whole = parsedGuide();

    std::vector<std::string> tags;
    const auto add = [&tags] (const std::string& tag)
    {
        if (tags.size() < mostTags && std::find (tags.begin(), tags.end(), tag) == tags.end())
            tags.push_back (tag);
    };
    const auto words = wordsIn (prompt);
    for (const auto& recipe : whole["recipes"])
        for (const auto& kind : kindsNamed (recipe, words))
            add (kind);

    const auto within = [&measurements] (const std::string& measure, const OrderedJson& range)
    {
        const auto value = measurements.find (measure);
        return value != measurements.end() && value->is_number()
            && (range[0].is_null() || value->get<double>() >= range[0].get<double>())
            && (range[1].is_null() || value->get<double>() <= range[1].get<double>());
    };
    // One word each for brightness, attack, movement and width; the guide has more, and closer ones.
    for (const auto* word : { "dark", "bright", "punchy", "soft", "wobble", "moving", "mono", "wide" })
    {
        const auto& target = whole["targets"][word];
        bool met = true;
        for (const auto& [measure, range] : target.items())
            met = met && within (measure, range);
        if (met)
            add (word);
    }
    const auto rate = measurements.find ("movement_rate_hz");
    if (rate != measurements.end() && rate->is_null() && ! measurements.value ("pitch_movement_hz", json()).is_number())
        add ("static");
    return tags;
}

ToolResult getSoundGuide (const nlohmann::json& args)
{
    if (const auto names = args.find ("names"); names != args.end() && ! names->empty())
        return entriesNamed (names->is_array() ? *names : json::array ({ *names }));
    if (const auto sound = args.find ("sound"); sound != args.end() && sound->is_string())
        return { false, guideFor (sound->get<std::string>()) };
    return { false, soundGuide() };
}

} // namespace synombie::tools
