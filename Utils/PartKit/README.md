# The stock parts kit's tools

How a part of the stock kit (`Parts/Stock`, `Meshes/Kit/Stock`,
`Textures/Kit/Stock`) is made: Blender driven by committed Python builders,
CC0 materials, nothing painted by hand, the same bytes from the same
scripts. Design: `out/vessel-format/design5/DESIGN.md`, section 2.3.

| File | Does |
|---|---|
| `kitdefs.py` | what the tools share: the diameter ladder and side counts, the standard joint ring, the shared materials, the decal sheet's layout, budgets, engine families |
| `mattex.py` | the eight shared materials and the decal sheet (DDS with maps), and the plain surfaces the family sheets are baked from (PNG, work folder) |
| `partlib.py` | the builder library (inside Blender): shapes, materials, the scene conventions, baking, the exporter |
| `parts/<type>.py` | one builder per part type: every size and look |
| `blender_build.py` | what Blender runs for one part type |
| `partkit.py` | the driver: `fetch`, `textures`, `build <type or all> [--blend DIR]`, `verify` |
| `kitread.py` | reads part files; makes `vessel.def` pieces from a part (as the editor's catalogue will) |
| `part_check.py` | the validator (no Blender; runs in ctest as `Kit.PartCheck`) |
| `partshow.py` | review pictures and bin tiles, rendered in the game |
| `pilotdef.py` | writes the pilot ship's definition (`Tests/Kit/KitPilot/vessel.def`) from the part files |
| `sources.json` | the CC0 downloads: URL, licence, SHA-256 |

```
python3 -m venv out/assetvenv && out/assetvenv/bin/pip install quicktex numpy pillow scipy
out/assetvenv/bin/python Utils/PartKit/partkit.py fetch       # CC0 scans -> out/partkit-src (checksums verified)
out/assetvenv/bin/python Utils/PartKit/partkit.py textures    # shared materials, decals -> Textures/Kit/Stock
out/assetvenv/bin/python Utils/PartKit/partkit.py build all   # meshes, part files, family sheets, rings.json, kit.json
python3 Utils/PartKit/part_check.py all
out/assetvenv/bin/python Utils/PartKit/partkit.py verify      # two full builds give the same bytes
out/assetvenv/bin/python Utils/PartKit/partshow.py part tank_30x06_p --views hangar,close
```

Blender 5.3 (`/snap/bin/blender`), run with `-t 8`. Work files go to
`out/partkit-work` (not committed); `.blend` files are build products
(`--blend DIR` keeps them for inspection).

## Frames

A part's frame is Orbiter's: left-handed, x right, y up, z forward, metres.

- **Stack part:** its axis is +z, its aft node at the origin.
- **Surface-mounted part:** the mount plane is y = 0, +y away from the
  host, +z towards the host's nose; the mount node is at the origin with
  `dir` (0, -1, 0). A base plate's skirt reaches 3 cm below the plane.

The Blender scene holds the same model with y and z exchanged (Orbiter
(x, y, z) = Blender (x, z, y)), as `Utils/BlenderMsh` does. Builders give
part-frame coordinates; `partlib` converts.

## Scene conventions

What the exporter reads (`partlib.export_collection`, `write_mesh`). A part
modelled by hand to these conventions goes through the same exporter and
validator.

| In the scene | Named | Becomes |
|---|---|---|
| A collection per size and look | free; property `orb_mesh` (the mesh name), `orb_class` (`small`, `medium`, `hero`) | one `.msh` and one size entry |
| Drawn mesh objects in it | free; `orb_label` is the group's label, `orb_index` orders the groups, `orb_lod` false drops it from `_lod1` (written only by `build --lod1`), `orb_flag` 0x100 marks thin detail the hulls need not cover | mesh groups: objects with the same material and label are merged |
| Their material | properties `orb_mat_name`, `orb_mat_diffuse`, `orb_mat_ambient`, `orb_mat_specular`, `orb_mat_power`, `orb_mat_emissive`, `orb_tex` (`Kit\Stock\<name>.dds`) | the `.msh` material and texture; a diffuse alpha below 0.999 blends (decals, glass) |
| An object with `orb_groups` (a JSON list of labels) and a face attribute `label` | (the baked atlas object) | one group per label |
| Child collection `high...` | | detailed twins, baked into the family sheet, not exported |
| Child collection `hulls...` | mesh objects | `hulls`: each object's vertices, a convex point set |
| Mesh `volume.tank`, `volume.cabin` | closed | `volumes` [m3] |
| Empty `node.<id>.<kind>` | kind `stack`, `side`, `mount`; local z along `dir` (out of the part), local y `up`; property `size` | `nodes` |
| Empty `thr.<id>` | local z along the exhaust, at the nozzle's exit plane; property `group` | `thrusters` (`dir` is the thrust direction) |
| Empty `td.<id>` | on the foot's sole | `touchdown` |
| Empties `dock`, `light.<id>`, `view.<id>`, `exhaust.<id>`, `panel.<id>` | local z the direction | the part file's `dock`, `lights`, `views`, `exhausts`, `panels` |
| Empty `anim.<animation>.<component>` | at the pivot, local z the axis; properties `groups` (JSON list of labels), `angle` [deg] or `shift`, `range`, `parent` | `animations` (the definition's components: `ref`, `axis`, `angle`) |

Differences from the design's table, on purpose: animations are pivot
empties with properties (no Blender actions); the numbers come from the
builder's `build ()` return value (for a hand-made scene, a text block or
the part file edited afterwards), not a `DATA` block in the scene. A
builder makes one scene per size and look, not one per type.

## A builder

`parts/<type>.py` gives `TYPE` (the part file's type-level fields: `type`,
`title`, `category`, `class`, `looks`, `makes`, ...), `REFS` (public-domain
photographs it took proportions and details from: title, URL; linked, never
copied), `sizes ()` (a list of `{id, title, ...}`) and `build (part, size,
look)`, which makes the scene through `part` and returns the size's numbers
(`mass` and its rule, `cg`, `inertia`, `drag`, `structure`, for engines
`thrust`, `family`, ...). `parts/tank.py` is the pattern for a big skin,
`parts/engine_kero_l.py` for a baked hero part, `parts/leg.py` for a
mechanism.

**Shapes** (`partlib`): `lathe (profile, n, tiles=...)`, `tube`, `rod`,
`box`, `prism`, `sphere`, `torus`, `ring_of`, `bolt`, `bolts_on_circle`,
`joint_ring`, `along`, `move`, `rot`, `join`. They return bmeshes in the
part frame, with outward normals by the right-hand rule on the numbers.
`lathe`: a profile given with z increasing has its outside away from the
axis; reverse it (or `flip`) for an inner wall.

**Materials:**
- `shared ('kit_skin', tint)`: a tiling material in world units (512 texels
  per metre). `lathe (..., tiles=tiles_about (R))` maps it about a round
  part, `uv_box` by the faces' directions. For big skins: tanks, adapters,
  bells.
- `zone ('base_metal', tint, wear=..., dirt=..., grad=...)`: a surface of a
  baked part. All `zone` pieces of a part are joined, laid out on the
  part's family sheet and baked from their detailed twins (`bake (part,
  sheet, size, work)`): the twins are the pieces with their edges rounded
  (`bevel=`), plus bake-only detail (`part.add_high`: bolt heads, ribs,
  weld beads). Baked: colour, normals,
  roughness, metalness, ambient occlusion. `partkit.py` composes the
  sheet's maps (`<sheet>.dds`, `_norm`, `_rghn`, `_metal`).
- `plain (name, colour, alpha)`: untextured (glass).
- `DECAL` with `decal_cyl`, `decal_flat`, `decal_patch`: marks from the
  decal sheet on quads lifted 3 mm off the skin.

**Factory clean** (binding for the whole kit, the user's M1 review): every
part looks new. `kitdefs.FACTORY_CLEAN` makes `partlib` ignore every
zone's `dirt` and `wear`; builders add no soot, stain, scorch or frost
decals, no charred or patchy tints, no chipped paint. Engines and thruster
nozzles carry heat tint only. Richness comes from construction (seams,
tapes, fasteners, brackets, lines, blankets, labels), material contrast
(paint, bare metal, foil, cloth, glass), bevels and baked occlusion
(`kitdefs.BAKED_AO`).

**Looks:** a type's `looks` are whole variants of every size, one mesh
each (`tank`: `painted`, the plain white default; `roll`, the same with
black and white roll-pattern quarters on its skirts; `insulated`, sprayed
foam). A marking scheme is a look of its own, never part of the default.

**Animations** (`part.pivot`): the mesh is modelled in state 1. The game
multiplies every component that names a group, each with its parent's
motion: a piece that needs several consecutive turns while riding on a
parent chains them (each the parent of the next) and names its group on
the last one only (`parts/leg.py`). Open shells: wind the faces by hand;
`recalc_face_normals` does not pick the same side of an open shell every
run, which breaks the same-bytes rule.

A `.msh` vertex has one texture coordinate, so a surface is either tiled
(shared material) or unique (family sheet), never both.

**Rules** (the validator holds them): every stack node ends in
`joint_ring`; round parts have `kitdefs.sides (diameter)` sides; hulls are
convex and cover the drawn mesh within 3 cm without standing 5 cm proud
(`part.hull_exempt` for legs and trusses; `detail=True` pieces are not
counted); a group stays under 65 000 vertices; triangle budgets by class;
a thruster point lies on its nozzle's exit plane, a touchdown point on the
foot; no moving piece passes through a fixed one (each animation at nine
states from 0 to 1: every moving group's vertices against the solid of
every group the animation leaves alone, 1 cm inset); every texture is DDS with its maps; every source is in
`Parts/Stock/CREDITS.md`.

## Textures

- Shared materials, 1024 px for 2 m: `kit_skin`, `kit_foam`,
  `kit_stiffened`, `kit_nozzle`, `kit_metal`, `kit_tiles`, `kit_blanket`,
  `kit_composite`. u runs around a round part, v along it (stringers and
  tubes run along v).
- Family sheets, baked: 2048 px for engines and pods, 1024 px otherwise.
  A 2048 sheet's smoothness and metalness maps are written at 1024
  (`kitdefs.SHEET_MAP_SIZE`): 9.6 MB a sheet, not 14.
- `kit_decals` (2048 x 1024, DXT5): `kitdefs.DECALS`.
- Formats: colour DXT1 (DXT5 with alpha), `_rghn` (smoothness) and `_metal`
  DXT1 read from green, `_norm` ATI2 with x along +u and y along +v. The
  Vulkan client loads the maps only beside a DDS colour texture.

## Structure, aero and ground parts (M2a, the structure lane)

Builders: `adapter`, `nosecone`, `engine_plate`, `decoupler_side`, `fin`,
`fin_steer`, `parachute`, `gear_nose`, `gear_main`, and the size `m` of
`leg`. `structlib.py` holds what the round structure parts share (skins on
a body whose radius changes along its axis: `stringer_cone`, `band`,
`door`, `port`, `raceway`), every shape wound by hand.

- **Scale components.** `part.pivot (..., scale=(sx, sy, sz))`: the groups
  grow about `ref` from 1 at the range's start to the factors at its end
  (the game: `1 + (S - 1) x progress`, relative to the modelled state). A
  piece that must vanish at the modelled state (the parachute's cover) is
  modelled shrunk and given the inverse factor; keep such factors near 50
  (a `.msh` has five decimals) and give the piece an untextured material
  (no texel density holds on it).
- **`animationStates`** in a size's data: `{'<animation>': {'modelled':
  0.5, 'show': 0.5}}`. `modelled` is the state the mesh is modelled in (1
  when absent; a control surface is modelled neutral, at 0.5: the validator
  poses from it); `show` is the state the bin picture and `partshow` use
  (1 when absent; the parachute shows packed, 0).
- **`showBounds`**: what the pictures frame instead of the mesh's bounds
  (the parachute's canister, not its canopy).
- **`showGround`**: `'y'`: the pictures show the part hanging under a hull,
  its +y down (wheel gear).
- **Wheels.** A wheel's touchdown point lies on its tyre (the validator
  holds it to the mesh), so a gear has one wheel on its centre line; its
  `touchdownSpec` states `muLng` (rolling) beside `mu` (sideways), and
  `makes.touchdown` says `"wheel": true`.
- **Stowed against the hull.** What stands ahead of a forward-retracting
  strut ends up between strut and hull: torque links and lamps go behind.
- `PARTKIT_THREADS` caps the bake's render threads (see "Faster loops");
  `partshow.py --out` must be an absolute path.

## Tanks and propulsion parts (M2a, the propulsion lane)

`proplib.py` is what the propulsion builders share: the engines' table
(`ENGINES`: thrust, length, exit radius, gimbal; `engine_mass`), the family
sheets' regions (`SHEETS`, `bake`), a bell's contour (`Bell`), the large
engine's construction helpers (`flange`, `bellows`, `bead`, `ring_band`,
`line`, `hull_path`, `hull_rev`, `hull_cyl`, `place`) and fittings on a
round skin (`skin_plate`, `raceway`, `dome_profile`, `orient_out`).

- **Tanks** (`parts/tank.py`): 3.0, 2.0 and 1.3 m, each in 1, 2 and 4
  diameters and the three looks. One builder: `SIZES` gives each diameter
  its skirt, dome, the scale of its fittings and its wall mass; at 3.0 m
  the scale is 1 and the meshes are the approved ones, byte for byte.
- **Shared-material parts** (no sheet): `tank_sphere` (a sphere in a cage
  between two 1.3 m rings), `bottle` (attitude propellant or krypton,
  surface mounted), `solid` (the solid booster: its case is its own tank; its
  `volumes.tank` is the grain).
- **One sheet for the small engines.** `engine_kero_s`, `engine_h2_vac`,
  `engine_h2_land` and `engine_fusion` each bake into a quarter of the
  2048 sheet `eng_small` (`proplib.bake (part, key)`: `pl.bake` with the
  part's `region`); `rcs_block` and `rcs_jet` share the 1024 sheet `rcs`.
  `engine_hall` (the Hall-effect thruster, family `electric`: krypton,
  an `ion` plume, 1 N today; built from concept art, see
  `.claude/skills/concept-to-part`) has its own 1024 sheet `electric`.
  Big smooth skins (bells, extensions, shells) are shared tiling
  materials. A tube wall narrower than a tile's worth of texels is mapped
  with half a tile about it (`tiles=0.5`: 64 whole tubes, no seam).
- **Two sizes, one bake** (`engine_kero_s`): `13` hangs the engine under a
  1.3 m thrust frame, `m` leaves it bare on its mounting flange (a `mount`
  node, for an engine plate's pads). The engine's zones are the same
  pieces in the same order in both, so both get the same atlas and write
  the same texels; what differs (the frame) is built from shared tiling
  materials only and added after the bake.
- **Engines' frames:** the forward node at the origin, the engine below,
  the exit plane at z = -length. Labels keep what gimbals (`engine*`,
  `bell*`) apart from what stays with the stage (`frame*`); no gimbal
  animation is exported (as the approved large engine).
- **Builds beside other agents:** `partkit.py --threads N` (or
  `PARTKIT_THREADS`), `PARTKIT_LOCK=<file>` (the Blender runs wait on it);
  a one-type build writes only the sheets that type's meshes are on.
  `PROP_FAST` (6 samples) and `PROP_NOBAKE` are for looks while
  modelling, never for what is committed.
- **`partkit.py verify`** allows one exception to "the same bytes": a
  baked sheet's normal map (`*_norm.dds`) may differ by one 8-bit step per
  texel between the two builds (Cycles' normal bake differs by a few float
  ulps from run to run). The maps given to the encoder are compared
  (`work/sheets/<name>_norm.png`); the line `WITHIN TOLERANCE <file>: N
  texels differ` says how many. Against the committed tree the encoded
  files' first level is decoded and compared.

## Review

`partshow.py part <mesh> --views hangar,close,...` stands the part on the
Cape's pad in daylight and renders it in the game (offscreen, under the
Orbiter lock; all views in one run). `partshow.py tiles` renders the bin's
256 x 256 pictures (`Parts/Stock/pictures`). A part counts as done when the
user has approved its sheet beside photographs of the same kind of
hardware (design 5, 2.3.7).

## Command and utility parts (M2a)

Builders: `parts/cabin.py` (lander cabin), `parts/nose.py` (cockpit nose
section), `parts/probe.py` (probe core ring, 1.3 and 2.0 m), `parts/dock.py`
(docking port, on the 0.9 m ring), `parts/solar.py` (solar panel),
`parts/dish.py` (dish antenna), `parts/lights.py` (spotlight, strobe
beacon, position lamp).

- **The pod's helpers are shared by import.** `cabin.py` and `nose.py`
  `import pod` for the developed-cone tools (`Surf`, `Patch`, `region`,
  `loft`, `band`, `plate`, `slab`, `decal`) and its finish. A helper module
  cannot live in `parts/`: every file there is a part type.
- **Sheets.** `cabin` and `nose` are 2048 sheets (crewed parts); `dock` is
  1024; `utility` (1024) is shared by the solar panel, the dish and the
  three lamps, each mesh baked into its own square `region` of it
  (`partlib.bake (..., region=...)`; `partkit.py` joins the bakes by their
  masks). The probe core uses shared materials only.
- **Texels shared between repeated pieces** (`solar.py`): one cell module
  and one panel body are baked; the other modules and panels are copies of
  the baked atlas's faces (same UVs), made after the bake, each an object
  with its own `orb_groups` label so that it moves with its panel.
- **Deployables** start stowed (`makes.animation.initial` 0) and are
  modelled deployed (state 1). The solar panel is an accordion: the yoke
  turns 90 degrees, each panel 180 degrees about a hinge line on alternate
  faces, each component the child of the one before. The dish's boom turns
  up 90 degrees while the dish counter-turns on its elevation shaft.
- `PARTKIT_THREADS` (environment) sets Blender's and the bakes' thread
  count (default: see "Faster loops").
- `partshow.py` needs an absolute `--out`.

## Faster loops

- **Threads.** Without `--threads` or `PARTKIT_THREADS`, a build uses all
  cores but two when no Orbiter run holds `out/perf-review/.orbiter.lock`
  as it starts, else 8. The bytes are the same at any thread count.
- **GPU previews.** `partkit.py build <type> --device gpu` (or
  `PARTKIT_DEVICE=gpu`) bakes on the GPU (HIP). A GPU bake is not the
  CPU's bytes, so it never writes the tree: it goes to
  `out/partkit-preview` with its own work folder, seeded once from the CPU
  work folder so shared sheets come out whole. Copy what you want to look at
  into a build folder, never into the source tree. Each GPU Blender run
  takes the Orbiter lock itself (the GPU is shared with the Vulkan tests).
  It skips that if a parent process already holds the lock, so wrapping it
  in `flock` doesn't deadlock, but it does hold the lock for the whole run.
  Leave the wrapper off.
- **Verify at hand-back only.** `verify` (two full builds, hours) runs once,
  before a lane hands back or lands. While iterating, build the one type
  and run `part_check.py` on it. What is committed is always the CPU's
  build, and `verify` always uses the CPU.

## Flush engines (design 19, task 7.1)

Builders: `parts/hover_grille.py` (a single round, slightly recessed exit in a thin ring: the game draws a hover plume
as one round plume as wide as the thruster's radius, so the exit has that radius) and `parts/retro_port.py` (a low round
blister blended into the skin, one visor hinged on its crown, modelled open).

- **One sheet, `flush`** (2048): a quarter per part and look (`hover_grille.REGIONS`, `hover_grille.bake`): no edit
  to proplib's table.
- **Size s is size m scaled after the bake** (`SCALE`): the same zones in the same order give the same atlas and
  texels; the scale is applied to the drawn meshes once the bake is done, and the empties and hulls are given in
  scaled numbers. Only zones (no shared tiling material: its texel density would change).
- **Thin shells** (the visor, 8 mm): wind every face to an explicit direction (`recalc_face_normals` turned a closed
  shell inward), and bake with a small cage (extrusion 4 mm, ray 7 to 8 mm), or the bake reads the opposite face.
- **Nothing at the mount plane:** a recess's floor stays 6 mm above y = 0, or it z-fights with the host's skin.

