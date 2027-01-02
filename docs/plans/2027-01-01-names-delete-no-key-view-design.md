# Sound names, deleting from the library, and a view without a key: design

_Approved by the user in chat, 2027-01-01. Three parts, each its own branch and pull request, in this order._

## Why

- The user works with Claude Code and Antigravity and has no API key, yet the largest panel on the right asks for one.
- A sound the AI makes has no name until the user types one.
- A saved sound can only be removed by finding its folder on the disk.

## Part 1: the AI names its sound (new: SND-06)

_The header shows the sound's name only since [2027-01-02](2027-01-02-sound-name-header.md), which replaces the row below about
a typed or track name._

When the AI has finished a sound, its name appears in the header: `SYNOMBIE   Midnight Reese`. This works the same for the
built-in chat, Claude Code and Antigravity.

| Case | What happens |
|---|---|
| A new sound is made | The AI gives it a short name, 2 or 3 words that say how it sounds |
| A small change ("a bit brighter") | The name stays |
| A change into another kind of sound | The AI gives it a new name |
| The user typed a name in the header, or the DAW gives a track name | That stays, and the sound's name follows it: `Bass · Midnight Reese` |
| The user presses Save | The name is already filled in, ready to change |
| Undo or Reject | The earlier name comes back with the earlier sound |
| The AI forgets to name it | The header stays as it was; no name is made up |

**How.** A new tool, `name_sound`, for the chat and MCP. The shared instructions say to call it last, and
`render_and_analyze`, which the AI calls to check its work, reminds it while the sound has no name.

- The name goes where a loaded preset's name already is, in the patch, so the DAW project keeps it. The rules for a
  preset's name apply (1 to 64 characters). It need not be unique, and nothing is saved to the library.
- It is not an undo step of its own. The agent's `undo` must still work after it: today it would take the new name for a
  change made by someone else, and refuse.
- With several SYNOMBIEs open, one without a typed or track name is called after its sound, so naming the sound changes
  what agents must call it. The tool's answer gives the new name; the id stays the same.
- An agent may name only between chat turns, as with its other edits.

**Turned down:** a name as part of `set_params`, because it would come before the sound is finished; and names made up by
SYNOMBIE from the measurements, which would all sound alike.

## Part 2: delete from the library (new: LIB-10)

The Library menu gets one more line, `Delete a sound`, which opens a list of the saved sounds. Choosing one asks:

```
Delete "Midnight Reese"?
It goes to the Trash, and you can put it back from there.
                                   [ Cancel ]  [ Delete ]
```

Then the header says `"Midnight Reese" is in the Trash.` On Windows it says Recycle Bin.

- The sound that is playing does not change, also when it is the one deleted.
- Its whole folder goes to the system's trash (`juce::File::moveToTrash`). If the system refuses, nothing is deleted and the
  header says so.
- On Windows a drive without a Recycle Bin, such as a network drive, would delete for good without a word. There SYNOMBIE
  refuses and says to delete the folder by hand. How to tell such a drive is for the build plan; the PC has to confirm it.
- Only a preset's own folder inside the library can go, checked again at the moment of deleting. One that is already gone
  is said to be gone.
- A chat sound in History that was saved as this preset can be saved again. Today it would count as saved for ever.
- The chat no longer gets a deleted sound as an example of what the user likes: those are read from the saved presets.
- The AI gets no tool for this. Only the user deletes.

**Turned down:** a separate library window with a delete button on each row. It is better for a large library, and belongs
with search (LIB-05).

## Part 3: the view without a key (new: CHT-07)

With no API key, the chat's area shows the AI apps instead:

```
Make sounds with your AI app

● Claude Code    Connected                    [ Test ]
● Antigravity    Sign-in needed              [ Sign in ]

Open your AI app and describe your sound there. Example:
"Make a dark reese bass in SYNOMBIE"           [ Copy ]

[ Save this sound ]   [ Library ]

Use the built-in chat (needs an API key)
```

- The two rows are the Connect panel's own: the same lines, buttons and second press before anything is changed. They
  become one component used in both places. The Connect panel stays, for the lines to copy and the new token.
- **Save this sound** and **Library** do what the header's buttons do.
- The link opens today's chat, where a key can be pasted. Its connection row gets a way back: `Use an AI app instead`.
- The choice is remembered on this computer and applies to every SYNOMBIE window.

| Case | What the area shows |
|---|---|
| No key for any provider, and nothing chosen | The AI apps |
| A key is saved, or set in the environment | The chat |
| The user chose one of the two | That one |
| A conversation is already there | The chat |
| Still looking for a key | Empty until it knows, so that nothing flashes past |
| The header's Chat switch is off | Nothing, as today |

- Someone with a model on their own computer needs no key: the link is their way in, and it is remembered.
- Looking for a key never makes macOS ask for a password.
- The apps are looked for once when this view appears, not over and over.

**Turned down:** hiding the area altogether, which leaves a new user with no idea what to do; and one view with both the
chat and the apps, which is the confusion this removes.

## Not now

- Renaming a saved preset, and giving the sound the name typed in Save.
- Browser sign-in for the chat ([easy setup](2027-01-01-easy-setup.md), part 2). Its button would go in part 3's view.
- A list of what an agent changed ([MCP for agents](2026-12-28-mcp-for-agents.md)).

## Done when

1. **Names:** a scripted model names a sound: the header, Save and a reopened project show it; Undo and Reject bring the old
   name back; the agent's `undo` works after naming; a typed name stays. Then, with the user: Antigravity and Claude Code
   name a new sound without being asked, and keep the name after "a bit brighter".
2. **Delete:** the folder is in the trash and gone from the list, the playing sound is unchanged, Cancel changes nothing, and
   a trash that fails deletes nothing. Then, with the user: a deleted sound put back from the Trash is in Library again.
3. **No key:** each case in the table shows the right view, and no provider is called. Then, with the user: a new user can
   see what to press.
