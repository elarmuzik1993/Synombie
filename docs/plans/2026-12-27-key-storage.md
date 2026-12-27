# Keys in the system keychain

Approved by the user on 2026-12-27. Covers NFR-06, which M2 lacks and the test release (R1) needs first.

**Why.** A key comes from an environment variable today (`OPENROUTER_API_KEY` and so on). A DAW started from the Dock
or the Start menu usually does not see it, a tester cannot be asked to set one, and each change needs a restart. The
user should paste a key once, in the chat panel, and never think of it again.

## What it is

| Where | What the user sees |
|---|---|
| A provider that needs a key and has none | A field "Paste your API key" (dots, not letters) and Save |
| A key is saved | "Key saved", with Replace and Remove. The key itself is never shown again |
| Only the environment variable is set | "Key from OPENROUTER_API_KEY", as today, and the field to save one |
| The keychain is missing, locked or refuses | One sentence that says so. Never a plain file instead |

- **A saved key wins** over the environment variable, which stays for the live tests and for developers.
- **One key per provider,** shared by every instance and every DAW of this user on this computer.
- **A key only travels safely:** over `https`, or to this computer. The address can be edited, so a saved key is not
  sent to an `http` address anywhere else; the chat says why.

## Where a key is kept

| System | Store | To know |
|---|---|---|
| macOS | Login keychain (`SecItem` calls) | It asks per application, and the application is the DAW, not SYNOMBIE: see below |
| Windows | Credential Manager (`CredWriteW`) | Any program of the same user can read it; it holds up to 2,560 bytes |
| Linux | Secret Service, through libsecret | Not on every machine, so it is loaded when needed: the plugin must open without it |

**The Mac's question.** A key saved in one DAW is expected to bring up macOS's own window when another DAW first reads
it: "... wants to use your confidential information". The user types their login password and chooses Always Allow, once
per DAW. Two ways:

1. **Leave the question (chosen).** Only programs the user allowed can read the key. The panel says beforehand that
   the question comes and what to choose.
2. **Let every program read it.** No question, but then any program the user runs can take the key, as on Windows.

**Changing it from another DAW is refused** (tried with two programs, 2026-12-27): macOS lets only the program that saved
a key replace or remove it. The panel says so, and names Keychain Access.

How often it really asks has to be tried in DAWs: Logic may run plugins in a process of Apple's, not its own. That
trial was skipped (user, 2026-12-27), so the panel says macOS "may ask", and nothing about how often.

## Where it lives

| Part | What changes |
|---|---|
| `agent` | The contract `IKeyStore`: whether there is a key, read, save, remove, each with a reason when it fails |
| `storage` | One class per system behind it, under the service name SYNOMBIE |
| `engine` | `KeyRing`: reads, saves and removes on a thread of its own, so a question left open holds up neither a cancelled turn nor the disk. Closing the last instance does wait for the answer |
| `ui` | The key row of the chat panel |
| `tests/fakes` | `FakeKeyStore`: no test in `verify.sh` touches the real keychain |

- **Never on the message or audio thread (R03):** the Mac's question can stay open for minutes.
- **"Is there a key?" does not read it,** so opening the window brings up no question.
- **The key stays out of everything written:** projects, presets, the turn log and error texts. It is in memory only
  for the turn, then overwritten, as today; a copy the system or the HTTP client made may last a little longer.

## Steps

Each is its own PR with its tests.

| Step | What | Done when |
|---|---|---|
| 1 | The Mac's store, the contract and the engine reading from it (built; the user skipped the trial in two DAWs) | A hidden test (`[.keychain]`) saves, reads and removes a made-up key under a test name in the real keychain; the question is tried in two DAWs with the user; the fake store covers: saved wins, missing, refused, cancel while the question is open; a key never goes over plain `http` to another computer |
| 2 | The key row in the chat panel (built) | Save, Replace and Remove work with the fake; no component, tooltip or screen reader text holds a saved key; the panel fits at 60 to 150% |
| 3 | Windows and Linux (built; CI saves, reads and removes a made-up key in both real stores) | The hidden test passes on Windows; on Linux the plugin opens without libsecret and says what is missing; CI is green (it runs by hand: platform code) |

On Linux without libsecret or a keyring, the environment variable still works, and saving says what is missing. NFR-06's own test comes with step 1:
after a turn with a made-up key, the project state, the presets and the logs are searched for it.

## Left out

- The MCP token (NFR-07): it can use the same store when M3's Connect panel is built.
- Signing in without a key (ACC-01): P1.
- Moving a key to another computer: the user pastes it there.

## Decisions (user, 2026-12-27)

1. **The Mac asks once per DAW.** Letting every program read the key would spare the question, but any program could
   then take it.
2. **The environment variable stays as the second choice,** for the live tests and developers.
