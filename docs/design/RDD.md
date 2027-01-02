# SYNOMBIE RDD: requirements

_Design document, last exported 2026-12-15. Requirement IDs are defined in [RDD.md](RDD.md)._

## Product

SYNOMBIE is a wavetable synth plugin where you find a sound by describing it in a chat box instead of scrolling presets. The MVP exists to answer one question: do the AI-made sounds beat scrolling often enough to justify building the product?

**Positioning:** "Stop scrolling. Start describing." The chat sits where the preset browser usually is, and every AI change shows on the knobs and can be undone. The chat is optional: one switch turns it off, and SYNOMBIE is then a plain synth with knobs and presets.

**Vision:** a synth that learns its user's taste and surprises them. Every result is measured with the ears, tries something beyond the literal request, and teaches SYNOMBIE what this user keeps (Sound design, SND).

| User | Need | Phase |
| --- | --- | --- |
| Boris (tester and developer) | Compare OpenRouter, Ollama, Claude Code, Codex and Antigravity on the same prompts | MVP |
| Beatmaker who only uses presets | Get a usable sound fast, without learning synthesis or setting up AI accounts | Product |
| Beginner producer | See which knobs moved and why, to learn sound design | Product |

**MVP goal:** on 20 golden prompts, the best model gives a sound Boris would keep (rated 4 or 5 out of 5) for at least 14. The full go/no-go rule is in the test and evaluation plan.

Requirement IDs are stable. A requirement can change wording but never reuses an ID; a dropped one is marked Dropped.

## Scope

The MVP is a working plugin for one tester on his own machines; it is for judging sound quality, not for selling.

| Area | MVP (M0 to M4) | Product (P1 to P3, only after go) |
| --- | --- | --- |
| Synth engine | 2 wavetable oscillators with unison, 1 filter, 3 envelopes, 4 LFOs, mod matrix, drive, delay, reverb; about 70 parameters | Vital-class engine: noise, more oscillators, filters, FX and mod sources |
| Editor | Plain knob page generated from the schema | Vital-style editor with drag-and-drop modulation and live views |
| Chat | Built-in chat, one answer per turn, diff card with Accept, Reject and Undo; one switch turns it off | Chat-first start screen, example chips, A/B/C variations, plain-language replies |
| AI access | Bring your own key (OpenRouter, Claude, Gemini) or a local model (Ollama, LM Studio) | Sign-in to your own backend; keys and local models under Advanced |
| Agents | Local MCP endpoint for Claude Code, Codex and Antigravity | Hidden or off by default |
| Library | Automatic History, one-click save with prompt, model, measurements, tags and preview | Search by words and by sound, continue from a preset, share packs |
| Evaluation | 20 golden prompts, blind listening sheet, cost and time logs | Usage analytics in the public beta |
| Distribution | Local builds: standalone, VST3, AU | Signed installers, licence activation, updates, MONOLITHUB |

Out of scope for both phases: generating whole songs or MIDI, audio-to-preset matching from a reference track, and mobile builds.

## MVP functional requirements

There are 65 MVP requirements in 12 areas. Every one is a Must for the MVP; each acceptance test is what the test plan checks.

### Plugin and hosting (HST)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| HST-01 | Builds as standalone app, VST3 and AU from one JUCE 9 CMake project (the Synombie repo) | All three build on macOS; standalone and VST3 build on Windows and Linux |
| HST-02 | Loads and plays in Logic, Ableton Live, Bitwig, Reaper and FL Studio | Host matrix in the test plan all Pass, or a logged workaround |
| HST-03 | Plugin state (patch, chat history id) is saved and restored with the DAW project | Save project, reopen: patch identical, no audible difference |
| HST-04 | Several instances run in one DAW process without conflict | 4 instances, each edited by chat and MCP, none affects another |

### Synth engine (ENG)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| ENG-01 | 2 wavetable oscillators with level, coarse and fine tune, wavetable position and up to 16 unison voices with detune and spread | Unit tests per control; golden-file test against the Python reference |
| ENG-02 | 1 filter with lp12, lp24, hp12 and bp12 modes, cutoff 20 Hz to 20 kHz and resonance | Measured −3 dB point within 5% of cutoff for each mode |
| ENG-03 | 2 ADSR envelopes: env1 fixed to amplitude, env2 assignable | Attack and decay times within 10% of the knob value |
| ENG-04 | 2 LFOs with sine, triangle, saw and square, 0.01 to 40 Hz | Measured rate within 1% |
| ENG-05 | Mod matrix: sources env2, lfo1, lfo2, velocity and mod wheel to any modulatable parameter, amount −1 to 1 | Each source moves a target by the expected amount |
| ENG-06 | Drive (amount, mix; a low amount warms, a high one distorts), delay (time, feedback, mix) and master volume | Unit tests per control |
| ENG-07 | Knob changes are smooth with no zipper noise | Cutoff jump 100 to 10,000 Hz: largest step under 0.01 octave per sample |
| ENG-08 | Same preset sounds the same as the Python reference | Analysis features within 10% of the reference on 10 presets |
| ENG-10 | Pitch bend moves every voice's pitch, range set by `voice.bend_range_st` (0 to 24 semitones, default 2), smoothed with no zipper noise | Full bend up and down lands within 1 cent of the range; a bend sweep's largest pitch step under 0.01 semitone per sample |
| ENG-11 | Sustain pedal (CC 64, on at 64 and above): a note released while it is down keeps sounding until the pedal lifts; a sustained note played again restarts on its own voice | Unit tests: hold, release under pedal, pedal up, replay under pedal, all notes off clears it |
| ENG-15 | Reverb after the delay: decay (time to −60 dB), size, damping and mix, off at mix 0 (added by the user, 2026-12-22) | Matches the prototype; falls 60 dB in the decay asked for, or in the room's own ring (0.6 to 2.3 s by size) if that is longer, at every sample rate (the dampers shorten it by up to a quarter at 6 s); no click when a knob jumps; bit-identical output at mix 0 |
| ENG-16 | Output limiter after the master volume: a patch or chord that is too loud is turned down, never clipped; nothing below −0.3 dBFS is touched (after the user heard distortion, 2026-12-24) | Eight loud notes stay under the ceiling; below it the output is bit for bit the same; a loud low sine keeps its shape within 1% |
| ENG-17 | LFOs in time with the song: `lfo*.sync` sets how long one cycle lasts, from 8 bars to 1/32 with dotted and triplet lengths; off uses `rate_hz` (asked for by the user, 2026-12-26) | Every length within 1% at 60, 120 and 174 BPM, at any block size; a tempo change adds no click; without a tempo from the host, 120 or the last one told |
| ENG-18 | How an LFO starts: `lfo*.start` restarts it with each note or lets it run on with the song, the same for every note; `lfo*.phase` is its start point and `lfo*.fade_ms` its fade-in per note | Free voices agree and the others do not; a free synced LFO is on the song's grid after a loop or jump, without a click; the first value matches `phase`; the fade reaches full depth on time; at the defaults every render is unchanged |
| ENG-19 | Random LFO shapes: `random_step` holds a new level each cycle, `random_smooth` glides from each to the next | Two renders are identical; levels stay within -1 to 1 and spread evenly; the smooth one has no step; each note has its own levels, and a free one the same levels at the same place of the song |
| ENG-13 | More mod sources: `lfo3`, `lfo4` and `env3`, the same as the ones before them, and 32 routes in place of 16 | Each source moves each kind of target; patches that do not use them render bit for bit as before; the LLM instructions stay under 4,096 characters; CPU within NFR-03 |
| ENG-20 | A drawn LFO shape: `lfo*.shape` `drawn` plays 2 to 32 points over one cycle, each line bent or straight, with jumps where two share a place; a triangle until one is drawn. The AI draws with `draw_lfo`, people in a panel over the knobs (asked for by the user, 2026-12-27) | A note follows its points within 1%, bends too, at any block size; a jump takes no longer than a saw's; a new drawing mid-note neither clicks nor allocates; undo, Reject, presets and projects bring back the exact points; every mouse action works at 60, 100 and 150% window size, and a change by the AI shows while the panel is open; other patches render bit for bit as before |
| ENG-21 | An LFO that plays once: `lfo*.start` `once` plays from the start point to the end of the cycle with each note and stays there, so a drawn shape is an envelope with as many stages as wanted (asked for by the user, 2026-12-27) | Every shape ends on its last value and stays there, at any block size; a note played again while it sounds starts it again without a click; the other two options render as before |
| ENG-22 | Pitch as a mod target: `voice.pitch_st` (24 semitones up and down) for drops and jumps and `voice.tune_cents` (100 cents up and down) for vibrato, both for both oscillators and on top of the pitch wheel (asked for by the user, 2026-12-27) | A vibrato keeps to its depth within 1 cent and an envelope's fall to its curve within 1 cent, at any block size; a jump does not click; patches that do not use them render bit for bit as before |
| ENG-23 | A depth for each LFO: `lfo*.depth`, 0 to 1, scales everything that LFO moves. It is a mod target for every source but an LFO, so nothing moves itself in a circle; at 0 with the mod wheel routed to it, the wheel brings a vibrato in (asked for by the user, 2026-12-27) | The wheel brings in a vibrato without a step, at any block size; depth 0 is silent; an LFO to a depth is refused with the reason, by hand, by the AI and in a preset; at 1 every patch renders bit for bit as before |

### Parameter schema and presets (SCH)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| SCH-01 | One schema is the single source of truth for engine, UI, presets, tools and LLM | Removing a parameter from the schema removes it everywhere at build time |
| SCH-02 | Parameter ids are dotted paths with the unit in the name, e.g. filter.cutoff\_hz | Lint rule: every float id with a unit ends in its unit suffix |
| SCH-03 | Each parameter has type, default, range, unit, scale (lin or log), description and a modulatable flag | Schema validation test |
| SCH-04 | Presets are sparse, versioned JSON storing only non-default values | Round-trip test; file has format and version fields |
| SCH-05 | Presets from a newer version load, skipping unknown keys with a warning | Load a file with extra keys: loads, warning lists them |
| SCH-06 | Knob page is generated from the schema | Adding a parameter shows a new knob with no UI code change |

### Patch model, diff and undo (PAT)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| PAT-01 | Every edit is validated: unknown ids rejected with close-match suggestions, out-of-range values clamped and reported | Tool tests for unknown id, wrong type, out of range |
| PAT-02 | A batch of edits applies all or nothing | Batch with one bad value changes nothing |
| PAT-03 | One chat turn is one transaction and one undo step | Undo after a 5-change turn restores the whole previous patch |
| PAT-04 | Each turn produces a readable diff (old → new, with units) | Diff text matches the changes, e.g. "filter.cutoff\_hz 8000 → 2100 Hz" |
| PAT-05 | The user can Accept, Reject or Undo each AI turn; Reject restores the patch exactly | Reject test: patch bytes identical to before the turn |
| PAT-06 | Manual knob moves during a pending AI turn are kept, not overwritten | Move a knob mid-turn, then Accept: manual value stands |

### Built-in chat (CHT)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| CHT-01 | Chat panel inside the plugin with text input, the model's reply and the diff card | Manual check in every host |
| CHT-02 | A turn has budgets: 8 model steps, 24 tool calls and 120 s, with a Cancel button | Scripted model that loops: stops at the budget and reports why |
| CHT-03 | Network calls never run on the audio or message thread; the UI stays responsive | No UI stall over 50 ms during a turn |
| CHT-04 | The chat keeps context within the session so "darker" refines the last sound | Follow-up prompt edits the current patch, not a new one |
| CHT-05 | Errors (no network, bad key, rate limit, timeout) show a plain message and leave the patch unchanged | Fault-injection tests for each error |
| CHT-06 | Chat can be switched off and on with one toggle always visible in the editor; it is hidden until the user switches it on, and the choice is remembered across instances and sessions. With chat off the chat panel and diff card are hidden, the knobs and the mod routes take their width, no provider is called, and the synth, knobs, History, library and MCP work as before. Switching off during a turn cancels it and restores the patch | A new user sees no chat; switch on: panel there; switch off: panel gone, knobs and mod routes the full width, no provider request in a network capture while playing and editing; restart the host: still off; switch off mid-turn: patch as before the turn; switch on: panel back |
| CHT-07 | Once the chat is switched on (CHT-06) and with no API key for any provider, its place shows the user's AI apps (MCP-05) instead: their rows with the next step, a first sound to ask for, Save and Library, and a link to the built-in chat (an API key or a local model), whose provider settings have a way back. Which one the user chose is remembered on the computer, for every window; a conversation always shows when a window opens. Looking for a key never makes the system ask for a password, and the apps are looked for once each time they appear | With a fake key store, runner and settings: each case of the [design](../plans/2027-01-01-names-delete-no-key-view-design.md)'s table, a key saved or removed in another window, no key read, no app changed. By hand: a new user can see what to press |

### AI providers (PRV)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| PRV-01 | Two adapters: OpenAI Chat Completions and Anthropic Messages | Fixture tests for both wire formats |
| PRV-02 | Provider presets for OpenRouter, Ollama, LM Studio, Gemini and Claude, each with an editable base URL and model name | Each preset makes one successful tool-using turn |
| PRV-03 | Tool steps are non-streaming; only final text may stream | Request log shows stream off on tool steps |
| PRV-04 | A basic schema level without union types, coerced back by the tool layer | Same golden turn passes at full and basic levels |
| PRV-05 | A tool call printed as text is recovered | Fixture with a text tool call: parsed and run |

### MCP endpoint for agents (MCP)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| MCP-01 | Streamable HTTP endpoint at http://127.0.0.1:&#60;port>/mcp serving the chat's tools | MCP client lists exactly the chat's tools, plus list\_instances and undo |
| MCP-02 | Server instructions carry the same schema and workflow as the chat's system prompt | Text equality test |
| MCP-03 | One endpoint per process; list\_instances tool and an instance id on every call | Two instances addressed separately from Claude Code |
| MCP-04 | MCP edits appear live in the plugin and can be undone | Edit from Codex, Undo in the plugin restores |
| MCP-05 | The Connect panel connects Claude Code, Antigravity and Codex with a button, by their own setup commands and only after the user confirms; each app has one line that says how it stands, sign-in included, and a button for the next step; it tests the connection, and copies a line for a terminal when the button does not do. The first time a window opens, one question in the chat's place, or over the knobs while the chat is hidden, offers to connect every app that is found and not connected: its Connect stands for the confirmation of each, "Not now" changes nothing, and either is remembered on the computer | With a fake runner: the commands run, each failure told, nothing changed before the second press or when another DAW has the port, the token on the clipboard only; the question's answers and each reason not to ask in its [design](../plans/2027-01-02-first-question-design.md). By hand: each app connects by button and by line, and by the question |
| MCP-06 | MCP can be switched off; it is off until the user turns it on | Fresh install: port closed |
| MCP-07 | An agent can undo its own last edit with an undo tool; it never undoes a change the user made | Undo after an MCP edit restores the patch bytes; after a later knob move it is refused with a hint and the patch is unchanged |

### AI ears (EAR)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| EAR-01 | render\_and\_analyze renders a test note offline and returns brightness, attack, release, width, movement rate, pitch and a one-line summary | Feature sweeps in the test plan |
| EAR-02 | Timing is measured on a second render with LFO routes muted | 5 ms attack with filter LFO reads under 20 ms |
| EAR-03 | Analysis of one note takes under 1 s on the reference machine | Timed test |
| EAR-04 | Analysis never touches the live audio path | No allocation or lock on the audio thread during analysis |
| EAR-05 | Vibrato is measured: how far the pitch swings each way, in cents, and how often a second; 0 when it stands still, none when it cannot be told, as under wide detuned unison (2026-12-27) | 10 to 100 cents at 5 to 7 Hz within 3 cents and 5%, on a sine and a saw; detuned voices and level movement never read as vibrato |

### Sound design (SND)

The aim: results that surprise the user with something better than they imagined ([design note](../plans/2026-12-21-surprising-sounds.md)).

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| SND-01 | Listen and fix: the guide gives each descriptive word a measurement target; after an edit the agent renders it with the ears, compares it with the targets and adjusts, up to 3 rounds within the turn budgets (CHT-02) | Scripted model whose first try at "darker" misses: corrected to brightness at least 30% below the start; a target it cannot reach stops after 3 rounds and is reported |
| SND-02 | The guide teaches creative techniques beyond the recipes, and asks for one deliberate move beyond the literal request per answer, named in the reply | Guide test: at least 8 techniques, each naming valid parameter ids and mod routes; the move is judged in blind listening |
| SND-03 | make\_variations returns 2 to 8 versions of the current patch nudged within musical ranges, each with its measurements, a note of what changed and whether it kept the style or turned experimental; nothing changes until one is applied, as one undo step | Same seed, same variations; each valid and distinct; live patch bytes unchanged until apply; apply is one undo step; how far a route makes the pitch jump or fall is left alone, so a version stays in tune |
| SND-04 | Taste is learnt from what the user does as well as from ratings: each result records whether it was kept, undone, rejected, tweaked (the knob changes made after it), saved or loaded again, plus an optional thumbs up or down with a note; all of it is saved with its History entry and library preset, with the prompt, patch and measurements | Rate, tweak, save: the preset holds the rating, the note and the tweak's diff; a rejected or undone result is recorded as disliked, a saved or reloaded one as liked, without any rating |
| SND-05 | Each request gives the model up to 3 of the user's favourite presets closest to it as examples (from ratings and what the user did), and what they disliked to avoid; the user sees which were used and can clear what was learnt | With liked presets: the 3 closest are sent, none disliked sent as examples; after clearing, none are sent |
| SND-06 | The AI names a sound it finished; the name shows in the header, where the user can change it, and is suggested by Save | Scripted model: the header, Save and a reopened project show the name; Reject and Undo bring the old one back; an agent's undo works after naming; a name typed in the header is the sound's, and the window's own name (HST-04) is another |

### Wavetables (WT)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| WT-01 | set\_wavetable accepts a one-line expression and renders a normalised table | 6 valid scripts render; peak at 1.0 |
| WT-02 | Expressions run in a whitelist sandbox: no imports, attributes, loops or huge powers | 11 hostile scripts rejected |
| WT-03 | The expression is stored in the preset and re-rendered on load | Round-trip test |

### History and library (LIB)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| LIB-01 | Every AI result lands in the session History automatically | 10 turns give 10 History entries |
| LIB-02 | One click loads any History entry back | Load entry 3 of 10: patch identical to that result |
| LIB-03 | One click saves an entry as a preset with prompt, model, measurements, auto-tags, parent preset and a 4 s audio preview | Saved folder holds JSON plus preview file with all fields |
| LIB-04 | The library is plain files in a user-owned folder | Copy folder to another machine: presets load |
| LIB-08 | The chat and agents can list saved presets and load one by name | Save, change the patch, list, load: patch identical to the saved one; one undo brings back the patch from before the load; an unknown name is refused with close matches |
| LIB-09 | One button saves the sound heard now, whoever made it, under a name and tags the user types | By hand, by an agent and by the chat: the saved preset loads identical; a taken name replaces nothing and a free one is offered |
| LIB-10 | The user deletes a saved sound from the Library menu; it goes to the system's trash | The folder is in the trash and gone from the list; the playing sound is unchanged; Cancel changes nothing; a trash that refuses deletes nothing; the chat's sound can be saved again |

### Evaluation and logging (EVL)

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| EVL-01 | Every turn is logged: prompt, model, tool calls, tokens, time, result | Log entry per turn with all fields |
| EVL-02 | Eval harness runs the 20 golden prompts on a chosen model and saves patch, audio and measurements | One command produces the full result set |
| EVL-03 | Blind listening sheet hides which model made each result | Sheet shows only shuffled ids until scores are locked |
| EVL-04 | Report of cost and time per turn for each model | Report generated from logs |

### Installers and releases (REL)

For the test release (R1); REL-01 to REL-03 are the public one's.

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| REL-04 | An installer for each platform puts the standalone app and every plugin format where hosts look, with the licence and NOTICE, and can be taken out again | On a clean machine: a DAW finds the plugin after installing, without another download; after uninstalling nothing of ours is left but the user's own library and settings |
| REL-05 | A release comes from a tagged commit through one workflow, never from a developer's build folder | The version in the plugin, the installer's name and the tag agree; checksums and the source commit are in the release notes; pluginval, auval and the tests passed on the very files that were packed |
| REL-06 | An update keeps the user's work | Projects, presets and settings saved by every earlier release load with the same values; the installer never touches the library or settings folders |

## Non-functional requirements

| ID | Requirement | Acceptance test |
| --- | --- | --- |
| NFR-01 | The audio callback never allocates, locks or waits on I/O | Allocation tripwire in debug builds; handoff stress test in CI |
| NFR-02 | No data races or memory errors | ThreadSanitizer, AddressSanitizer and UBSan clean in CI |
| NFR-03 | CPU: one instance with 8 voices and 7-voice unison under 10% of one core at 48 kHz, 128 frames | Profiled on the reference Apple M1 Mac |
| NFR-04 | A typical chat turn finishes in under 30 s with a hosted model | Median from the eval logs |
| NFR-05 | Input tokens per turn stay under 10k at the MVP parameter count | Token report from EVL-04 |
| NFR-06 | API keys live in the OS keychain, never in presets, projects or logs | Grep presets, projects and logs for key patterns: none found |
| NFR-07 | MCP binds to 127.0.0.1 only, checks the Origin header and requires a per-install token, in a header or, from an app that can send none, in the address | Request from another host, a web origin or without token is refused |
| NFR-08 | Nothing leaves the machine except calls to the provider the user picked | Network capture during a turn shows one destination |
| NFR-09 | Platforms: macOS 13+ (Apple silicon and Intel), Windows 10+ x64 and Linux x64 (Ubuntu 22.04+ as the reference distribution) | Builds and host matrix on all three |
| NFR-10 | All code and dependencies are AGPLv3-compatible, and borrowed code is credited | Licence review before each phase gate; every borrowed file named in the repository's NOTICE |
| NFR-11 | Presets and logs are readable without SYNOMBIE (plain JSON) | Open in a text editor |

## Product-phase requirements

These are recorded now so the MVP design leaves room for them, but they are only committed after a go decision. Acceptance tests get written at that point.

| ID | Requirement | Phase |
| --- | --- | --- |
| ACC-01 | Sign-in from the plugin through the browser (email, Google, Apple); no API keys for normal users | P1 |
| ACC-02 | AI proxy on SYNOMBIE's own backend: plugin to server to provider | P1 |
| ACC-03 | Usage metering, monthly credits and rate limits | P1 |
| ACC-04 | Payments through a merchant of record that handles VAT | P1 |
| ACC-05 | Own keys and local models stay available under Advanced | P1 |
| UX-01 | Chat-first start screen: a single "Describe a sound…" box, no setup screens | P2 |
| UX-02 | Example chips: darker, more movement, wider, punchier | P2 |
| UX-03 | Three variations (A/B/C) per request to audition | P2 |
| UX-04 | Plain-language replies, with parameter detail on tap, and a before/after switch | P2 |
| UX-05 | Vital-style editor: oscillators, filter, envelopes, drag-and-drop modulation, live views | P2 |
| LIB-05 | Library search by words and by sound ("darker than this", "similar to this") | P2 |
| LIB-06 | Start a new chat from any saved preset | P2 |
| LIB-07 | Export and share preset packs, including through MONOLITHUB | P2 |
| ENG-09 | Larger engine; past about 150 parameters the LLM gets a group index and a describe\_params(group) tool | P2 |
| ENG-12 | Noise generator per voice: on/off, level and colour, mixed before the filter; its level is a mod target | P2 |
| ENG-14 | A third wavetable oscillator like the first two, within the CPU budget (NFR-03) | P2 |
| REL-01 | Signed and notarised macOS installer, signed Windows installer | P3 |
| REL-02 | Licence activation, crash reporting and update check | P3 |
| REL-03 | Factory presets in the Monolit Beatz style, made with the AI | P3 |

## Constraints and assumptions

**Constraints**

- C++20 with JUCE 9 (pinned in cmake/Dependencies.cmake), on the dsp-workspace template; the Python prototype is the reference for behaviour, not shipped code.
- Open source under AGPLv3 in the public Synombie repository. Own engine; GPLv3 code from Vital, Surge XT or Odin 2 may be reused where it helps, with credit (NFR-10).
- JUCE used under AGPLv3, so no JUCE licence fee.
- One experienced C++ audio developer; MVP estimate 9 to 14 weeks, not measured.

**Assumptions to confirm in M0**

- Boris has access to the five test DAWs on at least one Mac and one Windows machine, and to Bitwig and Reaper on one Linux machine.
- Logic, Ableton, Bitwig, Reaper and FL Studio allow a plugin to make outbound HTTPS calls and open a localhost port.
- A C++ MCP SDK (cxxmcp or cpp-mcp) can run inside a plugin, or a small hand-written Streamable HTTP server is enough for 8 tools.
- At least one model on Ollama with tool support handles the tools well enough to be worth testing.

## Open decisions

Six decisions are open and four are decided (PO-01, PO-02, PO-03, PO-06); none blocks the start of M0. Each has a recommended default that stands unless Boris changes it by the deadline.

| ID | Decision | Recommended default | Decide by |
| --- | --- | --- | --- |
| PO-01 | Platforms in the MVP | Decided: macOS, Windows and Linux. VST3 and standalone everywhere, plus AU on macOS | Start of M0 |
| PO-02 | Reference machine for CPU and timing tests | Decided: Boris's Apple M1 Mac (macOS) | Start of M1 |
| PO-03 | C++ MCP library | Decided in the M0 spike: a small hand-written server, no library (TDD "Local MCP endpoint") | Closed 2026-12-19 |
| PO-04 | Models to compare | 2 to 3 on OpenRouter, 1 to 2 on Ollama, plus Claude Code, Codex and Antigravity | Start of M4 |
| PO-05 | Go/no-go thresholds | 14 of 20 kept, one affordable model passes, turn under 30 s, faster than scrolling on 12 of 20 | Start of M4 |
| PO-06 | Licence | Decided: open source under AGPLv3, the licence JUCE requires; own engine, reusing GPLv3 code only with credit | Before P1 |
| PO-07 | Business model: own backend with credits, or bring-your-own key only | Own backend with credits | Go/no-go |
| PO-08 | Reuse Sledge Distortion clip types in the drive module | Yes, in P2 | Before P2 |
| PO-09 | Product name: SYNOMBIE | Keep as working name; check trademark before beta | Before P3 |
| PO-10 | Signing: whose Apple Developer account, and which Windows certificate | No Apple account yet: the first test release is unsigned on both (user, 2026-12-30). Monolit Beatz's account later; both signed for the public release | macOS: before R1 closes. Windows: before P3 |

## Document set

This RDD says what SYNOMBIE must do; the other four documents say how it is built, how it is checked, when, and how to work on it day to day. Each one refers to requirements by ID.

| Document | Answers | Owns |
| --- | --- | --- |
| This RDD | What must it do, and how do we know? | Requirement IDs, scope, open decisions |
| [TDD.md](TDD.md) | How is it built? | Components, interfaces, formats, threading |
| [TEST-PLAN.md](TEST-PLAN.md) | How is it checked? | Test levels, host and provider matrices, golden prompts, go/no-go |
| [PLAN.md](PLAN.md) | When, in what order? | Phases, gates, task checklists |
| [RUNBOOK.md](RUNBOOK.md) | How do I build and work day to day? | Toolchain, repo layout, build commands, CI, test setups, working rules |
| The original implementation plan (not in the repo) | Why these choices? | Background, sandbox results, sources (kept for reference) |

A change to a requirement is made here first, then carried to the other documents.
