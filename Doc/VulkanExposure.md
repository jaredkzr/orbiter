# Light and exposure in the Vulkan client

The Vulkan client draws everything at its real brightness and exposes the image as a camera would.
This note is for add-on authors: it explains how the values in meshes, textures and vessel code become light on the screen.
The design and its decisions are in `docs/superpowers/plans/2026-12-16-vk-camera-exposure.md`.

## The scene unit

All light in the renderer is in one unit: **1 = the luminance of a sunlit white (Lambertian) surface at 1 AU, 4.0e4 cd/m²**.
Sunlight there is about 1.27e5 lx.

| Source | Scene units | cd/m² |
|---|---|---|
| The Sun's disc (centre) | 5.7e4 | 2.3e9 |
| A sunlit white surface at 1 AU | 1 | 4.0e4 |
| A sunlit white surface at Saturn (9.5 AU) | 0.011 | 440 |
| A lit window, a display (emission 1) | 7.5e-3 | 300 |
| A street-lit road at night | about 5e-4 | about 20 |
| Regolith lit by a full Earth | 1e-5 | 0.4 |
| The brightest Milky Way | 6e-9 | 2.5e-4 |

## The exposure

There is one exposure for the whole view, metered each frame:

- **Range.** EV100 −8 (wide open: the brightest Milky Way at about 5 % of white) to EV100 +22. A star's or an accretion disc's disc filling the view adds an automatic solar filter of up to 20 stops.
- **White.** Display white is L_max = 1.2 · 2^EV100 cd/m² (ISO 100, the usual saturation-based rating). The exposure in scene units is E = 4.0e4 / L_max.
- **Meter.** The meter averages the light in view (K = 12.5) and leaves out the darkest and brightest few percent: the Sun's disc and glints.
- **The focused vessel.** When it fills much of the screen, it is metered by the light falling on it, as an incident-light meter would, so it is properly exposed whatever is behind it.
- **Adaptation.** The exposure adapts in 1–2 s each way.
- **Lens.** The lens scatters 5 % of all light into a wide glare. This is the *Lens glare* setting.
- **Flare and veil.** The Sun adds flare ghosts and a veil when it is in or near the view.
- **The eye.** Unlike a camera, the eye adapts to the light about each place. Where the surroundings would show brighter than white (lit areas at night, lamps), the picture is dimmed there by that excess to the power 0.6, at most 8 stops: a floodlit wall keeps its detail and a lamp's glare its true size. Scenes within the display's range are unchanged. This is the *Eye adaptation* setting (0: a camera's picture).

As a result:
- the night sky is black beside anything sunlit;
- a night launch is exposed for its flames;
- city lights are dim from orbit by day and bright at night.

Orbiter's `AmbientLevel` and `CSphereBgIntensity` are not used. What is in shadow is lit only by real light: skylight, planetshine, earthshine, moonlight, lamps, and the stars and the Milky Way (a white hull far from any sun shows about as bright as the dark sky between the stars).

## What add-ons provide, and how it is read

**Emissive materials and textures.** These are a mesh material's emissive colour, emission maps and night textures. An emission of 1 is **7.5e-3 scene units, about 300 cd/m²**: a lit display or a lit window.
- Use 1 for a panel or a window lit from inside.
- Use lower values for dim indicators.
- A value much above 1 has no physical meaning in a texture. Use a light source or a beacon instead.

**Beacons** (`BEACONLIGHTSPEC`) are drawn as lamps of **500 cd**: navigation and strobe lights. Their `size` sets only how large the glow can be. Their light on nearby surfaces is scaled to match.

**Light emitters** (`LightEmitter`, `AddPointLight`, `AddSpotLight`):
- **External lights.** An intensity of 1 lights a surface, at the emitter's attenuation 1, as brightly as sunlight at 1 AU. A landing light of intensity 1 is therefore a very strong lamp. Lights inside the cabin seen from outside are scaled down to a lit cabin, about 200 lx.
- **Units.** Orbiter gives these no physical unit, so they are left as they are.

**Engines.**
- **Exhaust.** Exhaust brightness comes from the propellant class the client infers, or from `Config/VK/Plumes/<class>.cfg`:
  - solid and kerosene flames are bright in daylight;
  - hydrolox is faint;
  - ion engines barely glow.
- **Engine light.** The light an engine casts on its vessel and the ground follows the same radiance.

**Planets and the sky** are physical and need nothing from add-ons:
- the Sun's light falls off with the square of its distance;
- other stars are drawn by their temperature and size;
- the Milky Way and the stars are at their measured brightness.

## For checking

- `ORBITER_VK_EXPOSURE_LOG=<file.csv>` writes the metered exposure each frame. The `ev100` column is the camera's EV, and `white_cdm2` is display white in cd/m².
- `Tests/Exposure/run.py` renders the 14 reference scenes. `ctest -R Vulkan.ExposureCheck` checks their EVs.
- `ORBITER_VK_SCENE32=1` keeps the scene image in 32-bit floats instead of the pre-exposed 16-bit image, for comparisons.
