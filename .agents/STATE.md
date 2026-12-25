# State

_Updated 2026-12-25_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done, M1 under way, M2 started).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11, reverb and limiter (ENG-15, ENG-16) play, and every knob is heard
  (env2 and the LFOs through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- The chat panel (`ui::ChatPanel`, `ui::DiffCard`) drives `engine::ChatWorker`; a switch in the header hides
  it (CHT-06). Tested with a scripted model only. The chat and MCP run the same tools (`engine::ToolRunner`).
- Every chat turn is logged once decided (EVL-01): `agent::ITurnLog`, written by `storage::TurnLog` on the
  process's one `storage::IoWorker`, which History and the library can use too. MCP edits are not logged yet.
- The M1 Mac has the turn log build (EVL-01) installed as VST3. The Windows PC's is older (unverified).

## Next
Vision (user): a synth that learns its user's taste and surprises them (`docs/plans/2026-12-21-surprising-sounds.md`).
1. Ask the user, by ear: "a bit brighter", surprise and experimental sounds (sent as WAVs, no verdict yet),
   then other recipes, techniques, bend, pedal. The Reese (C2, C4) and the pad with reverb: very good.
2. Undo of an accepted turn in the editor (PAT-05; the last box of its line in `docs/design/PLAN.md`).
3. With keys set, run `synombie_engine_tests "[.live][hosted]"` (one real chat turn per provider), and
   record replies over the hand-written `claude_*.json` and `openai_*.json` fixtures.
4. Windows PC: build, install, measure CPU with the reverb. Host matrix (HST-02) on both machines.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- A Reese is clean, with no resonance or drive, and experimental is not a wah (user, by ear, 2026-12-24).

## Known issues
- On macOS and Windows a host that saves or loads off its main thread races the patch timer: a lock there could
  hang the host. Linux has one (`engine::HostCallLock`), and its CI passed since (run 51635152712).
- The editor is 1026 px tall (822 with the chat off): more than a laptop may show. Not resizable yet.
- Run one `verify.sh` at a time, on a quiet machine: R92 counts missed blocks
  (with REAPER and Chrome open it failed on `main` too, 2026-12-25). The merge gate runs its own.
- The ears give no pitch for some low or wobbling notes, a wrong one for the wobble recipe high up.
- GCC refuses `==` on floats and Clang on macOS does not: in tests use `Catch::Approx`.
- CI's macOS job can be cancelled before its first step (no runner): rerun it.
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`. Its `python3` is the Store stub: run
  `python -m pytest` from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there: split it.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- CPU (NFR-03, budget 10%): about 3% on the M1; 6 to 9% on the Windows PC before the reverb.
- A route edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back.
  Knob moves record no undo step, and undoing an AI turn puts back later ones. Envelope times step per block.
- `docs/design/` is exported from the working documents; they still need LIB-08, MCP-07, ENG-12 to 16,
  SND-01 to 05, the TDD's agent loop steps and preset keys, `AUDIO-THREAD.md`'s bend, pedal and R11 rules.
