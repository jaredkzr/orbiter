# Parts kits (the `.part` file)

A parts kit is three folders of one name: `Parts/<Kit>/` (a `<type>.part`
file per part type, `kit.json`, `rings.json`, `CREDITS.md`, `pictures/`),
`Meshes/Kit/<Kit>/` and `Textures/Kit/<Kit>/`. The stock kit is `Stock`;
its files are written by `Utils/PartKit` (see its README for how a part is
made) and never by hand. The creator's catalogue reads them (design 5,
M2b: `Src/Orbiter/Creator/Kit.h`; see "Parts in a ship" below);
`Utils/PartKit/kitread.py` shows how a part becomes `vessel.def` pieces,
and `Utils/PartKit/pilotdef.py` assembles the pilot ship by the same rules.

## `<type>.part` (JSON)

Type level:

| key | meaning |
|---|---|
| `type`, `title`, `category` | the type's id (the file's name), its name and group in the bin |
| `class` | `small`, `medium` or `hero`: the triangle budget it is held to (5 000, 15 000, 30 000) |
| `looks` | `{id: title}`: the looks every size comes in (absent: one look); the first is the default. The tank: `painted`, `roll` (roll-pattern quarters on the skirts), `insulated` |
| `propellant` | tanks: `choices` and the default `byLook` |
| `surface` | `host` (other parts attach to its surface), `attach` (it attaches to a surface) |
| `family` | engines: the engine family (`kit.json` `families`: Isp, throttle, plume) |
| `makes` | what placing the part adds to a ship (tank, thruster, touchdown point, animation and key, joint, camera) |
| `version` | the kit version the entry was written by |
| `refs` | the public-domain photographs the builder took its proportions from (`title`, `url`) |
| `sizes` | the authored sizes |

A size:

| key | meaning |
|---|---|
| `id`, `title` | the size's id (kept for good once released) and name |
| `diameter`, `length` | round parts [m] |
| `mesh` | `Kit/<Kit>/<name>` (found under `Meshes/`). The kit has no `_lod1` meshes ([m2a]: the 60-part ship's frame time showed the client needs none, 0.05-0.09 ms saved far off); `partkit.py build --lod1` still writes `<name>_lod1.msh` beside it, a quarter of the triangles, for trying it again |
| `picture` | the bin tile in `pictures/` |
| `mass`, `massRule`, `cg`, `inertia` | dry mass [kg] and the rule that gave it; `cg` in the part's frame; `"auto"`: from the hulls |
| `nodes` | `id`, `kind` (`stack`, `side`, `mount`), `pos`, `dir` (out of the part), `up`, `size` [m] |
| `hulls` | convex point sets (the part's frame): collision, water and structure shapes; copied into a ship's `collision.hulls`, so nothing is decomposed at load |
| `volumes` | `tank`, `cabin` [m3], measured from the model |
| `drag`, `structure` | as a definition's part |
| `thrust`, `gimbal` | engines: vacuum thrust [N], gimbal range and rate |
| `thrusters` | points: `id`, `pos` (on the nozzle's exit plane), `dir` (thrust), `group`, `radius` |
| `touchdown`, `touchdownSpec` | points on the feet; `stiffness`, `damping`, `mu`; a wheel also `muLng` (its rolling friction; without it `mu`) |
| `animations` | `id` and `components` as a definition's (`groups` by label, `type`, `ref`, `axis`, `angle`, `range`, `parent`); the mesh is modelled in state 1 |
| `views`, `panels`, `lights`, `dock`, `exhausts` | seat cameras, panel mount rectangles, lamps, a dock, plume origins |
| `separation` | decouplers: the plane, which side it stays with, the push |
| `groups`, `tris`, `sheet` | the mesh's group labels in order, its triangle count, its family sheet (`trisLod1`: the `_lod1`'s, only from `build --lod1`) |
| `perLook` | the keys whose values are given per look (`{look: value}`): `mesh`, `picture` and whatever else differs |
| `hullExempt` | legs and trusses: the hulls need not cover the mesh |

Frames: a stack part's axis is +z with its aft node at the origin (a part
with only a forward node has that at the origin); a surface-mounted part's
mount plane is y = 0, +y away from the host, +z towards the host's nose.

An animation whose piece needs several consecutive turns on a moving
parent chains them (each component the parent of the next, the group named
on the last only): the clients multiply every component that names a
group, each with its parent's motion.

## Structure, aero and ground parts (M2a)

More keys of a size, written by the structure lane's builders:

| key | meaning |
|---|---|
| `animationStates` | `{<animation id>: {"modelled": s, "show": s}}`: the state the mesh is modelled in (absent: 1; a steerable fin: 0.5, neutral) and the state its bin picture shows (absent: 1; the parachute: 0, packed). A ship's animation takes `modelled` as its `initial` |
| `showBounds` | `[lo, hi]`: what a picture frames instead of the mesh's bounds |
| `showGround` | `"y"`: pictures show the part hanging under a hull, its +y down (wheel gear) |
| `airfoil` | fins: `area` [m2], `aspect` (span squared over area, the single fin), `sweepDeg` (leading edge), `chord` (mean), `cp` (the quarter point of the mean chord, in the part's frame; the span is +y, the chord +z) |
| `control` | steerable fins: `area`, `dcl` and its rule, `ref`, `axis` and `hinge` (the spindle), `deflectionDeg`; the animation `steer` turns the groups `blade_*` (0 and 1: full deflection either way) |
| `loadRule` | steerable fins ([aero]): how `structure.loadFactor` was sized. The joint holds the blade's own control load: full deflection plus 10° of incidence (the `dcl` rule's lift slope) at 30 kPa (221 m/s at sea level, a small launcher's max-q), with the structure's lowest spread (0.9); the safety factor comes on top. `fin_steer` s: loadFactor 135 (15.7 kN on 13.6 kg); l: 140 (66.1 kN on 54.4 kg), up from 6, which broke the kit plane's tailplanes at 98 m/s. Aero loads, not weight, size a control fin |
| `chute` | the parachute: `area`, `cd`, `factor` (cd x area: a drag element's factor), `ref` (the lines' confluence), `channel` (`anim:deploy`) |
| `wheel` | wheel gear: `radius`, `width`, `axle`; `touchdownSpec.muLng` is its rolling friction |
| `mounts` | the engine plate: the outer mounts' `circle`, the mount `plane`, `padRadius`, the `spacing` between neighbours |
| `inside` | adapters: the clear radius at both ends and the length a bell may take |
| `separation` | the side decoupler: `plane` (its outer face), `normal`, `staysWith` (`mount`: the host), `push` |
| `reach`, `mechanism` | legs and gear: where the foot or tyre stands, the linkage's numbers |

`makes`: `touchdown` may say `"wheel": true` (no tail-sitter's fallback
set), `"nosewheelSteering": true` (the nose gear) and `"wheelBrake"` [N]
(the main gear); `dragElement: {channel}` with the size's `chute`;
`airfoil`, `surface: {anim, type, delay}` with the size's `airfoil` and
`control`; `step: "deploy"`. An animation component may be `"type":
"scale"` (`ref`, `scale`: the factors reached at the range's end). The
catalogue makes from them ([flights]): an `airfoil` per fin through "From
the parts" (in the fin's frame at its `cp`, lifting when its plane's normal,
+x, is mostly along the ship's y; aspect as a pair, Helmbold's slope); a
steerable fin's `control` as a control surface (`elevator` or `rudder` for
`"type": "auto"`, by the same test) driven by the ship's animation made from
its `steer` (modelled neutral at 0.5); the parachute's `chute` as a drag
element of its `factor` at its `ref`, its channel the ship's animation made
from `deploy`; and from wheel gear the gear's `nosewheelSteering` (any nose
gear) and `wheelBrake` (the main gears' sum), unless the author set them.

**Hollow parts** (`"hollow": true` on the type: the interstage adapters)
share their node with the part that sits inside them (the upper stage's
engine on the upper tank's aft node, the adapter round it): a node holds one
part, or one hollow part and one that is not. Click placement and snapping
offer such a node to the other kind only; the kit key of a hollow part
carries its `inside` clearances, and the checks say when two parts share a
node otherwise, or when the part inside is wider than the adapter clears at
its height or longer than it.

## Tanks and propulsion parts (M2a): further keys

| key | meaning |
|---|---|
| `propellant.default` | type level, a tank type without looks: its kind unless the ship chooses (`tank_sphere`: `hydrogen`; `bottle`: `attitude`; `solid`: `solid`) |
| `makes.tank` on an engine type | the solid booster: the part is tank and engine at once; its `volumes.tank` is the grain, `fill` 1; the thruster burns that store only (`"tank": "own"`) |
| `burn` | the solid booster: the burn time [s] its `thrust` was sized for (the grain's mass x the family's vacuum Isp x g0 / burn); the bin's tile and the part's note show it ([m2a]) |
| `throttle` | type level, `[min, max]`: an engine whose throttle range is not its family's (`engine_h2_land`: `[0.1, 1.0]`). Only this key sets a ship's engine's lowest level ([m2a]); the families' ranges are not applied |
| `fictional` | type level, `true`: the part must be labelled "Fictional" wherever it is shown (`engine_fusion`; its family says so too). The catalogue ([m2a]) adds "(fictional)" to a title that does not say so, and the Build workbench's note on the part says it |
| `makes.rcs` | RCS parts: `thrust` [N] of each jet, `isp` [s], `propellant` (`attitude`), `plume` (`rcs`): `kit.json`'s `attitude`. Their jets are the size's `thrusters` with `group` `rcs` and a `radius`; they state no engine `thrust` |
| `for` | a size without a diameter: what it is made for (`engine_kero_s` size `m`: `engine plate`) |
| node kind `side` | the solid booster: where a side decoupler holds it (on the side away from its cable tunnel) |

Engines: the forward node (kind `stack` with the standard ring, or `mount`
on a machined flange: `engine_kero_s` size `m`, `engine_fusion`) is at the
origin, the nozzle's exit plane at z = -`length`. `kit.json` also carries
`attitude` (the attitude jets' numbers) and the `solid` propellant's
density.

## `rings.json`

The standard joint ring every stack node ends in: `profile` (points `[dr,
dz]` from the skin line at the nominal radius and the joint plane),
`boltHeight`, `material`, and per diameter of the ladder its `sides` and
`bolts`. Shape generators end fitted hulls in the same ring.

## `kit.json`

`kit`, `title`, `author`, `version`, the engine `families` (Isp at sea
level and in vacuum [s], throttle range, plume type, thrust to weight,
propellant) and the `propellants`' bulk densities [kg/m3].

## Parts in a ship (the catalogue, design 5 M2b)

The creator's kit model (`Src/Orbiter/Creator/Kit.h`, `KitModel.cpp`) makes
a ship's definition from kit parts; `Utils/PartKit/pilotdef.py` follows the
same rules for the pilot ship, and `Creator.Kit` requires the two to agree.
The catalogue reads every `Parts/<Kit>/*.part` (a file it cannot read is
left out with a warning), so a new part type needs no code as long as its
file uses the keys below.

**The part.** A kit part is an ordinary `parts` entry carrying a copy of its
size's `mesh` (the look's), `mass`, `cg`, `inertia` (default `"auto"`),
`hulls` (as `collision.hulls`), `nodes` (`id`, `pos`, `dir`, `up`, `size`)
and `drag`, `structure`, plus the editor key `kit`: `type` (`<Kit>/<type>`),
`size`, `version` (the type's), `look`, `sym`, and `edited` (the fields the
author changed: `mass`, `cg`, `inertia`, `drag`, `structure`), and
optionally `propellant` (a tank's kind chosen per ship). Placed on a node
(`attach: {to, node, at}`), the part's node meets the parent's: positions
meet, directions oppose, "up" aligned (then turned by `R`). Placed by itself
(the part in hand), a part goes on a free node of its own node's size; side
nodes (kind `side`: a side decoupler's outer face, a solid booster's flank)
are no rings and meet whatever their sizes ([m2a]). On a surface
(`attach: {to, surface: {pos, normal}}`, in the parent's frame), its mount
node (kind `mount`, else its first) goes there, its direction into the
surface, its "up" along the parent's +z. Positions are rounded to 0.01 mm,
angles to 0.0001 deg, `rot` in (-180, 180].

**Changing a size or look** takes the new entry's values (but the edited
ones), seats the part again by its node or surface, and moves what hangs
from it: a child on a node of it follows that node, any other child keeps
its place on it. **Removing** a part takes what hangs from it (and the
mirror images of all that).

**The elements** (each with `from`: the part, or the parts, that made it;
made again after every change, keeping each element's id, the fields the
author edited (its own `edited` list) and any key the kit does not make):

| from the part file | in the ship |
|---|---|
| `makes.tank` + `volumes.tank` | propellant `volume x makes.tank.fill x density` (kit.json `propellants`; the kind: `kit.propellant`, else `propellant.byLook[look]`, `.default`, `.choices[0]`, `makes.tank.propellant`) in the ship's store of that kind, rounded to 1 kg. The first engine store is `main`, others are named by kind; a `solid` part's case is a store of its own; `attitude` goes to the attitude store |
| `thrusters` (group `rcs`) | attitude jets in the part's frame: `thrust` (else 400 N), Isp 220 s, plume `rcs`, the attitude store `rcs`; each jet's part also carries 10 kg of attitude propellant. They are grouped by torque about the empty ship's centre of gravity: a jet is in a group when it gives at least 35 % of the most any kit jet gives |
| `thrusters` (other) | an engine's thruster in the part's frame: `thrust` (the size's, shared by its nozzles), Isp from the `family` (vacuum; sea level as `ispRef`), the store of the family's propellant, `plume` (`makes.thruster.plume`, else the family's), `gimbal`; `minLevel` the low end of its type's `throttle` ([m2a]: lit, it runs at that at least; the families' ranges are not applied). Main, retro or hover by its direction in the ship (+z, -z, +y) |
| (every thruster) | an exhaust flame: width the nozzle exit's diameter (the thruster's `radius`, else the hull points in its exit plane), length nine of them |
| `makes.animation` + `animations` | one animation per type and animation id for all the parts of that type (their components, ids prefixed by the part's) |
| `makes.action` | one action per id for the whole ship (`label`, `key`, `do` with the ship's animation ids, `event`); an action that moves gear is enabled only off the ground (`!contact`) unless it says otherwise |
| `makes.touchdown` + `touchdown`, `touchdownSpec` | conditional points (`when`) in a set `gear`; fixed points in a set `fixed`. Unless 3 fixed points exist, a fallback set `base` (stiffness 5e6, damping 5e5): a ship with wings (a wing shape on its side, not one of a radial set of three or more: those are a rocket's fins) or with wheels (a part type whose id names wheels or whose `makes.touchdown` says `"wheel": true`) rests level on its belly: the nose, then left and right aft, on the hulls' lowest points along -y ([flights]); any other ship (a crew pod alone too, [m2a]) stands on its tail: three points on the lowest ring (along -z) of the other parts' hulls. A Real or Future stack launch (members in `extra.stack` and a sequence that releases the launch stand or lights engines before anything drops: `tech::StackLaunch`, [r19] task 6.4; a Legacy ship as before) stands on its tail whatever its wings, wheels or spaceplane kind: its `base` set comes first (Orbiter makes a ship landed on its first set) and its gear starts in (`start` 0); the sequence written or taken out in the hangar turns it (the old base is the kit's, not the author's edit). Its root's fallback base is then its tail: the Shuttle-like orbiter, gear up after the tank leaves, rests on the ring at its main engines, not its belly (gear down: its wheels, as before). Shapes' hulls count. A set's first three points are put in Orbiter's order (the ground's side by their turn), whichever way radial copies went round; a nose gear (a point 0.5 m or more ahead of the other two) first, where Orbiter has its nose wheel and the wheel brakes on the other two ([m2a]: with a main wheel first a wheeled ship rolled over as it started to roll) |
| `makes.camera` + `views` | the cockpit camera (the first such part) |
| `makes.lights` + `lights` | its lamps (`kind`, `colour`, `range`, `cone`: umbra 3/4 of it), off at the start |
| `dock` or `docks` | a dock in the part's frame |
| `makes.joint`, `step`, `panel`, `crew` | nothing yet in a single definition (stages: M6; panels: M9) |

The ship's `size` is half the largest extent of its parts' hulls, up to the
next 0.5 m, unless the author set another.

**Save** copies the kit's values into the ship (a part may name only its
`kit.type` and `size`; it is filled in and seated), tags the edited fields
and makes the elements again, so a saved ship flies without `Parts/`. A
shape part may likewise name only its `kit.shape` and `params` (and `inside`,
`nodes`): its generator's mesh, mass, hulls and nodes are filled in and it is
seated ([m2a]). So a ship can be **written by hand** in a few lines per part:
`Tests/Kit/<ship>/hand.def` (a rocket with its stage, a lander, a spaceplane
and the 60-part frame-time ship) are such definitions; `Creator.Kit` requires
Save's copy of each to equal the `vessel.def` beside it, which the scenario
tests fly (`CREATOR_KIT_SHIPS=write` writes them again).
**A newer kit:** a part whose `kit.version` is older than its installed type
is offered the new values when the ship is opened in the hangar ("Take the
newer kit's values"); taken, every field but the edited ones changes.

## Shapes: generated hulls (design 5, M4a)

A hull's form is the author's, so it is generated in code rather than
authored: `Src/Orbiter/ShapeGen.h` (pure; `Tests/Shapes.Gen.cpp`), a tool
`ShapeGenTool` (`gen`, `starters`, `part`) and the kit model's side in
`Src/Orbiter/Creator/KitShapes.cpp`. Five primitives:

| shape | parameters (defaults in brackets) |
|---|---|
| `loft` (fuselage) | `sections`: `[{at, width, height` or `upper`/`lower` (half heights), `exponent` (2 round .. 8 square), `raise`, `flatBottom`, `sharp}]` along +z, or freeform `[{at, raise, points: [{x, y, sharp}], sharp}]` with `mirror` [true] (below: version 2); `aft`, `fwd`: `{end: point / flat / open / ring, fit (a ladder diameter, ring), blunt (0 cone .. 1 ellipse, point)}` [aft ring 3.0, fwd point]; `skin: {finish, tint, belly: {finish, tint, up (0 .. 1: to the chine)}, nose: {from, finish, tint}, bands: [{from, to, finish, tint}]}`; `around` [72], `along` [56] |
| `panel` (wing, tail, fin, canard) | `rootChord`; `panels`: `[{span, tipChord, sweep (leading edge), dihedral, twist}]` (each starts at the last's tip); `thickness` [0.10 of the chord], `family` (`symmetric`, `cambered`, `wedge`, `flat`), `edge` (`blunt`, `sharp`), `controls`: `[{from, to (fractions of the span), chord (fraction)}]`, `inset` [0.15 m: the root sunk into the hull], `skin: {finish, tint, lower: {...}, edge: {finish, tint, chord}}`, `chordPoints` [24] |
| `revolution` | `profile` (`cone`, `ogive`, `parabola`, `spherecap`, `twocone` with `break: [r, z fractions]`, `curve` with `points: [[r, z], ...]`), `diameter` (base), `top` (0: pointed, `tip`: the nose's radius), `length`, `hollow` with `wall`, `fitBase`, `fitTop` [on a ladder diameter: true], `skin` with `bands`, `along` [32] |
| `fairing` | `diameter` (a ladder diameter: it sits on a ring), `cylinder`, `nose`, `profile` (`ogive`, `cone`, `parabola`), `tip`, `petals` (2 or 3), `wall`, `skin` |
| `plate` (plate, box, beam) | `size: [width, thickness, length]` (x, y from 0 up, z), `bevel` (chamfered edges) |

All: `build` (`light` 12, `tiles` 21, `heavy` 35 kg/m2). Finishes are the
kit's eight shared materials (`skin`, `foam`, `stiffened`, `nozzle`,
`metal`, `tiles`, `blanket`, `composite`, as `Kit\Stock\kit_<finish>.dds`),
mapped in world units at 512 texels per metre; tints are the kit looks'
palette (`white`, `black`, `grey`, `silver`, `metal`, `band`, `primer`,
`yellow`, `orange`, `natural`: the material's own colour). Lengths are kept
to 0.1 mm, angles to 0.01 deg; the canonical parameters (every default
filled in) are what a ship stores.

**What comes out**, the same for the same parameters, to the byte:
- the mesh (`.msh`, as `Utils/BlenderMsh` writes them), in groups by zone
  (`skin`, `belly`, `nose`, `bandN`, `wing`, `lower`, `edge`, `ctrlN` (a
  control surface), `caps`, `inside`, `rings`, `ring_bolts`, `bulkhead`);
- an end fitted to a ladder diameter ends in the **standard joint ring**
  (`rings.json`: the same profile, sides and bolt row as an authored part's,
  within 1 mm, tested against the 3.0 m tank's and the 2.0 m decoupler's
  meshes), closed inside by a bulkhead; its node is a `stack` node there;
- convex hulls with no decomposition: a loft or body of revolution is cut
  along its axis into pieces whose rings are within 2 cm of straight lines
  between their ends, a hollow one also into sectors around (its inside
  free), a panel gives one hull per panel and one for its inset, a plate one;
- volume (the outer skin, its open ends closed flat), area (the skin with
  mass), mass (area x the build's areal mass, +25 % frames (+60 % spars and
  ribs on a panel), +5 % fittings; `massRule` says so), CG and inertia (a
  uniform shell; per unit mass, the part's axes);
- nodes: a loft's and a body's ends (`stack`; a flat bulkhead `mount`), a
  panel's root (`mount`: into the host along -x, "up" +z: span along +x,
  chord along z, the leading edge forward), a plate's `base` and `top`
  (`mount`), a fairing's `aft`; a panel's control surfaces (group, hinge
  line, area) and planform (area, span, mean chord, aspect, sweep, the
  quarter chord of the mean chord) for M4b's aerodynamics.

**In a ship.** The bin offers the primitives as the part types of a kit
`Shapes` (category "Shapes"; their starters are its sizes). A shape part is
an ordinary part with `"mesh": "gen/<shape>-<hash>"` (the 8 hex digits of
the canonical parameters and the generators' version) and its mass, cg,
inertia, `collision.hulls` and nodes, and the editor key
`"kit": {"shape": ..., "params": {...}, "sym": ...}`. Its mesh is baked into
the ship's folder (`Vessels/<Class>/gen/`, found beside the definition)
before the hangar spawns the ship and on Save; Save removes the meshes in
`gen/` that no part names. A fairing is made as its petals: one part per
petal sharing one mesh, the first on the node (`kit.petal` 0), the others
on the same parent turned about its axis (`kit.petal` 1, 2), one symmetry
tag; they are removed together and each can be jettisoned on its own. The
kit-part rules (elements, sizes, looks, a newer kit, Save's copy) leave
shapes alone; a shape's hulls count for the fallback `base` touchdown set.
`kit::SetShape` makes a shape again from new parameters (fields in
`kit.edited` kept), seats it and moves what hangs from it (M4b's editing).
`Utils/PartKit/shape_check.py` (ctest `Shapes.Check`) holds every starter
to the validator's mesh checks. It and `part_check.py` (ctest `Kit.PartCheck`)
need **numpy** only (without it the tests are skipped, exit 77); the hulls'
planes are an incremental convex hull and the hulls' distance from the mesh
is worked out only against the triangles in reach, so no scipy is needed.

### Airframe templates (design 19, Task 5.1)

Besides the 17 starters (category "Shapes", one type per primitive), the bin's
**"Airframe"** group offers templates by part: a type of the `Shapes` kit per
part kind whose sizes are the templates (`shapegen::Starters` / `Starter`,
ids `<shape>/<id>`; `kit::ShapeKind` gives a type's primitive, `kit::StarterType`
the type a part's starter came from, for "Start again from"):

| type | part | primitive | templates |
|---|---|---|---|
| `fuselage` | Fuselage | loft | `dg_body`, `orbiter_body`, `slim_tube`, `cargo_body` |
| `nose` | Nose | loft | `dg_nose` (a 1.3 m ring for a dock), `blunt_nose`, `pointed_nose` |
| `canopy` | Canopy | loft | `dg_canopy`, `orbiter_canopy` |
| `nacelle` | Nacelle | loft | `dg_nacelle`, `oms_pod`, `slim_pod` (an open aft end sized to an engine) |
| `wing` | Wing | panel | `dg_delta`, `double_delta`, `straight`, `swept` |
| `tail` | Tail | panel | `fin`, `dg_tipfins`, `vtail` |
| `canard` | Canard | panel | `canard_delta`, `canard_straight` |
| `flap` | Flap | plate | `body_flap` |
| `et` | External tank | revolution | `ext_tank` (with its inside tank: hydrogen, fill 0.9: 735 t, the Shuttle tank's 729 t) |
| `srb` | Solid booster | revolution | `srb` (a solid motor burning 124 s, its nozzle gimballing 8 deg; at Real 504 t and 85.7 t inert, 10.7 MN vacuum: the Shuttle booster's impulse; the bell flare at its aft node) |

Each size carries `part` (its kind) and, for canopies, nacelles, wings, tails,
canards and flaps, `"surface": true` (they go on a hull's surface). Lofts use
freeform sections, 8 points a half (`oms_pod`: a whole outline, its inboard side
flatter); `dg_body` and `orbiter_body` are `liftingBody` with a `cabin`. The DG
and Shuttle templates are traced from the stock meshes (impl19-model LOG, Task 5.1).
Canopies and nacelles take Mirror by default off the centre plane, as wings and
tails do (`kit::MirrorType`); a twin of a loft with a whole outline, made
independent, is made anew mirrored. A body of revolution wider than the ladder's
widest ring (over 2.5 m radius) gets hull points close enough round that its skin
is within 1 cm of them. `shape_check.py` also wants every starter's bin tile
(`Parts/Shapes/pictures/<shape>_<id>.jpg`, `shapetiles.py`).

### Freeform loft sections (design 19; generator version 2)

A loft's sections may instead be **points**: `{at, raise, points: [{x, y,
sharp}], sharp}` (y from the raise). With the loft's `mirror` [true] the
points are the right half, top centre to bottom centre: x is held to 0 or
more (a point dragged across the centre line stays on it) and the first and
last points are put on the centre line. With `"mirror": false` they are the
whole outline, clockwise from top centre (seen from aft). Every section of a
loft has the **same number of points** (3 to 128), and a loft's sections are
all superellipses or all points; a section 1 cm or less across, an outline
that crosses itself (on a section, or anywhere along the skin between two),
sections out of order, different point counts or a mix are refused with a
reason (`Canonical`, `Generate`). A fitted (`ring`) end's section becomes the
kit's circle, its points spaced evenly round it.

- **The outline** (`shapegen::Outline (section, mirror, samples)`): a
  centripetal Catmull-Rom curve through the points (no cusps or loops on a
  span); a `sharp` point is a corner (the neighbour beyond it is moved to
  carry the span on straight), and the skin's normals are split there. Each
  span between two points gets **the same share of the samples**, so every
  ring has the points in the same places and the loft skins point to point.
  The samples round a ring are the loft's `around` rounded up to a multiple
  of the spans (mirrored: 2 (n - 1), else n) and at least a fitted end's
  sides: with the default 72 and 16 points per half, **90** (3 a span). A
  mirrored half's samples are held to x >= 0.
- **Along the spine** each point's x and y and the raise follow the monotone
  spline (no overshoot between sections), as the superellipse values do; a
  point sharp on one section and smooth on the next is part-way sharp between
  them. `LoftSectionAt` gives a points loft's section `{at, raise, points}`
  (a point `sharp` there when more sharp than not), its stations those of the
  skin (a fitted end's at its ring's lip).
- **Ends**: a flat end, an open end's bulkhead and the closing of the volume
  are cut by ear clipping (any simple outline); an open end's wall is turned in
  towards the outline's centroid; a fitted end ends in the kit's joint ring as
  before (its band and hull on the ring's own sides). The skin's ring at the
  lip is put on the kit's circle (each sample out from the spine to the
  fit's radius), so it meets the joint ring however few points the sections
  have; its samples are its own, not the ring's sides, so between them it is
  within the ring's chord sag (under 2 mm). From the next ring on the skin is
  the curve through the points: with few points a half it runs a little
  inside the circle between them (2.6 % of the radius at 4 a half, 12 % at 4
  round a whole outline, under 0.1 mm at 16 a half), closing over the first
  ring's length.
- **Hulls**: the skin is cut into pieces whose rings are within 0.5 mm of
  straight lines between the piece's end rings, and each piece is the convex
  hull of its end rings (each ring's own 2D convex hull, to 0.1 mm, at most 99
  points: the points that sag least left out). Every skin vertex is inside a
  hull within 1 mm; a concave section is padded out to its convex hull (fat
  for collision and floating, as accepted). Volume, area, mass, CG and inertia
  come from the real closed skin.
- `shapegen::SectionToPoints (superSection, perHalf, out)` turns a superellipse
  section into `perHalf` points (`POINTS_PER_HALF`, 16, by default) from top
  centre to bottom centre, spaced evenly by length and turning together on the
  section's unit shape (so two sections of the same exponents give the v1
  skin between them too: within 5 mm, tested); `InsertPoint (loft, after, t)`
  puts a point on every section (on the curve, at t of the span after point
  `after`), `DeletePoint (loft, index)` takes one off every section (not a
  mirrored outline's centre points; 3 at least stay).
- **Versions**: `shapegen::VERSION` is 2. A shape is made as the version its
  parameters need (`VersionOf`: 2 for a loft with points sections, else 1),
  and that version is in its name's hash: parameters without points still
  give the version 1 mesh and name to the byte (the 17 starters' hashes are
  held in `Tests/Shapes.Gen.cpp`), so ships baked before keep their meshes.
  `Generate (..., version)` refuses parameters that need a newer version than
  the one asked for; `Result::version` says which made it.

### Regions inside a shape and a lifting body (design 19)

A loft or a body of revolution may carry, besides its form (each at most once;
written into the canonical parameters only when given, so a shape without them
keeps its bytes and its name, and one with them is named anew while its mesh
stays the same):

| key | meaning | gives (`shapegen::Result`) |
|---|---|---|
| `cabin: {from, to}` | the stations (z, the part's frame) of an inside cabin | `cabin`: (z0, z1) |
| `solid: {from, to, burn, gimbal}` | a solid motor inside between two stations; `burn` [60 s] its burn time (0.5 .. 1000 s); [r19] `gimbal` [deg] its nozzle's gimbal range (0 .. 30, none unless given) | `solid`: {z0, z1, volume}, the volume the envelope's between them (`VolumeBetween`) |
| `liftingBody: true` (loft only) | the loft is a lifting body | `body`: its top-view planform |

**A solid motor in a shape** (design 19, Task 6.1). A part whose shape has a
`solid` region makes, at every tech level, a solid store `<part>_solid`
(propellant = the region's volume x 0.9 x 1750 kg/m3) and a motor
`<part>_main` at its `aft` node, thrusting forward (+z in the part's frame),
fed from that store, in the kit's `solid` family (Isp in vacuum and at sea
level: kit.json's, a Real or Future ship the profile's), thrust = propellant
x Isp / `burn`, plume `solid`, in the main group: the kit's solid booster's
rules (one formula: `calc::SolidPropellant`, `calc::SolidThrust`). On a Real
or Future ship they are calculated numbers (pinned when edited). The stages
take such a part as a Booster (`stages::PartKind`): its steps, its name, and
the check that a booster fixed straight to a tank never leaves. A shape
holds a solid motor or a tank, not both: setting one on a shape with the
other is refused with a reason (`kit::SetShape`, `kit::SetShapeTank`). The
nozzle: the shape's `aft` end node is the motor's nozzle node, where a kit
nozzle part snaps; a plain generated bell is the srb template's own profile,
which ends in a bell flare (Task 5.1). It burns once lit as the kit solid
does (the runtime is the same for both).

Refused with a reason: a region that ends less than 1 cm forward of its
start, one outside the shape (a loft's first to last section, a body's base
to top), a cabin and a solid motor that overlap, a solid motor in a hollow
body. The lifting body's planform is the skin's (its rings' widths along z):
area, span (the widest), mean chord (1/S) int c(x)^2 dx, aspect span^2 / area,
sweep not given (0), lift normal +y, and the centre of pressure at the quarter
chord of the chord at one side's area centroid (as a wing's mean chord), on
the planform's centre line, at the body's mid height there. The numbers the
regions make (propellant, thrust, the cockpit camera, body lift) come from
the later tasks that read them.

## Tech levels (design 19)

A ship's tech level is the editor key `"creator": {"tech": "real"}` (or
`"future"`) in its definition: kept by the reader, ignored by the runtime
(`Src/Orbiter/Creator/Tech.h`: `tech::Of`, `tech::Set`). A ship without it is
**Legacy**: today's rules and numbers, unchanged; every ship made before tech
levels is Legacy, and opening and saving one writes no `creator` key (tested
against goldens of the Kit test ships and DGDef: `Tests/Kit/Golden19/`).

Real and Future take their defaults from `Parts/Stock/tech.json`
(`{"real": {...}, "future": {...}}`; Legacy is not in it):

| key | meaning |
|---|---|
| `areal: {light, tiles, heavy}` | the build classes' areal masses [kg/m2] (Legacy: the shape generator's 12, 21, 35) |
| `families: {<family>: {thrust, ispVac, ispSl, twr}}` | over kit.json's families (`tech::Family`) [N, s, s, thrust/weight] |
| `first: [...]` | the engine families the bin offers first |
| `maxTemp: {light, tiles, heavy}` | the build classes' heat limits [K] |
| `gear: {springPerKg, dampPerKg}` | gear sizing from the ship's mass |
| `cabin: {fittingsPerM3}` | a shape cabin's fittings (crew, avionics, life support) per m3 of its cabin region [kg/m3] (task 5.3) |
| `attitude: {thrust, isp, perJet}` | attitude jets on the level (task 5.3 fix 1): each jet's thrust [N] and Isp [s], and the attitude store a jet brings [kg], over kit.json's `attitude` (400 N, 220 s) and the kit's 10 kg a jet. Future: the DG's 2 500 N at 4 079 s, 37.5 kg a jet (CalibDG's 16 jets: the DG's 600 kg); Real: Atlantis's 7 740 N at 316 s, 10 kg a jet |
| `densities: {<propellant>: kg/m3}` | the level's propellant densities where they differ from kit.json's (task 5.3: Future `fusion` only; Real names none) |

The engine families hold the calibration ships' numbers: Real the stock
Atlantis's (hydrogen: the SSME, 2 170 732 N at Isp 453 s vacuum, 363 s at sea
level; its RCS 7 740 N at 316 s is the level's `attitude`; its OMS, 26 700 N at
316 s, is the kerosene family's Isp, 311 s, with the thrust the author's: the
kit has no ~25-30 kN orbital engine, so CalibShuttle pins it on its
engine_kero_s pair),
Future the stock Delta-glider's (fusion: 160 kN at 40 km/s, 4079 s). The
electric family (the Hall thruster, `engine_hall`: krypton, an `ion` plume)
is no calibration ship's: Real is a flight Hall thruster today (1 N at 1800 s,
20 kW), Future a 200 N one at 3000 s with a thrust to weight of 0.2.
Electrical power is not simulated yet: the part's `power` is for the ship's
sheet. Design
19's Task 5.3 tuned the areal masses, the cabin fittings and the Future fusion
density so that the calibration ships (`Tests/Kit/CalibDG`, `CalibShuttle`,
built by `Tests/Creator.Calib.cpp`; their lift in `Scenario.CalibLift`) land
within 10 % of the stock DG and Atlantis; the other areal masses, the heat
limits and the gear sizing are still a first guess (no calibration measures
them). The file's `note` says the same. Propellant densities are kit.json's
unless the level's `densities` names one (Legacy: always kit.json's). The kit
model reads the families and densities through `tech::` for the ship's level,
so a Legacy ship gets exactly the kit's values.

### Calculated numbers and pins (Real and Future)

On a Real or Future ship some numbers are worked out from the ship
(`Src/Orbiter/Creator/Calc.h`, `calc::Apply`, run at the end of every
Rewire) instead of copied from the kit:

| number | rule |
|---|---|
| an engine's thrust | the profile family's thrust x (the kit thrust of this size / the kit thrust of the family's reference size: of all the family's **main** engine sizes, the one nearest the profile's thrust; hover and retro engines are never it), so sizes keep their ratios. The family is the size entry's (a family per look) else the type's. **A hover or retro engine** (its type's `makes.thruster.group`) takes the profile's `groups.<group>.thrust` instead, scaled by its kit thrust over its own type's size m; only when the profile has no value for its group does it follow the family's rule |
| a solid's thrust | propellant x Isp (vacuum, the profile's) x g0 / the size's burn time |
| an engine's mass | its thrust / (twr x g0): the profile's twr, else kit.json's (a solid has none: its kit mass) |
| a tank's capacity | inside volume x fill x density (kit.json `propellants`), to the kg: the fill is a part type's own, else 0.95; a shape's inside tank keeps its own fill, else its 0.85 default, at every level (so an untouched shape tank holds the same at Legacy, Real and Future); a solid's volume x 0.9 x 1750 (the RCS store is the kit's); [r19] a shape's solid region: volume x the profile's `solid.loadFraction` (0.72: a bored grain; Legacy 0.9) x 1750 |
| a shape's structure mass | the generator's rule with the level's areal mass (its mass x `tech::Areal` / the Legacy areal mass); [r19] a shape holding a solid motor weighs at least its case and nozzle, `solid.caseFraction` (0.17, the Shuttle booster's steel case) x its propellant |
| an engine's gimbal | [r19] the kit's, its range the profile family's `gimbal` when given (Real hydrogen: the SSME's 10.5 deg); a shaped solid motor's: its region's `gimbal` (the srb template's 8 deg) |
| a cabin's fittings | the crew cabin (`calc::CrewCabin`: the first shape with a cabin region, unless a kit part makes the crew's place - a pod has its own) carries `cabin.fittingsPerM3` x its cabin volume, at the cabin's centre (`kit::CabinCentroid`): added to the part's mass and moving its centre of gravity; kept in its kit key's `fittings`, shown in Build as "structure + cabin fittings", pinned when typed (`calc::PinFittings`) |
| landing gear | each point of a set the kit's gear parts made: spring = full ship mass x springPerKg / points, damping = full ship mass x dampPerKg / points |

A number the author changes is **pinned**: tagged edited as any kit value,
kept through every Apply and level switch, and what follows from it follows
it (a pinned thrust gives the engine's mass). "Back to calculated" (the pin
button, `kit::BackToKit`) works it out again. TrackEdits compares a
calculated field with its calculation, so a calculated number is not an edit.
The General inspector's **Tech level** changes the level after asking
("Recalculate every calculated number for Future tech? Pinned numbers stay."):
`calc::SetLevel`, one undo step; back to Legacy the calculated values are the
kit's again. Legacy ships are never touched.

### Lifting bodies and Future tech on a Real ship

- **Body lift.** On a Real or Future ship, a loft flagged `liftingBody`
  gets an airfoil `<part>_lift` (in the part's frame) from its top-view
  planform (`shapegen::Result::body`): area, mean chord, aspect span^2 / area,
  at the planform's centre of pressure, with Helmbold's lift slope at that
  aspect, lifting along the planform's normal as the part is placed (vertical
  for a loft set level, horizontal rolled 90 degrees). It **replaces** the
  loft's slender-body airfoil on that axis: a level lifting body has
  `<part>_lift` and the slender yaw term `<part>_bodyy`, no `<part>_body`. Its numbers (a scale on the lift slope, the stall range,
  no drag of its own below the stall: the ship's cross sections carry it; past the stall the flat plate's normal force,
  `cd90` 1.2 as a panel's, acting at the planform's area centroid (the flat plate's `cpAft`: from the quarter chord back
  to `shapegen::Planform::centroid`, in mean chords; CalibDG's 0.25) - [r19] accfix C: with 0 the body's force vanished
  past its stall; at the quarter chord, ahead of the centre of gravity, it pitched CalibDG up past 35 degrees) are in one place,
  `bodylift` in `Src/Orbiter/Creator/PartsAero.cpp`; Task 5.3 tuned the lift
  slope's scale 1.0 -> 1.5 (`partsaero::BODY_LIFT_SLOPE_SCALE`) against the
  stock DG and Atlantis. A lifting body alone makes the
  ship fly on "From the parts". Legacy ships are unchanged (no such airfoil).
- **A low-aspect wing's lift further aft** (task 5.3). On a Real or Future
  ship a panel's airfoil sits at `partsaero::CpShare` of its mean chord aft of
  the leading edge: a quarter for a pair of aspect 3 and more, half for a
  slender pair (aspect 1 and less), a smoothstep blend between (slender-wing
  theory, R. T. Jones, NACA Report 835; the USAF DATCOM's subsonic
  aerodynamic centre, 4.1.4.2). Legacy ships keep the quarter chord.
- **The pilot's trim** (task 8.2). A lifting panel's control cut makes an
  elevator (half its area), an aileron (half) and an elevator trim: on a Real
  or Future ship the trim is 0.3 of the cut (0.6 of the elevator;
  `partsaero::TrimShare`), on Legacy 0.15. The parts' airfoils have no pitching
  moment of their own, so a stable ship needs elevator in proportion to its
  lift; at 0.15 CalibDG trimmed at 150 m/s at 3 km only with the trim at its
  stop. At 0.3 it trims there at half travel (Scenario.CalibDGFlight).
- **Speeds** (task 8.2; any level, a read-out only). The hangar's figures and
  a part's card in Build show the stall, take-off and landing speeds
  (`partsaero::AirSpeeds`, in `Figures`), at sea level (1.225 kg/m3) from the
  lifting airfoils' own curves (flat plate as the runtime evaluates it; a table
  model's first Mach row):
  - landing: the lift at 10 degrees equals the empty ship's weight;
  - take-off (the rotation speed): the same at the full mass;
  - stall: the curves' peak lift equals the full ship's weight.

  A ship with no lifting airfoil shows "n/a". The gear adds no lift in these
  models. For CalibDG the speeds are 53 / 86 / 59 m/s; the landing speed
  measured in the sim by Scenario.CalibLift is 58.0 m/s.

  [r19] (accfix C) VR is the higher of that and the speed at which the
  elevators, fully up (the trim neutral), raise the nose about the main wheels
  (`partsaero::RotateSpeed`): the ship on its first touchdown set (the side
  view's lower-hull edge under the centre of gravity: nose wheel ahead, main
  wheels behind), the nose strut unloaded and the main struts pressed by the
  weight the air does not hold, sea-level air, the main engines full; upward
  forces turn about the main wheels' contact, forces along the runway about the
  centre of gravity's height (the wheels roll), the main wheels' rolling
  friction (mu_lng) on their load. "never" when the elevators cannot raise
  it. Against the sim (Scenario.SpaceplaneRotate, the stick held back from
  release): the acceptance tester's DG lookalike 128 against 133 m/s (its
  wing alone said 77), CalibDG 86 (wing; its elevators' 81) against 88, the
  stock DG full 155.5 against 159.5.
- **Rotation damping** ([r19] accfix C). Orbiter's airfoils feel no rotation
  (each reads the angle of attack at the centre of gravity), so a ship's
  rotation is damped by its `aero.body.rotDrag` alone (the core's moment:
  dynamic pressure x cs.y x rotDrag x the rate; Vessel.cpp). The stock ships
  set theirs by hand; a ship of parts had the core's 0.01, and at a 30 fps step
  the frame-held aerodynamic moments pumped its pitch and yaw at hypersonic
  speed (the acceptance tester's entries: swings of 35 degrees, a flat spin).
  A Real or Future ship whose definition gives no rotDrag is damped as its
  level's calibration ship is, for its inertia (the runtime: `LevelRotDrag`
  in `Src/Orbiter/GenericVessel.cpp`; a definition's own rotDrag wins; Legacy
  ships keep the core's):

  `rotDrag_k = ref_k x (ref cs.y / cs.y) x (pmi_k x mass) / (ref pmi_k x ref mass)`
  (mass: the empty ship's)

  | level | ref rotDrag (x, y, z) | ref cs.y [m2] | ref PMI (x, y, z) [m2] | ref mass [kg] | from |
  |---|---|---|---|---|---|
  | Future | 0.10, 0.13, 0.04 | 186.9 | 15.5, 22.1, 7.7 | 11 000 | the stock DG: `SetRotDrag`, `SetCrossSections`, `SetPMI`, `EMPTY_MASS` (Src/Vessel/DeltaGlider/DeltaGlider.cpp, .h) |
  | Real | 0.43, 0.43, 0.29 | 389.1 | 78.2, 82.1, 10.7 | 77 564.3 | Atlantis: `SetRotDrag`, `ORBITER_CS`, `SetPMI`, `ORBITER_EMPTY_MASS` (Src/Vessel/Atlantis/Atlantis/Atlantis.cpp, .h) |

  The acceptance tester's DG lookalike gets 0.58, 0.71, 0.19; CalibDG 0.50,
  0.62, 0.17 (Scenario.SpaceplaneEntry: from orbit to the Cape at a 1/30 s
  step).
- **The pilot's eye** (task 5.3). A shape cabin's camera is at the forward
  third of the cabin on the centre line, 60 % up its skin; with a canopy on
  the part over that station (a surface loft, upright) it is raised to 75 %
  of the way from the skin's bottom to the canopy's top (`kit::CockpitEye`);
  where that station falls under the canopy's sloping front (its top there
  more than 0.3 m below its crown, a windscreen hump), the pilot sits under the
  crown instead, 0.7 m below it (task 5.3 fix 1).
- **A tip.** A part whose type or family is fictional (the fusion engine) on
  a Real ship is a tip in the checks list: "<part> is Future tech on a Real
  ship" (`tech::FutureOnReal`; a type is fictional when it says so or its
  family in kit.json does); mixing is allowed.

## Command and utility parts: further keys

| key | where | meaning |
|---|---|---|
| `crew` | cabin, nose (size) | seats |
| `control` | probe (size) | `crew` 0: the part commands the ship without crew; `power` |
| `dock`, `passage` | dock (size) | the dock's `pos`, `dir`, `up` at the mating plane; the tunnel's clear diameter [m] |
| `power` | solar (size) | `area` [m2], `watts` at 1 au facing the sun, the `rule` (not simulated yet) |
| `span`, `stowed`, `reach` | solar, dish (size) | the deployed reach from the mount plane and the stowed envelope [m] |
| `lights` | lights, cabin, nose (size) | lamp points with the definition's light keys |
| `makes.animation.initial` | solar, dish | 0: the part starts stowed |

## Shape editing and "From the parts" aerodynamics (design 5, M4b)

**Editing a shape** (`Src/Orbiter/Creator/ShapeEdit.h`): a shape part opens in
shape editing from its Build inspector (*Edit shape*, or E); *Done shaping*
(Esc) goes back. A fuselage's sections are drawn on the ship, the selected
one with handles (width, height above and below, round to square, its
station, raise); the panel lists them (*+ Section*, *Split here* (the shape
kept: `shapegen::LoftSectionAt`), *Delete*), draws the selected one to scale
with the same handles, and gives the numbers, helpers (same as the one
before, symmetric, smooth, fit a tank inside), the ends (point, flat, open,
*Fit a kit diameter*), the skin's zones, an inside tank and nodes on the
surface. A wing's planform is drawn with handles at the selected panel's tip
(span and sweep, tip chord) and the root's trailing edge. While a handle is
dragged only the outlines follow; on release the shape is made again
(`kit::SetShape`) and the ship respawned, one undo step, for every part of
the shape's symmetry. Guided level: width, height and length until *More
handles*. The Build inspector also starts a shape again from a starter.

A shape's kit key may carry, besides `params`:

| key | meaning |
|---|---|
| `nodes` | `[{id, pos, normal}]` mount nodes placed on its surface (kit parts snap to them) |
| `inside` | `{tank: {from, to, propellant, fill}}`: the hull's volume between two stations x fill x the propellant's density, pooled into the ship's store of that kind |
| `starter` | the starter it was made from (gone once it is edited) |

A wing (`panel`) placed on a left side is made with `"hand": "left"` (built
upside down in its frame, so seated on the left it is the right one's mirror
image, its lift up).

**"From the parts"** (`Src/Orbiter/Creator/PartsAero.h`, decision 2): a ship
with wing or fin shapes flies on airfoils made from where they are, marked
`"generated": "parts"` and made again whenever the kit model rewires the
ship: each panel one airfoil in its part's frame at the quarter chord of its
mean chord (lifting, "vertical", when its lift normal is mostly along y; else
side force), aspect as a pair (`2 span^2 / area`), Helmbold's lift slope;
each fuselage or body of revolution slender-body lift (2 per radian on the
cross-section it gains from its nose, where it gains it), in pitch and yaw;
a panel's control surface cuts are elevators, ailerons (their sense by side)
and elevator trim, or rudders. Nothing is forced stable; ships made from a
mesh keep "From the shape" (forced stable) unchanged.

**The balance check** (in the checks strip, the Aerodynamics inspector and
shape editing): the margin from the centre of gravity back to the neutral
point (the lift-slope-and-area weighted centre of pressure), in metres and
as a share of the wings' mean chord (a finned rocket: its length), in pitch
and yaw; balanced at 5 % or more, marginal from 0, unstable ahead. Orbiter
puts propellant at the centre of gravity, so full and empty tanks give the
same margin. **Balance it for me** (asked for only; one undo step; it says
what it did): a winged ship's main wing slides aft along its hull to a 5 %
margin, then the tail grows (up to 1.6 times), the fin for yaw; a finned
rocket's fins go to the aft end, then grow; otherwise it says what is still
missing.

## Default panels (design 5, M10) [cockpit]

A command part whose type file has `makes.panel: {"panel": "<mount>",
"layout": "<name>"}` brings a default 2D panel. The layout is taken from
the kit's `panels.json` (`{"layouts": {"default": {...}}}`, beside
`kit.json`, which the kit's tooling writes, so the layouts live apart). A
layout is a panel as in `cockpit.panels` (Doc/VesselDef.md), its size in
panel units. The kit model places it on the part's mount rectangle
(`panels[]` of the size entry, by id): its `mmPerUnit` comes from the
rectangle's width. The panel hangs below the view `pilot` and carries
`"from": "<part>"`. The stock default layout uses generic channels only,
which every ship has: the MFDs, the attitude ball, altitude, vertical
speed, delta-v, the orbit, the main engines, the autopilot modes and the
RCS mode. The pod, the lander cabin and the cockpit nose all name it.

## Flush engines: hover grille and retro port (design 19, task 7.1) [r19]

- `hover_grille` and `retro_port` are surface-attach engines (`makes.thruster.group` `hover` and `retro`). Each has two
  looks that are engine **families**: `fusion` (the default; fictional, Future) and `hydrogen` (Real). The family is
  given per look: the size entries carry `family`, `mass` and `massRule` per look (`perLook`), and the catalogue,
  `tech::Family`, `tech::FamilyName`, `tech::Fictional` and Calc read the look's.
- The retro port's `doors` animation (one component, `visor`) starts shut; the action `retro_doors` ("Retro doors",
  key `O`) toggles it. **The port can fire with its visor shut:** the format cannot tie a thruster to an animation
  state.
- On Real and Future ships their thrust is calibrated per group (tech.json `groups`): a size m gives the group's
  thrust, the other size the kit's ratio. Future: hover 110 kN, retro 34 kN (the delta-glider's). Real: retro 26.7 kN
  (the Atlantis OMS); hover 26.7 kN is a **placeholder** (Atlantis has no hover engine). Isp and the engine's mass
  (thrust / (twr x g0)) come from the look's family. Legacy ships keep the kit's thrusts (hover m 137.5 kN, s 45 kN;
  retro m 42.5 kN, s 13.75 kN).

