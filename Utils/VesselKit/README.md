# VesselKit

Hulls of whole ships built by script: geometry from numbers (numpy only, no Blender), textures
painted on the hull itself by rules in ship coordinates, optionally touched up by hand.

| File | What it is |
|---|---|
| `hulllib.py` | geometry: lofts of filleted sections, airfoil wings, lathes, sweeps, thickened skins, cookie-cut openings (`cut`), rims and walls, swatches, the `.msh` writer |
| `atlas.py` | packs the charts of a ship into its atlases and bakes, per texel, the position, normal and chart that texel covers |
| `preview.py`, `overlay.py` | pictures without the game: a software render of a mesh, and its outline over concept art |
| `DeltaGliderV/` | the DeltaGlider V |

Frame: x right, y up, z forward, metres, origin at the centre of mass. A triangle's (b-a)x(c-a)
points out of the part (the game culls back faces).

## DeltaGlider V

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
