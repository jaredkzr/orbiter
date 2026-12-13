# AssetGen: Direct3D-V3 refine experiments

Refines a coarse mesh with [Direct3D-V3](https://huggingface.co/Comfy-Org/Direct3D-v3) in ComfyUI,
then bakes the result to Orbiter meshes. Evaluation only (design:
`docs/superpowers/specs/2026-12-12-direct3d-asset-eval-design.md`).

## Setup (outside the repo; Linux, AMD RX 9070 XT, ROCm)

    git clone https://github.com/Comfy-Org/ComfyUI.git ~/ai/ComfyUI    # 0.48.0 or later (Direct3D-V3 1.1)
    cd ~/ai/ComfyUI && uv venv -p 3.13 venv
    uv pip install --python venv/bin/python torch torchvision torchaudio --index-url https://download.pytorch.org/whl/rocm7.2
    uv pip install --python venv/bin/python -r requirements.txt huggingface_hub
    venv/bin/hf download Comfy-Org/Direct3D-v3 \
        diffusion_models/direct3d_v3_1.1_{512,1024,1536}_int8_convrot.safetensors \
        clip_vision/dino_v3_vit_h_bf16.safetensors --local-dir models
    ln -s <repo>/Utils/AssetGen/comfy_nodes custom_nodes/assetgen
    venv/bin/python main.py --listen 127.0.0.1 --port 8188

## Files

- `comfy_nodes/`: ComfyUI node pack. *AssetGen Load Mesh* (a mesh from a path, for API use) and
  the ROCm fix below. `ASSETGEN_DUMP=<file.pt>` saves the model's first forward inputs (debugging).
- `workflows/refine.json`: API workflow; nodes found by title (AG_MESH, AG_IMAGE,
  AG_STAGE_512/1024/1536, AG_DECODE, AG_SAVE). Sampling as the ComfyUI example (lcm, 15 steps,
  cfg 1, CFG Override 4 over 0.1-0.9).
- `comfy_client.py`, `comfy_refine.py`: queue refines, one sidecar JSON per seed.
- `coarse_export.py`, `blockouts.py`, `render_views.py`: coarse meshes and conditioning images
  (Blender). Frame: up +z, front towards -y (the model's front camera).
- `bake_game.py`, `meshcheck.py`: generated mesh -> checked, decimated, baked `.msh` + DDS.
- Tests: `python3 -m unittest Utils/AssetGen/test_comfy_client.py`,
  `blender -b --python Utils/AssetGen/test_meshcheck.py`.

## Traps

- **ROCm GEMM row limit.** On ROCm 7.2 / gfx1201, bf16 `F.linear` with an inner dimension of
  128 or less is wrong for every row past 2^19 (hipBLASLt; with `TORCH_BLAS_PREFER_HIPBLASLT=0`
  rocBLAS is wrong for all rows). Direct3D-V3's decoder runs its 4-channel MLP over 4096 tokens
  x 512 voxels, so without the fix whole slabs of the mesh are missing. The node pack caps the
  decoder chunk at 512 tokens on ROCm (`ASSETGEN_DECODER_CHUNK` overrides).
- Load 3D needs the front-end viewport; queue over the API with AssetGen Load Mesh instead.
- The front image must be aligned with the mesh (the node crops to the alpha's bounding box);
  colour-only detail is mostly lost: clay or normal renders.
- `pkill -f "main.py ..."` from a shell also matches the shell running it; keep the PID.
- `rocks.py` output is not byte-deterministic between runs (bake/decimate); compare manifests.

## Evaluation result (2026-12-12)

Direct3D-V3 refines an already detailed mesh (the output of an image-to-3D
generator); it does not add detail to a blockout. Refining a 300-tri rock gives the
same facets at 7M tris (mean deviation 0.07% of size), and an unrelated guide image
changes it by 0.03%. On a detailed hard-surface hull it loses greebles. Verdict:
no go for scatter, kit and hero blockouts. The bake path (bake_game.py,
bake_kit.py, meshcheck.py) is generator-agnostic and stays usable. Report with
images: out/assetgen/report/index.html.
