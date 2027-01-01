# Easy setup: from install to the first sound

Approved by the user on 2027-01-01. Part 1, now: a Connect button for Claude Code and Antigravity, which the user has and
uses. Part 2, later: "Chat here" with a browser sign-in, for people with no AI app.

**Why.** An average user is a producer with no AI app, no API key and no wish to open a terminal. Today the chat asks
them for a provider, a base URL, a model and a key. R1's testers meet the same wall: its gate has each of them make a
chat turn without our help.

**The aim:** install, press one button, ask for a sound.

## Part 1, now: connect an AI app

Build plan: [2027-01-01-connect-button.md](2027-01-01-connect-button.md).

```
Connect your AI app                                  [ Turn off ]

Claude Code     Connected                            [ Test ]
Antigravity     Found on this computer               [ Connect ]

Not working?  [ Copy Claude Code line ]  [ Copy Antigravity line ]  [ New token ]
```

| The user | What happens |
|---|---|
| Opens the panel | It looks for both apps. Nothing is changed or switched on |
| Presses Connect | It asks "Add SYNOMBIE to Antigravity?"; the button reads "Yes, add it" |
| Presses it again | MCP is switched on, the app's own setup command runs, and the row says "Added. Open a new chat in Antigravity." with a first sound to ask for |
| Asks the app for a sound | The row turns to "Connected" when the app first reaches SYNOMBIE |
| Presses Test | "Works: Bass, Lead", or what is wrong in one sentence |
| Has no such app, or the command fails | One sentence on why, and Copy puts a line for a terminal on the clipboard |
| Makes a new token | Both rows ask to be connected again |

**How it connects.** SYNOMBIE runs the app's own command (`claude mcp add`, `agy mcp add`), so each app looks after its
own settings file. Two other ways were turned down: writing those files ourselves, which could damage the user's other
connections; and only better lines to paste, which still need a terminal. This replaces the rule in
`2026-12-28-mcp-for-agents.md` that the plugin sets up no other program: it now does, always asking first.

**Tried on the M1 Mac, 2027-01-01,** in an empty home folder with a made-up token, with Claude Code 2.1.355 and `agy` 1.6.7:

- Both commands work with no terminal and a bare `PATH`. `agy` is in `~/.gemini/bin`, which a terminal does not search:
  today's Antigravity line fails there with "command not found".
- Without `--scope user`, today's Claude Code line connects only the folder it is run in.
- Claude Code refuses a second `synombie` entry, so connecting again removes the old one first. `agy` replaces it.
- `agy` leaves a damaged settings file as it is and says so. Neither prints the token.
- The Claude desktop app holds a copy of the `claude` command, for users without one of their own.

**Limits.** With two DAWs open, the second gets a port of its own until M3's step 6. Connect refuses there rather than
point the app at a port that goes away. Unknown until tried: where `agy` lives on Windows, what Antigravity calls itself
to a server, and whether a sandboxed host (GarageBand) lets a plugin run a command; Copy covers all three.

## Part 2, later: chat here

The rest of this document is part 2.

## What the user sees

With no key saved, the chat's own area shows this, in place of the empty conversation. It is not a separate window, and
the synth plays and its knobs turn as always (UX-01 wants no setup screens).

```
Describe a sound and the AI makes it.

[ Sign in with your browser ]
Uses OpenRouter, a service that runs AI models.
Free to try, with a daily limit.

Use an AI app instead      More options
```

| Moment | What happens |
|---|---|
| Press the button | The browser opens OpenRouter; the chat says "Waiting for your browser..." with Cancel |
| Approve | The browser says "Done. Go back to SYNOMBIE."; the chat checks the key and says "Connected" |
| Connected | Three first sounds to click. A click writes the message; the user presses Send (UX-02) |
| Refuse, close the browser, or wait 10 minutes | Back to the button, with one sentence on what happened |
| The browser cannot get back to the plugin | "Enter a code instead": OpenRouter shows a code to paste |
| Next window, project or DAW | Already connected. macOS may ask once per DAW, as with any saved key |
| The free limit is used up | "Today's free messages are used up", when it resets if known, and how to add credit |

- "More options" is today's provider, address, model and key row, unchanged.
- "Use an AI app instead" opens part 1's Connect panel.
- "API key", "MCP", "token" and "port" appear in neither the start view nor its messages.
- Before signing in, one line says that messages and the current sound go to OpenRouter and the company whose model answers.

## What was checked

Read in OpenRouter's documentation on 2027-01-01 (sign-in, limits, free router); nothing has been tried yet.

| Fact | What it means here |
|---|---|
| Sign-in is OAuth with PKCE; the pages describe no app registration | No secret of ours in the plugin, and no server of ours |
| It may return to `http://localhost` on any port | The plugin can receive the answer itself |
| It can show a code instead | A way through when the return fails |
| The result is an ordinary API key | `KeyRing` and the system keychain hold it as they do a pasted one |
| The sign-in link can suggest a spending limit, which the user can change | We suggest a low one |
| `openrouter/free` picks a free model at random, among those that can use tools | Free works without naming a model that may vanish, but quality will vary |
| Free models: 50 requests a day, 1,000 once about $10 of credit has ever been bought; 20 a minute | See below |

**The free limit is small.** One message may take up to 8 requests (CHT-02), so 50 a day is as few as 6 messages. That is
enough to try the synth, not to work with it. The start view therefore says "free to try", never just "free".

Not in those pages, so step 1 finds out: whether a new account needs a card, whether it must first allow free models to
keep its prompts, and whether `openrouter/free` counts against the same 50.

## Approaches

1. **Sign in with OpenRouter (chosen).** No server, no cost to us, and most of the chat stays as it is. The user makes an
   account with another company, and free use is limited.
2. **SYNOMBIE's own account and server** (ACC-01 to ACC-04). The smoothest for the user, and still the plan after the
   go/no-go (PO-07). It needs a backend, payments and someone to pay for free use, so it is too much for now. The start
   view stays the same when it comes; only what the button opens changes.
3. **A model on the user's computer.** No account or limit, but a download of many gigabytes, and the default one is too
   large for an 8 GB Mac beside a DAW. It stays under More options.

## How it works

| Part | What changes |
|---|---|
| `providers` | The sign-in link, the code exchange and its reply, as pure functions |
| `net` | A listener for the browser's return: 127.0.0.1 only, any free port, one answer, then closed. Separate from the MCP server, which stays off |
| `engine` | `SignIn`, one per process: starts, waits, exchanges the code and hands the key to `KeyRing`. Never on the message or audio thread |
| `agent` | Plain messages for "no credit" (402) and for a used-up daily limit, which now reads "wait a moment" |
| `storage` | The model chosen at sign-in, remembered for new instances |
| `ui` | The start view in `ChatPanel` |

- **Security.** A fresh PKCE verifier and `state` for each try; an answer with the wrong `state` is ignored. The code, the
  verifier and the key reach no log, project, preset or error text (NFR-06). The browser's page holds none of them.
- **Model.** After sign-in the chat uses `openrouter/free`. Anyone with credit can switch to "Better model (uses your
  credit)", today's `openrouter/auto`. SYNOMBIE never switches to a paid model by itself.
- **Existing users** see no change: a saved key, an environment variable or a local model skips the start view.
- **Closing** the window keeps the sign-in going; closing the last instance ends it.

## Steps

Each is its own PR with its tests.

| Step | What | Done when |
|---|---|---|
| 1 | A throwaway trial, with the user signing in | The three open questions are answered; 10 prompts on `openrouter/free` are judged by ear, with requests and seconds per message noted. **If free models make poor sounds, stop and choose again** |
| 2 | Sign-in without a view: link, listener, exchange, saving | Against a fake OpenRouter: approve, refuse, timeout, wrong `state`, expired code, no free port, closing midway; the key is in nothing written |
| 3 | The start view, the model choice and the two messages | Each row of the table above has an editor test; it fits at 60 to 150% |
| 4 | With the user: two DAWs on the Mac, one on Windows | Someone who has not seen it gets from a fresh install to a first sound in under 3 minutes without help |

Step 1 was begun on 2027-01-01 and put off before anyone signed in: its helper passed against a fake OpenRouter only.

## Left out

- Signing in to Claude or Gemini: their keys stay under More options.
- Buying credit inside the plugin: a link opens OpenRouter's own page.
- Signing out of OpenRouter: Remove deletes the key here, and the message says it can be revoked on OpenRouter's site.
