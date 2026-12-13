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
| M3 | Live base edits — **landed 2026-12-10** (d3e2068..HEAD, branch base-builder/m3 from m2) | 3 | `BaseEdit` API: create / delete / add, move, remove object at runtime; per-base rebuild of levelling (TerrainDetail flats, tile invalidation), collision hulls (content-hash cache), pads and runways, nav; VK client rebuilds the changed base. Lua bindings for tests. Parked-ship refusal rules. | M1 |
| M4 | Piece catalogue + Earth clearing — **landed 2026-12-11** (bf1dda9..HEAD, branch base-builder/m4 from main; final review fixes included) | 4 (catalogue), 9, 7 (body variants) | `Config/BaseKit/Catalogue.cfg` generated from `footprints.json` / `kit_lights.json`; closest-match body variants; kit lights follow edited pieces; city and scatter cleared under each piece's footprint (no `BEGIN_CLEARED`: the bases carry it); only the cells near an edit made again, in the core and the Vulkan client. Full serial ctest 385/385. | M3 |
| M5 | Builder mode UI — **landed 2026-12-11** (ea8cbeba..HEAD, branch base-builder/m5 from m4; final review fixes included) | 4 | Ctrl+B / toolbar Build / Esc menu: site step (body, bases nearest first, map, New base here), orbit placement camera, catalogue panel, ghost preview with rule colours, Creator gizmo (GROUND mask) move/rotate, R turns, delete, undo/redo, stock base copy-on-edit + Reset to stock. Full serial ctest 394/394. | M3, M4 |
| M6 | Launch dialog + orbit spawn — **landed 2026-12-12** (c1120e5..HEAD, branch base-builder/m6 from m5; final review fixes included) | 5 | Spawn stock/Creator ships on pads and runway thresholds (size and occupancy checks), orbit spawn (body, altitude or Ap/Pe, inclination, LAN), last-ship-lost opens the dialog (in a world). Full serial ctest 404/404. | M2, M3 |
| M7 | Floating bases — **landed 2026-12-12** (c15a0f0..HEAD, branch base-builder/m7 from m6; final review and playtest fixes included) | 4 (floating) | Aerostats as pieces adding 75 m decks (`BEGIN_DECKS` derived on every edit); deck-only placement; floating base creation at a chosen altitude (builder site step, any body, gas giants with deck-only ground); decks are ground only for what is on or over them; ships land on their own level; the Vulkan client draws floating bases within a gas giant's cloud decks. Full serial ctest 411/411. | M5 |
| M8 | Ground patch + roads — **landed 2026-12-12** (e2971da..HEAD, branch base-builder/m8 from m7; final review and playtest fixes included) | 7 | `GroundPatch = 5` in new bases' text: each kit piece's box + 5 m levelled (a cluster one level, shared with a pad it touches) and drawn (Earth concrete, elsewhere compacted regolith as a decal darkening the ground); ROAD pieces (4–20 m wide, 20–500 m long) graded along, level across, asphalt with lines on Earth; meshes cut about pads and runways; roads and patches ramp to pads; builder Road item and patch outline. Full serial ctest 415/415. | M3, M5 |
| M9 | Art: corridor kit, launch mount, aerostat walkways — **landed 2026-12-12** (a8f8aeb..HEAD, branch base-builder/m9 from main; final review and playtest fixes included) | 8 | Blender-scripted CC0 kits: corridors in seven body styles (s4/s8/s16, bend, tee, cross, node, airlock) with PORTs that snap door to door (any turn while placing, 45° dragging); small and medium launch mounts, Earth and off-world, each carrying a RAISED pad whose table is a deck (6 m on the medium); aerostat walkways (6 m strip decks between two rims, 26–200 m, stretched 24 m spans) from the builder's Walkway tool or `oapi.base_add_walkway`. Vulkan.KitArtView frames. Full serial ctest 423/423. | M5, M7 |
| — | Acceptance — **done 2026-12-12** (branch base-builder/acceptance from main) | 6 | Full serial ctest, offscreen screenshots (Moon, Mars, exoplanet, floating), frame-time check with the bench harness (`Tests/Bench/run.sh baseedit`; fixes: local ground changes, base meshes read once), playtest of the success story (passed). Full serial ctest 423/423. | all |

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

## Notes for later milestones (from M3)

- The edit API (`Src/Orbiter/BaseEdit.h`, OAPI `oapiBase*` in OrbiterAPI.h,
  Lua `oapi.base_*`): `Create`, `Delete`, `Rename`, `AddMesh`, `AddPad`
  (small/medium/large), `AddRunway` (lights as the next object, moved and
  removed with it), `MoveObject`, `RemoveObject`, `base_objects` (the list as
  it will be, with queued edits). Each call checks at once and queues;
  queued edits are made after `KillVessels` at the end of the frame, in
  order. Angles in radians, x south / z east in the base frame [m].
- An edited base is a NEW `Base` object: its handle changes (bases are
  named; M5 must look a base up by name after each frame with edits). The
  old one is kept 3 frames (graveyard), then emptied to a shell (name,
  place, pads; no objects, meshes or hulls) that lives until the session
  ends, so a stale handle reads safely; `oapiGetBaseRevision`
  tells a reused address apart, `oapiGetBaseGeneration` (per planet) says
  the list changed. Clients drop their visuals on a generation change.
- Refusals come back as text (`err`; Lua: nil/false, why): a ship on or
  cleared to a pad that would move/go ("a ship is on pad N"), a stock
  base's name, an unknown mesh, a name taken, no such base. A refusal at
  apply time (rare: the world changed in between) is logged and shown as a
  warning notification ("Base not changed"). M5's UI should show `err`.
- Ground: `Planet::BaseGround` rebuilds the old and new base's levelling
  (TerrainDetail flat sets), decks and dry land (owner-tagged in the
  elevation manager), clears the ground scatter, and records the area
  (`oapiGetTerrainEdit*`) for the client to remesh. Bare earth (the ground
  filter) is only made at load: a new base asking for it gets none until
  reload. A deleted base's ground stays clear of scatter until reload.
- Collision hulls are cached per object (its triangles in the base frame):
  an edit decomposes only the objects that changed; meanwhile the old
  base's hulls are used.
- Saves: `WorldBases::Record` keeps `BEGIN_BASES` current through
  `Editor::OnApplied` (NEW for a base made in play and its later edits,
  EDIT/REMOVE for stock ones; a deleted NEW base leaves no entry). An EDIT
  entry loads as a stock base (keeps its name).
- `Base::ReportTouchdown` now frees a ship's pads when it sets down off
  them (before, a ship moved off by `defset_status` held its pad forever),
  and takes the nearest pad within its touch radius (the stock 30 m,
  scaled for a pad larger than stock: a large pad 48 m).
- Ships landed in an edited base's area are set down again (`InitLanded`
  at the same place) after the ground changes; a ship already landed where
  a building appears ends up inside it - M5's placement should refuse a
  part over a landed ship. Ships in flight look up their nearest base when
  one is made; a ship's own pad number follows a pad renumbering.
- Deferred from the M3 review (M5 should pick these up): every edit keeps
  a terrain-edit area and a retired flat/area set (M5's drags must
  coalesce edits); Lua `base_objects` is 1-based but indices are 0-based;
  a runway's heading is a base-frame angle; name lookups are case-
  sensitive; a refusal at apply drops all that base's queued edits; Size
  from a coarse footprint; an occupied pad can be rotated; the terrain
  edit radius ignores the grade; mesh names are not escaped in base text;
  the map deselects an edited base instead of following it; a base
  deleted and re-made in one frame inherits the stock flag; lazy base-list
  readers can race the swap; stock VK runway lights can linger until the
  VBase rebuild.

## Notes for later milestones (from M9)

- Catalogue: `PORT x y z dx dz` (a door: its point, outward direction) and
  `PAD r h scale` (a raised pad's table) rows, from `Utils/BaseKit/kit_snaps.json`
  (written by `blender_kit.py`); `footprints.json` stays `indent=0, sort_keys`.
  Corridors are grouped `corridor_<k>` and listed under "Corridors" after a
  category's other pieces; walkway pieces are hidden rows.
- Base text: a mount's pad is an `LPAD2` with `RAISED h r` (no marking, no
  ground grade; its table an `ElevMgr` deck added after the objects' Setup);
  `basekit::SyncMounts` keeps one per mount on every commit. Walkway objects
  carry `WALKWAY <tag>`; `SyncDecks` writes `STRIP x0 z0 x1 z1 w h` rows;
  `ElevationManager::AddStrip`/`OnStrip`. `builder::Normalise` (SyncMounts +
  DropOrphanWalkways) is what `Editor::Commit` does first and what the
  builder expects back (undo steps compare against it).
- Rules: walkway pieces skip OnDeck and their own tag's overlaps; an aerostat
  under a walkway cannot move ("a walkway is attached"); one removed drops
  its walkway, unless a ship is on the strip (by height: a ship resting on a
  strip is not LANDED by status); a launch mount needs the ground.
- Core fixes: `Orbiter::KillVessels` frees a deleted vessel's pads (a base
  edit dereferenced it); `Base::ScanObjectMeshes` skips groups an object
  declines in both passes. Vulkan base-view drivers read `ORBITER_LOG`.
- Lua `base_objects` gives `rot` in radians (input tests: no degree maths).
- Deferred from the M9 review: Lua remove/move of a raised pad is put back
  by SyncMounts (renumbered); SyncMounts rewrites the pad's lines; two mounts
  moved at once may swap pads; an aerostat scripted ~12 m sideways keeps its
  walkway; DrawPorts' taken test ignores height; `base_add_walkway` on a ground
  base makes no strip; the Walkway tool's first aerostat is an index.
- Deferred from the M9 playtest: the builder's hint text truncated and a
  stale red message; mounts listed (then refused) on floating bases;
  `base_hulls_ready` crashes on wrong argument types; Tests/Fsr4Test.cmake
  reads a stale Orbiter.log under ctest.

## Notes for later milestones (from M8)

- Base text: `GroundPatch = <margin m>` in the header (new bases: 5; stock
  and pre-M8 bases have none, so nothing changes for them); `ROAD` objects
  (END1, END2, WIDTH, SURFACE) placed by their ends like runways.
  `basekit::PatchAreas` (kit MESH pieces with a box, not aerostats, grown by
  the margin, union-find clusters), `basekit::Subtract`/`RectPoly`.
- Core: `Base::Grade::layer` 1 road, 2 patch; `TerrainDetail::PadLevel`
  composites layer grades (roads, then patches over them) under the pads and
  classic grades, and a pad whose level circle touches a patch cluster shares
  its level. `GroundMark` objects (`Road`, `PatchSet`): cells <= 10 m cut about
  pads, runways, earlier roads (a patch: also roads, earlier areas).
  `MESHGRP_ROAD`/`MESHGRP_PATCH`; regolith ones also `MESHGRP_UNPAVED`.
  OAPI `oapiGetBaseGroundMarks`, `oapiBaseAddRoad`; Lua `base_groundmarks`,
  `base_add_road` (0-based like `base_add_runway`).
- Vulkan: frame `marks[256]` (MarkGpu, 3 vec4); group range code
  `-1 - (first + 512 count + 262144 kind)`, kinds 0 runways, 1 pads, 2 roads,
  3 patches; `mark.glsl` (MarkFind: the mark a point is deepest in). Regolith
  marks are decals (alpha over black) over the terrain: never give them an
  albedo of their own (it cannot match mottled, differently lit terrain).
- Collision hulls are cached by shape (each part shifted by its lowest point).
- Deferred from the M8 review: no migration adds `GroundPatch` to pre-M8
  player bases; `Base::FootprintRadius` ignores roads; `oapiBaseAddRoad`
  does not validate sizes; a regolith road's ragged edge inside a patch;
  GroundMarkView's "drawn" check weaker than ring/strip masks; no
  rolls-along-a-road or clustered piece-on-level checks; WORD index wrap past
  65 k merged road/patch vertices; road meshes are 10 m chords (terrain may
  poke above them on steep ramps into pads: 2 m cells would fix it).
- Deferred from the M8 playtest: base meshes black once at 1e5x warp; a
  transient dark crack while terrain remeshes after an edit; a ship launched
  on a built pad starts gear up.

## Notes for later milestones (from M7)

- Floating base text: `Altitude = <m>` in the header and `BEGIN_DECKS`
  ("x z r h" per deck) derived from the `space_aerostat` meshes
  (`basetext::SyncDecks`, DECK_RADIUS 75 m) on every commit; `builder::
  DeckCheck` (pieces on a deck, DECK_OVERHANG 10 m; a floating base keeps one
  aerostat) runs in `Editor::Commit` for every edit path. OAPI
  `oapiBaseCreateFloating`; Lua `base_create (hP, name, lng, lat [, alt])`.
- Ground levels: `ElevationManager::ElevationUnder (lat, lng, alt)` counts a
  deck only up to DECK_REACH = 50 m over the asker; `Elevation` is the top
  level (legacy callers; never NO_GROUND). `Planet::GroundElevation` is the
  ground's own (terrain and decks lying on it) for ground bases, their
  objects and pads. A gas giant with a floating base has a deck-only manager
  (`Planet::DeckGround`, `HasGround ()`); off its decks `ElevationUnder`
  returns NO_GROUND (-1e9) and `SurfParam::noGround` is set.
- Landing: `Vessel::InitLanded` takes the level the ship is at (within
  max(100 m, 10 sizes) of its old place), else, for a status naming a base
  within 5 km (`Vessel::landAt`), that base's level, else the top one.
  Lua's `defset_status` keeps fields the script leaves out (the base too).
- Builder: `BuilderState.floating`; the site step's "New floating base" and
  altitude field (`builder.site.float`, `builder.site.alt`, default the 1-bar
  level, else 1 km over the ground); on a floating base the pivot, picking
  and ghost use the deck plane, the "Floating" category comes first.
- M8: a ground patch and roads belong to ground bases only; a floating base
  has no terrain to patch (its decks are meshes).
- M9: aerostat walkways should add strip decks (`BEGIN_DECKS` rows) the way
  `SyncDecks` makes round ones; `DeckCheck` needs to know strips.
- Vulkan client: a gas giant's cloud march skips up-facing prepass pixels near
  the 1-bar radius (the planet's map) only when the map is in the prepass
  (`VPlanet::SurfaceInPrepass`); bases are drawn within the decks and on
  sphere-drawn bodies; `oapiGroundElevation` for the sphere's radius.
  `Vulkan.FloatingDeckView` checks frames with Python/Pillow (skipped without
  Python).
- Deferred from the M7 playtest: a DG cannot taxi or take off from a Jupiter
  deck (2.5 g, friction, wind); combo popups see-through; refusals name meshes
  ("overlaps space_aerostat"); the aerostat ghost is a box.
- Deferred from the M7 review: sea under an Earth floating base turns solid;
  `deckOnly` not atomic and the gas giant manager made at run time;
  SuperVessel's level from s0 (a step apart); a floating altitude under the
  terrain accepted; floating bases on airless bodies allowed (user to
  confirm); `oapiBuilderState`'s exported symbol changed; the input test lacks
  the second-aerostat step; InitLanded's terrain normal from the top level;
  add-on floating bases with other deck meshes rewritten; a base edit puts
  nearby landed ships a step of the planet's orbit off for one frame; I1
  (decks passed through on long steps) fixed without a reproducing test
  (atmosphere caps warp at 10x, contacts substep).

## Notes for later milestones (from M6)

- Launching (`Src/Orbiter/Launch.{h,cpp}` pure: `OrbitState`, `RunwayStart`,
  `Fits`, `UniqueName`; `Src/Orbiter/LaunchSpawn.{h,cpp}`: `OnPad`, `OnRunway`,
  `ToOrbit`, `PadRefusal`, `RunwayRefusal`, `ClassSize` (a probe vessel, cached
  per session; `Forget` at session end)). OAPI `oapiLaunchOnPad/OnRunway/
  ToOrbit/State`; Lua `oapi.launch_pad (hP, base, pad1, cls[, name])`,
  `launch_runway (hP, base, rwy1, end1, cls[, name])`, `launch_orbit (hP,
  {alt=|ap=,pe=, inc=, lan=}, cls[, name])` (1-based pads/runways, unlike
  `get_basepadequpos`), `launch_state ()` (`lost, requested, open, mode, body,
  base, err`).
- A pad is taken by its record or by any ship within PAD_HALF x scale that is
  landed or near the ground (within its size + 10 m). Names may not hold
  spaces or colons.
- `Orbiter::LastShipLost ()`: the focus deleted (kept, pending, until another
  ship has the focus) or destroyed with no intact focusable ship. The dialog
  opens by itself only in a world and not in a hangar flight; the Esc menu's
  "Launch a ship" and the map's rocket button open it anywhere.
- `SurfParam::SetLanded` sets `alt0` (a ship set down at run time reported a
  mean-radius altitude ~230 m off on the Moon).
- `VesselClasses.{h,cpp}`: the class list shared by the launch dialog and the
  launchpad's scenario builder.
- Anchors: `launch.window`, `launch.mode.base|orbit`, `launch.body`,
  `launch.obody`, `launch.base<N>`, `launch.site<N>` (pads, then two per
  runway), `launch.class<N>`, `launch.filter`, `launch.name`, `launch.alt|ap|
  pe|inc|lan`, `launch.go`; `map.search`, `map.launch`.
- Test worlds `WLaunch` / `WLaunchUi` (Tests/Worlds/Templates) for world-only
  behaviour.
- M7: `launch::Surface` refuses gas giants; floating bases over them need it
  to allow bodies with decks. Gas giants have no ElevationManager and the
  contact code returns early for them (`!HasSurface ()`).
- Deferred from the M6 review (ledger in git history: plan file): status-2
  (booked) pads would name a possibly deleted vessel (no code books pads
  today); the dialog's per-row refusal checks touch the filesystem
  (ClassExists) each frame; `ClassSize` builds a probe vessel per class
  clicked (meshes stay loaded); a deleted last ship holds its pad until the
  new one has the focus; the runway occupancy check is not at the spawn
  point for long ships; staged ships fit pads by their core's size; a
  deleted-but-kept last ship is saved intact; class names take the cfg
  file's spelling ("Deltaglider-1").

## Notes for later milestones (from M5)

- The builder (`Src/Orbiter/BuilderView.{h,cpp}`, pure parts in
  `Src/Orbiter/Builder.{h,cpp}`): `builder::Rules (doc, index, kit, ground,
  ships, before)` (overlap, a ship within `SHIP_MARGIN` 10 m, open sea, slope
  over 15 deg a warning; with `before`, overlaps a moved piece already had
  don't count), `ShipCheck (before, after, ...)` for whole-list changes,
  `ShipRange`, `Middle`, `Stack` (undo, 100 lists as text), `PickGround`.
  Whole-list edits: `BaseEdit::SetObjects`, `ResetBase`; OAPI
  `oapiBaseSetObjects` / `oapiBaseObjectsText` / `oapiBaseReset`, Lua
  `base_set_objects`, `base_objects_text`, `base_reset`, `builder_state ()`
  (`on, step, body, base, selected, undo, redo, verdict, why`).
- Anchors for input tests: `builder.window`, `builder.site.base<N>`,
  `builder.site.new`, `builder.cat.<mesh>` (visible rows only),
  `builder.cat.pad.small|medium|large`, `builder.cat.runway`,
  `builder.ghost`, `builder.origin`, `builder.ship<N>`, `builder.piece<N>`
  (object index), `builder.gizmo[.handle.x|z|.plane.zx|.rotate.y]`,
  `builder.undo|redo|reset|reset.yes|sites`.
- The builder takes every buffered key while on (Esc steps back: drag,
  reset prompt, ghost, selection, mode). Any scenario save and the session's
  end leave it first. Leaving finds the camera target again by name.
- Old stock objects' footprints are now their own size per axis (BLOCK and
  HANGAR*: half SCALE; TANK: SCALE as radius), which also shrinks the
  clearing rectangles of an edited stock base (it was the larger SCALE as a
  square).
- M7 (floating): `PlanetGround` and `PickGround` assume the ground; a deck
  base needs its own `builder::Ground` and a pick against the deck height.
  The catalogue lists `floating` after the body's own categories.
- M8: the ghost and selection are ImGui wireframes; a ground patch can reuse
  `DrawRect` for its preview.
- Deferred from the M5 review and playtest (see the M5 plan's ledger, in git
  history): a base removed or renamed by Lua while open shows "(being made)";
  pause/time-warp keys swallowed while building; Sites leaves a reset prompt
  armed; `base_reset` is case-sensitive about the name; Sites and back clears
  undo; the water rule checks a piece's centre only; refusal reasons use
  internal names; the selected-piece hint is clipped; `landed` lags ~5 s on a
  new pad; the Map MFD names only stock bases; edit cost at Cape Canaveral
  not measured (acceptance pass).

## Notes for later milestones (from M4)

- The catalogue (`Src/Orbiter/BaseKit.h`, `g_pOrbiter->Kit ()`, loaded on
  first use from `Config/BaseKit/Catalogue.cfg`; regenerate with
  `Utils/BaseKit/catalogue.py`): `Pieces ()` (mesh, name, category, group,
  variant, x/z box, lights), `Find (mesh)` (any case), `Resolve (group,
  body, surfaceClass)` (body table, then the procedural class, then the
  moon variant). OAPI `oapiBaseKitCount` / `oapiBaseKitPiece` /
  `oapiBaseKitResolve`; Lua `oapi.basekit_pieces ()`, `oapi.basekit_resolve
  (group, hPlanet)`. M5's catalogue panel lists `Pieces ()` by category
  (`hidden`: no box; `launch`, `floating`, `offworld`, `earth`) and places
  `BaseKit\<Resolve(...)>`.
- Kit lights: `Editor::Commit` makes the base's VK lights again
  (`basekit::SetKitLights`, the same bytes as `kitlights.py`); a stock base
  starts from its `Config/VK/Bases` file the first time and keeps its other
  lines. Lua `oapi.base_vklights (hBase)`.
- Clearing: a base made from text (`Base::FromText`: a player's base, an
  edited stock base) clears city buildings and scatter under each piece's
  footprint (`basekit::Footprints`: a kit piece's box, a pad's square, a
  runway's strip) and `CLEAR_MARGIN` 10 m about it, scatter thinned over
  `CLEAR_FADE` 10 m more (`Planet::Clearing ()`, `GroundClearing`). Stock
  bases from `Config/` keep their wide circles. Streets stay. M5's ghost
  preview can show the cleared rectangle with `Footprints` of the edited
  document.
- Changes: `GroundScatter` / `CityMap::Invalidate (p, radius)` drop only the
  cells within the area and record it (64 kept); `oapiScatterChanges` /
  `oapiCityChanges (since)` give the areas (−1: read all again). Lua
  `scatter_changes`, `city_changes`, `*_generation`, `*_cached`. An edit
  rebuilds the clearing bounds and, where the ground is levelled again, the
  pads' and grades' reach, or the whole flat's reach (~1.5-2 km) when the
  base is made, deleted, or its footprint radius or bare earth changes:
  M5's drags should coalesce edits, and moving a piece outward makes the
  wide area again.
- A cleared building still counts in its cell's index, so the others keep
  their looks (Lua `city_buildings` returns `seed`). A vessel's clearing
  circle still shifts them (deferred).
- Deferred from the M4 review: `Planet::RemoveBase` keeps the base's
  clearing entry (WorldBases EDIT/REMOVE of a text-made base);
  `SetKitLights` with no catalogue empties a stock base's kit-light block;
  `GroundScatter::Clear` drops all prefetched cells; no test of a stock
  circle over city blocks; `Footprints` ignores a mirrored SCALE's sign;
  `GroundClearing::Distance` takes an atomic shared_ptr load per scatter
  candidate; a first far set still building keeps dropped cells'
  instances; `oapiBaseKitResolve` repeats the class-name table; scatter
  cells beyond the clearing's area keep a cleared building's "occupied"
  result (not reproduced); the old city set shows under a new piece for
  ~0.25 s while the new one builds.

## Acceptance (2026-12-12)

- Frame time (`Tests/Bench/run.sh baseedit`, Script/Bench/base_edit.lua: one edit a
  second, worst frame of the edit and the 30 after it): Moon 20-piece base 64 -> 22 ms,
  Cape Canaveral 3.2 s -> 56 ms (the stock base's first edit, its footprints cleared
  once; under 28 ms after), Venus floating base 115 -> 12 ms. Causes: an edit made the
  whole base's ground reach again (17 km at the Cape: `Planet::LocalGroundChanges`
  now only about what changed) and every edit read the base's meshes from disk again
  (`MeshObject::LoadMesh` LRU copy cache, 1.5 M vertices). `Vulkan.BaseEditView` now
  times the 30 frames after an edit on a 20-piece base (the edit's own frame was fast;
  the client remakes the visual in the next).
- Screenshots: out/base-builder/acceptance/acceptance-shots.png (Moon, Mars, Proxima b,
  Venus).
- Playtest of the success story (out/playtest/pt-accept-story/report.md): passed.
  Minors: night at Brighton Beach hides the ground in the builder; New world "From a
  scenario" lists one raw path and not the scenarios; "New base here" starts at the
  ship without saying so; Launch dialog only in the Esc menu and Map.
- Found, pre-existing, not fixed: the Lua ground camera's `ref` cannot hold a body name
  with a space ("Proxima b" is read as "Proxima"); a ship launched this frame made the
  camera's target (`set_cameratarget`, track mode) hangs the GPU on Proxima b
  (VolumetricClouds::CreateOutput waits forever; the Moon and Mars do not; a focus
  switch does not) - repro out/base-builder/acceptance/probe (PROBE_LWAIT=0).
