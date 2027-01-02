# Test outcome: matching a two-layer bass from a recording

An agent over MCP was asked to rebuild a recorded bass with SYNOMBIE, on 2027-01-01 and 02, in a
DAW on the M1 Mac. This is what stopped it, with the cause in the code, and what to change.
Nothing here is approved or scheduled yet.

## Outcome

- **Two instances, one layer each:** the closer result (user, by ear).
- **One patch with both layers:** not as close as the two (user, by ear). It met most level and
  brightness targets and still lost, so those measures do not capture what was missing.
- **Main finding:** expression wavetables (WT-01, planned in M4) would remove most of what blocked
  the single patch. By calculation, two formulas inside the TDD's limits hold both layers' tone.
  Not yet heard or tried in the engine.

## The target

A 3.2 s mono-like phrase: F1, C#1, D#1, D#1, F#1, C1 (MIDI 29, 25, 27, 27, 30, 24). The user
supplied it twice, the second time without the sub. The recordings are the user's and are not in
the repo; the numbers below are enough to repeat the work.

| | Sub | Voice |
|---|---|---|
| Partials, dB | 1 to 5: 0, -13, -19, -28, -38 (F1) | 18 to 29: -34, -23, -14, -7, 0, -24, -4, -11, -4, -14, -23, -36 (mean of four notes) |
| Follows the note | yes | yes: centre at harmonic 23 on every note (1010 Hz on F1, 760 Hz on C1) |
| Pitch at the start | falls from about 150 Hz to 44 Hz in about 50 ms | does not move |
| Level, F1 | -10 dB RMS | about 16 dB under the sub |

The voice sounds like a throaty buzz. Its partials fit one tone at harmonic 23 whose pitch and
level both move once per cycle of the note: audio-rate modulation, not a formant.

## What blocked it

| # | Limit | Cause in the code | Effect |
|---|---|---|---|
| 1 | No way to draw a spectrum | `custom` plays a sine until WT-01 | The voice had to be faked with a tuned-up sine and two LFOs |
| 2 | Pitch modulation moves both oscillators | `VoicePool::pitchCents` is added to each in `renderOscillators` | The sub's drop and the voice's wobble reach both layers |
| 3 | Pitch stops at 24 semitones, routes summed | the clamp in `VoicePool::pitchCents`; confirmed by rendering two +24 routes | Harmonic 23 is 54.2 semitones up and a knob gives 36; the other 18.2 leave about 6 for a 24-semitone drop |
| 4 | LFO rate stops at 40 Hz, does not follow the note and is no mod target | `lfo*.rate_hz` in `src/schema/Schema.cpp` | The buzz was fixed at 38.9 Hz, exact on D#1 only |
| 5 | One filter for both oscillators | one `filter` per voice (ENG-02) | The sub wanted 57 Hz, the voice 574 Hz |

Limits 2 to 5 matter here mostly because of limit 1.

## What slowed the agent

- **It cannot hear the target.** No tool measures a WAV or compares one with the patch. The agent
  wrote its own analyser outside SYNOMBIE, and the first version misread a 24-bit file.
- **The ears give no partials.** `render_and_analyze` returns a centroid, and two different
  spectra can share one. The voice was first taken for a formant because of this.
- **It cannot render one layer.** Checking a layer meant switching the other oscillator off and on
  in the user's live patch, each an undo step.
- **The ears give no pitch over time**, so the pitch drop was never confirmed in the synth.
- **`formant` is not what its name suggests.** `sin(x) * sin(x * (1 + 8t))` is two partials, at
  harmonics 8t and 8t + 2, and a cycle that joins cleanly only where 8t is whole (0.5, 0.625,
  0.75). The guide does not say so. The agent took it for a smooth peak, and the combined patch
  sits at 0.73, between two clean positions. That may be part of why it sounded worse.

## What to change, in order

1. **WT-01 to WT-03, ahead of the rest of M4.** These formulas are inside the limits (400
   characters, 120 nodes) and need no LFO, no pitch offset and no filter:
   - Voice, 97 characters, 87 nodes, osc at 0 semitones:
     `(1+0.19*cos(tau*x+4.52)+0.46*cos(tau*2*x+4))*sin(tau*23*x+2.05*sin(tau*x)+0.76*sin(tau*2*x-0.84))`.
     Partials 18 to 29: -26, -16, -13, -7, 0, -17, -3, -7, -7, -12, -16, -22 dB.
   - Sub, 83 characters, 78 nodes:
     `sin(tau*x)+0.22*sin(tau*2*x)+0.11*sin(tau*3*x)+0.04*sin(tau*4*x)+0.013*sin(tau*5*x)`.
     Partials 1 to 5 as the target.

   The buzz then follows the note, and the filter is free for the voice.
2. **Pitch per oscillator as a mod target** (say `osc1.pitch_st` and `osc2.pitch_st`, new ids), so a
   sub can drop under a voice that stays put. Until then, fading the voice in over the first 50 ms
   may hide the drop.
3. **Ears that match a target:** measure a WAV, list the strongest partials with their harmonic
   numbers, and report the differences from the patch. Add a choice of oscillator to
   `render_and_analyze`, and pitch over time.
4. **Say in the sound guide what `formant` does** and which positions are clean. The guide is near
   its size limit for some answers (`SoundGuideTests.cpp`).
5. **Later, only if sounds still need it:** LFO rate as a ratio of the note, FM between the
   oscillators, a filter per oscillator. Each costs CPU (NFR-03) or parameters in the instructions.

## How to test it again

Done when one patch sounds as close to the user as the pair does. Before asking the user:

- The partials above within 3 dB for those over -15 dB, on MIDI 24, 27 and 30.
- The sub falls two octaves in about 50 ms while the voice's centre stays within 1 semitone.

## The patches

Values not listed are at their defaults. `a > b: n` is a mod route. None was in the library when
this was written; the values include the user's own tweaks.

**Throat Buzz** (voice): osc1 off; osc2 on, `sine`, 36 st, level 0.35; filter `lp24`, 573.6 Hz,
resonance 0.179; env1 40 ms attack, sustain 1, 100 ms release; env2 0.5 ms attack, sustain 1,
20,000 ms release; lfo1 and lfo2 `drawn`, 38.9 Hz; reverb mix 0.06, decay 600 ms, size 0.3.
Routes: env2 > voice.pitch_st: 0.3797, lfo1 > voice.pitch_st: 0.0535, lfo2 > osc2.level: 0.203.

**Drop Sub**: osc1 `saw`, level 1; filter `lp12`, 57.2 Hz, resonance 0; env1 2 ms attack, 172 ms
decay, sustain 1, 276 ms release; env3 0.5 ms attack, 110 ms decay, sustain 0; master 0 dB.
Routes: env3 > voice.pitch_st: 0.5, env3 > filter.cutoff_hz: 0.2.

**Throat Drop Bass** (both in one, rejected): osc1 `basic_shapes` at 0.14, level 0.67; osc2 on,
`formant` at 0.73, 24 st, level 0; filter `lp24`, 573.6 Hz, resonance 0.179; env1 2 ms attack,
sustain 1, 276 ms release; env2 25 ms attack, sustain 1, 100 ms release; env3 as in Drop Sub; lfo1
and lfo2 as in Throat Buzz, lfo2 depth 0; reverb mix 0.03, decay 600 ms, size 0.3; master -2 dB.
Routes: env3 > voice.pitch_st: 0.5, lfo1 > voice.pitch_st: 0.02, env2 > osc2.level: 0.42,
lfo2 > osc2.level: 0.35, env2 > lfo2.depth: 1.

The drawn LFOs, 32 points over one cycle, with u from 0 to 1:

- lfo1: `(1.54 cos(tau u) + 1.15 cos(2 tau u - 0.84)) / 2.57`
- lfo2: `0.19 cos(tau u + 4.52) + 0.46 cos(2 tau u + 4.00)`, scaled to run from -1 to 1
