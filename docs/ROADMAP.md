# Roadmap: SYNOMBIE

The full plan, with every task tagged by requirement ID, is [design/PLAN.md](design/PLAN.md).
This file tracks where the repository stands against it, phase by phase. Record each gate
result here as a dated line.

## MVP (about 9 to 14 weeks, estimate)

- [ ] **M0 · Shell and spikes** (in progress)
  - [x] Repository from the workshop template, renamed to SYNOMBIE (code Synb, manufacturer Mbds)
  - [x] Instrument: MIDI in, no input bus, Standalone, VST3 and AU; M0 sine test tone
  - [x] HTTPS on Linux through libcurl (`NEEDS_CURL`)
  - [x] Python reference prototype in `reference/`, with a CI job
  - [x] Design documents in `docs/design/`; AGPLv3 licence
  - [x] Audio thread rules (`docs/design/AUDIO-THREAD.md`), adapted from Model 51 X
  - [x] Module boundaries and scaffolding (`docs/ARCHITECTURE.md`), checked by
        `scripts/check-boundaries.sh` and `scripts/check-cmake.sh` in `verify.sh` and CI
  - [x] One CI run by hand, green on Windows, Ubuntu and macOS (`main`, 2026-12-19)
  - [x] Knob page generated from the parameter schema (SCH-06): `schema` module ported from the
        prototype (40 parameters), host parameters and the knob page generated from it
  - [ ] One background HTTP call each to OpenRouter and Ollama (PRV-02, CHT-03): built (`providers`,
        `agent`, `net`); Ollama verified live 2026-12-19 (cold 55 s, warm
        3 s), OpenRouter waits
        for a key (`OPENROUTER_API_KEY`, then `synombie_engine_tests "[.live]"`)
  - [ ] Ahead of M2: Claude (Anthropic Messages adapter, PRV-01) and Gemini (Google's OpenAI
        endpoint) presets, fixture-tested; live check waits for
        `ANTHROPIC_API_KEY` and `GEMINI_API_KEY` (`synombie_engine_tests "[.live][hosted]"`)
  - [x] MCP spike: serve set_params on 127.0.0.1 (MCP-01); no library, a hand-written server
        in `net` (PO-03)
  - [x] Claude Code and Antigravity each turn one knob (MCP-05): both set `master.volume_db`
        from a headless prompt, 2026-12-19
  - [ ] Host matrix first pass (HST-02)
  - [x] Test coverage: reference tests and real-time stress test in `verify.sh`, `tsan` preset and CI job,
        CPU budget test (NFR-03), ears accuracy tests, test-plan rows for CHT-03, NFR-08 and NFR-09
- [ ] **M1 · Engine port**: schema, patch model, engine, real-time handoff, presets
  - [x] Patch model (PAT-01 to PAT-06) and sparse JSON presets (SCH-04, SCH-05), reading the
        prototype's files: `patch` module, a port of `patch.py`; close-id suggestions checked
        against Python's difflib (`tests/fixtures/patch/`)
  - [x] Plugin state saved and restored with the DAW project (HST-03): the patch as preset JSON;
        the engine owns the patch model (`engine::PatchBinding`), the MCP tools go through it
  - [ ] `render`: mod routes resolved to indices, the modulation maths and the offline note
        render are in; each engine block's mapping joins it with the block (ENG-01 to ENG-06)
  - [ ] Oscillators and amp envelope (ENG-01, ENG-03 env1), played by the engine:
        `dsp::Wavetable` (band-limited copies by harmonic count, R23a, R24),
        `dsp::WavetableOscillator`, `dsp::Adsr`, `dsp::VoicePool` (8 voices, steals with fades,
        20 ms glides, R13, R33) and `render::VoiceMapping`; the six built-in tables checked
        against the prototype (`tests/fixtures/render/`), built once per process (about 50 MB).
        Still to come: the crossfade and hand-over for scripted tables (R21, R25)
  - [x] Filter (ENG-02): lp12, lp24, hp12 and bp12 per voice, the prototype's biquad response
        from a state-variable filter; cutoff glides in octaves under 0.01 octave a sample
        (ENG-07), a mode change or on/off fades over 5 ms (R15)
  - [x] env2, LFOs and mod matrix (ENG-03 to ENG-05): per voice, worked out at the ends of every
        chunk of at most 32 samples and moving in a line between; a voice with a modulated cutoff
        or resonance filters on its own coefficients. Routes reach the audio thread through
        `engine::LockFreeHandOver` (R21) and glide over 20 ms (R26); the mod wheel is CC 1
  - [x] Modulation panel (ENG-05): `ui::ModulationPanel`, a row per route beside the knobs, to add,
        change and remove them by hand; agents' and presets' routes show up too
        ([plan](plans/2026-12-21-modulation-panel.md))
  - [x] Drive and delay (ENG-06): the prototype's, once on the sum of the voices
        (`dsp::SignalPath`, which the plugin and the offline render share). The drive fades on and
        off over 5 ms; its routes take the newest note's sources and hand over in 5 ms
  - [x] Pitch bend, its range `voice.bend_range_st`, and the sustain pedal (ENG-10, ENG-11), in the
        prototype too
  - [x] A new unison count or wavetable fades in over 5 ms (R15, and R25 for the built-in tables)
  - [x] Reverb (ENG-15), after the delay: Surge XT's Reverb 2 rewritten in `dsp::Reverb`, with decay,
        size, damping and mix; at 48 kHz within -55 dB of the original for the same
        loop gain (the decay knob counts the whole loop, the dampers follow the sample rate)
  - [x] A gentle drive and an output limiter (ENG-06, ENG-16, 2026-12-24): the user heard distortion on the
        basses. They reach the drive 10 dB over full scale, and at 0.1 a third of the sound was distortion
  - [x] LFOs in time with the song (ENG-17): `lfo*.sync`, turned into a rate by `render::SyncLength` from the
        host's tempo (`engine::SongTempo`), which the ears and previews use too. By the
        [LFO plan](plans/2026-12-26-lfo-improvements.md)
  - [x] LFOs that start with each note or run with the song, with a start point and a fade-in per note
        (ENG-18): a free one takes its place from the host's song position, so a bounce repeats
  - [x] Random LFO shapes, held or gliding (ENG-19): each level comes from a seed and the cycle's number
  - [x] Four LFOs, a second mod envelope and 32 routes (ENG-13): the sound guide's techniques are spread over
        them, so two can play at once; the LLM's parameter list writes alike groups once
  - [x] A drawn LFO shape (ENG-20, [plan](plans/2026-12-27-drawn-lfo.md))
    - [x] The sound: up to 32 points with bends, in the patch, presets and undo, and the AI's `draw_lfo`
    - [x] Playing once per note and holding the end (ENG-21), `lfo*.start` `once`, for every shape
    - [x] The drawing panel (`ui::LfoDrawingPanel`), opened by Edit shape on the LFO's tab, with an undo of its own
    - [x] The guide's techniques: an accented gate and a patterned wobble, each with a `draw` for `draw_lfo`
  - [x] Vibrato and pitch movement ([plan](plans/2026-12-27-vibrato.md))
    - [x] Pitch as a mod target (ENG-22): `voice.pitch_st` for drops, `voice.tune_cents` for vibrato
    - [x] The ears measure vibrato (EAR-05), and say when they cannot tell, as under a wide supersaw
    - [x] A depth for each LFO (ENG-23), `lfo*.depth`, which the mod wheel can move
    - [x] The guide's side: the word vibrato with its target, a singer's vibrato and a pitch drop; variations stay in tune
  - [x] Compared with the prototype (ENG-08, 2026-12-23): ten presets over every block, every measure
        of the ears within 10% (`tests/audio/ReferenceTests.cpp`). It found open saws up to
        45% too dark, because band-limited copies went by octave; they now step by an eighth.
        Waveforms still differ under a fast resonant sweep, where the prototype's biquad, stepped
        every 32 samples, is the less exact of the two
  - [x] Audio thread checks (AUDIO-THREAD.md R91 to R96, 2026-12-23): the `rtsan` preset and CI job, the
        engine's hand-over stress test, and the chat-turn, stepped-parameter and fuzz renders. They
        found two faults, both fixed: a long SysEx message made the audio thread `malloc`, and a filter
        type changed twice within 5 ms clicked. On the M1 the heaviest patch takes 22% of a block's
        deadline. The never-list check (R99) and its self-test `scripts/test-checks.sh` are built;
        four instances on four threads (R98) came with M3's hub
- [ ] **M2 · Built-in chat and ears**: chat panel with an on/off toggle (CHT-06), adapters, agent loop, diff card, History, library;
  sound design that surprises: listen and fix, techniques, variations, taste learnt from ratings and use (SND-01 to SND-05)
  - [x] Ahead of M2: the ears (EAR-01 to EAR-04): `ears` measures a rendered note, checked on signals
        with known answers and against the prototype; served over MCP as render_and_analyze, with the
        ears-while-playing test (R97)
  - [x] The `tools` module: one registry for the chat and MCP, with the same instructions (MCP-02) and
        the basic schema level (PRV-04). Rendering and presets still run in `engine::ToolRunner`, until
        `IAnalyser` and `IPresetStore`
  - [x] Tool calls in both provider adapters, and calls printed as text (PRV-01, PRV-03, PRV-05); their
        fixtures are hand-written until real replies are recorded
  - [x] The agent loop (CHT-02, CHT-04, CHT-05): `agent::ChatSession`, with budgets, cancel and session
        history, tested with a scripted model on both wires
  - [x] The chat worker (CHT-03, PAT-05): `engine::ChatWorker` runs each turn on its own thread, on the
        tools MCP uses (`engine::ToolRunner`)
  - [x] The chat panel and diff card (CHT-01, PAT-04, PAT-05): `ui::ChatPanel` and `ui::DiffCard`, tested with a
        scripted model; a chat outlives a closed editor. Undo takes back accepted turns, newest first
  - [x] History (LIB-01, LIB-02): `engine::History` keeps every sound the chat made while the instance is open;
        `ui::HistoryButton` in the header loads any of them back, with the chat off too
  - [x] Save to library (LIB-03): any History entry, with its prompt, model, measurements, tags, parent preset
        and a 4 s preview, rendered and written on the I/O worker
  - [x] Library presets in the editor (LIB-04): `ui::LibraryButton` in the header lists and loads them
  - [x] Save button (LIB-09): `ui::SavePanel` names and saves the sound heard now, also one made by an agent or by
        hand ([plan](plans/2027-01-01-save-button.md)). Tried by the user in FL Studio on macOS
  - [x] Taste signals (SND-04): what the user does with a sound (`agent::TasteSignal`), and Like, Dislike and a
        note in the chat panel, kept in History, in the `taste` log and in saved presets
  - [x] Taste (SND-05): `agent::tasteFor` sends the closest liked presets and disliked sounds with a prompt; the
        chat names them, and Forget my taste in the Library menu starts afresh. Not yet tried with a real model
  - [x] The turn log (EVL-01): every chat turn is one JSON line in the library's `Logs` folder, written by
        `storage::TurnLog` on the I/O worker once the user has decided it; anything like a key is masked
  - [x] Keys in the system keychain (NFR-06, `docs/plans/2026-12-27-key-storage.md`): `engine::KeyRing` and the
        key row of `ui::ChatPanel` save, use, replace and remove a key in the Mac's keychain, Windows
        Credential Manager or the Linux keyring. Not yet tried in a DAW
  - [x] The chat's on/off switch (CHT-06): remembered in `storage::UserSettings` and shared by every instance;
        off cancels a running turn, puts the patch back and contacts no provider
  - [ ] The Monolit Beatz look ([design](plans/2027-01-02-monolit-look-design.md), [plan](plans/2027-01-02-monolit-look.md)), before R1
    - [x] Colours, typeface, knobs and logo: `ui::Look`
    - [ ] Cards, the routes below them, the chat as a column that is hidden until asked for
    - [ ] Red on what an AI changed
- [ ] **M3 · MCP for agents**: all the chat's tools over Streamable HTTP, preset loading, undo, Connect panel
  - [x] Ahead of M2: get_patch, set_params, add_modulation and remove_modulation, over MCP
        (now in `tools`)
  - [x] Ahead of M2: get_sound_guide, ten recipes and what common words mean on the knobs
        (`tools::soundGuide()`); the instructions the chat and MCP share send the model to it first.
        Told the sound asked for, it answers with the recipes and techniques that fit and names the rest
  - [x] Ahead of M2: ten creative techniques in the guide, and one named move beyond the request
        per answer (SND-02); each checked over every recipe: clean, never clipping, heard where it fits
  - [x] Ahead of M2: word targets for listen and fix (SND-01): 17 words with ranges on the ears'
        measures; every recipe lists the words it meets and is measured against them, so each
        target is proven reachable. The automatic loop in the chat waits for M2
  - [x] Ahead of M2: make_variations and apply_variation (SND-03): 2 to 8 measured versions of the
        patch, one applied as one undo step; checked over every recipe: clean, and nearly all still
        meet the recipe's words. Each says whether it kept the style or turned experimental
        (`ears::drift()`). The chat has both tools too
  - [x] Ahead of M3: undo for agents (MCP-07): every MCP edit is one undo step; the tool takes back
        the agent's own, newest first, and is refused once anything else has changed
  - [x] Ahead of M3: save_preset, list_presets and load_preset (LIB-08, LIB-04) over the library
        folder, in the new `storage` module. Audio previews, auto-tags and the prompt
        come with sounds saved from History (LIB-03)
  - [x] The token kept (NFR-07) and the switch remembered (MCP-06): `storage::McpToken`, and New token in
        `ui::McpPanel`; the first of nine steps ([plan](plans/2026-12-28-mcp-for-agents.md))
  - [x] The host told of a changed route, drawn LFO or preset, so that it offers to save the project (HST-03)
  - [x] One endpoint for every instance in a DAW (MCP-03, HST-04): `engine::McpHub`, a name for each,
        list_instances, and `instance` on the tools. Not yet tried in a DAW
  - [x] A Connect button for Claude Code and Antigravity (MCP-05): `engine::AgentApps` runs the app's own setup command,
        `ui::McpPanel` asks first, shows the state and tests it ([plan](plans/2027-01-01-connect-button.md)). Windows untried
  - [x] One line per app in the Connect panel that says how it stands, and a button for the next step, signing in
        included (MCP-05): `ui::rowFor` ([plan](plans/2027-01-01-connect-messages.md)). Clear to the user in FL Studio on the
        Mac; signing in from it has not been seen to end well yet
  - [x] The AI names the sound it finished, in the header and in Save (SND-06): `name_sound`
        ([plan](plans/2027-01-01-sound-names.md)). Not yet tried with a real AI
  - [x] Delete a sound from the library, to the system's trash (LIB-10): `Delete a sound` in the Library menu
        ([plan](plans/2027-01-01-delete-sounds.md)). Windows untried
  - [x] One name in the header, the sound's, which a click changes; what AI apps call the window is in the Connect panel
        (SND-06, HST-04) ([plan](plans/2027-01-02-sound-name-header.md)). Not yet seen in a DAW
  - [x] With no API key the chat's area shows the AI apps instead (CHT-07): `ui::ChatArea`
        ([plan](plans/2027-01-02-first-question.md), tasks 1 to 4). Not yet seen by the user in a DAW
  - [x] Codex in the Connect panel, with the same row as the other two (MCP-05), ahead of R1
        ([plan](plans/2027-01-02-connect-codex.md)). Not yet tried from the panel with a real Codex; Windows untried
  - [x] The first time SYNOMBIE opens, one question connects every AI app it finds (MCP-05): "Connect" or "Not now", and
        nothing changes before the answer: `ui::ConnectQuestion` ([design](plans/2027-01-02-first-question-design.md)).
        Not yet seen by the user in a DAW
- [ ] **R1 · Installers and test release** (REL-04 to REL-06; how: [runbook](design/RUNBOOK.md#installers-and-releases);
  now, ahead of the rest of M3, and unsigned: [plan](plans/2026-12-30-test-release.md))
  Gate: a tester installs it on a clean Mac, a clean Windows PC and Ubuntu without our help, plays it in a DAW, makes a
  chat turn, updates to a second version with an old project intact, and uninstalls it.
  - [x] Before anything is packed: M2's keys in the OS keychain (NFR-06), as testers cannot set environment
        variables for a DAW, and M3's per-install MCP token (NFR-07)
  - [ ] Manufacturer and plugin code settled for good, and states saved by this version kept as fixtures that every
        later one must load (REL-06)
  - [ ] Mac builds for Apple silicon and Intel (NFR-09), with `lipo -archs` checking both in CI; the build's lowest macOS
        (11.0) and the RDD's (13) made the same
  - [ ] Windows builds that need no Visual C++ runtime installed first
  - [ ] Installers: macOS `.pkg`, Windows `.exe`, Linux `.tar.gz` with an install script (REL-04)
  - [ ] A Release workflow, run by hand on a version tag: builds, checks, packs, and drafts a GitHub release (REL-05)
  - [ ] macOS signing and notarisation, once there is an Apple Developer account (PO-10): without it a Mac blocks the
        download
  - [ ] Install, update and uninstall tried on a clean machine of each kind, then a build to named testers
- [ ] **M4 · Wavetables and evaluation**: expression wavetables, eval harness, go/no-go
  - Evidence for WT-01 to WT-03, and engine and ears ideas to decide on: a recorded bass one patch could not match
    ([test outcome](plans/2027-01-02-two-layer-sound-match.md))

## After a go

P1 to P3 are in [design/PLAN.md](design/PLAN.md). P3 makes R1's installers public: Windows signing, licence activation,
the update check, factory presets, the website and the beta.

## Menu: built when a plugin needs it

Not scheduled. When a plugin needs one of these, build it in that plugin's repo; if any plugin
would want it, port it back to the workshop template so the next copy starts with it. Each keeps
the repo's rules: pinned, run through the presets, a CI job once added.

**Real-time and threads**
- Threading tests: automation and state save/restore from the message thread while another
  thread renders; editor open/close during render
- Lock-free parameter/state hand-off for non-trivial state (FIFO or double-buffered snapshot)
- Denormal and non-finite input tests (NaN/Inf in, silence after)

**Offline audio testing at scale**
- Render scenarios as data (signal, sample rate, block pattern, automation), one test each
- Failing renders upload actual vs. expected WAVs and a difference file as CI artifacts
- Metrics beyond max error: RMS error, null-test depth in dB, spectral comparison
- Chain tests with `juce::AudioProcessorGraph` (several instances in series, bypass)
- Latency and tail reporting checked against what the processor declares
- Saved-state compatibility: states saved by earlier versions are committed as fixtures and
  must still load with the expected values (parameter IDs never change)
- Sample-accurate automation: parameter changes inside a block (the renderer's automation
  hook works per block today), with a zipper-noise check on fast parameter moves

**Example variants**
- Instrument example: MIDI in, no input bus, tail length, voice allocation that never
  allocates on the audio thread, so a synth copy also starts green
- Side-chain and multi-bus layouts: a side-chain input bus in the example, with bus-layout
  tests for it (today's tests cover mono and stereo main buses only), so a compressor or
  ducker copy starts green
- Editor tests beyond pluginval's open/close: resizing and size limits, HiDPI scale factors,
  and screenshot comparison against committed images

**More checks and tooling**
- `clang-tidy` on `src/` with a short, agreed check list (presets already export
  `compile_commands.json`)
- macOS ASan + UBSan job (AppleClang); Windows MSVC ASan job (`/fsanitize=address`)
- Benchmark of the DSP (Catch2 `BENCHMARK`) and a CI job that flags slowdowns
- Code coverage from the Ubuntu job (gcov or llvm-cov), uploaded as a report artifact, to
  show the DSP paths the tests miss

**Only if a plugin targets them**
- Windows on ARM (arm64 MSVC build and a CI job), once hosts there matter
- AAX for Pro Tools: Avid's AAX SDK (separate licence, not redistributable) and PACE
  signing; skipped without the SDK and secrets
