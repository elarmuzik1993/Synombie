# Clear messages in the Connect panel: design

_Messages approved by the user in chat, 2027-01-01. Build plan: [2027-01-01-connect-messages.md](2027-01-01-connect-messages.md)._

## Why

The user could not tell from the Connect panel what was going on: it never mentions signing in, and "Added" does not say
whether anything is left to do.

**Goal (MCP-05):** each app has one line that says how things stand, and a button for the next step.

**Not now:** hiding the chat when there is no key; browser sign-in for the chat; other AI apps.

## What the user sees

The first row that fits is shown. "X" is the app's name.

| | Line | When | Button | Second button |
|---|---|---|---|---|
| blue | `Finish signing in in your browser` | Sign in was pressed | `Cancel` | |
| grey | `Checking...` | Looking for the app and its sign-in | | |
| grey | `Not installed` | Its command is in none of the usual places | `Get X` | |
| blue | `Connecting...` | Its setup command runs | | |
| yellow | `Connection expired. Connect again` | There is a new token since it was connected | `Connect again` | |
| yellow | `SYNOMBIE is turned off` | It is set up, and the endpoint is off | `Turn on` | |
| green | `Connected` | It has reached SYNOMBIE since the plugin was loaded | `Test` | `Connect again` |
| yellow | `Sign-in needed` | It says that nobody is signed in | `Sign in` | `Connect anyway`; once set up, `Connect again` |
| yellow | `Almost done. Open a new chat in X and ask for a sound` | Set up, not heard from yet | `Test` | `Connect again` |
| red | `Could not connect` | Setup failed; the line at the bottom says why | `Try again` | |
| blue | `Ready. Press Connect (sign in to X first)` | It could not say whether anyone is signed in | `Connect` | |
| blue | `Ready. Press Connect` | Signed in, not set up | `Connect` | |

The colour is a dot before the line. The words alone say everything.

## Rules

- SYNOMBIE changes an app's settings only after a second press, as now: the line asks `Add SYNOMBIE to X?` (or
  `Connect X again?`) and the button says `Yes, add it` (or `Yes, connect`).
- **Sign in** runs the app's own sign-in command, which opens the browser. SYNOMBIE sees no password. It waits 5 minutes at
  most, then asks the app again. If nobody is signed in: `Sign-in did not finish. Try again, or sign in inside X.`
- From the sign-in check SYNOMBIE takes only yes, no or unknown. Claude Code's answer also holds the email address and the
  organisation: they are never kept, shown or logged.
- "Signed in" is claimed only when the app says so. An older version without the check counts as unknown.
- An app that has reached SYNOMBIE is `Connected`, whatever its sign-in check says.
- **Get X** opens the app's own page in the browser. SYNOMBIE downloads nothing. The button then says `Check again`.
- Signing in never holds up connecting or testing the other app, nor closing the plugin.

## What the apps report

Tried on the M1 Mac on 2027-01-01, in the real home folder and in an empty one:

| | Claude Code 2.1.355 | Antigravity |
|---|---|---|
| Check | `claude auth status` | `agy login --status` |
| Signed in | `"loggedIn": true` | exit 0 |
| Signed out | `"loggedIn": false`, exit 1 | exit 1, `not signed in` |
| Without the check | no `loggedIn` in the answer | exit 2 |
| Time | 0.4 s | 0.1 to 0.2 s |
| Sign in | `claude auth login` | `agy login` |

Started as SYNOMBIE starts them, without keyboard input, both sign-ins open the browser and wait. Antigravity's got the
user's answer from there; Google then asked to verify the account, which ended it. Neither has been seen to end well.

Not tried: Windows and Linux; someone signed in only through the Claude desktop app. The last may wrongly see `Sign-in needed`, and that is
what `Connect anyway` is for.

## Approaches

| Approach | For | Against |
|---|---|---|
| **Ask each app by its own command (chosen)** | Exact, no access to its files | Needs a version that has the check |
| Only better words | Least work | Cannot say that sign-in is missing, the point of the request |
| Read each app's files | No command to run | Private, and may change at any time |

## My calls, to check

- `Connect again` stays as a second button: without it, nobody could repair a connection that was removed in the other app.
- `Finish signing in in your browser` and `Connect anyway` are new since the approval.
- Found while building: the bottom line said that AI apps can reach SYNOMBIE when none was connected. It now says
  `Off. It turns on when you connect an app.` or `On. The button beside your app is the next step.` Pressing Sign in while
  the other app signs in says `Finish signing in to X first, or cancel it.`
- From the review: after Connect anyway the bottom line says `SYNOMBIE is added to X. Sign in, or if X already works, ask it
  for a sound.` It tells why an app is red in every window, and says at once when another DAW has SYNOMBIE's address.
- Each row is two lines high, so that the long sentence fits; the panel grows by 32 pixels.
- After a new token and a restart of the DAW, Antigravity can show `Almost done` instead of `Connection expired`: it lists
  the address but not whether the token is still good. `Connect again` is beside it.

## Known faults, all small

- Windows: a setup command that prints more than the pipe holds runs into the 20 s limit. Where `agy` lives is a guess.
- Linux: a helper that the app leaves running can keep the MCP port. Cancel, or closing the plugin, during a sign-in may
  close a browser that the app itself started, and that browser may keep the port too.
- A copied line breaks when the home folder's name has a `'` or `&`.
- `Connected` stays after SYNOMBIE is removed in the other app.
- Opening the panel many times quickly delays Connect and Test.
