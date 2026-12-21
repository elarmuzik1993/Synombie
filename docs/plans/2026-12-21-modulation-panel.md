# Modulation panel

Approved by the user on 2026-12-21.

**Why.** Mod routes (ENG-05) could be made only by an agent, a preset or a saved project. Someone
at the plugin could not see them, or assign an LFO to a parameter by hand.

**What.** A column on the right of the editor, because the window is already about as tall as a
1080p screen. At the top a source menu, a target menu and Add; below, one row per route with its
amount (-1 to 1) and a remove button, scrolling when they do not fit.

- A new route starts at +0.25, so it is heard at once. Double-click sets an amount to 0.
- A row's source and target are fixed: remove it and add another to change them.
- The list follows the patch, whoever changed it: an agent, a preset, the DAW project.
- Adding a route that is already there, or a 17th, is refused with a message.
- No undo step, as for knob moves today.

**How.** `ui::ModulationPanel` compares the patch's routes with the ones it shows on a timer, and
edits them through `engine::PatchBinding::addModulation()` and `removeModulation()`, which the MCP
tools call too: `ui` never edits a patch itself (`docs/ARCHITECTURE.md`).

**Other approaches considered.**
- Right-click a knob to assign a source: faster, but the routes are never seen together. It can
  be added on top of this.
- Drag a source onto a knob, as in Vital: the nicest to use, and the most work. It belongs with
  the real interface design.
