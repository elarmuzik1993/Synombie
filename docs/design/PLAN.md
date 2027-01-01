# SYNOMBIE roadmap and tasks

_Design document, last exported 2026-12-15. Requirement IDs are defined in [RDD.md](RDD.md)._

## Phases at a glance

The MVP takes about 9 to 14 weeks and ends in a go/no-go decision; the product phase adds about 13 to 17 weeks and starts only after a go. These durations are estimates, not measured.

![The product phase starts only after the MVP passes go/no-go](img/roadmap.png)

Phases run in order. M2 now includes porting the ears, because saving presets with measurements and tags needs them; that adds about a week to the MVP compared with the earlier plan.

## MVP tasks

Five phases; each ends at a gate that must pass before the next starts. Requirement IDs in brackets refer to the RDD.

### M0 · Shell and spikes (1 to 2 weeks)

Gate: the plugin opens in every host, makes one real turn through OpenRouter and Ollama, and Claude Code turns a knob.

- [ ] Set up build machines for macOS, Windows and Linux (PO-01 decided: all three)
- [x] Turn the Synombie template copy into the SYNOMBIE instrument: identity, Standalone, VST3 and AU targets (HST-01)
- [x] CI on macOS, Windows and Linux with pluginval (HST-01)
- [x] Knob page generated from the schema (SCH-06)
- [ ] One background HTTP call each to OpenRouter and Ollama, reply shown in a text box (PRV-02, CHT-03)
- [x] MCP spike: pick the library and serve set\_params on 127.0.0.1 (MCP-01, PO-03)
- [x] Connect Claude Code and turn one knob (MCP-05)
- [ ] First pass of the host matrix, including network and localhost access (HST-02)

### M1 · Engine port (3 to 4 weeks)

Gate: reference test passes on 10 presets, real-time suite and sanitizers are clean, CPU within budget.

- [x] Port the schema and patch model: validation, batches, transactions, diff, undo (SCH-01 to SCH-05, PAT-01 to PAT-06)
- [x] Engine: oscillators with unison, filter, envelopes, LFOs, mod matrix, drive, delay (ENG-01 to ENG-06)
- [x] Log-domain smoothing on knob targets (ENG-07)
- [x] Pitch bend and sustain pedal (ENG-10, ENG-11), also in the Python prototype so ENG-08 covers them
- [x] LFOs in time with the song (ENG-17), the first step of the [LFO plan](../plans/2026-12-26-lfo-improvements.md)
- [x] An LFO that starts with each note or runs with the song, its start point and fade-in (ENG-18), the second step
- [x] Random LFO shapes, held or gliding (ENG-19), the third step
- [x] Four LFOs, a second mod envelope and 32 routes (ENG-13), the fourth step
- [x] A drawn LFO shape (ENG-20), the fifth step, by its [own plan](../plans/2026-12-27-drawn-lfo.md): the sound, `draw_lfo`, playing once (ENG-21), the drawing panel and two techniques in the sound guide
- [x] Pitch as a mod target (ENG-22), the first step of the [vibrato plan](../plans/2026-12-27-vibrato.md)
- [x] The ears measure vibrato (EAR-05), the second step
- [x] A depth for each LFO (ENG-23), the third step of the vibrato plan
- [x] Vibrato and pitch drops in the sound guide (SND-02), the last step of the vibrato plan
- [x] Real-time handoff with allocation tripwire; sanitizers in CI (NFR-01, NFR-02)
- [x] Sparse JSON presets, reading prototype files (SCH-04, SCH-05)
- [x] Reference test against the Python prototype (ENG-08)
- [x] Plugin state saved and restored with the DAW project (HST-03)
- [x] Profile CPU on the Apple M1 reference Mac (NFR-03, PO-02)

### M2 · Built-in chat and ears (3 to 4 weeks)

Gate: all five chat presets pass the provider matrix; Accept, Reject and Undo work; saved presets carry measurements and tags; a rating shapes the next answer.

Ahead of M2, over MCP ([design note](../plans/2026-12-21-surprising-sounds.md)):

- [x] Creative techniques in the guide, and one named move beyond the request per answer (SND-02)
- [x] Measurement targets for descriptive words in the guide, for agents to check against (SND-01)
- [x] make\_variations tool (SND-03)

In M2:

- [x] Chat panel with provider picker, model name and editable base URL (CHT-01, PRV-02)
- [ ] Both adapters with recorded fixtures; non-streaming tool steps; text tool-call fallback; basic schema level (PRV-01, PRV-03 to PRV-05)
- [x] Agent loop with budgets, Cancel and session context (CHT-02, CHT-04)
- [x] Plain error messages for each failure (CHT-05)
- [x] Chat on/off toggle in the editor header, remembered in the user settings; off hides the panel and makes no provider calls (CHT-06)
- [x] Diff card with Accept, Reject and Undo (PAT-04, PAT-05)
- [x] Port the ears, including the LFO-muted timing render, passing the ears accuracy cases (EAR-01 to EAR-04)
- [x] Keys in the OS keychain (NFR-06)
- [x] History of every result; load any entry (LIB-01, LIB-02)
- [x] Save to library with prompt, model, measurements, auto-tags and preview (LIB-03, LIB-04)
- [x] Turn log (EVL-01)
- [ ] Listen-and-fix rounds in the agent loop; make\_variations in the chat (SND-01, SND-03)
- [x] Taste signals: kept, undone, rejected, tweaked, saved, reloaded, and thumbs with notes, saved with History and the library (SND-04)
- [x] Favourite close presets sent as examples, shown to the user, clearable (SND-05)

### M3 · MCP for agents (1 to 2 weeks)

Gate: Claude Code, Codex and Antigravity pass the provider matrix; four instances stay separate.

- [x] All the chat's tools over Streamable HTTP, with its instructions (MCP-01, MCP-02)
- [x] list\_presets and load\_preset beside save\_preset, in the chat and over MCP (LIB-08)
- [x] undo tool for an agent's own last edit (MCP-07)
- [x] Origin check, per-install token, off by default (MCP-06, NFR-07)
- [x] One endpoint per process with list\_instances (MCP-03, HST-04)
- [x] Save button for the sound heard now, whoever made it (LIB-09)
- [x] The AI names the sound it finished (SND-06)
- [x] Delete a saved sound, to the system's trash (LIB-10)
- [ ] Connect panel: a button, a line and a self-test for Claude Code and Antigravity (built), an entry for Codex (MCP-05)
- [ ] Live feed of MCP edits, each undoable (MCP-04)
- [ ] Re-run the host and provider matrices

### R1 · Installers and test release

Added on 2026-12-27 (user); not in the estimates above. Ahead of the rest of M3 since 2026-12-30 (user): testers' builds already hold their keys and their MCP token safely. Its gate and tasks are in the [roadmap](../ROADMAP.md) (REL-04 to REL-06).

### M4 · Wavetables and evaluation (1 to 2 weeks)

Gate: the go/no-go decision is made and written down.

- [ ] Agree the models to compare and the go/no-go thresholds (PO-04, PO-05)
- [ ] set\_wavetable with the sandbox rules (WT-01 to WT-03)
- [ ] Calibrate golden-prompt targets on hand-made patches
- [ ] Eval harness: 20 prompts per model, saving patch, audio and measurements (EVL-02)
- [ ] Blind listening sheet (EVL-03), with the "better than I imagined" question
- [ ] Cost and time report per model (EVL-04, NFR-04, NFR-05)
- [ ] Run the evaluation, score blind, unblind

## Go/no-go gate

After M4, the product phase starts only if all four criteria in the test and evaluation plan hold: at least 14 of 20 prompts kept on the best model, the same on one affordable model, median turn under 30 s, and faster than scrolling on at least 12 of 20.

A go also needs two decisions made before P1 starts: the business model (PO-07) and the trademark check on the name (PO-09). The licence is settled: open source under AGPLv3 (PO-06). A no-go loops back: improve the prompt, tools or engine, then re-run M4.

## Product tasks

Committed only after a go. Requirement IDs refer to the product-phase table in the RDD.

### P1 · Backend and sign-in (4 to 6 weeks)

- [ ] Sign-in from the plugin through the browser: email, Google, Apple (ACC-01)
- [ ] AI proxy on SYNOMBIE's server; no keys on users' machines (ACC-02)
- [ ] Usage metering, monthly credits and rate limits (ACC-03)
- [ ] Payments through a merchant of record that handles VAT, such as Paddle (ACC-04)
- [ ] Own keys and local models under Advanced (ACC-05)

### P2 · Simple UI and editor (6 to 8 weeks)

- [ ] Chat-first start screen (UX-01)
- [ ] Example chips and A/B/C variations (UX-02, UX-03)
- [ ] Plain-language replies, detail on tap, before/after switch (UX-04)
- [ ] Vital-style editor (UX-05)
- [ ] Larger engine with grouped schema and describe\_params (ENG-09)
- [ ] Noise generator, four LFOs and a third envelope, a third oscillator (ENG-12 to ENG-14,
      [design note](../plans/2026-12-21-engine-additions.md))
- [ ] Sledge Distortion clip types in the drive module (PO-08)
- [ ] Library search by words and by sound; continue from a preset; share packs (LIB-05 to LIB-07)

### P3 · Release and beta (3 weeks)

- [ ] Signed and notarised installers for everyone, from R1's: Windows signing is what is left (REL-01)
- [ ] Licence activation, crash reporting, update check (REL-02)
- [ ] Factory presets in the Monolit Beatz style (REL-03)
- [ ] Website and docs; distribute through MONOLITHUB
- [ ] Public beta through the Discord: watch crashes, cost per user and retention, then launch

## First two weeks

The first two weeks are M0: prove the three things the sandbox could not test (real provider calls, DAW hosting, MCP inside a plugin) before writing the engine.

1. Platforms (PO-01) and reference machine (PO-02) are decided: macOS, Windows and Linux, measured on the Apple M1 Mac.
2. Turn the Synombie template copy into an empty SYNOMBIE instrument and get it through verify.sh and one CI run.
3. Build the knob page from a copy of the prototype schema.
4. Make one OpenRouter call and one Ollama call from a background thread.
5. Try the MCP libraries; keep whichever serves set\_params to Claude Code with the least code (PO-03).
6. Run the host matrix and record any host that blocks network or localhost.

If a host blocks network calls, the fallback is the standalone app plus MCP for that host; it does not stop the MVP.
