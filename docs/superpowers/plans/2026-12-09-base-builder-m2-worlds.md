# Base builder M2: Worlds — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Named, continuing games: a world folder holds its saves (autosaves
and quicksaves) and a snapshot of every Creator ship design its saves use;
the launcher has a Worlds page to continue, load, start, rename and delete
worlds.

**Architecture:** A pure file-system core (`WorldStore`: folders, world.cfg,
save names and rotation, `BEGIN_WORLD`; `ShipDefs`: design hashing, snapshot
copies, `BEGIN_SHIPDEFS`) with Catch2 tests. Orbiter's session knows it is in
a world from the path of the save it loaded (`Worlds/<W>/Saves/*.scn`), maps
each Creator class to its snapshot (`generic_vessel::DefPath` looks there
first) before the vessels are read, and writes world saves through the
existing `SaveScenario`. The launcher page drives the core; the fresh start
reuses the scenario builder's data.

**Tech Stack:** C++17 (`std::filesystem`), Catch2, Lua scenario tests,
launcher input scripts (`ORBITER_VK_TEST_INPUT`).

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md`
(sections 1, 2, 5 "Creator ship changed or deleted"). Roadmap:
`docs/superpowers/plans/2026-12-08-base-builder-roadmap.md` (M2).

## Global Constraints

- Vulkan only; D3D9 needs no support. No Windows launchpad UI (Linux ImGui launchpad only).
- "Ordinary scenarios (outside a world) never read or write these sections" (`BEGIN_WORLD`, `BEGIN_SHIPDEFS`).
- "Edits that silently change the stock `Config/` files, or that leak from one world into another or into ordinary scenarios" are an anti-goal.
- "Saves that stop working when a Creator ship is edited or deleted later without a clear message" are an anti-goal: "If a snapshot is missing or unreadable, the save loads without that vessel and shows a message listing what was skipped (never a crash, never a silent drop)."
- Autosave "every N minutes (setting, default 5) and on exit/return to the launcher"; "must not hitch".
- Stock vessel classes are not copied (only classes defined by `vessel.def`).
- Run `ctest` serially; full serial suite only at the milestone's end. New core sources go in BOTH `Src/Orbiter/CMakeLists.txt` and `Src/Orbiter/Headless.cmake`.
- Never `git checkout` files with uncommitted edits.

## Decisions (mine, for the spec's "left to the builder")

- Layout: `Worlds/<Name>/world.cfg`, `Saves/start.scn` (save 0, never rotated), `Saves/autosave-NNNN.scn` (keep the newest 5), `Saves/quick-NNNN.scn` (never deleted), each with an optional `<stem>.jpg` thumbnail; `ShipDefs/<Class>@<hash16>/`.
- The worlds root is `Worlds` (relative to the Orbiter folder); `ORBITER_WORLDS_DIR` overrides it (tests: `TestWorlds`). It must stay relative: meshes beside a definition are named relative to `Meshes/`.
- A session is a world session when the loaded file is `<root>/<W>/Saves/<x>.scn` and `<root>/<W>/world.cfg` exists. `BEGIN_WORLD` is written into every world save (name, kind, real time) for the launcher's list, never needed to load.
- Numbering: max existing number + 1 (gaps never reused, nothing overwritten).
- Hash: FNV-1a 64 over the sorted relative paths and bytes of every file in the class folder except `flights/` and `hangar.cfg` (Creator's own working state); 16 lowercase hex digits. The snapshot copies the same file set.
- Thumbnails: written on quicksave and on the exit autosave (`clbkSaveSurfaceToImage`), not on timed autosaves (no readback hitch).
- In a world session the exit save goes to the world (an autosave), and `Scenarios/(Current state)` is not written (it would carry world sections into an ordinary scenario).
- Autosave interval: `WorldAutosaveMin` in Orbiter.cfg (double, default 5, 0 = off), a row on the Settings page; `ORBITER_WORLD_AUTOSAVE_MIN` overrides it (tests).

## Review Focus

1. World names: empty, only spaces, `/ \ :`, `.`/`..`, over 64 characters, or the same as an existing world ignoring case → refused with a reason, nothing created or renamed.
2. The only ship's snapshot is missing → the save still loads (no crash), the message lists it; with no ship left the session ends back at the launcher with the message, not a crash.
3. A world started from a scenario whose ships use a Creator class: the first save snapshots it, so editing `Vessels/<Class>/` afterwards does not change that save.
4. A save that cannot be written (folder read-only or deleted) → an error notification, the session goes on.
5. Numbering after deletions or a restart: autosave and quicksave numbers continue from the highest present; rotation removes only the oldest autosaves, never `start.scn` or quicksaves.

---

### Task 1: WorldStore core

**Files:**
- Create: `Src/Orbiter/WorldStore.h`, `Src/Orbiter/WorldStore.cpp`
- Create: `Tests/Worlds.Store.cpp`
- Modify: `Tests/CMakeLists.txt` (target `Worlds.Store` from `WorldStore.cpp` only, like `Bases.Doc`)

**Interfaces:**
- Produces (namespace `worlds`, no Orbiter headers):
  - `struct SaveInfo { std::string path, stem, kind; int number; std::time_t when; };` (`kind`: `"start"`, `"autosave"`, `"quick"`; `when` from the file's mtime)
  - `struct WorldInfo { std::string name, dir, created, start, lastPlayed; };`
  - `std::string Root();` (`ORBITER_WORLDS_DIR` or `"Worlds"`)
  - `bool ValidName(const std::string &name, const std::string &root, std::string &err, const std::string &except = "");` (trims; `except`: the world being renamed)
  - `bool Create(const std::string &root, const std::string &name, const std::string &start, const std::string &startText, WorldInfo &out, std::string &err);` (writes world.cfg, `Saves/start.scn` = startText)
  - `std::vector<WorldInfo> List(const std::string &root);` (newest LastPlayed first)
  - `bool Rename(const std::string &root, const std::string &from, const std::string &to, std::string &err);`
  - `bool Remove(const std::string &root, const std::string &name, std::string &err);`
  - `std::vector<SaveInfo> Saves(const std::string &worldDir);` (newest first by mtime, then number)
  - `std::string NextSavePath(const std::string &worldDir, const std::string &kind);` (absolute `.../Saves/<kind>-NNNN.scn`)
  - `int RotateAutosaves(const std::string &worldDir, int keep = 5);` (returns files removed; removes their `.jpg` too)
  - `std::string WorldOfSave(const std::string &scnPath);` (world dir or "")
  - `void Touch(const std::string &worldDir);` (LastPlayed = now)
  - `void WriteWorldSection(std::ostream&, const std::string &name, const std::string &kind, std::time_t when);`
  - `bool ReadWorldSection(std::istream&, std::string &name, std::string &kind, std::time_t &when);`

- [ ] **Step 1: Write the failing tests** in `Tests/Worlds.Store.cpp` (each case in its own temp root under `std::filesystem::temp_directory_path()`):
  - `NamesRefused`: `""`, `"  "`, `"a/b"`, `"a\\b"`, `"a:b"`, `"."`, `".."`, 65 × `"x"` → false with non-empty err; `"Moon Base 1"` → true; after `Create(root,"Alpha",...)`, `ValidName("alpha")` → false, `ValidName("alpha", root, err, "Alpha")` → true.
  - `CreateListRenameRemove`: Create "Alpha" with startText `"BEGIN_ENVIRONMENT\nEND_ENVIRONMENT\n"` → `world.cfg` has `Name = Alpha`, `Saves/start.scn` equals the text; List size 1; Rename to "Beta" → folder `Beta` exists, `Alpha` gone, List()[0].name == "Beta"; Rename to an existing name fails and changes nothing; Remove → List empty.
  - `Numbering`: empty world → `NextSavePath(w,"autosave")` ends `Saves/autosave-0001.scn`; with `autosave-0001`, `autosave-0007` present → `autosave-0008`; `quick` independent of autosave.
  - `Rotation`: autosaves 1..7 (+ `autosave-0002.jpg`), `start.scn`, `quick-0001.scn` → `RotateAutosaves(w,5)` == 2; 1 and 2 (and the jpg) gone, 3..7, start and quick kept.
  - `SavesNewestFirst`: three saves with mtimes set 10 s apart → order newest first; kinds and numbers parsed (`start` number 0).
  - `WorldOfSave`: `<root>/Alpha/Saves/quick-0001.scn` → `<root>/Alpha`; a path in `Scenarios/` → ""; a Saves folder without world.cfg → "".
  - `WorldSectionRoundTrip`: write ("Alpha", "quick", 1765300000) → read back equal; text contains `BEGIN_WORLD` and `END_WORLD`; a stream without the section → false.

- [ ] **Step 2: Run** `cmake --build out/build/linux-x64-headless-release --target Worlds.Store` — Expected: FAIL to compile (no `WorldStore.h`).

- [ ] **Step 3: Implement `WorldStore.{h,cpp}`.** world.cfg lines `Name = `, `Created = ` (UTC `YYYY-MM-DD HH:MM`), `Start = ` (scenario path or `fresh`), `LastPlayed = `. Section format:
  ```
  BEGIN_WORLD
    NAME Alpha
    KIND quick
    SAVED 1765300000
  END_WORLD
  ```

- [ ] **Step 4: Run** `ctest --test-dir out/build/linux-x64-headless-release -R Worlds.Store --output-on-failure` — Expected: PASS.

- [ ] **Step 5: Commit** `Worlds: WorldStore - world folders, save names and rotation, BEGIN_WORLD (base builder M2)`.

### Task 2: Ship design snapshots

**Files:**
- Create: `Src/Orbiter/ShipDefs.h`, `Src/Orbiter/ShipDefs.cpp`
- Create: `Tests/Worlds.ShipDefs.cpp`; Modify `Tests/CMakeLists.txt`
- Modify: `Src/Orbiter/GenericVessel.cpp` (`DefPath`), its header where `DefPath` is declared

**Interfaces:**
- Produces (namespace `shipdefs`, no Orbiter headers):
  - `std::string HashDir(const std::string &classDir);` ("" if no `vessel.def`)
  - `bool Snapshot(const std::string &worldDir, const std::string &cls, const std::string &classDir, std::string &hash, std::string &err);` (copies into `ShipDefs/<cls>@<hash>/` unless present; atomic: copy to `.tmp-<hash>` then rename)
  - `std::string SnapshotDir(const std::string &worldDir, const std::string &cls, const std::string &hash);` (relative to the Orbiter folder when worldDir is)
  - `struct Entry { std::string cls, hash; };`
  - `void WriteSection(std::ostream&, const std::vector<Entry>&);` (nothing if empty)
  - `bool ReadSection(std::istream&, std::vector<Entry>&);` (false: no section)
- Produces (namespace `generic_vessel`): `void SetClassOverride(const std::string &cls, const std::string &defPath);`, `void ClearClassOverrides();`, `bool HasClassOverride(const std::string &cls, std::string *defPath = nullptr);` — `DefPath(cls)` returns the override first.

- [ ] **Step 1: Write the failing tests** (`Worlds.ShipDefs`, temp folders):
  - `HashIgnoresWorkingState`: a class folder with `vessel.def`, `gen/a.msh`, `flights/1/log.txt`, `hangar.cfg` → hash is 16 hex; changing `flights/…` or `hangar.cfg` keeps it; changing `gen/a.msh` changes it; no `vessel.def` → "".
  - `SnapshotCopiesOnce`: Snapshot → `ShipDefs/Cls@<hash>/vessel.def` and `gen/a.msh` exist, `flights` and `hangar.cfg` absent; a second Snapshot with the same content returns the same hash and leaves the folder's mtime; after editing `vessel.def`, a second snapshot folder appears and the first is unchanged.
  - `SectionRoundTrip`: two entries written and read back equal; `CLASS` names with spaces kept (`  SHIP My Ship 0123456789abcdef`: the hash is the last word); empty list writes nothing.

- [ ] **Step 2: Run** the target build — Expected: FAIL to compile.

- [ ] **Step 3: Implement `ShipDefs.{h,cpp}` and the override map in `GenericVessel.cpp`.** Section:
  ```
  BEGIN_SHIPDEFS
    SHIP <Class> <hash>
  END_SHIPDEFS
  ```

- [ ] **Step 4: Run** `ctest -R "Worlds.ShipDefs|Worlds.Store"` — Expected: PASS.

- [ ] **Step 5: Commit** `Worlds: Creator ship design snapshots and BEGIN_SHIPDEFS (base builder M2)`.

### Task 3: World sessions (load, save, autosave, quicksave, menu)

**Files:**
- Create: `Src/Orbiter/WorldSession.h`, `Src/Orbiter/WorldSession.cpp` (the session's world state; Orbiter owns one)
- Modify: `Src/Orbiter/Orbiter.{h,cpp}` (session start before InitState; `SaveScenario`; `Quicksave`; `LatestQuicksave`; `CloseSession`; frame-loop autosave tick), `Src/Orbiter/Psys.{h,cpp}` (`InitState` skips listed classes), `Src/Orbiter/Config.{h,cpp}` (`WorldAutosaveMin`), `Src/Orbiter/SettingsUI.cpp` (the row), `Src/Orbiter/DlgFlightMenu.cpp` (labels: "Restart from loaded save" / "Load latest quicksave" in a world)
- Modify: `Src/Module/LuaScript/LuaInterpreter/Interpreter.{h,cpp}` — Lua `oapi.world_dir()` ("" outside a world), `oapi.world_skipped()` (names of the ships left out) and `oapi.world_save(kind)` (`"quick"`/`"autosave"`; returns the path or nil)
- Test: `Tests/Worlds/WTest/` (template world: world.cfg, `Saves/start.scn` with a `TestVessels` Creator ship landed at Brighton Beach pad 1 and a DG; `ShipDefs/` with an older snapshot used by `Saves/quick-0001.scn`), `Script/Tests/WorldSessionTest.lua`, `Script/Tests/WorldSnapshotTest.lua`, `Script/Tests/WorldMissingDefTest.lua`, `Tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 `worlds::*`, Task 2 `shipdefs::*`, `generic_vessel::SetClassOverride`.
- Produces: `class WorldSession { bool Begin(const char *scnPath); /* reads BEGIN_SHIPDEFS, sets overrides, fills Skipped() */ const std::set<std::string> &SkippedClasses() const; void ReportSkipped(const std::vector<std::string> &vessels); bool Active() const; const std::string &Dir() const; std::string Name() const; void WriteSections(std::ostream&, const std::vector<std::string> &classesInUse, const std::string &kind); /* BEGIN_WORLD + BEGIN_SHIPDEFS, snapshotting classes without an override */ std::string Save(const std::string &kind); /* path or "" */ void Tick(double realDt); void End(); }` and `Orbiter::World()`.

- [ ] **Step 1: Write the failing scenario tests.** Fixture `WorldFixture`: `cmake -E rm -rf TestWorlds` then `copy_directory Tests/Worlds TestWorlds` (FIXTURES_SETUP), each test below `FIXTURES_REQUIRED WorldFixture`, env `ORBITER_WORLDS_DIR=TestWorlds;ORBITER_VESSEL_PATH=TestVessels;ORBITER_WORLD_AUTOSAVE_MIN=0.01`, run as `--scenariox=${ORBITER_BINARY_ROOT_DIR}/TestWorlds/WTest/Saves/start.scn` with the script given by a `Script` line in the save. Checks:
  - `WorldSessionTest.lua`: `InWorld` (`oapi.world_dir()` ends `TestWorlds/WTest`); `QuickInWorld` (`oapi.world_save("quick")` → `Saves/quick-0002.scn`, the file has `BEGIN_WORLD`, `KIND quick`, `BEGIN_SHIPDEFS`, `SHIP <cls> <hash>` and `ShipDefs/<cls>@<hash>/vessel.def` exists); `AutosaveRotates` (run ~10 s of real time at 0.01 min → exactly 5 `autosave-*.scn` present, numbered on); `NoWorldInPlainSave` (a plain-scenario run of the same start text via `Scenarios/Tests/WorldPlainTest.scn` writes no `BEGIN_WORLD`/`BEGIN_SHIPDEFS` on quicksave).
  - `WorldSnapshotTest.lua` (loads `quick-0001.scn`): `UsesSnapshot` — the Creator ship's size equals the snapshot's (the template's snapshot `size` differs from `TestVessels`' current one).
  - `WorldMissingDefTest.lua` (loads `Saves/quick-0003.scn` naming a hash with no folder): `SkippedListed` — the DG is present, the Creator ship is not, and `oapi.world_skipped()` returns `{"<its name>"}`.
  - `WorldSessionTest.lua` also: `SaveFailsCleanly` — with `Saves/` renamed away (`os.rename`), `oapi.world_save("quick")` returns nil and the session goes on; renamed back after.
  - `Scenario.WorldNoShipLeft` (loads `Saves/quick-0004.scn`: only the Creator ship, hash missing): PASS_REGULAR_EXPRESSION `World: no ship left`, the process exits normally.
  Exit autosave: `Scenario.WorldExitSave` runs the session to its end (`--maxframes`) and a follow-up test (FIXTURES_REQUIRED) checks with `cmake -P` that `autosave-*.scn` newest exists and `Scenarios/(Current state).scn` mtime is unchanged.
- [ ] **Step 2: Run** `ctest -R "Scenario.World(Session|Snapshot|MissingDef|ExitSave|NoShipLeft)"` — Expected: FAIL (no `oapi.world_dir`).
- [ ] **Step 3: Implement.** Order in `Orbiter::CreateRenderWindow`: `world.Begin(ScnPath(scenario))` before `worldBases.Begin`; `g_psys->InitState(path, world.SkippedClasses(), skippedNames)` skips each block of a skipped class to its `END`; then `world.ReportSkipped(...)` (one notification "Ships left out of this save: …" + log). `SaveScenario` writes `world.WriteSections` right after `pState->Write` when `world.Active()`. `Quicksave` in a world → `world.Save("quick")` + thumbnail. Tick from the frame loop with real seconds (not while paused? — runs while paused too: real time). `CloseSession`: in a world `world.Save("autosave")` + thumbnail instead of `CurrentState`, then `world.End()` (clears overrides). `LatestQuicksave` in a world → newest `quick` path. A vessel count of zero after skips → `LOGOUT_ERR` + notification and the session ends to the launcher (`bPlatformClose = true`) instead of `SetFocusObject(null)`.
- [ ] **Step 4: Run** the four tests and `Scenario.WorldBases*`, `Bases.Doc` — Expected: PASS.
- [ ] **Step 5: Commit** `Worlds: world sessions - snapshots used on load, world saves, autosave and quicksave into the world (base builder M2)`.

### Task 4: Launcher Worlds page

**Files:**
- Create: `Src/Platform/posix/WorldsPage.h`, `Src/Platform/posix/WorldsPage.cpp`
- Modify: `Src/Platform/posix/LaunchpadPosix.{h,cpp}` (page `WORLDS` first in the header's order; `ORBITER_LAUNCHPAD_TAB=6`), `Src/Platform/posix/ScenarioBuilder.{h,cpp}` (`Result DrawWorldStart(float x, float y, float w, float h)`: system, date, body, base, pad, class of ship 0 only; `std::string Text() const` already exists), the posix CMake source list
- Test: `Tests/Launchpad/Worlds.input`, `Tests/CMakeLists.txt` (`Launchpad.Worlds`, env `ORBITER_WORLDS_DIR=TestWorlds2`, fixture clean)

**Interfaces:**
- Consumes: Task 1 (`List`, `Create`, `Rename`, `Remove`, `Saves`, `ValidName`, `ReadWorldSection`).
- Produces: `class WorldsPage { enum Result { NONE, LAUNCH }; Result Draw(float x, float y, float w, float h); const std::string &Launch() const; /* absolute save path */ }`. UI anchors: `worlds.new`, `worlds.new.name`, `worlds.new.scenario`, `worlds.new.fresh`, `worlds.new.create`, `worlds.item.<Name>`, `worlds.continue`, `worlds.save.<stem>`, `worlds.load`, `worlds.rename`, `worlds.rename.name`, `worlds.rename.ok`, `worlds.delete`, `worlds.delete.confirm`.

- [ ] **Step 1: Write the failing input script** `Tests/Launchpad/Worlds.input`: new world "Input World" from scenario `Delta-glider/Brighton Beach` → `waitfor @worlds.item.Input World`; `lua check` that `TestWorlds2/Input World/Saves/start.scn` exists; Continue → in session `lua check (oapi.world_dir():find("Input World"))`; quicksave key; end session → back on Worlds page, `@worlds.save.quick-0001` listed; rename to "Renamed World" (`TestWorlds2/Renamed World/world.cfg` has `Name = Renamed World`); try to rename a second world to "renamed world" → error text shown (`@worlds.rename.error`); delete with confirm → folder gone. A fresh start: name "Fresh", Moon, Brighton Beach, pad 1, class `DeltaGlider`, date 2026-01-01 → launches; `lua check` the focus ship is landed at Brighton Beach.
- [ ] **Step 2: Run** `ctest -R Launchpad.Worlds` — Expected: FAIL (no `@worlds.new`).
- [ ] **Step 3: Implement** the page (mission-control theme from `UiTheme.h`, list left, details and saves right with time, kind and thumbnail; delete asks in a modal). Launching passes the absolute save path through `selScenario` (`ScnPath` takes absolute paths as they are); `AddRecent` skips absolute paths.
- [ ] **Step 4: Run** `ctest -R "Launchpad\.(Worlds|Builder|Cycle)"` — Expected: PASS.
- [ ] **Step 5: Commit** `Worlds: the launcher's Worlds page - continue, load, new from a scenario or a fresh start, rename, delete (base builder M2)`.

### Task 5: Close M2

- [ ] **Step 1:** Full serial ctest (check `Orbiter.cfg` first) — Expected: all pass.
- [ ] **Step 2:** Roadmap M2 row: landed + commits; notes for M3/M6 (`WorldSession::Save` is the hook for "spawning a Creator ship copies its design"). Memory `base-builder.md`: M2 state and traps.
- [ ] **Step 3: Commit** `Docs: base builder M2 landed`.
