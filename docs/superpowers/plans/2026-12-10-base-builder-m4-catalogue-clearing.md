# Base Builder M4: Piece Catalogue and Earth Clearing Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The game reads a catalogue of placeable base-kit pieces (mesh, footprint, lights, category, name, body variants), a piece added to a base brings its lights and clears the city buildings and ground scatter under its footprint (restored when it goes), and only the ground that changed is rebuilt, in the core and in the Vulkan client.

**Architecture:** A script turns `Utils/BaseKit/footprints.json` and `kit_lights.json` into `Config/BaseKit/Catalogue.cfg`; a pure-text module (`basekit`) reads it, resolves body variants, places a base's kit lights (as `kitlights.py` does) and gives each object's footprint rectangle. Clearing is derived from the bases themselves: the planet keeps, per text-made base, its pieces' rectangles in an immutable snapshot that scatter and city workers read; an edit swaps the snapshot and invalidates only the cells near the changed rectangles, recording the area in a change history the Vulkan client reads to refresh only those cells.

**Tech Stack:** Python 3 (generator script), C++17 core (`Src/Orbiter`), Vulkan client (`OVP/VulkanClient`), Lua test bindings, Catch2 unit tests, headless and offscreen Vulkan scenario tests (ctest).

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md` (section 4: catalogue, placement rule "Earth cities and scatter"; section 7: body variants; section 9: run-time catalogue; anti-goals). Roadmap: `docs/superpowers/plans/2026-12-08-base-builder-roadmap.md` (M4 row; notes from M1-M3).

## Decisions taken in this plan (rulings for the ledger)

- **No `BEGIN_CLEARED` section** (the roadmap's M4 row names one). Cleared ground is computed from the bases each time (spec section 9: "computed live"), and every save already carries the bases (`BEGIN_BASES`), so a save records the clearing through its bases and can never disagree with them.
- **Who gets per-piece clearing:** every base made from text (new player bases and edited stock bases, live or from a save). Bases with the stock flag (from `Config/`, or an `EDIT` of one) keep today's clearing circle as well (footprint radius + 150 m for scatter, + 300 m for cities), so stock bases look as before and an edit never lets a city grow into one. New player bases get no circle: only their pieces' footprints plus the margin. M3's per-edit `ClearScatter (…, FootprintRadius + 150)` call is removed.
- **Margin:** nothing within 10 m of a footprint (spec: "~10 m"); scatter thins back to full density by 20 m. A city building is dropped if its centre is closer to a footprint than 10 m plus its half diagonal. City streets stay (the spec clears buildings and scatter).
- **Variants:** resolved in this order: the body's name in the catalogue's body table (the seven variant bodies map to themselves; other solar-system bodies by surface: icy moons → europa, dark icy → callisto, small dark rocky → ceres, hot rocky → mercury); else the body's procedural `SurfaceClass` (Ice → europa, Ocean → europa, Desert → mars, Rock → moon, Lava → mercury, Gas → moon); else moon.
- **Lights follow the pieces:** on every committed edit the base's `; BEGIN kitlights` block in its Vulkan lights text is made again from its objects and the catalogue, byte-for-byte as `kitlights.py` writes it; floodlights and other lines are kept.

## Global Constraints

- Vulkan only; D3D9 needs no support.
- Base frame: x south, y up, z east; `ROT` in degrees; a piece's point (x, z) rotates as `X = cos a·x − sin a·z`, `Z = sin a·x + cos a·z` (kitlights.py `place`, Mesh `ROTATE_Y`).
- `Config/BaseKit/Catalogue.cfg` is generated; it is never edited by hand (header line says so). Stock `Config/` files are never written by the game.
- Anti-goal: placing or removing a piece must not stall the frame (spec section 6 budget ~50 ms worst case).
- Scatter and city cells are made on worker threads: what they read (the cleared rectangles) is published as an immutable snapshot (`std::shared_ptr<const …>` swapped atomically), as M3's flat sets.
- New core sources go in both `Src/Orbiter/CMakeLists.txt` and `Src/Orbiter/Headless.cmake`; new test files reach the build tree through `CopyData`; `Scenarios/Tests/*.scn` are globbed into `Scenario.*` tests (others in subfolders).
- ctest serially; compare the build-tree `Orbiter.cfg` with the workspace's `Orbiter.cfg.good` after runs; Vulkan tests offscreen; one Orbiter session at a time.

## Review Focus

1. `Config/BaseKit/Catalogue.cfg` missing or malformed → the session runs, the catalogue is empty (logged once with the file and line), edits still work without kit lights. (Task 1: `MalformedRefused` unit test; Task 1 Lua `NoCatalogue` check is not possible in ctest's shared build tree, so the unit test carries it.)
2. A piece turned by a non-right angle (e.g. 30°) or scaled → its footprint rectangle and lights turn and scale with it. (Task 2 `RotatedScaledLights`, Task 3 `RotatedFootprint`.)
3. Removing a piece → exactly the buildings and scatter that were there before come back (same positions). (Task 3 `Restored`.)
4. Editing a stock base near a city → its old clearing circle stays; no building appears inside it. (Task 3 `StockCircleKept`.)
5. A planet whose cells are partly cached far from the edit → those cells are not rebuilt (no frame stall from a full rebuild). (Task 4 `OnlyNearCells`, Task 5 log check.)

---

### Task 1: The catalogue (generator, file, reader, variants, API)

**Files:**
- Create: `Utils/BaseKit/catalogue.py`, `Config/BaseKit/Catalogue.cfg` (generated, committed), `Src/Orbiter/BaseKit.h`, `Src/Orbiter/BaseKit.cpp` (pure text: no Orbiter headers), `Tests/Bases.Kit.cpp`
- Modify: `Src/Orbiter/CMakeLists.txt`, `Src/Orbiter/Headless.cmake`, `Tests/CMakeLists.txt`, `Src/Orbiter/Orbiter.{h,cpp}` (load once at startup), `Orbitersdk/include/OrbiterAPI.h`, `Src/Orbiter/OrbiterAPI.cpp`, `Src/Module/LuaScript/LuaInterpreter/Interpreter.{h,cpp}`
- Test: `Bases.Kit` (Catch2); `Scenarios/Tests/BaseKitTest.scn` + `Script/Tests/BaseKitTest.lua`

**Interfaces:**
- Produces (namespace `basekit`, `BaseKit.h`):
  - `struct Light { double x, y, z, r, g, b, size; };` (the piece's frame, as kit_lights.json)
  - `struct Piece { std::string mesh, name, category, group, variant; bool hasBox = false; double lo[3], hi[3]; std::vector<Light> lights; };` (`mesh`: file name under `Meshes/BaseKit` without `.msh`, as on disk; `category`: `launch`, `earth`, `offworld`, `floating` or `hidden`; `group`/`variant`: e.g. `hab`/`moon`, empty for single pieces)
  - `class Catalogue { public: bool Parse (const std::string &text, std::string *err = nullptr); bool Load (const std::string &path, std::string *err = nullptr); const std::vector<Piece> &Pieces () const; const Piece *Find (const std::string &mesh) const; /* case-insensitive */ std::string Resolve (const std::string &group, const std::string &body, const std::string &surfaceClass) const; /* the variant piece's mesh, "" if no such group */ };`
  - `const basekit::Catalogue &Orbiter::Kit () const` (loaded from `Config/BaseKit/Catalogue.cfg` in the Orbiter constructor; on failure: empty, one log line `BaseKit: <err>`)
  - OAPI: `int oapiBaseKitCount ()`, `bool oapiBaseKitPiece (int i, BASEKITPIECE *p)` (`struct BASEKITPIECE { const char *mesh, *name, *category, *group, *variant; bool hasBox; double lo[3], hi[3]; int nlights; };`), `const char *oapiBaseKitResolve (OBJHANDLE hPlanet, const char *group)` (the planet's name and its procedural surface class; `""` none)
  - Lua: `oapi.basekit_pieces()` → array of tables `{mesh, name, category, group, variant, box = {lo = {x,y,z}, hi = {x,y,z}} or nil, lights = n}`; `oapi.basekit_resolve(hPlanet, group)` → mesh name or nil

`Catalogue.cfg` format (one `PIECE … END` block per mesh, then the variant tables):

```
; Base-kit piece catalogue - generated by Utils/BaseKit/catalogue.py from
; footprints.json and kit_lights.json. Do not edit by hand.
PIECE office
  NAME Office
  CATEGORY earth
  BOX -12.5 0 -8 12.5 9.4 8          (lo xyz, hi xyz, the piece's frame; omitted: no footprint)
  GROUP hab moon                       (variant pieces only)
  LIGHT 2.0 3.1 -4.0  1.0 0.9 0.7  1.0 (as kit_lights.json, in its order)
END
VARIANT_BODY Ganymede callisto
VARIANT_CLASS Ice europa
VARIANT_DEFAULT moon
```

Generator rules: every key of `footprints.json` and `kit_lights.json`, matched case-insensitively and written with the mesh file's own spelling from `Meshes/BaseKit/*.msh`; a key with no mesh file is an error (script exits non-zero). Keys only in `kit_lights.json` (MLP, KLC39A, KLC39Bground, train_*) are `hidden`. `*_ground` and `*_tubes` meshes (baked per base) are not listed. Groups: `space_hab_<v>` → `hab`, `space_isru_<v>` → `isru`, `space_padberm_<v>` → `padberm`. Categories: `launch` = KLC39B, vab, assembly, assembly_small; `floating` = space_aerostat, space_aerostat_terminal; other `space_*` = `offworld`; the rest = `earth`. Display names from a table in the script (fallback: words of the file name, capitalised). The body table is the solar-system list in the decision above, written out in the script for every body under `Config/*.cfg` with a solid surface.

- [ ] **Step 1: Write the failing unit tests** (`Tests/Bases.Kit.cpp`, reads `KIT_CFG` = the source `Config/BaseKit/Catalogue.cfg` via a compile definition)

```cpp
TEST_CASE ("Catalogue lists the kit") {           // LoadsKit
	basekit::Catalogue c; std::string err;
	REQUIRE (c.Load (KIT_CFG, &err));
	const basekit::Piece *o = c.Find ("OFFICE");
	REQUIRE (o); CHECK (o->mesh == "office"); CHECK (o->category == "earth"); CHECK (o->hasBox);
	CHECK (c.Find ("space_hab_moon")->group == "hab");
	CHECK (c.Find ("MLP")->category == "hidden");
	CHECK (c.Find ("Brighton_ground") == nullptr);
}
TEST_CASE ("Variants by body, then surface class, then moon") { // Variants
	basekit::Catalogue c; REQUIRE (c.Load (KIT_CFG));
	CHECK (c.Resolve ("hab", "Mars", "") == "space_hab_mars");
	CHECK (c.Resolve ("hab", "Mars", "Ice") == "space_hab_mars");       // (the name wins)
	CHECK (c.Resolve ("isru", "Ganymede", "") == "space_isru_callisto");
	CHECK (c.Resolve ("padberm", "TRAPPIST-1f", "Ice") == "space_padberm_europa");
	CHECK (c.Resolve ("hab", "Nowhere", "Desert") == "space_hab_mars");
	CHECK (c.Resolve ("hab", "Nowhere", "") == "space_hab_moon");
	CHECK (c.Resolve ("nosuch", "Mars", "") == "");
}
TEST_CASE ("A malformed catalogue is refused with its line") { // MalformedRefused
	basekit::Catalogue c; std::string err;
	CHECK_FALSE (c.Parse ("PIECE office\n  BOX 1 2\nEND\n", &err));
	CHECK (err.find ("line 2") != std::string::npos);
	CHECK (c.Pieces ().empty ());
}
```

- [ ] **Step 2: Run to verify they fail**

Run: `cmake --build out/build/linux-x64-headless-release --target Bases.Kit`
Expected: FAIL to build (`BaseKit.h` missing).

- [ ] **Step 3: Write `Utils/BaseKit/catalogue.py` and generate `Config/BaseKit/Catalogue.cfg`**

Run: `python3 Utils/BaseKit/catalogue.py && grep -c "^PIECE" Config/BaseKit/Catalogue.cfg`
Expected: exit 0; 55 or more pieces (every key of both JSON files).

- [ ] **Step 4: Implement `basekit::Catalogue` in `BaseKit.{h,cpp}`**

`Parse` is strict (unknown keyword, wrong number count, `PIECE` without `END`: false, `err` = `"line N: …"`, nothing kept).

- [ ] **Step 5: Run the unit tests**

Run: `cmake --build out/build/linux-x64-headless-release --target Bases.Kit && ctest --test-dir out/build/linux-x64-headless-release -R '^Bases\.Kit$'`
Expected: PASS.

- [ ] **Step 6: Write the Lua test** (`BaseKitTest.scn`: a ship landed on the Moon, a ship landed on Mars; `BaseKitTest.lua`)

Checks: `Pieces`: `#oapi.basekit_pieces() >= 40`, the `office` entry has `category == "earth"`, a box, `lights > 0`; `ResolveMoon`: `oapi.basekit_resolve(hMoon, "hab") == "space_hab_moon"`; `ResolveMars`: `… (hMars, "isru") == "space_isru_mars"`; `ResolveNone`: `oapi.basekit_resolve(hMoon, "nosuch") == nil`.

- [ ] **Step 7: Run it to verify it fails** (`CopyData`, then `ctest -R '^Scenario\.BaseKitTest$'`). Expected: FAIL (`basekit_pieces` is nil).

- [ ] **Step 8: Implement the load in `Orbiter`, the OAPI calls and the Lua bindings**

`oapiBaseKitResolve`: surface class string from the planet's procedural parameters (`ProcTerrain::Class` → `Rock`, `Ocean`, `Ice`, `Desert`, `Lava`, `Gas`; no procedural relief: `""`); the returned pointer stays valid for the session (points into the catalogue).

- [ ] **Step 9: Run the Lua test**: Expected: PASS.

- [ ] **Step 10: Commit**

```bash
git add Utils/BaseKit/catalogue.py Config/BaseKit/Catalogue.cfg Src/Orbiter/BaseKit.h Src/Orbiter/BaseKit.cpp Tests/Bases.Kit.cpp Tests/CMakeLists.txt Src/Orbiter/CMakeLists.txt Src/Orbiter/Headless.cmake Src/Orbiter/Orbiter.h Src/Orbiter/Orbiter.cpp Orbitersdk/include/OrbiterAPI.h Src/Orbiter/OrbiterAPI.cpp Src/Module/LuaScript/LuaInterpreter/Interpreter.h Src/Module/LuaScript/LuaInterpreter/Interpreter.cpp Scenarios/Tests/BaseKitTest.scn Script/Tests/BaseKitTest.lua
git commit -m "Bases: the base-kit piece catalogue, body variants and its API (base builder M4)"
```

---

### Task 2: Kit lights follow the pieces

**Files:**
- Modify: `Src/Orbiter/BaseKit.{h,cpp}`, `Src/Orbiter/BaseEdit.cpp` (`Editor::Commit`), `Tests/Bases.Kit.cpp`, `Tests/CMakeLists.txt` (compile definitions `SRC_ROOT`), Lua `Interpreter.{h,cpp}`
- Test: `Bases.Kit`; `Scenarios/Tests/BaseEditLightsTest.scn` + `Script/Tests/BaseEditLightsTest.lua`

**Interfaces:**
- Consumes: `basekit::Catalogue` (Task 1); `basetext::Doc`, `basetext::Header`.
- Produces:
  - `std::string basekit::SetKitLights (const std::string &vk, const basetext::Doc &d, const Catalogue &c)` — `vk` with its `; BEGIN kitlights` … `; END kitlights` block made again from the base's `MESH` objects with `FILE BaseKit\<piece>` (in object order, each piece's lights in catalogue order; `LIGHTABS` if the base has an `Altitude` header, else `LIGHT`; numbers `%.2f`, as `kitlights.py`). No block and no lights: `vk` unchanged. `vk` empty and lights: the `kitlights.py` header line for the base's name, then the block.
  - `Editor::Commit` sets `s.vk = basekit::SetKitLights (s.vk, d, g_pOrbiter->Kit ())` for every committed edit (a stock base with `vk == ""` first reads its file text, as `Base` does).
  - Lua: `oapi.base_vklights(hBase)` → the base's Vulkan lights text (`oapiGetBaseVkLights`).

- [ ] **Step 1: Write the failing unit tests**

```cpp
TEST_CASE ("Stock bases' kit lights are made again unchanged") { // StockLightsIdentical
	// every Src/Celbody/*/Config/*/Base/*.cfg (not SPICE) whose Config/VK/Bases/<Name_>.cfg has a kitlights block:
	//   SetKitLights (fileVk, Parse (cfgText), cat) == fileVk; at least 10 bases checked
}
TEST_CASE ("A turned, scaled piece's lights turn and scale") { // RotatedScaledLights
	// a doc with MESH FILE BaseKit\office POS 100 0 50 ROT 30 SCALE 2: each LIGHT line equals
	// (100 + 2(cos30·x − sin30·z), 2y, 50 + 2(sin30·x + cos30·z)) of the catalogue light, %.2f
}
TEST_CASE ("A floating base writes LIGHTABS; a removed piece's lights go") { // FloatingAndRemoved
	// NewBase text + "Altitude = 5000" header + MESH FILE BaseKit\space_aerostat: every light line starts "LIGHTABS "
	// the same text without its MESH object, applied to the vk text above: the block is kept, with no LIGHT/LIGHTABS line
	// a doc with no kit mesh applied to vk "": returns "" (no file made for a base without kit lights)
}
```

- [ ] **Step 2: Run to verify they fail** (`SetKitLights` undefined). Expected: build FAIL.

- [ ] **Step 3: Implement `basekit::SetKitLights`.** If `StockLightsIdentical` fails for a base, compare against a fresh `python3 Utils/BaseKit/kitlights.py --root <scratch copy>`: a stale stock file is a data fix (rerun the script, commit the file), not a code change; ledger it.

- [ ] **Step 4: Run the unit tests.** Expected: PASS.

- [ ] **Step 5: Write the Lua test** (`BaseEditLightsTest`: Moon, `BaseEditCommon.lua` helpers)

Checks: `Added`: a new base, `office` added at (100, 50, rot 0): `base_vklights` has exactly `#office lights` `LIGHT` lines, the first at the catalogue light's offset from (100, 50); `Moved`: moved to (−40, 10, rot 90): the lines follow; `Removed`: removed: no `LIGHT` lines; `StockKept`: Brighton Beach after a move of one kit mesh: its `FLOODLIGHT` lines unchanged and its kitlights block changed only by that piece's lines.

- [ ] **Step 6: Run it to verify it fails.** Expected: FAIL (`Added`: 0 lines).

- [ ] **Step 7: Call `SetKitLights` in `Editor::Commit`; add the Lua binding.**

- [ ] **Step 8: Run `Scenario.BaseEdit*` and `Bases.*`.** Expected: PASS (and `Vulkan.BaseEditView`).

- [ ] **Step 9: Commit** — `"Bases: kit lights follow the pieces of an edited base (base builder M4)"`

---

### Task 3: Footprints clear the ground

**Files:**
- Create: `Src/Orbiter/GroundClearing.h`, `Src/Orbiter/GroundClearing.cpp`
- Modify: `Src/Orbiter/BaseKit.{h,cpp}`, `Src/Orbiter/Base.{h,cpp}` (`FromText`), `Src/Orbiter/Planet.{h,cpp}` (`AddBase`, `BaseGround`), `Src/Orbiter/GroundScatter.cpp` (`Clearance`), `Src/Orbiter/Cities.cpp` (`Clearance`, the building `emit`), CMake lists, `Tests/Bases.Kit.cpp`
- Test: `Bases.Kit`; `Scenarios/Tests/BaseClearTest.scn` + `Script/Tests/BaseClearTest.lua`; `Scenarios/Tests/BaseClearSaveTest.scn` + `Script/Tests/BaseClearSaveTest.lua` and `Script/Tests/BaseClearLoadTest.lua` (fixture as `BaseEditRoundtrip` in `Tests/CMakeLists.txt`)

**Interfaces:**
- Consumes: Task 1 catalogue; `basetext::Place`.
- Produces:
  - `struct basekit::Rect { double x, z, hx, hz, rotDeg; };` (base frame: centre, half extents, turn)
  - `std::vector<basekit::Rect> basekit::Footprints (const basetext::Doc &d, const Catalogue &c)` — a catalogue piece with a box: its x/z box turned and scaled about `POS`; `LPADn`: a square of half side 40·scale; `RUNWAY`: END1–END2 by `WIDTH`; `RUNWAYLIGHTS`: none (its runway has one); any other placed object: a square of half side `max(|SCALE x|, |SCALE z|)` or `MESH_REACH` (50 m).
  - `double basekit::Distance (const std::vector<Rect> &r, double x, double z)` — 0 inside, else the distance to the nearest rectangle [m].
  - `bool Base::FromText () const` (true for bases made by the text constructor)
  - `class GroundClearing` (planet-owned, `Planet::Clearing ()`): `void Set (const Base *b)` (the base's rectangles from its source text, its place and the planet's radius; replaces any earlier entry of that base), `void Remove (const Base *b)`, `double Distance (const Vector &dir) const` (planet-frame unit vector → metres to the nearest cleared footprint; any thread: reads the current immutable snapshot; bases whose bounding circle is farther than the answer so far are skipped), `bool Bounds (const Base *b, Vector &dir, double &radius) const`.
  - `const double CLEAR_MARGIN = 10.0, CLEAR_FADE = 10.0;` [m]

- [ ] **Step 1: Write the failing unit tests** (`RotatedFootprint`: office at POS 100 0 50, ROT 30, SCALE 2 → one rect, centre and half extents from the box, `rotDeg == 30`; `Distance` 0 at its centre, 10 ± 0.01 m at a point 10 m beyond its long side; `PadAndRunway`: LPAD2 SCALE 1.6 → half side 64; a 2000 m runway of width 60 → hx 1000 (along END1–END2), hz 30).

- [ ] **Step 2: Run to verify they fail.** Expected: build FAIL.

- [ ] **Step 3: Implement `Footprints` and `Distance`.** Expected after: `Bases.Kit` PASS.

- [ ] **Step 4: Write the Lua tests**

`BaseClearTest` (Earth, the Houston suburb of `CityCollisionTest`, about `lng -95.700`, `lat 29.950`; `ORBITER_NO_CITIES` unset; the test first finds a city building and a scatter object within 30 m of one point and puts the base there):
- `Cleared`: after `office` is added at (0, 0): no `oapi.city_buildings` centre within the office rectangle grown by 10 m plus the building's half diagonal, no `oapi.scatter_objects` within the rectangle grown by 10 m.
- `Far`: the buildings 150-400 m from the base's origin are the same (count and positions) as before the base was made (today's 150 m+ circle removes them: RED).
- `RotatedFootprint`: the office moved and turned 30°: the cleared ground follows (none inside the new rectangle + margin; the old place's buildings back).
- `Restored`: the office removed: buildings and scatter within 60 m equal the first count, same positions (within 0.01 m).
- `StockCircleKept`: Cape Canaveral's buildings within its footprint radius + 300 m before and after moving one of its objects 20 m: equal (0 stays 0).

`BaseClearSaveTest` / `BaseClearLoadTest`: the save carries a new base with an office over buildings; loaded, none inside the office rectangle + margin from the first frame.

- [ ] **Step 5: Run them to verify they fail.** Expected: FAIL `Cleared` (pieces clear nothing yet) and `Far` (the circle).

- [ ] **Step 6: Implement `GroundClearing` and wire it.** `Planet::AddBase` calls `Set` for `FromText` bases (at load, before scatter and cities exist). `Planet::BaseGround (old, nw)`: `Remove (old)`, `Set (nw)` if `FromText`, then clear the cells of both bounds (`ClearScatter`'s cell drop, without adding a circle — Task 4 makes it local); M3's `FootprintRadius + 150` `ClearScatter` call goes. `GroundScatter::Clearance`: the stock circles only for `Stock ()` bases; times `SmoothStep (CLEAR_MARGIN, CLEAR_MARGIN + CLEAR_FADE, clearing.Distance (dir))`. `CityMap::Clearance`: stock circles only for `Stock ()` bases; in the building `emit`, skip a building with `clearing.Distance (d0) < CLEAR_MARGIN + 0.5·hypot (w, d)`.

- [ ] **Step 7: Run the Lua tests and `Scenario.(City|Scatter)CollisionTest`, `Scenario.BaseEdit*`, `Bases.*`.** Expected: PASS.

- [ ] **Step 8: Commit** — `"Bases: a piece clears the city buildings and scatter under its footprint (base builder M4)"`

---

### Task 4: Only the cells near an edit are made again (core)

**Files:**
- Modify: `Src/Orbiter/GroundScatter.{h,cpp}`, `Src/Orbiter/Cities.{h,cpp}`, `Src/Orbiter/Planet.{h,cpp}`, `Orbitersdk/include/OrbiterAPI.h`, `Src/Orbiter/OrbiterAPI.cpp`, Lua `Interpreter.{h,cpp}`
- Test: `Script/Tests/BaseClearTest.lua` (checks added)

**Interfaces:**
- Produces:
  - `void GroundScatter::Invalidate (const Vector &p, double radius)` and `void CityMap::Invalidate (const Vector &p, double radius)` — drop only the cached cells within `radius` (cities: plus the largest block diagonal of any style, as a block belongs to the cell of its centre), record `{generation after, p, radius}` in a history of the last 64 changes, `generation++`. `Clear (p, radius)` (vessels placed) = its circle + `Invalidate`.
  - `int oapiScatterChanges (OBJHANDLE hPlanet, unsigned since, VECTOR3 *pos, double *radius, int maxAreas)` and `int oapiCityChanges (…same…)` — the areas changed after generation `since` (up to `maxAreas` written; the count returned); −1 if the history does not reach back to `since` (read everything again).
  - Lua: `oapi.scatter_changes(hPlanet, since)` and `oapi.city_changes(hPlanet, since)` → `nil` (−1) or an array of `{x, y, z, radius}`; `oapi.scatter_generation(hPlanet)`, `oapi.city_generation(hPlanet)`.
  - `int GroundScatter::CachedCells () const`, `int CityMap::CachedCells () const`; Lua `oapi.scatter_cached(hPlanet)`, `oapi.city_cached(hPlanet)` (test hooks).

- [ ] **Step 1: Write the failing checks in `BaseClearTest.lua`** — `OnlyNearCells`: with the camera's cells cached (query `scatter_objects`/`city_buildings` 2 km around first), an office added: `scatter_changes(h, g0)` has 1 area, its radius under 200 m; `scatter_cached` after is at least 80 % of before; the same for cities. `OldHistory`: `scatter_changes(h, 0)` after more than 64 changes is `nil`.

- [ ] **Step 2: Run to verify they fail.** Expected: FAIL (`scatter_changes` nil).

- [ ] **Step 3: Implement `Invalidate`, the history, the OAPI calls and Lua bindings;** `Planet::BaseGround` uses `Invalidate` with each changed base's bounds (radius = bound + `CLEAR_MARGIN + CLEAR_FADE`).

- [ ] **Step 4: Run `Scenario.BaseClear*`, `Scenario.(City|Scatter)*`, `Scenario.BaseEdit*`.** Expected: PASS.

- [ ] **Step 5: Commit** — `"Ground: only the scatter and city cells near a change are made again (base builder M4)"`

---

### Task 5: The Vulkan client refreshes only the changed cells

**Files:**
- Modify: `OVP/VulkanClient/ScatterField.{h,cpp}`, `OVP/VulkanClient/CityField.{h,cpp}`
- Create: `Tests/Vulkan/BaseClearView.cmake`, `Scenarios/Tests/Vulkan/BaseClearView.scn`, `Script/Tests/BaseClearView.lua`
- Modify: `Tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `oapiScatterChanges`, `oapiCityChanges` (Task 4).
- Produces: on a generation change, the client asks for the changes since its generation; `-1` → everything dropped (as today); else only its cached cells within each area are dropped (`oapiScatterCells` / `oapiCityCells` per area list them) and, for cities, the instance set rebuilt from the kept cells. Log lines: `VulkanClient: scatter refreshed N of M cells` and `VulkanClient: city refreshed N of M cells`.

- [ ] **Step 1: Write the failing test** — `BaseClearView.lua` (Earth, Houston suburb, camera 300 m off looking at the site; settle 120 frames; save a frame; make the base with an office over buildings; 60 frames; save a frame; remove it; 60 frames; save a frame; exit). `BaseClearView.cmake` (as `BaseEditView.cmake`, offscreen, no validation layer) passes when the log has `scatter refreshed` and `city refreshed` lines whose N is under half their M, and the session exits cleanly.

- [ ] **Step 2: Run to verify it fails.** Expected: FAIL (no `refreshed` lines).

- [ ] **Step 3: Implement the partial refresh in `ScatterField` and `CityField`.**

- [ ] **Step 4: Run `Vulkan.BaseClearView` and `Vulkan.BaseEditView`; look at the three frames** (buildings and trees gone under the office and its margin, back after; no holes). Record the edit frames' times from the log (`frame N ms` lines if present, else wall time between the saved frames) in the ledger against the ~50 ms budget. Expected: PASS.

- [ ] **Step 5: Commit** — `"Vulkan: only the scatter and city cells near a change are refreshed (base builder M4)"`

---

### Milestone end

- [ ] Full serial `ctest`; build-tree `Orbiter.cfg` matches `Orbiter.cfg.good`.
- [ ] Whole-branch review (Opus), one fix pass, roadmap: M4 row marked landed, "Notes for later milestones (from M4)" (catalogue API for M5's panel, `oapiBaseKitResolve`, clearing rules, change-history API, deferred minors).
- [ ] Push `base-builder/m4`; ask the user before merging into `main`.
