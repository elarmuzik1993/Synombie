# Connect Codex: design

_Approved by the user in chat, 2027-01-02, the token in the address and the work ahead of the test release included.
Build plan: [2027-01-02-connect-codex.md](2027-01-02-connect-codex.md)._

## Why

The Connect panel sets up Claude Code and Antigravity with a button. Codex, the third agent of M3's gate, still needs a
terminal and an environment variable.

**Goal (MCP-05):** Codex has the same row: get it, sign in, Connect, Test, `Connected`.

**Not now:** other AI apps; changing how the other two are connected; writing Codex's settings file ourselves.

## What the user sees

A third row, `Codex`, under Antigravity, with the lines, colours, buttons and questions of
[the messages design](2027-01-01-connect-messages-design.md), and a third button, `Copy Codex line`. The panel is one row
(44 pixels) taller; its width stays.

## The token goes in the address

The other apps store two headers: the token and `X-Synombie-App`. Codex's setup command stores no header of our choice. So
both go in the address it is given:

`codex mcp add synombie --url "http://127.0.0.1:47800/mcp?token=<token>&app=codex"`

| Approach | For | Against |
|---|---|---|
| **Token in the address (chosen)** | One command, as for the others; one line to copy | The server must read it there; `codex mcp list` shows it |
| Token in a header, written by `codex app-server` | The server stays as it is; Codex hides the token | Codex calls it experimental; the runner would have to send input to a program, separately on Windows; no simple line to copy |
| Token in an environment variable (`--bearer-token-env-var`) | Codex's own way | A plugin cannot reliably set one for an app that is started from the Dock |

**Security (NFR-07).** Like the others' settings, Codex's file holds the token as plain text. The token works on this computer
only, and New token cancels it. The checks of `Host` and `Origin` stay first. A request with an `Authorization` header is judged
by that header alone: the address counts only without one. SYNOMBIE writes no address with a token to a log, the panel or an
error.

## What Codex reports

Tried on the M1 Mac on 2027-01-02 with `codex-cli 0.180.0-alpha.5.1`, in an empty settings folder, with a made-up token and a
small server that answers as ours does:

| | Codex |
|---|---|
| Add | `codex mcp add synombie --url <address>`: exit 0 in 0.1 s, even when nothing answers there. It replaces an older entry, its environment variable, headers and `enabled = false` included |
| Look | `codex mcp get synombie`: exit 0 with `enabled: true` and `url: <address>`; switched off: `synombie (disabled)`, exit 0; none: exit 1 |
| Signed in | `codex login status`: exit 0, `Logged in using ChatGPT` |
| Signed out | exit 1, `Not logged in` |
| Sign in | `codex login` (not run) |
| A damaged settings file | Left as it is; exit 1 |
| While adding | It sends `GET /mcp` with the token, and several `GET /.well-known/...` without it. None is an agent at work |
| At work | `POST` with the token in the address; in `initialize` it calls itself `codex-mcp-client` |
| Its logs | The token was in its settings file only |

**Where it is.** On this Mac: `/Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex`, and the same version in the VS Code
extension. ChatGPT.app's copy is tried first: it runs with a DAW's bare `PATH`, while one installed with npm needs `node` on it.

## My calls, to check

- ChatGPT.app, then VS Code's extension, then the usual install folders. In chat I had said the install folders first.
- The Copy buttons keep their words: three fit in the panel's width.
- From the review: Codex shows the token it has, so an entry with an old one counts as not set up, after a restart too. Of
  Antigravity that cannot be known.
- An entry that is switched off in Codex counts as not set up, so Connect is offered, and switches it on.

## Unknown until tried

- Whether an open ChatGPT.app sees the new entry without a restart. The status line already says to restart an app that does
  not know SYNOMBIE.
- Whether `codex login`, started without a keyboard, opens the browser and ends well.
- Windows and Linux: where `codex` lives there is a guess. Copy covers a wrong guess.
