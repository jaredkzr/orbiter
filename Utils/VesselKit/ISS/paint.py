#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The station's textures (procedural; CC0 scans from ambientCG for cloth, metal and paint
grain, the zips named in Utils/PartKit/mattex.py). Colour, _norm, _rghn (smoothness), _metal.

    out/assetvenv/bin/python Utils/VesselKit/ISS/paint.py --src <zips> --work <png dir> [--out Src/Vessel/ISS/Textures] [--only NAME,..]

  st_lab     aluminium shields with stamped braces (Unity, Destiny, Quest)      6.94 m a repeat
  st_node    plain shield panels with bolts and small covers (Harmony, Tranquility)
  st_kibo    panels with fine lengthwise ribs (Kibo)
  st_smooth  large polished panels (Columbus, Leonardo)
  st_rus     off-white blankets in patches, straps (Russian segment)
  st_cloth   white beta cloth, creased, with its fasteners (truss, boxes)      3.47 m a repeat
  st_trim    everything else (cells.py)
  st_saw_f/b cell side and back of the solar wings; st_rsol Russian arrays; st_rad radiators
"""

import argparse, math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname (os.path.abspath (__file__)); ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..'))
sys.path[:0] = [HERE, os.path.join (ROOT, 'Utils', 'PartKit'), os.path.join (ROOT, 'Utils', 'BlenderMsh')]
import mattex as mx
from cells import CELLS, N as GN, SIZE

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
gf = lambda a, s: ndimage.gaussian_filter (a, s, mode='wrap')

def noise (n, scale, seed, m=None):
	"""smooth tileable noise, about -1..1; scale in pixels"""
	m = m or n; k = 1
	while scale / k > 8 and n % (2 * k) == 0 and m % (2 * k) == 0 and m // k > 32: k *= 2   # (coarse noise: made small, then enlarged)
	a = gf (np.random.default_rng (seed).standard_normal ((m // k, n // k)).astype (np.float32), scale / k)
	if k > 1: a = ndimage.zoom (a, k, order=3, mode='grid-wrap', grid_mode=True)
	return a / (2.2 * a.std () + 1e-12)

def scan (asset, kind, n, reps):
	"""a CC0 scan, repeated over an n x n sheet"""
	a = mx.cc0 (asset, kind, 1); k = max (1, n // reps)
	if a.shape[0] != k: a = mx._resize (a, k) if a.shape[0] % k == 0 else ndimage.zoom (a, (k / a.shape[0], k / a.shape[1]) + (1,) * (a.ndim - 2), order=1, mode='grid-wrap')
	return np.tile (a, (math.ceil (n / k), math.ceil (n / k)) + (1,) * (a.ndim - 2))[:n, :n].astype (np.float32)

def grain (asset, n, reps, sigma=0.12):
	a = mx.grey (scan (asset, 'Color', n, reps)); a = a / gf (a, n / reps / 6); return np.clip (a - 1, -3 * sigma, 3 * sigma)

def crumple (n, seed, count=46, kmax=9):
	"""creased cloth or foil: folded waves (sharp creases, flat facets), warped and in patches"""
	g = np.random.default_rng (seed); y, x = np.mgrid[0:n, 0:n].astype (np.float32) / n
	wx, wy = 0.05 * noise (n, n / 9, seed + 1), 0.05 * noise (n, n / 9, seed + 2); h = np.zeros ((n, n), np.float32)
	for i in range (count):
		k = g.integers (-kmax, kmax + 1, 2)
		if not k.any (): continue
		f = float (np.hypot (*k)); ph = (k[0] * (x + wx) + k[1] * (y + wy) + g.random ()) % 1.0
		m = np.clip (0.5 + noise (n, n / 7, seed + 10 + i), 0, 1.2) if i % 2 else 1.0
		h += m * np.abs (2 * ph - 1) ** (1.0 if i % 3 else 2.0) / f ** 1.1
	return (h - h.mean ()) / h.std ()

class Sheet:
	"""a tileable surface: linear colour, height [m], smoothness, metalness; px: metres a pixel"""
	def __init__ (s, n, size, rgb, smooth, metal=0.0, m=None):
		m = m or n; s.n, s.m, s.px = n, m, size / n
		s.rgb = np.ones ((m, n, 3), np.float32) * np.array (rgb, np.float32); s.h = np.zeros ((m, n), np.float32); s.fine = np.zeros ((m, n), np.float32)
		s.sm = np.full ((m, n), smooth, np.float32); s.me = np.full ((m, n), metal, np.float32)
	def ix (s, x0, y0, x1, y1):
		"""the pixels of a rectangle [m], wrapped round"""
		i = lambda a: int (round (a / s.px))
		return np.ix_ (np.arange (i (y0), max (i (y1), i (y0) + 1)) % s.m, np.arange (i (x0), max (i (x1), i (x0) + 1)) % s.n)
	def rect (s, x0, y0, x1, y1, col=None, h=None, sm=None, me=None, mul=None):
		q = s.ix (x0, y0, x1, y1)
		if col is not None: s.rgb[q] = col
		if mul is not None: s.rgb[q] *= mul
		if h is not None: s.h[q] += h
		if sm is not None: s.sm[q] = sm
		if me is not None: s.me[q] = me
	def frame (s, x0, y0, x1, y1, w, **k):
		for a in ((x0, y0, x1, y0 + w), (x0, y1 - w, x1, y1), (x0, y0, x0 + w, y1), (x1 - w, y0, x1, y1)): s.rect (*a, **k)
	def dot (s, x, y, r, col=None, h=None, sm=None, me=None, mul=None):
		k = int (math.ceil (r / s.px)) + 1; cx, cy = x / s.px, y / s.px; ix, iy = int (cx), int (cy)
		yy, xx = np.mgrid[iy - k:iy + k + 1, ix - k:ix + k + 1]; a = np.clip (r / s.px + 0.5 - np.hypot (xx + 0.5 - cx, yy + 0.5 - cy), 0, 1); q = (yy % s.m, xx % s.n)
		if col is not None: s.rgb[q] = s.rgb[q] * (1 - a[..., None]) + np.array (col) * a[..., None]
		if mul is not None: s.rgb[q] *= 1 + (mul - 1) * a[..., None]
		if h is not None: s.h[q] += h * a
		if sm is not None: s.sm[q] = s.sm[q] * (1 - a) + sm * a
		if me is not None: s.me[q] = s.me[q] * (1 - a) + me * a
	def line (s, x0, y0, x1, y1, w, h=None, mul=None, col=None):
		"""a soft-edged bar between two points (not wrapped: keep it inside)"""
		pad = w; a, b = min (x0, x1) - pad, max (x0, x1) + pad; c, d = min (y0, y1) - pad, max (y0, y1) + pad
		i = lambda t: int (t / s.px); xx, yy = np.meshgrid ((np.arange (i (a), i (b) + 1) + 0.5) * s.px, (np.arange (i (c), i (d) + 1) + 0.5) * s.px)
		dx, dy = x1 - x0, y1 - y0; L2 = dx * dx + dy * dy + 1e-12; t = np.clip (((xx - x0) * dx + (yy - y0) * dy) / L2, 0, 1)
		k = np.clip ((w / 2 - np.hypot (xx - x0 - t * dx, yy - y0 - t * dy)) / s.px + 0.5, 0, 1); q = ((np.arange (i (c), i (d) + 1) % s.m)[:, None], (np.arange (i (a), i (b) + 1) % s.n)[None, :])
		if h is not None: s.h[q] = np.where (k > 0, np.maximum (s.h[q], h * k), s.h[q])
		if mul is not None: s.rgb[q] *= 1 + (mul - 1) * k[..., None]
		if col is not None: s.rgb[q] = s.rgb[q] * (1 - k[..., None]) + np.array (col) * k[..., None]
	def text (s, t, x, y, h, col=(0.03, 0.03, 0.03), rot=False):
		f = ImageFont.truetype (FONT, max (6, int (h / s.px * 1.25))); b = f.getbbox (t); im = Image.new ('L', (b[2] + 2, b[3] + 2), 0)
		ImageDraw.Draw (im).text ((0, 0), t, font=f, fill=255); a = np.asarray (im, np.float32)[b[1]:] / 255
		if rot: a = np.rot90 (a)
		iy, ix = int (y / s.px), int (x / s.px); q = ((np.arange (a.shape[0]) + iy)[:, None] % s.m, (np.arange (a.shape[1]) + ix)[None, :] % s.n)
		s.rgb[q] = s.rgb[q] * (1 - a[..., None]) + np.array (col) * a[..., None]
	def normal (s, soft=0.8, strength=1.0):
		h = gf (s.h, soft) + s.fine; gx = (np.roll (h, -1, 1) - np.roll (h, 1, 1)) / (2 * s.px); gy = (np.roll (h, -1, 0) - np.roll (h, 1, 0)) / (2 * s.px)
		n = np.stack ([-gx * strength, -gy * strength, np.ones_like (h)], -1); return n / np.linalg.norm (n, axis=-1, keepdims=True)

def write (name, s, a, nrm=None, small=True, metal=False, extra=None):
	os.makedirs (a.work, exist_ok=True); os.makedirs (a.out, exist_ok=True); import ddsenc
	j = lambda d, f: os.path.join (d, f)
	def enc (tag, arr, kind):
		p = j (a.work, name + tag + '.png'); mode = {2: 'L', 3: 'RGB'}[arr.ndim]
		Image.fromarray (np.clip (arr * 255 + 0.5, 0, 255).astype (np.uint8), mode).save (p)
		if not a.no_dds: os.system ('"%s" "%s" "%s" "%s" %s > /dev/null' % (sys.executable, j (os.path.join (ROOT, 'Utils', 'BlenderMsh'), 'ddsenc.py'), p, j (a.out, name + tag + '.dds'), kind))
	half = lambda x: (x[0::2, 0::2] + x[1::2, 0::2] + x[0::2, 1::2] + x[1::2, 1::2]) / 4
	s.sm = np.where (s.sm < 0.44, np.minimum (s.sm, 0.28), s.sm)   # (matt paint and cloth: below the smoothness at which the client traces reflections)
	enc ('', mx.lin_to_srgb (np.clip (s.rgb, 0, 1)), 'color'); n = s.normal () if nrm is None else nrm
	enc ('_norm', n * 0.5 + 0.5, 'normal'); enc ('_rghn', half (s.sm) if small else s.sm, 'gray')
	if metal: enc ('_metal', half (s.me), 'gray')
	for t, (arr, kind) in (extra or {}).items (): enc (t, arr, kind)
	print (name, s.rgb.shape, flush=True)

R = np.random.default_rng
LAB = 6.944

def bolts (s, x0, y0, x1, y1, step, r=0.007, inset=0.03, mul=0.55):
	nx, ny = max (1, round ((x1 - x0 - 2 * inset) / step)), max (1, round ((y1 - y0 - 2 * inset) / step))
	for i in range (nx + 1):
		x = x0 + inset + (x1 - x0 - 2 * inset) * i / nx
		for y in (y0 + inset, y1 - inset): s.dot (x, y, r, mul=mul, h=0.002, sm=0.4)
	for i in range (1, ny):
		y = y0 + inset + (y1 - y0 - 2 * inset) * i / ny
		for x in (x0 + inset, x1 - inset): s.dot (x, y, r, mul=mul, h=0.002, sm=0.4)

def tag (s, x, y, g):
	"""a part-number label: dark bronze or tan with a line or two of small print"""
	w, h = g.uniform (0.07, 0.13), 0.035
	if g.random () < 0.5: w, h = h, w
	c = np.array ([0.055, 0.04, 0.022]) if g.random () < 0.7 else np.array ([0.45, 0.36, 0.2]); s.rect (x, y, x + w, y + h, col=c, sm=0.45, me=0.0)
	for k in (0.3, 0.6): s.rect (x + 0.12 * w, y + k * h, x + 0.85 * w, y + (k + 0.12) * h, col=c * 3 if c[0] < 0.1 else c * 0.25)

def metal_base (seed, rgb, sm, brushed=0.03, tone=0.05):
	n = SIZE; s = Sheet (n, LAB, rgb, sm)
	streak = gf (R (seed).standard_normal ((n, n)).astype (np.float32), (0.6, 14)); streak /= streak.std ()
	low = noise (n, 150, seed + 1); mid = noise (n, 22, seed + 2)
	s.rgb *= (1 + brushed * 0.35 * streak + tone * 0.5 * low + tone * 0.25 * mid)[..., None]; s.sm += 0.03 * low + 0.02 * mid - 0.012 * np.abs (streak)
	g = grain ('Metal009', n, 5); s.rgb *= (1 + 0.25 * g)[..., None]; s.fine = 0.00005 * streak + 0.0006 * noise (n, 60, seed + 3)   # (sheet metal is never quite flat)
	return s

def dirt (s, seed, k=1.0):
	"""a little: brownish specks and runs beside the seams (outgassing, thruster soot)"""
	d = np.clip (noise (s.n, 60, seed) * 0.6 + noise (s.n, 9, seed + 1) * 0.5 - 0.45, 0, 1) * 0.22 * k
	s.rgb *= 1 - d[..., None] * np.array ([0.35, 0.5, 0.75]); g = R (seed)
	for _ in range (int (140 * k)): s.dot (g.random () * LAB, g.random () * LAB, g.uniform (0.004, 0.012), mul=0.45)

def st_lab (a):
	s = metal_base (10, (0.60, 0.605, 0.61), 0.52); g = R (11); p = LAB / 6
	for r in range (6):
		for c in range (6):
			x, y = c * p, r * p; s.rect (x, y, x + p, y + p, mul=1 + g.uniform (-0.07, 0.05)); s.sm[s.ix (x, y, x + p, y + p)] += g.uniform (-0.05, 0.05)
			e = 0.045
			if (r + c * 2) % 5 != 3:   # stamped braces
				s.frame (x + 0.03, y + 0.03, x + p - 0.03, y + p - 0.03, 0.035, h=0.006)
				for q in ((x + e, y + e, x + p - e, y + p - e), (x + e, y + p - e, x + p - e, y + e)): s.line (*q, 0.045, h=0.013, mul=1.10)
				s.dot (x + p / 2, y + p / 2, 0.05, h=0.004)
			else:
				for i, (u0, v0, u1, v1) in enumerate (((0.14, 0.14, 0.86, 0.46), (0.14, 0.56, 0.86, 0.86))):
					s.rect (x + u0 * p, y + v0 * p, x + u1 * p, y + v1 * p, h=0.008); s.rect (x + (u0 + 0.05) * p, y + (v0 + 0.05) * p, x + (u1 - 0.05) * p, y + (v1 - 0.05) * p, h=-0.008)
			bolts (s, x, y, x + p, y + p, 0.19)
			if g.random () < 0.6: tag (s, x + g.uniform (0.1, 0.9), y + g.uniform (0.08, 0.16), g)
			if g.random () < 0.3: s.dot (x + g.uniform (0.3, 0.8), y + g.uniform (0.3, 0.8), 0.035, col=(0.08, 0.08, 0.085), h=0.004)
	for i in range (6):
		for q in ((i * p - 0.007, 0, i * p + 0.007, LAB), (0, i * p - 0.007, LAB, i * p + 0.007)): s.rect (*q, mul=0.16, h=-0.012, sm=0.2)
	dirt (s, 13, 0.6); write ('st_lab', s, a)

def st_node (a):
	s = metal_base (20, (0.63, 0.63, 0.625), 0.45, 0.02); g = R (21); cols, rows = 8, 5; pw, ph = LAB / cols, LAB / rows
	for r in range (rows):
		for c in range (cols):
			x, y = c * pw, r * ph; s.rect (x, y, x + pw, y + ph, mul=1 + g.uniform (-0.09, 0.06)); s.sm[s.ix (x, y, x + pw, y + ph)] += g.uniform (-0.08, 0.05)
			bolts (s, x, y, x + pw, y + ph, 0.23, 0.009, 0.035)
			for i in range (1, 4): s.dot (x + pw / 2, y + ph * i / 4, 0.008, mul=0.5, h=0.002)
			t = g.random ()
			if t < 0.28:
				w, h = g.uniform (0.18, 0.34), g.uniform (0.18, 0.4); u, v = x + g.uniform (0.12, pw - w - 0.12), y + g.uniform (0.15, ph - h - 0.15)
				s.rect (u, v, u + w, v + h, h=0.006, mul=g.choice ([0.8, 1.12, 0.92])); s.frame (u, v, u + w, v + h, 0.005, mul=0.3); bolts (s, u, v, u + w, v + h, 0.1, 0.006, 0.018)
			elif t < 0.4: s.dot (x + pw * 0.5, y + ph * g.uniform (0.3, 0.7), 0.06, mul=0.6, h=0.006); s.dot (x + pw * 0.5, y + ph * 0.5, 0.03, mul=0.4)
			if g.random () < 0.5: tag (s, x + g.uniform (0.08, 0.65), y + g.uniform (0.08, 0.2), g)
	for i in range (cols): s.rect (i * pw - 0.005, 0, i * pw + 0.005, LAB, mul=0.2, h=-0.01, sm=0.2)
	for i in range (rows): s.rect (0, i * ph - 0.007, LAB, i * ph + 0.007, mul=0.16, h=-0.012, sm=0.2)
	dirt (s, 23, 1.0); write ('st_node', s, a)

def st_kibo (a):
	s = metal_base (30, (0.67, 0.67, 0.67), 0.60, 0.02); g = R (31); cols, rows = 8, 6; pw, ph = LAB / cols, LAB / rows
	for r in range (rows):
		for c in range (cols):
			x, y = c * pw, r * ph; s.rect (x, y, x + pw, y + ph, mul=1 + g.uniform (-0.06, 0.05)); s.sm[s.ix (x, y, x + pw, y + ph)] += g.uniform (-0.06, 0.06)
			for f in (0.12, 0.17, 0.5, 0.83, 0.88): s.rect (x + f * pw - 0.006, y + 0.03, x + f * pw + 0.006, y + ph - 0.03, h=0.006, mul=1.12)
			for f in (0.33, 0.67): s.rect (x + 0.03, y + f * ph - 0.005, x + pw - 0.03, y + f * ph + 0.005, h=0.004, mul=1.06)
			bolts (s, x, y, x + pw, y + ph, 0.145, 0.006, 0.022, 0.6); t = g.random ()
			if t < 0.22: s.rect (x + 0.3 * pw, y + 0.4 * ph, x + 0.7 * pw, y + 0.6 * ph, h=0.008, mul=0.72); s.frame (x + 0.3 * pw, y + 0.4 * ph, x + 0.7 * pw, y + 0.6 * ph, 0.006, mul=0.4)
			elif t < 0.5: s.rect (x + 0.2 * pw, y + 0.08 * ph, x + 0.45 * pw, y + 0.11 * ph, col=(0.42, 0.28, 0.12), sm=0.4)
	for i in range (cols): s.rect (i * pw - 0.005, 0, i * pw + 0.005, LAB, mul=0.22, h=-0.01, sm=0.2)
	for i in range (rows): s.rect (0, i * ph - 0.008, LAB, i * ph + 0.008, mul=0.2, h=-0.012, sm=0.2)
	dirt (s, 33, 0.35); write ('st_kibo', s, a)

def st_smooth (a):
	s = metal_base (40, (0.66, 0.665, 0.68), 0.72, 0.045, 0.03); g = R (41); cols, rows = 6, 4; pw, ph = LAB / cols, LAB / rows
	for r in range (rows):
		for c in range (cols):
			x, y = c * pw, r * ph; s.rect (x, y, x + pw, y + ph, mul=1 + g.uniform (-0.04, 0.04)); s.sm[s.ix (x, y, x + pw, y + ph)] += g.uniform (-0.05, 0.04)
			bolts (s, x, y, x + pw, y + ph, 0.29, 0.008, 0.04, 0.5)
			for i in (1, 2): s.dot (x + pw / 2, y + ph * i / 3, 0.012, mul=0.4, h=0.002)
			if g.random () < 0.3: tag (s, x + 0.1, y + 0.1, g)
			if g.random () < 0.18: s.dot (x + 0.5 * pw, y + 0.5 * ph, 0.055, col=(0.35, 0.27, 0.16), h=0.004, sm=0.3)
	for i in range (cols): s.rect (i * pw - 0.004, 0, i * pw + 0.004, LAB, mul=0.3, h=-0.008, sm=0.25)
	for i in range (rows): s.rect (0, i * ph - 0.012, LAB, i * ph + 0.012, mul=0.45, h=-0.008, sm=0.3)
	dirt (s, 43, 0.25); write ('st_smooth', s, a)

def cloth_into (s, seed, weave, amp, crease=0.10, rgb=None):
	c = crumple (s.n, seed); c2 = crumple (s.n, seed + 77, 40, 22)
	s.h += amp * (c + 0.35 * c2); fold = c - gf (c, 14)
	if rgb is not None: s.rgb[:] = rgb
	s.rgb *= (1 + crease * np.clip (0.5 * c, -1, 1) * 0.5 + crease * np.clip (fold, -1, 1) + 0.12 * grain ('Fabric030', s.n, weave))[..., None]
	s.sm += 0.05 * np.clip (fold, -1, 1)

def st_cloth (a):
	n, T = SIZE, LAB / 2; s = Sheet (n, T, (0.70, 0.695, 0.68), 0.20); cloth_into (s, 50, 14, 0.0065, 0.16); g = R (51)
	q = T / 4
	for r in range (4):   # (no two blankets of one white: some greyer, some gone yellowish)
		for c in range (4): t = g.random (); s.rect (c * q, r * q, (c + 1) * q, (r + 1) * q, mul=np.array ([1, 1, 1] if t < 0.45 else [0.90, 0.90, 0.895] if t < 0.7 else [0.97, 0.945, 0.88] if t < 0.92 else [0.84, 0.80, 0.72]) * (1 + g.uniform (-0.06, 0.05)))
	for i in range (4):   # sewn edges of the blankets, their fasteners between
		for w, z, k in ((0.016, -0.006, 0.72), (0.05, 0.002, 1.0)):
			s.rect (i * q - w / 2, 0, i * q + w / 2, T, mul=k, h=z); s.rect (0, i * q - w / 2, T, i * q + w / 2, mul=k, h=z)
	for i in range (16):
		for j in range (16):
			x, y = (i + 0.5) * T / 16, (j + 0.5) * T / 16
			if (i + j) % 2 == 0: s.dot (x, y, 0.011, col=(0.27, 0.27, 0.27), h=-0.003, sm=0.4)
	s.rgb *= (1 + 0.05 * noise (n, 220, 53))[..., None] * np.array ([1, 0.99, 0.97]); s.rgb *= 1 - 0.10 * np.clip (noise (n, 70, 54), 0, 1)[..., None] * np.array ([0.3, 0.5, 1.0])
	write ('st_cloth', s, a)

def st_rus (a):
	n = SIZE; s = Sheet (n, LAB, (0.66, 0.645, 0.60), 0.18); cloth_into (s, 60, 22, 0.006, 0.09); g = R (61)
	y = 0.0
	while y < LAB - 0.05:   # rings of blankets, each of its own cloth
		hh = min (g.uniform (0.45, 1.1), LAB - y); hh = LAB - y if LAB - y - hh < 0.3 else hh; x = 0.0
		while x < LAB - 0.05:
			w = min (g.uniform (0.5, 1.5), LAB - x); w = LAB - x if LAB - x - w < 0.35 else w; t = g.random ()
			tint = np.array ([1, 1, 1]) if t < 0.5 else np.array ([0.93, 0.9, 0.82]) if t < 0.8 else np.array ([0.84, 0.86, 0.8]) if t < 0.93 else np.array ([0.76, 0.71, 0.62])
			s.rect (x, y, x + w, y + hh, mul=tint * g.uniform (0.92, 1.05)); s.rect (x + 0.02, y + 0.02, x + w - 0.02, y + hh - 0.02, h=0.008)
			s.frame (x + 0.03, y + 0.03, x + w - 0.03, y + hh - 0.03, 0.006, mul=0.78); s.frame (x, y, x + w, y + hh, 0.007, mul=0.42)
			for i in range (int (w / 0.16)): s.dot (x + (i + 0.5) * w / int (w / 0.16), y + 0.055, 0.008, mul=0.5)
			if g.random () < 0.35: u, v = x + g.uniform (0.1, max (0.12, w - 0.4)), y + g.uniform (0.1, max (0.12, hh - 0.3)); s.rect (u, v, u + g.uniform (0.12, 0.3), v + g.uniform (0.1, 0.22), mul=g.choice ([0.55, 1.12, 0.75]), h=0.01)
			x += w
		y += hh
	dirt (s, 63, 1.5); write ('st_rus', s, a)

def st_saw (a):
	"""one tile: a blanket's width (4.6 m) by four panels (1.58 m)"""
	W, H = 2048, 1024; f = Sheet (W, 4.6, (0.016, 0.021, 0.055), 0.80, m=H); b = Sheet (W, 4.6, (0.40, 0.155, 0.035), 0.28, m=H)
	f.pxv = b.pxv = 1.58 / H; g = R (70); cw, ch = W / 50, H / 16
	yy, xx = np.mgrid[0:H, 0:W]; cu, cv = xx % cw, yy % ch; ci, cj = (xx // cw).astype (int), (yy // ch).astype (int)
	t = g.random ((16, 50)).astype (np.float32)[cj, ci]
	gap = (np.minimum (cu, cw - cu) < 1.3) | (np.minimum (cv, ch - cv) < 1.6); bus = np.abs ((cu / cw * 2) % 1 - 0.5) < 0.03
	corner = (np.minimum (cu, cw - cu) + np.minimum (cv, ch - cv)) < 9
	f.rgb *= (0.75 + 0.5 * t)[..., None]; f.rgb += (t[..., None] > 0.8) * np.array ([0.004, 0.0, 0.006], np.float32); f.rgb[bus] += 0.012; f.rgb[corner] = (0.06, 0.04, 0.03); f.rgb[gap] = (0.075, 0.055, 0.045)
	pan = np.minimum (yy % (H // 4), H // 4 - yy % (H // 4)) < 5; f.rgb[pan] = (0.24, 0.16, 0.08); f.sm[gap | pan] = 0.5
	b.rgb *= (0.86 + 0.22 * t)[..., None]; b.rgb[gap] *= 1.35; b.rgb[corner] *= 1.25; b.rgb *= (1 + 0.10 * noise (W, 40, 71, H) + 0.05 * noise (W, 5, 72, H))[..., None]
	row = g.uniform (0.8, 1.12, 4)[(yy // (H // 4)).astype (int)]; b.rgb *= row[..., None]; f.rgb *= (0.5 + 0.5 * row)[..., None]
	b.rgb[(np.abs (yy % ch - ch / 2) < 2)] *= 0.72; b.rgb[pan] = (0.50, 0.30, 0.12)
	edge = (xx < 26) | (xx > W - 26)
	for s in (f, b):
		s.rgb[edge] = (0.46, 0.27, 0.10); s.rgb[edge & ((yy % (H // 4)) < 26)] = (0.62, 0.62, 0.60); s.h = 0.004 * gf (noise (W, 60, 73, H), 4) + 0.002 * pan
	# (sunlight through the blanket: only between and around the cells, orange)
	tl = np.zeros ((H, W, 3), np.float32); tl[:] = (0.115, 0.032, 0.004); tl[gap] = (0.50, 0.20, 0.035); tl[edge | pan] = (0.32, 0.13, 0.03); tl *= (0.8 + 0.35 * t)[..., None]
	srgb = mx.lin_to_srgb (tl); zero = np.zeros_like (tl); zero[:] = (0.02, 0.006, 0.0)
	write ('st_saw_b', b, a, extra={'_transl': (srgb, 'color')}); write ('st_saw_f', f, a, extra={'_transl': (srgb * 0.7, 'color')})

def st_rsol (a):
	"""Russian arrays: left half the cell side (blue, a white grid), right half the back"""
	n = 1024; s = Sheet (n, 4.0, (0.02, 0.035, 0.11), 0.72); g = R (80); yy, xx = np.mgrid[0:n, 0:n]; h = n // 2; p = 32
	t = g.random ((n // p, n // p)).astype (np.float32)[yy // p, xx // p]; s.rgb *= (0.7 + 0.7 * t)[..., None]; s.rgb *= (1 + 0.35 * noise (n, 3, 81))[..., None]
	gap = (np.minimum (xx % p, p - xx % p) < 1.2) | (np.minimum (yy % p, p - yy % p) < 1.2); s.rgb[gap] = (0.10, 0.12, 0.17)
	back = xx >= h; s.rgb[back] = (0.52, 0.45, 0.33); s.rgb[back & ((yy // 16 + xx // 16) % 2 == 0)] *= 0.93; s.rgb[back & (np.minimum (yy % 64, 64 - yy % 64) < 3)] = (0.30, 0.24, 0.15); s.sm[back] = 0.3
	fr = (np.minimum (xx % h, h - 1 - xx % h) < 9) | (np.minimum (yy % 256, 255 - yy % 256) < 7); s.rgb[fr] = (0.55, 0.54, 0.50); s.sm[fr] = 0.4; s.h += 0.01 * fr
	write ('st_rsol', s, a)

def st_rad (a):
	"""a radiator panel, about 3.2 x 2.9 m: white coating, the tubes' faint lines, hinges at the ends"""
	n = 1024; s = Sheet (n, 3.2, (0.80, 0.80, 0.79), 0.27); yy, xx = np.mgrid[0:n, 0:n]; g = R (90)
	tubes = np.abs ((xx / n * 22) % 1 - 0.5) < 0.05; s.rgb[tubes] *= 0.93; s.h += 0.0006 * tubes; s.rgb *= (1 + 0.025 * noise (n, 170, 91) + 0.012 * noise (n, 20, 92))[..., None]; s.sm += 0.04 * noise (n, 90, 93)
	e = np.minimum (np.minimum (xx, n - 1 - xx), np.minimum (yy, n - 1 - yy)); s.rgb[e < 14] = (0.60, 0.60, 0.58); s.rgb[(e >= 14) & (e < 17)] *= 0.55; s.h[e < 14] += 0.006
	for x in (0.12, 0.5, 0.88):
		for y in (0.02, 0.98): s.rect (3.2 * x - 0.09, 3.2 * y - 0.045, 3.2 * x + 0.09, 3.2 * y + 0.045, col=(0.09, 0.09, 0.09), h=0.01, sm=0.4)
	for _ in range (9): s.dot (g.random () * 3.2, g.random () * 3.2, g.uniform (0.006, 0.014), mul=0.5)
	write ('st_rad', s, a)

def st_trim (a):
	n = SIZE; s = Sheet (n, 8.0, (0.5, 0.5, 0.5), 0.3); C = n // GN; g = R (100); px = s.px; u = C * px   # (a cell: 0.5 m)
	def box (name):
		c, r, w, h = CELLS[name]; return c * u, r * u, (c + w) * u, (r + h) * u
	def q (name): return s.ix (*box (name))
	plain = {'white': ((0.72, 0.715, 0.70), 0.28, 0), 'lgrey': ((0.46, 0.46, 0.455), 0.35, 0), 'grey': ((0.22, 0.22, 0.22), 0.35, 0), 'dark': ((0.055, 0.055, 0.06), 0.35, 0), 'black': ((0.016, 0.016, 0.017), 0.3, 0),
		'alu': ((0.62, 0.62, 0.62), 0.55, 0.85), 'gold': ((0.50, 0.32, 0.09), 0.50, 0.5), 'copper': ((0.42, 0.20, 0.09), 0.5, 0.7), 'orange': ((0.70, 0.22, 0.03), 0.3, 0), 'green': ((0.44, 0.42, 0.31), 0.3, 0),
		'tan': ((0.46, 0.37, 0.24), 0.3, 0), 'glass': ((0.012, 0.016, 0.026), 0.93, 0), 'red': ((0.45, 0.03, 0.02), 0.3, 0), 'yellow': ((0.75, 0.50, 0.03), 0.3, 0), 'blue': ((0.04, 0.09, 0.32), 0.4, 0), 'steel': ((0.40, 0.39, 0.37), 0.6, 0.9)}
	fine = 1 + 0.05 * noise (n, 3, 101) + 0.05 * noise (n, 30, 102); cl = crumple (n, 103, 40, 40); clf = np.clip (cl - gf (cl, 10), -1, 1)
	for k, (col, sm, me) in plain.items (): s.rgb[q (k)] = col; s.sm[q (k)] = sm; s.me[q (k)] = me
	W, A, D, B = plain['white'][0], plain['alu'][0], plain['dark'][0], plain['black'][0]
	def fill (name, col, sm=0.3, me=0.0, cloth=False):
		s.rgb[q (name)] = col; s.sm[q (name)] = sm; s.me[q (name)] = me
		if cloth: s.rgb[q (name)] *= (1 + 0.16 * clf[q (name)])[..., None]; s.h[q (name)] += 0.006 * cl[q (name)]
		return box (name)
	styles = [(W, 0.25, 0, True), (W, 0.3, 0, False), (A, 0.55, 0.7, False), (plain['tan'][0], 0.3, 0, False), ((0.6, 0.6, 0.58), 0.3, 0, True), (plain['green'][0], 0.3, 0, False), (plain['lgrey'][0], 0.35, 0, False), (W, 0.25, 0, True)]
	for i, (col, sm, me, cloth) in enumerate (styles):   # equipment faces
		x0, y0, x1, y1 = fill ('oru%d' % i, col, sm, me, cloth); w = x1 - x0
		s.frame (x0, y0, x1, y1, 0.03, mul=0.86, h=0.004); s.frame (x0 + 0.03, y0 + 0.03, x1 - 0.03, y1 - 0.03, 0.006, mul=0.35, h=-0.004); bolts (s, x0, y0, x1, y1, 0.12, 0.007, 0.016, 0.45)
		for _ in range (3 + i % 3):
			bw, bh = g.uniform (0.12, 0.36), g.uniform (0.10, 0.30); bx, by = x0 + g.uniform (0.08, w - bw - 0.08), y0 + g.uniform (0.08, w - bh - 0.08); m = g.choice ([0.55, 0.8, 1.15, 0.3])
			s.rect (bx, by, bx + bw, by + bh, mul=m, h=0.012); s.frame (bx, by, bx + bw, by + bh, 0.006, mul=0.45); bolts (s, bx, by, bx + bw, by + bh, 0.08, 0.005, 0.014, 0.5)
		for _ in range (2): tag (s, x0 + g.uniform (0.1, w - 0.25), y0 + g.uniform (0.1, w - 0.2), g)
		cx, cy = x0 + g.uniform (0.25, w - 0.25), y0 + g.uniform (0.25, w - 0.25)
		if i % 2: s.dot (cx, cy, 0.09, col=D, h=0.012, sm=0.4, me=0); s.dot (cx, cy, 0.055, col=A, h=0.01, sm=0.6, me=0.8); s.dot (cx, cy, 0.02, col=B)
		else:
			for k in range (4): s.dot (x0 + 0.2 + 0.12 * k, y1 - 0.14, 0.035, col=(0.3, 0.3, 0.3), h=0.015, sm=0.6, me=0.9); s.dot (x0 + 0.2 + 0.12 * k, y1 - 0.14, 0.018, col=B)
	# --- round things
	x0, y0, x1, y1 = fill ('cover', W, 0.2, 0, True); c, d = (x0 + x1) / 2, (y0 + y1) / 2
	for k in range (24): t = math.pi * k / 12; s.line (c + 0.25 * math.cos (t), d + 0.25 * math.sin (t), c + 0.97 * math.cos (t), d + 0.97 * math.sin (t), 0.008, mul=0.7)
	for rr, m in ((0.97, 0.75), (0.62, 0.8)): ring (s, c, d, rr, 0.02, mul=m)
	s.dot (c, d, 0.2, col=(0.42, 0.40, 0.36), h=0.01); s.dot (c, d, 0.1, col=D, sm=0.5)
	for k in range (4): t = math.pi * (k / 2 + 0.25); s.dot (c + 0.8 * math.cos (t), d + 0.8 * math.sin (t), 0.05, col=plain['alu'][0], me=0.8, sm=0.6, h=0.01)
	x0, y0, x1, y1 = fill ('dock', (0.30, 0.30, 0.30), 0.45, 0.3); c, d = (x0 + x1) / 2, (y0 + y1) / 2   # the closed hatch inside a docking ring, its target
	ring (s, c, d, 0.93, 0.12, col=A, h=0.02, me=0.9, sm=0.65); ring (s, c, d, 0.80, 0.035, col=B); s.dot (c, d, 0.70, col=(0.36, 0.36, 0.35), h=-0.02, sm=0.4, me=0.1)
	for k in range (24): t = math.pi * k / 12; s.dot (c + 0.93 * math.cos (t), d + 0.93 * math.sin (t), 0.016, col=D, h=0.006)
	for k in range (6): t = math.pi * k / 3; s.line (c + 0.16 * math.cos (t), d + 0.16 * math.sin (t), c + 0.62 * math.cos (t), d + 0.62 * math.sin (t), 0.035, h=0.012, mul=0.88)
	ring (s, c, d, 0.64, 0.012, mul=0.4); s.dot (c, d, 0.17, col=B, sm=0.4); s.rect (c - 0.14, d - 0.012, c + 0.14, d + 0.012, col=(0.85, 0.85, 0.85)); s.rect (c - 0.012, d - 0.14, c + 0.012, d + 0.14, col=(0.85, 0.85, 0.85))
	x0, y0, x1, y1 = fill ('cbm', (0.50, 0.50, 0.49), 0.5, 0.5); c, d = (x0 + x1) / 2, (y0 + y1) / 2   # a berthing port: ring, square hatch
	ring (s, c, d, 0.93, 0.13, col=(0.42, 0.42, 0.42), h=0.02, me=0.9, sm=0.6)
	for k in range (32): t = math.pi * k / 16; s.dot (c + 0.93 * math.cos (t), d + 0.93 * math.sin (t), 0.022, col=D, h=-0.01)
	s.rect (c - 0.6, d - 0.6, c + 0.6, d + 0.6, col=(0.62, 0.62, 0.60), h=-0.015, me=0, sm=0.3); s.frame (c - 0.6, d - 0.6, c + 0.6, d + 0.6, 0.03, mul=0.4); s.frame (c - 0.5, d - 0.5, c + 0.5, d + 0.5, 0.05, h=0.012, mul=0.9)
	s.dot (c, d, 0.14, col=B, sm=0.85); ring (s, c, d, 0.16, 0.025, col=A, me=0.9)
	x0, y0, x1, y1 = fill ('drogue', (0.40, 0.39, 0.37), 0.5, 0.6); c, d = (x0 + x1) / 2, (y0 + y1) / 2
	for k in range (22): r = 0.46 * (1 - k / 22); s.dot (c, d, r, col=np.array (A) * (0.75 - 0.6 * k / 22) if k > 4 else np.array (A) * (0.5 + 0.1 * (k % 2)))
	x0, y0, x1, y1 = fill ('grapple', W, 0.3); c, d = (x0 + x1) / 2, (y0 + y1) / 2; ring (s, c, d, 0.42, 0.10, col=(0.5, 0.5, 0.5), me=0.8, sm=0.6, h=0.01); s.dot (c, d, 0.33, col=D)
	for k in range (3): t = 2 * math.pi * k / 3 + 0.5; s.line (c, d, c + 0.33 * math.cos (t), d + 0.33 * math.sin (t), 0.06, col=(0.55, 0.55, 0.55), h=0.01)
	s.dot (c, d, 0.06, col=A, h=0.03, me=0.8)
	x0, y0, x1, y1 = fill ('dish', (0.68, 0.675, 0.66), 0.3); c, d = (x0 + x1) / 2, (y0 + y1) / 2
	for k in range (12): t = math.pi * k / 6; s.line (c, d, c + 0.49 * math.cos (t), d + 0.49 * math.sin (t), 0.004, mul=0.8)
	x0, y0, x1, y1 = fill ('sarj', (0.42, 0.42, 0.41), 0.5, 0.7); c, d = (x0 + x1) / 2, (y0 + y1) / 2
	for r, col in ((0.48, A), (0.41, D), (0.38, W), (0.2, D), (0.17, A)): s.dot (c, d, r, col=col)
	for k in range (12): t = math.pi * k / 6; s.line (c + 0.2 * math.cos (t), d + 0.2 * math.sin (t), c + 0.37 * math.cos (t), d + 0.37 * math.sin (t), 0.02, mul=0.45)
	# --- signs
	x0, y0, x1, y1 = fill ('target', (0.80, 0.80, 0.79), 0.3); s.dot ((x0 + x1) / 2, (y0 + y1) / 2, 0.085, col=B)
	for i in range (3): x0, y0, x1, y1 = fill ('label%d' % i, W if i else (0.5, 0.4, 0.22), 0.3); [s.rect (x0 + 0.05, y0 + 0.06 + 0.08 * k, x0 + g.uniform (0.2, 0.45), y0 + 0.095 + 0.08 * k, col=(0.03, 0.03, 0.03)) for k in range (5)]
	x0, y0, x1, y1 = fill ('dots', (0.80, 0.80, 0.79), 0.3); [s.dot (x0 + 0.25 + 0.5 * k, (y0 + y1) / 2, 0.085, col=B) for k in range (2)]
	def flag (name, im):
		b = np.asarray (im.convert ('RGB').resize ((2 * C, C), Image.LANCZOS), np.float32) / 255; s.rgb[q (name)] = mx.srgb_to_lin (b); s.sm[q (name)] = 0.3; s.me[q (name)] = 0
	for k in ('us', 'jp', 'it'): flag (k, mx._flag (k, 512, 256))
	im = Image.new ('RGB', (512, 256), (255, 255, 255)); dr = ImageDraw.Draw (im); dr.rectangle ([0, 85, 512, 170], fill=(0, 57, 166)); dr.rectangle ([0, 171, 512, 256], fill=(213, 43, 30)); flag ('ru', im)
	im = Image.new ('RGB', (512, 256), (255, 255, 255)); dr = ImageDraw.Draw (im); dr.rectangle ([0, 0, 127, 256], fill=(216, 6, 33)); dr.rectangle ([384, 0, 512, 256], fill=(216, 6, 33))
	leaf = [(0, -100), (18, -62), (42, -74), (32, -22), (62, -48), (68, -30), (98, -34), (86, -2), (100, 8), (48, 46), (54, 64), (4, 56), (4, 100)]
	dr.polygon ([(256 + x, 128 + y) for x, y in leaf + [(-x, y) for x, y in leaf[::-1]]], fill=(216, 6, 33)); flag ('ca', im)
	for k, t in (('t_columbus', 'COLUMBUS'), ('t_japan', 'JAPAN'), ('t_usa', 'USA'), ('t_leonardo', 'LEONARDO'), ('t_unity', 'UNITY')):
		x0, y0, x1, y1 = fill (k, (0.76, 0.76, 0.75), 0.35); h = 0.245; w = lambda h: ImageFont.truetype (FONT, int (h / px * 1.25)).getbbox (t)[2] * px
		while w (h) > 0.88 * (x1 - x0): h *= 0.97
		s.text (t, (x0 + x1) / 2 - w (h) / 2, (y0 + y1) / 2 - 0.45 * h, h)
	# --- strips and panels
	x0, y0, x1, y1 = fill ('vent', D, 0.3); [s.rect (x0 + 0.03, y0 + 0.03 + 0.055 * k, x1 - 0.03, y0 + 0.06 + 0.055 * k, col=(0.35, 0.35, 0.35), h=0.015) for k in range (8)]
	x0, y0, x1, y1 = fill ('fins', (0.5, 0.5, 0.5), 0.5, 0.6); [s.rect (x0 + 0.04 * k, y0, x0 + 0.02 + 0.04 * k, y1, mul=0.25, h=-0.02) for k in range (25)]
	x0, y0, x1, y1 = fill ('rail', A, 0.5, 0.7); s.rect (x0, y0 + 0.16, x1, y0 + 0.34, mul=0.35, h=-0.01); [s.dot (x0 + 0.05 + 0.1 * k, y0 + v, 0.012, col=D) for k in range (20) for v in (0.08, 0.42)]
	x0, y0, x1, y1 = fill ('strip', W, 0.3)
	for k in range (8): s.rect (x0 + 0.25 * k + 0.02, y0 + 0.05, x0 + 0.25 * k + 0.22, y1 - 0.05, mul=g.uniform (0.55, 1.1), h=0.01); s.dot (x0 + 0.25 * k + 0.12, y0 + 0.25, 0.03, col=D)
	x0, y0, x1, y1 = fill ('louvre', (0.66, 0.66, 0.65), 0.35); [s.rect (x0 + 0.04, y0 + 0.04 + 0.077 * k, x1 - 0.04, y0 + 0.085 + 0.077 * k, mul=0.5, h=-0.02) for k in range (12)]
	x0, y0, x1, y1 = fill ('grid', (0.07, 0.07, 0.07), 0.4)
	for k in range (11): s.rect (x0 + 0.1 * k - 0.012, y0, x0 + 0.1 * k + 0.012, y1, col=(0.45, 0.45, 0.45), h=0.01, me=0.7); s.rect (x0, y0 + 0.1 * k - 0.012, x1, y0 + 0.1 * k + 0.012, col=(0.45, 0.45, 0.45), h=0.01, me=0.7)
	for i in range (3):   # the open bays of the truss: boxes and harnesses in the dark
		x0, y0, x1, y1 = fill ('bay%d' % i, (0.045, 0.043, 0.04), 0.3)
		for _ in range (26):
			w, h = g.uniform (0.08, 0.45), g.uniform (0.06, 0.32); x, y = x0 + g.uniform (0.02, 1.98 - w), y0 + g.uniform (0.02, 0.98 - h)
			s.rect (x, y, x + w, y + h, col=np.array (g.choice ([0.5, 0.33, 0.13, 0.2])) * np.array ([1, 0.98, 0.92]), h=0.02, me=0.0); s.frame (x, y, x + w, y + h, 0.007, mul=0.4)
			if w > 0.2 and h > 0.15: bolts (s, x, y, x + w, y + h, 0.08, 0.005, 0.014, 0.4)
		for _ in range (10):
			y = y0 + g.uniform (0.05, 0.95); x = x0 + g.uniform (0.05, 1.2); s.line (x, y, x + g.uniform (0.3, 0.7), min (max (y + g.uniform (-0.2, 0.2), y0 + 0.02), y1 - 0.02), 0.018, col=(0.55, 0.53, 0.48), h=0.02)
	x0, y0, x1, y1 = fill ('plate', (0.55, 0.55, 0.55), 0.5, 0.6)
	for i in range (4):
		for k in range (4): x, y = x0 + 0.5 * i, y0 + 0.5 * k; s.rect (x, y, x + 0.5, y + 0.5, mul=g.uniform (0.85, 1.05)); s.frame (x, y, x + 0.5, y + 0.5, 0.006, mul=0.3); bolts (s, x, y, x + 0.5, y + 0.5, 0.15, 0.007, 0.03, 0.5); s.rect (x + 0.1, y + 0.1, x + 0.4, y + 0.4, h=0.006); s.rect (x + 0.13, y + 0.13, x + 0.37, y + 0.37, h=-0.006)
	fo = q ('foil'); s.rgb[fo] = (0.70, 0.40, 0.09); s.sm[fo] = 0.62; s.me[fo] = 0.95; s.h[fo] += 0.014 * cl[fo]; s.rgb[fo] *= (1 + 0.25 * clf[fo])[..., None]
	x0, y0, x1, y1 = fill ('dcloth', (0.03, 0.03, 0.032), 0.3); dq = q ('dcloth'); s.h[dq] += 0.012 * cl[dq]; s.rgb[dq] *= (1 + 0.35 * clf[dq])[..., None]   # black insulation
	for k in range (5): s.rect (x0 + 0.5 * k - 0.012, y0, x0 + 0.5 * k + 0.012, y1, mul=0.5, h=-0.008); s.rect (x0, y0 + 0.5 * k - 0.012, x1, y0 + 0.5 * k + 0.012, mul=0.5, h=-0.008)
	for i in range (9):
		for k in range (9): s.dot (x0 + 0.15 + 0.21 * i, y0 + 0.15 + 0.21 * k, 0.012, col=(0.45, 0.45, 0.42))
	x0, y0, x1, y1 = fill ('ribs', (0.62, 0.61, 0.57), 0.25); [s.rect (x0, y0 + 0.1 * k, x1, y0 + 0.05 + 0.1 * k, h=0.02, mul=1.05) for k in range (20)]
	x0, y0, x1, y1 = fill ('hatch', W, 0.3); s.frame (x0 + 0.03, y0 + 0.03, x1 - 0.03, y1 - 0.03, 0.02, mul=0.45, h=0.01); s.rect (x0 + 0.4, y0 + 0.2, x0 + 0.6, y0 + 0.3, col=D, h=0.02)
	x0, y0, x1, y1 = fill ('lens', B, 0.4); c, d = (x0 + x1) / 2, (y0 + y1) / 2; ring (s, c, d, 0.2, 0.04, col=(0.4, 0.4, 0.4), me=0.8); s.dot (c, d, 0.15, col=plain['glass'][0], sm=0.95)
	x0, y0, x1, y1 = fill ('lamp', (0.55, 0.55, 0.55), 0.5, 0.5); c, d = (x0 + x1) / 2, (y0 + y1) / 2; s.dot (c, d, 0.18, col=(0.8, 0.8, 0.75), sm=0.8, me=0)
	s.rgb *= fine[..., None]; s.fine = 0.00012 * noise (n, 1.5, 105); write ('st_trim', s, a, metal=True)

def ring (s, x, y, r, w, col=None, h=None, sm=None, me=None, mul=None):
	k = int ((r + w) / s.px) + 2; ix, iy = int (x / s.px), int (y / s.px); yy, xx = np.mgrid[iy - k:iy + k + 1, ix - k:ix + k + 1]
	a = np.clip (0.5 + (w / 2 - np.abs (np.hypot (xx + 0.5 - x / s.px, yy + 0.5 - y / s.px) * s.px - r)) / s.px, 0, 1); q = (yy % s.m, xx % s.n); b = a[..., None]
	if col is not None: s.rgb[q] = s.rgb[q] * (1 - b) + np.array (col) * b
	if mul is not None: s.rgb[q] *= 1 + (mul - 1) * b
	if h is not None: s.h[q] += h * a
	if sm is not None: s.sm[q] = s.sm[q] * (1 - a) + sm * a
	if me is not None: s.me[q] = s.me[q] * (1 - a) + me * a

SHEETS = dict (lab=st_lab, node=st_node, kibo=st_kibo, smooth=st_smooth, cloth=st_cloth, rus=st_rus, saw=st_saw, rsol=st_rsol, rad=st_rad, trim=st_trim)

if __name__ == '__main__':
	ap = argparse.ArgumentParser (); ap.add_argument ('--src', required=True); ap.add_argument ('--work', required=True); ap.add_argument ('--out', default=os.path.join (ROOT, 'Src', 'Vessel', 'ISS', 'Textures')); ap.add_argument ('--only'); ap.add_argument ('--no-dds', action='store_true')
	a = ap.parse_args (); mx._src = a.src
	for k in (a.only.split (',') if a.only else SHEETS): SHEETS[k] (a)
