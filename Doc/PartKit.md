# Parts kits (the `.part` file)

A parts kit is three folders of one name: `Parts/<Kit>/` (a `<type>.part`
file per part type, `kit.json`, `rings.json`, `CREDITS.md`, `pictures/`),
`Meshes/Kit/<Kit>/` and `Textures/Kit/<Kit>/`. The stock kit is `Stock`;
its files are written by `Utils/PartKit` (see its README for how a part is
made) and never by hand. Nothing in the engine reads part files yet: the
creator's catalogue will (design 5, M2b); `Utils/PartKit/kitread.py` shows
how a part becomes `vessel.def` pieces, and `Utils/PartKit/pilotdef.py`
assembles a whole ship that way.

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
