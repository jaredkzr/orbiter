# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Refine a coarse mesh with Direct3D-V3 in a running ComfyUI, one result per seed:
  python3 Utils/AssetGen/comfy_refine.py --mesh M.glb --image I.png --seeds 1 2 3 --res 1024 --out DIR
      [--server http://127.0.0.1:8188] [--timeout 5400] [--workflow Utils/AssetGen/workflows/refine.json]
Writes DIR/<stem>_r<res>_s<seed>.glb and a sidecar .json per seed (ok, error, time,
VRAM peak). A failed seed is recorded and the batch goes on. Exit 0 if any seed worked."""

import argparse, hashlib, json, os, shutil, sys, time
sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))
import comfy_client as cc

HERE = os.path.dirname (os.path.abspath (__file__))


def run_batch (client, template, mesh, image, seeds, res, out_dir, vram_read=cc.amd_vram_used):
	os.makedirs (out_dir, exist_ok=True)
	stem = os.path.splitext (os.path.basename (mesh))[0]
	sha = hashlib.sha1 (json.dumps (template, sort_keys=True).encode ()).hexdigest ()
	images = image if isinstance (image, dict) else {"front": image}
	image_name = {v: client.upload (p) for v, p in images.items ()}
	any_ok = False
	for seed in seeds:
		base = os.path.join (out_dir, "%s_r%d_s%d" % (stem, res, seed))
		side = {"mesh": os.path.abspath (mesh), "image": {v: os.path.abspath (p) for v, p in images.items ()}, "seed": seed, "res": res,
		        "ok": False, "error": None, "time_s": None, "vram_peak_mb": None, "workflow_sha1": sha}
		w = cc.fill_workflow (template, os.path.abspath (mesh), image_name, seed, res, "assetgen/%s_r%d_s%d" % (stem, res, seed))
		t0 = time.time ()
		sampler = cc.VramSampler (vram_read)
		try:
			with sampler:
				h = client.wait (client.queue (w))
			files = client.fetch_outputs (h, out_dir)
			if not files: raise RuntimeError ("no GLB in the outputs")
			shutil.move (files[0], base + ".glb")
			side["ok"] = True
			any_ok = True
		except TimeoutError as e: side["error"] = "timeout after " + str (e)
		except Exception as e: side["error"] = "%s: %s" % (type (e).__name__, e)
		side["time_s"] = round (time.time () - t0, 1)
		side["vram_peak_mb"] = round (sampler.peak_mb, 1)
		json.dump (side, open (base + ".json", "w"), indent=1)
		print ("%s seed %d: %s (%.0f s, %.0f MiB)" % (stem, seed, "ok" if side["ok"] else side["error"], side["time_s"], side["vram_peak_mb"]), flush=True)
	return 0 if any_ok else 1


def main ():
	ap = argparse.ArgumentParser ()
	ap.add_argument ("--mesh", required=True)
	ap.add_argument ("--image", required=True, help="the front image; <stem>_{left,back,right}.png next to a <stem>_front.png are used as extra views")
	ap.add_argument ("--seeds", type=int, nargs="+", default=[1, 2, 3])
	ap.add_argument ("--res", type=int, default=1024)
	ap.add_argument ("--out", required=True)
	ap.add_argument ("--server", default="http://127.0.0.1:8188")
	ap.add_argument ("--timeout", type=float, default=5400)
	ap.add_argument ("--workflow", default=os.path.join (HERE, "workflows", "refine.json"))
	a = ap.parse_args ()
	template = json.load (open (a.workflow))
	image = a.image
	if a.image.endswith ("_front.png"):
		image = {"front": a.image}
		for v in cc.VIEWS:
			p = a.image[:-len ("_front.png")] + "_%s.png" % v
			if os.path.exists (p): image[v] = p
	sys.exit (run_batch (cc.ComfyClient (a.server, a.timeout), template, a.mesh, image, a.seeds, a.res, a.out))


if __name__ == "__main__":
	main ()
