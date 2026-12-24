# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's textures composited from the painted layers (paint/) over the base materials:
colour (DXT1), _norm (ATI2), _rghn (smoothness) and _metal maps, as the Vulkan client reads them.
Called by build.py. The base materials' grain is procedural, except the gold foil's crinkle, which is
the CC0 scan Foil002 of ambientCG (Utils/PartKit/sources.json; partkit.py fetch downloads it)."""

import io, json, math, os, sys, zipfile
import numpy as np
from PIL import Image

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..'))
sys.path.insert (0, os.path.dirname (HERE)); sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import atlas as at
import paint as pt

SRC_DIRS = [os.environ.get ('DGV_CC0', ''), os.path.join (ROOT, 'out', 'partkit-src'), '/home/jared/projects/orbiter/out/partkit-src']

def srgb_to_lin (c): return np.where (c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def lin_to_srgb (c): return np.where (c <= 0.0031308, c * 12.92, 1.055 * np.power (np.clip (c, 0, None), 1 / 2.4) - 0.055)

_cc0 = {}
def cc0 (asset, kind):
	if (asset, kind) not in _cc0:
		for d in SRC_DIRS:
			p = os.path.join (d, '%s_1K-PNG.zip' % asset) if d else ''
			if p and os.path.exists (p): break
		else: raise SystemExit ('the CC0 scan %s is missing: run Utils/PartKit/partkit.py fetch (or set DGV_CC0 to the folder of the zips)' % asset)
		with zipfile.ZipFile (p) as z:
			im = Image.open (io.BytesIO (z.read ('%s_1K-PNG_%s.png' % (asset, kind))))
			if im.mode == 'P': im = im.convert ('RGB')
			a = np.asarray (im, dtype=np.float32)
		_cc0[(asset, kind)] = a / (65535.0 if a.max () > 255 else 255.0)
	return _cc0[(asset, kind)]

def tile_sample (img, u, v, size_m):
	n = img.shape[0]
	xi = np.floor ((u / size_m) % 1.0 * n).astype (np.int32) % n; yi = np.floor ((v / size_m) % 1.0 * n).astype (np.int32) % n
	return img[yi, xi]


def compose (B, layers):
	"""(colour sRGB (n, n, 3), normal (n, n, 3) -1..1, smoothness, metalness) of one atlas"""
	mat, tone, height, marks = layers
	n = B.size
	M = sorted (pt.MATERIALS.values ())
	nm = max (m[0] for m in M) + 1
	col = np.zeros ((nm, 3), np.float32); sm = np.zeros (nm, np.float32); me = np.zeros (nm, np.float32); grain = [None] * nm
	for i, c, s, mt, g in M: col[i] = srgb_to_lin (np.array (c, np.float32) / 255.0); sm[i] = s; me[i] = mt; grain[i] = g
	u, v = B.uv[..., 0], B.uv[..., 1]
	rgb = col[mat]; smooth = sm[mat]; metal = me[mat]
	h = height.astype (np.float32).copy ()
	# the materials' grain
	ff = np.minimum (180.0, 0.3 * B.ppm)   # (no finer than the texels can carry)
	fine = pt.vnoise (u * ff, v * ff, 101); mid = pt.vnoise (u * 23.0, v * 23.0, 102)
	gid = np.zeros (nm, np.int8)
	for i, g in enumerate (grain): gid[i] = {'paint': 1, 'tile': 2, 'metal': 3, 'foil': 4}.get (g, 0)
	G = gid[mat]
	k = (G == 1); rgb[k] *= (1 + 0.018 * fine + 0.02 * mid)[k][:, None]; smooth[k] += (0.04 * mid)[k]; h[k] += (fine * 0.00004)[k]
	k = (G == 2); rgb[k] *= (1 + 0.04 * fine + 0.04 * mid)[k][:, None]; smooth[k] += (0.08 * mid)[k]; h[k] += (fine * 0.00008)[k]
	k = (G == 3)
	if k.any ():
		br = pt.vnoise (u * np.minimum (400.0, 0.4 * B.ppm), v * 6.0, 103)
		rgb[k] *= (1 + 0.05 * br + 0.03 * mid)[k][:, None]; smooth[k] += (0.06 * br)[k]
	nrm = at.normal_from_height (h, B.ppm)
	k = (G == 4)
	if k.any ():
		fn = tile_sample (cc0 ('Foil002', 'NormalDX'), u, v, 0.8)[..., :3] * 2 - 1
		fr = tile_sample (cc0 ('Foil002', 'Roughness'), u, v, 0.8)
		if fr.ndim == 3: fr = fr[..., 0]
		mixn = nrm.copy ()
		mixn[..., 0] += fn[..., 0] * 0.55; mixn[..., 1] += fn[..., 1] * 0.55
		mixn /= np.linalg.norm (mixn, axis=-1, keepdims=True)
		nrm[k] = mixn[k]
		smooth[k] = np.clip (smooth[k] + (0.5 - fr[k]) * 0.3, 0, 1)
		rgb[k] *= (0.9 + 0.2 * (fn[..., 2][k] - 0.8))[:, None]
	rgb = rgb * tone[..., None]
	a = marks[..., 3:4]
	rgb = rgb * (1 - a) + srgb_to_lin (marks[..., :3]) * a
	return np.clip (lin_to_srgb (rgb), 0, 1), nrm, np.clip (smooth, 0, 1), np.clip (metal, 0, 1)


def read_layers (key, size):
	P = os.path.join (HERE, 'paint')
	mat = np.array (Image.open (os.path.join (P, key + '_mat.png')))
	tone = np.array (Image.open (os.path.join (P, key + '_tone.png'))).astype (np.float32) / 128.0
	height = (np.array (Image.open (os.path.join (P, key + '_height.png'))).astype (np.float32) - 32768.0) * 1e-6
	marks = np.array (Image.open (os.path.join (P, key + '_marks.png')).convert ('RGBA')).astype (np.float32) / 255.0
	if mat.shape[0] != size: raise SystemExit ('paint/%s_mat.png is %d px, the atlas %d: run paint.py' % (key, mat.shape[0], size))
	return mat, tone, height, marks


def down (a, f):
	if f == 1: return a
	n = a.shape[0] // f
	return a.reshape (n, f, n, f, -1).mean ((1, 3)).reshape ((n, n) + a.shape[2:])


def textures (parts, A, layout, info, texdir, bakes=None, png=None):
	import ddsenc
	want = pt.layout_hash (A, info)
	have = json.load (open (os.path.join (HERE, 'paint', 'layout.json')))['hash']
	if want != have: raise SystemExit ('the painted layers belong to another atlas layout (%s, now %s): run paint.py' % (have, want))
	if bakes is None: bakes = at.bake ([parts.m[l] for l in parts.order], A, info)
	for key, B in bakes.items ():
		rgb, nrm, smooth, metal = compose (B, read_layers (key, B.size))
		hand = os.path.join (HERE, 'paint', key + '_hand.png')
		if os.path.exists (hand):
			hd = np.array (Image.open (hand).convert ('RGBA')).astype (np.float32) / 255.0
			rgb = rgb * (1 - hd[..., 3:4]) + hd[..., :3] * hd[..., 3:4]
		stem = os.path.join (texdir, A[key]['texture'].replace ('/', os.sep))
		os.makedirs (os.path.dirname (stem), exist_ok=True)
		one = np.ones (rgb.shape[:2] + (1,), np.float32)
		def put (img, sfx, kind, fmt):
			lv = ddsenc.mips (img.astype (np.float32), kind)
			ddsenc.write (stem + sfx + '.dds', img.shape[1], img.shape[0], fmt, ddsenc.encode (lv, fmt))
		put (np.concatenate ((rgb, one), -1), '', 'color', 'DXT1')
		nf = B.size // A[key].get ('normalSize', B.size)
		n2 = down (nrm, nf); n2 = n2 / np.linalg.norm (n2, axis=-1, keepdims=True)
		put (np.concatenate ((n2[..., :2] * 0.5 + 0.5, np.ones (n2.shape[:2] + (2,), np.float32)), -1), '_norm', 'normal', 'ATI2')
		s2 = down (smooth[..., None], 2); put (np.concatenate ((s2, s2, s2, np.ones_like (s2)), -1), '_rghn', 'gray', 'DXT1')
		m2 = down (metal[..., None], 4); put (np.concatenate ((m2, m2, m2, np.ones_like (m2)), -1), '_metal', 'gray', 'DXT1')
		if png:
			os.makedirs (png, exist_ok=True)
			Image.fromarray ((rgb * 255 + 0.5).astype (np.uint8)).save (os.path.join (png, key + '_colour.png'))
			Image.fromarray (((nrm * 0.5 + 0.5) * 255 + 0.5).astype (np.uint8)).save (os.path.join (png, key + '_norm.png'))
		print ('TEXTURE %s.dds (+ _norm, _rghn, _metal): %d px' % (stem, B.size))


def decal_sheet (path):
	"""paint/decals.png -> the markings texture (DXT5)"""
	import ddsenc
	img = np.array (Image.open (os.path.join (HERE, 'paint', 'decals.png')).convert ('RGBA')).astype (np.float32) / 255.0
	os.makedirs (os.path.dirname (path), exist_ok=True)
	ddsenc.write (path, img.shape[1], img.shape[0], 'DXT5', ddsenc.encode (ddsenc.mips (img, 'color'), 'DXT5'))
