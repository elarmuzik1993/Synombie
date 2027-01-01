# State

_Updated 2027-01-01 (clear messages in the Connect panel)_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done; M1, M2 and M3 under way).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11, ENG-13 and ENG-15 to ENG-23 play, and every knob is heard (env2, env3
  and the LFOs through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- Chat with Undo, History, Library, ratings and taste (SND-04, SND-05) work in the editor, tested with a scripted
  model only: no real model, DAW or by-hand check of anything after Undo.
- MCP: one endpoint for all instances in a DAW, each with a name; tried in Protyv by script. Its edits are in
  no log or History (in memory only). The Connect panel sets up Claude Code and Antigravity by their own commands (MCP-05),
  tested with a fake runner. In FL Studio on the M1 Mac the user connected Antigravity with it and had it make a sound; its row says Connected.
  Each row now has one line and a button for the next step, signing in included: new, untried in a DAW, and no sign-in
  begun from SYNOMBIE has been seen to end well (Google asked to verify the account).
- Save (LIB-09) keeps the sound heard now, whoever made it, in the library; the user saved one in FL Studio on the M1 Mac, and typing in the box did not start the song. Installed VST3: the M1 Mac has all of this; the Windows PC an older one (unverified).

## Next
First, with the user in FL Studio: do the Connect panel's lines say what is going on, also after Turn off and on? Does Antigravity's row say Connected after a sound when FL Studio was restarted and Antigravity left open?
Is a saved sound in Library after a restart and in a second project?
Then the test release: `docs/plans/2026-12-30-test-release.md`, from task 1 (saved states; the user has not yet said to start). Tasks 1, 2 and 5 can start on Linux; 3, 4 and 7 need the user's Mac and Windows PC, and testers' names. Vision (user): `docs/plans/2026-12-21-surprising-sounds.md`. Then `docs/plans/2026-12-28-mcp-for-agents.md` (M3): the faults step 4 found in Protyv, the user's own DAW (its code: only with the user's yes), then step 5's design. Without the user: steps 6 to 8. Until step 6, each DAW with MCP on takes a port of its own. The items below need the user, a DAW, a key or the PC.
1. Windows PC (user: after the merge of ENG-13, not before): build `release`, run `synombie_engine_tests
   "[performance]"` with other programs closed: the first measurement there with the reverb. Then install it; host matrix (HST-02) on both.
2. Built but unheard: the user listens to the singer's vibrato, pitch drop, accented gate and patterned wobble (their
   amounts are guesses until then), and tries the mod wheel (`lfo*.depth`) and the drawing panel in a DAW.
3. M1 Mac: the user tries the window, names in automation lanes and LFOs in a DAW, with a real model. Ask for "a
   dark reese bass, surprise me" a few times: does it layer movements, do the results differ? Rate and save some:
   does `agent::tasteFor` help, or make all alike? Then read its turn log: turn cost against NFR-05?
4. By ear, the user: the other recipes and techniques. Good so far: Reese, pad with reverb, "a bit brighter", two surprises, pedal, bend.
5. With keys set, run `synombie_engine_tests "[.live][hosted]"`; record replies over the hand-written fixtures.
6. Close the gates of M0 and M1 with items 1, 3 and 5. Saved API keys (`docs/plans/2026-12-27-key-storage.md`) work in each system's real store (the hidden tests), untried in a DAW: how often macOS asks is unknown (user skipped it).

## Decisions
- Codes Mbds and Synb change only before the first build a tester gets (hosts save them).
- Test release `v0.2.0` (R1) comes now, before the rest of M3, and unsigned: no Apple account yet (user, 2026-12-30). PRs #86 and #87 merge after its tag.
- Easy setup (`docs/plans/2027-01-01-easy-setup.md`): AI apps first; browser sign-in for the chat later, from its trial (user, 2027-01-01).
- Agents: Claude Code, Antigravity; chat: Claude, Gemini (user). A Reese is clean, no resonance or drive; experimental is not a wah (user, by ear).

## Known issues
- Connect works in the first DAW only: a second gets another port until M3's step 6, and says so. Windows: where `agy` lives is a guess.
- Connect, smaller faults: on Windows a setup command that prints more than the pipe holds runs into the 20 s limit; on Linux
  a helper the app leaves running can keep the MCP port; a copied line breaks when the home folder's name has a `'` or `&`;
  "Connected" stays after SYNOMBIE is removed in the other app; someone signed in only in the Claude desktop app may see
  "Sign-in needed" (Connect anyway is meant for that, untried); on Linux, Cancel or closing the plugin during a sign-in may
  close a browser that the app itself started, and that browser may keep the MCP port; after a new token and a DAW restart Antigravity may show "Almost done"; opening the panel many times quickly delays Connect and Test.
- A chat sound saved under two names: a later rating reaches only the first (`History::Entry::savedIn`).
- macOS, Windows: a host saving off its main thread races the patch timer; Linux's `HostCallLock` could hang there.
- CI's macOS job cancelled with no step run: GitHub had no Mac free. Rerun that job alone (`gh run rerun --job <id>`), half an hour apart. One `verify.sh` at a time (CPU tests); `git add` new files first.
- CI's Linux build needs glibc 2.38, so it does not load on Ubuntu 22.04 (NFR-09): task 2 of the test release fixes it. JUCE pin moved, juceaide fails: delete `_deps/juce-build/tools` and `vst3_helpers` in `build/<preset>/`.
- The ears give no pitch for some low or wobbling notes, a wrong one for the wobble recipe high up; they play with the mod wheel at rest.
- Apple's Clang accepts `==` on floats (tests: `Catch::Approx`) and missing standard includes; GCC and MSVC do not.
- Windows PC: builds, `verify.sh` and pushes run inside `vcvars64`; its `python3` is the Store stub: `python -m pytest`
  from `reference/` in a venv. `scripts/test-checks.sh` took ~35 min there before its speed-up: not measured since.
- macOS `asan` has no leak check: `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan -j 7`.
- The wobble bass's sound guide is 8 characters under its limit (`SoundGuideTests.cpp`): shorten it before adding.
- CPU (NFR-03, budget 10%): 3.1% on the M1; 6 to 9% on the Windows PC before the reverb and ENG-13. Envelope times step per block.
- A route or LFO shape edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back. Knobs have no undo.
- `docs/design/` is exported from working documents that lack: LIB-08, LIB-09, MCP-07, ENG-12 to 16, ENG-20 to 23, EAR-05, SND-01 to 05, REL-04 to 06, R1, PO-10, `PLAN.md`'s
  ticks, the TDD's agent loop, preset keys, taste, host notices and MCP names sections, `AUDIO-THREAD.md`'s bend, pedal and R11 rules.
