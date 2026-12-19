# State

_Updated 2026-12-19_

## Now
- M0 (shell and spikes) in progress: done and left in `docs/ROADMAP.md`. Sound: 8 sine voices
  (`dsp::SineVoices`) through `dsp::Gain`; only `master.volume_db` changes it.
- `schema`: the prototype's 40 parameters (checked against `schema.py` through
  `tests/fixtures/schema/generate.py`) and value text (`8.00 kHz`, `2.1k`); host parameters and
  the knob page are generated from it (SCH-01, SCH-06).
- Provider spike (PRV-02, CHT-03): `providers` (presets, Chat Completions adapter), `agent`
  (one prompt, one reply), `net` (`JuceHttpClient`), `engine::ProviderCall` (own thread, reply
  on the message thread) and a test strip under the knobs. API key from `OPENROUTER_API_KEY`
  for now. Ollama verified live, cold 55 s, warm 3 s; OpenRouter not yet (no key here).
- Modules: `docs/ARCHITECTURE.md`. Audio thread rules: `docs/design/AUDIO-THREAD.md`.
- Windows 11 (MSVC Build Tools 2026, `vcvars64` shell) is a dev machine: build, ctest, pluginval
  and the checks run there; reference tests in a venv (Known issues).

## Next
1. On the M1 Mac: load the Standalone and VST3, listen to `tests/fixtures/synth_notes_48k.wav`.
2. MCP spike (MCP-01, MCP-05): a local MCP server in `net` serving set_params; Claude Code and
   Antigravity each connect and turn a knob. Pick the library first (PO-03).
3. Chat models: Claude (Anthropic Messages adapter, PRV-01) and Gemini (OpenAI endpoint) presets.
4. Rest of M0: host matrix (HST-02). M1: `patch` module.
5. M1 engine port per AUDIO-THREAD.md: Model 51 X's `LockFreeHandOver.h` (list in `NOTICE`),
   band-limited wavetable copies (R24); pitch bend and sustain (ENG-10, ENG-11), in the
   prototype too.

## Decisions
- Codes Mbds and Synb change only before the first public build (hosts save them).
- Host parameter names are the schema ids (`filter.cutoff_hz`) until the UI gets display names.
- Integer and enum values round halves to even, as the prototype's `round()` does.
- Host parameters carry no unit label: the schema's value text includes the unit.
- The agents that must connect are Claude Code and Antigravity, over MCP first; then Claude and
  Gemini as the chat's models (user, 2026-12-19).

## Known issues
- `verify.sh` on Windows: the reference step looks for `.venv/bin/python` (Windows has
  `Scripts\`) and, in a `vcvars64` shell, `python3` is the Microsoft Store stub. Run
  `python -m pytest` from `reference/` in a venv with `requirements.txt` instead.
- macOS builds are arm64 only; universal is needed before any build leaves the M1 Mac.
- The rule checks read text: they do not follow calls out of `processBlock`. RealtimeSanitizer
  (R91, M1) closes that.
- `docs/design/` is exported from the working documents; edit there and re-export, or edit
  here and say so in the commit.
