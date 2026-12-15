# Concept Art → Electric Thruster Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Run the concept-art workflow once (Gemini concepts → user pick → turnaround → procedural build) to add a flyable Hall-effect thruster to the stock kit, then capture the workflow as a project skill.

**Architecture:** A small `Utils/ConceptArt` tool makes concept and turnaround images and a gallery page. The thruster is a new PartKit builder (`parts/engine_hall.py`) in a new `electric` engine family burning a new `krypton` propellant, stored in the existing `bottle` part; Real and Future tech profiles give the realistic and strong versions. The skill is written last, from what the trial actually did.

**Tech Stack:** Python 3 (stdlib urllib for Gemini, Pillow), Blender 5.3 PartKit builders, C++17 Creator (nlohmann json, Catch2 tests), Vulkan client offscreen.

**Spec:** `docs/superpowers/specs/2026-12-13-concept-art-thruster-design.md`

## Global Constraints

- Branch `concept-thruster` from `main`; commit locally, never push until the user says so.
- Gemini key only from `~/.config/gemini_key` through `Utils/ConceptArt/gemini_image.py`; never printed, never on a command line. Model `gemini-3-pro-image`.
- No K2 name, logo or branding in prompts' outputs, part titles, docstrings or decals; REFS link public-domain photos only.
- Kit rules: engine class `hero` (8 000–30 000 tris), stack axis +z with forward node at the origin and the exit plane at z = -length, factory clean (no soot/stain), shared materials, `part_check.py` passes, same bytes on rebuild.
- Family numbers — kit (Legacy) = Real: thrust 1 N (reference engine), Isp vac 1 800 s, Isp SL 100 s, throttle [0.02, 1.0], plume `ion`, twr 0.001, propellant `krypton`. Future: thrust 200 N, Isp vac 3 000 s, Isp SL 100 s, twr 0.2.
- Electrical power is not simulated: the part file carries a `power` figure with the note the solar panel uses.
- Focused tests while working; full serial `ctest` (from `out/build`) only at the end (Task 7). Game checks offscreen (`ORBITER_VK_OFFSCREEN=1`).
- User gates: after Task 1 (pick a concept), after Task 2 (approve the turnaround), after Task 5 (approve the part beside the art). Do not build past a gate without the user's answer.

## Review Focus

1. A Real ship with the thruster: thrust 1 N must not be rounded to 0 anywhere (mass rule text, part file numbers, sheet) — Task 4 tests the mass rule with twr 0.001.
2. Firing in atmosphere at sea level: Isp 100 s gives tiny thrust, never NaN or a negative mass flow — Task 6 checks thrust at 1 atm is positive and finite.
3. A thruster with no krypton on board: no thrust, no crash; a ship with krypton in a shaped tank as well as a bottle feeds from both — Task 6.
4. The plume: `ion` even at Future's 200 N (the client's inference would pick ion only under 5 kN and needs Isp ≥ 15 km/s) — Task 3 asserts the family's plume reaches the thruster's `plume.type`.
5. Gemini failures (429/500, no image in the reply, a refused prompt): the concept tool records the failure per image and the round still produces a gallery of what it got — Task 1 test.

---

### Task 1: Concept round tool and the first round

**Files:**
- Create: `Utils/ConceptArt/concepts.py`, `Utils/ConceptArt/test_concepts.py`, `Utils/ConceptArt/README.md`
- Output (git-ignored): `out/concept/hall_thruster/round1/`

**Interfaces:**
- Consumes: `gemini_image.generate (prompt, images=(), model, aspect) -> (png_bytes, text)`
- Produces:
  - `run_round (out_dir: str, prompts: list[str], style_images: list[str], gen=generate, threads=4) -> list[dict]` — writes `NN.png` (01, 02 …) and `round.json` (`[{n, prompt, file|null, error|null, seconds}]`); resumable (skips existing files).
  - `gallery (out_dir: str, title: str) -> str` — writes `index.html` (numbered images, prompt under each, failures shown as "no image: <error>") and returns its path.
  - CLI: `concepts.py round <out_dir> --brief brief.json [--style img ...]`, `concepts.py gallery <out_dir> --title T`, `concepts.py turnaround ...` (Task 2).

- [ ] **Step 1: Write the failing tests** (`unittest`, no network: `gen` is a fake)
  - `test_round_writes_numbered_images`: fake gen returns a 4×4 PNG; 3 prompts → files `01.png..03.png`, `round.json` has 3 entries with `error` null.
  - `test_round_records_failure`: fake gen raises `RuntimeError("429")` for prompt 2 → `round.json[1]["error"]` contains "429", `file` null, others written.
  - `test_round_resumes`: second call with the same dir calls gen 0 times.
  - `test_gallery_lists_all`: `index.html` contains `01.png`, `03.png` and the failure text.
- [ ] **Step 2:** `python3 -m unittest Utils/ConceptArt/test_concepts.py -v` → FAIL (no module).
- [ ] **Step 3:** Implement `run_round`, `gallery` and the CLI in `concepts.py`. A brief is JSON `{"subject": ..., "variants": [6 short design directions], "style": ...}`; each prompt = subject + one variant + style + fixed rules ("three-quarter view, plain light grey background, no text, no logos, product concept render").
- [ ] **Step 4:** Tests → PASS.
- [ ] **Step 5:** Render a style reference: `out/assetvenv/bin/python Utils/PartKit/partshow.py part engine_h2_vac_20 --views close` (or a Blender render of the kit engine) → `out/concept/hall_thruster/style.png`.
- [ ] **Step 6:** Write `out/concept/hall_thruster/brief.json`: subject "a 20 kW dual-channel Hall-effect thruster for a large satellite bus, krypton-fed, on a gimbal mount", 6 variants (e.g. exposed magnetic circuit; shrouded with radiator fins; nested channels with a centre-mounted cathode; external cathode on a boom; compact with propellant valve block; twin-thruster pod). Run `concepts.py round` then `gallery`.
- [ ] **Step 7:** Publish `index.html` + images as a private artifact (publish_files). Ask the user to pick a number with optional notes. **Gate.**
- [ ] **Step 8: Commit** `git add Utils/ConceptArt && git commit -m "ConceptArt: concept rounds and gallery pages"`

### Task 2: Turnaround of the pick

**Files:**
- Modify: `Utils/ConceptArt/concepts.py`, `Utils/ConceptArt/test_concepts.py`
- Output: `out/concept/hall_thruster/turnaround/`

**Interfaces:**
- Produces: `turnaround_prompt (notes: str, proportions: str) -> str`; CLI `concepts.py turnaround <out_dir> --pick <png> [--notes "..."] [--proportions "..."]` → `sheet.png` (aspect 16:9: front, side, back, orthographic, same scale, plain background) + `turnaround.json`.

- [ ] **Step 1: Failing test** `test_turnaround_prompt_has_views_and_notes`: prompt contains "front", "side", "back", "orthographic" and the notes text.
- [ ] **Step 2:** Run → FAIL. **Step 3:** Implement. **Step 4:** Run → PASS.
- [ ] **Step 5:** Run with the user's pick and notes; proportions from the kit (mount diameter on the kit's ladder chosen to fit the design, e.g. "mounting flange 0.9 m, overall diameter about 0.8 m, length about 0.6 m"). Show the sheet (artifact or image in chat); one redraw allowed if it drifts. **Gate.**
- [ ] **Step 6: Commit** `ConceptArt: turnaround sheets`.

### Task 3: Electric family and krypton propellant

**Files:**
- Modify: `Utils/PartKit/kitdefs.py:106-114` (FAMILIES, PROPELLANTS), `Parts/Stock/tech.json` (`real.families`, `future.families`, the note), `Utils/PartKit/parts/bottle.py:31` (propellant choices), `Src/Orbiter/Creator/ShapeEditUI.cpp:172`, `Src/Orbiter/Creator/HangarSession.cpp:405`, `Utils/PartKit/parts/tank.py:22` (choices)
- Test: `Tests/Creator.Kit.cpp` (near line 2589, the tech profile test; and the kit.json families test)

**Interfaces:**
- Produces: family key `"electric"`, propellant key `"krypton"`; `kit.json` gains them after `partkit.py build` (regenerated in Task 4).

- [ ] **Step 1: Failing tests** in `Tests/Creator.Kit.cpp`:
  - kit families: `kj["families"]["electric"]["plume"] == "ion"`, `["propellant"] == "krypton"`, `["ispVac"] == 1800`, `["throttle"] == json({0.02, 1.0})`; `kj["propellants"]["krypton"]` within 1 of the chosen density.
  - profiles: `(*r)["families"]["electric"]["thrust"] == 1`, `ispVac == 1800`; `(*fu)["families"]["electric"]["thrust"] == 200`, `ispVac == 3000`, `twr == 0.2`.
- [ ] **Step 2:** `cmake --build out/build --target Creator.Kit -j8 && out/build/Tests/Creator.Kit` → FAIL on the new checks.
- [ ] **Step 3:** Add the family and propellant to `kitdefs.py` (krypton density: supercritical krypton at about 150 bar, 300 K — look up and cite the figure in the comment; about 500–650 kg/m³); add both profile entries and a `[thruster]` sentence to tech.json's note; add `krypton` to bottle and tank choices and the editor's propellant list; `HangarSession.cpp` display name "krypton". Regenerate `Parts/Stock/kit.json` the way `partkit.py build` writes it (or run the build of `bottle` which rewrites kit.json).
- [ ] **Step 4:** Rebuild and run `Creator.Kit` → PASS; `python3 Utils/PartKit/part_check.py bottle` → OK.
- [ ] **Step 5: Commit** `PartKit: electric family and krypton propellant (Real 1 N / Future 200 N)`.

### Task 4: The thruster builder

**Files:**
- Create: `Utils/PartKit/parts/engine_hall.py`
- Modify: `Utils/PartKit/proplib.py:22-38` (ENGINES entry, `engine_mass` rule text for twr < 1, a sheet region if it bakes)
- Output (committed build products): `Meshes/Kit/Stock/engine_hall_*.msh`, `Parts/Stock/engine_hall.part` (and pictures), `Textures/Kit/Stock/<sheet>*.dds`, `Parts/Stock/kit.json`, `Parts/Stock/CREDITS.md` if REFS added
- Test: `Utils/PartKit/test_proplib.py` (new, plain `unittest`, no Blender)

**Interfaces:**
- Consumes: Task 3's `electric` family; Task 2's `sheet.png` as reference.
- Produces: part type `engine_hall`, one size (id chosen from the mount, e.g. `m` on a `('mount', 0.9)` flange), thruster point on the exit plane, `power: {watts: 20000, rule: "thrust x exhaust velocity / (2 x 0.6 efficiency), Real", note: "electrical power is not simulated yet: the figure is for the ship's sheet"}`.

- [ ] **Step 1: Failing test** `test_engine_mass_small_twr`: `ENGINES['engine_hall']` exists with family `electric`, thrust 1.0; `engine_mass('engine_hall', frame=False)` returns about 102 kg (1 / (0.001 × 9.80665)) rounded to 5 → 100 or 105, and the rule text contains "0.001" (today's `%d` prints 0).
- [ ] **Step 2:** `python3 -m unittest Utils/PartKit/test_proplib.py -v` → FAIL.
- [ ] **Step 3:** Add the ENGINES entry (thrust 1.0, length / exit / envelope from the turnaround, gimbal from the design, `throttle` [0.02, 1.0]) and make the rule format `%g`. Run → PASS.
- [ ] **Step 4:** Write `parts/engine_hall.py` after the pattern of `engine_fusion.py`: docstring describing the real hardware it is built as (anode channels, magnetic poles and coils, hollow cathode(s), propellant feed and valves, harness, gimbal, mount); REFS: public-domain NASA photos of Hall thrusters (e.g. NASA HERMeS / X3 images on images.nasa.gov), linked only; zones and shared materials; a new 2048 sheet `electric` (eng_small is full) or shared tiling only if detail allows; hulls; the exit plane at z = -length.
- [ ] **Step 5:** Iterate looks with `PROP_FAST=1 out/assetvenv/bin/python Utils/PartKit/partkit.py build engine_hall --device gpu` and a Blender render beside `sheet.png`; then the CPU build `partkit.py build engine_hall` and `python3 Utils/PartKit/part_check.py engine_hall` → OK (budget, hulls, thruster point, DDS maps, credits).
- [ ] **Step 6: Commit** builder, proplib, test and build products: `PartKit: Hall-effect thruster (engine_hall) from concept art`.

### Task 5: Look review against the art

**Files:** output only: `out/concept/hall_thruster/review/` (git-ignored)

- [ ] **Step 1:** `out/assetvenv/bin/python Utils/PartKit/partshow.py part engine_hall_<size> --views hangar,close` (game, offscreen) and a clay + textured Blender render at the turnaround's three views.
- [ ] **Step 2:** Build a review sheet: chosen concept | turnaround | game render | Blender views, plus a written list of where the build departs from the art and why (kit rules, buildability).
- [ ] **Step 3:** Publish as a private artifact; ask the user to approve or list changes. **Gate.** Changes loop back to Task 4 Step 5 (commit each round).

### Task 6: Flyable check

**Files:**
- Create: `Tests/Kit/KitHall/` (a small test ship: probe or pod, bottle with krypton, solar, engine_hall; Real and Future variants as `vessel.def` pieces made with `kitread`/the editor's save) — follow `Tests/Kit/KitPilot` layout
- Test: `Tests/Creator.Kit.cpp` (ship numbers), offscreen flight script under `Tests/Kit/KitHall/`

**Interfaces:**
- Consumes: Tasks 3–4.

- [ ] **Step 1: Failing tests** in `Tests/Creator.Kit.cpp` using the existing `ship (...)` helper (around line 3448):
  - Real ship: the thruster's `thrust` within 1% of 1 N, `isp` within 0.1% of 1800 × g0, `plume.type == "ion"`, tank is the krypton bottle.
  - Future ship: thrust within 1% of 200 N, isp of 3000 × g0, plume `ion`.
  - The engine's part mass equals thrust / (twr × g0) for each level within 1 kg.
- [ ] **Step 2:** Build and run `Creator.Kit` → FAIL until the test ship/catalogue entries exist; then PASS.
- [ ] **Step 3:** Offscreen flight (the `playtest` skill or the Vulkan client directly, `ORBITER_VK_OFFSCREEN=1`, screenshot/exit env vars as in `Tests/Bench`): load the KitHall scenario in LEO, full throttle for 60 s sim time (time warp allowed). Check from the log/flight state: Δv within 2% of thrust × t / mass; krypton used within 2% of thrust × t / (Isp × g0); at 1 atm (a launch-pad variant) thrust is positive and finite; with the bottle empty, thrust is 0 and nothing crashes. Screenshot with the ion plume visible.
- [ ] **Step 4: Commit** `Tests: KitHall ship, Hall thruster flight check`.

### Task 7: The skill, full suite, final review

**Files:**
- Create: `.claude/skills/concept-to-part/SKILL.md` (and any helper references)
- Modify: `Utils/ConceptArt/README.md`, `Utils/PartKit/README.md` (the electric family; engine_hall in the propulsion lane), `Doc/PartKit.md` if it lists families

- [ ] **Step 1:** Load superpowers:writing-skills and follow it: write the skill from the trial's real steps (brief → round → gallery → pick → turnaround → build → review → flyable), the prompts that worked, the pitfalls met (record them in the ledger as they happen), the gates where the user decides, cost per round, and the key-handling rule.
- [ ] **Step 2:** Run the skill's own test as writing-skills prescribes (a fresh subagent given a new part request follows the skill to the first gate without network calls: it should produce a brief and the exact commands).
- [ ] **Step 3:** Full serial suite: `cd out/build && ctest 2>&1 | tail -20` → all pass (note the Orbiter.cfg clobber trap: never `-j`).
- [ ] **Step 4:** Final whole-branch review per the execution skill.
- [ ] **Step 5: Commit** `Skill: concept-to-part workflow; docs`. Do not push.
