# State

_Updated 2026-12-23_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done, M1 under way, M2 started).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11 and the reverb (ENG-15) play, and every knob is heard
  (env2 and the LFOs through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- The chat works in `engine` (`SynthProcessor::getChat()`), tested with a scripted model only; nothing
  in the editor drives it. The chat and MCP run the same tools (`engine::ToolRunner`).
- The M1 Mac has the current build installed as VST3. The Windows PC's is older (unverified).

## Next
Vision (user): a synth that learns its user's taste and surprises them (SND-01 to SND-05,
`docs/plans/2026-12-21-surprising-sounds.md`). The guide, ears and variations are in.
1. The chat panel in `ui`: prompt, reply, Cancel, and a diff card with Accept and Reject, on
   `engine::ChatWorker` (`docs/design/TDD.md` "Agent loop", step 6). It replaces `ui::ProviderPanel` and
   `engine::ProviderCall`, whose `choices()` and `connectionTo()` move out first.
2. Then the on/off toggle (CHT-06) and `ITurnLog` in `storage` (EVL-01).
3. With keys set, run `synombie_engine_tests "[.live][hosted]"`, try a real chat turn per provider, and
   record replies over the hand-written `claude_*.json` and `openai_*.json` fixtures.
4. Ask the user, by ear: recipes, techniques and word targets (SND-01, SND-02); whether variations are
   too timid or too wild (SND-03: `nudge` in `src/schema/Schema.cpp`); reverb, pitch bend, sustain pedal.
5. Windows PC: build, install, measure CPU with the reverb. Host matrix (HST-02) on both machines.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).

## Known issues
- pluginval's one crash on Linux (CI run 51469389040, seed 0x75fb20b): the likely cause is fixed, a host thread
  saving or loading beside the patch timer, which could free mod routes twice (`engine::HostCallLock`). Never
  reproduced on Linux itself: run CI there before merging. On macOS and Windows a host that saves or loads off
  its main thread still races the timer; a lock there could hang the host.
- Run one `verify.sh` at a time, on a quiet machine: R92 counts missed blocks. The merge gate runs its own.
- GCC refuses `==` on floats and Clang on macOS does not: in tests use `Catch::Approx`.
- CI's macOS job can be cancelled before its first step (no runner): rerun it.
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`. Its `python3` is the Store stub: run
  `python -m pytest` from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there: split it.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- CPU (NFR-03, budget 10%): about 3% on the M1; 6 to 9% on the Windows PC before the reverb.
- A route edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back.
  Knob moves record no undo step, and undoing an AI turn puts back later ones. Envelope times step per block.
- Kit check: AGENTS.md's old Rules section, and context over budget. `/workflow:kit` fixes both.
- `docs/design/` is exported from the working documents; they still need LIB-08, MCP-07, ENG-12 to 15,
  SND-01 to 05, the TDD's agent loop steps, `AUDIO-THREAD.md`'s bend and pedal rules.
