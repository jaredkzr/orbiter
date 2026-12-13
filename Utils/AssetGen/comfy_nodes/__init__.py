# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""ComfyUI custom nodes for Utils/AssetGen (link this folder into ComfyUI/custom_nodes):
AssetGen Load Mesh reads a GLB/OBJ/STL from an absolute path into a MESH, so a workflow
queued over the HTTP API needs no front-end upload widget (Load 3D wants the viewport)."""

import logging, os
import comfy_kitchen as ck
from comfy_api.latest import Types
from comfy_extras.nodes_mesh_io import Get3DComponents


# ASSETGEN_CK_DISABLE=hip[,triton]: comfy-kitchen backends to switch off (debugging wrong kernels on ROCm)
for _b in filter (None, os.environ.get ("ASSETGEN_CK_DISABLE", "").split (",")):
	ck.disable_backend (_b.strip ())
	logging.info ("AssetGen: comfy-kitchen backend %s disabled", _b.strip ())

# ROCm 7.2 / RX 9070 XT (gfx1201): bf16 GEMMs with a narrow inner dimension (<= 128) are wrong for
# every row past 2^19 (hipBLASLt; rocBLAS is wrong for all rows). Direct3D-V3's decoder runs its
# 4-channel MLP over chunk * 512 voxel rows, so chunks over 1024 tokens give garbage SDF there
# (the result: slabs of the mesh missing). 512 tokens = 2^18 rows, half the limit.
# ASSETGEN_DECODER_CHUNK=<tokens> overrides it.
import torch
from comfy.ldm.direct3d_v3 import model as _d3
_chunk = int (os.environ.get ("ASSETGEN_DECODER_CHUNK", "512" if torch.version.hip else "0"))
if _chunk:
	_d3.DECODER_CHUNK = min (_d3.DECODER_CHUNK, _chunk)
	logging.info ("AssetGen: Direct3D-V3 decoder chunk %d tokens (ROCm GEMM row limit)", _d3.DECODER_CHUNK)

# ASSETGEN_DUMP=<file.pt>: save the first Direct3D-V3 forward_orig call's inputs (debugging GPU vs CPU)
if os.environ.get ("ASSETGEN_DUMP"):
	_orig = _d3.Direct3DV3.forward_orig
	def _dump (self, x, timestep, context, coords, resolution, transformer_options={}):
		p = os.environ["ASSETGEN_DUMP"]
		if not os.path.exists (p):
			torch.save ({"x": x.cpu (), "timestep": timestep.cpu (), "context": context.cpu (), "coords": coords.cpu (), "resolution": resolution}, p)
			logging.info ("AssetGen: forward inputs saved to %s", p)
		return _orig (self, x, timestep, context, coords, resolution, transformer_options)
	_d3.Direct3DV3.forward_orig = _dump


class AssetGenLoadMesh:
	@classmethod
	def INPUT_TYPES (cls):
		return {"required": {"path": ("STRING", {"default": ""})}}

	RETURN_TYPES = ("MESH",)
	FUNCTION = "load"
	CATEGORY = "3d"

	def load (self, path):
		if not os.path.isfile (path): raise FileNotFoundError ("AssetGen Load Mesh: no file " + path)
		return tuple (Get3DComponents.execute (Types.File3D (path)).args)


NODE_CLASS_MAPPINGS = {"AssetGenLoadMesh": AssetGenLoadMesh}
NODE_DISPLAY_NAME_MAPPINGS = {"AssetGenLoadMesh": "AssetGen Load Mesh"}
