# State

_Updated 2026-12-21_

## Now
- Milestone progress, spikes included: `docs/ROADMAP.md` (M0 nearly done, M1 under way).
- Sound: the whole ENG-01 to ENG-06 path plays and every knob is heard (env2 and the LFOs through
  a mod route). Routes come from presets, saved projects and MCP, with no control on screen yet.
- Patch model, presets and plugin state (PAT-01 to PAT-06, HST-03) go through
  `engine::PatchBinding`; the four MCP tools (`engine::McpTools`) too. Spikes: ROADMAP's M0.
- The user made several sounds from the terminal over MCP and likes them (2026-12-21). cb4a595
  is the VST3 installed on the Windows 11 dev machine (MSVC Build Tools 2026); there, run
  builds, `verify.sh` and pushes (the pre-push hook builds) inside `vcvars64`.

## Next
The user wants to describe a sound (Reese bass, warm pad) and have the agent make it. Steps 1 to
3 are proposed for that, ahead of the rest of M1; the order is not agreed yet: ask first.
1. Modulation panel in `src/ui`: a row per route (source, target, amount, remove) and an Add,
   through `PatchBinding::edit`, agents' routes included. The user looked for one.
2. Sound-design guide in `McpTools::instructions()`: short recipes (Reese, pad, pluck, lead, sub,
   keys); the prototype's `REFERENCE_PATCH` (`reference/synthproto/tools.py`) is a start.
3. Ears: port the prototype's `render_and_analyze` (module `ears`) and serve it over MCP.
4. M1 engine: pitch bend and sustain (ENG-10, ENG-11), prototype too; unison fades (R15).
5. M0 leftovers: host matrix (HST-02); load both builds on the M1 Mac; with keys set, run
   `synombie_engine_tests "[.live][hosted]"` and record replies over the `claude_*.json` fixtures.
6. Compare the engine with the prototype's renders (ENG-08), then the audio thread checks R91 to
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
- Kit check: AGENTS.md's old Rules section; sessions load 13.8 KB of 9 KB. `/workflow:kit` fixes.
- `docs/design/` is exported from the working documents; edit there, or say so in the commit.
