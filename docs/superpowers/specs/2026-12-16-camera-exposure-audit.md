# Camera exposure: audit of light producers and exposure special cases (M0)

Date: 2026-12-16. Branch `vk/camera-exposure` (from `sky/zodiacal-bright`, 7beba976).
Plan: `docs/superpowers/plans/2026-12-16-vk-camera-exposure.md`.
This is a code-reading audit only. Nothing was built or run for it, apart from the
numbers marked "measured", which come from the zodiacal-light investigation of the same
day (images in `out/zodiacal/`). Line numbers are for the committed tree at 05d502d9 (its code is that of 7beba976).
The uncommitted exposure log in `VulkanClient.cpp` comes after line 565 and does not
move any line cited here.

## Conventions

**Tags on values.**
- **[C]**: computed from the code's constants or from published constants.
- **[M]**: measured in a render or a log.
- **[P]**: a published value.
- **[E]**: an estimate, usually to within a factor of 2–10. Treat these as the
  starting point for the M2 source search, not as targets.

**Scene unit.** 1 = a sunlit white Lambertian surface at 1 AU = 4.0e4 cd/m² [P].
- An irradiance of 1 (`frame.sunColor` = 1) is about 1.26e5 lux (π × 4.0e4) [C].
- 1 S10 = 8.4e-7 cd/m² = 2.1e-11 scene units (`Scene.cpp:447-453`, comment and constant) [C].

**fp16 limits.**
- Largest value: 65504.
- Smallest normal: 6.1e-5. Below it values are subnormal and keep only `log2(x / 6e-8)` bits.
- Smallest subnormal: 6.0e-8. Anything below it becomes 0.

**Today's display path.**
- `display = Curve(scene × E)`, with `E = exp2(logExposure)` clamped to
  [minExposure, maxExposure] (`adapt.comp`, `tonemap.frag:81-86`).
- The scene image is `R16G16B16A16_SFLOAT` (`VkContext.h:271`). The backbuffer is
  `B8G8R8A8_SRGB` (`VkContext.h:269`, `VkContext.cpp:563`).

**Camera targets (plan D2).**
- L_max = 1.2 × 2^EV100 cd/m².
- At EV100 −8, L_max = 4.7e-3 cd/m² = 1.2e-7 scene units [C].
- At EV100 +17, L_max = 1.6e5 cd/m² = 3.9 scene units [C].

**Frame order** (`VulkanClient.cpp:462-588`):
1. shadows, prepass, environment probe;
2. `SkyAdapt` (`:475`) from the last frame's meter;
3. `pr->exposure = exposure × 2^le` (`:477`);
4. `Scene::Render` (`Scene.cpp:3129-3332`; its draw order is listed in §1.7);
5. `ResolveTemporal` (`Scene.cpp:3334-3379`: SSR store, then FSR 3/4 or TAA);
6. the exposure special cases (`:484-556`);
7. the Doppler setup (`:557+`);
8. `PostFX::Apply` (`:586`): histogram, adapt, bloom, tone curve;
9. `Render2DOverlay` (`:588`).

---

## 1. Producers of scene light

**Count.** There are 44 producers, P1–P44: 7 sky (P1–P7), 5 Sun and stars (P8–P12),
11 planets, atmosphere and clouds (P13–P23), 9 vessels and bases (P24–P32), 7 effects
(P33–P39) and 5 post / intermediate (P40–P44).

**Columns in each table.**
- **Where**: the pipeline or shader and its C++ owner.
- **Writes**: the images it writes and their formats.
- **Today**: its brightness units now, and the constants behind them.
- **Physical**: the value it should have, in scene units.
- **Exp?**: whether it reads an exposure value today.
- **fp16**: at physical values, without pre-exposure.

### 1.1 Sky

The whole sky is scaled by one gain:

`gain = skyDarkGain × 2^-skyDim × skySettings.intensity` (`Scene.cpp:3145-3148`)

- `skyDarkGain` = 2.1e-11 × 2^20.5 = **3.1e-5 per S10** (`Scene.cpp:447-453`; env
  `ORBITER_VK_SKY_GAIN`). That is 1.48e6 times the physical 2.1e-11 [C].
- `skyDim` comes from `SkyAdapt` (special case S15).
- `intensity` = `CSphereBgIntensity` / 0.3 (`SkySettings.cpp:24,47`).
- Enhanced mode multiplies a further `2^EnhancedGain` (`Scene.cpp:3149-3153`, D4).

| # | Producer | Where | Writes | Today | Physical | Exp? | fp16 |
|---|---|---|---|---|---|---|---|
| P1 | Milky Way diffuse light (stars below the point limit, dust, nebulae, galaxies, clusters) | `milkyway.frag` (`:40-55`); `GalaxySky::Render` `GalaxySky.cpp:1012-1028`, pipeline `:593/602`. Bake: `sky_bake.comp`, `GalaxySky.cpp:438` | Bake cube 1024² `R16G16B16A16` in **S10 per band**, clamped at **60000 S10 per band** (`sky_bake.comp:160`). Scene image | S10 × `bandColour` (`GalaxySky.cpp:271-287`) × gain. North galactic pole 28.9 S10 → 9.0e-4 at full dark adaptation; Baade's window 1091 S10 → 3.4e-2 [C, values from `Tests/Sky/reference.txt:8,11`] | Pole 6.1e-10 (2^-30.6), Baade's window 2.3e-8 (2^-25.4) [C] | Yes, indirectly: the meter drives `skyDim` (S15) | **Underflows to 0** at every physical value [C] |
| P2 | Zodiacal light | `zodiacal.comp:48`; `Zodiacal.cpp`; sampled in `milkyway.frag:46` | Cube 128² `R16G16B16A16` in S10/4096 (`Zodiacal.h:26`, 7beba976) | As P1. The model is within 13 % of Leinert, +26 % at 30° elongation [M] | 60–200 S10 far from the Sun → 1–4e-9 [C]. Up to about 1.6e6 S10 next to the Sun [M] → 3.4e-5 | As P1 | Far: underflows. Near the Sun: subnormal [C] |
| P3 | Extragalactic / cosmic background | `cosmicbg.frag:43` (clamp 65000); `GalaxySky::RenderBackground` `GalaxySky.cpp:1036`, `bgPipe` `:606`; drawn only where the Doppler factor is above 1.5 (`Scene.cpp:120,3172-3178`) | Scene image | S10 × gain. At rest about 1/30 of the darkest sky (`Scene.cpp:120`) | About 2e-11 at rest [C] | As P1 | Underflows unless strongly Doppler-boosted |
| P4 | Point stars (the 3D catalogue) | `StarField::Render` `StarField.cpp:536-556`, called at `Scene.cpp:3193`; `starfield.vert/.frag/.glsl` | Scene image | Flux × gain / pixel solid angle (`sprite[3]`). PSF σ 0.6 px (`StarField.cpp:30`). **Its own glare PSF**: σ {0.0035, 0.018} × height (`StarField.cpp:33`), shares (0.08, 0.02) (`starfield.glsl:36`), cut where fainter than `GLARE_MIN` 1 S10 (`starfield.vert:39`). `intensity` does not scale it (`Scene.cpp:3193` passes `gain` alone) | Peak pixel, at 1440p and 60° FOV: Sirius about 2.1e-4, a V = 8 star about 3.4e-8 [C] | As P1 | Bright stars are fine. **Stars fainter than about V 7.5 underflow** [C] |
| P5 | Black hole lens: the sky through it, the lensed stars, the accretion disc | `lenssky.frag` (disc `:86-92`; output clamp 65000 `:218,226`); `lens_stars.comp:57` (clamp 65000); `BlackHoleLens::Render` `BlackHoleLens.cpp:617-633`, called at `Scene.cpp:3156` | `map` and `fine` `R32G32B32A32`, `overlay` and `fineOverlay` `R16G16B16A16` (`BlackHoleLens.cpp:273-277`). Scene image | The sky as P1, through `DisplayParams` (`GalaxySky.cpp:1030-1034`, so Enhanced applies here too). The disc is its Planck radiance relative to the Sun's surface × **`STAR_BRIGHTNESS` (20)** / gain (`BlackHoleLens.cpp:622`) | Disc at 1e5–1e7 K: visible surface brightness about T/5772 times the Sun's (Rayleigh–Jeans) → 7e5–7e7 [E] | Yes: S4 (`LensDisc`) | **The disc overflows** (clamped at 65000 today). The sky underflows as P1 |
| P6 | Relativistic sky (the bands Doppler-shifted per pixel) | `relsky.glsl`, inside `milkyway.frag:40-46` | Scene image | As P1, the bands shifted | As P1 × the Doppler boost | As P1 | As P1 |
| P7 | Enhanced sky tone (D4: removed) | `milkyway.frag:48-53`, `lenssky.frag:67-71` | – | Pivot 300 S10 × gain (`GalaxySky.h:58`), contrast 2, highlights 20, saturation 1.8 | – | – | – |

### 1.2 Sun and stars

| # | Producer | Where | Writes | Today | Physical | Exp? | fp16 |
|---|---|---|---|---|---|---|---|
| P8 | Star disc (the Sun and every other star drawn as a body) | `star.frag` (output clamp 65000 `:262`); `Scene::DrawStar` `Scene.cpp:3678`; colour × `STAR_BRIGHTNESS` at `VObjects.cpp:4968` | Scene image | **20 for every star**, whatever its temperature or surface brightness. The colour comes from `StarDiscRGB`; granulation, spots and limb are in `star.frag`. The constant is defined twice: `Scene.h:372` and `VObjects.cpp:2731` | Sun: mean 4.0e4 (1.6e9 cd/m²) [P], centre about 4.8e4 [E, limb darkening]. **2000 times today's 20** [C]. An A star about 2–10 times the Sun's, an O/B star 30–100 times [E] | No. S10 reads it (`STAR_BRIGHTNESS`) | The Sun fits, with about 25 % headroom. **Stars hotter than about 6500–7000 K overflow** [E] |
| P9 | Glow billboards around a star body | `VPlanet::RenderGlow` `VObjects.cpp:4996-5015`; `STAR_GLOW` 2, `STAR_GLOW_SIZE` 6 radii, `STAR_GLOW_MIN_ANGLE` 0.02 rad (`VObjects.cpp:2732-2734`). Reach from `StarGlowSize` and `STAR_GLARE_REACH` 0.12 (`Scene.h:383-388`) | Scene image. `glowTex` is `RGBA half` (`Scene.cpp:430-440`) | Colour × 2 × fade: **fake glare**, a stand-in for bloom | None: a lens PSF should make it (M1) | No | – |
| P10 | Near stars (other systems' suns as points and glows) | `Scene::RenderNearStars` `Scene.cpp:1793-1855`: `STAR_GLOW` 2 (`:1797`), × `STAR_BRIGHTNESS` (`:1814`), billboards with `GlowTex` (`:1852`); drawn twice (`:3257`, `:3283`) | Scene image | As P8 and P9 | A point of the star's flux, spread by the PSF | No | Fine as points |
| P11 | Lens flare ghosts | `tonemap.frag:62-85`; `flareStrength` 0.05 (`PostFX.h:31`) | Backbuffer, after the tone curve | **Display-referred**: divided by the exposure, "displayed the same at any exposure" (`tonemap.frag:84`). Shown where `SunVisible` = `smoothstep(1.5, 3.0, m × exposure)` (`:59`) | A fraction of the Sun's light (the plan's M1) | Yes | – |
| P12 | Sunlight as a light source | `lightScale` `Scene.cpp:2500-2508` → `frame.sunColor` | Frame UBO | **1 for any flux down to `NEAR_FLUX` = 1e-4** (100 AU) (`Scene.h:380`): **no 1/r² falloff** from Mercury to 100 AU. Near a star × up to 10 (`:2508`); from an accretion disc × up to 3 (`:2505`) | Flux relative to 1 AU: Saturn 0.011, Neptune 1.1e-3, Pluto 6e-4 [C] | No, but the comments call it "the exposure adapted to it" (`:2502-2507`) | Fine |

### 1.3 Planets, atmosphere, clouds

| # | Producer | Where | Writes | Today | Physical | Exp? | fp16 |
|---|---|---|---|---|---|---|---|
| P13 | Atmosphere: sky, aerial perspective, sky veil | `Atmosphere.cpp`, `atmosphere.glsl`. LUTs `R16G16B16A16` (`Atmosphere.cpp:84` `LUT_FORMAT`; `:1563`), `R16G16_SFLOAT` (`:896`) | LUTs; scene image | Sky radiance scale **`sunIntensity` 6.0**; the comment says "physically about pi" (`Atmosphere.h:189`; used `Atmosphere.cpp:1395`, env `ORBITER_VK_SKY_INTENSITY`). `sunTint` has luminance 1 and does not scale with flux | π: **today is 1.91× too bright** [C] | No | LUTs are normalised: fine. The dark night sky is subnormal or underflows |
| P14 | Airglow (Earth's OI 557.7 nm shell, 90–100 km) | `atmosphere.glsl:228-247`: `(0.25, 1, 0.35) × path[m] × 6e-9 × strength`; strength 1 for Earth (`Atmosphere.cpp:713`), set at `:1397` | Scene image | Zenith (path 10 km): luminance 4.7e-5 = 1.9 cd/m². Limb from orbit (chord 720 km): 3.4e-3 = 136 cd/m² [C] | 250 R at the zenith [P, typical] = 4.8e-5 cd/m² = 1.2e-9. Limb about 3.5e-3 cd/m² = 8.7e-8 [C; 1 R at 557.7 nm = 1.93e-7 cd/m²]. **About 4e4× too bright** [C] | No | Underflows (zenith) or subnormal (limb) |
| P15 | Aurora (green 115 km, red 210 km, an oval and its rays) | `atmosphere.glsl:249-285`: `sum × ds × 3e-7 × strength`; strength `Atmosphere.cpp:714-718`, env `ORBITER_VK_AURORA` | Scene image | A curtain about 30 km deep → about 9e-3 = 360 cd/m² [E, from the shader constants] | IBC III (100 kR) = 1.9e-2 cd/m² = 4.8e-7. IBC IV = 0.19 cd/m² [C]. **About 1e4× too bright** [E] | No | Subnormal |
| P16 | Cloud shell (Earth, Mars, Venus, Titan) | `Clouds.cpp`: shell `brightness × π` (`:488`) | `OUT_FORMAT` `R16G16B16A16` half-res (`Clouds.cpp:27`) → composite (`cloudcomp.frag`) | **`brightness` 2.0**, "sun irradiance scale" (`Clouds.h:110`): **2×** [C] | 1 | No | Fine by day. Moonlit clouds are subnormal |
| P17 | Gas-giant clouds | `ggclouds.comp`; `ggDepth` R32 (`Clouds.cpp:389`) | As P16 | As P16 | As P16 | No (S3 adds exposure in the deck) | As P16 |
| P18 | Gas-giant lightning | `ggclouds.comp:805-814` (`FlashLight`): scale **1.2e10**, "a flash outshines the dim depths". Energy per metre comment at `Clouds.cpp:768` | Into P17 | Arbitrary, tuned by eye | Published optical energies (Juno, Galileo) per flash → radiance: to be derived in M2 [unsure] | No | Unknown |
| P19 | Rings, and their shadow | `ring.frag` (sunlight × the texture's reflectance K1, phase and slab model), `ringshadow.frag` (a transmittance) | Scene image | Physical relative to sunlight; no tuned scale found | As drawn, given P12 | No | Fine |
| P20 | Terrain, planet spheres, water (lit) | `tile_main.glsl`: `frame.sunColor` (`:942`, `:954`); night-side ambient **`ambNight` 0.15** (`:930`); water sun glint `SpecularBRDF × π` (`:1088`); sky ambient (`:1132`) | Scene image | Sunlit: physical relative to P12. Ambient: see S18 | – | No | Glint: GGX at small `roughS` (`:1087`) with the Sun as a point can exceed 65504 [E, check]. The physical glint is at most F × the disc's luminance ≈ 0.02 × 4e4 = 800 [C] |
| P21 | City night lights (texture) | `tile_main.glsl:1032`: `lights × night × tile.params.y`; `params[1]` = 1, or the cloud layer's alpha (`PlanetSurface.cpp:2438`); point grid `LIGHT_CELL` 28 m, `LIGHT_AVG` 160 (`:1012`) | Scene image | The night texture straight into scene units: texel 1 = 4e4 cd/m² | VIIRS bright city cores 100–300 nW/cm²/sr ≈ 0.25–0.75 cd/m² = 6e-6–2e-5 [P / E conversion]. **About 1e4–1e5× too bright** [E] | No | Subnormal (6e-6 sits just above 6e-8: about 7 bits) |
| P22 | City lamps (light on the ground), roof-carpet windows, lamp sprites | `CITY_LAMP_IRR` **0.3** of sunlight (`tile_main.glsl:612,685`); `cityEmis` 0.04 (`:674`, added at `:946`); sprites `LAMP_GLOW` **6** (`CityField.cpp:49`, `:555`) via `Scene::DrawLamps` (`Scene.cpp:916`) with `glowTex` | Scene image | 0.3 × 1.26e5 lux = 3.8e4 lux. Windows 0.04 = 1600 cd/m². Sprites 6 = 2.4e5 cd/m² | Street lighting 10–30 lux [P] → **1e3–4e3× too bright**. Lit-window average 10–50 cd/m² → windows 30–160× too bright [E]. A sprite is a point light's PSF: it becomes a point source of the lamp's candela [E] | No | Subnormal at physical |
| P23 | Buildings (base kit, cities): lit windows and doors | `building.frag`: `WIN_LUM` **0.25** (`:79`, `:248-250`); door 0.6 (`:142`); `sf.emis` added `:348` | Scene image | Windows 0.25 = 1e4 cd/m²; doors 0.6 = 2.4e4 | Lit window from outside 10–100 cd/m² = 2.5e-4–2.5e-3 [E]. **100–1000× too bright** | No | Fine (normal range) |

### 1.4 Vessels and bases

| # | Producer | Where | Writes | Today | Physical | Exp? | fp16 |
|---|---|---|---|---|---|---|---|
| P24 | Mesh, lit (PBR) | `mesh.frag` | Scene image | Physical relative to P12 and the local lights | – | No | Fine |
| P25 | Mesh emission: material emissive, emission maps (`MAP_EMIS`, `MAP_NIGHT`), unlit groups (`GRP_NOLIGHT`) | `mesh.frag:125-128` (unlit: the texture as is), `:172` (`emissive × texel`), `:181` (emission map × `draw.light.w` at night); set at `Scene.cpp:3446-3447,3563` | Scene image | Orbiter's 0–1 material values as scene units: **up to 4e4 cd/m²** | Cockpit displays and panels 100–1000 cd/m² = 2.5e-3–2.5e-2 [P / E]. **40–400× too bright at 1** [E]. Add-on meshes: the plan's M4 doc note | No | Fine |
| P26 | Aerodynamic heating glow of the hull | `mesh.frag:186-197`: `0.5 × t² × f`, at most 0.5 | Scene image | At most 0.5 | Hull at 1600–1900 K, ε about 0.8: about 6 [E, from a 1900 K blackbody ≈ 3e5 cd/m²]. **About 10× too dim** at peak | No | Fine |
| P27 | Interior light spill and cabin glass glow | `INTERIOR_SPILL` 0.5, `_REACH` 4, `INTERIOR_GLASS_GLOW` 0.6 (`VObjects.cpp:2727-2729`; `:2790-2803`); added to the emissive at `Scene.cpp:3470` | Scene image; local light list | The glass emits 0.6 × the light colour = up to 2.4e4 cd/m² | Lit cabin seen through glass 10–200 cd/m² [E]. **100–1000× too bright** | No | Fine |
| P28 | Orbiter light emitters (spot and point lights of add-ons) | `VObjects.cpp:2790-2803`; `lights.glsl:24-41,70-87` (attenuation capped at 1) | Local light list | Orbiter's colour × intensity as irradiance in sunlight units at attenuation 1. Orbiter defines no unit | Whatever the add-on means: an intensity in cd and a scale for it are needed [unsure] | No | Fine |
| P29 | Beacons: their light and their sprites | Light: colour × `BEACON_LIGHT_INTENSITY` **0.8**, half at `BEACON_LIGHT_REACH` 8 × size (`VObjects.cpp:2723-2724`, `:2912-2920`). Sprites: colour × `BEACON_GLOW` **3**, at least 0.002 rad (`:2730`, `:3586-3602`) | Local lights; scene image | Light 0.8 of sunlight near the lamp: about 1e5 lux at 3 m → about 1e6 cd [E]. Sprites 1.2e5 cd/m² | Anti-collision strobes about 400–2e4 cd peak [P / E]. **Light 50–2000× too bright**. Sprite: a point source + PSF | No | Fine |
| P30 | Base lights: runway and approach glows, car lamps, floodlights | Glow sprites bright **4** (`VObjects.cpp:4601,4604-4605`), floods **2 + 10 × facing** (`:4611`), size clamped by `LIGHT_GLOW_MIN/MAX_NDC` (`:4003,4593`). Flood light **`FLOOD_IRRADIANCE` 0.01** (`:4009`, `:4546`) | Scene image; local lights | Flood light: 1260 lux per unit of colour; config colour 6 → about 2900 lux at 100 m (`out/fx-audit/N2-night.md`) | Stadium / pad floods 1000–3000 lux [P]: **the flood light is already about right** [E]. The sprites are PSF stand-ins | No | Fine |
| P31 | Reentry plasma: shell and volume | `Plasma.cpp:23` `INTENSITY` **2.6** ("the sunlit hull's, about"), `:27` `VOL_INTENSITY` 1.0; `plasma_vol.frag`; `FIELD_FORMAT` `R16G16B16A16` (`Plasma.cpp:34`) | Scene image; field atlas | 2.6 at peak heating, face-on | Shock-layer spectral radiance at 7 km/s: to be found (Starship and Hayabusa footage suggest 0.1–10) [unsure] | Shutter blur only: time-based (`Plasma.cpp:442-448`), not the exposure value | Fine |
| P32 | Plasma wake particles and plasma trail | Wake: `e.alpha = 0.06 k² × alphaScale`, emissive (`VObjects.cpp:804`): "brighter, it took the auto exposure down – the night sky went black". Trail: `l.alpha = 0.15 × …` (`VObjects.cpp:832`), `PlasmaTrail.cpp:207-220`, `plasma_trail.frag` | Scene image | Tuned **against the meter** | As P31 | Indirectly (tuned to the meter) | Fine |

### 1.5 Effects

| # | Producer | Where | Writes | Today | Physical | Exp? | fp16 |
|---|---|---|---|---|---|---|---|
| P33 | Engine plumes as drawn | `plume.frag`, `plume.glsl`; class table `Plumes.cpp:34-73`. Half-res layers: `HALF_FORMAT` `R16G16B16A16` (`Plumes.h:164`; `Plumes.cpp:675-677`); targets {`sceneFormat`, R8 reactive} (`Plumes.cpp:346`). `HOT_LENGTH` 25 (`Plumes.cpp:246`) | Scene image, reactive mask, half-res layers | Drawn radiance `1.1 × (0.5 core × coreB + 0.35 outer × outerB)`: solid ≈ 4.7, kerolox ≈ 1.8, hydrolox ≈ 0.18 + diamonds [C]. `BRIGHTNESS` key (`Config/VK/Plumes/README.txt`) | Solid (alumina 2400–3000 K): 100–400. Kerolox (soot 2000–2300 K): 12–50. Hydrolox: 3e-3–3e-2 (nearly invisible by day). Methalox: 1e-2–1e-1. Ion: about 1e-4 [E; 2042 K blackbody = 6e5 cd/m² (the old candela definition) [P]]. **Solid 20–80× and kerolox 7–30× too dim; hydrolox about 10× too bright** | **Yes**: veil and highlight roll-off (S21), `wz` (`plume.frag:128`); exposure pushed at `Plumes.cpp:1197` | Solid at physical fits (below 65504) |
| P34 | Engine plumes as lights | `lightRadiance` (`Plumes.h:66-74`): solid 300, kerolox 150, hypergolic 60, methalox 40, rcs 30, hydrolox 20, plasma and ion 0 ("as drawn") (`Plumes.cpp:54-67`); scaling `Plumes.cpp:1071-1095`. Smoke `SmokeShare` gain **5** (`VObjects.cpp:2970-2980`) | Local lights | **Not the drawn radiance**: drawn 4.7 against a light of 300 for a solid motor [C] | Drawn and light should be one value (the plan's M2) | No | Fine |
| P35 | Particles: smoke, dust, steam (lit); fire and sparks (emissive) | `Particles.cpp` (16 image formats, all `R16G16B16A16` or R16G16: e.g. `:639,763,1293-1301,1327,2038`); `gpuparticle.frag:110` (lit), `:150-159` (fire glow **4.5 → 3.0** by age); `SMOKE_EXTINCTION` 0.2 (`Particles.cpp:47`); `contrailNight` (`Scene.cpp:2608`) | Scene image; volumes; sprite targets | Lit: physical relative to P12. Fire: × 3–4.5 | Fire: as P36 | No | Fine |
| P36 | Crash fireballs, crash fires, explosion flashes | `fireball.glsl:54-75` `FbPlanck`: luminance 1 at 2100 K, steep below, **held to about 1.6 above** (roll-off `1 + 0.6(1 - e^…)`). `Fireball.cpp` grids `R16G16B16A16` (`:38-39`, `:278`, `:417-419`). Emissive particle fire and flash: `CrashFire.cpp:107-158`, `VObjects.cpp:1370-1371,1998-2023,2119-2256` | Scene image; half-res; 3D grids | Up to 1.6 | 2100 K blackbody ≈ 8e5 cd/m² = 21; flash 2500+ K: 50–200 [E]. **10–100× too dim**, and the cap squashes the hot cores | Screen share feeds S8 (`Fireball.cpp:701`) | Fine at physical |
| P37 | Launch smoke trails, contrails, scorch, shimmer | Particles (P35); `scorch` (lit decal); shimmer (refraction only, no light) | Scene image | Lit | – | No | Fine |
| P38 | Night-smoke ambient floor | `NIGHT_SMOKE_LIGHT` 0.45 × 0.01 (`Scene.cpp:2614-2615`) | Frame UBO | A floor so that smoke is seen at night | Moonlight or starlight [E] | No | – |
| P39 | Environment probe (reflections) | `EnvProbe.cpp:45-58`: face and cube in `sceneFormat` | Cube `R16G16B16A16` | Copies the scene | – | No | As the scene |

### 1.6 Post and intermediates (they carry light, they don't make it)

| # | Image | Where | Format | Note |
|---|---|---|---|---|
| P40 | TAA history | `TAA.cpp:15` | `R16G16B16A16` | To be rescaled by `P / P_last` in M3 |
| P41 | SSR colour; FSR 3/4 output | `SSR.cpp:22`; `Fsr.cpp:19`, `Fsr4.cpp:21` | `R16G16B16A16` | **FSR `preExposure` = 1.0 hard-coded** (`Fsr.cpp:251`, `Fsr4.cpp:318`) |
| P42 | RT lighting: visibility, light factors; AO | `RTLighting.h:20-21` (VIS `R16G16B16A16`, LIGHT `R8G8B8A8_UNORM`); `AO.cpp:113-114` (`R32_SFLOAT`) | – | Factors, not radiance: unaffected. `shadowCut` reads the exposure (S22) |
| P43 | Doppler pass (relativistic view) | `doppler.frag:33-41`, `doppler.glsl:55-80` (Planck at `T × D`); `PostFX.cpp:129,413,438` | `relImg` `R16G16B16A16` | Brightness forward rises about as D⁴ [E]: the Sun overflows at D ≳ 1.2, the sky stays below range |
| P44 | Bloom chain; tone curve; histogram | `PostFX.cpp:21` (`BLOOM_FORMAT` `R16G16B16A16`), threshold `PostFX.cpp:380`; `tonemap.frag:30-38`; `histogram.comp`, `exposure.glsl` (bins log2 −12…+8 scene units) | `R16G16B16A16`; buffer | **The histogram cannot see the physical sky**: below 2^-12 everything goes to bin 0 [C]. The plan needs −40…+16 |

### 1.7 Draw order in `Scene::Render` (`Scene.cpp:3129-3332`)

1. Galaxy, or the lens; the cosmic background; stars (P1–P6, P4).
2. Atmosphere update (P13).
3. Far planets, sky veil, planets (P13, P19, P20).
4. `RenderNearStars(false)` (P10).
5. Opaque objects (P20–P30).
6. Sky (sky last).
7. Lens gas (P5).
8. Scorch.
9. Cloud composite (P16, P17).
10. `RenderNearStars(true)`: glare (P9, P10).
11. Transparent pass.
12. Shimmer.
13. Plumes at half resolution.
14. Plasma begin and draw (P31).
15. Fireballs: compute, then render.
16. Plumes draw (P33).
17. Plasma draw.
18. Trails (P32).
19. Particles: volume, screen smoke (P35).
20. Fireballs draw (P36).
21. Particle streams, vessel particles, crash fires, retired particles.

**2D (HUD, panels, MFDs, markers).** Drawn after the tone curve (`VulkanClient.cpp:586-588`), so the exposure does not touch it. Confirmed by the order. The panel relight (`Draw2D.cpp:23,87,280,326`) takes its light in display units from the vessel side. That holds as long as P12 stays 1 at the camera. If M2 brings back 1/r² sunlight, the relit panels need the same scale.

---

## 2. Exposure special cases

**Count.** 30 special cases: 14 remove, 5 keep (S13 and S27 keep one half and remove the other), 11 unsure.

"Full compensation" means the plan's camera: strength 1, key 0.18, limits from EV100 −8 to +17.

| # | Special case | Where | What it fakes | Verdict |
|---|---|---|---|---|
| S1 | `DAYLIGHT_MAX_EXPOSURE` 1.3: the upper exposure limit blends from 4 down to 1.3 with `CameraSunlight` | `VulkanClient.cpp:433,485-486` | A photographer exposing for sunlight ("sunny 16"): a dark subject in sunlight, such as the ocean from orbit, stays dark | **Unsure (G1).** An averaging camera at key 0.18 lifts a sunlit ocean (albedo 0.06) about 1.6 stops over "sunny 16". Real ISS photos look like the old model. Needs a G1 sheet of the ocean from orbit |
| S2 | Default `maxExposure` 4 (at night) | `PostFX.h:48`; `VulkanClient.cpp:486` | The eye or camera never opens far, so night scenes stay dark | **Remove**: replaced by the EV100 −8 limit (D2) |
| S3 | Deck transmittance: `maxExposure = max(…, 4 + 4(1 − dt))` | `VulkanClient.cpp:489-490` | Adapting deep in a gas giant's clouds, but "not fully" | **Remove**: falls out of full compensation, given the EV −8 floor |
| S4 | Black hole disc: `minExposure` 1e-4, `adaptStrength` 0.9 | `VulkanClient.cpp:492,506-507` | Adapting down to the disc | **Unsure.** The disc (7e5–7e7, P5) needs EV100 of about 34–41 to show detail [C]. The plan's +17 limit blows it out. Keep a filter-like extension or accept the blow-out (G1) |
| S5 | `NIGHT_MIN_EXPOSURE` 0.15; `minExposure` blends from 0.15 up to 0.6 with sunlight | `VulkanClient.cpp:434,506`; `PostFX.h:54` | Lit scenes at night (flames) can stop down, but not much | **Remove**: the meter's range covers it |
| S6 | `adaptStrength` 0.6 (exposure follows only 60 % of the metered change) | `VulkanClient.cpp:507`; `PostFX.h:54`; `PostFX.cpp:476-482` | The eye's partial adaptation: night stays dark, day stays bright | **Remove** (plan: strength 1) |
| S7 | Night metering window 0.4–0.9, against 0.5–0.98 by day | `VulkanClient.cpp:435,518-521`; `PostFX.h:58` | A night photo exposed below the brightest lights | **Unsure (G2)**. Fold it into the M2 metering-mode decision |
| S8 | `meterFlames`: the brightest share of the image (plume solid angle + 0.6 × fireball screen share) left out of the meter, times night | `VulkanClient.cpp:522-531`; `Plumes.cpp:1107-1123`; `Fireball.cpp:701` | Exposing for what the flames light, not for the flames | **Unsure (G2)**, per plan M2: keep only as a highlight-protecting or centre-weighted mode that a real camera has |
| S9 | `FLAME_DISPLAY` 3: caps `maxExposure` at 3 / `FlameRadiance` | `VulkanClient.cpp:436,532-543` | The flame core blown out at 3 × white at night | **Remove** once P33 is physical: a blown core then falls out. Re-check the night launch at G2 |
| S10 | Star-disc fill: from 0.02 to 0.10 rad, the exposure blends to `STAR_DISC_DISPLAY` (0.9) / (20 × max channel) | `VulkanClient.cpp:437,497-500,544-555` | The eye adapting to a big star disc, so the photosphere detail shows | **Unsure.** Full compensation shows the disc's detail only if the upper limit reaches about EV100 30 for the Sun (`L/0.9 = 1.2 × 2^EV`) [C], 2^13 above the plan's +17. Same decision as S4 |
| S11 | Key 0.45 | `PostFX.cpp:476` | A bright display (lit white near full) | **Remove** (plan: 0.18) |
| S12 | Black cut-off `darkLogLum` −8, `minLitFrac` 0.02 | `PostFX.cpp:481`; `adapt.comp` | Empty space must not open the exposure when something lit is in view | **Keep** `minLitFrac`: evaluative metering weights the subject (plan M1). The cut-off becomes "below the camera floor" |
| S13 | Histogram range log2 −12…+8; centre weighting 1–4 | `exposure.glsl` (`LOG_LUM_MIN`, `LOG_LUM_RANGE`); `histogram.comp` (`w = 1 + 3 × …`) | – / centre-weighted metering | **Range: remove** (widen to −40…+16). **Weighting: keep**: real centre-weighted metering |
| S14 | Adapt speed up 3.0 / down 1.2 | `PostFX.cpp:479` | The eye's asymmetric adaptation | **Remove**: D3 sets 1–2 s each way |
| S15 | `SkyAdapt` (threshold −5, 2 stops per stop, at most 16, rates 2.0 / 0.3) and `skyDarkGain` 2^20.5 | `Scene.cpp:2270-2280`, `:447-454`, `:3145`; `Scene.h:599-600` | The dark-adapted eye; the sky dimmed by lit objects in view | **Remove** (plan M1/M4) |
| S16 | Sunlight held at 1 out to 100 AU (`NEAR_FLUX`) | `Scene.cpp:2500`; `Scene.h:376-380` | A camera exposed for the local sunlight at any distance | **Unsure (G1).** Physical 1/r² plus full compensation looks the same for the lit subject. But the sky then gains 2^6.5 against it at Saturn (90×) and 2^10.7 at Pluto [C]. That is the right look for a camera, but a visible change. The relit panels (§1.7) depend on it |
| S17 | Near-star (×≤10) and accretion-disc (×≤3) light compression | `Scene.cpp:2502-2508` | Adapting to a big bright source | **Remove**: falls out of full compensation; it only needs range (32-bit or pre-exposure) |
| S18 | Ambient floor `a0 = max(0.01, AmbientLevel/255 × 0.5)` | `Scene.cpp:2538-2539` | Fill light in shadow. Orbiter's "ambient light level" user option | **Unsure.** 0.01 is 400 cd/m² on white in shadow, against about 6e-5 cd/m² from starlight: about 6e6× [E]. It is the user's core option (`CFGPRM_AMBIENTLEVEL`). Under a camera it lights the night ground and shadows far above anything physical |
| S19 | Night-side ambient share 0.15 (terrain and particles) | `tile_main.glsl:930`; `Scene.cpp:2605` | Moonlight and starlight on the night side | **Unsure (G1)**: replace with the Moon's real illuminance (full moon 0.25 lux [P] → 2e-6) or keep as a user fill |
| S20 | `NIGHT_SMOKE_LIGHT` and `contrailNight` floors | `Scene.cpp:2608,2614-2615` | Smoke visible at night | **Remove** with S18 and S19, or derive from them |
| S21 | Plume veil (`VEIL` 6, `VEIL_FROM` 1) and highlight roll-off (`KNEE` 1, `SOFT` 1.5) in **display units** | `plume.frag:105-124`; exposure pushed at `Plumes.cpp:1197` | Glare hiding what is behind a bright flame; a blown core that still shows its streaks | **Keep, re-expressed** (plan Review Focus): the veil becomes the PSF's job once bloom is physical. The roll-off is a display-side trick: **unsure** whether it survives the PSF (G2) |
| S22 | RT `shadowCut` 0.002 / exposure | `RTLighting.h:45-49`; `RTLighting.cpp:217`; `Scene.cpp:2899` | Skip shadow rays for lights too faint to see (a performance cut) | **Keep**: a legitimate display-level cut. Must read the new exposure with the same meaning |
| S23 | Plasma wake brightness tuned so the meter did not drop | `VObjects.cpp:804` | – (a workaround) | **Remove**: set from P31's physical radiance in M2 |
| S24 | `SmokeShare` gain 5 | `VObjects.cpp:2970-2980` | Smoke at the flame's end still glows, as in photos | **Unsure (G2)**: re-check once P33 and P34 are one value |
| S25 | Star glow billboards and glare reach (`STAR_GLOW`, `STAR_GLOW_SIZE`, `STAR_GLARE_REACH`, `StarGlowFade`) | `VObjects.cpp:2732-2734,4996-5015`; `Scene.cpp:1797,1852`; `Scene.h:383-391` | Bloom around the Sun and stars | **Remove**: the PSF bloom of M1 replaces it |
| S26 | The star field's own glare PSF | `StarField.cpp:30-33`; `starfield.glsl:36`; `starfield.vert:39` | A lens PSF for stars | **Unsure (G1)**: either it **is** the PSF for stars (then the bloom must skip them) or it goes. Keeping both doubles the halo |
| S27 | Minimum sprite sizes (beacons 0.002 rad; base lights `LIGHT_GLOW_MIN/MAX_NDC`) and the sprite brightness constants (`BEACON_GLOW` 3, base glow 4, floods 2–12, `LAMP_GLOW` 6) | `VObjects.cpp:2730,3593,4003,4593,4601-4611`; `CityField.cpp:49` | Point lights seen from afar, plus their glare | **Keep the minimum size** (a pixel-coverage floor, not exposure), but drive the brightness from candela. **Remove** the glow constants |
| S28 | Bloom threshold 1.2 in display units | `PostFX.h:28`; `PostFX.cpp:380` | Only blown-out light glows | **Remove** (M1: a thresholdless PSF). Latent bug: with auto exposure on it divides by `2^le` but not by the manual `exposure`, which plumes and RT do include (`VulkanClient.cpp:477`). Harmless today, since `postfx->exposure` is never set from 1 |
| S29 | `SunVisible` = `smoothstep(1.5, 3.0, m × exposure)` and the flare divided by the exposure | `tonemap.frag:47-59,82-85` | Flare shown only when the Sun is blown out, at a constant display strength | **Remove** (M1: flare ghosts as a fraction of the Sun's light) |
| S30 | Fireball luminance held to about 1.6 above 2100 K | `fireball.glsl:54-75` | Hot cores not washing the ball to cream | **Unsure (G2)**: the plan puts fireballs at blackbody; the comment says a pale cream appeared when it was not held |

The plan asks for the shutter blurs in plumes and plasma (`Plumes.cpp:1000`, `Plasma.cpp:442-448`). Both use **time** (frame steps), not the exposure value, so neither is a special case. Keep them.

---

## 3. What D4 removes (the Enhanced sky mode) and what M4 removes with it

**Count.** 29 items: 7 config / documentation, 11 code paths, 6 environment variables,
5 old-model items. Item 12 under code paths is a note on what stays.

**Config and documentation**
1. `Config/VK/Sky.cfg:11-15` (the `DisplayMode` comment and key).
2. `Config/VK/Sky.cfg:17-24`: `EnhancedContrast` 2.0 (`:21`), `EnhancedHighlights` 20 (`:22`), `EnhancedSaturation` 1.8 (`:23`), `EnhancedGain` 1 (`:24`), and their comment.
3. `Config/VK/Sky.cfg:9`: the `CSphereBgIntensity` description "its brightness (0.3: as measured)". It stops scaling the sky (M4).
4. `Doc/Orbiter User Manual/LAUNCHPAD.tex:293`: `DisplayMode` and the Enhanced keys.
5. `Doc/Orbiter User Manual/ADVANCED_CFG.tex`: mentions auto exposure or `CSphereBgIntensity` (found by search; check the wording).
6. `OVP/VulkanClient/TODO.md`: mentions auto exposure (found by search).
7. `GfxSettings.cpp:165`: the in-game description "Realistic: as the dark-adapted eye sees it. Enhanced: …".

**Code paths**
1. `SkySettings.h:25-29`: `enhanced`, `contrast`, `highlight`, `saturation`, `gain`; `:36` (the env comment).
2. `SkySettings.cpp:64-68` (Sky.cfg parsing), `:76-78` (`enhanced = Gfx().skyEnhanced`), `:83-86` (env), `:90` (log).
3. `GfxSettings.h:50` `skyEnhanced`.
4. `GfxSettings.cpp:53` `SKY_CHOICES`; `:164-168` (the `DisplayMode` item); `:191`, `:209`, `:267`, `:390` (the special `skyEnhanced` branches in `Values`, `Load`, the env override and `Set`). The settings UI loses an item, so every index after it moves.
5. `GalaxySky.h:46-58`: the Display struct's `contrast`, `highlight`, `saturation`, `camera`, and `PIVOT_S10`. `:80` `DisplayParams` tone. `:163` `cameraColour`.
6. `GalaxySky.cpp:288-304`: the camera colour matrix (positive Gaussian R/G/B filters).
7. `GalaxySky.cpp:1021,1023`, `:1033-1034`, `:1044`: the `dsp.camera ? cameraColour : bandColour` switch and the `tone` push constants.
8. `milkyway.frag:7-11` (comment), `:48-53` (the tone block); the push-constant `tone` field.
9. `lenssky.frag:67-71` (the tone block); `BlackHoleLens.h:137` (the `tone` field of `DrawParams`); `BlackHoleLens.cpp:623`.
10. `Scene.cpp:2276`: `SkyAdapt`'s boost, Enhanced gain part.
11. `Scene.cpp:3149-3153`: the Enhanced overrides of the Display.
12. `GalaxySky.cpp:271-287` `bandColour` stays. It is the CIE 1931 → sRGB colorimetric mapping, white-balanced to the Sun. Photopic, with no Purkinje shift or scotopic desaturation anywhere in the client (a search for scotopic, Purkinje, mesopic and desaturat finds nothing). **D1 therefore needs no colour change.** A colour-corrected camera targets the same colorimetry.

**Environment variables**: `ORBITER_VK_SKY_MODE`, `ORBITER_VK_SKY_CONTRAST`, `ORBITER_VK_SKY_HIGHLIGHTS`, `ORBITER_VK_SKY_SATURATION`, `ORBITER_VK_SKY_ENHANCE` (`SkySettings.cpp:83-86`, `GfxSettings.cpp:164`). Not D4, but M4: `ORBITER_VK_SKY_GAIN` (`Scene.cpp:451`).

**Old-model items removed in M4 with it**
1. `skyDarkGain` and `skyDim` (`Scene.h:599-600`).
2. `Scene::SkyAdapt` (`Scene.cpp:2270-2280`) and its call (`VulkanClient.cpp:472-476`).
3. `skySettings.intensity` scaling the sky (`Scene.cpp:3148`; `SkySettings.cpp:24,47`).
4. `Scene::SkyBoostStops` (`Scene.h:428`, the coordinator's uncommitted exposure log uses it).
5. The special cases marked "remove" in §2.

---

## 4. Tests and references tuned to the old look

**Count.** 12 items: 3 pixel-threshold tests, 3 tests with no look dependence, 6 image sets, notes and baselines.

| # | Test or reference | What ties it to the old look | Risk |
|---|---|---|---|
| T1 | `Vulkan.GroundMarkView` (`Tests/Vulkan/GroundMarkView.py:20-75`) | **Absolute 8-bit thresholds**: a marker is `p[0] > 150, p[1] > 100, p[2] < 90` (`:27`); white road `min > 200` (`:49`); band/ground ratio 0.6–0.96 (`:65`). Daylight, sky off (`GroundMarkView.cmake:5`) | High: key 0.45 → 0.18 alone moves every pixel by −1.3 stops at equal metering [C]; the daylight cap (S1) going changes it again [E] |
| T2 | `Vulkan.FloatingDeckView` (`Tests/Vulkan/FloatingDeckView.py:18-24`) | Grey `sum(q) > 210`, spread < 20 | Medium |
| T3 | `Vulkan.KitArtView` (`Tests/Vulkan/KitArtView.py:19-24`) | A frame "black" if its mean is below 20; change threshold 45 | Low to medium |
| T4 | `Sky.Check` (`Tests/Sky/reference.txt`; `Scene.cpp:485-525`; `Tests/CMakeLists.txt:2111-2123`) | The bake's **S10** values and the zodiacal light against the measured: physical units, not display | **Unaffected**, unless the bake gets the zodiacal `STORE_SCALE` fix for the `sky_bake.comp:160` clamp (then the check divides) |
| T5 | `Lens.Check` (`Tests/CMakeLists.txt:2126-2135`) | Geodesics against the core: geometry only | Unaffected |
| T6 | `Vulkan.SkyJumpView` (`Tests/Vulkan/SkyJumpView.cmake`) | Only a pass line and frame count, no pixels | Unaffected |
| T7 | Scenario preview images: 155 jpgs (commit cf34b04f), from `Utils/ScenarioShots/render.py` (frame 240 "the exposure adapted", `:32`). Includes `Scenarios/Sky/*.jpg` (the 4 sky showcases) | Rendered with the old model and the dark-adapted sky | Re-render at M4 |
| T8 | Part bin pictures: `Parts/Stock/pictures/*.jpg` and `Parts/Shapes/pictures` (`Utils/PartKit/shapetiles.py`), about 119 images | Old exposure. The emissive and plume parts change most | Re-render engine and light parts at M4 |
| T9 | `out/fx-audit/N2-night.md` (not in git): S8, S9 and floodlight tuning targets ("the hull from below ~80/255, the pad cloud within ~10 %"; `VulkanClient.cpp:510-517` cites it) | Display-level targets under S7–S9 | Superseded by `Tests/Exposure/reference.md` |
| T10 | The night launch look approved against photos (memory: commit 1b1426f1); plume pass db99493f / 84acc984 (veil and roll-off, S21) | Approved under the old exposure | G2 sheet |
| T11 | Showcase / glare sweep artifacts (visual polish pass), zodiacal `out/zodiacal/` sheets | Old model | G3 sheet replaces them |
| T12 | `Tests/Bench` (`compare.py`, `budget.py`) | No pixels, but `shadowCut` (S22) depends on the exposure, so RT cost moves with it | Re-baseline at M3 |

These run with `ORBITER_VK_SKY=0` and only check UI state, not pixels: Input, Launchpad, Creator and Panels (`Tests/CMakeLists.txt:1348-1560,1720+`). They are unaffected. `Vulkan.Fsr3` and `Vulkan.Fsr4` (`Fsr4Test.cmake:14`) check that FSR runs, not the look.

---

## Summary for the plan

**The largest offenders against physical, as factors** (most work in M2):
1. Airglow, about 4e4× [C].
2. City lights, 1e4–1e5× [E].
3. Aurora, about 1e4× [E].
4. City lamp irradiance, 1e3–4e3× [C].
5. Beacon light, 50–2000× [E].
6. Building, window and cabin emission, 1e2–1e3× [E].
7. Mesh material emissive at 1, 40–400× [E].
8. The ambient floor, about 6e6× on a shadowed white surface [E]. A user setting (S18).

**Too dim:**
1. The Sun and star discs, 2000× [C].
2. Solid and kerolox flames as drawn, 7–80× [E]. Their light values (P34) are already near physical.
3. Fireballs, 10–100× [E].
4. Hull heating glow, about 10× [E].

**Already about right:** the zodiacal light, Milky Way bake units (S10), the flood light (`FLOOD_IRRADIANCE`), planetshine, rings, the lit surfaces relative to sunlight.

**Range** (for the M1 32-bit / M3 pre-exposure decision):
- **Underflow at physical values:** the whole diffuse sky, faint stars, airglow, the cosmic background.
- **Subnormal:** city lights, aurora, earthshine on the Moon (0.05–0.1 cd/m² → 1.3–2.5e-6 [C]), moonlit Earth.
- **Overflow:** stars hotter than the Sun, the black hole disc, a forward Doppler-boosted Sun, possibly the GGX water glint.
- The histogram (−12…+8) misses the sky entirely.

**Surprises**
1. Sunlight does not fall off inside 100 AU (S16). This is a look decision, not a range one.
2. The plan's +17 EV upper limit cannot show the star-disc photosphere or the black hole disc. Those need about EV 30 and 34–41 (S4, S10). Either extend the limit, which acts like a solar filter, or keep two special cases.
3. The plumes' drawn radiance and light radiance are separate numbers 60× apart for a solid motor (P33/P34).
4. `sky_bake.comp:160` has the same 60000 S10 per-band clamp that greyed the zodiacal light. Today it can bind in nebula cores and near clusters.
5. The star field has its own glare PSF (S26), which will double with a PSF bloom.
6. FSR `preExposure` is hard-wired to 1.
7. `VObjects.cpp:804` is the reentry plasma wake, not a beacon (the plan's list calls it a beacon).
8. The plan's "camera colour matrix" removal is safe: the Realistic path is already colorimetric (no eye model to undo for D1).
