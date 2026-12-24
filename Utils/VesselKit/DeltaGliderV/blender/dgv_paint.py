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
	h = np.zeros (np.shape (np.atleast_1d (k[0])), np.uint32) + np.uint32 (2166136261)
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

def grid (v, pitch, off=0.0):
	"""lines at off + k pitch: (which cell, distance to the nearest line, place in the cell from its middle)"""
	i = np.floor ((v - off) / pitch); c = v - off - (i + 0.5) * pitch
	return i, pitch / 2 - np.abs (c), c

def lines (v, at):
	"""the same for lines anywhere (ascending)"""
	at = np.asarray (at, np.float32); i = np.searchsorted (at, v)
	lo = np.where (i > 0, at[np.maximum (i - 1, 0)], -99.0); hi = np.where (i < len (at), at[np.minimum (i, len (at) - 1)], 99.0)
	return i.astype (np.float32), np.minimum (v - lo, hi - v).astype (np.float32), np.clip (v - (lo + hi) / 2, -1, 1).astype (np.float32)

def rrect_sd (a, b, w, h, r):
	"""signed distance to a rounded rectangle w x h about the origin (< 0 inside)"""
	qa = np.abs (a) - (w / 2 - r); qb = np.abs (b) - (h / 2 - r)
	return np.hypot (np.maximum (qa, 0), np.maximum (qb, 0)) + np.minimum (np.maximum (qa, qb), 0) - r

def near_line (v, pitch, half):
	"""within `half` of a multiple of the pitch"""
	return np.abs ((v / pitch + 0.5) % 1.0 - 0.5) * pitch < half

def font_at (px):
	for path in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'):
		if os.path.exists (path): return ImageFont.truetype (path, px)
	return ImageFont.load_default ()

STENCIL = ('/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Bold.ttf', '/usr/share/fonts/truetype/liberation/LiberationSansNarrow-Bold.ttf')
def stencil_font (px):
	for path in STENCIL:
		if os.path.exists (path): return ImageFont.truetype (path, px)
	return font_at (px)

def text_bitmap (s, px=320, font=None):
	font = font or font_at (px)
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
		# each texel's own size on the ship, along the picture's two axes (a chart that leans away has longer ones, a finer patch shorter)
		def ext (ax):
			q = np.linalg.norm (np.diff (pos, axis=ax), axis=2); g = (filled[:, 1:] & filled[:, :-1]) if ax else (filled[1:] & filled[:-1])
			q = np.where (g, q, np.nan); pad = [(0, 0), (0, 0)]; pad[ax] = (0, 1); a = np.pad (q, pad, constant_values=np.nan); pad[ax] = (1, 0); b = np.pad (q, pad, constant_values=np.nan)
			return np.fmin (a, b).ravel ()[self.idx]
		import warnings
		with warnings.catch_warnings ():
			warnings.simplefilter ('ignore'); lx, ly = ext (1), ext (0)
		fix = lambda q: np.clip (np.where (np.isfinite (q), q, self.ts), 0.15 * self.ts, 4 * self.ts).astype (np.float32)
		lx, ly = fix (lx), fix (ly)
		self.lx, self.ly = lx, ly; self.tl = np.sqrt (lx * ly); self.tm = np.maximum (lx, ly)          # (mean and longer side)
		self.dep = z['dep'].ravel ()[self.idx].astype (np.float32) if 'dep' in z else np.zeros (len (self.idx), np.float32)
		self.fil = z['fil'].ravel ()[self.idx] > 0 if 'fil' in z else np.zeros (len (self.idx), bool)
		self.g = z['grp'].ravel ()[self.idx]; self.names = [''] + [str (q) for q in z['names']]
		# ambient occlusion, where it was baked (1: open), smoothed over the bake's coarse grid
		self.ao = None
		if 'ao' in z:
			ao = z['ao'].astype (np.float32) / 255.0
			f = (cls > 0).astype (np.float32)
			ao = ndimage.gaussian_filter (ao * f, 2.5) / np.maximum (ndimage.gaussian_filter (f, 2.5), 1e-3)
			self.ao = ao.ravel ()[self.idx]

	def foot (self, d):
		"""how much a distance [m] changes from one texel to the next: what a line drawn by it must be wide at least, whichever
		way it runs over the picture and however the chart leans there"""
		H, W = self.shape; D = np.full (H * W, np.nan, np.float32); D[self.idx] = d; D = D.reshape (H, W); out = None
		for ax, l in ((1, self.lx), (0, self.ly)):
			q = np.abs (np.diff (D, axis=ax)); pad = [(0, 0), (0, 0)]; pad[ax] = (0, 1); a = np.pad (q, pad, constant_values=np.nan).ravel ()[self.idx]; pad[ax] = (1, 0); b = np.pad (q, pad, constant_values=np.nan).ravel ()[self.idx]
			lim = 1.08 * l; a = np.where (a < lim, a, -1); b = np.where (b < lim, b, -1); m = np.maximum (a, b)          # (a jump to the next panel's own distance does not count)
			m = np.where (m < 0, .7 * l, m); out = m * m if out is None else out + m * m
		return np.clip (np.sqrt (out), .25 * self.tl, 1.5 * self.tm)

	def girth (self):
		"""per texel: the way round the body's section at its station: the angle seen from the axis [deg: -90 keel .. 90
		crown], the length along the skin from the keel [m], and f (points): the same length for named points of the
		sections ((x, y) by station)"""
		G = np.load (os.path.join (self.work, 'girth.npz')); y0 = float (G['y0']); z0 = float (G['z'][0]); dz = float (G['z'][1] - G['z'][0])
		a = np.radians (G['a']); r = ndimage.gaussian_filter1d (G['r'], 1.0, axis=0)
		P = np.stack ([r * np.cos (a), r * np.sin (a)], -1); s = np.concatenate ([np.zeros ((len (r), 1)), np.cumsum (np.linalg.norm (np.diff (P, axis=1), axis=2), axis=1)], 1).astype (np.float32)
		ax = np.abs (self.p[:, 0]); y = self.p[:, 1]; z = self.p[:, 2]
		look = lambda zz, deg: ndimage.map_coordinates (s, [np.clip ((zz - z0) / dz, 0, len (r) - 1), np.clip (deg + 90, 0, 180)], order=1)
		ang = np.degrees (np.arctan2 (y - y0, ax)).astype (np.float32)
		return ang, look (z, ang), lambda px, py, zz=z: look (zz, np.degrees (np.arctan2 (py - y0, px))), look (z, np.full (len (z), 90.0))

	def seam (self, kind=0):
		"""per texel: the distance [m] to the nearest seam (0.2 where none is near) and a coordinate along it (kind 1: the fairings' rims)"""
		path = os.path.join (self.work, 'seams.npy')
		far = np.full (len (self.idx), 0.2, np.float32)
		if not os.path.exists (path): return far, far * 0
		from scipy.spatial import cKDTree
		pts = np.load (path)
		if pts.shape[1] > 4: pts = pts[pts[:, 4] == kind]
		if not len (pts): return far, far * 0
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

	def frame_at (self, o, n, v, reach=0.06, facing=0.6):
		"""the texels on the skin round o that face n: (their indices, across, up) in the plane of n, v up"""
		o, n, v = (np.asarray (q, np.float32) for q in (o, n, v)); n = n / np.linalg.norm (n); v = v - n * (v @ n); v = v / np.linalg.norm (v); u = np.cross (n, v)
		near = np.nonzero ((np.abs (self.p - o) < 0.6).all (1))[0]; d = self.p[near] - o
		k = (np.abs (d @ n) < reach) & (self.n[near] @ n > facing)
		return near[k], d[k] @ u, d[k] @ v

	def decal (self, s, o, u, v, h, colour, facing, sel=None, depth=None, ts=None, w=None):
		"""text s, h high, from the 3D point o along u (v: the text's up), on faces looking along `facing`"""
		bmp = text_bitmap (s)
		H, W = bmp.shape
		w = w or h * W / H
		return self.stamp (bmp, o, u, v, w, h, colour, facing, sel, depth, ts)

	def stamp (self, bmp, o, u, v, w, h, colour, facing, sel=None, depth=None, ts=None):
		"""a coverage picture (0..1, top row first) w x h from the point o along u and v"""
		H, W = bmp.shape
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
		self.ink = getattr (self, 'ink', 0) + int ((cov > 0.5).sum ())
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
		hm = ndimage.gaussian_filter (hm[iy, ix], 0.7)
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
LIVERY = dict (skin=(231, 232, 230), smooth=0.74, tile=(38, 39, 42), tilevar=0.17, soot=0.0,
	carbon=(41, 42, 44), ink=INK, ink_low=INK_LIGHT, mark=RED)

def smoothstep (a, b, x):
	t = np.clip ((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3 - 2 * t)

def line_d (v, pitch, off=0.0):
	"""distance [m] to the nearest of the lines v = off + k pitch"""
	return np.abs (((v - off) / pitch + 0.5) % 1.0 - 0.5) * pitch

def placard_picture (q, S, ppm=2600):
	"""a placard's lettering: (colours, coverage) as arrays, top row first"""
	W, H = int (q['w'] * ppm), int (q['h'] * ppm); im = Image.new ('RGB', (W, H)); cv = Image.new ('L', (W, H), 0); d = ImageDraw.Draw (im); k = ImageDraw.Draw (cv)
	st = q['style']; ink = {'red': S['mark'], 'rescue': (24, 24, 26)}.get (st, (38, 40, 45)); mm = ppm / 1000
	def box (*a, fill, r=0): d.rounded_rectangle (a, r, fill=fill); k.rounded_rectangle (a, r, fill=255)
	x0 = 6 * mm; xt = x0
	if st == 'rescue': box (0, 0, W - 1, H - 1, fill=(24, 24, 26), r=9 * mm); d.rounded_rectangle ((3 * mm, 3 * mm, W - 3 * mm, H - 3 * mm), 7 * mm, fill=(226, 172, 30))
	else: d.rectangle ((0, 0, W, H), fill=ink)
	if st in ('caution', 'trefoil'):
		e = H - 12 * mm; box (x0, 6 * mm, x0 + e, 6 * mm + e, fill=(226, 172, 30), r=4 * mm); cx, cy, R = x0 + e / 2, 6 * mm + e / 2, e * .42; blk = (24, 24, 26)
		if st == 'trefoil':
			for a in (30, 150, 270): d.pieslice ((cx - R, cy - R, cx + R, cy + R), a - 30, a + 30, fill=blk)
			d.ellipse ((cx - R * .30, cy - R * .30, cx + R * .30, cy + R * .30), fill=(226, 172, 30)); d.ellipse ((cx - R * .2, cy - R * .2, cx + R * .2, cy + R * .2), fill=blk)
		else:
			d.polygon ([(cx, cy - R), (cx + R, cy + R * .8), (cx - R, cy + R * .8)], fill=blk); d.polygon ([(cx, cy - R * .66), (cx + R * .70, cy + R * .62), (cx - R * .70, cy + R * .62)], fill=(226, 172, 30))
			d.rectangle ((cx - R * .08, cy - R * .30, cx + R * .08, cy + R * .24), fill=blk); d.rectangle ((cx - R * .08, cy + R * .34, cx + R * .08, cy + R * .50), fill=blk)
		xt = x0 + e + 8 * mm
	tot = sum (h for _, h in q['text']); gap = (q['h'] - tot * 1.0) / (len (q['text']) + 1) * ppm; y = gap
	for s, h in q['text']:
		f = stencil_font (int (h * ppm / .711))          # (h: the capitals' height)
		l, t, r, b = f.getbbox ('H'); f2 = f; w = f.getlength (s)
		xx = xt + (4 * mm if st == 'rescue' else 0)
		if xx + w > W - 8 * mm: f2 = stencil_font (int (h * ppm / .711 * (W - 8 * mm - xx) / w)); t = f2.getbbox ('H')[1]
		d.text ((xx, y - t), s, fill=ink, font=f2); k.text ((xx, y - t), s, fill=255, font=f2); y += h * ppm + gap
	if st == 'rescue': cx = W - 26 * mm; cy = 28 * mm; d.polygon ([(cx - 15 * mm, cy - 6 * mm), (cx, cy - 6 * mm), (cx, cy - 14 * mm), (cx + 15 * mm, cy), (cx, cy + 14 * mm), (cx, cy + 6 * mm), (cx - 15 * mm, cy + 6 * mm)], fill=(168, 44, 38))
	if st == 'red': k.rectangle ((0, 0, W - 1, H - 1), outline=0)
	return np.asarray (im, np.float32), np.asarray (cv, np.float32) / 255

def placards (A, D, S):
	"""the lettering on the skin (dgv_build.PLACARDS), on the fine patches cut for it"""
	for q in D.get ('placards') or []:
		o, n_, u, v = (np.asarray (q[k], np.float32) for k in 'pnuv'); w, h = q['w'], q['h']
		ii = np.nonzero ((np.abs (A.p - o) < .25).all (1) & (A.n @ n_ > .5))[0]; d = A.p[ii] - o; a, b = d @ u, d @ v; k = (np.abs (a) < w / 2) & (np.abs (b) < h / 2) & (np.abs (d @ n_) < .05); ii, a, b = ii[k], a[k], b[k]
		if not len (ii): continue
		im, cv = placard_picture (q, S); H, W = cv.shape; sg = .45 * float (np.median (A.tl[ii])) * W / w
		pm = np.dstack ([ndimage.gaussian_filter (im[..., i] * cv, sg) for i in range (3)]); cs = ndimage.gaussian_filter (cv, sg)
		at = [(.5 - b / h) * (H - 1), (a / w + .5) * (W - 1)]; cc = ndimage.map_coordinates (cs, at, order=1); col = np.stack ([ndimage.map_coordinates (pm[..., i], at, order=1) for i in range (3)], 1)
		A.rgb[ii] = A.rgb[ii] * (1 - cc[:, None]) + col; A.smooth[ii] = A.smooth[ii] * (1 - .6 * cc) + .62 * .6 * cc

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
	ld = np.where ((ax > 7.3) & (n[:, 1] > -.1) & (y > yle - .03), -1.0, ld)          # (the wing's tip and the fin's foot have their own)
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
	st = np.asarray (D['fin'], np.float32); zl = np.interp (y, st[:, 1][1:], st[:, 2][1:]); ch = np.interp (y, st[:, 1][1:], st[:, 3][1:]); u_ = np.clip ((y - st[0, 1]) / .85, 0, 1); chf = (zl - z - max (0., D.get ('finBack', .1) - .012) * (1 - u_ * u_ * (3 - 2 * u_))) / ch
	ld = np.where (finz, np.maximum (np.maximum (ld, (y + 0.2) / sy), (.075 - chf) * ch * .8), ld)          # (its leading edge: carbon from the wing's edge up)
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

	# ---- how the skin is divided: white and black tiles of 20 cm in rings round the forward body and under the ship, blankets
	# on the body behind the cabin, composite panels on the wing, the fairings and the fins, each laid along the
	# structure under it (frames, longerons, ribs, spars). Per texel: the distance to its panel's edge (a and b: across the two
	# families of lines), its place from the middle, and random numbers of its own
	ang, gs, gat, gtop = A.girth ()
	N = len (c)
	F = dict (da=np.full (N, .5, np.float32), db=np.full (N, .5, np.float32), a=np.zeros (N, np.float32), b=np.zeros (N, np.float32), ca=np.zeros (N, np.float32), cb=np.zeros (N, np.float32),
	          kind=np.zeros (N, np.uint8), h=np.full (N, .5, np.float32), h2=np.full (N, .5, np.float32), h3=np.full (N, .5, np.float32))
	TILEK, BLANK, SHEET, PLATE, CAP = 1, 2, 3, 4, 5
	def lay (m, kind, zone, a, b, ga, gb, side=True):
		"""panels on the texels m: ga = (cell, distance, place) along a, gb along b"""
		F['da'][m] = ga[1][m]; F['db'][m] = gb[1][m]; F['a'][m] = a[m]; F['b'][m] = b[m]; F['ca'][m] = ga[2][m]; F['cb'][m] = gb[2][m]; F['kind'][m] = kind
		k = (np.broadcast_to (ga[0], (N,))[m], np.broadcast_to (gb[0], (N,))[m], (x[m] > 0) * side + 2 * zone)
		F['h'][m] = hash01 (*k, 71); F['h2'][m] = hash01 (*k, 72); F['h3'][m] = hash01 (*k, 73)
	T = 0.2          # the tiles' pitch: the frames stand on multiples of it (8.8, 7.2, 3.6, -2.8, -6.0)
	slope = 1.0 / np.maximum (0.45, np.sqrt (np.clip (1.0 - n[:, 2] ** 2, 0, 1)))          # (metres along the skin for a metre of z)
	ring = grid (z, T); ring = (ring[0], ring[1] * slope, ring[2]); half = 0.5 * T * (np.abs (ring[0]) % 2)
	sec = sorted (((float (k), v) for k, v in D['sections'].items ()))
	zz = [k for k, _ in sec]
	def pt (i, zq):
		"""the section's point i at stations zq (ahead of 8.7: scaled like the nose)"""
		px, py = (np.interp (zq, zz, [v[i][j] for _, v in sec]).astype (np.float32) for j in (0, 1)); nk = zq > 8.7
		px = px * np.where (nk, A.plan (zq) / A.plan (np.float32 (8.7)), 1.0)
		return px, np.where (nk, yle + (py - yle) * (np.interp (zq, [8.7, 9.4, 10.0, 10.35], [.33, .12, -.13, -.33]) - yle) / (.33 - yle), py).astype (np.float32)
	sx, syy = pt (2, z)          # the shoulder: the cabin's upper edge, the bay's longeron
	rx, ry = pt (5, z)           # the wing's root
	g_sh, g_rt, g_ch = gat (sx, syy), gat (rx, ry), gat (np.maximum (A.plan (z), .05), np.full (N, yle, np.float32))
	pod = np.zeros (N, bool)
	if eng: pod = hullc & (er < np.interp (-z, [2.35, 2.5, 2.8, 3.1, 3.5, 4.2, 5.0], [0., .20, .37, .50, .63, .76, .80]) * eng['r'] / .8 + 0.03) & (z < eng['tip'] + 0.1) & (z > eng['throat'] - 0.2) & ~A.fil
	wr = np.maximum (g_rt - gs, 0)          # (how far below the body's flank)
	wingt = (n[:, 1] > 0.1) & (y < -0.12) & (y > yle - .02) & (z < 3.6) & (g_rt > gs) & ~pod
	fin = hullc & finz & ((y > -0.30) | (ax > 7.95))
	tail = (z < D['hinge'] - 0.012) & (ax > 2.6) & (ax < 7.52) & (np.abs (y - yle) < 0.2)          # (elevons and air brakes)
	zc = (ring[0] + .5) * T; csx, csy = pt (2, zc); c_sh = gat (csx, csy, zc); c_ch = gat (np.maximum (A.plan (zc), .05), np.full (N, yle, np.float32), zc); c_top = gat (np.full (N, 1e-4, np.float32), np.full (N, 3., np.float32), zc)
	def merged (g, hi, true_hi):
		"""tile rows from the datum up to hi (one value a ring: the last row takes in what would be a sliver under 8 cm)"""
		i, d, cc = grid (g, T); last = np.maximum (np.floor ((hi - .08) / T), 0)          # (the last row's number)
		over = i > last; i = np.minimum (i, last); up_ = np.where (i >= last, 9., (i + 1) * T - g)
		return i, np.minimum (np.minimum (np.abs (g - i * T), np.abs (up_)), np.abs (true_hi)), np.where (over, 0, cc)
	ang_sh = np.degrees (np.arctan2 (syy + .45, sx)); upper = ang > ang_sh; below = y < yle
	d_sh = np.radians (np.abs (ang - ang_sh)) * np.hypot (ax, y + .45)          # (from the shoulder's joint: a smooth curve, not the girth table's steps)
	fwd = z > 3.6
	# (everything below the chine's plane: rings, and rows from the keel out, straight on under the wing)
	yb = np.interp (z, [-6.9, -2.8, 3.0], [-.57, -.74, -.74]); xb = np.full (N, 2.38, np.float32)
	plan_g = np.where (ax < 2.38, gs, gat (xb, yb) + (ax - 2.38))
	lay (below | (c == TPS2), TILEK, 1, plan_g, z, grid (plan_g + half, T), ring)
	m = fwd & ~below & ~upper & (c != TPS2)
	lay (m, TILEK, 2, gs - g_ch, z, merged (gs - g_ch + half, c_sh - c_ch + half, d_sh), ring)
	m = fwd & ~below & upper & (c != TPS2)
	lay (m, TILEK, 3, gtop - gs, z, merged (gtop - gs + half, c_top - c_sh + half, d_sh), ring)
	if eng:          # (the fairings' undersides)
		pa = np.arctan2 (y - eng['y'], ax - eng['x']) * eng['r']
		lay (pod & black, TILEK, 4, pa, z, grid (pa + half, T), ring)
	# the body behind the cabin: blankets between the frames (every 0.8 m) and the longerons
	fr = lines (z, [-6.8, -6.0, -5.2, -4.4, -3.6, -2.8, -2.0, -1.2, -0.4, 0.4, 1.2, 2.0, 2.8, 3.6])
	back = hullc & ~fwd & ~below & ~wingt & ~pod & ~tail & ~fin & ~black
	t = (gs - g_rt) / np.maximum (g_sh - g_rt, .05); w3 = np.maximum (g_sh - g_rt, .05) / 3
	i3 = np.floor (np.clip (t * 3, 0, 2.999)); c3 = (t * 3 - i3 - .5) * w3
	lay (back & ~upper, BLANK, 5, gs, z, (i3, np.minimum (w3 / 2 - np.abs (c3), 9), c3), fr)
	doorz = lines (z, [bay['z0'] + (bay['z1'] - bay['z0']) * k / 6 for k in range (7)]); g2 = gtop - gs; dw = np.maximum (gtop - gat (np.full (N, bay['hinge'], np.float32), np.interp (z, zz, [np.interp (bay['hinge'], [q[0] for q in v], [q[1] for q in v]) for _, v in sec])), .3)
	i2 = np.floor (np.clip (g2 / dw * 2, 0, 1.999)); c2 = (g2 / dw * 2 - i2 - .5) * dw / 2
	lay (back & upper, BLANK, 6, g2, z, lines (g2, [0.62, 1.24]), fr)
	lay (back & upper & (ax < bay['hinge']) & (z > bay['z0']) & (z < bay['z1']), BLANK, 7, g2, z, (i2, dw / 4 - np.abs (c2), c2), doorz)
	# the wing: two rows of tiles along the leading edge's carbon, panels between the ribs and the spars behind them
	dn = (edge2 - band) * 0.82; along = (0.7 * ax - z) / 1.2207
	e1 = grid (dn, T); hs = 0.5 * T * (np.abs (e1[0]) % 2)
	wz = [-5.52, -4.2, -2.8, -1.6, -0.2, 1.2]
	rib = lines (ax, [2.8, 3.8, 4.8, 5.74, 6.68, 7.5]); spar = lines (z, wz)
	lay (wingt & ~black, SHEET, 8, ax, z, (rib[0], np.minimum (np.minimum (rib[1], np.abs (dn - 2 * T)), np.where (A.fil, 9, wr)), rib[2]), spar)
	rib2 = lines (ax, [2.8, 3.3, 3.8, 4.3, 4.8, 5.27, 5.74, 6.21, 6.68, 7.09, 7.5]); spar2 = lines (z, [-4.2, -3.5, -2.8, -2.2, -1.6, -.9, -.2, .5, 1.2])
	lay (wingt & ~black & (z > -4.2), BLANK, 17, ax, z, (rib2[0], np.minimum (np.minimum (rib2[1], np.abs (dn - 2 * T)), np.where (A.fil, 9, wr)), rib2[2]), spar2)
	lay (wingt & ~black & (dn < 2 * T), TILEK, 9, along, dn, grid (along + hs, T), (e1[0], e1[1], e1[2]))
	# the nacelles: barrel panels, split off the crown
	if eng:
		deg = np.degrees (np.arctan2 (y - eng['y'], ax - eng['x'])); deg = np.where (deg < -90, deg + 360, deg); dl = lines (deg, [-100., -32., 22., 82., 138., 190., 280.])          # (counted on past 180, down the inboard side)
		lay (pod & ~black, SHEET, 10, deg * eng['r'] * math.pi / 180, z, (dl[0], np.where (z > -2.66, .5, dl[1] * np.maximum (er, .1) * math.pi / 180), dl[2] * eng['r'] * math.pi / 180), lines (z, [-6.75, -6.1, -5.2, -4.2, -3.3, -2.66]))
		lay (A.fil & (z < -3.3) & (ax > eng['x']), SHEET, 11, gs, z, (np.zeros (N), np.full (N, .3, np.float32), np.zeros (N, np.float32)), lines (z, [-6.75, -6.1, -5.2, -4.2, -3.3]))
	# the control surfaces: a rib every 0.9 m, the trailing edge's member
	lay (tail & (n[:, 1] > .3), SHEET, 12, ax, z, lines (ax, [3.70, 5.72, 6.61]), lines (z, [-6.72]))
	# the fins: the leading edge's carbon in segments, then skins between the spar and the ribs
	cf = lines (chf, [.075, .34, .70]); rb = lines (y, [-.02, .30, .82, 1.32]); rl = lines (y, [.10, .56, 1.02, 1.48])
	le = chf < .075; pick = lambda p1, p2: tuple (np.where (le, u, v) for u, v in zip (p1, p2))
	lay (fin | ((ax > 7.6) & (y > .2)), SHEET, 13, y, z, (cf[0], cf[1] * ch, cf[2] * ch), pick (rl, rb))
	foot = hullc & ~black & (ax > 7.5) & (y < -.02) & (y > yle - .2) & (z < -2.9)          # (the fairing round the fin's root: one moulding, from its joint on the wing's tip up to the fin's first rib)
	lay (foot, SHEET, 16, z, y, (np.zeros (N), np.abs (ax - 7.5) * 1.02, np.zeros (N, np.float32)), (np.zeros (N), np.abs (y + .02), np.zeros (N, np.float32)))
	cap = hullc & (z > 10.1)
	lay (cap, CAP, 14, gs, z, (np.zeros (N), np.full (N, .5, np.float32), np.zeros (N, np.float32)), (np.zeros (N), np.abs (z - 10.1), np.zeros (N, np.float32)))
	aft = hullc & (n[:, 2] < -.6) & (z < -6.6) & (ax < 1.7)
	lay (aft & ~black, SHEET, 15, x, y, lines (x, [-.62, 0., .62]), lines (y, [-.2]), side=False)

	# access plates let into the skin: what is behind them is named by the placards (dgv_build.PLACARDS) or is an actuator
	psd = np.full (N, .5, np.float32); pfs = np.full (N, .5, np.float32); grille = np.zeros (N, np.float32)
	def plate (o, nn, up_, w, h, r=.03, pitch=.075, vent=0, reach=.12):
		"""a flush plate w x h; vent: a louvre of that many slats in place of the plain cover"""
		ii, a, b = A.frame_at (o, nn, up_, reach); ii_ok = np.isin (c[ii], (SKIN, PANEL)); ii, a, b = ii[ii_ok], a[ii_ok], b[ii_ok]
		if not len (ii): return
		q = rrect_sd (a, b, w, h, r); k = q < .03; ii, a, b, q = ii[k], a[k], b[k], q[k]
		psd[ii] = np.where (np.abs (q) < np.abs (psd[ii]), q, psd[ii]); j = ii[q < 0]
		F['kind'][j] = PLATE; F['da'][j] = -q[q < 0]; F['db'][j] = .5; hh = hash01 (np.int64 (abs (o[0]) * 100), np.int64 (o[2] * 100), 5); F['h'][j] = .35 + .3 * hh; F['h2'][j] = hh; F['ca'][j] = 0; F['cb'][j] = 0
		i = .015; P = []          # (fasteners: evenly along each side, a screw in every corner)
		for L_, fixed, ax_ in ((w, h / 2 - i, 0), (h, w / 2 - i, 1)):
			run = L_ - 2 * max (i, r * .75); k = max (1, round (run / pitch))
			for e in range (k + 1):
				for sg in (1, -1): P.append ((-run / 2 + run * e / k, sg * fixed) if ax_ == 0 else (sg * fixed, -run / 2 + run * e / k))
		for pa_, pb_ in P: pfs[ii] = np.minimum (pfs[ii], np.hypot (a - pa_, b - pb_))
		if vent:
			va = np.abs (a) < w / 2 - .04; p_ = (h - .07) / vent; f = ((b + (h - .07) / 2) / p_); vb = (f > 0) & (f < vent) & va
			grille[ii[vb]] = np.maximum (grille[ii[vb]], (.15 + (f[vb] % 1.0)))          # (each slat slopes up out of the gap below it)
	for s in (1, -1):
		def side (yy, zz_, reach=.6):          # a point of the body's flank at this height and station
			k = np.nonzero ((np.abs (y - yy) < .03) & (np.abs (z - zz_) < .03) & (x * s > .5) & (ax < 2.7) & (c == SKIN) & ~pod)[0]
			return (p[k].mean (0), n[k].mean (0)) if len (k) else (None, None)
		for yy, zz_, w, h, vent in ((.20, 2.06, .40, .24, 0), (.20, -1.54, .40, .24, 0), (.62, 1.60, .34, .15, 5), (.62, -.80, .34, .15, 5), (.62, -2.40, .34, .15, 5), (.95, 4.02, .0, 0, 0)):
			o, nn = side (yy, zz_)
			if o is not None and w: plate (o, nn, (0, 1, 0), w, h, .03 if not vent else .02, vent=vent)
		for xx, zz_, w, h in ((5.36, -5.76, .34, .20), (6.96, -5.76, .34, .20), (3.42, -5.76, .30, .20), (4.18, -5.76, .30, .20), (3.30, -.90, .42, .30)):          # (over the elevons' and the brakes' actuators, the main leg's trunnion)
			plate ((s * xx, -.42, zz_), (0, 1, 0), (0, 0, 1), w, h, .05)
		if eng:
			for dg, zz_, w, h, vent in ((52, -4.9, .34, .26, 0), (52, -3.72, .26, .20, 0), (52, -6.42, .40, .13, 5)):
				a_ = math.radians (dg); plate ((s * (eng['x'] + eng['r'] * math.cos (a_)), eng['y'] + eng['r'] * math.sin (a_), zz_), (s * math.cos (a_), math.sin (a_), 0), (0, 0, 1), w, h, .05 if not vent else .02, vent=vent, reach=.2)
	for q in D.get ('placards') or []:          # (the static port beside its warning: a small disc with its holes)
		if q['name'][:6] != 'static': continue
		o_, n_, u_ = (np.asarray (q[k], np.float32) for k in 'pnu'); o_ = o_ + np.float32 ((0, 0, .13)); plate (o_, n_, q['v'], .064, .064, .031, pitch=1); ii, a, b = A.frame_at (o_, n_, q['v'], .05); sp_ = np.full (len (ii), 1., np.float32)
		for i in range (6): sp_ = np.minimum (sp_, np.hypot (a - .012 * math.cos (i * math.pi / 3), b - .012 * math.sin (i * math.pi / 3)))
		pfs[ii] = np.where (np.hypot (a, b) < .032, sp_ + .0012, pfs[ii])
	k = np.nonzero ((c == SKIN) & (ax < .03) & (np.abs (z - 7.62) < .03) & (y > 0))[0]
	if len (k): plate (p[k].mean (0), n[k].mean (0), (0, 0, 1), .22, .22, .03)          # (the star tracker's door)

	for q in D.get ('placards') or []:          # (no joint between two tiles of a row starts or ends beside the lettering)
		if q['name'] in ('rcs', 'hatch'): F['da'][(np.abs (p - np.float32 (q['p'])) < (q['w'] / 2 + .03, .2, .2)).all (1) & (ring[0] == np.floor (q['p'][2] / T)) & (F['kind'] == TILEK)] = .5
	doors = np.isin (A.g, [i for i, q in enumerate (A.names) if q.startswith (('BayDoor', 'Hatch', 'GearDoor', 'HoverDoor', 'RetroCover', 'Radiator'))])
	thick = np.where (np.isin (A.g, [i for i, q in enumerate (A.names) if q.startswith (('BayDoor', 'Hatch'))]), .05, .03)
	inside = doors & (A.dep > thick - .0015)          # (the doors' inner faces: a plain liner, the skin's joints are not on it)
	F['kind'][inside] = 0; F['da'][inside] = F['db'][inside] = .5; psd[inside] = pfs[inside] = .5; grille[inside] = 0
	kind = F['kind']; F['da'], F['db'] = np.maximum (F['da'], 0), np.maximum (F['db'], 0); gd = np.minimum (F['da'], F['db'])
	# (no gap runs into a door's own: they stop a finger short; and none under the panes' frames)
	sd, su = A.seam (); sf, sfu = A.seam (1)
	clear = smoothstep (.004, .010, sd) * np.where ((psd > -.0005) & (psd < .006), 0.0, 1.0)
	clear[(c == TPS2) & (y > .4)] = 0
	for q in D.get ('placards') or []:          # (a placard has a piece of plain skin to itself)
		o_, n_, u_, v_ = (np.asarray (q[k], np.float32) for k in 'pnuv'); ii = np.nonzero ((np.abs (p - o_) < .3).all (1) & (n @ n_ > .5))[0]; d_ = p[ii] - o_
		clear[ii] *= smoothstep (.0, .008, rrect_sd (d_ @ u_, d_ @ v_, q['w'] + .02, q['h'] + .02, .01))
	tl, tm = A.tl, A.tm
	def line (d, half, w=None):
		"""a line's share of a texel, soft enough not to step"""
		w = A.foot (d) if w is None else w
		sg = np.hypot (.72 * w, .55 * half)          # (a bell, not a box: a slanted box beats against the texels like a rope)
		return np.exp (-.5 * (d / sg) ** 2) * np.minimum (1.0, (2 * half + .55 * w) / (2.5 * sg))
	gw = np.where (F['da'] < F['db'], A.foot (F['da']), A.foot (F['db'])); sw = A.foot (sd)
	hw = np.choose (kind, (.0, .0020, .0016, .0014, .0015, .0022)).astype (np.float32)
	gl = line (gd, hw, gw) * clear * (kind > 0)
	gl = np.maximum (gl, line (psd, .0014))
	fj = line (sf, .0012) * hullc * (y < .55) * smoothstep (-3.2, -3.4, z); gl = np.maximum (gl, fj * .8)
	# a rounded edge on every panel, tiles a hair out of plane with each other
	Rr = np.choose (kind, (.01, .011, .045, .008, .008, .02)).astype (np.float32); Rd = np.where (white & (kind == TILEK), .0010, np.choose (kind, (.0, .0016, .0017, .0006, .0006, .001))).astype (np.float32)
	relief = -Rd * (1.0 - np.clip (gd / Rr, 0, 1)) ** 2 * clear
	tilt = np.choose (kind, (.0, .0075, .0, .0025, .0, .0)).astype (np.float32)
	relief += tilt * ((F['h2'] - .5) * 2 * np.clip (F['ca'], -.15, .15) + (F['h3'] - .5) * 2 * np.clip (F['cb'], -.15, .15)) * clear
	relief += np.where (kind == BLANK, .0011 * (vnoise (p, .16, 81) - .5) + .0022 * (vnoise (p, .42, 82) - .5), 0) * clear
	skinp = hullc | (c == TPS2)
	A.dent (skinp & ~bell, 1.0, relief)
	# rows of flush fasteners: round the plates; along the panels' edges on the composite skins; beside the fairings' joints
	near_a = np.hypot (F['da'] - .016, line_d (F['b'], .075)); near_b = np.hypot (F['db'] - .016, line_d (F['a'], .075))
	fsd = np.where ((kind == SHEET) & (clear > .5), np.minimum (near_a, near_b), .5); fsd = np.where ((sd < .02) | (np.abs (psd) < .03), .5, fsd)
	fsd = np.minimum (fsd, np.where ((y < .55) & (z < -3.35), np.hypot (np.abs (sf) - .016, line_d (sfu, .09)), .5))
	fsd = np.minimum (fsd, pfs)
	dots = np.clip ((.0035 + .5 * tl - fsd) / tl, 0, 1) * np.minimum (1.0, .007 / tl)

	# ---- the white side: tiles glossy, blankets a shade warmer and drier, the panels a colder enamel
	base = np.asarray (S['skin'], np.float32)
	A.put (slice (None), base); A.mat (slice (None), S['smooth'])
	h1 = F['h']; tone = np.ones (N, np.float32); tint = np.ones ((N, 3), np.float32); gloss = np.full (N, S['smooth'], np.float32)
	k = kind == TILEK
	tone[k] = 1.0 + .030 * (h1[k] - .5); gloss[k] = .72 + .11 * (F['h2'][k] - .5)
	old = k & (h1 > .93); tone[old] = .957; tint[old] = (1.0, .995, .985); gloss[old] -= .10          # (tiles that have flown more often)
	new = k & (h1 < .035); tone[new] = 1.035; gloss[new] = .82
	k = kind == BLANK
	tone[k] = .960 + .032 * (h1[k] - .5); tint[k] = (1.0, .996, .986); gloss[k] = .50 + .07 * (F['h2'][k] - .5)
	k = (kind == SHEET) | (kind == 0)
	tone[k] = .985 + .032 * (h1[k] - .5); tint[k] = (.992, .998, 1.0); gloss[k] = .74 + .06 * (F['h2'][k] - .5)
	k = kind == PLATE
	tone[k] = .945 + .03 * (h1[k] - .5); tint[k] = (.985, .995, 1.0); gloss[k] = .60
	A.rgb *= (tone * (1.0 + .012 * (vnoise (p, 1.3, 1) - .5)))[:, None] * tint
	A.smooth[:] = gloss + .05 * (vnoise (p, .22, 31) - .5)
	# (rain and wiping: faint streaks along the flow, more in the gloss than in the colour)
	streak = vnoise (p * np.array ([1.0, .5, 0.05], np.float32), 0.045, 33)
	A.smooth[white] -= .07 * smoothstep (.55, .9, streak)[white]
	A.put (white, (176, 173, 166), .045 * smoothstep (.66, .95, streak))
	# (dust that settles along the edges)
	A.put (white, (150, 146, 138), .10 * np.exp (-gd / .010) * clear * (kind > 0))
	# the gaps: each stretch of them filled a little differently
	fill = hash01 (np.floor (F['a'] / .2), np.floor (F['b'] / .2), kind, 9)
	gk = gl * np.choose (kind, (.0, .27, .34, .42, .55, .7)).astype (np.float32) * (.78 + .44 * fill)
	A.put (white, (92, 92, 94), np.clip (gk, 0, 1)); A.dent (white, -.0010, gl)          # (shallow: under a very low sun steep gaps glint as bright dashes)
	A.smooth[white] -= .25 * gl[white]
	A.put (white, (190, 191, 191), .45 * dots); A.dent (white, -.00018, dots); A.smooth[white] -= .22 * dots[white]
	if grille.any ():
		v = grille > 0; A.put (v, (196, 197, 196)); A.rgb[v] *= np.clip (.12 + 1.1 * (grille[v] - .15), .10, 1.0)[:, None]; A.dent (v, .010, np.clip (grille - .15, 0, 1)); A.smooth[v] = .35

	# ---- seams: the outline of everything cut out of the skin, from the mesh
	gap = line (sd, 0.0026, sw)
	# the windscreen's rubber seal: 12 mm round the glass, on the frame's own fine texels (dgv_build.pane_ring)
	near = np.nonzero (hullc & (z > 5.5) & (z < 7.6) & (y > 0.3))[0]; dp = np.full (len (z), 9.0, np.float32)
	for a, b in D.get ('panes') or []:
		a, b = np.asarray (a, np.float32), np.asarray (b, np.float32); q = p[near] - a; e = b - a
		dp[near] = np.minimum (dp[near], np.linalg.norm (q - np.clip (q @ e / (e @ e), 0, 1)[:, None] * e, axis=1))
	gap = np.where (dp < 0.0365, 1.0, gap)
	# (the side windows' frames are black and end in a clean edge of the mesh: no line on the white beside them)
	gap[white & (ax > 0.5) & (np.abs (n[:, 0]) > 0.6) & (z > 3.78) & (z < 5.95) & (y > 0.72) & (y < 1.36)] = 0.0
	halo = np.exp (-sd / 0.012)
	seam_on = c != INNER
	A.put (white & seam_on, (140, 138, 132), 0.16 * halo)
	A.smooth[white] -= 0.10 * halo[white]
	A.dent (white & seam_on & (c == SKIN), -.0012, (1 - np.clip (sd / .008, 0, 1)) ** 2)          # (the skin's edge, rounded like the doors')
	# the control surfaces' hinge line (the wing's end); inboard on the flat wing skin only, not up the fairing's fillet
	hinge = up & (ax > 2.6) & (np.abs (y - yle) < 0.3) & ((ax > 3.0) | (n[:, 1] > 0.985))
	gap = np.maximum (gap, np.where (hinge, line (z - D['hinge'], 0.006), 0.0))
	A.put (white & seam_on, (30, 31, 34), 0.92 * gap); A.dent (seam_on, -0.004, gap)
	A.smooth[seam_on] = A.smooth[seam_on] * (1 - gap[seam_on]) + 0.2 * gap[seam_on]
	# (fasteners beside the seams: flush heads every 9 cm, 32 mm in from the gap)
	fd = np.sqrt ((sd - 0.032) ** 2 + line_d (su, 0.09) ** 2)
	fast = np.where (sd < 0.06, np.clip ((.0035 + .5 * tl - fd) / tl, 0, 1), 0.0)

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
	# the moving panels' edges: under the coat of the outer face the panel's own section, a primed edge member with a black
	# seal let into its middle
	edge_ = doors & (A.dep > .0015) & (A.dep < thick - .0015) & (sd < .06)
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
	lecarb |= black & ~finm & (ax > 7.3) & (z < tipz + .6) & (y > yle - .03) & (n[:, 1] > -.6)
	tile &= ~lecarb
	carbon = finm | lecarb | ((c == TPS2) & ~down)
	th = F['h']; tg = np.where (kind == TILEK, gl, 0)
	body = 1.0 + S['tilevar'] * (th - 0.5) + 0.07 * (vnoise (p, 0.6, 12) - 0.5)
	body *= np.where (th < 0.045, 1.26, np.where (th > 0.955, 0.80, 1.0))          # (a few weathered pale, a few new)
	body += 0.05 * np.exp (-gd / 0.007) * (kind == TILEK)          # (their rims, rubbed)
	A.put (tile, S['tile'])
	A.mat (tile, 0.40 + 0.13 * (F['h2'][tile] - .5) - 0.12 * (th[tile] < 0.045) + 0.10 * (th[tile] > .955) - .05 * smoothstep (.5, .9, streak)[tile], 0.0)
	A.rgb[tile] *= body[tile][:, None]
	# (re-entry: pale streaks running aft)
	rs = vnoise (p * np.array ([1.0, 1.0, 0.045], np.float32), 0.07, 37)
	A.put (tile & down, (98, 93, 86), 0.15 * smoothstep (0.6, 0.92, rs))
	A.put (tile, (15, 15, 16), 0.86 * tg)
	filler = (hash01 (np.floor (F['a'] / .1), np.floor (F['b'] / .1), F['da'] < F['db'], 19) > .955) & (kind == TILEK)          # (gap fillers: pale ceramic cloth, here and there along a gap)
	A.put (tile & filler, (96, 92, 85), 0.45 * tg)
	A.dent (tile, -0.0028, np.where (filler, .35, 1.0) * tg)
	A.smooth[tile] -= 0.25 * tg[tile]
	A.put (tile, (74, 75, 78), 0.7 * gap); A.put (tile, (10, 10, 11), 0.6 * cov (sd, 0.0012))
	cc = carbon & ~tile
	A.put (cc, S['carbon'])
	A.mat (cc, 0.50 + .07 * (F['h2'][cc] - .5))
	A.rgb[cc] *= (0.96 + 0.10 * (F['h'][cc] - .5) + 0.035 * (vnoise (p[cc], 0.5, 14) - .5))[:, None]
	A.smooth[cc] += 0.03 * (vnoise (p[cc], 0.35, 41) - 0.5) - .06 * smoothstep (.55, .9, streak)[cc]
	# (the carbon's segments: joints across the leading edge and the chine every 0.6 m; the fins' panels are laid above)
	lej = grid (z, 0.6, 0.3); cj = np.where (fin, gl, line (lej[1], 0.0022) * ((c != TPS2) | (y < .4)))
	A.put (cc, (14, 14, 15), 0.85 * cj); A.dent (cc, -0.0022, cj); A.smooth[cc] -= .2 * cj[cc]
	A.dent (cc & ~fin & ((c != TPS2) | (y < .4)), -.0014, (1 - np.clip (lej[1] / .010, 0, 1)) ** 2)
	lerub = cc & ~fin & (edge2 < .16)          # (where the air meets the edge: the coating a little paler and drier)
	A.put (lerub, (92, 90, 87), .20 * (1 - np.clip (edge2 / .16, 0, 1)) * (.5 + vnoise (p * np.array ([1, 1, .3], np.float32), .07, 83))); A.smooth[lerub] -= .06
	A.put (cc & fin, (76, 77, 80), .40 * dots); A.dent (cc & fin, -.0004, dots)
	capm = cc & (kind == CAP) if not np.isin (CAP, kind[tile]).any () else tile & (kind == CAP)
	A.put (capm, (52, 52, 54)); A.smooth[capm] = .50
	A.put (cc, (68, 69, 72), 0.7 * gap)
	frames = (c == TPS2) & (y > 0.4) & (z > 3.6) & (z < 7.8) & ~bell                                 # the panes' frames
	# fasteners: on the white skin and the frames
	fw = white & ~tile & ~carbon & seam_on & ((c == PANEL) | (kind != TILEK))
	# (none on the skin round a window: its fasteners are the retainer's own row)
	if frames.any ():
		from scipy.spatial import cKDTree
		cand = np.nonzero (fw & (sd < 0.07))[0]          # (frames: the low atlas; the skin round them may be in the other)
		if len (cand):
			dfr, _ = cKDTree (p[frames][::2]).query (p[cand], k=1, distance_upper_bound=0.16, workers=-1)
			fw[cand[np.isfinite (dfr)]] = False
	A.put (fw, (190, 191, 191), 0.45 * fast); A.dent (fw, -0.0002, fast); A.smooth[fw] -= 0.22 * fast[fw]
	# the windows (dgv_build.pane_strips): a dark anodised retainer standing 4 mm proud, its screws countersunk down the
	# middle, a seal of black rubber against the skin and another in the reveal down to the glass
	A.put (frames, (13, 13, 14)); A.mat (frames, 0.24)
	fa = np.full (N, 9., np.float32); fh = np.zeros (N, np.float32); fu = np.zeros (N, np.float32); fkind = np.zeros (N, np.uint8)
	fi_ = np.nonzero (frames)[0]
	for st_ in D.get ('strips') or []:
		P = np.asarray (st_['poly'], np.float32); nn = np.asarray (st_['n'], np.float32); C = P.mean (0); q = p[fi_] - C; hh = q @ nn
		nr_ = np.nonzero ((np.abs (hh) < .05) & (np.linalg.norm (q, axis=1) < np.linalg.norm (P - C, axis=1).max () + .07))[0]
		dmax = np.full (len (nr_), -9., np.float32); uu = np.zeros (len (nr_), np.float32); L0 = 0.
		for i in range (4):
			a_, b_ = P[i], P[(i + 1) % 4]; e = b_ - a_; ln = float (np.linalg.norm (e)); e = e / ln; o_ = np.cross (e, nn); o_ = o_ if o_ @ (a_ - C) > 0 else -o_
			d_ = (p[fi_[nr_]] - a_) @ o_; al = (p[fi_[nr_]] - a_) @ e; k_ = max (2, round ((ln - .05) / .085))          # (screws: evenly along each side, clear of the corners)
			uq = np.abs (((al - .025) / (ln - .05) * k_ + .5) % 1.0 - .5) * (ln - .05) / k_; better = d_ > dmax; dmax = np.where (better, d_, dmax); uu = np.where (better, uq, uu)
		sel_ = np.abs (dmax) < np.abs (fa[fi_[nr_]]) + 1e-6; jj = fi_[nr_[sel_]]; fa[jj] = dmax[sel_]; fh[jj] = hh[nr_[sel_]]; fu[jj] = uu[sel_]; fkind[jj] = 1 if st_['kind'] == 'front' else 2
	top_ = np.where (fkind == 1, .0125, .0205); mid_ = np.where (fkind == 1, .0080, .0125)
	fr_ = frames & (fkind > 0); soft_ = lambda d: np.clip (d / (1.6 * tl) + .5, 0, 1)          # (borders over a texel or two)
	A.put (fr_, (10, 10, 11)); A.mat (fr_, .30, 0)
	ret = fr_ * soft_ (fa + .0004) * soft_ (top_ + .0045 - fa) * (fh > -.0040)
	A.put (fr_, (74, 76, 80), ret); A.smooth[fr_] += (.22 * ret)[fr_]; A.metal[fr_] = (.45 * ret)[fr_]
	bev = ret * np.maximum (soft_ (.0030 - fa), soft_ (fa - top_ - .0002)); A.put (fr_, (118, 120, 124), .5 * bev)          # (its bevels, rubbed bright)
	fdot = np.hypot (fa - mid_, fu); head = np.clip ((.0052 + .5 * tl - fdot) / tl, 0, 1) * ret; sink = np.clip ((.0072 + .5 * tl - fdot) / tl, 0, 1) * ret; hexs = np.clip ((.0019 + .5 * tl - fdot) / tl, 0, 1) * ret
	A.put (frames, (24, 25, 27), .8 * sink); A.put (frames, (148, 150, 154), .85 * head); A.put (frames, (20, 20, 22), .9 * hexs)
	A.dent (frames, -.0009, sink); A.dent (frames, .0004, head); A.smooth[frames] += .08 * head[frames]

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

	if edge_.any ():
		# (the edge is five or six texels high and lies aslant on them: every band fades over a texel, else it looks like a twisted rope)
		mid = smoothstep (.17 * thick + .9 * tm, .17 * thick - .9 * tm, np.abs (A.dep - .52 * thick)); dk_ = np.isin (c, (TPS, TPS2)); eb_ = np.where (dk_[:, None], np.float32 ((58, 60, 59)), np.float32 ((134, 139, 131)))
		A.put (edge_, (134, 139, 131)); A.rgb[edge_] = eb_[edge_]; A.mat (edge_, .38, .1); A.put (edge_, (16, 16, 17), mid); A.smooth[edge_] -= .14 * mid[edge_]; A.dent (edge_, .0008, mid)
		lipm = doors & (A.dep > .0004) & (A.dep < .0052) & (sd < .02); A.put (lipm & ~dk_, S['skin']); A.put (lipm & dk_, (40, 40, 42)); A.smooth[lipm] = .5; A.metal[lipm] = 0          # (the coat runs round the edge; one texel wide, so nothing that contrasts: it would show as a dashed line)
		radm = edge_ & np.isin (A.g, [i for i, q in enumerate (A.names) if q.startswith ('Radiator')]); radm |= lipm & np.isin (A.g, [i for i, q in enumerate (A.names) if q.startswith ('Radiator')]); A.put (radm, (66, 68, 68))          # (the radiators' thin edge: one even member)

	# ---- light use. Round the thrusters: a faint tan ring and a breath of it down the airflow
	for t in D.get ('rcs') or []:
		q = np.asarray (t['pos'], np.float32); dd = np.asarray (t['dir'], np.float32)
		# (the port's mounting ring, let into the skin: a bare machined flange under the port's own bolts)
		ii = np.nonzero ((np.abs (p - q) < .2).all (1) & hullc)[0]; al_ = (p[ii] - q) @ dd; rr_ = np.linalg.norm ((p[ii] - q) - al_[:, None] * dd, axis=1); cv = smoothstep (.142 + .9 * tm[ii], .142 - .9 * tm[ii], rr_)
		ringc = np.where (black[ii][:, None], np.float32 ((62, 62, 64)), np.float32 ((217, 218, 217))) * (.95 + .10 * vnoise (p[ii], .02, 91))[:, None]
		A.rgb[ii] = A.rgb[ii] * (1 - cv[:, None]) + ringc * cv[:, None]; A.smooth[ii] = A.smooth[ii] * (1 - cv) + .52 * cv; A.metal[ii] = np.maximum (A.metal[ii], .35 * cv); A.h[ii] *= 1 - cv
		dr_ = np.full (N, 1., np.float32); dr_[ii] = rr_ - .142; gr = line (dr_, .0016, tm)[ii]          # (one width all round: by the gradient it frays on the slanted texels)
		A.rgb[ii] = A.rgb[ii] * (1 - .45 * gr[:, None]) + 70 * .45 * gr[:, None]; A.h[ii] -= .0022 * gr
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
		for o in ((s * 6.2 - 0.4, 0, -6.52), (s * 3.7 - 0.4, 0, -6.52), (s * 3.2 - 0.3, 0, .35)):
			A.decal ('NO STEP', o, (1, 0, 0), (0, 0, 1), 0.065, (92, 94, 98), (0, 1, 0), sel=white & flat)
	A.decal (reg, (-6.9, 0, -4.95), (1, 0, 0), (0, 0, 1), 0.62, INKc, (0, 1, 0), sel=skin_up)          # on the left wing
	A.decal (reg, (6.9, 0, -4.95), (-1, 0, 0), (0, 0, 1), 0.62, INKl, (0, -1, 0), sel=tile)            # under the right wing (read from below)
	h = D['hatch']; hw = h['w'] / 2 + 0.07
	rs_ = rrect_sd (x, z - h['z'], 2 * hw, 2 * hw, .21); A.put (skin_up, S['mark'], .9 * smoothstep (.008 + 1.1 * tm, .008 - 1.1 * tm, np.abs (rs_)))
	placards (A, D, S)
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
	tc = np.minimum (tm, .012); cvg = smoothstep (-2.6 * tc, 1.3 * tc, ld) ** .6          # (over three to four texels: a one-texel ramp still shows its steps close up)
	mix = hullc & (cvg > 0.0) & (cvg < 1.0) & ~bell
	other = np.where (black[mix][:, None], np.asarray (S['skin'], np.float32)[None, :], np.asarray (S['tile'], np.float32)[None, :])
	own = np.where (black[mix], cvg[mix], 1.0 - cvg[mix])
	A.rgb[mix] = A.rgb[mix] * own[:, None] + other * (1.0 - own[:, None])
	A.smooth[mix] = A.smooth[mix] * own + np.where (black[mix], S['smooth'], 0.4) * (1.0 - own)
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
		for what, sfx, div, kind in (('rgb', '', 1, 'color'), ('smooth', '_rghn', 1 if key == 'top' else 2, 'gray'), ('metal', '_metal', 4, 'gray'), ('norm', '_norm', 1, 'normal')):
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
