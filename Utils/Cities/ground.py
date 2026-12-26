#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
"""
What the ground of a city shows in the planet's own tiles: rivers the water
mask lacks (the Seine in Paris: narrower than the mask sees), parks and woods,
and how bright the ground is (bright: large roofs and car parks, dark green:
houses under trees). From the surface photograph (Surf, level 13: 76 m a
texel), the water mask and the night lights (Mask).

    ground.py <Orbiter data root> <planet> <output> <lat> <lng> <km> [<lat> <lng> <km> ...] [--preview <png>]

Rivers: dark, cool lines (a filter of lines 11 texels long at 24 bearings,
against the ground on both sides), linked over gaps by the cheapest path, kept
from 6 km long on, or joined to the mask's water.

Output (little endian): "OCG1", int32 number of areas; for each: float64 lat
of its first row's top edge, lng of its first column's left edge, size of a
texel [deg] in latitude and in longitude; int32 width, height, n; n bytes: zlib of width x height bytes
(rows from the north): bit 0 water, bit 1 park, bits 4-7 brightness against
the ground about (0 dark - 15 bright, 6: the same).
"""
import heapq, math, struct, sys, zlib
import numpy as np
from scipy import ndimage as nd
from hotspots import Tree

LEVEL = 13

def mosaic (tree, lat, lng, km):
	"""RGBA of an area, and its first texel's corner, texel size [deg]"""
	from PIL import Image
	import io
	d = 180.0 / (1 << (LEVEL - 4)); h = km / 2 / 111.2; w = h / math.cos (math.radians (lat))
	i0, i1 = int ((90 - lat - h) / d), int ((90 - lat + h) / d); j0, j1 = int ((lng - w + 180) / d), int ((lng + w + 180) / d)
	rows = []
	for i in range (i0, i1 + 1):
		r = []
		for j in range (j0, j1 + 1):
			L, a, b = LEVEL, i, j; k = tree.idx (L, a, b)
			while k == 0xffffffff and L > 4: L, a, b = L - 1, a // 2, b // 2; k = tree.idx (L, a, b)
			t = np.asarray (Image.open (io.BytesIO (tree.read (k))).convert ('RGBA')); s = 1 << (LEVEL - L)
			if s > 1:
				q = t.shape[0] // s; t = t[(i % s) * q:(i % s + 1) * q, (j % s) * q:(j % s + 1) * q]; t = np.repeat (np.repeat (t, s, 0), s, 1)
			r.append (t)
		rows.append (np.concatenate (r, 1))
	im = np.concatenate (rows, 0); p = d / 512; top, left = 90 - i0 * d, j0 * d - 180
	y, x = int ((top - lat - h) / p), int ((lng - w - left) / p)
	return im[y:y + int (2 * h / p), x:x + int (2 * w / p)], top - y * p, left + x * p, p

def elevation (tree, top, left, p, shape):
	"""the elevation [m] at an area's texels (the finest tiles up to LEVEL)"""
	H, W = shape; d = 180.0 / (1 << (LEVEL - 4)); lat = top - (np.arange (H) + 0.5) * p; lng = left + (np.arange (W) + 0.5) * p
	I, J = ((90 - lat) / d).astype (int), ((lng + 180) / d).astype (int); out = np.zeros (shape)
	for i in np.unique (I):
		for j in np.unique (J):
			L, a, b = LEVEL, int (i), int (j); k = tree.idx (L, a, b)
			while k == 0xffffffff and L > 4: L, a, b = L - 1, a // 2, b // 2; k = tree.idx (L, a, b)
			t = tree.read (k); hs, typ = struct.unpack ('<2i', t[4:12])
			raw = t[hs:]
			if typ == 8: e = np.frombuffer (raw, np.uint8, 259 * 259).astype (float)
			elif typ == -16: e = np.frombuffer (raw, '<i2', 259 * 259).astype (float)
			else: e = np.zeros (259 * 259)
			e = e.reshape (259, 259); q = d * (1 << (LEVEL - L)); y, x = np.where (I == i)[0], np.where (J == j)[0]
			v = (90 - lat[y]) / q - a; u = (lng[x] + 180) / q - b # (rows from the south, a texel of margin)
			out[np.ix_ (y, x)] = e[np.ix_ (np.clip (np.rint (257 - v * 256), 0, 258).astype (int), np.clip (np.rint (1 + u * 256), 0, 258).astype (int))]
	return out

def line_filter (f):
	best = np.full (f.shape, -9.0)
	for i in range (24):
		t = math.pi * i / 24; u = (math.sin (t), math.cos (t)); v = (u[1], -u[0])
		def strip (off, w):
			K = np.zeros ((25, 25))
			for q in np.linspace (-5.5, 5.5, 45):
				for o in np.linspace (-w / 2, w / 2, 5):
					y, x = 12 + u[0] * q + v[0] * (off + o), 12 + u[1] * q + v[1] * (off + o); iy, ix = int (y), int (x); fy, fx = y - iy, x - ix
					for a, b, s in ((0, 0, (1 - fy) * (1 - fx)), (0, 1, (1 - fy) * fx), (1, 0, fy * (1 - fx)), (1, 1, fy * fx)): K[iy + a, ix + b] += s
			return nd.convolve (f, K / K.sum (), mode='nearest')
		mid = strip (0, 1.2)
		best = np.maximum (best, np.minimum (strip (4, 2) - mid, strip (-4, 2) - mid))
	return best

def path (cost, src, dst=None, lim=1e9):
	"""cheapest path from a texel (to dst, or to the farthest one reached of finite cost)"""
	D, prev, Q, far = {src: 0.0}, {}, [(0.0, src)], src
	H, W = cost.shape
	while Q:
		d, p = heapq.heappop (Q)
		if d > D[p]: continue
		far = p
		if p == dst or d > lim: break
		for a in (-1, 0, 1):
			for b in (-1, 0, 1):
				q = (p[0] + a, p[1] + b)
				if q == p or not (0 <= q[0] < H and 0 <= q[1] < W) or not np.isfinite (cost[q]): continue
				e = d + cost[q] * math.hypot (a, b)
				if e < D.get (q, 1e18): D[q] = e; prev[q] = p; heapq.heappush (Q, (e, q))
	if dst is not None and far != dst: return []
	r = [far]
	while r[-1] != src: r.append (prev[r[-1]])
	return r

def rivers (f, mask, m, elev):
	best = line_filter (f)
	lab, n = nd.label (best > 0.62, np.ones ((3, 3)))
	cost = 1.0 / (0.08 + np.clip (best, 0, 1.3)) ** 2; cost[mask] = 0.3
	parts = []; low = nd.minimum_filter (elev, 5)
	relief = nd.gaussian_filter (nd.maximum_filter (elev, 41) - nd.minimum_filter (elev, 41), 10) # (within 3 km)
	for i, o in enumerate (nd.find_objects (lab)):
		if math.hypot (o[0].stop - o[0].start, o[1].stop - o[1].start) < 1200 / m: continue
		c = np.where (lab[o] == i + 1, 1.0 / (0.1 + best[o]), np.inf)
		s = tuple (np.argwhere (np.isfinite (c))[0]); e = path (c, s)[0]; p = path (c, e) # (the longest way through it: no side branches)
		p = [(y + o[0].start, x + o[1].start) for y, x in p]
		if len (p) * m > 1200 and np.mean ([best[q] for q in p]) > 0.8:
			# (water runs level: the ground along it, in pieces of a km, climbs less than 1.6 m a km)
			e = nd.median_filter (np.array ([low[q] for q in p]), 7); n5 = max (1, len (p) // 5); L5 = len (p) * m / 1000
			if abs (np.median (e[:n5]) - np.median (e[-n5:])) + 0.5 * (np.percentile (e, 85) - np.percentile (e, 15)) < 1.6 * max (L5, 2.5) and (relief[p[len (p) // 2]] > 25 or np.mean ([best[q] for q in p]) > 1.25): parts.append (p)
	# linked: an end to another part's nearest texel, or to the mask's water
	g = list (range (len (parts))); links = []
	def root (i):
		while g[i] != i: i = g[i]
		return i
	wet = np.argwhere (mask); joined = set ()
	for i, p in enumerate (parts):
		for e in (p[0], p[-1]):
			cand = []
			for j, q in enumerate (parts):
				if j == i: continue
				d = [math.hypot (e[0] - y, e[1] - x) for y, x in q]; k = int (np.argmin (d))
				if d[k] * m < 2600: cand.append ((d[k], j, q[k]))
			if len (wet):
				d = np.hypot (wet[:, 0] - e[0], wet[:, 1] - e[1]); k = int (d.argmin ())
				if d[k] * m < 1500: cand.append ((d[k], -1, tuple (int (z) for z in wet[k])))
			for d, j, q in sorted (cand)[:2]:
				l = path (cost, e, q, 4000)
				if not l or (d > 3 and np.mean ([1.0 if mask[z] else best[z] for z in l]) < 0.4) or len (l) > 1.5 * d + 5: continue
				links.append ((i, j, l))
				if j < 0: joined.add (i)
				else: g[root (i)] = root (j)
				break
	size = {}
	for i, p in enumerate (parts): size[root (i)] = size.get (root (i), 0) + len (p)
	wetg = {root (i) for i in joined}
	mean = {}
	for i, p in enumerate (parts): mean.setdefault (root (i), []).extend (best[q] for q in p)
	def ok (i):
		k = root (i); L, q = size[k] * m, np.mean (mean[k])
		return (q > 0.98 and (L > 9000 or (k in wetg and L > 4000))) or (q > 1.05 and L > 3500)
	out = np.zeros (f.shape, bool)
	for i, p in enumerate (parts):
		if ok (i):
			for q in p: out[q] = True
	for i, j, l in links:
		if ok (i):
			for q in l: out[q] = True
	return out, best

def area (surf, msk, elv, lat, lng, km):
	s, top, left, p = mosaic (surf, lat, lng, km); k = mosaic (msk, lat, lng, km)[0]
	c = math.cos (math.radians (lat)); m = p * 111200
	sq = lambda a: nd.zoom (a, (1, c), order=1) # (square texels)
	a = np.stack ([sq (s[..., i] / 255.0) for i in range (3)], 2); mask = sq ((k[..., 3] < 128).astype (float)) > 0.5
	lit = sq (((k[..., 0] > 16) & (k[..., 0] * 10.0 >= k[..., 2] * 6.0)).astype (float))
	r, g, b = a[..., 0], a[..., 1], a[..., 2]; lum = a.mean (2)
	f = np.log ((r + .02) / (0.5 * (g + b) + .02)) + 0.5 * np.log (lum + .05)
	fill = np.where (mask, np.nan, f); w = nd.gaussian_filter ((~mask).astype (float), 10); f0 = nd.gaussian_filter (np.where (mask, 0, f), 10) / np.maximum (w, 1e-3)
	h = np.where (mask, -0.0, f - f0); h = h / np.sqrt (nd.gaussian_filter (h * h, 20) + 1e-6)
	riv, best = rivers (h, mask, m, sq (elevation (elv, top, left, p, s.shape[:2])))
	riv = nd.binary_dilation (riv, np.ones ((2, 2))) & ~mask # (150 m: as wide as the Seine or the Thames with its quays)
	# parks: green and dark against the city about, few lights, 5 ha at least
	gr = g - 0.5 * (r + b); big = lambda x: nd.median_filter (x[::4, ::4], 25)
	up = lambda x: nd.zoom (x, (lum.shape[0] / x.shape[0], lum.shape[1] / x.shape[1]), order=1)[:lum.shape[0], :lum.shape[1]]
	dry = lambda x: np.where (nd.binary_dilation (mask, iterations=3), np.median (x[~mask]) if (~mask).any () else 0, x)
	G, Lm = up (big (dry (gr))), up (big (dry (lum))); sm = lambda x, q=0.8: nd.gaussian_filter (x, q)
	park = (sm (gr) - G > 0.022) & (sm (lum) < Lm - 0.075) & (sm (lit, 2.0) < 0.03) & ~mask
	park = nd.binary_closing (park, np.ones ((3, 3))); lab, n = nd.label (park); cnt = np.bincount (lab.ravel ()); park &= (cnt * m * m > 5e4)[lab]
	tone = np.clip (6 + (sm (lum, 0.6) - Lm) * 45, 0, 15).astype (np.uint8)
	o = (mask | riv).astype (np.uint8) | (park & ~riv).astype (np.uint8) << 1 | tone << 4
	return o, top, left, p, p / c, a, riv, mask, park

if __name__ == '__main__':
	A = sys.argv[1:]; prev = None
	if '--preview' in A: i = A.index ('--preview'); prev = A[i + 1]; del A[i:i + 2]
	surf, msk, elv = (Tree ('%s/%s/Archive/%s.tree' % (A[0], A[1], l)) for l in ('Surf', 'Mask', 'Elev'))
	out, pics = [], []
	for i in range (3, len (A), 3):
		o, top, left, p, px, a, riv, mask, park = area (surf, msk, elv, *map (float, A[i:i + 3])); z = zlib.compress (o.tobytes (), 9)
		out.append (struct.pack ('<dddd3i', top, left, p, (px * o.shape[1]) / o.shape[1], o.shape[1], o.shape[0], len (z)) + z)
		print (A[i:i + 3], o.shape, len (z), 'bytes, river texels', int (riv.sum ()), 'park %.3f' % park.mean ())
		v = (a * 290).clip (0, 255).astype (np.uint8); v[park] = [40, 200, 40]; v[riv] = [40, 80, 255]; v[mask] = [255, 60, 200]; pics.append (v)
	open (A[2], 'wb').write (b'OCG1' + struct.pack ('<i', len (out)) + b''.join (out))
	if prev:
		from PIL import Image
		t = [np.asarray (Image.fromarray (v).resize ((640, 640), 0)) for v in pics] + [np.zeros ((640, 640, 3), np.uint8)] * (-len (pics) % 3)
		Image.fromarray (np.concatenate ([np.concatenate (t[q:q + 3], 1) for q in range (0, len (t), 3)], 0)).save (prev)
