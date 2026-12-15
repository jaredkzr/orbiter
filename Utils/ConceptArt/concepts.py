# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Concept-art rounds with Gemini, for designing a new asset before it is built
procedurally (Utils/ConceptArt/README.md):
  python3 Utils/ConceptArt/concepts.py round <dir> --brief brief.json [--style img.png ...]
  python3 Utils/ConceptArt/concepts.py gallery <dir> --title "..."
  python3 Utils/ConceptArt/concepts.py turnaround <dir> --pick <png> [--notes "..."] [--proportions "..."] [--style img.png ...]
A round writes NN.png (01, 02 ...) and round.json ([{n, prompt, file, error, seconds}]);
it is resumable: an image already on disk is not asked for again. A failed image is
recorded (error) and the round goes on. The API key is read by gemini_image.py from
its key file; nothing here prints or passes it."""

import argparse, html, json, os, sys, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, HERE)

RULES = ("Three-quarter view from slightly above, the whole object in frame, plain light grey studio background, "
         "soft even lighting, a product concept render. No text, no labels, no logos, no brand names, no people.")


def default_gen (prompt, images=(), **kw):
	import gemini_image
	return gemini_image.generate (prompt, images=images, **kw)


def prompts_from_brief (brief):
	"""one prompt per design direction: subject + direction + style + the fixed rules"""
	return ["%s. Design direction: %s. %s %s" % (brief["subject"], v, brief.get ("style", ""), RULES) for v in brief["variants"]]


def run_round (out_dir, prompts, style_images, gen=default_gen, threads=4, aspect="1:1"):
	os.makedirs (out_dir, exist_ok=True)
	rj = os.path.join (out_dir, "round.json")
	old = {e["n"]: e for e in json.load (open (rj))} if os.path.exists (rj) else {}
	imgs = list (style_images)  # (paths: gemini_image reads them)

	def one (n, prompt):
		name = "%02d.png" % n
		path = os.path.join (out_dir, name)
		if os.path.exists (path):
			e = dict (old.get (n, {}), n=n, prompt=prompt, file=name, error=None)
			e.setdefault ("seconds", None)
			return e
		t = time.time ()
		try:
			data, _ = gen (prompt, images=imgs, aspect=aspect)
			open (path, "wb").write (data)
			return {"n": n, "prompt": prompt, "file": name, "error": None, "seconds": round (time.time () - t, 1)}
		except Exception as ex:
			return {"n": n, "prompt": prompt, "file": None, "error": str (ex)[:300], "seconds": round (time.time () - t, 1)}

	with ThreadPoolExecutor (max (1, threads)) as ex:
		res = list (ex.map (lambda a: one (*a), enumerate (prompts, 1)))
	json.dump (res, open (rj, "w"), indent=1)
	for e in res: print ("%02d %s" % (e["n"], "ok" if e["file"] else "FAILED " + e["error"]), flush=True)
	return res


def gallery (out_dir, title):
	res = json.load (open (os.path.join (out_dir, "round.json")))
	cards = []
	for e in res:
		img = '<img src="%s" alt="Option %d" loading=lazy>' % (e["file"], e["n"]) if e["file"] else \
			'<div class=fail>no image: %s</div>' % html.escape (e["error"] or "")
		cards.append ('<figure><b>%d</b>%s<figcaption>%s</figcaption></figure>' % (e["n"], img, html.escape (e["prompt"])))
	page = """<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>%s</title><style>
:root{color-scheme:light dark}body{margin:0;font:16px/1.5 system-ui,sans-serif;background:light-dark(#fafaf8,#1a1a19);color:light-dark(#111,#eee)}
main{max-width:1400px;margin:0 auto;padding:28px max(16px,3vw)}h1{font-weight:500;margin:0 0 6px}
.g{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%%,380px),1fr));gap:18px;margin-top:20px}
figure{margin:0;background:light-dark(#eee,#262624);padding:10px;position:relative}figure img{width:100%%;display:block}
figure b{position:absolute;top:14px;left:16px;background:#ffe600;color:#111;font-size:22px;padding:2px 12px}
figcaption{font-size:13px;opacity:.7;margin-top:8px}.fail{aspect-ratio:1;display:grid;place-items:center;opacity:.7;padding:20px}
</style></head><body><main><h1>%s</h1><p>Reply with the number you like, and any notes (for example "3, with the nozzle of 5").</p>
<div class=g>%s</div></main></body></html>""" % (html.escape (title), html.escape (title), "".join (cards))
	p = os.path.join (out_dir, "index.html")
	open (p, "w").write (page)
	return p


def turnaround_prompt (notes, proportions):
	"""the picked concept (the first input image) redrawn as a three-view sheet"""
	return ("Redraw the object in the first image as an engineering turnaround sheet: three orthographic views side by side "
	        "at the same scale, left to right: front, side, back. Same design, details, materials and colours as the image. "
	        "Changes from the image: %s. Proportions: %s. "
	        "Plain light grey background, even shadowless lighting, the views aligned on one baseline with space between them, "
	        "no perspective, no text, no labels, no dimension lines, no logos." % (notes or "none", proportions or "as in the image"))


def turnaround (out_dir, pick, notes, proportions, style_images=(), gen=default_gen):
	os.makedirs (out_dir, exist_ok=True)
	prompt = turnaround_prompt (notes, proportions)
	t = time.time ()
	data, text = gen (prompt, images=[pick] + list (style_images), aspect="16:9")
	path = os.path.join (out_dir, "sheet.png")
	open (path, "wb").write (data)
	json.dump ({"pick": pick, "notes": notes, "proportions": proportions, "prompt": prompt, "seconds": round (time.time () - t, 1)},
	           open (os.path.join (out_dir, "turnaround.json"), "w"), indent=1)
	print (path)
	return path


def main ():
	ap = argparse.ArgumentParser ()
	ap.add_argument ("cmd", choices=["round", "gallery", "turnaround"])
	ap.add_argument ("dir")
	ap.add_argument ("--brief")
	ap.add_argument ("--style", nargs="*", default=[])
	ap.add_argument ("--title", default="Concepts")
	ap.add_argument ("--pick")
	ap.add_argument ("--notes", default="")
	ap.add_argument ("--proportions", default="")
	a = ap.parse_args ()
	if a.cmd == "round":
		run_round (a.dir, prompts_from_brief (json.load (open (a.brief))), a.style)
	elif a.cmd == "gallery":
		print (gallery (a.dir, a.title))
	else:
		turnaround (a.dir, a.pick, a.notes, a.proportions, a.style)


if __name__ == "__main__":
	main ()
