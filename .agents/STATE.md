# State

_Updated 2026-12-22_

## Now
- Milestone progress, spikes included: `docs/ROADMAP.md` (M0 nearly done, M1 under way).
- Sound: the whole ENG-01 to ENG-06 path plays and every knob is heard (env2 and the LFOs through
  a mod route). Routes are made in the modulation panel, by presets, saved projects and MCP.
- Patch model, presets, plugin state (PAT-01 to 06, HST-03), MCP tools: `engine::PatchBinding`.
- On the Windows 11 dev machine (MSVC Build Tools 2026), run builds, `verify.sh` and pushes (the
  pre-push hook builds) inside `vcvars64`.

## Next
Vision (user): a synth that learns its user's taste and surprises them (SND-01 to SND-05,
`docs/plans/2026-12-21-surprising-sounds.md`). The guide, ears and variations are in.
1. Ask the user which recipes sound wrong, and how the techniques and word targets land by ear
   (SND-01, SND-02). Ask too whether variations are too timid or too wild (SND-03, measured but
   not yet judged by ear): each knob's range is its `nudge` in `src/schema/Schema.cpp`.
2. Agreed with the user (2026-12-22), one PR each, in this order: presets for agents, saved, listed
   and loaded (LIB-08; needs the `storage` module); pitch bend and sustain (ENG-10, ENG-11),
   prototype too; click-free fades (R15); a reverb in the MVP (new in the RDD): try `Reverb2` from
   surge-synthesizer/sst-effects (GPL-3.0; SSE, so the M1 Mac needs `simde`), measure its CPU first.
3. M0 leftovers: host matrix (HST-02); load both builds on the M1 Mac; with keys set, run
   `synombie_engine_tests "[.live][hosted]"` and record replies over the `claude_*.json` fixtures.
4. Compare the engine with the prototype's renders (ENG-08), then the audio thread checks R91 to
   R96. Scripted wavetables go through `engine::LockFreeHandOver` (R21, R25, M4).

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- MCP token: `SYNOMBIE_MCP_TOKEN` (16+ chars), else new each run, until the M3 Connect panel.

## Known issues
- `verify.sh` on Windows: the reference step finds only the Store `python3` stub; run
  `python -m pytest` from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there.
- Wavetable copies go by octave: a note can lose up to half the prototype's harmonics (ENG-08).
- Not yet click-free: unison count (R15), wavetable change (R25); envelope times step per block.
- CPU (NFR-03, 8 voices, 7-voice unison, 5 mod routes, FX): 6 to 9% of a core on Windows, budget
  10%, on a quiet machine (a busy one fails the test). Profile on the M1 Mac. macOS builds are arm64 only (universal before release).
- Knob moves record no undo step yet (M2 UI); undoing an AI turn puts back later knob moves.
  The patch model asserts the message thread; check hosts restoring state elsewhere (HST-02).
- Kit check: AGENTS.md's old Rules section; sessions load 14 KB of 9 KB. `/workflow:kit` fixes.
- `docs/design/` is exported from the working documents (edit there, or say so in the commit);
  they still need LIB-08, MCP-07, ENG-12 to 14, SND-01 to 05 (variation tools, `nudge`).
