# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's main panel as real parts (a trial: the left section of the Main page).

    blender -b --factory-startup -P dgv_panel.py -- <work dir>

builds the scene from code, unwraps it, and writes Meshes/DeltaGliderV/dgvp.msh, Src/Vessel/DeltaGliderV/DgvPanel.h,
dgv_panel.blend and <work dir>/panel.npz, from which dgv_panel_paint.py (outside Blender) paints the textures.

Places are given as in the page's drawing (out/panel2d: pixels of 1920 x 1080, x right, y down) with a height h in
millimetres out of the panel's face towards the pilot. O () gives metres in an upright frame, in which everything is built and
unwrapped; place () sets the finished panel into the cabin (ORIGIN, V_AXIS, W_AXIS: move it there and nowhere else)."""

import math, os, sys
import bpy, bmesh
import numpy as np
from mathutils import Vector, Matrix
from mathutils.geometry import tessellate_polygon

HERE = os.path.dirname (os.path.abspath (__file__)); ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..'))
for p in (HERE, os.path.join (ROOT, 'Utils', 'BlenderMsh')):
	if p not in sys.path: sys.path.insert (0, p)
import orbiter_msh as om

S = 0.62                                 # mm a pixel
FACE = 6.42                              # the panel's face [m]
def O (x, y, h): return ((x - 960) * S * 1e-3, 1.17 - (y - 540) * S * 1e-3, FACE - h * 1e-3)          # Orbiter
# the placement in the vessel (Orbiter's frame): the page's middle, the way up along the face, the way out of it to the pilot
ORIGIN = (0.0, 0.93102, 6.17980); V_AXIS = (0.0, 0.95630, 0.29237); W_AXIS = (0.0, 0.29237, -0.95630)
def turn (d): d = np.asarray (d, float); return d[..., :1] * np.array ((1., 0., 0.)) + d[..., 1:2] * np.array (V_AXIS) - d[..., 2:3] * np.array (W_AXIS)
def place (p): return turn (np.asarray (p, float) - (0, 1.17, FACE)) + ORIGIN
CLS = {n: i + 1 for i, n in enumerate ('plate placard red key keysm collar steel chrome dark rubber grip knob wheel guard bezel lip black alu lens blank frame seal stud'.split ())}
ATLAS = 4096; TPX = 4                    # texels a pixel on the faces
DENS = {'blank': .25, 'lip': .25, 'black': .06, 'dark': .25, 'rubber': .5, 'frame': .05, 'seal': .05, 'stud': .06, 'bezel': .5}

# ---------------------------------------------------------------- shapes: a loop as a function of its inset d [mm]

def rr (x0, y0, x1, y1, r=1.0, n=4, a=0.0):
	"""a rectangle with round corners (r [mm]), turned by a degrees"""
	cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; ca, sa = math.cos (math.radians (a)), math.sin (math.radians (a))
	def f (d):
		q = max (r - d, 0.02) / S; e = d / S; out = []
		for k, (sx, sy) in enumerate (((1, 1), (-1, 1), (-1, -1), (1, -1))):
			X = (x1 - e - q) if sx > 0 else (x0 + e + q); Y = (y1 - e - q) if sy > 0 else (y0 + e + q)
			for i in range (n + 1):
				t = math.radians (90 * k + 90 * i / n); out.append ((X + q * math.cos (t), Y + q * math.sin (t)))
		return [(cx + (x - cx) * ca - (y - cy) * sa, cy + (x - cx) * sa + (y - cy) * ca) for x, y in out] if a else out
	return f
def ci (cx, cy, r, n=32, flute=None, a=0.0):
	"""a circle (r [px]); flute: (count, depth [mm])"""
	def f (d):
		out = []
		for i in range (n):
			t = math.radians (a) + 2 * math.pi * i / n; q = r - d / S
			if flute: q -= flute[1] / S * (.5 - .5 * math.cos (flute[0] * t)) ** 2
			out.append ((cx + q * math.cos (t), cy + q * math.sin (t)))
		return out
	return f
def ng (cx, cy, r, n=6, a=0.0, k=5):
	"""a nut: n flats, k points a flat (its chamfered corners are cut by the profile)"""
	def f (d):
		out = []; q = r - d / S / math.cos (math.pi / n)
		for i in range (n):
			p0, p1 = [(cx + q * math.cos (math.radians (a) + 2 * math.pi * j / n), cy + q * math.sin (math.radians (a) + 2 * math.pi * j / n)) for j in (i, i + 1)]
			out += [(p0[0] + (p1[0] - p0[0]) * j / k, p0[1] + (p1[1] - p0[1]) * j / k) for j in range (k)]
		return out
	return f
def bev (d, h, r, n=3, r2=None):
	"""a rounded edge that starts going up at inset d and ends flat at height h"""
	r2 = r2 or r
	return [(d + r * (1 - math.cos (math.pi / 2 * i / n)), h - r2 + r2 * math.sin (math.pi / 2 * i / n)) for i in range (n + 1)]
def bevin (d, h, r, n=3):
	"""the edge of a hole, from the face down: inset d is the hole's wall"""
	return [(d - r * (1 - math.sin (math.pi / 2 * i / n)), h - r * (1 - math.cos (math.pi / 2 * i / n))) for i in range (n + 1)]
def rotx (cy, h, deg):
	"""a turn about the line (y = cy, height h) along x, positive: what faces the pilot goes up"""
	c, s = math.cos (math.radians (deg)), math.sin (math.radians (deg))
	def f (p):
		u, w = -(p[1] - cy) * S, p[2] - h
		return (p[0], cy - (u * c + w * s) / S, h + w * c - u * s)
	return f
def rotz (cx, cy, deg):
	c, s = math.cos (math.radians (deg)), math.sin (math.radians (deg))
	return lambda p: (cx + (p[0] - cx) * c - (p[1] - cy) * s, cy + (p[0] - cx) * s + (p[1] - cy) * c, p[2])

# ---------------------------------------------------------------- groups

def unplace (q):
	"""a point of the vessel's frame in the page's terms (x, y [px], h [mm])"""
	d = np.asarray (q, float) - ORIGIN; return (d[0] * 1e3 / S + 960, 540 - float (d @ np.array (V_AXIS)) * 1e3 / S, float (d @ np.array (W_AXIS)) * 1e3)

class Grp:
	all = {}
	def __init__ (self, name, mat='parts'): self.name, self.mat, self.v, self.f, self.uvq = name, mat, [], [], None; Grp.all[name] = self
	def _new (self): return {}
	def _i (self, m, p):
		k = (round (p[0], 3), round (p[1], 3), round (p[2], 3))
		if k not in m: m[k] = len (self.v); self.v.append (p)
		return m[k]
	def loft (self, shape, prof, cls, cap=None, start=None, edge=(), holes=(), xf=None, closed=False, m=None):
		"""rings of `shape` at the profile's (inset, height) points, skinned; cap / start: class of the end faces;
		edge: rings (index of the lower) whose texels wear; holes: loops cut out of the end face"""
		m = self._new () if m is None else m; f0 = len (self.f); xf = xf or (lambda p: p)
		loops = [[(x, y, h) for x, y in (shape[i] if isinstance (shape, list) else shape) (d)] for i, (d, h) in enumerate (prof)]
		ix = [[self._i (m, xf (p)) for p in l] for l in loops]; n = len (ix[0])
		cl = cls if isinstance (cls, (list, tuple)) else [cls] * (len (ix) - 1)
		for k in range (len (ix) - 1):
			a, b = ix[k], ix[k + 1]
			for i in range (n):
				j = (i + 1) % n; q = []
				for t in (a[i], b[i], b[j], a[j]):
					if t not in q: q.append (t)
				if len (q) > 2: self.f.append ((q, CLS[cl[k]], int (k in edge)))
		def face (ls, c, up):
			ps = [[Vector ((x, y, 0)) for x, y, h in l] for l in ls]; flat = [p for l in ls for p in l]
			for t in tessellate_polygon (ps):
				a, b, c2 = (flat[i] for i in t); s = (b[0] - a[0]) * (c2[1] - a[1]) - (b[1] - a[1]) * (c2[0] - a[0])
				if abs (s) < 1e-9: continue
				if (s > 0) == up: t = (t[0], t[2], t[1])
				self.f.append (([self._i (m, xf (flat[i])) for i in t], CLS[c], 0))
		if cap: face ([loops[-1]] + [list (h) for h in holes], cap, True)
		if start: face ([loops[0]], start, False)
		if closed: self._out (f0)
		return m
	def _out (self, f0):
		vol = 0.0
		for q, c, e in self.f[f0:]:
			ps = [Vector (O (*self.v[i])) - Vector (O (*self.v[self.f[f0][0][0]])) for i in q]
			for k in range (1, len (ps) - 1): vol += ps[0].dot (ps[k].cross (ps[k + 1]))
		if vol > 0:          # (Orbiter's frame is left-handed: a right-handed volume in Blender is the other sign)
			self.f[f0:] = [(q[::-1], c, e) for q, c, e in self.f[f0:]]
	def bar (self, pts, x0, x1, cls, r=.6, n=2, edge=True, closed=True):
		"""an outline [(y [px], h [mm])] drawn along x from x0 to x1, its end edges rounded"""
		q = [Vector ((y * S, h)) for y, h in pts]; N = len (q)
		area = sum (q[i].x * q[(i + 1) % N].y - q[(i + 1) % N].x * q[i].y for i in range (N)); sg = 1 if area > 0 else -1
		nr = []
		for i in range (N):
			a = (q[i] - q[i - 1]).normalized (); b = (q[(i + 1) % N] - q[i]).normalized (); t = (a + b).normalized () if (a + b).length > 1e-6 else a
			nr.append (Vector ((-t.y, t.x)) * sg / max (.5, t.dot (a)))
		def ring (d, x): return [(x, (q[i] + nr[i] * d).x / S, (q[i] + nr[i] * d).y) for i in range (N)]
		pr = bev (0, 0, r, n); L = [ring (d, x0 - h / S) for d, h in pr[::-1]] + [ring (d, x1 + h / S) for d, h in pr]
		m = self._new (); f0 = len (self.f); ix = [[self._i (m, p) for p in l] for l in L]
		for k in range (len (ix) - 1):
			for i in range (N): j = (i + 1) % N; self.f.append (([ix[k][i], ix[k + 1][i], ix[k + 1][j], ix[k][j]], CLS[cls], int (edge and k != n)))
		for l, k in ((ix[0], 0), (ix[-1], 1)):
			ps = [Vector ((self.v[i][1] * S, self.v[i][2], 0)) for i in l]
			for t in tessellate_polygon ([ps]):
				a, b, c = (ps[i] for i in t); s = (b - a).cross (c - a).z
				if abs (s) < 1e-9: continue
				o = [l[i] for i in t]; self.f.append ((o if (s > 0) == (k == 0) else o[::-1], CLS[cls], 0))
		# (the skin's sense against the caps': by the volume of the skin's own cone)
		self._out_bar (f0, len (ix) - 1, N)
	def _out_bar (self, f0, rows, N):
		"""skin and caps each turned outwards from the bar's middle line"""
		ps = [Vector (O (*self.v[i])) for q, c, e in self.f[f0:] for i in q]; c0 = sum (ps, Vector ((0, 0, 0))) / len (ps)
		def turn (a, b):
			s = 0.0
			for q, c, e in self.f[a:b]:
				p = [Vector (O (*self.v[i])) - c0 for i in q]
				for k in range (1, len (p) - 1): s += p[0].dot (p[k].cross (p[k + 1]))
			if s > 0: self.f[a:b] = [(q[::-1], c, e) for q, c, e in self.f[a:b]]
		k = f0 + rows * N; turn (f0, k)
		x0 = min (p.x for p in ps)
		for i in range (k, len (self.f)):
			q, c, e = self.f[i]; p = [Vector (O (*self.v[j])) for j in q]; nx = (p[1] - p[0]).cross (p[2] - p[0]).x; left = p[0].x < c0.x
			if (nx > 0) != left: self.f[i] = (q[::-1], c, e)          # (left-handed frame: outwards is the negative cross product)
	def quad (self, x0, y0, x1, y1, h, uv=(0, 0, 1, 1), cls='lens'):
		"""a flat rectangle with texture coordinates of its own (v down)"""
		i = len (self.v); self.v += [(x0, y0, h), (x1, y0, h), (x1, y1, h), (x0, y1, h)]
		self.f.append (([i, i + 3, i + 2, i + 1], CLS[cls], 0)); self.uvq = self.uvq or {}
		for k, t in zip (range (i, i + 4), ((uv[0], uv[1]), (uv[2], uv[1]), (uv[2], uv[3]), (uv[0], uv[3]))): self.uvq[k] = t

class Plate:
	"""a plate with chamfered edges: holes are collected, then the face is made round them"""
	def __init__ (self, g, shape, cls='plate', h=0.0, depth=5.0, r=.55): self.g, self.sh, self.cls, self.h, self.depth, self.r, self.holes, self.m = g, shape, cls, h, depth, r, [], {}
	def hole (self, shape, floor=-5.0, r=.35, wall='dark', cap='black'): self.holes.append ((shape, floor, r, wall, cap))
	def make (self):
		tops = []
		for sh, fl, r, wall, cap in self.holes:
			pr = bevin (0, self.h, r, 2); tops.append ([(x, y, self.h) for x, y in sh (pr[0][0])])
			self.g.loft (sh, pr + [(0, fl)], [self.cls] * (len (pr) - 1) + [wall], cap, edge=(0, 1), m=self.m)
		pr = [(0, self.h - self.depth)] + bev (0, self.h, self.r, 2)
		self.g.loft (self.sh, pr, self.cls, self.cls, edge=(1, 2), holes=tops, m=self.m)

# ---------------------------------------------------------------- the panel

CONTROL = []          # (name, group, pivot, axis, travel, quad)
def rect (x0, y0, x1, y1, h): return [O (x0, y0, h), O (x1, y0, h), O (x0, y1, h), O (x1, y1, h)]

def build ():
	Grp.all.clear (); CONTROL.clear ()
	A, B2, C = Grp ('Panel', 'panel'), Grp ('Panel2', 'panel2'), Grp ('Panel3', 'panel3')
	PL = Plate (A, rr (3, 517, 352, 1083, 1.6)); PM = Plate (A, rr (355, 517, 781, 906, 1.6)); PA = Plate (A, rr (355, 909, 781, 1083, 1.6)); PN = Plate (A, rr (784, 517, 887, 1083, 1.6))
	PB = Plate (B2, rr (890, 517, 1917, 1083, 1.6), 'blank')
	B2.loft (rr (1, 436, 1919, 1083), [(0, -14), (0, -13.9)], 'black', 'black')

	def screw (x, y, r, a, cup=True, pl=None):
		"""a slotted screw in a countersunk cup washer"""
		if cup: C.loft (ci (x, y, r + 2.6, 36), [(0, -.2), (0, .25), (.25, .55), (1.0, .6), (1.75, 0.1)], 'steel', None, edge=(1, 2))
		R = r * S; sl = rr (x - r * .9, y - 1.15 * r / 7, x + r * .9, y + 1.15 * r / 7, .06, 1, a)
		m = {}; pr = [(0, -.6), (0, .35)] + bev (0, .75, .4, 2)[1:]
		sl0 = [(px, py, .75) for px, py in sl (0)]
		C.loft (ci (x, y, r, 36), pr, 'steel', 'steel', edge=(1, 2), holes=[sl0], m=m); C.loft (sl, [(0, .75), (0, -.35)], 'steel', 'black', m=m)
	def dzus (x, y, a): screw (x, y, 5.0, a, True)
	for x, y, r, a in ((376, 538, 9, 60), (758, 538, 9, 20), (376, 886, 9, 100), (758, 886, 9, 40)): screw (x, y, r, a)
	for i, (x, y) in enumerate (((340, 529), (12, 1066), (340, 1066), (367, 1065), (769, 1065), (796, 529), (875, 529), (796, 1065), (875, 1065))): dzus (x, y, 25 + 47 * i)

	def placard (x0, y0, x1, y1, cls='placard'): A.loft (rr (x0, y0, x1, y1, .5, 2), [(0, -.1)] + bev (0, .6, .22, 2), cls, cls, edge=(1, 2))
	def slot (pl, x0, y0, x1, y1):
		"""a lever's slot: a steel rim, rubber lips that meet in the middle"""
		pl.hole (rr (x0, y0, x1, y1, .6, 3), -11)
		C.loft (rr (x0 - 1.4, y0 - 1.4, x1 + 1.4, y1 + 1.4, 1.3, 4), [(0, -.1), (0, .75), (.25, 1.0), (1.35, 1.0), (1.6, .75), (1.6, -2.0)], 'steel', None, edge=(1, 3))
		m = (x0 + x1) / 2
		for a, b, s in ((x0, m - .7, 1), (m + .7, x1, -1)): C.loft (rr (a - .3, y0, b + .3, y1, .3, 1), [(0, -3.4)] + bev (0, -1.8, .8, 3), 'rubber', 'rubber')
	for x in (18, 86): placard (x, 540, x + 34, 729.4); placard (x, 730.6, x + 34, 806, 'red')
	placard (140, 540, 154, 806); placard (186, 540, 220, 806)
	slot (PL, 57, 541, 81, 805); slot (PL, 158, 541, 182, 805)

	def grip (name, x0, x1, yc, hgt, travel, down):
		"""a lever's head: a dished block with finger ribs, on a steel stem"""
		g = Grp (name); H = 14.0; w2 = 18.0          # (half its length [px])
		top = []
		N = 44
		for i in range (N + 1):
			t = -1 + 2 * i / N; y = yc + t * (w2 - 2.2); h = H - 2.6 * (1 - (abs (t)) ** 2.4)          # (a saddle for the finger)
			if abs (t) < .36: h += 1.0 * max (0.0, math.cos (t / .36 * 2.5 * math.pi)) ** 1.0
			top.append ((y, h))
		end = lambda sy, y0: [(yc + sy * (w2 - 2.2 + 2.2 * math.sin (math.pi / 2 * k / 4)), H - 1.6 + 1.6 * math.cos (math.pi / 2 * k / 4)) for k in range (1, 5)]
		dn = end (1, 0); up = end (-1, 0)[::-1]
		out = up + top + dn + [(yc + w2 - .4, H - 6), (yc + w2 - 3.2, H - 8.2), (yc + 7, 5.0), (yc + 5.5, 4.2), (yc - 5.5, 4.2), (yc - 7, 5.0), (yc - w2 + 3.2, H - 8.2), (yc - w2 + .4, H - 6)]
		b = 1.0 / S; g.bar (out, x0 + b, x1 - b, 'grip', 1.0, 3)
		sx = {'LeverMainL': (62, 67.5), 'LeverMainR': (70.5, 76)}.get (name, (165, 175)); g.loft (rr (sx[0], yc - 5, sx[1], yc + 5, .4, 2), [(0, -8), (0, 5)], 'steel', 'steel', closed=False)
		g.v = [(x + 8.0 * min (1, max (0, h - 2) / 6), y, h) for x, y, h in g.v]          # (set over towards the pilot, so that it stands on its slot as he sees it)
		CONTROL.append ((name, name, O ((x0 + x1) / 2, yc, 9), (0, 1, 0), travel * S * 1e-3, rect (x0, 540, x1, 806, 10)))
	grip ('LeverMainL', 43.5, 68.4, 730, 18, 168, 54); grip ('LeverMainR', 69.6, 94.5, 730, 18, 168, 54); grip ('LeverHover', 148, 192, 784, 18, 222, 0)

	def toggle (name, x, y, tilt=45.0):
		C.loft (ci (x, y, 17, 40), [(0, -.1), (0, .35), (.15, .5), (3, .5)], 'steel', None, edge=(1,))          # the lock washer
		C.loft (ng (x, y, 15.2, 6, 12), [(0, .5), (0, 2.0), (.12, 2.35), (.75, 2.6), (3.6, 2.6)], 'chrome', None, edge=(1, 2))
		pr = [(0, 2.4)]
		for k in range (3): pr += [(0, 2.75 + k * .6), (.28, 3.05 + k * .6)]          # (its thread)
		C.loft (ci (x, y, 9.2, 36), pr + [(.3, 4.7), (1.2, 4.9), (1.6, 4.2), (1.9, 2.0)], 'chrome', 'black', edge=(7,))
		g = Grp (name); piv = 2.6
		sec = [(2.0, 0), (2.05, 2.5), (2.25, 5.5), (2.6, 8), (3.1, 10.6)] + [(3.2 * math.cos (t) ** .9 if t < 1.5 else .12, 11.4 + 2.6 * math.sin (t)) for t in [math.pi / 2 * i / 7 for i in range (1, 8)]]
		g.loft ([ci (x, y, r / S, 28) for r, s in sec], [(0, piv + s) for r, s in sec], 'chrome', 'chrome', xf=rotx (y, piv, -tilt))
		g.loft ([ci (x, y, r / S, 24) for r in (3.4, 3.25, 2.5, 1.6)], [(0, piv - .6), (0, piv + .5), (0, piv + 1.3), (0, piv + 1.7)], 'chrome', None, xf=rotx (y, piv, -tilt))
		return O (x, y, piv), math.radians (2 * tilt)
	p, t = toggle ('TogRetro', 286, 634); CONTROL.append (('TogRetro', 'TogRetro', p, (1, 0, 0), t, rect (262, 606, 310, 664, 10)))

	def window (pl, x0, y0, x1, y1, floor=-1.6, w=3.2, top=1.0):
		"""a frame round a sunk window, dark behind"""
		pl.hole (rr (x0 - 1, y0 - 1, x1 + 1, y1 + 1, .8, 3), -4)
		C.loft (rr (x0 - w, y0 - w, x1 + w, y1 + w, 1.5, 5), [(0, -.1)] + bev (0, top, .45, 2) + [(w * S - .55, top), (w * S - .1, top - .5), (w * S, floor)], 'collar', 'black', edge=(1, 2, 4))
	G = Grp ('Glass', 'glass')
	window (PL, 244, 706, 328, 730); window (PL, 64, 946, 180, 978); window (PL, 64, 1000, 180, 1032)
	for q in ((244, 706, 328, 730), (64, 946, 180, 978), (64, 1000, 180, 1032)): G.quad (*q, -.5)

	def key (name, x0, y0, x1, y1, pl, collar=True, lit=True, h=4.0):
		if collar:
			C.loft (rr (x0 - 4.2, y0 - 4.2, x1 + 4.2, y1 + 4.2, 1.8, 5), [(0, -.1)] + bev (0, 1.1, .4, 2) + [(1.65, 1.1), (2.0, .7), (2.0, -4)], 'collar', None, edge=(1, 2, 4))
			pl.hole (rr (x0 - 1.5, y0 - 1.5, x1 + 1.5, y1 + 1.5, 1.2, 3), -5)
		else: pl.hole (rr (x0 - 1.1, y0 - 1.1, x1 + 1.1, y1 + 1.1, 1.0, 4), -5)
		g = Grp (name); r = 1.0 if collar else .8
		g.loft (rr (x0, y0, x1, y1, 1.3 if collar else 1.1, 5), [(0, -4), (0, .8)] + [(.35 + a, b) for a, b in bev (0, h, r, 4)], 'key' if collar else 'keysm', 'key' if collar else 'keysm', edge=(2, 3, 4))
		if name != 'x': CONTROL.append ((name, name, O ((x0 + x1) / 2, (y0 + y1) / 2, h), (0, 0, 1), .0018 if collar else .0012, rect (x0 - 1, y0 - 1, x1 + 1, y1 + 1, h)))
		if lit and collar:
			w = x1 - x0 - 16; L = Grp ('Lit' + name, 'lit'); L.quad (x0 + 8, y1 - 11.5, x1 - 8, y1 - 3.5, h + .12, (0, 0, w * 8 / 1024, 64 / 256))
	for i, n in enumerate (('KeyLevel', 'KeyHoldVS', 'KeyHoldAlt')): cx = 66 + i * 110; key (n, cx - 46, 858, cx + 46, 904, PL)
	for i, n in enumerate (('KeyKillR', 'KeyHrlvl', 'KeyProG', 'KeyRetG', 'KeyNmlP', 'KeyNmlM')): cx = 396 + i * 68.5; key (n, cx - 29.5, 976, cx + 29.5, 1022, PA)
	key ('KeyLanding', 798, 756, 873, 798, PN); key ('KeyCabin', 798, 814, 873, 856, PN)
	yy = [578 + i * 48.8 for i in range (6)]
	for s, x in (('L', 374), ('R', 762)):
		for i in range (6): key ('Mfd%s%d' % (s, i + 1), x - 15, yy[i] - 12, x + 15, yy[i] + 12, PM, False)
	for n, x in (('Pwr', 428), ('Sel', 668), ('Mnu', 710)): key ('Mfd' + n, x - 18, 880, x + 18, 902, PM, False)

	# the display: a raised frame whose inner side slopes down to the glass
	PM.hole (rr (396, 528, 738, 868, 2, 4), -5)
	C.loft (rr (391.5, 523.5, 742.5, 874.5, 3.2, 6), [(0, -.1)] + bev (0, 2.4, .9, 3) + [(4.0, 2.4), (4.5, 2.1), (6.3, -.6), (6.5, -1.7)], 'bezel', 'black', edge=(1, 2, 3))
	G.quad (402, 534, 732, 864, -.6)

	# the thumbwheel for the vertical speed: a knurled drum behind its window
	PL.hole (rr (216, 951, 320, 977, .8, 3), -13, r=.5)
	C.loft (rr (212.5, 947.5, 323.5, 980.5, 1.6, 5), [(0, -.1)] + bev (0, .9, .35, 2) + [(1.8, .9), (2.15, .5), (2.15, -3)], 'collar', None, edge=(1, 2, 4))
	g = Grp ('WheelVS'); R = 40.0; T = 68; hc = -34.0; cy = 964; k = 6
	def ring (d, y):
		out = []
		for i in range (T * k):
			t = 2 * math.pi * (i + .5) / (T * k); f = (i % k + .5) / k; q = R - d - (1.15 if f < .34 else 0.0)          # (a square tooth, its corners softened by the normals)
			out.append ((268 + q * math.sin (t) / S, y, hc + q * math.cos (t)))
		return out
	hw = 11.6; L = [ring (d, y) for d, y in ((1.4, cy - hw), (.35, cy - hw + 1.0), (0, cy - hw + 2.4), (0, cy + hw - 2.4), (.35, cy + hw - 1.0), (1.4, cy + hw))]
	m = {}; ix = [[g._i (m, p) for p in l] for l in L]
	for a in range (5):
		for i in range (T * k): j = (i + 1) % (T * k); g.f.append (([ix[a][i], ix[a][j], ix[a + 1][j], ix[a + 1][i]][::-1], CLS['wheel'], int (a != 2 or i % k in (1, 5))))
	CONTROL.append (('WheelVS', 'WheelVS', O (268, cy, hc), (0, 1, 0), 2 * math.pi, rect (214, 949, 322, 979, 4)))

	# bay doors: a toggle under a red cover
	x, y = 835.5, 646
	p, t = toggle ('TogBay', x, y); CONTROL.append (('TogBay', 'TogBay', p, (1, 0, 0), t, rect (x - 20, 612, x + 20, 682, 10)))
	C.loft (rr (x - 26, y - 38, x + 26, y + 35, 1.6, 5), [(0, -.1)] + bev (0, .95, .35, 2) + [(3.2, .95), (3.5, .6), (3.5, -.1)], 'collar', None, edge=(1, 2, 4))
	hy, hh = y - 33, 4.2
	for a, b in ((x - 23, x - 15), (x + 15, x + 23)):
		pts = [(hy + 4.6 * math.cos (q) if q <= math.pi else 0, 0) for q in ()]
		o = [(hy + 5.2 * math.cos (math.pi * i / 10) * 1.0, hh + 5.2 * S * math.sin (math.pi * i / 10)) for i in range (11)] + [(hy - 5.2, .4), (hy + 5.2, .4)]; C.bar (o, a, b, 'steel', .3, 2)
	g = Grp ('GuardBay')
	o = [(hy + 5.0 * math.cos (2 * math.pi * i / 20), hh + 5.0 * S * math.sin (2 * math.pi * i / 20)) for i in range (20)]; g.bar (o, x - 14, x + 14, 'guard', .3, 2)
	C.bar ([(hy + 2 * math.cos (2 * math.pi * i / 12), hh + 2 * S * math.sin (2 * math.pi * i / 12)) for i in range (12)], x - 24.2, x + 24.2, 'steel', .2, 1)
	y0, y1 = hy + 1, y + 31; sh = rr (x - 19.5, y0, x + 19.5, y1, 2.4, 5)
	g.loft (sh, [(1.6, 19.4), (1.3, 18.6), (1.3, 1.6), (0, 1.6)] + [(.7 * (b - 2.2) / 18, b) for b in (2.2, 19.3)] + [(.7 + a, b) for a, b in bev (0, 21.0, 1.7, 4)], 'guard', 'guard', 'guard', edge=(5, 6, 7), closed=True)
	for i in range (4): yy0 = y + 6 + i * 5.2; g.bar ([(yy0 + 1.4 * math.cos (math.pi * j / 6), 20.9 + .75 * math.sin (math.pi * j / 6)) for j in range (7)] + [(yy0 - 1.4, 20.6), (yy0 + 1.4, 20.6)], x - 11.5, x + 11.5, 'guard', .3, 2)
	g.bar ([(y1 - 4, 17.0), (y1 - 3, 19.6), (y1 + 1.5, 21.2), (y1 + 5.2, 21.6), (y1 + 5.8, 20.6), (y1 + 4.6, 19.8), (y1 + 1.0, 18.4), (y1 - 1, 15.5)], x - 13, x + 13, 'guard', .5, 2)          # (the lip for a fingertip)
	CONTROL.append (('GuardBay', 'GuardBay', O (x, hy, hh), (1, 0, 0), 1.85, rect (x - 21, y0 - 3, x + 21, y1 + 7, 18)))

	# the panel light's knob
	x, y = 835.5, 972
	C.loft (ci (x, y, 28, 56), [(0, -.1), (0, .4), (.2, .6), (4, .6)], 'steel', None, edge=(1,))
	g = Grp ('KnobPanel'); fl = (16, .75); N = 128
	g.loft ([ci (x, y, 26, N)] * 4 + [ci (x, y, 21.5, N, fl)] * 7 + [ci (x, y, 21.5, N)] * 4,
		[(0, .8), (0, 1.9), (.35, 2.4), (1.2, 2.7), (0, 3.4), (.12, 6), (.25, 8.4), (.5, 9.1), (.95, 9.6), (1.45, 9.85), (1.95, 9.95), (5.2, 9.95), (5.4, 9.45), (5.65, 9.45), (5.9, 9.75)],
		['knob'] * 11 + ['dark'] * 2 + ['alu'], 'alu', edge=(1, 2, 7, 8))
	CONTROL.append (('KnobPanel', 'KnobPanel', O (x, y, 0), (0, 0, -1), math.radians (270), rect (x - 28, y - 28, x + 28, y + 28, 8)))

	for p in (PL, PM, PA, PN, PB): p.make ()
	# the glare shield's lip above
	pr = [(516.5, -13), (515.5, -1), (514.2, 6), (511.5, 13), (506, 19.5), (497, 23.8), (485, 26), (470, 27), (455, 26.6), (442, 24.8), (432, 21), (425, 15), (421, 7), (420, -13)]
	pr = [(516.5 - (516.5 - y) * .885, h) for y, h in pr]; fine = []          # (nothing above the page's 426, as the pilot sees it)
	for i in range (len (pr)):          # (rounded by a spline through the points)
		if i >= len (pr) - 1: fine.append (pr[i]); break
		a, b, c, d = pr[max (0, i - 1)], pr[i], pr[i + 1], pr[min (len (pr) - 1, i + 2)]
		for j in range (3):
			t = j / 3; fine.append (tuple (.5 * (2 * b[q] + (c[q] - a[q]) * t + (2 * a[q] - 5 * b[q] + 4 * c[q] - d[q]) * t * t + (3 * b[q] - a[q] - 3 * c[q] + d[q]) * t ** 3) for q in (0, 1)))
	LIP[:] = fine; B2.bar (fine, 0, 1920, 'lip', .5, 1, False)

	# legends, displays
	for n, u in (('WinRetroOpen', (0, 80)), ('WinRetroClosed', (430, 80))): Grp (n, 'legend').quad (246, 708, 326, 728, -1.2 if 'O' == n[8] else -1.25, (u[0] / 1024, u[1] / 256, (u[0] + 400) / 1024, (u[1] + 100) / 256))
	g = Grp ('MfdLabels', 'dyn_labels')
	for c, x in enumerate ((374, 762)):
		for i in range (6): g.quad (x - 11.6, yy_ (i) - 7.5, x + 11.6, yy_ (i) + 7.5, 4.2, (c * .125, i * 83 / 512, (c + 1) * .125, (i + 1) * 83 / 512))
	Grp ('MfdDisplay', 'mfd').quad (402, 534, 732, 864, -1.6)
	Grp ('ReadVS', 'dyn_vs').quad (65, 947, 179, 977, -1.3, (.5, 0, 1, 135 / 512)); Grp ('ReadAlt', 'dyn_alt').quad (65, 1001, 179, 1031, -1.3, (.5, 135 / 512, 1, 270 / 512))
	# the plates' lettering again, just proud of them: the vessel draws it over them as a back light
	g = Grp ('Backlight', 'back'); BACK.clear (); u = v = row = 0
	for x0, y0, x1, y1, h in sorted (LETTERED, key=lambda q: q[1] - q[3]):
		w, t = round ((x1 - x0) * TPX), round ((y1 - y0) * TPX)
		if u + w + 4 > BW: u, v, row = 0, v + row, 0
		row = max (row, t + 4); g.quad (x0, y0, x1, y1, h + .05, ((u + 2) / BW, (v + 2) / BH, (u + 2 + w) / BW, (v + 2 + t) / BH)); BACK.append ((x0, y0, x1, y1, u + 2, v + 2)); u += w + 4
	if v + row > BH: raise ValueError ('the back light\'s texture is full')
def yy_ (i): return 578 + i * 48.8
BW, BH = 2048, 1024; BACK = []
LETTERED = [(250, 555, 322, 606, 0), (250, 664, 322, 682, 0), (14, 826, 338, 846, 0), (60, 910, 182, 942, 0), (20, 952, 56, 970, 0), (186, 954, 212, 972, 0), (228, 928, 310, 946, 0), (20, 1006, 56, 1024, 0), (186, 1008, 206, 1026, 0),
	(370, 924, 764, 946, 0), (802, 534, 869, 600, 0), (802, 690, 869, 706, 0), (790, 724, 881, 742, 0), (800, 893, 871, 910, 0), (788, 926, 883, 1020, 0), *((x, yy_ (i) - 3, x + 5.25, yy_ (i) + 3, 2.4) for x in (392.75, 736) for i in range (6))]

# ---------------------------------------------------------------- the cabin round the panel

LINER = .036                             # the lining's distance inside the skin [m]
TILE = .24                               # the lining cloth's texture, one repeat [m]
LIP = []
def surround ():
	"""the cabin's inside as the pilot sees it: the hull's own skin (dgvb.msh) moved inwards, open where its panes are, with a
	framed and sealed reveal at each; the deck between the glare shield and the windscreen, and what closes the sides"""
	from mathutils.bvhtree import BVHTree
	h = {g.label: g for g in om.read_msh (os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'dgvb.msh')).groups}
	def weld (g):
		k = {}; ids = [k.setdefault (tuple (round (c, 3) for c in v[:3]), len (k)) for v in g.vtx]; P = np.array (list (k)); return P, [t for t in ([ids[i] for i in t] for t in g.tri) if len (set (t)) == 3]
	P, T = weld (h['Hull']); bm = bmesh.new (); vs = {}
	for t in T:
		c = P[t]
		if c[:, 2].max () < 3.6 or c[:, 2].min () > 7.7 or c[:, 1].max () < .2: continue
		for i in t:
			if i not in vs: vs[i] = bm.verts.new (P[i])
		bm.faces.new ([vs[i] for i in t])
	Z0, Z1, Y0 = 3.90, 7.42, .36
	for co, no in (((0, 0, Z0), (0, 0, -1)), ((0, 0, Z1), (0, 0, 1)), ((0, Y0, 0), (0, -1, 0))): bmesh.ops.bisect_plane (bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=co, plane_no=no, clear_outer=True)
	# the panes, one by one: outline, middle, inward direction
	GP, GT = weld (h['Glass']); par = list (range (len (GP)))
	def root (i):
		while par[i] != i: i = par[i]
		return i
	for t in GT: par[root (t[0])] = root (t[1]); par[root (t[1])] = root (t[2])
	panes = []
	for r in sorted ({root (t[0]) for t in GT}):
		e = {(t[a], t[(a + 1) % 3]) for t in GT if root (t[0]) == r for a in range (3)}
		nx = {a: b for a, b in e if (b, a) not in e}; s = min (nx); loop = [s]
		while nx[loop[-1]] != s: loop.append (nx[loop[-1]])
		L = GP[loop]; c = L.mean (0); n = sum (np.cross (L[i] - c, L[(i + 1) % len (L)] - c) for i in range (len (L))); n /= np.linalg.norm (n)
		if n @ (np.array ((0, .8, min (5.6, c[2]))) - c) < 0: n = -n
		panes.append ((L, c, n))
	# the lining: holes that are no panes shut, every vertex moved in, the panes' edges drawn back under the frames
	def foot (L, p):          # the nearest point of the outline
		a, b = L, np.roll (L, -1, 0) - L; t = np.clip (((p - a) * b).sum (1) / (b * b).sum (1), 0, 1); q = a + b * t[:, None]; return q[np.linalg.norm (q - p, axis=1).argmin ()]
	def rim (v):
		if not v.is_boundary: return None
		d = [np.linalg.norm (foot (L, np.array (v.co)) - v.co) for L, c, n in panes]; k = int (np.argmin (d)); return k if d[k] < .22 else None          # (the side panes' frames are parts of their own in the hull)
	rims = {v: rim (v) for v in bm.verts}; bm.verts.index_update ()
	cut = lambda v: v.co.z < Z0 + 1e-3 or v.co.z > Z1 - 1e-3 or v.co.y < Y0 + 1e-3
	hole = [e for e in bm.edges if e.is_boundary and all (rims[v] is None for v in e.verts) and not all (cut (v) for v in e.verts)]
	bmesh.ops.holes_fill (bm, edges=hole, sides=0); bmesh.ops.triangulate (bm, faces=[f for f in bm.faces if len (f.verts) > 3]); bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:]); bm.normal_update ()
	mid = Vector ((0, .8, 5.5)); sg = 1 if sum (f.normal.dot (mid - f.calc_center_median ()) * f.calc_area () for f in bm.faces) > 0 else -1
	new = {}
	for v in bm.verts:
		q = v.co + v.normal * sg * LINER; k = rims.get (v)
		if k is not None: L, c, pn = panes[k]; p = np.array (v.co); f = foot (L, p); d = p - f; d -= pn * (d @ pn); r = p - c; r -= pn * (r @ pn); d = d if np.linalg.norm (d) > .02 else r; q = Vector (f + pn * LINER + d / np.linalg.norm (d) * .05)
		new[v] = q
	for v, q in new.items (): v.co = q
	g = Grp ('Surround', 'lining'); g.tile = TILE; m = {}
	def face (g, m, ps, cls, to):          # (seen from `to`: in the vessel's left-handed frame the cross product then points away)
		ps = [np.array (p, float) for p in ps]; n = np.cross (ps[1] - ps[0], ps[2] - ps[0]); ps = ps if n @ np.array (to) < 0 else ps[::-1]
		q = [g._i (m, unplace (p)) for p in ps]
		if len (set (q)) == len (q): g.f.append ((q, CLS[cls], 0))
	for f in bm.faces: face (g, m, [v.co[:] for v in f.verts], 'lip', (f.normal * sg)[:])
	bm.normal_update (); bvh = BVHTree.FromBMesh (bm)
	def wall (p, s):          # where a line from p to the side meets the lining
		r = bvh.ray_cast (Vector ((s * abs (p[0]), p[1], p[2])), Vector ((s, 0, 0))); return (r[0].x if r[0] is not None else s * 1.2) + s * .03
	at = lambda x, y, hh: np.array (ORIGIN) + np.array ((1., 0, 0)) * (x - 960) * S * 1e-3 + np.array (V_AXIS) * (540 - y) * S * 1e-3 + np.array (W_AXIS) * hh * 1e-3
	def sheet (rows, to):          # rows: points on the right half (the inner end); mirrored, run out to the wall
		for s in (1, -1):
			for a, b in zip (rows, rows[1:]):
				q = [np.array ((s * a[0], a[1], a[2])), np.array ((s * b[0], b[1], b[2]))]; w = [np.array ((wall (p, s), p[1], p[2])) for p in q]; face (g, {}, [q[0], w[0], w[1], q[1]], 'lip', to)
	sheet ([at (1905, y, -7) for y in np.linspace (512, 1083, 7)], W_AXIS)          # beside the panel
	low = at (960, 1083, -1.5); sheet ([low, (0, Y0, low[2] - .03)], W_AXIS)          # under it, to the floor
	sheet ([at (960, 446, 4)] + [(0, y, z) for y, z in ((.955, 6.34), (.915, 6.62), (.865, 6.92), (.80, 7.2), (.70, 7.41))], (0, 1, 0))          # the deck
	sheet ([(0, Y0 + .002, z) for z in np.linspace (Z0, 6.6, 6)], (0, 1, 0)); sheet ([(0, y, Z0 + .002) for y in (Y0, .7, 1.0, 1.25, 1.45, 1.6)], (0, 0, 1))          # the floor, the bulkhead behind
	# frames
	F = Grp ('SurroundFrame', 'panel3')
	PR = [(-.010, .002, 'seal'), (-.0105, .007, 'seal'), (-.006, .012, 'seal'), (.002, .013, 'seal'), (.034, .040, 'frame'), (.036, .046, 'frame'), (.039, .049, 'frame'), (.066, .049, 'frame'), (.070, .047, 'frame'), (.071, .030, 'frame')]
	for L, c, n in panes:
		N = len (L); keep = [i for i in range (N) if np.linalg.norm (np.cross (L[i] - L[i - 1], L[(i + 1) % N] - L[i])) > .03 * np.linalg.norm (L[i] - L[i - 1]) * np.linalg.norm (L[(i + 1) % N] - L[i])]
		q = L[keep]; N = len (q); R = []
		for i in range (N):          # its corners rounded, 3 cm
			a, b = q[i - 1] - q[i], q[(i + 1) % N] - q[i]; la, lb = np.linalg.norm (a), np.linalg.norm (b); r = min (.03, la * .4, lb * .4); p0, p1 = q[i] + a / la * r, q[i] + b / lb * r
			R += [(1 - t) ** 2 * p0 + 2 * t * (1 - t) * q[i] + t * t * p1 for t in np.linspace (0, 1, 6)]
		R = np.array (R); N = len (R); M = []
		for i in range (N):
			a, b = R[i] - R[i - 1], R[(i + 1) % N] - R[i]; t = a / np.linalg.norm (a) + b / np.linalg.norm (b); mm = np.cross (t, n); mm /= np.linalg.norm (mm); M.append (mm if mm @ (R[i] - c) > 0 else -mm)
		M = np.array (M); rings = [R + M * o + n * d for o, d, k in PR]; mm = {}
		for k in range (len (PR) - 1):
			(o0, d0, _), (o1, d1, cl) = PR[k], PR[k + 1]
			for i in range (N): j = (i + 1) % N; face (F, mm, [rings[k][i], rings[k + 1][i], rings[k + 1][j], rings[k][j]], cl, -M[i] * (d1 - d0) + n * (o1 - o0))
		# its screws, 9 cm apart
		C = R + M * .0535 + n * .049; ln = np.linalg.norm (np.roll (C, -1, 0) - C, axis=1); tot = ln.sum (); ns = round (tot / .09); cum = np.concatenate ([[0], np.cumsum (ln)])
		for k in range (ns):
			s = (k + .5) * tot / ns; i = min (N - 1, int (np.searchsorted (cum, s, 'right')) - 1); p = C[i] + (C[(i + 1) % N] - C[i]) * ((s - cum[i]) / ln[i]); u = np.cross (n, (.3, .5, .8)); u /= np.linalg.norm (u); w = np.cross (n, u)
			rg = [[p + (u * math.cos (a) + w * math.sin (a)) * r + n * z for a in np.arange (10) * math.pi / 5] for r, z in ((.0052, 0), (.0046, .0016), (.0026, .0024))]; mk = {}
			for a, b in zip (rg, rg[1:]):
				for i in range (10): face (F, mk, [a[i], b[i], b[(i + 1) % 10], a[(i + 1) % 10]], 'stud', (a[i] - p) + n * .003)
			face (F, mk, rg[2], 'stud', n)
	for s in (-1, 1):          # the glare shield's lip carried on to the walls
		e = wall (at (1920, 480, 10), s) * 1e3 / S + 960; F.bar (LIP, *((1921, e) if s > 0 else (e, -1)), 'lip', .5, 1, False)
	bm.free ()

ORDER = ['Panel', 'Panel2', 'Panel3', 'Surround', 'SurroundFrame']
LAST = ['WinRetroOpen', 'WinRetroClosed', 'MfdLabels', 'MfdDisplay', 'ReadVS', 'ReadAlt', 'Backlight', 'Glass']
def order ():
	n = [k for k in Grp.all if k not in ORDER and k not in LAST]
	return ORDER + [k for k in n if not k.startswith ('Lit')] + [k for k in n if k.startswith ('Lit')] + LAST

# name: (diffuse, alpha, specular, power, emission, texture)
MATS = {
	'panel': ((1, 1, 1), 1, .18, 25, 0, 'dgvp'), 'panel2': ((1, 1, 1), 1, .18, 25, 0, 'dgvp'), 'panel3': ((1, 1, 1), 1, .18, 25, 0, 'dgvp'), 'parts': ((1, 1, 1), 1, .18, 25, 0, 'dgvp'),
	'lining': ((1, 1, 1), 1, .05, 10, 0, 'dgvp_lining'), 'lit': ((.02, .02, .02), 1, .1, 20, (.45, 1.0, .55), 'dgvp_lit'), 'legend': ((.02, .02, .02), 1, .1, 20, (.85, .9, 1.0), 'dgvp_lit'),
	'dyn_labels': ((0, 0, 0), 1, 0, 0, 1, 'dgvp_dyn'), 'dyn_vs': ((0, 0, 0), 1, 0, 0, 1, 'dgvp_dyn'), 'dyn_alt': ((0, 0, 0), 1, 0, 0, 1, 'dgvp_dyn'),
	'back': ((0, 0, 0), 1, 0, 0, 1, 'dgvp_back'), 'mfd': ((0, 0, 0), 1, 0, 0, 0, None), 'glass': ((.03, .035, .04), .10, .9, 80, 0, 'dgvp_glass'),
}
def material (name):
	m = bpy.data.materials.get (name)
	if m: return m
	d, a, sp, pw, em, tex = MATS[name]; m = bpy.data.materials.new (name); m.use_nodes = True
	em = em if isinstance (em, tuple) else (em,) * 3
	m['orb_mat_name'] = name; m['orb_mat_diffuse'] = [*map (float, d), float (a)]; m['orb_mat_ambient'] = [*map (float, d), 1.0]; m['orb_mat_specular'] = [float (sp)] * 3 + [1.0]; m['orb_mat_power'] = float (pw); m['orb_mat_emissive'] = [*map (float, em), 1.0]
	if tex: m['orb_tex'] = 'DeltaGliderV/%s.dds' % tex
	return m

# ---------------------------------------------------------------- faces to meshes: normals, texture places

def arrays ():
	"""every group's triangles: positions (Orbiter), corner normals, class, edge, drawing place"""
	out = {}
	for name in order ():
		g = Grp.all[name]; V = np.array ([O (*p) for p in g.v]); tri, cl, ed, src = [], [], [], []
		for fi, (q, c, e) in enumerate (g.f):
			for k in range (1, len (q) - 1): tri.append ((q[0], q[k], q[k + 1])); cl.append (c); ed.append (e); src.append (fi)
		T = np.array (tri); P = V[T]; n = -np.cross (P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]); a = np.linalg.norm (n, axis=1); ok = a > 1e-12
		T, P, n, a = T[ok], P[ok], n[ok], a[ok]; cl = np.array (cl)[ok]; ed = np.array (ed)[ok]; n /= a[:, None]
		# corner normals: by area over the faces of the vertex that turn less than 42 degrees from this one (flats stay flat)
		inc = [[] for _ in V]
		for t, (i, j, k) in enumerate (T): inc[i].append (t); inc[j].append (t); inc[k].append (t)
		N = np.zeros ((len (T), 3, 3)); cs = math.cos (math.radians (42))
		for t in range (len (T)):
			for c in range (3):
				f = np.array (inc[T[t, c]]); w = (n[f] @ n[t] > cs) * a[f]; s = (n[f] * w[:, None]).sum (0); N[t, c] = s / np.linalg.norm (s)
		pl = np.array (g.v)[T]
		tl = None
		if hasattr (g, 'tile'):          # (cloth: laid flat along the nearest axis of the ship, repeating)
			Q = place (P); a = np.abs (turn (n)).argmax (1); u = np.where (a[:, None] == 0, Q[..., 2], Q[..., 0]); v = np.where (a[:, None] == 1, -Q[..., 2], -Q[..., 1]); tl = np.stack ([u, v], -1) / g.tile
		out[name] = dict (V=V, T=T, P=P, n=n, N=N, cls=cl, edge=ed, pl=pl, uv=tl if g.uvq is None else np.array ([[g.uvq[i] for i in t] for t in T]))
	return out

def flat (P, d):
	"""laid flat, seen from outside, v down (metres): d 0 the pilot's side, 1 / 2 faces to +x / -x, 3 / 4 up / down"""
	x, y, z = P[..., 0], P[..., 1], P[..., 2]
	return {0: (x, -y), 1: (z, -y), 2: (-z, -y), 3: (x, z), 4: (x, -z), 5: (-x, -y)}[d]          # (z grows away from the pilot)

def unwrap (D):
	names = {v: k for k, v in CLS.items ()}; isl = []; ppm = TPX / (S * 1e-3)
	for name, g in D.items ():
		if g['uv'] is not None: continue
		n = g['n']; cand = np.stack ([-n[:, 2] * 1.9, n[:, 0], -n[:, 0], n[:, 1], -n[:, 1], n[:, 2] * .9], 1); d = cand.argmax (1)
		# islands: triangles that share an edge, one direction, one density
		dens = np.array ([DENS.get (names[c], 1.0) for c in g['cls']]) * np.where (d == 0, 1.0, .5)
		if name == 'WheelVS': dens = dens * .75
		E = {}; par = list (range (len (n)))
		def find (i):
			while par[i] != i: par[i] = par[par[i]]; i = par[i]
			return i
		for t, q in enumerate (g['T']):
			for a in range (3):
				k = (min (q[a], q[(a + 1) % 3]), max (q[a], q[(a + 1) % 3]), d[t], dens[t])
				if k in E: par[find (t)] = find (E[k])
				else: E[k] = t
		sets = {}
		for t in range (len (n)): sets.setdefault (find (t), []).append (t)
		g['uv'] = np.zeros ((len (n), 3, 2)); g['dir'] = d
		for f in sets.values ():
			f = np.array (f); s = ppm * dens[f[0]]; u, v = flat (g['P'][f], d[f[0]]); u0, v0 = u.min (), v.min ()
			if d[f[0]] == 0:          # (a face's texels lie on the drawing's own: 4 a pixel, whole pixels at whole places)
				ox, oy = -960 * S * 1e-3, -1.17 - 540 * S * 1e-3; px = S * 1e-3 / dens[f[0]]; u0 = math.floor ((u0 - ox) / px + 1e-6) * px + ox; v0 = math.floor ((v0 - oy) / px + 1e-6) * px + oy
			U, W = (u - u0) * s, (v - v0) * s; isl.append ((math.ceil (U.max ()) + 6, math.ceil (W.max ()) + 6, name, f, U, W))
	isl.sort (key=lambda i: (-i[1], -i[0], i[2], i[3][0])); sky = [(0, 0, ATLAS)]; top = 0; waste = []          # a skyline: (x, y, width); the room shut in under it
	for w, h, name, f, U, W in isl:
		fit = min ((q for q in waste if q[2] >= w and q[3] >= h), key=lambda q: q[2] * q[3], default=None)
		if fit:
			waste.remove (fit); x, y, a, b = fit; waste += [q for q in (((x + w, y, a - w, h), (x, y + h, a, b - h)) if a * (b - h) > (a - w) * b else ((x + w, y, a - w, b), (x, y + h, w, b - h))) if q[2] > 7 and q[3] > 7]
			D[name]['uv'][f] = np.stack ([(U + x + 3) / ATLAS, (W + y + 3) / ATLAS], -1); continue
		best = None
		for i in range (len (sky)):
			x = sky[i][0]
			if x + w > ATLAS: break
			y, k, left = 0, i, w
			while left > 0: y = max (y, sky[k][1]); left -= sky[k][2]; k += 1
			if best is None or y < best[0]: best = (y, x, i)
		y, x, i = best; top = max (top, y + h)
		if y + h > ATLAS: raise ValueError ('the atlas is full')
		waste += [(max (s[0], x), s[1], min (s[0] + s[2], x + w) - max (s[0], x), y - s[1]) for s in sky if s[0] < x + w and s[0] + s[2] > x and y - s[1] > 7]
		new = [s for s in sky if s[0] + s[2] <= x]
		for s in sky:
			if s[0] < x < s[0] + s[2]: new.append ((s[0], s[1], x - s[0]))
		new.append ((x, y + h, w))
		for s in sky:
			e = s[0] + s[2]
			if e > x + w: a = max (s[0], x + w); new.append ((a, s[1], e - a))
		sky = sorted (new); mg = [sky[0]]
		for s in sky[1:]:
			if s[1] == mg[-1][1]: mg[-1] = (mg[-1][0], s[1], mg[-1][2] + s[2])
			else: mg.append (s)
		sky = mg; D[name]['uv'][f] = np.stack ([(U + x + 3) / ATLAS, (W + y + 3) / ATLAS], -1)
	print ('atlas: %d islands, %.0f %% of the height used, %.0f texels/m' % (len (isl), 100 * top / ATLAS, ppm))

def scene (D):
	Q = {n: (place (g['P']), turn (g['N'])) for n, g in D.items ()}
	bpy.ops.wm.read_factory_settings (use_empty=True)
	col = bpy.data.collections.new ('DGVP'); bpy.context.scene.collection.children.link (col); m = om.MeshFile (); mats, texs = {}, {}
	M = Matrix (((1, 0, 0, ORIGIN[0]), (0, -W_AXIS[2], V_AXIS[2], ORIGIN[2] + W_AXIS[2] * FACE * 1 - V_AXIS[2] * 1.17), (0, -W_AXIS[1], V_AXIS[1], ORIGIN[1] + W_AXIS[1] * FACE - V_AXIS[1] * 1.17), (0, 0, 0, 1)))          # (place () in Blender's axes)
	for gi, (name, g) in enumerate (D.items ()):
		T, uv = g['T'], g['uv']; mt = material (Grp.all[name].mat)
		# the Orbiter group: vertices split where normals or texture places differ
		G = om.Group (); G.label = name; ix = {}
		for t in range (len (T)):
			o = []
			for c in range (3):
				v = (*[round (float (q), 5) for q in Q[name][0][t, c]], *[round (float (q), 4) for q in Q[name][1][t, c]], *[round (float (q), 6) for q in uv[t, c]])
				if v not in ix: ix[v] = len (G.vtx); G.vtx.append (v)
				o.append (ix[v])
			if len (set (o)) == 3: G.tri.append ((o[0], o[2], o[1]))          # (Orbiter: clockwise seen from outside)
		k = mt['orb_mat_name']
		if k not in mats:
			a = om.Material (k); a.diffuse, a.ambient, a.specular, a.power, a.emissive = list (mt['orb_mat_diffuse']), list (mt['orb_mat_ambient']), list (mt['orb_mat_specular']), mt['orb_mat_power'], list (mt['orb_mat_emissive'])
			mats[k] = len (m.materials); m.materials.append (a)
		G.mat = mats[k]; tx = mt.get ('orb_tex')
		if tx and tx not in texs: texs[tx] = len (m.textures); m.textures.append ((tx, 'D' if 'dyn' in tx else ''))
		G.tex = texs[tx] if tx else -1; m.groups.append (G)
		# the Blender object
		me = bpy.data.meshes.new (name); me.from_pydata ([(p[0], p[2], p[1]) for p in g['V']], [], [tuple (int (i) for i in t) for t in T]); ul = me.uv_layers.new (name='UVMap')
		w = uv.reshape (-1, 2).copy (); w[:, 1] = 1 - w[:, 1]; nn = g['N'].reshape (-1, 3)[:, [0, 2, 1]]
		if len (me.polygons) == len (T):
			ul.data.foreach_set ('uv', w.ravel ()); me.polygons.foreach_set ('use_smooth', [True] * len (T)); me.normals_split_custom_set ([tuple (q) for q in nn])
		me.materials.append (mt); ob = bpy.data.objects.new (name, me); ob['orb_index'] = gi; ob['orb_label'] = name; ob.matrix_world = M; col.objects.link (ob)
	return m, texs

def check (m):
	"""does the panel, in its place, cut the hull model's other parts in the cabin? (meshes: groups that cross it)"""
	from mathutils.bvhtree import BVHTree
	h = om.read_msh (os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'dgvb.msh')); tree = lambda gs: BVHTree.FromPolygons ([v[:3] for g in gs for v in g.vtx], [tuple (i + o for i in t) for g, o in zip (gs, np.cumsum ([0] + [len (g.vtx) for g in gs])) for t in g.tri])
	own = tree ([g for g in m.groups if not g.label.startswith ('Surround')]); lo = min (v[2] for g in m.groups for v in g.vtx); hi = max (v[2] for g in m.groups for v in g.vtx); hit = {}
	for g in h.groups:
		if any (lo - .05 < v[2] < hi + .05 for v in g.vtx):
			n = own.overlap (tree ([g])) if g.tri else []
			if n: P = np.array ([[m0 for m0 in g.vtx[i][:3]] for t in {b for a, b in n} for i in g.tri[t]]); hit[g.label] = (len (n), P.min (0).round (3).tolist (), P.max (0).round (3).tolist ())
	print ('crossed by the hull model\'s groups (Console is hidden in this view):', hit or 'none')

def header (path, D, texs):
	names = list (D); f3 = lambda v: '{%.5f, %.5f, %.5f}' % tuple (0.0 if abs (q) < 5e-6 else q for q in v)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '',
		'// The DeltaGlider V\'s modelled main panel (Meshes/DeltaGliderV/dgvp.msh): its groups, controls and displays.', '// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_panel.py. Do not edit by hand.', '//',
		'// Vessel frame, metres. A control moves from the pose it is modelled in: levers at 0, toggles down, the guard shut, the knob at', '// its middle (12 o\'clock: 0.5), keys out. Levers and keys slide `travel` metres along `axis`; toggles, the guard, the knob and the',
		'// wheel turn `travel` radians about `axis` through `pivot`, by v\' = v cos a + (axis x v) sin a + axis (axis . v)(1 - cos a) with', '// the cross product written out in these components (as DgvHull.h\'s hinges).',
		'// Main levers: `travel` up to MAX, MAIN_RETRO down to full retro. Toggles: from down to up. Knob: `travel` is its whole range, half', '// of it to each side, clockwise more. Wheel: `travel` is one turn, a positive turn moves its front to the left (+); it looks the', '// same every WHEEL_STEP. quad: top left, top right, bottom left, bottom right as the pilot sees them.', '',
		'#ifndef __DGVPANEL_H', '#define __DGVPANEL_H', '', '#include "Orbitersdk.h"', '', 'namespace dgvpanel {', '', 'const UINT NGRP = %d;' % len (names)]
	o += ['const UINT G_%s = %d;' % (n, i) for i, n in enumerate (names)]
	o += ['', '// textures (1-based, as in the mesh file)', 'const UINT T_Dyn = %d;' % (texs['DeltaGliderV/dgvp_dyn.dds'] + 1), '', '// the panel\'s place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)', 'const VECTOR3 ORIGIN = %s, V_AXIS = %s, W_AXIS = %s;' % (f3 (ORIGIN), f3 (V_AXIS), f3 (W_AXIS)), '', 'struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; };', 'const Control CONTROL[] = {']
	for n, g, p, a, t, q in CONTROL: o.append ('\t{"%s", G_%s, %s, %s, %.5f, {%s}},' % (n, g, f3 (place (p)), f3 (turn (a)), t, ', '.join (f3 (place (c)) for c in q)))
	o += ['};', 'const int NCONTROL = %d;' % len (CONTROL), 'const double MAIN_RETRO = %.5f;     // the main levers\' way down from 0 to full retro [m]' % (54 * S * 1e-3), 'const double WHEEL_STEP = %.6f;    // one tooth of the wheel [rad]' % (2 * math.pi / 68), '',
		'// the displays\' width / height as they stand on the panel', 'const double ASPECT_MFD = 1.0;', 'const double ASPECT_READ = %.4f;' % (114 / 30), 'const double ASPECT_LABEL = %.4f;     // (each of the 12 fields of MfdLabels, 128 x 83 texels)' % (23.2 / 15), '//     and their fields on the dynamic texture (1024 x 512): MfdL1..6 x 0..128, MfdR1..6 x 128..256, rows of 83; ReadVS x 512..1024 y 0..135, ReadAlt y 135..270', '', '} // namespace dgvpanel', '', '#endif // !__DGVPANEL_H']
	open (path, 'w').write ('\n'.join (o) + '\n')

def main (work):
	build (); surround (); D = arrays (); unwrap (D); m, texs = scene (D)
	om.write_msh (os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'dgvp.msh'), m); check (m); header (os.path.join (ROOT, 'Src', 'Vessel', 'DeltaGliderV', 'DgvPanel.h'), D, texs)
	os.makedirs (work, exist_ok=True); names = [n for n in D if 'dir' in D[n]]
	np.savez (os.path.join (work, 'panel.npz'), names=np.array (names), grp=np.concatenate ([np.full (len (D[n]['T']), i) for i, n in enumerate (names)]), **{k: np.concatenate ([D[n][k] for n in names]) for k in ('uv', 'pl', 'P', 'N', 'cls', 'edge', 'dir')})
	np.save (os.path.join (work, 'back.npy'), np.array (BACK))
	bpy.ops.wm.save_as_mainfile (filepath=os.path.join (HERE, 'dgv_panel.blend'), compress=True)
	print ('panel: %d groups, %d triangles, most vertices %d' % (len (m.groups), sum (len (g.tri) for g in m.groups), max (len (g.vtx) for g in m.groups)))
	big = sorted (((len (g.tri), g.label) for g in m.groups), reverse=True)[:9]; print (big)

if __name__ == '__main__': main (sys.argv[sys.argv.index ('--') + 1])
