# Base builder M5: builder mode UI — implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An in-game builder mode (Vulkan) in which the player picks a site on
a map or a base from a list, flies a free camera over it, places kit pieces,
pads and runways from a catalogue with a ghost in the rule colour, moves and
turns them with the Creator gizmo, deletes them, undoes and redoes, and resets
an edited stock base to stock.

**Architecture:** The rules, the undo stack and the ground picking are pure
code (`Src/Orbiter/Builder.{h,cpp}`, namespace `builder`), unit-tested
headless. The core edit API gains a whole-list replace
(`baseedit::Editor::SetObjects`) and a reset (`ResetBase`), so one undo step
is one edit. The UI is an ImGui overlay owned by `Orbiter` like `MapView`
(`Src/Orbiter/BuilderView.{h,cpp}`). It takes the keys and the 3D view's mouse
while it is on, drives a ground camera of its own, and draws the ghost as
wireframes, as the Creator does. Edits are committed on click or on drag
release, never during a drag.

**Tech Stack:** C++17, Dear ImGui (core dialogs), Lua test scripts, Catch2,
`ORBITER_VK_TEST_INPUT` input scripts (offscreen Vulkan).

**Spec:** docs/superpowers/specs/2026-12-08-base-builder-design.md (section 4,
"Builder mode"). Survey of the code this builds on:
`.superpowers/notes/m5-survey.md`. Roadmap notes from M3 and M4:
docs/superpowers/plans/2026-12-08-base-builder-roadmap.md.

## Global Constraints

- Vulkan client only; Linux; offscreen for Vulkan tests (`ORBITER_VK_OFFSCREEN=1`).
- The sim keeps running in builder mode (not a pause); time warp allowed.
- Building mode must not stall the frame: one edit's frame ≤ 50 ms (spec section 6).
- Placement rules (spec section 4): no overlap of another piece's footprint; not on or overlapping a ship (checked when placing); slope past 15°: warn but allow; no placing on open sea; placing/moving/removing next to a parked ship (its footprint plus a margin) refused with the reason; an occupied pad cannot move or go.
- Stock bases: the same tools; the first edit makes an `EDIT` entry (M3); "Reset to stock" undoes it. Edits never change `Config/` files.
- Floating bases and decks are M7. M5 places on solid ground only; open sea is refused.
- New core sources in both `Src/Orbiter/CMakeLists.txt` and `Src/Orbiter/Headless.cmake`; ImGui-only code is not built headless (`BuilderView.cpp` goes in the graphics build only, as `MapView.cpp`).
- Full serial ctest at the milestone's end only; build-tree `Orbiter.cfg` must match `Orbiter.cfg.good` afterwards.

## Review Focus

1. The edited base's handle changes after every edit: the overlay must look it up by name every frame, never keep a `Base*` across frames (a stale one is a shell). (Task 4 `BuilderPlace.input` edits twice in a row and checks the selection stays on the same object.)
2. Keys pressed while building must not fly the ship: Delete (elevator trim), Z (FOV), R (sim speed) and Ctrl+Z reach the builder only. (Task 4: `keys` check, the focus vessel's elevator trim and the FOV unchanged after Delete/Z.)
3. An undo after an edit was refused (a ship on a pad) must not desync the stack: the stack only records edits the editor accepted at apply time. (Task 2 `UndoAfterRefusal` unit test; Task 1 Lua `SetObjectsRefused`.)
4. Leaving builder mode (button, Ctrl+B, Esc) restores the camera the player had (mode, target, distance). (Task 3 `BuilderOpen.input`.)
5. Reset to stock on a stock base saved as `EDIT` in a world: after reset and save/load the base is the stock one, with its stock lights and its wide clearing circle. (Task 1 `ResetBase` Lua checks.)

---

### Task 1: Whole-list edits and reset to stock (core)

**Files:**
- Modify: `Src/Orbiter/BaseEdit.{h,cpp}`, `Src/Orbiter/Base.{h,cpp}` (stock file kept), `Src/Orbiter/Planet.{h,cpp}` (`StockBaseFile`), `Src/Orbiter/WorldBases.{h,cpp}` (a reset drops the `EDIT` entry), `Orbitersdk/include/OrbiterAPI.h`, `Src/Orbiter/OrbiterAPI.cpp`, Lua `Interpreter.{h,cpp}`
- Test: `Scenarios/Tests/BaseBuilderCoreTest.scn` + `Script/Tests/BaseBuilderCoreTest.lua` (Moon, as `BaseEditTest`)

**Interfaces:**
- Produces:
  - `Result Editor::SetObjects (Planet *pl, const std::string &base, const std::vector<basetext::Object> &objs)`: the base's whole object list, queued like the others; `PadsKept` applies (a ship's pad must stay at the same place and reach).
  - `Result Editor::ResetBase (Planet *pl, const std::string &name)`: a stock base back to its `Config/` file: refused for a base that is not stock ("not a stock base") or has no file ("no stock file"); applied as a swap to a base made by the file constructor (`Stock ()`, not `FromText ()`, VK lights from its file), the `Clearing` entry removed and its ground made again (`BaseGround`).
  - `std::string Planet::StockBaseFile (const std::string &name) const`: the `Config/` path of the base file whose `Name` is `name` (the planet's base folders and `BEGIN_SURFBASE` list, as `Planet` loads them); "" none.
  - `WorldBases::Record` of a reset: the base's `EDIT` (or `REMOVE`) entry dropped.
  - OAPI `bool oapiBaseSetObjects (OBJHANDLE hPlanet, const char *base, const char *objectsText, char *err, int errLen)` (objects as BASE-V2.0 object lines), `bool oapiBaseReset (OBJHANDLE hPlanet, const char *name, char *err, int errLen)`. Lua `oapi.base_set_objects (h, base, text)` → ok, err; `oapi.base_reset (h, name)` → ok, err; `oapi.base_objects_text (h, base)` → the objects as text.

- [ ] **Step 1: Write `BaseBuilderCoreTest.lua`.** Checks: `SetObjects` (a new base gets an office and a pad in one call: 2 objects, 1 pad, `base_objects_text` round-trips to the same text); `SetObjectsRefused` (the ship landed on that pad; a list that moves the pad 50 m: `ok == false`, err contains "pad", objects unchanged); `ResetBase` (Brighton Beach: remove its last object, settle, reset: the object count and source text equal the stock file's, `base_vklights` is nil (the stock file is used), a rename is still refused as stock); `ResetNotStock` (the new base: refused "not a stock base"); `ResetSaved` (save after a reset: the save has no `EDIT` entry for Brighton Beach).
- [ ] **Step 2: Run to verify it fails.** Expected: FAIL (`base_set_objects` nil).
- [ ] **Step 3: Implement** the interfaces above. `SetObjects` is `Commit` with the given objects (the Size header as `Commit` sets it). `ResetBase`: the old base removed and a `new Base (file, pl, lng, lat)` added through the same swap, `Hook`s and `Fixup` as other edits.
- [ ] **Step 4: Run `Scenario.BaseBuilderCoreTest`, `Scenario.BaseEdit*`, `Scenario.BaseClear*`, `Bases.*`.** Expected: PASS.
- [ ] **Step 5: Commit** — `"Bases: whole-list edits and reset to stock (base builder M5)"`

### Task 2: The builder's rules, undo stack and ground picking (pure)

**Files:**
- Create: `Src/Orbiter/Builder.h`, `Src/Orbiter/Builder.cpp`, `Tests/Builder.Model.cpp`
- Modify: CMake lists, `Tests/CMakeLists.txt` (`Builder.Model`: Builder.cpp, BaseKit.cpp, BaseText.cpp, Vecmat.cpp)

**Interfaces:**
- Consumes: `basekit::Footprints`, `basekit::Rect`, `basekit::Catalogue`, `basetext::Doc`.
- Produces (namespace `builder`):
  - `bool Overlap (const basekit::Rect &a, const basekit::Rect &b)` (separating axes; touching edges do not overlap).
  - `enum Verdict { OK, WARN, BAD }; struct Check { Verdict v; std::string why; };`
  - `struct Ground { virtual bool Water (double x, double z) const = 0; virtual double SlopeDeg (const basekit::Rect &r) const = 0; virtual ~Ground () {} };` (base frame).
  - `struct Ship { basekit::Rect rect; std::string name; };` (a landed ship's footprint: its size as a square, turned with it).
  - `Check Rules (const basetext::Doc &d, int index, const basekit::Catalogue &c, const Ground &g, const std::vector<Ship> &ships)`: the object at `index` as placed in `d`: BAD "overlaps <the other's FILE or keyword>" if its footprint overlaps another object's (a runway's lights excepted, and a pad's own), BAD "a ship is there: <name>" within `SHIP_MARGIN` (10 m) of a ship's rect, BAD "open sea" if its centre is water, WARN "steep ground (N°)" past `SLOPE_WARN` (15°), else OK.
  - `class Stack`: `void Push (const std::string &objectsText)` (after an edit was accepted; clears redo; at most `UNDO_MAX` 100), `bool CanUndo () const`, `bool CanRedo () const`, `std::string Undo (const std::string &current)` (the text to set; current goes to redo), `std::string Redo (const std::string &current)`, `void Clear ()`.
  - `bool PickGround (const Vector &eye, const Vector &dir, const std::function<double (const Vector &p)> &height, double maxDist, Vector &hit)`: a ray marched (steps growing with distance, then bisected to 0.05 m) against `height (p)` (p's height over the ground: < 0 below it); false: no hit within maxDist.

- [ ] **Step 1: Write the failing unit tests** (`Overlap`: two 10 m squares 9 m apart overlap, 11 m apart do not, one turned 45° at 13 m apart overlaps, at 15 m does not; `RulesOverlap`: an office placed on another office is BAD with "office" in why, 40 m away OK; `RulesShip`: a ship rect 5 m away is BAD with the ship's name; `RulesWater`: BAD "open sea"; `RulesSlope`: 20° WARN, 10° OK; `RulesPadAndLights`: a runway does not overlap its own lights; `UndoRedo`: push A, B, C; undo from C gives B, then A; redo gives B; a push after an undo clears redo; `UndoAfterRefusal`: nothing pushed for a refused edit, so undo returns the last accepted text; `UndoMax`: 101 pushes keep 100; `PickFlat`: a ray from 100 m up at 45° down onto height `p.y` hits at x = 100 ± 0.05; `PickMiss`: a ray upwards: false; `PickHill`: a bump in front is hit before the plane behind it).
- [ ] **Step 2: Run to verify they fail.** Expected: build FAIL (`Builder.h` missing).
- [ ] **Step 3: Implement.** Expected: `Builder.Model` PASS.
- [ ] **Step 4: Commit** — `"Builder: placement rules, undo stack and ground picking (base builder M5)"`

### Task 3: The builder overlay: open, camera, site

**Files:**
- Create: `Src/Orbiter/BuilderView.h`, `Src/Orbiter/BuilderView.cpp`, `Tests/Input/BuilderOpen.input` (+ `BuilderOpen.scn`: the DG landed near Brighton Beach)
- Modify: `Src/Orbiter/Orbiter.{h,cpp}` (owned like `mapView`; toolbar "Build" with `ICON_LC_HAMMER`; key dispatch), `Orbitersdk/include/OrbiterAPI.h` (`OAPI_LKEY_Builder 107`, `LKEY_COUNT 108`), `Src/Orbiter/Keymap.cpp` (default Ctrl+B), `Src/Orbiter/DlgKeyHelp.cpp`, `Src/Orbiter/DlgFlightMenu.cpp` (a "Build" row), `Src/Platform/posix/OrbiterPosix.cpp` (keys to the builder while on, as `mfdEdit`), CMake (graphics build only), Lua `Interpreter.{h,cpp}` (`oapi.builder_state ()`)

**Interfaces:**
- Produces:
  - `class BuilderView: public ImGuiDialog` with `bool IsOn () const`, `void SetOn (bool on)`, `void Toggle ()`, `bool TakesKeys () const`, `void Key (int key, bool ctrl, bool shift)` (the keys while on), `void Display () override`.
  - `struct BuilderState { bool on; int step; std::string body, base; int selected; int undo, redo; }` (step 0 site, 1 place) via `Orbiter::Builder ()`; Lua `oapi.builder_state ()` → that table (nil fields when off) — the input tests' probe.
  - Camera rig (builder-owned): a pivot (lng, lat on the ground), distance (30-3000 m, default 400), azimuth, elevation (10-85°, default 45°). The eye is placed each frame with the ground camera (`SetGroundMode` at the eye's lng/lat/alt, its direction at the pivot), never attached to the base. Right-drag orbits, middle-drag (or Shift+right) pans the pivot along the ground, the wheel zooms. Mouse over an ImGui window does none of these.
  - The site step: a body combo (solid bodies of the focus's system), the body's bases nearest the camera first (stock marked), a 2D map (`VectorMap`, as `DlgMap`) where a click sets the pivot and "New base here" makes a base at the pivot (`Editor::CreateBase`, the name "Base N", the first free N) and goes to the place step; picking a base moves the pivot to it and goes to the place step.
  - uianchors: `builder.window`, `builder.site.new`, `builder.site.base<N>` (list rows), `builder.done`.
- [ ] **Step 1: Write `BuilderOpen.input`.** Ctrl+B opens (`builder_state ().on`, step 0); the toolbar's `@ui:Build` closes and opens it again; picking Brighton Beach's row: step 1, base "Brighton Beach", the camera within 3 km of the base; keys: Delete and Z pressed while on leave the DG's elevator trim and the camera FOV unchanged; Esc leaves the mode: the camera mode and target are those from before (`oapi.get_cameramode` / target) and Delete works again on the DG.
- [ ] **Step 2: Run `Input.BuilderOpen`.** Expected: FAIL (`builder_state` nil).
- [ ] **Step 3: Implement** the overlay's frame (window, steps, Done/Esc), the keymap entry, the key capture, the camera rig and the site step.
- [ ] **Step 4: Run `Input.BuilderOpen`, `Input.MapView`, `Input.CameraModes`.** Expected: PASS.
- [ ] **Step 5: Commit** — `"Builder: the builder mode overlay, its camera and the site picker (base builder M5)"`

### Task 4: Placing, moving, deleting, undo and reset

**Files:**
- Modify: `Src/Orbiter/BuilderView.{h,cpp}`, `Src/Orbiter/Creator/Gizmo.{h,cpp}` (a `GROUND` mask: the x and z arrows, the x-z plane and the y ring), `Src/Orbiter/Creator/HangarView.cpp` (`gizmo::Draw` moved to `Src/Orbiter/Creator/GizmoDraw.cpp`, unchanged)
- Create: `Tests/Input/BuilderPlace.input` (+ `.scn`), `Tests/Vulkan/BuilderView.cmake` + `Scenarios/Tests/Vulkan/BuilderView.scn` + `Script/Tests/BuilderView.lua`
- Test: `Tests/Creator.Gizmo` (a `GroundMask` case)

**Interfaces:**
- Consumes: Task 1 `SetObjects`, `ResetBase`; Task 2 `Rules`, `Stack`, `PickGround`; Task 3 overlay; M4 `Kit ().Pieces ()`, `Resolve`, `Footprints`.
- Produces:
  - The catalogue panel: categories (earth, launch, offworld; floating hidden until M7) of `Kit ().Pieces ()` resolved for the body (`Resolve (group, body, class)`), then "Pads" (small, medium, large) and "Runway" (length 1000-4000 m, step 100). Choosing one arms placing: the ghost follows the ground point under the mouse (`PickGround` with the planet's elevation), drawn as the piece's box wireframe and footprint outline in the rule colour (OK green, WARN amber, BAD red; `why` as a tooltip); R/Shift+R turns it 15°/90°; a left click places it if not BAD (one `SetObjects`), Esc disarms.
  - Selecting: a left click on a placed piece's footprint selects it (outline white, the gizmo with the `GROUND` mask at its centre); dragging an arrow, the plane or the ring moves or turns the ghost (snap: Ctrl 0.1 m/5°, Shift 1 m/15°, as the Creator), the rule colour live; on release one `SetObjects` (BAD: snapped back, the reason shown).
  - Delete removes the selection; Ctrl+Z / Ctrl+Y undo and redo (`Stack`, pushed after `Pending () == 0` and the objects equal the text sent); a "Reset to stock" button for an edited stock base (confirm popup).
  - Ships for the rules: landed vessels within 1 km of the base, a square of their `Size ()` turned with them, in the base frame.
  - uianchors: `builder.cat.<mesh>` / `builder.cat.pad.<size>` / `builder.cat.runway`, `builder.ghost`, `builder.gizmo.ax|az|pzx|ry`, `builder.undo`, `builder.redo`, `builder.reset`, `builder.reset.yes`.
- [ ] **Step 1: Write the failing tests.** `Creator.Gizmo` `GroundMask`: `HitTest` with `GROUND` never returns AY, RX, RZ, PXY, PYZ. `BuilderPlace.input` (the DG 300 m from a new base on the Moon): open, new base; choose the office, click 60 m from the base origin: 1 object (`base_objects`); choose it again, click on the first: nothing placed, the ghost red (`builder_state ().verdict == 2`); select the office, drag the x arrow: the object moved, the selection still on it after the edit; drag the ring: turned; Delete: 0 objects; Ctrl+Z: 1 object; Ctrl+Y: 0; Ctrl+Z; place a large pad under the DG: refused (the ghost red, "ship"); Brighton Beach: remove a building, Reset to stock, yes: the stock object count. `BuilderView` (Vulkan, offscreen): the place step over a new Moon base with an office placed and a ghost armed; frames saved; the log's edit frames under 50 ms; passes on "BuilderView: passed".
- [ ] **Step 2: Run to verify they fail.** Expected: FAIL (`GROUND` missing; the input test's catalogue anchors missing).
- [ ] **Step 3: Implement** the gizmo mask and move, then the catalogue, ghost, placing, selection and drags, delete, undo/redo, reset.
- [ ] **Step 4: Run `Creator.Gizmo`, `Input.Builder*`, `Vulkan.BuilderView`, `Vulkan.BaseEditView`, `Input.MapView`; look at the frames** (the ghost and gizmo at the right place on the ground, the panel readable). Expected: PASS.
- [ ] **Step 5: Commit** — `"Builder: place, move, delete, undo and reset in builder mode (base builder M5)"`

---

### Milestone end

- [ ] Full serial `ctest`; build-tree `Orbiter.cfg` matches `Orbiter.cfg.good`.
- [ ] A playtest (playtest skill): open the builder at Brighton Beach and on a new Moon base, place a pad and a hangar, move and turn them, undo, land the DG on the new pad; findings fixed or ledgered.
- [ ] Whole-branch review (Opus), one fix pass; roadmap: M5 row landed and "Notes for later milestones (from M5)".
- [ ] Push `base-builder/m5`; no merge into `main` (asked once at the end of the project).
