# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Tests for concepts.py (no network: the image generator is a fake).
  python3 -m unittest Utils/ConceptArt/test_concepts.py -v"""

import io, json, os, sys, tempfile, unittest
sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))
from PIL import Image
import concepts


def png ():
	b = io.BytesIO ()
	Image.new ("RGB", (4, 4), (200, 200, 200)).save (b, "PNG")
	return b.getvalue ()


class Fake:
	def __init__ (self, fail=()):
		self.calls, self.fail = [], set (fail)

	def __call__ (self, prompt, images=(), **kw):
		self.calls.append (prompt)
		if prompt in self.fail: raise RuntimeError ("HTTP 429: quota")
		return png (), "ok"


class Round (unittest.TestCase):
	def setUp (self):
		self.d = tempfile.mkdtemp ()

	def test_round_writes_numbered_images (self):
		res = concepts.run_round (self.d, ["a", "b", "c"], [], gen=Fake (), threads=1)
		for n in (1, 2, 3): self.assertTrue (os.path.exists (os.path.join (self.d, "%02d.png" % n)))
		j = json.load (open (os.path.join (self.d, "round.json")))
		self.assertEqual ([e["n"] for e in j], [1, 2, 3])
		self.assertTrue (all (e["error"] is None for e in j))
		self.assertEqual (len (res), 3)

	def test_round_records_failure (self):
		concepts.run_round (self.d, ["a", "b", "c"], [], gen=Fake (fail=["b"]), threads=1)
		j = json.load (open (os.path.join (self.d, "round.json")))
		self.assertIn ("429", j[1]["error"])
		self.assertIsNone (j[1]["file"])
		self.assertFalse (os.path.exists (os.path.join (self.d, "02.png")))
		self.assertEqual (j[2]["file"], "03.png")

	def test_round_resumes (self):
		concepts.run_round (self.d, ["a", "b"], [], gen=Fake (), threads=1)
		f = Fake ()
		concepts.run_round (self.d, ["a", "b"], [], gen=f, threads=1)
		self.assertEqual (f.calls, [])

	def test_gallery_lists_all (self):
		concepts.run_round (self.d, ["a", "b", "c"], [], gen=Fake (fail=["b"]), threads=1)
		p = concepts.gallery (self.d, "Test round")
		h = open (p).read ()
		for s in ("01.png", "03.png", "no image", "429", "Test round"): self.assertIn (s, h)


class Turnaround (unittest.TestCase):
	def test_turnaround_prompt_has_views_and_notes (self):
		p = concepts.turnaround_prompt ("inline mount on the stack axis", "flange 0.9 m")
		for w in ("front", "side", "back", "orthographic", "inline mount on the stack axis", "flange 0.9 m"): self.assertIn (w, p)

	def test_turnaround_writes_sheet (self):
		d = tempfile.mkdtemp ()
		pick = os.path.join (d, "pick.png"); open (pick, "wb").write (png ())
		f = Fake ()
		concepts.turnaround (d, pick, "n", "p", gen=f)
		self.assertTrue (os.path.exists (os.path.join (d, "sheet.png")))
		self.assertEqual (json.load (open (os.path.join (d, "turnaround.json")))["pick"], pick)


if __name__ == "__main__":
	unittest.main ()
