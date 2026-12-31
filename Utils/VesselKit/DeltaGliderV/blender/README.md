# DeltaGlider V hull, modelled in Blender

The DG-V's hull as a Blender model, built and painted by Python scripts. Design reference: `refs/concept.jpg` (concept 6 with the cockpit of concept 3) and the
turnaround drawings `refs/front.png`, `side.png`, `back.png`, `top.png`.

| File | What |
|---|---|
| `dgv.blend` | the model: collection `DGV` (one object per mesh group), `Source` (the body's control cage `HullCage` with its Mirror and Subdivision modifiers), `Refs` (the drawings at the model's scale) |
| `dgv_build.py` | builds the whole scene from the design numbers at its top |
| `dgv_lib.py` | helpers: materials, cutting panels out of the skin, wells, hinges and slides, posing, fillets |
| `dgv_struct.py` | the break parts (joints, masses) and the structure inside the skin: frames, keels, spars, ribs, tanks, cabin shell, reactors |
| `dgv_kit.py` | mesh builder for machinery (turned parts, pipes, strips, plates, hinge arms), its palette of finishes, and the linkages: `jack` and `brace` follow a moving part through its whole travel |
| `dgv_mech.py` | the machinery itself: landing gear, wells, door hinges and jacks, bay, radiators, docking port, engines, lamps, instruments. All of it is flagged 0x100 except the legs, tyres, bells and throats |
| `dgv_lock.py` | the airlock's chamber and its two sliding doors (`dgvp_lock.msh`, exported by `dgv_panel.py` with the cockpit's pages) |
| `dgv_nosevessel.py` | the shape of the airlock in the nose, shared by the hull (shell, wheel well, docking well) and its inside |
| `dgv_nose.py` | that inside: chamber, inner hatch, suit lockers, the lowered deck before it (`dgvp_nose.msh`, exported by `dgv_panel.py`) |
| `dgv_cabin.py` | the cabin's lining (moulded panels, stuffed panels, headliner, window rings, rails), the glare shield's cover, and how seats, airlock and nose are upholstered, screwed and labelled (`Hero`, switched on only while `dgv_panel.py` builds those pages) |
| `dgv_cabin_kit.py` | what they are made of: panels bent onto a surface with a rolled or bevelled rim, extrusions, webbing, fasteners, placards; every face carries its place on the material |
| `dgv_cabin_uv.py` | unwraps the two cabin atlases (`dgvp_hard`, `dgvp_soft`; equal parts share a place) and bakes their contact shadow |
| `dgv_cabin_paint.py` | outside Blender: paints the two atlases by material: `dgv_cabin_paint.py <work dir> <Textures dir> [hard,soft,detail]`, after `dgv_panel.py` |
| `dgv_cabin_view.py` | pictures of the cabin from fixed cameras, with the exported meshes and painted textures |
| `dgv_bells.py` | what is on the engine bells (hoops, coolant pipes, gimbal jacks) and in the thruster ports (lip, liner, injector face, bolts) |
| `dgv_mech_uv.py` | texture coordinates for all the machinery (one 4096² atlas, `dgvb_mech`) and its bake: place, normal, distance to the nearest edge, finish and occlusion of each texel |
| `dgv_mech_paint.py` | outside Blender: paints `dgvb_mech` by finish (enamel, primer, machined, chrome, hose, tyre ...; `LOOK`), with edge wear, grease at the pins and rounded-edge normals |
| `dgv_detail_tex.py` | outside Blender: the close-up tiles of the three atlases (`_detail`, `_detnorm`): blanket weave, tile grain, paint tooth |
| `dgv_mech_tex.py` | outside Blender: the instruments (`dgvb_console`) and the bells' throats (`dgvb_throat`, which needs the painted low atlas: run it after `dgv_paint.py`) as DDS files |
| `dgv_clear.py` | steps every animation and lists the parts that cross: `blender -b dgv.blend -P dgv_clear.py [-- anim ...]` |
| `dgv_export.py` | writes `.msh` files (posed if wanted), `hinges.json` and the damage configuration `Config/Damage/DeltaGliderV.cfg`; colours the parts map |
| `dgv_views.py` | pictures from named cameras (`concept` is fitted to the concept picture) |
| `dgv_tex.py` | texture coordinates for the painted groups (two 4096² atlases), and the bake of each texel's place on the ship |
| `dgv_paint.py` | outside Blender: paints the atlases by rules in ship coordinates and writes the DDS files (colour, `_rghn`, `_metal`, `_norm`) |
| `hinges.json` | exported: every hinge (pivot, axis, angle, groups) and the hardpoints (dock, engines, hover, retro, RCS, gear, bay, radiator) |

The inside of each bell above t = 0.10 (`THROAT_T`) is a group and material of its own, `ThroatL/R` and
`throat_l/_r`: emission is material times texture, and the texture is dark at the seam, so a throat can glow without a line.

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
    dgv_export.export_msh ('<repo>/Meshes/DeltaGliderV/dgvb.msh', dgv_export.POSES['game'])     # the mesh the vessel loads: all shut, gear up
    dgv_export.export_msh ('<out>/dgv_open.msh', dgv_export.POSES['open'])
    dgv_export.export_json ('<here>/hinges.json', dgv_build.hardpoints ())
    dgv_export.export_damage ('<repo>/Config/Damage/DeltaGliderV.cfg')
    dgv_export.export_materials ('<repo>/Config/GC/dgvb.cfg', '<repo>/Meshes/DeltaGliderV/dgvb.msh')

Without the GUI: `blender -b dgv.blend -P dgv_export.py -- <out dir>` writes the posed meshes
(`dgvg_closed`, `_flight`, `_open`, `_all`, `_dock`) from the saved scene.

Two builds write the same bytes. Check a mesh with `python3 Utils/BlenderMsh/msh_check.py <mesh>`.
To change the shape, edit the numbers at the top of `dgv_build.py` (section keys, plan form, part sizes)
and rebuild; edits made by hand in `dgv.blend` are lost on the next build.

## Aerodynamics

`dgv_hull_h.py` measures the flight numbers from the exported mesh each time it writes `DgvHull.h` (about 26 s):
`dgv_aero.py` runs a vortex lattice on the plan form and a Newtonian sweep over the outer skin; the masses come from
the damage parts and the Tanks group. A change of the plan form, fins, elevon hinge line, tanks or part masses
changes how the ship flies: run ctest `DGVAeroTest` and `DGVFlightTest` after it.

## Breaking up

The game cuts a vessel into parts on a grid of cells (0.4 m for this ship) and gives each piece of debris one
convex hull, so the airframe is designed for it (`dgv_struct.py`):

- the joints lie on cell boundaries: z = 8.8 (nose petals), 7.2 (nose section), 3.6 (cockpit), -2.8 (aft body
  and pods), -6.0 (control surfaces), -7.2 (engine bells); x = 1.2 (pods), 2.8 / 3.2 (wing root), 4.8 (outer
  wing), 7.6 (fins). Every part is roughly convex and none lies inside another;
- the skin runs across the joints and is torn there. Inside, a ring frame or rib stands 0.36 m each side of
  every joint (beyond the tear's ragged edge), keels, sills and spars cross the joints, and the tanks, the
  cabin's pressure shell and the reactors' containment vessels end short of them (never cut);
- the structure's groups carry the mesh flag 0x100 (no collision hull of their own) and are checked to lie
  under the skin and outside every well (`build ()` prints the least depth of each);
- doors and radiator panels are made in segments shorter than 3 m, which the game moves whole with their part;
- `export_damage` writes the parts (boxes on the joints, masses, the main gear's weak link) with the mesh's
  group numbers: write it again whenever the groups change. `part_colours ()` paints the parts for
  `dgv_views.sheet (..., colour='VERTEX')`.

The nose: the petals swing 165 degrees back about upright hinges at the chine (animation state 0 to 0.55), then
the docking ring slides 1.15 m forward on a two-stage collar (0.45 to 1): its face ends 0.82 m ahead of the
nearest petal edge. `hinges.json` has the slide (`shift`) and both dock positions.

## Tanks, crew tunnel, cabin

The hydrogen tanks (`Maker.fitted` in `dgv_struct.py`) fit themselves to the room there is: rings of
rounded boxes whose points are drawn in until they lie 0.10 m under the skin, out of every well and
inside their own clip box; the faces between the points are checked too. They stop 0.5 m short of the
break joints, so each stays whole in its part: a belly tank under the bay, two side tanks beside it,
two under the cabin floor, one aft, one in each pod ahead of the reactor, two in each wing root.
`dgv_struct.VOLUMES` holds the volumes; `MAIN_TANK` in `Src/Vessel/DeltaGliderV/DeltaGliderV.cpp` is that
volume at 71 kg/m³ with 5 % ullage.

The crew tunnel runs from the cabin's front bulkhead over the nose gear well down to the docking
collar: 1.0 m clear outside, in the pressure shell's group, so it is cut at the z = 7.2 joint with it.

Behind the panes the pressure shell is opened and a plain cabin stands inside (`dgv_build.cabin`: a
lining, four seats, the glare shield). The glass is see-through (alpha 0.55) and exported last.
`dgv_build.down_view ()` gives the pilot's view over the nose (17 degrees below the horizon).

The radiator's panels move in steps (`dgv_build.radiator_motion`), written as `links` in `hinges.json` like the
jacks: the outer panel is as wide as the inner one and swings round under its raised edge, which at the open
angle of 42 degrees stands only 0.69 m over the deck. So the inner panel lifts to 82 degrees, the outer one swings
out, and both settle to 42. Timing alone cannot clear the well's floor.

`dgv_hull_h.py` leaves the engine bells out when it measures the moments of inertia: they are open sheets, and
the raster would count their empty insides as solid.

## Textures

    dgv_build.build ()                       (unwraps: dgv_mech_uv.unwrap, dgv_tex.unwrap)
      (last: dgv_mech.split_bells, what is fixed to the bells into MechBellL/R, which turn on the gimbals; the texture places stay;
      dgv_mech.split_bay, the bay's walls into BayTub; dgv_mech.airlock_opening, the outer airlock door's opening in them;
      dgv_mech.split_gear, each leg's piston, torque links and wheels into groups of their own, for the struts and the tyres;
      dgv_mech.tuck, small fittings back under the skin of the closed ship)
    dgv_mech_uv.bake ('<work>')              atlas_mech.npz (in the session that built: it needs the islands of the unwrap)
    dgv_tex.bake ('<work>')                  atlas_top.npz, atlas_low.npz
    json.dump (dgv_build.paint_info (), open ('<work>/design.json', 'w'))
    out/assetvenv/bin/python dgv_paint.py <work> <Orbiter dir>/Textures [top|low]
    out/assetvenv/bin/python dgv_mech_tex.py <work> <Orbiter dir>/Textures      (after dgv_paint.py)
    out/assetvenv/bin/python dgv_mech_paint.py <work> <Orbiter dir>/Textures
    out/assetvenv/bin/python dgv_detail_tex.py <work> <Orbiter dir>/Textures

Two atlases of 4096²: `dgvb_top` (the white upper skin, group Hull, 218 texels a metre) and `dgvb_low`
(the heat shield, doors, panels, radiators, wells and engine bells, 195 texels a metre; the wells at 0.55
of that). Each painted group is cut into islands of faces that look along the same axis and laid flat
along it, so a texel's size on the ship is the same everywhere and the painter can draw in metres. The
islands are nested by their outlines (not their boxes) at the densest scale that fits; the scale found is
remembered in `__pycache__/dgv_pack.json` for the same set of islands. The structure, tanks and
reactors keep plain materials without a texture.

A third atlas, `dgvb_mech` (4096², 316 texels a metre), holds the machinery and the cabin. A part and its
mirror image share their texels (not the tyres: lettering); parts under 28 mm use a swatch of their finish.
Its normal map is 4096² too, for the rounded edges and the lettering (22 MB; `NORM_DIV = 2` in
`dgv_mech_paint.py` makes it 5.6 MB). The two skin atlases' normal maps are 4096² as well (22 MB each). All `dgvb_*` files together: 128 MB, mipmaps included.

`_detail` and `_detnorm` are found by the client next to the base texture and tile at 32 repeats an atlas
(about 0.57 m on the hull). They must stay weak: a raking strobe shows a relief ten times stronger than noon.
The registration on the fin has a panel of its own (`dgv_build.REG`, `fin_plates`) at five times the density
(`dgv_tex.PATCH_DENSITY`), and so have the windscreen's frames (`pane_ring`), whose rubber seal is drawn on them. The throat's colour is exactly black below t = .24 of its map, so that the glow
(emission times texture) ends well before the group's edge.

What the painter draws (`dgv_paint.py`, all from the baked position, shading normal and class of each
texel): the skin divided along its structure (`lay` in `paint`): white and black tiles of 20 cm in rings round the
forward body and under the ship, blankets on the body behind the cabin and between the wing's ribs and spars, composite
panels on the wing's rear part, nacelles, fairings and fins. Each division gives a texel the distance to its panel's
edge (never let it leave the range of its `lines`: it clamps to zero, and the whole area is painted as a gap), its place
from the middle and random numbers, from which come tone, gloss, gap, rounded edge and tilt. `Atlas.girth` (from
`girth.npz`) gives the way round the body. Flush fasteners are 7 mm heads almost in the paint's colour: they must
vanish beyond some 8 m. Access plates and louvres (`plate`); the placards' places come from `dgv_build.PLACARDS`;
the windows' retainers are geometry (`dgv_build.STRIP_PROF`) and painted by their distance to the opening; seams (gaps, or the nacelle fairing's lap joints: the last column of `seams.npy`), their grooves and fastener rows round every cut part, found
from the mesh itself (`dgv_tex.seams` -> object `Seams` -> `seams.npy`), so a new door gets its seam without
a line in the painter; tiles in staggered courses (a plan grid below, level courses on the steep sides);
carbon segments; streaks, soot at the ports; the bells (heat tint, hoops, coolant tubes); the registration
and the stencils.

The livery's black/white line is one curve by position on the hull (`ld` in `paint`), the same for every
group, chart and atlas, blended over two to three texels. The bake also writes ambient occlusion for the
wells and the bells' insides (`dgv_tex._occlusion`: rays against the fixed parts only, so a well is lit as
when open); the painter multiplies it into the colour. The docking tunnel has its own class (`blanket`).
The rest of the fins' faces is unwrapped at 1.1 times the atlas's density (`FIN_DENSITY`) for the registration.

A door's thickness is known per texel (`dep` of the bake): its edge gets the section of its frame with the seal, its
inner face stays a plain liner. The chamfer round a door is about one texel wide: paint nothing there that
contrasts with the face beside it, or it shows as a dashed line.

## Shading normals

Every panel is cut out of the subdivided skin, which leaves long thin faces: their own normals shade in
blotches. So `build` keeps a finer copy of the uncut body (level 4, the same limit surface) and of the
uncut engine fairings, and `dgv_lib.custom_normals` gives every corner that lies on the skin the body's
normal there (`RefSkin`: smooth across the skin, sharp only where the reference body itself is sharp at that point, a full crease; a rounded, semi-sharp crease shades smooth). A closed
door then shades exactly like the skin round it. Fillets and the control surfaces' rounded edges carry
normals known by construction (`give_normals`). The exporter writes these corner normals.

## Plain materials

`dgv_export.export_materials` writes `Config/GC/dgvb.cfg` from `dgv_lib.PBR`: the smoothness and metalness
of the untextured materials (metal, dark, glass, tyre) by their numbers in the written mesh. Without it
the Vulkan client draws them as dielectrics. Write it again whenever the mesh is exported.

## Review pictures

    out/assetvenv/bin/python dgv_shots.py <absolute out dir> [pad,close,open,orbit,below,night,dark,half] [--only names]

renders the fixed camera set in the game (offscreen Vulkan client; one Orbiter at a time): whole-ship
views on the pad and in orbit, close-ups, every door open, the lamps at night (`night`) the throats just after a burn (`dark`) and the gear on its way (`half`). The same names every time, so two
states of the hull compare picture by picture.

Round 3 notes: the wing's black leading-edge band is part of the livery line in `dgv_paint.py` (`band`, `edge2`,
`inband`): its width by station is the cage's old edge row, and past the tip's corner it keeps its line straight
across the tip into the fin, by position alone. `L.fillet (..., cut=(normal, offset, back))` stops a fillet at a
plane with its full section and a flat end face; the nacelle fillet ends so at the hinge line.

## The payloads

`dgv_payload_paint.py <work> <Textures dir> [names]` paints the materials (`dgvl_*`), labels and displays; `dgv_payloads.py`
builds all seven payloads and the living module's inside:

    python dgv_payload_paint.py out/payload/tex Textures
    blender -b --factory-startup -P dgv_payloads.py -- out/payload [ids]

It writes `Meshes/DeltaGliderV/Payloads/*.msh` and `Src/Vessel/DeltaGliderV/DgvPayloadMesh.h` (groups, hinges, keys and lamps of
the inside). Sizes come from the payloads' json files; what sticks out of its place is reported. The displays' places are in
SCREEN and again in `DgvPayload.cpp` (Screen), which draws them live.

`dgv_payload_kit.py` holds what the payloads, the loose things, the safety equipment and the fittings are made of: MATS (material: texture,
size of its tile) and the pieces: panels, tracks, fasteners, straps, cushions, latches, grilles, labels. `TOL` [m] is how far a round part may
stand off its true curve; each script sets its own, so lower it for things held close to the eye. `dgv_payload_mats.py` paints the
tiling materials and `dgvl_parts` (PART: fasteners, stitching, zips, seat track, wear, as decals with a normal map); `dgv_payload_labels.py` the
printed labels (LABELS). Paint a few with their names: `dgv_payload_paint.py out/payload/tex Textures foil,labels`.
Run `dgv_payloads.py`, `dgv_loose.py`, `dgv_safety.py`, `dgv_fittings.py` and `dgv_lockers.py` again after a change to the kit's shapes or MATS.

The warp drive is `dgv_warp.py` (parts), `dgv_warp_ring.py` (the ring's geometry, and its motion as `DgvWarpRing.cpp` does it) and
`dgv_warp_paint.py` (`dgvl_warp*`, `dgvl_wind*`: `dgv_payload_paint.py ... warp,wind,warpglow`); its groups, hinges and lamps go to `DgvWarpMesh.h`.
How near it comes to the ship, stowed and at every step of its travel, and whether it crosses itself (20 s):

    blender -b dgv.blend -P dgv_warp_check.py -- 20 stowed,open,travel,self

A material without maps of its own is no metal in the game, whatever its specular colour (a mirror: `chrome`). `TRUE_METAL` in the kit:
False gives metal and foil in the cabin matt finishes, for a renderer whose lamps make no highlights.

## The fittings

    blender -b --factory-startup -P dgv_fittings.py               # shades, visors, the seat's panel, the kneeboard and its arm
    out/assetvenv/bin/python dgv_fittings_paint.py <work> <Textures>   # the seat panel's lettering

It writes `Meshes/DeltaGliderV/dgvp_shades.msh`, `dgvp_fit.msh`, `dgvp_knee.msh`, `dgvp_knee_arm.msh` and `Src/Vessel/DeltaGliderV/DgvFitMesh.h`. The shades
are modelled drawn down; the ship folds them up by moving their points (DgvFit). The panes' corners are copied from the hull's glass
(dgvb.msh `Glass`): after a change of the windows, `SIDE` and `MID` have to follow. The pilot's moving seat is in `dgv_seat.py` (groups `Pilot..`).

## The small things

    blender -b --factory-startup -P dgv_loose.py                 # pen, torch, multitool, tape, drink, cord, their rack, the pod's moving parts
    blender -b --factory-startup -P dgv_capybara.py -- <work>    # the mascot in full (furry) and its pictures: <work>/capybara.blend
    blender -b --factory-startup -P dgv_capybara_game.py -- <work>   # the light mesh, and the maps baked from the full one
    out/assetvenv/bin/python Utils/VesselKit/DeltaGliderV/blender/dgv_capybara_visor.py   # last, outside Blender: its helmet's clear bubble (mesh group and dgvl_visor*.dds)

`dgv_safety.py` builds the fuse and access panels, the mask boxes, masks, a hole and its patch, and the quads for smoke, mist and flames
(`dgvp_safety*.msh`, `dgvp_smoke.msh`, `loose_mask.msh` ..; `DgvSafetyMesh.h`); `dgv_safety_paint.py <work dir> <Textures dir>`, outside Blender, their
textures (`dgvl_safety`, `dgvl_smoke`, `dgvl_flame`). The extinguisher is in `dgv_loose.py`.

`dgv_loose.py` also builds what is in `dgv_comfort.py`: the camera, the meals, a drop of water, the second rack with its audio panel
(`dgvp_comfort.msh`) and the photo board (`dgvp_board.msh`). `dgv_comfort_paint.py` paints their labels and the blank `dgvl_photo`,
`dgvl_audio` and `dgvl_camera`, which the ship draws over (DgvComfort).

`dgv_loose.py` writes `Meshes/DeltaGliderV/loose_*.msh`, `dgvp_rack.msh` and `Src/Vessel/DeltaGliderV/DgvLooseMesh.h` (each thing's
balls for the collisions, its place, the pod's lamps and outlets). `dgv_capybara_game.py` writes `loose_capybara.msh` and
`<work>/dgvl_capybara*.png`; `Utils/BlenderMsh/ddsenc.py` makes the textures of them (colour, `_norm` as normal, `_rghn` and `_metal` as gray).
