# Copyright (c) Martin Schweiger
# Licensed under the MIT License

# python3 -m unittest Utils/AssetGen/test_comfy_client.py -v   (no ComfyUI server needed)

import json, os, sys, tempfile, unittest
sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))
import comfy_client as cc
import comfy_refine as cr

TEMPLATE = json.load (open (os.path.join (os.path.dirname (os.path.abspath (__file__)), "workflows", "refine.json")))


def by_title (w, title):
	return next (n for n in w.values () if n.get ("_meta", {}).get ("title") == title)


class FillWorkflow (unittest.TestCase):
	def test_fill_sets_inputs (self):
		before = json.dumps (TEMPLATE, sort_keys=True)
		w = cc.fill_workflow (TEMPLATE, "/x/rock.glb", "rock.png", 7, 1024, "assetgen/rock_s7")
		self.assertEqual (by_title (w, "AG_MESH")["inputs"]["path"], "/x/rock.glb")
		self.assertEqual (by_title (w, "AG_IMAGE")["inputs"]["image"], "rock.png")
		self.assertEqual (by_title (w, "AG_STAGE_512")["inputs"]["seed"], 7)
		self.assertEqual (by_title (w, "AG_STAGE_1024")["inputs"]["seed"], 7)
		self.assertEqual (by_title (w, "AG_SAVE")["inputs"]["filename_prefix"], "assetgen/rock_s7")
		self.assertEqual (json.dumps (TEMPLATE, sort_keys=True), before)  # template unchanged

	def test_fill_cuts_stages_above_res (self):
		w = cc.fill_workflow (TEMPLATE, "/x/rock.glb", "rock.png", 1, 1024, "p")
		titles = {n.get ("_meta", {}).get ("title") for n in w.values ()}
		self.assertNotIn ("AG_STAGE_1536", titles)
		dec = by_title (w, "AG_DECODE")["inputs"]["samples"][0]
		self.assertEqual (w[dec]["_meta"]["title"], "AG_STAGE_1024")
		# nothing left refers to a removed node
		for n in w.values ():
			for v in n["inputs"].values ():
				if isinstance (v, list) and len (v) == 2 and isinstance (v[0], str): self.assertIn (v[0], w)

	def test_fill_extra_views (self):
		w = cc.fill_workflow (TEMPLATE, "/x/rock.glb", {"front": "f.png", "back": "b.png"}, 1, 512, "p")
		self.assertEqual (by_title (w, "AG_IMAGE")["inputs"]["image"], "f.png")
		self.assertEqual (by_title (w, "AG_IMAGE_back")["inputs"]["image"], "b.png")
		titles = {n.get ("_meta", {}).get ("title") for n in w.values ()}
		self.assertNotIn ("AG_IMAGE_left", titles)
		cond = next (n for n in w.values () if n["class_type"] == "Direct3DV3Conditioning")["inputs"]
		self.assertIn ("back_image", cond); self.assertNotIn ("left_image", cond); self.assertNotIn ("left_mask", cond)

	def test_fill_front_only_drops_views (self):
		w = cc.fill_workflow (TEMPLATE, "/x/rock.glb", "f.png", 1, 512, "p")
		cond = next (n for n in w.values () if n["class_type"] == "Direct3DV3Conditioning")["inputs"]
		for side in ("left", "back", "right"): self.assertNotIn (side + "_image", cond)

	def test_fill_missing_title (self):
		t = json.loads (json.dumps (TEMPLATE))
		del by_title (t, "AG_STAGE_512")["_meta"]
		with self.assertRaises (KeyError) as e: cc.fill_workflow (t, "m", "i", 1, 512, "p")
		self.assertIn ("AG_STAGE_512", str (e.exception))

	def test_fill_bad_res (self):
		with self.assertRaises (ValueError): cc.fill_workflow (TEMPLATE, "m", "i", 1, 768, "p")


class Vram (unittest.TestCase):
	def test_vram_peak (self):
		vals = iter ([100 << 20, 900 << 20, 300 << 20])
		last = [0]
		def read ():
			try: last[0] = next (vals)
			except StopIteration: pass
			return last[0]
		s = cc.VramSampler (read, period_s=0.01)
		with s:
			import time; time.sleep (0.1)
		self.assertEqual (s.peak_mb, 900)


class FakeClient:
	def __init__ (self, fail=None):
		self.fail = fail or {}
		self.n = 0
	def upload (self, path): return os.path.basename (path)
	def queue (self, workflow):
		self.n += 1
		self.last_seed = by_title (workflow, "AG_STAGE_512")["inputs"]["seed"]
		return "p%d" % self.n
	def wait (self, pid):
		e = self.fail.get (self.last_seed)
		if e: raise e
		return {"outputs": {"41": {"3d": [{"filename": "x.glb", "subfolder": "assetgen", "type": "output"}]}}}
	def fetch_outputs (self, history, dest_dir):
		p = os.path.join (dest_dir, "fetched.glb")
		open (p, "wb").write (b"glb")
		return [p]


class Batch (unittest.TestCase):
	def run_batch (self, client):
		d = tempfile.mkdtemp ()
		mesh = os.path.join (d, "rock_coarse.glb"); open (mesh, "wb").write (b"x")
		img = os.path.join (d, "rock.png"); open (img, "wb").write (b"x")
		code = cr.run_batch (client, TEMPLATE, mesh, img, [1, 2, 3], 512, d, vram_read=lambda: 0)
		side = {s: json.load (open (os.path.join (d, "rock_coarse_r512_s%d.json" % s))) for s in (1, 2, 3)}
		return code, side, d

	def test_batch_continues_after_failure (self):
		code, side, d = self.run_batch (FakeClient ({2: RuntimeError ("node 12: HIP error")}))
		self.assertEqual (code, 0)
		self.assertTrue (side[1]["ok"]); self.assertTrue (side[3]["ok"])
		self.assertFalse (side[2]["ok"]); self.assertIn ("HIP error", side[2]["error"])
		self.assertTrue (os.path.exists (os.path.join (d, "rock_coarse_r512_s3.glb")))
		for k in ("mesh", "image", "seed", "res", "time_s", "vram_peak_mb", "workflow_sha1"): self.assertIn (k, side[1])

	def test_batch_timeout (self):
		code, side, _ = self.run_batch (FakeClient ({s: TimeoutError ("5400 s") for s in (1, 2, 3)}))
		self.assertEqual (code, 1)
		self.assertFalse (side[1]["ok"]); self.assertTrue (side[1]["error"].startswith ("timeout"))


if __name__ == "__main__":
	unittest.main ()
