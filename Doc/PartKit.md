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
| `mesh` | `Kit/<Kit>/<name>` (found under `Meshes/`); a `_lod1` mesh lies beside it |
| `picture` | the bin tile in `pictures/` |
| `mass`, `massRule`, `cg`, `inertia` | dry mass [kg] and the rule that gave it; `cg` in the part's frame; `"auto"`: from the hulls |
| `nodes` | `id`, `kind` (`stack`, `side`, `mount`), `pos`, `dir` (out of the part), `up`, `size` [m] |
| `hulls` | convex point sets (the part's frame): collision, water and structure shapes; copied into a ship's `collision.hulls`, so nothing is decomposed at load |
| `volumes` | `tank`, `cabin` [m3], measured from the model |
| `drag`, `structure` | as a definition's part |
| `thrust`, `gimbal` | engines: vacuum thrust [N], gimbal range and rate |
| `thrusters` | points: `id`, `pos` (on the nozzle's exit plane), `dir` (thrust), `group`, `radius` |
| `touchdown`, `touchdownSpec` | points on the feet; `stiffness`, `damping`, `mu` |
| `animations` | `id` and `components` as a definition's (`groups` by label, `type`, `ref`, `axis`, `angle`, `range`, `parent`); the mesh is modelled in state 1 |
| `views`, `panels`, `lights`, `dock`, `exhausts` | seat cameras, panel mount rectangles, lamps, a dock, plume origins |
| `separation` | decouplers: the plane, which side it stays with, the push |
| `groups`, `tris`, `trisLod1`, `sheet` | the mesh's group labels in order, triangle counts, its family sheet |
| `perLook` | the keys whose values are given per look (`{look: value}`): `mesh`, `picture` and whatever else differs |
| `hullExempt` | legs and trusses: the hulls need not cover the mesh |

Frames: a stack part's axis is +z with its aft node at the origin (a part
with only a forward node has that at the origin); a surface-mounted part's
mount plane is y = 0, +y away from the host, +z towards the host's nose.

An animation whose piece needs several consecutive turns on a moving
parent chains them (each component the parent of the next, the group named
on the last only): the clients multiply every component that names a
group, each with its parent's motion.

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
meet, directions oppose, "up" aligned (then turned by `R`). On a surface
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
| `thrusters` (other) | an engine's thruster in the part's frame: `thrust` (the size's, shared by its nozzles), Isp from the `family` (vacuum; sea level as `ispRef`), the store of the family's propellant, `plume` (`makes.thruster.plume`, else the family's), `gimbal`. Main, retro or hover by its direction in the ship (+z, -z, +y) |
| (every thruster) | an exhaust flame: width the nozzle exit's diameter (the thruster's `radius`, else the hull points in its exit plane), length nine of them |
| `makes.animation` + `animations` | one animation per type and animation id for all the parts of that type (their components, ids prefixed by the part's) |
| `makes.action` | one action per id for the whole ship (`label`, `key`, `do` with the ship's animation ids, `event`); an action that moves gear is enabled only off the ground (`!contact`) unless it says otherwise |
| `makes.touchdown` + `touchdown`, `touchdownSpec` | conditional points (`when`) in a set `gear`; fixed points in a set `fixed`. Unless 3 fixed points exist, a fallback set `base`: three points on the lowest ring (along -z) of the other parts' hulls (stiffness 5e6, damping 5e5); only for a ship that stands on its tail (longest along z, and no part type whose id names wheels or whose `makes.touchdown` says `"wheel": true`). A set's first three points are put in Orbiter's order (the ground's side by their turn), whichever way radial copies went round |
| `makes.camera` + `views` | the cockpit camera (the first such part) |
| `makes.lights` + `lights` | its lamps (`kind`, `colour`, `range`, `cone`: umbra 3/4 of it), off at the start |
| `dock` or `docks` | a dock in the part's frame |
| `makes.joint`, `step`, `panel`, `crew` | nothing yet in a single definition (stages: M6; panels: M9) |

The ship's `size` is half the largest extent of its parts' hulls, up to the
next 0.5 m, unless the author set another.

**Save** copies the kit's values into the ship (a part may name only its
`kit.type` and `size`; it is filled in and seated), tags the edited fields
and makes the elements again, so a saved ship flies without `Parts/`.
**A newer kit:** a part whose `kit.version` is older than its installed type
is offered the new values when the ship is opened in the hangar ("Take the
newer kit's values"); taken, every field but the edited ones changes.
