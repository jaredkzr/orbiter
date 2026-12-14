# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""mattex's scan reader, without Blender: out/assetvenv/bin/python -m unittest Utils/PartKit/test_mattex.py"""

import io, os, sys, tempfile, unittest, zipfile
import numpy as np
from PIL import Image

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, HERE)
import mattex


class Cc0 (unittest.TestCase):
	def test_palette_colour_scan_reads_as_its_colours (self):
		# (ambientCG's Foil002 colour map is a palette PNG: its indices are not its colours)
		gold = (238, 216, 148)
		im = Image.new ('RGB', (8, 8), gold).convert ('P', palette=Image.Palette.ADAPTIVE)
		self.assertEqual (im.mode, 'P')
		buf = io.BytesIO (); im.save (buf, 'PNG')
		with tempfile.TemporaryDirectory () as d:
			with zipfile.ZipFile (os.path.join (d, 'Test001_1K-PNG.zip'), 'w') as z:
				z.writestr ('Test001_1K-PNG_Color.png', buf.getvalue ())
			mattex._src = d
			mattex._cache.clear ()
			c = mattex.cc0 ('Test001', 'Color')
		want = mattex.srgb_to_lin (np.array (gold) / 255.0)
		np.testing.assert_allclose (c.mean (axis=(0, 1)), want, atol=0.02)

	def test_foil_reads_its_scan_as_colours (self):
		src = os.path.join (HERE, '..', '..', 'out', 'partkit-src')
		if not os.path.exists (os.path.join (src, 'Foil002_1K-PNG.zip')): self.skipTest ('no sources (partkit.py fetch)')
		mattex._src = src
		mattex._cache.clear ()
		rgb = mattex.base_foil ().rgb.mean (axis=(0, 1))
		self.assertGreater (rgb[0], 0.5)            # gold, not the palette's indices (about 0.001)
		self.assertGreater (rgb[0], rgb[2] * 1.5)

	def test_machined_metal_pattern_is_the_scans_not_its_palette (self):
		# (Metal009's colour map is a palette PNG: read as indices its pattern varied by about 65 %, the kit-wide streaks)
		src = os.path.join (HERE, '..', '..', 'out', 'partkit-src')
		if not os.path.exists (os.path.join (src, 'Metal009_1K-PNG.zip')): self.skipTest ('no sources (partkit.py fetch)')
		mattex._src = src
		mattex._cache.clear ()
		rgb = mattex.base_metal ().rgb
		self.assertLess (rgb[..., 0].std () / rgb[..., 0].mean (), 0.05)


if __name__ == '__main__':
	unittest.main ()
