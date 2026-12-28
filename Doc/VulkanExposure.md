# Light and exposure in the Vulkan client

The Vulkan client draws everything at its real brightness and exposes the image as a camera would, then prints it in one of two picture styles.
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
| Concrete under a base's floodlights (76 lx a lamp) | 1e-4 to 5e-4 | 5 to 20 |
| Regolith lit by a full Earth | 1e-5 | 0.4 |
| The brightest Milky Way | 6e-9 | 2.5e-4 |

## The exposure

There is one exposure for the whole view, metered each frame:

- **Range.** EV100 −8 (wide open: the brightest Milky Way at about 5 % of white) to EV100 +22. A star's or an accretion disc's disc filling the view adds an automatic solar filter of up to 20 stops.
- **White.** Display white is L_max = 1.2 · 2^EV100 cd/m² (ISO 100, the usual saturation-based rating). The exposure in scene units is E = 4.0e4 / L_max.
- **Meter.** The meter averages the light in view and leaves out the darkest and brightest few percent: the Sun's disc and glints.
- **Lit surfaces in a dark picture.** A floodlit building at night, or the sunlit slopes along the Moon's terminator, are often only a few percent of the view, which the averaging meter leaves out or averages with the dark. The Cinematic style holds the exposure so that such surfaces stay below white (at most half of white before the print, half a stop more in sunlight), and the dark surroundings go darker. The brightest 0.25 % of the picture are taken for lamps and do not count, and what is a small part of all that lamps light (windows, shops: less than a fifth, at a base less than a 16th) counts less. The rule holds by night up to 3 km above the ground (none from 12 km), and in sunlight where most of the picture is dark; not in the cockpit, not where a launcher's flames light the scene. `ORBITER_VK_LIT_WHITE=share` changes the share (0: no rule).
- **The dark beside them stays readable.** In such a picture the print adds no contrast below mid-grey, and what lies more than 1.5 stops below it is shown up to 2 stops lighter: moonlit ground beside a floodlit wall, the horizon, the Moon's night side beyond the terminator. The lift follows the light of the place (the mean of what is about as bright round a pixel), so small detail keeps its contrast and nothing bleeds over an edge. It comes in by degrees where the darker half of the picture asks for 1 to 4 stops more than it gets, not where most of the picture is lit, and not by day (full below EV100 9.5, none above 11.5).
- **The focused vessel.** When it fills much of the screen, it is metered by the light falling on it, as an incident-light meter would, so it is properly exposed whatever is behind it. The cockpit view is metered the same way, by the light on the vessel, so the world is as bright from the cockpit as from outside. The vessel's own engine flames are not metered: at night they blow out and what it flies over is shown.
- **The Sun in view.** The camera opens at most 3 stops past the exposure for a sunlit white while the Sun is within about 50° of the view's centre: it does not expose for its own glare.
- **Adaptation.** The exposure adapts in 1–2 s each way; when a lit surface comes into a dark view it closes 2.5 times as fast, at most 15 stops a second. Back into the dark from a floodlit wall takes longer, as the way is up to 12 stops.
- **Lens.** The lens scatters 5 % of all light into a wide glare. This is the *Lens glare* setting (the Cinematic style uses 40 % of it).
- **Flare and veil.** The Sun adds flare ghosts and a veil when it is in or near the view.
- **The eye.** Unlike a camera, the eye adapts to the light about each place. Where the surroundings would show brighter than white (lit areas at night, lamps), the picture is dimmed there by that excess to the power 0.6, at most 8 stops: a floodlit wall keeps its detail and a lamp's glare its true size. Scenes within the display's range are unchanged. This is the *Eye adaptation* setting (0: a camera's picture).

## The picture style

The *Picture style* setting decides how the exposed light becomes the picture.

- **Cinematic** (the default) prints it as a film or a game would, in front of the camera's record:
  - the frame's mean at mid-grey (18 % of white rather than a sensor's 10 %), the focused vessel's reading 0.3 stop brighter;
  - contrast 1.4 about mid-grey (fading out within 2 stops of the EV floor, so the Milky Way is not crushed) and saturation 1.15;
  - a shoulder that reaches white at 3 times white, and a glow a few pixels wide on what is brighter than white;
  - a fill light of 3 % of the sunlight reaching a vessel, lighting the shadows of its sunlit parts (none in a planet's shadow) — it stands in for the light a ship's sunlit parts throw on the rest, which is not traced;
  - night kept darker than day (the key 0.08 stop lower per stop of light below EV100 10);
  - a cleaner lens: 40 % of the *Lens glare* setting, the Sun's veil at 0.5 %.
- **Camera** is the sensor's record: the mean at 10.4 % of white, a shoulder that never reaches white, the full lens glare, nothing in vacuum shadows but real light. Use it for comparing with photographs.

`ORBITER_VK_LOOK=key,contrast,saturation,fill,night,glow,subject,white` overrides the style's values, for tuning.

As a result:
- the night sky is black beside anything sunlit;
- a night launch is exposed for its flames, its smoke lit dimmer than the flame;
- city lights are dim from orbit by day and bright at night.

Orbiter's `AmbientLevel` and `CSphereBgIntensity` are not used. What is in shadow is lit only by real light (and, in the Cinematic style, the fill light): skylight, planetshine, earthshine, moonlight, lamps, and the stars and the Milky Way (a white hull far from any sun shows about as bright as the dark sky between the stars).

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
- **Faint flames by day.** In the Cinematic style, hydrolox, methalox and ion flames are drawn brighter by day, to a set share of the picture's white at full thrust. The metal in the DG-V's combustion chambers glows by day in the same way. This is for the picture only: the light they cast, and what the meter reads, stay. By night, and in the Camera style, nothing changes. `ORBITER_VK_PLUMEDAY=0` turns it off, `1` is subtle, `2` clear (the default).
- **Engine light.** The light an engine casts on its vessel and the ground follows the same radiance.

**Planets and the sky** are physical and need nothing from add-ons:
- the Sun's light falls off with the square of its distance;
- other stars are drawn by their temperature and size;
- the Milky Way and the stars are at their measured brightness.

## For checking

- `ORBITER_VK_EXPOSURE_LOG=<file.csv>` writes the metered exposure each frame. The `ev100` column is the camera's EV, and `white_cdm2` is display white in cd/m².
- `Tests/Exposure/run.py` renders the 14 reference scenes. `ctest -R Vulkan.ExposureCheck` checks their EVs.
- `ORBITER_VK_SCENE32=1` keeps the scene image in 32-bit floats instead of the pre-exposed 16-bit image, for comparisons.
