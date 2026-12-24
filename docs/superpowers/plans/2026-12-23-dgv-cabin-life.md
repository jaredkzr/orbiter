# DG-V: life in the cabin (branch dgv/cabin-life)

User, 2026-12-23: all thirteen suggestions; the mascot is a small stuffed capybara wearing a space helmet.
Rules that hold: nothing intrusive by default; every control also in the cockpit; `Src/Person` stays a generic base
(no Orbiter, no DG-V in it); aviation and microgravity style, no boat; stock DG untouched.

| Round | Things | Built on |
|---|---|---|
| 1 | loose things to grab and throw; the capybara on its cord; the overhead pod (lamps, air outlets); torch | new `Src/Person/Loose` (small bodies against Solids), DgvRoam, dgv_seat.py |
| 2 | kneeboard with live checklists; sun visors and window shades; seat adjustment | Start-up steps of the Systems page, `EyeAt`, DgvMove |
| 3 | meals; water blobs; window camera and photo board; music, intercom, muffled next door | stores `food`, module galley, core audio engine |
| 4 | cabin faults (off by default), extinguisher, oxygen masks, access panels with fuses | Src/Systems, new wall plates |

Decisions taken here:
- **Faults are opt-in** (a switch, off by default): a flight that does not ask for them never has one.
- Meals: food is used by the crew as before; a meal by hand only changes who takes it and when. Hunger never harms.
- What is loose rides in the ship's frame: it feels weight less thrust and drag, and the turning of the ship. The solver
  sleeps when everything is at rest and is not run when the ship is not the one being flown or under time warp > 10
  (things are then put back to rest).
- Saved with the flight: where every loose thing is, seat, visors, pod, meals, photos' names.
- Tests: `Person.Loose` unit test, an input test for each round, replays unaffected.
- Gate: the user sees the capybara, and each round, before the next is called done.

## Status

- Rounds 1 and 2: done, seen by the user.
- Round 3 (2026-12-23): built (`DgvComfort`, `dgv_comfort.py`, `make_cabin_music.py`), accepted 2026-12-24. A meal is food eaten ahead
  (`osys::Cabin::Eat`); the camera is a view with `RENDERVIEW_CABIN`; a drop is one `person::Loose` ball whose points the ship moves.
  Found on the way: every thing that moved in the cabin made the ship's hulls and structure anew each frame (`Vessel::Hulls`), fixed.
- Round 4 (2026-12-24): built (`DgvSafety`, `dgv_safety.py`, `dgv_safety_paint.py`, `make_mask_breath.py`), waits for the user's look. User 2026-12-24: no faults
  should occur; what causes one is revisited later (`DgvSafety::Fault` is only called by the tests). The
  systems engine got fuses, smoke and fires, masks and a ship's own alarms (`Doc/Systems.md`); smoke, mist and flames are quads the ship
  lays out itself in `dgvp_smoke.msh`. After it: the full ctest, then the question of the merge.
