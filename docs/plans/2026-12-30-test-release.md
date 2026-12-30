# Test release v0.2.0 (R1), unsigned

Design approved by the user on 2026-12-30. Covers REL-04 to REL-06. Replaces the order "after M3" from 2026-12-27.

**Goal:** two or three named testers install SYNOMBIE on macOS, Windows and Linux from real installers, update it, and
remove it, so that install problems show now and not at the public release.

**Why now.** R1 waited for M3 because testers need their API key and their MCP token kept safely. Both are built
(NFR-06, NFR-07). Nothing else in M3 changes how the plugin is installed.

## Design

| | macOS | Windows | Linux |
|---|---|---|---|
| File | `SYNOMBIE-0.2.0-macOS-unsigned.pkg` | `SYNOMBIE-0.2.0-Windows-unsigned.exe` | `SYNOMBIE-0.2.0-Linux.tar.gz` |
| Built on | `macos-15`, universal | `windows-2025` | `ubuntu-22.04` |
| Installs | VST3, AU, app | VST3, app | VST3, app |
| Removed by | `Uninstall SYNOMBIE.command`, sent beside it | Windows' own Apps list | `uninstall.sh` |
| The tester is warned by | Gatekeeper: Privacy & Security, Open Anyway | SmartScreen: More info, Run anyway | nothing |

Where each part goes is in the [runbook](../design/RUNBOOK.md#installers-and-releases).

**Approaches considered**

1. **Installers from a Release workflow, adapted from the Distortion repository (chosen).** Its Inno Setup script,
   `pkgbuild` script and Linux scripts have shipped several releases. Tests the real path to the public release.
2. Zip files of what CI already builds. A day's less work, but tests no installer, update or uninstall.
3. CPack. One tool for three systems, but its `.pkg` and Inno Setup output need the same custom parts anyway.

**What unsigned means**

- The Mac bundles are signed ad hoc (`codesign --sign -`): without any signature Apple silicon refuses to load them.
- R1's gate says "without our help". For this release the tester notes count as part of the package, so a tester who gets
  past the warning with them alone passes.
- **Signing stays untested.** The workflow has the place for it, but no signing step is written until there is an
  account to try it with (PO-10). R1 stays open until then.
- A key saved by the Mac **app** may be out of reach after an update: macOS ties it to the program's signature, and an ad
  hoc one changes with every build. In a DAW the DAW owns the key, so this should not happen there. Task 7 finds out.

**Left out:** Apple and Windows signing, licence activation, update check, a public download, the rest of M3.
Pull requests #86 and #87 merge after the `v0.2.0` tag, so that no tester's build holds an interface still in design.

## Constraints

- Codes `Mbds` and `Synb` and bundle ID `com.monolitbeatz.synombie` are final. `Mbds` is also Distortion's.
- Lowest systems: macOS 11.0, Windows 10 x64, Ubuntu 22.04 (glibc 2.35).
- No installer or uninstaller touches the library (`SYNOMBIE/Library` in Music, Documents or home) or the settings folder
  (`settings.json`, `mcp-token`).
- Every download the workflow makes is pinned; Actions by commit SHA, the same ones as `ci.yml`.
- Code taken from Distortion (GPLv3) is listed in `NOTICE` in the same commit.
- Each task is one branch and one PR. Tasks 2 to 6 change the build or scripts, so CI runs by hand before each merges.

## What could bite a tester

| Case | Expected | Pinned in |
|---|---|---|
| The DAW is open during a Windows update | Setup names the program and waits; never half an install | Task 4, by hand in 7 |
| An older copy sits in the user's own plugin folder, so the DAW loads that one | The notes say where to look; the version shows which one is loaded | Task 7 |
| The home folder has a space in its name (Linux) | Install and uninstall work | Task 5 |
| `libcurl` or a font library is missing (Linux) | `install.sh` names what is missing | Task 5 |
| The Mac app's saved key after an update | Works, or the notes say to paste it again | Task 7 |

## Tasks

### Task 1: Saved work that every later version must load (REL-06)

Branch `test/saved-states`. Files: `cmake/PluginIdentity.cmake`, `tests/integration/SavedStatesTests.cpp` (new),
`tests/fixtures/states/v0.2.0/` (new), `tests/CMakeLists.txt`, `.gitattributes`.

- [ ] Set `SYNOMBIE_PLUGIN_VERSION` to `0.2.0`, and have the file's comment say the codes are final since v0.2.0.
- [ ] Write the hidden test `"capture this version's saved work"`, tag `[.capture]`. It refuses to overwrite a folder that
      exists, and writes to `tests/fixtures/states/v<version>/`:
  - `project.state`: `getStateInformation` of an instance with a typed name, 6 changed parameters over oscillator,
    filter, envelope, LFO and effects, two mod routes and a drawn LFO
  - `library/`: one preset saved by `PresetLibrary` from the same patch
  - `settings.json`: chat off, MCP on, window scale 1.25
  - `expected.json`: `{ "name", "params": { id: value for every schema parameter }, "routes": n }`
- [ ] Write the test `"work saved by every released version loads with the same values (REL-06)"`, tag `[engine][state]`.
      For each folder under `states/`: every value in `expected.json` matches within 1e-6 after loading the project, and
      again after loading the preset; name and route count match; the three settings read back. It fails if it finds no
      folder. A parameter that is missing from `expected.json`, because it came later, must have its default.
- [ ] Run it: it fails, with no folder. Run the capture once
      (`synombie_engine_tests "[.capture]"`), then run it again: it passes.
- [ ] Mark `tests/fixtures/states/**` as `-text` in `.gitattributes`, or Windows changes the bytes.
- [ ] Break it on purpose (change one value in `expected.json`), see it fail, put it back. `bash scripts/verify.sh`.

### Task 2: Builds that run on a tester's machine (NFR-09)

Branch `build/ship-preset`. Files: `CMakeLists.txt`, `CMakePresets.json`, `src/plugin/CMakeLists.txt`,
`scripts/check-binaries.sh` (new), `docs/design/RDD.md`, `AGENTS.md`.

Produces for tasks 3 to 6: the preset `ship` in `build/ship/`; `PLUGIN_APP` and `PLUGIN_VERSION` in `plugin-info.env`;
`check-binaries.sh <plugin-info.env>`.

- [ ] Write `scripts/check-binaries.sh`. It checks the VST3, the app and, on a Mac, the AU, and exits 1 naming the file:
  - macOS: `lipo -archs` has both `arm64` and `x86_64`; `minos` is 11.0 for both
  - Windows: `dumpbin /dependents` names none of `VCRUNTIME140`, `VCRUNTIME140_1`, `MSVCP140`, `api-ms-win-crt`
  - Linux: the highest `GLIBC_` version in `objdump -T` is at most 2.35, and the highest `GLIBCXX_` at most 3.4.30
- [ ] Run it on today's Linux release build: it fails. (Checked on 2026-12-30: CI's `SYNOMBIE.so` needs GLIBC 2.38, so
      it cannot load on Ubuntu 22.04.)
- [ ] Set `CMAKE_MSVC_RUNTIME_LIBRARY` to `MultiThreaded$<$<CONFIG:Debug>:Debug>` in `CMakeLists.txt`, before
      `include(Dependencies)`, for every preset, so that CI tests what ships.
- [ ] Add the `ship` configure, build and test presets: they inherit `release`, with `SYNOMBIE_LTO=ON` and
      `CMAKE_OSX_ARCHITECTURES=arm64;x86_64`.
- [ ] Write `PLUGIN_APP` (the Standalone target's `JUCE_PLUGIN_ARTEFACT_FILE`) and `PLUGIN_VERSION` to `plugin-info.env`.
- [ ] NFR-09 says macOS 11+, as the build does. Add the preset and the script to `AGENTS.md`.
- [ ] `bash scripts/verify.sh`, then CI: Windows and macOS green with the new runtime setting.

### Task 3: macOS package (REL-04)

Branch `build/macos-installer`. Files, adapted from Distortion's `installer/macos/`: `installer/stage.sh` (new, shared),
`installer/macos/build-pkg.sh`, `distribution.xml`, `postinstall`, `conclusion.html`, `Uninstall SYNOMBIE.command`;
`NOTICE`.

Produces: `installer/stage.sh <plugin-info.env> <staging dir>`, used by tasks 4 and 5 too;
`installer/macos/build-pkg.sh <staging dir> <version> <out dir>`.

- [ ] `stage.sh` copies the bundles and the app to the staging folder, puts `LICENSE.md`, `NOTICE` and `SOURCE.txt` (the
      repository's address and the commit) in each bundle's `Contents/Resources`, or beside the app where it is a single
      file, and takes the trailing commas out of `moduleinfo.json`. On a Mac it then signs each ad hoc, last, since any
      later change breaks the seal.
- [ ] `build-pkg.sh` refuses a bundle that fails `codesign --verify --deep --strict`. Package ids:
      `com.monolitbeatz.synombie.pkg.vst3`, `.au` and `.app`. Not relocatable, or an update can land on another copy.
- [ ] `distribution.xml`: lowest system 11.0, both architectures, system-wide only, each format can be unticked.
- [ ] The uninstall script removes the three installed items and runs `pkgutil --forget` on the three ids; it says that
      the library and settings stay and where they are.
- [ ] On a Mac: build with `ship`, stage, pack, install with `sudo installer -pkg ... -target /`. Then `auval -strict` and
      pluginval pass on the installed files, and after the uninstall script none of the three items or ids is left.

### Task 4: Windows installer (REL-04)

Branch `build/windows-installer`. Files, adapted from Distortion's `installer/Distortion.iss`:
`installer/windows/SYNOMBIE.iss`; `NOTICE`.

- [ ] Fixed `AppId`: `{A418B56A-CCB1-4B5E-9F7A-307D438402D5}`. It never changes, or an update installs beside the old one.
- [ ] VST3 to `{commoncf64}\VST3`, app to `{autopf64}\SYNOMBIE`, a Start menu entry, `x64compatible`,
      `MinVersion=10.0`, `CloseApplications=yes`.
- [ ] Take over: removing the old bundle before copying the new, and the question before a downgrade. Leave out: the
      Visual C++ runtime (task 2 made it unneeded), the old product names, and the offer to delete the user's data.
- [ ] Built with `iscc /DAppVersion=0.2.0 /DStaging=<dir>`. Install and uninstall with `/VERYSILENT`: pluginval passes on
      the installed VST3, and afterwards only the user's own folders are left.

### Task 5: Linux archive (REL-04)

Branch `build/linux-installer`. Files, adapted from Distortion's `installer/linux/`: `installer/linux/install.sh`,
`uninstall.sh`, `README.txt`, `test-install.sh` (new); `scripts/verify.sh`; `NOTICE`.

- [ ] Write `test-install.sh` first. With a made-up bundle and app and `HOME` set to a temporary folder with a space in
      its name, it checks: both files arrive; a second install leaves no file of the first; a failed copy keeps the old
      version; a library with the `ldd` answer "not found" is named; uninstall leaves the library and
      `~/.config/SYNOMBIE` byte for byte. Add it to `verify.sh` as the step "linux installer", on Linux only.
- [ ] Write the scripts: VST3 to `~/.vst3`, app to `~/.local/bin/SYNOMBIE`. For a missing library they name the Ubuntu
      package for `libcurl.so.4`, `libfreetype.so.6`, `libfontconfig.so.1` and `libasound.so.2`, and still install.
- [ ] `bash scripts/verify.sh`.

### Task 6: The Release workflow (REL-05)

Branch `ci/release-workflow`. Files: `.github/workflows/release.yml`, `docs/release-notes/v0.2.0.md`,
`docs/design/RUNBOOK.md`, `AGENTS.md`.

| Job | What it does |
|---|---|
| `build` (three systems) | `ship` preset, all tests, `check-binaries.sh`, stage, pluginval and `auval` on the staged files, pack, upload |
| `install-check` (a fresh runner each, and `macos-15-intel` too) | Downloads the package, installs it silently, pluginval (and `auval`) on what was installed, uninstalls, checks that nothing is left |
| `draft` | `SHA256SUMS`, and a **draft** release with the notes, the source commit and the files |

- [ ] Started by hand only. The first step fails unless the run is on a tag that equals `v` + `SYNOMBIE_PLUGIN_VERSION`. On
      a branch, the input `dry_run` runs everything but `draft`.
- [ ] Linux builds on `ubuntu-22.04` with its GCC 11; if the code needs a newer one, `g++-12` from its own packages.
- [ ] Only `draft` gets `contents: write`. It never publishes.
- [ ] Inno Setup at one exact version. `update-pins.sh` does not read it, so `AGENTS.md` lists it with the pins by hand.
- [ ] Files kept 3 days: the repository is public, and a run's files can be downloaded by anyone signed in to GitHub.
- [ ] A dry run on the branch is green in all jobs. Then change the version in a scratch commit and see the tag check fail.

### Task 7: Rehearsal, then testers

Files: `docs/TESTER-NOTES.md`, `docs/ROADMAP.md`, `.agents/STATE.md`.

- [ ] Write the tester notes, one page: getting past each warning, where files go, what to try (find it in the DAW, play,
      paste a key, one chat turn, save, reopen), updating, uninstalling, how to report. Including: look for older copies
      in `~/Library/Audio/Plug-Ins/`, and delete them.
- [ ] CI green on `main`, tag `v0.2.0`, run Release. (User: approves the tag and the push.)
- [ ] By hand from the draft's files, as downloaded in a browser, on a Mac, the Windows PC and Ubuntu 22.04 (a fresh user
      account or virtual machine where there is no clean computer). On the user's own Mac, first remove the copy that the
      "always install after a build" rule leaves in `~/Library/Audio/Plug-Ins/VST3/`.

| Step | Pass |
|---|---|
| Install with the notes only | No step is missing from them |
| Open in a DAW, play, one chat turn with a real key | Sound, and an answer |
| Save a project and a preset | |
| Update to `v0.2.1` with the DAW open, then closed | Windows names the DAW; the project and preset sound the same |
| Read the saved key after the update, in the DAW and in the app | It works, or the notes say what to do |
| Uninstall | Plugin gone from the DAW; library and settings still there |

- [ ] `v0.2.1` holds the fixes from the first round, or only the new number. Capture its saved work as in task 1.
- [ ] The user sends `v0.2.0` to the testers, then `v0.2.1` as their update.
- [ ] Record the result in the roadmap as a dated line. R1 stays open for Mac signing.

## Needed from the user

- The testers' names and systems, one for each system if possible.
- Access to a Mac and the Windows PC for tasks 3, 4 and 7. Tasks 1, 2 and 5 can start on the Linux laptop.
- A yes before each push, tag and workflow run.
