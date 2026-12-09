# Base builder — milestone roadmap

Spec: `docs/superpowers/specs/2026-12-08-base-builder-design.md` (approved 2026-12-08).

The spec covers several subsystems. Each milestone below gets its own
detailed plan (`2026-12-08-base-builder-mN-*.md` or later dates), written when
the milestone before it has landed, against the code as it is then. Each
milestone leaves working, tested software.

| # | Milestone | Spec sections | Delivers | Depends on |
|---|---|---|---|---|
| M1 | Save-carried bases | 1 (BEGIN_BASES), 3 (text form) | A base made from text; `BEGIN_BASES` NEW/EDIT/REMOVE read before vessels and written on save; VK lights from the save. Round-trip tested. | — |
| M2 | Worlds | 1, 2, 5 (ship snapshots) | `Worlds/<name>/` folders, `BEGIN_WORLD`, autosave rotation, quicksave into the world, `BEGIN_SHIPDEFS` + `ShipDefs/` snapshots, launcher Worlds tab (Continue / Load / New from scenario / Fresh start with a first ship / Rename / Delete). | M1 |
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
