# Ship systems engine (format 1)

A ship's electrical power, heat, cabin air, stores and warnings, simulated by
`Src/Systems` (static library `OrbiterSystems`, namespace `osys`). The engine
has no Orbiter dependency: it is stepped with a time step and an
`Environment`, driven by named controls, and queried for state. A host (a
vessel module; see "Using it from a vessel") feeds it from Orbiter.

Design: `docs/superpowers/specs/2026-12-14-deltaglider-v-design.md`.
Tests: `Tests/Systems.*.cpp`, fixtures in `Tests/Systems/` (run
`ctest -R '^Systems\.'`).

| file | what |
|---|---|
| `Description.{h,cpp}` | the JSON file → plain structs, with validation |
| `Stores.{h,cpp}` | O₂, H₂, APU fuel... |
| `Electrical.{h,cpp}` | buses, ties, sources, loads, shedding |
| `Thermal.{h,cpp}` | heat node network |
| `Cabin.{h,cpp}` | gas volumes, crew, regulator, scrubber, leaks, valves |
| `Alerts.{h,cpp}` | cautions, warnings, crew status |
| `ShipSystems.{h,cpp}` | the owner: controls, presets, events, save lines, step order |

Units are SI throughout (W, J, K, Pa, kg, m², m³, s). Temperatures in kelvin.

## The description file

One JSON object. `format` (= 1) is required; everything else is optional.
Ids are unique per kind; every reference must name an existing item, or
loading fails with a message naming the item and key (for example
`loads[0].bus: unknown bus 'nope'`). An empty or missing `control` means
"always on".

### controls

| key | default | meaning |
|---|---|---|
| `id` | required | |
| `positions` | 0 | N > 0: a switch with integer values 0..N−1; 0: a dial |
| `min`, `max` | 0, 1 | a dial's range |
| `initial` | min | value when the ship is made |

Values are clamped to the range; switch values are rounded.

### stores

`id`, `kind` (`o2`, `h2`, `food` = person days of food and water, eaten by the crew and without mass; or anything else = generic), `capacity` [kg]
(required), `initial` fill fraction (1). Fuel cells use the first store of
kind `o2` and of kind `h2`. Propellant is **not** a store: it stays in
Orbiter's tanks (a host may mirror main propellant into an APU's store).

### electrical

- `buses`: `{id}`.
- `ties`: `{a, b, control}` joins two buses while its control is on.
- `sources`: `{id, type, bus, control, heatNode}` plus, by type:
  - `battery`: `capacity_Wh`, `maxRate` [W] (required), `initial` charge (1).
  - `fuelcell`: `maxPower` [W], `o2PerJ`, `h2PerJ` [kg/J] (required),
    `startTime` [s] (0), `efficiency` (0.6; waste heat P·(1/eff − 1) on its `heatNode`).
  - `apu`: `maxPower`, `store`, `fuelPerJ` (required), `startTime`, `efficiency` (0.3).
  - `solar`: `area` [m²] (required), `efficiency` (0.28), `normal` [x,y,z] (ship frame); or `axis` [x,y,z]: the panel turns
    about it after the sun.
  - `external`: `maxPower` [W] (required): a plug, it gives that much while its control is on.
  - `reactor` (bimodal nuclear; see below): `heatNode`, `maxPower` [W electric],
    `limitTemp`, `scramTemp` [K] (required; scram above limit), `efficiency` (0.25, below 1),
    `startTime` [s] (240), `rampTime` [s] (5), `thrustLeak` (0), `decayFraction` (0.0622),
    `lost` (optional: a control the vessel sets when the part holding the reactor breaks off).
- `accumulators`: `{id, bus, control, heatNode, capacity [J] (required), maxRate [W] (required), efficiency (1), initial (0)}`: a
  store of energy for one big consumer (flywheels, a capacitor bank). While its control is on it takes what the network's
  fuel cells, APUs and reactors have left after the loads and the batteries' charge, up to `maxRate`; never a battery's, a
  panel's or a plug's power. `efficiency` of that is stored, the rest warms `heatNode`. It feeds no bus; the vessel takes its
  energy out (`SetAccumulatorEnergy`).
- `loads`: `{id, bus, control, breaker, fuse, heatNode, power [W] (required), priority (1)}`. `breaker`
  (optional): a second control in series with the switch, usually shared by several loads and
  `initial` 1; open (0), the load is off, not shed. `fuse` (optional): a control with three positions, 0 blown, 1 sound,
  2 pulled: only a sound one carries the load.

Each step, buses joined by closed ties form networks. Per network: demand is
the power of switched-on loads; supply is solar, then fuel cells/APUs that are
running (limited by what their stores hold for the step); batteries cover a
deficit up to their `maxRate` and stored energy, and are charged by a surplus.
When supply cannot carry the loads for the whole step (batteries limited by
both their rate and their stored energy), loads are **shed**: the highest
`priority` number first, equal priorities the later-declared first, until the
rest fit. A shed load is unpowered for that step and raises a `LOAD_SHED`
caution. If nothing the batteries carry is left after shedding, an
energy-limited battery gives what it still holds (the shed loads ran until it
went dry) and ends the step empty. Fuel cells and APUs drawing on the same
store share it: together they never burn more than it holds.

Fuel cells and APUs: switch on → `Starting` for `startTime` → `On`; switch
off → `Off` at once; a store running dry → `Off`. They throttle to what is
used. `StartSourcesNow` (used by quick start) puts them `On` at once.

**Reactors.** A reactor makes electricity when idling and hot hydrogen for the
engines when thrusting (the DG-V has one per main engine).

- States: switch on → `Starting` → `On` after `startTime`. The start clock runs
  only while the reactor's bus is powered (a battery: drum drives, converter
  motoring). Switch off → `Off` at once. Core node at or above `scramTemp` →
  `Scrammed`, which latches: it clears to `Off` only when switched off with
  the core below `limitTemp`, then restarts from the beginning. Quick start
  puts `Off`/`Starting` reactors `On`, never a scrammed one. Its `lost` control
  non-zero → `Scrammed` for good (it never clears).
- Power mode: load-follows like a fuel cell up to its capacity; thermal power
  is output / `efficiency`, and the rest (output · (1/eff − 1)) is waste heat
  on `heatNode`. Capacity derates linearly from `maxPower` at `limitTemp` to 0
  at `scramTemp` (core temperature at the start of the step).
- Thrust: the host sets `Environment::thrustDemand[id]` (0..1, the engines'
  flow asked for: main + hover + retro). `ThrustAvailable(id)` is 0 unless
  `On`, rises toward the demand at 1/`rampTime` per second and drops at once;
  the host scales those engines' thrust by it. While thrusting (> 0.01) the
  propellant carries the heat away: full `maxPower` regardless of
  temperature, and only `thrustLeak` · thrust · maxPower/eff reaches the core.
- The pilot's controls, all optional (ids of `controls`; without them the reactor runs by itself):
  - `modeControl`: 0 cold standby (a tenth of the electricity, no thrust), 1 automatic, 2 power (no thrust),
    3 hot standby (thrust in `readyRamp` s (1), `readyHeat` W (0) more into the core while idle).
  - `scramControl`: not 0 scrams it. `scramInhibitControl`: no automatic scram and no derating. Above `damageTemp` K
    (0: never) the core's integrity falls for good, by ((T − damageTemp)/100)² / 600 a second; at 0 the reactor is lost.
  - `manualControl` with `drumControl` (0..1): its thermal power follows the drums (4 s lag), used or not; thrust at
    most the drums'; no derating, but it scrams. `manualStartControl`: the drums also bring it critical; faster than
    0.08 decades a second for 3 s scrams it. Steps over 60 s run automatically.
  - `coolControl`: `coolFlow` kg/s of hydrogen through the core, down to 400 K (the ship takes it from its tanks).
- Decay heat after shutdown or scram: `decayFraction` · P₀ · (t^−0.2 − (t+T)^−0.2),
  t since shutdown, T time run, P₀ the power-mode thermal power averaged over
  the last minute running. Integrated exactly over each step, so time warp
  deposits the same energy. (A burn's own decay heat is taken as carried off
  by the cooldown flow.) No fuel store: reactors last years.
- At steps over 60 s, `ShipSystems` plans each idling reactor's output so the
  step ends on the derate line: trial thermal solves at zero and full output,
  refined twice on the bracketing segment (radiation is not linear). Warp
  then settles to the same output as fine steps (within 1 %) and does not
  oscillate.

### thermal

- `nodes`: `{id, capacity [J/K] (required), initial [K] (293), maxTemp [K] (0 = no limit), surfaces, convectionArea [m²], aeroShare}`;
  `surfaces`: `{area, absorptivity (0.5), emissivity (0.8), normal}`.
- `conductors`: `{a, b, G [W/K]}`.
- `radiators`: `{id, node, area, emissivity (0.9), absorptivity (0.2), normal, control, stowedFactor (0.1), lost}` — radiates and absorbs at full area while its control is on, at `stowedFactor` while off. Optional `lost`: a control (a dial 0..1) giving the share of the radiator broken off; its area shrinks by it (the vessel sets it when a panel's part breaks off).
- `loops`: `{id, nodes [...], G, pumpLoad}` — a pumped coolant loop: conductance `G` between each consecutive pair while `pumpLoad` is powered.
  Optional `regulate: {node, setControl, band (1)}`: a bypass valve on the loop's **last** link (put the radiator last) that holds `node` just above the set point, as real cabin loops do: for steps up to 60 s it opens in proportion from the set point (shut) to set + 2·band (wide open); for longer steps (time warp) it takes the flow that ends the step at set + band (trial solves). A heater on the same node with the same set control holds it from below (on under set − band), so the two never fight. Without it, a fixed radiator over-cools a light load in shadow and under-cools a heavy one in sunlight.
- `heaters`: `{node, load, setControl, band (1)}` — a thermostat on one load. Each step it plans a duty: for steps up to 60 s an on/off thermostat (on below set − band, off above set + band); for longer steps (time warp) the fraction of full power that ends the step at the set point. The heater's load draws power × duty, only while its own switch (if any) is on.
- `noseRadius` [m] (1) for aerodynamic heating.

Heat into a node: sunlight and planet albedo on each surface (absorptivity ×
flux × cos), planet infrared (emissivity × flux × cos), convection
`h·A·(T_air − T)` with `h = 2 + 10·√(ρ·max(v,1)/1.225)` W/m²K (only above
1 Pa), aerodynamic heating `aeroShare × 1.7415e-4·√(ρ/r_n)·v³` (Sutton–Graves,
W/m² on 1 m²), the heat of powered loads and sources on it, the crew's
metabolic heat on the crew volume's node, and `Environment::extraHeat`. Out:
εσA·T⁴ from surfaces and radiators. The network is solved by backward Euler
with radiation re-linearised four times per sub-step (sub-steps ≤ 600 s):
stable at any step; a 3600 s step stays within ~2 K of 10 s steps.

### cabin

- `volumes`: `{id, node, volume [m³] (required), pO2 (21000), pCO2 (40), pInert (80000)}` [Pa]. The id `outside` is reserved.
- `crew`: `{volume, count, suits, masks}`. Per person: O₂ 0.84 kg/day, CO₂ 1.0 kg/day, 100 W (NASA BVAD). `suits`, `masks` (optional): controls that say
  they wear theirs: in suits the cabin is no matter to them; on masks they breathe the ship's oxygen, and only its pressure and heat are.
- `regulators`: `{volume, store, load, setpoint (21000 Pa), maxFlow (1e-4 kg/s)}` — adds O₂ from its store toward the set pO₂ while its load is powered.
- `scrubbers`: `{volume, load, rate [kg/s] (required), filter [m³/s] (0)}` — removes CO₂ while powered; `filter`: so much air a second is cleared of smoke.
- `leaks`: `{volume, area [m²]}` — always open to outside (4e-9 m² ≈ 0.1 kg/day, a real cabin).
- `fans`: `{a, b, rate [m³/s] (required), load}` — ventilation: as much air each way between two volumes while powered (links only level the pressure).
- `fires`: `{volume, control, smoke [m³/s], o2 [kg/s], heat [W], heatNode}` — something that burns, as strongly as its control (0..1) and the oxygen say. Smoke is a
  density, 0 clear to 1 dense; it goes with the air through links, fans and leaks.
- `alarms`: `{id, control, text, warning (0)}` — an alert of the ship's own while the control is on.
- `links`: `{a, b, area, control}` — a valve or hatch between two volumes or a volume and `outside`, open while its control is on.

Each volume holds moles of O₂, CO₂ and an inert fill; its temperature is its
thermal node's. Flow through an opening is an orifice
(`ṁ = 0.6·A·√(2ρΔp)`) integrated as a first-order approach to equal
pressure, so a long step equalises without overshoot. Outside is the
environment's air (21 % O₂, 0.04 % CO₂) or vacuum.

### presets

`{"<name>": {"<control>": value, ...}}`. `running` is the quick start, `cold`
the cold-and-dark state.

### alerts

Overrides of the default thresholds below, by code and level:
`{"CO2_HIGH": {"caution": 500}}` (levels `caution`, `warning`, `impair`, `incapacitate`).

## Alerts and crew status

| code | caution | warning | impair | incapacitate | text |
|---|---|---|---|---|---|
| O2_LOW (pO₂, Pa, below) | 19000 | 16000 | 14000 | 10000 | CABIN O2 LOW |
| CO2_HIGH (pCO₂, Pa, above) | 700 | 1000 | 2000 | 4000 | CABIN CO2 HIGH |
| PRESS_LOW (total, Pa, below) | 70000 | 55000 | 40000 | 25000 | CABIN PRESS LOW |
| CABIN_HOT (K, above) | 303 | 308 | 313 | 320 | CABIN TEMP HIGH |
| CABIN_COLD (K, below) | 287 | 283 | 278 | 270 | CABIN TEMP LOW |
| SMOKE (density, above) | 0.03 | 0.12 | 0.6 | 1.5 | SMOKE IN CABIN |
| FUSE:<load> | switched on, its fuse blown | — | — | — | <LOAD> FUSE |
| BUS_DEAD:<bus> | — | a switched-on load, no power | — | — | BUS <ID> DEAD |
| LOAD_SHED:<load> | shed for lack of power | — | — | — | <LOAD> NO POWER |
| BAT_LOW:<battery> (charge) | 0.25 | 0.10 | — | — | BATTERY <ID> LOW |
| O2_STORE_LOW / H2_STORE_LOW (fill) | 0.20 | 0.05 | — | — | O2 / H2 SUPPLY LOW |
| NODE_HOT:<node> (node with `maxTemp`) | maxTemp − 10 | maxTemp | — | — | <NODE> HOT |
| RX_START:<reactor> | starting | — | — | — | REACTOR <ID> START |
| RX_HOT:<reactor> | idling with the core above `limitTemp` (derating) | — | — | — | REACTOR <ID> HOT |
| RX_SCRAM:<reactor> | — | scrammed | — | — | REACTOR <ID> SCRAM |
| RX_OFF:<reactor> | off while a battery is discharging | — | — | — | REACTOR <ID> OFF |

Cabin alerts use the crew volume; a ship without crew has none.

**The failures gate.** Crew status escalates only when failures are enabled
(`SetFailuresEnabled`; the game's "Systems failures" option). Off: alerts
still raise and dead buses still kill their loads, but the crew is never
harmed. On: any impair-level condition held 60 s → `Impaired`; any
incapacitate-level condition held 120 s → `Incapacitated`, which is final for
the flight (controls are refused; `CrewReason()` says why, e.g. "Cabin CO2
reached 4.1 kPa"); `Impaired` → `Nominal` after 30 s with no impair-level
condition. Timers accumulate across long steps.

## Controls, presets and replay

- `SetControl(id, value, simt)` clamps, and logs a `ControlEvent` when the
  value changes; refused for an unknown id or while the crew is incapacitated.
- `ApplyPreset(name, simt)` sets the preset's controls; `running` also starts
  fuel cells, APUs and (unscrammed) reactors at once. It never changes stores, temperatures, gas or
  crew, and is refused while the crew is incapacitated. It is logged as ONE
  event, id `@preset:<name>`.
- `TakeEvents()` drains the log. A host records the events for playback and
  replays each with `ApplyEvent` at its time; the engine then reproduces the
  run exactly (same start state, same steps).

## Save lines

`SaveLines()` / `ParseLine(line)` carry the exact state (bit-for-bit round trip):

```
SYS CTRL <id> <value>
SYS STORE <id> <kg>
SYS BAT <id> <J>
SYS FC <id> <0 off|1 starting|2 on> <elapsed s>
SYS RX <id> <0 off|1 starting|2 on|3 scrammed> <elapsed s> <P0 W> <run s> <since shutdown s> <thrust 0..1> [<neutron power 0..1> <core integrity 0..1>]
SYS NODE <id> <K>
SYS HEATER <load> <duty 0..1>
SYS GAS <volume> <mol O2> <mol CO2> <mol inert> <K>
SYS CREW <count> <0 nominal|1 impaired|2 incapacitated> <impair s> <incapacitate s> <clear s>
```

`ParseLine` returns false and changes nothing for a line it does not
recognise (another kind, an unknown id, a bad or non-finite number); a
missing line keeps the description's initial value.

## Using it from a vessel (for hosts)

1. `LoadDescriptionFile` the ship's file, `ShipSystems::Load`, and set the
   failures option.
2. Each step: fill an `Environment` (sun and planet directions in the ship
   frame, fluxes, air pressure/temperature/density, airspeed, and each
   reactor's `thrustDemand` from its engines' throttles). **At time
   warp, pass values averaged over the step** (for example the fraction of
   the step in sunlight × flux), not a sample: a sample aliases against the
   orbit's day/night cycle.
3. `Step(simt, dt, env)` (order inside: regulated loops set their valves, heaters plan their duty, electrical,
   thermal, cabin, alerts); then read state (`Elec().LoadPowered`, alerts...) to
   gate thrusters, MFDs, animations; scale reactor-fed engines by
   `Elec().ThrustAvailable(id)`; add `TotalStoreMass()` to the vessel's mass.
4. Route every switch and dial through `SetControl`/`ApplyPreset`; record
   `TakeEvents()` for playback.
5. Write `SaveLines()` in the vessel's scenario block and feed its lines to
   `ParseLine`.

### SystemsHost (Src/Vessel/Common)

A C++ vessel module can use `SystemsHost` for all of the above (the DeltaGlider V
does; `Doc/DeltaGliderV.md`):

- `Load(path)` in `clbkSetClassCaps`. A description that does not load is logged
  and the ship flies without systems (`sys:active` 0).
- `SetThrustDemand(reactor, 0..1)` then `PreStep(simt, simdt, dryMass)` in
  `clbkPreStep`. It steps the engine only while the vessel has the focus (the
  environment comes from Orbiter: sun flux 1361 W/m² × (1 AU / r)², the step's
  sunlit fraction and mean planet direction from `sysenv::StepSun`, planet IR
  237 W/m² and albedo 0.3 scaled by (R / r)², the air) and sets the empty mass
  to `dryMass + TotalStoreMass()`. It returns whether it stepped: a ship out of
  focus keeps its last state (the DG-V then gives its engines full flow while
  its reactors are on).
- Scenario: `ParseLine` for `SYS …` lines, `SaveState`, `PostCreation`. A ship
  whose scenario has **no** SYS lines starts **running** (the `running`
  preset); `SYS PRESET <name>` starts from a preset, applied after any
  `SYS CTRL` lines (so `SYS PRESET running` + `SYS CTRL rad_switch 1` is a
  running ship with its radiator switched out).
- Pilot input: `SetControl`, `Toggle`, `QuickStart` (`running`), `ColdDark`
  (`cold`). Each is refused while the crew is incapacitated. `SetDerived` sets a
  control the ship itself drives (the DG-V's `rad_deployed`) without making a
  pilot event.
- Playback: control changes are recorded as `SYS <id> <value>` events
  (presets as `@preset:<name>`); pass `clbkPlaybackEvent` to `PlaybackEvent`.
- Channels (`oapiVesselChannel`, Lua `v:get_channel`; the module answers
  `VMSG_CHANNEL_GET/SET` and `VMSG_ACTION` in `clbkGeneric`):

| Channel | Value |
|---|---|
| `sys:active` | 1 if the description loaded |
| `sys:ctrl:<id>` | a control's value (settable) |
| `sys:bus:<id>`, `sys:load:<id>` | 1 powered, 0 not |
| `sys:rx:<id>` | reactor state: 0 off, 1 starting, 2 on, 3 scrammed |
| `sys:rxcap:<id>`, `sys:rxout:<id>` | W electric it could give / gives |
| `sys:thrust:<id>` | the share of full engine flow it gives (0..1) |
| `sys:bat:<id>` | battery state of charge (0..1) |
| `sys:acc:<id>` | how full an accumulator is (0..1) |
| `sys:accfeed:<id>` | the power it takes from its bus [W] |
| `sys:node:<id>` | node temperature, K (settable, for tests) |
| `sys:store:<id>` | store mass, kg |
| `sys:pO2`, `sys:pCO2`, `sys:press` | crew volume, Pa |
| `sys:press:<volume>` | that volume's pressure, Pa |
| `sys:crew` | 0 nominal, 1 impaired, 2 incapacitated |
| `sys:caution`, `sys:warning`, `sys:alerts` | master lights; number of alerts |
| `sys:alert:<code>` | 0 none, 1 caution, 2 warning (e.g. `sys:alert:RX_HOT:rx1`) |
| `sys:failures` | the Systems failures option |
| `sys:reasonlen` | length of the crew status's reason (tests) |

  Actions (`oapiVesselAction`, Lua `v:do_action`): `quickstart`, `cold`,
  `toggle:<control>`.
- The **Systems failures** option (Settings, Simulation: "Warnings only" /
  "Failures can end the flight"; `SystemsFailures` in Orbiter.cfg;
  `ORBITER_SYSTEMS_FAILURES=0/1` overrides) is read each step through
  `oapiSystemsFailures()`.
