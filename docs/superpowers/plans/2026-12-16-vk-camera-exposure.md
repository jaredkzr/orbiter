# Camera Exposure Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the Vulkan client's exposure (a 3-stop auto-exposure for lit things plus a separately dark-adapted sky) with one physically based camera. Everything in the frame is light on one absolute scale, and one exposure is metered from the whole frame over the range of a real camera. Glare is the lens spreading a fixed share of all light. Nothing is special-cased.

**Why:** the user saw an over-bright zodiacal light and a grey veil behind a sunlit ship in LEO. The investigation (2026-12-16, `out/zodiacal/`) found:
- The zodiacal model matches Leinert 1998.
- The cause is the separate sky brightness: the sky is drawn at a dark-adapted gain of 2^20.5, and the sky's own dimming (`Scene::SkyAdapt`) doesn't trigger for a ship metering at 2^-4.97.
- The earlier fixes A–D all tuned that separate gain, each with side effects (the showcase skies dimmed themselves).

The user asked for a physically correct exposure model in place of treating some things separately from others.

**Architecture:**
- **Scale:** the scene unit stays "sunlit white Lambertian surface at 1 AU" (1 = 4.0e4 cd/m², the value `Scene.cpp` already uses). Everything is drawn at its physical value on that scale: the sky at 2.1e-11 per S10 (no 2^20.5), and the Sun's disc at about 4e4 (not `STAR_BRIGHTNESS` 20).
- **Exposure:** one auto-exposure meters the frame's mean log luminance and fully compensates it (strength 1, now 0.6), within camera limits from about EV100 −8 (the Milky Way visible, not bright) to +22, with an automatic neutral-density filter for star and accretion-disc surfaces (D7).
- **Range:** the frame's values span about 50 stops (faint sky to the Sun's disc). This needs range in the scene image. First it is proven with a 32-bit float scene target (M1). Then the 16-bit target is kept by pre-exposure, scaling each frame by the last frame's exposure, the standard approach of physically based engines (M3).
- **Glare:** bloom and flare become an energy-conserving point-spread function with no threshold.
- **What goes:** the old special cases (daylight max exposure, night flame metering, star-disc fill, deck transmittance, black hole disc floor, sky adapt) are removed, or kept only where they describe a real camera behaviour, with a reason written beside them.

**Tech Stack:** C++17 Vulkan client (`OVP/VulkanClient`), GLSL shaders, Python for analysis sheets (`Tests/Bench/analyze.py` style), Catch2/ctest scenario tests, offscreen renders.

**Based on:** branch `sky/zodiacal-bright` (7beba976: zodiacal light near the Sun no longer capped at 60 000 S10).

## Decisions (user, 2026-12-16)

| # | Question | Decision |
|---|---|---|
| D1 | Camera or eye | **Camera.** No Purkinje shift, colourless night vision or minutes-long dark adaptation. |
| D2 | How far the camera opens up | **Far enough to show the sky: the Milky Way visible but not bright.** The brightest Milky Way (about 300 S10 = 2.5e-4 cd/m², the galactic centre region) with nothing else in view shows at about 5 % of linear display white (about 60/255 on screen). With a camera's saturation luminance L_max = 1.2 · 2^EV100 cd/m² (ISO 100, q 0.65), that puts the upper limit at about **EV100 −8**. (At −6 it would be 1.3 %, about 28/255: barely seen. At −9, 12 %: bright.) The limit is fixed in M1 from the G1 sheets. |
| D3 | Adaptation speed | **About 1–2 s each way**, like a camera. |
| D4 | Enhanced sky mode | **Removed.** No non-physical sky display. |
| D5 | Player exposure control | **None.** No exposure compensation setting. |
| D6 | Sunlight with distance | **Physical everywhere.** Inverse-square at every distance: no 1 AU floor out to 100 AU (`NEAR_FLUX`, `Scene.cpp:2500`), no compression near stars or for the accretion disc (`Scene.cpp:2505-2509`). The camera compensates. |
| D7 | A star's or the accretion disc's surface in view (needs EV100 30–41; cameras stop near 22) | **An automatic neutral-density (solar) filter**, as spacecraft cameras carry: when such a surface fills much of the view, the filter engages, so the surface detail (granulation, spots, disc structure) stays. This replaces today's star-disc and disc exposure rules. The camera's own range is EV100 −8 to +22. |
| D8 | Orbiter's ambient light setting (a fill light of at least 0.01 of sunlight, `Scene.cpp:2538`) | **Removed in the Vulkan client.** Shadows are lit only by real light (earthshine, skylight, planetshine, starlight). |
| D9 | G1: metering (user: "use your best judgement; the focussed object properly exposed"; chose option A of A/B/C) | **An incident-light meter at the focused vessel**, weighted against the frame's mean by the vessel's size on the screen (`Scene::MeterSubject`, aeac396f). The background falls where physics puts it. Frame meter in the cockpit, with a speck or nothing focused, and for a silhouette (lit only from behind). G1's other points, my calls: the look approved as the base for M2; the night limit stays −8; the off-frame Sun's lens veil is added in M2; glare 5 %, revisited after M2. |

Audit: `docs/superpowers/specs/2026-12-16-camera-exposure-audit.md` (M0; 44 producers, 30 special cases). Corrections to this plan from it:
- `VObjects.cpp:804` is the reentry plasma wake, not a beacon.
- The plume and plasma "shutter blur" depends on frame time, not on the exposure.
- `sky_bake.comp:160` has the same 60 000-per-band clamp as the zodiacal cube: fix it in M1.
- The star field has its own glare halo (`StarField.cpp:30-33`): one of it and the lens PSF goes in M1.
- The bloom threshold leaves out the manual `exposure` factor (harmless while it is 1).

## Global Constraints

- Branch `vk/camera-exposure` (from `sky/zodiacal-bright`); commit locally per task; push only when the user says so; never merge to main without asking.
- The Vulkan client stays MIT: no code from the LGPL D3D9Client.
- **Two switches while building:**
  - `ORBITER_VK_CAMERA=1` turns the new model on.
  - `ORBITER_VK_CAMERA=0` keeps the old one until M4 removes it. That makes A/B comparisons free and keeps the suite green throughout.
- Renders offscreen only:
  - `ORBITER_VK_OFFSCREEN=1`, an absolute `--scenariox`, `--fixedstep=0.02`, `ORBITER_VK_FRAMETIME=0.016`, and a screenshot at frame ~900.
  - One Orbiter session at a time; check MemAvailable first.
- Every look change goes to the user as a before/after sheet (gates G1, G2, G3). Don't tune past a gate without an answer.
- Focused tests while working; the full serial ctest only at the end (never `-j`).
- Performance: the M3 target is no more than +0.2 ms GPU at 1440p over today on the `Tests/Bench` flights.

## Review Focus

1. **Infinity and NaN.** The Sun's disc (about 4e4) times a large exposure overflows 16-bit floats. Every write of pre-exposed light must clamp below 65 504 before it can be blended, blurred or bloomed. A single infinite value turns the whole bloom chain into NaN.
2. **History buffers when the exposure jumps.** TAA, SSR, RT denoiser histories and FSR are stored pre-exposed. They must be rescaled by `P_new / P_old` (FSR's `preExposure`), or a jump from night to day leaves a ghost.
3. **Meter stability.** Stars are points: when stars and empty sky are most of the frame, a mean-log meter could pump. The percentile window and the black cut-off must keep frame-to-frame exposure change under 0.05 EV in still scenes (test).
4. **Tests of the old look.**
   - `Sky.Check` reference values, Launchpad/Input image tests and showcase thumbnails were tuned under the old exposure.
   - Each one that changes must be updated with a reason, not silenced.
5. **Things that read "exposure" today:**
   - `Plumes::exposure`: highlight roll-off.
   - `RTLighting::exposure`: shadow cut-off.
   - The plasma shutter blur.
   - The night meter's flame share.

   Each one must read the new value with the same meaning.

---

### M0: Audit and reference scenes (no look change)

**Files:**
- Create: `docs/superpowers/specs/2026-12-16-camera-exposure-audit.md`, `Tests/Exposure/scenes/*.scn`, `Tests/Exposure/reference.md`
- Modify: `OVP/VulkanClient/PostFX.cpp` (exposure log)

- [ ] **Inventory every producer of scene light.** For each, record:
  - pipeline and shader;
  - its units today and what physical value it should have;
  - which images it writes and their formats;
  - any constant tuned by eye.

  Known so far:
  - the sky: `milkyway.frag`, star sprites, nebulae, galaxies, the cosmic background, zodiacal light (`skyDarkGain`, `SkyAdapt`);
  - the Sun and star discs (`STAR_BRIGHTNESS` 20 in `Scene.h` and `VObjects.cpp`);
  - planets, the atmosphere and its LUTs (16-bit), clouds, rings, ring shadow;
  - city lights, airglow and aurora;
  - vessel meshes with their emissive textures and beacons (`VObjects.cpp:804`, tuned so the night sky didn't black out);
  - plumes (`FLAME_DISPLAY`), particles, fireballs (16-bit half-size buffers), plasma volume and trail, launch trails;
  - water, the black hole lens and disc, the relativistic Doppler pass;
  - RT lighting, SSR, AO;
  - the HUD and 2D overlays (after the tone curve: unaffected, but confirm).
- [ ] **Inventory the exposure special cases** in `VulkanClient.cpp`'s frame block:
  - `DAYLIGHT_MAX_EXPOSURE`, `NIGHT_MIN_EXPOSURE`, the night meter window, the flame share and `FLAME_DISPLAY` cap;
  - deck transmittance, the black hole disc's `minExposure` 1e-4, star-disc fill and `STAR_DISC_DISPLAY`;
  - the meter's `strength` 0.6, its black cut-off and `minLitFrac`.

  For each, write what physical situation it fakes and whether a camera with full compensation gives the same result unaided.
- [ ] **Reference scenes** (`Tests/Exposure/scenes`, built from existing scenarios where possible):
  1. sunlit DG in LEO against space (the reported shot);
  2. DG in Earth's shadow, Milky Way behind;
  3. Sun in view, 30° off axis;
  4. pure sky toward the galactic centre;
  5. lunar day surface;
  6. lunar night lit by earthshine;
  7. KSC at night with city lights;
  8. night launch (`fx_pad_night`);
  9. reentry plasma;
  10. Saturn in shadow (`Scenarios/Sky/In Saturn's shadow`);
  11. gas giant deck;
  12. black hole disc;
  13. a close star disc;
  14. daytime ground at Brighton Beach.
- [ ] **A real-world target per scene** (`Tests/Exposure/reference.md`): the scene luminance of its main subject in cd/m², and the EV100 a photographer would pick, with sources. Examples:
  - sunlit white about 4e4 cd/m², EV100 15–16;
  - full-earthshine lunar ground 0.05–0.1 cd/m²;
  - a Milky Way astrophoto at EV100 −8 to −9;
  - street-lit ground 1–20 cd/m².
- [ ] **Exposure log:** `ORBITER_VK_EXPOSURE_LOG=1` writes per frame the metered mean log luminance in scene units and as cd/m², the exposure as EV100, and the meter window. The audit runs every reference scene under the old model and records where it lands.
- [ ] Commit: "Exposure: audit of light producers and reference scenes".

### M1: The camera, on a 32-bit float scene image (behind `ORBITER_VK_CAMERA=1`)

**Files:** `VkContext.cpp` (scene format), `TAA.cpp`, `PostFX.{h,cpp}`, `Shaders/{adapt.comp,exposure.glsl,tonemap.frag,bloom*.frag}`, `Scene.cpp`, `VObjects.cpp`, `VulkanClient.cpp`, `GalaxySky.cpp`, `StarField.cpp`.

- [ ] **Range.** With the switch on, the scene image, the TAA history and the bloom chain become `R32G32B32A32_SFLOAT`. Check that FSR 3 and 4 accept it as input; if not, FSR is off in camera mode until M3.
- [ ] **Sky at physical brightness:**
  - the gain is `2.1e-11` per S10 (no `exp2(20.5)`) and `SkyAdapt` is not run;
  - the star sprites' scale is derived from the same constant;
  - the Enhanced mode is ignored with the switch on (D4: removed in M4).
- [ ] **Sun and star discs at physical luminance.** The Sun's mean disc luminance is 1.6e9 cd/m², about 4.0e4 scene units at 1 AU, with limb darkening. Other stars scale by their surface brightness. `STAR_BRIGHTNESS` goes.
- [ ] **Metering and adaptation:**
  - The histogram range covers log2 −40 to +16 in scene units: 256 bins of 0.22 stop, or a two-level histogram if the bins are too coarse.
  - `strength` 1 and key 0.18.
  - Limits from EV100 about −8 (D2: the brightest Milky Way at ~5 % of display white; fixed from the G1 sheets) to +22; the ND filter (D7) beyond, converted with the scene unit: EV100 = log2(L · 100 / 12.5), with L in cd/m² metered at key 0.18.
  - Adaptation per D3.
  - The black cut-off becomes "below the camera's floor"; the empty-space rule (`minLitFrac`) is kept: a camera's evaluative metering weights lit subjects over empty sky, and this is noted as such.
- [ ] **Glare as a lens point-spread function.** Bloom has no threshold: each level adds a fixed fraction of all light, with weights fitted to a published camera or eye PSF, near-field core plus wide halo, normalised so the total energy is conserved. The flare ghosts' strength becomes a fraction of the Sun's light, not a display level. Clamp before blurring (Review Focus 1).
- [ ] **Render the reference scenes** old against camera (`Tests/Exposure/sheets/`), with the exposure log beside each. List every producer that now looks wrong (expected: emissives tuned by eye).
- [x] **Gate G1:** answered 2026-12-16 (D9).
- [ ] ~~Gate G1~~ (as first written): publish the sheets to the user. The look of the camera model is approved, or adjusted within physics (limits, adaptation, PSF), before M2.
- [ ] Commit: "VulkanClient: camera exposure prototype (32-bit scene, physical sky and Sun, full-compensation meter, PSF glare)".

### M2: Emissives at their real luminance

- [ ] For every self-lit source in the M0 inventory, set its luminance from a measured or published value, and record the source in a comment:
  - city lights at their measured upward radiance (VIIRS night lights);
  - beacons and strobes (LED/xenon candela);
  - cabin windows and floodlights;
  - flames by propellant: hydrolox is faint in daylight and RP-1 soot is bright;
  - fireballs (blackbody at their temperature);
  - reentry plasma (spectral radiance of the shock layer);
  - lightning, aurora and airglow (about 1e-4–1e-3 cd/m² at the zenith seen from the ground; limb brightening seen from orbit);
  - earthshine and moonlight on surfaces (falls out of the lighting, check it).
  - (from D9's renders) the terrain on a moon's night side takes no earthshine: the lunar night scene shows the ship lit by Earth (`Scene::BodyShine`) on black ground;
  - (from G1) the lens veil from the Sun just off the frame (scene 03).
- [ ] **Re-decide each special case left from M0:**
  - The night launch's flame metering becomes a centre-weighted or highlight-protecting metering mode only if a real camera's evaluative metering would expose the same way. Otherwise it is removed, and the night launch looks as a camera would show it.
  - The gas giant deck, black hole disc and star-disc rules should fall out of full compensation; any that don't are argued in the audit spec.
- [x] **Gate G2:** answered 2026-12-17 ("Proceed" on the suggestions): the look at real brightness approved; glare stays 5 %; the night launch keeps the camera's own exposure (EV100 17.9), no highlight-protecting rule. Left as they were: gas-giant lightning, reentry plasma radiance (too uncertain), add-on lights (no unit in Orbiter). Add-on emissive textures take the same scale as stock meshes (`CamScale(7.5e-3)` in `mesh.frag`), so no per-mesh scale (Risks).
- [ ] ~~Gate G2~~ (as first written): sheets of every reference scene, the emissive changes listed with their sources.
- [ ] Commit per group of sources (sky, Sun and stars, planets and atmosphere, vessels, effects).

### M3: Range without the 32-bit cost (pre-exposure)

- [ ] **Measure** (native TAA in both modes: camera mode turns FSR off until pre-exposure) the 32-bit float cost on the `Tests/Bench` flights at 1440p and 4K. If it is within the +0.2 ms budget, stop here and keep 32-bit float; otherwise continue.
- [ ] **Pre-exposure:**
  - A frame constant `P` = the last frame's exposure (clamped), in a shared per-frame block. Every pipeline that writes scene light multiplies its output by `P` and clamps it to 6e4 (the M0 list is the checklist).
  - The histogram subtracts `log2 P`.
  - The tone curve applies `E / P`.
  - The TAA, SSR and RT histories are rescaled by `P / P_last`, and FSR's `preExposure = P`.
  - The existing exposure readers (plumes, RT shadow cut-off, plasma) take `P` with their current meaning.
- [ ] **Check:** pre-exposed 16-bit images against the 32-bit images of M2 match within 0.5/255 mean, and 2/255 at the 99th percentile, on every reference scene. Also check a scripted night→day jump (Earth's terminator crossing) leaves no ghost after 0.5 s.
- [x] Commit: "VulkanClient: pre-exposed scene light; 16-bit scene image" (0f8eccf6, 2026-12-17).
- **M3 results (2026-12-17):**
  - Measured first (native TAA, `-F`, 2 runs each): the 32-bit image cost +1.2 to +1.4 ms GPU at 1440p, +2.8 to +3.3 ms at 4K (post, upscale, effects, shimmer, sky about doubled): pre-exposure built.
  - P = a quarter of the display exposure (`Scene::PRE_EXP_WHITE`: 12 stops below white at full half-float precision, 17 above it); a write held below 3.2e4 by scaling the colour, not each channel (`preexp.glsl`: the tone curve keeps the hue of light far above white; a per-channel cap greyed the sunlit Earth in scene 02). The env probe stays in scene units (P 1). FSR 3/4 work with the camera again (`preExposure` = P). `ORBITER_VK_SCENE32=1` keeps the M2 path for comparison.
  - After: the format's cost is gone (those passes as in the old model). Against the old model at 1440p: AtmosQ +0.33 ms, DGHover +0.67, LaunchQ -0.69, NightCity -0.20 (4K: +0.71, +1.44, -0.89, -0.50; FSR 4 at 1440p alike). What is left is the camera's lighting, not the format: terrain +0.26 ms (also with ray tracing off; cause open, for M4) and DGHover's ray traced light shadows +0.43 ms (the shadow-ray cut is in displayed light: at the night exposure more of the real-brightness lights pass it).
  - 16-bit against 32-bit (TAA, frame 2400: tiles stream in wall time, so a faster run had fewer detailed tiles at frame 900): every scene's mean within 0.5/255 (largest 0.26). p99 above 2/255 in three: 06 (5; TAA's half-float history at flickering glints - identical with TAA off), 07 (3; floodlight point sprites reach the cap, their glare a little weaker; more headroom underflowed the dark ground and moved the meter), 12 (6; the accretion disc no longer clipped at `lenssky.frag`'s 65000 per channel: the 16-bit image is the truer one).
  - Night/day jump: an orbital sunrise and sunset at time warp 50 (exposure adapting in frame time): 0.5 s after each, 16-bit and 32-bit match (mean 0.01, p99 at most 1).
  - The old model unchanged (mean at most 0.11); focused tests 8/8; validation shows only messages also in the old model (FSR 4's cooperative-matrix SPIR-V, the TRANSFER_SRC barrier).

### M4: Remove the old model, settings, docs

- [x] Delete `skyDarkGain`, `skyDim`, `Scene::SkyAdapt` and `ORBITER_VK_SKY_GAIN`, and the special cases that M2 removed. Make `ORBITER_VK_CAMERA` the only path; remove the switch.
- [x] **Settings:**
  - the Enhanced sky mode is removed (D4): the `DisplayMode`, `EnhancedContrast`, `Saturation` and `Gain` keys in `Config/VK/Sky.cfg`, `SkySettings::enhanced`, the camera colour matrix path and `GfxSettings` `skyEnhanced`;
  - no exposure compensation (D5);
  - Orbiter's `CSphereBgIntensity` no longer scales the sky's brightness: it is physical.
- [x] **Tests:**
  - `Vulkan.ExposureCheck`: each reference scene's metered EV100 within ±0.5 EV of `reference.md`, and stable within 0.05 EV over 60 still frames;
  - `Sky.Check` reference values recomputed with reasons;
  - image tests that changed are updated with a before/after note.
- [x] **Docs:** the Vulkan client manual's exposure and sky sections; `Doc/` notes on the scene unit for add-on authors (emissive textures are now in scene units).
- [x] Full serial ctest; bench numbers against today.
- **M4 results (2026-12-17):** 579ea101 (code), 6ba7fd81 (tests), 6d86db6f (docs).
  - The camera is the only model; every CameraMode branch took the camera's side. The 14 reference scenes render as M3's camera did: mean diff at most 0.033/255, every EV the same. Bench: as M3's camera numbers (no code on the camera's path changed).
  - Settings: the Bloom slider (ignored by the camera) became Lens glare (`LensGlare`, PostFX glareShare, default 5 %). Automatic exposure off fixes the exposure at EV100 15. `ORBITER_VK_SCENE32=1` kept for comparisons.
  - Tests: `Vulkan.ExposureCheck` holds the approved EVs (`Tests/Exposure/expected.csv`, ±0.5 EV, still scenes within 0.05 EV over 60 frames). Several approved EVs are off `reference.md`'s rough targets (04, 07, 13); the reasons are in reference.md. `FloatingDeckView` uses a threshold relative to the clouds; `GroundMarkView` fixes its exposure, which weakens its night check. Sky.Check unchanged. Full serial ctest 428/428.
  - Docs: LAUNCHPAD.tex (sky section, exposure), ADVANCED_CFG.tex, `Doc/VulkanExposure.md`, TODO.md.
  - Not done: the scenario preview pictures (155) and the part bin pictures (about 119) are still the old exposure (audit T7, T8); left for the user's call.
- [ ] **Gate G3** (sheet sent 2026-12-17, artifact "Camera exposure G3"; questions: 01 earthshine side dark, 02 airglow too green, 04 Milky Way lost behind the sunlit DG, 06 rock glints, 08 night launch exposure against the photo): the final showcase sheet (the sky showcases, the DG in LEO, the night launch, the lunar night) beside the photographs they are judged against.
- [ ] Commit; ask the user about pushing and merging.

## G3 follow-ups (answered 2026-12-18: "Yes proceed with suggestions")

Branch pushed to origin (vk/camera-exposure). Merge into main after these, with a full serial ctest.

- [x] **G3.1 Earthshine on vessels** (01): the earthshine was right (0.23 of sunlight at a Sun 47° up); scene 01 sat past the terminator (Sun −4.6°, the Earth below in night: 0.001). Moved along its orbit (run.py EDITS): EV 14.4.
- [x] **G3.2 Airglow colour** (02): the cause was precision: AtmTonemap's 1 - e^-L in fp32 steps by 6e-8 and the night air's light is ~1e-7 scene units (channels on/off: neon, hard-edged; the sky from the night ground black). Series for small L; the sky-view table stores L x 4096 (fp16). Airglow now Gaussian layers (green 95 km, Na/OH 88 km, 630 nm 250 km), camera-like colours. Side effect: 07's night sky shows airglow, its frame meter opens 1.3 stops (EV −3.3); asked the user.
- [x] **G3.3 Galactic-centre showcase** (04): an off-frame Sun can't work (FOV 70°: corner 55° off axis; the subject meter still sees a lit side, the Sun's veil floods the frame), so the DG sits in Neptune's umbra 1e5 km out (Scenarios/Sky/Toward the galactic centre.scn): silhouette, frame metered, EV −8 (the reference target).
- [x] **G3.4 Rock glints** (06): not glints: pebble facets tilted towards a Sun 43° below the horizon took sunlight (~1e4 x the earthshine) on airless bodies. tile_main: sunT x smoothstep(-0.02, 0.01, Ng.L). Also the pebble tone mean weighted by positive height (latent blow-up).
- [x] **G3.5 Night launch** (08): kept at the camera's EV 17.9 (G2's decision; no suggestion to change it).
- [x] **Pictures:** 155 scenario previews and 119 part bin pictures re-rendered (4cbc981c). The night previews came out black (frame 240, the exposure still fading in over 20 stops): the exposure now snaps to its target for the first 0.5 s / 30 frames (bfbf96ec). Two new questions from the previews: City lights at night (the DG's own exhaust is metered, the city black) and the Sun's 5 % wide glare swamping Sun-facing scenarios (eclipses, Solar system).
- [x] Full serial ctest 428/428 (2026-12-18); merged into main (local); pushing main asked.
- [x] **G3b** answered 2026-12-18 (user): airglow - see Wikipedia "Airglow"; the galactic-centre scene must really be toward the centre, and the hull should show the light of the stars and the Milky Way; KSC at night has too much glare in the lights - simulate some of the eye's dynamic range instead of a pure camera model. City lights at night and the Sun's glare not answered (asked again).
  - [x] The eye's local adaptation (tonemap.frag, PostFX eyeStrength/eyeThreshold/eyeLevel; setting *Eye adaptation*, default 0.6; ORBITER_VK_EYE=s,T,level): the surround = the light as the lens spreads it (the glare image) plus the Sun's veil over the glare share (a wider surround, level 3, left a dark ring and a bright one around the Sun and lamps); where it shows above white, the place is dimmed by the excess^0.6, at most 8 stops. Day scenes unchanged (05, 14: mean 0.07/255). Lamps become points with small glows, floodlit ground keeps its texture; a faint haze remains at the wide glare levels.
  - [x] The night sky's light on vessels (SkyAmbient.{h,cpp}): mean + dipole of the baked Milky Way (32768 probe directions, read again for each new bake) and the catalogue stars brighter than the star limit (summed at start; far from there, the diffuse light times their share at the start); meshshade amb += SkyAmbient(N), less the nearby planet's disc. At the Sun: diffuse 2.6e-9 + stars 8.2e-10 scene units (a white hull ~1.4e-4 cd/m², the dark sky's level). ORBITER_VK_SKY_AMBIENT=scale (0: none).
  - [x] Toward the galactic centre: the DG 1,000 pc toward the centre (l 0, along the Sun-centre line), lit only by the sky; EV −8 (the limit).
  - [x] Airglow: zenith V = 22 mag/arcsec² from the ground (Wikipedia): the pseudo-continuum (warm, 2.7x the green line's luminance, the 88 km layer) added; below 85 km the glow is dimmed by the path's transmittance (at KSC's sea-level haze it now rises from the horizon to a peak about 20 degrees up). From orbit the limb band turned from green to cream: asked.
- [x] **G3c** folded into G4 below (city lights, the Sun's glare, the airglow colour answered there).

## G4: a cinematic picture (user, 2026-12-18/19)

The user: "we want a video game-esque lighting display where shadows are clearly shadows, light is bright with some grounding in real physics and systems ... pull back in certain areas to make the view more cinematic rather than purely physical". An independent review (out/lighting-review/REPORT.md, trial patch trials/01-cinematic-look-all.patch) found the lighting sound and the picture too physical: no print (mean at 0.104 of white, white never reached), cockpit 1-2 stops darker than outside, black vacuum shadows (D8), the camera exposing for the Sun's glare, the own flame metered at night. Answered 2026-12-19 "Proceed with recommendations": Picture style setting, Cinematic default; bolder than the trial, tuned by eye on a sheet; fill 3 %; stars beside sunlit ships stay black (D4 kept); night launch smoke down; reentry plasma thinned; airglow band green as photographed; the eye's night colour left to the camera. Branch vk/cinematic-look (from vk/camera-exposure).

- [x] *Picture style* (GfxSettings::pictureStyle, ORBITER_VK_PICTURE_STYLE=camera|cinematic, live): PostFX::Look/SetStyle. Cinematic: key 0.18, subject +0.3 stop, contrast 1.4 about mid-grey (gain held above 4 x grey; fading out within 2 stops of the EV floor), saturation 1.15, shoulder reaching white at 3 x white, highlight glow 0.3 (tonemap: 3 rings of 8 taps at 3/7/14 px of 1080 lines, excess over white compressed), fill 3 % of the sunlight at the vessel (meshshade; tiles 0.7 of it on the day side; none in eclipse), night bias 0.08 stop/stop below EV 10 (adapt.comp), glare 0.4 x the Lens glare setting with falloff 0.6, veil 0.25 x (0.5 %). ORBITER_VK_LOOK=key,contrast,saturation,fill,night,glow,subject,white overrides. Bolder than the trial (1.3 / white 4.6 / no glow): candidates cin1-cin4 on the everyday views (out/exposure/cin*), cin3 (contrast 1.6, white 2.2, subject +0.6) washed sunlit concrete and desert out; cin4 chosen.
- [x] Metering, both styles: the cockpit metered by the light on the vessel (dome facing back along the view; Scene::MeterSubject); the own flames not metered (City lights at night: EV 15.9 -> -1.0, the city seen); the Sun within ~50 degrees of the axis caps the exposure 3 stops past a sunlit white (ORBITER_VK_SUN_CAP; 03: blob in fog -> compact Sun on black).
- [x] Eye adaptation: soft knee half a stop each side of the threshold; glare downsample 13 taps instead of a 4x4 box (a bright light's glare had been a rounded square at night).
- [x] Night launch: the flame's light share on its smoke (SmokeShare GAIN) 5 -> 0.05 (it had clamped to 1: the smoke outshone the flame, EV 17.9, pad black); EV 14.4, flame dominant, towers seen. ORBITER_VK_SMOKE_GAIN.
- [x] Reentry: the plasma volume at half its light (ORBITER_VK_PLASMA_GAIN) and its soft cap in front of the hull at 1 x the intensity, not 5 x: the DG reads inside the sheath.
- [x] Airglow: the continuum yellow-green (0.62, 1, 0.42) as photographed, not cream.
- [x] expected.csv from a TAA run of the Cinematic default (reference.md: G4).
- [x] Gate: the sheet approved 2026-12-19 ("Looks good, proceed and push"); 155 previews and 119 part pictures re-rendered (b28279e6; Lunar transfer 1 gives no picture, as before); full serial ctest 428/428; merged into main and pushed.

## G5: lit surfaces in a dark picture (user, 2026-12-25)

The user, of the Cape at night: "looks better but buildings still seem overexposed. Any lit areas seem overexposed."

- [x] *Causes, measured.* (1) The meter's window ends at 95 % of the lit samples; a floodlit building is 1 to 5 % of a night view: not metered. (2) A base floodlight gave 100 times the light its own glow is drawn with: grass and aprons at 200 to 500 cd/m², the Assembly Building beside them at 0.1 to 0.26. (3) The print's contrast 1.4 doubles what is near white (without it the burnt share is about half); the glare and the highlights' glow add nothing.
- [x] *Lamps:* FLOOD_IRRADIANCE 0.01 -> 1e-4 of sunlight (76 lux at 80 m for a brightness of 6); the Assembly Building's lamps at 6 like all others (its walls about 6 cd/m²).
- [x] *Rule:* adapt.comp LitSurfaces, Look::litWhite; by area, by degrees, less for what is a small part of all that lamps light, over 0.06 cd/m² (windows, shops). Sunlit ground in mostly dark pictures (the Moon's poles, the terminator) under the same rule.
- [ ] *Strength:* moderate (0.5 of white, set) or strong (0.3): the user's choice; then expected.csv for 07 (3.20 or 3.93) and 15 at 2 s (-0.28 or 0.45).

## Risks

- **Many emissives tuned by eye will look wrong at once.** M2 exists for this, and the switch keeps the old look available until it's done.
- **Add-on meshes with emissive textures** assume today's display scale. M4 documents the scale; a per-mesh emissive scale may be needed for old add-ons (decide at G2). G2: none; the camera's emissive scale applies to every mesh.
- **The two-level histogram** may be needed if 256 bins over 56 stops are too coarse for a stable meter.
- **Performance of the PSF glare at wide radii:** reuse the existing downsampled bloom chain with new weights before adding levels.
