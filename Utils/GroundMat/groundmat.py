#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The ground materials of the Vulkan client (Textures/Ground): scanned
surfaces laid over the planets' textures close to the camera
(Shaders/groundmat.glsl).

  groundmat.py fetch [--src DIR]     the CC0 scans (sources.json: URL, SHA-256)
  groundmat.py make  [--src DIR]     -> Textures/Ground/<layer>.dds, <layer>_norm.dds; bark.dds, bark_norm.dds

A layer's colour is stored as its ratio to the material's mean (a quarter:
1; sRGB), as the planet's texture gives the colour: only the variation
about it comes from the scan. Its occlusion is laid into it; alpha: the
height (mean 0.5), for the blending of two materials. Normals: BC5, OpenGL
(y up). 1024 x 1024 each, with mip levels. The order of LAYERS is that of
groundmat.glsl's GM_ constants and of PlanetSurface.cpp's list.
"""

import argparse, hashlib, io, json, os, shutil, sys, urllib.request, zipfile
import numpy as np
from PIL import Image

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'runway'))
import make_pavement as mp
N = 1024

# name, scan, saturation kept of the scan's colour variation, contrast
LAYERS = [
	('grass', 'Grass004', 0.6, 0.85), ('drygrass', 'withered_grass', 0.7, 1.0), ('litter', 'forest_leaves_02', 0.45, 0.9),
	('gravel', 'dry_ground_rocks', 0.6, 1.0), ('sand', 'gravelly_sand', 0.7, 1.0), ('dune', 'Ground080', 1.0, 1.0),
	('rock', 'Rock050', 0.7, 0.9), ('stony', 'rocks_ground_02', 0.7, 0.9), ('snow', 'Snow010A', 0.3, 1.0),
	('regolith', 'moon_01', 0.0, 1.0), ('dust', 'moon_macro_01', 0.0, 1.0), ('moss', 'Ground037', 0.5, 0.9),
]
BARK, BARK_MEAN = 'Bark014', (0.105, 0.080, 0.060)

lin = lambda c: np.where (c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
srgb = lambda c: np.where (c <= 0.0031308, c * 12.92, 1.055 * np.power (np.clip (c, 0, None), 1 / 2.4) - 0.055)


def fetch (src):
	os.makedirs (src, exist_ok=True)
	with open (os.path.join (HERE, 'sources.json')) as f: files = json.load (f)['files']
	for s in files:
		p = os.path.join (src, s['file'])
		if not os.path.exists (p):
			print ('fetching', s['url'])
			req = urllib.request.Request (s['url'], headers={'User-Agent': 'asset-fetch'})
			with urllib.request.urlopen (req) as r, open (p, 'wb') as o: shutil.copyfileobj (r, o)
		h = hashlib.sha256 (open (p, 'rb').read ()).hexdigest ()
		if h != s['sha256']: raise SystemExit ('%s: SHA-256 %s, expected %s' % (s['file'], h, s['sha256']))
	print ('%d sources verified in %s' % (len (files), src))


def image (src, scan, what):
	"""a map as floats 0-1: ambientCG's zip or Poly Haven's files"""
	z = os.path.join (src, scan + '_1K-PNG.zip')
	if os.path.exists (z):
		name = {'colour': 'Color', 'normal': 'NormalGL', 'height': 'Displacement', 'ao': 'AmbientOcclusion'}[what]
		with zipfile.ZipFile (z) as f: im = Image.open (io.BytesIO (f.read ('%s_1K-PNG_%s.png' % (scan, name)))); im.load ()
	else:
		name = {'colour': 'Diffuse', 'normal': 'nor_gl', 'height': 'Displacement', 'ao': 'AO'}[what]
		im = Image.open (os.path.join (src, '%s_%s.png' % (scan, name)))
	a = np.asarray (im).astype (np.float32)
	a /= 65535.0 if a.max () > 255.0 or im.mode.startswith ('I') else 255.0
	if a.ndim == 2 and what in ('colour', 'normal'): a = np.repeat (a[..., None], 3, 2)
	if a.ndim == 3 and what in ('height', 'ao'): a = a[..., 0]
	a = a[..., :3] if a.ndim == 3 else a
	assert a.shape[0] == N and a.shape[1] == N, (scan, what, a.shape)
	return a


def halve (a): return 0.25 * (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2])


def dds (path, levels, four):
	import struct
	h, w = levels[0].shape[:2]
	hdr = struct.pack ('<4sIIIIIII11I', b'DDS ', 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w, (w // 4) * (h // 4) * 16, 0, len (levels), *([0] * 11))
	pf = struct.pack ('<II4sIIIII', 32, 0x4, four, 0, 0, 0, 0, 0)
	with open (path, 'wb') as f:
		f.write (hdr + pf + struct.pack ('<IIIII', 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0))
		for l in levels:
			if four == b'ATI2': f.write (mp.bc5_encode (l)); continue
			H, W = (l.shape[0] + 3) // 4 * 4, (l.shape[1] + 3) // 4 * 4
			l = np.pad (l, ((0, H - l.shape[0]), (0, W - l.shape[1]), (0, 0)), mode='edge')
			c = np.frombuffer (mp.bc1_encode (l[..., :3]), np.uint8).reshape (-1, 8)
			a = mp.bc4_blocks (np.clip (l[..., 3] * 255.0, 0, 255).reshape (H // 4, 4, W // 4, 4).transpose (0, 2, 1, 3).reshape (-1, 16))
			f.write (np.concatenate ([a, c], axis=1).tobytes ())


def make (src, out):
	os.makedirs (out, exist_ok=True)
	for name, scan, sat, con in LAYERS:
		c = lin (image (src, scan, 'colour'))
		ao = image (src, scan, 'ao')
		c = c * (0.4 + 0.6 * ao)[..., None]
		# (large blotches would show the tiling: the scan's variation wider than an eighth of it, taken out by two thirds)
		F = np.fft.fft2 (np.log (np.maximum (c, 1e-3)), axes=(0, 1))
		k = np.hypot (np.fft.fftfreq (N)[:, None], np.fft.fftfreq (N)[None, :]) * N
		F *= (1 - 0.67 * np.exp (-(k / 6.0) ** 2) * (k > 0))[..., None]
		c = np.exp (np.real (np.fft.ifft2 (F, axes=(0, 1))))
		r = c / c.mean (axis=(0, 1))
		y = (r @ np.array ([0.2126, 0.7152, 0.0722], np.float32))[..., None]
		r = np.clip (1 + con * (y + sat * (r - y) - 1), 0.02, 4.0)
		r /= r.mean (axis=(0, 1))
		h = image (src, scan, 'height')
		lo, hi = np.percentile (h, (0.5, 99.5))
		h = np.clip ((h - lo) / max (hi - lo, 1e-4), 0, 1)
		h = np.clip (h + 0.5 - np.median (h), 0, 1)
		n = image (src, scan, 'normal')[..., :2] * 2 - 1
		n -= n.mean (axis=(0, 1))
		L = np.concatenate ([r * 0.25, h[..., None]], axis=2).astype (np.float32)
		ls, ns = [], []
		while True:
			e = L.copy (); e[..., :3] = srgb (np.clip (L[..., :3], 0, 1)); ls.append (e.astype (np.float32)); ns.append (n.astype (np.float32))
			if L.shape[0] == 1: break
			L, n = halve (L), halve (n)
		dds (os.path.join (out, name + '.dds'), ls, b'DXT5'); dds (os.path.join (out, name + '_norm.dds'), ns, b'ATI2')
		print ('%-9s %-18s rms ratio %.2f  rms slope %.2f' % (name, scan, r.std (), np.sqrt ((ns[0] ** 2).sum (2).mean ())), flush=True)

	# the trees' bark (the client's ScatterAssets.cpp): its colour itself, dulled, mean BARK_MEAN;
	# normals y down (along v, material.glsl)
	c = lin (image (src, BARK, 'colour')) * (0.4 + 0.6 * image (src, BARK, 'ao'))[..., None]
	y = (c @ np.array ([0.2126, 0.7152, 0.0722], np.float32))[..., None]
	c = y + 0.5 * (c - y)
	c *= np.array (BARK_MEAN, np.float32) / c.mean (axis=(0, 1))
	n = (image (src, BARK, 'normal')[..., :2] * 2 - 1) * np.array ([1, -1], np.float32)
	L, n, ls, ns = halve (np.concatenate ([c, np.ones ((N, N, 1))], axis=2).astype (np.float32)), halve (n), [], []
	while True:
		e = L.copy (); e[..., :3] = srgb (np.clip (L[..., :3], 0, 1)); ls.append (e.astype (np.float32)); ns.append (n.astype (np.float32))
		if L.shape[0] == 1: break
		L, n = halve (L), halve (n)
	dds (os.path.join (out, 'bark.dds'), ls, b'DXT5'); dds (os.path.join (out, 'bark_norm.dds'), ns, b'ATI2')


if __name__ == '__main__':
	a = argparse.ArgumentParser (); a.add_argument ('cmd', choices=['fetch', 'make']); a.add_argument ('--src', default=os.path.join (ROOT, 'out', 'groundmat-src'))
	a.add_argument ('--out', default=os.path.join (ROOT, 'Textures', 'Ground')); a = a.parse_args ()
	fetch (a.src) if a.cmd == 'fetch' else make (a.src, a.out)
