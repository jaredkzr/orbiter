# Base Builder M3: Live Base Edits Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** While a session runs, create, rename and delete bases and add, move and remove their objects (kit meshes, pads, runways), with everything that depends on the base (levelling, ground, collision, nav, landed ships, saves, the Vulkan base and terrain) brought up to date without a restart.

**Architecture:** Text first. An edit changes the base's BASE-V2.0 text (`basetext::Doc`), a new `Base` is made from it and swapped into the planet at a frame boundary (`Planet::ReplaceBase`), and each dependant is rebuilt for that base only. Readers on other threads (terrain workers) see per-base levelling through published snapshots (RCU), and the old `Base` is freed a few frames later, after the client has dropped it. The `BaseEdit` OAPI calls (and Lua bindings) validate at once and queue; the queue is applied once per frame.

**Tech Stack:** C++17 core (`Src/Orbiter`), Vulkan client (`OVP/VulkanClient`), Lua test bindings, Catch2 unit tests, headless/VK scenario tests (ctest).

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md` (section 3, 6, 9; anti-goals). Roadmap: `docs/superpowers/plans/2026-12-08-base-builder-roadmap.md` (M3 row; notes from M1 and M2). Survey of the code this touches: `.superpowers/notes/m3-survey.md`.

## Global Constraints

- Saved data uses only existing BASE-V2.0 keywords ("a world base could be copied into `Config/` by hand and work as a stock base").
- Base frame: x south, y up, z east; heading by rotation (as the base files).
- Anti-goals: no ship inside buildings, under the ground or off its pad after any edit or load; edits never change `Config/` files nor leak into another world or into ordinary scenarios beyond what the session's own save carries; placing a piece must not stall the frame (budget ~50 ms worst case, spec section 6).
- Collision hulls of edited bases are keyed by content and rebuilt in the background; the old hulls stay in use until then (spec section 9).
- New core sources go in both `Src/Orbiter/CMakeLists.txt` and `Src/Orbiter/Headless.cmake`. New `Script/Tests`/`Scenarios/Tests` files reach the build tree through the `CopyData` target; `Scenarios/Tests/*.scn` are globbed as scenario tests.
- ctest serially; check the build-tree `Orbiter.cfg` against the workspace's `Orbiter.cfg.good` after runs; Vulkan tests offscreen.

## Review Focus

1. An edit that removes or moves a pad a ship is on (or has booked), or deletes such a base → refused with the reason, the base unchanged.
2. Deleting a base a vessel is tuned to (VTOL/ILS/VOR), has as its HUD landing target, or the camera/map has selected → no crash; receivers lose the signal, the camera goes back to the focus.
3. Several edits queued in one frame, or an edit to a base deleted earlier in the same queue → applied in order; the later ones refused cleanly with a message.
4. A ship landed near (not on a pad of) a base whose levelling changes → resting on the new ground, not buried or floating.
5. Editing a stock base in a session → the save carries it as `EDIT` (a new base as `NEW`, a deleted stock base as `REMOVE`); a different scenario loaded afterwards shows the stock base.

---

### Task 1: Base text model (`basetext`)

**Files:**
- Create: `Src/Orbiter/BaseText.h`, `Src/Orbiter/BaseText.cpp` (pure text, no Orbiter headers)
- Modify: `Src/Orbiter/CMakeLists.txt`, `Src/Orbiter/Headless.cmake`, `Tests/CMakeLists.txt`
- Test: `Tests/Bases.Text.cpp` (Catch2, `Bases.Text`)

**Interfaces:**
- Produces (namespace `basetext`):
  - `struct Object { std::string keyword; std::vector<std::string> lines; };` (lines between the keyword and its `END`, as written)
  - `struct Doc { std::vector<std::string> head; std::vector<Object> objects; std::vector<std::string> tail; };` (head: up to and incl. `BEGIN_OBJECTLIST`; tail: from `END_OBJECTLIST`)
  - `bool Parse (const std::string &text, Doc &out, std::string *err = nullptr);` `std::string Write (const Doc &d);`
  - `std::string Header (const Doc &d, const std::string &key);` `void SetHeader (Doc &d, const std::string &key, const std::string &value);` (`Name`, `Location`, `Size`)
  - `bool Place (const Object &o, double &x, double &z, double &rotDeg);` `void SetPlace (Object &o, double x, double z, double rotDeg);` — POS/ROT objects directly; RUNWAY/RUNWAYLIGHTS through their END1/END2 (place = midpoint, rot = heading of END1→END2), moved as a rigid pair
  - `enum class PadSize { Small, Medium, Large };`
  - `Object MakeMesh (const std::string &file, double x, double z, double rotDeg);` (`FILE`, `POS x 0 z`, `ROT`, `OWNMATERIAL`)
  - `Object MakePad (PadSize s, double x, double z, double rotDeg);` (`LPAD2`, `TEX Lpad02`, `SCALE` 0.6 / 1.0 / 1.6)
  - `Object MakeRunway (double x, double z, double headingDeg, double length, double width);` `Object MakeRunwayLights (same);`
  - `std::string NewBase (const std::string &name, double lngDeg, double latDeg);` (BASE-V2.0, `MapObjectsToSphere = TRUE`, empty list)
  - `double Footprint (const Doc &d);` (largest object extent from the origin, for `Size`)

- [ ] **Step 1: Write the failing tests** — `RoundTrip` (Brighton's text, `Src/Celbody/Moon/Config/Moon/Base/Brighton.cfg`, parsed and written back is byte-identical); `AddMoveRemove` (add a pad, move it to (50, -20, 90°), remove object 0: `Write` then `Parse` again gives the same objects; untouched objects' lines unchanged); `RunwayRigid` (a runway 2000 × 50 at (0,0) heading 30° moved to (100, 0, 120°): END1/END2 2000 m apart, midpoint (100, 0), heading 120°); `Header` (Name/Location set and read); `NewBase` parses with zero objects.
- [ ] **Step 2:** `ctest -R Bases.Text` — Expected: FAIL (does not compile).
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `ctest -R "Bases\.(Text|Doc)"` — Expected: PASS.
- [ ] **Step 5: Commit** `Bases: the base text model - objects added, moved and removed (base builder M3)`.

### Task 2: The edit queue, the base swap and its dependants (no terrain yet)

**Files:**
- Create: `Src/Orbiter/BaseEdit.h`, `Src/Orbiter/BaseEdit.cpp`
- Modify: `Src/Orbiter/Planet.{h,cpp}` (`ReplaceBase`, base generation, VOR registration moved out of `Base::Load`, `nnav` resync in `AddBase`), `Src/Orbiter/Base.{h,cpp}` (`Revision`, no VOR side effect at construction), `Src/Orbiter/Orbiter.{h,cpp}` (editor member; apply after `KillVessels` in the frame; graveyard), `Src/Orbiter/Vessel.cpp`/`Vesselbase.cpp` (repoint `proxybase`/`landtgt`; nav `dbidx` reset), `Src/Orbiter/VesselCollision.{h,cpp}` (`ForgetBase`), `Src/Orbiter/Camera.cpp` (target), map selections (`MfdMap.cpp`, `VectorMap.h`), `Orbitersdk/include/OrbiterAPI.h`, `Src/Orbiter/OrbiterAPI.cpp`, Lua `Interpreter.{h,cpp}`
- Test: `Scenarios/Tests/BaseEditTest.scn` + `Script/Tests/BaseEditTest.lua`; `Scenarios/Tests/BaseEditRefuseTest.scn` + `Script/Tests/BaseEditRefuseTest.lua`

**Interfaces:**
- Consumes: Task 1 (`basetext`).
- Produces:
  - OAPI (all return `bool`, `err` a reason when false; `index`: the object's place in the list): `oapiBaseCreate (OBJHANDLE hPlanet, const char *name, double lng, double lat, char *err, int errlen)`, `oapiBaseDelete (hPlanet, name, ...)`, `oapiBaseRename (hPlanet, name, newName, ...)`, `oapiBaseAddMesh (hPlanet, base, file, x, z, rot, int *index, ...)`, `oapiBaseAddPad (hPlanet, base, int size /*0,1,2*/, x, z, rot, int *index, ...)`, `oapiBaseAddRunway (hPlanet, base, x, z, heading, length, width, bool lights, int *index, ...)`, `oapiBaseMoveObject (hPlanet, base, int index, x, z, rot, ...)`, `oapiBaseRemoveObject (hPlanet, base, int index, ...)`; `int oapiBaseEditPending ()`. Angles in radians at the OAPI, degrees in base text.
  - Lua: `oapi.base_create(hplanet, name, lng, lat)`, `base_delete`, `base_rename`, `base_add_mesh`, `base_add_pad(hplanet, base, "small"|"medium"|"large", x, z, rot)`, `base_add_runway`, `base_move_object`, `base_remove_object` → `ok|index, err`; `oapi.base_objects(hplanet, base)` → `{ {kind=, x=, z=, rot=}, ... }` (from the pending text).
  - `uint32_t Base::Revision () const;` `uint32_t Planet::BaseGeneration () const;` `oapiGetBaseRevision (OBJHANDLE)`, `oapiGetBaseGeneration (OBJHANDLE hPlanet)` (Task 6 polls them).
  - `bool Planet::ReplaceBase (Base *old, Base *nw);` (same slot; `nw` null removes)
  - `baseedit::Editor` with `void Apply ();` called once a frame; `void OnApplied (std::function<void (Planet*, const std::string &name, const Base *old, const Base *nw)>)` hook list (Tasks 3–5 register theirs).
- Rules: calls validate against the base's pending text and queue; `Apply` re-checks (a ship may have landed since) and refuses with a notification. Pads with status ≠ 0 must map to a pad of the new base at the same place (≤ 1 m) and reach, else the edit is refused; vessels' pad numbers follow the mapping (`OccupyPad (v, newPad, true)`). Handles change on every edit: bases are named. Stock bases cannot be renamed. Old bases go to a graveyard freed 3 frames later.

- [ ] **Step 1: Write the failing tests** — `BaseEditTest.lua` (Moon): create "Edit Outpost" near Brighton Beach; next frame the base exists (`oapi.get_basebyname`); add a medium pad and a mesh (`BaseKit\\...` an existing kit mesh); pad count 1; move the mesh, `base_objects` reports the new place; rename to "Edit Outpost 2"; land a test ship on its pad (`defset_status` with `base`/`port`, as `BasePadsTest.lua`); add a second pad: the ship still on pad 0 and landed; tune the ship's NAV1 to the pad's VTOL frequency, delete the base → refused (a ship on a pad); move the ship off, delete → base gone, NAV1 has no signal, no crash after 10 frames; the frame that applied an edit took < 50 ms (`oapi.get_systime` across it). `BaseEditRefuseTest.lua`: three edits queued in one frame apply in order; an edit to a base deleted earlier in the queue is refused; moving or removing an occupied pad is refused and the base text unchanged; renaming a stock base refused; an unknown mesh refused.
- [ ] **Step 2:** `ctest -R "Scenario.BaseEdit(Test|RefuseTest)"` — Expected: FAIL (Lua functions missing).
- [ ] **Step 3:** Implement the API, queue, `ReplaceBase`, graveyard, VOR registration in `Planet::AddBase`/`ReplaceBase` (not `Base::Load`), nav cleanup (`MSG_KILLNAVSENDER` for each old Nav, every vessel's `dbidx = -1`), `proxybase`/`landtgt`/camera/map fixes, `VesselCollider::ForgetBase`.
- [ ] **Step 4:** `ctest -R "Scenario\.(BaseEdit|BaseText|BasePads|WorldBases)"` — Expected: PASS.
- [ ] **Step 5: Commit** `Bases: live base edits - the edit queue, the base swap, ships, nav and the API (base builder M3)`.

### Task 3: Levelling, decks and the ground under ships

**Files:**
- Modify: `Src/Orbiter/TerrainDetail.{h,cpp}` (flats as published per-base snapshots: `struct FlatSet { uint64_t serial; std::vector<Flat> flats; std::vector<const Base*> owner; }` behind `std::atomic<const FlatSet*>`; entry points load it once; `FlatsNear` cache keyed by the set's serial; `MakeFlat (const Base*, ElevationManager &raw)` from `InitBases`' body; retired sets freed in the destructor), `Src/Orbiter/elevmgr.{h,cpp}` (decks and dry land tagged with their base; `RemoveOwner (const void*)`, published as the flats), `BaseEdit.cpp` (hook: flats rebuilt for the new base before its `Setup`; landed ships within the changed area set down again with `InitLanded`)
- Test: `Scenarios/Tests/BaseEditLevelTest.scn` + `Script/Tests/BaseEditLevelTest.lua`

**Interfaces:**
- Consumes: Task 2 hook.
- Produces: `void TerrainDetail::RebuildBase (const Base *old, const Base *nw);` (either may be null), `void ElevationManager::RemoveOwner (const void *owner);`, `struct TerrainEdit { double lng, lat, radius; };` and `uint32_t Planet::TerrainEditGeneration () const; std::vector<TerrainEdit> Planet::TerrainEditsSince (uint32_t gen) const;` + `oapiGetTerrainEditGeneration (hPlanet)`, `oapiGetTerrainEdits (hPlanet, uint32_t since, …)` (Task 6). Region = union of the old and new flats' `max (reach, r1, bare1)`. `bare` (the ground filter) is not made after the session starts: a base edited to ask for bare earth gets none until the next load (ruling).

- [ ] **Step 1: Write the failing test** — on the Moon at a sloping site (the test picks one where `oapi.surface_elevation` differs by > 2 m across 100 m): create a base, add a large pad; after the edit `surface_elevation` at the pad centre and at 0.5 × its reach agree to 0.05 m (levelled), 5 km away it is unchanged; a ship landed 150 m from the pad before the edit is still landed and its altitude above the ground < 0.5 m after; delete the base: the ground at the pad returns to the data (within 0.05 m of the value before the base).
- [ ] **Step 2:** `ctest -R Scenario.BaseEditLevelTest` — Expected: FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `ctest -R "Scenario\.(BaseEdit|Contact|BasePads|Float)"` — Expected: PASS.
- [ ] **Step 5: Commit** `Bases: levelling, decks and the ground rebuilt for an edited base (base builder M3)`.

### Task 4: Collision hulls per part, built in the background

**Files:**
- Modify: `Src/Orbiter/Base.{h,cpp}` (`CollisionHulls`: one `collision::TriangleHulls` call per object, cached by the object's own triangles' hash; the new base takes the old one's hulls as its interim set until its own are ready; `~Base` does not wait on the future: it is handed to a detached holder), `Src/Orbiter/CollisionHull.cpp` (cache key per part), `BaseEdit.cpp` (hook)
- Test: `Scenarios/Tests/BaseEditRoofTest.scn` + `Script/Tests/BaseEditRoofTest.lua`

**Interfaces:**
- Consumes: Task 2 hook.
- Produces: `void Base::AdoptInterimHulls (const Base &old);` `bool Base::HullsReady () const;` + Lua `oapi.base_hulls_ready(hbase)` for tests.

- [ ] **Step 1: Write the failing test** — add a `BLOCK`-free kit building (a hangar mesh) to a new base; wait for `base_hulls_ready`; place a ship 30 m above its roof, let it fall: it rests on the roof (altitude above the base ground ≈ roof height ± 0.5 m) and is not inside; move the building 200 m: while new hulls build the old ones are used (no frame without hulls), after ready the ship (now over open ground) rests on the ground. A second edit that leaves the building alone re-uses its cached hull (log: one part decomposed, not all).
- [ ] **Step 2:** `ctest -R Scenario.BaseEditRoofTest` — Expected: FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `ctest -R "Scenario\.(BaseEdit|Contact|BaseCollision)|Collision"` — Expected: PASS.
- [ ] **Step 5: Commit** `Bases: collision hulls per part, kept by content and rebuilt in the background (base builder M3)`.

### Task 5: Edits carried by saves

**Files:**
- Modify: `Src/Orbiter/WorldBases.{h,cpp}` (`void Record (Planet*, const std::string &name, const Base *nw, bool stock);` → `NEW` / `EDIT` / `REMOVE` entries kept current; a new base deleted drops its entry; an edit of a base a `NEW` entry made updates that entry), `BaseEdit.cpp` (hook), `Base.{h,cpp}` (`bool Stock () const` — made from `Config/`)
- Test: `Scenarios/Tests/BaseEditSaveTest.scn` + `.lua` (writes `Scenarios/Tests/BaseEditRoundtrip.scn` in the build tree), `Scenarios/Tests/BaseEditLoadTest.scn` registered like `WorldBasesLoadTest` (fixture)

**Interfaces:**
- Consumes: Task 2 hook; M1 `WorldBases`.

- [ ] **Step 1: Write the failing tests** — Save: create a base on the Moon, add a pad and a mesh, land a ship on the pad; edit Brighton Beach (remove one object); delete Olympus (Mars); save. Load: the base is there with its two objects, the ship on its pad and landed (altitude < 0.5 m), Brighton Beach has one object fewer, Olympus is gone. A third test loads an ordinary scenario afterwards in the same fixture chain: Brighton Beach has its stock object count.
- [ ] **Step 2:** `ctest -R "Scenario.BaseEdit(Save|Load)"` — Expected: FAIL.
- [ ] **Step 3:** Implement.
- [ ] **Step 4:** `ctest -R "Scenario\.(BaseEdit|WorldBases|World)"` — Expected: PASS.
- [ ] **Step 5: Commit** `Bases: live edits carried by saves (base builder M3)`.

### Task 6: The Vulkan client follows: base objects and terrain

**Files:**
- Modify: `OVP/VulkanClient/VObjects.cpp` (`VPlanet::UpdateBases`: drops a VBase whose base is gone or whose revision changed, makes it again; keyed by handle and revision), `OVP/VulkanClient/PlanetSurface.{h,cpp}` (`void InvalidateArea (double lng, double lat, double radius);` sets `meshElevLvl = -1; meshJob = 0` on nodes meeting the cap; polled from `oapiGetTerrainEditGeneration` in its update)
- Test: `Tests/Vulkan/BaseEdit*.cmake` driving `Scenarios/Tests/Vulkan/BaseEditView.scn` + `Script/Tests/BaseEditView.lua` offscreen (screenshots before and after an edit on the Moon), checked by log lines (`VBase rebuilt <name>`, `terrain: <n> tiles remeshed`) and by eye

**Interfaces:**
- Consumes: Task 2 (`oapiGetBaseRevision`, `oapiGetBaseGeneration`), Task 3 (`oapiGetTerrainEdits`).

- [ ] **Step 1: Write the failing test** — VK offscreen: look at a new base from 200 m, add a large pad and a hangar, screenshot; move the hangar, screenshot; log has the rebuild and remesh lines after each edit; frame time of the edit frame < 50 ms with rendering; no Vulkan validation errors.
- [ ] **Step 2:** run it — Expected: FAIL (no rebuild lines; the base not shown).
- [ ] **Step 3:** Implement. Look at the screenshots: pad and hangar where placed, no terrain holes or seams at the levelling blend.
- [ ] **Step 4:** the VK test and `ctest -R "Vulkan\.|Launchpad"` — Expected: PASS.
- [ ] **Step 5: Commit** `Vulkan: edited bases and their terrain rebuilt in the client (base builder M3)`.

### Task 7: Close M3

- [ ] **Step 1:** Full serial ctest (check `Orbiter.cfg` first) — Expected: all pass.
- [ ] **Step 2:** Roadmap M3 row landed + notes for M4/M5 (the OAPI calls the builder UI uses; handle changes on edit; refused-edit messages). Memory `base-builder.md`: M3 state and traps.
- [ ] **Step 3: Commit** `Docs: base builder M3 landed`.
