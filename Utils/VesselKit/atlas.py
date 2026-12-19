# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Texture atlases for a whole vessel (DG-V M3): the charts of a hull's surfaces (uv in metres, see
hulllib) packed into square textures, and each texel's place on the hull (position, normal, chart,
uv [m], surface parameters) for the painter, which draws by rules in the ship's own coordinates."""

import math, os, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage, signal

CELL = 8   # texels: the packer's grid


def chart_polys (meshes, name):
	out = []
	for m in meshes:
		for f, c in zip (m.f, m.ch):
			if c == name: out.append ([m.uv[i] for i in f])
	return out


def pack (meshes, atlases):
	"""atlases {key: {size, charts {chart: texels per metre}}} -> layout {chart: (M, t)} (uv [m] -> texture
	coordinates), info {chart: (atlas key, ppm, M px, t px)}. Charts are placed largest first at the
	first free place of a coarse grid, turned by 90 degrees where that sits higher up"""
	layout, info = {}, {}
	points = set ()
	for key, A in atlases.items ():
		size = A['size']; n = size // CELL
		occ = np.zeros ((n, n), bool)
		items = []
		for name, ppm in A['charts'].items ():
			polys = chart_polys (meshes, name)
			if not polys: continue
			allp = np.array ([p for poly in polys for p in poly], float)
			lo, hi = allp.min (0), allp.max (0)
			s = ppm / CELL
			point = max (hi[0] - lo[0], hi[1] - lo[1]) < 1e-6      # (a plain material's swatch: one point, given a block of texels)
			if point: lo = lo - 1.5 * CELL / ppm; hi = hi + 1.5 * CELL / ppm
			w = int (math.ceil ((hi[0] - lo[0]) * s)) + 2; h = int (math.ceil ((hi[1] - lo[1]) * s)) + 2
			im = Image.new ('L', (w, h), 0); d = ImageDraw.Draw (im)
			for poly in polys:
				d.polygon ([((u - lo[0]) * s + 1, (v - lo[1]) * s + 1) for u, v in poly], fill=255, outline=255)
			mask = ndimage.binary_dilation (np.array (im) > 0, iterations=1)
			if point: mask[:] = True
			items.append ((name, ppm, lo, hi, mask))
			if point: points.add (name)
		items.sort (key=lambda it: (-it[4].shape[0] * it[4].shape[1], it[0]))
		for name, ppm, lo, hi, mask in items:
			best = None
			for rot in (0, 1):
				mk = np.rot90 (mask, -rot) if rot else mask   # (rot 1: (u, v) -> (H - v, u))
				h, w = mk.shape
				if h > n or w > n: continue
				ov = signal.fftconvolve (occ.astype (float), mk[::-1, ::-1].astype (float), mode='valid')
				free = np.argwhere (ov < 0.5)
				if not len (free): continue
				y, x = min (map (tuple, free), key=lambda p: (p[0] + h, p[1]))
				cand = (y + h, x, rot, y, mk)
				if best is None or cand[:2] < best[:2]: best = cand
			if best is None: raise SystemExit ('atlas %s is full at chart %s' % (key, name))
			_, x, rot, y, mk = best
			occ[y:y + mk.shape[0], x:x + mk.shape[1]] |= mk
			ox, oy = (x + 1) * CELL, (y + 1) * CELL
			if rot == 0:
				M = np.array (((ppm, 0), (0, ppm)), float); t = np.array ((ox - lo[0] * ppm, oy - lo[1] * ppm))
			else:
				# (px = ox + (hi_v - v) ppm, py = oy + (u - lo_u) ppm)
				M = np.array (((0, -ppm), (ppm, 0)), float); t = np.array ((ox + hi[1] * ppm, oy - lo[0] * ppm))
			info[name] = (key, ppm, M, t, (ox + 1.5 * CELL, oy + 1.5 * CELL) if name in points else None)
			layout[name] = (M / size, t / size)
		A['fill'] = float (occ.mean ())
	return layout, info


class Bake:
	"""per texel of an atlas: chart index (-1: none), position, normal, uv [m], parameters, texels per metre"""
	def __init__ (self, size):
		self.size = size
		self.chart = np.full ((size, size), -1, np.int16)
		self.pos = np.zeros ((size, size, 3), np.float32); self.nrm = np.zeros ((size, size, 3), np.float32)
		self.uv = np.zeros ((size, size, 2), np.float32); self.pr = np.zeros ((size, size, 2), np.float32)
		self.ppm = np.ones ((size, size), np.float32)
		self.names = []


def bake (meshes, atlases, info):
	"""{atlas key: Bake}: the meshes' polygons drawn into their charts (the first polygon at a texel
	stays: give the right-hand side first), then every chart grown into the gutter by its nearest texels"""
	out = {k: Bake (A['size']) for k, A in atlases.items ()}
	for b in out.values (): b.names = sorted (n for n, i in info.items ())
	names = sorted (info)
	for m in meshes:
		if not m.f: continue
		V = np.array (m.v, float); UV = np.array (m.uv, float); PR = np.array (m.pr, float)
		for f, c in zip (m.f, m.ch):
			if c not in info: continue
			key, ppm, M, t, _ = info[c]
			B = out[key]; ci = names.index (c)
			P = V[list (f)]
			n = np.zeros (3)
			for i in range (len (P)): n += np.cross (P[i], P[(i + 1) % len (P)])
			ln = np.linalg.norm (n)
			if ln < 1e-12: continue
			n /= ln
			px = UV[list (f)] @ M.T + t
			for q in range (1, len (f) - 1):
				ia = (0, q, q + 1)
				xs, ys = px[list (ia), 0], px[list (ia), 1]
				x0, x1 = max (int (math.floor (xs.min () - 1)), 0), min (int (math.ceil (xs.max () + 1)), B.size - 1)
				y0, y1 = max (int (math.floor (ys.min () - 1)), 0), min (int (math.ceil (ys.max () + 1)), B.size - 1)
				if x1 < x0 or y1 < y0: continue
				den = (ys[1] - ys[2]) * (xs[0] - xs[2]) + (xs[2] - xs[1]) * (ys[0] - ys[2])
				if abs (den) < 1e-12: continue
				gx, gy = np.meshgrid (np.arange (x0, x1 + 1) + 0.5, np.arange (y0, y1 + 1) + 0.5)
				w0 = ((ys[1] - ys[2]) * (gx - xs[2]) + (xs[2] - xs[1]) * (gy - ys[2])) / den
				w1 = ((ys[2] - ys[0]) * (gx - xs[2]) + (xs[0] - xs[2]) * (gy - ys[2])) / den
				w2 = 1 - w0 - w1
				e = -0.75 / max (abs (den) ** 0.5, 1.0)   # (a little over the edges: no pinholes between polygons)
				ins = (w0 >= e) & (w1 >= e) & (w2 >= e) & (B.chart[y0:y1 + 1, x0:x1 + 1] < 0)
				if not ins.any (): continue
				W = np.stack ((w0[ins], w1[ins], w2[ins]), 1)
				yy, xx = np.nonzero (ins); yy += y0; xx += x0
				idx = [f[i] for i in ia]
				B.chart[yy, xx] = ci
				B.pos[yy, xx] = W @ V[idx]; B.nrm[yy, xx] = n
				B.uv[yy, xx] = W @ UV[idx]; B.pr[yy, xx] = W @ PR[idx]
				B.ppm[yy, xx] = ppm
	for name in names:
		key, ppm, M, t, pt = info[name]
		if pt is None: continue
		B = out[key]; x, y = int (pt[0]), int (pt[1]); r = CELL + CELL // 2 - 1
		B.chart[y - r:y + r, x - r:x + r] = names.index (name); B.ppm[y - r:y + r, x - r:x + r] = ppm
	for B in out.values ():
		B.inside = B.chart >= 0
		if B.inside.any ():
			_, (iy, ix) = ndimage.distance_transform_edt (~B.inside, return_indices=True)
			for a in ('chart', 'pos', 'nrm', 'uv', 'pr', 'ppm'): setattr (B, a, getattr (B, a)[iy, ix])
	return out


def normal_from_height (h, ppm):
	"""tangent-space normals (x along +u, y along +v with v down the image, as the game takes them) of
	the height map h [m] at ppm texels per metre (an array or a number): (H, W, 3) in -1..1"""
	gy, gx = np.gradient (h.astype (np.float64))
	nx, ny = -gx * ppm, -gy * ppm
	l = np.sqrt (nx * nx + ny * ny + 1)
	return np.stack ((nx / l, ny / l, 1 / l), -1)
