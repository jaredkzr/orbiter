# Base builder M9 art design: corridors, launch mounts, aerostat walkways

Art design for spec section 8 (`docs/superpowers/specs/2026-12-08-base-builder-design.md`).
Everything is procedural, CC0, built in `Utils/BaseKit/blender_kit.py` from `kitlib`
primitives and existing helpers (`module`, `hatch`, `handrail`, `mast`, `lattice`,
`tapered_lattice`, `truss`, `pipe`, `wire`, `proxy_box`, `berm`, `soil`).
Frame: x, y up, z = front; origin on the ground (or deck plane) at the piece centre; metres.
`box (sx, sy, sz, pos)` has its base centred at `pos`; `cylinder (r, h, n, pos, axis)` runs
from `pos` along the axis. Roles: drawn (collides, counts for the footprint), `detail`
(drawn only), `proxy` (collision only).

Facts this design is built on (read from the code):

- Hab (`a_hab`): the only door is the node hatch facing +z at `(0, y+0.1, 12.48)`, 1.6 x 2.2 m
  in a 2.0 x 2.4 m frame; `y` = 0.6 m, Europa (legs) 3.0 m. Porch box 3.0 x 1.6 m, z 11.7..13.3,
  handrails at x = +-1.45. Footprint hi z = 13.4. The node sticks out of the berm on bermed bodies.
- Body styles (`BODIES`): berms (Moon, Mars, Mercury, Callisto, Ceres), insulated (Titan), legs (Europa).
- Aerostat (`a_aerostat`): deck ground at y = 0, radius 75 m; drawn deck tops at y -0.05..-0.14;
  hazard band r 72.5..74.7; edge girder (fascia) at r 74.7, y -1.6..-0.06; ring girder with struts
  at r 68, y -1.6; safety net r 75..80 sloping y -0.6..-1.6; blue edge lights (0.35, 0.55, 1.0) 0.5
  at r 74.2. Envelope under the deck: y = -10.4 at r 75, -12.9 at r 87, falling away outward
  (radius 135 m; rotors at r 149, y -42). The builder's overlap rule uses the aerostat's
  315 x 280 m box, so two deck edges are never closer than about 120-130 m.
- Creator rockets: ring diameters 0.6, 0.9, 1.3, 2.0, 3.0, 4.0, 5.0 m (`Parts/Stock/rings.json`).
  The stock `Vessels/LaunchStand` is 14 x 14 m with its hold point 6.0 m up.
- Pads: `PAD_HALF` 40 m x scale (small 0.6, medium 1.0). Base `MESH` objects accept `SCALE x y z`.
  Ground bases can carry decks too (`Base.cpp` adds `decks` to the planet's elevation manager).
- `msh_check --bounds-json` takes the footprint from drawn groups only (not detail, not proxy).

## 0. Colour and material scheme

| Use | Off-world | Earth |
|---|---|---|
| Pressure shell | `HULL` (Titan: `INSUL`) | - |
| Joints, collars, nodes, sooted steel | `HULL_DARK` | `MOUNT` new: `KitMat ('mount_steel', 'kit_steel', (0.50, 0.51, 0.53))` |
| Structure (trusses, legs, towers) | `STEEL` (bare) | `STEEL_GREY` (tower: `TOWER_STEEL`) |
| Thermal wrap, cryo tanks | `MLI` bands, `GOLD` tanks | `PAINT_WHITE` tanks |
| Walking surfaces | `GRATING`, `DECK_PLATE`, `DECK_PANEL` | `GRATING`, `CONCRETE` |
| Warnings | `HAZARD` | `HAZARD`, `STEEL_RED` hold-downs |
| Flame surfaces | `DEFLECT` new: `KitMat ('deflector', 'kit_steel', (0.26, 0.25, 0.24))` | same |
| Regolith cover | `soil (body)` | - |
| Lamps | `LAMP` fixture + `A.light`: door/flood `WHITE`, obstruction `RED`, deck edge blue `(0.35, 0.55, 1.0)` | same |

No new textures. Light sizes follow the kit: door 1.0, flood 0.8-1.0, obstruction 1.0-1.4, edge 0.5.

---

## 1. Corridor kit

**Look.** ISS-node hardware laid on the ground: a 3.2 m white pressure tube in short lengths,
each end finished with a dark mating collar and a steel bolt flange, so every joint reads as a
berthing ring pair (CBM / PMA analogue). On bermed bodies the tube lies under a lumpy regolith
ridge with sandbag footing and only the collars and node drums show, like the hab's node poking
out of its berm. On Titan it is orange foam on steel saddles; on Europa it stands on splayed legs
at the hab's raised door height. Junctions are small vertical node drums, a little sibling of the
hab node.

### 1.1 Shared interface (all pieces, all bodies)

| Quantity | Value |
|---|---|
| Tube outer radius `R` | 1.6 m |
| Axis height `AX` | hab sill + 1.2 = **1.9 m** (berm and insulated bodies), **4.3 m** (Europa) |
| Tube bottom `Y0 = AX - 1.6` | 0.3 m, Europa 2.7 m |
| Port | a point on the axis at the piece's end plane, with an outward horizontal direction |
| Collar | `cylinder (1.95, 0.75, 24)` from the port plane inward, `HULL_DARK`, role `detail`, both caps |
| Flange | `cylinder (2.05, 0.12, 24)` at the port plane inward, `STEEL`, role `detail` |
| Grid | every port lies 2, 4 or 8 m from its piece's origin on the x or z axis: chains stay on a 4 m lattice |

Two mated ports give a 1.5 m dark band with a 0.24 m steel flange in the middle. The collar
radius 1.95 is chosen to swallow the hab's hatch frame, lamp, porch end and porch rails.

**Footprint trick.** The drawn tube stops 0.75 m short of each port; the last 0.75 m (collar,
flange) is `detail`. So the footprint BOX is inset 0.75 m at every port, snapped neighbours
never overlap boxes (1.5 m apart corridor to corridor, 0.05 m corridor to hab), and the builder's
overlap rule needs no exception. Proxies cover the full length.

### 1.2 Snap points on existing pieces (their own frames)

| Piece | Port position | Direction | Notes |
|---|---|---|---|
| `space_hab_<body>` (all but Europa) | (0, 1.9, 12.70) | +z | just outside the hatch frame and sill |
| `space_hab_europa` | (0, 4.3, 12.70) | +z | |
| `space_dome` (optional) | (0, 1.9, 27.25) | +z | sill 0.3: frame fully inside the collar; not on Europa |
| `space_greenhouse` (optional) | (0, 1.9, 20.15) | +z | sill 1.0: same; not on Europa |

Hab meshes do not change. The corridor collar lands on the porch (it becomes the collar's plinth)
and hides the hatch. The hab's door light stays (it sits just inside the collar; reads as a joint lamp).
A port matches another port when positions coincide and directions are opposite.

### 1.3 Pieces

Mesh `BaseKit\space_corridor_<kind>_<body>`, 7 kinds x 7 bodies = 49 small meshes
(body in moon, mars, mercury, titan, europa, callisto, ceres), category `offworld`,
`GROUP corridor_<kind> <body>` (catalogue.py: seven new prefixes).

| Kind | Name | Ports (position; direction) | Triangles |
|---|---|---|---|
| `s4` | Corridor 4 m | (0, AX, +-2); +-z | ~450 |
| `s8` | Corridor 8 m | (0, AX, +-4); +-z | ~650 |
| `s16` | Corridor 16 m | (0, AX, +-8); +-z | ~1000 |
| `bend` | Corridor bend | (0, AX, -4); -z and (4, AX, 0); +x | ~1500 |
| `tee` | Corridor T | (+-4, AX, 0); +-x and (0, AX, 4); +z | ~1700 |
| `cross` | Corridor cross | (+-4, AX, 0); +-x and (0, AX, +-4); +-z | ~1900 |
| `airlock` | Corridor airlock | (0, AX, -2); -z. Hatch faces +z | ~900 |

Suggested builders: `corridor_tube (A, body, z0, z1)`, `corridor_port (A, pos, dir)`,
`corridor_node (A, body, dirs)`, then `a_corridor (kind, body)`.

**Straight (L = 4, 8, 16; axis along z, ports at z = +-L/2).**

| Part | Primitive | Material / role | Bodies |
|---|---|---|---|
| Tube | `cylinder (1.6, L-1.5, 24, (0, AX, -L/2+0.75), axis='z', caps=(False, False))`, uv cyl | `HULL` (Titan `INSUL`) | all |
| Collar + flange per port | 1.1 | detail | all |
| MLI bands | `cylinder (1.63, 0.6, 24, axis='z')` centred on each 4 m bay (z = -L/2+2+4k) | `MLI` | Europa |
| Portholes | `box (0.1, 0.5, 1.0)` at (+-1.58, AX+0.3, z) on bay boundaries (none on s4) | `GLASS` | Titan, Europa |
| Service run | rod r 0.07 at (0.9, AX+1.40) and tray `box (0.3, 0.06, L-1.5, (-0.8, AX+1.39, 0))` | `STEEL` / `HULL_DARK`, detail | Titan, Europa |
| Saddles | `box (3.0, 0.9, 0.5, (0, 0, z))` at each bay centre | `STEEL` | Titan (berm bodies: none, hidden) |
| Legs | per bay centre: saddle `box (2.6, 0.25, 0.4, (0, 2.55, z))`; rods r 0.16 from (+-2.4, 0, z) to (+-1.1, 2.6, z); pads `cylinder (0.45, 0.12, 10)` | `STEEL` | Europa |
| Regolith ridge | half-ellipse section, half-width 3.1, crest 3.9 m (9 points), swept z = -L/2+0.75 .. L/2-0.75 in rows <= 2 m; the last 1.2 m at each end tapers (section scale 0.5, 0.75, 0.93, 1.0 at 0, 0.3, 0.7, 1.2 m from the end; end closed by a fan); lumps as in `berm` (+-6 %, seeded by body and kind) | `soil (body)` | berm bodies |
| Sandbag footing | `box (0.35, 0.4, L-1.5)` at x = +-3.25 | `soil (body)` | berm bodies |
| Lamp (s16 only) | `box (0.3, 0.1, 0.3)` at (0, AX+1.6, 0); berm: on a 0.3 m post at the crest (0, 3.9, 0) | `LAMP`, detail | all |

The ridge tapering lets a short neck of white tube emerge before each collar: joints stay
visible and serviceable, the way regolith-covered hab concepts leave their ports clear.

- Light: s16 only, `(0, AX+1.9, 0)` (berm: `(0, 4.4, 0)`), `WHITE`, 0.5.
- Proxy: `box (3.2, AX+1.6, L)` at ground; berm bodies `box (5.0, 3.7, L)`; Europa `box (3.2, 3.2, L, (0, 2.7, 0))`.
- BOX (x0 y0 z0 x1 y1 z1): Titan `-1.6 0 -(L/2-0.75) 1.6 3.5 (L/2-0.75)`; berm `-3.43 0 .. 3.43 3.9 ..`; Europa `-2.85 0 .. 2.85 5.9 ..` (same z).

**Node (bend, tee, cross): an 8 x 8 m cell, a vertical drum with a stub per port.**

| Part | Primitive | Material |
|---|---|---|
| Drum | `cylinder (2.6, 4.4, 32, (0, Y0, 0))`, uv cyl about y | `HULL_DARK` (Titan `INSUL`), as the hab node |
| MLI band | `cylinder (2.66, 0.5, 32, (0, Y0+3.5, 0), caps=(False, False))` | `MLI` (not Titan) |
| Roof | `cylinder (2.8, 0.2, 32, (0, Y0+4.4, 0))`; EVA hatch `cylinder (0.6, 0.15, 16)` on it; lamp `box (0.4, 0.12, 0.25)` at its rim | `STEEL`; lamp `LAMP` detail |
| Stub per port | `cylinder (1.6, 0.85, 24)` from 2.4 to 3.25 m out, axis towards the port; then collar + flange 3.25..4.0 | tube material |
| Blank sides | porthole `box (1.2, 0.7, 0.1)` on the drum at 2.6 m out, y = AX+0.9 | `GLASS` |
| Base | plinth `cylinder (2.2, 0.3, 16)` | `STEEL` (Titan, berm bodies) |
| Skirt | `cylinder (3.25, 2.4, 32, r2=2.7, caps=(False, True))`: regolith banked against the drum, lumped +-5 % | `soil (body)` (berm bodies) |
| Legs | 4 rods r 0.2 from (+-2.3, 0, +-2.3) to (+-1.6, 2.7, +-1.6), pads r 0.45 | `STEEL` (Europa) |

- Light: `(0, Y0+4.9, 0)`, `WHITE`, 0.8.
- Proxy: `box (5.2, Y0+4.6, 5.2)` plus per stub `box (3.2, AX+1.6, 1.5)` centred 3.25 m out (Europa: both raised to start at y 2.7).
- BOX: `-3.25 0 -3.25 3.25 (Y0+4.6) 3.25` for all three kinds (4.9 high, Europa 7.3).

**Airlock end cap (port at z = -2, hatch to +z).**

| Part | Primitive | Material |
|---|---|---|
| Tube | `cylinder (1.6, 1.85, 24, (0, AX, -1.25), axis='z')` to z = 0.6 | tube material |
| Collar + flange | at z = -2..-1.25 | detail |
| Bulkhead ring | `cylinder (1.75, 0.35, 24, (0, AX, 0.6), axis='z')` | `STEEL` |
| Hatch | `hatch (A, (0, AX-1.2, 1.0))` (frame, door, hazard sill, lamp, its light) | kit |
| Porch | `box (3.0, AX-1.2, 1.6, (0, 0, 1.9))` + grating `box (3.0, 0.02, 1.6)` on it; handrails x = +-1.45, z 1.1..2.7 | `STEEL`, `GRATING` detail |
| Steps (sill 0.7) | `box (3.0, 0.35, 0.4, (0, 0, 2.9))` | `STEEL` |
| Stair (Europa, sill 3.1) | grating slab `box (1.2, 0.08, 5.4)` from (0, 3.1, 2.7) down to (0, 0, 7.1) (`place` rot_x ~35 deg), two stringer rods r 0.06, `handrail` each side | `GRATING`, `STEEL` detail |
| Cover (berm bodies) | ridge section over z -1.25..0.5 (tapered at -z only) against a retaining plate `box (6.4, 4.0, 0.15, (0, 0, 0.5))` | `soil (body)`, `HULL_DARK` |
| Saddle / legs | one saddle (Titan) or one leg pair (Europa) at z = -0.3 | `STEEL` |

- Light: the hatch's own (`WHITE`, 1.0) at about `(0, AX+1.7, 1.2)`.
- Proxy: `box (3.2, AX+1.6, 3.0, (0, 0, -0.5))`, porch `box (3.0, AX-1.2, 1.6, (0, 0, 1.9))`.
- BOX: Titan `-1.6 0 -1.25 1.6 3.65 3.1`; berm `-3.43 0 -1.25 3.43 4.0 3.1`; Europa `-2.85 0 -1.25 2.85 6.05 7.2`.

---

## 2. Small launch mount

**Look.** A compact commercial pad: a steel launch table over a one-sided flame deflector, the
rocket standing on a grid of hold-down beams across the flame hole, a slim lattice umbilical tower
behind it with two swing arms and white umbilical hoods. Earth: concrete, grey-painted steel,
white tanks, water tower, lightning protection (Rocket Lab LC-1 for the small one; SLC-40 / Antares
Pad 0A for the medium). Off-world: the same mount in bare steel on plate, gold-foil spheres, a blast
shield and radiators; no water, no lightning masts.

Layout rule for all four: origin = rocket axis on the ground; tower at -z with its arms reaching
+z; flame leaves to +z (the piece's front); propellant on -x, services on +x.

| Piece (mesh `BaseKit\...`) | Name | Category | Pad class | Triangles |
|---|---|---|---|---|
| `launch_mount_small` | Launch mount (small) | launch | small (scale 0.6) | ~5k |
| `launch_mount_medium` | Launch mount (medium) | launch | medium (scale 1.0) | ~14k |
| `space_mount_small` | Launch mount (small) | offworld | small | ~4k |
| `space_mount_medium` | Launch mount (medium) | offworld | medium | ~9k |

**Rockets assumed.** Small: diameters 0.6-2.0 m, up to 25 m tall. Medium: core 2.0-5.0 m with
optional 2 m side boosters along +-x, up to about 65 m tall (taller ones just top the tower).

**Spawn pad.** The ship stands on the table top, on the beam grid, at the origin:

| | Small | Medium |
|---|---|---|
| Table top height | 3.0 m | 6.0 m (the stock LaunchStand's hold height) |
| Deck (ground contact) | circle r 2.5 m at (0, 0), h 3.0 | circle r 7.0 m at (0, 0), h 6.0 |
| Hold point (for `StandHold`, if reused) | (0, 3.0, 0) | (0, 6.0, 0) |

The table's top parts (beams, grid) should be role `detail` so the deck alone carries the ship;
legs, deflector and tower keep proxies.

### 2.1 Small mount (Earth numbers; off-world differences in 2.3)

| Part | Primitive (position) | Material | Analogue |
|---|---|---|---|
| Slab | `box (16, 0.3, 21, (0, 0, -2.5))` (z -13..8) | `CONCRETE` | pad apron |
| Table | top y 3.0, 0.6 deep, 5 x 5 m with a 2.6 m square hole: `box (5.0, 0.6, 1.2, (0, 2.4, +-1.9))`, `box (1.2, 0.6, 2.6, (+-1.9, 2.4, 0))` | `MOUNT` | Electron launch mount |
| Legs | 4 x `box (0.5, 2.1, 0.5, (+-2.2, 0.3, +-2.2))`; X-brace rods r 0.06 on the +-x and -z faces | `STEEL_GREY` | |
| Hold-down grid | `box (0.2, 0.25, 2.6, (+-0.45, 2.75, 0))`, `box (2.6, 0.25, 0.2, (0, 2.75, +-0.45))` | `MOUNT` | adjustable launch ring / spider beams |
| Hold-down posts | 4 x `box (0.3, 0.45, 0.3, (+-1.55, 3.0, +-1.55))` | `STEEL_RED` | clamp arms |
| Hole edging | 0.25 m strips at y 3.02 round the hole | `HAZARD`, detail | |
| Deflector | plate `box (2.8, 0.2, 4.31)` from (z -1.2, y 2.0) down to (z 2.8, y 0.4) (rot_x ~22 deg); cheeks `box (0.2, 1.9, 4.0, (+-1.5, 0.3, 0.8))` | `DEFLECT` | steel flame bucket |
| Flame apron | `box (3.4, 0.05, 5.5, (0, 0.3, 5.25))` | `DEFLECT` | scorched apron |
| Ladder | `box (0.6, 2.7, 0.08, (2.55, 0.3, 1.5))` | `GRATING`, detail | |
| Tower | `lattice (A, -1, 1, -6, -4, 0.3, 26, 2.57, TOWER_STEEL, w=0.22, role='drawn')` | `TOWER_STEEL` | fixed umbilical tower |
| Platforms | `box (3.0, 0.15, 3.0, (0, y, -5))` at y 2.85, 9, 15, 21 with `handrail` on three sides; bridge to the table `box (1.2, 0.1, 1.5, (0, 2.9, -3.25))` | `GRATING`, detail | |
| Back ladder | `box (0.6, 25, 0.1, (0, 0.3, -6.15))` | `GRATING`, detail | |
| Umbilical arms | y = 9 and 17: `truss ((0, y+0.4, -4), (0, y+0.4, -1.9), 0.7, 0.7, 0.7, 0.04)`; hood `box (1.0, 1.0, 0.6, (0, y-0.1, -1.6))`; two hoses `wire` from the hood down to the tower 4 m lower, r 0.05 | `TOWER_STEEL` detail; `PAINT_WHITE`; `HULL_DARK` | T-0 umbilicals |
| Tower top | `box (2.6, 0.15, 2.6, (0, 26, -5))`; lightning rod `cylinder (0.12, 7, 8, (0, 26.15, -5), r2=0.04)`; beacon sphere 0.15 | `STEEL_GREY`, `FIBRE`, beacon | |
| LOX tank | `cylinder (1.2, 4.5, 20, (-5, 1.3, -7))` with shallow dome caps, 4 legs r 0.1 | `PAINT_WHITE` | vacuum-jacketed dewar |
| Fuel tank | `cylinder (0.9, 4.0, 16, (-5, 1.5, -4), axis='z')` on two saddles | `STEEL_GREY` | |
| Shelter | `box (2.4, 2.6, 6.0, (5.5, 0.3, -7))`, door `box (0.9, 2.0, 0.05)` on its +z end | `PAINT_WHITE`, `HULL_DARK` | electronics container |
| Lines | `pipe` r 0.08: tanks to the table's -x legs at y 0.6; deluge r 0.12 from the shelter to two 1.2 m risers at the table's +x corners | `STEEL_GREY`, detail | |
| Lightning pole | `cylinder (0.3, 34, 12, (6.5, 0.3, 4), r2=0.1)` + tip `cylinder (0.1, 4, 6, (6.5, 34.3, 4), r2=0.03)` | `STEEL_GREY`, `FIBRE` | LC-1 poles |

- Clearance: arm hoods end at z = -1.3; the largest small rocket's skin is at z = -1.0.
- Lights: `(0, 33.4, -5)` RED 1.2; `(6.5, 38.4, 4)` RED 1.0; floods `(0.9, 15.2, -3.9)` and `(-0.9, 21.2, -3.9)` WHITE 0.8; shelter door `(5.5, 2.7, -3.9)` WHITE 0.6.
- Proxies: legs (4 boxes as drawn), deflector `box (3.2, 1.9, 4.0, (0, 0.3, 0.8))`, tower `box (2.4, 26, 2.4, (0, 0, -5))`, arms `box (1.0, 1.4, 2.8, (0, y-0.3, -2.7))`, tanks and shelter as boxes, pole `box (0.7, 34, 0.7)`.
- BOX: `-7 0 -13 7.5 38.3 8` (off-world: y1 = 29.5).

### 2.2 Medium mount (Earth numbers)

| Part | Primitive (position) | Material | Analogue |
|---|---|---|---|
| Slab | `box (34, 0.4, 30, (0, 0, -6))` (z -21..9) and trench floor `box (11.2, 0.4, 14.5, (0, 0, 16.25))` | `CONCRETE` | |
| Table | top y 6.0, 1.5 deep, 16 (x) x 14 (z), hole 10 x 6: `box (16, 1.5, 4, (0, 4.5, +-5))`, `box (3, 1.5, 6, (+-6.5, 4.5, 0))` | `MOUNT` | SLC-40 launch table / MLP |
| Pedestals | 4 x `box (2.4, 4.1, 2.4, (+-6.8, 0.4, +-5.8))` | `CONCRETE` | MLP mount pedestals |
| Hold-down grid | along z at x = -3.6, -1.25, 1.25, 3.6: `box (0.5, 0.6, 6.0, (x, 5.4, 0))`; along x: `box (10, 0.6, 0.5, (0, 5.4, +-1.25))` | `MOUNT` | hold-down beams |
| Hold-down posts | 4 x `box (0.9, 1.0, 0.9, (+-5.4, 6.0, +-3.4))` | `STEEL_RED` | |
| Tail service masts | 2 x `box (1.6, 4.5, 1.2, (+-6.6, 6.0, -4.6))`, caps `box (1.8, 0.3, 1.4)` | `PAINT_WHITE`, `STEEL_GREY` | TSMs |
| Hole edging | 0.5 m strips at y 6.02 | `HAZARD`, detail | |
| Railings | round the table edge (posts every 2.5 m, as `a_mlp`), open for 3 m at -z | `STEEL_GREY`, detail | |
| Rainbirds | 4 x `pipe` r 0.3 at (+-7.2, 6, +-6.2): 2.5 m up, then 1 m inward | `STEEL_GREY`, detail | deluge nozzles |
| Deflector | plate `box (10, 0.4, 8.41)` from (z -3.0, y 4.3) down to (z 4.5, y 0.5) (rot_x ~27 deg); backing `box (10, 2.2, 4.0, (0, 0.4, -1.0))`; side walls `box (0.6, 4.1, 8.0, (+-5.3, 0.4, 1.0))` | `DEFLECT`, `CONCRETE` | one-sided deflector (SLC-4E) |
| Flame trench | walls `box (0.6, 2.6, 19, (+-5.3, 0.4, 14.0))`; floor `box (10, 0.1, 19, (0, 0.4, 14.0))` | `CONCRETE`, `DEFLECT` | above-grade trench |
| Tower | `lattice (A, -3, 3, -15, -9, 0.4, 66, 6, TOWER_STEEL, w=0.5, role='drawn')` | `TOWER_STEEL` | fixed service structure |
| Platforms | `box (6.6, 0.25, 6.6, (0, y, -12))` at y 5.75, 17, 28, 39, 50, 61 with `handrail` front and sides; bridge to the table `box (3.0, 0.2, 2.2, (0, 5.8, -8.0))` | `GRATING`, detail | |
| Lift shaft | `box (2.6, 68, 2.6, (0, 0.4, -16.5))`, cap `box (2.8, 0.3, 2.8)` | `CLAD`, `STEEL_GREY` | |
| Umbilical arms | y = 28 and 50: `truss ((0, y+1, -9), (0, y+1, -4.2), 1.8, 1.8, 1.5, 0.07)`; walkway `box (2.0, 0.15, 4.8, (0, y, -6.6))`; hood `box (2.6, 2.6, 1.4, (0, y-0.2, -3.5))`; two hoses `wire` r 0.1 from the hood to the tower 8 m lower | `TOWER_STEEL` detail, `GRATING`, `PAINT_WHITE`, `HULL_DARK` | swing arms |
| Access arm | y = 61: `box (2.2, 2.6, 5.6, (0, 61, -6.0))`, window band `box (2.26, 0.7, 4.0, (0, 62.2, -6.0))` | `PAINT_WHITE`, `GLASS` | crew / payload access arm (LC-39A) |
| Tower top | deck `box (7, 0.3, 7, (0, 66, -12))`; lightning mast `cylinder (0.3, 12, 10, (0, 66.3, -12), r2=0.08)` | `STEEL_GREY`, `FIBRE` | FSS mast |
| Lightning masts | 2 x `tapered_lattice (A, +-15, 0, 0.4, 78, 1.8, 0.4, 13, TOWER_STEEL, col=0.3)`; tips `cylinder (0.25, 10, 8, r2=0.08)` to y 88; catenary `wire` between the tips (sag 3 m, r 0.05); footings `box (4.4, 0.6, 4.4)` | `TOWER_STEEL`, `FIBRE` | catenary lightning protection (Pad 0A, SLC-41) |
| Water tower | at (13, -15): `tapered_lattice` y 0.4..18, half-width 2.6 to 1.8, 3 levels; tank `cylinder (3.2, 6.5, 24, (13, 18, -15))`; roof `cylinder (3.2, 1.2, 24, (13, 24.5, -15), r2=0.3)`; main `pipe` r 0.35: (13, 18, -15) down to y 0.9, to (13, 0.9, -5), (8, 0.9, -5), up to (8, 5, -5) | `STEEL_GREY`, `PAINT_WHITE` | sound-suppression water (SLC-40) |
| LOX sphere | `sphere (3.2, (-12.5, 4.6, -14))`, 6 legs r 0.2 to the slab, equator band `cylinder (3.25, 0.3)` | `PAINT_WHITE`, `STEEL_GREY` | |
| Fuel tanks | 2 x `cylinder (1.5, 9, 20, (x, 2.6, -8), axis='z')`, x = -10.5 and -14.2, two saddles each | `STEEL_GREY` | RP-1 tanks |
| Pipe rack | 3 x `pipe` r 0.15 at y 1.0..1.4 from the farm along x = -9 to the -x pedestals; sleepers `box (1.2, 0.5, 0.3)` every 4 m | `STEEL_GREY`, detail | |

- Clearance: hoods and access arm end at z = -2.8 / -3.2; a 5 m core's skin is at z = -2.5 (5.2 m fairing: -2.6). Boosters at x = +-3.5 (r 1) clear the posts (5.4) and service masts (5.8).
- Lights: tower top `(0, 78.5, -12)` RED 1.4; tower corners `(-3.2, 39, -15.2)`, `(3.2, 39, -8.8)`, `(-3.2, 66.4, -15.2)`, `(3.2, 66.4, -8.8)` RED 1.0; floods `(+-2.5, 17.3, -8.7)`, `(+-2.5, 50.3, -8.7)` WHITE 1.0; table corners `(+-8, 7.4, +-7)` WHITE 1.0; masts `(+-15, 40, 0)`, `(+-15, 88.2, 0)` RED 1.2; water tower `(13, 25.9, -15)` RED 1.0.
- Proxies: pedestals, deflector `box (10, 3.0, 7.5, (0, 0.4, 0.75))`, trench walls (drawn boxes serve), tower `box (6.5, 66, 6.5, (0, 0, -12))`, shaft, arms `box (2.6, 3.2, 6, (0, y-0.5, -6))` x3, masts `box (4, 78, 4)`, water tower `box (6.6, 26, 6.6)`, sphere `box (6, 7.8, 6)`, tanks.
- BOX: `-17 0 -21 17 88.3 23.5` (off-world: y1 = 72.5).

### 2.3 Off-world variants (`space_mount_small`, `space_mount_medium`)

Same geometry and coordinates for the table, grid, posts, deflector, tower, platforms and arms. Changes:

| Earth | Off-world |
|---|---|
| `CONCRETE` slab, pedestals, trench walls | `DECK_PLATE` slab 0.15 m thick (other parts keep their heights); pedestals and walls `HULL_DARK` steel plate |
| `MOUNT`, `TOWER_STEEL`, `STEEL_GREY` | `HULL_DARK` table, bare `STEEL` tower and legs |
| `STEEL_RED` hold-down posts | `HAZARD` |
| Lift shaft `CLAD` | `HULL` |
| Lightning rod, pole, masts, catenary | removed; tower top gets a 3 m (small) / 6 m (medium) whip `cylinder (0.06, ...)` and the red beacon: lights `(0, 29.5, -5)` / `(0, 72.5, -12)` |
| Water tower, deluge pipes, rainbirds | removed; in the water tower's place (medium) two radiator panels `box (6, 4, 0.15)` on posts, `RADIATOR` |
| White LOX tank / sphere, grey fuel tanks | `GOLD` spheres on legs: small 2 x r 1.2 at (-5, 1.9, -7) and (-5, 1.9, -4); medium r 3.2 at (-12.5, 4.6, -14) and r 2.4 at (-12.5, 3.4, -5) |
| - | blast shield between tanks and table: small `box (0.25, 3.2, 6.0, (-3.3, 0.15, -5.5))`, medium `box (0.4, 6.0, 12, (-8.6, 0.15, -9))`, `HULL_DARK` with a `HAZARD` top strip |
| Shelter `PAINT_WHITE` (small) | `HULL` with an `MLI` band and a `RADIATOR` roof panel |
| - | cryo lines wrapped: `pipe` r 0.12 in `MLI` |
| - | one `mast (A, (6, 0, 4), 6)` (small) / two at (+-15, 0, 0) h 10 (medium) as flood masts, with their red lights |

---

## 3. Aerostat walkways

**Look.** An offshore-platform bridge link: a long inverted-triangle (delta) steel truss with an
open deck on top, two top chords under the deck edges and one heavy bottom chord, pipes slung
beneath, mesh wind fences along the rails, landing on each aerostat's rim through a braced bearing
frame with an expansion joint. No canopy: in gas-giant winds a roof is sail area, and an open top
lets vessels and the camera use it as deck. Blue edge lights continue the decks' own.

**Why a real bridge and not a gangway.** Deck edges are 120 m or more apart (the envelopes are
135 m in radius), so this is a 120-200 m clear span between two floating bodies. North Sea
platform bridges (100-170 m delta trusses, one end fixed, one sliding) are the analogue.

| Piece (mesh) | Name | Category | Triangles |
|---|---|---|---|
| `BaseKit\space_walkway_span` | Aerostat walkway | floating | ~700 |
| `BaseKit\space_walkway_end` | (not listed; placed with the walkway) | floating / hidden from the list | ~500 |

**Assembly and length.** A walkway joins two decks along the line of their centres. With `D` the
distance between the deck edges: one end piece on each rim (origin on the rim point, +z towards
the other deck, the second turned 180 deg), then `N = max (1, round ((D - 2) / 24))` span meshes
in a row between z = 1 m of each end, each with `SCALE 1 1 k`, `k = (D - 2) / (24 N)`.
For D >= 108 m, k stays within 0.92-1.10, so diagonals barely change angle. Offered range
D = 100-200 m (span to depth 25 at most); refuse beyond 200 m. The pieces also work down to
D = 26 m (N = 1) if the aerostat spacing rule is ever relaxed.

**Strip deck (ground contact).** A rectangle on the deck plane (h = 0) along the walkway axis,
**6.0 m wide**, from 1 m inside one deck circle to 1 m inside the other (length D + 2).
Rails and fences are `detail` (no collision); the truss below gets proxies.

### 3.1 Span (`space_walkway_span`): 24 m, two 12 m bays, origin at its middle on the deck plane, axis z

| Part | Primitive | Material / role | Analogue |
|---|---|---|---|
| Deck | `box (6.0, 0.12, 24, (0, -0.20, 0))` (top y -0.08) | `DECK_PANEL` | composite deck panels |
| Walk strip | `box (2.0, 0.01, 24, (0, -0.08, 0))` | `GRATING`, detail | |
| Edge stripes | `box (0.4, 0.01, 24, (+-2.8, -0.08, 0))` | `HAZARD`, detail | the decks' edge marking |
| Top chords | 2 x `rod_between ((+-3.0, -0.5, -12), (+-3.0, -0.5, 12), 0.22, 8)` | `STEEL` | |
| Bottom chord | `rod_between ((0, -8.0, -12), (0, -8.0, 12), 0.30, 8)` | `STEEL` | |
| Diagonals | Warren, on both inclined faces: nodes on the top chords at z = -12, 0, 12 and on the bottom chord at z = -6, 6; rods r 0.14 (n 6) joining them in a zig-zag (4 per face) | `STEEL` | |
| Verticals | at z = -6, 6: rods r 0.10 from (+-3.0, -0.5) to (0, -8.0) | `STEEL`, detail | |
| Cross beams | `box (6.4, 0.3, 0.2, (0, -0.5, z))` every 3 m | `STEEL` | deck stringers |
| Pipes | 2 x rod r 0.18 (n 8) at (+-1.4, -1.0) full length, `MLI` wrap rings `cylinder (0.2, 0.5)` every 6 m; cable tray `box (0.5, 0.08, 24, (0, -0.75, 0))` | `STEEL`, `MLI`, `HULL_DARK`, detail | platform-to-platform service lines |
| Railings | each side at x = +-2.95: posts r 0.03 every 3 m to y 1.1, rails at y 0.55 and 1.1 | `STEEL`, detail | |
| Wind fence | each side: a double-sided quad x = +-2.97, y 0.05..1.05, full length | `GRATING`, detail | perforated wind screens |
| Edge lamps | `box (0.15, 0.15, 0.15)` at (3.0, 0, -6) and (-3.0, 0, 6) | blue emissive, detail | |

Ends are open (chords uncapped at z = +-12) so spans butt cleanly; the diagonal pattern repeats per span.

- Lights: `(3.0, 0.15, -6)`, `(-3.0, 0.15, 6)` blue `(0.35, 0.55, 1.0)` 0.5; `(0, -8.5, 0)` RED 0.8.
- Proxies: deck `box (6.0, 0.3, 24, (0, -0.38, 0))`; truss `box (2.5, 7.6, 24, (0, -8.3, 0))`.
- BOX: `-3.2 -8.3 -12 3.2 0 12` (rails add 1.1 m as detail).

### 3.2 End fitting (`space_walkway_end`): origin on the deck rim (r = 75), +z outward

| Part | Primitive | Material / role | Analogue |
|---|---|---|---|
| Landing plate | `box (7.0, 0.03, 6.0, (0, -0.05, -3.0))` (z -6..0, over the hazard band) | `DECK_PLATE` | |
| Threshold | `box (7.0, 0.01, 0.6, (0, -0.02, -5.7))` | `HAZARD`, detail | |
| Expansion joint | `box (6.0, 0.14, 1.0, (0, -0.20, 0.5))` with a `box (6.0, 0.01, 0.5, (0, -0.06, 0.5))` finger plate | `DECK_PANEL`, `HULL_DARK` | sliding bridge bearing joint |
| Bearing shoes | 2 x `box (1.0, 0.5, 1.2, (+-3.0, -0.75, 0.2))` on the rim girder | `HULL_DARK` | bridge bearings |
| End frame | at z = 1.0: rods r 0.25 between (-3.0, -0.5), (3.0, -0.5) and (0, -8.0): the truss section closed | `STEEL` | portal frame |
| Chord stubs | top chords r 0.22 and bottom chord r 0.30 from z = 0 to 1.0 | `STEEL` | |
| Knee braces | 2 x `rod_between ((0, -8.0, 1.0), (+-2.5, -1.7, -7.0), 0.30, 8)`: back to the deck's ring girder at r 68, where its struts go down to the envelope | `STEEL` | load path into the deck frame |
| Hanger posts | 2 x `rod_between ((+-3.0, -0.5, 1.0), (+-2.5, -1.7, -7.0), 0.18, 6)` | `STEEL`, detail | |
| Gate posts | 2 x `box (0.5, 1.4, 0.5, (+-3.3, 0, -0.5))` with a blue beacon `sphere (0.2)` on top | `HAZARD`, blue emissive; detail | as the pad berm's opening posts |
| Rail returns | `handrail` from (+-2.95, 0, 1.0) to (+-3.4, 0, -6.0); fence quad along each | `STEEL`, `GRATING`, detail | |

The bridge passes through the aerostat's safety net (r 75-80); the end frame at z = 1 and the
chords sit just inside it and read as the net's opening. The bottom chord (y -8.0) clears the
envelope (y -10.4 at the rim, lower beyond) by more than 2 m.

- Lights: gate posts `(+-3.3, 1.75, -0.5)` blue 1.0; `(0, 0.15, -5.7)` WHITE 0.6.
- Proxies: `box (7.0, 0.3, 7.0, (0, -0.35, -2.5))`; `box (2.5, 7.6, 1.5, (0, -8.3, 0.5))`.
- BOX: `-3.55 -8.3 -7 3.55 0 1`.

---

## 4. Assumptions and open questions

1. **Inset corridor footprints.** Collars are `detail`, so each BOX stops 0.75 m short of its ports
   and snapped pieces never overlap. If the builder would rather allow snapped partners to overlap,
   make the collars drawn and widen the boxes; nothing else changes.
2. **Hab meshes untouched.** The collar hides the hatch, porch end and rails. Roughly 1 m of porch
   rail stays visible beside the node. The hab's door light keeps shining at the joint.
3. **Europa height.** A Europa corridor (axis 4.3 m) only mates with Europa habs; dome and
   greenhouse ports are offered on the other bodies only. Dome/greenhouse ports are my addition
   (the spec names hab doors only): drop them if not wanted.
4. **One door per hab.** Habs have a single port, so a hab is always a chain end; layouts branch
   through T and cross nodes. Extra hab doors would be a mesh change (not proposed).
5. **49 corridor meshes** (7 kinds x 7 bodies), as habs/ISRU/berms are done. The five berm bodies
   differ only by soil tint and lump seed.
6. **Mount pad height.** The ship stands on the table (3.0 / 6.0 m) through a round deck on a
   ground base. The code path exists (`Base.cpp` adds decks for non-floating bases) but is unused
   on the ground so far. If it proves awkward, fall back to a ground-level pad: drop the table to a
   0.6 m ring, replace the deflector with a flat `DEFLECT` blast plate, and keep everything else.
   Also open: how the mount registers as a pad without drawing a landing-pad marking under it, and
   whether a spawned Creator rocket is held (`StandHold`) at the hold point given above.
7. **Exhaust through the flame hole.** The deck is solid to the ground-splash effect, so flames
   splash at table height and spread to all sides rather than down the deflector. Accepted for now.
8. **Rocket sizes** are from the stock ring diameters; "small" = up to 2.0 m and 25 m tall,
   "medium" = up to a 5 m core with 2 m boosters on +-x and about 65 m tall. Arm heights are fixed
   (small 9 / 17 m, medium 28 / 50 / 61 m) and do not follow the rocket.
9. **Mount names.** Earth pieces are `launch_mount_*` (category `launch`, needs the `LAUNCH` set in
   catalogue.py), off-world `space_mount_*`. One off-world mesh serves every body (no soil parts).
10. **Walkway length.** Limit 200 m and the 24 m span stretched by `SCALE 1 1 k` (0.92-1.10) are my
    choices. Texture tiling along the deck stretches by the same factor (not noticeable on panels
    and grating). If per-object scale is unwelcome, bake spans at 22, 24 and 26 m instead.
11. **Walkway as one object.** I assume one walkway record (two deck ends) that the engine expands
    into end and span meshes, lights and a strip deck; `space_walkway_end` then needs no catalogue
    row of its own. The strip-deck text format (`BEGIN_DECKS`) is the engineer's call; the art only
    needs width 6.0 m, h 0, and 1 m overlap into each round deck.
12. **Vessels on the walkway.** 6 m is a service-vehicle and foot bridge; a Delta-glider's gear fits
    but its wings overhang the (non-colliding) rails. Widening to 10 m is a two-number change
    (deck and top-chord x) if taxiing between aerostats should be supported.
13. **Safety net.** The aerostat mesh is not changed; the truss simply passes through the net.
14. Nothing here was rendered; triangle counts are estimates from the primitive counts.
