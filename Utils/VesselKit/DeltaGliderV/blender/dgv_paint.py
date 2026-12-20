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

def paint (A):
	D = A.D
	p, n, c = A.p, A.n, A.c
	x, y, z = p[:, 0], p[:, 1], p[:, 2]
	ax = np.abs (x)
	yle = D['yle']
	edge = A.plan (z) - ax                              # distance in from the plan form's edge
	down = n[:, 1] < -0.25
	up = n[:, 1] > 0.3
	bay = D['bay']; rad = D['radiator']

	# ---- base: the white skin with its panels
	A.put (slice (None), WHITE)
	tone = 1.0 + 0.035 * (hash01 (np.floor (z / 1.2), np.floor (ax / 1.2), np.floor ((y + 5) / 1.2), 3) - 0.5) + 0.03 * (vnoise (p, 0.9, 1) - 0.5)
	A.rgb *= tone[:, None]
	white = np.isin (c, (SKIN, PANEL))
	# (faint skin panels; stronger lines where the frames and ribs stand that the ship breaks along)
	flat = n[:, 1] > 0.8
	minor = near_line (z, 1.2, 0.004) | (flat & (ax > 2.8) & near_line (ax - 0.4, 1.2, 0.004))
	A.put (white & minor, LINE, 0.35)
	major = np.zeros (len (c), bool)
	for zj in D['joints']['z']: major |= np.abs (z - zj) < 0.006
	for xj in D['joints']['x']: major |= flat & (np.abs (ax - xj) < 0.006)
	A.put (white & major, LINE, 0.85)
	A.mat (slice (None), 0.62)
	A.mat (white & (minor | major), 0.35)

	# ---- the doors' and panels' outlines on the upper skin
	seam = np.zeros (len (c), bool)
	on_bay = (z > bay['z0'] - 0.02) & (z < bay['z1'] + 0.02) & (ax < bay['hinge'] + 0.02)
	seam |= on_bay & up & ((np.abs (ax - bay['hinge']) < 0.009) | (ax < 0.009) | (np.abs (z - bay['z0']) < 0.009) | (np.abs (z - bay['z1']) < 0.009))
	on_rad = (z > rad['z0'] - 0.02) & (z < rad['z1'] + 0.02) & (ax < rad['x1'] + 0.02)
	seam |= on_rad & up & ((np.abs (ax - rad['x1']) < 0.009) | (np.abs (ax - rad['x0']) < 0.009) | (np.abs (z - rad['z0']) < 0.009) | (np.abs (z - rad['z1']) < 0.009))
	seam |= up & (np.abs (z - D['hinge']) < 0.009) & (ax > 2.6)          # the control surfaces' hinge line
	A.put (white & seam, DARK, 0.85)

	# ---- radiator panels: a white coating with its tubes on the face, gold foil behind
	r = c == RAD
	A.put (r & up, RADIATOR)
	A.put (r & up & near_line (ax, 0.085, 0.008), (206, 209, 208), 0.7)
	foil = (r & ~up) | ((c == INNER) & (ax < bay['hinge'] + 0.06) & (z > bay['z0'] - 0.1) & (z < bay['z1'] + 0.1) & (y > bay['floor'] - 0.1))
	crinkle = 0.72 + 0.42 * vnoise (p, 0.07, 5) * (0.6 + 0.4 * vnoise (p, 0.25, 6)) + 0.25 * (vnoise (p, 0.025, 7) > 0.78)
	A.put (foil, FOIL)
	A.mat (r & up, 0.45)
	A.mat (foil, 0.5 + 0.35 * vnoise (p, 0.05, 9)[foil], 0.9)
	A.rgb[foil] *= crinkle[foil][:, None]
	# (a quilt of blanket seams)
	A.put (foil & (near_line (z, 0.5, 0.006) | near_line (y + 0.13, 0.5, 0.006) | near_line (ax + 0.2, 0.5, 0.006)), (120, 84, 30), 0.6)
	# ---- the other wells: primer
	inner = (c == INNER) & ~foil
	A.put (inner, PRIMER)
	A.mat (inner, 0.25)
	A.rgb[inner] *= (0.9 + 0.2 * vnoise (p[inner], 0.3, 8))[:, None]

	# ---- the heat shield: black tiles on everything that looks down, grey carbon on the nose cap, the chine
	# and the leading edges
	hot = np.isin (c, (TPS, TPS2))
	tile = (hot & down) | (white & (n[:, 1] < -0.6) & (y < yle + 0.06))
	ti, tk = np.floor (x / 0.3 + 0.5), np.floor (z / 0.3)
	body = 1.0 + 0.5 * (hash01 (ti, tk, 11) - 0.5) + 0.2 * (vnoise (p, 0.6, 12) - 0.5)
	A.put (tile, TILE)
	A.mat (tile, 0.10 + 0.12 * hash01 (ti, tk, 15)[tile])
	A.rgb[tile] *= body[tile][:, None]
	A.put (tile & (hash01 (ti, tk, 13) > 0.975), (52, 53, 57))                      # (tiles replaced since)
	A.put (tile & (near_line (x + 0.15, 0.3, 0.0045) | near_line (z, 0.3, 0.0045)), SEAM, 0.9)
	fin = D['fin']
	zle = np.interp (y, [s[1] for s in fin[1:]], [s[2] for s in fin[1:]])
	carbon = (hot & ~down) | (hot & (z > 9.4)) | (hot & (edge < np.where (z > 3.6, 0.30, 0.34)) & (np.abs (y - yle) < 0.3))
	carbon |= white & (ax > 7.75) & (y > -0.2) & (zle - z < 0.20)                    # the fins' leading edges
	carbon |= white & (edge < 0.10) & (z < 3.6) & (z > D['tipz'] - 0.1) & (np.abs (y - yle) < 0.2)           # the top of the wing's leading edge
	A.put (carbon, RCC)
	A.mat (carbon, 0.42)
	A.rgb[carbon] *= (0.9 + 0.2 * vnoise (p[carbon], 0.2, 14))[:, None]
	frames = (c == TPS2) & ~down & (y > 0.4)                                         # the side panes' frames
	A.put (frames, DARK)
	A.mat (frames, 0.4)

	# ---- stencils and the registration
	reg = D['registration']
	skin_up = white & up
	for s in (1, -1):
		# on the fins' outer faces, read from outside
		u = (0, 0, s)
		z0 = -7.42 if s > 0 else -5.95
		A.decal (reg, (s * 8.6, 0.98, z0), u, (0, 1, 0), 0.32, INK, (s, 0, 0), sel=white & (ax > 7.9), depth=0.6)
		A.decal ('NO STEP', (s * 6.2 - 0.4, 0, -6.52), (1, 0, 0), (0, 0, 1), 0.09, INK, (0, 1, 0), sel=white & flat)
		A.decal ('NO STEP', (s * 3.7 - 0.4, 0, -6.52), (1, 0, 0), (0, 0, 1), 0.09, INK, (0, 1, 0), sel=white & flat)
		A.decal ('NO STEP', (s * 3.6 - 0.3, 0, -1.0), (1, 0, 0), (0, 0, 1), 0.09, INK, (0, 1, 0), sel=white & flat)
	A.decal (reg, (-6.9, 0, -4.95), (1, 0, 0), (0, 0, 1), 0.62, INK, (0, 1, 0), sel=skin_up)          # on the left wing
	A.decal (reg, (6.9, 0, -4.95), (-1, 0, 0), (0, 0, 1), 0.62, INK_LIGHT, (0, -1, 0), sel=tile)        # under the right wing (read from below)
	h = D['hatch']; hw = h['w'] / 2 + 0.07
	ring = skin_up & (np.abs (ax) < hw + 0.012) & (np.abs (z - h['z']) < hw + 0.012) & ((np.abs (ax - hw) < 0.012) | (np.abs (np.abs (z - h['z']) - hw) < 0.012))
	A.put (ring, RED, 0.9)
	A.decal ('HATCH', (-0.27, 0, h['z'] - hw - 0.2), (1, 0, 0), (0, 0, 1), 0.11, RED, (0, 1, 0), sel=skin_up)
	for t in D.get ('rcs') or []:
		q, d = t['pos'], t['dir']
		if d[1] < 0.9 or q[2] < 0: continue
		A.decal ('RCS', (q[0] - 0.12, 0, q[2] - 0.30), (1, 0, 0), (0, 0, 1), 0.085, INK, (0, 1, 0), sel=skin_up)

def main ():
	work = sys.argv[1]
	texdir = sys.argv[2] if len (sys.argv) > 2 else None
	D = json.load (open (os.path.join (work, 'design.json')))
	for key in ('top', 'low'):
		A = Atlas (work, key, D)
		paint (A)
		print (key, '%d texels painted of %d' % (len (A.idx), A.shape[0] * A.shape[1]))
		# the colour, and the two maps the Vulkan client reads beside it: _rghn (smoothness), _metal
		for what, sfx, div, kind in (('rgb', '', 1, 'color'), ('smooth', '_rghn', 2, 'gray'), ('metal', '_metal', 4, 'gray')):
			img = Image.fromarray (A.image (what))
			if div > 1: img = img.resize ((A.shape[1] // div, A.shape[0] // div), Image.BOX)
			png = os.path.join (work, 'dgvb_%s%s.png' % (key, sfx))
			img.save (png)
			if texdir:
				dds = os.path.join (texdir, 'DeltaGliderV', 'dgvb_%s%s.dds' % (key, sfx))
				os.makedirs (os.path.dirname (dds), exist_ok=True)
				subprocess.check_call ([sys.executable, os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py')), png, dds, kind])
				print (dds, os.path.getsize (dds))

if __name__ == '__main__': main ()
