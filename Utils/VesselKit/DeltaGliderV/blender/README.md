# DeltaGlider V hull, modelled in Blender

The DG-V's hull as a Blender model, built by Python scripts (grey model: plain grey materials, no
textures yet). Design reference: `refs/concept.jpg` (concept 6 with the cockpit of concept 3) and the
turnaround drawings `refs/front.png`, `side.png`, `back.png`, `top.png`.

| File | What |
|---|---|
| `dgv.blend` | the model: collection `DGV` (one object per mesh group), `Source` (the body's control cage `HullCage` with its Mirror and Subdivision modifiers), `Refs` (the drawings at the model's scale) |
| `dgv_build.py` | builds the whole scene from the design numbers at its top |
| `dgv_lib.py` | helpers: materials, cutting panels out of the skin, wells, hinges, posing |
| `dgv_export.py` | writes `.msh` files (posed if wanted) and `hinges.json` |
| `dgv_views.py` | pictures from named cameras (`concept` is fitted to the concept picture) |
| `hinges.json` | exported: every hinge (pivot, axis, angle, groups) and the hardpoints (dock, engines, hover, retro, RCS, gear, bay, radiator) |

## Frame

Design numbers are in Orbiter's frame: x right, y up, z forward, metres, origin at the centre of mass.
Blender's frame is x right, y forward, z up: `dgv_lib.B()` swaps y and z, and the exporter swaps them back
(and turns the triangles, since the swap mirrors).

## How the model is made

1. **Body.** `HullCage` is a low-poly cage: 23 stations along the ship, 19 points per half section (crown,
   shoulder, wing root, leading edge, belly, keel). Mirror + Subdivision (level 2) make one smooth body:
   nose, cabin, bay, wing and aft deck. Creases keep the windscreen panes flat, the shoulder line firm and
   the trailing edge square. Cage faces carry the material (skin, heat shield, glass).
2. **Cut parts.** The applied surface is cut with planes along each panel's outline (`cut_patch`), and the
   faces inside become the part: nose petals, bay doors, radiator panels, hatch, side windows, gear doors,
   hover doors, retro covers, RCS ports. So every panel follows the skin. Doors get thickness; the hole gets
   a well (`well`).
3. **Built parts.** Engine fairings and bells (bodies of revolution), fins and rudders (lofts), elevons and
   air brakes (wedges behind the wing's hinge line), landing gear, docking ring.
4. **Hinges.** Each moving object has `dgv_anim`, `dgv_ref`, `dgv_axis`, `dgv_angle` (and `dgv_parent`,
   `dgv_t`, `dgv_close`, `dgv_rest`). `dgv_lib.pose({'bay': 1, ...})` poses the scene.
5. Parts that never move are joined into one group per material.

## Rebuild and export

In Blender's Python console (or through the Blender MCP):

    import sys; sys.path.insert (0, '<repo>/Utils/VesselKit/DeltaGliderV/blender')
    import dgv_build, dgv_export
    dgv_build.build ()                                       # rebuilds the scene and saves dgv.blend
    dgv_export.export_msh ('<out>/dgv.msh')                  # closed, gear down
    dgv_export.export_msh ('<out>/dgv_open.msh', dgv_export.POSES['open'])
    dgv_export.export_json ('<here>/hinges.json', dgv_build.hardpoints ())

Without the GUI: `blender -b dgv.blend -P dgv_export.py -- <out dir>` writes the four posed meshes
(`dgvg_closed`, `_flight`, `_open`, `_all`) from the saved scene.

Two builds write the same bytes. Check a mesh with `python3 Utils/BlenderMsh/msh_check.py <mesh>`.
To change the shape, edit the numbers at the top of `dgv_build.py` (section keys, plan form, part sizes)
and rebuild; edits made by hand in `dgv.blend` are lost on the next build.
