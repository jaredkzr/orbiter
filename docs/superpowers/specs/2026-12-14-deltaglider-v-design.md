# DeltaGlider V and the ship systems engine — design

Date: 2026-12-14. Status: approved 2026-12-14; revised 2026-12-15 for the hull pick (nuclear power and propulsion, large bay, radiator) — revision approved 2026-12-15.

## Intent

Ships in Orbiter should feel alive to operate: they have state you manage,
switches and dials you set, and power, heat and air that you have to keep
in balance. The target is a light study-sim feel ("enough to make the ships
feel more alive"), **not** DCS-style textbook depth.

The vehicle for this is a new ship, the **DeltaGlider V** (class
`DeltaGliderV`): the Delta-glider's silhouette on a new hull, built from
scratch with the concept-art workflow. It is the testbed and showcase for
the new systems. **The stock Delta-glider is never touched.**

The systems themselves are not DG-V code: they live in a reusable **ship
systems engine** that the DG-V is the first user of, so that other ships
(and later the Creator's def ships) can get power, heat, cabin air and
payload handling too.

Success looks like: a pilot boards a cold-and-dark DG-V on a pad, brings it
up with switches on the 2D panel (battery, buses, avionics, coolant, then
the reactor start-up), flies to orbit, deploys the radiator, opens the bay
and deploys a satellite, watches cabin O₂/CO₂ and temperature while keeping
the reactor's heat in balance with the radiator,
deorbits, lands at a base, unloads a cargo crate onto the pad, and can come
back later and load it again. Or presses "quick start" and just flies.

## User decisions (2026-12-14)

| Topic | Decision |
|---|---|
| Focus | Systems that enrich vehicles: state management, electrical, thermal, switches and dials. Not textbook depth. |
| Testbed | A new vessel, DeltaGlider V, with the DG's silhouette. The stock DG is not modified. |
| Hull | Built **from scratch** with the new asset workflow (concept art → user pick → scripted Blender builder → look review). Not the shelved Oct-2026 overhaul mesh. |
| Life support | Simplified: **O₂, CO₂, pressure, temperature** only. No water, food, N₂. |
| Resources / inventory | In scope (see §6). |
| Payload bay | Small bay *(superseded 2026-12-15: large bay)*. Two jobs: **deploying satellites** and **delivering cargo and supplies to bases**. |
| Cargo at a base | **Option B**: unloaded crates become objects on the ground at the base, visible and re-loadable. The base itself does not change (no base stores). |
| Cockpits | Both 2D and 3D. Order: **basic 3D + full-featured 2D first**, then the detailed 3D cockpit afterwards. |
| Consequences | A **"Systems failures" game option** (like the Damage option). Off: warnings only, nothing is harmed. On: escalation up to crew incapacitated: controls lock with a clear message saying why; the flight is over, the player reloads. Quick start is **not** a mid-flight fix. |
| Endurance | A quick-started DG-V lasts **weeks** on its O₂ and power without resupply (2026-12-15: the reactors last years; O₂ and RCS propellant set the limit): Moon trips comfortably, a long Mars transfer at the edge. |
| Unflown ships | Systems run **only on the ship being flown**. Other engine ships hold their systems state until the player switches to them (then resume; no catch-up). |
| Architecture | **Approach C**: a shared systems engine; the DG-V is a C++ module using it and owns its cockpits; a `vessel.def` binding comes later. |

## User decisions (2026-12-15, hull pick)

| Topic | Decision |
|---|---|
| Hull | **Concept 5** (`out/concept/dgv_hull/round1/05.png`), redrawn as `round2/a.png` + `turnaround_a/sheet.png`: rugged working ship, side-hinged double bay doors, gold-foil bay. |
| Era | A **near-future nuclear** spacecraft. **No solar panels** on the DG-V. |
| Payload bay | The concept's **large** bay (about 5 m × 2 m) replaces the small 2.5 m bay. |
| Radiator | **Deployable, two panels** hinged at the spine behind the bay, raised in a shallow V (option A), white ribbed, about 4 m × 2 m each. |
| Power | The two main engines are **bimodal nuclear thermal rockets**: idling, their reactors make the ship's electricity (closed Brayton loop); thrusting, they heat hydrogen. No separate power reactor. |
| Hover and retro | **Nuclear** too: hot hydrogen from the same two reactors, valved to the hover and retro nozzles. |
| RCS | **Chemical**, its own tank. |
| Fuel cells | **Dropped** on the DG-V (battery + reactors). The engine keeps fuel cells, APU and solar for other ships (the sample satellite uses solar). |

## Goals

1. A ship systems engine: electrical, thermal, cabin atmosphere (O₂, CO₂,
   pressure, temperature), resources/inventory, payload slots. Data-described
   per ship, testable offline (no game running), saved in scenarios.
2. The DG-V: a new flyable vessel with a new hull, using the engine for all
   of the above, with cold-and-dark start and quick start.
3. A full-featured 2D panel and a basic 3D virtual cockpit, then a detailed
   3D cockpit.
4. Satellite deployment from the bay and cargo crates unloaded to / loaded
   from the ground at bases.

## Non-goals

- Modifying the stock DeltaGlider (code, meshes, configs, scenarios).
- Base-side resources: bases get no stores, no consumption, no economy.
- Water, food, nitrogen, crew health as individuals, medical simulation.
- Wire-level electrical (breakers per circuit, voltage drop, AC/DC
  conversion), fluid-loop thermal (pump curves, coolant flow per pipe).
- Random failures in this project (state-driven warnings only; see §4.5).
- Radiation: crew dose, shielding mass, activation, exhaust contamination
  of the ground under hover. The reactors are heat and power sources only.
- Reactor physics: neutronics, xenon, fuel burn-up, meltdown. Over-temperature
  makes the reactor scram and refuse a restart until it cools; nothing more.
- Hydrogen boil-off (may come later as a tank-heat effect).
- Converting other stock ships to the engine.
- The `vessel.def` binding for the engine (planned as a follow-up, see §9;
  the engine must not block it).

## Anti-goals (would make this a failure even if it works)

- **A chore.** Systems that demand constant babysitting, or a start-up
  that can't be skipped. Quick start must always be one action.
- **Opaque death.** The ship stops working and the pilot can't tell why.
  Every consequence is preceded by a visible, readable warning.
- **DG-V-only systems.** Systems logic written into the DG-V module so no
  other ship can use it.
- **Breaking the stock DG** or any existing ship or test.
- A hull that reads as a different ship. The silhouette must say "Delta-glider".

## Constraints

- Linux/Vulkan only target ([[vulkan-only-target]]): no D3D9 work, VK-only
  visual features are fine.
- The Vulkan client stays MIT: no copying from LGPL D3D9Client code.
- Asset workflow: `.claude/skills/concept-to-part` stages and gates
  (concept round → user pick → turnaround → scripted builder → review
  sheet → user look approval). The art is reference, never geometry. Never
  cross a gate without the user.
- Agents: at most 2 at a time, no sub-agents ([[feedback-agent-count]]).
- Git: work on feature branches, push them to origin freely; **ask before
  any merge into or push to main**. No CI; verify locally; full serial
  ctest only at feature end.
- Visual target is real photographs ([[visual-target-photos]]).

## Approaches considered

| | Approach | Trade-off | Verdict |
|---|---|---|---|
| A | DG-style C++ module, all systems inside the DG-V | Fastest to a rich DG-V; but systems are locked into one ship | Rejected: works against "enrich vehicles in the simulator" |
| B | All data: DG-V as a `vessel.def` ship, systems added to the format | Every def/Creator ship gets them; but def ships have no VC yet and a full 2D panel/thermal model is hard as pure data; long wait | Rejected for now; becomes the follow-up binding |
| C | Shared systems engine + DG-V as a C++ module using it | Rich DG-V soon and reusable systems; costs an engine boundary up front | **Chosen by the user** |

## Design

### 1. Architecture

```
  Src/Systems/            (new static library "OrbiterSystems", pure C++,
   ├ model                 no OAPI: the simulation of buses, heat nodes,
   ├ io (JSON)             cabin gas, stores, slots; step(dt, env)
   └ state (save/load)
        ▲   linked by
        │
  Src/Vessel/Common/       adapter: fills Environment from OAPI each step
   SystemsHost             (sun dir, planet IR/albedo, atm p/T/ρ, airspeed,
                           heat from thrusters), maps scenario lines
        ▲
        │
  Src/Vessel/DeltaGliderV/ the ship: mesh, animations, thrusters, aero,
                           2D panel, VC, keys; reads/writes engine state
  Vessels/DeltaGliderV/    systems.json (the ship's systems description)
```

- The **engine** has no dependency on Orbiter: it is stepped with a time
  step and an `Environment` struct, and answers queries (bus voltage, node
  temperatures, cabin partial pressures, warnings). This keeps it testable
  with Catch2 at high speed (hours of sim in milliseconds) and reusable by
  the core later.
- The **systems description** is a JSON file per ship (nlohmann/json is
  already vendored): components, their bus, their heat node, their gas
  volume, numbers. The DG-V's file lives beside its other data.
- The **host adapter** (in `Src/Vessel/Common`, beside `Instrument.h`'s
  `Subsystem`; there is no `ComplexVessel` base, the stock DG derives from
  `VESSEL4` directly, so the adapter defines its own host base) turns OAPI state into the Environment and
  hooks thruster/animation gates (e.g. "RCS valves need bus A").
- The **DG-V module** follows the stock DG's structure (subsystems, panel
  elements, VC areas) but calls the engine for all systems behaviour.

### 2. Electrical (§ engine)

- **Sources**: battery (capacity Wh, charge/discharge rate, state of
  charge), **reactor** (2026-12-15, see §2.1), fuel cell (consumes O₂ + H₂ from stores, makes power and heat;
  start-up time), APU (burns main propellant; ground/low-alt use), solar
  panel (area, efficiency, sun angle; on the DG-V: the radiator panel's
  back or a deployable array, the hull concept decides; 2026-12-15: the DG-V
  has no solar; its sources are two reactors and a battery).
- **Buses**: a small number of named buses (DG-V: Main A, Main B, an
  Essential bus). Sources and buses connect through switches; a bus tie
  can join them.
- **Loads**: each consumer declares power draw (W) per mode, its bus, and
  its heat node. Loads are on/off (some with levels). When a bus can't
  supply its loads the bus browns out, then sheds: loads in a declared
  priority order go dead.
- **Consequences** a pilot sees: dead MFDs/HUD, RCS/hover/main engine
  valves dead, gear/doors won't move (hydraulics), no lights, fans/scrubber
  stop (→ life support), coolant pump stops (→ thermal).
- **No** per-circuit breakers, no voltage drop modelling, no AC/DC.

#### 2.1 Reactor (bimodal nuclear thermal) — added 2026-12-15

A generic engine source, written for the DG-V's two main engines but not
DG-V code.

- **States**: shut down → starting (needs its bus powered for the drum
  drives and the converter motoring; a few minutes) → online → shut down
  again by its switch, or **scrammed** automatically by over-temperature.
- **Power mode** (idling): makes up to `maxPower` W electric through a
  converter of `efficiency` (≈ 0.2–0.3); the rest of the reactor's thermal
  power is waste heat into its thermal node, which the coolant loop carries
  to the radiator.
- **Thrust mode**: the host passes each reactor's thrust demand (main +
  hover + retro flow, 0..1). Hydrogen flow carries the reactor heat away,
  so while thrusting the waste heat leaves with the propellant and full
  electric power is available. The reactor reports the thrust it can give
  (0 unless online; a ramp limit from idle to full), and the host scales
  the main, hover and retro thrusters by it.
- **Heat limit**: above a derate temperature the electric output falls
  linearly to zero at the scram temperature, so a stowed radiator or a
  dead coolant pump means **less power**, then a scram. The derate is
  warp-stable (at long steps the output is chosen so the step ends at the
  derate temperature, like the heater planning).
- **Decay heat** after shutdown or scram (Way–Wigner, a few % of the
  power before, falling over hours, integrated exactly over each step):
  the coolant loop and radiator must keep running after a scram.
- **No fuel store**: the reactors last years.
- **Cautions/warnings**: REACTOR START (starting), REACTOR HOT (derating),
  REACTOR SCRAM (warning), REACTOR OFF when its bus wants power.

### 3. Thermal (§ engine)

- A **lumped node network**: a handful of nodes (DG-V: hull upper, hull
  lower, wings, cabin, avionics bay, engine bay, propellant, radiator;
  2026-12-15: plus a node per reactor),
  each with heat capacity, conductances between them.
- **Inputs**: sun and planet IR/albedo on each surface node (area,
  absorptivity, facing), convection with the atmosphere, aerodynamic
  heating at speed (reentry), heat from every powered load and the engines.
- **Outputs**: radiation to space (emissivity, area), the radiator (deploy
  state, facing; dumps far more when open and in shade). On the DG-V the
  radiator is sized for both reactors' waste heat at full electric power;
  stowed (ascent, reentry, atmosphere), it sheds only a fraction, so the
  reactors derate until it is deployed in orbit. The host refuses to
  deploy it in dense atmosphere (dynamic pressure limit).
- **Coolant loop** as one "active transfer" between nodes, pumped (needs
  power), not a fluid model. Heaters as electrical loads with a thermostat.
- The stock DG's `ThermalSubsys.cpp` is read as a **reference** for the
  physics and orders of magnitude; the engine's model is written fresh and
  generalised (nodes from data, not hard-coded compartments).
- **Consequences**: avionics over-temp warning then trip-off; cabin too
  hot/cold (→ crew warnings); propellant cold-soak warning (optional);
  overheating at reentry as a warning, not a destruction model (the
  existing damage system keeps owning structural failure).

### 4. Cabin atmosphere / life support (§ engine)

Gas volumes: **cabin**, **airlock** (and the outside). Each holds O₂ and
CO₂ partial pressures plus an inert fill so total pressure is meaningful;
temperature comes from the thermal node of that volume.

- **O₂**: from O₂ stores (also feeding a fuel cell, on ships that have one) through a regulator
  that holds a set cabin O₂ partial pressure (powered).
- **CO₂**: crew produce it; a scrubber (powered, with a fan) removes it;
  scrubber capacity can saturate (a consumable cartridge count is a
  cheap "resource" — builder's call whether v1 has cartridges).
- **Pressure**: leaks (small), venting (valve), airlock cycling, hatch
  open to outside (equalises), dock open to another vessel (equalises
  with it if that vessel also runs the engine; otherwise treated as
  sealed). The DG's existing airlock/hatch/valve behaviour is the reference.
- **Temperature**: the cabin thermal node; cabin fan + heater/cooler.
- **Crew**: a crew count (from the scenario / Creator); rates per person
  (O₂ use, CO₂ make, metabolic heat). Not individuals.

#### 4.5 Warnings and consequences

Every system publishes **cautions** (amber) and **warnings** (red) with a
short readable text, e.g. "BUS A LOW", "AVIONICS HOT", "CABIN CO₂ HIGH",
"CABIN PRESS LOW". A master caution/warning lamp on the panel and VC, a
caution list display, and audio cues through the existing audio engine.

Escalation for life support (only with the **Systems failures** option on;
off = cautions and warnings only, crew never harmed, but dead buses still
kill their loads): caution → warning → crew impaired (HUD/MFD greyed, a
banner; recoverable by fixing the cause) → crew incapacitated (controls
stop responding; the flight is over; a clear message says why; the player
reloads). Thresholds are the builder's, from real human limits (e.g. CO₂
and O₂ partial pressures, cabin temperature), with time to react at each
step. Quick start never restores a ship mid-flight.

### 5. Controls, start-up and quick start

- Every system has switches and/or dials, all driving engine state.
- **Cold and dark**: the DG-V can start fully powered down (scenario
  option). A short, logical power-up sequence (≈ 8–15 switch actions):
  battery → essential bus → avionics → fuel cells → main buses →
  coolant/life support → engine valves. DG-V (2026-12-15): battery →
  essential bus → avionics → coolant pumps → reactor 1 and 2 start (minutes,
  on battery) → main buses → life support → engine valves; radiator deploy
  after orbit insertion.
- **Quick start**: one action (a panel button + a key) runs the sequence
  instantly. New DG-V scenarios default to a *running* ship; cold and dark
  is a separate scenario.
- A **checklist** page (on an MFD or a panel card) lists the sequence with
  live ticks.

### 6. Resources and inventory

- **Stores**: named quantities a ship carries: main/RCS propellant
  (Orbiter tanks remain the propellant truth; the engine mirrors them), O₂,
  H₂ (fuel cell), battery energy, scrubber cartridges (if used). DG-V
  (2026-12-15): main propellant is liquid hydrogen (Orbiter tank) feeding
  main, hover and retro; RCS has its own chemical propellant tank; O₂ store
  for the cabin; no H₂ store. The
  engine owns the non-propellant stores and their mass, which is pushed
  into the vessel's mass each step.
- **Inventory** = stores + bay contents. A ship-status MFD page (or 2D
  panel page) lists all stores with levels and the bay with each item's
  name, mass and contents label.
- **Transfer** between docked vessels that both run the engine: O₂, H₂,
  propellant (propellant also with any vessel, via tanks). Not with bases
  (bases have no stores, by decision).

### 7. Payload bay

- A bay on the DG-V's back, with powered (hydraulic) doors. 2026-12-15: the
  **large** bay of concept 5, about 5 m × 2 m, side-hinged double doors:
  one medium satellite or 4–6 crates.
- **Slots**: the bay has a few attachment slots (Orbiter attachments).
  What sits in a slot is a separate **vessel**; its mass and CG count
  toward the DG-V while attached (Orbiter does this for attachments; the
  engine records it in the inventory).
- **Satellite deploy**: doors open → select slot → arm → release with a
  small spring push (a few cm/s, along the bay normal). The satellite then
  flies as its own vessel. A sample small satellite class is included.
  *(My call)*: the sample satellite is the **engine's second user**:
  uncrewed config with battery, solar, a couple of loads and thermal nodes,
  no cockpit. It proves the engine is not DG-V-only; its status shows on
  the DG-V's bay page while attached (fed by the DG-V's power if
  connected) and in a generic systems MFD once free.
  Re-capture in orbit is **out of v1** (left possible).
- **Cargo crates**: a new small vessel class (`CargoCrate`, likely a def
  vessel: mesh + mass + a contents label; sizes small/medium). Crates
  carry a label and mass only; they don't feed ship systems (option B).
- **Unload at a base**: landed, doors open → "Unload" a slot → the crate is
  detached and set down on the ground beside the ship (placed, not
  dropped through physics), where it stays as a landed vessel saved with
  the world. **Load**: a crate within reach of a landed DG-V with doors open
  can be loaded into a free slot. Reach and how the crate moves (instant
  vs. a short animated hoist) are the builder's call; a manipulator arm
  is out of scope.
- Works anywhere, not only at bases (a crate set down in a field stays
  there).

#### 7.1 Living module (user, 2026-12-22)

For the pilot and three passengers on a trip of a week. The cabin alone has about 8.7 m³ (2.2 m³ each); the module adds
about 8.4 m³: 2.85 x 1.84 x 1.62 m inside, measured in the grey mock-up between the bay's frames and door mechanism.

- A payload like any other: about 3 m long, the bay's full width, at the front of the bay (sections 1 to 3 of 7.2). The rear 2 m
  (about 7.5 m³) stay free for cargo. Left out, the whole bay is free.
- Reached from the cabin's aft door by a passage through the 1 m between the cabin's bulkhead (z 3.9) and the bay (z 2.9).
  The cabin's rear wall is solid today: the door and the passage are part of this work; it must not take room from the bay, and the airlock's place there must be settled with it.
- **Layout B, day and night (picked by the user 2026-12-22).** Front: a closed toilet and wash cubicle on one side, the
  galley on the other. Rear: by day two benches and a table for four; by night the table stows, the benches widen and an
  upper bunk folds down on each side.
- Its air joins the cabin's (a gas volume and a valve link in the systems), and it draws power and cooling from the ship.
- Supplies for 28 person-days (estimates): oxygen 24 kg (the ship holds 60), water 100 kg, food 50 kg, 1 to 1.5 m³ stowed.
- It moves the centre of mass forward: check takeoff rotation and landing flare with it aboard and the rear sections empty.

#### 7.2 Payload options and the bay's window (user, 2026-12-22)

**Decided by the user:** the living module is optional; the bay takes various payloads; a configuration window changes
what is in it. The design below was approved the same day; payloads can be loaded anywhere the ship stands landed.

- The bay counts as five sections of 1 m. A payload takes one or more in a row; at most four payloads, one for each
  release key on the Docking page. (Four equal slots of 1.25 m do not fit a 3 m module and 2 m of cargo.)
- Payloads are data: a file each (name, mesh, length, mass, centre of mass, what it adds: gas volume, stores, loads,
  bunks; whether it can be released). A new payload needs a file and a mesh, no code in the DG-V.
- First set: living module (3), satellite (2), cargo crate small (1) and medium (2), supply pack with oxygen and water
  (1), extra hydrogen tank (2). The bay is empty by default.
- The window (ImGui, like the stock DG's controls): a schematic of the bay from above and from the side with the payloads to scale (user, 2026-12-22), the list of payloads that fit,
  mass and centre of mass against the limits, days of supplies for the people aboard. Changes apply together.
  Opened by a button on the Docking page and from the vessel's function list (hotkey secondary).
- Changes only when landed and stopped, with the bay doors open; in flight the window only shows. Fixed payloads
  (living module, tank) are never released in flight. The living module cannot be removed while the passage is open.
- Saved in the scenario; an old scenario without the lines has an empty bay.

### 8. The DG-V vessel

- **Hull**: new, from scratch, via concept-to-part stages adapted to a
  whole vessel: brief + round of concepts → user picks → turnaround →
  scripted Blender builder (in the style of `Utils/PartKit` /
  `Utils/BlenderMsh`) → review sheet → **user look approval**. Must
  carry: DG silhouette, payload bay with doors, radiator, airlock/top
  hatch and dock, gear, RCS, main/retro/hover engines, scram optional
  (builder's call; default **no scramjets**, like DGDef), solar area if
  chosen. 2026-12-15: concept 5 + two-panel V radiator, no solar, reactors
  enclosed in the rear fairings (only the nozzles show). Interior for the VC: a cabin consistent with the exterior.
- **Flight model**: DG-class performance (mass, thrust, aero) as a
  starting point; adjusted for the bay and systems mass. 2026-12-15: main,
  hover and retro burn liquid hydrogen through the reactors and need them
  online; **DG-class numbers** (user decision 2026-12-15).
- **Plumes**: hydrogen exhaust from a nuclear engine is nearly invisible
  (faint, no smoke); the look is checked against references in M3.
- **Damage**: parts declared for the existing destruction system (nose,
  cockpit, wings, engine pods, bay doors, radiator, gear…).
- **Sound, lights, plumes**: through the existing audio/plume systems;
  plus fans, pumps, relays and warning tones from the systems.
- **Scenarios**: pad (running), pad (cold and dark), orbit with satellite
  in bay, base with crates in bay, and a short "first flight" checklist
  scenario.

### 9. Cockpits

- **2D panel, full-featured** (first): all system switches/dials, bus and
  source meters, thermal readouts, cabin O₂/CO₂/press/temp, master
  caution/warning + caution list, bay and slot controls, plus the flight
  instruments and MFDs. Several panel pages (main, overhead/systems,
  bay/payload) like the stock DG's multi-panel layout. Art direction: the
  Creator panels' approved **relit photographic** style (ART-SPEC v2,
  grey classic) — how a C++ module uses that art is the builder's call.
- **3D VC, basic** (first): seat, cabin, canopy view, MFDs, HUD, the
  flight-critical controls clickable, master caution lamp; systems
  switches may be simple placeholders.
- **3D VC, detailed** (later phase): modelled panels with every 2D control
  reachable in 3D; its own concept/look gates.

### 10. Saving and testing

- Engine state (switch positions, store levels, node temperatures, gas
  pressures, slot contents) saved per vessel in scenario lines; round-trip
  tested.
- **Replays** *(my call)*: every switch/control change goes through one
  engine entry point and is recorded as a playback event (like JETTISON);
  on playback the engine re-simulates from the recorded start state plus
  events, so panels, doors and dead/live MFDs replay correctly. Designed
  in phase 1, not retrofitted.
- **Engine unit tests** (Catch2, offline): power balance and shedding,
  battery drain to empty, thermal steady states (sun vs. shade, radiator
  open/closed), reentry heating trend, CO₂ build-up with scrubber off,
  airlock cycling, O₂ consumption over a day, save/load.
- **Scenario tests** (headless): cold-and-dark → quick start → systems
  nominal; bus loss kills RCS; satellite deploy separates cleanly;
  unload crate at a base then reload; save/reload mid-flight with
  systems state intact.
- **Playtests** with the `playtest` skill at the end of each phase.

## Phasing (for the plan)

| Phase | Content | Gate |
|---|---|---|
| 0 | Hull concept round + pick + turnaround (runs alongside phase 1) | **User picks concept; approves turnaround** |
| 1 | Systems engine: electrical, thermal, cabin air, stores, warnings; unit tests | — |
| 1b | (2026-12-15) Reactor source in the engine (§2.1) | — |
| 2 | DG-V module on a placeholder mesh (stock DG mesh copied, or a block-out): flight model, engine hookup, quick start/cold-dark, scenario tests | — |
| 3 | Hull builder + review sheet → DG-V on its real mesh; damage parts | **User look approval** |
| 4 | Full 2D panel (all pages) + basic 3D VC | **User look review of panels** |
| 5 | Payload bay: slots, satellite + deploy, CargoCrate, unload/load | **One combined user look review of the satellite + crate meshes** (my call: simple builder-made assets, no concept rounds); playtest |
| 6 | Acceptance playtest (the success story above) | User |
| 7 | Detailed 3D VC (own concept + look gates) | **User look approval** |
| later | `vessel.def` `systems` block so def/Creator ships can use the engine | separate design |

## Stepping and time warp

- Only the **flown** ship steps its systems (user decision). Switching to
  another engine ship resumes its systems from its held state.
- The flown ship's engine must stay stable at any time warp: sub-step or
  use a stable (implicit / clamped) integrator so 10⁴–10⁵× warp neither
  explodes nor skips events; consumables use exact rate × dt.
- Sizing: consumables for **weeks** of quick-started operation (user
  decision); the systems file documents the numbers.

## Open questions for the user

- ~~(2026-12-15) Performance realism~~ — **decided 2026-12-15: DG-class
  numbers** (an advanced nuclear engine, fictional like the stock DG's), so
  the DG-V flies pad → orbit → base as in the success story. A real nuclear
  thermal rocket could not reach Earth orbit at this size.

Earlier: none left after the builder check (2026-12-14). My calls the user may
override: replay via recorded control events; the sample satellite is the
engine's second user; satellite + crate meshes are simple builder-made
assets with one combined look review.

## Left to the builder

- Exact component numbers (battery Wh, fuel cell kW, node capacities,
  O₂ use per person) — calibrated to real spacecraft orders of magnitude
  and documented in the systems file.
- Engine API shape, JSON schema details, scenario line format.
- How the 2D panel renders (stock DG mesh-panel technique vs. reusing
  Creator panel code).
- Crate load/unload motion and reach.
- Whether v1 has scrubber cartridges.
