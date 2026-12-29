# M3, step 5: agents reach SYNOMBIE through Protyv

Approved by the user on 2026-12-29; 5a is built. It covers step 5 of
[MCP for agents](2026-12-28-mcp-for-agents.md) and its decision 5: in Protyv, the user's own DAW, agents go through
Protyv, so that its rights, Stop and undo cover SYNOMBIE too.

## The idea in one example

Claude Code is set up once, with Protyv. The song has a Bass and a Lead, each with a SYNOMBIE.

1. The user: "Make the bass darker and give it a slow wobble."
2. The agent reads the song in Protyv, as today, and sees that the device on the Bass track has tools of its own.
3. It asks for them, then uses SYNOMBIE's `set_params` and `add_modulation` on that device.
4. The user hears both changes. Protyv's Undo takes them back, one at a time, like any other edit.
5. With **Stop AI** pressed, the next call is refused. An agent that may only read cannot change the sound.

The user never switches on MCP in SYNOMBIE, copies a line for it, or gives an instance a name.

## How the two find each other

**Protyv asks the plugin directly, inside the program.** A VST3 may offer interfaces of its own beside the standard
ones; Protyv already finds ARA plugins that way. SYNOMBIE offers one more, `IAgentTools`. Protyv holds the plugin in
its hand, so it always reaches the right one: no port, token, switch or name is involved, and nothing new can be
reached from outside.

| Other way | Why not |
|---|---|
| Protyv calls SYNOMBIE's MCP address | It needs the switch and the token, and Protyv cannot tell which of the listed instances is on which track |
| Only the plugin's automatable knobs | They leave out routes, drawn LFOs, measuring and variations |
| The agent writes whole state files and loads them | It would lose the tools, the checks and the sound guide |

The interface is not only for SYNOMBIE: Protyv treats any plugin that offers it the same way. It passes text (JSON), so
a new tool in SYNOMBIE needs no change in Protyv. It carries a version number. Its one header,
`src/plugin/include/synombie/plugin/IAgentTools.h`, says exactly how each call behaves; Protyv keeps a copy.

## What the interface says

| Call | Meaning |
|---|---|
| Describe | The instructions and the tools, each with its arguments and its kind (below) |
| Use a tool | Its name and arguments; the answer is the text an agent gets today, whether the sound changed, and the change in words |
| The host serves agents | For good, SYNOMBIE leaves the list of its own MCP address (decision 1) |

| Kind | Tools | How it runs |
|---|---|---|
| Reads | `get_patch`, `get_sound_guide`, `list_presets` | At once |
| Changes the sound | `set_params`, `add_modulation`, `remove_modulation`, `draw_lfo`, `apply_variation`, `load_preset` | At once, on the message thread, whole or refused |
| Takes seconds | `render_and_analyze`, `make_variations` | On a worker of Protyv's, from a copy of the patch; refused on the message thread. The sound stays as it is |
| Writes to the user's preset library | `save_preset` | On a worker too, since it measures the sound first; no change to the song |

`undo` is not offered: in Protyv, undo is Protyv's.

That an edit runs in one go on the message thread matters: no other edit of the song can come between its start, its
undo step and the new song version.

## In step

The user's requirement (2026-12-29): through Protyv, the two work in sync. Neither side ever shows, saves or tells an
agent an older sound than the other.

| A change made | Is seen |
|---|---|
| By an agent, through Protyv | In the sound and SYNOMBIE's window; by the time the call answers, in the state Protyv reads for its undo step and song file; on Protyv's knobs moments later |
| By Protyv: Undo, Redo, a loaded song or preset, its own knobs | In SYNOMBIE's window, and by the agent's next `get_patch` |
| In SYNOMBIE's window, or by its chat | On Protyv's knobs, and the song counts as changed (the fix of fault 1); by the agent's next `get_patch` |

The interface keeps no copy of the sound, so there is none to fall behind. 5a tests the first two rows with the real plugin
in a test host, and 5d all three in Protyv.

## What agents see in Protyv

Three commands, whose names follow Protyv's own (`devices.…`):

| Command | Right | What it does |
|---|---|---|
| `devices.listTools` | Read | The device's instructions and tools, or none |
| `devices.askTool` | Read | Uses a tool that changes nothing. One that takes seconds answers with a job, as Protyv's export does |
| `devices.useTool` | Edit | Uses a tool that changes the sound or the library. Needs the song version, as every edit does |

Protyv decides by the tool's kind: a changing tool asked for through `askTool` is refused. Where Protyv
lists a track's devices, it says which have tools, so an agent finds them without trying.

An app that may only **propose** cannot use `useTool` yet. With Protyv's proposals (its M2.2) a sound can become a
part of one, switched by its state before and after. That needs a tool to be tried on a copy, which a later version of
the interface can add.

## Undo

- Each `useTool` that changed the sound is **one step in Protyv's history**, with SYNOMBIE's own words: "Bass:
  filter.cutoff_hz 1200 → 700 Hz". A refused call, or one that changed nothing, makes none.
- The step keeps the plugin's whole state before and after, as loading a preset does. It relies on the fixes of
  faults 1 to 3 of the trial.
- **A knob the user turned after the agent's edit goes back too** when they press Undo, since a state is the whole sound.
  Redo brings back what was there just before the Undo, knob included, so nothing is lost (decision 2).
- Loading a state empties SYNOMBIE's own undo list, so after an Undo in Protyv the Undo in SYNOMBIE's chat is no longer
  offered. That is so today with any state Protyv loads.
- While SYNOMBIE's own chat has a change waiting for Accept or Reject, an agent's edit is refused with that reason, as
  today.

## Stop, rights and closing

- Stop, rights, the song version and the backup before the first edit work as for every Protyv command, because these
  are Protyv commands. SYNOMBIE adds no check of its own.
- Stop does not end a measurement that is already running. That is Protyv's rule for renders too.
- Removing the plugin or closing the song ends its running calls first: each gets an error, then the plugin goes.
- The audio thread takes no part. Edits reach it as they do from the chat.

## Steps

Each is its own PR with its tests. Protyv's need the user's yes one by one.

| Step | Where | What | Done when |
|---|---|---|---|
| 5a (built) | SYNOMBIE | The interface, on the tools that exist | A small test host loads the built VST3 twice, finds the interface, and changes one and not the other; a long call is ended by closing; `pluginval` passes |
| 5b | Protyv | The three commands, with rights and one undo step each | Tests with a stand-in plugin: reading apps cannot change anything, Stop refuses, one Undo and Redo per edit, a plugin without the interface works as before |
| 5c | SYNOMBIE | Its panel says why it is not on its own MCP list in Protyv (leaving the list came with 5a) | Two instances in Protyv: the direct address lists neither; in another DAW nothing changes |
| 5d | Both | Tried as in step 4, by script, then by the user with a real agent | The example above works as written; the dropout test passes; a song reopens with the same sound |

5a came first, to show whether the interface gets through JUCE on both sides. It does, on macOS with JUCE 9.0.7.

## Not known yet

- Whether agents find a device's tools by themselves, or need a line about it in Protyv's instructions. 5d shows it.
- Windows: nothing here is specific to macOS, but it is tried on the M1 Mac first.
- Audio Units do not have this interface. Protyv uses SYNOMBIE as a VST3.

## Decisions (user, 2026-12-29)

All three as recommended.

1. **In Protyv, is SYNOMBIE's own MCP address closed for those instances?** Yes. Otherwise an agent set up
   with SYNOMBIE directly could still change the sound after Stop, or without the right to edit. The cost: with
   Protyv's AI connection off, agents cannot reach these instances at all.
2. **What does Undo do with a knob turned since?** It takes back the whole sound, and Redo returns it.
   Keeping the user's knob and undoing only the agent's part is kinder, but the plugin must then take part in every
   Undo. It can be added later.
3. **Does every edit reach the song at once?** Yes, for apps with the edit right, until Protyv has proposals.
