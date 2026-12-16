# SYNOMBIE audio thread rules

_Design document, 2026-12-16. Requirement IDs (NFR-01, ENG-07 and so on) are defined in
[RDD.md](RDD.md); the threads and the hand-over are introduced in [TDD.md](TDD.md), "Threading
and real-time handoff". This file is the rulebook: what code on the audio thread may and may not
do, how everything else reaches it, and what checks each rule._

The rules are adapted from Model 51 X, whose amp engine runs the same pattern in production
(its `AGENTS.md` "Real-time discipline" and `docs/ARCHITECTURE.md`). SYNOMBIE has more writers
than an amp: the knob page, the host's automation, the built-in chat, MCP agents and preset
loads all change the sound, often in batches, while the audio keeps playing. Every one of them
reaches the audio thread the same way.

## What counts as the audio thread

Everything the host's audio callback reaches: `SynthProcessor::processBlock`, every `dsp`
`process()` and the functions they call, voice start and stop, MIDI handling inside the block,
and the pick-up of handed-over structures. A function that may run there is written as if it
always does. It is marked `noexcept`, and once the RealtimeSanitizer job exists (AT-40) also
`[[clang::nonblocking]]`.

## The never list (AT-01 to AT-09)

Code on the audio thread never:

| ID | Never | Includes |
| --- | --- | --- |
| AT-01 | Allocates or frees memory | `new`/`delete`, `malloc`, growing a `std::vector`, `std::string`, `juce::String`, `juce::var`, `ValueTree`, `std::function` with a large capture, the last `shared_ptr` reference going away |
| AT-02 | Locks or waits | `std::mutex`, `juce::CriticalSection`, `SpinLock`, `condition_variable`, `atomic::wait`, `sleep`, a `std::atomic<T>` that is not lock-free (`static_assert (std::atomic<T>::is_always_lock_free)`) |
| AT-03 | Does I/O or system calls | files, sockets, HTTP, the keychain, the clock beyond `juce::Time::getHighResolutionTicks`, the console |
| AT-04 | Logs | `DBG`, `juce::Logger`, `std::cout`. Diagnostics are counters in atomics, read by the message thread |
| AT-05 | Throws or calls what may throw | anything not `noexcept`; `std::vector::at`, `std::stoi`, JSON parsing |
| AT-06 | Talks to the message thread except through AT-10 to AT-19 | `MessageManager::callAsync`, `AsyncUpdater::triggerAsyncUpdate`, `ChangeBroadcaster`, `ValueTree` listeners, `setValueNotifyingHost`, `Component::repaint` |
| AT-07 | Touches the patch model, the tool registry, the agent loop, the MCP server or the library | any of them; they are message- or worker-thread objects (TDD components table) |
| AT-08 | Runs work whose cost depends on the data in an unbounded way | parsing an expression, building a wavetable or its band-limited tables, an FFT sized per note, an iterative solver without a fixed iteration cap |
| AT-09 | Frees or destroys a structure it was handed | the old structure goes back to its producer (AT-13) |

`prepareToPlay`, `releaseResources`, the constructor and `setStateInformation` are not the audio
thread: they may allocate. `reset()` may be called by the host from either side, so it follows
the never list.

## How changes reach the audio thread (AT-10 to AT-19)

There are exactly two paths in, and one way out.

**Knob values (AT-10 to AT-12).**

- **AT-10.** Each parameter is one `std::atomic<float>` target (the APVTS raw value). The audio
  thread reads it once per block with `memory_order_relaxed`, never per sample.
- **AT-11.** The DSP owns the smoothing: the engine hands a stage its targets once per block and
  the stage moves to them itself, in the log domain for log parameters, over 20 ms (ENG-07).
  Every value that reaches the sound is smoothed, including one changed by a chat or MCP batch.
- **AT-12.** A batch of knob values from the patch model (one `set_params` call) may land across
  one block boundary; the smoothing hides it. Anything that must change together, in the same
  block, is a structure (AT-13), not several knobs.

**Structures (AT-13 to AT-17).** Mod routes, wavetables with their band-limited tables, the voice
layout, and any other state larger than one number.

- **AT-13.** A structure is built whole and immutable off the audio thread, sized for the current
  sample rate and maximum block size, and published as an owned pointer through a fixed-capacity
  single-producer, single-consumer hand-over. The audio thread picks up only the newest one, at a
  block boundary; it returns the one it replaces, and any older unpicked ones, through the same
  hand-over, and the producer frees them. Nothing is dropped and nothing is freed on the audio
  thread. Model 51 X's `engine/LockFreeHandOver.h` is the pattern to port (GPL-3.0, compatible
  with SYNOMBIE's AGPLv3; list it in `NOTICE` when it is copied).
- **AT-14.** One producer per hand-over. The patch model, on the message thread, is the only
  producer of patch structures; the chat and MCP workers ask it to change the patch and never
  publish themselves (TDD threads table: they "never touch patch state directly").
- **AT-15.** The producer drops a structure built for a sample rate or block size that the
  session has since left, and a newer request supersedes one still being built.
- **AT-16.** A swap that would be audible (a new wavetable, a voice layout) crossfades or swaps at
  a zero point inside the stage, the same way Model 51 X's `CabSlot` dips for 2.5 ms. A swap never
  clicks.
- **AT-17.** When the hand-over is full the producer keeps its structure and retries on its next
  tick; the audio thread never waits for room.

**Out of the audio thread (AT-18, AT-19).**

- **AT-18.** Meters and display values are written by the audio thread into atomics, or, for
  anything that needs audio (a scope, a level history), copied into a fixed lock-free ring that
  the message thread reads and analyses on its own timer. The UI never touches an audio buffer.
- **AT-19.** The ears (EAR-01 to EAR-04) render on their own offline copy of the engine on the
  analysis worker, with their own buffers. The live audio thread does no analysis and shares no
  buffer with them.

## Inside the block (AT-20 to AT-29)

- **AT-20. Prepared up front.** `prepareToPlay` allocates everything the block needs: the
  voice pool at its maximum polyphony, with 16 unison voices per oscillator (RDD ENG-01), scratch buffers
  for the declared maximum block size, delay lines for the longest delay time, the hand-over
  rings. Collaborators are created in constructors or `prepareToPlay`, never in the block.
- **AT-21. Any block size.** `processBlock` works for every block from 1 sample to more than the
  host declared: a longer block is rendered in chunks of the prepared size, never by growing a
  buffer. Tested from 1 to 4096 samples (existing processor tests).
- **AT-22. Sample-accurate MIDI.** The block is split at each MIDI event, so a note starts and
  stops on its own sample (as `SynthProcessor::processBlock` does today).
- **AT-23. Voice allocation never allocates.** Voices live in a fixed pool; a note on with every
  voice busy steals one (oldest released first, then oldest held) with a short fade, and a
  stolen or ended voice goes back to the pool.
- **AT-24. Per block, not per sample.** A virtual call or a parameter read per block is fine; per
  sample is not. Contracts between `engine` and `dsp` take whole blocks.
- **AT-25. Thin `processBlock`.** It orchestrates and computes nothing: pick up structures, read
  targets, split at MIDI, call the `dsp` stages, write meters. Signal maths lives in `dsp`
  classes with their own unit tests. A `processBlock` body over 60 lines needs a reason recorded
  here (Model 51 X checks this in `check-boundaries.sh`).
- **AT-26. Bounded worst case.** The cost of a block is bounded by voices × unison × samples,
  whatever the patch or the AI wrote. The budget is NFR-03 (8 voices, 7-voice unison, under 10%
  of one core at 48 kHz, 128 frames), and the worst-case patch (full polyphony, 16-voice unison on both
  oscillators, every route) must
  still finish inside the block deadline.
- **AT-27. Finite output.** `juce::ScopedNoDenormals` covers the whole block. A stage that can
  blow up (resonance, feedback, drive) clamps its state, and a voice whose output turns NaN or
  infinite is reset to silence, so the plugin never outputs a non-finite sample whatever values
  the AI sets.
- **AT-28. Latency is fixed.** SYNOMBIE reports zero latency. If a stage ever adds some
  (oversampling, look-ahead), the reported value changes only in `prepareToPlay`, never with a
  parameter, a structure or a preset.
- **AT-29. State loads off the audio thread.** `setStateInformation` (a preset, a host project)
  runs on the message thread or whatever thread the host uses, never inside `processBlock`; it
  rebuilds the patch model, which publishes knob targets (AT-10) and structures (AT-13). It never
  waits for the audio thread.

## Memory order (AT-30, AT-31)

- **AT-30.** Knob targets and meters: `memory_order_relaxed`. A hand-over's counters:
  release on publish, acquire on take. Nothing else needs more; `seq_cst` is not a fix for a
  design that needs a lock.
- **AT-31.** A reader of a ring that the audio thread writes checks that what it copied was not
  overwritten while it copied (Model 51 X's `InputTap` protocol: load the counters, copy, load
  them again, drop the copy if they moved).

## How the rules are checked (AT-40 to AT-45)

| ID | Check | Covers | Status |
| --- | --- | --- | --- |
| AT-40 | RealtimeSanitizer job (Clang 20+, `-fsanitize=realtime`), audio-path functions marked `[[clang::nonblocking]]` | AT-01 to AT-06, including the `malloc`, aligned `new` and locks the counter misses | Menu (ROADMAP); adopt in M1 with the engine port |
| AT-41 | Allocation counter in every offline render, `allocationsInProcessBlock == 0` | AT-01, AT-20, AT-23 | Built (`tests/support/AllocationTracker`) |
| AT-42 | Hand-over stress test: knob writes and structure swaps from another thread while rendering, zero allocations, no deadline misses, nothing out of order | AT-10 to AT-17 | Built for the prototype (`reference/rt/rt_handoff.cpp`, ctest `stress:`); the C++ engine's hand-over gets the same test in M1 |
| AT-43 | `tsan`, `asan` presets and CI job | AT-02, AT-30, AT-31 | Built |
| AT-44 | Engine tests that swap a wavetable, load a preset and run a chat-sized `set_params` batch mid-render: zero allocations, no click (largest sample step against the plain render), output finite | AT-12, AT-16, AT-27, AT-29 | To write in M1 |
| AT-45 | A check script in `verify.sh` that refuses the never-list names (`DBG`, `Logger`, `std::mutex`, `CriticalSection`, `callAsync`, `triggerAsyncUpdate`, `std::string`, `juce::String`, `throw`) in `src/dsp` and in `processBlock`, and a `processBlock` over 60 lines | AT-01 to AT-06, AT-25 | To write, from Model 51 X's `check-boundaries.sh` |

**Review.** Every change under `src/dsp` or `src/engine` is read against the never list before
merge (RUNBOOK, "Real-time code review"). A new rule, or an exception to one, is written here
first, with the reason, in the same commit.

## Open points for the TDD

- **Per-note band-limiting.** The TDD's wavetable section says band-limiting "happens per note in
  the engine". Under AT-08 that work moves into the structure: the worker builds the band-limited
  tables (one per octave) when it renders the expression, and a note only picks the table for its
  pitch.
- **Batches that must land together.** If a chat turn ever needs knobs and routes to change in
  the same block (AT-12), the patch model publishes them as one structure. No requirement asks
  for it yet.
