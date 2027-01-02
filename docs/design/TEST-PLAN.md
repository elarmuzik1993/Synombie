# SYNOMBIE test and evaluation plan

_Design document, last exported 2026-12-15. Requirement IDs are defined in [RDD.md](RDD.md)._

## Approach

Engineering correctness is checked automatically on every commit; sound quality is checked by ear, blind, at the end of M4. Requirement IDs refer to the RDD.

"Every commit" means `bash scripts/verify.sh` on the machine that made the commit: it runs the C++ suites, the Python reference tests, the real-time stress test and pluginval on Linux, macOS or Windows. CI runs the same checks on all three platforms, plus the sanitizer builds, on every pull request that changes more than documents (AGENTS.md); run it by hand at each phase gate.

| Level | What it checks | Where it runs | When |
| --- | --- | --- | --- |
| Unit | Schema, patch model, tools, adapters, wavetable sandbox, analysis | verify.sh; CI on macOS, Windows and Linux | Every commit |
| Reference match | C++ engine and analysis against the Python prototype | verify.sh; CI | Every commit from M1 |
| Real-time | Handoff stress test, allocation tripwire, ThreadSanitizer, AddressSanitizer, UBSan, RealtimeSanitizer | Stress test and tripwire in verify.sh; sanitizers in CI (Linux) or by hand (`asan`, `tsan`, `rtsan` presets) | Every commit from M0 |
| Plugin validation | pluginval on VST3 and AU | verify.sh (VST3); CI (VST3 everywhere, AU and auval on macOS) | Every commit from M0 |
| Performance | CPU per instance against NFR-03 | verify.sh (any machine, catches slowdowns); profile on the M1 Mac (binding) | Every commit; profile at M1 and M4 |
| Host | Manual run through the host matrix | Boris's machines | End of M0, M2 and M3 |
| Live provider | One real tool-using turn per provider preset and agent | Boris's machines, real keys | End of M0, M2 and M3 |
| Evaluation | 20 golden prompts on every chosen model, blind listening | Boris's machine | M4 |

Test code lives next to the plugin source and uses Catch2. The Python prototype's tests are the starting list: each one gets a C++ counterpart as its component is ported.

## Automated tests

Every MVP requirement with a measurable acceptance test has a suite here; the rest are covered by the host, provider or evaluation checks below.

| Suite | Covers | Key cases |
| --- | --- | --- |
| schema | SCH-01 to SCH-03, SCH-06 | Every id valid and unit-suffixed; LLM schema and knob page generated from the table |
| presets | SCH-04, SCH-05, WT-03 | Round trip; sparse output; newer file with unknown keys loads with a warning |
| patch | PAT-01 to PAT-06 | Unknown id with suggestions; clamp report; all-or-nothing batch; one undo per turn; Reject restores bytes; manual move survives Reject |
| tools | MCP-01, MCP-02, PRV-04 | Same tools in chat and MCP, which adds list\_instances and undo; same instructions text; basic-schema coercion |
| adapters | PRV-01, PRV-03, PRV-05, CHT-05 | Recorded fixtures for both wire formats; stream off on tool steps; text tool call recovered; each HTTP error mapped |
| agent | CHT-02, CHT-04, CHT-06, LIB-01 | Scripted model that loops stops at each budget; follow-up edits the current patch; every turn lands in History; chat off refuses prompts, and switching off mid-turn cancels it and restores the patch bytes |
| mcp | MCP-03, MCP-04, MCP-06, MCP-07, NFR-07 | Two instances addressed separately by name and id through one endpoint; no name with two open refused with the list; a name that moved refused; a typed name back with the project; one closed during a call; MCP edit undoable; undo tool restores the patch bytes, and is refused after a later knob move; port closed by default, and open again after a restart once switched on; one token kept across restarts and simultaneous starts, readable by this user only, in no project or preset; no token, an old one, web Origin or non-local request refused |
| engine | ENG-01 to ENG-07, ENG-10, ENG-11, ENG-13, ENG-15 to ENG-23 | Filter −3 dB point within 5%; envelope times within 10%; LFO rate within 1%; cutoff jump under 0.01 octave per sample; full bend within 1 cent, bend step under 0.01 semitone per sample; sustain hold, release and replay; synced LFO cycles within 1% of the host's tempo, a free one within 15 ms of the song's grid, after a loop too; a drawn LFO within 1% of its points; one that plays once holds its end; vibrato and pitch drops within 1 cent; a vibrato the wheel brings in without a step |
| reference | ENG-08 | 10 presets: C++ features within 10% of the Python reference |
| ears | EAR-01 to EAR-03 | Cutoff, attack and LFO sweeps; 5 ms attack with filter LFO reads under 20 ms; under 1 s per call |
| ears accuracy | EAR-01, EAR-05, golden-prompt targets | Each measure on synthetic signals with a known answer: linear attack within 5% of 90% of its length; release to −40 dB within 5%; pure-tone centroid within 3%; pitch within 1% from 41 Hz to 1.76 kHz; AM rate within 10%; width ratio within 1%. Python version in `reference/tests/test_ears_accuracy.py`, pitch from 41 Hz to 1.76 kHz at 44.1 and 48 kHz; the C++ port must pass the same cases |
| sound design | SND-01 to SND-06 | Scripted model corrects a missed "darker" within 3 rounds and reports a target it cannot reach; guide techniques name only valid ids and routes; same seed gives the same variations, the live patch is unchanged until apply, apply is one undo step; rating, note and tweak diff saved with the preset; rejected or undone results recorded as disliked and saved or reloaded ones as liked, unrated; the 3 closest liked presets are sent as examples, none after clearing; a name the AI gives shows in the header, goes with Reject and Undo, and keeps the preset it grew from as parent |
| wavescript | WT-01, WT-02 | 6 valid scripts render normalised; 11 hostile scripts rejected |
| realtime | NFR-01, NFR-02, EAR-04 | 10 s paced stress at 128 frames, 48 kHz; zero allocations, no lost or reordered structures; sanitizers clean. Deadline misses are reported on every machine and must be zero on the M1 Mac. Two ctests: the engine's (`engine: stress:`) and the prototype's `rt_handoff.cpp` (`stress:`), kept for wavetable swaps until M4 |
| performance | NFR-03 | Every voice sounding, 128 frames at 48 kHz, best of three 10 s renders under 10% of one core in optimised builds; reported, not enforced, under sanitizers. Today: `tests/audio/PerformanceTests.cpp` on the M0 sine voices; grows with the engine to 8 voices with 7-voice unison |
| responsiveness | CHT-03 | A scripted provider that takes 5 s per reply runs a full turn while a timer on the message thread records its gaps: no gap over 50 ms, and no network call on the audio or message thread |
| network | NFR-08 | Every HTTP request goes through one client; a test turn with each provider preset records the hosts contacted: only the configured base URL, nothing with MCP off, and no provider request with chat off (CHT-06). Checked again by a network capture in host check 4 |
| platforms | NFR-09 | CI builds and tests on macOS, Windows and Linux. Not yet covered: Intel Macs (needs the universal build, with `lipo -archs` in CI) and Ubuntu 22.04 (its CMake 3.22 is older than the 3.25 the presets need, so the job must install CMake first) |
| library | LIB-02 to LIB-04, LIB-08 to LIB-10 | Load History entry exactly; saved folder has all fields; copied folder loads elsewhere; list and load by name, one undo step, unknown name refused with close matches; a delete moves only the chosen preset's folder to a fake trash, and nothing when it refuses. The system's own trash by hand, on each system: `synombie_engine_tests "[.trash]"` |
| logging | EVL-01, NFR-06 | Every field present; no key patterns in presets, projects or logs, searched after a turn with a made-up key. The key: saved before environment, refused, cancelled while the system asks, never over plain http to another computer or along a redirect; all with a fake store. The key row: save, replace, keep, remove, a refusal, and no text, tooltip or screen reader text with the key. In the real store: `synombie_engine_tests "[.keychain]"`, by hand on a Mac and in CI on Windows and Linux, there also with no keyring (`[.nokeyring]`) |
| installers | REL-04 to REL-06 | By hand on a clean machine of each kind, from the release's own files: install, scan in a DAW, one chat turn, update over the version before, open its project, uninstall. In `verify.sh`: states saved by earlier releases load with the expected values |

## Host matrix

Six hosts, each run at the end of M0, M2 and M3 (HST-01 to HST-04). Every host runs the same seven checks.

| Host | macOS | Windows | Linux | Result |
| --- | --- | --- | --- | --- |
| SYNOMBIE standalone | App | App | App | Not run |
| Logic Pro | AU | not available | not available | Not run |
| Ableton Live | VST3, AU | VST3 | not available | Not run |
| Bitwig Studio | VST3 | VST3 | VST3 | Not run |
| Reaper | VST3, AU | VST3 | VST3 | Not run |
| FL Studio | VST3, AU | VST3 | not available | Not run |

**The seven checks**

1. Plugin scans and opens; knob page shows every parameter.
2. Plays MIDI with no clicks; CPU within NFR-03.
3. Save and reopen the DAW project: patch identical (HST-03).
4. Switch chat on: it makes one real turn through OpenRouter and one through Ollama (outbound HTTPS and localhost allowed). A network capture during the turn shows only the chosen provider (NFR-08). Then switch chat off: the panel goes, the knobs and the mod routes take its width, a capture while playing and editing shows no provider traffic, and reopening the host keeps it off (CHT-06).
5. MCP switched on: Claude Code connects and turns a knob.
6. Four instances: chat and MCP edits stay in their own instance (HST-04).
7. Close the plugin during a chat turn: no crash, no hang.

A host that blocks network calls gets a Workaround result if the standalone app plus MCP covers the test; the workaround is noted in the row.

## Provider and agent matrix

Eight ways in, each checked with one real tool-using turn ("dark reese bass") before the evaluation. The exact models are picked at the start of M4 (PO-04).

| Way in | Front door | Pass means | Result |
| --- | --- | --- | --- |
| OpenRouter | Built-in chat, OpenAI-compatible | Turn completes with a diff; tokens logged | Not run |
| Ollama | Built-in chat, localhost | Turn completes with a model that supports tools | Not run |
| LM Studio | Built-in chat, localhost | Same as Ollama | Not run |
| Claude API | Built-in chat, Anthropic Messages | Turn completes; tool\_result blocks accepted | Not run |
| Gemini API | Built-in chat, OpenAI-compatible endpoint | Turn completes with non-streaming tool steps | Not run |
| Claude Code | MCP | Setup line from the Connect panel works as pasted; edit shows live and undoes | Not run |
| Codex | MCP | Same as Claude Code | Not run |
| Antigravity | MCP | Same as Claude Code | Not run |

Agents (Claude Code, Codex, Antigravity) run on Boris's existing accounts, so their token counts come from the agent where it shows them, not from the plugin log.

## Golden prompts

Twenty prompts cover basses, pads, leads, plucks and textures, weighted toward hip-hop and R&B. Each has target measurements the harness checks automatically, alongside the blind listening score.

The targets are first guesses from the sandbox results (cutoff 250 to 8,000 Hz moved brightness from 215 to 3,492 Hz). Calibrate them in M4 on hand-made patches before scoring any model.

| # | Prompt | Target measurements |
| --- | --- | --- |
| 1 | Dark reese bass with slow movement | Brightness under 600 Hz; attack under 20 ms; movement 0.2 to 1 Hz; width over 0.3 |
| 2 | Warm analog pad with a slow attack | Attack over 400 ms; brightness 400 to 1,200 Hz; width over 0.4 |
| 3 | Bright supersaw lead | Brightness over 2,000 Hz; attack under 20 ms; width over 0.4 |
| 4 | Short marimba-like pluck | Attack under 10 ms; release under 400 ms; brightness 800 to 2,500 Hz |
| 5 | Clean 808-style sub bass | Pitch within 1% of the note; brightness under 250 Hz; width under 0.1 |
| 6 | Wobble bass, eighth notes at 140 BPM | Movement 4.2 to 5.1 Hz; brightness movement over 0.2 |
| 7 | Mellow lo-fi R&B keys | Attack under 30 ms; brightness 500 to 1,500 Hz |
| 8 | Airy, breathy pad | Noisiness over 0.2; attack over 300 ms |
| 9 | Squelchy acid bass | Attack under 10 ms; brightness movement over 0.3 |
| 10 | Detuned brass stab for hip-hop | Attack 20 to 80 ms; release under 300 ms; width over 0.3 |
| 11 | Dreamy evolving texture | Movement under 0.5 Hz; width over 0.5; attack over 500 ms |
| 12 | Short trap pluck lead | Attack under 10 ms; brightness over 1,500 Hz |
| 13 | Mono sine lead with vibrato | Width under 0.1; pitch movement 5 to 7 Hz; noisiness under 0.05 |
| 14 | Distorted growl bass | Brightness 800 to 2,500 Hz; no clipping |
| 15 | Soft sub pad for R&B | Brightness under 500 Hz; attack over 200 ms |
| 16 | Pluck with a rhythmic delay | Attack under 10 ms; release over 400 ms with the delay tail |
| 17 | Chiptune square lead | Attack under 5 ms; noisiness under 0.05; brightness over 1,000 Hz |
| 18 | Slow cinematic swell | Attack over 1,500 ms |
| 19 | Glassy digital bell | Brightness over 1,500 Hz; release over 800 ms |
| 20 | "Make it darker" after prompt 3 | Brightness at least 30% below prompt 3; other measures within 20% (CHT-04) |

## Blind listening

Boris scores every result by ear without knowing which model made it (EVL-03).

1. Run each of the 20 prompts once per model, from the default patch, through the eval harness (EVL-02). Prompt 20 runs as a follow-up to that model's prompt 3.
2. Repeat prompts 1, 3, 6, 11 and 14 a second time on each model, to see how much results vary between runs.
3. The harness renders a 4 s preview of each result at MIDI 48 and a short phrase at MIDI 36 to 60, then shuffles them under random ids.
4. Listen on the same monitors at the same level. Score each result with the rubric below and answer two extra questions: would this have been faster than scrolling presets? Is it better than I imagined (the aim of SND-01 to SND-05)?
5. Lock the sheet, then unblind and join scores with the logs for cost and time (EVL-04).

| Score | Meaning |
| --- | --- |
| 1 | Wrong kind of sound for the prompt |
| 2 | Right kind, but broken (clipping, silent parts, harsh) |
| 3 | Right kind, generic; would keep looking |
| 4 | Would keep it after small tweaks |
| 5 | Would keep it as is |

A result counts as kept at 4 or 5.

## Go/no-go criteria

Go to the product phase only if all four hold. These are the recommended thresholds (RDD PO-05); fix them before M4 starts so the decision is not made on gut feel.

| Criterion | Threshold | Measured from |
| --- | --- | --- |
| Quality, best model | Kept (4 or 5) on at least 14 of 20 prompts | Blind listening sheet |
| Quality, affordable model | One model you could pay for on users' behalf is kept on at least 14 of 20 | Blind listening sheet and cost report |
| Speed | Median turn under 30 s on that affordable model | Turn logs |
| Faster than scrolling | Yes on at least 12 of 20 | Extra question on the sheet |

"Better than I imagined" is counted and reported beside these; whether it gets a threshold of its own is decided with the others (PO-05).

**If no-go:** look at which prompts failed and why (wrong tool use, engine limits, poor targets), improve the system prompt, tools or engine, and run the evaluation again. Nothing built in the MVP is thrown away.

**Also worth checking before deciding:** post a short video of prompts and results to YouTube, Instagram and the Discord, and note the reaction. It is not a criterion, but it is cheap evidence of demand.
