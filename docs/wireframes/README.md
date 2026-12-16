# Editor wireframes

These are the first greyscale wireframes of the SYNOMBIE editor for the MVP, made on 2026-12-16.
They are a starting point for discussion, not a spec. Requirement IDs refer to
[design/RDD.md](../design/RDD.md).

The live canvas, which is editable and has a clickable prototype, is
[SYNOMBIE editor wireframes](https://claude.ai/artifact/GR9d6pqxvgDFdN9bRsr218). It is private
to its owner.

All four screens are drawn at a 1200 × 760 plugin window.

| Screen | What it shows | Milestone and requirements |
| --- | --- | --- |
| ![Editor, chat on](1-editor-chat-on.png) **1 · Editor, chat on** | The knob page from the schema: OSC 1 and 2, Filter, Env 1 and 2, LFO 1 and 2, FX, Master, the mod matrix and a keyboard strip. The chat panel shows one finished turn: the turn budget, the reply, the ears summary, and a diff card with Accept, Reject and Hear before. The knobs the AI moved are blue. | M2 · CHT-01, CHT-02, MCP-04, EAR-01 |
| ![Editor, chat off](2-editor-chat-off.png) **2 · Editor, chat off** | The Chat switch in the header is off, so the chat panel is gone and the knob page fills the window. This is also the M0 knob page. | M0 SCH-06 · M2 CHT-06 |
| ![History and save](3-history-and-save.png) **3 · History and save** | The session History, with Load on each entry. The save form has the name, folder, auto-tags, the stored prompt, model and measurements, the parent preset and the 4 s preview. | M2 · LIB-01 to LIB-04 |
| ![Connect](4-connect.png) **4 · Connect** | The AI provider: presets, editable base URL, model, a key kept in the keychain, schema level, and Test connection. MCP: off by default, with the port, token, instance and setup lines to copy. | M2 PRV-02, PRV-04, NFR-06 · M3 MCP-05, MCP-06 |

## What is placeholder

- Model names, the port and the token are shown as `[model]`, `[PORT]` and `[TOKEN]`.
- The Codex and Antigravity setup lines will be settled in the M3 spike. The Claude Code line follows
  `claude mcp add --transport http`.
- Parameter values, measurements and History entries are example data.
- The keyboard strip is only for the Standalone build.

## Source

`source/*.dc.html` holds each screen's source, in the canvas's Design Component format.
These files need the canvas runtime (`support.js`) to render. They are kept so that a later
revision starts from them, not to be opened directly. Change the canvas, then export the PNGs again.
