# DG-V M5: payload bay, payload window and living module

Design: spec §7, 7.1, 7.2. **Decided by the user 2026-12-22:** optional payloads chosen in a window, loading anywhere the
ship stands landed, living module layout **B** (day benches and a table for four; upper bunks fold down at night). Mock-ups:
review page `dgv-living-module` (scripts `out/baystudy`, not in git).

**Rules:** those of the roadmap. The bay is empty by default; an old scenario or save flies as before. A new payload needs a
file and a mesh, no code. Opus for art. The masses and supplies of the mock-up are placeholders until task 2.

## What the code gives us (checked 2026-12-22)

- `IncludeAttachedMass (true)` counts attached vessels' mass and inertia and the recoil of a release. It does **not** move
  the centre of mass; the DG-V has its own for the aerodynamics (`aeroCentre`, `FlightControl`).
- `FlightControl` takes `GetMass () - propellant` for the empty ship. With payloads counted that puts their mass in the
  ship's core (z 0.544): the payload's mass and place must be taken apart there.
- The engine's gas volumes, links, stores and loads come from one description read at start. A payload that adds some needs
  parts that can be switched in and out, kept in the save lines.
- The Docking page's four cargo keys are modelled but do nothing.
- The bay is 2.5 m wide between its walls, about 1.94 m between frames and door mechanism, 1.72 m high.

## Airlock and passage: one chamber

The metre between the cabin (z 3.98) and the bay (z 2.9) is empty and the simulated airlock (3 m³) has no place yet. It
becomes that chamber, with a door to the cabin (new, in the rear wall) and one to the bay.
- No living module: the bay door is the airlock's outer door.
- Living module aboard: the bay door opens into the module; the chamber is the passage. Going outside is then by the cabin's
  top hatch, with the module's door shut to keep its air.
- The bay door is locked while the space behind it has no air, and the module cannot be unloaded until it is shut.

| # | Task | Delivers | Test |
|---|---|---|---|
| 1 | Bay model (no Orbiter) **done** | sections 1 to 5, at most four payloads, what fits where, mass, centre of mass, days of supplies | Catch2, from the rules of spec §7.2 |
| 2 | Payload files **done** | one JSON each, with its line drawing from above and from the side, read from a folder; the six of the first set; bad files refused with a reason | Catch2; every shipped file loads and fits |
| 3 | Payload vessels **done** | crates, satellite, module, tank, supply pack as attached vessels; mass counted; `aeroCentre` with the payload | scenario: thrust and mass right, empty bay flies exactly as today |
| 4 | Balance limits **done** | takeoff, flight and landing at both ends of the range, tanks full and empty; limits measured, not guessed | `DGVTakeoffTest`, `DGVAeroTest` loaded |
| 5 | Systems parts **done** | module's air volume, link and loads; supply pack's oxygen; tank's hydrogen; food and water as stores | Catch2 on the shipped file: four people for a week; save and load |
| 6 | Release **done** | cargo keys: arm, release by spring; doors open; fixed payloads refused | scenario: separates cleanly, recoil right; `Input.DGVPanel` |
| 7 | Payload window **done** | **a schematic of the real bay, not abstract slots** (user, 2026-12-22): line drawing from above and from the side with hull, bay frames, doors, airlock and cabin seats, the payloads drawn to scale, dragged or clicked; as in the mock-up; button on the Docking page, hotkey second; only shows in flight | input test: load, apply, undo, refused in flight |
| 8 | Unload on the ground **done** | crate set down beside the ship and taken up again; saved | scenario: unload, save, reload, load |
| 9 | Rear wall, airlock chamber **done** | cabin door, chamber, bay door, their switches | door logic by Catch2; clicks |
| 10 | Living module art | layout B, day and night, view from inside | done, look accepted by the user 2026-12-22 (with satellite, crates, tank, pack) |
| 10a | Living module lights (user, 2026-12-22) | normal and emergency lamps, each with its key | done with task 10 |  |
| 10b | EVA: airlock in the nose (user, 2026-12-22: in place of an airlock payload) | the chamber behind the docking ring, from the cabin's front wall to the collar (shape: `dgv_nosevessel.py`; 2.6 m3 with the collar out), the wheel well's roof slimmed for it; inner hatch behind the panel, up under the roof; outer hatch: the port's, eight petals that ride on the ring; two suit lockers in its sides; the deck under the panel lowered. Cabin vent as a backup, for at most the two people with suits; nitrogen store (32 kg, about three fillings) with the O2 regulator's switch. No outer hatch while docked or with the nosecone shut | Catch2 on the shipped file; `DGVNoseLockTest`; look (user) |
| 10c | Move about the cabin (user, 2026-12-22) | the camera floats (in space) or walks (with weight; user) through cabin, chambers and module and does not pass through walls or furniture; things to click: doors, lockers, drawers, lamps, table, beds, tap, cups, washroom, suit lockers. Built on `Src/Person`, which knows no ship, so that a larger first-person mode (EVA; user: later) can use it | Catch2 on the collision (no leak out of the hull, no way through a shut door); clicks; playtest |
| 11 | Satellite systems **done** | the engine's second user: battery, solar, loads | long run, attached and free |

Tasks 1 and 2: `Src/Systems/PayloadBay.{h,cpp}`, `Config/DeltaGliderV/Payloads/*.json`, `Systems.PayloadBay`. The mock-up of the window was
polished and its design approved by the user 2026-12-22.

Tasks 3 and 4: module `DgvPayload`, classes `DGV_<id>`, stand-in meshes (`payload_standin.py`), `Scenario.DGVPayloadTest`,
`...LoadTest`, `...FlightTest`. All 628 possible loads lie within the centres of mass and mass flown there: the window's
balance bar is z -1.26 to -0.60, and no load of the first set is refused for balance. Not done: a load changed during a
recording is not played back (task 7). Found on the way: the main engines pushed 5 cm below the centre of mass and pitched the
ship up in a burn; now through it. A payload needs a class file besides its own file and mesh.

Task 5: the module's air, fan and load are in the shipped `systems.json`, switched by the control `module`, which the ship
sets while a payload `atAirlock` is aboard (no engine parts that come and go). New in the engine: `fans` (a link only levels
the pressure, so CO2 never mixed) and stores of kind `food` (person days, no mass). Payloads keep their own contents
(`BayItem`) and top up the ship's o2, food and main tank. For task 9: the link cabin-module has no door yet. For task 10: the
module has no thermal node of its own (its heat goes to the cabin's). Running out of food has no effect on the crew.

Task 6: `ArmCargo`, `ReleaseCargo` (controls `cargo_arm1..4`, so replays and saves have them), `Scenario.DGVReleaseTest`,
clicks in `Input.DGVPanel`, a window per slot on the Docking page (220 x 64: the panel's atlas is full, a taller one finds no
room). Core change: collision hulls stay in the mesh's rest pose, so an open bay door still collides where it shuts; a payload
just released now counts as apart only after a second without overlap. A payload that comes back later (or any other vessel)
still meets the shut doors: matters for putting a satellite back.

Task 7: `DgvPayloadWindow`, drawn from `DgvBayLines.h` (the hull's outline) and the payload files' drawings. A changed load is a
copy of the bay whose items know where they came from (`BayItem.from`), so stores and vessels are kept; recorded as `PAYLOAD`
events. The key is the viewer's BAY key again beside a printed PAYLOAD (atlas full). Core: a playback now ends with the last
vessel's track, not the first (a payload taken off in a recording ended it); a DETACH event's speed is read (it was always 0).

Task 11: `DgvSatellite`, `Systems/satellite.json`, `Systems.Satellite`, `Scenario.DGVSatelliteTest`. New in the engine: solar panels
that turn about an axis, a plug (`external`), walls round a ship (`wallTemp`, the closed bay); `SystemsHostMfd` serves any
vessel with a `SystemsHost`. Its systems stand still while neither it nor its ship is flown (the user's rule for all ships).

End: full serial ctest with M6. Out of scope: catching a satellite again, a manipulator arm, store transfer between docked
ships (moved to after M6 unless the user wants it sooner).
