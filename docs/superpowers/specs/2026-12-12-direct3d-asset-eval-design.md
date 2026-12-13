# Direct3D-V3 asset evaluation: design

Date: 2026-12-12. Status: draft for approval.

## Intent

Find out whether the Direct3D-V3 image-to-3D model gives Orbiter **faster, cheaper authoring
with better silhouettes** than the current scripted Blender assets. The user's goal is that pair,
not photorealism and not replacing the procedural pipelines for their own sake.

Three asset areas are tested:

1. Ground scatter (rocks on Moon / Mars / Earth; small asteroids count here too).
2. Building kit (base-builder modules from `Utils/BaseKit`, city-style buildings).
3. Hero assets, as an experiment: a ship part, a small ship hull, a large asteroid.

The outcome is a **report with side-by-side renders and a go / no-go per area**, plus the
working tool chain if it is worth keeping. Nothing ships into the game in this project.

## Goals

- Run Direct3D-V3 locally on the AMD RX 9070 XT (16 GB, RDNA4, gfx1201) through ComfyUI's
  native nodes (Comfy-Org/ComfyUI PRs #18144, #18397, merged 2026-12-09 / 12-12).
- A scripted pipeline: coarse mesh + conditioning image -> ComfyUI (Direct3D-V3 refine) ->
  high-poly GLB -> Blender (decimate to game budget, UV unwrap, bake normal/AO from the
  high-poly, apply existing CC0 kit materials) -> `.msh` + textures in the formats the Vulkan
  client already loads.
- Compare each generated asset with its current procedural counterpart, rendered in-game.
- Measure: human minutes per asset, machine minutes per asset, triangle count, VRAM peak,
  failure rate, and silhouette quality judged from renders.

## Non-goals

- No changes to `ScatterAssets.cpp`, `CityKit`, `Utils/ScatterAssets`, `Utils/BaseKit`
  outputs, or any shipped mesh. Generated assets stay in `out/`.
- No texture generation model (Direct3D-V3 makes geometry only; texturing uses the existing
  CC0 materials and bakes).
- No upstream (CUDA) pipeline, no ROCm port of upstream, no cloud GPUs.
- No VecShape / from-scratch generation: native ComfyUI only refines a coarse mesh.

## Anti-goals (failure even if it technically works)

- Assets that need hand sculpting or hand retopology per asset: that is not cheaper authoring.
- Licence-tainted output: anything conditioned on a non-commercial model (e.g. the Qwen research
  licence used by upstream's default path) or on images we cannot redistribute.
- Assets that blow frame or memory budgets (scatter LOD tiers, RT 16-bit index limit, mesh
  groups < 65k vertices).
- Installing GPU/Python stacks into the repo or system Python.

## Constraints

- Environment lives outside the repo: `~/ai/ComfyUI` with its own venv, ROCm PyTorch.
  Weights: Comfy-Org/Direct3D-v3 `*_1.1_*_int8_convrot` stages (about 1.6 GB each) plus
  `clip_vision/dino_v3_vit_h_bf16`. Disk is fine (615 GB free).
- Unknowns to settle first: whether the native nodes run on ROCm (comfy-kitchen `sol_attn`
  reportedly has a HIP binding; the TRELLIS2-derived decode path is unverified) and how slow it
  is. Reference: a 16 GB laptop RTX 3080 took about 9 min per asset at 1024, 7.5 GB peak (int8).
- Licences: Direct3D-V3 code and weights MIT. The DINOv3 encoder has Meta's own licence:
  read it before any output is considered shippable, and record the finding in the report.
- Asset rules from earlier projects still hold for anything that later ships: Blender + CC0,
  sources in a credits file, `.msh` format, DXT/BC5 textures, no Git LFS.
- Offscreen Vulkan renders only (`ORBITER_VK_OFFSCREEN=1` + screenshot/exit env vars), with
  the GPU memory cap / watchdog habits from earlier render work.
- Max 2 agents at once.

## Approaches

1. **ComfyUI native nodes, locally on the 9070 XT (chosen).** Free, repeatable, scripted
   through the ComfyUI HTTP API. Coarse meshes come from our own Blender generators, which suits
   the goal: authoring stays scripted and the model adds silhouette detail. Risks: the ROCm path
   is unproven, it is slow, and there is no from-scratch generation.
2. Rented cloud NVIDIA GPU with the upstream pipeline (includes VecShape). Rejected for now:
   it costs money and sends data out. **Fallback** if (1) fails on ROCm or hero assets prove to
   need from-scratch generation; needs the user's approval before use.
3. Port upstream to ROCm. Rejected: custom CUDA extensions and FlashAttention make it too much
   work for an experiment.

## Design

### Stage 0: feasibility gate (stop and report if it fails)

First read the DINOv3 licence (minutes, before any install). If it bars redistributing
outputs or commercial use, stop and bring it to the user before spending more effort.

Install ComfyUI + ROCm PyTorch in `~/ai/ComfyUI`, download the weights, and run the
Direct3D-V3 example workflow on one coarse rock at 512 and 1024. Record VRAM peak and time.
Stop and bring the user the error and the cloud fallback if it does not run on ROCm within
about half a day of fixes, or if it runs but one 1024 refine takes over 60 minutes.

### Pipeline (`Utils/AssetGen/`, committed; outputs in `out/assetgen/`, ignored)

- `comfy_refine.py`: queues a workflow JSON through the ComfyUI API with a coarse mesh and
  image, collects the GLB, and logs time, VRAM peak and settings to a JSON sidecar.
- `prep_coarse.py` (Blender): exports a coarse mesh from an existing generator
  (`Utils/ScatterAssets/rocks.py`, `Utils/BaseKit/blender_kit.py`) or a simple blockout script,
  and renders the clay / normal views the model wants as conditioning when no other image is used.
- `bake_game.py` (Blender): decimates the high-poly to the target budget (scatter: the existing
  lod0/1/2 tiers; kit pieces and heroes: the budget of the asset they would replace), unwraps,
  bakes normal + AO from the high-poly, assigns existing CC0 kit materials, and exports `.msh`
  plus DXT / BC5 textures in the layout the client already loads.
- Comparison renders: the scatter gallery (`ORBITER_VK_SCATTER_GALLERY`, `VkTest/gallery_*.scn`)
  for rocks; small `VkTest` scenarios that place a base `MESH` object for kit pieces and heroes.
  Each generated asset is rendered next to its procedural counterpart under the same light.

### Conditioning images

The model adds the detail that its image shows, so a clay render of a bare blockout adds little.
Sources, in order of preference:

1. **Public-domain NASA imagery** (Apollo rock photos, Curiosity / Perseverance ground shots,
   asteroid images such as Bennu, Itokawa, Eros) for rocks and asteroids: redistributable.
2. **Detailed renders from our own Blender scripts** (a higher-detail version of the coarse
   piece) for kit pieces and ship parts: fully ours.
3. **A local image model only if it is permissively licensed** (Apache-2.0 / MIT weights),
   recorded per asset. No non-commercial or research-only models.

### Test set (about 14 assets)

| Area | Assets | Coarse source | Image source | Compared with |
|---|---|---|---|---|
| Scatter | 3 Moon rocks, 3 Mars rocks | `rocks.py` shapes | NASA photos | shipped `rocks.py` rocks (`Meshes/Scatter`), same lod tiers and per-body atlas |
| Scatter | 2 small asteroids (1-10 m) | blockout | NASA asteroid images | Moon rock set |
| Kit | 2 base modules (hab, corridor node) | `blender_kit.py` | detailed renders | current kit pieces |
| Kit | 2 standalone base buildings (Earth launch-complex structure, e.g. a service tower or hangar) as base `MESH` objects | blockout | detailed renders / photos | nearest existing base mesh |
| Hero | 1 engine / RCS pod part | blockout | detailed render | none (look only) |
| Hero | 1 small ship hull | blockout | detailed render | DG silhouette, look only |
| Hero | 1 large asteroid (km scale, mesh only) | blockout | NASA imagery | none |

### Kit pieces keep the kit contract

Generated base modules must stay drop-in: same file name, origin, front and footprint
(`footprints.json --check`), and the same snaps, lights and collision proxies (reused from
the original piece). The coarse input is the kit piece itself, so drift should be small. Any
repair work is counted in human minutes. Materials: the kit's tiling world-unit materials stay,
and the model's detail is kept as geometry. One module is also tried with a unique baked
texture set (normal + AO) to show what baking adds and what it costs in texture memory.

City buildings (`CityKit`) are out: they are parametric shapes stretched by the vertex shader
with shader-drawn windows, so a fixed mesh cannot slot in.

### Verdict rules

- Baseline for "cheaper": the human time to get the same new look by the current route,
  meaning writing or extending a procedural Blender generator for that asset type. Re-running
  an existing script is not the baseline (it costs almost nothing per asset once written).
- Practical speed: up to 15 machine minutes per 1024 asset is fine for unattended batches.
  15-60 minutes is noted as a cost. Over 60 minutes is a stop (see stage 0).
- Failure rate: each asset is generated 3 times (3 seeds), which also gives a timing spread.
  More than 1 unusable result in 3 counts against the area.
- Silhouette quality: the report recommends a call, and the user decides from the renders.

### Report

A published report artifact (private until the user shares it): side-by-side renders per asset,
the metrics table, licence notes (DINOv3, image sources), what broke, and a go / no-go per area
with the next step for each go (for example: "scatter: add a generated-rock layer to
`Utils/ScatterAssets` behind a flag"). A memory note records the outcome and the traps.

## Decided by the user

- Goal: faster, cheaper authoring with better silhouettes.
- Areas: building kits, ground scatter, experimental hero assets (ships, parts, asteroids).
- Approach 1: ComfyUI native nodes on the local AMD GPU.

## Calls made by Claude (correct any)

- Report + throwaway outputs; no in-game integration in this project.
- Environment in `~/ai/ComfyUI`; scripts in `Utils/AssetGen/`; outputs in `out/assetgen/`.
- int8 v1.1 weights; 1024 as the working resolution, 1536 tried once.
- Conditioning image sources and the "permissive only" rule above.
- The test set above (about 14 assets, 3 seeds each) and its sizes.
- City buildings swapped for standalone base buildings (CityKit cannot take fixed meshes).
- Kit modules stay drop-in with tiling materials; one module also gets a baked-texture trial.
- Verdict thresholds (15 / 60 machine minutes, 1-in-3 failures) and the DINOv3 licence check first.
- Half-day bound on getting ROCm to work before falling back to the user.

## Left to the builder

- Exact workflow JSON (the KSampler / CFG settings from the PR are the start point).
- Decimation and bake settings; texture sizes within the existing atlas conventions.
- Which NASA images are used (public-domain sources only, logged per asset).
