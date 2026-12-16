# DG-V M1b: Reactor source in the ship systems engine

> Execution: native/inline, task by task, checkbox steps. Branch `dgv/m1-systems` (continues M1; not merged into main).

**Goal:** The systems engine gains a generic **bimodal nuclear reactor** source, so the DG-V (and any later ship) can run on reactors that make electricity when idling and give thrust from the same heat, limited by how much heat the radiator can shed.

**Why now:** the 2026-12-15 hull pick made the DG-V nuclear (spec §"User decisions (2026-12-15)", §2.1). M2 needs the reactor before the DG-V module can be wired. Fuel cells, APU and solar stay in the engine unchanged (other ships, the sample satellite).

**Spec:** `docs/superpowers/specs/2026-12-14-deltaglider-v-design.md` §2.1, §3, §5, §6. Format doc: `Doc/Systems.md`.

## Global constraints (M1's still hold)

- No Orbiter/OAPI includes in `Src/Systems`.
- SI units; temperatures K.
- Stable at any warp: `dt` up to 3600 s, finite and bounded; no oscillation of reactor output between long steps.
- Quick start (`running` preset) brings reactors online at once; never changes temperatures or stores.
- No radiation, neutronics, fuel burn-up or meltdown (spec non-goals).
- Tests: `ctest --test-dir out/build/linux-x64-headless-release -R Systems --output-on-failure` (serial). Full serial suite at M2's end, not here.
- Commit per task.

## Review focus

1. **Warp:** a stowed radiator at 3600 s steps settles to the same derated output as 1 s steps (±5 %), never flips between full and zero.
2. **Decay heat exactness:** one 3600 s step deposits the same energy as 3600 one-second steps (±0.1 %).
3. **Scram latch:** a scrammed reactor cannot be restarted by toggling its switch until it has cooled below the derate temperature, and then needs its full start time.
4. **Bus dead during start:** the start clock does not run without bus power; no division by zero, no negative states.
5. **Save lines** for a reactor mid-start, online, scrammed and decaying round-trip exactly; garbage is refused.

## The description (additions)

```json
{ "type": "reactor", "id": "rx1", "bus": "main_a", "control": "rx1", "heatNode": "rx1_core",
  "maxPower": 15000, "efficiency": 0.25, "startTime": 240,
  "limitTemp": 620, "scramTemp": 700, "rampTime": 5,
  "thrustLeak": 0.0, "decayFraction": 0.0622 }
```

- `maxPower` W electric; thermal power in power mode = electric / `efficiency`; waste = thermal − electric, onto `heatNode`.
- Load-following like a fuel cell: the reactor makes only the electric power its network uses (plus battery charging).
- Electric capacity derates linearly from `maxPower` at `limitTemp` to 0 at `scramTemp` (node temperature). At `scramTemp` the reactor **scrams**.
- Thrust: `Environment::thrustDemand[id]` (0..1, set by the host from main + hover + retro flow). `ThrustAvailable(id)` = 0 unless online; ramps toward the demand at 1/`rampTime` per second; 0 when scrammed. While thrust > 0.01 the converter's waste heat leaves with the propellant (node gets `thrustLeak` × thrust × `maxPower`/`efficiency` only) and full electric capacity is available regardless of temperature (the propellant is the heat sink).
- Decay heat after shutdown or scram: P(t) = `decayFraction` · P₀ · (t^−0.2 − (t+T_op)^−0.2), t ≥ 1 s since shutdown, P₀ the thermal power averaged over the last running minute, T_op the running time; integrated exactly over each step (t^0.8/0.8 antiderivative), onto `heatNode`.
- Loader errors name the key: missing `heatNode`, `efficiency` ∉ (0,1), `scramTemp` ≤ `limitTemp`, negative times.

## File structure

| File | Change |
|---|---|
| `Src/Systems/Types.h` | `Environment::thrustDemand` (map id → 0..1) |
| `Src/Systems/Description.{h,cpp}` | `SourceType::Reactor` + fields, validation |
| `Src/Systems/Electrical.{h,cpp}` | reactor state machine, capacity with derate, decay heat, thrust ramp, `RxState`, queries, save setters; a node-temperature input |
| `Src/Systems/ShipSystems.{h,cpp}` | passes node temperatures, plans reactor caps at long steps (trial solves, like `PlanHeaters`), `SYS RX` save line, alerts inputs, quick start |
| `Src/Systems/Alerts.{h,cpp}` | REACTOR START / HOT / SCRAM / OFF |
| `Tests/Systems.Reactor.cpp`, `Tests/Systems/reactor.json`, `Tests/Systems/dgv_nuclear.json` | tests and fixtures |
| `Tests/CMakeLists.txt` | `add_systems_test(Systems.Reactor)` |
| `Doc/Systems.md` | reactor section, thrust demand, alerts, save line |

---

### Task 1: Description

- [x] Failing tests in `Systems.Description` (or `Systems.Reactor`): reactor parses with every field; defaults (`efficiency` 0.25, `rampTime` 5, `decayFraction` 0.0622, `thrustLeak` 0); each bad case above returns false with the key in the message.
- [x] Implement `SourceType::Reactor` in the loader.
- [x] Run, commit `Systems: reactor source in the description`.

### Task 2: Reactor states and power mode

`enum class RxState { Off, Starting, On, Scrammed }`; `RxState ReactorState(id)`, `double ReactorElapsed(id)`, `double ReactorThermal(id)` (W this step), `double ReactorCapacity(id)` (W electric available this step). `Electrical::Step` gains an overload with a `NumFn nodeTemp`.

- [x] Failing tests (`reactor.json`: one reactor, battery, 6 kW load, a 2e5 J/K core node):
  - `starts on battery power`: switch on → `Starting`, `On` after `startTime`; `StartSourcesNow` → `On` at once.
  - `start clock needs bus power`: battery off and no other source → stays `Starting`, elapsed 0 after 600 s; battery on → counts.
  - `load follows`: 6 kW load → output 6000 W, waste heat on core 18000 W (eff 0.25), battery untouched.
  - `surplus charges the battery` within `maxRate`, reactor output = load + charge.
  - `derate`: core held at (limit+scram)/2 → capacity 7500 W; 10 kW of loads → shedding as for any short supply.
  - `switch off` → `Off`, output 0 the same step.
- [x] Implement (reactors join the generator list for supply and throttling; no store draw).
- [x] Run, commit `Systems: reactor start-up, load following and heat derate`.

### Task 3: Scram and decay heat

- [x] Failing tests:
  - `scram at scramTemp`: core forced to `scramTemp` → `Scrammed`, output 0, loads fall back to the battery.
  - `scram latch`: toggling the switch while core > `limitTemp` stays `Scrammed`; below → switch on gives `Starting` with a full `startTime`.
  - `decay heat after an hour at full power`: heat at t = 10 s matches the formula (±1e-6 rel); falls monotonically; < 1 % of P₀ after 24 h.
  - `decay heat is exact at warp`: energy from one 3600 s step = Σ of 3600 1 s steps (±0.1 %).
  - `decay heat without cooling raises the core`: pump off after a scram → core temperature rises, finite, bounded (< 5000 K) over 48 h of 3600 s steps.
- [x] Implement.
- [x] Run, commit `Systems: reactor scram latch and decay heat`.

### Task 4: Thrust mode

- [x] Failing tests:
  - `no thrust unless online`: demand 1 with reactor `Off`/`Starting`/`Scrammed` → `ThrustAvailable` 0.
  - `ramp`: online, demand 0 → 1 → available 0.2 after 1 s, 1 after 5 s (`rampTime` 5); at a 60 s step → 1; demand falls → available follows at once.
  - `propellant carries the heat`: online, demand 1, core above `limitTemp` → electric capacity `maxPower`, core waste heat = leak only.
- [x] Implement (`Environment::thrustDemand`, `ThrustAvailable(id)`).
- [x] Run, commit `Systems: reactor thrust demand, ramp and propellant cooling`.

### Task 5: Warp-stable derate (ShipSystems)

At steps > 60 s, `ShipSystems::Step` plans each reactor's electric cap before the electrical step: two thermal trial solves (waste heat at the full asked-for output, and at zero) give the end-of-step core temperature as a function of waste heat; the cap is the output whose waste heat ends the step at the derate line for that temperature (solve the linear relation; clamp to [0, maxPower]). Short steps use the node temperature directly.

- [x] Failing tests (`dgv_nuclear.json`, full ship, radiator stowed):
  - `stowed radiator derates, no oscillation`: 10 kW demand, 48 h of 3600 s steps → output in the last 24 h varies < 1 % step to step; no scram.
  - `matches fine steps`: the settled output equals a 1 s-step run's settled output ±5 %.
  - `deployed radiator gives full power`: same with radiator deployed → full demand met, core < `limitTemp`.
- [x] Implement.
- [x] Run, commit `Systems: reactor output planned against the radiator at long steps`.

### Task 6: Save lines, presets, alerts

- `SYS RX <id> <state 0..3> <elapsed> <P0> <opTime> <sinceShutdown> <thrustAvail>`.
- `running` preset: reactors `On` at once (`StartSourcesNow`), like fuel cells.
- Alerts: `RX_START` caution "REACTOR n START" while starting; `RX_HOT` caution while derating; `RX_SCRAM` warning while scrammed; `RX_OFF` caution when its control is off and its bus network is short of power. Overridable like the others.
- [x] Failing tests: round trip of each state (mid-start, online, scrammed + decaying) reproduces the next 600 s exactly; bad numbers/unknown id → `ParseLine` false, no change; each alert raised and cleared; quick start from `cold` → reactors `On`, no stores or temperatures changed.
- [x] Implement.
- [x] Run, commit `Systems: reactor save lines, quick start and alerts`.

### Task 7: DG-V fixture long run and docs

`Tests/Systems/dgv_nuclear.json` is the first draft of the DG-V's systems (M2 copies and tunes it into `Vessels/DeltaGliderV/systems.json`): two reactors (one per main engine, one bus each, a tie), battery sized to start both reactors and carry essentials for 30 min, two radiator panels (two-sided, ≈ 32 m² total), a coolant loop core → radiator, cabin, crew 2, O₂ store for ≥ 14 days, no fuel cell, no H₂, no solar.

- [x] Failing tests (`Systems.LongRun`):
  - `two weeks in orbit on reactors`: sun/shade cycle, radiator deployed, 60 s steps then 3600 s steps → no alerts, crew nominal, O₂ > 0 after 14 days.
  - `cold and dark to running`: `cold` → battery + reactors started by switches in order → online after `startTime`, all buses powered.
- [x] Implement fixture numbers (documented in the JSON's comments field / `Doc/Systems.md`).
- [x] `Doc/Systems.md`: reactor section, `thrustDemand`, alerts table rows, `SYS RX`.
- [x] Run all `Systems` tests, commit `Systems: DG-V nuclear fixture, long run, reactor docs`; update the roadmap's M1b row; push `dgv/m1-systems` to origin.
