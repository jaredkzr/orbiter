# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""A small ComfyUI HTTP client (standard library only) for the Direct3D-V3 refine
workflow (workflows/refine.json, API format). Nodes are found by their titles:
AG_MESH, AG_IMAGE, AG_STAGE_512/1024/1536 (the stage samplers), AG_DECODE, AG_SAVE."""

import copy, glob, json, os, threading, time, urllib.parse, urllib.request, uuid

STAGES = (512, 1024, 1536)


def _node (w, title):
	for k, n in w.items ():
		if n.get ("_meta", {}).get ("title") == title: return k
	raise KeyError ("workflow has no node titled " + title)


def _upstream (w, keep):
	"""ids of the nodes that keep depends on (with keep)"""
	seen, todo = set (), [keep]
	while todo:
		k = todo.pop ()
		if k in seen: continue
		seen.add (k)
		for v in w[k]["inputs"].values ():
			if isinstance (v, list) and len (v) == 2 and isinstance (v[0], str) and v[0] in w: todo.append (v[0])
	return seen


VIEWS = ("left", "back", "right")


def fill_workflow (template, mesh, image, seed, res, prefix):
	"""a copy of template for one refine: mesh (absolute path), image (name in ComfyUI's
	input folder, or {view: name} with front and any of left, back, right), seed for every
	stage, the cascade cut after stage res, save prefix"""
	if res not in STAGES: raise ValueError ("resolution %r: one of %s" % (res, STAGES))
	images = image if isinstance (image, dict) else {"front": image}
	w = copy.deepcopy (template)
	for side in VIEWS:
		k = _node (w, "AG_IMAGE_" + side)
		if side in images: w[k]["inputs"]["image"] = images[side]
		else:
			for n in w.values ():
				for name in (side + "_image", side + "_mask"): n["inputs"].pop (name, None)
	image = images["front"]
	ids = {t: _node (w, t) for t in ["AG_MESH", "AG_IMAGE", "AG_DECODE", "AG_SAVE"] + ["AG_STAGE_%d" % s for s in STAGES]}
	w[ids["AG_MESH"]]["inputs"]["path"] = mesh
	w[ids["AG_IMAGE"]]["inputs"]["image"] = image
	w[ids["AG_SAVE"]]["inputs"]["filename_prefix"] = prefix
	for s in STAGES: w[ids["AG_STAGE_%d" % s]]["inputs"]["seed"] = seed
	w[ids["AG_DECODE"]]["inputs"]["samples"] = [ids["AG_STAGE_%d" % res], 0]
	keep = _upstream (w, ids["AG_SAVE"])
	return {k: n for k, n in w.items () if k in keep}


def amd_vram_used ():
	"""bytes of VRAM in use over the AMD GPUs (sysfs)"""
	return sum (int (open (p).read ()) for p in glob.glob ("/sys/class/drm/card*/device/mem_info_vram_used"))


class VramSampler:
	"""peak VRAM (MiB) while the with-block runs, polled from read () (bytes)"""
	def __init__ (self, read=amd_vram_used, period_s=0.5):
		self.read, self.period_s, self.peak_mb = read, period_s, 0.0
		self._stop = threading.Event ()

	def _run (self):
		while True:
			try: self.peak_mb = max (self.peak_mb, self.read () / 2 ** 20)
			except OSError: pass
			if self._stop.wait (self.period_s): break

	def __enter__ (self):
		self._stop.clear ()
		self._t = threading.Thread (target=self._run, daemon=True)
		self._t.start ()
		return self

	def __exit__ (self, *exc):
		self._stop.set ()
		self._t.join ()
		self.peak_mb = max (self.peak_mb, self.read () / 2 ** 20)


class ComfyClient:
	def __init__ (self, base_url="http://127.0.0.1:8188", timeout_s=5400.0):
		self.base, self.timeout_s = base_url.rstrip ("/"), timeout_s
		self.client_id = uuid.uuid4 ().hex

	def _get (self, path):
		return json.load (urllib.request.urlopen (self.base + path, timeout=60))

	def upload (self, path):
		"""path into ComfyUI's input folder; returns its name there"""
		boundary = uuid.uuid4 ().hex
		name = os.path.basename (path)
		body = (("--%s\r\nContent-Disposition: form-data; name=\"overwrite\"\r\n\r\ntrue\r\n"
		         "--%s\r\nContent-Disposition: form-data; name=\"image\"; filename=\"%s\"\r\n"
		         "Content-Type: application/octet-stream\r\n\r\n") % (boundary, boundary, name)).encode ()
		body += open (path, "rb").read () + ("\r\n--%s--\r\n" % boundary).encode ()
		req = urllib.request.Request (self.base + "/upload/image", body, {"Content-Type": "multipart/form-data; boundary=" + boundary})
		r = json.load (urllib.request.urlopen (req, timeout=60))
		return (r["subfolder"] + "/" if r.get ("subfolder") else "") + r["name"]

	def queue (self, workflow):
		req = urllib.request.Request (self.base + "/prompt", json.dumps ({"prompt": workflow, "client_id": self.client_id}).encode (),
		                              {"Content-Type": "application/json"})
		try: r = json.load (urllib.request.urlopen (req, timeout=60))
		except urllib.error.HTTPError as e: raise RuntimeError ("prompt rejected: " + e.read ().decode (errors="replace")[:2000])
		return r["prompt_id"]

	def wait (self, prompt_id):
		t0 = time.time ()
		while True:
			h = self._get ("/history/" + prompt_id).get (prompt_id)
			if h:
				st = h.get ("status", {})
				if st.get ("status_str") == "error":
					errs = [m[1] for m in st.get ("messages", []) if m[0] == "execution_error"]
					e = errs[0] if errs else {}
					raise RuntimeError ("node %s (%s): %s" % (e.get ("node_id"), e.get ("node_type"), e.get ("exception_message", "error")))
				if st.get ("completed"): return h
			if time.time () - t0 > self.timeout_s: raise TimeoutError ("%d s" % self.timeout_s)
			time.sleep (2)

	def fetch_outputs (self, history, dest_dir):
		paths = []
		for out in history.get ("outputs", {}).values ():
			for f in out.get ("3d", []) or []:
				q = urllib.parse.urlencode ({"filename": f["filename"], "subfolder": f.get ("subfolder", ""), "type": f.get ("type", "output")})
				p = os.path.join (dest_dir, f["filename"])
				with urllib.request.urlopen (self.base + "/view?" + q, timeout=600) as r, open (p, "wb") as o:
					while True:
						b = r.read (1 << 20)
						if not b: break
						o.write (b)
				paths.append (p)
		return paths
