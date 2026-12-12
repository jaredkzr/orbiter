# Base builder M7 — Floating bases Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Floating bases made and edited in the builder: a new floating base at a chosen altitude (over Venus, the gas giants, or any body with an atmosphere), aerostats as pieces that each add a 75 m deck, other pieces only on a deck, and ships resting on the decks — over gas giants too.

**Architecture:**
- Pure text and rule parts (`BaseText`, `Builder`) are unit-tested:
  - floating base text: an `Altitude` header, `BEGIN_DECKS` made from the aerostats;
  - the deck rules.
- The core:
  - `BaseEdit` creates floating bases and re-derives the decks on every commit;
  - a gas giant gets a deck-only ground so that vessels and launches work there.
- The builder UI:
  - adds "New floating base" with an altitude;
  - picks against the deck plane, not the terrain.

**Tech Stack:** C++17 core (`Src/Orbiter`), Catch2 unit tests, Lua scenario tests, scripted input tests (Vulkan offscreen).

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md` (sections 3 and 4: floating; section 6: "Floating base over Venus: ship rests on the deck").

## Global Constraints

- **Floating base text:** an existing base's text is the model. Aphrodite (`Config/Venus/Base/Aphrodite.cfg`) uses `Altitude = <m>`, then `BEGIN_DECKS` with "x z radius height" lines (base frame: x south, z east), then `END_DECKS`.
- **Decks:**
  - Each aerostat (`MESH` with `FILE BaseKit\space_aerostat`; not `space_aerostat_terminal`) adds the deck `x z 75 0` at its position.
  - The spec says "each adds its 75 m deck circle".
- **Starting state:** a floating base starts with one aerostat at its origin (spec section 4).
- **Placement rules:**
  - Other pieces only on a deck (the ghost is red off-deck).
  - Aerostats may not overlap each other.
  - The open-sea rule does not apply to floating bases.
- **Project rules:**
  - Vulkan only.
  - Serial `ctest` only.
  - Focused tests per task; the full suite at milestone end.
  - Never `git checkout` dirty files.

## Review Focus

1. **The last aerostat removed, or one removed with pieces still on its deck.**
   - The edit is refused with the reason ("pieces would be off a deck", "a floating base keeps one aerostat").
   - The base is never left deckless with pads in the air.
   - Test: Task 1 `DeckCheck`; Task 2 `remove_refused`.
2. **A ship on a deck when its aerostat is moved.**
   - The ship rules (M5 `ShipCheck`) refuse the move. They work on the aerostat's footprint, and the ship is inside it.
   - Test: Task 2 `move_with_ship`.
3. **A gas giant's deck-only ground.**
   - Off a deck there is no ground: a ship falls as before.
   - On a deck a ship rests.
   - Nothing else changes for gas giants without floating bases: the elevation manager exists only once a floating base does.
   - Test: Task 2 `jupiter_deck`, `jupiter_off_deck`; the existing gas-giant tests are unchanged.
4. **A floating base saved and loaded.**
   - The `Altitude` and the derived decks round-trip in `BEGIN_BASES`.
   - A ship on a deck stays on it after reload.
   - Test: Task 2 save/load pair.
5. **A launch onto a floating base's pad over a gas giant.**
   - `launch::Surface` currently refuses gas giants; it must allow bodies with decks.
   - Test: Task 2 `jupiter_launch`.

---

### Task 1: Floating base text and deck rules (pure)

**Files:**
- Modify: `Src/Orbiter/BaseText.{h,cpp}`, `Src/Orbiter/Builder.{h,cpp}`
- Test: `Tests/Bases.Text.cpp`, `Tests/Builder.Model.cpp`

**Interfaces:**
- Produces (basetext):
  - `std::string NewFloatingBase (const std::string &name, double lngDeg, double latDeg, double altitude)`. The text is `BASE-V2.0`, `Name`, `Location`, `Size = 300`, `Altitude = <m>`, a `BEGIN_DECKS` block with `0 0 75 0`, and an object list holding one aerostat `MESH` at 0,0.
  - `bool Floating (const Doc &d, double *altitude = nullptr)`: an `Altitude` header.
  - `bool IsAerostat (const Object &o)`.
  - `void SyncDecks (Doc &d)`: rewrites the head's `BEGIN_DECKS` block, one `x z 75 0` line per aerostat; a no-op for a ground base.
  - `const double DECK_RADIUS = 75`.
- Produces (builder):
  - `builder::Rules` for a floating `d`:
    - a non-aerostat piece is on a deck when its footprint's centre is within one deck circle and every corner within that radius + `DECK_OVERHANG` = 10 m (a rim overhang: Aphrodite's terminal reaches ~82 m on its 75 m deck); otherwise BAD "off the deck";
    - aerostat footprints overlap-check only against other aerostats;
    - other pieces ignore aerostat footprints;
    - no water rule.
  - `builder::Check DeckCheck (const basetext::Doc &after)` for whole-list changes:
    - BAD "a floating base keeps one aerostat" when none is left;
    - BAD "pieces would be off a deck" when any non-aerostat piece is off every deck.

- [ ] **Step 1: Write the failing tests.**
  - `[FloatingText]`: `NewFloatingBase` parses. `Floating` reports the altitude. There is one aerostat and one deck `0 0 75 0`.
  - `[SyncDecks]`: adding an aerostat at x=200 and syncing gives two deck lines. Removing it and syncing gives one. Comments and other head lines are kept. A ground base is unchanged.
  - `[FloatingRules]`:
    - a pad inside the deck is OK;
    - a pad half off the deck is BAD "off the deck";
    - a second aerostat 100 m from the first is BAD "overlaps";
    - one 400 m away is OK;
    - a pad on the deck over the aerostat's footprint is OK.
  - `[DeckCheck]`: the last aerostat removed, and an aerostat removed with a pad on its deck, are both BAD with the reasons above.
  - `[FloatingStock]`: stock Aphrodite (`Src/Celbody/Vsop87/Venus/Config/Venus/Base/Aphrodite.cfg`) has every piece on its deck (`DeckCheck` OK) and `SyncDecks` leaves its deck line as it is.
- [ ] **Step 2: Run** `ctest -R 'Bases.Text|Builder.Model'`. Expected: FAIL (the functions are missing).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** the same. Expected: PASS.
- [ ] **Step 5: Commit** "Builder: floating base text, decks from aerostats, deck rules (base builder M7)".

### Task 2: Floating bases in the core, decks over gas giants

**Files:**
- Modify:
  - `Src/Orbiter/BaseEdit.{h,cpp}`: `CreateBase` gets an altitude; `Commit` syncs the decks; `SetObjects` and `RemoveObject` apply `DeckCheck`.
  - `Src/Orbiter/OrbiterAPI.cpp` and the Lua interpreter: `oapiBaseCreate` and `oapi.base_create (hP, name, lng, lat [, alt])`.
  - `Src/Orbiter/Planet.{h,cpp}`, `Src/Orbiter/elevmgr.{h,cpp}`: a deck-only ground for gas giants.
  - `Src/Orbiter/Vessel.cpp`, `Src/Orbiter/Vesselbase.cpp`, `Src/Orbiter/Debris.cpp`: the `!HasSurface ()` early returns become `!HasGround ()`.
  - `Src/Orbiter/LaunchSpawn.cpp` (`Surface`).
- Test: `Scenarios/Tests/FloatingBaseTest.scn` + `Script/Tests/FloatingBaseTest.lua`; the save/load pair `FloatingSaveTest` / `FloatingLoadTest`.

**Interfaces:**
- Consumes: Task 1.
- Produces:
  - `BaseEdit::CreateBase (Planet*, name, lng, lat, double altitude = -1)`: negative means a ground base.
  - `bool Planet::HasGround () const`: has a surface, or has decks.
  - The elevation manager on a gas giant:
    - made when its first floating base is set up;
    - `Terrain ()` returns `NO_GROUND = -1e6` m;
    - no TerrainDetail and no tiles.

- [ ] **Step 1: Write the failing test** (Venus and Jupiter, a DG `F1` in Venus orbit as the first focus).
  - `create_venus`: a floating base at 55 km; one deck about its origin.
  - `pad_on_deck`: a pad added on the deck is accepted. `launch_pad` gives a ship that after 20 s rests within 2 m of the deck height (`ALTMODE.GROUND` < 3, vertical speed ~0).
  - `pad_off_deck`: a pad 200 m out is refused "off the deck".
  - `second_aerostat`: an aerostat at x=300 adds a second deck (the elevation there equals the deck height).
  - `remove_refused`: removing the first aerostat with the pad on it is refused.
  - `move_with_ship`: moving the first aerostat while the ship stands on it is refused ("a ship is there").
  - `jupiter_deck`: a floating base over Jupiter at 0 km. `launch_pad` succeeds, and the ship rests on the deck after 20 s.
  - `jupiter_off_deck`: a ship placed 300 m off the deck still falls (altitude decreasing).
  - `jupiter_launch` is covered by `jupiter_deck`.
  - The save/load pair: the Venus base text (Altitude, decks) and the ship's deck height survive a reload.
- [ ] **Step 2: Run** `ctest -R 'Floating'`. Expected: FAIL (no altitude parameter; gas giants refused).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `Floating*`, `Scenario.AerostatTest`, `Scenario.BaseEdit*`, `Scenario.Launch*`, and the gas-giant tests (`ctest -R 'Gas|Jupiter|Plunge|Cloud'`). Expected: PASS.
- [ ] **Step 5: Commit** "Bases: floating bases made and edited, decks over gas giants (base builder M7)".

### Task 3: The builder's floating mode

**Files:**
- Modify: `Src/Orbiter/BuilderView.{h,cpp}`
- Test: `Tests/Input/BuilderFloating.{input,scn}` (a DG in a low Venus orbit)

**Interfaces:**
- Consumes: Tasks 1 and 2.
- Produces:
  - **Site step:**
    - the body combo also lists gas giants;
    - a "New floating base" button (anchor `builder.site.float`) and an altitude input (`builder.site.alt`, km);
    - on a gas giant only the floating button is shown.
  - **Default altitude:** the 1-bar level. `builder::OneBarAltitude (pressure (alt), maxAlt)` bisects to 101.3 kPa, clamped to [0, the atmosphere's limit], and gives 50 km without an atmosphere model. Venus gives about 50-55 km; a gas giant about 0. Unit test in Task 1's file if it is added there; else here.
  - **Place step on a floating base:**
    - `GroundY` and `Pick` use the deck plane (the base's altitude), not the terrain;
    - the catalogue lists the floating category first;
    - the ghost uses Task 1's rules;
    - `builder_state ()` gains `floating`.

- [ ] **Step 1: Write the failing input test.**
  - Ctrl+B, then "New floating base" at the default altitude. Expect `builder_state ().floating` and one deck.
  - Place an aerostat 400 m east: two decks.
  - Place a small pad on the first deck: placed.
  - Try a pad off the deck: refused, verdict 2, why "off the deck".
  - Esc. Launch a DG on the pad from the launch dialog: it rests on the deck.
- [ ] **Step 2: Run** `ctest -R '^Input\.BuilderFloating$'`. Expected: FAIL (no `builder.site.float`).
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `Input.Builder*`, `Input.Launch*`, `Vulkan.BuilderView`. Look at one screenshot of a floating base in the builder over Venus. Expected: PASS; decks and ghost visible at deck height.
- [ ] **Step 5: Commit** "Builder: floating bases at a chosen altitude, aerostats and deck placement (base builder M7)".

### Milestone end

- [ ] Full serial `ctest`; the build-tree `Orbiter.cfg` matches `Orbiter.cfg.good`.
- [ ] Playtest:
  - build a floating base over Venus (two aerostats, a pad on each deck), launch a DG and land it on the other deck;
  - make one over Jupiter and launch onto it.
- [ ] Whole-branch review (Opus), one fix pass; roadmap M7 row landed and "Notes for later milestones (from M7)".
- [ ] Push `base-builder/m7`; no merge into `main`.
