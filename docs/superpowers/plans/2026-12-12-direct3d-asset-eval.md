# Direct3D-V3 Asset Evaluation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Decide, with renders and numbers, whether Direct3D-V3 (ComfyUI native nodes, local AMD GPU) gives faster, cheaper authoring with better silhouettes for scatter rocks, base-kit pieces and hero assets.

**Architecture:** Coarse meshes from the existing Blender generators (or small blockouts) plus a conditioning image go through a ComfyUI workflow driven over its HTTP API; the high-poly GLB comes back into Blender, is decimated, unwrapped and baked to `.msh` + DDS, and is rendered offscreen in the Vulkan client next to the procedural original. Everything generated stays in `out/assetgen/` (gitignored); only the scripts are committed.

**Tech Stack:** ComfyUI (mainline, PRs #18144/#18397) + ROCm PyTorch in `~/ai/ComfyUI`; Python 3 stdlib (`urllib`, `json`, `unittest`); Blender (`/snap/bin/blender`, background mode) with `Utils/ScatterAssets/assetlib.py`, `Utils/BaseKit/kitlib.py`, `Utils/BlenderMsh/orbiter_msh.py`; Vulkan client offscreen screenshots.

**Spec:** `docs/superpowers/specs/2026-12-12-direct3d-asset-eval-design.md`

## Global Constraints

- GPU: AMD RX 9070 XT, 16 GB, RDNA4 (gfx1201). No CUDA. No system-wide Python or GPU packages; everything in `~/ai/ComfyUI/venv`.
- Weights: Comfy-Org/Direct3D-v3 `diffusion_models/direct3d_v3_1.1_{512,1024,1536}_int8_convrot.safetensors` and `clip_vision/dino_v3_vit_h_bf16.safetensors`.
- Working resolution 1024; 1536 tried once (one asset, one seed).
- Every test-set asset is generated with 3 seeds.
- Stop rules: the DINOv3 licence bars redistributing outputs or commercial use, ROCm does not run within about half a day of fixes, or one 1024 refine takes over 60 minutes: stop and report to the user (cloud fallback needs their approval).
- Verdict thresholds: up to 15 machine minutes per 1024 asset fine, 15-60 a noted cost; more than 1 unusable result in 3 seeds counts against the area.
- Conditioning images: public-domain NASA imagery, our own Blender renders, or a local image model with Apache-2.0/MIT weights only; each source logged.
- No change to shipped outputs: `Meshes/`, `Textures/`, `Config/`, `Utils/BaseKit/kit_lights.json`, `Utils/BaseKit/kit_snaps.json`, `footprints.json` stay byte-identical (`git status` clean outside `Utils/AssetGen/` and the one `rocks.py` guard).
- Offscreen renders only: `ORBITER_VK_OFFSCREEN=1`, `ORBITER_VK_SCREENSHOT=<png>`, `ORBITER_VK_SCREENSHOT_FRAME=N`, `ORBITER_VK_SCREENSHOT_EXIT=1`, `--fixedstep=0.02`, `ORBITER_VK_FRAMETIME=0.016`, absolute `--scenariox` path; one Orbiter session at a time; `ulimit -v 12000000`; check MemAvailable >= 6 GB first.
- Renders run from an isolated run directory (`out/assetgen/rundir`), never by editing the build tree in place (ctest and other runs share `out/build/linux-x64-headless-release`).
- Max 2 agents at once. Branch `direct3d-asset-eval`; no merge to main without asking.

## Review Focus

1. ComfyUI not running, or dying mid-batch (ROCm crash, OOM) -> `comfy_refine.py` fails that seed with a clear error in its sidecar and goes on with the next; a batch never hangs forever (timeout). Test in Task 2.
2. A generated mesh that is broken (empty, non-manifold blobs, floating islands, wildly off scale) -> `bake_game.py` rejects it with a reason and the run marks the seed "unusable" rather than writing a bad `.msh`. Test in Task 4.
3. A refined kit piece whose footprint drifts past the kit tolerance (0.5 m, height 10 %) -> reported as a failed drop-in by `msh_check --bounds-json`, counted in human repair minutes, never silently accepted. Test in Task 5.
4. A group over 65 535 vertices or over the triangle budget (16-bit RT indices) -> `msh_check --budget` fails the asset. Test in Tasks 4 and 5.
5. Running `blender_kit.py`'s `main()` with `--out` still rewrites `Utils/BaseKit/kit_lights.json` and `kit_snaps.json` -> the coarse export must call the asset builders directly and leave those files untouched. Test in Task 3.

---

### Task 1: Stage 0 gate: licence, ComfyUI on ROCm, first refine

**Files:**
- Create: `Utils/AssetGen/README.md` (setup steps actually used, ROCm versions, traps)
- Create: `Utils/AssetGen/workflows/refine.json` (ComfyUI API-format workflow)
- Create (ignored): `out/assetgen/stage0.md` (licence finding, timings, VRAM, errors)

**Interfaces:**
- Produces: `workflows/refine.json` in ComfyUI *API* format, with these node titles (`_meta.title`) that later code looks up: `AG_MESH` (the node loading the coarse mesh; input holding the file name), `AG_IMAGE` (LoadImage), `AG_SEED` (the KSampler of the first stage; `seed`), `AG_RES` (the node that selects the 512/1024/1536 stage chain; a single widget or the set of upsample nodes, documented in README), `AG_SAVE` (the node saving the GLB; `filename_prefix`).

- [ ] **Step 1: Read the DINOv3 licence** (https://ai.meta.com/resources/models-and-libraries/dinov3-license/). Write to `stage0.md` whether outputs may be redistributed and used commercially, quoting the clauses. If not: stop here and report to the user.
- [ ] **Step 2: Install** ComfyUI mainline (at or after the PR #18397 merge, 2026-12-12) into `~/ai/ComfyUI`, venv with ROCm PyTorch wheels for gfx1201 and comfy-kitchen. Verify: `~/ai/ComfyUI/venv/bin/python -c "import torch; print(torch.cuda.is_available(), torch.cuda.get_device_name(0))"` prints `True` and the RX 9070 XT.
- [ ] **Step 3: Download the weights** listed in Global Constraints into `ComfyUI/models/diffusion_models/` and `models/clip_vision/`.
- [ ] **Step 4: Run the PR's example refine workflow** (lcm, 15 steps, cfg 1, CFG Override 4 over 0.1-0.9) in the UI on one coarse Moon rock exported by hand from Blender, at 512 then 1024. Record wall time and VRAM peak (`/sys/class/drm/card*/device/mem_info_vram_used`, polled) in `stage0.md`. Expected: a GLB in `ComfyUI/output/`. If it fails on ROCm, spend up to about half a day on fixes (attention fallback, decode path); if still failing, or a 1024 refine > 60 min: stop and report.
- [ ] **Step 5: Export the working workflow in API format** to `workflows/refine.json`, setting the `AG_*` titles above. Write `README.md`: install commands, launch command (`~/ai/ComfyUI/venv/bin/python main.py --listen 127.0.0.1 --port 8188`), versions, traps met.
- [ ] **Step 6: Commit** `Utils/AssetGen/README.md` and `workflows/refine.json` ("AssetGen: ComfyUI Direct3D-V3 setup on ROCm, refine workflow").
- [ ] **Step 7: Report the gate result to the user** (licence, works / not, minutes per asset, VRAM) before Task 2.

### Task 2: ComfyUI client and batch refine CLI

**Files:**
- Create: `Utils/AssetGen/comfy_client.py`
- Create: `Utils/AssetGen/comfy_refine.py`
- Test: `Utils/AssetGen/test_comfy_client.py` (stdlib `unittest`, no server needed)

**Interfaces:**
- Consumes: `workflows/refine.json` titles from Task 1.
- Produces:
  - `fill_workflow(template: dict, mesh: str, image: str, seed: int, res: int, prefix: str) -> dict` (deep copy; raises `KeyError` naming any missing `AG_*` title; `res` in {512, 1024, 1536} else `ValueError`).
  - `class ComfyClient(base_url: str, timeout_s: float)`: `upload(path: str) -> str` (server file name), `queue(workflow: dict) -> str` (prompt id), `wait(prompt_id: str) -> dict` (history entry; raises `TimeoutError` after `timeout_s`, `RuntimeError` with the node error text if the prompt failed), `fetch_outputs(history: dict, dest_dir: str) -> list[str]`.
  - `class VramSampler(read: Callable[[], int], period_s: float = 0.5)`: context manager; `.peak_mb -> float`. Default reader sums `mem_info_vram_used` over `/sys/class/drm/card*/device/`.
  - CLI: `python3 Utils/AssetGen/comfy_refine.py --mesh M --image I --seeds 1 2 3 --res 1024 --out DIR [--server http://127.0.0.1:8188] [--timeout 5400]` writes `DIR/<stem>_r<res>_s<seed>.glb` and a sidecar `.json` per seed: `{"mesh", "image", "seed", "res", "ok": bool, "error": str|null, "time_s", "vram_peak_mb", "workflow_sha1"}`. Exit 0 if any seed succeeded, else 1.

- [ ] **Step 1: Write failing tests:** `test_fill_sets_inputs` (mesh, image, seed, prefix land in the `AG_*` nodes; template unchanged), `test_fill_missing_title` (`KeyError` mentions `AG_SEED`), `test_fill_bad_res` (`ValueError` for 768), `test_vram_peak` (fake reader yielding 100, 900, 300 -> `peak_mb == 900`), `test_batch_continues_after_failure` (fake client whose `wait` raises `RuntimeError` for seed 2: sidecars for seeds 1-3 exist, seed 2 has `ok: false` and the error text, exit code 0), `test_batch_timeout` (fake `wait` raising `TimeoutError`: sidecar `ok: false`, `error` starts with `timeout`).
- [ ] **Step 2: Run** `python3 -m unittest Utils/AssetGen/test_comfy_client.py -v`. Expected: FAIL (module not found).
- [ ] **Step 3: Implement** `comfy_client.py` (stdlib `urllib.request`; endpoints `/upload/image`, `/prompt`, `/history/<id>`, `/view`) and `comfy_refine.py` (loop over seeds, `VramSampler` around each `queue`+`wait`, one sidecar per seed, failures caught per seed). Inject the client into the batch function so tests pass a fake: `run_batch(client, template, mesh, image, seeds, res, out_dir) -> int`.
- [ ] **Step 4: Run the tests.** Expected: 6 PASS.
- [ ] **Step 5: Live check** against the running ComfyUI with Task 1's rock, seeds `1 2`, res 512. Expected: two GLBs + two sidecars with `ok: true`.
- [ ] **Step 6: Commit** ("AssetGen: ComfyUI client and batch refine").

### Task 3: Coarse meshes and conditioning images

**Files:**
- Modify: `Utils/ScatterAssets/rocks.py:20-21` and its last line (move `args`/`BODY`/`ROOT` parsing and the `main ()` call under `if __name__ == "__main__":`; module-level `BODY` keeps working for `material_for`, so set it as a module global before calling `main`)
- Create: `Utils/AssetGen/coarse_export.py` (Blender)
- Create: `Utils/AssetGen/blockouts.py` (Blender helpers, imported by `coarse_export.py`)
- Create: `Utils/AssetGen/render_views.py` (Blender)
- Create: `Utils/AssetGen/testset.json`
- Create (ignored): `out/assetgen/images/SOURCES.md`

**Interfaces:**
- Produces:
  - `testset.json`: list of `{"id", "area": "scatter"|"kit"|"hero", "coarse": {...}, "image": "<path>", "image_source": "<url or 'own render'>", "target": {...}}`. `coarse` is one of `{"rock": [body, index]}` (index into `rocks.SETS[body]`), `{"kit": [kit, asset]}` (key of `blender_kit.KITS`), `{"blockout": name}`. `target` for scatter `{"body", "replaces": "rockNN_kind", "tris": [lod0, lod1, lod2]}`, kit `{"kit", "asset"}`, hero `{"tris": N}`.
  - The 14 entries: Moon rocks 3 and Mars rocks 3 (pick the block/boulder sizes, not pebbles); 2 small asteroids (blockouts `asteroid_small_a/b`, 3 m and 8 m); kit `offworld/space_hab_moon`, `offworld/space_corridor_cross_moon`; base buildings `earth/hangar`, `earth/tower_grey`; heroes `rcs_pod` (5 000 tris), `hull_small` (20 000 tris), `asteroid_large` (1 km, 20 000 tris, mesh only).
  - `blender -b --python Utils/AssetGen/coarse_export.py -- <testset.json> <id|all> <out dir>` writes `<out>/<id>_coarse.glb` (Blender axes, metres, origin at the ground centre) and, for kit entries, `<id>_orig.msh` (the original built in memory and written with `kitlib.write`).
  - `blender -b --python Utils/AssetGen/render_views.py -- <in.glb|.msh> <out.png> [--mode clay|normal] [--size 1024]` renders the front view the model expects.

- [ ] **Step 1: Guard `rocks.py`**, then regenerate Moon and Mars (`blender -b --python Utils/ScatterAssets/rocks.py -- Moon .` and `-- Mars .`). Expected: `git status --short Meshes Textures Config` prints nothing (outputs byte-identical).
- [ ] **Step 2: Write `blockouts.py`** (asteroids from `assetlib.fractured_blob` + `displace`; `rcs_pod`: box + four nozzle cones; `hull_small`: lofted fuselage, wings, fin at about DG scale, 18 m) and `coarse_export.py`. Kit entries call `blender_kit.KITS[kit][asset]()` and `kitlib.write` directly, never `blender_kit.main()`.
- [ ] **Step 3: Run** `coarse_export.py` on `all`. Expected: 14 `_coarse.glb` files and 4 `_orig.msh`; `git status --short Utils/BaseKit` prints nothing (lights/snaps JSON untouched: Review Focus 5).
- [ ] **Step 4: Conditioning images.** Rocks and asteroids: public-domain NASA photos (Apollo surface rocks, Curiosity/Perseverance ground shots, Bennu/Itokawa/Eros), cropped to one object, logged in `SOURCES.md` with URL and licence line. Kit, buildings, pod, hull: `render_views.py` normal-mode renders of a higher-detail version (the kit piece itself with its detail groups; blockouts with bevels and panel lines added). No image model unless Apache-2.0/MIT, logged.
- [ ] **Step 5: Commit** `rocks.py` guard and the `Utils/AssetGen` scripts and `testset.json` ("AssetGen: coarse meshes, blockouts and conditioning renders").

### Task 4: Bake to game meshes: rock and hero modes

**Files:**
- Create: `Utils/AssetGen/bake_game.py` (Blender)
- Create: `Utils/AssetGen/meshcheck.py` (Blender-side sanity checks, importable)

**Interfaces:**
- Consumes: `testset.json` entries (Task 3); GLBs from `comfy_refine.py` (Task 2); `assetlib.game_mesh`, `lod`, `unwrap`, `bake`, `write_msh`, `write_dds`, `to_srgb`.
- Produces:
  - `meshcheck.check(obj, expect_size_m: float) -> list[str]` (empty = fine). Rejects: 0 faces; largest connected island < 90 % of faces; bounding-box size off from `expect_size_m` by more than 2x; non-finite coordinates.
  - `blender -b --python Utils/AssetGen/bake_game.py -- <testset.json> <id> <high.glb> <out dir> [--mode rock|hero|kit]` writes `<out>/<id>_s<seed>/` with `.msh` (rock: `_lod0/1/2`), `<id>.dds` (BC1, colour x AO) and `<id>_norm.dds` (BC5U), and `bake.json` `{"ok", "reasons": [...], "tris": [...], "time_s"}`. A rejected mesh writes only `bake.json` with `ok: false`. Rock textures 1024 per asset; hero 2048. Rock tris from `target.tris` (same tiers as the rock it replaces); hero from `target.tris`.

- [ ] **Step 1: Make rejection inputs:** in Blender, an empty GLB, a GLB of two equal separate spheres, and a 100x-scaled rock, saved to `out/assetgen/tests/`.
- [ ] **Step 2: Run** `bake_game.py` on each. Expected before implementing `meshcheck`: they bake (or crash) instead of rejecting.
- [ ] **Step 3: Implement** `meshcheck.check` and `bake_game.py` rock and hero modes (hero: same path as rock, one LOD, 2048 textures; `asteroid_large`: mesh only, normal map, flat grey colour).
- [ ] **Step 4: Run** on the three rejection inputs. Expected: `bake.json` `ok: false` with reasons `no faces`, `largest island 50%`, `size 100x expected`. Then run on Task 2's live rock GLB. Expected: `ok: true`, three LODs.
- [ ] **Step 5: Run** `python3 Utils/BlenderMsh/msh_check.py <lod0.msh> --textures out/assetgen/... --budget <lod0 tris>`. Expected: exit 0 (Review Focus 4).
- [ ] **Step 6: Commit** ("AssetGen: bake generated meshes to game meshes (rocks, heroes)").

### Task 5: Bake to game meshes: kit mode (drop-in contract)

**Files:**
- Modify: `Utils/AssetGen/bake_game.py` (add `--mode kit` and `--baked` flag)

**Interfaces:**
- Consumes: `<id>_orig.msh` (Task 3), `orbiter_msh.import_msh`/`export_msh`, `meshcheck.check`.
- Produces: `<out>/<id>_s<seed>/<asset>.msh` (same file name as the kit piece) and `bake.json` with an added `"bounds_ok": bool` and `"bounds_report"` (msh_check output).
- Kit algorithm (decided here, not left open): import `_orig.msh`; keep its proxy (collision) and hidden groups unchanged; delete its drawn and detail groups; decimate the refined mesh to the original drawn+detail triangle count; for each refined face take the material and group of the nearest original drawn face (`mathutils.bvhtree.BVHTree`), split into one object per material with the original group's `orb_*` properties; texture coordinates by box projection in world units at the kit's tiling scale (read the scale from `kitlib`'s UV code); export with `orbiter_msh.export_msh`. Lights and snaps are not in the mesh and stay as they are. With `--baked`: instead, one unwrapped group with its own 2048 normal + AO maps over the kit material colour (the one baked-texture trial: `space_hab_moon` only).

- [ ] **Step 1: Make a drift input:** the refined hab GLB scaled 1.2x in x.
- [ ] **Step 2: Run** kit mode on it. Expected before the bounds check is wired: `bake.json` has no `bounds_ok`.
- [ ] **Step 3: Implement** kit mode, then run `msh_check.py <msh> --bounds-json Utils/BaseKit/footprints.json --textures <build tree>/Textures` from `bake_game.py` and store the result.
- [ ] **Step 4: Run** on the drift input. Expected: `bounds_ok: false`, report names the x bound (Review Focus 3). Run on a real refined hab. Expected: `bounds_ok` recorded either way, msh_check vertex/budget checks pass.
- [ ] **Step 5: Commit** ("AssetGen: kit mode keeps proxies, footprint check").

### Task 6: Generate the test set

**Files:**
- Create: `Utils/AssetGen/run_set.py` (plain Python: drives `comfy_refine.py` then Blender `bake_game.py` per entry and seed)
- Create (ignored): `out/assetgen/results.json`

**Interfaces:**
- Consumes: everything above.
- Produces: `python3 Utils/AssetGen/run_set.py Utils/AssetGen/testset.json out/assetgen [--ids a,b] [--res 1024] [--seeds 1 2 3]`; resumable (skips seeds whose sidecar and `bake.json` exist); writes `results.json`: per entry and seed, refine sidecar + bake.json merged, plus `"human_min"` (filled by hand: minutes spent on that asset's coarse source, image and fixes) and `"verdict": "usable"|"unusable"|null` (filled after looking).

- [ ] **Step 1: Run** the full set at 1024, 3 seeds (unattended; expect hours). Expected: 42 sidecars; failures recorded, not fatal.
- [ ] **Step 2: Run** `--ids hull_small --res 1536 --seeds 1` once.
- [ ] **Step 3: Fill** `human_min` per asset from a time log kept during Tasks 3-6, and the baseline estimate per area (minutes to get the same new look by writing or extending a Blender generator, estimated from the git history of `rocks.py` / `blender_kit.py` pieces of similar complexity; state the evidence).
- [ ] **Step 4: Commit** `run_set.py` ("AssetGen: test-set runner").

### Task 7: Comparison renders

**Files:**
- Create: `Utils/AssetGen/make_rundir.sh`
- Create: `Utils/AssetGen/render_compare.py` (plain Python: writes scenario copies, runs Orbiter offscreen, composes side-by-side PNGs with Blender-free `PIL` if present, else `ffmpeg` hstack)

**Interfaces:**
- Produces:
  - `Utils/AssetGen/make_rundir.sh <build tree> <rundir>`: `cp -rs` symlink tree of the build tree, then real copies of `Orbiter.cfg` and of every file it will override.
  - Overrides per comparison: scatter -> `Config/Scatter/<Body>_rocks.cfg` listing only the generated rocks (meshes under `Meshes/Scatter/Gen/`, textures under `Textures/Scatter/Gen/`) and the gallery `ORBITER_VK_SCATTER_GALLERY=rock:N` with `Scenarios/VkTest/gallery_<body>.scn`; kit -> `Meshes/BaseKit/<asset>.msh` replaced, rendered with the scenario `Utils/BaseKit/shots.py` makes for that asset (Brighton for the Moon pieces; the Earth base `shots.py` uses for hangar / tower); heroes -> a `MESH` block appended to a copy of `Config/Moon/Base/Brighton.cfg` near the hab, rendered from a shots-style scenario, plus a Blender turntable (8 views) since they have no in-game counterpart.
  - Output: `out/assetgen/compare/<id>_s<seed>.png` (original left, generated right, same scenario, frame and light) and `<id>_turntable.png` for heroes.

- [ ] **Step 1: Write `make_rundir.sh`** and run it. Expected: the original gallery render from the rundir matches one from the build tree (mean pixel difference 0.000 with the fixed frame time).
- [ ] **Step 2: Write `render_compare.py`** and render every usable seed. Expected: one PNG per usable seed; `git status` in the build tree's tracked files and the repo outside `Utils/AssetGen` clean.
- [ ] **Step 3: Fill** `verdict` per seed in `results.json` from the renders (usable = no visible artefacts at gallery distance, silhouette at least as readable as the original).
- [ ] **Step 4: Commit** the two scripts ("AssetGen: comparison renders from an isolated run directory").

### Task 8: Report, memory, wrap-up

**Files:**
- Create (ignored): `out/assetgen/REPORT.md`
- Modify: `Utils/AssetGen/README.md` (how to rerun; outcome in one paragraph)
- Memory: `/home/jared/.claude/projects/-home-jared-projects-orbiter/memory/direct3d-asset-eval.md` + `MEMORY.md` line

- [ ] **Step 1: Write the report** with a metrics table per asset (human min, machine min mean/max over seeds, VRAM peak, tris, usable/3, bounds_ok for kit), the side-by-side renders, licence notes (DINOv3 finding, image sources), what broke, and a go / no-go per area (scatter, kit, hero) against the verdict rules, each go with its next step. Silhouette calls are recommendations; the user decides.
- [ ] **Step 2: Publish** the report as a private artifact (read the artifacts `pages` guide first) and link it to the user.
- [ ] **Step 3: Save the memory note** (outcome, traps, where things live) and the `MEMORY.md` pointer.
- [ ] **Step 4: Commit** the README update; push the branch to origin (fork). Do not merge to main.
