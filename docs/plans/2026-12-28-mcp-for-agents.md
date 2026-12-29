# M3: agents on every instance

Approved by the user on 2026-12-28. Covers what `docs/design/PLAN.md` leaves open in
M3: NFR-07, MCP-03 to MCP-06, HST-04. The test release (R1) waits for the token.

**Why.** An agent can already shape the sound of one plugin window. But its setup line stops working each time MCP is
started again, a second instance needs a second setup, and the user cannot see what an agent did or take it back.

**The aim (user, 2026-12-28):** controlling several instances is effortless. Set an agent up once, open as many
SYNOMBIEs as the song needs, and talk about them by name.

## Today and after

| | Today | After M3 |
|---|---|---|
| Token | New at every start, unless `SYNOMBIE_MCP_TOKEN` is set | One per user and computer, kept; "New token" replaces it |
| Several instances | A server, a port and a setup line each | One address and one line for all of them, in every DAW |
| Which one is meant | - | Each has a name that the user sees and the agent uses |
| Setup lines | Claude Code, Antigravity | Codex too, Copy buttons, and a Test button |
| An agent's edits | On the knobs only | Listed as they come, with Undo |
| On or off | Off at every load | Off until switched on, then remembered (decision 2) |

Already built, and kept: 127.0.0.1 only, a web page's Origin refused, a wrong or missing token refused, the chat's
tools and instructions, undo for agents.

## The token (NFR-07)

- 32 random bytes, made the first time MCP is switched on, in a file of its own beside `settings.json`, readable by
  this user only. Not in `settings.json`, which a user may send with a bug report.
- **Why not the keychain** (decision 1): macOS could ask for the login password in each DAW before MCP starts, and it
  protects little, since the agents keep the same token as plain text in their own settings. It opens this synth's
  tools on this computer, nothing that costs money.
- **New token** cuts off every agent that has the old one, at once in this DAW and within seconds in others.
- Two DAWs that start together must end up with one token: the file is created only if it is not there, then read.
- `SYNOMBIE_MCP_TOKEN` still goes first, for developers. No project, preset, log or error text holds a token.

## Several instances: what the user does

Four tracks, each with a SYNOMBIE, and Claude Code beside them:

| The user | What happens |
|---|---|
| Switches MCP on in one window, pastes one line, once | Every instance is reachable: those open now, and those added later |
| "Make the bass darker" | The agent finds the one called Bass and changes only that |
| Clicks the lead's window, then "make this wider" | The agent is told which window was used last, and takes that one |
| "Give the pad and the lead the same slow movement" | It edits both; each window keeps its own Undo |
| "Which of them fight in the low end?" | It measures each one and compares |
| Looks at a window while the agent works there | The header says so, and the edit is in that window's list |

**Names.** Each window shows its name in the header, and the agent uses the same word.

- It is the DAW's track name where the DAW tells it, else the patch's name, else "SYNOMBIE". A second one of the same
  name gets a number: "Bass 2".
- The user can click it and type another. That name wins from then on and is saved with the DAW project, not in the
  patch: loading a preset does not rename the track.
- A copied track brings its typed name along, and is numbered too.

**Which one, when the user does not say.** With one instance open, that one. With several, every call must name one,
and a call that does not is answered with the names and the window used last. That costs the agent one more call and the
user nothing. Falling back on the window used last without saying so (the TDD) looks easier, but the user clicking
another window while an agent works would move its next edit to the wrong track (decision 3).

## Several instances: how it works (MCP-03, HST-04)

- `engine::McpHub`, shared by the instances of a process as `storage::UserSettings` is, owns the server. Instances
  join when made and leave when closed. The switch, the port and the token are the hub's, so every window shows the same.
- `list_instances` gives each one's name, id and patch name, and which was used last. Every other tool that works on one instance (not
  the sound guide or the list of presets) takes an optional `instance`, a name or an id, added for MCP only: the chat's tools and the shared instructions (MCP-02)
  stay as they are. A name that fits none, or that has changed, is refused with the list.
- Each instance keeps its own undo steps and variations. An open chat turn blocks edits to its own instance only.
- **Closing one instance** ends its call and no other's. The audio thread never sees the hub or its lock (R02).

**One address for every DAW.** A second DAW is another process, and some hosts can run each plugin in a process of its own
(Bitwig has a setting for it), as do the VST3 and the AU side by side. Each would have its own port, and the
one line would reach only some of the instances. So:

- The first hub takes port 47800 and is the front door. A later one takes any free port, tells the front door it is
  there, and says so again every few seconds, with the shared token.
- The front door lists everyone's instances and passes a call on to the hub that has the one named.
- When the front door's DAW closes, another hub takes 47800 within a few seconds. The agent's line stays right.
- The switch and a new token reach the other open DAWs the same way: each hub looks at the two files every few seconds.
- When some other program holds 47800, the next port up to 47809 is the front door, and the panel shows that line.

## In Protyv, the user's own DAW

SYNOMBIE is to be its native synth, a VST3 (its requirement F22), and must work there seamlessly (user, 2026-12-28).
Read in Protyv's documents and code on that day:

| Fact | What it means here |
|---|---|
| It runs plugins in its own process | One hub covers every SYNOMBIE of a song |
| It does not pass a track's name to plugins | Names come from the user or the patch until it does; a change in Protyv |
| It has its own MCP server, with rights per agent and a Stop; proposals to hear and keep in part are planned | An agent working straight on SYNOMBIE would go round all of them |
| It can save and load a plugin's whole state as one undo step | Fits, as a SYNOMBIE state is the whole patch, once faults 2 and 3 below are fixed |

**Agents go through Protyv** (decision 5): set up once, with Protyv, which passes calls about a sound on to the right
SYNOMBIE. The direct connection stays, for every other DAW. How the two find each other, and how a call is undone,
is in [a design of its own](2026-12-29-agents-through-protyv.md) for both projects.

Changes in Protyv's code need the user's yes, piece by piece.

### Tried in Protyv (step 4, 2026-12-29)

Protyv `276032a3` (0.1.0-20) on the M1 Mac, a second copy in a home folder of its own, driven through its MCP server;
SYNOMBIE's edits came through its own. No person, ear, editor window or AI model took part. "Same" means every sample
of a 32-bit export.

| Tried | Result |
|---|---|
| Save, quit, start, open: the starting patch | Same |
| Save, open again: a route, a drawn LFO and two knobs changed by an agent | Patch and export same |
| Export twice | Same |
| 206 agent edits in 12 s on two instances while the song loops | No dropout; the slowest answered in 14 ms |
| Protyv's Undo and Redo of a knob it set itself | Work, and leave an agent's route alone |
| SYNOMBIE deleted, then Undo | The same patch is back, edits not saved to the song included |
| Two instances | One port; a call with no name is refused with the list; each keeps its own patch after reopening |
| A track renamed | SYNOMBIE is not told: "SYNOMBIE" and "SYNOMBIE 2" |

Faults, all in Protyv but the last. Fixes for 1 to 3 (its `fix/plugin-state`) and 4 (`feat/track-names`) were tried with SYNOMBIE
in the real app on the same day and work; they count from the moment they are on Protyv's `main`:

1. **A change made in SYNOMBIE does not mark the song as changed**, not even a knob's value. Opening another song with
   "refuse if unsaved" went ahead and lost the edits. `audioProcessorChanged` (`EngineExternalDevice.cpp`) ignores
   `nonParameterStateChanged`, which step 2 sends, and a value the plugin reports marks nothing. Whether its window
   asks before closing was not tried; it reads the same flag.
2. **Loading a state file or preset into a VST3 does nothing once Protyv has read that plugin's state**, and nor does
   undoing such a load. `prepareDevicePresetState` (`TrackManagerDevices.cpp`) takes the file's `pluginState` but keeps
   the old `vst3Preset`, which `applySavedPluginState` applies first. By the code, any VST3; tried with SYNOMBIE only.
3. **The same load is skipped as "unchanged" if only the plugin changed since**: `commitPresetState`
   (`device_api_live.cpp`) compares with a copy of the state from before those edits. Follows from fault 1.
4. **A track's name is not passed on** (`updateTrackProperties`), as read before.
5. Seen on the way: Protyv started from VS Code hangs when it plays through an interface that also has inputs. Not
   Protyv's own fault, as first thought: VS Code is refused the microphone on that Mac, and macOS then blocks any
   program started from it, even one that only opens the interface.

Step 5 has [a design of its own](2026-12-29-agents-through-protyv.md). It relies on the fixes of faults 1 to 3.
Left for the user: the window in Protyv, turning knobs by hand, and listening.

## The Connect panel (MCP-05)

- One line each for Claude Code and Antigravity, as today. Codex's own command takes its token only from an environment
  variable, so its entry is a block for `~/.codex/config.toml` with the address and an `http_headers` line (in its
  documentation; to be tried with a real Codex).
- Copy per entry. The token shows as dots in the panel, so that a screen recording does not give it away; Copy has it.
- **Test** calls `list_instances` over the real address, as an agent would, and says "Works: Bass, Lead,
  Pad" or what failed.
- The header's button shows whether MCP is on, and lights up while an agent works on this instance.

## What agents did (MCP-04)

- A list per instance, newest first: what changed, in the names the diff card uses. Undo takes back the
  newest, as often as wanted.
- It follows the rule agents have (MCP-07): once the user has moved a knob, the older edits are no longer offered, as
  undoing would take the user's own change too. The list says so.
- **In the Connect panel, not under the chat** (decision 4): it must work with the chat off, and the chat panel is full.
  The header's button counts the edits not yet seen.

## Steps

Each is its own PR with its tests.

| Step | What | Done when |
|---|---|---|
| 1 | The token kept, New token, the switch remembered (built) | A line copied before a restart works after it; the file is this user's only; two starts at once give one token; the old token is refused after New token; a fresh install opens no port; projects, presets and logs are searched for the token |
| 2 | The DAW is told when a route, a drawn LFO or a preset changes the patch, not only a knob (built) | Each such edit, by hand, by the chat or by an agent, marks the project as changed; loading a project does not |
| 3 | The hub, names, `list_instances`, `instance` (built) | Two instances are edited separately by name through one port; no name with two open is refused with the list; a typed name comes back with the project and survives a preset; closing one during a call harms nothing, under `tsan` too; four instances on four threads each match their solo render (R98) |
| 4 | SYNOMBIE tried in Protyv (done, by machine) | A song reopens with the same sound; Protyv's undo, export and AI edits while playing are tried, and each fault is written down |
| 5 | Agents through Protyv: the design, then its parts in both projects | The user has approved the design; one agent, set up with Protyv only, changes the right SYNOMBIE, and Protyv's Undo takes it back |
| 6 | One address for every DAW | Two hubs as two real processes: both show in one list and are edited through 47800; closing the first leaves the second reachable there; a stranger on the port harms nothing |
| 7 | The Connect panel: Codex, Copy, Test, hidden token | Test passes through the real socket, and says what is wrong for a stopped server and a wrong token; it fits at 60 to 150% |
| 8 | The list of agents' edits with Undo | Undo restores the patch bytes; after a knob move it is not offered; it works with the chat off |
| 9 | With the user: the three agents, four instances in a DAW, then two DAWs | The table of what the user does above works as written; the rows of the provider and host matrices (`docs/design/TEST-PLAN.md`) are filled in; which DAWs tell the track name is noted |

Step 1 changes file permissions, and steps 3 and 6 threads and sockets, so they get a CI run by hand before merging.
Step 5 needs the user's yes to its design and to each change in Protyv; the gate of M3 needs step 9.

## Left out

- **The built-in chat reaching other instances.** Each window's chat changes its own sound only (HST-04).
- **Calls side by side.** The server answers one at a time, so a long render in one instance holds up the others.
- **Agents' sounds in History and the turn log.** An agent makes many small edits and nothing says which one is the
  result; `save_preset` keeps one on purpose.
- **Setting an agent up for the user.** The plugin does not write other programs' settings.

## Decisions (user, 2026-12-28)

1. **The token is in a file only this user can read,** not in the keychain, with macOS's question per DAW.
2. **MCP stays on once switched on,** so an agent finds the plugin when a project opens. Every DAW with SYNOMBIE then
   opens the local port.
3. **With several instances an agent must name one,** and is told which window was used last. The TDD had the call go
   to that window without a word.
4. **Agents' edits are listed in the Connect panel,** not under the chat as in the TDD.
5. **In Protyv, agents go through Protyv,** so that its rights, Stop and undo cover SYNOMBIE too.
