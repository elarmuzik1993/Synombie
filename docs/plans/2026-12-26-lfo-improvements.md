# LFO improvements

Asked for by the user on 2026-12-26, before the interface is redesigned. Approved by the user the same day.

**Why.** The two LFOs (ENG-04) have four shapes and a rate in Hz, and restart with every note. A
wobble in time with the song needs a rate worked out from the tempo by hand, and is wrong when the
tempo changes. The new controls also decide how much room the redesign has to leave.

## What each LFO gets

| New parameter | Values | Default | Heard as |
|---|---|---|---|
| `lfo1.sync` | off, 8bar, 4bar, 2bar, 1bar, 1/2, 1/4, 1/8, 1/16, 1/32, dotted (`1/8d`) and triplet (`1/8t`) from 1/2 to 1/16 | off | One cycle lasts that long in the song's tempo; `rate_hz` is then not used |
| `lfo1.start` | note, free | note | Restarts with each note, or runs on and is the same for every voice |
| `lfo1.phase` | 0 to 1 | 0 | Where in its cycle it starts |
| `lfo1.fade_ms` | 1 to 10,000 ms, log | 1 (no fade) | How long it takes to reach full depth after the note |
| `lfo1.shape`, new options | random_step, random_smooth | sine | A new random level each cycle, held or glided to |

The defaults are what plays today, so every existing preset sounds exactly the same.

**More modulators (ENG-13):** `lfo3`, `lfo4` and `env3`, the same as the ones there are, each a mod
source. The limit of 16 routes goes to 32: eight sources would soon fill 16.

**A drawn shape** comes last and gets its own plan: points in the preset, a table handed to the audio
thread, a tool for the AI and a small editor.

## How sync behaves

| Situation | What it does |
|---|---|
| Playing, start = note | Starts at `phase` with the note and runs at the song's tempo |
| Playing, start = free | Its place comes from the song position, so it is on the grid and a bounce repeats |
| Tempo change | The rate glides, as a turned rate knob does today |
| Loop or jump in the song, start = free | Goes to the new place with a 5 ms fade (R14) |
| Stopped | Goes on at the last tempo |
| No tempo from the host, Standalone | 120 BPM; a tempo control for Standalone comes with the redesign |

A free LFO in Hz runs on a clock of its own, which restarts when the song starts, so bounces repeat.
Bars follow the host's time signature, 4/4 when it gives none.

## How it is built

- **Tempo:** `processBlock` reads the host's tempo and time signature once per block. `render` turns them
  and `sync` into the rate the voices already take, so step 1 changes nothing in `dsp`. The song
  position joins them in step 2, as plain numbers: `dsp` never sees JUCE.
- **`dsp::Lfo`** gets the phase, fade and random shapes. `dsp::VoicePool` keeps the free LFOs' shared
  phase.
- **Random** levels come from a seed and the number of the cycle, with nothing stored, so a render
  repeats (R37). The seeds are apart from the unison ones, or every reference render would change.
- **Offline renders** (`render::Note`) take a tempo, 120 by default. The ears use the song's, so the AI
  measures what the user hears.
- **Prototype first:** `reference/` gets each step before the C++, as the rest of the engine did.

## What to watch

1. **The AI's instructions are nearly full.** They are 3,287 characters and are cut at 4,096. The four
   new rows add about 700 for two LFOs, which just fits; LFO 3 and 4 and envelope 3 do not. Step 4
   therefore writes alike groups once (`lfo1/lfo2/lfo3/lfo4.sync`), which leaves more room than there is now.
2. **Menus are hard to extend later.** Hosts store an automated menu as a place between first and
   last option, so a new option moves every automation of it. Presets store names and are safe. The
   lists above should be complete before the first public build. If the drawn shape comes after
   that, it gets a switch of its own, not a new `shape` option.
3. **The window is already too tall** (1026 px). Two LFOs would grow from two controls each to five,
   then double. The LFOs share one panel with a tab each, and so do the envelopes. This is the one
   change to the generated knob page, made in step 1.
4. **CPU.** The mod matrix grows from 5 to 8 sources, worked out for every voice every 32 samples.
   That should be small, but the Windows PC was at 6 to 9% of its 10% budget before the reverb.
   It is measured there after step 4 is merged (user, 2026-12-27): on the M1 the step cost 0.1%.

## What the AI learns

The sound guide tells it to use `sync` for anything rhythmic, in place of its sums from BPM to Hz, and
the wobble, gate and pumping recipes move to it. New techniques: a slow random filter, vibrato-like
movement that fades in, and the same LFO free on a pad and per note on a bass. Variations move `sync`
to a neighbouring length, and leave `rate_hz` alone while it is not used.

With more sources than one technique needs, the guide spreads its techniques over them: rhythms on `lfo2`,
slow movement on `lfo3`, random on `lfo4`, swells on `env3`, and `lfo1` and `env2` for the recipe. So two can
play at once, on different targets, when movement or a surprise is asked for.

## Steps

Each is its own PR, with its tests, and can be played before the next one starts.

| Step | What | Done when |
|---|---|---|
| 1 (built) | Tempo sync (ENG-17), and the tabbed LFO and envelope panel | Every length is within 1% at 60, 120 and 174 BPM, any block size; a tempo change does not click |
| 2 (built) | Start, phase and fade (ENG-18); the song position reaches `dsp` | Free voices agree, note ones do not; a free LFO is on the grid after a loop; the first value matches `phase`; the fade reaches full depth on time |
| 3 (built) | Random shapes (ENG-19) | Two renders are identical; levels stay within -1 to 1 and spread evenly; no step in the smooth one |
| 4 (built) | LFO 3 and 4, envelope 3, 32 routes, shorter instructions | Each source moves each target; instructions under 4,096; CPU within budget on both machines |
| 5 | Drawn shape | [Its own plan](2026-12-27-drawn-lfo.md) |

Every step also passes the checks there are: no allocation on the audio thread, no click when a menu
changes mid-note (R95), ten presets still within 10% of the prototype, and older presets render the
same as before, bit for bit. The user listens to steps 1 to 3.

## Decisions (user, 2026-12-26)

1. **Sync is one menu, with "off" at the top.** Fewer controls than a switch and a menu, and the AI
   cannot set a length and forget to switch it on.
2. **A synced LFO restarts with each note by default,** as LFOs do now. Basses want that; pads can be
   set to free.
3. **Step 4 comes before the redesign,** as it decides the layout. It was planned for the product
   phase.

## Left out

- LFO rate or depth as a mod target, and one LFO moving another: useful, but a bigger change to the
  matrix.
- LFO to pitch (vibrato): pitch is no mod target today. It is the gap players will notice next, so it
  has [its own plan](2026-12-27-vibrato.md).
- Drag-and-drop routing and moving knobs belong to the redesign. For moving knobs the engine will
  have to publish the newest note's modulation, lock-free, about 30 times a second.
