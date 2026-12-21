# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The fine grain that the Vulkan client lays over the DG-V's atlases close by (outside Blender):

    out/assetvenv/bin/python dgv_detail_tex.py <work dir> [<Textures dir>]

dgvb_top, dgvb_low and dgvb_mech, each _detail (grey: albedo x (0.5 + it)) and _detnorm (relief), 1024 texels, tiling;
eight of their texels to one of the atlas's, so a tile covers about 0.58 m of the white skin (0.6 mm a texel), 0.66 m
of the heat shield and 0.35 m of the machinery. They hold only what is finer than the atlases can: they average to
nothing, and nothing in them is large enough to show as a repeat."""

import math, os, subprocess, sys
import numpy as np
from PIL import Image
from scipy import ndimage
HERE = os.path.dirname (os.path.abspath (__file__))
ENC = os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py'))
S = 1024
rng = np.random.default_rng (501)

def noise (s, sy=None):
	"""tiling noise of a feature size in texels, mean 0, deviation 1"""
	a = ndimage.gaussian_filter (rng.standard_normal ((S, S)), (s if sy is None else sy, s), mode='wrap'); a -= a.mean (); return a / a.std ()

def scratches (n, length, depth=1.0, curve=.25):
	"""hairlines: a height map, 0 or below"""
	a = np.zeros ((S, S), np.float32)
	for _ in range (n):
		x, y = rng.uniform (0, S, 2); t = rng.uniform (0, 2 * math.pi); k = rng.uniform (.3, 1) * depth; b = rng.normal (0, curve / length)
		for i in range (int (rng.uniform (.3, 1) * length)): a[int (y) % S, int (x) % S] = -k; x += math.cos (t); y += math.sin (t); t += b
	return ndimage.gaussian_filter (a, .55, mode='wrap')

def weave (period):
	"""a plain weave: height 0..1"""
	y, x = np.mgrid[0:S, 0:S]; u = x / period; v = y / period
	a = np.abs (np.sin (math.pi * u)); b = np.abs (np.sin (math.pi * v)); over = (np.floor (u) + np.floor (v)) % 2
	return np.where (over > 0, a * (.55 + .45 * np.sin (math.pi * (v % 1))), b * (.55 + .45 * np.sin (math.pi * (u % 1))))

def top ():
	"""white coat over fabric: the weave just prints through, a little stipple, a few hairlines"""
	w = weave (4.0); w -= w.mean (); st = noise (2.6); sc = scratches (46, 110)
	return .014 * w / w.std () + .010 * noise (1.0) + .010 * noise (14) + .05 * sc, .022 * w / w.std () + .016 * st + .05 * sc

def low ():
	"""coated silica tile: a sandy glaze with pinholes"""
	p = np.zeros ((S, S), np.float32); i = rng.integers (0, S, (2600, 2)); p[i[:, 0], i[:, 1]] = -rng.uniform (.4, 1, 2600); p = ndimage.gaussian_filter (p, .9, mode='wrap') * 6
	return .026 * noise (.9) + .022 * noise (3) + .020 * noise (12) + .06 * p, .045 * noise (1.2) + .035 * noise (4) + .16 * p

def mech ():
	"""paint, cast and cut metal alike: a fine tooth and hairlines"""
	sc = scratches (150, 90)
	return .020 * noise (.8) + .018 * noise (5) + .06 * sc, .026 * noise (1.2) + .020 * noise (4) + .09 * sc

def main ():
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 else None
	for name, f in (('top', top), ('low', low), ('mech', mech)):
		d, h = f ()
		d = np.clip (.5 + d - d.mean (), 0, 1)
		gx = (np.roll (h, -1, 1) - np.roll (h, 1, 1)) / 2; gy = (np.roll (h, -1, 0) - np.roll (h, 1, 0)) / 2; l = np.sqrt (gx * gx + gy * gy + 1)
		n = np.dstack ([-gx / l * .5 + .5, -gy / l * .5 + .5, np.ones ((S, S))])
		for sfx, a, kind in (('detail', d, 'gray'), ('detnorm', n, 'normal')):
			p = os.path.join (work, 'dgvb_%s_%s.png' % (name, sfx)); Image.fromarray (np.clip (a * 255 + .5, 0, 255).astype (np.uint8)).save (p)
			if tex: subprocess.check_call ([sys.executable, ENC, p, os.path.join (tex, 'DeltaGliderV', 'dgvb_%s_%s.dds' % (name, sfx)), kind])

if __name__ == '__main__': main ()
