# Base builder M1: Save-carried bases — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A scenario file can carry bases (new ones, edited stock ones, removed stock ones) in a `BEGIN_BASES` section; they are applied before vessels are read, written back on every save, and drawn with their own Vulkan lights.

**Architecture:** A pure text module (`BaseDoc`) parses and writes the section. `Base` gains a constructor from text, and keeps its source text and Vulkan lights text. A session-level `WorldBases` registry applies entries to the planets at load (before `PlanetarySystem::InitState` reads vessels) and writes them in `Orbiter::SaveScenario`. Live edits during a session are M3. Worlds folders are M2.

**Tech Stack:** C++17 core (`Src/Orbiter`), Catch2 unit tests, headless scenario tests driven by Lua (`Scenarios/Tests`, `Script/Tests`), Vulkan client (`OVP/VulkanClient`).

**Spec:** `docs/superpowers/specs/2026-12-08-base-builder-design.md` (section 1 "Worlds on disk": `BEGIN_BASES`; section 3 "serialize a base"). Roadmap: `docs/superpowers/plans/2026-12-08-base-builder-roadmap.md`.

## Global Constraints

- Base text is BASE-V2.0, unchanged. Saved bases use only existing keywords, so a saved base copied into `Config/<Planet>/Base/` works as a stock base.
- Each entry stores full definitions, not diffs.
- Ordinary scenarios that have no `BEGIN_BASES` load and save exactly as before (no empty section is written).
- Bases are applied **before** vessels are read.
- An entry that cannot be applied is never silently dropped. It is logged (`LOGOUT_WARN`), shown as a notification once per load, and written back unchanged on save.
- Vulkan only. Run ctest serially. Never `git checkout` dirty files.
- Build: `cmake --build --preset linux-x64-headless-release`. Tests: `ctest --test-dir out/build/linux-x64-headless-release -R <name> --output-on-failure` (serial).

## Section format (fixed by this plan)

```
BEGIN_BASES
NEW
  PLANET Moon
  NAME Test Outpost
BEGIN_BASEFILE
BASE-V2.0
Name = Test Outpost
...any BASE-V2.0 text, kept byte for byte...
END_BASEFILE
BEGIN_VKLIGHTS
...Config/VK/Bases-style lines (optional block)...
END_VKLIGHTS
END
EDIT
  PLANET Moon
  NAME Brighton Beach
BEGIN_BASEFILE
...
END_BASEFILE
END
REMOVE
  PLANET Mars
  NAME Olympus
END
END_BASES
```

- `PLANET` and `NAME` lines take the rest of the line (names may contain spaces, e.g. `Brighton Beach`, `Proxima b`).
- `NAME` wins over the text's `Name =` item. The base is created with `NAME`.
- `BEGIN_BASEFILE` is required for NEW and EDIT and not allowed for REMOVE. `BEGIN_VKLIGHTS` is optional.
- The `BEGIN_BASEFILE` and `BEGIN_VKLIGHTS` bodies are kept exactly: line endings are normalised to `\n`, and the bodies are never trimmed or reindented.

## Review Focus

1. **A landed ship on a pad of a NEW base.** `BASE Test Outpost:1` must find the pad, so ordering matters: the ship rests on the pad and doesn't fall or jump. *Test:* Task 4, `PadLanded`.
2. **EDIT or REMOVE naming a base that doesn't exist, or an unknown planet** (a typo, or a mod that was uninstalled). Expect: the session loads, the warning is logged, and the entry is written back on save. *Test:* Task 3, `UnknownTargetsKept`.
3. **Base text holding lines that look like section markers** (`END`, `END_OBJECTLIST`, `END_NAVBEACON`). The body must survive the round trip byte for byte. *Test:* Task 1, `BodyMarkersSurvive`.
4. **A save of a save.** Loading a scenario with `BEGIN_BASES` and saving it again must give the same section with no duplicates. *Test:* Task 4, the load test re-saves and compares.
5. **A REMOVEd stock base whose nav beacon (VOR) is registered with the planet.** Removal must take the beacon out of the planet's nav list, so nav MFDs don't point at a deleted transmitter. *Test:* Task 2, `RemoveBaseDropsNav`.

---

### Task 1: BaseDoc — parse and write the `BEGIN_BASES` section

**Files:**
- Create: `Src/Orbiter/BaseDoc.h`, `Src/Orbiter/BaseDoc.cpp`
- Create: `Tests/Bases.Doc.cpp`
- Modify: `Tests/CMakeLists.txt` (add a target like `Collision.Geometry`'s: compiled with `Src/Orbiter/BaseDoc.cpp` only, Catch2WithMain, `add_test(NAME Bases.Doc ...)`)
- Modify: `Src/Orbiter/CMakeLists.txt` (add `BaseDoc.cpp` to the core sources)

**Interfaces:**
- Produces (namespace `basedoc`, no Orbiter dependencies):
  ```cpp
  enum class Kind { New, Edit, Remove };
  struct Entry { Kind kind; std::string planet, name, baseText, vkLights; };
  // is: positioned just after the "BEGIN_BASES" line; reads through "END_BASES".
  // false on a structural error (err says which line); entries parsed before it are kept in out.
  bool ParseSection (std::istream &is, std::vector<Entry> &out, std::string *err = nullptr);
  // Writes BEGIN_BASES..END_BASES; writes nothing when entries is empty.
  void WriteSection (std::ostream &os, const std::vector<Entry> &entries);
  // Finds the "BEGIN_BASES" line in a whole scenario stream and parses it; true and empty out if there is none.
  bool ReadFromScenario (std::istream &is, std::vector<Entry> &out, std::string *err = nullptr);
  ```

- [ ] **Step 1: Write the failing tests** in `Tests/Bases.Doc.cpp`:
  - `RoundTrip`: the three entries from "Section format" above (NEW with VK lights, EDIT without, REMOVE). Write, then parse: equal kinds, planets, names and texts. Write again: identical string.
  - `BodyMarkersSurvive`: a baseText holding lines `END`, `END_OBJECTLIST`, `  END_NAVBEACON`, `BEGIN_BASES` (indented) and a blank last line. After the round trip, `baseText` is identical.
  - `NamesWithSpaces`: `PLANET Proxima b`, `NAME Brighton Beach` round trip.
  - `EmptyWritesNothing`: `WriteSection` with `{}` writes `""`.
  - `MissingEndBasefile`: a NEW entry whose body runs into `END_BASES` → `ParseSection` returns false, `err` is non-empty, and entries before it are kept.
  - `RemoveWithBody`: a REMOVE with `BEGIN_BASEFILE` → false.
  - `CRLF`: input with `\r\n` parses, and the texts hold `\n` only.
  - `ScenarioWithoutSection`: `ReadFromScenario` on a plain scenario gives true and empty.
- [ ] **Step 2: Run, expect a build failure** (`BaseDoc.h` missing): `cmake --build --preset linux-x64-headless-release --target Bases.Doc`
- [ ] **Step 3: Implement** `BaseDoc.{h,cpp}` with the interfaces above. A line reader that strips `\r`. Inside `BEGIN_BASEFILE`/`BEGIN_VKLIGHTS`, only an exact (trimmed) `END_BASEFILE`/`END_VKLIGHTS` line ends the body. Entry fields are `PLANET`/`NAME` lines (trimmed, rest of line). Keywords are case-insensitive, like the rest of Orbiter's cfg parsing.
- [ ] **Step 4: Run** `ctest --test-dir out/build/linux-x64-headless-release -R Bases.Doc --output-on-failure` → all pass.
- [ ] **Step 5: Commit** `Bases: BaseDoc parses and writes a scenario's BEGIN_BASES section (base builder M1)`

### Task 2: Base from text; Planet::RemoveBase

**Files:**
- Modify: `Src/Orbiter/Base.h`, `Src/Orbiter/Base.cpp` (constructor at `Base.cpp:37`, which reads `ifstream ifs` at `:55`)
- Modify: `Src/Orbiter/Planet.h` (next to `AddBase`, `Planet.h:116-128`), `Src/Orbiter/Planet.cpp` (`AddBase` at `:571`)
- Create: `Scenarios/Tests/BaseTextTest.scn`, `Script/Tests/BaseTextTest.lua`
- Modify: `Src/Module/LuaScript/LuaInterpreter/Interpreter.cpp` (test-only bindings, see Step 3)

**Interfaces:**
- Produces:
  ```cpp
  // Base.h
  Base (const char *name, Planet *planet, std::istream &is, const std::string &vkLights); // from BASE-V2.0 text
  const std::string &SourceText () const;   // the text it was made from (stock: the file's contents)
  const std::string &VkLightsText () const; // "" = use Config/VK/Bases/<Name>.cfg as today
  // Planet.h
  bool RemoveBase (Base *base); // detaches, removes its VORs from NavMgr(), deletes it; false if not this planet's or a pad is occupied
  ```
  - Lua (test helpers, `oapi` table): `oapi.base_sourcetext(hBase) -> string`, `oapi.get_navcount(hPlanet)` (if no equivalent exists already).
- Consumes: nothing from Task 1.

- [ ] **Step 1: Write the failing scenario test** `BaseTextTest.scn` (Moon, a DG orbiting). It runs `Script/Tests/BaseTextTest.lua` (the pass/fail/`oapi.exit` pattern of `Script/Tests/DamageSaveTest.lua`). Checks:
  - `StockTextKept`: `oapi.base_sourcetext(oapi.get_basebyname(moon, "Brighton Beach"))` starts with `BASE-V2.0` and contains `Name = Brighton Beach`.
  - `RemoveBaseDropsNav`: this needs runtime removal, which ships in M3. Test it in a C++ path instead: give `Orbiter_server` a test hook env var `ORBITER_TEST_REMOVE_BASE=Moon/Brighton Beach`, applied after planets load. The script then checks that `get_basebyname` is nil and that the planet's nav count dropped by the base's VOR count (1).
- [ ] **Step 2: Run, expect failure:** `ctest --test-dir out/build/linux-x64-headless-release -R Scenario.BaseTextTest --output-on-failure`
- [ ] **Step 3: Implement**:
  - The file constructor reads the whole file into a string, keeps it, and parses from an `istringstream` through one private `void Load (std::istream &is, Planet *planet)`. The text constructor calls `Load` too.
  - All `ifs` uses in the constructor move to `is`. Keep `ifs.clear()` before each `FindLine` as it is now.
  - The text constructor uses `name` for the base name, not the text's `Name` item.
  - `RemoveBase` removes the base's `vor[]` entries from `planet->NavMgr()`. Add `NavManager::DelNav (Nav*)` if it doesn't exist. Then it compacts `baselist` and deletes the base.
  - Add the Lua helpers and the env hook (log line `RemoveBase test hook: <name>`).
- [ ] **Step 4: Run** the scenario test → PASS. Run `ctest -R "Scenario.BasePadsTest|Scenario.AerostatTest|Scenario.BaseBuildingsTest" --output-on-failure` (serial) → PASS. Stock bases are unchanged by the refactor.
- [ ] **Step 5: Commit** `Bases: a base made from text keeps its source; Planet::RemoveBase (base builder M1)`

### Task 3: WorldBases — apply entries at load, write them on save

**Files:**
- Create: `Src/Orbiter/WorldBases.h`, `Src/Orbiter/WorldBases.cpp`
- Modify: `Src/Orbiter/Orbiter.h` / `Orbiter.cpp`:
  - a `WorldBases worldBases;` member and a `WorldBases &Bases ()` accessor;
  - before `g_psys->InitState (ScnPath (scenario));` (`Orbiter.cpp:852`), call `worldBases.Load (ScnPath (scenario), g_psys)`;
  - in `SaveScenario` (`Orbiter.cpp:1786`), call `worldBases.Write (ofs)` right before `g_psys->Write (ofs)`;
  - on session end, call `worldBases.Clear ()`.
- Modify: `Src/Orbiter/CMakeLists.txt`
- Create: `Scenarios/Tests/WorldBasesApplyTest.scn`, `Script/Tests/WorldBasesApplyTest.lua`

**Interfaces:**
- Consumes: `basedoc::Entry`, `ReadFromScenario`, `WriteSection` (Task 1); the `Base` text constructor and `Planet::RemoveBase` (Task 2); `Planet::AddBase`, `Planet::GetBase(name, true)`.
- Produces:
  ```cpp
  class WorldBases {
  public:
      // Reads the scenario's BEGIN_BASES and applies it in file order. Returns the number of entries not applied.
      int Load (const char *scnPath, PlanetarySystem *psys);
      void Write (std::ostream &os) const;              // WriteSection(entries)
      const std::vector<basedoc::Entry> &Entries () const;
      void Clear ();
  };
  ```

Apply rules (in file order):
- **NEW:** the planet must exist and must have no base called NAME. Build `Base(name, planet, istringstream(baseText), vkLights)`, then `AddBase`.
- **EDIT:** the stock base must exist. `RemoveBase` it, then add the text-built base under the same name.
- **REMOVE:** `RemoveBase` if the base exists.
- **On failure** (unknown planet; NEW name taken; EDIT/REMOVE target missing): `LOGOUT_WARN("Bases: <KIND> <planet>/<name> not applied: <reason>")`. Keep the entry so it is written back. Show one notification after load, `oapiAddNotification(OAPINOTIF_WARNING, "Some saved bases could not be placed", "<n> entries, see Orbiter.log")`.
- **Parse error:** the entries before the error are applied, the error is logged, and the rest of the scenario still loads.

- [ ] **Step 1: Write the failing scenario test** `WorldBasesApplyTest.scn`. Its `BEGIN_BASES` holds:
  - NEW Moon `Test Outpost`: `Location` 2 km east of Brighton Beach, one `LPAD1` (as in `Brighton.cfg:135-140`, `POS 0 0 0`, `NAV 132.50`) and one `HANGAR3` (as in `Brighton.cfg:78-83`), plus a `BEGIN_VKLIGHTS` block with one `LIGHT` line;
  - EDIT Moon `Brighton Beach`: the stock text with only its first two `LPAD1` blocks;
  - REMOVE Mars `Olympus`;
  - NEW `Vulcan` (an unknown planet) `Ghost Base`;
  - REMOVE Moon `No Such Base`.

  Ships: A1 DeltaGlider `STATUS Landed Moon`, `BASE Test Outpost:1`. Checks in `WorldBasesApplyTest.lua`:
  - `NewBase`: Test Outpost exists and has 1 pad;
  - `Edited`: Brighton Beach has 2 pads (stock has 6: `grep -c ^LPAD` on `Brighton.cfg` gives 6);
  - `Removed`: `get_basebyname(mars, "Olympus")` is nil;
  - `UnknownTargetsKept`: the log holds 2 `not applied` lines (read `Orbiter.log`), and the test saves to `Tests/WorldBasesApply_out`. The saved file holds 5 entries (count `^NEW$|^EDIT$|^REMOVE$` lines);
  - `PadLanded`: after 5 s at fixedstep, A1's distance to `oapi.get_basepadequpos(outpost, 0)` is < 2 m and its altitude change is < 0.5 m.
- [ ] **Step 2: Run, expect failure:** `ctest -R Scenario.WorldBasesApplyTest --output-on-failure`
- [ ] **Step 3: Implement** `WorldBases` and the three hooks in `Orbiter.cpp`. Before wiring the hook, check in `Orbiter.cpp:760-880` that the graphics client creates planet and base visuals **after** `InitState`. If not, apply right after the planets load instead (Task 5 relies on the client seeing the final base list). Write the order you found into a comment at the hook.
- [ ] **Step 4: Run** the test → PASS. Run `ctest -R "Scenario.BasePadsTest|Scenario.CreateVesselTest|Scenario.DamageSaveTest|Scenario.DamageLoadTest" --output-on-failure` (serial) → PASS.
- [ ] **Step 5: Commit** `Bases: a scenario's BEGIN_BASES applied before its vessels and written back on save (base builder M1)`

### Task 4: Save and load round trip

**Files:**
- Create: `Scenarios/Tests/WorldBasesSaveTest.scn` (a copy of the apply test's bases and ship, without the two bad entries), `Script/Tests/WorldBasesSaveTest.lua`, `Script/Tests/WorldBasesLoadTest.lua`
- Modify: `Tests/CMakeLists.txt`: `Scenario.WorldBasesSaveTest` with `FIXTURES_SETUP WorldBasesRoundtrip`, and `Scenario.WorldBasesLoadTest` running `${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/WorldBasesRoundtrip.scn` with `FIXTURES_REQUIRED WorldBasesRoundtrip`. Follow the `DamageSaveTest`/`DamageLoadTest` pattern at `Tests/CMakeLists.txt:518-525`.

**Interfaces:**
- Consumes: everything from Tasks 1–3. Uses the existing `oapi.savescenario(name, desc)`.

- [ ] **Step 1: Write the tests.**
  - The save script waits 2 s, then `oapi.savescenario("Tests/WorldBasesRoundtrip", ...)`.
  - It rewrites the saved file's `Script` line to `Tests/WorldBasesLoadTest`, as `DamageSaveTest.lua` does.
  - It writes the saved `BEGIN_BASES..END_BASES` block to `Script/Tests/WorldBasesRoundtrip_bases.txt`.
  - The load script checks `NewBase`, `Edited`, `Removed` and `PadLanded` as in Task 3. Then it saves again to `Tests/WorldBasesRoundtrip2`.
  - `ResaveIdentical`: the second save's `BEGIN_BASES` block is byte-identical to `WorldBasesRoundtrip_bases.txt`.
- [ ] **Step 2: Run** `ctest -R "Scenario.WorldBases(Save|Load)Test" --output-on-failure` → it should pass with Tasks 1–3 done. If it fails, fix the cause in WorldBases/BaseDoc. Don't edit the test.
- [ ] **Step 3: Commit** `Bases: save/load round trip test for scenario-carried bases (base builder M1)`

### Task 5: Vulkan client lights from a saved base

**Files:**
- Modify: `Orbitersdk/include/OrbiterAPI.h` + the core implementation next to `oapiGetBasePadCount` (search `oapiGetBasePadCount` in `Src/Orbiter`): `const char *oapiGetBaseVkLights (OBJHANDLE hBase)`, which returns `nullptr` when the base has no own text.
- Modify: `OVP/VulkanClient/VObjects.cpp:4460-4470`: if `oapiGetBaseVkLights(hBase)` is non-null, parse that string instead of opening `Config/VK/Bases/<name>.cfg`. The line parser stays the same; only the source changes (factor the loop into a function taking `std::istream&`).
- Create (build tree only, gitignored like other VK test scenes): `Scenarios/VkTest/worldbase_lights.scn`, the apply-test's Test Outpost at local night, with an external camera on the pad.

**Interfaces:**
- Consumes: `Base::VkLightsText()` (Task 2).
- Produces: `oapiGetBaseVkLights` (M3 and later use it unchanged).

- [ ] **Step 1: Render before the change.** Build the Vulkan target. From `out/build/linux-x64-headless-release`, run `ORBITER_VK_OFFSCREEN=1 ORBITER_VK_SCREENSHOT=/home/jared/projects/orbiter/out/base-builder/wb_before.png ORBITER_VK_SCREENSHOT_FRAME=300 ORBITER_VK_SCREENSHOT_EXIT=1 ORBITER_VK_FRAMETIME=0.016 ./Orbiter -p VulkanClient --fixedstep=0.02 --scenariox="$PWD/Scenarios/VkTest/worldbase_lights.scn"`. Expected: the pad is unlit.
- [ ] **Step 2: Implement** the API and the client change.
- [ ] **Step 3: Render after the change** to `/home/jared/projects/orbiter/out/base-builder/wb_after.png` with the same command. Expected: the saved `LIGHT` shows at the pad, and `Orbiter.log` has no `validation` lines. Also render `Scenarios/VkTest` scenes of one stock lit base before and after. They should match exactly (mean difference 0.000), because stock bases are unchanged.
- [ ] **Step 4: Commit** `Bases: the Vulkan client takes a saved base's lights from the save (base builder M1)`

### Task 6: Milestone close

- [ ] **Step 1:** Run the full suite **serially**: `ctest --test-dir out/build/linux-x64-headless-release --output-on-failure`. Expected: everything that passed before M1 still passes, plus `Bases.Doc`, `Scenario.BaseTextTest`, `Scenario.WorldBasesApplyTest`, `Scenario.WorldBasesSaveTest` and `Scenario.WorldBasesLoadTest`. If `Orbiter.cfg` in the build tree has been truncated (PlanetTexDir missing), restore it from the known-good copy before trusting any failure.
- [ ] **Step 2:** Update the roadmap's M1 row with the landing commit, and the memory note `base-builder.md` with progress and any traps found.
- [ ] **Step 3: Commit** `Docs: base builder M1 landed`
