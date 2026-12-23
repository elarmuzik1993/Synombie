# State

_Updated 2026-12-23_

## Now
- Milestone progress, spikes included: `docs/ROADMAP.md` (M0 nearly done, M1 under way).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11 and the reverb (ENG-15) play, and every knob is heard
  (env2 and the LFOs through a mod route). No stepped parameter clicks (R15). Ten presets measure
  within 10% of the prototype (ENG-08), and open bright sounds are no longer too dark.
- The audio thread checks R91 to R96 are built (`docs/design/AUDIO-THREAD.md`); R98 waits for M3.
- Routes are made in the modulation panel, by presets, saved projects and MCP. Agents can also vary
  a sound, undo their own edits, and save, list and load presets (`engine::ToolRunner`).
- The M1 Mac has the current build installed as VST3. The Windows PC's is older (unverified).

## Next
Vision (user): a synth that learns its user's taste and surprises them (SND-01 to SND-05,
`docs/plans/2026-12-21-surprising-sounds.md`). The guide, ears and variations are in.
1. Ask the user, by ear: which recipes sound wrong, how the techniques and word targets land
   (SND-01, SND-02), and whether variations are too timid or too wild (SND-03): each knob's range
   is its `nudge` in `src/schema/Schema.cpp`.
2. Ask how the reverb and its defaults, the pitch bend and the sustain pedal feel when played.
3. On the Windows PC: build, install, and measure CPU with the reverb (see Known issues).
4. M0 leftovers: host matrix (HST-02); load both builds on the M1 Mac; with keys set, run
   `synombie_engine_tests "[.live][hosted]"` and record replies over the `claude_*.json` and
   `openai_*.json` fixtures.
5. M2 (`docs/ROADMAP.md`): the chat runs in `engine` (`SynthProcessor::getChat()`), but nothing in the
   editor drives it. Next: the chat panel with its diff card, replacing `ui::ProviderPanel` and
   `engine::ProviderCall`; then the on/off toggle (CHT-06) and `ITurnLog` in `storage` (EVL-01).
   Scripted wavetables go through `engine::LockFreeHandOver` (R21, R25, M4).

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- MCP token: `SYNOMBIE_MCP_TOKEN` (16+ chars), else new each run, until the M3 Connect panel.

## Known issues
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`. The reference step finds only
  the Store `python3` stub: run `python -m pytest` from `reference/` in a venv.
  `scripts/test-checks.sh` takes ~35 min there, over 5 on the M1: split its cases to run at once.
- On macOS the `asan` preset's leak check is unsupported: after building, run
  `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- CI's macOS job can be cancelled before its first step (no runner): rerun it.
- Built-in wavetables take about 50 MB per process, a scripted one about 16 MB (R23a).
- Envelope times step per block (their level never jumps).
- CPU (NFR-03, budget 10%, quiet machine): about 3% with everything on the M1; 6 to 9% on the
  Windows PC before the reverb. A light load reads up to ten times higher per block in real time on the
  M1, whose cores slow down between blocks. macOS builds are arm64 only (universal before release).
- A mod route the user edits by hand while a chat turn is open or undecided counts as the turn's:
  Reject takes it back too (PAT-06 covers knobs only).
- Knob moves record no undo step yet (M2 UI); undoing an AI turn puts back later knob moves.
  The patch model asserts the message thread; check hosts restoring state elsewhere (HST-02).
- Kit check: AGENTS.md's old Rules section; sessions load 14 KB of 9 KB. `/workflow:kit` fixes.
- `docs/design/` is exported from the working documents (edit there, or say so in the commit); they
  still need LIB-08, MCP-07, ENG-12 to 15, SND-01 to 05, `AUDIO-THREAD.md`'s bend and pedal rules.
