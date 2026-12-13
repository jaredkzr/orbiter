# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The test set end to end, resumable (seeds with a sidecar / bake.json are skipped):
  python3 Utils/AssetGen/run_set.py Utils/AssetGen/testset.json out/assetgen
      [--ids a,b] [--res 1024] [--seeds 1 2 3] [--bake-only] [--server URL]
<out>/coarse: coarse meshes and views (coarse_export.py, render_views.py, run first);
<out>/refined: Direct3D-V3 results and sidecars; <out>/baked/<id>_s<seed>: game meshes;
<out>/results.json: per entry and seed, the sidecar and bake.json merged, with
human_min and verdict kept from an earlier results.json (filled by hand)."""

import argparse, json, os, subprocess, sys

HERE = os.path.dirname (os.path.abspath (__file__))
BLENDER = os.environ.get ("BLENDER", "blender")


def main ():
	ap = argparse.ArgumentParser ()
	ap.add_argument ("testset")
	ap.add_argument ("out")
	ap.add_argument ("--ids")
	ap.add_argument ("--res", type=int, default=1024)
	ap.add_argument ("--seeds", type=int, nargs="+", default=[1, 2, 3])
	ap.add_argument ("--bake-only", action="store_true")
	ap.add_argument ("--server", default="http://127.0.0.1:8188")
	a = ap.parse_args ()
	entries = json.load (open (a.testset))
	ids = set (a.ids.split (",")) if a.ids else None
	coarse, refined, baked = (os.path.join (a.out, d) for d in ("coarse", "refined", "baked"))
	res_path = os.path.join (a.out, "results.json")
	old = json.load (open (res_path)) if os.path.exists (res_path) else {}
	results = dict (old)
	for e in entries:
		eid = e["id"]
		if ids and eid not in ids: continue
		stem = "%s_coarse_r%d" % (eid, a.res)
		todo = [s for s in a.seeds if not os.path.exists (os.path.join (refined, "%s_s%d.json" % (stem, s)))]
		if todo and not a.bake_only:
			subprocess.run ([sys.executable, os.path.join (HERE, "comfy_refine.py"), "--mesh", os.path.join (coarse, eid + "_coarse.glb"),
			                 "--image", os.path.join (coarse, eid + "_front.png"), "--res", str (a.res), "--out", refined,
			                 "--server", a.server, "--seeds"] + [str (s) for s in todo])
		for s in a.seeds:
			side_path = os.path.join (refined, "%s_s%d.json" % (stem, s))
			if not os.path.exists (side_path): continue
			side = json.load (open (side_path))
			key = "%s_r%d_s%d" % (eid, a.res, s)
			bake_dir = os.path.join (baked, "%s_s%d" % (eid, s)) if a.res == 1024 else os.path.join (baked, "r%d" % a.res, "%s_s%d" % (eid, s))
			bake_json = os.path.join (bake_dir, "bake.json")
			if side["ok"] and not os.path.exists (bake_json):
				r = subprocess.run ([BLENDER, "-b", "--python", os.path.join (HERE, "bake_game.py"), "--", a.testset, eid,
				                     os.path.join (refined, "%s_s%d.glb" % (stem, s)), os.path.dirname (bake_dir),
				                     "--coarse", os.path.join (coarse, eid + "_coarse.glb")], capture_output=True, text=True)
				line = [l for l in r.stdout.splitlines () if l.startswith ("BAKE")]
				print (line[0] if line else "BAKE %s: blender failed (%d) %s" % (key, r.returncode, r.stderr[-500:]), flush=True)
			bake = json.load (open (bake_json)) if os.path.exists (bake_json) else None
			prev = old.get (key, {})
			results[key] = {"id": eid, "area": e["area"], "seed": s, "res": a.res, "refine": side, "bake": bake,
			                "human_min": prev.get ("human_min"), "verdict": prev.get ("verdict")}
		json.dump (results, open (res_path, "w"), indent=1, sort_keys=True)
	print ("RESULTS %d entries -> %s" % (len (results), res_path))


if __name__ == "__main__":
	main ()
