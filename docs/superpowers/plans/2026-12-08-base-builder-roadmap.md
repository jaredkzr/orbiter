# Base builder — milestone roadmap

Spec: `docs/superpowers/specs/2026-12-08-base-builder-design.md` (approved 2026-12-08).

The spec covers several subsystems. Each milestone below gets its own
detailed plan (`2026-12-08-base-builder-mN-*.md` or later dates), written when
the milestone before it has landed, against the code as it is then. Each
milestone leaves working, tested software.

| # | Milestone | Spec sections | Delivers | Depends on |
|---|---|---|---|---|
| M1 | Save-carried bases — **landed 2026-12-09** (b14f5d0..e1bd197, branch base-builder/m1) | 1 (BEGIN_BASES), 3 (text form) | A base made from text; `BEGIN_BASES` NEW/EDIT/REMOVE applied in each Planet constructor before `Planet::Setup` (so levelling, decks and dry land come from the final list) and written on save; damaged sections kept; VK lights and runway lights from the base's own text. Round-trip tested; full serial ctest 342/342. | — |
| M2 | Worlds — **landed 2026-12-10** (d2ca8d2..HEAD, branch base-builder/m2; final review fixes included) | 1, 2, 5 (ship snapshots) | `Worlds/<name>/` folders, `BEGIN_WORLD`, autosave rotation, quicksave into the world, `BEGIN_SHIPDEFS` + `ShipDefs/` snapshots, launcher Worlds tab (Continue / Load / New from scenario / Fresh start with a first ship / Rename / Delete). | M1 |
| M3 | Live base edits | 3 | `BaseEdit` API: create / delete / add, move, remove object at runtime; per-base rebuild of levelling (TerrainDetail flats, tile invalidation), collision hulls (content-hash cache), pads and runways, nav; VK client rebuilds the changed base. Lua bindings for tests. Parked-ship refusal rules. | M1 |
| M4 | Piece catalogue + Earth clearing | 4 (catalogue), 9, 7 (body variants) | `Config/BaseKit/Catalogue.cfg` generated from `footprints.json` / `kit_lights.json`; closest-match body variants; city and scatter runtime clearing + `BEGIN_CLEARED`. | M3 |
| M5 | Builder mode UI | 4 | Site picker on map/globe, placement camera, catalogue panel, ghost preview with rule colours, Creator gizmo move/rotate, delete, undo/redo, stock base copy-on-edit + Reset to stock. | M3, M4 |
| M6 | Launch dialog + orbit spawn | 5 | Spawn stock/Creator ships on pads and runway thresholds (size and occupancy checks), orbit spawn (body, altitude or Ap/Pe, inclination, LAN), last-ship-lost opens the dialog. | M2, M3 |
| M7 | Floating bases | 4 (floating) | Aerostats as pieces adding 75 m decks; deck-only placement; floating base creation at a chosen altitude. | M5 |
| M8 | Ground patch + roads | 7 | Procedural ground patch per footprint (body material), road piece (graded, drawn). | M3, M5 |
| M9 | Art: corridor kit, launch mount, aerostat walkways | 8 | **STOP: ask the user before starting any Blender work.** Then the three kits via `Utils/BaseKit/blender_kit.py`, catalogue entries, snap points, strip decks for walkways. | M5, M7 |
| — | Acceptance | 6 | Full serial ctest, offscreen screenshots (Moon, Mars, exoplanet, floating), frame-time check with the bench harness, playtest of the success story. | all |

Order of work: M1 → M2 and M3 (either order) → M4 → M5 → M6 → M7 → M8 →
(ask) M9 → acceptance.

Project rules that apply to every milestone:
- Vulkan only; D3D9 needs no support.
- Run `ctest` serially (parallel runs clobber the build-tree `Orbiter.cfg`).
  Focused tests per task; the full serial suite only at each milestone's end.
- Vulkan checks run offscreen (`ORBITER_VK_OFFSCREEN=1` and the screenshot/exit
  variables), one Orbiter session at a time.
- Never `git checkout` files with uncommitted edits.
- New art (M9 only) is CC0, made by Blender scripts; ask first.

## Notes for later milestones (from M1)

- Saved bases are applied while the world is made (`WorldBases::ApplyToPlanet`
  in the Planet constructor). M3's live edits cannot rely on that: changing a
  base mid-session must redo what `Base::Setup` and `Planet::Setup` did —
  ElevationManager decks and dry land (no removal API yet), TerrainDetail
  flats (`basesOnce` is a `std::once_flag`), collision hulls, the VK base.
- `Planet::RemoveBase` does not tell vessels' NAV receivers about removed
  VORs; fine at load, needed for M3.
- Deferred minors from the M1 review: handle-type checks in
  `oapiGetBaseSourceText`/`oapiGetBaseVkLights`/`oapiGetPlanetNavCount`; a
  `BEGIN_BASES` line inside another section is taken; `NAME` vs the text's
  `Name =` mismatch unwarned; test hook `ORBITER_TEST_REMOVE_BASE` ships.

## Notes for later milestones (from M2)

- A world session is a world by its path (`worlds::WorldOfSave`): any
  `Worlds/<Name>/Saves/*.scn` launched. `WorldSession` (on `Orbiter`) holds
  the class overrides (`generic_vessel::SetClassOverride`) mapping each
  Creator class to `ShipDefs/<Class>@<hash>/vessel.def`; a staged ship's
  member classes (`Cls/S1`) resolve inside their ship's snapshot. One design
  per class per session: M6 spawning a Creator ship into a world whose save
  already flies an older design of that class must decide (keep the
  session's, or spawn under the new one with its own override).
- `WorldSession::WriteSections` is the hook for "spawning copies the
  design": it snapshots any Creator class without an override on the next
  save. Save 0 (`start.scn`) gets its snapshots at creation
  (`shipdefs::AddSnapshots`).
- World saves carry `BEGIN_BASES` (M1) as ordinary saves do; the exit
  autosave is written before `worldBases.Clear()`. M3's live edits must keep
  `worldBases` current so the next autosave carries them.
- Saves: `SaveWorld(kind)` (quick, autosave; Lua `oapi.world_save`);
  rotation keeps the newest 5 autosaves plus the save the session was loaded
  from (Restart goes back to it). Failures: `oapi.world_save_error`, a
  notification on the first failed timed autosave, the launcher's error for
  the exit save.
- Deferred minors from the M2 review: unchecked write completion (disk full),
  absolute `ORBITER_WORLDS_DIR` outside the Orbiter folder, corrupt snapshot
  loads as a plain vessel, failed snapshot only logged, first-save copy
  hitch unmeasured, relaunch exit autosaves, UTC vs local times, 64 bytes vs
  characters, page error never cleared, `.renaming` leftover, same-second
  save order.
