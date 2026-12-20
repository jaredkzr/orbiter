# VesselKit

Hulls of whole ships built by script: geometry from numbers (numpy only, no Blender), textures
painted on the hull itself by rules in ship coordinates, optionally touched up by hand.

| File | What it is |
|---|---|
| `hulllib.py` | geometry: lofts of filleted sections, airfoil wings, lathes, sweeps, height-field skins over a plan form (`field_skin`, with `smin`/`smax` soft joins), thickened skins, cookie-cut openings (`cut`), rims and walls, swatches, the `.msh` writer |
| `atlas.py` | packs the charts of a ship into its atlases and bakes, per texel, the position, normal and chart that texel covers |
| `preview.py`, `overlay.py` | pictures without the game: a software render of a mesh, and its outline over concept art |
| `DeltaGliderV/` | the DeltaGlider V |

Frame: x right, y up, z forward, metres, origin at the centre of mass. A triangle's (b-a)x(c-a)
points out of the part (the game culls back faces).

## DeltaGlider V

**State (2026-12-19): grey-model checkpoint.** The hull was reshaped into one blended body (concept 6
with concept 3's cockpit). Only the grey model builds until the shape is approved:

```
python3 Utils/VesselKit/DeltaGliderV/build.py --grey --out <build tree>   # Meshes/DeltaGliderV/dgv_grey.msh, hardpoints.json
```

The textured build stops with a message: charts, `paint.py`, `paint/`, `decals.py` and the committed
`Meshes/DeltaGliderV/dgv.msh` and textures still belong to the previous hull and are redone after approval.
What follows about textures describes that pipeline as it was and as it will be again.

The body is two skins over one plan form, `y = top(x, z)` and `y = bottom(x, z)`, meeting on the edge
`x = plan(z)`; `body.py` holds these functions (lens sections under the centreline's profile, windscreen panes, flat aft deck, keel, wing thickness,
engine swellings, joined with soft radii) and reads their numbers from `hull.json` `body`. Doors, the
radiator, the hatch, the wells and the control surfaces are cut out of the skins, so they follow the body.
`fit.json` (front, side, back) and `fit_top.json` (plan) place the outline on the concept sheets for `overlay.py`.

```
python3 Utils/VesselKit/DeltaGliderV/decals.py     # paint/decals.png, decals.json (the markings sheet)
python3 Utils/VesselKit/DeltaGliderV/paint.py      # paint/<atlas>_{mat,tone,height,marks}.png, layout.json
python3 Utils/VesselKit/DeltaGliderV/build.py --out .
```

`build.py` writes `Meshes/DeltaGliderV/dgv.msh`, `Textures/DeltaGliderV/dgv_{hull,wing,detail}{,_norm,_rghn,_metal}.dds`,
`dgv_decal.dds` and `DeltaGliderV/hardpoints.json`. Two builds give the same bytes.
`--pose bay=1,gear=0.5,...` writes a posed copy for pictures (`--name`), `--no-tex` leaves the textures alone,
`--png DIR` also writes the composed colour and normal maps as PNG.

`hull.json` holds every number: sections, openings, hinges (`anims`), thrusters, atlases. The ship is
modelled closed with the gear down; an animation turns its parts from that state by `angle` about
`axis` through `ref` (optional `t`: the part of the animation's 0..1 in which this component moves).
`hardpoints.json` is generated for the vessel module: the animations with their mesh groups, the
thrusters (position and exhaust direction), lights, dock, camera, touchdown points and sensors.

Groups: `<Part>_<atlas>` (`h` hull, `w` wing, `d` detail), `Glass`, `Cabin`, `Decals`. The names are
stable; the module finds groups by label.

### Painting

Each atlas has four painted layers in `paint/`, committed as source:

| Layer | Meaning |
|---|---|
| `_mat.png` | material index per texel (the table in `paint.py`: colour, smoothness, metalness, grain) |
| `_tone.png` | brightness, 128 = unchanged (panel variation, weathering, soot) |
| `_height.png` | 16 bit, 32768 = the skin, 1 um a step (seams, fasteners, ribs, tile gaps) |
| `_marks.png` | RGBA paint over everything (stripes, frames, replaced tiles) |

`paint.py` writes them from rules (frames and stringers, tiles, openings recorded by the builder, stains
behind thrusters). They may be repainted by hand; `paint.py` overwrites them, so hand work that must
survive goes into `paint/<atlas>_hand.png` (RGBA, composited last over the colour, never written by a
script). `paint/layout.json` carries a hash of the atlas layout: when geometry changes move the charts,
the build stops and asks for `paint.py` to be run again (and the hand layer to be checked).

`compose.py` turns the layers into the game's maps: colour (DXT1), normal from the height (ATI2),
smoothness in `_rghn`, metalness in `_metal`. The bay's foil takes its crinkle from ambientCG Foil002
(CC0; recorded in `Utils/PartKit/sources.json`).

The markings are floating patches 4 mm above the skin on their own DXT5 sheet (`decals.py` draws it,
`build.py` places them): on the right side they read along +z, on the left along -z.
