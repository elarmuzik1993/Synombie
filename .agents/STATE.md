# State

_Updated 2026-12-20_

## Now
- M0 (shell and spikes) in progress: done and left in `docs/ROADMAP.md`.
- Sound (ENG-01 to ENG-03): `dsp::VoicePool`, 8 voices of two `WavetableOscillator`s through a
  per-voice filter (`dsp::Filter.h`: lp12, lp24, hp12, bp12) and the env1 `Adsr`, knobs gliding
  20 ms per sample (R13), then master volume. Osc, filter and env1 knobs play; env2, LFOs, mod
  routes and FX are stored but not heard yet.
- `schema`: the prototype's 40 parameters and value text (`8.00 kHz`); host parameters and the
  knob page are generated from it (SCH-01, SCH-06).
- M1 started: `patch` ports `patch.py` (PAT-01 to PAT-06, SCH-04, SCH-05): `coerce`, `Patch`
  (atomic batches, transactions, undo/redo, mod routes, scripts, `follow` for knob moves),
  `diff`/`describeDiff`, sparse preset JSON.
- `engine::PatchBinding` owns each instance's `patch::Patch`: edits set the host parameters
  that changed; knob and automation moves come back by a 30 Hz message-thread poll. MCP
  set_params goes through it; plugin state is the preset JSON (HST-03), M0's XML still loads.
- `render`: routes to indices, the modulation maths, `VoiceMapping` (schema values to voice
  settings; the engine maps its atomics with it once per block) and `renderNote`, through the
  same pool. Built-in tables (`tests/fixtures/render/`) are built once per process, ~17 MB.
- CI green on `main` at 17959f2 (voice pool and amp envelope merged), 2026-12-20.
- Provider spike (PRV-01, PRV-02, CHT-03): `providers`, `agent`, `net::JuceHttpClient`,
  `engine::ProviderCall` and a test strip under the knobs. Presets OpenRouter, Ollama, Claude
  (Anthropic Messages, `claude-opus-5-5`, server-side fallbacks on) and Gemini (OpenAI endpoint,
  `gemini-3.8-flash`); keys from `OPENROUTER_API_KEY`, `ANTHROPIC_API_KEY`, `GEMINI_API_KEY`.
  Ollama verified live (cold 55 s, warm 3 s); the hosted three only against fixtures (no keys).
- MCP spike (MCP-01, MCP-05): `net::McpServer` (hand-written, PO-03) on
  `127.0.0.1:47800/mcp`, off until Start in the editor's MCP strip; `engine::McpTools` serves
  set_params. Claude Code and Antigravity each turned `master.volume_db` from a headless prompt.
- Modules: `docs/ARCHITECTURE.md`. Audio thread rules: `docs/design/AUDIO-THREAD.md`.
- Windows 11 (MSVC Build Tools 2026, `vcvars64`) is a dev machine: build, ctest, pluginval, checks.

## Next
1. On the M1 Mac: load the Standalone and VST3, listen to `tests/fixtures/synth_notes_48k.wav`.
2. With keys set: `synombie_engine_tests "[.live][hosted]"` (OpenRouter, Claude, Gemini); then
   replace the hand-written `claude_*.json` fixtures with recorded replies.
3. Rest of M0: host matrix (HST-02).
4. M1 engine port, block by block (ENG-01 to ENG-06), each with its `render` mapping; the mod
   routes and wavetables go to the audio thread through the hand-over below. Next: env2 and the
   LFOs with the mod matrix (ENG-03 to ENG-05, per voice), then drive and delay (ENG-06).
5. Per AUDIO-THREAD.md: Model 51 X's `LockFreeHandOver.h` (list in `NOTICE`); pitch bend,
   sustain (ENG-10, ENG-11), prototype too.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids (`filter.cutoff_hz`) until the UI gets display names.
- Integer and enum values round halves to even, as the prototype's `round()` does.
- Host parameters carry no unit label: the schema's value text includes the unit.
- Agents: Claude Code and Antigravity over MCP; chat models Claude and Gemini (user, 2026-12-19).
- MCP token: `SYNOMBIE_MCP_TOKEN` (16+ chars), else new each run, until the M3 Connect panel.
- `patch` reports refusals in result structs (`error` set, patch unchanged), never throws.
- Filter: a trapezoidal SVF with the prototype's Q, the same response as its RBJ biquads but
  safe to retune per sample. ENG-02's -3 dB check holds for lp12 and hp12; lp24 is the
  prototype's two stages, -6 dB at the cutoff; bp12 peaks at 0 dB there.
- Presets keep the prototype's format id `aisynth-preset`, version 1; a newer version loads with
  a warning (SCH-05), the prototype changed to match. Diff text: `8000 → 2100 Hz` (PAT-04).

## Known issues
- `verify.sh` on Windows: the reference step looks for `.venv/bin/python` and, in a `vcvars64`
  shell, `python3` is the Store stub. Run `python -m pytest` from `reference/` in a venv.
- `scripts/test-checks.sh` takes about 35 min on Windows (55 cases, 45 s per boundary check).
- Wavetable copies go by octave, so a note can play up to half the harmonics the prototype's
  per-note band-limit keeps (slightly darker); measure against ENG-08.
- Not yet click-free: a unison count change (R15 fade) and a wavetable change (R25 crossfade);
  envelope times take a new value each block rather than gliding (R13; it changes a slope, not
  a level, so it does not click).
- CPU (NFR-03 case, 8 voices, 7-voice unison, filter on) is 7.0% of a core on the Windows dev
  machine; the mod matrix and FX still have to fit in the 10%. Profile on the M1 Mac.
- macOS builds are arm64 only; universal is needed before any build leaves the M1 Mac.
- Knob moves record no undo step yet (gesture-grouped steps come with the M2 UI), and undoing an
  AI turn puts back knobs moved after it.
- The patch model asserts the message thread; a host that restores state from another thread
  trips it in debug builds. Check in the host matrix (HST-02).
- The rule checks read text, not calls out of `processBlock`; RealtimeSanitizer (R91, M1) will.
- Kit check: AGENTS.md's old Rules section; sessions load 13.7 KB of 9 KB. `/workflow:kit` fixes.
- `docs/design/` is exported from the working documents; edit there and re-export, or edit
  here and say so in the commit.
