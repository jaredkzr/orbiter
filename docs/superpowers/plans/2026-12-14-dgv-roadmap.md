# DeltaGlider V — milestone roadmap

Spec: `docs/superpowers/specs/2026-12-14-deltaglider-v-design.md` (approved 2026-12-14).

The spec covers several subsystems. Each milestone gets its own detailed plan
(`YYYY-MM-DD-dgv-mN-*.md`), written when the milestone before it has landed,
against the code as it is then. Each milestone leaves working, tested software.
M1's plan is written: `2026-12-14-dgv-m1-systems-engine.md`.

**M1 landed 2026-12-15** (2f9ff09a..55010ddb, branch `dgv/m1-systems`): `Src/Systems` with 8 Catch2 test programs; review fixes in; full serial suite 434/434.

**2026-12-15 hull pick:** concept 5 + two-panel V radiator (`out/concept/dgv_hull/round2/a.png`, `turnaround_a/sheet.png`); the DG-V became **nuclear** (bimodal NTR mains also make power; nuclear hover/retro; chemical RCS; no fuel cells, no solar) with a **large** bay. Spec revised (§ "User decisions (2026-12-15)", §2.1). New milestone **M1b** (reactor source), plan `2026-12-15-dgv-m1b-reactor.md`.

**M1b landed 2026-12-15** (branch `dgv/m1-systems`): `SourceType::Reactor` in `Src/Systems`, `Systems.Reactor` (21 tests) + 3 DG-V long runs on `Tests/Systems/dgv_nuclear.json` (the DG-V systems draft for M2); warp planning matches fine steps within 0.2 %. Systems tests 11/11.

**M2 plan** written 2026-12-15: `2026-12-15-dgv-m2-module.md` (branch `dgv/m2-module`).

**M2 landed 2026-12-15** (branch `dgv/m2-module`): `SystemsHost` (`Src/Vessel/Common`), the `DeltaGliderV` module on the stock DG mesh with DG-class numbers (reactors feed main/hover/retro thrust, buses gate valves, hydraulics and instruments, V radiator refused above 5 kPa), Systems MFD (POWER/HEAT/AIR/ALERTS), regulated loops in the engine (the cabin's radiator bypass: 294 ± 1 K in any attitude), Systems failures option, channels for Lua/tests, scenarios (pad running, pad cold and dark, orbit), 11 `Scenario.DGV*` tests (flight, thrust, bus loss, quick start, failures off/on, save/load, record/playback, 4 days at 10⁴×). User doc `Doc/DeltaGliderV.md`. Core fixes on the way: headless `oapiGetMFDMode`, module MFDs' font size, vessel classes sorted case-insensitively. Full serial suite 456/456 (two timing failures under a concurrent GPU load passed alone).

**M3 plan** written 2026-12-19: `2026-12-19-dgv-m3-hull.md` (branch `dgv/m3-hull`, main merged in).

**M5 plan** written 2026-12-22: `2026-12-22-dgv-m5-payload-bay.md` (living module layout B picked by the user).

**M3 look approved 2026-12-21** (branch `dgv/m3-hull-blender`): the hull was modelled in Blender by script instead of numpy (`Utils/VesselKit/DeltaGliderV/blender`), after concept 6 with concept 3's cockpit, in the Chaser livery; break parts with structure inside; side RCS jets on the tail; aerodynamics measured from the hull with a fly-by-wire flight computer (`Scenario.DGVAeroTest`). Still short of the hero standard: dark bell interiors, no cabin or bay lights, fin registration soft closer than 3 m. Deferred: broken pieces thrown too high. Full serial suite 465/465 with main merged in.

| # | Milestone | Spec sections | Delivers | Depends on | User gate |
|---|---|---|---|---|---|
| M0 | Hull concepts | 8 (hull), concept-to-part stages 1–3 | Brief (DG silhouette, bay with doors, radiator, hatch, dock, gear, RCS, main/retro/hover, solar area, no scram), style render, round of 6 + gallery, turnaround of the pick. Outputs `out/concept/dgv_hull/`. Runs alongside M1. **Picked 2026-12-15: 5, radiator A.** | — | **Pick a concept; approve the turnaround** |
| M1 | Systems engine | 1, 2, 3, 4, 4.5, 6 (stores), 10, Stepping | `Src/Systems` (OrbiterSystems static lib, no OAPI): JSON description, electrical, thermal (implicit, warp-stable), cabin gas, stores, alerts + crew status with the failures gate, controls + presets (quick start) + event log, save lines. Catch2 tests only. | — | — |
| M1b | Reactor source | 2.1, 3, 5, 6 | Bimodal reactor source in `Src/Systems`: start-up on battery, load following, heat derate, scram latch, decay heat, thrust demand/ramp, warp-stable derate planning, `SYS RX`, alerts, DG-V nuclear fixture + long run. | M1 | — |
| M2 | DG-V on a placeholder mesh | 1 (host), 5, 8 (flight model, scenarios), 10 | `Src/Vessel/Common/SystemsHost` (environment from OAPI, mass from stores, thruster/animation gates, scenario lines, replay events), `Src/Vessel/DeltaGliderV` module on a copy of the stock DG mesh, `Vessels/DeltaGliderV/systems.json` sized for **weeks**, "Systems failures" option, keys for quick start, minimal systems MFD, scenarios (pad running, pad cold-and-dark, orbit). Scenario tests: quick start, bus loss kills RCS, save/reload, warp 10⁴× stable. | M1b | — |
| M3 | Real hull | 8 (hull, damage) | Scripted Blender builder for the hull (concept-to-part stages 5–6 adapted to a vessel), textures, animations (gear, bay doors, radiator, hatch, nose cone/dock), thruster and light positions from the hull's hardpoints, damage parts, review sheet. | M0, M2 | **Look approval** |
| M4 | 2D panel (full) + basic VC | 9 | 2D pages: main flight, overhead/systems (electrical, thermal, cabin), bay/payload; **exterior and cabin light buttons** (user, 2026-12-21: buttons matter more than hotkeys: `lt_land`, `lt_dock`, `lt_flood`, `lt_cabin`, `lights`); master caution/warning + caution list; relit photographic art (ART-SPEC v2). Basic VC: cabin, seat, MFDs, HUD, flight-critical clickables, master caution. Panel input tests. | M2 (M3 for the VC interior) | **Panel look review** |
| M5 | Payload bay | 7, 6 (inventory/transfer) | **Living module** (user, 2026-12-22; spec §7.1): 3 m, optional, at the front of the bay, with the passage from the cabin's aft door. **Payload options and a window to choose them** (user, 2026-12-22; spec §7.2). Bay slots (attachments), arm/release with spring push, sample satellite (second engine user: battery, solar, loads, thermal; bay page status while attached), `CargoCrate` class (small/medium, contents label), unload to the ground beside the ship / load within reach, inventory page, store transfer between docked engine ships. Scenario tests: deploy separates cleanly, unload at a base then reload, save with crates on the ground; takeoff and landing with the module aboard and the rear empty; a week for four. | M2, M4 | **Layout pick for the living module (grey mock-up) before it is modelled; one look review of satellite, crate + module meshes** |
| M6 | Acceptance | Intent (success story) | Full serial ctest, offscreen screenshots, playtest of the success story with the `playtest` skill, fixes. | M0–M5 | User |
| M7 | Detailed VC | 9 (VC detailed) | Modelled panels with every 2D control reachable in 3D; the light switches as modelled, clickable switches; own concept and look gates. | M6 | **Concept pick; look approval** |
| later | `vessel.def` `systems` block | (spec: follow-up) | Separate design. | M6 | — |

Order of work: M0 ∥ M1 → M1b → M2 → M3 → M4 → M5 → M6 → M7.

Project rules that apply to every milestone:
- The stock DeltaGlider (`Src/Vessel/DeltaGlider`, its meshes, configs and scenarios) is never modified. Its code is a reference only.
- Systems behaviour lives in `Src/Systems`, never in DG-V-only code.
- Vulkan only. Never copy from LGPL D3D9Client code.
- Branches `dgv/mN-*`, pushed to origin freely; **ask before any merge into or push to main**. No CI.
- `ctest` serially (parallel runs clobber the build-tree `Orbiter.cfg`); focused tests per task; full serial suite at each milestone's end, on the main build too.
- Vulkan checks offscreen (`ORBITER_VK_OFFSCREEN=1` + screenshot/exit variables), one Orbiter session at a time.
- Never `git checkout` files with uncommitted edits.
- At most 2 agents at once, no sub-agents.
- Never cross a user gate (table above) without the user.
