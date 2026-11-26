# Vessel definition format (format 1)

A vessel class can be defined by one data file instead of a module and a
class cfg: `Vessels/<Class>/vessel.def`, with the class's meshes (and later
textures, sounds and an optional `logic.lua`) beside it. When the file
exists, Orbiter builds the vessel itself (a *generic vessel*, no DLL); the
file wins over `Config/Vessels/<Class>.cfg`, which may then be absent.

The reader is `Src/Orbiter/VesselDef.{h,cpp}` (parse, validate, write),
the runtime `Src/Orbiter/GenericVessel.{h,cpp}`, the exporter
`Src/Orbiter/VesselDefExport.cpp` (`VESSEL::ExportDefinition`, Lua
`v:export_def(path)`). Unit tests: `Tests/VesselDef.Format.cpp`.

## Conventions

- **JSON.** Comments (`//`, `/* */`) are accepted on read and dropped on
  write. The writer is canonical: keys in the order of this document,
  unknown keys after the known ones (sorted), arrays of a few numbers on one
  line, two-space indent. Fields equal to their default are not written.
- **Unknown keys are kept.** Any key the reader does not know, at any level,
  is stored with its object and written back unchanged. The validator
  reports it (a warning, or an info for the sections reserved for later
  stages: `structure`, `hydro`, `actions`, `logic`, `collision`,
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
  the origin" holds without `ShiftCG`. (Exceptions: animation `ref`s are in
  the mesh frame of their part, see Animations.)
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
| `cockpit` | Cockpit | | camera |

### meta

`title`, `description`, `author`, `thumbnail` (strings), `tags` ([string]),
`focusable` (bool, default true: the vessel can take the input focus).

### Part

```json
{ "id": "core", "mesh": "ShuttlePB", "pos": [0, 0, 0], "mass": 500,
  "cg": [0, 0, 0], "inertia": [2.28, 2.31, 0.79] }
```

| key | type | default | meaning |
|---|---|---|---|
| `id` | string | required | |
| `parent` | string | "" | parent part id; exactly one part has none (the root) |
| `mesh` | string | "" | mesh file without `.msh`; looked up beside the def first (`Vessels/<Class>/<mesh>.msh`), then in `Meshes/` |
| `pos` | [x,y,z] | [0,0,0] | the mesh's offset |
| `visibility` | string | external | flags joined by `+`: `external`, `cockpit`, `always` (both), `vc`, `extpass`, or `never`; e.g. `external+vc+extpass` |
| `mass` | number | 0 | dry mass [kg] |
| `cg` | [x,y,z] | `pos` | the part's centre of gravity |
| `inertia` | [x,y,z] | point mass | principal moments of inertia **per unit mass** about the part's CG [m²] (Orbiter's PMI convention) |

The vessel's empty mass is the sum of the parts' masses. Its CG is their
mass-weighted mean, and its PMI the parts' moments moved to that CG by the
parallel-axis theorem, divided by the empty mass. Orbiter's inertia is
diagonal: products of inertia the layout makes are dropped (the validator
says when they are large). A part with no mesh is a mass only (ballast,
equipment); a part with mass 0 is a mesh only (a cockpit or VC mesh).

Format 1 parts are rigidly fixed to each other; `parent` records the tree
the structure and editor will use (stage 5).

### Tank

`id`, `capacity` [kg] (required), `efficiency` (1), `initial` fill fraction
at creation (1). A scenario's `TANK` / `PRPLEVEL` lines override `initial`.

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
| `tank` | string | "" | tank id; without one the thruster gives no thrust |
| `exhausts` | [Exhaust] | | legacy exhaust flames |
| `streams` | [Stream] | | particle streams that follow the thruster's level |

Exhaust: `length`, `width` [m] (required); `pos` (default the thruster's,
following it); `dir` (the *outflow* direction, default minus the thrust
direction); `offset` (longitudinal offset [m]); `modulate` (0..1 random
flicker); `texture` (an exhaust texture name; default the standard one).

Stream: `pos` (default the thruster's), `dir`, `spec`:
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
  between the knots). A Lua vessel's airfoil functions are not sampled
  (they run in the vessel's interpreter): `{"type": "callback",
  "captured": false}`, which keeps the geometry and creates no airfoil.
- **Control surface**: `type` `elevator`, `rudder`, `aileron`, `flap`,
  `elevatortrim`, `ruddertrim`; `area` [m²]; `dcl` (lift coefficient
  change at full deflection); `ref`; `axis` `auto`, `+x`, `-x`, `+y`, `-y`
  (rotation axis and sense); `delay` [s] from neutral to full; `anim` the
  animation id it drives.
- **Drag element**: an extra drag `factor` at `ref`, scaled by a value in
  0..1. `channel` names what drives it (stage 2, e.g. `anim:gear`); until
  channels exist the fixed `value` (default 0) is used.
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
- `callback` (exporter only: not captured) and `lua` (`{"type": "lua",
  "fn": "vlift"}`, stage 3) create no airfoil in this build.

### Gear

```json
"gear": { "sets": [ { "id": "skids", "points": [
            {"pos": [0, -1.5, 2], "stiffness": 2e4, "damping": 1e3, "mu": 1.6, "muLng": 1}, ... ] } ],
          "wheelBrake": 2e5, "nosewheelSteering": true }
```

A touchdown set is at least three points (the first three not in a line,
they define the vessel's ground plane); `stiffness` [N/m], `damping`
[N s/m], `mu` (lateral friction), `muLng` (longitudinal friction of the
first three points, the "wheels"). Format 1 uses the first set. A set's
`when` (a channel expression, stage 2) chooses the set in use, e.g. gear
up or down. Without a set Orbiter's three default points apply.
`wheelBrake`: maximum brake force [N]; `nosewheelSteering`.

### Dock

`id`, `pos`, `dir` (approach direction, out of the port), `rot` (the
port's "up", perpendicular to `dir`), `ids` (true: an instrument docking
system transmitter), `idsChannel` (0..639).

### Attachment

`id`; `toParent` (true: this vessel's point by which it hangs from a
parent; false: a point where a child hangs); `pos`, `dir`, `rot` (as a
dock); `tag` (Orbiter's attachment id string, at most 7 characters, which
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

`type` `beacon`, `point` or `spot`; `on` (lit at creation). Beacon:
`shape` (`compact`, `diffuse`, `star`), `colour`, `size` [m], `falloff`,
strobe `period`, `duration`, `tofs` [s] (period 0: steady). Point and
spot: `range` [m], `attenuation` (constant, linear, quadratic), colours,
`intensity` (0..1), `visibility` (`external`, `cockpit`, `always`); spot:
`dir`, `umbra` and `penumbra` (full cone angles, degrees).

### Animation

```json
{ "id": "elevator", "initial": 0.5, "components": [
    { "id": "elev_l", "part": "core", "groups": [2], "type": "rotate",
      "ref": [-1.3, -0.725, -1.5], "axis": [-0.9619, -0.2735, 0], "angle": -30,
      "range": [0, 1], "parent": null } ] }
```

`initial`: the state the mesh is modelled in. A component moves `groups`
(mesh group indices) of its `part`'s mesh: `rotate` (`ref`, `axis`,
`angle` in degrees), `translate` (`shift`) or `scale` (`ref`, `scale`),
over the animation states `range` [from, to]. `ref` and `shift` are in the
part's mesh frame. `parent` names another component (by its `id`) whose
motion this one follows. Format 1 creates the animations (control
surfaces drive theirs); animation state, actions and keys are stage 2.
Mesh groups by *label* (the `.msh` LABEL names) instead of index are
planned.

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
`SetThrusterSound`, `AddThrusterLight`, `SetThrusterGimbal`.)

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

**`gimbal`** (null or `{range, rate, anim}`): the thrust direction turns
up to `range` degrees from `dir`, at up to `rate` deg/s (30; 0: at once),
to give the rotation the attitude controls ask for: the rotation groups'
levels (autopilots, keys on a vessel with attitude thrusters) and, on the
vessel in focus, the manual controls. A thruster at the CG turns nothing.
`anim` names the animation to turn with it; animations have no state yet,
so it is kept and not driven.

**Top-level `sound`**: the keys of `Config/Sound/<class>.cfg`
(`engine_level`, `engine_pitch`, `rumble`, `whine`, `crackle`, `rcs_level`,
`rcs_pitch`, `air_level`, `contact_level`: factors 0..10),
`animations` (`{ "<animation id>": "motor"|"door"|"gear" | {"kind", "level"} }`:
a motor's sound while it moves), and `voice`, an XRSound cfg (beside the
definition, else in `XRSound/`) read in place of `XRSound/XRSound-<class>.cfg`
(callouts, animation sounds, engine files).

```json
"sound": { "engine_level": 1.2, "rumble": 1.5, "animations": {"gear": "gear"},
           "voice": "XRSound-Kestrel.cfg" }
```

The exporter writes these keys for any vessel: `"auto"` when nothing is
declared, the resolved values where a `Config/VK/Plumes` or `Config/Sound`
file applies (e.g. Atlantis's main engines: `"plume": {"scale": 1.15}`),
thruster lights on their thrusters, and the class's XRSound cfg as `voice`.

### Cockpit

`camera`: `pos` (the cockpit camera's position), `dir` (its default view
direction). Format 1 uses the generic glass cockpit.

## Scenario state of a def vessel

A def vessel writes Orbiter's standard lines (STATUS, POS, ...,
DOCKINFO, IDS, ...) except the index-addressed tank and thruster lines,
and adds id-addressed lines and the definition's hash:

```
  DEFHASH 9f3a01c4be2d77e0
  TANK main 0.85
  THRUST main 0.5
```

`DEFHASH` is the hash of the canonical definition (64-bit FNV-1a). On
load, a different hash (the class changed since the save) is logged and
the state is applied by id: an id no longer in the definition is skipped
with a warning. The old index lines (`PRPLEVEL 0:0.85`, `THLEVEL 0:0.5`)
are still read.

## What format 1 does not cover yet (plan §4.2, later stages)

- Parts beyond rigid meshes with offsets: `transform.rot`/`scale`, `nodes`,
  `mirrorOf`, per-part `structure`, `collision`, `drag` (stages 5, C6, C7).
- `inertia: "auto"`, `collision: "auto"`, `drag: "auto"`, `rcs: "auto"`.
- Channels and the expression grammar; `gear.sets[].when`, drag element
  `channel`, light `intensity` bound to a channel (stage 2, C3).
- `actions` (keys, events, toggles), animation state and save (stage 2, C4).
- Airfoil `lua` models (stage 3); automatic aero from shape (`GetAutoAero`, the aero work) as a model type.
- A gimbal's `anim` (needs animation state, the behaviour lane).
- `structure`, `hydro` (stage 5 and later).
- `cockpit.mfds`, `panel2d`, `vc` (stage 6), `logic` and Lua hooks
  (stage 3).
