# Base builder M8 — Ground patches and roads Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A player's ground base gets a levelled, drawn ground patch under every kit piece (concrete on Earth, compacted regolith tinted to the local ground elsewhere), and a road piece laid like a runway (centre, heading, length, width), graded along its length and drawn procedurally (asphalt with markings on Earth, a regolith track elsewhere).

**Architecture:**
- Pure parts, unit-tested:
  - `BaseText`: the `ROAD` object, and the `GroundPatch` header in new bases.
  - `BaseKit`: roads' footprints, the patch areas (each kit piece's box grown by the margin), and the clusters that share a level.
  - `Builder`: roads may overlap pads, runways and roads, but not pieces.
- The core (`Base`, `Baseobj`):
  - A base with `GroundPatch > 0` (ground bases only) derives a level grade for each patch area, plus one `PatchSet` object that exports the patches' mesh.
  - A `ROAD` object grades its strip, like a runway does, and exports its strip.
  - Both are flagged for the client (`MESHGRP_PATCH`, `MESHGRP_ROAD`) and described by `oapiGetBaseGroundMarks`.
- The Vulkan client: a third ground-mark kind in `mesh.frag` (`mark.glsl`) shades patches and roads by surface, and discards them where a pad, runway or (for a patch) road lies.
- The builder: a "Road" catalogue item with length and width; the ghost shows a piece's patch outline.

**Tech Stack:** C++17 core (`Src/Orbiter`), Catch2 unit tests, Lua scenario tests, scripted input tests and a frame check (Vulkan offscreen, Python/Pillow as `Vulkan.FloatingDeckView`), GLSL.

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md`, section 7 ("Ground patch", "Road piece"), section 3 ("Player bases have no baked `_ground` apron mesh"), and the user decision "Terrain: level each footprint with a smooth blend at the edge".

## Global Constraints

- **Spec section 7, verbatim:**
  - "Each footprint gets a procedural patch drawn on the levelled ground (concrete on Earth, compacted regolith off-world; material by body), a margin beyond the footprint, blended at the edge."
  - "Road piece: laid like a runway (start, end, width), drawn procedurally on the levelled ground, levelled along its length (graded area). Joins pads and buildings visually."
- **Ground bases only:** a floating base has no terrain to patch (roadmap M7 note).
- **Saved data:** existing BASE-V2.0 keywords where they exist (spec section 3).
  - New keywords: the header `GroundPatch = <margin m>` and the object `ROAD` (`END1 x z`, `END2 x z`, `WIDTH w`, optional `SURFACE asphalt|concrete|regolith`).
  - A base copied into `Config/` behaves the same, since the header drives it, not how the base was made.
- **Values (my calls; ledger them):**
  - `PATCH_MARGIN` 5 m.
  - Road width 4–20 m (default 8), length 20–500 m (default 100).
  - A road's grade adds 2 m shoulders and no overruns.
  - Patch clusters' grade groups are numbered from 1000.
- **Material by body:** Earth: concrete patches, asphalt roads. Every other body: regolith (the same split as `Lpad::Surface`).
- **Project rules:**
  - Vulkan only.
  - Serial `ctest` only.
  - Focused tests per task; the full suite at milestone end.
  - Never `git checkout` dirty files.
  - Compare the build-tree `Orbiter.cfg` after test runs.

## Review Focus

1. **A piece moved, removed or undone.**
   - Its patch and levelling follow at once: a new `Base` is made from text on every edit.
   - No stale patch is left behind.
   - Test: Task 2 `patch_follows_move`.
2. **Patch, pad and road overlap.**
   - A pad's markings show through no patch or road.
   - A road shows over a patch.
   - Overlapping patches show no z-fighting.
   - Test: Task 3 frame check (a road across a patch, a pad next to a piece).
3. **Stock bases and old player bases.**
   - Without the `GroundPatch` header nothing changes: the same grades and no `PatchSet`.
   - An edited Brighton Beach keeps its apron and gets no patches.
   - Test: Task 2 `stock_unchanged`.
4. **A road on a slope.**
   - Level across its width, following the ground along it.
   - A ship rests on it and can roll along it.
   - Test: Task 2 `road_level_across`, `ship_on_road`.
5. **A piece's mesh on its levelled ground.**
   - The mesh's height comes from the levelled ground, not the raw data: the new flats must be in place when the new base's objects take their heights.
   - Test: Task 2 `piece_on_level`.

---

### Task 1: Roads and patch areas in the pure parts

**Files:**
- Modify: `Src/Orbiter/BaseText.{h,cpp}`, `Src/Orbiter/BaseKit.{h,cpp}`, `Src/Orbiter/Builder.{h,cpp}`
- Test: `Tests/Bases.Text.cpp`, `Tests/Builder.Model.cpp` (and the BaseKit unit test file that covers `Footprints`)

**Interfaces:**
- Produces (basetext):
  - `Object MakeRoad (double x, double z, double headingDeg, double length, double width)`: `ROAD` with `END1`, `END2`, `WIDTH`.
  - `Place` / `SetPlace` treat `ROAD` as a rigid whole, like `RUNWAY`.
  - `Footprint` counts a road's half length.
  - `const double PATCH_MARGIN = 5.0`.
  - `NewBase` writes `GroundPatch = 5`; `NewFloatingBase` does not.
  - `double GroundPatch (const Doc &d)`: the header's margin, or 0.
- Produces (basekit):
  - `Footprints` includes a road's strip.
  - `std::vector<Rect> PatchAreas (const basetext::Doc &d, const Catalogue &c, double margin, std::vector<int> *group = nullptr)`:
    - one Rect per kit `MESH` piece with a box (not aerostats), grown by margin on each side;
    - `group`: a cluster number from 1 per set of overlapping areas;
    - empty for a floating base.
- Produces (builder): `Rules` allows a road's footprint to overlap a pad, a runway or another road, both ways; road against kit piece stays BAD.

- [ ] **Step 1: Write the failing tests.**
  - `road_text`: MakeRoad parse/write round trip; `Place` gives the midpoint and heading; `SetPlace` moves both ends.
  - `new_base_patch`: `GroundPatch (Parse (NewBase (...)))` = 5; a floating base gives 0.
  - `road_footprint`: one Rect, `hx`/`hz` = half width / half length (whichever axis the runway uses).
  - `patch_areas`: a hangar at 30° gives one Rect with its box + 5 m each side. Two pieces 6 m apart give group {1, 1}; 30 m apart give {1, 2}. An aerostat on a floating base gives none.
  - `road_overlaps`: a road over a pad gives OK, a pad over a road OK, a road over a hangar BAD "overlaps ...".
- [ ] **Step 2: Run** `ctest -R 'Bases.Text|Builder.Model|BaseKit'`. Expected: FAIL (the functions are missing).
- [ ] **Step 3: Implement** as in the Interfaces block. For `PatchAreas`, reuse `FootprintOf` and grow `hx`/`hz`.
- [ ] **Step 4: Run** the same. Expected: PASS.
- [ ] **Step 5: Commit** "Bases: roads and ground patch areas in base text (base builder M8)".

### Task 2: Patches and roads in the core

**Files:**
- Modify: `Src/Orbiter/Base.{h,cpp}`, `Src/Orbiter/Baseobj.{h,cpp}`, `Orbitersdk/include/OrbiterAPI.h`, `Src/Orbiter/OrbiterAPI.cpp`, `Src/Module/LuaScript/LuaInterpreter/Interpreter.{h,cpp}`
- Test: `Scenarios/Tests/GroundPatchTest.scn` + `Script/Tests/GroundPatchTest.lua` (a Moon base on sloped ground; checks by name)

**Interfaces:**
- Consumes: Task 1's `PatchAreas`, `GroundPatch`, `PATCH_MARGIN`.
- Produces:
  - `Base::GroundPatchMargin ()`, read from `GROUNDPATCH` (0 if absent or floating).
  - **Patch grades:** for each patch area, a `Grade` (centre, `len`/`wid` along/across its rotation, `plane` false, `group` = 1000 + cluster, `paved` = Earth).
  - **`PatchSet`:** a `BaseObject` appended after the text's objects. It exports one group of all patches, cells of at most 10 m, `MapToAltitude`. Texture: `RunwayConcrete` on Earth, `PadPavers` elsewhere. Flags `MESHGRP_PATCH | MESHGRP_NOCOLLIDE`.
  - **`Road`:** a `BaseObject` for the `ROAD` keyword. Its strip exports as quads at most 10 m long, `MapToAltitude`. Texture: `RunwayAsphalt` on Earth, `PadPavers` elsewhere, or as its `SURFACE` says. Flags `MESHGRP_ROAD | MESHGRP_NOCOLLIDE`. It adds a grade like a runway's (`plane`, `level` true), length + 0, width + 2 × 2 m.
  - **OrbiterAPI.h:** `MESHGRP_PATCH`, `MESHGRP_ROAD` (the next free bits after `MESHGRP_PAD`'s neighbours).
    - `struct GROUNDMARKSPEC { VECTOR3 pos; double dir; double halfLen, halfWid; int type; int surface; }`, with `GROUNDMARK_ROAD 0`, `GROUNDMARK_PATCH 1`, `GMSURF_CONCRETE 0`, `GMSURF_ASPHALT 1`, `GMSURF_REGOLITH 2`.
    - `OAPIFUNC DWORD oapiGetBaseGroundMarks (OBJHANDLE hBase, GROUNDMARKSPEC *out, DWORD n)`: roads first, then patches; returns the count.
    - `OAPIFUNC int oapiBaseAddRoad (OBJHANDLE hPlanet, const char *base, double x, double z, double heading, double length, double width, char *err, int errlen)`.
  - **Lua:** `oapi.base_add_road (hplanet, base, x, z, heading, length, width)` → index (1-based, as `base_add_runway`) or nil, err. `oapi.base_groundmarks (hbase)` → a list of {x, z, dir, hl, hw, type, surface}.

- [ ] **Step 1: Write the failing scenario test** (`GroundPatchTest.lua`, checks logged PASS/FAIL by name):
  - `patch_level`: create "Patch Test" on the Moon where the ground slopes more than 3°; add `BaseKit\` hangar. `oapi.surface_elevation` at the four corners of its footprint + 4.5 m agree within 0.05 m.
  - `patch_marks`: `base_groundmarks` lists one patch, hl/hw = box + 5, surface regolith.
  - `piece_on_level`: the hangar's mesh height (its base object's y over the ground level, via the base's mesh or a probe) equals the level within 0.05 m.
  - `patch_follows_move`: move the hangar 60 m. The old place's corners are unlevelled again (spread > 0.2 m) and the new ones are levelled.
  - `road_level_across`: a 200 m road across the slope. Its left and right edges agree within 0.05 m at 5 points along it; its ends differ by the slope.
  - `ship_on_road`: a DG landed on the road at rest for 10 s; no damage; altitude change < 0.05 m.
  - `stock_unchanged`: Brighton Beach with a hangar added by Lua: `base_groundmarks` empty, and no ground levelled under the hangar (its corners' spread as before the edit).
  - `floating_none`: a floating base with an aerostat: no marks.
  - `save_load`: covered by text, since the header and `ROAD` round-trip in `BEGIN_BASES`. Add the save/load pair only if the existing `BaseEditSave`-style test does not take a new base's header through.
- [ ] **Step 2: Run** `ctest -R '^Scenario\.GroundPatchTest$'`. Expected: FAIL (no `base_add_road`, no marks, ground not levelled).
- [ ] **Step 3: Implement** as in the Interfaces block. `Base` reads its own text with `basetext::Parse` to get the areas. The file constructor reads its file's text, so a `Config/` base with the header works too. Make sure the new base's flats (`TerrainDetail::RebuildBase`) are in place before its objects take ground heights. If the order cannot change, re-run `MapToAltitude` for the new base after `Planet::BaseGround`. Ledger which.
- [ ] **Step 4: Run** `GroundPatchTest`, `Scenario.BaseEdit*`, `Scenario.Launch*`, `Floating*`, `Bases.*`, `Scenario.*Pad*`, the collision tests (`ctest -R 'Contact|Collision'`). Expected: PASS.
- [ ] **Step 5: Commit** "Bases: ground patches under a player's pieces and road pieces, levelled (base builder M8)".

### Task 3: The Vulkan client draws patches and roads

**Files:**
- Modify: `OVP/VulkanClient/{VObjects.h,VObjects.cpp,Scene.h,Scene.cpp,VkMesh.h}`, `Shaders/{frame.glsl,mesh.frag}`
- Create: `OVP/VulkanClient/Shaders/mark.glsl`
- Test: `Tests/Vulkan/GroundMarkView.{cmake,input,py}`, `Scenarios/Tests/Vulkan/GroundMarkView.scn`, registered in `Tests/CMakeLists.txt` as `Vulkan.FloatingDeckView` is

**Interfaces:**
- Consumes: Task 2's `oapiGetBaseGroundMarks`, `MESHGRP_ROAD`, `MESHGRP_PATCH`.
- Produces:
  - **`MarkGpu { float v[16]; }`** in Scene.h, `MAX_MARKS 64` (frame.glsl `marks[MAX_MARKS * 4]`):
    - [0]: centre x, z; cos, sin of its direction.
    - [1]: half length, half width, type, surface.
    - [2]: tint rgb (the ground's colour, read as the pads' is), seed.
    - [3]: its base's padFirst, padCount, rwFirst, rwCount in this frame's lists.
  - **`VBase`:** `ReadMarks ()` and `CollectGroundMarks (rws, pads, marks)`.
  - **`Scene::SetBaseGround`:** a marks range. Groups flagged `GRP_ROAD` draw as kind 2, `GRP_PATCH` as kind 3 (the same `-1 - (first + 128 count + 16384 kind)` coding).
  - **`mark.glsl`:**
    - `MarkFind (p, first, count, type)`.
    - `MarkShade`:
      - concrete: slabs as `PadSlabUV`, with dirt within 1 m of the edge;
      - asphalt: white edge lines 0.15 m wide, 0.3 m in from each edge, and a dashed centre line (3 m on, 6 m off) for widths ≥ 6 m;
      - regolith: tint × 0.75, low contrast, a ragged edge (discard where the distance in from the edge < 1.5 m × noise).
    - **Discards:** a fragment inside a pad or runway of its base; a patch fragment inside a road.

- [ ] **Step 1: Write the failing frame check.**
  - Scenario: a Moon base made by the input's Lua with a hangar, a road across the hangar's patch, and a small pad 50 m off. A ground camera looks down from 150 m.
  - Frames before and after the edit.
  - `GroundMarkView.py`:
    - In the patch ring (between the hangar's box and box + 5 m, projected by the camera: put the camera straight down so base x/z map to pixels linearly, and compute the mapping in the input's Lua and log it), more than 50 % of pixels changed.
    - The road strip outside the patch: more than 50 % changed.
    - The pad's centre pixels: the same as with the pad alone (no patch or road over it).
  - An Earth variant of the frame, if cheap: white marking pixels on the road (Earth at Cape Canaveral's apron is too busy; a bare Earth site picked by the input).
- [ ] **Step 2: Run** `ctest -R '^Vulkan\.GroundMarkView$'`. Expected: FAIL (the patch and road groups draw with no marks, or unshaded; the ring unchanged where the group is missing).
- [ ] **Step 3: Implement** as in the Interfaces block. Check frame.glsl's UBO stays within the device limit (`maxUniformBufferRange`); if not, put the marks in the storage buffer the pads would move to, and ledger it.
- [ ] **Step 4: Run** `Vulkan.GroundMarkView`, `Vulkan.*Base*`, `Vulkan.BuilderView`, `Vulkan.FloatingDeckView`, and the runway/pad views (`ctest -R 'Vulkan\..*(Runway|Pad|Base|Ground)'`). Look at the frames. Expected: PASS; the patch reads as concrete or regolith ground, the road joins the patch, and the pad is intact.
- [ ] **Step 5: Commit** "Vulkan: ground patches and roads drawn, by body (base builder M8)".

### Task 4: The builder's road piece and patch preview

**Files:**
- Modify: `Src/Orbiter/BuilderView.{h,cpp}`
- Test: `Tests/Input/BuilderRoad.{input,scn}` (the Moon, a base made in the input), registered as the other `Input.Builder*`

**Interfaces:**
- Consumes: Task 1's `MakeRoad`, rules; Task 2's `base_groundmarks`.
- Produces:
  - **Catalogue:** "Pads and runways" lists "Road" (`Arm::ROAD`, anchor `builder.cat.road`) with Length (20–500 m, step 10, default 100) and Width (4–20 m, step 1, default 8) sliders.
  - **Ghost:** the road's strip, coloured by the rules.
  - **Patch outline:** on a base with `GroundPatch`, an armed or selected kit piece also draws its patch rect (box + margin) with `DrawRect`, grey, no height.
  - **Selection:** a selected road moves and turns like a runway (`SetPlace`).

- [ ] **Step 1: Write the failing input test.**
  - Open the builder on a new Moon base.
  - Click `builder.cat.road`, place it, place a hangar beside it, and move the road.
  - The Lua checks log `BuilderRoad: passed` when `base_objects` has a `ROAD` and `base_groundmarks` has 1 road + 1 patch.
  - Screenshot the ghost with its patch outline.
- [ ] **Step 2: Run** `ctest -R '^Input\.BuilderRoad$'`. Expected: FAIL (no `builder.cat.road`).
- [ ] **Step 3: Implement** as in the Interfaces block.
- [ ] **Step 4: Run** `Input.Builder*`, `Vulkan.BuilderView`. Look at the screenshot. Expected: PASS; the road ghost and the patch outline are visible.
- [ ] **Step 5: Commit** "Builder: road pieces and the ground patch outline (base builder M8)".

---

At milestone end:
- the full serial ctest;
- a Sonnet playtest: build a Moon base with pads, a hangar and roads between them; drive or taxi the DG along a road; look at the base by day and night; the same on Earth at a bare site;
- an Opus whole-branch review;
- one fix pass;
- the roadmap row and notes, memory, push `base-builder/m8`.
