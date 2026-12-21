# State

_Updated 2026-12-20_

## Now
- Milestone progress, spikes included: `docs/ROADMAP.md` (M0 nearly done, M1 under way).
- Sound: 8 voices of two wavetable oscillators, a per-voice filter and the env1 envelope, then
  master volume (ENG-01 to ENG-03). Osc, filter and env1 knobs play; env2, LFOs, mod routes
  and FX are stored but not heard yet.
- Patch model, presets and plugin state (PAT-01 to PAT-06, HST-03) go through
  `engine::PatchBinding`; MCP set_params too. Providers and MCP spikes: ROADMAP's M0.
- CI green on `main` at 17959f2, 2026-12-20. Windows 11 (MSVC Build Tools 2026) is a dev
  machine: run builds, `verify.sh` and pushes (the pre-push hook builds) inside `vcvars64`.

## Next
1. On the M1 Mac: load the Standalone and VST3, listen to `tests/fixtures/synth_notes_48k.wav`.
2. With keys set: `synombie_engine_tests "[.live][hosted]"`; then replace the hand-written
   `claude_*.json` fixtures with recorded replies.
3. Rest of M0: host matrix (HST-02).
4. M1 engine port: env2 and the LFOs with the mod matrix, per voice (ENG-03 to ENG-05), then
   drive and delay (ENG-06).
5. Per AUDIO-THREAD.md: Model 51 X's `LockFreeHandOver.h` (list in `NOTICE`) for mod routes and
   wavetables; pitch bend and sustain (ENG-10, ENG-11), prototype too.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids until the UI gets display names; no unit label (the
  schema's value text has it). Integer and enum values round halves to even, as Python does.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- MCP token: `SYNOMBIE_MCP_TOKEN` (16+ chars), else new each run, until the M3 Connect panel.
- `patch` reports refusals in result structs (`error` set, patch unchanged), never throws.
- Presets keep the prototype's format id `aisynth-preset`, version 1 (SCH-05).
- Filter: an SVF with the prototype's Q and RBJ response; lp24 (two stages) is -6 dB at cutoff.

## Known issues
- `verify.sh` on Windows: the reference step finds only the Store `python3` stub; run
  `python -m pytest` from `reference/` in a venv. `scripts/test-checks.sh` takes ~35 min there.
- Wavetable copies go by octave: a note can lose up to half the prototype's harmonics (ENG-08).
- Not yet click-free: unison count (R15), wavetable change (R25); envelope times step per block.
- CPU (NFR-03, 8 voices, 7-voice unison, filter on): 7.0% of a core on Windows; mod matrix and FX
  must fit in 10%. Profile on the M1 Mac. macOS builds are arm64 only (universal before release).
- Knob moves record no undo step yet (M2 UI); undoing an AI turn puts back later knob moves.
  The patch model asserts the message thread; check hosts restoring state elsewhere (HST-02).
- Kit check: AGENTS.md's old Rules section; sessions load 13.8 KB of 9 KB. `/workflow:kit` fixes.
- `docs/design/` is exported from the working documents; edit there, or say so in the commit.
