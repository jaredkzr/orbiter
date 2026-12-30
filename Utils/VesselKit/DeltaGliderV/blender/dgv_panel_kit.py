# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's panel in real parts: shapes, the parts (keys, toggles, levers, knobs ...), lettering, texture places.
dgv_panel.py lays the pages out with it.

Places are given as in the pages' drawings (out/panel2d: pixels of 1920 x 1080, x right, y down) with a height h in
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
PS = 0.80                                # the pages are this much smaller in the vessel than drawn: near the windscreen, and as large as ever to the eye
ORIGIN = (0.0, 0.95640, 6.48840); V_AXIS = (0.0, 0.95630, 0.29237); W_AXIS = (0.0, 0.29237, -0.95630)
def turn (d): d = np.asarray (d, float); return d[..., :1] * np.array ((1., 0., 0.)) + d[..., 1:2] * np.array (V_AXIS) - d[..., 2:3] * np.array (W_AXIS)
def place (p): return turn (np.asarray (p, float) - (0, 1.17, FACE)) * PS + ORIGIN
EYE = (0.0, 1.17, 5.75)                  # the pilot's, squarely in front of a page and its strip of keys (dgv_build.EYE)
# the pages in the 3D cockpit, in the order the code reads them: (key, middle [m], yaw, pitch [degrees], scale)
PLACE = [('main', ORIGIN, 0.0, 17.0, PS), ('sys', (0.0, .625, 6.215), 0.0, 75.0, .55), ('dock', (-.80, .50, 5.98), -73.0, 48.0, .55), ('rx', (.80, .50, 5.98), 73.0, 48.0, .55)]
def axes (yaw, pitch): t, p = math.radians (yaw), math.radians (pitch); return np.array ((math.cos (t), 0, -math.sin (t))), np.array ((math.sin (t) * math.sin (p), math.cos (p), math.cos (t) * math.sin (p))), np.array ((-math.sin (t) * math.cos (p), math.sin (p), -math.cos (t) * math.cos (p)))
CLS = {n: i + 1 for i, n in enumerate ('plate placard red key keysm collar steel chrome dark rubber grip knob wheel guard bezel lip black alu lens frame seal stud plateb slateb stripb steelb lampr lampa jewel hazard gkey redh white brass barrel rod'.split ())}
ATLAS = 4096; TPX = 4                    # texels a pixel on the faces
# (seal: not quite as the frame, so that the two have charts of their own and a clean edge between them)
DENS = {'black': .06, 'dark': .25, 'rubber': .5, 'frame': .05, 'seal': .051, 'stud': .06, 'bezel': .5, 'lip': .25, 'steelb': .5, 'collar': .5, 'barrel': .5, 'rod': .5}
WEAK = {'plateb': .5, 'slateb': .5, 'stripb': .5}          # (the long outer edges of plates)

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
	d = (np.asarray (q, float) - ORIGIN) / PS; return (d[0] * 1e3 / S + 960, 540 - float (d @ np.array (V_AXIS)) * 1e3 / S, float (d @ np.array (W_AXIS)) * 1e3)

def filled (ps):
	"""tessellate_polygon, checked: with many holes it can leave most of the face out; turned a little it does not"""
	area = lambda l: abs (sum (l[i - 1].x * l[i].y - l[i].x * l[i - 1].y for i in range (len (l)))) / 2
	want = area (ps[0]) - sum (area (l) for l in ps[1:]); flat = [p for l in ps for p in l]; best = None
	for a in (0, .3, .7, 1.1, 1.9, 2.4):
		c, s = math.cos (a), math.sin (a); T = tessellate_polygon ([[Vector ((c * p.x - s * p.y, s * p.x + c * p.y, 0)) for p in l] for l in ps] if a else ps)
		off = abs (sum (area ([flat[i] for i in t]) for t in T) - want) / max (want, 1e-9)
		if best is None or off < best[0]: best = off, T
		if off < .002: break
	if best[0] > .02 and want > 2000: raise ValueError ('a face with %d holes cannot be filled (%.0f, %.0f): %.0f %% off' % (len (ps) - 1, ps[0][0].x, ps[0][0].y, best[0] * 100))
	return best[1]

class Grp:
	"""a group of the mesh; its faces: (corners, class, does its edge wear, what is lettered on it: the number of an Art or 0)"""
	all = {}
	def __init__ (self, name, mat='parts'): self.name, self.mat, self.v, self.f, self.uvq, self.ink, self.flag = name, mat, [], [], None, 0, 0; Grp.all[name] = self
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
				if len (q) > 2: self.f.append ((q, CLS[cl[k]], int (k in edge), self.ink))
		def face (ls, c, up):
			ps = [[Vector ((x, y, 0)) for x, y, h in l] for l in ls]; flat = [p for l in ls for p in l]
			for t in filled (ps):
				a, b, c2 = (flat[i] for i in t); s = (b[0] - a[0]) * (c2[1] - a[1]) - (b[1] - a[1]) * (c2[0] - a[0])
				if abs (s) < 1e-9: continue
				if (s > 0) == up: t = (t[0], t[2], t[1])
				self.f.append (([self._i (m, xf (flat[i])) for i in t], CLS[c], 0, self.ink))
		if cap: face ([loops[-1]] + [list (h) for h in holes], cap, True)
		if start: face ([loops[0]], start, False)
		if closed: self._out (f0)
		return m
	def _out (self, f0):
		vol = 0.0
		for q, c, e, j in self.f[f0:]:
			ps = [Vector (O (*self.v[i])) - Vector (O (*self.v[self.f[f0][0][0]])) for i in q]
			for k in range (1, len (ps) - 1): vol += ps[0].dot (ps[k].cross (ps[k + 1]))
		if vol > 0:          # (Orbiter's frame is left-handed: a right-handed volume in Blender is the other sign)
			self.f[f0:] = [(q[::-1], c, e, j) for q, c, e, j in self.f[f0:]]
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
			for i in range (N): j = (i + 1) % N; self.f.append (([ix[k][i], ix[k + 1][i], ix[k + 1][j], ix[k][j]], CLS[cls], int (edge and k != n), self.ink))
		for l, k in ((ix[0], 0), (ix[-1], 1)):
			ps = [Vector ((self.v[i][1] * S, self.v[i][2], 0)) for i in l]
			for t in tessellate_polygon ([ps]):
				a, b, c = (ps[i] for i in t); s = (b - a).cross (c - a).z
				if abs (s) < 1e-9: continue
				o = [l[i] for i in t]; self.f.append ((o if (s > 0) == (k == 0) else o[::-1], CLS[cls], 0, self.ink))
		# (the skin's sense against the caps': by the volume of the skin's own cone)
		self._out_bar (f0, len (ix) - 1, N)
	def _out_bar (self, f0, rows, N):
		"""skin and caps each turned outwards from the bar's middle line"""
		ps = [Vector (O (*self.v[i])) for q, c, e, j in self.f[f0:] for i in q]; c0 = sum (ps, Vector ((0, 0, 0))) / len (ps)
		def turn (a, b):
			s = 0.0
			for q, c, e, _ in self.f[a:b]:
				p = [Vector (O (*self.v[i])) - c0 for i in q]
				for k in range (1, len (p) - 1): s += p[0].dot (p[k].cross (p[k + 1]))
			if s > 0: self.f[a:b] = [(q[::-1], c, e, j) for q, c, e, j in self.f[a:b]]
		k = f0 + rows * N; turn (f0, k)
		x0 = min (p.x for p in ps)
		for i in range (k, len (self.f)):
			q, c, e, w = self.f[i]; p = [Vector (O (*self.v[j])) for j in q]; nx = (p[1] - p[0]).cross (p[2] - p[0]).x; left = p[0].x < c0.x
			if (nx > 0) != left: self.f[i] = (q[::-1], c, e, w)          # (left-handed frame: outwards is the negative cross product)
	def quad (self, x0, y0, x1, y1, h, uv=(0, 0, 1, 1), cls='lens'):
		"""a flat rectangle with texture coordinates of its own (v down)"""
		i = len (self.v); self.v += [(x0, y0, h), (x1, y0, h), (x1, y1, h), (x0, y1, h)]
		self.f.append (([i, i + 3, i + 2, i + 1], CLS[cls], 0, 0)); self.uvq = self.uvq or {}
		for k, t in zip (range (i, i + 4), ((uv[0], uv[1]), (uv[2], uv[1]), (uv[2], uv[3]), (uv[0], uv[3]))): self.uvq[k] = t


# ---------------------------------------------------------------- lettering

INK, DIM, YELLOW = '#f6f6f3', '#d2d4d6', '#e8c040'          # silk-screen white, the quieter positions, the reactor's frame
KEYT, KEYW = '#d3f3dc', '#eeeeea'                          # legends on keys
ARTS, REFS = {}, [None]          # what is lettered on parts: {its strokes: number}; (number, its middle x, y) for the faces to name
def art (x, y, ops):
	"""strokes on a part round its middle (x, y), given in the page's places: equal ones are painted once"""
	q = []
	for o in ops:
		n = {'t': 1, 'v': 1, 'l': 2, 'r': 2, 'lens': 2, 'dish': 1}[o[0]]; q.append ((o[0], *(round (c - (y if i % 2 else x), 3) for i, c in enumerate (o[1:1 + 2 * n])), *o[1 + 2 * n:]))
	REFS.append ((ARTS.setdefault (tuple (q), len (ARTS) + 1), x, y)); return len (REFS) - 1
def lines (x, y, s, z, b=True, c=INK, an='m'): return [('t', x, y + i * (z + 1), l, z, an, b, c) for i, l in enumerate (s.split ('|')) if l]          # (y: the first base line)
def stack (x, y, s, z=14, gap=None, b=True, c='#17181a'):
	g = gap or z + 2; y0 = y - (len (s) - 1) * g / 2 + z * .36; return [('t', x, y0 + i * g, l, z, 'm', b, c) for i, l in enumerate (s) if l != ' ']
FONT = '/usr/share/fonts/truetype/liberation/LiberationSans-%s.ttf'; _font = {}
def width (s, z, b):
	import blf
	if b not in _font: _font[b] = blf.load (FONT % ('Bold' if b else 'Regular'))
	blf.size (_font[b], 100); return blf.dimensions (_font[b], s)[0] * z / 100

# ---------------------------------------------------------------- a page and the makers of its parts

def rect (x0, y0, x1, y1, h): return [O (x0, y0, h), O (x1, y0, h), O (x0, y1, h), O (x1, y1, h)]
class Plate:
	"""a plate with chamfered edges: holes are collected, then the face is made round them (the face in the plates' own finish, the rest in the atlas)"""
	def __init__ (self, page, shape, kind='plate', h=0.0, depth=5.0, r=.55): self.p, self.sh, self.kind, self.h, self.depth, self.r, self.holes = page, shape, kind, h, depth, r, []; self.pre = ''          # (pre: before its groups' names)
	def hole (self, shape, floor=-5.0, r=.35): self.holes.append ((shape, floor, r))
	def make (self):
		tops = []; e = self.kind + 'b'; g = Grp.all[self.pre + 'Parts'] if self.pre else self.p.C
		for sh, fl, r in self.holes:
			pr = bevin (0, self.h, r, 2); tops.append ([(x, y, self.h) for x, y in sh (pr[0][0])]); g.loft (sh, pr + [(0, fl)], [e] * (len (pr) - 1) + ['dark'], 'black', edge=(0, 1))
		pr = [(0, self.h - self.depth)] + bev (0, self.h, self.r, 2); g.loft (self.sh, pr, e, None, edge=(1, 2))
		f = self.pre + 'Face_' + self.kind; G = Grp.all.get (f) or Grp (f, 'face_' + self.kind); G.tile = PTILE; G.flat = True
		G.loft (self.sh, pr[-1:], 'plate', 'plate', holes=tops)
PTILE = 2048 / (TPX / (S * 1e-3))          # the plates' finish, one repeat [m]

class Page:
	def __init__ (self, key, tall=0): Grp.all = self.groups = {}; self.id, self.tall, self.foot = key, tall, 1083; self.controls, self.ink, self.disp, self.plates, self.cells, self.nc = [], [], [], [], [], 0
	@property
	def C (self):
		"""the still parts' group (a new one before the last has too many corners)"""
		g = Grp.all.get ('Parts%s' % (self.nc or ''))
		if g and len (g.v) > 30000: self.nc += 1; g = None
		return g or Grp ('Parts%s' % (self.nc or ''))
	def control (self, name, pivot, axis, travel, quad, stops=0): self.controls.append ((name, name, pivot, axis, travel, quad, stops))
	# ---- plates and what is printed on them
	def plate (self, x0, y0, x1, y1, kind='plate', screws=0, r=1.6, h=0.0, depth=5.0):
		p = Plate (self, rr (x0, y0, x1, y1, r), kind, h, depth); self.plates.append (p); p.box = (x0, y0, x1, y1)
		if screws: [self.screw (x, y, screws, (25, 60, 110, 155)[(i * 3 + int (x0)) % 4], h=h) for i, (x, y) in enumerate (((x0 + 13, y0 + 13), (x1 - 13, y0 + 13), (x0 + 13, y1 - 13), (x1 - 13, y1 - 13)))]
		return p
	def at (self, x, y): return next (p for p in reversed (self.plates) if p.box[0] <= x <= p.box[2] and p.box[1] <= y <= p.box[3])
	def hole (self, x0, y0, x1, y1, r=1.0, n=3, floor=-5.0, rb=.35): self.at ((x0 + x1) / 2, (y0 + y1) / 2).hole (rr (x0, y0, x1, y1, r, n), floor, rb)
	def t (self, x, y, s, z=12, c=INK, an='m', b=False, h=0.0): self.ink += [(*o, h) for o in lines (x, y, s, z, b, c, an)]
	def vt (self, x, y, s, z=13, gap=None, c=INK, b=False): self.ink += [(*o, 0.0) for o in stack (x, y, s, z, gap, b, c)]
	def line (self, *p, w=1.5, c=INK, h=0.0): self.ink += [('l', *p[i:i + 4], w, c, h + .01 * (i // 2 % 3)) for i in range (0, len (p) - 2, 2)]          # (each stroke a hair over the last where they meet)
	def cap (self, x1, x2, y, l, z=15, c=INK):
		m = (x1 + x2) / 2; w = width (l, z, False) / 2 + 12; self.t (m, y + z * .36, l, z, c)
		if x2 - x1 > 2 * w + 16: self.line (x1, y, m - w, y, c=c); self.line (m + w, y, x2, y, c=c)
	def frame (self, x, y, w, h):
		"""a thin raised steel strip round a set of controls"""
		self.C.loft ([rr (x, y, x + w, y + h, 4.4, 6)] * 3 + [rr (x + 3.2, y + 3.2, x + w - 3.2, y + h - 3.2, 2.6, 6)] * 3, [(0, -.1), (0, .5), (.25, .75), (-.25, .75), (0, .5), (0, -.1)], 'steel', None, edge=(1, 3))
	def box (self, cx, cy, l, w, h=28): x0, y0, x1, y1 = cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2; self.line (x0, y0, x1, y0, x1, y1, x0, y1, x0, y0); self.t (cx, cy + 4, l, 11.5)
	def valve (self, x, y): self.line (x - 8, y - 6, x - 8, y + 6, x + 8, y - 6, x + 8, y + 6, x - 8, y - 6)
	# ---- small parts
	def screw (self, x, y, r=6, a=35, cup=True, h=0.0):
		"""a slotted screw in a countersunk cup washer"""
		C = self.C; up = lambda pr: [(d, z + h) for d, z in pr]
		if cup: C.loft (ci (x, y, r + 2.6, 32), up ([(0, -.2), (0, .25), (.25, .55), (1.0, .6), (1.75, 0.1)]), 'steel', None, edge=(1, 2))
		sl = rr (x - r * .9, y - 1.15 * r / 7, x + r * .9, y + 1.15 * r / 7, .06, 1, a); pr = up ([(0, -.6), (0, .35)] + bev (0, .75, .4, 2)[1:])
		C.loft (ci (x, y, r, 32), pr, 'steel', 'steel', edge=(1, 2), holes=[[(px, py, h + .75) for px, py in sl (0)]]); C.loft (sl, up ([(0, .75), (0, -.35)]), 'steel', 'black')
	def placard (self, x0, y0, x1, y1, ops=(), cls='placard'):
		C = self.C; C.ink = art ((x0 + x1) / 2, (y0 + y1) / 2, ops) if ops else 0; C.loft (rr (x0, y0, x1, y1, .5, 2), [(0, -.1)] + bev (0, .6, .22, 2), cls, cls, edge=(1, 2)); C.ink = 0
	def slot (self, x0, y0, x1, y1):
		"""a lever's slot: a steel rim, rubber lips that meet in the middle"""
		self.hole (x0, y0, x1, y1, .6, 3, -11); C = self.C
		C.loft (rr (x0 - 1.4, y0 - 1.4, x1 + 1.4, y1 + 1.4, 1.3, 4), [(0, -.1), (0, .75), (.25, 1.0), (1.35, 1.0), (1.6, .75), (1.6, -2.0)], 'steel', None, edge=(1, 3)); m = (x0 + x1) / 2
		for a, b in ((x0, m - .7), (m + .7, x1)): C.loft (rr (a - .3, y0, b + .3, y1, .3, 1), [(0, -3.4)] + bev (0, -1.8, .8, 3), 'rubber', 'rubber')
	def lever (self, name, x0, x1, yc, travel, quad, w2=18.0, H=14.0, stem=None, ops=(), way=1, ribs=.36):
		"""a lever's head: a dished block with finger ribs, on a steel stem; travel [px], way: 1 up, -1 down"""
		g = Grp (name); top = []; N = 44; lean = 8.0 * (960 - (x0 + x1) / 2) / 890          # (set over towards the pilot's eye, so that it stands on its slot as he sees it)
		for i in range (N + 1):
			t = -1 + 2 * i / N; y = yc + t * (w2 - 2.2); h = H - 2.6 * (1 - (abs (t)) ** 2.4)          # (a saddle for the finger)
			if ribs and abs (t) < ribs: h += max (0.0, math.cos (t / ribs * 2.5 * math.pi))
			top.append ((y, h))
		end = lambda sy: [(yc + sy * (w2 - 2.2 + 2.2 * math.sin (math.pi / 2 * k / 4)), H - 1.6 + 1.6 * math.cos (math.pi / 2 * k / 4)) for k in range (1, 5)]
		out = end (-1)[::-1] + top + end (1) + [(yc + w2 - .4, H - 6), (yc + w2 - 3.2, H - 8.2), (yc + 7, 5.0), (yc + 5.5, 4.2), (yc - 5.5, 4.2), (yc - 7, 5.0), (yc - w2 + 3.2, H - 8.2), (yc - w2 + .4, H - 6)]
		if ops: g.ink = art ((x0 + x1) / 2 + lean, yc, [(o[0], o[1] + lean, *o[2:]) for o in ops])
		b = 1.0 / S; g.bar (out, x0 + b, x1 - b, 'grip', 1.0, 3); g.ink = 0
		a, b = stem or ((x0 + x1) / 2 - 5, (x0 + x1) / 2 + 5); g.loft (rr (a, yc - 5, b, yc + 5, .4, 2), [(0, -8), (0, 5)], 'steel', 'steel')
		g.v = [(x + lean * min (1, max (0, h - 2) / 6), y, h) for x, y, h in g.v]; self.control (name, O ((x0 + x1) / 2, yc, 9), (0, way, 0), travel * S * 1e-3, rect (*quad, 10))
	def nut (self, x, y, r=17):
		C = self.C; C.loft (ci (x, y, r, 40), [(0, -.1), (0, .35), (.15, .5), (3, .5)], 'steel', None, edge=(1,))          # the lock washer
		C.loft (ng (x, y, r - 1.8, 6, 12), [(0, .5), (0, 2.0), (.12, 2.35), (.75, 2.6), (3.6, 2.6)], 'chrome', None, edge=(1, 2))
	def toggle (self, name, x, y, l='', up='ON', dn='OFF', guard=False, z=13):
		"""a chromed bat in its nut, modelled down; guard: under a red cover hinged at its upper edge, modelled shut"""
		tilt = 45.0; n = l.count ('|'); gu = guard
		e = z - 13; q = z * 11 / 13          # (z: its lettering)
		if l: self.t (x, y - (64 if gu else 51) - e - n * (z + 1), l, z)
		self.t (x, y - (47 if gu else 32), up, q, DIM); self.t (x, y + (51 if gu else 42) + .8 * e, dn, q, DIM)
		self.nut (x, y, 15 if gu else 17); C = self.C; pr = [(0, 2.4)]
		for k in range (3): pr += [(0, 2.75 + k * .6), (.28, 3.05 + k * .6)]          # (its thread)
		C.loft (ci (x, y, 9.2, 36), pr + [(.3, 4.7), (1.2, 4.9), (1.6, 4.2), (1.9, 2.0)], 'chrome', 'black', edge=(7,))
		g = Grp (name); piv = 2.6; f = .8 if gu else 1.0
		sec = [(2.0, 0), (2.05, 2.5), (2.25, 5.5), (2.6, 8 * f), (3.1, 10.6 * f)] + [(3.2 * math.cos (t) ** .9 if t < 1.5 else .12, 11.4 * f + 2.6 * math.sin (t)) for t in [math.pi / 2 * i / 7 for i in range (1, 8)]]
		g.loft ([ci (x, y, r / S, 28) for r, s in sec], [(0, piv + s) for r, s in sec], 'chrome', 'chrome', xf=rotx (y, piv, -tilt))
		g.loft ([ci (x, y, r / S, 24) for r in (3.4, 3.25, 2.5, 1.6)], [(0, piv - .6), (0, piv + .5), (0, piv + 1.3), (0, piv + 1.7)], 'chrome', None, xf=rotx (y, piv, -tilt))
		self.control (name, O (x, y, piv), (1, 0, 0), math.radians (2 * tilt), rect (x - 24, y - 28, x + 24, y + 30, 10))
		if gu: self.guard ('Guard' + name[3:], x, y)
	def guard (self, name, x, y):
		C = self.C; C.loft (rr (x - 23, y - 31, x + 23, y + 29, 1.6, 5), [(0, -.1)] + bev (0, .95, .35, 2) + [(2.6, .95), (2.9, .6), (2.9, -.1)], 'collar', None, edge=(1, 2, 4))
		hy, hh = y - 27, 4.2; TOP = 17.5
		for a, b in ((x - 21, x - 14), (x + 14, x + 21)): C.bar ([(hy + 4.6 * math.cos (math.pi * i / 10), hh + 4.6 * S * math.sin (math.pi * i / 10)) for i in range (11)] + [(hy - 4.6, .4), (hy + 4.6, .4)], a, b, 'steel', .3, 2)
		g = Grp (name); g.bar ([(hy + 4.4 * math.cos (2 * math.pi * i / 20), hh + 4.4 * S * math.sin (2 * math.pi * i / 20)) for i in range (20)], x - 13, x + 13, 'guard', .3, 2)
		C.bar ([(hy + 2 * math.cos (2 * math.pi * i / 12), hh + 2 * S * math.sin (2 * math.pi * i / 12)) for i in range (12)], x - 22.2, x + 22.2, 'steel', .2, 1)
		y0, y1 = hy + 1, y + 24; sh = rr (x - 17.5, y0, x + 17.5, y1, 2.2, 5); T1 = TOP - 1.7
		g.loft (sh, [(1.6, TOP - 1.6), (1.3, TOP - 2.4), (1.3, 1.6), (0, 1.6)] + [(.6 * (b - 2.2) / (T1 - 2.2), b) for b in (2.2, T1)] + [(.6 + a, b) for a, b in bev (0, TOP, 1.7, 4)], 'guard', 'guard', 'guard', edge=(5, 6, 7), closed=True)
		for i in range (4): yy = y + 2 + i * 4.8; g.bar ([(yy + 1.4 * math.cos (math.pi * j / 6), TOP - .1 + .75 * math.sin (math.pi * j / 6)) for j in range (7)] + [(yy - 1.4, TOP - .4), (yy + 1.4, TOP - .4)], x - 10.5, x + 10.5, 'guard', .3, 2)
		k = TOP - 21.0; g.bar ([(y1 - 4, 17.0 + k), (y1 - 3, 19.6 + k), (y1 + .8, 21.0 + k), (y1 + 3.8, 21.3 + k), (y1 + 4.4, 20.3 + k), (y1 + 3.2, 19.6 + k), (y1 + .6, 18.4 + k), (y1 - 1, 15.5 + k)], x - 12, x + 12, 'guard', .5, 2)          # (the lip for a fingertip)
		self.control (name, O (x, hy, hh), (1, 0, 0), 1.85, rect (x - 21, y0 - 3, x + 21, y1 + 6, TOP - 3))
	# ---- keys
	def key (self, name, cx, y0, w, hh, l='', z=12, c=KEYT, collar=True, lit=True, h=4.0, cls=None, travel=None):
		"""a moulded key; with a collar: a function key, its light bar a group of its own (Lit...)"""
		x0, x1, y1 = cx - w / 2, cx + w / 2, y0 + hh; C = self.C
		if collar:
			C.loft (rr (x0 - 4.2, y0 - 4.2, x1 + 4.2, y1 + 4.2, 1.8, 5), [(0, -.1)] + bev (0, 1.1, .4, 2) + [(1.65, 1.1), (2.0, .7), (2.0, -4)], 'collar', None, edge=(1, 2, 4)); self.hole (x0 - 1.5, y0 - 1.5, x1 + 1.5, y1 + 1.5, 1.2)
		else: self.hole (x0 - 1.1, y0 - 1.1, x1 + 1.1, y1 + 1.1, 1.0, 4)
		n = l.count ('|'); ops = lines (cx, y0 + hh / 2 + z * .36 - n * (z + 1) / 2 - (4 if lit and collar else 0), l, z, True, c) if l else []
		if collar and lit: ops.append (('lens', x0 + 8, y1 - 11.5, x1 - 8, y1 - 3.5, 1))
		if not collar and not l: ops.append (('lens', cx - 11.6, y0 + hh / 2 - 7.5, cx + 11.6, y0 + hh / 2 + 7.5, 0))
		if collar: ops.append (('dish', cx, y0 + hh / 2, w / 2, hh / 2))
		k = cls or ('key' if collar else 'keysm'); g = Grp (name); g.ink = art (cx, y0 + hh / 2, ops); r = 1.0 if collar else .8
		g.loft (rr (x0, y0, x1, y1, 1.3 if collar else 1.1, 5), [(0, -4), (0, .8)] + [(.35 + a, b) for a, b in bev (0, h, r, 4)], k, k, edge=(2, 3, 4)); g.ink = 0
		self.control (name, O (cx, y0 + hh / 2, h), (0, 0, 1), travel or (.0018 if collar else .0012), rect (x0 - 1, y0 - 1, x1 + 1, y1 + 1, h))
		if lit and collar: Grp ('Lit' + name, 'lit').quad (x0 + 8, y1 - 11.5, x1 - 8, y1 - 3.5, h + .12, (0, 0, (w - 16) * 8 / LITN, 64 / LITN))
	def hazard (self, x0, y0, x1, y1, ix0, iy0, ix1, iy1, h=1.6):
		"""a striped surround"""
		self.C.loft ([rr (x0, y0, x1, y1, 2.0, 5)] * 4 + [rr (ix0, iy0, ix1, iy1, 1.4, 5)] * 3, [(0, -.1)] + bev (0, h, .4, 2) + [(-.4, h), (0, h - .4), (0, -4)], ['hazard'] * 5 + ['dark'], None, edge=(1, 2, 4)); self.hole (ix0 - .3, iy0 - .3, ix1 + .3, iy1 + .3, 1.2)
	def gkey (self, name, cx, y, l, w=104, hh=52, lamp=None, z=12):
		"""a key that must not be pushed by chance: dark red, sunk in a striped and railed surround"""
		x0, y0, x1, y1 = cx - w / 2, y, cx + w / 2, y + hh; self.hazard (x0 - 8, y0 - 8, x1 + 8, y1 + 8, x0 - 1.4, y0 - 1.4, x1 + 1.4, y1 + 1.4)
		self.C.loft ([rr (x0 - 2.6, y0 - 2.6, x1 + 2.6, y1 + 2.6, 1.8, 5)] * 4 + [rr (x0 - .9, y0 - .9, x1 + .9, y1 + .9, 1.3, 5)] * 2, [(0, 1.5)] + bev (0, 5.2, .3, 2) + [(-.2, 5.2), (0, -2)], 'redh', None, edge=(1, 2, 4))
		self.cap_ (name, x0, y0, x1, y1, l, 'gkey', z, 3.0, '#e6d9b8', lamp)
	def cap_ (self, name, x0, y0, x1, y1, l, cls, z, h, c, lamp=None, ribs=0):
		"""a lens cap or a plain one, and what shows it lit: a quad with its place on the lamps' texture"""
		cx, cy = (x0 + x1) / 2, (y0 + y1) / 2; n = l.count ('|'); ops = lines (cx, cy + z * .36 - n * (z + 1) / 2, l, z, True, c)
		if ribs: ops = [('l', x0 + (x1 - x0) * i / ribs, y0 + 1, x0 + (x1 - x0) * i / ribs, y1 - 1, 1.0, '#1c0504') for i in range (1, ribs)] + ops
		g = Grp (name); g.ink = art (cx, cy, ops); g.loft (rr (x0, y0, x1, y1, 1.1, 5), [(0, -4), (0, .6)] + [(.25 + a, b) for a, b in bev (0, h, .8, 4)], cls, cls, edge=(2, 3, 4)); g.ink = 0
		self.control (name, O (cx, cy, h), (0, 0, 1), .0018, rect (x0 - 1, y0 - 1, x1 + 1, y1 + 1, h))
		if lamp: u, v, a, b = LAMPS[lamp]; Grp ('Lamp' + name[3:], 'lit').quad (x0 + 1.2, y0 + 1.2, x1 - 1.2, y1 - 1.2, h + .1, ((u + 5) / LITN, (v + 5) / LITN, (u + a - 5) / LITN, (v + b - 5) / LITN))
	def alarm (self, name, cx, y, l, w, hh, cls, lamp, c, z=12, frame=True):
		x0, y0, x1, y1 = cx - w / 2, y, cx + w / 2, y + hh
		if frame: self.C.loft (rr (x0 - 4.5, y0 - 4.5, x1 + 4.5, y1 + 4.5, 1.8, 5), [(0, -.1)] + bev (0, 1.6, .4, 2) + [(1.7, 1.6), (2.0, 1.2), (2.0, -4)], 'steel', None, edge=(1, 2, 4)); self.hole (x0 - 1.4, y0 - 1.4, x1 + 1.4, y1 + 1.4, 1.2)
		self.cap_ (name, x0, y0, x1, y1, l, cls, z, 3.4, c, lamp, 8)
	def jewel (self, name, x, y, r=6):
		"""a small domed lens in a ring; Lamp...: its light"""
		C = self.C; C.loft (ci (x, y, r + 2.2, 28), [(0, -1.4), (0, .2), (.2, .4), (.9, .4), (1.2, -.2)], 'chrome', None, edge=(1, 2)); d = [(r / S * 0 + r * S * (1 - math.cos (a)), -.2 + 1.7 * math.sin (a)) for a in [math.pi / 2 * i / 6 for i in range (6)]]
		C.loft (ci (x, y, r, 28), d, 'jewel', 'jewel'); u, v, a, b = LAMPS['dot']; Grp ('Lamp' + name, 'lit').quad (x - r + .3, y - r + .3, x + r - .3, y + r - .3, 1.75, (u / LITN, v / LITN, (u + a) / LITN, (v + b) / LITN))
	# ---- knobs
	def knob (self, name, x, y, r=26.0, travel=270.0, labels=None, ticks=11):
		"""a fluted knob on a skirt, modelled at its middle (12 o'clock)"""
		f = r / 26.0; self.C.loft (ci (x, y, r + 2, 48), [(0, -.1), (0, .4), (.2, .6), (4 * f, .6)], 'steel', None, edge=(1,)); g = Grp (name); N = 112; q = 21.5 * f; fl = (16, .75 * f)
		g.ink = art (x, y, [('l', x, y - 18.8 * f, x, y - 10 * f, 2.6 * f ** .5, INK)]); e = 1 / S
		g.loft ([ci (x, y, r, N)] * 4 + [ci (x, y, q, N, fl)] * 7 + [ci (x, y, q, N)] * 4, [(0, .8), (0, 1.9), (.35, 2.4), (1.2 * f, 2.7), (0, 3.4), (.12, 6), (.25, 8.4), (.5, 9.1), (.95, 9.6), (1.45, 9.85), (1.95, 9.95), (5.2 * f, 9.95), (5.2 * f + .2, 9.45), (5.2 * f + .45, 9.45), (5.2 * f + .7, 9.75)],
			['knob'] * 11 + ['dark'] * 2 + ['alu'], 'alu', edge=(1, 2, 7, 8)); g.ink = 0
		for k in range (ticks):
			a = math.radians (-travel / 2 + travel * k / (ticks - 1)); big = k % ((ticks - 1) // 2) == 0; r0 = r + 5 * f + 1; r1 = r0 + (7 if big else 4.5) * f; self.line (x + r0 * math.sin (a), y - r0 * math.cos (a), x + r1 * math.sin (a), y - r1 * math.cos (a), w=1.7 * f ** .5 if big else 1.2)
		self.control (name, O (x, y, 0), (0, 0, -1), math.radians (travel), rect (x - r - 2, y - r - 2, x + r + 2, y + r + 2, 8))
	def rotary (self, name, x, y, marks, r=25.0, l='', ty=None):
		"""a selector with a bar handle, modelled at its first position; marks: (degrees from 12 o'clock, legend)"""
		if l: self.t (x, ty if ty else y - 62, l, 15)
		for an, m in marks:
			a = math.radians (an); sx, sy = math.sin (a), -math.cos (a); ex, ey = x + (r + 16) * sx, y + (r + 16) * sy; self.line (x + (r + 6) * sx, y + (r + 6) * sy, ex, ey)
			if abs (an) < 12: self.t (x, ey - 5, m, 11.5)
			else: d = 1 if an > 0 else -1; self.line (ex, ey, ex + 9 * d, ey); self.t (ex + 13 * d, ey + 4, m, 11.5, an='l' if d > 0 else 'r')
		self.C.loft (ci (x, y, r + 3, 56), [(0, -.1), (0, .5), (.25, .7), (4, .7)], 'steel', None, edge=(1,)); g = Grp (name); turn_ = rotz (x, y, marks[0][0]); N = 96; H = 13.0
		g.loft (ci (x, y, r, N, (24, .35)), [(0, .9), (0, 3.6), (.2, 4.4), (.7, 4.9)], 'knob', None, edge=(1, 2)); g.loft (ci (x, y, r, N), [(.7, 4.9), (3.2, 5.3)], 'knob', 'knob')          # (the skirt, milled at its rim)
		w = 7.2 * r / 25; (px, py, _), (qx, qy, _) = turn_ ((x, y - r + 1, 0)), turn_ ((x, y - r * .30, 0)); g.ink = art (x, y, [('l', px, py, qx, qy, 3.0, '#ffffff')]); m = {}
		g.loft ([rr (x - w * k, y - r - 1.5 * k, x + w * k, y + r - 1.0, w * S * .8 * k, 6) for k in (1.25, 1.08, 1.0, .98, .96, .96, .96, .96, .96)], [(0, 5.0), (0, 5.8), (0, 7.0), (0, H - 1.2), *bev (0, H, 1.2, 4)], 'knob', 'knob', edge=(4, 5, 6, 7), xf=turn_, m=m)
		g.ink = 0; self.control (name, O (x, y, 0), (0, 0, -1), math.radians (marks[-1][0] - marks[0][0]), rect (x - r - 3, y - r - 4, x + r + 3, y + r + 3, 10), len (marks))
	def wheel (self, name, cx, cy, w, h, R=40.0, T=68):
		"""a thumbwheel: a knurled drum behind its window, along the longer side of it"""
		hor = w > h; a2, b2 = (w / 2, h / 2) if hor else (h / 2, w / 2); self.hole (cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, .8, 3, -13, .5)
		self.C.loft (rr (cx - w / 2 - 3.5, cy - h / 2 - 3.5, cx + w / 2 + 3.5, cy + h / 2 + 3.5, 1.6, 5), [(0, -.1)] + bev (0, .9, .35, 2) + [(1.8, .9), (2.15, .5), (2.15, -3)], 'collar', None, edge=(1, 2, 4)); g = Grp (name); hc = -math.sqrt (R * R - (a2 * S) ** 2) * .97 - 1.0; k = 6
		if R + hc > 7.5: hc = 7.5 - R
		def ring (d, b):
			out = []
			for i in range (T * k):
				t = 2 * math.pi * (i + .5) / (T * k); f = (i % k + .5) / k; q = R - d - (1.15 if f < .34 else 0.0); u = q * math.sin (t) / S          # (a square tooth, its corners softened by the normals)
				out.append ((cx + u, cy + b, hc + q * math.cos (t)) if hor else (cx - b, cy + u, hc + q * math.cos (t)))
			return out
		hw = b2 - 1.4; L = [ring (d, y) for d, y in ((1.4, -hw), (.35, -hw + 1.0), (0, -hw + 2.4), (0, hw - 2.4), (.35, hw - 1.0), (1.4, hw))]; m = {}; ix = [[g._i (m, p) for p in l] for l in L]
		for a in range (5):
			for i in range (T * k): j = (i + 1) % (T * k); g.f.append (([ix[a][i], ix[a][j], ix[a + 1][j], ix[a + 1][i]][::-1], CLS['wheel'], int (a != 2 or i % k in (1, 5)), 0))
		self.control (name, O (cx, cy, hc), (0, 1, 0) if hor else (1, 0, 0), 2 * math.pi, rect (cx - w / 2 - 2, cy - h / 2 - 2, cx + w / 2 + 2, cy + h / 2 + 2, 4)); self.steps = getattr (self, 'steps', {}); self.steps[name] = 2 * math.pi / T
	# ---- glass
	def glass (self, x0, y0, x1, y1, h=-.5): (Grp.all.get ('Glass') or Grp ('Glass', 'glass')).quad (x0, y0, x1, y1, h)
	def display (self, name, x0, y0, x1, y1, h=-1.3, k=None): self.disp.append ((name, x0, y0, x1, y1, h, k))
	def window (self, name, x0, y0, x1, y1, w=3.2, top=1.0, k=None, own=False):
		"""a frame round a sunk window: black behind, the display, the glass"""
		self.hole (x0 - 1, y0 - 1, x1 + 1, y1 + 1, .8, 3, -4)
		self.C.loft (rr (x0 - w, y0 - w, x1 + w, y1 + w, 1.5, 5), [(0, -.1)] + bev (0, top, .45, 2) + [(w * S - .55, top), (w * S - .1, top - .5), (w * S, -1.6)], 'collar', 'black', edge=(1, 2, 4)); self.glass (x0, y0, x1, y1)
		if name: self.display (name, x0 + 1, y0 + 1, x1 - 1, y1 - 1, k=k)
	def bezel (self, x0, y0, x1, y1, w=10.5):
		"""a big display's raised frame, its inner side sloping down to the glass at x0 .. y1"""
		self.hole (x0 - 6, y0 - 6, x1 + 6, y1 + 6, 2, 4); self.C.loft (rr (x0 - w, y0 - w, x1 + w, y1 + w, 3.2, 6), [(0, -.1)] + bev (0, 2.4, .9, 3) + [(4.0, 2.4), (4.5, 2.1), (6.3, -.6), (6.5, -1.7)], 'bezel', 'black', edge=(1, 2, 3)); self.glass (x0, y0, x1, y1, -.6)
	def steel (self, x, y, w, h, wx, wy, ww, wh, name, ops=()):
		"""an instrument's frame of painted steel with cut corners, its faces falling to the window"""
		def oc (x0, y0, x1, y1, k):
			def f (d): e = d / S; a, b, c, g = x0 + e, y0 + e, x1 - e, y1 - e; q = max (.05, k - .586 * e); return [(c, g - q), (c - q, g), (a + q, g), (a, g - q), (a, b + q), (a + q, b), (c - q, b), (c, b + q)]
			return f
		o = oc (x, y, x + w, y + h, 16); i = lambda e: oc (wx - e, wy - e, wx + ww + e, wy + wh + e, 1.0 + e * .2); C = self.C; self.hole (wx - 2, wy - 2, wx + ww + 2, wy + wh + 2, .8, 3)
		C.ink = art (x + w / 2, y + h / 2, ops) if ops else 0
		C.loft ([o, o, o, o, o, i (4.5), i (3.5), i (.8), i (.4), i (0)], [(0, -.1), *bev (0, 3.4, .5, 2), (1.6, 3.6), (0, 2.0), (0, 2.2), (0, 2.2), (0, 1.8), (0, -1.6)], ['steelb'] * 7 + ['collar'] * 2, 'black', edge=(1, 2, 6, 7)); C.ink = 0
		self.glass (wx, wy, wx + ww, wy + wh); self.display (name, wx + .5, wy + .5, wx + ww - .5, wy + wh - .5)
	def mfd (self, k, x, y, z=330.0):
		"""a multifunction display: MfdLDisplay ..., its side keys MfdLL1..6 and MfdLR1..6 with their labels as displays, MfdLPwr/Sel/Mnu"""
		self.bezel (x, y, x + z, y + z); [self.screw (a, b, 9, c) for a, b, c in ((x - 26, y + 4, 60), (x + z + 26, y + 4, 20), (x - 26, y + z + 20, 100), (x + z + 26, y + z + 20, 40))]; Grp ('Mfd%sDisplay' % k, 'mfd').quad (x, y, x + z, y + z, -1.6)
		for s, bx in (('L', x - 28), ('R', x + z + 30)):
			for i in range (6):
				yy = y + 44 + i * 48.8; n = 'Mfd%s%s%d' % (k, s, i + 1); self.key (n, bx, yy - 12, 30, 24, collar=False); self.display ('Label' + n, bx - 11.6, yy - 7.5, bx + 11.6, yy + 7.5, 4.2, 4)
				a = x - 8.1 if s == 'L' else x + z + 5; self.line (a, yy, a + 3.1, yy, w=2.2, h=2.4)          # (ticks: from the keys to the glass, on the frame)
		for n, bx, c in (('Pwr', x + 26, '#ff4a3c'), ('Sel', x + z - 64, KEYW), ('Mnu', x + z - 22, KEYW)): self.key ('Mfd%s%s' % (k, n), bx, y + z + 16, 36, 22, n.upper (), 12, c, False)
	def breaker (self, name, x, y, l):
		"""a circuit breaker: a black button in its nut, modelled in; out, it shows the white band of its stem"""
		self.nut (x, y, 14.5); self.C.loft (ci (x, y, 10.2, 32), [(0, 2.4), (0, 3.6), (.25, 3.9), (1.0, 3.9), (1.2, 3.4), (1.2, 0)], 'chrome', 'black', edge=(1, 2)); g = Grp (name)
		g.loft (ci (x, y, 7.0, 32), [(0, -3.0), (0, 3.3)], 'white', None); g.loft ([ci (x, y, 7.4, 32)] * 8, [(0, 3.3), (0, 5.0), *bev (0, 6.2, .9, 4), (2.6, 5.7)][:8], 'knob', 'knob', edge=(2, 3, 4)); self.t (x, y + 28, l, 10.5); self.control (name, O (x, y, 6), (0, 0, 1), .0045, rect (x - 15, y - 15, x + 15, y + 15, 6))
	# ---- the end: plates cut, displays, wear and lettering laid on
	def finish (self, scale=1.5, small=2.0):
		for p in self.plates: p.make ()
		self.places = []; q = sorted (self.disp, key=lambda d: (d[2] - d[4]) * (d[6] or (small if (d[3] - d[1]) * (d[4] - d[2]) < 45000 else scale))); W = H = 512
		while True:          # (shelves in the smallest texture that holds them)
			u = v = row = 0; out = []; ok = True
			for d in q:
				k = d[6] or (small if (d[3] - d[1]) * (d[4] - d[2]) < 45000 else scale); w, h = round ((d[3] - d[1]) * k), round ((d[4] - d[2]) * k)
				if u + w > W: u, v, row = 0, v + row + 2, 0
				if u + w > W or v + h > H: ok = False; break
				out.append ((d, u, v, u + w, v + h)); u += w + 2; row = max (row, h)
			if ok: break
			if W <= H: W *= 2
			else: H *= 2
			if W > 2048: raise ValueError ('the displays do not fit 2048 x 2048')
		self.dyn = (W, H)
		if out: g = Grp ('Displays', 'dyn')
		for d in self.disp:
			d, a, b, c, e = next (o for o in out if o[0] is d); self.places.append ((d[0], a, b, c, e)); g.quad (*d[1:5], d[5], (a / W, b / H, c / W, e / H))
		y0 = self.tall; Grp ('Wear', 'wear').quad (0, y0, 1920, self.foot, .03)
		# the lettering: a quad a word (equal words painted once) and one a stroke
		g = Grp ('Ink', 'ink'); cell = {}; todo = []
		for o in self.ink:
			k = ('t', *o[3:8]) if o[0] == 't' else ('l', *o[5:7])
			if k not in cell: cell[k] = None; s = o[3] if o[0] == 't' else None; todo.append ((k, math.ceil ((width (o[3], o[4], o[6]) + 3) * TPX), math.ceil (o[4] * 1.35 * TPX)) if s else (k, 16, math.ceil ((o[5] + 2) * TPX)))
		todo.sort (key=lambda t: (-t[2], -t[1])); W, H = 1024, 512
		while True:
			u = v = row = 0; ok = True
			for k, w, h in todo:
				if u + w + 2 > W: u, v, row = 0, v + row + 2, 0
				if u + w + 2 > W or v + h > H: ok = False; break
				cell[k] = (u, v, w, h); u += w + 2; row = max (row, h)
			if ok: break
			if W <= H: W *= 2
			else: H *= 2
		self.inkn = (W, H); self.cells = [(k, *c) for k, c in cell.items ()]
		for o in self.ink:
			if o[0] == 't':
				u, v, w, h = cell[('t', *o[3:8])]; ww, hh = w / TPX, h / TPX; x = o[1] - {'m': ww / 2, 'l': 1.5, 'r': ww - 1.5}[o[5]]; g.quad (x, o[2] - o[4], x + ww, o[2] - o[4] + hh, o[8] + .06, (u / W, v / H, (u + w) / W, (v + h) / H))          # (the base line is z under its cell's upper edge)
			else:
				u, v, w, h = cell[('l', *o[5:7])]; x0, y0, x1, y1, lw = o[1:6]; L = math.hypot (x1 - x0, y1 - y0) or 1; dx, dy = (x1 - x0) / L, (y1 - y0) / L; e = lw * .5; b = h / TPX / 2; i = len (g.v); z = o[7] + .06
				g.v += [(x + dx * s * e + dy * t * b, y + dy * s * e - dx * t * b, z) for x, y, s, t in ((x0, y0, -1, 1), (x1, y1, 1, 1), (x1, y1, 1, -1), (x0, y0, -1, -1))]; g.f.append (([i, i + 3, i + 2, i + 1], CLS['lens'], 0, 0)); g.uvq = g.uvq or {}
				for j, t in zip (range (i, i + 4), (((u + 4) / W, v / H), ((u + 12) / W, v / H), ((u + 12) / W, (v + h) / H), ((u + 4) / W, (v + h) / H))): g.uvq[j] = t

LITN = 1024          # the lamps' texture: the keys' hatched bar above, then (left, top, width, height)
LAMPS = {'warning': (0, 72, 368, 176), 'caution': (376, 72, 368, 176), 'dot': (752, 72, 128, 128), 'scram': (0, 256, 352, 352), 'hold': (360, 256, 384, 192)}
