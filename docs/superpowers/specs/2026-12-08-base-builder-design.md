# Base builder and persistent worlds — design

Date: 2026-12-08. Status: draft for user approval.

## Intent

Players can build their own bases anywhere and fly from them, in a world that
keeps going. Orbiter today has fixed bases (config files shipped with the
game) and one-off scenario files. This adds:

1. **Worlds**: named, continuing games (like a KSP save game). The universe
   time, every ship and every base are saved together and come back when
   the world is loaded.
2. **A sandbox base builder**: pick a site anywhere on a rocky body (or at an
   altitude over a body with no ground), place kit pieces, pads and runways
   in the 3D world, and fly from them at once. Building is free and
   instant (no resources, no delivery).
3. **Launching**: spawn any stock or Creator ship on a pad or runway of any
   base. Spawn a Creator-built station into an orbit you choose.

Success: a player starts a world, builds a pad and a hangar on the Moon,
spawns a Creator ship on the pad, flies it, quits. Later they press Continue
and everything is where they left it, including the base and the ship in
flight.

## User decisions (2026-12-08)

| Topic | Decision |
|---|---|
| Play style | Sandbox editor: placing is free and instant. No progression or resources. |
| Save model | Persistent campaign: named worlds, one timeline each. |
| New world | Both: start from any existing scenario, or from a chosen date, starting base and first ship (on one of its pads). Orbiter needs a focus vessel, so a world never has zero ships; losing the last ship opens the launch dialog. |
| Saving | Autosave (every few minutes and on exit; Continue resumes the latest) + the quicksave keys, kept inside the world. No manual named slots. |
| Saves and bases | Every save carries a copy of the world's bases. Loading a save rolls bases back to how they were then. |
| Launching | Both: spawn ships on pads/runways, and any ship can land at and take off from player bases. |
| Ship source | Any stock vessel class or any Creator ship. |
| Editor view | Pick the site on a map/globe, then place pieces in the 3D world. |
| Simulation while building | Keeps running (not paused). |
| Placeable things | Existing base-kit pieces, pads (sizes) and runways (chosen length, with lights), terrain levelling under each footprint. |
| Terrain | Level each footprint with a smooth blend at the edge. No free-sculpt brush. Saved in the world. Used by physics and rendering. |
| Collision | Placed buildings are solid (ships collide with them and can rest on them). |
| Stock bases | Full edit inside a world: move or delete any stock building. Only that world changes. |
| Where | Any solid body in any system, exoplanets included. Floating bases at a chosen altitude over Venus, the gas giants and the like. |
| Creator ships in saves | Each save keeps a copy of every Creator ship design it uses; old saves fly the old design even after the ship is edited or deleted in Creator. |
| Floating bases | Aerostats are placeable pieces; each adds its 75 m deck; buildings go on decks. |
| Earth cities/scatter | Placing a piece clears procedural city buildings and scatter under its footprint plus a margin; the save records it. |
| Orbit | Spawn a Creator-built station into a chosen orbit (body, altitude, inclination). In-orbit assembly is NOT in this project. |

## Non-goals

- Resources, costs, construction time, cargo delivery, career progression.
  The design should not block adding a "must deliver it" mode later, but
  nothing is built for it now.
- Working buildings (fuel depots that refuel, hangars that repair, comms).
- Free terrain sculpting.
- Assembling stations in orbit from modules (a possible later project).
- New building art beyond the three art items in section 8. Everything else
  uses the existing `Meshes/BaseKit` pieces.
- D3D9 client support. The project targets Vulkan only (the D3D9 client is
  being removed).
- Windows launchpad UI. The world UI lives in the Linux ImGui launchpad and
  in-game UI.

## Anti-goals (a failure even if it works)

- A world that loads with ships inside buildings, under the ground, or off
  their pads. Every load must be consistent.
- Edits that silently change the stock `Config/` files, or that leak from one
  world into another or into ordinary scenarios.
- Building mode that stalls the frame (multi-second hitches) every time a
  piece is placed.
- Saves that stop working when a Creator ship is edited or deleted later
  without a clear message.

## Constraints and existing code this builds on

- **Bases** are `Base` objects (`Src/Orbiter/Base.{h,cpp}`, `Baseobj.cpp`)
  read from `BASE-V2.0` cfg files in `Config/<Planet>/Base` (or the planet
  cfg's `BEGIN_SURFBASE`), and added by `Planet::AddBase` once, at load.
  Objects: MESH, BLOCK, HANGAR, TANK, RUNWAY, RUNWAYLIGHTS, BEACONARRAY,
  SOLARPLANT, pads (LPAD), and others.
- **Vulkan lights for bases** come from a separate file,
  `Config/VK/Bases/<Name>.cfg` (FLOODLIGHT, LIGHT, from
  `Utils/BaseKit/kitlights.py` and `ground.py`).
- **Floating bases** exist: `ALTITUDE` plus `BEGIN_DECKS` circles become ground
  for vessels (`ElevationManager::AddDeck`).
- **Terrain levelling** exists: `TerrainDetail` builds `Flat` records (pads,
  graded areas, bare earth) from bases ONCE per session (`basesOnce`).
  Elevation tiles and Vulkan terrain meshes are built from it.
- **Kit pieces**: `Meshes/BaseKit/*.msh` plus footprints in
  `Utils/BaseKit/footprints.json` (hi/lo boxes in the base frame) and lights in
  `kit_lights.json`. Many stock bases also have a baked `<Name>_ground.msh`
  apron mesh made offline by `Utils/BaseKit/ground.py`.
- **Scenarios** already save time, vessels, and `STATUS Landed <Planet>` +
  `BASE <Name>:<pad>` for ships on pads. Quicksave writes
  `Scenarios/Quicksave/<name> NNNN.scn`.
- **Creator** (`Src/Orbiter/Creator/`) already has a move/rotate gizmo
  (`Gizmo`, `BuildGizmo`), a kit catalogue, and ship definitions under
  `Vessels/<Class>/`. Creator ships can already start at a base.
- **Launchpad** (Linux ImGui, `Src/Platform/posix/LaunchpadPosix`) runs
  sessions and returns to the launcher when a session ends.
- **Ground contact** collects obstacles in `Vessel::CollectGroundContacts`
  (scatter and city boxes already merged in). Placed buildings join this path.
- Traps from memory: parallel `ctest -j` clobbers the build-tree
  `Orbiter.cfg` (run serially). Vulkan rendering is tested offscreen. Run the
  full serial ctest only at a feature's end.

## Approaches considered

1. **Player bases are real Orbiter bases, editable while the game runs
   (chosen).** A player base is written in the existing BASE-V2.0 format
   (plus its Vulkan lights file), so pads, runways, landing clearance,
   levelling, collision, map labels, nav beacons and rendering all keep
   working. New work: add, change and remove a base during a session, and
   rebuild its levelling and render data in place.
2. **Each building is a parked vessel.** Saves would already persist them,
   but pads, runways, clearance and levelling would not work, and hundreds of
   vessels are slow. Dropped.
3. **A new parallel "structures" system outside Base.** Clean slate, but it
   would duplicate pads, runways, lights and levelling. Dropped.

Base storage (user's pick): **every save carries the world's bases**, so
loading a save rolls them back too. The other option (bases kept once in the
world folder) was rejected: an older save could load a ship inside a building
placed later.

## Design

### 1. Worlds on disk

```
Worlds/<World name>/
  world.cfg              name, created, start source, last played, thumbnail
  Saves/
    autosave-NNNN.scn    rolling, keep the last N (builder: ~5)
    quick-NNNN.scn       quicksaves (F9-style keys)
  ShipDefs/<Class>@<hash>/  snapshots of Creator ship designs used by saves
```

A save is an ordinary scenario file plus new sections:

- `BEGIN_WORLD` / `END_WORLD`: world name, save kind, real time of the save.
- `BEGIN_BASES` / `END_BASES`: one block per world base that differs from
  stock. Each block holds the full base text (BASE-V2.0 body + its VK lights)
  under its planet:
  - **Player base**: `NEW <Planet> <Name>` + the full base definition.
  - **Edited stock base**: `EDIT <Planet> <Name>` + the full edited
    definition. It replaces the stock base in this world.
  - **Removed stock base**: `REMOVE <Planet> <Name>`.

  Storing full definitions (not diffs) keeps each save self-contained and
  readable, and keeps it working if the stock base changes in a later
  release. (Builder may switch to diffs if file size becomes a problem; it
  is not expected to.)
- Vessels on player-base pads use the normal `BASE <Name>:<pad>` line.

Loading: the planet loads stock bases as today. Then the save's `BEGIN_BASES`
is applied (new, edit, remove) and `BEGIN_CLEARED` handed to cities and
scatter, then snapshot ship classes are registered, all **before** vessels
are read, so landed ships find their pads and their own class.

- `BEGIN_SHIPDEFS` / `END_SHIPDEFS`: the content hash of each Creator ship
  design used by a vessel in this save. The design files themselves are kept
  once per world, by hash, in `Worlds/<World>/ShipDefs/<Class>@<hash>/` (a
  copy of the ship's definition files at the time it was saved; shared by
  all saves of the world that use that version). Loading a save loads each
  Creator vessel's class from its snapshot, not from `Vessels/<Class>/`, so
  an edited or deleted design never changes an old save. Stock vessel
  classes are not copied.
- `BEGIN_CLEARED` / `END_CLEARED`: Earth only (bodies with cities/scatter):
  footprints (planet, centre, heading, half extents) where procedural city
  buildings and scatter are removed. Written from the world's bases at save
  time; it can be derived from the bases, and it is stored so cities and
  scatter can apply it before the first frame without reading every base.

Ordinary scenarios (outside a world) never read or write these sections. The
same files can still be opened as plain scenarios for debugging.

### 2. World flow (launcher and in game)

- Launcher gets a **Worlds** tab (mission-control theme, as in the UI pass):
  a list of worlds with Continue (latest save), Load save (autosaves and
  quicksaves, newest first, with time and thumbnail), New world, Rename,
  Delete (asks to confirm).
- **New world**: a name plus a start:
  - *From a scenario*: the scenario tree; its contents become save 0.
  - *Fresh start*: a date, a starting base (a planet + base picker) and a
    first ship (stock or Creator) put on a free pad there. Orbiter needs a
    focus vessel, so a world always has at least one ship. If the last ship
    is destroyed or deleted, the launch dialog opens (the session keeps the
    wreck/camera until a new ship exists).
- In game: autosave every N minutes (setting, default 5) and on exit/return
  to the launcher. Quicksave keys write into the world. The Esc menu's
  quickload and Restart use the world's saves.
- Autosave runs where it is cheap (between frames; writing the file off the
  main thread if needed) and must not hitch.

### 3. Base runtime editing (core)

New core abilities, exposed through a small `BaseEdit` API used by the
builder UI (and Lua for tests):

- Create a base at (planet, lng, lat) or (planet, lng, lat, altitude) for a
  floating base. Rename it. Delete it (refused while a ship is on one of its
  pads; the UI says why).
- Add, move (position and heading), and remove objects: kit meshes, pads
  (small/medium/large), runways (length, width, heading, lights on/off).
- Each change updates the live `Base` and its dependants **incrementally**:
  - levelling records for that base only (`TerrainDetail` flats, made
    rebuildable per base instead of once per session), then the affected
    elevation tiles and Vulkan terrain tiles are invalidated and rebuilt in
    the background;
  - obstacle boxes for ground contact;
  - pads and runways (clearance, ILS/VOR if any);
  - the Vulkan client's base object (meshes, lights, pad markings). The
    client is told which base changed and rebuilds just that one.
- Serialize a base back to BASE-V2.0 text plus VK lights text (for saves).
- Saved data uses only the existing BASE-V2.0 keywords where they exist, so
  a world base could be copied into `Config/` by hand and work as a stock
  base.

Base frame and orientation follow the existing base files (x south, y up,
z east; heading by rotation). Player bases have no baked `_ground` apron
mesh. Their ground look comes from levelling plus pad and runway meshes.
(Builder: a simple procedural apron, i.e. a flat concrete patch under pads
and buildings, would help; see "left to the builder".)

### 4. Builder mode (in game, Vulkan)

- Opened from the in-game menu (and a key). Two steps:
  1. **Pick a site**: a map/globe of the current body (or any body in the
     system). Click to choose "new base here", or pick an existing base to
     edit (stock or player). The camera jumps to the site.
     - Bodies with solid ground: base sits on the terrain.
     - Bodies without (gas giants), or when the player asks for it (e.g.
       Venus): floating base at a chosen altitude. The player places
       **aerostats** (the existing `space_aerostat` mesh) as pieces; each
       adds its 75 m deck circle to the base (`BEGIN_DECKS`). Other pieces
       can only be placed on a deck (the ghost is red off-deck). Aerostats
       may not overlap each other. A floating base starts with one aerostat
       at the chosen altitude.
  2. **Place**: a free camera over the site. A catalogue panel lists kit
     pieces (from `footprints.json` / the BaseKit meshes), pads by size and
     runways. A ghost preview follows the cursor, snapped to the ground (or
     deck). Move and rotate with the Creator gizmo. Delete with a key. Undo
     and redo within the session.
- **Placement rules** (shown in the ghost's colour):
  - Not overlapping another piece's footprint.
  - Not on or overlapping a ship (ships move, since the sim keeps running:
    checked at the moment of placing).
  - On slopes past a limit (builder picks, ~15°), the levelled footprint
    would cut or fill too much: warn but allow (sandbox).
  - Water: no placing on open sea (floating bases aside).
  - Parked ships: placing, moving or removing a piece, or levelling ground,
    under or right next to a parked ship (its footprint plus a margin) is
    refused with the reason shown. Moving or removing an occupied pad is
    refused. (Builder's call: no reseat path.)
  - Earth cities and scatter: placing a piece clears procedural city
    buildings and scatter under its footprint plus a margin (builder: ~10 m),
    live, without a restart. Cities and scatter get a runtime per-footprint
    "cleared" list (rebuilding only the affected cells/instances), restored
    when the piece is removed.
- The sim keeps running. The builder camera is a camera mode, not a pause.
  Time warp is allowed.
- **Stock bases**: same tools. The first edit copies the stock definition
  into the world (`EDIT`). "Reset to stock" undoes it. Removing a building
  that sits on a baked apron leaves the apron (accepted limitation).

### 5. Launching

- A **Launch** dialog from the in-game menu and from a base in the map:
  choose base, then a free pad or runway end, then a ship: any vessel class
  (from `Config/Vessels`) or any Creator ship (`Vessels/<Class>/`, with its
  default propellant). The ship is created landed on that pad or at the runway
  threshold, and the camera focuses on it.
  - Refused (with the reason) if the pad is occupied or the ship is bigger
    than the pad.
- **Fly in and out**: player-base pads take part in landing clearance like
  stock pads. Ships can land, sit, save and reload on them.
- **Orbit spawn**: from the same dialog, "Into orbit": a body, then altitude
  (or apoapsis/periapsis), inclination and longitude of the ascending node,
  then a Creator ship (stations are Creator ships). It is created on that
  orbit at the current time.
- **Creator ship changed or deleted**: the save's own snapshot of the design
  is used (see Worlds on disk), so old saves are unaffected. Spawning a
  Creator ship copies its current design into the world's `ShipDefs/` if that
  version is not there yet. If a snapshot is missing or unreadable, the save
  loads without that vessel and shows a message listing what was skipped
  (never a crash, never a silent drop).

### 6. Testing

- Unit tests (no rendering): base text round trip (read, edit,
  serialize, read again), save `BEGIN_BASES` apply order (bases before
  vessels), new/edit/remove of stock bases, autosave rotation.
- Lua/headless scenario tests: create a base on the Moon, add a pad, spawn a
  ship on it, save, reload: ship still on the pad, base unchanged. Ship
  rests on a placed building's roof (collision). Levelled footprint: ground
  height under the pad equals the pad level after the edit, without a
  restart. Floating base over Venus: ship rests on the deck. Orbit spawn
  orbit elements match the request.
- Offscreen Vulkan screenshots: a placed base on the Moon, Mars, an
  exoplanet, and a floating base, before and after an edit (no terrain
  holes or seams at the levelling blend).
- Frame time: placing and moving a piece costs no frame over a set budget
  (builder: ~50 ms worst case) with the benchmark harness.
- Playtest skill at the end: the success story above end to end.

### 7. Ground, roads and body variants (code, no new art)

- **Ground patch**: player bases have no baked `_ground` mesh. Each
  footprint gets a procedural patch drawn on the levelled ground (concrete
  on Earth, compacted regolith off-world; material by body), a margin
  beyond the footprint, blended at the edge.
- **Road piece**: laid like a runway (start, end, width), drawn
  procedurally on the levelled ground, levelled along its length (graded
  area). Joins pads and buildings visually.
- **Body variants**: habs, ISRU plants and pad berms come in seven body
  versions (moon, mars, europa, titan, callisto, ceres, mercury). On any
  other body (exoplanets included) the catalogue offers the closest match by
  surface type (rocky/dusty, icy, ...). No new art.

### 8. Art milestone (last; Blender)

Added by the user on 2026-12-08 as a later milestone, after the core features
work. Made with the existing pipeline: Blender scripts in
`Utils/BaseKit/blender_kit.py` (CC0, footprints and lights written to
`footprints.json` / `kit_lights.json`, then into the game's piece catalogue).

1. **Corridor kit**: pressurised tubes between off-world habs: straight
   (a few lengths), 90° bend, T, cross, airlock end cap. Snap points on hab
   doors and on each corridor end. The builder snaps corridor ends to doors.
   Per-body material like the habs. Corridors are solid (collision).
2. **Small launch mount**: a generic launch stand plus service tower for
   Creator rockets, in two sizes (small, medium), with a pad you can spawn
   ships on (counts as a pad for the launch dialog). Earth and off-world
   materials.
3. **Aerostat walkways**: a bridge piece between two aerostat decks (snaps
   deck edge to deck edge, length to fit up to a limit). Vessels and the
   player's camera treat it as deck (its own deck strip for ground contact).

Until this milestone, corridors, mounts and walkways are simply missing from
the catalogue; nothing earlier depends on them.

### 9. Smaller calls (mine, from the review)

- Collision hulls (`Base::CollisionHulls`) are cached on disk by base name
  today; player and edited bases key them by content hash and rebuild after
  each edit (in the background, the old hull in use until then).
- `Utils/BaseKit/footprints.json` is used only by the offline tools. The game
  gets a piece catalogue it reads at run time (`Config/BaseKit/Catalogue.cfg`
  or similar: mesh, footprint box, lights, category, display name),
  generated from `footprints.json` / `kit_lights.json` by a script.
- All star systems load into one session, so "any body in any system" needs
  no per-system world handling. Levelling is computed live (no disk cache),
  so per-world levelling needs no cache either.

## Left to the builder (planner)

- Order of milestones (suggested: worlds + save sections → runtime base edit
  core → builder UI → launch dialog → floating + orbit → ground patch/roads
  → art milestone (section 8) last).
- Exact autosave count and interval defaults, the slope warning limit, pad
  sizes.
- Whether to add a simple procedural apron under player bases.
- How the Vulkan client is told a base changed (callback or generation
  counter).
- Thumbnail capture for saves.
