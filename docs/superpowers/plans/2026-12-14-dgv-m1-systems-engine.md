# DG-V M1: Ship Systems Engine Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A reusable, Orbiter-independent ship systems engine (electrical, thermal, cabin air, stores, alerts, controls, save state) described per ship by JSON and fully tested offline.

**Architecture:** A static library `OrbiterSystems` in `Src/Systems/`, namespace `osys`, with no OAPI or Orbiter headers. A `ShipSystems` object is built from a JSON description, stepped with `Step(dt, Environment)`, driven by named controls, and queried for state. Each subsystem is its own file with plain structs plus a step function; `ShipSystems` owns them and orders the step. M2's host adapter fills `Environment` from Orbiter.

**Tech Stack:** C++17, CMake, nlohmann/json (`Extern/nlohmann_json`), Catch2 (fetched in `Tests/CMakeLists.txt`).

**Spec:** `docs/superpowers/specs/2026-12-14-deltaglider-v-design.md` (roadmap: `docs/superpowers/plans/2026-12-14-dgv-roadmap.md`).

## Global Constraints

- No Orbiter/OAPI includes anywhere in `Src/Systems` (it must build and test without the game).
- Units SI everywhere (W, J, K, Pa, kg, m, s); JSON keys carry no unit suffix except where noted; temperatures in K.
- Life support covers **O₂, CO₂, pressure, temperature** only — no water, food, N₂ stores (the inert gas is a fixed fill, not a store).
- No random failures; alerts are state-driven only.
- "Systems failures" gate: `failuresEnabled == false` → cautions/warnings still raise and dead buses still kill loads, but crew status never leaves `Nominal`.
- Quick start (`ApplyPreset("running")`) only sets controls and starts sources instantly; it **never** changes stores, temperatures, gas, or crew status, and is refused while crew is `Incapacitated`.
- Stable at any warp: `Step` with `dt` up to 3600 s must stay finite and physically bounded.
- Build: `cmake --build --preset linux-x64-headless-release --target <t>`; tests: `ctest --test-dir out/build/linux-x64-headless-release -R Systems --output-on-failure` (serial).
- Branch `dgv/m1-systems` from main; commit per task; do not merge into main.

## Review Focus

1. **Bad description file** (unknown id referenced, missing required key, wrong type) → `Load` returns false with a message naming the item and key; never throws out or crashes. Test in Task 1.
2. **Extreme steps** (`dt` = 0, `dt` = 3600 s, many 3600 s steps) → no NaN/inf, no negative masses, pressures or state of charge, temperatures within [3 K, 5000 K]. Tests in Tasks 4, 5, 8.
3. **A store running out mid-step** → consumption is exactly what was there (no overdraw), the consumer stops, and the next step is consistent. Tests in Tasks 2, 3, 5.
4. **Save lines that don't match the description** (unknown ids, missing lines, garbage numbers) → ignored, defaults kept, `ParseLine` returns false. Test in Task 7.
5. **Unknown control ids or out-of-range control values** → `SetControl` returns false / clamps to the control's range, no event logged for refused calls. Test in Task 7.

---

## File structure

| File | Responsibility |
|---|---|
| `Src/Systems/CMakeLists.txt` | `add_library(OrbiterSystems STATIC …)`, include `Extern/nlohmann_json` |
| `Src/Systems/Types.h` | `Vec3`, `Environment`, constants (σ, R, molar masses), `Level` enums |
| `Src/Systems/Description.{h,cpp}` | JSON → plain description structs, validation with messages |
| `Src/Systems/Stores.{h,cpp}` | named stores, draw/add with clamping |
| `Src/Systems/Electrical.{h,cpp}` | buses, ties, sources, loads, shedding |
| `Src/Systems/Thermal.{h,cpp}` | node network, implicit solver, environment heat |
| `Src/Systems/Cabin.{h,cpp}` | gas volumes, crew, regulator, scrubber, leaks, links |
| `Src/Systems/Alerts.{h,cpp}` | thresholds → alerts, crew status escalation |
| `Src/Systems/ShipSystems.{h,cpp}` | owner: load, controls, presets, event log, step order, save lines |
| `Tests/Systems.*.cpp` + `Tests/Systems/*.json` | Catch2 tests and fixture descriptions |
| `Doc/Systems.md` | the description format and the engine's behaviour |

Add `add_subdirectory(Systems)` in `Src/CMakeLists.txt` (before `Vessel`). Tests are wired like `Bases.Doc` (explicit `add_executable` + `add_test`, `RUNTIME_OUTPUT_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}`, timeout 30), linking `OrbiterSystems` and `Catch2::Catch2WithMain`; fixture JSON is read from `${CMAKE_SOURCE_DIR}/Tests/Systems/` via a compile definition `SYSTEMS_FIXTURES="…"`.

## The description format (all tasks)

One JSON object; every top-level key optional except `format` (= 1). Ids are unique per kind; references must resolve.

```json
{ "format": 1,
  "controls": [ {"id":"bat_a","positions":2,"initial":0}, {"id":"cabin_temp_set","min":285,"max":300,"initial":294} ],
  "stores":   [ {"id":"o2","kind":"o2","capacity":120,"initial":1.0}, {"id":"h2","kind":"h2","capacity":15,"initial":1.0} ],
  "electrical": {
    "buses":   [ {"id":"main_a"}, {"id":"ess"} ],
    "ties":    [ {"a":"main_a","b":"ess","control":"tie_a"} ],
    "sources": [ {"id":"bat_a","type":"battery","bus":"main_a","control":"bat_a","capacity_Wh":4000,"maxRate":3000,"initial":1.0},
                 {"id":"fc1","type":"fuelcell","bus":"main_a","control":"fc1","maxPower":3000,"o2PerJ":7.9e-8,"h2PerJ":1.0e-8,"startTime":60,"efficiency":0.6,"heatNode":"avionics"},
                 {"id":"sa","type":"solar","bus":"main_a","control":"sa","area":4,"efficiency":0.28,"normal":[0,1,0]},
                 {"id":"apu","type":"apu","bus":"main_a","control":"apu","maxPower":5000,"store":"apu_fuel","fuelPerJ":2.5e-7,"startTime":20,"heatNode":"engine_bay"} ],
    "loads":   [ {"id":"avionics","bus":"ess","control":"avionics","power":600,"heatNode":"avionics","priority":1} ] },
  "thermal": {
    "nodes": [ {"id":"cabin","capacity":2.0e5,"initial":294},
               {"id":"avionics","capacity":5e4,"initial":295,"maxTemp":330},
               {"id":"hull_up","capacity":8e5,"initial":280,"surfaces":[{"area":40,"absorptivity":0.3,"emissivity":0.8,"normal":[0,1,0]}],"convectionArea":40,"aeroShare":0.2} ],
    "conductors": [ {"a":"cabin","b":"hull_up","G":15} ],
    "radiators":  [ {"id":"rad","node":"radiator","area":12,"emissivity":0.9,"normal":[0,1,0],"control":"rad_deploy","stowedFactor":0.1} ],
    "loops":      [ {"id":"coolant","nodes":["cabin","avionics","radiator"],"G":400,"pumpLoad":"coolant_pump"} ],
    "heaters":    [ {"node":"cabin","load":"cabin_heater","setControl":"cabin_temp_set","band":1.0} ],
    "noseRadius": 1.0 },
  "cabin": {
    "volumes": [ {"id":"cabin","volume":24,"node":"cabin","pO2":21000,"pCO2":40,"pInert":80000},
                 {"id":"airlock","volume":3,"node":"cabin","pO2":21000,"pCO2":40,"pInert":80000} ],
    "crew":    {"volume":"cabin","count":2},
    "regulators": [ {"volume":"cabin","store":"o2","setpoint":21000,"maxFlow":1e-4,"load":"o2_reg"} ],
    "scrubbers":  [ {"volume":"cabin","rate":3e-5,"load":"scrubber"} ],
    "leaks":      [ {"volume":"cabin","area":4e-9} ],
    "links":      [ {"a":"cabin","b":"airlock","area":5e-3,"control":"inner_valve"},
                    {"a":"airlock","b":"outside","area":5e-3,"control":"outer_valve"} ] },
  "presets": { "running": {"bat_a":1,"fc1":1,"avionics":1}, "cold": {"bat_a":0,"fc1":0,"avionics":0} },
  "alerts":  { } }
```

A load or source with a `control` is on only when that control is non-zero. `alerts` may override any default threshold in Task 6's table by code (`{"CO2_HIGH":{"caution":700}}`).

---

### Task 1: Library, types and description loader

**Files:**
- Create: `Src/Systems/CMakeLists.txt`, `Src/Systems/Types.h`, `Src/Systems/Description.h`, `Src/Systems/Description.cpp`
- Modify: `Src/CMakeLists.txt` (add `add_subdirectory(Systems)`), `Tests/CMakeLists.txt`
- Test: `Tests/Systems.Description.cpp`, `Tests/Systems/minimal.json`, `Tests/Systems/full.json` (the example above, completed so every reference resolves: add nodes `avionics`, `radiator`; loads `coolant_pump`, `cabin_heater`, `o2_reg`, `scrubber`; controls for every `control` named)

**Interfaces:**
- Produces:
  - `struct osys::Vec3 { double x,y,z; }` with `dot`, `norm`, `normalized`.
  - `struct osys::Environment { Vec3 sunDir; double sunFlux=0; Vec3 planetDir; double planetIR=0; double albedoFlux=0; double atmPressure=0; double atmTemp=0; double atmDensity=0; double airspeed=0; std::map<std::string,double> extraHeat; }` (directions in the ship frame, unit or zero; `extraHeat` keyed by node id, W).
  - Constants `osys::kSigma=5.670374e-8`, `kR=8.314462`, `kMolarO2=0.031999`, `kMolarCO2=0.04401`, `kMolarInert=0.028`.
  - `struct osys::Description` holding vectors of plain structs mirroring the JSON (`ControlDesc`, `StoreDesc`, `BusDesc`, `TieDesc`, `SourceDesc`, `LoadDesc`, `NodeDesc`, `SurfaceDesc`, `ConductorDesc`, `RadiatorDesc`, `LoopDesc`, `HeaterDesc`, `VolumeDesc`, `CrewDesc`, `RegulatorDesc`, `ScrubberDesc`, `LeakDesc`, `LinkDesc`, presets `std::map<std::string,std::map<std::string,double>>`, alert overrides).
  - `bool osys::LoadDescription(const std::string& jsonText, Description& out, std::string& error);`
  - `bool osys::LoadDescriptionFile(const std::string& path, Description& out, std::string& error);`

- [ ] **Step 1: Write failing tests** in `Tests/Systems.Description.cpp`:
  - `"minimal file loads"`: `{"format":1}` → true, all vectors empty.
  - `"full fixture loads"`: `full.json` → true; `d.sources.size()==3`; `d.sources[1].type==SourceType::FuelCell`; `d.volumes[0].volume==24`; `d.presets.at("running").at("bat_a")==1`.
  - `"unknown reference is named"`: a load with `"bus":"nope"` → false and `error` contains `"loads[0]"`, `"bus"` and `"nope"`.
  - `"missing required key is named"`: a store without `capacity` → false, `error` contains `"stores[0]"` and `"capacity"`.
  - `"wrong type is reported not thrown"`: `"capacity":"big"` → false, no exception escapes (`REQUIRE_NOTHROW`).
  - `"bad format and bad JSON"`: `{"format":2}` and `{not json` → false with a message.
  - `"duplicate ids rejected"`: two buses `main_a` → false, error contains `"main_a"`.
- [ ] **Step 2: Run, expect a build failure** (`Description.h` missing): `cmake --build --preset linux-x64-headless-release --target Systems.Description`
- [ ] **Step 3: Implement** the types and loader. Validate every cross-reference (bus, control, heatNode/node, store, load, volume, link ends where `"outside"` is allowed only for links) and every required key (`id` everywhere ids exist; `capacity` for stores and nodes; `volume`; `bus` for sources/loads; `power` for loads). Catch `nlohmann::json::exception` internally and turn it into `error`.
- [ ] **Step 4: Run** `ctest --test-dir out/build/linux-x64-headless-release -R Systems.Description --output-on-failure` → all pass.
- [ ] **Step 5: Commit** `Systems: OrbiterSystems library and the description loader`.

### Task 2: Stores

**Files:**
- Create: `Src/Systems/Stores.h`, `Src/Systems/Stores.cpp`
- Test: `Tests/Systems.Stores.cpp`

**Interfaces:**
- Consumes: `StoreDesc` (Task 1).
- Produces: `class osys::Stores { void Init(const std::vector<StoreDesc>&); int Find(const std::string& id) const; double Mass(int i) const; double Capacity(int i) const; double Draw(int i, double kg); double Add(int i, double kg); void SetMass(int i, double kg); double TotalMass() const; size_t Count() const; const std::string& Id(int i) const; }` — `Draw` returns what was actually taken (≤ request, ≤ mass), `Add` returns what fitted.

- [ ] **Step 1: Write failing tests:** `"initial fill"` (capacity 120, initial 0.5 → 60 kg); `"draw clamps at empty"` (mass 1, `Draw(…,3)` returns 1, mass 0, next `Draw` returns 0); `"add clamps at capacity"`; `"negative requests do nothing"` (`Draw(i,-1)` returns 0, mass unchanged); `"total mass sums all stores"`; `"Find unknown returns -1"`.
- [ ] **Step 2: Run, expect build failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest … -R Systems.Stores` → pass.
- [ ] **Step 5: Commit** `Systems: stores`.

### Task 3: Electrical

**Files:**
- Create: `Src/Systems/Electrical.h`, `Src/Systems/Electrical.cpp`
- Test: `Tests/Systems.Electrical.cpp`

**Interfaces:**
- Consumes: `Stores` (Task 2), `Environment`, the electrical descs.
- Produces: `class osys::Electrical { void Init(const Description&, Stores&); void Step(double dt, const Environment&, const std::function<double(const std::string&)>& control); bool BusPowered(const std::string& bus) const; bool LoadPowered(const std::string& load) const; double LoadHeat(const std::string& node) const /* W from powered loads + fuel-cell waste heat on that node */; double BatterySoc(const std::string& id) const; double SourceOutput(const std::string& id) const /* W this step, battery: + discharge, − charge */; double BusDemand(const std::string& bus) const; enum class FcState{Off,Starting,On}; FcState FuelCellState(const std::string&) const; void StartSourcesNow() /* fuel cells skip startTime; used by presets */; std::vector<std::string> ShedLoads() const; void SetBatterySoc(const std::string&, double); void SetFuelCellState(const std::string&, FcState, double startElapsed); }`

Algorithm per step (write it exactly so):
1. Group buses into networks: union of buses joined by ties whose control is non-zero.
2. Per network: demand = Σ power of loads whose control is on (no control = always on).
3. Supply without batteries: Σ solar (`area·eff·sunFlux·max(0, n̂·sunDir)`) + fuel cells and APUs in `On` state (up to `maxPower`, limited by what their stores hold for this `dt`). An APU behaves like a fuel cell with one reactant: `fuelPerJ` from its `store` (the host mirrors main propellant into it), waste heat J·(1/0.3 − 1)/dt on its `heatNode`, same `Starting`/`On`/`Off` states.
4. If supply ≥ demand: surplus charges the network's switched-on batteries (each ≤ `maxRate`, ≤ room to full; split evenly); fuel cells throttle down to what is used.
5. Else batteries (switched on, soc > 0) cover the deficit up to Σ `maxRate` and their stored energy for `dt`.
6. If still short: shed loads until demand ≤ available. `priority` 1 is the most essential; the **highest** number sheds first, ties in reverse declaration order. Shed loads are unpowered this step.
7. Fuel cell draws O₂/H₂ = J produced × `o2PerJ`/`h2PerJ` from the stores named `o2`/`h2`; if a store can't cover the step the cell delivers proportionally less and goes `Off` (stores empty). Waste heat = J·(1/eff − 1)/dt onto its `heatNode`.
8. Fuel cell state: control on → `Starting` (elapsed counts up to `startTime`) → `On`; control off → `Off` at once.

- [ ] **Step 1: Write failing tests** (`full.json` or small inline JSON per test):
  - `"battery alone powers a load"`: 4000 Wh battery on, one 600 W load on, `dt` 3600 → load powered, soc = 1 − 600/4000 (±1e-9).
  - `"battery runs out mid-step"`: 100 Wh battery, 600 W load, `dt` 3600 → soc 0 exactly, load shed at the end, next step load unpowered.
  - `"shedding order"`: available 1000 W, loads 600 W prio 1, 300 W prio 2, 500 W prio 3 → prio 3 shed, prio 1 and 2 powered.
  - `"tie joins buses"`: source only on `main_a`, load on `ess`; tie off → load unpowered; tie on → powered.
  - `"solar follows the sun"`: area 4, eff 0.28, flux 1361, normal·sun = 1 → output 1524.3 W (±0.1); sun behind → 0.
  - `"surplus charges battery within maxRate"`.
  - `"fuel cell starts after startTime"`: off→on, `Starting` for 59 s, `On` after 60 s total; `StartSourcesNow` → `On` at once.
  - `"fuel cell consumes reactants and stops when dry"`: o2 store 0.001 kg, cell at 3000 W for 3600 s → o2 store 0, cell `Off`, energy delivered = 0.001/o2PerJ (±1e-6 rel).
  - `"apu burns its store"`: apu on, `StartSourcesNow`, 1000 W demand for 100 s → `apu_fuel` down by 1e5·2.5e-7 = 0.025 kg (±1e-9).
  - `"load heat lands on its node"`: `LoadHeat("avionics")` = 600 when powered, 0 when shed.
- [ ] **Step 2: Run, expect failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest … -R Systems.Electrical` → pass.
- [ ] **Step 5: Commit** `Systems: electrical buses, sources, loads and shedding`.

### Task 4: Thermal (warp-stable)

**Files:**
- Create: `Src/Systems/Thermal.h`, `Src/Systems/Thermal.cpp`
- Test: `Tests/Systems.Thermal.cpp`

**Interfaces:**
- Consumes: thermal descs, `Environment`, a per-node heat input (from `Electrical::LoadHeat` and crew metabolic heat, supplied by the caller), control lookup, `Electrical::LoadPowered` (pump and heater loads).
- Produces: `class osys::Thermal { void Init(const Description&); void Step(double dt, const Environment&, const std::function<double(const std::string&)>& nodeHeatIn, const std::function<double(const std::string&)>& control, const std::function<bool(const std::string&)>& loadPowered); double Temp(const std::string& node) const; void SetTemp(const std::string& node, double K); bool HeaterWants(const std::string& load) const /* thermostat: on below set−band, off above set+band, hysteresis */; double AeroFlux(const Environment&) const; }`

Physics (per node i, linearised about the current T and solved **backward Euler** with a dense Gaussian elimination, n ≤ 32):
- absorbed: Σ surfaces `area·α·(sunFlux·max(0,n̂·sunDir) + albedoFlux·max(0,n̂·planetDir))` + `area·ε·planetIR·max(0,n̂·planetDir)`
- emitted: Σ surfaces `ε·σ·area·T⁴` (radiators: `area·ε·σ·T⁴·(deployed ? 1 : stowedFactor)` plus their own absorbed sun on `normal`)
- convection: `h·convectionArea·(atmTemp − T)` with `h = 2 + 10·√(atmDensity·max(airspeed,1)/1.225)` W/m²K, only when `atmPressure > 1` Pa
- aero heating on nodes with `aeroShare`: `aeroShare · AeroFlux · 1 m²` where `AeroFlux = 1.7415e-4·√(atmDensity/noseRadius)·airspeed³` (Sutton–Graves, W/m²)
- conduction `G·(Tj − Ti)`; coolant loop: `G` between each consecutive node pair of `nodes` while its `pumpLoad` is powered
- plus `nodeHeatIn(i)` and `extraHeat`
- Linearise `T⁴ ≈ T₀⁴ + 4T₀³(T − T₀)`; solve `(C/dt)(T − T₀) = Q(T)`; clamp results to [3, 5000] K. Sub-step only so that each sub-step ≤ 600 s (accuracy, not stability).

- [ ] **Step 1: Write failing tests:**
  - `"isolated node holds temperature"`: no inputs → T unchanged after 10 × 3600 s.
  - `"conduction equalises"`: two nodes 300/280 K, equal C, G 10 → both → 290 ±0.01 after long run; energy conserved (ΣC·T constant ±1e-6 rel).
  - `"sunlit plate equilibrium"`: one surface area 1, α=ε=1, flux 1361 normal to sun, small C → T → (1361/σ)^¼ = 393.6 K (±0.5).
  - `"radiator deployed dumps more"`: node with 2 kW heat in, radiator deployed vs stowed (factor 0.1) → deployed steady T lower by > 60 K.
  - `"coolant loop needs its pump"`: pump load unpowered → no loop transfer.
  - `"heater thermostat hysteresis"`: set 294, band 1 → `HeaterWants` true at 292.9, stays true at 294.5, false at 295.1, stays false at 293.5.
  - `"aero heating at reentry speed"`: ρ 1e-4, v 7500, rn 1 → `AeroFlux` = 1.7415e-4·0.01·4.21875e11 ≈ 7.347e5 W/m² (±0.1 %).
  - `"huge step is stable"`: full fixture, sunlit, `dt` 3600 × 100 → all temps finite, in [3, 5000], and within 2 K of the same run at `dt` 10 for the cabin node.
  - `"dt zero is a no-op"`.
- [ ] **Step 2: Run, expect failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest … -R Systems.Thermal` → pass.
- [ ] **Step 5: Commit** `Systems: thermal node network, implicit and warp-stable`.

### Task 5: Cabin gas and crew

**Files:**
- Create: `Src/Systems/Cabin.h`, `Src/Systems/Cabin.cpp`
- Test: `Tests/Systems.Cabin.cpp`

**Interfaces:**
- Consumes: cabin descs, `Stores` (O₂), `Thermal::Temp` (volume temperature), control lookup, `Electrical::LoadPowered` (regulator, scrubber), `Environment` (outside pressure/temperature; outside composition 21 % O₂, 0.04 % CO₂ by pressure when `atmPressure` > 0, vacuum otherwise).
- Produces: `class osys::Cabin { void Init(const Description&, Stores&); void Step(double dt, const Environment&, const std::function<double(const std::string&)>& temp, const std::function<double(const std::string&)>& control, const std::function<bool(const std::string&)>& loadPowered); double PO2(const std::string& vol) const; double PCO2(const std::string& vol) const; double Pressure(const std::string& vol) const; double CrewHeat() const /* W, to the crew volume's node */; int CrewCount() const; void SetCrewCount(int); void SetGas(const std::string& vol, double pO2, double pCO2, double pInert); }`

Model: each volume stores moles of O₂, CO₂, inert; `p_k = n_k·R·T/V`. Per step:
- crew: per person O₂ use 0.84 kg/day, CO₂ make 1.0 kg/day, heat 100 W (NASA BVAD); O₂ taken only up to what is there.
- regulator (load powered): adds O₂ from its store toward `setpoint` pO₂, ≤ `maxFlow` kg/s, ≤ store mass.
- scrubber (load powered): removes CO₂ ≤ `rate` kg/s, ≤ what is there.
- leaks and open links: orifice flow per gas proportional to its share, `ṁ_total = Cd·area·√(2·ρ·|Δp|)`, Cd 0.6, direction by Δp, **limited each step to half the pressure difference's equalising amount** (so huge `dt` equalises without overshoot); `outside` is an infinite reservoir at the environment state.
- All mole counts clamped ≥ 0.

- [ ] **Step 1: Write failing tests:**
  - `"CO2 builds with scrubber off"`: 2 crew, 24 m³ at 294 K, 1 h → ΔpCO₂ = (2·1.0/86400·3600 kg / 0.04401)·R·294/24 ≈ 96 Pa (±1 %).
  - `"scrubber holds CO2"`: scrubber 3e-5 kg/s powered → pCO₂ stays below 100 Pa over 24 h.
  - `"regulator holds O2 and draws the store"`: inline description without leaks, crew 2, 24 h → pO₂ within 500 Pa of 21000; O₂ store down by ≈ 1.68 kg (±2 %).
  - `"regulator unpowered lets O2 fall"`.
  - `"store runs dry"`: o2 store 0.01 kg → store 0, pO₂ falls afterwards, no negative masses.
  - `"airlock vents to vacuum"`: outer valve open, outside vacuum → airlock pressure < 1 Pa after 10 min; cabin unchanged (inner closed).
  - `"valve equalises without overshoot"`: cabin 101 kPa ↔ airlock 0 at `dt` 3600 → final pressures equal ±1 %, neither below 0 nor above the start.
  - `"hatch to atmosphere"`: link to `outside` at 101325 Pa / 288 K → cabin pressure → 101325 ±1 %.
  - `"dt zero is a no-op"`.
- [ ] **Step 2: Run, expect failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest … -R Systems.Cabin` → pass.
- [ ] **Step 5: Commit** `Systems: cabin gas, crew, regulator, scrubber, leaks and valves`.

### Task 6: Alerts and crew status

**Files:**
- Create: `Src/Systems/Alerts.h`, `Src/Systems/Alerts.cpp`
- Test: `Tests/Systems.Alerts.cpp`

**Interfaces:**
- Consumes: read-only access to `Electrical`, `Thermal`, `Cabin` through a small `AlertInputs` struct the caller fills: crew volume pO₂/pCO₂/pressure/temperature, per-bus powered flags, battery socs, store fractions for `o2`/`h2`, per-node temps with optional per-node `maxTemp` from the description.
- Produces: `enum class osys::AlertLevel { Caution, Warning }; struct osys::Alert { std::string code; AlertLevel level; std::string text; }; enum class osys::CrewStatus { Nominal, Impaired, Incapacitated }; class osys::Alerts { void Init(const Description&); void Step(double dt, const AlertInputs&, bool failuresEnabled); const std::vector<Alert>& Active() const; bool MasterCaution() const; bool MasterWarning() const; CrewStatus Crew() const; std::string CrewReason() const; void SetCrew(CrewStatus, double timer); }`

Default thresholds (overridable by code in the description's `alerts`):

| code | caution | warning | impair | incapacitate | text |
|---|---|---|---|---|---|
| O2_LOW (pO₂, Pa, below) | 19000 | 16000 | 14000 | 10000 | CABIN O2 LOW |
| CO2_HIGH (pCO₂, Pa, above) | 700 | 1000 | 2000 | 4000 | CABIN CO2 HIGH |
| PRESS_LOW (total, Pa, below) | 70000 | 55000 | 40000 | 25000 | CABIN PRESS LOW |
| CABIN_HOT (K, above) | 303 | 308 | 313 | 320 | CABIN TEMP HIGH |
| CABIN_COLD (K, below) | 287 | 283 | 278 | 270 | CABIN TEMP LOW |
| BUS_DEAD (per bus) | — | dead | — | — | BUS <ID> DEAD |
| BAT_LOW (per battery soc) | 0.25 | 0.10 | — | — | BATTERY <ID> LOW |
| O2_STORE_LOW / H2_STORE_LOW (fraction) | 0.20 | 0.05 | — | — | O2 / H2 SUPPLY LOW |
| NODE_HOT (node with `maxTemp`) | maxTemp−10 | maxTemp | — | — | <NODE> HOT |

Escalation (only when `failuresEnabled`): any impair-level condition held **60 s** → `Impaired`; any incapacitate-level condition held **120 s** → `Incapacitated` (final for the flight); `Impaired` → `Nominal` after **30 s** with no impair-level condition. `CrewReason` names the condition (e.g. "Cabin CO2 reached 4.1 kPa"). Timers accumulate across large `dt` (a single 3600 s step past a threshold escalates).

- [ ] **Step 1: Write failing tests:** `"node hot uses its maxTemp"` (avionics 321 K → caution AVIONICS HOT, 331 K → warning); `"thresholds raise caution then warning"` (pCO₂ 800 → caution CO2_HIGH; 1100 → warning, master warning true); `"failures off never harms crew"` (pCO₂ 5000 for 1 h, failures off → `Nominal`, warning active); `"impaired after 60 s, recovers after 30 s clear"`; `"incapacitated after 120 s and stays"` (with reason text containing "CO2"); `"big step escalates"` (one 3600 s step at pO₂ 9000 → `Incapacitated`); `"override from description"` (`{"CO2_HIGH":{"caution":500}}` → caution at 600); `"bus dead alert names the bus"`.
- [ ] **Step 2: Run, expect failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest … -R Systems.Alerts` → pass.
- [ ] **Step 5: Commit** `Systems: alerts and crew status with the failures gate`.

### Task 7: ShipSystems — controls, presets, events, save lines

**Files:**
- Create: `Src/Systems/ShipSystems.h`, `Src/Systems/ShipSystems.cpp`
- Test: `Tests/Systems.Ship.cpp`

**Interfaces:**
- Consumes: everything above.
- Produces:
```cpp
namespace osys {
struct ControlEvent { double simt; std::string id; double value; };
class ShipSystems {
public:
  bool Load(const Description&, std::string& error);
  void Step(double simt, double dt, const Environment&);   // order: controls→electrical→thermal (heat from loads, crew)→cabin→alerts
  bool SetControl(const std::string& id, double value, double simt); // clamps to range; logs an event; false for unknown id or when crew Incapacitated
  double Control(const std::string& id) const;
  bool ApplyPreset(const std::string& name, double simt);  // sets listed controls (each logged); "running" also StartSourcesNow(); refused when Incapacitated
  std::vector<ControlEvent> TakeEvents();                  // drains the log (host records them for replay)
  void SetFailuresEnabled(bool);
  double TotalStoreMass() const;
  std::vector<std::string> SaveLines() const;              // "SYS CTRL <id> <v>", "SYS STORE <id> <kg>", "SYS BAT <id> <soc>", "SYS FC <id> <state> <elapsed>", "SYS NODE <id> <K>", "SYS GAS <vol> <pO2> <pCO2> <pInert>", "SYS CREW <count> <status> <timer>"
  bool ParseLine(const std::string& line);                 // false (and no change) for unknown kind/id or bad numbers
  Electrical& Elec(); Thermal& Therm(); Cabin& Air(); Alerts& Warn(); Stores& Store();  // const overloads too
};
}
```
Controls with `positions` N take integer values 0..N−1 (rounded); dials clamp to [min, max]. Setting a control to its current value logs nothing.

- [ ] **Step 1: Write failing tests:**
  - `"unknown control refused, nothing logged"`; `"out of range clamps"` (positions 2, set 5 → 1; dial 285–300, set 400 → 300); `"same value logs nothing"`.
  - `"cold preset leaves ship dark; running preset powers it"`: Load `full.json`, `ApplyPreset("cold")`, step → avionics unpowered; `ApplyPreset("running")` → avionics powered and fc1 `On` immediately.
  - `"quick start never touches stores, temps, gas, crew"`: snapshot store masses, node temps, gas, crew → `ApplyPreset("running")` → all identical.
  - `"preset refused when incapacitated"`.
  - `"events drain in order"`: three `SetControl` → `TakeEvents()` returns 3 with simt and values, second call returns 0.
  - `"save and load round trip"`: run `full.json` 2 h with changes, `SaveLines` → fresh `ShipSystems` → `ParseLine` each → `SaveLines` identical, and stepping both 1 h more gives identical state.
  - `"foreign save lines are ignored"`: `"SYS STORE nope 5"`, `"SYS NODE cabin abc"`, `"SYS WHAT 1"`, `""` → each `false`, state unchanged.
  - `"replay by events reproduces state"`: run A with controls set at various times; run B from the same start applying A's events at their simt → final `SaveLines` identical.
- [ ] **Step 2: Run, expect failure.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** `ctest … -R Systems.Ship` → pass.
- [ ] **Step 5: Commit** `Systems: ShipSystems controls, presets, replay events and save lines`.

### Task 8: Long-run integration and documentation

**Files:**
- Create: `Tests/Systems.LongRun.cpp`, `Doc/Systems.md`
- Test: `Tests/Systems.LongRun.cpp`

**Interfaces:**
- Consumes: `ShipSystems` (Task 7).

- [ ] **Step 1: Write failing tests** (fixture `full.json`, failures enabled, crew 2, running preset):
  - `"orbit day-night cycle at warp"`: 90-min orbit, sun on for 55 min / off for 35 min, stepped at `dt` 1700 s for 14 days and at `dt` 10 s for 1 day → no NaN/inf, no negatives, all temps in [3, 5000]; at day 1 the cabin temp of the two runs agree within 2 K and pCO₂ within 5 %.
  - `"ship that is never managed degrades readably"`: batteries only (fuel cells off), run until crew status changes → the alert list held at least one Warning for ≥ 60 s of sim time before `Impaired` (no "opaque death").
  - `"store mass falls by what was consumed"`: `TotalStoreMass` drop over 24 h equals O₂ regulated + O₂/H₂ to fuel cells (±1e-6 rel).
- [ ] **Step 2: Run, expect failure or pass;** fix any engine bug these reveal in its owning file (with a focused unit test there first).
- [ ] **Step 3: Write `Doc/Systems.md`**: the description format (every key, unit, default), step order, the alert table, the failures gate, presets and quick-start rules, save lines, replay events, and "how a host uses it" (`Environment` fields, `TotalStoreMass`, `TakeEvents`) for M2.
- [ ] **Step 4: Run** `ctest --test-dir out/build/linux-x64-headless-release -R Systems --output-on-failure` → all Systems tests pass; then the full serial suite `ctest --test-dir out/build/linux-x64-headless-release --output-on-failure` → no new failures (milestone end).
- [ ] **Step 5: Commit** `Systems: long-run tests and Doc/Systems.md`; update the roadmap row M1 to "landed <date> (<range>, branch dgv/m1-systems)".
