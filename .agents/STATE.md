# State

_Updated 2026-12-26_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done, M1 under way, M2 started).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11, reverb and limiter (ENG-15, ENG-16) play, and every knob is heard
  (env2 and the LFOs through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- The chat panel (`ui::ChatPanel`, `ui::DiffCard`) drives `engine::ChatWorker`; a switch in the header hides
  it (CHT-06); Undo takes back accepted turns (PAT-05). Tested with a scripted model only. The chat and MCP
  run the same tools (`engine::ToolRunner`).
- History (LIB-01, LIB-02): every sound the chat made, in memory (`engine::History`), loaded from the header.
  Any of them is saved to the library from there (LIB-03), and Library beside it loads presets back (LIB-04).
- Taste signals (SND-04) are recorded: `taste-*.jsonl` beside the turn log, and in saved presets. Nothing reads them yet.
- Chat turns are logged (EVL-01), MCP edits not yet.
- The M1 Mac has the build with the chat's Undo (2026-12-26) installed as VST3. The Windows PC's is older (unverified).

## Next
Vision (user): a synth that learns its user's taste and surprises them (`docs/plans/2026-12-21-surprising-sounds.md`).
1. Ask the user, by ear: the other recipes and techniques. Good so far: the Reese, the pad with reverb, "a bit
   brighter", two surprises, experimental, pedal and bend (2026-12-26, patches made by hand from the guide).
2. Try the shorter sound guide with a real model: surprises still varied? Turn cost (turn log) against NFR-05?
3. With keys set, run `synombie_engine_tests "[.live][hosted]"`; record replies over the hand-written fixtures.
4. Taste (SND-05): send the closest liked presets as examples, show which, and let the user clear it.
5. Windows PC: build, install, measure CPU with the reverb. Host matrix (HST-02) on both machines.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- A Reese is clean, with no resonance or drive, and experimental is not a wah (user, by ear, 2026-12-24).

## Known issues
- macOS, Windows: a host saving off its main thread races the patch timer; Linux's `HostCallLock` could hang there.
- CI's macOS job can be cancelled before its first step (no runner): rerun it.
- The editor is 1026 px tall (822 with the chat off): more than a laptop may show. Not resizable yet.
- Run one `verify.sh` at a time, on a quiet machine: R92 counts missed blocks and fails on a busy one, `main` too.
- The format check sees tracked files only: `git add` new ones before `verify.sh`, or the push is refused.
- JUCE pin moved, juceaide fails: delete `_deps/juce-build/tools` and `vst3_helpers` in `build/<preset>/`.
- The ears give no pitch for some low or wobbling notes, a wrong one for the wobble recipe high up.
- GCC refuses `==` on floats and Clang on macOS does not: in tests use `Catch::Approx`.
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`. Its `python3` is the Store stub: run
  `python -m pytest` from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there: split it.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- CPU (NFR-03, budget 10%): about 3% on the M1; 6 to 9% on the Windows PC before the reverb.
- A route edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back.
  Knob moves record no undo step. Envelope times step per block.
- `docs/design/` is exported from the working documents; they still need LIB-08, MCP-07, ENG-12 to 16,
  SND-01 to 05, `PLAN.md`'s ticks, the TDD's agent loop steps and preset keys, `AUDIO-THREAD.md`'s bend, pedal and R11 rules.
