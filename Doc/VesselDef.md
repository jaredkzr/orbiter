# Vessel definition format (format 1)

A vessel class can be defined by one data file instead of a module and a
class cfg: `Vessels/<Class>/vessel.def`, with the class's meshes (and later
textures, sounds and an optional `logic.lua`) beside it. When the file
exists, Orbiter builds the vessel itself (a *generic vessel*, no DLL); the
file wins over `Config/Vessels/<Class>.cfg`, which may then be absent.
Definitions are looked for in `Vessels/`, then in the folders of the
environment variable `ORBITER_VESSEL_PATH` (relative to the Orbiter folder;
`:` or `;` between them). The tests keep their own definitions in
`TestVessels/` this way (every ctest sets `ORBITER_VESSEL_PATH=TestVessels`),
so the build's `Vessels/` holds only the real ships.

The reader is `Src/Orbiter/VesselDef.{h,cpp}` (parse, validate, write),
the runtime `Src/Orbiter/GenericVessel.{h,cpp}` (and its logic scripts,
`Src/Orbiter/GenericVesselLogic.{h,cpp}`, `VesselDefLogic.{h,cpp}`), the exporter
`Src/Orbiter/VesselDefExport.cpp` (`VESSEL::ExportDefinition`, Lua
`v:export_def(path)`), the behaviour (channels, animations, actions)
`Src/Orbiter/GenericBehaviour.{h,cpp}` with the expression and key
parser `Src/Orbiter/VesselDefExpr.{h,cpp}`. Unit tests:
`Tests/VesselDef.Format.cpp`. An example with behaviour:
`Vessels/DGDef` (a delta-glider defined by data).

## Conventions

- **JSON.** Comments (`//`, `/* */`) are accepted on read and dropped on
  write. The writer is canonical: keys in the order of this document,
  unknown keys after the known ones (sorted), arrays of a few numbers on one
  line, two-space indent. Fields equal to their default are not written.
- **Unknown keys are kept.** Any key the reader does not know, at any level,
  is stored with its object and written back unchanged. The validator
  reports it (a warning, or an info for the sections reserved for later
  stages: `structure`, `hydro`, `collision`,
  `plumes`).
- **Stable ids.** Every element of a list has an `id` (a string, unique
  within its list). Elements refer to each other by id, never by position;
  scenarios address state by id (`TANK main 0.85`). Validator findings name
  the element by a path such as `thrusters/main/tank`.
- **Frame and units.** Orbiter's vessel frame (left-handed: +x right,
  +y up, +z forward). SI units: m, kg, N, s, Pa. Isp is an exhaust velocity
  in m/s (Orbiter's convention). **Angles are in degrees.** Vectors are
  arrays `[x, y, z]`; colours `[r, g, b]` or `[r, g, b, a]` in 0..1.
- **Design frame.** Positions are given in the *design frame* the meshes
  are modelled in. The loader composes the centre of gravity from the parts
  and shifts every position by it once at load, so that Orbiter's "the CG is
  the origin" holds without `ShiftCG`. (Exceptions, in a part's own frame:
  a part's `cg`, nodes, collision hulls and drag `ref`, animation `ref`s,
  and touchdown points and other elements given with `part`; see Part and
  *Elements in a part's frame*.)
- **Versioning.** `format` is an integer. A reader accepts formats up to its
  own (`FORMAT_VERSION`, now 1) and refuses newer ones. `requires` lists
  engine capabilities a def needs; this build provides none, so any entry
  is an error (refuse cleanly rather than fly wrong).

## Top level

| key | type | default | meaning |
|---|---|---|---|
| `format` | int | required | 1 |
| `class` | string | required | the class name; the folder's name |
| `meta` | object | | see below |
| `requires` | [string] | [] | engine capabilities (none defined yet) |
| `size` | number | 10 | mean radius [m] (`SetSize`) |
| `clipRadius` | number | | near-plane clip radius [m] |
| `albedo` | [r,g,b] | | colour when seen as a dot |
| `parts` | [Part] | required | at least one; one root |
| `tanks` | [Tank] | | propellant resources |
| `thrusters` | [Thruster] | | |
| `groups` | Groups | | thruster groups |
| `aero` | Aero | | airfoils, control surfaces, drag elements, body (legacy) aero |
| `gear` | Gear | | touchdown points, wheel brakes |
| `docks` | [Dock] | | docking ports |
| `attachments` | [Attachment] | | attachment points |
| `lights` | [Light] | | beacons, point and spot lights |
| `animations` | [Animation] | | mesh animations |
| `switches` | [Switch] | | crew switches (`switch:<id>`) |
| `states` | [State] | | values of the vessel's own (`state:<id>`) |
| `actions` | [Action] | | what keys (and later panels) do |
| `cockpit` | Cockpit | | camera |
| `logic` | Logic | | a Lua script, its hooks, declared state |

### meta

`title`, `description`, `author`, `thumbnail` (strings), `tags` ([string]),
`focusable` (bool, default true: the vessel can take the input focus).

### Part

```json
{ "id": "core", "mesh": "ShuttlePB", "pos": [0, 0, 0], "mass": 500,
  "inertia": [2.28, 2.31, 0.79] }
```

| key | type | default | meaning |
|---|---|---|---|
| `id` | string | required | one word (scenarios name a lost part by it: `PART_LOST <id>`) |
| `parent` | string | "" | parent part id; exactly one part has none (the root) |
| `attach` | object | | `{to, node, at}`: the parent part (as `parent`), the parent's node it is attached at, and its own node that meets it (both optional) |
| `mesh` | string | "" | mesh file without `.msh`; looked up beside the def first (`Vessels/<Class>/<mesh>.msh`), then in `Meshes/` |
| `pos` | [x,y,z] | [0,0,0] | the part's (its mesh's) origin in the design frame |
| `rot` | [x,y,z] | [0,0,0] | rotation [deg]: about x, then y, then z (the design frame's axes), each in Orbiter's sense, as an animation's `rotate` (+90 about z turns +x into +y) |
| `scale` | number | 1 | uniform scale (> 0) |
| `mirrorOf` | string | "" | the part is the mirror image of that part in the x = 0 plane (see below) |
| `nodes` | [Node] | | attachment nodes, in the part's frame |
| `visibility` | string | external | flags joined by `+`: `external`, `cockpit`, `always` (both), `vc`, `extpass`, or `never`; e.g. `external+vc+extpass` |
| `mass` | number | 0 | dry mass [kg] |
| `cg` | [x,y,z] | [0,0,0] | the part's centre of gravity, **in the part's frame** (it moves, turns and scales with the part); default the part's origin, or with `"inertia": "auto"` its hulls' centroid |
| `inertia` | [x,y,z] or `"auto"` | point mass | principal moments of inertia **per unit mass** about the part's CG [m²], about the part's own axes (they turn with `rot`); `"auto"`: from the part's collision hulls as uniform solids (overlaps count twice), as placed (scaled), and its `cg` their centroid unless given |
| `collision` | `"auto"`, `"none"`, object | auto | the part's collision hulls: made from its mesh, none, or `{"hulls": [[[x,y,z], ...], ...]}` (point sets in the part's frame, each made convex) |
| `drag` | `"auto"` or object | auto | `{cw, area, ref}`: a drag element of factor `cw * area` at `ref` (the part's frame; default its CG), lost with the part; `"auto"`: none (the vessel's body aero). Shielded along the axis (below, [aero]) |
| `structure` | object | | the part's joint to its parent: `strength` [N] (fixed: a weak link), `loadFactor` [g], `maxTemp` [K] (the part fails this hot), `leaf` (bool); defaults from the class (Config/Damage) |

**Placement.** A point p of the part's frame (its mesh) is at
`pos + scale * R p` in the design frame, R = Rz(rot.z) Ry(rot.y) Rx(rot.x).
The mesh is placed so (it is not copied: every instance of a mesh shares it),
and everything made from it follows: its collision hulls, the structure's
triangles, the water model, its debris. (Any vessel can place a mesh so:
`VESSEL::SetMeshTransform (idx, ofs, rot, scale)`, `GetMeshTransform`; Lua
`v:set_meshtransform(idx, ofs, rot, scale)`, `v:get_meshtransform(idx)`.
Code: `Src/Orbiter/MeshTransform.cpp`, the part tree as the structure
`Src/Orbiter/GenericParts.cpp`.) An animation component's `ref`,
`axis` and `shift` are in the part's frame (the mesh's), so they turn and
scale with it. A touchdown point may be given in a part's frame (`part`).

**Node**: `id` (unique within the part), `pos`, `dir` (out of the part,
default [0,0,1]), `up` (roll, perpendicular to `dir`), `size` [m] (the
editor's). Nodes are in the part's frame. A part attached with
`"attach": {"to": "core", "node": "aft", "at": "front"}` should have its
node `front` where `core`'s node `aft` is, facing it: the validator warns
when they are more than 1 cm apart or do not face each other. The file
keeps the parts' transforms; the nodes record how they were joined (the
editor snaps them).

**Mirror images.** `"mirrorOf": "pod_r"` makes the part the mirror image of
`pod_r` in the plane x = 0: its mesh, transform (mirrored: the mesh drawn
as its mirror image), mass, `cg` (in its frame: mirrored with it), inertia, nodes, collision,
drag and structure are `pod_r`'s. It gives only `id`, `mirrorOf` and its
attachment (`parent` or `attach`); a part cannot mirror a mirror image.
Animation components and touchdown points may name it; their positions are
in its frame (that of the part it mirrors), so they move as mirror images.

The vessel's empty mass is the sum of the parts' masses. Its CG is their
mass-weighted mean, and its PMI the parts' inertia tensors (turned with
the parts) moved to that CG by the parallel-axis theorem, divided by the
empty mass. Orbiter's inertia is diagonal: products of inertia are dropped
(the validator says when they are large). A part with no mesh is a mass
only (ballast, equipment); a part with mass 0 is a mesh only (a cockpit or
VC mesh).

**Structure (damage).** A vessel with two or more parts that have mass and
an external mesh breaks at its parts' joints: each such part is a part of
the structure (its meshes' triangles and hulls), hung from its parent by a
joint. The others (no mass, no external mesh) belong to the nearest such
part above them. A joint's strength comes from the design load cases (the
class's load factor, Config/Damage/<class>.cfg) unless `structure.strength`
gives it; a given strength at the root is a weak link: overloaded, the
part breaks off alone (the vessel breaks up only when the root's side of
the joint, as designed, is overloaded). A vessel with one such part (a
single-mesh ship) keeps the automatic partition of its mesh. A part lost is
saved as `PART_LOST <id>`.

### Elements in a part's frame (`part`)

Thrusters, docks, attachments, lights, airfoils, control surfaces, drag
elements and the cockpit camera may name a part, as touchdown points can:

```json
{ "id": "s1e3", "part": "s1engines", "pos": [0.9, 0, -2.55], "dir": [0, 0, 1], "thrust": 860000, "isp": 3050, "tank": "s1" }
```

Their positions (`pos`, `ref`) and directions (`dir`, `rot`) are then in that
part's frame: placed as its mesh is (`pos + scale * R p`), directions turned
with it (a mirror part's as mirror images). A thruster's exhausts, streams
and engine light (`light.pos`) are in its part's frame too. The cockpit
camera takes it as `"camera": {"part": "pod", "pos": [...], "dir": [...]}`
(without a `pos`, at the part's origin). The file keeps them as written; the
runtime places them once at load. Without `part` an element is in the
design frame, as before.

**Lost with the part.** When the part breaks off (or a part above it does:
the element is on the nearest part of the structure at or above the part it
names), its elements stop: a thruster gives no thrust (its flames, streams
and light go out), a control surface and a drag element no longer act, an
airfoil is removed, a dock lets go and docks no more, an attachment lets its
child go (or is let go by its parent), a light goes out and stays out.
Elements without `part` are still found by where they are. In a vessel with
the automatic partition (one structural part) `part` only places them. The
channel `part:<id>` is 1 while the part is attached.

### Tank

`id`, `capacity` [kg] (required), `efficiency` (1), `initial` fill fraction
at creation (1). A scenario's `TANK` / `PRPLEVEL` lines override `initial`.
A tank the scenario does not name keeps `initial`: when it names some
tanks with `TANK <id>` lines, and when it has no tank line at all (a
vessel without a definition starts empty then). Only with a `PRPLEVEL`
index line are the tanks it does not list empty (Orbiter's classic
convention).

[impl13] `from`: the part (or parts) the store is in. When all of them are
gone - jettisoned, broken off - the store's propellant went with them (it
reads 0). A kit ship has one store per tank part (a solid's case is its
own; the attitude propellant one store per island: the parts reachable
from each other without crossing a decoupler); the first store of the
main propellant keeps the id `main`.

### Thruster

```json
{ "id": "main", "pos": [0, 0, -4.35], "dir": [0, 0, 1], "thrust": 30000,
  "isp": 50000, "tank": "main",
  "exhausts": [ {"length": 8, "width": 1, "pos": [0, 0.3, -4.35], "dir": [0, 0, -1]} ],
  "streams":  [ {"pos": [0, 0.3, -10], "spec": { ... } } ] }
```

| key | type | default | meaning |
|---|---|---|---|
| `id`, `pos`, `dir` | | required | `dir`: thrust direction (normalised on load) |
| `thrust` | number | required | vacuum thrust [N] |
| `isp` | number | required | vacuum Isp [m/s] |
| `ispRef`, `pRef` | number | none, 101400 | Isp at ambient pressure `pRef` [Pa]: thrust and Isp fall linearly with pressure |
| `minLevel` | number | 0 | [m2a] the lowest level the engine runs at once lit (0..1): a level asked between 0 and it is raised to it; 0 is off. A kit engine gets the minimum of its part file's `throttle` (the families' ranges in kit.json are not applied) |
| `tank` | string | "" | tank id; without one the thruster gives no thrust |
| `feed` | [string] | none | [impl13] the tanks it draws from in turn: the first not empty and not gone; `tank` is the first. A kit engine is fed from the tanks of its propellant in its island (not across a decoupler), the farthest first |
| `exhausts` | [Exhaust] | | legacy exhaust flames |
| `streams` | [Stream] | | particle streams that follow the thruster's level |

Exhaust: `length`, `width` [m] (required); `pos` (default the thruster's,
following it); `dir` (the *outflow* direction, default minus the thrust
direction); `offset` (longitudinal offset [m]); `modulate` (0..1 random
flicker); `texture` (an exhaust texture name; default the standard one);
`level` (a channel expression that drives the flame in place of the
thruster's level, 0..1: a vent `"switch:vent"`, a glow `"state:heat"`).

Stream: `pos` (default the thruster's), `dir` (the outflow direction;
only with a `level`), `level` (a channel expression that drives the stream
in place of the thruster's level: the stream then stays at `pos`, flowing
along `dir`, default minus the thrust direction), `spec`:
`size` [m], `rate` [1/s], `v0` [m/s], `spread`, `lifetime` [s], `growth`
[m/s], `atmSlowdown`, `lighting` (`emissive`/`diffuse`), `levelMap`
(`flat`, `lin`, `sqrt`, `plin`, `psqrt`; `lmin`/`lmax` for the last two),
`atmMap` (`flat`, `plin`, `plog`; `amin`/`amax`), `texture` (default
smoke). These are `PARTICLESTREAMSPEC`'s fields.

A thruster's look and sound: `plume`, `sound`, `light`, `gimbal` (see
*Engine look and sound* below).

### Groups

```json
"groups": { "main": ["main"], "retro": [], "hover": ["hover"],
            "rcs": { "pitchup": ["rcs1", "rcs3"], ... },
            "user": { "ullage": ["u1", "u2"] } }
```

`main`, `retro`, `hover` and the twelve `rcs` groups (`pitchup`,
`pitchdown`, `yawleft`, `yawright`, `bankleft`, `bankright`, `right`,
`left`, `up`, `down`, `forward`, `back`) are Orbiter's standard groups
(the keys, the autopilots and the HUD use them). `user` groups are named.
A thruster may be in several groups. (Automatic RCS grouping from
positions, `"rcs": "auto"`, is stage 5.)

### Aero

```json
"aero": {
  "airfoils": [ {"id": "vlift", "orientation": "vertical", "ref": [0,0,0],
                 "chord": 2, "area": 2, "aspect": 2.5, "model": {"type": "..."}} ],
  "surfaces": [ {"id": "elevator", "type": "elevator", "area": 1.5, "dcl": 0.7,
                 "ref": [0,0,-2.5], "axis": "+x", "delay": 1, "anim": "elevator"} ],
  "dragElements": [ {"id": "gear", "factor": 0.8, "ref": [0,-1,0], "channel": "anim:gear"} ],
  "body": { "cw": [0.09, 0.09, 2, 1.4], "wingAspect": 0.7, "wingEffectiveness": 2.5,
            "crossSections": [10.5, 15, 5.8], "rotDrag": [0.025, 0.025, 0.02],
            "pitchMomentScale": 0, "yawMomentScale": 0, "trimScale": 0 } }
```

- **Airfoil**: `orientation` `vertical` (lift in the y-z plane) or
  `horizontal`; `ref` the centre of pressure; `chord` [m], `area` [m²]
  (0: Orbiter's projected cross sections), `aspect` (span²/area); `model`
  an object with a `type` (see *Airfoil models* below). The exporter
  samples a module's coefficient callback into a `table` (exact at its
  knots; an airfoil's `sampled` object records the largest differences
  between the knots). A Lua vessel's airfoil functions (ScriptVessel) are
  sampled the same way. A function that cannot be sampled is written as
  `{"type": "callback", "captured": false}`, which keeps the geometry and
  creates no airfoil.
- **Control surface**: `type` `elevator`, `rudder`, `aileron`, `flap`,
  `elevatortrim`, `ruddertrim`; `area` [m²]; `dcl` (lift coefficient
  change at full deflection); `ref`; `axis` `auto`, `+x`, `-x`, `+y`, `-y`
  (rotation axis and sense); `delay` [s] from neutral to full; `anim` the
  animation id it drives.
- **Drag element**: an extra drag `factor` at `ref`, scaled by a value in
  0..1. `channel` is a channel expression that drives it (e.g.
  `anim:gear`: the gear's drag grows as it comes down); without one the
  fixed `value` (default 0) is used. A ship without airfoils feels its drag
  elements too ([m2a]: a capsule's parachute).
- **A part's own `drag`** ([aero]) counts only the frontal area that the flow
  reaches. Each part's outline across the ship's axis (its hulls seen from
  ahead, +z) is hidden where a hull further forward covers it, on this ship
  or on any ship docked to it (a stack). So a stack's drag is its nose plus
  the rings of the wider stages behind, and a plane's is its fuselage front
  plus what sticks out of it.
  - Without a `ref`, the drag acts on the stack's centre-of-gravity station,
    on the part's line. Frontal pressure makes no pitching moment; the
    bodies' and wings' airfoils carry those.
  - It is made again when the docked set changes, a part is lost or the
    centre of gravity moves 0.25 m; the log gives the sum.
  - It applies on every ship, with or without airfoils.
- **body**: Orbiter's legacy aero model and body data: `cw` (drag
  coefficients for +z, -z, x and y motion; used only by vessels without
  airfoils), `wingAspect`, `wingEffectiveness`, `crossSections` [m²]
  (x, y, z), `rotDrag` (rotation drag per axis), the moment scales.

### Airfoil models

The keys of the data airfoils (the aero work, `CreateAirfoilTable`,
`CreateAirfoilFlatPlate`; Lua `create_airfoil_model` takes the same
tables). Angles in degrees with `Deg` in the key, slopes per radian.

```json
"model": { "type": "table", "interp": "linear",
           "aoaDeg": [-180, -60, -30, -2, 15, 20, 25, 60, 180],
           "cl": [...], "cm": [...], "cd": [...],
           "mach": [0.5, 2.0],
           "machDrag": { "mach": [0, 0.75, 1, 1.1, 5], "cd": [0, 0, 0.04, 0.04, 0.009] },
           "induced": { "aspect": 1.5, "oswald": 0.7 } }
"model": { "type": "flatplate", "liftSlope": 0, "aspect": 0, "aoa0Deg": 0,
           "stallDeg": 15, "stallWidthDeg": 4, "cd0": 0.02, "cd90": 1.2,
           "oswald": 0.7, "cm0": 0, "cmSlope": 0, "cpAft": 0,
           "wave": { "m1": 0.75, "m2": 1.0, "m3": 1.1, "cd": 0.04 } }
```

- `table`: `aoaDeg` strictly increasing, at least two knots (normally
  -180..180); `cl`, `cm`, `cd` one value per knot, or, with a `mach`
  axis, one row per Mach knot; `interp` `linear` (default, as the stock
  callbacks) or `pchip` (monotone cubic); optional `machDrag` (drag added
  over Mach) and `induced` (cd += cl²/(π aspect oswald)).
- `flatplate`: every key optional (the defaults shown); `liftSlope` 0:
  from the aspect ratio; `wave` false: no wave drag.
- `lua`: `{"type": "lua", "fn": "vlift"}`, the coefficients are a function
  of the logic script (see Logic), called as a ScriptVessel's:
  `fn(hVessel, aoa, M, Re)` returns `cl, cm, cd` (aoa in radians). The
  definition needs `logic.script`. Lua airfoils are made after the data
  ones. A function that raises an error gives 0, 0, 0 (the first errors
  are logged).
- `callback` (exporter only: not captured) creates no airfoil.

**Made in the hangar** (creator mode, `Src/Orbiter/Creator`): "From the
shape" aerodynamics (`VESSEL::GetAutoAero`, forced stable: the lift 3 % of a
mean chord behind the CG, no re-entry trim) are written as ordinary
`flatplate` airfoils plus `body.crossSections` and `rotDrag`. The editor
marks each such airfoil with `"generated": "shape"` (made again when the mesh
or the CG changes), a key the reader keeps as unknown (no validator note for
it). A new ship has no aerodynamics until its author picks a model. A ship built from parts with wing or fin shapes starts
on "From the parts" ([shape-edit], design 5 M4b): airfoils at its wings' and
bodies' own places, marked `"generated": "parts"`, nothing forced stable
(Doc/PartKit.md, "Shape editing and From the parts aerodynamics").

### Gear

```json
"gear": { "sets": [ { "id": "skids", "points": [
            {"pos": [0, -1.5, 2], "stiffness": 2e4, "damping": 1e3, "mu": 1.6, "muLng": 1}, ... ] } ],
          "wheelBrake": 2e5, "nosewheelSteering": true }
```

A point's `part` (optional) gives its `pos` in that part's frame (it
moves with the part's placement; e.g. a landing leg's foot). A touchdown set is at least three points (the first three not in a line,
they define the vessel's ground plane); `stiffness` [N/m], `damping`
[N s/m], `mu` (lateral friction), `muLng` (longitudinal friction of the
first three points, the "wheels"). Without a set Orbiter's three default
points apply. `wheelBrake`: maximum brake force [N] (on the second and third
points: the first is the nose wheel); `nosewheelSteering`: the first point
rolls turned by the rudder input, up to 20 deg at taxi speeds, less as the
speed grows ([m2a]).

Several sets switch by channels: each step the set in use is the first
whose `when` (a channel expression) holds, else the first set without a
`when` (or `"when": "default"`); a set's `nosewheelSteering` applies
while it is in use. The DGDef's gear:

```json
"sets": [ { "id": "wheels", "when": "anim:gear >= 1", "nosewheelSteering": true, "points": [...] },
          { "id": "belly", "nosewheelSteering": false, "points": [...] } ]
```

A vessel on the ground whose set changes is set down on the new points
(raising the gear on the ground drops a DGDef onto its belly).

### Dock

`id`, `pos`, `dir` (approach direction, out of the port; default
[0,0,1]), `rot` (the port's "up", perpendicular to `dir`; default [0,1,0]), `ids` (true: an instrument docking
system transmitter), `idsChannel` (0..639), `requires` (a channel
expression: the port captures only while it holds, e.g.
`"anim:nosecone >= 1"`; while it does not, the port is solid, and a
vessel meeting it collides instead of docking).

### Attachment

`id`; `toParent` (true: this vessel's point by which it hangs from a
parent; false: a point where a child hangs); `pos`, `dir`, `rot` (as a
dock, with the same defaults); `tag` (Orbiter's attachment id string, at most 7 characters, which
decides what may attach); `loose`.

### Light

```json
{ "id": "nav_l", "type": "beacon", "pos": [-5, 0, 0], "shape": "diffuse",
  "colour": [1, 0, 0], "size": 0.3, "falloff": 0.4, "period": 0, "on": true }
{ "id": "landing", "type": "spot", "pos": [0, -1, 4], "dir": [0, -0.3, 1],
  "range": 300, "attenuation": [1e-3, 0, 1e-3], "umbra": 30, "penumbra": 45,
  "diffuse": [1, 1, 1, 0], "specular": [1, 1, 1, 0], "ambient": [0, 0, 0, 0],
  "intensity": 1, "visibility": "external", "on": false }
```

`type` `beacon`, `point` or `spot`; `on` (lit at creation; or a channel
expression that switches it each step, e.g. `"switch:nav"`,
`"switch:landing == 2"`). Beacon:
`shape` (`compact`, `diffuse`, `star`), `colour`, `size` [m], `falloff`,
strobe `period`, `duration`, `tofs` [s] (period 0: steady). Point and
spot: `range` [m], `attenuation` (constant, linear, quadratic), colours,
`intensity` (0..1, or a channel expression it follows, e.g.
`"group:main"` for an engine glow), `visibility` (`external`, `cockpit`, `always`); spot:
`dir`, `umbra` and `penumbra` (full cone angles, degrees).

### Animation

```json
{ "id": "gear", "initial": 1, "start": 1, "duration": 6.6667, "sound": "gear", "legacyKey": "GEAR",
  "components": [
    { "part": "core", "groups": ["NWheelStrut1", "NWheelStrut2"], "type": "rotate",
      "ref": [0, -1.048, 8.561], "axis": [1, 0, 0], "angle": -95, "range": [0.3, 1] } ] }
```

| key | type | default | meaning |
|---|---|---|---|
| `id` | string | required | also its channel, `anim:<id>` |
| `initial` | number | 0 | the state the mesh is modelled in |
| `start` | number | `initial` | the state at creation |
| `duration` | number | | [s] from 0 to 1; 0: at once |
| `loop` | bool | false | `play` runs it round and round |
| `sound` | string | | `motor`, `door`, `gear` (`none`): the actuator's sound while it moves (`oapiAudioAnimation`) |
| `soundLevel` | number | 1 | |
| `legacyKey` | string | | a module's scenario keyword, read as `<key> <state> <speed>` (the DG's `GEAR`, `NOSECONE`): a module vessel's scenario lines work for its definition |
| `components` | [Component] | | |

A component moves `groups` of its `part`'s mesh: mesh group LABELs (the
`.msh` file's `LABEL` lines, strings) or group indices (integers), mixed
as needed; `rotate` (`ref`, `axis`, `angle` in degrees), `translate`
(`shift`) or `scale` (`ref`, `scale`), over the animation states `range`
[from, to]. `ref` and `shift` are in the part's mesh frame. `parent`
names another component (by its `id`) whose motion this one follows.

The exporter writes a module's animations as created: groups by LABEL
where the mesh file has one (else by index), and an animation's state at
export as its `start`; durations, keys and actions are the module's code
and are not captured.

**The core runs an animation** that has a `duration` or a `start`, a
`legacyKey`, or that an action moves: it has a state (0..1), a target
and a speed (1/`duration`), and is OPENING, CLOSING, OPEN, CLOSED,
STOPPED (part-way, at rest) or PLAYING (a loop). Other animations are
left to what drives them (a control surface's `anim`).

### Switch

`{"id": "landing", "label": "Landing / docking light", "positions": 3, "initial": 0}`

A value the crew sets (`switch:<id>`): `initial` (0), `positions` (2: off
and on). Toggling steps to the next position, round.

### Action

```json
{ "id": "gear", "label": "Landing gear up/down", "key": "G",
  "do": {"toggle": "gear"}, "enabledWhen": "!contact || anim:gear >= 1", "event": "GEAR" }
{ "id": "lights", "key": ["Ctrl+N", "Shift+Num 0"],
  "do": [ {"toggle": "switch:nav"}, {"set": "switch:landing", "value": 0} ] }
```

| key | type | meaning |
|---|---|---|
| `id` | string | required |
| `label` | string | the key sheet's text (default the id) |
| `key` | string or [string] | `G`, `Ctrl+B`, `Shift+Num 0`, `Alt+F1`, `Num .`, `Space`, `Up` ... (Orbiter's keymap names such as `NUMPAD0` too); modifiers `Ctrl+`, `Alt+`, `Shift+` must match exactly. The validator warns when a key is one of Orbiter's own (default keymap): the vessel's action would take it |
| `do` | object or [object] | the effects, in order |
| `enabledWhen` | string | a channel expression; the key does nothing while it does not hold |
| `event` | string | the flight recorder's event type (default `ACTION`) |
| `arm` | object | [impl13] `{"speed": v, "alt": h}`: the key or a step only arms the action; it runs by itself once the airspeed is below v [m/s] and the height over the ground below h [m] (a parachute: "Parachute armed, opens below ..." on the test-flight card) |

Effects: `{"toggle": "<anim>"}` (open or opening: close; else open, as
the DG's gear); `{"set": "<anim>", "value": v}` (move to v);
`{"play": "<anim>"}` (open; a `loop` animation runs on);
`{"stop": "<anim>"}`; the same with `switch:<id>` and `state:<id>`
(toggle: the next position; set: the value), and `set` or `toggle` with
`thruster:<id>`, `group:<name>` (a level) and `tank:<id>` (a fill);
`{"thrusterGroup": "<group>", "level": l}` or `"add": dl` (`main`,
`retro`, `hover`, the twelve RCS names, user groups);
`{"lua": "fn"}` (the logic script's function `fn(action, playback)`;
see Logic). An
animation may be named `gear` or `anim:gear`.

- **Keys.** The focus vessel's actions take their keys before Orbiter's
  own (as a module's `clbkConsumeBufferedKey`); a key whose action is not
  enabled is used up all the same.
- **The key sheet** (Alt+F1) lists a definition vessel's actions with
  keys, `label` and key names, instead of a `<class>.keys` file.
- **Recording.** Each action run is recorded as `<event> <id> <v1> <v2>
  ...`, the values its effects resolved to (the new target, position or
  level), e.g. `GEAR gear 0`. Played back (`clbkPlaybackEvent`), the
  values are applied as recorded: no toggling, no `enabledWhen`.

### Channels and expressions

A **channel** is one named value of the vessel:

| channel | value |
|---|---|
| `anim:<id>` | the animation's state, 0..1 |
| `switch:<id>` | the switch's position |
| `state:<id>` | a `states` value |
| `thruster:<id>` | the thruster's level |
| `group:<name>` | a thruster group's level (`main`, `retro`, `hover`, RCS names, user groups) |
| `tank:<id>` | the tank's fill, 0..1 |
| `dock:<id>` | 1 while the port is docked |
| `landed`, `contact` | 1 while landed (at rest), while touching the ground |
| `dynp`, `alt`, `mach`, `airspeed` | dynamic pressure [Pa], altitude [m], Mach number, airspeed [m/s] |
| `groundspeed`, `aoa` | speed over the ground [m/s], angle of attack [deg] (as the other angle channels; the API's `GetAOA` is in radians) |
| (more) | see *Arithmetic and more channels* below |

The channels that can be set: `anim:<id>` (its target), `switch:<id>`,
`state:<id>`, `thruster:<id>` and `group:<name>` (level 0..1), `tank:<id>`
(fill 0..1), and ([panels]) `nav:<mode>` and `rcsmode` (see *Cockpit: views
and panels*). Data actions, expressions, the API and the logic script use
this one set.

An **expression** combines them: numbers, `true`/`false`, channel names,
comparisons `<` `<=` `>` `>=` `==` `!=`, `!`, `&&`, `||` and parentheses.
Its value is a number (a comparison or logical operator gives 0 or 1; a
number counts as true when it is not 0); a bare channel gives its value.
Expressions are used by `when`, `enabledWhen`, `requires`, a light's
`on` and `intensity`, a drag element's `channel`, and an exhaust's or a
stream's `level`. The validator
checks the syntax and that every channel exists. Bindings are evaluated
after each step; a drag element's value lives in a slot the vessel owns
(the core reads it by pointer), so nothing outside the vessel dangles.

**State values** are declared in the top-level `states` list and work
without Lua (actions set them; stage 3 lets Lua set them too; a script's
own saved state is declared here as well):
`"states": [{"id": "mode", "label": "Flight mode", "type": "int", "initial": 0, "saved": true}]`.
`type` is `number` (default), `int` or `bool` (0/1; `initial` may be
true/false); `saved` (default true) writes `STATE <id> <v>`.

### Arithmetic and more channels (design 5)

Expressions also have arithmetic: `+ - * /` and unary minus (`*` `/`
before `+` `-`, both before the comparisons), and the functions `min(a, b,
...)`, `max(a, b, ...)`, `abs(x)`, `clamp(x, lo, hi)`:
`"value": "tank:s2 * 100"`, `"when": "clamp(dv / 1000, 0, 9) > 1"`. A
division by 0 gives 0. A `-` right after a channel with an id belongs to
the id (`tank:s2-1` is the tank `s2-1`): write `tank:s2 - 1`; after a
flight value it is a minus (`alt-100`).

Read-only channels:

| channel | value |
|---|---|
| `vspeed` | vertical speed over the ground [m/s], up > 0 |
| `pitch`, `bank`, `heading` | attitude over the local horizon [deg]; heading 0..360 |
| `load`, `loadz` | the felt acceleration (all forces but the weight), as an accelerometer reads it, along the vessel's +y (an aircraft's load factor) and +z (a rocket's axial load) [g]: 1 at rest on the ground on Earth (the ground carries the weight; on the Moon 0.17), the contact forces while it touches down, 0 coasting; measured over the last step (the velocity's change less gravity's) |
| `apoapsis`, `periapsis` | altitude of the orbit's apses over the reference body's mean radius [m]; `apoapsis` -1 on an open orbit |
| `met` | mission elapsed time [s]: from lift-off (the first step not landed; a vessel created in flight, from then); 0 before. Saved as `MET <s>` |
| `dv` | delta-v left in the main engines' tanks at their vacuum Isp [m/s] |
| `part:<id>` | 1 while the part is attached, 0 once it has broken off |

**From code:** `oapiVesselChannel (hVessel, name, &value)`,
`oapiSetVesselChannel (hVessel, name, value)` (`anim:` sets the target:
it moves at its speed; the others at once),
`oapiVesselAction (hVessel, id)`; in Lua `v:get_channel(name)`,
`v:set_channel(name, value)`, `v:do_action(id)`. (Also new:
`oapiSetRecorder (on, name)`, Lua `oapi.set_recorder(on [, name])`, the
flight recorder from code.)

### Engine look and sound

Everything about an engine's look and sound is declared on its thruster.
`"auto"` (or leaving the key out) is the inference every vessel gets: the
Vulkan client picks the engine type from the thruster's Isp, thrust and
group, the audio synthesizes its roar from its thrust and Isp. A
definition needs no `Config/VK/Plumes` or `Config/Sound` file; where one
exists for the same class, the definition wins field by field and the
difference is logged. (Parser: `Src/Orbiter/VesselDefFx.{h,cpp}`; runtime:
`Src/Orbiter/VesselFx.{h,cpp}`, the SDK's `PLUMESPEC` and
`VESSEL::SetThrusterPlume`, `SetExhaustPlume`, `GetExhaustPlume`,
`SetThrusterSound`, `AddThrusterLight`, `SetThrusterGimbal`; in Lua
`v:set_thrusterplume(th, spec)`, `v:set_exhaustplume(idx, spec)` (the
fields of `get_exhaustplume`; nil: none), `v:set_thrustersound(th, level
[, pitch, file])`, `v:add_thrusterlight(th, {pos, range, att0, att1, att2,
colour, intensity})`, `v:set_thrustergimbal(th, range, rate [, pitchanim,
yawanim])` and the `get_` ones.)

```json
{ "id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 3e5, "isp": 3300, "tank": "main",
  "exhausts": [ {"length": 12, "width": 1.6, "plume": {"length": 1.4}} ],
  "plume":  { "type": "kerolox", "scale": 1.2, "length": 1, "brightness": 1,
              "smoke": {"colour": [0.6, 0.5, 0.4], "opacity": 0.4, "life": 10, "trail": 0.5},
              "light": "auto" },
  "sound":  { "level": 1.2, "pitch": 0.9, "file": "engine.wav" },
  "light":  { "range": 300, "colour": [1, 0.7, 0.4], "intensity": 1.5, "pos": [0, 0, -12],
              "attenuation": [1e-3, 0, 2e-3] },
  "gimbal": { "range": 6, "rate": 20 } }
```

**`plume`** (`"auto"` or an object; also on an exhaust, where it wins field
by field over its thruster's):

| key | type | default | meaning |
|---|---|---|---|
| `type` | string | auto | the client's engine type: `ion`, `plasma`, `hydrolox`, `methalox`, `kerolox`, `hypergolic`, `solid`, `rcs`, `coldgas`, `texture` (the exhaust's own flame texture). Another name is a warning; the client infers then |
| `scale` | number | 1 | nozzle size factor (radius and length) |
| `length` | number | 1 | length factor |
| `brightness` | number | 1 | brightness factor (the flame and the light it casts) |
| `smoke` | `"auto"`, `"none"`, object | auto | the engine type's smoke; none (no smoke, no long trail; condensation trails stay); or the type's with `colour` [r,g,b], `opacity` (0..1), `life` [s], `trail` (0 none, 1 a solid motor's) changed |
| `light` | `"auto"`, `"none"` | auto | `none`: the flame lights nothing around it |

**`sound`** (`"auto"` or `{level, pitch, file}`): factors on the loudness
and pitch of the roar synthesized for it (attitude thrusters: their
pulses), or `file`, a recording (beside the definition, else a sound path)
looped in place of the roar, as loud as the thruster fires. Thrusters with
different sounds are never clustered into one voice.

**`light`**: `"auto"` (the client's flame light only), `"none"` (not even
that: as `plume.light`), or a point light the core drives with the
thruster's level: `range` [m] (200), `colour` (white), `intensity` at full
thrust (1), `pos` (the thruster's), `attenuation` ([1e-3, 0, 2e-3]). It
adds to the flame's own light (as the delta-glider's engine light does).

**`gimbal`** (null or `{range, rate, anim: {pitch, yaw}}`): the thrust
direction turns up to `range` degrees from `dir`, at up to `rate` deg/s
(30; 0: at once), to give the rotation the attitude controls ask for: the
rotation groups' levels (autopilots, keys on a vessel with attitude
thrusters) and, on the vessel in focus, the manual controls. A rotation
group with no thrusters keeps the levels set on it for the gimbals, and
the autopilots (kill rotation, prograde, ...) take the gimbals' moment as
its strength, so a vessel whose only attitude control is a gimballed
engine answers them while the engine fires (a roll the gimbals cannot
give is left alone; kill rotation ends once the axes it can turn are still). A thruster at the CG turns nothing.
`anim` names the animations the deflection drives: `pitch` and `yaw`
(either may be left out), each at 0.5 when the thrust is along `dir` and 0
and 1 at full deflection one way and the other. For an engine along +z,
pitch turns the thrust toward +y and yaw toward +x (in general the yaw axis
is the vessel's x made perpendicular to `dir`, z if `dir` is along x, and
pitch is across both). A single animation id (stage 2's form) is read as
the pitch, with a warning.

**Top-level `sound`**: the keys of `Config/Sound/<class>.cfg`
(`engine_level`, `engine_pitch`, `rumble`, `whine`, `crackle`, `rcs_level`,
`rcs_pitch`, `air_level`, `contact_level`: factors 0..10) and `voice`, an
XRSound cfg (beside the definition, else in `XRSound/`) read in place of
`XRSound/XRSound-<class>.cfg` (callouts, animation sounds, engine files).
An animation's motor sound is the animation's own `sound` (Animation); the
exporter writes a `Config/Sound` file's `Anim =` lines there.

```json
"sound": { "engine_level": 1.2, "rumble": 1.5, "voice": "XRSound-Kestrel.cfg" }
```

The exporter writes these keys where they are not the default: the
declared or resolved values where a `Config/VK/Plumes` or `Config/Sound`
file applies (e.g. Atlantis's main engines: `"plume": {"scale": 1.15}`),
thruster lights on their thrusters, and the class's XRSound cfg as `voice`.
A key that is `"auto"`, and a field equal to its default (a sound's
`level` and `pitch` 1, a light's `range` 200, white `colour`,
`intensity` 1 and default `attenuation`, a gimbal's `rate` 30), is left
out, as the canonical writer does elsewhere: `"sound": {}` is a sound
declared as synthesized, `"light": {}` a white light of range 200.

### Cockpit

`camera`: `pos` (the cockpit camera's position), `dir` (its default view
direction). Format 1 uses the generic glass cockpit.

### Cockpit: views and panels (design 5, M9) [panels]

`cockpit.views` are seat cameras and `cockpit.panels` 2D instrument panels
(`VesselDefCockpit.h`; the runtime is `GenericPanel.cpp`). Both keys are
optional; a definition without them flies as before. F8 cycles the glass
cockpit, the panels and the outside view as for a stock ship; the arrow
keys move between panels.

```json
"cockpit": {
  "views": [ { "id": "pilot", "part": "pod", "pos": [0, 0.6, 1.0], "dir": [0, 0, 1] } ],
  "panels": [ { "id": "main", "title": "Main panel", "size": [1600, 640], "mmPerUnit": 0.5, "below": "pilot",
                "backlight": "switch:panel_lights", "style": "grey",
    "widgets": [
      { "id": "mfd_l",   "type": "mfd",    "at": [60, 70],   "size": 290, "slot": "left" },
      { "id": "ball",    "type": "attitude", "at": [502, 77], "size": 276 },
      { "id": "s2_prop", "type": "dial",   "at": [1070, 80], "size": 100, "label": "S2 PROP", "unit": "%",
        "value": "tank:s2 * 100", "range": [0, 100], "amberBelow": 15, "redBelow": 5 },
      { "id": "prop_low","type": "lamp",   "at": [176, 478], "label": "PROP LOW", "colour": "amber", "when": "tank:s2 < 0.1" },
      { "id": "gear_sw", "type": "switch", "at": [1495, 512], "label": "GEAR", "action": "gear", "invert": true,
        "labels": ["UP", "DOWN"] },
      { "id": "kill",    "type": "button", "at": [775, 520], "label": "KILL ROT", "style": "red",
        "sets": "nav:killrot", "lit": "nav:killrot", "enabledWhen": "switch:stage_arm" } ] } ] }
```

**Views.** `id`, `name`, `pos` and `dir` (in `part`'s frame if given). The
first view is the cockpit camera. Without `views`, `camera` is read as the
view `pilot`. With both, `camera` is not used (a warning).

**Panels.**

| key | default | meaning |
|---|---|---|
| `id`, `title` | | |
| `size` | required | [w, h] in panel units, at most 8192 a side |
| `mmPerUnit` | 0.5 | the plate's physical size, so a layout can be mounted in a 3D cockpit later |
| `below` / `above` | below the first view | the view it is shown with: attached to the screen's foot, or overhead (the camera looks up 20°) |
| `backlight` | | an expression: the legends are lit while it holds |
| `style` | `grey` | the plate, which picks the drawing set: `grey` is the classic spacecraft panel, `dark` a flat modern look in the mission-control UI theme |
| `widgets` | | |

Panels below a view form a row (Left/Right). Panels above it form a row
over them (Up/Down). A panel is fitted to the screen's width; the mouse
wheel zooms it up to 1:1.

**Widgets.** Every widget has `id` (unique on its panel), `type`, `at`
(its top left corner, in panel units) and `size` (a number for a square,
or [w, h]; a label's `size` is its text height). Without `size`, the type
has its own default. `label` is the widget's name on the plate.

Every widget type has both looks:
- **The classic set** (grey plate) composites photoreal sprites. They come from
  the atlas `Textures/Panels/Classic/atlas.json`; the art contract is
  `Utils/PanelKit/sprites.py`, checked by `check_atlas.py`, and
  `placeholders.py` makes stand-ins. A missing sprite falls back to vector
  drawing.
  - **Lit live** (Vulkan client): an atlas marked `"relit"` carries material
    maps beside each page (`page<N>_norm`, `page<N>_rghn`). The panel is then
    shaded by the cockpit's light: the sun through the vessel's attitude
    (hidden behind the planet), the sky and ground in the air, the sunlit
    cabin, and the panel's flood when its `backlight` is on. Highlights move
    with the sun; shadows and ambient occlusion stay baked. The panel redraws
    when the light turns by 2° or changes by 5 %.
  - Lit lamps, lit buttons and readouts glow from their emission masks.
  - The model is `Utils/PanelKit/lightmodel.py`, the shader's reference.
  - `ORBITER_PANEL_RELIGHT=0` draws the sprites unlit, as other clients do.
  - **Wear variants:** sprites listed under the atlas's `"variants"` have
    copies `<name>~1` and so on. Each widget picks one from a stable hash of
    its panel and widget ids, so a panel looks the same every time.
  - An optional `dial_flange` puts dials on a square plate with four screws.
- **The flat set** (dark plate) is drawn from vectors.

In both sets, the scales, ticks, legends and readouts come from the
settings, drawn crisply over the sprites.

| type | keys | what it is |
|---|---|---|
| `mfd` | `slot`: `left`, `right`, `user1` .. `user10` | a real MFD with its 12 buttons and PWR, SEL, MNU |
| `attitude` | | the attitude ball: horizon, pitch ladder, bank pointer, heading |
| `dial` | `value`, `range`, `unit`, zones, `ticks` (5) | a needle over 270° |
| `tape` | `value`, `range`, `unit`, zones, `span` (a quarter of the range) | a moving scale |
| `bar` | `value`, `range`, zones, `ticks` | a fill (vertical if taller than wide); amber or red in a zone |
| `number` | `value`, `decimals` (0), `digits` (from the range), `unit`, `colour` (green) | a seven-segment readout |
| `lamp` | `when`, `colour` (amber) | a legend light |
| `warnings` | `cells`: [{`label`, `when`, `colour`}], `columns` (4) | a grid of legend lights |
| `switch` | `action` or `sets`; `positions` (2 or 3), `values`, `labels`, `shows`, `invert` | a toggle |
| `guarded` | as `switch`, 2 positions | a toggle under a red cover |
| `button` | `action` or `sets` (with `values`: [v], default 1); `lit`; `style`; `colour` | a legend push button |
| `knob` | `sets`; `values` and `labels` (a selector), or `range` and `step` (continuous) | a rotary knob |
| `lever` | `sets`, `range` (0..1) | a throttle-style lever |
| `label` | `text` (default `label`) | text on the plate |
| `frame` | `size` [w, h] | a group frame with its label |

- **Gauges** show an expression (`value`, `when`), scaled to `range`.
  Zones `amberBelow`, `redBelow`, `amberAbove`, `redAbove` are on the same
  scale.
- **Controls** run an `action` (its `enabledWhen` applies) or set a
  channel (`sets`: `anim:`, `switch:`, `state:`, `thruster:`, `group:`,
  `tank:`, `nav:<mode>`, `rcsmode`). A control does nothing while its own
  `enabledWhen` does not hold.
- **What a control shows.** Its drawn position follows `shows`, else the
  channel it sets, else the channel its action toggles first. So a key
  press moves the switch on the panel too.
- **Switches.** A switch's positions run from top to bottom. A
  two-position switch is up when on, unless `invert` is set: for a gear
  lever, `"invert": true` and labels `["UP", "DOWN"]`. Without `values`,
  the top position sets the highest value (1, or 2 for three positions).
  A click on a switch's upper half moves it up one position; a click on
  its lower half moves it down one.
- **Guarded switches.** The first click opens the cover. A right click
  closes it, which pushes the switch to its bottom position.
- **Knobs and levers.** A click on a knob's left half steps it back; a
  click on its right half steps it on. A lever follows the mouse while it
  is held.
- **Styles.** Buttons: `grey`, `red`, `green`, `amber`, `blue`. Plates:
  `grey`, `dark`. Colours for lamps, readouts and lit legends: `amber`,
  `red`, `green`, `white`, `blue`.

The validator checks ids, types, sizes on the plate, styles and colours,
expressions and their channels, actions, settable channels, MFD slots,
and the views' parts. A widget that shows or does nothing yet is noted
(a tip in the editor's Checks).

**The editor's keys** ([cockpit], design 5 M10): a panel or view the kit
made carries `"from": "<part>"` (a pod's default panel and its seat). The
kit makes the default panel while the ship has no panel of its own, and
removes it with its pod. Edited in the Cockpit workbench, it loses `from`
and becomes the ship's own. With `views`, the kit no longer writes
`cockpit.camera`: the first view is the camera.

**Settable navigation channels.** `nav:<mode>` (`killrot`, `hlevel`,
`prograde`, `retrograde`, `normal`, `antinormal`, `holdalt`) is 1 while
the mode is on; setting it to 1 or 0 turns the mode on or off. `rcsmode`
is 0 (off), 1 (rotation) or 2 (translation). Expressions, actions
(`{"toggle": "nav:killrot"}`), panels, the API and the logic script can
all use them.

**Input tests.** While a panel is shown, its widgets are UI anchors:
- `panel.<id>`;
- a switch's `.up` and `.down`;
- a knob's `.prev` and `.next`;
- a lever's `.top` and `.bottom`;
- a dial's `.needle` (the drawn needle's tip);
- an MFD's `.btn0` .. `.btn14`.

Lua `oapi.ui_anchor(name)` gives an anchor's screen position, and
`oapi.set_panel(id)` shows a panel.

### Logic

```json
"logic": { "script": "logic.lua",
           "hooks": ["prestep", "poststep", "navprocess", "drawhud"] }
```

The behaviour data cannot express (autopilots, custom systems, HUD) goes in
a Lua script beside the definition. One interpreter per vessel, made only if
`script` is set (the ScriptVessel machinery: LuaInline's interpreter with
the vessel API). The script works on the vessel's channels and declared
state (Channels and expressions); it runs after the behaviour each step,
and takes the keys no action took. The script's top level runs once, when the vessel is made:
it should define functions and constants; set-up that needs the vessel goes
in `setclasscaps`.

| key | type | default | meaning |
|---|---|---|---|
| `script` | string | "" | a file in the vessel's folder (relative, no `..`); "" : no interpreter |
| `hooks` | [string] | [] | the hooks the script implements; one not listed is not called (logged) |

**Hooks** are global functions of the script, named as listed:

| hook | arguments | returns | when |
|---|---|---|---|
| `setclasscaps` | | | the end of the vessel's set-up (ids ready, Lua airfoils made) |
| `postcreation` | | | after the scenario's lines are read (after the behaviour's) |
| `prestep`, `poststep` | simt, simdt, mjd | | each step |
| `navprocess` | mode (bits of the active nav modes) | the modes the core still runs | each step (VESSEL4::clbkNavProcess) |
| `drawhud` | mode, hps {W, H, CX, CY, Scale, Markersize}, skp | | after the default HUD is drawn |
| `renderhud` | mode, hps, hTex | | after the default HUD is rendered |
| `consumebufferedkey` | key, down, kstate | true if taken | a key (after the definition's actions, when they exist) |
| `consumedirectkey` | kstate | true if taken | each frame (focus vessel) |
| `savestate` | scn | | after the ANIM, SWITCH and STATE lines (write with `oapi.writescenario_*`) |
| `loadstate` | line | true if taken | each scenario line no one else took (the core's own lines too: return false for them) |
| `dockevent` | dock id (or nil), mate handle (or nil), dock index | | docking, undocking |
| `partlost` | {part, nparts, mass, debris} | | a part broke off (VMSG_PARTLOST) |
| `splashdown` | {entrySpeed, slamMax, accMax, submerged, afloat, flooded} | | the vessel came down on water (VMSG_SPLASHDOWN) |
| `destroy` | | | the vessel is deleted (`vi` is no longer valid; `state` and `def` are) |

An error in a hook is logged (the first three of each hook) and the
vessel goes on; `navprocess` then returns the modes unchanged.

**Lua actions.** An action effect `{"lua": "fn"}` calls the script's
global `fn(action, playback)`: the action's id, and true when a recording
plays it back (it is recorded as the action's other effects are).

**The script's environment:**
- `vi`: the vessel (the Lua vessel API, as a ScriptVessel's `vi`).
- `ids`: the definition's elements by id: `ids.thrusters.main`,
  `ids.tanks`, `ids.docks`, `ids.attachments`, `ids.airfoils`,
  `ids.surfaces` (handles); `ids.groups` (the standard groups as
  `THGROUP.*` values by name: `main`, `pitchup`, ...; user groups by
  handle); `ids.anims`, `ids.meshes` (indices for `vi:set_animation`,
  ...); `ids.lights` (light emitter objects); `ids.beacons` (tables whose
  fields `active`, `size`, `falloff`, `period`, `duration`, `tofs` are the
  beacon's).
- `state`: the declared state, `state.mode` / `state.mode = 2` (the
  channel `state:mode`). Types are checked (an int must be integral, a
  bool is a boolean); an id not declared is an error.
- `channel(name)` returns a channel's value (a number; nil if there is no
  such channel); `channel(name, value)` sets it (an error if it cannot be
  set). The vessel's channels (Channels and expressions; `anim:` sets the
  target, as `oapiSetVesselChannel`), the same set data actions use.
- `def`: `class`, `dir` (the vessel's folder), `cg` (positions in the
  definition are in the design frame; the vessel frame's origin is `cg`),
  `restricted`.
- `require("name")` loads `name.lua` from the vessel's folder (dots for
  subfolders), as source.

**Sandbox.** By default the script runs in a restricted environment: the
Lua base functions without `load`, `loadstring`, `loadfile`, `dofile`,
`getfenv`, `setfenv`; `math`, `string`, `table`, `coroutine`, `os.time`,
`os.clock`, `os.date`, `os.difftime`; the API (`oapi` without `openfile`,
`closefile`, `savescenario`, `save_scenario`, `save_surface`,
`replay_export`, `open_help`, `exit`; `vessel`, `vec`, `mat`, `bit`,
`term`, `audio`, `xrsound`, the constant tables, `_V` and the other
helpers); no `io`, `debug`, `package`, `proc`. `vi:export_def` is
removed. A call into the script may run 50 million Lua instructions
(`ORBITER_LOGIC_MAXSTEPS`, in millions) and the interpreter may use 64 MB
(`ORBITER_LOGIC_MAXMEM`, in MB); beyond them the call fails as a Lua
error. `ORBITER_LOGIC_ACCESS=full` (an environment variable, for local
development) gives the script the interpreter's full globals and no
limits.

**State.** The script's state that should be saved, or seen by actions,
bindings and other scripts, is declared in the top-level `states` list
(Channels and expressions) and used as `state.<id>`; its values are the
behaviour's (`STATE` lines). Anything else is the script's own (plain Lua
variables, or its own scenario lines with `savestate`/`loadstate`). A
`logic.state` list is no longer read (a warning).

## The editor's keys (design 5)

The creator writes a few keys of its own. They have no meaning in flight;
the reader keeps them, the writer writes them back, and the validator
checks their shape only (no "unknown key" note):

| key | on | meaning |
|---|---|---|
| `kit` | a part | a kit part `{type, size, look, version, edited[], sym}` or a shape `{shape, params, edited[], sym}`; an object naming a `type` or a `shape` (`edited` a list) |
| `from` | any element | the part id (or list of ids) that made it; a part no longer there is a warning |
| `attach.surface` | a part | `{pos, normal}` in the parent's frame: a surface attachment (needs a parent) |
| `generated` | an airfoil | `"shape"` or `"parts"` (another value is a warning) |
| `stageColour`, `guide` | `meta` | the editor's own (any value) |

- [guided] `meta.guide`: `{"skipped": [step ids], "hidden": true}`. These are the Guided level's guide steps the author skipped, and whether the guide is hidden (design 5, M11; Src/Orbiter/Creator/GuideModel.h). They have no runtime meaning.

## Scenario state of a def vessel

A def vessel writes Orbiter's standard lines (STATUS, POS, ...,
DOCKINFO, IDS, ...) except the index-addressed tank and thruster lines,
and adds id-addressed lines and the definition's hash:

```
  DEFHASH 9f3a01c4be2d77e0
  TANK main 0.85
  THRUST main 0.5
  ANIM gear 0.5950 CLOSING
  ANIM nosecone 1.0000 OPEN
  ANIM airbrake 0.3000 OPENING 0.6000
  SWITCH nav 1
  STATE mode 2
```

`ANIM <id> <state> <OPENING|CLOSING|OPEN|CLOSED|STOPPED|PLAYING> [<target>]`
for each animation the core runs (the target only when it is not the
end the animation moves to), `SWITCH <id> <value>` for each switch,
`STATE <id> <value>` for each saved state. A vessel saved mid-way goes on
moving when loaded. An `ANIM` line by index (`ANIM 2 1.0 OPEN`) and an
animation's `legacyKey` line (`GEAR 1 0.15`) are read too.

`PART_LOST <id>` (one line each) names the parts a vessel built from parts
has lost (its structure is its part tree; a vessel with the automatic
partition writes Orbiter's `DAMAGE <nparts> <index> ...`). A part no longer
in the definition is skipped with a warning.

The logic script's own lines (its `savestate`) follow these.

`DEFHASH` is the hash of the canonical definition (64-bit FNV-1a). On
load, a different hash (the class changed since the save) is logged and
the state is applied by id: an id no longer in the definition is skipped
with a warning. The old index lines (`PRPLEVEL 0:0.85`, `THLEVEL 0:0.5`)
are still read.

## Stacks and staging (design 5, M5)

A staged ship is several vessels docked at **joints**: the ship (the
vessel the player flies, the class the scenario names) and its stack
**members**, each a definition of its own. One folder holds them all, a
sub-folder per member, and a member's class is its path:

```
Vessels/Meridian/vessel.def        the ship: "stack" and "sequence"
Vessels/Meridian/S1/vessel.def     class Meridian/S1
Vessels/Meridian/B/vessel.def      class Meridian/B (used twice)
```

The reader is `Src/Orbiter/VesselDefStack.{h,cpp}`, the runtime
`Src/Orbiter/VesselStack.{h,cpp}`. The test rocket is
`Tests/Stacks/StackRocket` (a second stage with a fairing, a first stage,
two boosters).

### stack

```json
"stack": {
  "members": [
    { "id": "s1", "class": "Meridian/S1" },
    { "id": "bl", "class": "Meridian/B" }, { "id": "br", "class": "Meridian/B", "mirror": true } ],
  "joints": [
    { "id": "sep1",  "a": "ship:aft", "b": "s1:top",  "push": 1.5 },
    { "id": "sepbl", "a": "s1:left",  "b": "bl:side", "push": 2.0, "spin": 8 } ] }
```

| key | type | default | meaning |
|---|---|---|---|
| `members` | [Member] | | `id` (one word, no `.` or `:`, not `ship`, `main`, `retro` or `hover`), `class`; `mirror` (the editor's: no meaning at run time, where a member is placed by its joint, turned, never mirrored) |
| `joints` | [Joint] | | `id`; `a`, `b`: `<member>:<dock id>` (`ship:<dock id>` for this vessel); `push` [m/s] (0.5): the separation speed; `spin` [deg/s] (0): the leaving piece is turned, nose away from the ship |

A **joint dock** is an ordinary `docks` entry with `"joint": true`: it
never captures by itself (only its stack docks it) and is not meant for
docking (no `ids`). The validator warns when a joint uses a dock of the
ship that is not marked.

- **Made with the ship.** A ship made without its stack (a scenario block
  without `STACK made`, the scenario builder, `oapiCreateVessel`) makes its
  members, named `<ship>-<member id>`, and docks them at the joints, the
  ship first. A member already docked there, or a vessel of the member's
  name and class, is used rather than made. A landed ship's stack is set
  down on its lowest touchdown points.
- **One entry.** The scenario builder lists the ship alone (the members'
  sub-folders are not listed) and says that its stack is made with it.
- **Found again.** Loaded from a scenario (`STACK made`), the members are
  found through the joints' docks, else by name.
- **Who commands.** While a member the sequence has ignited is docked, it
  follows the ship: the ship's main, retro and hover levels, and its
  attitude commands (keys, joystick, autopilots), turned into the
  member's frame, go to its RCS groups and its gimbals. The control
  surfaces (fins) of every docked member, ignited or not, follow the
  attitude commands from lift-off. The autopilots (kill rotation, prograde, level ...) take the
  ignited members' authority, about the stack's centre of gravity, as the
  ship's. While members are docked (and while the ship's own engines wait
  for their step) the ship's thruster groups hold its commands: they keep
  the throttle the stages follow, also when the ship has no engine of its
  own.
- **The ship's own engines** (main, retro, hover) are held while a member
  is docked, and lit once none is (on its own, a ship flies as without a
  stack). An `ignite` or `shutdown` of `ship` (or of `main`, `retro`,
  `hover`) sets them for good; a group that a step of the sequence
  ignites stays dark until that step.
- **A separated member** is on its own: it no longer follows the ship,
  and its engines keep the levels they had (no engine is cut: a booster
  still burning burns until it is empty or is commanded; shut a stage
  down in the step that separates it). Its fins go neutral. While the
  pieces still overlap where they were joined they do not collide; once
  apart they do. Should they close in along the joint while they still
  overlap (a stage still burning catching up with the ship), the faces
  that meet along the joint collide again (pushed apart slowly): the stage
  pushes the ship, it never passes into it. Its own definition may give it more (a sequence, a
  logic script).

### sequence

```json
"sequence": [
  { "id": "liftoff",  "label": "Ignite",           "do": { "ignite": ["s1", "bl", "br"] } },
  { "id": "boosters", "label": "Drop the boosters", "auto": "stack:bl.tank:fuel <= 0.01",
    "do": { "separate": ["sepbl", "sepbr"] } },
  { "id": "stage1",   "label": "Separate stage 1",
    "do": [ { "shutdown": "s1" }, { "separate": "sep1" }, { "wait": 2 }, { "ignite": "ship" } ] },
  { "id": "fairing",  "label": "Drop the fairing", "auto": "alt > 110000",
    "do": { "jettison": ["petal_l", "petal_r"], "push": 2 } } ]
```

| key | type | meaning |
|---|---|---|
| `id` | string | one word, not `end` (the scenario names the step due) |
| `label` | string | shown when the step runs |
| `do` | object or [object] | its effects, in order |
| `auto` | string | a channel expression: while the step is due, it runs by itself when this holds |
| `enabledWhen` | string | a channel expression: the Stage key does nothing while it does not hold |

**The Stage key** runs the step due: **Space**, unbound in flight by
default. A vessel with a sequence and no action of its own that runs it
(`{"stage": "next"}`) gets it on Space (the key sheet shows it); an
action with a `stage` effect takes over (its own key). A step under way (a
`wait`) is finished before the next one runs.

**Effects** (in a step's `do`, and in any action's except where said):

| effect | meaning |
|---|---|
| `{"ignite": t}` | `t` (an id or a list): a member (it follows the ship's commands, at the throttle the pilot has set: at a closed throttle nothing burns yet), `ship` (the ship's own main, retro and hover, at that throttle), `main`, `retro`, `hover` (one of them), or a user group of the ship (level 1), or ([impl18]) one of the ship's own engines: a thruster id, or a part id (that part's thrusters in main, retro or hover). Such an engine is held off - out of its group, whatever the throttle - until a step fires it (`STACK_HELD` keeps which are still held) |
| `{"shutdown": t}` | the same, off (a member's engines cut, and it no longer follows) |
| `{"separate": t, "push": v, "spin": w}` | joints (`push` and `spin` default to the joint's), or docks of the ship (undocked with a push, 0.5 m/s by default) |
| `{"jettison": parts, "push": v}` | the parts leave as **debris bodies** through the part-break system, **whatever the Damage option**, pushed off sideways at `v` (1 m/s); each needs a mesh and a mass, and is not the root. Saved as any lost part (`PART_LOST <id>`, the piece in the debris list). With damage off nothing else changes: the piece falls, floats and lands, breaks no further and harms nothing |
| `{"release": attachments, "push": v}` | a child attached there is let go; at a point by which this ship hangs (`toParent`), its parent lets it go |
| `{"release": "stand"}` | the launch stand: a ship held on it (a pad start) is let go once a step has run and its thrust holds its weight; a first step of its own, so Space does not drop a stage on the pad |
| `{"wait": s}` | the step's next effects run `s` seconds later (in an action: nothing) |
| `{"action": id}` | runs one of the ship's actions (steps only) |
| `{"stage": "next"}` | runs the step due (actions only) |

A vessel without a stack may have a sequence too (drop tanks as debris,
chutes).

### Crossfeed: an engine burning a docked member's tank (design 19)

A thruster's `tank` may name a tank in a member of the ship's stack,
`"<member>/<tank>"` (`"tank": "et/lh2"`: member `et`, its tank `lh2`); its
`feed` lists that first, then the ship's own tanks to burn without it:

```json
{ "id": "main", "thrust": 2.17e6, "isp": 4444, "tank": "et/lh2", "feed": ["et/lh2", "own"] }
```

- **While the member is docked** and its tank holds some, the thruster burns
  a small feed tank of its own, filled from the member's tank before each
  step with all the step can burn (1 s of its full flow, more in a longer
  step: time acceleration; any more than that goes back to the member) and
  topped up after it: every kilogram it burns comes out of the member's
  tank, the ship's own stays full.
- **Once the member is gone** (separated, broken off in an impact, deleted)
  the thruster burns the ship's own tanks in its `feed`, from the next step;
  what is left in the feed tank (under 1 s of flow) stays there. The member
  is found again every step through the stack (its vessel still in the
  simulation, of its class, docked to the ship): no handle outlives it.
- The channel `crossfeed:<thruster>` (1 or 0) says whether it burns the
  member's tank now (`VesselStack::CrossfeedActive`); the feed tank's
  contents are saved as `STACK_FEED <thruster> <kg>`.
- The validator takes `"<member>/<tank>"` when the stack has that member
  (the member's tank is its own definition's). The Stages workbench burns
  it on paper from the member's tank while it is docked, then from the
  `feed`; the kit model's "Fill the tanks for the engines" offers it to an
  engine with nothing it can burn on its own stage, when a member joined
  to the ship has a tank of its propellant (`kit::FeedEngines`; kept as the
  author's choice: tagged edited).

### Channels

| channel | value |
|---|---|
| `stack:<member>.<channel>` | a member's channel (read, and set where the member's channel can be): `stack:s1.tank:main`; 0 once the member is gone |
| `stage:step` | the number of steps run (the index of the step due, from 0) |

The validator checks the member's id; the member's channel is checked
when it flies (it is its own definition's).

### Scenario lines

```
  STACK made
  STACK_LIT s1 bl br
  STACK_SHIP auto auto auto 1 0 0
  STAGE_STEP stage1 3 1.2400
```

`STACK made`: the stack exists (or existed): it is never made again.
`STACK_LIT`: the members ignited. `STACK_SHIP`: the ship's own main,
retro and hover (`auto`, `on`, `off`) and the commands its stages follow
(main, retro, hover levels). `STAGE_STEP <id>`: the step due (`end`: all
run); `STAGE_STEP <id> <effect> <time left>`: a step under way, at its
effect (0-based) after a `wait` with that much left. `STACK_HELD <ids>`
([impl18]): the engines a step fires that are still held (none: the line
alone; no line: all of them, as at the start). The members write
their own blocks and the usual `DOCKINFO` lines.

**On a launch stand** ([stages]; `Src/Orbiter/StandHold.h`). A line
`STAND <stand vessel>` on a definition ship (alone or with its stack) sets
it on the stand: its lowest touchdown points (those of the whole docked
stack, level within 5 cm: their middle) on the stand's first attachment
point (the stock `Vessels/LaunchStand`: `hold`, on its table 6 m up), as
the creator's pad hangar shows it. It stays there, landed, whatever its
engines do (a clamp on the whole composite, not an attachment) until the
first step of its sequence has run (a ship without one: at once) and its
thrust along the vertical has stayed at or above its weight for 1 s; then
it is let go and rises. Below its weight it stays held (a step at a closed
throttle never drops it). Saved as `STAND <stand>` while held; nothing
once let go. "Fly from the pad" in the creator starts so.

**Recording.** A jettison is recorded as an event of the ship,
`JETTISON <part> <push>`, and played back: the part leaves again as a
debris body. During playback the sequence does not run (no `auto` steps,
no Stage key): the recording's own events undock and jettison.

## Test flights: the flight log (design 5, M7)

Not part of the definition: the files Creator mode writes beside it when
a ship is flown from the hangar (`Src/Orbiter/Creator/FlightLog.h`). Every
session of a hangar flight is one flight, `Vessels/<Class>/flights/<n>/`
(numbered on; the last 20 are kept, and any whose `flight.json` says
`"starred": true`):

| File | Holds |
|---|---|
| `flight.json` | the flight's number, class, title, when, `simt0` (the simulation time it began at), the scenario it began from, `start` (each vessel's mass, speed, place and tanks), `defs` (the files and their `hash`: flights of an unchanged ship share it), `from` (a restart point it was flown on from) with `resumed` (each vessel's mass and speed loaded against the restart point's), `events`, `restarts`, `dv`, `summary`, `goals` (each one's `status` and `value`), `vessels` (each vessel followed and its `columns`), `outcome` (`in orbit`, `landed`, `destroyed`, `started over`, `never left the ground`, `in flight`) |
| `data.bin` | gzip; inside, `ORBFLOG2`, then records: uint32 vessel (its index in `vessels`), uint32 n (its top bit set: a docked member's row, see below), float64 t [s since `simt0`], n float32 values written by byte plane (every value's first byte, then every second byte ...) |
| `def/` | the definitions as flown: `vessel.def`, and each stack member's (`S1/vessel.def`) |
| `start.scn` | the scenario it began from |
| `restart/<name>.scn` | restart points: the whole state as a scenario, at lift-off (`liftoff`), after each sequence step (`step-<id>`), at cut-off (`cutoff`) and at the first apoapsis (`apoapsis`) |

**Columns** (ten rows a second, for the ship, its stack's members while
docked, and the members after they leave until they come down, break up or
are 50 km from the ship): `lat lng` [deg], `alt downrange` [m],
`airspeed groundspeed orbspeed vspeed` [m/s], `pitch bank heading aoa slip`
[deg], `mass` [kg], `thrust drag lift` [N], `dynp` [Pa], `mach`,
`load loadz` [g, the felt acceleration], `skintemp` [K, the hottest part;
0 without the damage model], `apoapsis periapsis` [m above the surface;
apoapsis -1 on an open orbit], `main retro hover` (group levels),
`tank:<id>` (fill 0..1). The ship's rows go on with the delta-v book,
`dv_delivered dv_gained dv_gravity dv_drag dv_steering` [m/s, running sums],
and the pilot's inputs: `in_main in_retro in_hover` (throttles),
`in_pitch in_yaw in_bank` (attitude commands, -1..1), `in_trim`,
`in_rcsmode` (0 off, 1 rotation, 2 translation), `in_nav` (bit m: navigation
mode m on), `in_warp` (time acceleration).

**A docked member's rows** are slim: only what differs from the ship, its
`dockedColumns` in `flight.json`: `dalt` (its height less the ship's) [m],
`mass thrust drag lift skintemp`, `main retro hover`, `flags` (1 docked,
2 its engines burn, 4 on the ground, 8 a part of it lost) and its
`tank:<id>`. Read back, its full row is the ship's row of the same time
(the member moves with the ship: position, speeds, attitude, air data,
orbit, load) with `alt` = the ship's + `dalt` and its own values put in
(`FlightFolder.h`'s `ReadFlight`, `Tests/Creator/FlightLogCheck.py`'s
`expand`). Once it leaves, its rows are full again.

**The delta-v book.** Each step, with the stack's thrust T, its other
forces A, its mass M, gravity g and its velocity v over the ground (the
classic ascent book, in the frame turning with the body: g takes the
centrifugal pull too, and the Coriolis force, across v, adds nothing):
`delivered += |T|/M dt`, `gained += d|v|`, `gravity += -g.v̂ dt`,
`drag += -A/M.v̂ dt`, `steering += (|T|/M - T/M.v̂) dt`; the four make up the
delivered sum. While it stands on the ground its thrust is all gravity loss.
`gained` is speed over the ground: the body's own turning is not in it.
The summary's `freeFromRotation` (also `dv.rotation`) is what that turning
adds to the speed at the end, `speedInertial - speedGround` (about +400 m/s
eastwards from the Cape, little northwards, a loss westwards): the speed
about the body's centre can be read off as `speedGround + freeFromRotation`.

**Events** (`t` in seconds since the start): `start`, `liftoff`, `step`
(`id`, `label`, `step` number, `by`: `key` or `itself`), `separate` (the
joint), `jettison` (the part), `action` (an action key), `input` (`what`:
`nav` with `mode` and `on`, `rcs` with `mode`, `warp`, `main`/`retro`/`hover`
with `value`; a ramp is one event from its start to `tEnd`), `engine on`,
`engine out` (`out of propellant` or `shut down`), `cutoff` (the stack's
engines off for 3 s; its `t` is when they went off), `apoapsis` (coasting),
`orbit` (the lowest point at or above the edge of space: for the Earth the
Kármán line, 100 km above the mean radius; for another body with air the
height where its air is as thin as the Earth's at the Kármán line,
5.6e-7 kg/m³; over an airless body 10 km),
`part lost`, `left` (a member no longer docked), `touchdown` or
`splashdown` (`speed`, `vspeed`, `lat`, `lng`), `came down` and
`left behind` (a stage no longer followed), `destroyed` / `broke up`
(`reason`), `max q`, `max load`, `end`.

**Goals** live in `Vessels/<Class>/flights/goals.json` (see
`Src/Orbiter/Creator/FlightGoals.h` for the kinds: `orbit`, `highest`,
`land`, `maxLoad`, `maxQ`, `maxTemp`, `stageLeft`, `attached`, `duration`;
each may have a `label`). They are checked live on the test-flight card and
written with each flight.

### The Flights workbench (design 5, M8) [flights]

The hangar's rail has **Flights** (`Src/Orbiter/Creator/FlightsUI.cpp`, its
model `FlightsModel.h`); coming back from a flight opens it with that flight
shown. The list holds the flights newest first (outcome, duration, goals met,
the stage bars, a star: starred flights are never dropped); one flight is
shown, another may be compared (dashed). The plots share one axis: **event
to event** (the stretch between two events both flights have is drawn over
the same width, each flight's own durations printed on it), over altitude
(the descent folded back past the highest point), over time, downrange,
speed; channels by chips; events as lines (one only one flight has is named
so), goals with a number as dashed levels; the controls strip under them
(the pitch command, the throttle, a tick per key). Beside them: the goals
(add, change, remove: `flights/goals.json`), **Changed on the ship** (the
two flights' `def/` in plain words), **Flown differently** (where the turn
began, pitch at 5/10/20/40 km, seconds of throttle below full, coasting
before a step, height and speed at cut-off, navigation modes, time
acceleration; each shown only past its band; the verdict "Flown alike" or
"Flown differently" naming the largest), the ship and the flying (what the
engines delivered; what gravity, drag and steering took), the pilot's own
spread over flights of the same version, at most three findings (one the
flying could explain says so). **Fly again** (and Ctrl+F in the hangar)
uses the last Fly's start; **Fly on from an event** starts from a restart
point (saying when the ship has changed since and by how much its dry mass
differs); **Put the ship back as in flight N** restores its definition as an
undoable edit.

## What format 1 does not cover yet (plan §4.2, later stages)

- Non-uniform part scale; a joint's position and stiffness (joints are
  rigid; only their strength counts).
- `drag: "auto"` from the part's shape, `rcs: "auto"`.
- Top-level `structure` (class settings: the class's Config/Damage file is
  read) and `hydro`.
- `DOCKINFO`, `IDS` and `ATTACHED` scenario lines are still by index
  (the core reads them across vessels).
- Light position and direction bound to channels
  (`SetPositionRef`/`SetDirectionRef`).
- Automatic aero from shape (`GetAutoAero`, the aero work) as a model type.
- A virtual cockpit (`cockpit.vc`); panels mounted in a 3D cockpit (design 5 M12).
- Logic: panel, VC and MFD callbacks, playback events, and the script's
  functions as methods of the vessel for other scripts (ScriptVessel's
  exports) are not hooks yet.
