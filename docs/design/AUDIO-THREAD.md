# SYNOMBIE audio thread rules

_Design document, 2026-12-16. Requirement IDs (NFR-01, PAT-05, ENG-07 and so on) are defined in
[RDD.md](RDD.md); components and threads in [TDD.md](TDD.md). This file is the rulebook for the
audio thread: what runs there, how every part of SYNOMBIE reaches it, and the test behind each
rule. The pattern comes from Model 51 X (its "Real-time discipline" and IR hand-over); the
rules are written for what SYNOMBIE has and an amp does not: a chat and several agents editing
the sound in batches while it plays, Accept and Reject, wavetables made from formulas, a mod
matrix, and offline renders for the AI's ears._

## 1. Threads

| Thread | Owner | Runs | Reaches the audio thread through |
| --- | --- | --- | --- |
| Audio | Host, or the Standalone's audio device | `SynthProcessor::processBlock`, every `dsp` `process()`, MIDI | (itself) |
| Message | JUCE | Patch model (the only writer of patch state), knob page, chat panel, diff card, History, preset load | Knob atomics (R10), structure hand-overs (R21) |
| Chat worker | One per instance | Agent loop, provider HTTP | Nothing. Tool calls are marshalled to the message thread |
| MCP worker | One per process (singleton) | Streamable HTTP server, `list_instances`, forwards tool calls | Nothing. Same marshalling as the chat |
| Build worker | One per instance | `set_wavetable` sandbox and table rendering, preset wavetables (WT-03) | Hands its result to the message thread, which publishes it (R22) |
| Analysis worker | One per instance | `render_and_analyze`, eval renders | Nothing. It has its own engine (R60) |
| I/O worker | One per process | Library, with the 4 s preview and measurements of a saved sound (R60), turn log, session log | Nothing |
| Key worker | One per process | API keys from the system's store, which may wait for the user (`engine::KeyRing`, NFR-06) | Nothing. The chat worker waits for it, and stops waiting when cancelled |
| App workers | Two per process | The commands of the user's AI apps (`engine::AgentApps`, MCP-05): setup and questions, which may take seconds; signing in, which waits for the user | Nothing. Closing the last instance ends the commands that run |

"The audio thread" means everything `processBlock` reaches, including voice start and stop and
the pick-up of structures. A function that may run there is `noexcept`; the ways in,
`SynthProcessor::processBlock` and every `dsp` `process()`, are also marked `SYNOMBIE_NONBLOCKING`
(`synombie/dsp/RealTime.h`, R91), which covers all they call. The constructor, `prepareToPlay`, `releaseResources` and
`setStateInformation` are not the audio thread; `reset()` can be called from either side, so it
keeps the never list.

## 2. Never on the audio thread (R01 to R08)

| ID | Never | SYNOMBIE examples |
| --- | --- | --- |
| R01 | Allocate or free | `std::vector` growth, `juce::String`, `juce::var`, `ValueTree`, a preset's JSON, a mod-route list built in place, the last `shared_ptr` to a wavetable going away |
| R02 | Lock or wait | the patch model's state, the MCP server's instance list, `MessageManager::Lock`, a `std::atomic<T>` that is not lock-free |
| R03 | Do I/O or system calls | `juce::URL`, the keychain, the library folder, the turn log, `std::random_device` |
| R04 | Log | `DBG`, `juce::Logger`. Diagnostics are atomic counters the message thread reads (R50) |
| R05 | Throw, or call what can | JSON parsing, `std::stoi`, `std::vector::at`, the wavescript parser |
| R06 | Call into another thread's objects | the patch model, tool registry, agent loop, MCP server, library, History; `callAsync`, `triggerAsyncUpdate`, `ChangeBroadcaster`, `setValueNotifyingHost` |
| R07 | Do work whose cost depends on what the AI wrote | evaluating a wavescript, building band-limited tables, sizing an FFT, walking a route list longer than the fixed maximum |
| R08 | Free a structure it was handed | it goes back to its producer (R21) |

## 3. Knob values (R10 to R16)

- **R10. One atomic per schema parameter.** The schema (SCH-01) generates the APVTS layout; the
  constructor resolves each parameter's `std::atomic<float>` once into a fixed table in schema
  order. The audio thread reads each target once per block, `memory_order_relaxed`, and never
  looks a parameter up by its id string, at any parameter count (ENG-09 included). The host's
  tempo and time signature are read once per block as well, and kept in atomics (ENG-17); the song's position
  too, which only the audio thread uses (ENG-18).
- **R11. Every writer goes through the patch model, on the message thread.** The knob page,
  `set_params` from the chat or MCP, Accept, Reject, Undo, a History or preset load: each sets
  the APVTS value on the message thread, so the host sees the change and can record it, and
  nothing else. The chat and MCP workers never touch a parameter (TDD: "never touch patch state
  directly"). A chat or MCP edit wraps each parameter it sets in `beginChangeGesture` and
  `endChangeGesture`, as a knob drag does, so a host recording automation in touch or latch mode
  records it as one move. On Linux a VST3 with no editor open has a message thread of its own, so
  the host saves, loads and deletes the instance from another thread: `engine::HostCallLock` keeps
  the message thread out meanwhile.
- **R12. Host automation may arrive on the audio thread.** Some hosts set parameters from their
  audio thread, so a parameter listener only stores the value and never calls the patch model.
  The patch model notices host changes by comparing the atomics on its own timer and records
  them as manual moves (PAT-06: kept through Accept and Reject).
- **R13. Every continuous value is smoothed in `dsp`.** The engine hands each stage its targets
  once per block and the stage moves to them itself, per sample: in the log domain for log
  parameters (`filter.cutoff_hz`, `fx.delay_ms`, envelope and LFO times), linearly otherwise,
  over 20 ms (ENG-07: a 100 Hz to 10 kHz cutoff jump steps under 0.01 octave per sample). The
  glide's length is in samples, never in blocks, so its shape does not depend on the block size;
  only the moment a new target is seen does (at most one block late).
- **R14. Whole-patch jumps must not click.** Reject (PAT-05), Undo, loading History entry 3 of 10
  (LIB-02) or a preset can move every knob at once. They take the same smoothed path as one
  knob, so a whole-patch change is a 20 ms glide.
- **R15. Stepped parameters switch without a click.** Ints and enums cannot glide, so their
  stage hides the switch: a change of `osc*.unison_voices` fades the added voices in and the
  removed ones out over 5 ms, keeping the others' phase; a filter mode change (lp12, lp24, hp12,
  bp12) crossfades the old and new filter over 5 ms, and one made during a fade waits for its end; an LFO shape change keeps its phase, and a
  new drawing of the shape that plays fades in over 5 ms.
- **R16. A batch may land across one block boundary.** `set_params` is all-or-nothing in the
  patch model (PAT-02), but its values reach the audio thread as separate atomics, so half a
  batch can sound for one block before the rest; R13 hides that. When a batch also changes a
  structure, the patch model writes the knobs first and publishes the structure after.

## 4. Structures (R20 to R28)

A structure is patch state larger than one number. SYNOMBIE has three:

| Structure | Holds | Built by | Fixed size |
| --- | --- | --- | --- |
| `ModRoutes` | One amount for every source and target pair a voice has, 0 where there is no route, in the target's own units (octaves for the cutoff) | Message thread, on any route change | At most one route per source and target pair: 8 sources × the modulatable parameters |
| `LfoCurves` | The drawn shape of each LFO (ENG-20): its points, not a table of values, which would smear a jump over 16 ms of an 8-bar cycle | Message thread, with `ModRoutes` in one hand-over (`VoiceModulation`), so an edit that changes both lands at once | 32 points for each of 4 LFOs, 3 KB; at most 32 are searched per voice and LFO every 32 samples (R07) |
| `Wavetable` (one per oscillator) | 64 frames × 2,048 samples (512 KB) and its band-limited copies, each with at most an eighth more harmonics than the last (1 to 1,023; a copy of few harmonics stored shorter, 256 samples at least) | Build worker, from the expression (WT-01, WT-03) | About 16 MB with the copies; a table whose frames are all alike keeps one frame |

A fourth is added here first, with its reason, if the engine ever needs one.

- **R20. Built whole, immutable, off the audio thread.** A structure is complete and sized for
  the current sample rate before the audio thread sees it, and nobody changes it afterwards.
- **R21. Handed over lock-free, freed by the producer.** Each structure type has one
  fixed-capacity single-producer, single-consumer hand-over: owned pointers forward, used ones
  back. The audio thread takes only the newest at a block boundary and returns the one it
  replaces, plus any older ones it skipped; the producer frees them on its next tick. Port
  Model 51 X's `engine/LockFreeHandOver.h` (GPL-3.0, compatible with AGPLv3; list it in
  `NOTICE`, NFR-10).
- **R22. One producer: the patch model.** The build worker hands a finished `Wavetable` to the
  message thread, which publishes it, so every hand-over has one producer and patch order holds
  (a later `set_wavetable` always wins).
- **R23. Stale results are dropped.** A table rendered for an expression that has since been
  replaced, or for a sample rate the session has left, is never published; a newer request
  supersedes one still being built.
- **R23a. Wavetables do not depend on the sample rate.** Band-limited copies are made by
  harmonic count (every count up to 16, then steps of an eighth, so a note loses at most a ninth
  of the harmonics that stay under 0.45 of the sample rate, ENG-08), and a voice picks
  its copy from its phase increment, which already includes the sample rate. So a sample-rate
  change in `prepareToPlay` keeps every table valid and nothing has to be rebuilt before the
  next block. Only the delay line and scratch buffers are sized for the rate (R30).
- **R24. No work per note.** A note picks the band-limited copy for its pitch from the current
  `Wavetable`; it never filters, resamples or allocates. (This replaces the TDD's "band-limiting
  happens per note in the engine".)
- **R25. A new wavetable fades in.** Swapping an oscillator's table while notes play crossfades
  the old and new tables over 5 ms per voice; the old one is returned only after the fade. The
  audio thread holds at most two tables per oscillator: the current one and the one fading out.
  A table that arrives while a fade is running stays in the forward ring until the fade ends
  (at most 5 ms later); if a newer one arrives meanwhile, the waiting one is skipped and returned
  unused (R21). So three tables never sound at once, and no fade is cut short.
- **R26. Route amounts glide.** When the routes in `VoiceModulation` change, each route's amount moves from its old
  value to the new one over 20 ms (R13); an added route starts at 0, a removed one fades to 0.
  So `add_modulation`, `remove_modulation` and a Reject that removes routes never click.
- **R27. A full hand-over waits on the producer side.** When the forward ring is full, the patch
  model keeps the structure and retries on its next tick; the audio thread never waits for room.
  The return ring holds the forward ring's capacity plus the two the audio thread can hold
  (R25), so the audio thread can always return what it takes; the stress test (R92) asserts it
  never finds the return ring full.
- **R28. State load is just another writer.** `setStateInformation` (a DAW project, HST-03) runs
  off the audio thread, hands the patch to the patch model, and the result arrives through R11
  and R21. It never waits for the audio thread and never swaps anything in itself.

## 5. Inside the block (R30 to R39)

- **R30. Prepared up front.** `prepareToPlay` allocates the worst case: the voice pool
  (`maxVoices`, 8 today, the NFR-03 count), 16 unison voices per oscillator per voice, the delay
  line for `fx.delay_ms` at 2,000 ms plus modulation headroom at the highest supported rate,
  scratch buffers for the declared block size, and every hand-over ring. Raising `maxVoices` is
  a decision recorded in STATE.md, with the CPU test (R35) rerun.
- **R31. Any block size.** From 1 sample to more than the host declared: a longer block is
  rendered in prepared-size chunks, never by growing a buffer (tested from 1 to 4,096).
- **R32. Sample-accurate MIDI.** The block is split at every event: note on and off, velocity,
  mod wheel (CC 1, a mod source, ENG-05), pitch bend (ENG-10), the sustain pedal (CC 64,
  ENG-11), all notes off and all sound off. Longer messages (SysEx) are skipped unread: JUCE copies
  them with `malloc`. Pitch bend is a target smoothed like a knob (R13),
  slower when it has far to go (under 0.01 semitone a sample),
  and applied per voice in `dsp`; a note-off under the pedal sets a flag in its voice, never an
  entry in a list, and the pedal lifting releases every flagged voice. All notes off and
  `reset()` clear the pedal too.
- **R33. Fixed voice pool.** A note with every voice busy steals one (oldest released first, then
  oldest held by the pedal alone, then oldest held). The stolen voice fades out over 5 ms on its own slot while the new note fades in
  on a spare one, so the pool has twice `maxVoices` slots and a steal never cuts a voice
  (`dsp::VoicePool` does this, tested in `tests/unit/dsp/VoicePoolTests.cpp`). CPU is budgeted for
  the full pool (R35).
- **R34. Per block across layers.** A virtual call or a parameter read per block is fine, per
  sample is not. `engine` to `dsp` contracts take whole blocks; the mod matrix runs inside `dsp`
  over the fixed route array.
- **R35. Bounded worst case.** A block's cost is bounded by voices × unison × samples, whatever
  the AI set. Budget: NFR-03 (8 voices, 7-voice unison, under 10% of one core at 48 kHz, 128
  frames, on the M1 Mac). The worst-case patch (8 voices, 16-voice unison on both oscillators,
  every route, delay at full feedback) must still finish inside the block deadline, with the
  spare slots of R33 all fading.
- **R36. Finite output, whatever the AI writes.** `ScopedNoDenormals` covers the block. The
  filter clamps its state at full resonance, the delay clamps at `fx.delay_feedback` 0.95, the
  drive clamps its input; a voice whose output turns NaN or infinite is reset to silence, and
  the output limiter (ENG-16) never passes a non-finite sample to the host.
- **R37. Deterministic.** Unison start phases, the wavescript `noise()` table and anything else
  random use a per-instance generator seeded in `prepareToPlay` and `reset()`, never a global
  one. The same patch, MIDI and block size give the same samples, which the regression renders,
  the ears and ENG-08's comparison with the Python reference depend on. Every offline render
  (tests, ears, History previews, evals) uses one fixed block size, 128 frames, unless a test is
  about block sizes; with a static patch the output does not depend on the block size at all
  (R13), and R31's test checks that.
- **R38. Zero latency.** SYNOMBIE reports zero latency. If a stage ever adds some (oversampled
  drive with Sledge Distortion's clip types, PO-08), the value is set only in `prepareToPlay`
  and never changes with a parameter, a structure or a preset.
- **R39. Thin `processBlock`.** It picks up structures, reads targets, splits at MIDI, calls the
  `dsp` stages and writes meters; signal maths lives in `dsp` classes with their own unit tests.
  A `processBlock` body over 60 lines needs a reason recorded here. Moving the body into one
  helper to get under the limit does not count: the limit is on what the block does in one place,
  and review reads it that way.

## 6. Out of the audio thread (R50, R51)

- **R50. Meters and display values** (output level, active voices, the clipping flag) are written
  into atomics and read by the UI on its timer. Anything that needs audio (a scope) goes through
  a fixed lock-free ring that the message thread reads, checking the ring's counters before and
  after its copy and dropping a copy that was overwritten (Model 51 X's `InputTap` protocol).
  The UI never touches an audio buffer, and the audio thread never wakes the UI.
- **R51. Nothing the AI needs comes from the live output.** The ears, the History preview and the
  eval harness render offline (R60). A chat turn never waits on, or reads, the live audio.

## 7. The ears and other instances (R60 to R63)

- **R60. The ears have their own engine.** `render_and_analyze` (EAR-01), the 4 s `preview.ogg`
  (LIB-03) and eval renders (EVL-02) build a separate engine from a snapshot of the patch on the
  analysis worker (the preview on the I/O worker), with their own buffers and structures. They share no object with the live
  engine (EAR-04).
- **R61. The analysis worker never competes as real time.** It runs at normal priority, one
  render at a time per instance, so a chat turn's renders slow the chat, never the audio.
- **R62. No mutable statics on the audio path.** Several instances run in one process (HST-04),
  and the ears run the same `dsp` classes on another thread at the same time, so `dsp` and the
  engine's audio path hold no mutable static or global state. Read-only tables shared between
  instances are built before the first `prepareToPlay` returns.
- **R63. The process-wide MCP server never reaches an audio thread.** It talks to an instance's
  tool registry, which marshals to that instance's message thread (R11). One instance's edits
  cannot reach another's audio (HST-04).

## 8. Memory order (R70, R71)

- **R70.** Knob targets and meters: `memory_order_relaxed`. Hand-over counters: release on
  publish, acquire on take. `seq_cst` is not a fix for a design that needs a lock.
- **R71.** Every atomic the audio thread uses is lock-free on all three platforms
  (`static_assert (std::atomic<T>::is_always_lock_free)` next to its declaration).

## 9. How each rule is checked (R90 to R100)

| ID | Check | Rules | Status |
| --- | --- | --- | --- |
| R90 | Allocation counter in every offline render: `allocationsInProcessBlock == 0`, counting allocations and frees through operator new and delete, plain, aligned and nothrow (malloc only under `tsan`) | R01, R08, R30, R33 | Built (`tests/support/AllocationTracker`) |
| R91 | RealtimeSanitizer: the `rtsan` preset (Clang 20+, `-fsanitize=realtime`) and its CI job run every test with the audio path marked `SYNOMBIE_NONBLOCKING`; a probe that mallocs must be caught | R01 to R06, including `malloc`, aligned `new` and locks the counter misses | Built |
| R92 | Hand-over stress test: knob writes and structure swaps from another thread while rendering; zero allocations, no missed deadline, and afterwards the sound of a new instance given the same patch | R10, R20 to R27 | Built for the engine (`tests/integration/HandOverStressTests.cpp`); wavetable swaps still only in the prototype (`reference/rt/rt_handoff.cpp`, ctest `stress:`) until M4 |
| R93 | `tsan` and `asan` presets and the CI sanitizer job | R02, R62, R70 | Built |
| R94 | Chat-turn render test: a 5-change `set_params`, an `add_modulation`, a change of wavetable, then Reject, all mid-note; zero allocations, largest sample step within the plain renders', output finite, and the note ends as if never touched | R13 to R16, R25, R26 | Built (`tests/audio/MidNoteChangeTests.cpp`); a scripted table joins it in M4 |
| R95 | Stepped-parameter test: every whole-number, on/off and choice row of the schema through its values mid-note, apart and faster than a fade, no click; and drawn LFO shapes changed every 29 ms | R15 | Built (`tests/audio/MidNoteChangeTests.cpp`) |
| R96 | Patch fuzz: 200 random patches inside the schema's ranges, with every route, each jumping to another mid-note; no NaN or infinite sample. The heaviest patch (R35), block by block, inside the deadline | R35, R36 | Built (`tests/audio/PatchFuzzTests.cpp`, `PerformanceTests.cpp`) |
| R97 | Ears-while-playing test: `render_and_analyze` on the analysis worker while the live engine renders; the live thread counts zero allocations and its output matches a render without the ears | R51, R60, R62 | M2, with the ears port |
| R98 | Four instances on four threads, each edited through its own registry; each output matches its solo render | R62, R63 (HST-04) | Built (`tests/integration/McpHubTests.cpp`), with a fifth instance edited meanwhile |
| R99 | A never-list check in `verify.sh` (`scripts/check-boundaries.sh`): in `src/dsp`, raw `new`, `delete` and `malloc`, string, node and `std::function` containers, `shared_ptr`, locks and spin flags, I/O and `printf`, `throw` and `try`, global randomness, JUCE; in every module but `net`, mutable statics and `thread_local`; in `processBlock`, logging, `juce::String`, `std::vector`, `new`, locks, message-thread calls, `setValueNotifyingHost`, `ValueTree`, parameter lookups by id, and a body over 60 lines. Comments and string literals are ignored. `scripts/test-checks.sh` plants each violation and fails if the check misses it | R01 to R08, R10, R37, R39, R62 | Built. Not followed: what `processBlock` calls (R91), a vector resized in `dsp` `process()` (R90, R91) |
| R100 | `static_assert (std::atomic<T>::is_always_lock_free)` next to every atomic the audio thread reads | R71 | Built for `master.volume_db`; each new atomic adds its own |

**Review.** Every change under `src/dsp` or `src/engine` is read against sections 2 to 5 before
merge (RUNBOOK, "Real-time code review"). A new rule, or an exception to one, is written here
first, with its reason, in the same commit.

## 10. Changes this asks of the TDD

- Wavetables: band-limited copies are built with the table on the build worker (R24), not per
  note in the engine, by harmonic count so they survive a sample-rate change (R23a).
- Mod routes: amounts glide when the route set changes (R26).
- Threads table: add the build worker (R22), and note that host automation can arrive on the
  audio thread (R12).
