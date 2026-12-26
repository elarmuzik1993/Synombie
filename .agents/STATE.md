# State

_Updated 2026-12-26_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done, M1 under way, M2 started).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11 and ENG-15 to ENG-17 play, and every knob is heard (env2 and the LFOs
  through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- Chat with Undo, History, Library, ratings and taste (SND-04, SND-05) work in the editor, tested with a scripted
  model only: no real model, DAW or by-hand check of anything after Undo.
- Chat turns are logged (EVL-01); MCP edits are in no log or History, which is in memory only. Installed VST3: M1 Mac up to the chat's Undo; Windows PC older (unverified).

## Next
Vision (user): a synth that learns its user's taste and surprises them (`docs/plans/2026-12-21-surprising-sounds.md`).
1. LFO plan (`docs/plans/2026-12-26-lfo-improvements.md`): step 1, tempo sync, is built and not yet heard in a
   DAW; step 2 is start, phase and fade. Then a usability pass on the window, and LFO 3 and 4 before the redesign.
2. M1 Mac: install the release VST3. The user tries it in a DAW with a real model: rate and save a few basses and
   pads, then ask for similar ones. Do the examples (`agent::tasteFor`) help, or make every sound alike?
3. Read its turn log: surprises still varied with the shorter sound guide? Turn cost against NFR-05?
4. Ask the user, by ear: the other recipes and techniques. Good so far: the Reese, the pad with reverb, "a bit
   brighter", two surprises, experimental, pedal and bend (2026-12-26, patches made by hand from the guide).
5. With keys set, run `synombie_engine_tests "[.live][hosted]"`; record replies over the hand-written fixtures.
6. Windows PC: build, install, measure CPU with the reverb. Host matrix (HST-02) on both machines.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- A Reese is clean, with no resonance or drive, and experimental is not a wah (user, by ear, 2026-12-24).

## Known issues
- macOS, Windows: a host saving off its main thread races the patch timer; Linux's `HostCallLock` could hang there.
- CI's macOS job can be cancelled before its first step (no runner): rerun it.
- The editor is 1026 px tall (822 with the chat off): more than a laptop may show. Not resizable yet.
- Run one `verify.sh` at a time (the CPU tests measure time); `git add` new files first.
- JUCE pin moved, juceaide fails: delete `_deps/juce-build/tools` and `vst3_helpers` in `build/<preset>/`.
- The ears give no pitch for some low or wobbling notes, a wrong one for the wobble recipe high up.
- GCC refuses `==` on floats and Clang on macOS does not: in tests use `Catch::Approx`. Envelope times step per block.
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`; its `python3` is the Store stub: `python -m pytest`
  from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there: split it.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- CPU (NFR-03, budget 10%): about 3% on the M1; 6 to 9% on the Windows PC before the reverb.
- A route edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back. Knobs have no undo.
- `docs/design/` is exported from working documents that lack: LIB-08, MCP-07, ENG-12 to 16, SND-01 to 05, `PLAN.md`'s
  ticks, the TDD's agent loop, preset keys and taste sections, `AUDIO-THREAD.md`'s bend, pedal and R11 rules.
