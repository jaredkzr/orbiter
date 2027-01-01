# Working on Orbiter

A fork of the Orbiter space flight simulator: native Linux, a Vulkan graphics
client, its own start experience (worlds, the world map) and ships. Building and
running: [LINUX.md](LINUX.md).

## Rules

- **Git:** `origin` (the fork) is the only remote. Branch from `main`; push
  feature branches freely. Ask before every merge into `main` and every push of
  `main`. Code for a trial or an evaluation stays local until it is adopted.
- **Worktrees:** the main checkout is for merging and playing. New work gets its
  own worktree. Check `git status` before any command that touches files: never
  `git checkout` or `git restore` a file that holds uncommitted work.
- **Tests:** run the tests of the area you changed. The full `ctest` suite runs
  only when the user approves that run. Say what you did not run.
- **No hosted CI:** verify locally. Don't enable workflows or add CI files.
- **Agents:** at most 3 at once. An agent given a task starts none of its own.
- **Licence:** `OVP/VulkanClient` is MIT. Never copy or translate code from
  `OVP/D3D9Client` (LGPL); use it only to see what a feature does.
- **Target:** the Vulkan client only. New features need no D3D9 support. The
  game works offline: nothing is streamed.

## Layout

| Path | What is in it |
| --- | --- |
| `Src/Orbiter` | the simulation core, in-flight windows (`Dlg*.cpp`), settings |
| `Src/Platform/posix` | the start screen, world map, worlds, missions |
| `Src/Vessel` | the ships (`DeltaGliderV`, the DG-V, is the flagship and the default: use it for playtests, scenarios and examples unless the task needs another) |
| `Src/Systems`, `Src/Person` | ship systems; people in the cabin |
| `OVP/VulkanClient` | the graphics client; its settings and their text: `GfxSettings.cpp` |
| `Config/Controls/Functions.cfg` | the configurable controls: labels and default keys |
| `Config/Vessels/*.controls` | a ship's own controls |
| `Tests` | unit tests (`*.cpp`), sessions played by script (`Launchpad`, `Input`: `*.input`), all registered in `Tests/CMakeLists.txt` |
| `Utils/Playtest` | drives a real session, for playtests |
| `Doc` | the manuals and format references (`docs/` holds design notes) |
| `out/` | builds, reviews, notes: not in git |

## Build and test

```bash
cmake --preset linux-x64-headless-release -DORBITER_SPICE_CELBODIES=OFF
cmake --build --preset linux-x64-headless-release -j6
ctest --preset linux-x64-headless-release -R '^Launchpad\.'   # one area, serial
```

- Run `ctest` without `-j`: parallel sessions overwrite each other's `Orbiter.cfg`.
- Source files are listed by name: add a new one to `Src/Orbiter/CMakeLists.txt`,
  `Headless.cmake` or the module's own list, then run `cmake .` in the build tree.
- Run the game offscreen in tests (`ORBITER_VK_OFFSCREEN=1`): no windows on the
  user's desktop. Screenshots: `ORBITER_VK_SCREENSHOT=<png>`,
  `ORBITER_VK_SCREENSHOT_FRAME=<n>`, `ORBITER_VK_SCREENSHOT_EXIT=1`.
- Memory is limited (30 GB): one Orbiter session per agent, `-j6`, and at least
  8 GB free before a build.
- Start nothing heavy on the CPU or GPU while the user plays (an `Orbiter`
  running from `out/play-*`). Queue runs around that with
  `AAA_CWD=<worktree> ~/orbiter-wt/aaa-run.sh -p <name> <command>` (without `-p`:
  alone on the machine, for timings).
- `out/play-new` is the user's play copy; its `Worlds` and `Photos` exist nowhere
  else. Never clean it, and refresh it only when asked.
- In `.input` tests, `@ui:<label>` finds a control by its visible label: a new
  label needs its tests updated. `#` starts a comment, also inside `lua` lines.

## Reviews

Visual changes are approved by the user from before/after pictures. A review
page is `out/review/site/<slug>/index.html` in the main checkout, with its
pictures beside it; a local server lists it. The user's notes arrive in
`out/review/notes/<slug>.jsonl`.

## UI text

The voice is that of a polished commercial space sim: confident, short, exact.

- **Action buttons are verbs**, one to three words: *Fly*, *Edit ship*, *Load save*. The
  button that confirms repeats the action (*Delete*), and the other is *Cancel*.
- **Titles, fields, tabs and modes are nouns:** *Starting location*, not *Where it begins*.
- **No explaining sentences in windows.** If a label needs one, fix the label. A
  setting may have one short line, only when its name can't carry the meaning. A short hint is
  fine where an interaction is otherwise hidden (hold, drag, a modifier key); take
  key names from the key table, never write them in.
- **One name per thing**, everywhere: button, title, setting, key list, message.
- **Messages** say what happened, then why if it helps: *Couldn't save world* /
  *Disk full*. No file paths, internal names or blame. Unrecoverable actions say
  so in a few words: *This can't be undone.*
- **Technical terms are right when pilots use them** (prograde, periapsis, RCS),
  and they are spelled out where space allows. No slang, no jokes. Ship systems
  may take names in the spirit of Star Trek; clear beats clever.
- **Form:** sentence case; capitals only for instrument and status labels
  (*PAUSED*, *MFD*). No full stop after a label or a single phrase. A real
  ellipsis (…) only when a button opens a further step. Units with a space (*12 km*), but *50%* and *20°*. British spelling.
