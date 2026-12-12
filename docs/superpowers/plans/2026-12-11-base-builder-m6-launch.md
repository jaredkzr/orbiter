# Base builder M6: launch dialog and orbit spawn — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** In a running session, a player puts a new ship on a free pad, at a runway's end, or into an orbit, and a world whose last ship is lost opens that dialog instead of ending.

**Architecture:**
- **Pure maths and rules:** `Src/Orbiter/Launch.{h,cpp}` (namespace `launch`): orbit state from the request, a runway start, the fit and occupancy verdicts, unique names. It is unit tested.
- **Creating ships:** `Src/Orbiter/LaunchSpawn.{h,cpp}` makes the vessels through `VESSELSTATUS2`, the same path scenarios use:
  - on a pad: `status 1` with `base` and `port`;
  - at a runway end: `status 1` at its threshold;
  - into an orbit: `status 0` with `rpos`/`rvel`.

  The new ship takes the focus. A class's size is measured on a vessel that is constructed but not yet inserted.
- **The dialog:** `Src/Orbiter/DlgLaunch.{h,cpp}`. It opens from the Esc flight menu, from the map dialog's selected base, and by itself when the last ship is lost.
- **Last ship lost:** `Orbiter::KillVessels` keeps the last focusable vessel alive while no other ship exists.

**Tech Stack:** C++17 core (Orbiter), ImGui dialogs (`ImGuiDialog`), Catch2 unit tests, Lua scenario tests (`Script/Tests/*.lua`), Vulkan-client input tests (`Tests/Input/*.input`).

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md` (section 5 "Launching", section 2 last-ship rule, section 6 tests); roadmap `docs/superpowers/plans/2026-12-08-base-builder-roadmap.md` (M6 row, notes from M2-M5).

## Global Constraints

- Vulkan only; ctest serially; Vulkan/input checks offscreen; the full serial suite at the milestone's end only.
- "choose base, then a free pad or runway end, then a ship: any vessel class (from `Config/Vessels`) or any Creator ship (`Vessels/<Class>/`, with its default propellant)". The ship is created landed on that pad or at the runway threshold, and the camera focuses on it.
- "Refused (with the reason) if the pad is occupied or the ship is bigger than the pad."
- "Into orbit: a body, then altitude (or apoapsis/periapsis), inclination and longitude of the ascending node, then a Creator ship … It is created on that orbit at the current time."
- "If the last ship is destroyed or deleted, the launch dialog opens (the session keeps the wreck/camera until a new ship exists)."
- "Spawning a Creator ship copies its current design into the world's `ShipDefs/` if that version is not there yet" (M2: `WorldSession::WriteSections` snapshots a Creator class without an override at the next save).
- Anti-goal: "A world that loads with ships inside buildings, under the ground, or off their pads."

## Review Focus

1. **A pad that looks free but has a ship on it.** The ship landed off-centre, or the pad status went stale after an M3/M5 edit. The launch must still be refused: the check covers landed vessels within the pad's half-width, not only `LpadSpec::status`. (Task 2 `occupied_by_ship`.)
2. **A staged Creator ship (`Tests/Stacks/StackRocket`) launched on a pad.** Its members must be made and set down with it, not left in the ground, and measuring its size must leave no stray vessels. (Task 2 `stack_pad`.)
3. **A Creator class the session already flies under an older design.** The new ship uses the session's design (`generic_vessel` class override), so a save stays one design per class. (Task 2 ruling; `WorldSession` unchanged.)
4. **The last ship destroyed (Damage on) or deleted.** The session goes on, the dialog opens once, and launching a new ship moves the focus. A deleted last ship is removed only after the new one has the focus. (Task 3.)
5. **Orbit requests that cannot fly.** A periapsis under the surface, or an apoapsis below the periapsis, is refused with the reason. Retrograde inclinations (over 90°) work. (Task 1 unit tests, Task 2 `orbit_refused`.)

---

### Task 1: The launch model (pure)

**Files:**
- Create: `Src/Orbiter/Launch.h`, `Src/Orbiter/Launch.cpp` (add to `Src/Orbiter/CMakeLists.txt` and `Src/Orbiter/Headless.cmake`)
- Test: `Tests/Launch.Model.cpp` (target `Launch.Model` in `Tests/CMakeLists.txt`, like `Builder.Model`: the sources plus `Vecmat.cpp`)

**Interfaces:**
- Produces (namespace `launch`):
  - `struct OrbitRequest { bool apPe = false; double altKm = 300, apKm = 0, peKm = 0, incDeg = 0, lanDeg = 0; };`
  - `bool OrbitState (double mu, double R, const OrbitRequest &q, Vector &pos, Vector &vel, std::string &err)`
    - Frame: the body's non-rotating equatorial frame, Orbiter's convention (y to the north pole; the equatorial plane is x-z; the ascending node at longitude `lanDeg` measured from +x towards +z).
    - The ship starts at periapsis, with the argument of periapsis 0.
    - Refused (`err`): a periapsis at or under the surface ("periapsis under the surface"), an apoapsis below the periapsis ("apoapsis below periapsis"), an altitude ≤ 0.
  - `void RunwayStart (double lng1, double lat1, double lng2, double lat2, double R, double inset, double &lng, double &lat, double &hdg)`: the point `inset` metres from end 1 towards end 2, and the heading [rad] from end 1 to end 2.
  - `const double PAD_HALF = 40.0;` and `bool Fits (double shipSize, double padScale)`: `shipSize <= PAD_HALF * padScale`.
  - `std::string UniqueName (const std::string &cls, const std::function<bool (const std::string&)> &taken)`: the last path part of the class plus `-1`, `-2`, … (the first one not taken).

- [ ] **Step 1: Write the failing tests** in `Tests/Launch.Model.cpp`.
  - `[OrbitCircular]`: the Moon (`mu` 4.9048695e12, `R` 1737.4e3), altitude 100 km, inclination 0. Expect:
    - `|pos| = R + 100 km`;
    - `|vel| = sqrt(mu/|pos|)` (to 1e-6 relative);
    - `pos.y == 0`, `vel.y == 0`.
  - `[OrbitApPe]`: Ap 500, Pe 100 km. Expect `|pos| = R + 100e3`, and `|vel|` the vis-viva speed at periapsis for `a = R + 300e3`.
  - `[OrbitInclined]`: inclination 51.6°, LAN 40°. Expect:
    - the angular momentum `h = pos × vel` normalised has `acos(h.y) == 51.6°` (in Orbiter's left-handed frame `h` = crossp as `Vecmat`'s `crossp`; the test asserts whichever sign makes a prograde equatorial orbit give `h.y > 0`, checked on the inclination 0 case);
    - the node direction `(−h.z, 0, h.x)` normalised is at 40° from +x towards +z.
  - `[OrbitRetrograde]`: inclination 120° gives `acos(h.y) == 120°`.
  - `[OrbitRefused]`: Pe −10 km → false, `err` "periapsis under the surface"; Ap 100, Pe 200 → false "apoapsis below periapsis".
  - `[RunwayStart]`: end 1 at (0, 0), end 2 at 0.001 rad east, R 1e6, inset 100 m. Expect `lat == 0`, `lng == 100/1e6`, `hdg == π/2` (east).
  - `[Fits]`: `Fits (17.5, 1.0)` is true; `Fits (17.5, 0.4)` is false.
  - `[UniqueName]`: "Vessels/DeltaGlider" with "DeltaGlider-1" taken gives "DeltaGlider-2".
- [ ] **Step 2: Run** `cmake --build out/build/linux-x64-headless-release --target Launch.Model`. Expected: FAIL (no `Launch.h`).
- [ ] **Step 3: Implement** `Launch.{h,cpp}`.
  - For the orbit: the perifocal state at periapsis (`r = a(1−e)`, `v = sqrt(mu(1+e)/r)` along the track), rotated by the argument of periapsis 0, then the inclination about the node line, then the LAN about +y.
- [ ] **Step 4: Run** `Launch.Model`. Expected: PASS.
- [ ] **Step 5: Commit** "Launch: orbit state, runway starts, pad fit and ship names (base builder M6)".

### Task 2: Creating ships (core, OAPI, Lua)

**Files:**
- Create: `Src/Orbiter/LaunchSpawn.h`, `Src/Orbiter/LaunchSpawn.cpp` (both CMake lists)
- Modify: `Orbitersdk/include/OrbiterAPI.h`, `Src/Orbiter/OrbiterAPI.cpp` (OAPI), `Src/Module/LuaScript/LuaInterpreter/Interpreter.cpp` (+ its header's declarations), `Tests/CMakeLists.txt`
- Test: `Scenarios/Tests/LaunchTest.scn` + `Script/Tests/LaunchTest.lua` (DG landed at Brighton Beach pad 1, the Moon). Save/load pair: `Scenarios/Tests/LaunchSaveTest.scn` + `Script/Tests/LaunchSaveTest.lua` writes `Scenarios/Tests/LaunchRoundtrip.scn`; `Script/Tests/LaunchLoadTest.lua` loads it (registered like `Scenario.BaseEditLoadTest`, fixture `LaunchRoundtrip`).

**Interfaces:**
- Consumes: Task 1 (all of it).
- Produces (namespace `launch`):
  - `struct Result { Vessel *v = nullptr; std::string err; };`
  - `Result OnPad (Planet *pl, const std::string &base, int pad, const std::string &cls, const std::string &name);` (pad 0-based)
  - `Result OnRunway (Planet *pl, const std::string &base, int rwy, int end, const std::string &cls, const std::string &name);` (end 0 or 1)
  - `Result ToOrbit (Planet *pl, const OrbitRequest &q, const std::string &cls, const std::string &name);`
  - `double ClassSize (const std::string &cls);` A vessel is constructed free-flying and not inserted; its `Size ()` is read, then it is deleted. The result is cached per class for the session, cleared by `launch::Forget ()` at session end.
  - Each call focuses the new ship (`g_pOrbiter->SetFocusObject`, the camera on it in the player's current external/cockpit choice). An empty name becomes `UniqueName`.
  - OAPI:
    - `OBJHANDLE oapiLaunchOnPad (OBJHANDLE hPlanet, const char *base, int pad, const char *cls, const char *name, char *err, int errlen)`
    - `oapiLaunchOnRunway (…, int rwy, int end, …)`
    - `oapiLaunchToOrbit (OBJHANDLE hPlanet, double altOrApKm, double peKm /* <0: circular at altOrApKm */, double incDeg, double lanDeg, const char *cls, const char *name, char *err, int errlen)`
  - Lua:
    - `oapi.launch_pad (hP, base, pad1based, cls[, name])`
    - `oapi.launch_runway (hP, base, rwy1based, end1or2, cls[, name])`
    - `oapi.launch_orbit (hP, {alt=|ap=,pe=, inc=, lan=}, cls[, name])`

    Each returns the handle, or nil plus the error.
- Refusals (exact `err` text):
  - "no vessel class <cls>"
  - "no base <base>"
  - "no pad <N>"
  - "pad <N> is taken by <ship>" (a `LpadSpec` status ≠ 0, or a landed vessel within `PAD_HALF*scale` of the pad's centre)
  - "<cls> is too big for pad <N> (<size> m, the pad <half> m)"
  - "no runway <N>"
  - "the runway end is taken by <ship>" (a landed vessel within 60 m of the start)
  - the `OrbitState` errors
  - "<body> has no surface" (pad/runway on a body without one)
- The runway start's inset: `60 m + ClassSize`.

- [ ] **Step 1: Write the failing Lua tests.** Each is a `T.check` in `LaunchTest.lua` (the `BaseEditCommon.lua` pattern; passes on "LaunchTest: passed").
  - `pad`: `oapi.launch_pad (M, "Brighton Beach", 2, "DeltaGlider")` returns a handle. Then:
    - after `B.settle ()`, its `get_status (1)` has `status 1` and `base` Brighton Beach;
    - `oapi.get_basepadequpos` pad 2 is within 5 m of its position;
    - it is the focus (`vessel.get_focushandle () == h`);
    - its name is "DeltaGlider-1".
  - `pad_taken`: the same pad again → nil, "pad 2 is taken by DeltaGlider-1".
  - `occupied_by_ship`: the scenario's DG (status on pad 1) moved by `B.land_at` to 15 m from pad 3's centre without the base knowing. Launching on pad 3 → refused, "taken by GL-01".
  - `too_big`: a class bigger than a 40 m pad (`ProjectAlpha_ISS`, Size > 40) → nil, the error starts "ProjectAlpha_ISS is too big for pad".
  - `runway`: Brighton Beach has no runway, so this uses a base made by `oapi.base_create` with `basetext` runway text through `oapi.base_set_objects` (a 2000 m runway at 0 0, heading 90). Launch on its runway 1 end 1. Expect:
    - landed;
    - heading within 1° of the runway's direction from end 1 to end 2;
    - 60 m + its size from end 1 (±5 m).
  - `orbit`: `oapi.launch_orbit (M, {ap=500, pe=100, inc=51.6, lan=40}, "DeltaGlider")`. The equatorial elements (`v:get_elements` with frame `"equ"`, or `get_elementsex`) give:
    - `a` within 100 m of `R + 300 km`;
    - `e` within 1e-4 of the request's;
    - `i` within 0.01° of 51.6;
    - LAN within 0.01° of 40.
  - `orbit_refused`: `{ap=100, pe=-50}` → nil, "periapsis under the surface".
  - `stack_pad`: `"StackRocket"` (the test stack, copied into the build tree by `CopyData` as the stack tests do) on pad 4. Expect:
    - its members exist (`oapi.get_objhandle ("<name>-s1")`), each landed or docked;
    - none has a negative altitude;
    - no extra vessels besides the ship and its members (`oapi.get_vesselcount ()` before/after).
  - `LaunchSaveTest.lua`: launch on pad 2, settle, save as `Tests/LaunchRoundtrip`. `LaunchLoadTest.lua`: the launched ship is landed on Brighton Beach pad 2 (`get_status (1)`), within 5 m of the pad centre, altitude within 1 m of the save's.
- [ ] **Step 2: Run** `ctest -R '^Scenario\.Launch'`. Expected: FAIL (`oapi.launch_pad` is nil).
- [ ] **Step 3: Implement** `LaunchSpawn.{h,cpp}`, then the OAPI and Lua bindings. Creator classes are created through the same `oapiCreateVesselEx` path as stock ones (the class override already set by `WorldSession` applies).
- [ ] **Step 4: Run** `Scenario.LaunchTest`, `Scenario.LaunchSaveTest`, `Scenario.LaunchLoadTest`, `Launch.Model`, the stack tests (`ctest -R Stack`), `Scenario.BaseEditLoadTest`. Expected: PASS.
- [ ] **Step 5: Commit** "Launch: ships on pads, runway ends and orbits at run time (base builder M6)".

### Task 3: The last ship lost

**Files:**
- Modify: `Src/Orbiter/Orbiter.{h,cpp}` (`KillVessels`, a `lastShipLost` flag, the destroyed-focus check in the frame loop)
- Test: `Scenarios/Tests/LaunchLastShipTest.scn` + `Script/Tests/LaunchLastShipTest.lua`

**Interfaces:**
- Consumes: Task 2 `launch::OnPad`.
- Produces:
  - `bool Orbiter::LastShipLost () const`. It is true while the focus vessel is pending deletion with no other focusable vessel, or destroyed with no intact focusable vessel. It is cleared when the focus moves to an intact vessel.
  - `void Orbiter::OpenLaunch (const Base *preset = nullptr)`. Task 4 makes it open the dialog; here it only sets `launchRequested`.
  - Lua `oapi.launch_state ()` returns `{ lost = bool, requested = bool }`. Task 4 adds `open`.
- `KillVessels`: when the focus is to be deleted and no other focusable vessel exists, that vessel is kept (still `KillPending`, skipped this frame), `OpenLaunch ()` is called once, and the function returns true. Once another vessel has the focus, the kill goes ahead.
- A focus vessel that becomes `Destroyed ()` with no other intact, focusable vessel calls `OpenLaunch ()` once per loss.

- [ ] **Step 1: Write the failing test.**
  - `deleted`: `oapi.del_vessel` on the only vessel, then 10 frames. Expect:
    - the session is running (the script goes on);
    - `launch_state ().lost` and `.requested` are true;
    - the vessel still exists.
  - `relaunch`: `oapi.launch_pad (M, "Brighton Beach", 2, "DeltaGlider")`, then 5 frames. Expect:
    - the focus is the new ship;
    - the old one is gone (`oapi.get_objhandle (old name)` is nil);
    - `lost` is false.
  - `destroyed`: the new ship destroyed by Lua (`v:destroy` if bound, else a crash by a high-speed `B.land_at`; record which in the ledger), then 10 frames. Expect `requested` true again, and the wreck kept as the focus.
- [ ] **Step 2: Run** `ctest -R '^Scenario\.LaunchLastShipTest$'`. Expected: FAIL (the session ends at the delete, so the test times out or never writes "passed").
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** it, plus `Scenario.Damage*` and the vessel-deletion tests (`ctest -R 'Delete|Damage|Debris'`). Expected: PASS.
- [ ] **Step 5: Commit** "Launch: a world's last ship lost keeps the session and asks for a new one (base builder M6)".

### Task 4: The launch dialog

**Files:**
- Create: `Src/Orbiter/DlgLaunch.h`, `Src/Orbiter/DlgLaunch.cpp` (both CMake lists)
- Modify:
  - `Src/Orbiter/Orbiter.cpp` (`OpenLaunch` opens it; the frame loop opens it while `launchRequested`)
  - `Src/Orbiter/DlgFlightMenu.cpp` (a "Launch a ship" row)
  - `Src/Orbiter/DlgMap.cpp` (a rocket button beside Info: "Launch from this base", enabled for a selected base)
  - `Src/Orbiter/DlgKeyHelp.cpp` (none: there is no key)
- Test: `Tests/Input/LaunchDialog.input` + `.scn` (the DG on Brighton Beach pad 1); `Tests/Input/LaunchLost.input` + `.scn`

**Interfaces:**
- Consumes: Tasks 1-3.
- Produces: `class DlgLaunch: public ImGuiDialog`.
  - **Mode tabs:** "On a base" and "Into orbit" (anchors `launch.mode.base`, `launch.mode.orbit`).
  - **Base mode:**
    - Body combo (bodies with a surface and bases; the focus's body first).
    - Base list, nearest the focus first (rows `launch.base<N>`).
    - Site list: "Pad N — free / taken by X / too small" and "Runway N, end A / B" (rows `launch.site<N>`).
  - **Orbit mode:**
    - Body combo (any planet or moon).
    - "Altitude" or "Apoapsis/Periapsis" toggle.
    - Inputs `launch.alt`, `launch.ap`, `launch.pe`, `launch.inc`, `launch.lan` [km, deg].
  - **Ship:**
    - A filter text field (`launch.filter`) and a class list (rows `launch.class<N>`). Data-defined classes are listed by title; staged members are not listed (the same rules as `ScenarioBuilder`'s list: factor its class enumeration into a shared `Src/Orbiter/VesselClasses.{h,cpp}` used by both, or call it if it is already reachable from the core).
    - Name field (`launch.name`, empty: automatic).
  - **Launch button** (`launch.go`). A refusal shows `err` in red under it. On success the dialog closes.
  - `DlgLaunch::Preset (const Base *b)` selects the base's body and the base itself.
  - Lua `oapi.launch_state ()` gains `open`.

- [ ] **Step 1: Write the failing input tests.**
  - `LaunchDialog.input`:
    - The Esc menu's "Launch a ship" opens it (`open`).
    - Pick Brighton Beach, then pad 1. The row reads "taken by GL-01", and Launch is refused: `launch_state` error text in the log.
    - Pad 3 with DeltaGlider: launched; the focus is the new ship on pad 3.
    - Orbit tab: Moon, altitude 100, inclination 90, DeltaGlider. Launched in orbit (the elements check as in Task 2).
    - The map dialog: select Brighton Beach, then the rocket button. The dialog opens with Brighton Beach chosen.
  - `LaunchLost.input`:
    - Lua deletes the only ship. The dialog opens by itself.
    - Launching on pad 2 gives the new focus, and the old ship is gone.
- [ ] **Step 2: Run** `ctest -R '^Input\.Launch'`. Expected: FAIL (no anchors).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `Input.Launch*`, `Input.BuilderOpen`, `Input.MapView`, `Scenario.Launch*`, and the launchpad scenario-builder tests (`ctest -R 'ScenarioBuilder|Worlds'`, if the class list was factored out). Look at one screenshot of the dialog over the Moon. Expected: PASS; the dialog is readable.
- [ ] **Step 5: Commit** "Launch: the launch dialog from the menu, the map and a lost last ship (base builder M6)".

### Milestone end

- [ ] Full serial `ctest`; the build-tree `Orbiter.cfg` matches `Orbiter.cfg.good`.
- [ ] Playtest: from Brighton Beach, launch a DG on a free pad, then one at a new base's runway end (built with the builder), one into a 100 km orbit, and delete the last ship. Findings fixed or ledgered.
- [ ] Whole-branch review (Opus), one fix pass; roadmap M6 row landed and "Notes for later milestones (from M6)".
- [ ] Push `base-builder/m6`; no merge into `main`.
