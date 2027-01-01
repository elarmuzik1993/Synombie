# Save button: design

_Approved by the user in chat, 2027-01-01. Build plan: [2027-01-01-save-button.md](2027-01-01-save-button.md)._

## Why

The user had Antigravity make a sound and found no way to save it in SYNOMBIE's window. History lists only what the
built-in chat made, so a sound made by an AI app or by hand could be saved only by asking an AI app, or as a DAW preset
that the Library never shows.

**Goal (LIB-09):** one button saves what is heard now to the library, whoever made it.

**Not now:** replacing, renaming or deleting saved sounds; AI apps' edits in History (MCP-04); search (LIB-05).

## What the user sees

```text
[Connect] [History] [Save] [Library]  [x] Chat
         +--------------------------------------+
         | Save this sound                      |
         | Name  [ Dark Reese                 ] |
         | Tags  [ bass, dark                 ] |
         | (what happened)    [Cancel]  [Save]  |
         +--------------------------------------+
```

1. **Save** opens the box over the knobs, the cursor in Name. Name is empty, or the name of the preset the sound grew
   from. Tags are optional, separated by commas.
2. Return or **Save** saves. The box says "Saving...", then `Saved as "Dark Reese".`, and closes about 2 seconds later. The
   sound is in Library, in every project.
3. A name that is taken, upper and lower case alike, is never replaced: the box says so and puts a free one
   ("Dark Reese 2") in Name, so that a second press saves it.
4. Any other failure is told in one sentence, and the text stays.
5. Escape or **Cancel** closes the box and forgets the text. A click elsewhere closes it too, but keeps the text for the
   next time, since turning a knob while typing is no reason to lose it. Only one of Connect and Save is open.

## Rules

- Saved: the knobs, routes, drawn shapes, tags, measurements and a 4 s preview, as from History (LIB-03).
- Saving is no edit: no undo step, and a chat change that waits for Accept or Reject still waits. What is saved is the
  sound at the press, also while a chat turn is running.
- A sound of the built-in chat, tweaked by hand or not, is saved as its History entry is: with prompt, model and taste,
  and History shows it as saved. Any other sound has none of these fields; it teaches the chat nothing of the user's taste.
- Works with the chat off, without a key, an AI app or MCP.
- A name has 1 to 64 characters and no line breaks, as for `save_preset`; at most 8 tags. One check serves both.
- The disk and the render stay on the I/O worker. Closing the window or the project does not stop a save.

## Approaches

| Approach | For | Against |
|---|---|---|
| **A Save button with a small box (chosen by the user)** | Easy to find, every sound | One more button in the header |
| An item in Library's menu | No new button | Hidden, which was the problem |
| AI apps' sounds in History | Earlier versions too | Larger; misses sounds made by hand; MCP-04 will do it |

## My calls, to check

- Tags are saved as typed; none are added when the field is empty.
- A chat sound that is already saved can be saved again under another name.
- The branch starts from `feat/connect-button`, not `main`: the build that gets installed on the Mac must keep the Connect
  button. Its PR goes in after that one.
