# The Monolit Beatz look: design

_The look, the layout, "red means changed" and a chat hidden by default were approved by the user in chat, 2027-01-02. The
points under "My calls, to check" came up while writing this down and were not._

## Why

SYNOMBIE still wears JUCE's default look. Before testers get it, it should look like a finished plugin from the makers of Sledge
Distortion and Model 51 X, and be as easy to read as the user's reference picture.

**Goals:** the Monolit Beatz colours and logo; one card for each part of the synth; what the AI changed seen at a glance; the knobs
first, with the chat one press away.

**Not now:** an on-screen keyboard, Redo, "Hear before" (all in the reference, none in the synth: roadmap items); live views and
drag-and-drop modulation (UX-05); new parameters.

**It fails if** a knob is harder to read or find than today, if red stops meaning "changed", or if a new user no longer
finds out that an AI can make the sounds.

## What the user sees

At the first opening, the chat hidden and the cards over the full width:

```
+------------------------------------------------------------------+
| SYNOMBIE  [Midnight Reese]  Save Library History  Connect  Chat o|
+------------------------------------------------------------------+
| OSC 1 (on)   [saw v]         | OSC 2 (on)   [basic shapes v]     |
| FILTER (on)  | AMP ENV / MOD 1 / MOD 2  | LFO 1 / 2 / 3 / 4      |
| DRIVE | DELAY | REVERB                  | VOICE | MASTER         |
| MOD ROUTES                                               [+ Add] |
| LFO 1 > Cutoff   ------====------   +0.35                     x  |
+------------------------------------------------------------------+
| status line                                        MONOLIT beatz |
+------------------------------------------------------------------+
```

With the chat on, a column as high as the window opens at the right and the cards reflow into the width that is left. The window
keeps its size.

### Colours

| Use | Colour |
|---|---|
| Brand, changed by the AI, the main button (Send, Accept, Connect) | `#FF0044`, as the logo and Sledge |
| Window, card, card's line | `#0A0A0A`, `#1A1A1A`, `#2E2E2E`, as Monolithub |
| Text, values, captions | `#FFFFFF`, `#C0C0C0`, `#999999`, as Monolithub |
| A knob at rest: ring and pointer | silver, `#C0C0C0` |
| A problem | amber, `#E09B2D`: never red |
| Connected | green, `#4ECF7A` |

Flat: no textures, no metal. A switch or a tab that is on is silver, not red. The one other red at rest is the logo.

### Red means changed

A knob, menu or route that the AI changed has a red ring and a red value, and its line on the diff card is red too. Accept, Reject or
turning that knob by hand puts it back to silver. What does nothing in the patch stays dimmed, as today.

### The chat is hidden until asked for

- The chat switch is off until the user turns it on; the choice is remembered, as today (CHT-06 changes from "on by default").
- A choice saved before this stays: whoever has `"chat": true` in `settings.json` still opens with the chat.
- Off still means off: no provider is called. MCP and its switch are not touched.

## Approaches

1. **One look for the whole editor, then the layout (picked).** One `LookAndFeel` and one table of colours that every panel reads, in
   a first PR; the cards, the routes and the chat's column in a second. Each can be seen and judged alone, and knobs still come from
   the schema.
2. **A painted background with film-strip knobs, as Model 51 X.** The closest to that plugin, but a new schema row could not add its own
   knob (SCH-06), and it blurs between 60 and 150%.
3. **A web view from the reference's HTML.** The quickest copy, but it brings a browser into every DAW on three platforms, and the
   editor's tests would start again.

## My calls, to check

1. **The first question comes up over the cards.** It lives in the chat's area, so with the chat hidden it would never be asked and a new
   user would not learn about the AI. While the chat is hidden it opens once as a small panel at the right, over the cards, with the same
   words, answers and rules. After an answer it goes, and the status line says to press Connect.
2. **Changes made by an AI app turn red too.** With the chat hidden, Claude Code, Antigravity and Codex are how most sounds will be made. They
   have no Accept, so theirs stay red until the next change by an AI or until the knob is turned.
3. **The logo says "beatz"**, as on the website; Sledge's says "beats". It is a picture in the plugin at the lower right. `NOTICE` says
   that the name and logo are trademarks and not under the AGPL.
4. **Inter is the typeface,** as in Monolithub (Open Font License, listed in `NOTICE`), so text is as wide on all three platforms.
5. **A card's main menu goes in its header** (wavetable, filter type, LFO shape), as in the reference. That is what lets both oscillators
   fit side by side with the chat open.

## Constraints

- Knobs, names and menus are generated from the schema; no parameter id changes; no work on the audio thread.
- 60 to 150%, one scale. At 100% the window is no higher than 820, so that it fits a 1440 x 900 screen inside a DAW.
- Every function of today stays: tabs, Edit shape, route amounts, Save, Library, History, ratings, the Connect panel.
- Text on its background has a contrast of at least 4.5:1, and the changed state also shows by a thicker ring, not by colour alone.
- `#FF0044` on a card has 4.42:1, so small red text is `#FF3366`, Sledge's lighter red (4.9:1). White on a `#FF0044` button has 3.94:1:
  enough for large bold text only (3:1), so those buttons have bold labels of at least 19 px at 100%, or near-black ones (5:1).

## Order

1. #102 (the first question) and #98 (one sound name in the header; it has conflicts) merge first: both change the same files.
2. PR 1, `feat/monolit-look`: colours, typeface, knobs, logo.
3. PR 2, `feat/editor-layout`: the cards, the routes below, the chat's column, hidden by default, the question over the cards.
4. PR 3, `feat/ai-changes-in-red`: red for what the chat and the AI apps changed.

Each changes its rows in the RDD (CHT-06, CHT-07, MCP-05) and the TDD ("Chat off", "Window size"). All come before the test release.

## Left to the builder

Exact sizes, spacing and the knob's drawing; how the engine tells the editor which knobs an AI app changed; whether the logo is a
PNG or drawn as a path.
