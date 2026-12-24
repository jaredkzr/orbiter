# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's engine bells and thruster ports: their dressing (run inside Blender, from dgv_mech.py).

A small mesh builder (points and faces, Orbiter frame: x right, y up, z forward, metres), the manifolds, feeds,
hoops and gimbal jacks round a bell, and the liner, injector and bolts of a thruster port. dgv_kit.Kit.absorb
takes the result over in one finish."""

import math
from mathutils import Vector

def V (p): return Vector (p)

def frame (ax, hint=None):
	"""two unit vectors square to ax (and to each other); the first as near `hint` as it can be"""
	ax = Vector (ax).normalized ()
	h = Vector (hint) if hint is not None else (Vector ((1, 0, 0)) if abs (ax.x) < 0.9 else Vector ((0, 1, 0)))
	u = h - ax * h.dot (ax)
	if u.length < 1e-6:
		h = Vector ((0, 1, 0)) if abs (ax.y) < 0.9 else Vector ((0, 0, 1)); u = h - ax * h.dot (ax)
	u.normalize ()
	return u, ax.cross (u)

class Bld:
	"""a mesh in the making (Orbiter frame)"""

	def __init__ (self): self.v = []; self.f = []

	def _ring (self, c, u, w, r, n, ph=0.0):
		i0 = len (self.v)
		for k in range (n):
			a = 2 * math.pi * (k + ph) / n
			self.v.append (c + (u * math.cos (a) + w * math.sin (a)) * r)
		return list (range (i0, i0 + n))

	def _band (self, a, b):
		n = len (a)
		for k in range (n): self.f.append ((a[k], b[k], b[(k + 1) % n], a[(k + 1) % n]))

	def lathe (self, a, b, prof, n=12, caps=True, hint=None, ph=0.0):
		"""a turned part from a to b: prof = [(radius, fraction of the way)]; fractions may pass 0..1"""
		a = V (a); b = V (b); ax = b - a
		u, w = frame (ax, hint)
		rings = [self._ring (a + ax * t, u, w, r, n, ph) for r, t in prof]
		for p, q in zip (rings, rings[1:]): self._band (p, q)
		if caps:
			self.f.append (tuple (rings[0][::-1])); self.f.append (tuple (rings[-1]))
		return self

	def tube (self, a, b, r, n=10, hint=None): return self.lathe (a, b, [(r, 0.0), (r, 1.0)], n, hint=hint)

	def ringwall (self, a, b, r0, r1, n=24, hint=None, open=None):
		"""a hollow ring (a washer with length): inner radius r0, outer r1, from a to b"""
		a = V (a); b = V (b); ax = b - a
		u, w = frame (ax, hint)
		R = [self._ring (a, u, w, r0, n), self._ring (a, u, w, r1, n), self._ring (b, u, w, r1, n), self._ring (b, u, w, r0, n)]
		for i, (p, q) in enumerate (zip (R, R[1:] + R[:1])):          # (open: the bands left out where they cannot be seen: 0 end a, 1 outside, 2 end b, 3 inside)
			if i not in (open or ()): self._band (p, q)
		return self

	def ball (self, c, r, n=10, m=6):
		c = V (c)
		prof = [(r * math.sin (math.pi * (j + 0.5) / m), 0.5 - 0.5 * math.cos (math.pi * (j + 0.5) / m)) for j in range (m)]
		return self.lathe (c - Vector ((0, r, 0)), c + Vector ((0, r, 0)), prof, n)

	def pipe (self, pts, r, n=8, bend=None):
		"""a pipe through the points; corners rounded with radius `bend` (default 2.5 r)"""
		pts = [V (p) for p in pts]
		bend = 2.5 * r if bend is None else bend
		path = [pts[0]]
		for p0, p1, p2 in zip (pts, pts[1:], pts[2:]):
			d0 = (p0 - p1); d1 = (p2 - p1)
			l0, l1 = d0.length, d1.length
			if l0 < 1e-6 or l1 < 1e-6: path.append (p1); continue
			d0 /= l0; d1 /= l1
			ang = d0.angle (d1)
			if ang > math.pi - 0.05 or bend <= 0: path.append (p1); continue
			t = min (bend / math.tan (ang / 2), 0.45 * l0, 0.45 * l1)
			a = p1 + d0 * t; b = p1 + d1 * t
			for k in range (4):
				s = k / 3
				path.append (a * (1 - s) ** 2 + p1 * 2 * s * (1 - s) + b * s ** 2)
		path.append (pts[-1])
		# (rings square to the path, carried along without twist)
		u = None; rings = []
		for i, p in enumerate (path):
			d = (path[min (i + 1, len (path) - 1)] - path[max (i - 1, 0)]).normalized ()
			if u is None: u, w = frame (d)
			else:
				u = (u - d * u.dot (d)).normalized (); w = d.cross (u)
			rings.append (self._ring (p, u, w, r, n))
		for p, q in zip (rings, rings[1:]): self._band (p, q)
		self.f.append (tuple (rings[0][::-1])); self.f.append (tuple (rings[-1]))
		return self

	def prism (self, poly, t):
		"""a flat plate: the outline `poly` (points in one plane, in order) made t thick (a vector)"""
		poly = [V (p) for p in poly]; t = V (t); n = len (poly); i = len (self.v)
		self.v += [p - t / 2 for p in poly] + [p + t / 2 for p in poly]
		self.f.append (tuple (range (i + n - 1, i - 1, -1))); self.f.append (tuple (range (i + n, i + 2 * n)))
		for k in range (n): self.f.append ((i + k, i + (k + 1) % n, i + n + (k + 1) % n, i + n + k))
		return self

	def link (self, a, b, ra, rb, t, up, n=4):
		"""a flat link in the plane square to `t` (a vector: its thickness): round eyes of radius ra at a and rb at b"""
		a = V (a); b = V (b); d = (b - a).normalized (); tn = V (t).normalized ()
		s = tn.cross (d).normalized ()
		poly = []
		for k in range (n + 1):
			an = math.pi / 2 + math.pi * k / n
			poly.append (a + (d * math.cos (an) + s * math.sin (an)) * ra)
		for k in range (n + 1):
			an = -math.pi / 2 + math.pi * k / n
			poly.append (b + (d * math.cos (an) + s * math.sin (an)) * rb)
		return self.prism (poly, t)

	def torus (self, c, ax, R, r, n=24, m=8, a0=0.0, a1=None, hint=None):
		"""a ring of round section about c (axis ax); a0..a1 [rad] for an arc of it (capped)"""
		c = V (c); ax = V (ax).normalized ()
		u, w = frame (ax, hint)
		full = a1 is None
		k = n if full else max (2, int (round (n * abs (a1 - a0) / (2 * math.pi))))
		rings = []
		for i in range (k if full else k + 1):
			an = 2 * math.pi * i / n if full else a0 + (a1 - a0) * i / k
			rad = u * math.cos (an) + w * math.sin (an)
			rings.append (self._ring (c + rad * R, rad, ax, r, m))
		for p, q in zip (rings, rings[1:] + (rings[:1] if full else [])):
			if q is not p: self._band (p, q)
		if not full: self.f.append (tuple (rings[0][::-1])); self.f.append (tuple (rings[-1]))
		return self

def bell_r (E, t):
	"""the bell's outer radius at t (0 at the throat, 1 at the exit)"""
	return 0.22 + (E['exit_r'] - 0.22) * (1 - (1 - t) ** 2) ** 0.75

def bells (E):
	"""the right-hand bell's dressing"""
	b = Bld ()
	C = Vector ((E['x'], E['y'], 0)); Z = Vector ((0, 0, 1))
	ln = E['exit'] - E['throat']
	def at (t, deg, off=0.0):
		a = math.radians (deg); R = bell_r (E, t) + off
		return C + Vector ((R * math.cos (a), R * math.sin (a), E['throat'] + ln * t))
	# the coolant manifold round the rim and its ring at the throat, two feeds down the bell between them
	b.torus (C + Z * (E['throat'] + ln * 0.945), Z, bell_r (E, 0.945) + 0.03, 0.022, 32, 6)
	b.torus (C + Z * (E['throat'] + ln * 0.13), Z, bell_r (E, 0.13) + 0.03, 0.017, 24, 6)
	for deg in (70, 250):
		b.pipe ([at (0.13 + 0.815 * k / 9, deg, 0.034) for k in range (10)], 0.012, 5, bend=0)
		for t in (0.13, 0.945): b.lathe (at (t, deg, 0.034) - Z * 0.025, at (t, deg, 0.034) + Z * 0.025, [(0.018, 0.0), (0.018, 1.0)], 8)
	# three stiffening hoops round the bell
	for t in (0.336, 0.58, 0.82):
		z = E['throat'] + ln * t
		b.ringwall (C + Z * (z + 0.014), C + Z * (z - 0.014), bell_r (E, t - 0.012) - 0.006, bell_r (E, t + 0.012) + 0.012, 40, open=(3,))
	# the gimbal's four jacks, from the fairing's tail ring to lugs on the bell's first hoop
	for deg in (45, 135, 225, 315):
		a = math.radians (deg); e = Vector ((math.cos (a), math.sin (a), 0))
		p0 = C + e * 0.455 + Z * -7.285; p1 = at (0.336, deg, 0.045)
		b.lathe (p0, p1, [(0.012, 0.0), (0.012, 0.05), (0.027, 0.08), (0.027, 0.52), (0.031, 0.53), (0.031, 0.58), (0.013, 0.60), (0.013, 0.93), (0.02, 0.95), (0.02, 1.0)], 8)
		t = Z.cross (e)
		for s in (1, -1): b.link (p1 + t * (0.016 * s), p1 - e * 0.04 + t * (0.016 * s), 0.02, 0.022, t * 0.008, Z)
		b.tube (p1 - t * 0.026, p1 + t * 0.026, 0.008, 6)
		b.ball (p0, 0.024, 6, 4)
	return b

def rcs (ports, ray):
	"""the thruster ports' liners, injector faces and flange bolts. ports: [(centre, normal)]; ray (o, d): the fixed skin"""
	b = Bld ()
	for p, n in ports:
		p = V (p); n = V (n).normalized ()
		u, w = frame (n)
		for k in range (6):
			a = 2 * math.pi * (k + 0.5) / 6; e = u * math.cos (a) + w * math.sin (a)
			h, hn = ray (p + e * 0.122 + n * 0.08, -n)
			if h is None: continue
			if hn.dot (n) < 0: hn = -hn
			b.lathe (h - hn * 0.001, h + hn * 0.004, [(0.0065, 0.0), (0.0065, 1.0)], 5); del b.f[-2]
		# (the nozzle's liner: a ring where the lip ends, and the injector's face at the throat)
		b.ringwall (p - n * 0.034, p - n * 0.026, 0.050, 0.0615, 12, open=(0, 1))
	return b
