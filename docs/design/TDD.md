# SYNOMBIE TDD: technical design

_Design document, last exported 2026-12-15. Requirement IDs are defined in [RDD.md](RDD.md)._

## Architecture

The built-in chat and the agents reach the sound through the same tool registry, and the audio engine only reads what the patch model publishes. Requirement IDs refer to the RDD.

![Every AI edit goes through the tool registry; the audio thread only reads](img/architecture.png)

Manual knob moves on the knob page go straight to the patch model as their own undo steps; they do not pass through the tool registry.

## Components

Eleven components, all in one C++20/JUCE 9 plugin binary. The tool layer is the only way the chat or an agent can change the sound, and the audio engine only reads published state.

| Component | Responsibility | Thread | Serves |
| --- | --- | --- | --- |
| Parameter schema | Defines every parameter once; generates the knob page, the LLM schema and preset keys | Build time and message | SCH-01 to SCH-06 |
| Patch model | Holds the current patch; validates, applies batches, records transactions, diffs and undo | Message | PAT-01 to PAT-06 |
| Tool registry | The tools; same handlers for chat and MCP | Worker, marshalled to message | MCP-01, PRV-04 |
| Agent loop | Runs one chat turn with budgets; leaves the transaction open for Accept or Reject | Worker | CHT-02, CHT-04 |
| Provider adapters | Build and parse OpenAI Chat Completions and Anthropic Messages requests | Worker | PRV-01 to PRV-05 |
| MCP server | Streamable HTTP on 127.0.0.1; routes calls to an instance's tool registry | Network worker | MCP-01 to MCP-06, NFR-07 |
| Real-time handoff | Publishes knob targets and structure swaps to the audio thread without locks | Message to audio | NFR-01, ENG-07 |
| Audio engine | Oscillators, filter, envelopes, LFOs, mod matrix, FX | Audio | ENG-01 to ENG-08 |
| Ears (analyser) | Offline engine copy that renders a test note and measures it | Worker | EAR-01 to EAR-04 |
| Library | History and saved presets on disk | Worker for I/O | LIB-01 to LIB-04, LIB-09, LIB-10 |
| UI | Knob page, chat panel, diff card, chat on/off toggle, the AI apps in the chat's place, History, Save box, Connect panel | Message | CHT-01, CHT-06, CHT-07, LIB-09, LIB-10, MCP-05 |

The Python prototype (now `reference/` in the repository) implements the same split; each C++ component is a port of its Python module and must pass the same tests. The code modules each component lives in, and which may use which: [ARCHITECTURE.md](../ARCHITECTURE.md).

## Parameter schema and preset format

The schema is a single C++ table compiled into the plugin. Everything else is generated from it (SCH-01).

**Parameter record**

| Field | Example | Notes |
| --- | --- | --- |
| id | filter.cutoff\_hz | Dotted path; unit suffix (\_hz, \_ms, \_db) when it has a unit (SCH-02) |
| type | float | float, int, bool or enum |
| default | 8000 |  |
| min, max | 20, 20000 |  |
| scale | log | lin or log; log for frequencies and times |
| unit | Hz | Shown on the knob and in diffs |
| options | lp12, lp24, hp12, bp12 | Enums only |
| modulatable | true | Allowed as a mod matrix target |
| nudge, rhythmic | 0.2, false | The furthest a variation moves it, in knob travel (0: never); rhythmic ones move by simple ratios (SND-03). Not in the LLM schema |
| desc | Cutoff frequency | One short phrase; goes into the LLM schema |

Groups in the MVP: osc1, osc2, env1 to env3, lfo1 to lfo4, filter, fx, voice, master. Mod sources: env2, env3, lfo1 to lfo4, velocity, modwheel; at most 32 routes (ENG-13).

**Song tempo (ENG-17):** the audio thread reads the host's tempo and time signature once per block and keeps the last ones told, 120 BPM in 4/4 before any. A synced LFO's rate comes from them and `lfo*.sync` in the patch-to-sound mapping; bars follow the time signature, note lengths do not. Offline renders (the ears, variations, previews) take the song's tempo too.

**Song position (ENG-18):** while the song plays, each block also reads its position in quarter notes, and a free synced LFO is placed at position / length; the voices share it, and a jump fades over 5 ms. Bars are counted from the song's start in the current time signature, so after a change of signature in the middle of a song a bar-long cycle may start off the bar. A free LFO in Hz has a clock of its own, set to 0 when the song starts. When the song is stopped, or the host gives no position, both run on.

**Random LFO shapes (ENG-19):** a level is a hash of a seed and the number of its cycle, so nothing is stored and any place can be worked out again. Each note since the last reset has a seed of its own; a free LFO has one fixed seed, and its cycle's number comes from the song position.

**Drawn LFO shapes (ENG-20):** the patch keeps `[x, y, bend]` points for each LFO that was drawn, beside its routes, and presets keep them under `lfos`. They are checked in `patch::checkLfoPoints` and stay when the LFO is set to another shape. Halfway to the next point a line has done 0.5 + 0.45 × bend of the way. By hand they are drawn in `ui::LfoDrawingPanel`, opened from the LFO's tab: it edits the patch's own list, sends a drag at most 15 times a second, and has an undo of its own that a change made elsewhere empties.

**Playing once (ENG-21):** past the end of its first cycle an LFO set to `once` reads its shape at 1, the end, not at the next cycle's 0. Playing a sounding note again starts it over, with the 5 ms fade; an LFO on `note` keeps its place then, as its voice keeps its phases.

**Names.** People see names, never ids: "Osc 1 Position" for `osc1.wt_pos`, "Low-pass 24 dB" for `lp24` (`schema/DisplayNames.h`). The knob page, mod routes, diff card and host parameter names use them. The LLM, MCP, presets, logs and saved state keep the ids, and typed text may be either.

**LLM schema.** A compact text form of the table, one line per parameter, or one for groups that are alike (`osc1/osc2.level`, `lfo1/lfo2/lfo3/lfo4.sync`), about 21 tokens each. At 40 parameters it fits in every request; past about 150 (ENG-09) it is replaced by a group index plus describe\_params(group).

**Preset file** (SCH-04, SCH-05). Sparse JSON with only non-default values:

```json
{
  "format": "aisynth-preset",
  "version": 1,
  "meta": {"name": "Dark reese", "tags": ["bass", "reese", "dark"]},
  "values": {"osc1.unison_voices": 7, "osc1.unison_detune": 32, "filter.cutoff_hz": 420},
  "mods": [{"source": "lfo1", "target": "filter.cutoff_hz", "amount": 0.35}],
  "wavetables": {"osc2": "sin(x*2*pi) + 0.3*sin(x*6*pi)"}
}
```

On load, unknown keys are skipped and listed in a warning; a missing version is treated as 1. The format name stays aisynth-preset in the MVP so prototype presets keep loading; renaming it is a product-phase task.

## Patch model

The patch model lives on the message thread and is the only writer of patch state. Tools, the UI and preset loading all call it.

**State:** parameter values, a list of mod routes (source, target, amount; at most one route per source and target pair), wavetable expressions per oscillator, drawn LFO shapes, and meta (name, tags).

**Edits.** apply\_batch(changes) validates every change first, then applies all or none (PAT-02). Validation rules (PAT-01):

- Unknown id: rejected, with up to 3 close matches by edit distance in the error.
- Wrong type: rejected; strings like "2.1k" or "200ms" are parsed when unambiguous.
- Out of range: clamped, and the clamp is reported in the result so the model learns the range.
- Mod target not modulatable, or unknown source: rejected, with the valid list.

**Transactions.** begin(label) opens a transaction; every apply inside it records the old value of each field it touches. commit() makes the transaction one undo step (PAT-03); reject() restores the recorded old values (PAT-05). A manual knob move during an open AI transaction is its own undo step and removes that field from the transaction's restore set, so Reject never overwrites it (PAT-06).

**Diff.** diff(transaction) lists each change as id, old → new with unit, plus added and removed mod routes, drawn LFO shapes and changed wavetables (PAT-04). The UI shows it as the diff card; the agent sends a short version back to the model at the end of the turn.

**Undo.** A linear stack of 100 steps. Loading a preset or a History entry is also one undo step. Undo keeps the knobs the user has moved since, as Reject does (PAT-06). The chat panel offers Undo while the newest step is an accepted turn of this chat; an agent's edit, or a route or drawn shape edited by hand since, hides it, so it never takes back more than the turn.

## Tool layer

One registry, two front doors: the built-in chat and MCP. The table below is the list of shared tools. MCP adds two of its own, list\_instances and undo, and an instance argument on every tool that works on one instance (MCP-03).

| Tool | Arguments | Returns | Changes the patch |
| --- | --- | --- | --- |
| get\_patch | none | Name, non-default values, mod routes, wavetable expressions, drawn LFO shapes | No |
| set\_params | changes: list of {id, value} | Applied values, clamps, errors with suggestions | Yes, as one batch |
| add\_modulation | source, target, amount (−1 to 1) | The route as stored | Yes |
| remove\_modulation | source, target | Confirmation or error | Yes |
| draw\_lfo | lfo, and steps (2 to 16 levels, each held for an equal part of the cycle) or points (2 to 32 of [x, y, bend]) | The points as stored, clamps, or what is wrong with the list; the LFO now plays the drawing | Yes |
| set\_wavetable | osc (osc1 or osc2), expression | Render status, peak, or the sandbox error | Yes |
| render\_and\_analyze | note (MIDI 12 to 108, default 48), velocity (default 0.8), hold\_s (0.1 to 4, default 1.0) | Measurements and one-line summary | No |
| make\_variations | count (2 to 8, default 4), strength (above 0, up to 1, default 0.5), seed (default random), and render\_and\_analyze's note, velocity and hold\_s | The seed, the original's measurements, and per variation what changed and its measurements | No |
| apply\_variation | seed, variation (1 is the first, 0 the sound they were made from) | What changed; a warning when the patch was changed since | Yes, as one undo step |
| name\_sound | name (1 to 64 characters, not Init) | The name as set; over MCP also what the instance is called now | Its name only, no undo step |
| save\_preset | name, tags (up to 8) | Saved path | No |
| list\_presets | none | Name and tags of each saved preset | No |
| load\_preset | name | The loaded patch, as get\_patch returns it, or an error with close matches | Yes, as one undo step |

**undo (MCP only, MCP-07)** takes no arguments, reverts the newest undo step and returns its diff. It runs only when that step is an MCP edit; if the user has changed anything since, it is refused with a hint and the patch stays as it is. A new name for the sound (SND-06) is no such change: undoing the edit before it brings the old name back. The chat does not need it: its panel has Reject and Undo (PAT-05).

**Contract rules**

- Every handler returns JSON with either a result or an error and a hint. Errors are flagged is\_error so the model can retry; the prototype fixed a typo from the hint in one step.
- Tool descriptions state units and quirks, for example that release is reported as time to −40 dB, about 60% of the knob value.
- Two schema levels (PRV-04): full JSON Schema, and basic, which replaces union types with strings; the registry coerces basic arguments back before validation.
- Tool calls from the worker thread are marshalled to the message thread and wait for the result there, so the patch model never sees two writers.

**System prompt** (about 840 tokens at 40 parameters): role, workflow (read, edit, render, check measurements, adjust, stop), the compact schema, mod sources, and one reference patch that uses every module. MCP sends the same text as its server instructions (MCP-02).

## Agent loop and provider adapters

One chat turn runs on a worker thread and ends with an open transaction that the user accepts or rejects.

1. Open a transaction labelled with the first 48 characters of the prompt.
2. Build a request: system prompt, session history, the new prompt, tool definitions.
3. Send it non-streaming (PRV-03) with a 60 s request timeout; local presets (Ollama, LM Studio) allow 180 s, because their first call after an idle spell loads the model.
4. If the reply has tool calls, run each through the registry and append the results; go back to step 2.
5. Stop when the reply has no tool calls, or a budget runs out: 8 steps, 24 tool calls or 120 s (CHT-02). Calls past the 24th are answered with an error asking the model to sum up; if it asks for more tools after that, the turn stops. Time is checked before each request, so the last one may run past 120 s, up to its own timeout. Cancel ends a request in progress and stops before the next request or tool. A turn that fails (CHT-05) puts the patch back and is not remembered.
6. Show the final text and the diff card; Accept commits, Reject restores (PAT-05). A new prompt accepts what still waits. Until it is decided, MCP edits are refused with the reason, so an agent cannot close the user's turn. When the host loads a project during a turn, the turn's later edits are refused. The result goes to History either way (LIB-01).

**The chat's place (CHT-07):** `ui::ChatArea` shows the chat or the user's AI apps. The user's choice is a setting (`chatView`) beside the chat's switch; without one, a known API key decides. A turn that runs or waits for a decision always shows the chat. Until it is answered once (`askedToConnect` in the same settings), `ui::ConnectQuestion` comes first when apps are found that are not connected (MCP-05), unless there is a conversation or the user has begun something in the window. With the chat off it comes up over the knobs, and once it is answered nothing is looked for.

**Chat off (CHT-06):** a toggle in the editor header switches the chat on and off; it is off until the user switches it on. The choice is a user setting, not part of the patch or the DAW project: `settings.json` in the app data folder (`storage::UserSettings`), read at start and shared by every instance in the process, so flipping it in one window updates the others. Off hides the chat panel and diff card, whose width the knobs and the mod routes take; the agent loop takes no prompts and the HTTPS client makes no provider calls. Switching off during a turn works like Cancel followed by Reject: the turn stops at the next step boundary, the patch goes back to before the turn, and the turn is logged as cancelled. Changes that wait for a decision are accepted, as by a new prompt, since the card that decides them goes. Session history is kept, so switching back on continues the same chat. MCP has its own switch (MCP-06) and works with the chat off.

**Look:** `ui::Look` draws every panel in the Monolit Beatz colours, which only `Palette.h` names, and in Inter; it is JUCE's default look while a window is open, as plain fonts, menus and tooltips ask only that one. Red is for what an AI changed, a main button and the logo; a problem is amber.

**Window size:** the editor is laid out once, at 1268 x 780, on one component that is scaled to the window, 60 to 150% at a fixed shape. The scale is a user setting beside the chat's (`windowScale`), written when the user has resized the window, not when it opened smaller to fit the screen.

Session history keeps prompts, final replies and diffs, never tool results, and forgets its oldest turns past about 3,000 tokens, to keep tokens under NFR-05. Each prompt is sent with what the last turn changed, whether the user accepted it and which accepted turns they have undone since, so the model knows which sound it is working on.

**Adapters** are pure functions: build\_request(system, messages, tools) and parse\_response(json). No network code inside, so they are tested with recorded fixtures (PRV-01).

| Adapter | Wire format | Presets |
| --- | --- | --- |
| OpenAI-compatible | Chat Completions: tools as functions, tool\_calls in the reply, results as role tool | OpenRouter, Ollama (localhost:11434/v1), LM Studio (localhost:1234/v1), Gemini OpenAI endpoint |
| Anthropic | Messages: tool\_use and tool\_result content blocks | Claude API |

**Within a turn** a reply with tool calls goes back to its provider as it came (ChatReply::toSendBack): thinking blocks and signatures are checked there, and any edit can fail the request. Session history therefore keeps only text, never part of such a reply. A call runs only when the reply says it is complete: one cut off at the token limit can still be valid JSON.

**Fallbacks:** a tool call printed as JSON in plain text is parsed and run (PRV-05), when it names a tool on offer; malformed JSON arguments return an error with the expected shape.

**HTTP:** juce::URL and WebInputStream on the worker thread, TLS from the OS, timeouts on connect and read. Errors map to one plain message each: no network, bad key (401 or 403), rate limit (429), model not found, timeout (CHT-05).

## Local MCP endpoint

Agents (Claude Code, Codex, Antigravity) connect to one Streamable HTTP endpoint inside the plugin process. It is off until the user turns it on (MCP-06).

- **Address:** http://127.0.0.1:47800/mcp by default; if the port is taken (for example by a second DAW), the next free port up to 47809 is used and the Connect panel shows the real one.
- **One server per process:** `engine::McpHub`, shared by the instances of a process, owns the server, the switch and the token; instances join when made and leave when closed. list\_instances returns each one's name, id and patch name, and whose window the user used last. With one instance open a call goes to it; with several, a call that names none is refused with that list (MCP-03). So is a name that fits none, or that stands for another instance than when an agent was last told. Closing an instance ends its own call only.
- **Names (HST-04):** the name the user typed in the Connect panel, else the host's track name, else the patch's, else SYNOMBIE; a second one of a name gets a number and keeps it. A typed name is kept in the plugin state beside the preset's keys (`instance`), never in a preset.
- **The sound's name (SND-06):** in the patch's `meta`, where a loaded preset's is, so the project keeps it. `Patch::setName` also keeps what the sound grew from (`grew_from`), which a save writes down as the parent. The window's header shows it, and only it; a click there renames the sound (`SynthProcessor::renameSound`), which is no undo step, and Undo or Reject brings the earlier name back with the earlier sound. render\_and\_analyze reminds the AI while there is none.
- **Security (NFR-07):** bind to 127.0.0.1 only; reject any request whose Origin header is present and not localhost; require Authorization: Bearer \<token> or, without that header, `token` in the address; it is a random 32-byte token, made when MCP is first switched on and shown only in the Connect panel, which can also replace it. It is kept in `mcp-token` beside `settings.json`, readable by this user only (`storage::McpToken`); SYNOMBIE\_MCP\_TOKEN, when set, goes before it. The switch is a user setting (`mcp`): once on, later instances start the endpoint themselves.
- **Edits:** each MCP call that changes the patch is one undo step and appears in a live feed under the chat (MCP-04). The tool handlers are the same as the chat's.
- **Connect panel (MCP-05):** `engine::AgentApps` finds the command of Claude Code, Antigravity and Codex and runs it on a worker of its own, without a shell, behind `ICommandRunner`; what to run and what the answer means are pure functions (`engine/AgentCommands.h`). An app counts as connected once a request names it: the setup command gives each app a header of its own, `X-Synombie-App`, sent with every request, since an app left open while the DAW restarts does not send `initialize` again. The name in `initialize` counts too. Codex's setup command can store no header, so its token and name go in the address (`net::addressWith`; why: [design](../plans/2027-01-02-connect-codex-design.md)). Connect works on the usual port only, since another one goes away with its DAW. Test calls list\_instances over the real address. The token goes to the command and, on Copy, to the clipboard; the panel never shows it. Each app is also asked, by its own command, whether anyone is signed in; only yes, no or unknown is kept of an answer that may hold the user's email address. Signing in runs the app's own command on a second worker, since it waits for a person in the browser. `ui::rowFor` turns all this into the line and its buttons, a pure function.
- **Library:** none (PO-03, decided in the M0 spike): a small hand-written server in net, since the MVP needs only initialize, tools/list and tools/call, with JSON responses and no server push. The C++ MCP libraries each bring their own network stack and dependencies to build on three platforms inside a plugin.

## Threading and real-time handoff

The audio thread reads only; it never allocates, locks, logs or waits (NFR-01). This design passed 1.83M parameter writes and 13,454 structure swaps in the sandbox with zero allocations or deadline misses.

| Thread | Does | Never does |
| --- | --- | --- |
| Audio | Renders; reads atomic targets; picks up swapped structures | Allocate, free, lock, I/O, logging |
| Message (UI) | Owns the patch model; publishes changes; runs UI | Network calls, long renders |
| Chat worker | Agent loop and HTTP | Touch patch state directly |
| MCP worker | HTTP server; forwards tool calls | Touch patch state directly |
| Build worker | Wavescript sandbox, wavetable and band-limited copies | Publish to the audio thread itself; it hands results to the message thread |
| Analysis worker | Offline renders for render\_and\_analyze | Share buffers with the audio thread |
| I/O worker | Library and log writes |  |
| Key worker | Reads, saves and removes API keys in the system's store | Hold up a cancelled turn: the user may leave the system's question open |

**Knob values:** one std::atomic\<float> target per parameter. The audio thread smooths toward it in the log domain for log parameters, over 20 ms (ENG-07). Host automation may set these from the audio thread, so parameter listeners only store values (R12).

**Telling the host:** a knob's change reaches the host as that parameter's own. A change to what no parameter holds (routes, drawn LFO shapes, wavetable scripts, the preset's name) is reported as changed state, so the host knows that the project needs saving (HST-03). Loading a project reports nothing.

**Structures** (mod routes, wavetables, voice layout): the message thread builds a new immutable object and pushes its pointer through a single-producer single-consumer queue. The audio thread swaps it in at the start of a block and pushes the old pointer into a garbage queue, which the message thread frees. Route amounts glide to their new values and a new wavetable crossfades in (R25, R26).

**Rules:** the full audio thread rulebook, with an ID and a check for each rule, is [AUDIO-THREAD.md](AUDIO-THREAD.md).

**Checks:** an allocation tripwire in debug builds aborts if the audio callback allocates. The handoff stress test and ThreadSanitizer, AddressSanitizer and UBSan run in CI (NFR-02).

## AI ears

The ears give the model numbers about the sound it just made, which is how it checks its work without hearing (EAR-01, EAR-05). They run on an offline copy of the engine on the analysis worker, never on the live audio path (EAR-04).

**Render:** one note (default MIDI 48, velocity 0.8, 1.0 s hold) plus a release tail of 1.2 × env1 release, between 0.3 and 4 s. If any LFO route exists, a second render with LFO routes muted is used for timing (EAR-02).

| Measurement | Field | Meaning |
| --- | --- | --- |
| Level | peak\_dbfs, rms\_db, clipping | Loudness and whether it clips |
| Brightness | centroid\_hz | Spectral centroid over the sustain |
| Balance | low\_end\_db, high\_end\_db | Share of the held note below 150 Hz and from 800 Hz up; 0 dB is all of it. On a bass the second is its roar |
| Noisiness | noisiness | Spectral flatness, 0 tonal to 1 noise |
| Attack | attack\_ms | Time to reach the sustain level |
| Release | release\_ms, release\_truncated | Time to −40 dB after note-off, about 60% of the knob value |
| Width | stereo\_width | 0 mono to 1 wide; does not rise with unison voice count |
| Movement | brightness\_movement, level\_movement, movement\_rate\_hz | Depth and rate of change over the sustain |
| Pitch | pitch\_hz | Fundamental, if tonal |
| Vibrato | pitch\_movement\_cents, pitch\_movement\_hz | How far the pitch swings each way and how often a second. 0 and none: it stands still. Both none: it cannot be told, as when detuned voices beat |
| Summary | summary | One line, for example "bright, fast attack, wide, slow wobble at 0.5 Hz" |

A silent render returns silent: true and a hint (check oscillator level, cutoff, volume). Target: under 1 s per call on the reference machine (EAR-03).

## Expression wavetables

The model writes one formula instead of thousands of sample values (WT-01). Example: sin(tau\*x) + 0.5\*t\*sin(tau\*3\*x), a sine that grows a third harmonic across the table.

- **Inputs:** x = phase within one cycle (0 to 1), t = position in the table (0 to 1).
- **Allowed:** numbers, + − × ÷ % and power, comparisons and if-else, the constants pi, tau and e, and the functions sin, cos, tanh, abs, sign, exp, sqrt, clip, min, max, saw, square, tri, noise and fold.
- **Rejected before evaluation (WT-02):** any other name, attributes, imports, lambdas, subscripts, loops; more than 400 characters or 120 syntax nodes; powers that could explode, such as 9**9**9.
- **Output:** 64 frames of 2,048 samples, DC removed and peak-normalised, plus band-limited copies built with it on the build worker, so formulas can have hard edges and a note only picks its copy ([AUDIO-THREAD.md](AUDIO-THREAD.md) R24).
- **C++ port:** ExprTk with a restricted symbol table, or a small recursive-descent parser over the same grammar. Both run on a worker thread; the result reaches the audio thread as a structure swap.
- **Storage:** the expression string goes in the preset and is re-rendered on load (WT-03).

## History and library storage

History is per session and in memory; the library is plain files in a folder the user owns (LIB-04). Default folder: \~/Music/SYNOMBIE/Library on macOS and Documents\\SYNOMBIE\\Library on Windows and \~/SYNOMBIE/Library on Linux, changeable in settings.

**History entry (LIB-01, LIB-02):** patch snapshot, prompt, model, diff, timestamp and whether it was accepted, rejected or undone. Every chat turn that changed the sound makes one (`engine::History`); a new chat keeps them. Measurements are not stored: the snapshot gives them again, when an entry is saved (LIB-03). Up to 200 per session; the oldest unsaved entries drop first. Loading one is an undo step, and accepts changes that wait. Still to come: MCP edits as entries (MCP-04), and a copy in the session log, so that History survives a crash.

**Saved preset (LIB-03):** one folder per preset.

```
Library/
  Dark reese/
    preset.json      sparse preset (format above); its meta holds the name and auto-tags
    info.json        prompt, model, provider, measurements, parent preset, created, taste
    preview.ogg      4 s render of MIDI 48, rendered on the I/O worker
```

**Auto-tags** come from the measurements and the prompt: brightness (dark, bright), attack (punchy, soft), movement (static, moving, wobble), width (mono, wide), by the sound guide's own targets, plus nouns from the prompt such as bass, pad or lead, as its recipes list them (`tools::tagsFor`). Up to 8 tags. The name is the prompt's first words, with a number when it is taken.

**Save button (LIB-09):** `ui::SavePanel` takes a name and tags, and `ChatWorker::saveSound` copies the patch as it is heard, on the message thread, and hands it to the I/O worker: no undo step, and a turn that waits for a decision still waits. While the sound is a result of the chat, the History entry is saved, with its prompt and taste; any other sound has no prompt, provider, model or taste in info.json. The tags are those typed. A name that is taken (upper and lower case alike) is refused and a free one offered: a preset is never replaced.

**Deleting (LIB-10):** only the user deletes, from the Library menu, after a question; no tool does. `PresetLibrary::remove` reads the list again and refuses unless that folder still holds a preset of that name, then hands the whole folder to `ITrash`. On Windows that is `IFileOperation`, not JUCE's `moveToTrash`, which would delete for good on a drive without a Recycle Bin: a progress sink stops a delete that Windows does not mark as going to the bin. It is no edit, so the sound plays on. A History entry whose preset is gone, told by the `created` of its info.json, counts as unsaved again; `ChatWorker::checkSaved` looks after a delete and whenever History opens, so it also sees what another window or the user deleted.

The folder layout leaves room for the product phase: search by words and by sound reads info.json (LIB-05), and continuing from a preset uses the parent field (LIB-06).

## Security, keys and logging

**API keys (NFR-06):** stored in the macOS Keychain, Windows Credential Manager or the Linux Secret Service (libsecret) under the service name SYNOMBIE, one entry per provider preset. On Linux the library is loaded when first needed, never linked; without it or a keyring, the environment variable still works. A saved key wins over that variable, and one the system refuses is said, never replaced by it. macOS asks the user once per DAW before a key another program saved is read. A key is sent only over https or to this computer, and no redirect is followed. Presets, DAW projects and logs never contain them; the log writer masks anything that looks like a key.

**Network (NFR-08):** the chat calls only the base URL of the chosen preset, and nothing at all while it is switched off (CHT-06). No telemetry or update check in the MVP. The MCP endpoint is local only (see Local MCP endpoint).

**Turn log (EVL-01):** one JSON line per turn in Logs/turns-YYYY-MM-DD.jsonl inside the library folder, written once the turn is decided. A crash loses the turn still waiting; closing the plugin logs it as undecided.

| Field | Example |
| --- | --- |
| turn\_id, session\_id, instance\_id | UUIDs |
| time | When the prompt was sent, ISO 8601 with the local offset |
| front\_door | chat (mcp joins in M3) |
| provider, model | openrouter, anthropic/claude-sonnet |
| prompt | dark reese bass with slow movement |
| steps, tool\_calls | 4, 5 |
| input\_tokens, output\_tokens | 7,800, 600 (from the provider's usage field) |
| duration\_ms | 18,400 |
| tools | Name, arguments, error flag per call |
| ended, note | done, out\_of\_steps, out\_of\_tool\_calls, out\_of\_time, cancelled or error, and the sentence the user saw |
| result, diff | accepted, rejected, unchanged (nothing to decide), undecided, cancelled or error; and what the turn changed. What the user does later, an undo for one, is in the taste log |

The eval harness and the cost report (EVL-02, EVL-04) read these files; nothing else depends on them.

**Taste log (SND-04):** one JSON line per signal in Logs/taste-YYYY-MM-DD.jsonl, written as it happens: turn\_id (the turn log has the prompt, model and diff), time, signal, detail and liked (whether they like the sound once everything so far is counted: true, false or null).

| Signal | When | Says | Detail |
| --- | --- | --- | --- |
| kept, rejected | The user presses Accept or Reject. Not when a new message, a load or a new chat accepts, nor when the chat's switch takes it back | liked, disliked | |
| undone | An accepted turn is undone | disliked | |
| saved, reloaded | Saved to the library; loaded again from History | liked | saved: the preset's name |
| tweaked | The sound is left or saved with knobs or routes the user changed since. Not once an agent has edited it: who changed what is not known then | | From the model's values to the user's |
| liked, disliked, unrated | Like or Dislike in the chat panel; pressed again, taken back | outranks all of the above | The user's note |

The last thing the user did counts, and a rating counts most. History entries hold the same, and a saved preset has it in the taste field of its info.json (liked, at, decision, rating, note, tweaks), brought up to date by later ratings and undos. Saving a sound the user has tweaked saves it as they heard it; the tweaks field says what they changed, and later tweaks are not added.

**Taste memory (SND-05):** the files above are the memory; no copy is kept. For each message, on the chat's thread, `storage::TasteMemory` reads the liked presets (from info.json) and the disliked turns (the last 30 taste logs, joined to the turn logs), and `agent::tasteFor` picks up to 3 of each that share a kind of sound (weight 3) or a telling word (weight 1) with the message, closest first, then newest. Nothing alike, nothing sent. A liked preset goes with its name, prompt, values and routes, note and tweaks; a disliked sound with its prompt, diff, note and tweaks. At most 4000 bytes (NFR-05), keys masked, for that message only: it is not repeated in the chat's history. The chat shows the names under the message. "Forget my taste" writes the time to Logs/forgotten.json, and everything judged before it is left out; presets and logs stay.
