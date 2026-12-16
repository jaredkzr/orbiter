# DG-V M2: the DeltaGlider V module on a placeholder mesh

> Execution: native/inline, task by task, checkbox steps. Branch `dgv/m2-module` from `dgv/m1-systems` (worktree `/home/jared/orbiter-wt/dgv`). Not merged into main without asking.

**Goal:** a flyable `DeltaGliderV` vessel whose power, heat, cabin air and engines run on the systems engine (`Src/Systems`): reactors gate the main, hover and retro engines, buses gate valves, doors and instruments, it saves and replays, it can start cold and dark or quick-started, and the "Systems failures" option decides whether neglect can end the flight.

**Spec:** `docs/superpowers/specs/2026-12-14-deltaglider-v-design.md` §1, §2.1, §5, §8, §10, "Stepping and time warp", decisions of 2026-12-15 (nuclear, DG-class numbers). Roadmap row M2.

**Not in M2:** the real hull (M3), the 2D panel and VC (M4: M2 flies in Orbiter's generic glass cockpit), the bay and crates (M5), nuclear plume looks (M3), audio cues (M4).

## Global constraints

- The stock DeltaGlider (`Src/Vessel/DeltaGlider`, its meshes, configs, scenarios) is not modified. M2 *reads* its mesh (`DG/deltaglider_ns`) as the placeholder and copies a few small pieces of its MIT code (aero coefficient functions, animation definitions) with a note naming the source.
- Systems behaviour stays in `Src/Systems`; the module only maps it onto Orbiter (thrusters, animations, HUD/MFD, keys).
- Systems step only on the flown ship (`oapiGetFocusObject`); other DG-Vs hold their state.
- DG-class flight numbers (user decision 2026-12-15): the stock DG's realistic-model mass, thrust and Isp; the main tank holds "liquid hydrogen" by name only.
- Scenario tests are headless Lua (`Scenarios/Tests/*.scn` + `Script/Tests/*.lua`, `--fixedstep=0.02`), registered by the existing glob; timeouts/env set in `Tests/CMakeLists.txt`.
- Serial ctest only. Focused tests per task; the full serial suite at the end (worktree, with the worktree traps in memory: SPICE off, cfgs and generated data copied).

## Review focus

1. **Warp:** at 10⁴× for two sim-days the host passes a step-averaged environment (sunlit fraction, not a sample); no NaN, no false alerts, reactors stay up with the radiator out.
2. **Engines without a reactor:** main/hover/retro give zero thrust with the reactors off, starting or scrammed, whatever the throttle; full thrust only after the ramp; no thrust "stuck" after a reactor comes back (max thrust restored).
3. **Bus loss:** RCS dead when its valve load is unpowered, alive again when power returns; doors stop mid-travel without hydraulics and resume after.
4. **Save/load and replay:** a mid-flight save restores every switch, store, temperature and reactor state; recorded switch events replay to the same state.
5. **Failures gate:** off → never incapacitated; on → incapacitated locks every control with a readable reason, and quick start does not undo it.
6. **No stock DG change:** `git diff main -- Src/Vessel/DeltaGlider Scenarios/Delta-glider` is empty.

## File structure

| File | Responsibility |
|---|---|
| `Src/Orbiter/Config.{h,cpp}`, `Src/Orbiter/SettingsUI.cpp`, `Src/Orbiter/OrbiterAPI.cpp`, `Orbitersdk/include/OrbiterAPI.h` | "Systems failures" option (`SystemsFailures` in Orbiter.cfg, Simulation page row, `ORBITER_SYSTEMS_FAILURES` env override like `ORBITER_DAMAGE`, `oapiSystemsFailures()`) |
| `Src/Orbiter/GenericVessel.cpp`, `Orbitersdk/include/OrbiterAPI.h` | channels/actions reach C++ vessels: `VMSG_CHANNEL_GET/SET`, `VMSG_ACTION` through `clbkGeneric` when the vessel is not a definition's |
| `Src/Vessel/Common/SystemsEnv.{h,cpp}` | pure (no OAPI): Kepler propagation of the osculating orbit over a step → sunlit fraction and mean directions; thrust-demand mapping |
| `Src/Vessel/Common/SystemsHost.{h,cpp}` | OAPI side: owns `osys::ShipSystems`; environment from OAPI; step on focus; mass; save/load; events ↔ RecordEvent/playback; channels; failures option; crew lock |
| `Src/Vessel/DeltaGliderV/*` | the module: `DeltaGliderV.{h,cpp}` (flight model, thrusters, animations, keys), `SystemsMfd.{h,cpp}`, `CMakeLists.txt`, `Config/DeltaGliderV.cfg`, `Config/DeltaGliderV/systems.json` |
| `Scenarios/DeltaGlider V/*.scn` | Pad (running), Pad (cold and dark), Orbit |
| `Scenarios/Tests/DGV*.scn`, `Script/Tests/DGV*.lua` | scenario tests |
| `Tests/Systems.HostEnv.cpp` | unit tests of `SystemsEnv` |
| `Doc/Systems.md`, `Doc/DeltaGliderV.md` | host notes; the ship's keys, start-up checklist, channels |

---

### Task 1: Systems failures option and channels for C++ vessels

- [ ] `CfgLogicPrm.SystemsFailures` (int, default 0) read/written as `SystemsFailures`; Simulation page row "Systems failures": "Off: systems give warnings only. On: neglect can incapacitate the crew and end the flight."; env `ORBITER_SYSTEMS_FAILURES` overrides; `oapiSystemsFailures()` in the SDK.
- [ ] `VMSG_CHANNEL_GET` (context `VESSELCHANNEL {const char *name; double value;}`, returns 1 if known), `VMSG_CHANNEL_SET`, `VMSG_ACTION` (context the action name). `oapiVesselChannel/SetVesselChannel/VesselAction` fall back to them for non-definition vessels, so Lua `v:channel`, `v:set_channel`, `v:action` and the playtest skill work on the DG-V.
- [ ] Test: the existing VesselDef channel tests still pass; the DG-V tests (Task 7) exercise the fallback. Config round trip: set, save, reload (follow the existing Config test if there is one, else a scenario-free unit test).
- [ ] Commit `Core: Systems failures option; vessel channels and actions for module vessels`.

### Task 2: SystemsEnv (pure) with unit tests

- `StepSun(elements, mu, bodyRadius, sunDirGlobal, t0, dt, n)` → sunlit fraction over [t0, t0+dt] and the mean planet-to-ship direction, by Kepler propagation at `n` = clamp(dt / 60, 1, 64) points (cylindrical shadow). Short steps (n = 1) = the instantaneous value.
- `ThrustDemand(levels…)` → per reactor 0..1: its main engine's level plus its share of hover and retro flow, normalised by the main engine's flow, clamped.
- [ ] Failing tests `Systems.HostEnv`: a 400 km circular Earth orbit in the ecliptic → shadow fraction 0.39 ± 0.01 averaged over one period, from a single 5555 s step as from 1 s steps; a high-beta orbit → 0 shadow; n = 1 at dt ≤ 60 s; demand mapping cases (main only, hover only, both clamp at 1).
- [ ] Implement, run, commit `Systems host: step-averaged sunlight and thrust demand`.

### Task 3: SystemsHost (OAPI side)

- `Init(VESSEL4*, path)`: `LoadDescriptionFile`; on failure log the loader's message and run without systems (the ship still flies, a debug string says why).
- `PreStep(simt, simdt)`: only when the vessel has the focus. Environment: sun direction/flux in the ship frame (1361 W/m² × (1 AU / r)² × sunlit fraction from Task 2 when dt > 60 s), planet direction, planet IR (scaled by (R/r)²) and albedo, atmosphere p/T/ρ, airspeed, `thrustDemand` (from the ship's callback). `Step`, then `SetEmptyMass(dry + TotalStoreMass())`.
- Save: `SaveLines()` as scenario lines; load: `SYS …` lines to `ParseLine`; a scenario with **no** SYS lines starts **running** (quick start at load); `SYS PRESET cold` starts cold and dark.
- Events: after each step `TakeEvents()` → `RecordEvent("SYS", "<id> <value>")` (presets as `@preset:<name>`); `clbkPlaybackEvent("SYS", …)` → `ApplyEvent`.
- Failures: `SetFailuresEnabled(oapiSystemsFailures())` at start and on option change.
- Channels (`sys:ctrl:<id>` get/set, `sys:bus:<id>`, `sys:rx:<id>` state, `sys:rxcap:<id>`, `sys:thrust:<id>`, `sys:node:<id>` K, `sys:store:<id>` kg, `sys:pO2`, `sys:pCO2`, `sys:press`, `sys:crew` 0/1/2, `sys:caution`, `sys:warning`, `sys:alerts` count, `sys:alert:<code>` 0/1/2) and actions (`quickstart`, `cold`, `toggle:<control>`).
- Crew lock: `Incapacitated` → the host reports it; the ship zeroes and refuses thrust, keys and switches; a banner with `CrewReason()` ("Crew incapacitated: cabin CO2 reached 4.1 kPa. The flight is over; reload to try again.").
- [ ] Tests come with the ship (Tasks 4–7). Commit `Systems host: environment, mass, save, replay events, channels`.

### Task 4: DeltaGliderV module, flight first

- Class `DeltaGliderV : VESSEL4`, module `DeltaGliderV`, cfg `Config/Vessels/DeltaGliderV.cfg`, mesh `DG/deltaglider_ns` (labels from the DG mesh through `meshc` into this module's build dir).
- Flight model from the stock DG (realistic level): empty mass, inertia, cross sections, airfoils (VLiftCoeff/HLiftCoeff copied with a source note), control surfaces, touchdown points (gear up/down), main ×2 / retro ×2 / hover ×3 / RCS on a **separate** RCS tank, main/hover/retro on the main tank; DG-class thrust and Isp.
- Animations on the DG mesh: gear, nose cone, top hatch, retro covers, hover doors, radiator, airbrake, control surfaces. Keys as the stock DG for flight items (G gear, K nose cone, Ctrl+B airbrake…; checked against Keymap and DG's bindings, written in `Doc/DeltaGliderV.md`).
- Docking port behind the nose cone; nose cone gates it (as DG).
- [ ] Failing scenario test `DGVFlightTest`: on the SLF, quick-started: main at full → airborne before 2 500 m; hover lifts it off a pad; gear and nose cone animate. Systems hookup is not required yet (reactors forced on in this task's test via channels if needed).
- [ ] Implement, run, commit `DeltaGliderV: module, DG-class flight model and animations on the placeholder mesh`.

### Task 5: Systems hookup

- `Config/DeltaGliderV/systems.json` from `Tests/Systems/dgv_nuclear.json` plus loads: `main_valves` (main_a), `aux_valves` (hover/retro, main_b), `rcs_valves` (ess), `hydraulics` (main_b), `hud`, `mfd_l`, `mfd_r` (ess); controls for each; a hidden control `rad_deployed` (the radiator's effective state, set by the host from the animation) separate from the pilot's `rad_switch`.
- Each step, before `Step`: thrust demand per reactor (Task 2) from the commanded group levels. After: each reactor-fed thruster's max = nominal × `ThrustAvailable(rx)` × (its valve load powered); RCS max = nominal × (rcs_valves powered). Max thrust restored the moment conditions return.
- Hydraulics unpowered → every door and the gear stop where they are; resume when powered. Radiator: `rad_switch` drives the animation; refused (and a message) above 5 kPa dynamic pressure; `rad_deployed` = animation state ≥ 0.99.
- Avionics: HUD off and the two MFDs blank while their loads are unpowered (restored as they were).
- [ ] Failing scenario tests: `DGVThrustTest` (reactors off/starting/scrammed → zero main/hover/retro thrust at full throttle; online → thrust ramps to full within `rampTime` + a frame; scram mid-burn → zero), `DGVBusLossTest` (in orbit: RCS fires; ess dead → no RCS thrust; restored → RCS again; gear stops mid-travel without hydraulics, resumes).
- [ ] Implement, run, commit `DeltaGliderV: reactors drive the engines; buses gate valves, doors and instruments`.

### Task 6: Systems MFD, keys, quick start, crew lock

- MFD mode "Systems" registered by the module (pages POWER, HEAT, AIR, ALERTS; a cursor over the page's switches with a toggle button; QS = quick start; the master caution/warning shown on every page). Works in the glass cockpit, and later in the panel.
- Keys: quick start, radiator, master caution reset (silences, does not clear), free keys chosen and documented.
- Crew lock as Task 3 (thrusters, keys, MFD buttons, channels refused; banner).
- [ ] Failing scenario tests: `DGVQuickStartTest` (cold-and-dark pad → `quickstart` action → all buses powered, both reactors on, no alerts after 10 s; by switches in the documented order → the same within start time), `DGVFailuresTest` (scrubber off, sealed cabin, warp: option off → CO2 warning, crew nominal, controls work; option on → incapacitated within the documented time, thrust refused, `quickstart` refused, reason text non-empty).
- [ ] Implement, run, commit `DeltaGliderV: systems MFD, quick start key, crew lock`.

### Task 7: Scenarios, save/load, warp, replay

- `Scenarios/DeltaGlider V/`: "Pad (running)", "Pad (cold and dark)" (`SYS PRESET cold`), "Orbit" (400 km, radiator out).
- [ ] Failing scenario tests: `DGVSaveTest` → `DGVLoadTest` (fixture pair like VesselDefSave/Load: change switches, stores and temperatures, save, reload: every `sys:` channel equal), `DGVWarpTest` (orbit, 10⁴× for two sim-days: no NaN, no alerts, reactors on, cabin within ±2 K of set; radiator stowed: RX HOT may show, no scram), `DGVReplayTest` (record switch changes and a quick start, play back: same channels at the end; follow the existing playback test pattern).
- [ ] Implement, run, commit `DeltaGliderV: scenarios; save, warp and replay tests`.

### Task 8: Docs and acceptance

- [ ] `Doc/DeltaGliderV.md` (keys, start-up checklist, channels, what the warnings mean); `Doc/Systems.md` host section updated.
- [ ] `git diff dgv/m1-systems -- Src/Vessel/DeltaGlider Scenarios/Delta-glider` empty.
- [ ] Full serial ctest in the worktree; fix anything broken. Offscreen Vulkan screenshot of the DG-V on the pad (placeholder mesh) as a smoke check.
- [ ] Roadmap: M2 landed; push `dgv/m2-module`; ask the user about merging M1 + M1b + M2 into main.
