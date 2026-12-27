# Usability pass on the window

Asked for and approved by the user on 2026-12-26.

**Why.** The window is 1288 x 1026 px and cannot be resized. A 13-inch MacBook shows 900 px at its usual
setting and many Windows laptops 768, less the DAW's own bars, so Send and MCP can be off the screen.
Knobs, menus and routes carry internal names (`wt pos`, `lp24`, `filter.cutoff_hz`), and a knob that does
nothing looks like any other. This pass fixes those; the look stays as it is until the redesign (UX-05).

## The window

```
+--------------------------------------------------------------------+
| SYNOMBIE  hint                 [Connect] [History] [Library] [Chat] |
+----------------------------------------------+---------------------+
| OSC 1                                        | MODULATION     2/16 |
| OSC 2                                        |  LFO 1 > Cutoff     |
| FILTER            AMP ENV | MOD ENV          +---------------------+
| LFO 1 | LFO 2                                | CHAT    OpenRouter v|
| DRIVE   DELAY   REVERB        VOICE  MASTER  |  transcript, diff   |
|                                              |  [prompt]    [Send] |
+----------------------------------------------+---------------------+
```

- **The chat moves to the right,** under the mod routes, where most of the column is empty today. The
  column grows from 300 to 360 px. With the chat off the routes fill it.
- **MCP folds into a Connect button** beside History and Library. It is set up once and then takes 114 px
  for nothing. The button shows whether it is on.
- **The chat's provider, address and model fold** into one line that opens on a click.
- That makes 1268 x 720 px, 30% less height, chat on or off.
- **It resizes by scaling,** 60 to 150% at a fixed shape, by dragging the corner. The size is a user
  setting like the chat switch, not part of the preset or the project. It never opens larger than the
  screen.

## Names

- Each schema row gets a display name, and each menu option too: `osc1.wt_pos` is "Position",
  `filter.type` "Low-pass 24 dB", `random_step` "Random steps". A row without one gets it from its id, so a
  new parameter still shows up with no change to the UI (SCH-06).
- The knobs, the mod routes and the chat's diff card use them.
- **Hosts see them too,** with the group: "Osc 1 Position" in an automation lane. Ids do not change, so
  projects, presets and automation are safe.
- The AI keeps the ids, in the chat and over MCP. Its instructions do not grow.

## Grouping

- The on/off switch of an oscillator or the filter goes into its box's title.
- `env1` and `env2` become "Amp env" and "Mod env" ("Mod env 1" since there is a second). The effects split into Drive, Delay and Reverb.
- **What does nothing is dimmed** but can still be turned: an oscillator or filter that is off, detune
  and spread with one voice, an effect whose mix is 0 (not the mix itself), and
  the position in a wavetable of one shape. An LFO with no route is
  dimmed too, which today is the easiest way to turn a knob and hear nothing.
- An LFO's fade reads "off" at its lowest, not "1.00 ms".

## Example chips (UX-02)

"Darker", "Wider", "More movement" and "Punchier" above the prompt. A click writes the words into the
prompt, after anything typed there; the user still presses Send, so no click costs a model call by itself.
They hide while the provider's settings are open, which take their room.

## Steps

Each is its own PR, with its tests, a picture of the window, and can be used before the next one starts.

| Step | What | Done when |
|---|---|---|
| 1 (built) | The window: chat on the right, Connect button, scaling | At 100% it is at most 720 px tall, chat on or off; every control is inside it at 60, 100 and 150%; the size comes back in a new instance; pluginval passes |
| 2 (built) | Names | No control, route or diff row shows an id; every parameter's host name is unique; ids, presets and saved states are unchanged; the AI's instructions are the same text |
| 3 (built) | Grouping and dimming | Each case above dims and comes back, also when the host or the AI moves the knob; a dimmed knob still turns |
| 4 (built) | Example chips | A click fills the prompt and sends nothing |

LFO 3 and 4 and envelope 3 (step 4 of the [LFO plan](2026-12-26-lfo-improvements.md)) then need a tab each
and no more room.

## Left out

- A new look, drag-and-drop routing, moving knobs and live views: the redesign (UX-05).
- The chat-first start screen (UX-01), and a before/after switch (UX-04).
- A keyboard strip for Standalone.

## Decisions (user, 2026-12-26)

1. **Chat on the right,** in a column 360 px wide, instead of the wide strip below. It is what makes the
   window fit, and the first wireframes had it there.
2. **Resizing scales everything,** rather than giving some parts more room. Simpler, and it carries
   over to the redesign.
3. **Hosts show the new names.** Done before a public build, or users would see the names in their
   DAW change.
