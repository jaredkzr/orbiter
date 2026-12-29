# The International Space Station

The mesh, textures and settings of the class `ProjectAlpha_ISS`, made by these scripts (no modelling
program): dimensions and layout from public figures of the station, looks from photographs; no pixel of
a photograph is used. National flags only, no agency logos.

    python3 Utils/VesselKit/ISS/paint.py --src <zips> --work <png dir>      (textures: 2 min; needs numpy, scipy, pillow, quicktex)
    python3 Utils/VesselKit/ISS/build.py [--npz iss.npz]                    (mesh, Config/GC, Config/Damage: 5 s)
    blender -b --factory-startup -P Utils/VesselKit/ISS/render.py -- iss.npz <png dir> <out dir> [view ..]    (a look at it without the game)

- `geo.py`: frames and shapes (lathe, box, tube, beam, blanket, handrail ..), collected by part and material
- `cells.py`: the layout of the trim sheet `st_trim`
- `paint.py`: the sheets; the zips are CC0 scans from ambientCG (named in `Utils/PartKit/mattex.py`)
- `build.py`: the station

Keep: the five docking ports (`PORTS`, `Config/ProjectAlpha_ISS.cfg`; scenarios and recorded flights dock
there) and the solar wings inside the boxes of `Config/Damage/ProjectAlpha_ISS.cfg`. The mesh groups are
one a part and material; collisions use the convex groups `hull_*` (flag 0x200), one shape each.
