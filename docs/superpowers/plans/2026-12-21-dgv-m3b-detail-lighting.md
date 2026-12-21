# DeltaGlider V M3b: lighting, texture detail, mechanical detail

User's scope (2026-12-21): all four lighting areas (working lights, cabin and bay, engine glow, renderer
shading); all four mechanical groups (landing gear, doors and radiator, docking port, engines and controls);
finish **lightly used** (a few flights old), Chaser livery and DGV-501 kept. A Fable agent makes the art, the
main session the code; the main session checks every picture at full resolution.

Branches: `dgv/m3-detail-lighting` (art, worktree `orbiter-wt/dgv`), `dgv/m3-lights` (code, worktree
`orbiter-wt/dgv-light`), merged into the first. No merge into main without the user.

## The contract between art and code

The Vulkan client shows `material emissive x texel colour`, so each thing switched on its own has its own
material and its own mesh group(s). All are exported with emissive 0; the module sets it.

| Material | Groups | What |
|---|---|---|
| `lamp_land` | `LampLand` | landing and taxi lamp lenses (on the nose leg: they move with it) |
| `lamp_dock` | `LampDock` | docking floodlight lens(es) by the port |
| `lamp_flood` | `LampFlood` | flush floodlight lenses that light the wings and fins |
| `lamp_bay` | `LampBay` | lamps along the payload bay |
| `lamp_well` | `LampWell` | lamps in the gear wells and docking tunnel |
| `lamp_cabin` | `LampCabin` | cabin ceiling light strips |
| `console` | `Console` | instrument screens, own small texture (colours as when lit) |
| `bell_l`, `bell_r` | `BellL`, `BellR` | each main engine's bell and throat, still on the atlas |

`hinges.json` gets `lamps`: a list of `{name, circuit, pos, dir, group}` (ship frame, gear down for the gear's
lamps, `dir` where the light points); `dgv_hull_h.py` writes them as `LAMP[]`.

## Art (Fable agent)

1. Landing gear: torque links, drag braces, retraction jacks, brake stacks and lines, hubs, oleo, well plumbing.
2. Doors and radiator: hinges, actuators, latches, seals; coolant lines to the radiator.
3. Docking port: latches, guide petals, seal rings, alignment target, petals' hinge arms.
4. Engines and controls: bell stiffeners, manifolds, gimbal struts, RCS nozzles, surface actuators.
5. Lamps and console by the contract.
6. Textures: an atlas for the mechanical parts, finer detail everywhere, fin registration sharp at 2 m,
   lightly used wear.

Limits: at most 200,000 triangles (133,319 now); the outer skin, plan form, hinges, joints, tanks, part masses
and touchdown points do not change; moving parts clear each other through their whole travel; small parts belong
to the damage part they sit on.

## Code (main session)

1. Lights: landing/taxi, docking and floodlights as spot lights; circuits, keys, power draw, channels, saved in
   the scenario, recorded in playback; a ctest.
2. Cabin, console, bay and well lamps: emissive and small local lights, off without power.
3. Engine glow: bell temperature from the throttle, heating and cooling over time, colour by temperature.
4. Renderer: specular anti-aliasing from normal variance, a tiling detail normal map, bells' insides in shadow;
   before/after on the stock DG, ISS and Atlantis; frame time.

## Done when

Review page with before/after pictures (day, night, orbit, close-ups), focused tests, the user's look approval,
then the full serial ctest.
