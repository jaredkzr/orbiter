# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the DG-V's two texture atlases (outside Blender: numpy, scipy, pillow; quicktex for the DDS).

    out/assetvenv/bin/python Utils/VesselKit/DeltaGliderV/blender/dgv_paint.py <work dir> [<Textures dir>]

<work dir> holds what dgv_tex.bake wrote: atlas_<key>.npz (each texel's place on the ship, its normal and
its surface class) and design.json (dgv_build.paint_info). Written: <work dir>/dgvb_<key>.png and, with a
Textures directory, <Textures dir>/DeltaGliderV/dgvb_<key>.dds.

Everything is drawn by rules in the ship's own coordinates (x right, y up, z forward, metres), in the
livery after Dream Chaser: glossy white upper skin with few panel lines, black tiles below with seams every
0.3 m, swept up the sides toward the nose; black carbon on the nose cap, the chine, the leading edges and
the fins; gold foil in the bay and behind the radiator panels, a few stencils and the registration. No
insignia. Besides the colour: _rghn (smoothness), _metal and _norm (relief: tile gaps, panel lines, foil)."""

import json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname (os.path.abspath (__file__))
SKIN, TPS, PANEL, TPS2, RAD, INNER, BLANKET = 1, 2, 3, 4, 5, 6, 7

# colours, sRGB 0..255
WHITE = (224, 225, 222); LINE = (150, 153, 156); TILE = (19, 19, 21); SEAM = (44, 45, 48); RCC = (70, 73, 79)
DARK = (58, 60, 65); FOIL = (206, 170, 108); RADIATOR = (232, 233, 229); PRIMER = (122, 128, 117)
INK = (44, 46, 52); INK_LIGHT = (176, 178, 180); RED = (168, 44, 38)

def hash01 (*k):
	"""a number in 0..1 from integers (arrays)"""
	h = np.zeros (np.shape (k[0]), np.uint32) + np.uint32 (2166136261)
	for i, a in enumerate (k):
		h = (h ^ (np.asarray (a).astype (np.int64) & 0xffffffff).astype (np.uint32)) * np.uint32 (16777619)
		h ^= h >> np.uint32 (13)
	h = h * np.uint32 (2654435761)
	return ((h >> np.uint32 (8)) & np.uint32 (0xffff)).astype (np.float32) / 65535.0

def vnoise (p, scale, seed=0):
	"""smooth noise in 0..1 of points p (N, 3) at a feature size [m]"""
	q = p / scale
	i = np.floor (q).astype (np.int64); f = (q - i).astype (np.float32)
	f = f * f * (3 - 2 * f)
	out = np.zeros (len (p), np.float32)
	for dx in (0, 1):
		for dy in (0, 1):
			for dz in (0, 1):
				w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
				out += w * hash01 (i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz, seed)
	return out

def near_line (v, pitch, half):
	"""within `half` of a multiple of the pitch"""
	return np.abs ((v / pitch + 0.5) % 1.0 - 0.5) * pitch < half

def font_at (px):
	for path in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'):
		if os.path.exists (path): return ImageFont.truetype (path, px)
	return ImageFont.load_default ()

def text_bitmap (s, px=320):
	font = font_at (px)
	l, t, r, b = font.getbbox (s)
	im = Image.new ('L', (r - l + 8, b - t + 8), 0)
	ImageDraw.Draw (im).text ((4 - l, 4 - t), s, fill=255, font=font)
	return np.asarray (im, np.float32) / 255.0

class Atlas:
	def __init__ (self, work, key, D):
		z = np.load (os.path.join (work, 'atlas_%s.npz' % key))
		self.key, self.D = key, D
		cls = z['cls']
		self.shape = cls.shape
		self.idx = np.nonzero (cls.ravel ())[0]
		self.c = cls.ravel ()[self.idx]
		self.p = z['pos'].reshape (-1, 3)[self.idx]
		self.n = z['nrm'].reshape (-1, 3)[self.idx]
		self.rgb = np.zeros ((len (self.idx), 3), np.float32)
		self.smooth = np.full (len (self.idx), 0.5, np.float32)       # 0 rough .. 1 mirror
		self.metal = np.zeros (len (self.idx), np.float32)
		self.h = np.zeros (len (self.idx), np.float32)                # relief [m] (into the normal map)
		# the size of a texel on the ship [m]
		pos = z['pos']; filled = cls > 0
		d = np.linalg.norm (pos[:, 1:] - pos[:, :-1], axis=2)
		ok = filled[:, 1:] & filled[:, :-1] & (d < 0.05)
		self.ts = float (np.median (d[ok])) if ok.any () else 0.005
		self.work = work
		# ambient occlusion, where it was baked (1: open), smoothed over the bake's coarse grid
		self.ao = None
		if 'ao' in z:
			ao = z['ao'].astype (np.float32) / 255.0
			f = (cls > 0).astype (np.float32)
			ao = ndimage.gaussian_filter (ao * f, 2.5) / np.maximum (ndimage.gaussian_filter (f, 2.5), 1e-3)
			self.ao = ao.ravel ()[self.idx]

	def seam (self):
		"""per texel: the distance [m] to the nearest seam (0.2 where none is near) and a coordinate along it"""
		path = os.path.join (self.work, 'seams.npy')
		far = np.full (len (self.idx), 0.2, np.float32)
		if not os.path.exists (path): return far, far * 0
		from scipy.spatial import cKDTree
		pts = np.load (path)
		arc = pts[:, 3] if pts.shape[1] > 3 else None
		pts = np.ascontiguousarray (pts[:, :3])
		d, i = cKDTree (pts).query (self.p, k=1, distance_upper_bound=0.2, workers=-1)
		ok = np.isfinite (d)
		far[ok] = d[ok]
		# (along the seam: the coordinate of the axis it runs closest to)
		t = np.zeros_like (pts); t[1:-1] = pts[2:] - pts[:-2]
		t[np.linalg.norm (t, axis=1) > 0.02] = 0
		axis = np.argmax (np.abs (t), axis=1)
		u = np.zeros (len (self.idx), np.float32)
		ii = i[ok]
		u[ok] = self.p[ok][np.arange (ok.sum ()), axis[ii]]
		if arc is not None: u[ok] = arc[ii]          # (the length along the seam, scaled so that 9 cm pitches close on themselves)
		return far, u

	def plan (self, z):
		k = self.D['plan']
		return np.interp (-z, [-a for a, b in k], [b for a, b in k])

	def put (self, m, colour, k=1.0):
		col = np.asarray (colour, np.float32)
		if np.ndim (k) == 0: self.rgb[m] = self.rgb[m] * (1 - k) + col * k
		else: self.rgb[m] = self.rgb[m] * (1 - k[m][:, None]) + col * k[m][:, None]

	def mat (self, m, smooth, metal=0.0):
		self.smooth[m] = smooth; self.metal[m] = metal

	def decal (self, s, o, u, v, h, colour, facing, sel=None, depth=None, ts=None, w=None):
		"""text s, h high, from the 3D point o along u (v: the text's up), on faces looking along `facing`"""
		bmp = text_bitmap (s)
		H, W = bmp.shape
		w = w or h * W / H
		bmp = ndimage.gaussian_filter (bmp, (.45 * (ts or self.ts) / h * H, .45 * (ts or self.ts) / w * W))          # (averaged over a texel: clean edges)
		d = self.p - np.asarray (o, np.float32)
		a = d @ np.asarray (u, np.float32); b = d @ np.asarray (v, np.float32)
		m = (a >= 0) & (a < w) & (b >= 0) & (b < h) & (self.n @ np.asarray (facing, np.float32) > 0.45)
		# (depth: only the skin within this distance of o along the facing direction)
		if depth is not None: m &= np.abs (d @ np.asarray (facing, np.float32)) < depth
		if sel is not None: m &= sel
		if not m.any (): return 0
		ii = np.nonzero (m)[0]
		cov = ndimage.map_coordinates (bmp, [(1 - b[ii] / h) * (H - 1), a[ii] / w * (W - 1)], order=1)
		col = np.asarray (colour, np.float32)
		self.rgb[ii] = self.rgb[ii] * (1 - cov[:, None]) + col * cov[:, None]
		return int ((cov > 0.5).sum ())

	def dent (self, m, depth, k=1.0):
		"""relief: depth [m] (negative: into the skin) where m, weighted by k"""
		if np.ndim (k) == 0: self.h[m] += depth * k
		else: self.h[m] += depth * k[m]

	def normal_image (self):
		"""tangent-space normals from the relief (x: +u, y: +v; v down the image), 0..255"""
		H, W = self.shape
		hm = np.zeros (H * W, np.float32); hm[self.idx] = self.h
		filled = np.zeros (H * W, bool); filled[self.idx] = True
		hm, filled = hm.reshape (H, W), filled.reshape (H, W)
		_, (iy, ix) = ndimage.distance_transform_edt (~filled, return_indices=True)
		hm = ndimage.gaussian_filter (hm[iy, ix], 0.6)
		# the size of a texel on the ship [m], from the baked positions
		pos = np.zeros ((H * W, 3), np.float32); pos[self.idx] = self.p; pos = pos.reshape (H, W, 3)
		d = np.linalg.norm (pos[:, 1:] - pos[:, :-1], axis=2)
		ok = filled[:, 1:] & filled[:, :-1] & (d < 0.05)
		ts = float (np.median (d[ok])) if ok.any () else 0.005
		gx = np.zeros_like (hm); gy = np.zeros_like (hm)
		# (over the true length on the ship: a chart that leans away, or a finer patch, has other texels)
		lx = np.clip (np.linalg.norm (pos[:, 2:] - pos[:, :-2], axis=2), .3 * ts, 5 * ts); ly = np.clip (np.linalg.norm (pos[2:] - pos[:-2], axis=2), .3 * ts, 5 * ts)
		gx[:, 1:-1] = (hm[:, 2:] - hm[:, :-2]) / lx; gy[1:-1, :] = (hm[2:, :] - hm[:-2, :]) / ly
		# (no slopes across the charts' edges)
		inner = ndimage.binary_erosion (filled, iterations=1)
		gx[~inner] = 0; gy[~inner] = 0
		n = np.stack ([-gx, -gy, np.ones_like (hm)], -1)
		n /= np.linalg.norm (n, axis=2, keepdims=True)
		return np.clip ((n * 0.5 + 0.5) * 255 + 0.5, 0, 255).astype (np.uint8), ts

	def image (self, what='rgb'):
		H, W = self.shape
		src = self.rgb if what == 'rgb' else np.repeat ((self.smooth if what == 'smooth' else self.metal)[:, None] * 255.0, 3, 1)
		out = np.zeros ((H * W, 3), np.uint8)
		out[self.idx] = np.clip (src + 0.5, 0, 255).astype (np.uint8)
		out = out.reshape (H, W, 3)
		# the charts' colours run on into the empty texels beside them (no dark rims in the mip maps)
		filled = np.zeros (H * W, bool); filled[self.idx] = True; filled = filled.reshape (H, W)
		_, (iy, ix) = ndimage.distance_transform_edt (~filled, return_indices=True)
		return out[iy, ix]


# ---- the livery (the user's pick of five, after Dream Chaser: the others are in git history, 546cf0be):
# glossy white composite with few panel lines; black tiles below, swept up the sides toward the nose;
# black fins, leading edges and nose cap
LIVERY = dict (skin=(238, 239, 237), line=0.34, smooth=0.78, tile=(41, 42, 45), tilevar=0.13, soot=0.0,
	carbon=(41, 42, 44), ink=INK, ink_low=INK_LIGHT, mark=RED)

def smoothstep (a, b, x):
	t = np.clip ((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3 - 2 * t)

def line_d (v, pitch, off=0.0):
	"""distance [m] to the nearest of the lines v = off + k pitch"""
	return np.abs (((v - off) / pitch + 0.5) % 1.0 - 0.5) * pitch

def paint (A, S):
	D = A.D
	p, n, c = A.p, A.n, A.c
	ts = A.ts
	x, y, z = p[:, 0], p[:, 1], p[:, 2]
	ax = np.abs (x)
	yle = D['yle']
	edge = A.plan (z) - ax                              # distance in from the plan form's edge
	down = n[:, 1] < -0.25
	up = n[:, 1] > 0.3
	flat = n[:, 1] > 0.8
	bay = D['bay']; rad = D['radiator']
	def cov (d, half): return np.clip ((half + 0.5 * ts - np.abs (d)) / ts, 0.0, 1.0)      # a line's share of a texel
	# ---- the livery's line: black below, white above, one smooth curve on the hull by position alone (not
	# by the mesh's groups, the tile rows or the charts). ld: how far a texel lies inside the black [m along
	# the skin]: black up the sides, higher toward the nose; it falls away inboard of the plan form's edge,
	# off the upper deck; everything below the chine's plane; the fins above their white foot
	hullc = np.isin (c, (SKIN, TPS, PANEL))
	sy = np.maximum (0.35, np.sqrt (np.clip (1.0 - n[:, 1] ** 2, 0.0, 1.0)))
	rise = 0.05 + 0.85 * smoothstep (2.0, 8.6, z) + 0.15 * smoothstep (-6.0, -8.0, z)
	gt = np.maximum (0.35, np.hypot (sy, 0.6 * np.abs (n[:, 1])))
	ld = (yle + rise - y - 0.6 * np.maximum (edge, 0.0)) / gt
	ld = np.maximum (ld, (yle - y) / sy)
	# (the wing's leading edge: a black band on the upper skin, as wide as the cage's own edge row, from the
	# chine, where the sweep up the sides takes over, out to the fin's foot)
	band = np.interp (-z, [-5.4, -4.5, -3.6, -3.0, -2.0, -1.0, 0.0, 1.0, 2.0, 3.0, 3.9],
	                  [-0.3, 0.25, 0.24, 0.306, 0.405, 0.451, 0.486, 0.521, 0.558, 0.594, 0.61])
	# (past the tip's corner the band keeps its line, straight on across the tip and the fin's foot, into the
	# fin's black: there by position alone, whichever way the skin faces)
	tipz = D.get ('tipz', -3.9)
	edge2 = edge + np.maximum (tipz - z, 0.0) * 0.7 + np.maximum (ax - 7.75, 0.0)          # (on the fin itself: one station, straight up its foot)
	inband = ((n[:, 1] > 0.0) | ((ax > 7.3) & (z < tipz + 0.6))) & (edge2 < band)
	ld = np.maximum (ld, np.where ((n[:, 1] > 0.0) | ((ax > 7.3) & (z < tipz + 0.6)), (band - edge2) * 0.8, -1.0))
	finz = (ax > 7.75)
	ld = np.where (finz, np.maximum (ld, (y + 0.2) / sy), ld)
	black = hullc & (ld > 0)
	finm = black & finz & (y > -0.2)
	white = hullc & ~black
	hot = black | (c == TPS2)

	# the engine bells (in the heat shield's group): by their place
	eng = D.get ('eng')
	bell = np.zeros (len (c), bool)
	if eng:
		er = np.hypot (ax - eng['x'], y - eng['y'])
		bell = (c == TPS2) & (z < eng['throat'] + 0.3) & (er < eng['exit_r'] + 0.1)
		hot &= ~bell

	# ---- the upper skin: panels between the lines differ a little in tone and gloss
	A.put (slice (None), S['skin'])
	A.mat (slice (None), S['smooth'])
	wing = flat & (ax > 2.8)
	cell = (np.floor (z / 1.2), np.where (wing, np.floor ((ax - 0.4) / 1.2), -1.0))
	ph = hash01 (*cell, 3); pg = hash01 (*cell, 4)
	if eng:          # (the engine fairings: one moulding each, one tone)
		pod0 = (er < eng['r'] + 0.03) & (z < eng['tip'] + 0.1) & (z > eng['throat'] - 0.2)
		ph = np.where (pod0, 0.5, ph); pg = np.where (pod0, 0.5, pg)
	tone = 1.0 + 0.05 * (ph - 0.5) + 0.02 * (vnoise (p, 0.9, 1) - 0.5)
	A.rgb *= tone[:, None]
	A.smooth += 0.14 * (pg - 0.5) + 0.07 * (vnoise (p, 0.3, 31) - 0.5)
	# (panel lines: faint ones, stronger where the frames and ribs stand that the ship breaks along)
	minor = np.maximum (cov (line_d (z, 1.2), 0.0035), np.where (wing, cov (line_d (ax - 0.4, 1.2), 0.0035), 0.0))
	major = np.zeros (len (c), np.float32)
	for zj in D['joints']['z']: major = np.maximum (major, cov (z - zj, 0.005))
	for xj in D['joints']['x']: major = np.maximum (major, np.where (flat, cov (ax - xj, 0.005), 0.0))
	if eng:          # (the engine fairings: one moulding each, no panel lines)
		pod = (er < eng['r'] + 0.03) & (z < eng['tip'] + 0.1) & (z > eng['throat'] - 0.2)
		minor[pod] = 0; major[pod] = 0
	if S['line'] > 0:
		A.put (white, LINE, 0.45 * S['line'] * minor); A.dent (white, -0.0008, minor)
		A.put (white, LINE, 0.95 * S['line'] * major); A.dent (white, -0.0016, major)
		A.smooth[white] -= 0.35 * np.maximum (minor, major)[white]
	# (rain and handling: faint streaks down the sides and along the flow on the decks)
	streak = vnoise (p * np.array ([1.0, 0.06, 0.05], np.float32), 0.055, 33)
	grime = 0.05 * smoothstep (0.62, 0.9, streak) + 0.03 * smoothstep (0.5, 0.8, vnoise (p, 0.45, 35))
	A.put (white, (150, 146, 138), grime)
	A.smooth[white] -= 1.6 * grime[white]

	# ---- seams: the outline of everything cut out of the skin, from the mesh
	sd, su = A.seam ()
	gap = cov (sd, 0.003)
	# the windscreen's rubber seal: 12 mm round the glass, on the frame's own fine texels (dgv_build.pane_ring)
	near = np.nonzero (hullc & (z > 5.5) & (z < 7.6) & (y > 0.3))[0]; dp = np.full (len (z), 9.0, np.float32)
	for a, b in D.get ('panes') or []:
		a, b = np.asarray (a, np.float32), np.asarray (b, np.float32); q = p[near] - a; e = b - a
		dp[near] = np.minimum (dp[near], np.linalg.norm (q - np.clip (q @ e / (e @ e), 0, 1)[:, None] * e, axis=1))
	gap = np.where (dp < 0.025, 1.0 - smoothstep (0.0112, 0.0128, dp), gap)
	# (the side windows' frames are black and end in a clean edge of the mesh: no line on the white beside them)
	gap[white & (ax > 0.5) & (np.abs (n[:, 0]) > 0.6) & (z > 3.78) & (z < 5.95) & (y > 0.72) & (y < 1.36)] = 0.0
	halo = np.exp (-sd / 0.022)
	seam_on = c != INNER
	A.put (white & seam_on, (132, 132, 128), 0.16 * halo)
	A.smooth[white] -= 0.12 * halo[white]
	# the control surfaces' hinge line (the wing's end); inboard on the flat wing skin only, not up the fairing's fillet
	hinge = up & (ax > 2.6) & (np.abs (y - yle) < 0.3) & ((ax > 3.0) | (n[:, 1] > 0.985))
	gap = np.maximum (gap, np.where (hinge, cov (z - D['hinge'], 0.006), 0.0))
	A.put (white & seam_on, (30, 31, 34), 0.92 * gap); A.dent (seam_on, -0.004, gap)
	A.smooth[seam_on] = A.smooth[seam_on] * (1 - gap[seam_on]) + 0.2 * gap[seam_on]
	# (fasteners beside the seams: flush heads every 9 cm, 32 mm in from the gap)
	fd = np.sqrt ((sd - 0.032) ** 2 + line_d (su, 0.09) ** 2)
	fast = np.where (sd < 0.06, cov (fd, 0.0045), 0.0)

	# ---- radiator panels: a white coating with its tubes on the face, gold foil behind
	r = c == RAD
	A.put (r & up, RADIATOR)
	tube = cov (line_d (ax, 0.085), 0.007)
	A.put (r & up, (206, 209, 208), 0.7 * tube); A.dent (r & up, 0.0015, (1 - np.abs (((ax / 0.085 + 0.5) % 1.0) - 0.5) * 2) ** 4)
	A.put (r & up, (30, 31, 34), 0.9 * gap)
	foil = (r & ~up) | ((c == INNER) & (ax < bay['hinge'] + 0.06) & (z > bay['z0'] - 0.1) & (z < bay['z1'] + 0.1) & (y > bay['floor'] - 0.1))
	# (fine crinkles, soft: the foil catches the light in small glints, not big patches)
	# (multi-layer insulation: sheets half a metre wide, taped at the edges, each hanging in shallow folds of its own)
	sh = hash01 (np.floor (z / 0.5), np.floor ((y + 0.13) / 0.5), np.floor ((ax + 0.2) / 0.5), 5)
	ridge = lambda s, k: 1.0 - np.abs (2.0 * vnoise (p + (sh * 3.0)[:, None], s, k) - 1.0)          # (sharp crests, broad hollows: folds, not lumps)
	crk = 0.65 * ridge (0.11, 5) ** 3 + 0.35 * ridge (0.045, 6) ** 3
	A.put (foil, FOIL)
	A.mat (r & up, 0.45)
	A.mat (foil, 0.72 + 0.14 * (vnoise (p, 0.09, 9)[foil] - 0.5) + 0.06 * (sh[foil] - 0.5), 0.86)
	A.rgb[foil] *= (0.96 + 0.08 * (sh - 0.5) + 0.10 * (crk - 0.4))[foil][:, None]
	A.dent (foil, 0.0075, crk)
	dq = np.minimum (np.minimum (np.where (np.abs (n[:, 2]) < .7, line_d (z, 0.5), 1), np.where (np.abs (n[:, 1]) < .7, line_d (y + 0.13, 0.5), 1)), np.where (np.abs (n[:, 0]) < .7, line_d (ax + 0.2, 0.5), 1))
	qf = cov (dq, 0.019)          # (the tape)
	A.put (foil, (176, 142, 84), 0.75 * qf); A.smooth[foil] -= 0.16 * qf[foil]; A.h[foil] *= (1 - 0.85 * qf[foil]); A.put (foil, (112, 84, 44), 0.5 * cov (dq - 0.02, 0.001))
	# ---- the other wells: primer
	inner = (c == INNER) & ~foil
	A.put (inner, PRIMER)
	A.mat (inner, 0.25)
	A.rgb[inner] *= (0.9 + 0.12 * vnoise (p[inner], 0.3, 8) + 0.08 * vnoise (p[inner], 0.05, 10))[:, None]
	rv = inner & (np.abs (n[:, 1]) < 2)          # (rivet rows along the frames' stations)
	rd = np.hypot (line_d (z, 0.4, 0.02), np.where (np.abs (n[:, 1]) > 0.7, line_d (ax, 0.04), line_d (y, 0.04)))
	A.put (rv, (96, 101, 92), 0.7 * cov (rd, 0.004)); A.dent (rv, 0.0008, cov (rd, 0.004))

	# ---- the heat shield
	# tiles on the black hull and under the doors; carbon on the fins and the built-on parts' other faces
	tile = ((black & ~finm) | ((c == TPS2) & down)) & ~bell
	# (carbon: the wing's leading edge, upper band and the edge itself, as far under as the edge's own radius)
	lecarb = black & ~finm & (z < 5.4) & (inband | ((edge < np.where (z > 3.6, 0.30, 0.34)) & (np.abs (y - yle) < 0.3) & (z < 3.6)))
	tile &= ~lecarb
	carbon = finm | lecarb | ((c == TPS2) & ~down)
	# tiles in courses, each course half a tile off the last: laid in plan on the underside, and in level
	# courses on the steep sides (so the seams never run as contour lines over the nose)
	steep = np.abs (n[:, 1]) < 0.62
	tk = np.floor (z / 0.3); xo = x + 0.15 + 0.15 * (tk % 2)
	tj = np.floor (y / 0.3); zo = z + 0.15 * (tj % 2)
	key = (np.where (steep, tj, np.floor (xo / 0.3)), np.where (steep, np.floor (zo / 0.3), tk), steep * (1 + (x > 0)))
	gd = np.where (steep, np.minimum (line_d (y, 0.3), line_d (zo, 0.3)), np.minimum (line_d (xo, 0.3), line_d (z, 0.3)))
	tg = cov (gd, 0.0022)
	th = hash01 (*key, 11)
	body = 1.0 + S['tilevar'] * (th - 0.5) + 0.10 * (vnoise (p, 0.6, 12) - 0.5)
	body *= np.where (th < 0.05, 1.20, np.where (th > 0.955, 0.84, 1.0))          # (a few weathered, a few new)
	body += 0.05 * np.exp (-gd / 0.012) * (gd > 0.0022)          # (their rims, rubbed)
	A.put (tile, S['tile'])
	A.mat (tile, 0.25 + 0.07 * hash01 (*key, 15)[tile] - 0.04 * (th[tile] < 0.04), 0.0)
	A.rgb[tile] *= body[tile][:, None]
	# (re-entry: pale streaks running aft)
	rs = vnoise (p * np.array ([1.0, 1.0, 0.045], np.float32), 0.07, 37)
	A.put (tile & down, (98, 93, 86), 0.17 * smoothstep (0.6, 0.92, rs))
	A.put (tile, (25, 25, 27), 0.80 * tg)
	A.dent (tile, -0.0028, tg)
	A.smooth[tile] -= 0.12 * tg[tile]
	A.put (tile, (74, 75, 78), 0.7 * gap); A.put (tile, (10, 10, 11), 0.6 * cov (sd, 0.0012))
	cc = carbon & ~tile
	A.put (cc, S['carbon'])
	A.mat (cc, 0.46)
	A.rgb[cc] *= (0.9 + 0.2 * vnoise (p[cc], 0.2, 14))[:, None]
	A.smooth[cc] += 0.10 * (vnoise (p[cc], 0.12, 41) - 0.5)
	# (the carbon's segments: joints across the leading edge and chine, and across the fins)
	cj = np.where (finm, cov (line_d (y, 0.62, 0.1), 0.003), cov (line_d (z, 0.6, 0.3), 0.003))
	A.put (cc, (23, 23, 25), 0.75 * cj); A.dent (cc, -0.002, cj)
	A.put (cc, (68, 69, 72), 0.7 * gap)
	frames = (c == TPS2) & ~down & (y > 0.4) & ~bell                                 # the panes' frames
	# fasteners: on the white skin and the frames
	fw = white & ~tile & ~carbon & seam_on
	# (none on the skin round a window: its fasteners are the retainer's own row)
	if frames.any ():
		from scipy.spatial import cKDTree
		cand = np.nonzero (fw & (sd < 0.07))[0]          # (frames: the low atlas; the skin round them may be in the other)
		if len (cand):
			dfr, _ = cKDTree (p[frames][::2]).query (p[cand], k=1, distance_upper_bound=0.16, workers=-1)
			fw[cand[np.isfinite (dfr)]] = False
	A.put (fw, (168, 170, 172), 0.5 * fast); A.dent (fw, -0.0006, fast); A.smooth[fw] -= 0.2 * fast[fw]
	# the windows: a rubber seal against the skin and against the glass, between them the retainer (a dark
	# anodised strip standing a millimetre proud) with one even row of screws down its middle
	ret = smoothstep (0.007, 0.011, sd) * (1.0 - smoothstep (0.041, 0.045, sd))
	A.put (frames, (9, 9, 10)); A.mat (frames, 0.18)
	A.put (frames, (44, 46, 50), ret); A.smooth[frames] += 0.34 * ret[frames]; A.metal[frames] = 0.7 * ret[frames]
	A.dent (frames, 0.0012, ret)
	scr = cov (np.sqrt ((sd - 0.026) ** 2 + line_d (su, 0.09) ** 2), 0.0042)
	A.put (frames, (150, 152, 156), 0.85 * scr); A.dent (frames, -0.0006, scr)
	A.metal[frames] = np.maximum (A.metal[frames], scr[frames]); A.smooth[frames] += 0.15 * scr[frames]

	# ---- the engine bells: a nickel alloy tinted by heat, the coolant tubes showing on both sides; inside clean
	# (hydrogen leaves no soot) and cooled: no scorch, only a paler, drier surface toward the exit
	if eng and bell.any ():
		b = bell
		t = np.clip ((z - eng['throat']) / (eng['exit'] - eng['throat']), 0.0, 1.0)
		rad_out = ((ax - eng['x']) * n[:, 0] * np.sign (x) + (y - eng['y']) * n[:, 1]) > 0.0
		ang = np.arctan2 (y - eng['y'], ax - eng['x'])
		ring = lambda k, lt, seed, s=0.05: vnoise (np.stack ([np.cos (ang) * k, np.sin (ang) * k, t * lt], 1).astype (np.float32), s, seed)
		stain = 0.6 * ring (0.3, 0.25, 43) + 0.4 * ring (0.9, 0.8, 44)
		col = np.zeros ((len (c), 3), np.float32)
		keys = [(0.0, (92, 92, 108)), (0.10, (104, 88, 96)), (0.22, (132, 104, 78)), (0.40, (134, 116, 90)), (0.66, (118, 112, 104)), (1.0, (112, 111, 110))]
		tt = np.clip (t + 0.10 * (stain - 0.5), 0, 1)
		for k in range (3): col[:, k] = np.interp (tt, [a for a, _ in keys], [v[k] for _, v in keys])
		outm = b & rad_out; inm = b & ~rad_out
		tubes = 0.5 + 0.5 * np.cos (180 * ang)          # (180 tubes: 35 mm apart at the lip)
		fade = smoothstep (0.36, 0.62, er)
		A.rgb[outm] = col[outm] * (0.88 + 0.16 * stain[outm] + 0.12 * (tubes * fade)[outm] - 0.06 * fade[outm])[:, None]
		A.mat (outm, 0.52 + 0.14 * (stain[outm] - 0.5), 1.0)
		A.dent (outm, 0.0016, tubes * fade)
		hoop = np.zeros (len (c), np.float32)
		for th0 in (0.24, 0.5, 0.76, 0.965): hoop = np.maximum (hoop, np.exp (-((t - th0) / 0.012) ** 2))
		A.dent (outm, 0.005, hoop); A.put (outm, (96, 94, 92), 0.30 * hoop)
		A.put (outm, (52, 47, 44), 0.35 * np.exp (-(np.min ([np.abs (t - h0) for h0 in (0.24, 0.5, 0.76)], 0) / 0.022) ** 2) * stain)          # (shade beside the hoops)
		lin = 0.5 * ring (0.9, 0.06, 47) + 0.5 * ring (2.2, 0.10, 48)
		A.rgb[inm] = np.array ((126, 122, 117), np.float32) * (0.90 + 0.14 * lin[inm] + 0.10 * (tubes * fade)[inm])[:, None]
		A.put (inm, (150, 138, 122), 0.30 * smoothstep (0.55, 1.0, t))
		A.mat (inm, 0.40 - 0.10 * smoothstep (0.3, 1.0, t[inm]) + 0.06 * (lin[inm] - 0.5), 0.55)
		A.dent (inm, 0.0011, tubes * fade)
		# (how little sky reaches the lining down the bell: by depth alone, the same all the way round. To black before
		# the throat's own group begins at t 0.10, where dgvb_throat goes on: its glow has faded out by then)
		A.rgb[inm] *= (smoothstep (0.125, 0.36, t[inm]) * (0.70 + 0.30 * smoothstep (0.2, 1.0, t[inm])))[:, None]
		A.smooth[inm] *= smoothstep (0.08, 0.30, t[inm]); A.metal[inm] *= smoothstep (0.10, 0.4, t[inm])
		A.rgb[b & (z > eng['throat'] - 0.01)] = (10, 10, 11)

	# ---- light use. Round the thrusters: a faint tan ring and a breath of it down the airflow
	for t in D.get ('rcs') or []:
		q = np.asarray (t['pos'], np.float32); dd = np.asarray (t['dir'], np.float32)
		near = (np.abs (p - q) < 0.95).all (1); rel = p[near] - q; al = rel @ dd; perp = np.linalg.norm (rel - al[:, None] * dd, axis=1)
		k = 0.34 * np.exp (-((np.linalg.norm (rel, axis=1) - 0.095) / 0.028) ** 2) * (0.5 + vnoise (rel, 0.03, 51))
		w = np.hypot (rel[:, 0], rel[:, 1]); aft = -rel[:, 2]
		k += 0.15 * np.exp (-(w / 0.055) ** 2) * smoothstep (0.05, 0.13, aft) * np.exp (-np.maximum (aft, 0) / 0.32) * (0.4 + 0.9 * vnoise (rel * np.array ((1, 1, .08), np.float32), 0.014, 53))
		kk = np.zeros (len (c), np.float32); kk[near] = np.clip (k, 0, 0.5)
		A.put (~foil & ~bell & hullc, (84, 78, 71), kk); A.smooth[near] -= 0.3 * kk[near]
	# behind the gaps on the white skin: thin streaks a hand long
	path = os.path.join (A.work, 'seams.npy')
	if os.path.exists (path) and white.any ():
		from scipy.spatial import cKDTree
		w = np.nonzero (white & (n[:, 2] < 0.6) & (sd < 0.2))[0]; T = cKDTree (np.ascontiguousarray (np.load (path)[:, :3]))
		sk = np.zeros (len (c), np.float32)
		w = w[(sd[w] < 0.16)]; ln = vnoise (p[w] * np.array ((1, 1, .05), np.float32), 0.016, 55)
		for dz in np.arange (0.012, 0.15, 0.012):          # (close steps: one run out of the gap, not copies of it)
			d, _ = T.query (p[w] + np.array ((0, 0, dz), np.float32), k=1, distance_upper_bound=0.05, workers=-1); sk[w] = np.maximum (sk[w], 0.20 * (1 - dz / 0.15) * np.exp (-(np.minimum (d, 0.05) / 0.010) ** 2) * smoothstep (0.45, 0.85, ln))
		A.put (white, (128, 122, 112), sk); A.smooth[white] -= 0.8 * sk[white]
	# where hands and boots go: beside the hatch, and at the doors' edges
	hz = D['hatch']; hd = np.hypot (np.maximum (np.abs (ax) - hz['w'] / 2, 0), np.maximum (np.abs (z - hz['z']) - hz['w'] / 2, 0))
	sm = np.exp (-hd / 0.16) * up * smoothstep (0.52, 0.8, 0.5 * vnoise (p, 0.09, 57) + 0.5 * vnoise (p, 0.028, 58)) * 0.16
	A.put (white, (120, 114, 106), sm); A.smooth[white] -= 1.2 * sm[white]

	# ---- stencils and the registration
	reg = D['registration']
	skin_up = white & up & ~tile
	INKc, INKl = S['ink'], S['ink_low']
	fin_ink = (236, 237, 235)                                       # (white on the black fins)
	for s in (1, -1):
		# on the fins' outer faces, read from outside
		u = (0, 0, s); q = D['regAt']          # (its own panel on the fixed fin, five times as finely textured)
		A.decal (reg, (s * 8.6, q['y0'] + 0.015, q['z0'] + 0.02 if s > 0 else q['z1'] - 0.02), u, (0, 1, 0), q['y1'] - q['y0'] - 0.03, fin_ink, (s, 0, 0), sel=finm & (ax > 7.9), depth=0.6, ts=ts / 5, w=q['z1'] - q['z0'] - 0.04)
		for o in ((s * 6.2 - 0.4, 0, -6.52), (s * 3.7 - 0.4, 0, -6.52), (s * 3.6 - 0.3, 0, -1.0)):
			A.decal ('NO STEP', o, (1, 0, 0), (0, 0, 1), 0.09, INKc, (0, 1, 0), sel=white & flat)
	A.decal (reg, (-6.9, 0, -4.95), (1, 0, 0), (0, 0, 1), 0.62, INKc, (0, 1, 0), sel=skin_up)          # on the left wing
	A.decal (reg, (6.9, 0, -4.95), (-1, 0, 0), (0, 0, 1), 0.62, INKl, (0, -1, 0), sel=tile)            # under the right wing (read from below)
	h = D['hatch']; hw = h['w'] / 2 + 0.07
	ring = skin_up & (np.abs (ax) < hw + 0.012) & (np.abs (z - h['z']) < hw + 0.012) & ((np.abs (ax - hw) < 0.012) | (np.abs (np.abs (z - h['z']) - hw) < 0.012))
	A.put (ring, S['mark'], 0.9)
	A.decal ('HATCH', (-0.27, 0, h['z'] - hw - 0.2), (1, 0, 0), (0, 0, 1), 0.11, S['mark'], (0, 1, 0), sel=skin_up)
	for t in D.get ('rcs') or []:
		q, d = t['pos'], t['dir']
		if d[1] < 0.9 or q[2] < 0: continue
		A.decal ('RCS', (q[0] - 0.12, 0, q[2] - 0.34), (1, 0, 0), (0, 0, 1), 0.085, INKc, (0, 1, 0), sel=skin_up)
	# ---- the docking tunnel: quilted white insulation
	bl = c == BLANKET
	if bl.any ():
		aq = np.arctan2 (y - float (y[bl].mean ()), x)
		q = np.maximum (cov (line_d (z, 0.11), 0.002), cov (line_d (aq * 0.42, 0.11), 0.002))
		A.put (bl, (226, 224, 216)); A.mat (bl, 0.12)
		A.rgb[bl] *= (0.96 + 0.08 * vnoise (p[bl], 0.05, 61))[:, None]
		A.put (bl, (150, 148, 142), 0.55 * q); A.dent (bl, -0.0015, q)
		A.dent (bl, 0.001, vnoise (p, 0.03, 63))
	# ---- ambient occlusion (baked for the wells and the bells' insides): modestly into the colour
	if A.ao is not None:
		A.rgb *= np.where (bell, 1.0, 0.45 + 0.55 * A.ao)[:, None]
	# ---- the livery's line, anti-aliased: a texel the line crosses is shared by its two sides
	cvg = smoothstep (-1.9 * ts, 1.9 * ts, ld)          # (over three to four texels: a one-texel ramp still shows its steps close up)
	mix = hullc & (cvg > 0.0) & (cvg < 1.0) & ~bell
	other = np.where (black[mix][:, None], np.asarray (S['skin'], np.float32)[None, :], np.asarray (S['tile'], np.float32)[None, :])
	own = np.where (black[mix], cvg[mix], 1.0 - cvg[mix])
	A.rgb[mix] = A.rgb[mix] * own[:, None] + other * (1.0 - own[:, None])
	A.smooth[mix] = A.smooth[mix] * own + np.where (black[mix], S['smooth'], 0.3) * (1.0 - own)
	A.smooth[:] = np.clip (A.smooth, 0.0, 1.0)

def main ():
	work = sys.argv[1]
	texdir = sys.argv[2] if len (sys.argv) > 2 else None
	S = LIVERY
	D = json.load (open (os.path.join (work, 'design.json')))
	for key in sys.argv[3:] or ('top', 'low'):          # (one atlas each: two runs can go side by side)
		A = Atlas (work, key, D)
		paint (A, S)
		print (key, '%d texels painted of %d' % (len (A.idx), A.shape[0] * A.shape[1]))
		# the colour, and the maps the Vulkan client reads beside it: _rghn (smoothness), _metal, _norm
		nimg, ts = A.normal_image ()
		for what, sfx, div, kind in (('rgb', '', 1, 'color'), ('smooth', '_rghn', 2, 'gray'), ('metal', '_metal', 4, 'gray'), ('norm', '_norm', 2, 'normal')):
			img = Image.fromarray (nimg if what == 'norm' else A.image (what))
			if div > 1: img = img.resize ((A.shape[1] // div, A.shape[0] // div), Image.BOX)
			png = os.path.join (work, 'dgvb_%s%s.png' % (key, sfx))
			img.save (png)
			if texdir:
				dds = os.path.join (texdir, 'DeltaGliderV', 'dgvb_%s%s.dds' % (key, sfx))
				os.makedirs (os.path.dirname (dds), exist_ok=True)
				subprocess.check_call ([sys.executable, os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py')), png, dds, kind])
				print (dds, os.path.getsize (dds))

if __name__ == '__main__': main ()
