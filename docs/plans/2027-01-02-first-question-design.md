# The first-opening question: design

_The question and its place were approved by the user in chat, 2027-01-02. The points under "My calls, to check" came up
while writing this down and were not. Build plan: [2027-01-02-first-question.md](2027-01-02-first-question.md)._

## Why

A new user should get from the first opening to a first sound without having to find the Connect panel. Today that takes
the panel and two presses for each app.

**Goal (MCP-05):** the first time SYNOMBIE opens, one question connects every AI app it finds. The answers are "Connect" and
"Not now", and nothing changes before the answer.

It is built on the view without a key (CHT-07, part 3 of
[the earlier design](2027-01-01-names-delete-no-key-view-design.md)), which comes first, in a PR of its own.

**Not now:** signing in to several apps at once (each opens the browser, one at a time); ticking apps off a list; browser
sign-in for the chat.

## What the user sees

In the chat's area, with the knobs free:

```
Make sounds with your AI app

Found on this computer:
Claude Code, Antigravity and Codex

Add SYNOMBIE to them, so that you can
ask them for sounds?

[ Connect all 3 ]   [ Not now ]
```

The button says `Connect Claude Code` for one app, `Connect both` for two and `Connect all 3` for three. Only apps that are
not connected yet are named.

| The user | What happens |
|---|---|
| Presses Connect | That is the only yes needed. SYNOMBIE turns on and each named app's own setup command runs. The view without a key takes the question's place: each row shows how its app is doing, with `Sign in` where needed. One that fails does not stop the others |
| Presses Not now | Nothing changes. The same rows, each with its own Connect button, which is also the way to connect only some |
| Has an API key, or chose the chat | Is asked once too, then gets the chat. After Connect the header says `Connecting your AI apps. Press Connect to see how they are doing.` |
| Closes the window | That is no answer: it asks again at the next opening |

Either answer is remembered on this computer, for every window and DAW.

**It does not ask** when no app is found, when all are connected, when the chat is switched off (replaced: it then comes over the knobs, see [the look](2027-01-02-monolit-look-design.md)), when the project already has a
conversation, or when SYNOMBIE knows that another DAW has its address. None of these is an answer, so it can still ask at a
later opening.

## Approaches

| Approach | For | Against |
|---|---|---|
| **In the chat's area, as the first state of the view without a key (chosen)** | The knobs stay free; the answer turns into the rows in the same place | The view without a key has to be built first |
| A pop-up over the window | Harder to miss | Blocks the synth, and the same apps appear again behind it |
| At the top of the Connect panel, opened by itself | The least work | Covers the knobs; a click outside closes it unanswered |

## My calls, to check

- **The question waits for the looking to end**, which takes some seconds as each app is asked in turn. Until then the area shows
  what it would show anyway. If the user has begun something there by then (typed, or pressed a row's button), it does not ask
  this time: nothing is pulled from under their hands.
- **Another DAW has the address:** while SYNOMBIE is off that is not known until Connect is pressed. Then the question stays, says
  why under its buttons, changes no app and is not counted as answered.
- **A DAW that is already open** learns of an answer given in another DAW when it is next started, as with the chat switch.
- **Looking before the answer** runs only the apps' own "are you signed in" and "what is connected" commands, as opening the
  Connect panel does now.

For the view without a key, which the earlier design left open:

- **In the narrow column** each app has its name above its line, and its two buttons under each other.
- **`Use an AI app instead` during a conversation** shows the apps in that window. The conversation is kept, and shows again when the
  window is next opened. The button waits while a turn runs or changes are undecided.
- **Messages that say "copy the line below"** are reworded to name the Connect panel, as the line is not below in this view.

## Done when

With fakes: each row of the first table and each reason not to ask; the commands run are those of the named apps only, none
before Connect; an answer survives a restart; the view fits at 60 to 150%. Then, with the user in FL Studio on the Mac, with the
remembered answer removed: the question, one Connect, and a first sound.
