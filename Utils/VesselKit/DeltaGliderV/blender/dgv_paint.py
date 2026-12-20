# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the DG-V's two texture atlases (outside Blender: numpy, scipy, pillow; quicktex for the DDS).

    out/assetvenv/bin/python Utils/VesselKit/DeltaGliderV/blender/dgv_paint.py <work dir> [<Textures dir>]

<work dir> holds what dgv_tex.bake wrote: atlas_<key>.npz (each texel's place on the ship, its normal and
its surface class) and design.json (dgv_build.paint_info). Written: <work dir>/dgvb_<key>.png and, with a
Textures directory, <Textures dir>/DeltaGliderV/dgvb_<key>.dds.

Everything is drawn by rules in the ship's own coordinates (x right, y up, z forward, metres):
white upper skin with panel lines, black tiles below with seams every 0.3 m, grey carbon on the nose cap,
the chine and the leading edges, gold foil in the bay and behind the radiator panels, a few stencils and
the registration. No insignia."""

import json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname (os.path.abspath (__file__))
SKIN, TPS, PANEL, TPS2, RAD, INNER = 1, 2, 3, 4, 5, 6

# colours, sRGB 0..255
WHITE = (224, 225, 222); LINE = (150, 153, 156); TILE = (19, 19, 21); SEAM = (44, 45, 48); RCC = (70, 73, 79)
DARK = (58, 60, 65); FOIL = (205, 152, 56); RADIATOR = (236, 237, 233); PRIMER = (118, 124, 116)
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

def text_bitmap (s, px=96):
	for path in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'):
		if os.path.exists (path): font = ImageFont.truetype (path, px); break
	else: font = ImageFont.load_default ()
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

	def plan (self, z):
		k = self.D['plan']
		return np.interp (-z, [-a for a, b in k], [b for a, b in k])

	def put (self, m, colour, k=1.0):
		col = np.asarray (colour, np.float32)
		if np.ndim (k) == 0: self.rgb[m] = self.rgb[m] * (1 - k) + col * k
		else: self.rgb[m] = self.rgb[m] * (1 - k[m][:, None]) + col * k[m][:, None]

	def mat (self, m, smooth, metal=0.0):
		self.smooth[m] = smooth; self.metal[m] = metal

	def decal (self, s, o, u, v, h, colour, facing, sel=None, depth=None):
		"""text s, h high, from the 3D point o along u (v: the text's up), on faces looking along `facing`"""
		bmp = text_bitmap (s)
		H, W = bmp.shape
		w = h * W / H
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
		gx[:, 1:-1] = (hm[:, 2:] - hm[:, :-2]) / (2 * ts); gy[1:-1, :] = (hm[2:, :] - hm[:-2, :]) / (2 * ts)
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


# ---- liveries: each after real craft (the user picks one; see README)
SCHEMES = {
	# the flown Shuttle orbiter: quilted off-white blankets on top, mottled black tiles below, grey carbon
	'orbiter': dict (top='quilt', skin=(226, 223, 212), line=0.45, smooth=0.30, belly='tiles', tile=(31, 31, 33),
		tilevar=0.6, faded=0.02, streaks=0.55, soot=0.5, carbon=(84, 86, 90), ink=INK, ink_low=INK_LIGHT, mark=RED),
	# SR-71 / X-15: blue-black all over, satin; small red and white markings
	'blackbird': dict (top='paint', skin=(36, 39, 48), line=0.5, linecol=(50, 53, 62), smooth=0.48, panelvar=0.07,
		belly='tiles', tile=(17, 17, 20), tilevar=0.25, faded=0.0, streaks=0.15, soot=0.3, carbon=(38, 40, 45),
		ink=(196, 198, 200), ink_low=(150, 152, 156), mark=(176, 40, 34)),
	# Dream Chaser: glossy white composite, few lines; a black belly swept up the nose; black fins and leading edges
	'chaser': dict (top='paint', skin=(238, 239, 237), line=0.25, smooth=0.78, belly='tiles', tile=(20, 20, 22),
		tilevar=0.12, faded=0.0, streaks=0.0, soot=0.1, carbon=(22, 22, 24), swept=True, blackfins=True,
		ink=INK, ink_low=INK_LIGHT, mark=RED),
	# Starship: brushed stainless on top, black hexagonal tiles on the windward side
	'stainless': dict (top='steel', skin=(204, 206, 209), line=0.0, smooth=0.62, belly='hex', tile=(20, 20, 22),
		tilevar=0.18, faded=0.02, streaks=0.15, soot=0.3, carbon=None, ink=(40, 42, 46), ink_low=(150, 152, 156), mark=RED),
	# industrial (after the Ranger of Interstellar): a patchwork of off-white and grey panels, a dark grey belly
	'ranger': dict (top='panels', skin=(214, 214, 208), line=0.9, smooth=0.38, belly='tiles', tile=(78, 80, 83),
		tilevar=0.2, faded=0.0, streaks=0.2, soot=0.35, carbon=(68, 70, 74), chineband=(72, 74, 78),
		ink=(30, 31, 34), ink_low=(200, 200, 198), mark=(222, 170, 30)),
}

def hexgrid (u, v, s):
	"""for points (u, v) [m] on a grid of hexagons s across the flats: (their cell ids, distance in from the edge)"""
	r = s / 2.0
	a1 = np.array ([s, 0.0]); a2 = np.array ([s / 2.0, s * math.sqrt (3) / 2.0])
	inv = np.linalg.inv (np.stack ([a1, a2], 1))
	f = inv @ np.stack ([u, v])
	i0, j0 = np.floor (f[0]), np.floor (f[1])
	best = np.full (len (u), 1e9, np.float32); bi = np.zeros (len (u)); bj = np.zeros (len (u))
	for di in (0, 1):
		for dj in (0, 1):
			ci, cj = i0 + di, j0 + dj
			cu, cv = ci * a1[0] + cj * a2[0], ci * a1[1] + cj * a2[1]
			d2 = (u - cu) ** 2 + (v - cv) ** 2
			m = d2 < best
			best[m], bi[m], bj[m] = d2[m], ci[m], cj[m]
	cu, cv = bi * a1[0] + bj * a2[0], bi * a1[1] + bj * a2[1]
	du, dv = u - cu, v - cv
	hd = np.zeros (len (u), np.float32)
	for ang in (0.0, 60.0, 120.0):
		t = math.radians (ang)          # (the flats face the neighbours)
		hd = np.maximum (hd, np.abs (du * math.cos (t) + dv * math.sin (t)))
	return bi, bj, r - hd

def smoothstep (a, b, x):
	t = np.clip ((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3 - 2 * t)

def paint (A, S):
	D = A.D
	p, n, c = A.p, A.n, A.c
	x, y, z = p[:, 0], p[:, 1], p[:, 2]
	ax = np.abs (x)
	yle = D['yle']
	edge = A.plan (z) - ax                              # distance in from the plan form's edge
	down = n[:, 1] < -0.25
	up = n[:, 1] > 0.3
	flat = n[:, 1] > 0.8
	bay = D['bay']; rad = D['radiator']
	white = np.isin (c, (SKIN, PANEL))
	hot = np.isin (c, (TPS, TPS2))

	# ---- the upper skin
	A.put (slice (None), S['skin'])
	A.mat (slice (None), S['smooth'])
	cell12 = (np.floor (z / 1.2), np.floor (ax / 1.2), np.floor ((y + 5) / 1.2))
	tone = 1.0 + 0.035 * (hash01 (*cell12, 3) - 0.5) + 0.03 * (vnoise (p, 0.9, 1) - 0.5)
	if S['top'] == 'paint':
		tone += S.get ('panelvar', 0.0) * (hash01 (*cell12, 21) - 0.5)
	elif S['top'] == 'quilt':
		# blankets 0.76 m square, each its own shade, stitched every 25 mm (pillowed between the stitches)
		qi, qk = np.floor (x / 0.76 + 0.5), np.floor (z / 0.76)
		tone += 0.06 * (hash01 (qi, qk, 22) - 0.5) - 0.05 * vnoise (p * np.array ([1, 1, 0.25], np.float32), 0.8, 23)
		pil = (np.sin (math.pi * x / 0.025) * np.sin (math.pi * z / 0.025)) ** 2
		A.dent (white & up, 0.0012, pil)
		qs = near_line (x + 0.38, 0.76, 0.006) | near_line (z, 0.76, 0.006)
		A.put (white & up & qs, (168, 164, 154), 0.6)
		A.dent (white & up & qs, -0.003)
		A.mat (white, 0.18)
	elif S['top'] == 'steel':
		# brushed along the ship, rings of welds; straw and blue heat tint along the tiles' edge
		brush = vnoise (p * np.array ([30, 30, 0.6], np.float32), 1.0, 24)
		tone = 0.96 + 0.06 * brush + 0.03 * (hash01 (*cell12, 25) - 0.5)
		A.mat (slice (None), 0.50 + 0.06 * brush, 0.6)
		weld = near_line (z, 1.8, 0.005)
		A.put (white & weld, (150, 146, 140), 0.7); A.dent (white & weld, 0.0008)
	elif S['top'] == 'panels':
		# a patchwork: panels 1.4 m along, 0.9 m across, in four shades; fasteners along their edges
		pi_ = np.floor (ax / 0.9)
		zo = z + 0.42 * hash01 (pi_, 26)
		hsh = hash01 (pi_, np.floor (zo / 1.4), 27)
		shades = np.array ([(214, 214, 208), (192, 194, 192), (204, 199, 187), (226, 226, 222)], np.float32)
		A.rgb[:] = shades[np.minimum ((hsh * 4).astype (int), 3)]
		gap = near_line (ax, 0.9, 0.006) | near_line (zo, 1.4, 0.006)
		A.put (white & gap, (70, 72, 76), 0.9); A.dent (white & gap, -0.002)
		rivet = (near_line (ax, 0.9, 0.03) & ~near_line (ax, 0.9, 0.02)) & near_line (z, 0.06, 0.006)
		A.put (white & up & rivet, (150, 152, 150), 0.6); A.dent (white & up & rivet, 0.0006)
	A.rgb *= tone[:, None]
	# (panel lines: faint ones, stronger where the frames and ribs stand that the ship breaks along)
	minor = near_line (z, 1.2, 0.004) | (flat & (ax > 2.8) & near_line (ax - 0.4, 1.2, 0.004))
	major = np.zeros (len (c), bool)
	for zj in D['joints']['z']: major |= np.abs (z - zj) < 0.006
	for xj in D['joints']['x']: major |= flat & (np.abs (ax - xj) < 0.006)
	lc = S.get ('linecol', LINE)
	if S['line'] > 0:
		if S['top'] != 'quilt': A.put (white & minor, lc, 0.35 * S['line']); A.dent (white & minor, -0.0008)
		A.put (white & major, lc, 0.85 * S['line']); A.dent (white & major, -0.0015)
		A.mat (white & (minor | major), 0.35 * S['smooth'] / 0.62)

	# ---- the doors' and panels' outlines on the upper skin
	seam = np.zeros (len (c), bool)
	on_bay = (z > bay['z0'] - 0.02) & (z < bay['z1'] + 0.02) & (ax < bay['hinge'] + 0.02)
	seam |= on_bay & up & ((np.abs (ax - bay['hinge']) < 0.009) | (ax < 0.009) | (np.abs (z - bay['z0']) < 0.009) | (np.abs (z - bay['z1']) < 0.009))
	on_rad = (z > rad['z0'] - 0.02) & (z < rad['z1'] + 0.02) & (ax < rad['x1'] + 0.02)
	seam |= on_rad & up & ((np.abs (ax - rad['x1']) < 0.009) | (np.abs (ax - rad['x0']) < 0.009) | (np.abs (z - rad['z0']) < 0.009) | (np.abs (z - rad['z1']) < 0.009))
	seam |= up & (np.abs (z - D['hinge']) < 0.009) & (ax > 2.6)          # the control surfaces' hinge line
	A.put (white & seam, DARK, 0.85); A.dent (white & seam, -0.004)

	# ---- radiator panels: a white coating with its tubes on the face, gold foil behind
	r = c == RAD
	A.put (r & up, RADIATOR)
	tube = near_line (ax, 0.085, 0.008)
	A.put (r & up & tube, (206, 209, 208), 0.7); A.dent (r & up, 0.0015, (1 - np.abs (((ax / 0.085 + 0.5) % 1.0) - 0.5) * 2) ** 4)
	foil = (r & ~up) | ((c == INNER) & (ax < bay['hinge'] + 0.06) & (z > bay['z0'] - 0.1) & (z < bay['z1'] + 0.1) & (y > bay['floor'] - 0.1))
	# (fine crinkles, soft: the foil catches the light in small glints, not big patches)
	crk = vnoise (p, 0.035, 5)
	crinkle = 0.90 + 0.16 * (crk - 0.5) + 0.10 * (vnoise (p, 0.012, 7) - 0.5)
	A.put (foil, FOIL)
	A.mat (r & up, 0.45)
	A.mat (foil, 0.55 + 0.3 * vnoise (p, 0.02, 9)[foil], 0.9)
	A.rgb[foil] *= crinkle[foil][:, None]
	A.dent (foil, 0.002, crk)
	qf = foil & (near_line (z, 0.5, 0.006) | near_line (y + 0.13, 0.5, 0.006) | near_line (ax + 0.2, 0.5, 0.006))
	A.put (qf, (150, 108, 44), 0.5); A.dent (qf, -0.002)
	# ---- the other wells: primer
	inner = (c == INNER) & ~foil
	A.put (inner, PRIMER)
	A.mat (inner, 0.25)
	A.rgb[inner] *= (0.9 + 0.2 * vnoise (p[inner], 0.3, 8))[:, None]

	# ---- the heat shield
	tile = (hot & down) | (white & (n[:, 1] < -0.6) & (y < yle + 0.06))
	if S.get ('swept'):
		# (black up the sides, higher toward the nose, in a smooth sweep)
		rise = 0.05 + 0.85 * smoothstep (2.0, 8.6, z) + 0.15 * smoothstep (-6.0, -8.0, z)
		tile |= (white | hot) & (n[:, 1] < 0.85) & (y < yle + rise)
	carbon_c = S['carbon'] if S['carbon'] is not None else S['tile']
	fin = D['fin']
	zle = np.interp (y, [s[1] for s in fin[1:]], [s[2] for s in fin[1:]])
	carbon = (hot & ~down) | (hot & (z > 9.4)) | (hot & (edge < np.where (z > 3.6, 0.30, 0.34)) & (np.abs (y - yle) < 0.3))
	carbon |= white & (ax > 7.75) & (y > -0.2) & (zle - z < 0.20)                    # the fins' leading edges
	carbon |= white & (edge < 0.10) & (z < 3.6) & (z > D['tipz'] - 0.1) & (np.abs (y - yle) < 0.2)
	if S.get ('blackfins'): carbon |= white & (ax > 7.75) & (y > -0.2)
	if S['belly'] == 'hex':
		# (the steel's windward side: tiles also on the nose cap and the leading edges)
		tile |= carbon
		hu = np.where (np.abs (n[:, 1]) > 0.5, x, np.sign (x) * y)
		hi_, hj, hd = hexgrid (hu, z, 0.30)
		key = (hi_, hj)
		gapm = hd < 0.0045
	else:
		ti, tk = np.floor (x / 0.3 + 0.5), np.floor (z / 0.3)
		key = (ti, tk)
		gapm = near_line (x + 0.15, 0.3, 0.0045) | near_line (z, 0.3, 0.0045)
	body = 1.0 + S['tilevar'] * (hash01 (*key, 11) - 0.5) + 0.2 * (vnoise (p, 0.6, 12) - 0.5)
	A.put (tile, S['tile'])
	A.mat (tile, 0.10 + 0.12 * hash01 (*key, 15)[tile], 0.0)
	A.rgb[tile] *= body[tile][:, None]
	if S['faded'] > 0:
		A.put (tile & (hash01 (*key, 13) > 1 - S['faded']), (46, 45, 43), 0.8)                       # (tiles replaced since)
	if S['streaks'] > 0:
		# reentry: streaks back from the leading edges and the nose, lighter and browner
		st = vnoise (p * np.array ([6, 6, 0.12], np.float32), 1.0, 16)
		k = S['streaks'] * smoothstep (0.45, 0.85, st) * (0.5 + 0.5 * smoothstep (-6, 8, z))
		A.put (tile, (92, 86, 78), k * 0.6)
	A.put (tile & gapm, tuple (min (255, int (v * 2.0 + 14)) for v in S['tile']), 0.9)
	A.dent (tile & gapm, -0.003)
	if S['carbon'] is not None:
		cc = carbon & ~tile
		A.put (cc, carbon_c)
		A.mat (cc, 0.42)
		A.rgb[cc] *= (0.9 + 0.2 * vnoise (p[cc], 0.2, 14))[:, None]
	if S['top'] == 'steel':
		# heat tint on the steel along the tiles' edge (straw, then blue)
		near = white & ~tile & (y < yle + 0.35) & ~up
		k = smoothstep (yle + 0.35, yle + 0.02, y)
		A.put (near, (182, 160, 110), 0.35 * k); A.put (near, (90, 100, 140), 0.25 * k * k)
	frames = (c == TPS2) & ~down & (y > 0.4)                                         # the side panes' frames
	A.put (frames, DARK)
	A.mat (frames, 0.4)
	if S.get ('chineband'):
		band = white & ~tile & ~up & (y > yle - 0.05) & (y < yle + 0.32)
		A.put (band, S['chineband']); A.mat (band, 0.3)
	if S['soot'] > 0:
		# soot: behind the engines and around the thrusters
		aft = smoothstep (-6.4, -8.2, z) * (vnoise (p, 0.25, 17) * 0.6 + 0.4)
		A.put (~foil & ~r, (24, 22, 21), S['soot'] * 0.55 * aft)
		for t in D.get ('rcs') or []:
			q = np.asarray (t['pos'], np.float32)
			# (a short smudge out from the nozzle along its jet)
			dd = np.asarray (t['dir'], np.float32)
			rel = p - q; al = rel @ dd; perp = np.linalg.norm (rel - al[:, None] * dd, axis=1)
			k = np.exp (-perp ** 2 / 0.003) * np.exp (-np.abs (al) / 0.12) * 0.35 * S['soot']
			A.put (~foil, (30, 28, 27), np.clip (k, 0, 0.5))

	# ---- stencils and the registration
	reg = D['registration']
	skin_up = white & up & ~tile
	INKc, INKl = S['ink'], S['ink_low']
	fin_ink = (236, 237, 235) if S.get ('blackfins') else INKc
	for s in (1, -1):
		# on the fins' outer faces, read from outside
		u = (0, 0, s)
		z0 = -7.42 if s > 0 else -5.95
		A.decal (reg, (s * 8.6, 0.98, z0), u, (0, 1, 0), 0.32, fin_ink, (s, 0, 0), sel=white & (ax > 7.9), depth=0.6)
		for o in ((s * 6.2 - 0.4, 0, -6.52), (s * 3.7 - 0.4, 0, -6.52), (s * 3.6 - 0.3, 0, -1.0)):
			A.decal ('NO STEP', o, (1, 0, 0), (0, 0, 1), 0.09, S['mark'] if S['top'] == 'paint' and S['skin'][0] < 100 else INKc, (0, 1, 0), sel=white & flat)
	A.decal (reg, (-6.9, 0, -4.95), (1, 0, 0), (0, 0, 1), 0.62, INKc, (0, 1, 0), sel=skin_up)          # on the left wing
	A.decal (reg, (6.9, 0, -4.95), (-1, 0, 0), (0, 0, 1), 0.62, INKl, (0, -1, 0), sel=tile)            # under the right wing (read from below)
	h = D['hatch']; hw = h['w'] / 2 + 0.07
	ring = skin_up & (np.abs (ax) < hw + 0.012) & (np.abs (z - h['z']) < hw + 0.012) & ((np.abs (ax - hw) < 0.012) | (np.abs (np.abs (z - h['z']) - hw) < 0.012))
	if S['mark'] == (222, 170, 30):
		# (a hazard band: yellow and black stripes)
		stripe = near_line (x + z, 0.12, 0.03)
		A.put (ring, S['mark'], 0.95); A.put (ring & stripe, (24, 24, 26), 0.95)
	else:
		A.put (ring, S['mark'], 0.9)
	A.decal ('HATCH', (-0.27, 0, h['z'] - hw - 0.2), (1, 0, 0), (0, 0, 1), 0.11, S['mark'] if S['mark'] != (222, 170, 30) else INKc, (0, 1, 0), sel=skin_up)
	for t in D.get ('rcs') or []:
		q, d = t['pos'], t['dir']
		if d[1] < 0.9 or q[2] < 0: continue
		A.decal ('RCS', (q[0] - 0.12, 0, q[2] - 0.30), (1, 0, 0), (0, 0, 1), 0.085, INKc, (0, 1, 0), sel=skin_up)

def main ():
	args = [a for a in sys.argv[1:] if not a.startswith ('--')]
	scheme = next ((a.split ('=', 1)[1] for a in sys.argv[1:] if a.startswith ('--scheme=')), 'orbiter')
	work = args[0]
	texdir = args[1] if len (args) > 1 else None
	S = SCHEMES[scheme]
	D = json.load (open (os.path.join (work, 'design.json')))
	for key in ('top', 'low'):
		A = Atlas (work, key, D)
		paint (A, S)
		print (key, scheme, '%d texels painted of %d' % (len (A.idx), A.shape[0] * A.shape[1]))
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
