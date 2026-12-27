# State

_Updated 2026-12-27_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done, M1 under way, M2 started).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11, ENG-13 and ENG-15 to ENG-23 play, and every knob is heard (env2, env3
  and the LFOs through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- Chat with Undo, History, Library, ratings and taste (SND-04, SND-05) work in the editor, tested with a scripted
  model only: no real model, DAW or by-hand check of anything after Undo.
- Chat turns are logged (EVL-01); MCP edits are in no log or History, which is in memory only. Installed
  VST3: the M1 Mac has all of this; the Windows PC an older one (unverified).

## Next
Vision (user): `docs/plans/2026-12-21-surprising-sounds.md`. Every item here needs the user, a DAW, a key or the PC.
1. Windows PC (user: after the merge of ENG-13, not before): build `release`, run `synombie_engine_tests
   "[performance]"` with other programs closed: the first measurement there with the reverb. Then install it; host matrix (HST-02) on both.
2. Built but unheard: the user listens to the singer's vibrato, pitch drop, accented gate and patterned wobble (their
   amounts are guesses until then), and tries the mod wheel (`lfo*.depth`) and the drawing panel in a DAW.
3. M1 Mac: the user tries the window, names in automation lanes and LFOs in a DAW, with a real model. Ask for "a
   dark reese bass, surprise me" a few times: does it layer movements, do the results differ? Rate and save some:
   does `agent::tasteFor` help, or make all alike? Then read its turn log: turn cost against NFR-05?
4. By ear, the user: the other recipes and techniques. Good so far: Reese, pad with reverb, "a bit brighter", two surprises, pedal, bend.
5. With keys set, run `synombie_engine_tests "[.live][hosted]"`; record replies over the hand-written fixtures.
6. Ask the user what to plan next: the redesign of the window (UX-05), or the rest of M2.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- A Reese is clean, with no resonance or drive, and experimental is not a wah (user, by ear, 2026-12-24).

## Known issues
- macOS, Windows: a host saving off its main thread races the patch timer; Linux's `HostCallLock` could hang there.
- CI's macOS job cancelled before its first step (no runner): rerun it. One `verify.sh` at a time (CPU tests); `git add` new files first.
- JUCE pin moved, juceaide fails: delete `_deps/juce-build/tools` and `vst3_helpers` in `build/<preset>/`.
- The ears give no pitch for some low or wobbling notes, a wrong one for the wobble recipe high up; they play with the mod wheel at rest.
- Apple's Clang accepts `==` on floats (tests: `Catch::Approx`) and missing standard includes; GCC and MSVC do not.
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`; its `python3` is the Store stub: `python -m pytest`
  from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there: split it.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- The wobble bass's sound guide is 8 characters under its limit (`SoundGuideTests.cpp`): shorten it before adding.
- CPU (NFR-03, budget 10%): 3.1% on the M1; 6 to 9% on the Windows PC before the reverb and ENG-13. Envelope times step per block.
- A route or LFO shape edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back. Knobs have no undo.
- `docs/design/` is exported from working documents that lack: LIB-08, MCP-07, ENG-12 to 16, ENG-20 to 23, EAR-05, SND-01 to 05, `PLAN.md`'s
  ticks, the TDD's agent loop, preset keys and taste sections, `AUDIO-THREAD.md`'s bend, pedal and R11 rules.
