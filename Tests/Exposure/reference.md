# Camera exposure: reference scenes and their real-world targets

Scenes: `Tests/Exposure/scenes` (`Tests/Exposure/run.py make` writes them from their sources). Plan: `docs/superpowers/plans/2026-12-16-vk-camera-exposure.md`.

**Conventions:**
- **Scene unit:** 1 = a sunlit white Lambertian surface at 1 AU = 4.0e4 cd/m² (solar illuminance about 1.27e5 lx; 1.27e5 / π).
- **Exposure value:** EV100 = log2(N²/t) at ISO 100.
- **Metering:** a reflected-light meter (K = 12.5) gives EV100 = log2(L̄ · 100 / 12.5) = log2(8 L̄), with L̄ the scene's mean luminance in cd/m².
- **Saturation:** a camera saturates (display white) at L_max = 78 / (S · q) · 2^EV100 = 1.2 · 2^EV100 cd/m² (S = 100, q = 0.65).
- **Exposure in scene units:** E = 4.0e4 / L_max.
- **Camera limit (user decision D2):** the Milky Way visible but not bright. The brightest Milky Way, about 300 S10 = 2.5e-4 cd/m² (1 S10 = 8.4e-7 cd/m²), sits at about 5 % of display white, so EV100 ≈ −8.

The "Status" column says how a number was obtained:
- **measured:** a published measurement;
- **photo:** the exposure photographers used for such a scene;
- **computed:** derived here from physical values;
- **estimate:** to be settled by the G1 sheets.

| # | Scene | Main subject and its luminance | Target EV100 | Status and source |
|---|---|---|---|---|
| 01 | DG in LEO against space, the Sun behind it: its earthshine-lit side in view (both models meter it at about 2^-6 scene units) | Sunlit white hull about 4e4 cd/m²; the side facing Earth lit by earthshine (Earth fills about half the sky from 400 km, albedo 0.3): 2–3e4 lx, about 7e3–1e4 cd/m² | 15 sunlit, about 13 for the earthshine side. Sky black. | photo: the sunny-16 rule (f/16, 1/100 s, ISO 100 = EV100 14.6). ISS EVA photos are of that order. computed: the earthshine side. |
| 02 | DG in Earth's shadow, Milky Way behind | No direct light; the ship faintly lit by airglow and city light; the Milky Way 60–300 S10 (5e-5–2.5e-4 cd/m²) | At the camera limit, about −8; the Milky Way at about 5 % of white | computed (D2) |
| 03 | Sun in view, 30° off axis, nothing lit | The Sun's disc 1.6e9 cd/m²; zodiacal light at 30° about 2 000 S10 (1.7e-3 cd/m²). The lens's veiling glare from the Sun dominates the dark sky. | Set by the glare: the zodiacal light is not seen beside a sunlit lens. About 8 or more (estimate). | measured: the Sun (mean disc luminance); Leinert 1998 (zodiacal). estimate: the glare, which the PSF model settles (M1). |
| 04 | Pure sky toward the galactic centre | Milky Way up to about 300 S10 | About −8 (limit); the Milky Way at about 5 % of white | computed (D2) |
| 05 | Lunar day at Brighton Beach | Sunlit regolith, albedo about 0.12: about 4 800 · cos(i) cd/m² | About 14 | photo: Apollo surface photography, about f/11, 1/250 s at ISO 160 (EV100 ≈ 14.2) |
| 06 | Lunar night lit by earthshine | Earth seen from the Moon: luminance about 1.2e4 cd/m² over 8.6e-4 sr gives about 10 lx at full Earth, scaled by the scene's Earth phase. Regolith at about 0.4 cd/m² at full Earth. | About 2 at full Earth (lower at a smaller phase) | computed |
| 07 | KSC at night with city lights | Street-lit ground 1–20 cd/m²; mean over a frame with sky about 0.1–1 cd/m² | About 3 ± 2 | photo: night street photography, EV100 3–5 |
| 08 | Night pad launch (Atlantis) | Solid rocket plume core about 1e6–1e7 cd/m²; the lit smoke and pad far less | About 10–12 | photo: night launch stills, e.g. f/8, 1/250 s at ISO 800 = EV100 11 |
| 09 | DG reentry, 70 km, 7.2 km/s (daytime) | The sunlit hull dominates; the shock-layer glow is faint in daylight | About 15 | photo (sunny 16) |
| 10 | In Saturn's shadow | Sunlit rings at 9.5 AU: about 1 400 lx, albedo about 0.5, about 220 cd/m² | About 10 if the rings fill much of the frame | computed |
| 11 | Jupiter cloud deck | Sunlight at 5.2 AU is about 4 700 lx at the top of the clouds, less with depth (the scene's deck transmittance) | About 11 at the top of the clouds, falling with depth | computed (top); estimate (depth) |
| 12 | Black hole disc (Nyx) | The disc's own luminance in the model (fictional) | Full compensation on the disc | no real reference: full compensation is the target |
| 13 | TRAPPIST-1 e shore, star disc large | Star 2 550 K: disc about 1e7 cd/m² (mostly infrared). Visible illuminance on the planet about 1.7e4 lx; ground of albedo about 0.2 about 1 100 cd/m². | About 13 | computed (blackbody, luminous efficacy about 20 lm/W at 2 550 K) |
| 14 | Earth daytime at pad 39A | Sunlit ground and structures | About 15 | photo: the sunny-16 rule |

## The camera as approved (gate G2, 2026-12-17; G4, 2026-12-19): `expected.csv`

`Vulkan.ExposureCheck` (`run.py check`) renders every scene with TAA and holds its metered EV100 at frame 900 within ±0.5 EV of `Tests/Exposure/expected.csv`. The still scenes must also stay within 0.05 EV over the last 60 frames; 08 (a launch) and 09 (a reentry) move.

The values are what the camera gives, as approved at G1/G2, with G3's changes (2026-12-18): 01's DG moved along its orbit from the terminator to a Sun 47° up (the Earth under it had been in night: no earthshine to see); 04's DG moved 1,000 pc toward the galactic centre (G3b: no sunlight there; the hull lit by the stars and the Milky Way, about as bright as the dark sky between the stars; EV −8, the target); the night sky's light no longer lost to rounding (AtmTonemap), so the airglow lights 07's sky; at G3b the airglow brought to the zenith V = 22 mag/arcsec² seen from the ground (its continuum added, dimmed by the air below it), and the eye's local adaptation added (the tone map; the metered EVs unchanged). Where they differ from the targets above, the reasons are:
- **07:** the frame is mostly dark ground and the night sky between the lights, which the averaging meter counts (EV −3.3, not 3; −2 before the sky's airglow was drawn).
- **08:** the camera exposes for the flames' light on the smoke (EV 17.9 at G2; 14.4 since G4, the smoke lit by a twentieth of the flame's light share it had).
- **13:** the meter averages the bright star disc's surroundings, giving EV 10.0 against the 13 computed for the ground alone.

**G4 (2026-12-19): the Cinematic picture style, the default.** The values are now the Cinematic style's: the frame's key 0.18 (not 0.104), so frame-metered scenes sit about 0.7 EV lower, less where the focused vessel is metered (its reading 0.3 stop brighter); the night bias raises 02 and 06 about 0.4 EV; the Sun's cap holds 03 at 12.2 (it had exposed for its own glare, 10.5); 08 with the smoke dimmer, 14.4; 09 with the plasma at half its light. `ORBITER_VK_PICTURE_STYLE=camera` gives the camera's record (the metering fixes - the cockpit, the Sun's cap, the own flames - apply in both).

**G5 (2026-12-25): lit surfaces in a dark picture.** The rule for lit surfaces (adapt.comp LitSurfaces) and the floodlights' real strength (VObjects.cpp FLOOD_IRRADIANCE) move two rows on purpose: 07 (the floodlit Cape from the air: the camera exposes for the walls, not for the dark ground; -4.35 -> 2.93) and 15 at 2 s (the pad before the engines light; -2.38 -> 0.44). All the others stay: a launcher's flames switch the rule off, and mostly lit pictures, the night sky, the cockpit and views from orbit at night are not under it.

To update the values after an approved change of look: `python3 Tests/Exposure/run.py render NEW ORBITER_VK_UPSCALER=taa`, then copy each scene's last `ev100` into `expected.csv`.

**Old model, for comparison** (removed in M4): the M0 audit records it in `docs/superpowers/specs/2026-12-16-camera-exposure-audit.md`.

## Old model (2026-12-16, before M1): `run.py table old`

Every scene lands between EV100 12.9 and 15.8, daylight exposure everywhere. Night and sky scenes show the sky only through the 20.5-stop sky boost. The metered luminance includes the boosted sky: the galactic-centre view meters 540 cd/m² where its real mean is about 2e-4 cd/m².

| Scene | Metered [cd/m²] | Exposure (log2) | Display white [cd/m²] | EV100 | Exposure limits | Strength | Sky boost [stops] |
|---|---|---|---|---|---|---|---|
| 01_leo_sunlit | 625 | 0.379 | 3.08e+04 | 14.65 | 0.6–1.3 | 0.60 | 20.49 |
| 02_shadow_milkyway | 560 | 2.000 | 1e+04 | 13.02 | 0.15–4 | 0.60 | 20.49 |
| 03_sun30 | 2.23e+03 | 0.379 | 3.08e+04 | 14.65 | 0.6–1.3 | 0.60 | 18.84 |
| 04_galactic_centre | 540 | 0.379 | 3.08e+04 | 14.65 | 0.6–1.3 | 0.60 | 20.50 |
| 05_lunar_day | 8.62e+03 | 0.379 | 3.08e+04 | 14.65 | 0.6–1.3 | 0.60 | 14.93 |
| 06_lunar_night | 449 | 2.000 | 1e+04 | 13.02 | 0.15–4 | 0.60 | 20.49 |
| 07_ksc_night | 270 | 2.000 | 1e+04 | 13.02 | 0.15–4 | 0.60 | 20.50 |
| 08_night_launch | 613 | -0.617 | 6.13e+04 | 15.64 | 0.15–0.6521 | 0.60 | 20.50 |
| 09_reentry | 3.67e+04 | -0.589 | 6.01e+04 | 15.61 | 0.6–1.3 | 0.60 | 10.85 |
| 10_saturn_shadow | 833 | 2.000 | 1e+04 | 13.02 | 0.15–4 | 0.60 | 20.50 |
| 11_jupiter_deck | 1.52e+03 | 2.137 | 9.1e+03 | 12.89 | 0.1637–7.749 | 0.60 | 19.91 |
| 12_blackhole_disc | 3.2e+04 | -0.751 | 6.73e+04 | 15.78 | 0.0001–1.3 | 0.90 | 11.11 |
| 13_star_disc | 1.06e+04 | 0.379 | 3.08e+04 | 14.65 | 0.6–1.3 | 0.60 | 14.33 |
| 14_earth_day | 1.43e+04 | 0.199 | 3.48e+04 | 14.83 | 0.6–1.3 | 0.60 | 13.47 |
