# State

_Updated 2027-01-02 (the new layout is in and the chat is hidden by default; red for what an AI changed is next)_

## Now
- Milestone progress: `docs/ROADMAP.md` (M0 nearly done; M1, M2 and M3 under way).
- Sound: ENG-01 to ENG-07, ENG-10, ENG-11, ENG-13 and ENG-15 to ENG-23 play, and every knob is heard (env2, env3 and the LFOs through a mod route). Ten presets measure within 10% of the prototype (ENG-08).
- Chat with Undo, History, Library, ratings and taste (SND-04, SND-05), and the AI naming its sound (SND-06), tested with a scripted model only: no real model, DAW or by-hand check of anything after Undo. With no API key its place shows the AI apps (CHT-07): tested with fakes, and seen by the user, who had its instruction reworded.
- The editor has the Monolit Beatz look (`ui::Look`) and layout: cards, the routes under them, the chat a column that is hidden until its switch is pressed (CHT-06). Nothing is red for an AI's change yet. Seen in pictures only, not in a DAW.
- The header shows the sound's name only, and a click changes it; what AI apps call the window is in the Connect panel (HST-04). Not yet seen in a DAW.
- MCP: one endpoint for all instances in a DAW, each with a name; its edits are in no log or History. The Connect panel sets up Claude Code, Antigravity and Codex (MCP-05). In FL Studio on the M1 Mac the user connected Antigravity and had it make a sound. Codex: a fake, and its commands by hand, only. The question at the first opening, which connects every app found with one yes and comes over the cards while the chat is hidden: fakes only. No sign-in begun from SYNOMBIE has been seen to end well (Google asked to verify the account).
- Save (LIB-09), Delete a sound (LIB-10) and Put Back from the Trash work in FL Studio on the M1 Mac (user); deleting has never run on Windows. Installed VST3: the M1 Mac has all of this; the Windows PC an older one (unverified).

## Next
1. The look, `docs/plans/2027-01-02-monolit-look.md`. With the user in FL Studio: task 3, step 7 (readable? does the red fit Sledge?). Task 7, step 7 (is the
   Chat switch easy to find?). Then PR 3 on `feat/ai-changes-in-red`, from task 8. Look at it with `SYNOMBIE_LOOK_DIR=<folder> synombie_engine_tests "[.pictures]"`.
2. With the user in FL Studio on the Mac: task 4, step 4 of `docs/plans/2027-01-02-connect-codex.md` (Connect Codex, a sound, a new token).
3. With the user in FL Studio on the Mac, the question at the first opening: task 5, step 7 of `docs/plans/2027-01-02-first-question.md` (it comes only while an app is not connected; removing SYNOMBIE from one needs the user's yes). Also: do the links between chat and apps work, does macOS ask for no password?
4. With the user in FL Studio: is the header clear now, with one name? In a new chat of any app, ask for a dark reese bass: does a name appear unasked, does "a bit brighter" keep it,
   does Save have it filled in? If not, change the words of `name_sound` and the instructions. Is a saved sound in Library after a restart and in a second project? Does an app left open while FL Studio restarts show Connected after a sound?
5. The test release, after the look: `docs/plans/2026-12-30-test-release.md`, from task 1 (the user has not yet said to start).
6. M3, `docs/plans/2026-12-28-mcp-for-agents.md`: the faults step 4 found in Protyv, the user's own DAW (its code: only with the user's yes), then
   step 5's design. Without the user: steps 6 to 8. Vision (user): `docs/plans/2026-12-21-surprising-sounds.md`.
7. Windows PC (user): build `release`, run `synombie_engine_tests "[performance]"` with other programs closed (the first time with the reverb), install
   it; host matrix (HST-02) on both. Before a tester gets a Windows build: where `codex` lives, and task 4, step 6 of `docs/plans/2027-01-01-delete-sounds.md`.
8. By ear and in a DAW, the user: vibrato, pitch drop, accented gate and patterned wobble (their amounts are guesses), the mod wheel, the
   drawing panel, automation names, the other recipes. Good so far: Reese, pad with reverb, "a bit brighter", two surprises, pedal, bend.
9. With a real model: "a dark reese bass, surprise me" a few times: layers, differences, does `agent::tasteFor` help, turn cost against
   NFR-05? With keys set, `synombie_engine_tests "[.live][hosted]"`. Items 7 to 9 close the gates of M0 and M1. How often macOS asks for a saved key in a DAW is unknown (user skipped it).

## Decisions
- Codes Mbds and Synb change only before the first build a tester gets (hosts save them).
- Test release `v0.2.0` (R1) comes before the rest of M3, and unsigned: no Apple account yet (user, 2026-12-30). PRs #86 and #87 merge after its tag.
- Easy setup (`docs/plans/2027-01-01-easy-setup.md`): AI apps first; browser sign-in for the chat later, from its trial (user, 2027-01-01).
- The look comes before the test release; red means "changed by an AI", a problem is amber (user, 2027-01-02).
- Agents: Claude Code, Antigravity, Codex; chat: Claude, Gemini (user). A Reese is clean, no resonance or drive; experimental is not a wah (user, by ear).

## Known issues
- Connect works in the first DAW only: a second gets another port until M3's step 6, and says so. Smaller faults: `docs/plans/2027-01-01-connect-messages-design.md`.
- Build and CI traps: `docs/design/RUNBOOK.md`, "When a build or check trips". CI's Linux build needs glibc 2.38, so it does not load on Ubuntu 22.04 (NFR-09): task 2 of the test release.
- A chat sound saved under two names: a later rating reaches only the first (`History::Entry::savedIn`). macOS, Windows: a host saving off its main thread races the patch timer; Linux's `HostCallLock` could hang there.
- The ears give no pitch for some low or wobbling notes, a wrong one for the wobble recipe high up; the mod wheel is at rest. The wobble bass's sound guide is 8 characters under its limit (`SoundGuideTests.cpp`): shorten it before adding.
- CPU (NFR-03, budget 10%): 3.1% on the M1; 6 to 9% on the Windows PC before the reverb and ENG-13. Envelope times step per block.
- A route, LFO shape or sound name edited by hand while a chat turn is open or undecided is the turn's: Reject takes it back. Knobs have no undo.
- `docs/design/` is exported from working documents that lack: CHT-07, LIB-08 to LIB-10, MCP-07, Codex and the first question in MCP-05, Codex in NFR-07, ENG-12 to 16, ENG-20 to 23, EAR-05, SND-01 to 06, REL-04 to 06, R1, PO-10, `PLAN.md`'s ticks, the TDD's look, agent loop, preset keys, taste, host notices and MCP names sections, `AUDIO-THREAD.md`'s bend, pedal and R11 rules, the runbook's "When a build or check trips".
