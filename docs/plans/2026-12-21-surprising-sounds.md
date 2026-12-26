# Surprising sounds: making sound design the strongest feature

Asked for by the user on 2026-12-21; requirements SND-01 to SND-05 in the RDD.

**Vision.** *A synth that learns its user's taste and surprises them* (user, 2026-12-21).

**Why.** The moment SYNOMBIE should win on: *it surprised me with something better than I
imagined.* Copying a recipe gives a correct sound, not a surprising one. Three things get there
together: the model checks what it made instead of guessing, it has creative moves and room to
try them, and it learns each user's taste from what they keep, undo, tweak and rate.

**Goals.** Results the user keeps, and some they would not have thought of. **Non-goals:**
training model weights in the MVP (hosted models cannot be trained by us; a local model could
be fine-tuned later from these records). **Anti-goals:** surprise that ignores the request (a
"Reese" that is not a bass), and random noise passed off as creativity.

## The parts

1. **Listen and fix (SND-01).** The guide gives each descriptive word a measurement target
   ("dark": brightness under a value; "wobbly": movement rate in a range). After an edit the
   agent renders it with the ears, compares, and adjusts, up to 3 rounds inside the turn's
   budgets (CHT-02). It steers instead of guessing.
2. **Creative techniques (SND-02).** A techniques section in the guide: moves to combine, not
   finished sounds (slow wavetable sweeps, velocity to brightness, oscillators modulated against
   each other, an LFO on the delay, detune and spread for width, env2 bursts). Each answer makes
   one deliberate move beyond the literal request and names it in the reply, so the user can
   keep it or undo it.
3. **Variations (SND-03).** `make_variations` nudges the current patch into 2 to 8 versions
   within musical ranges, measures each with the ears and notes what changed. The model (or the
   user) picks one; nothing changes until it is applied, as one undo step. Exploring becomes
   cheap, and the model picks from measured options instead of inventing everything.
4. **Taste signals (SND-04).** Few people click ratings, so what they do counts too: a result
   kept, saved or loaded again is liked; one rejected or undone is disliked; the knob changes
   made after it are the most telling part (what the model got wrong). Thumbs up or down with
   an optional note add to it. All of it is saved with the History entry and the library preset,
   with the prompt, patch and measurements. Every session teaches it without asking.
5. **Taste (SND-05).** For each request the model is given up to 3 of the user's favourite
   presets closest to it as examples, and steers away from what they disliked. The user sees
   which examples were used and can clear what was learnt. The records stay the user's, as plain
   files, so a better model uses them on day one; they also make a training set for a local
   model later.
6. **Judging surprise.** The blind listening sheet (EVL-03) asks a second question per result:
   *better than I imagined?* Whether it joins the go/no-go criteria is decided with the other
   thresholds before M4 (PO-05).

## When

| Part | Milestone | Why then |
| --- | --- | --- |
| SND-02 techniques | Now, ahead of M2 | The guide is served over MCP already |
| SND-03 variations | Now over MCP, the chat in M2 | Uses the ears and the patch model, both built |
| SND-01 listen and fix | Targets in the guide now; the loop in M2's agent loop | Agents over MCP can loop today |
| SND-04 taste signals | M2, with History, the diff card and the library | They see keep, undo and save |
| SND-05 taste | M2, once the library exists | Needs liked presets |

## Left to the builder

The target values per word (calibrate them on hand-made patches, as for the golden prompts);
the variation ranges per parameter; how "closest" is measured (tags and words first, by sound
later with LIB-05); the tool's exact arguments, written into the TDD's tool list when built.
