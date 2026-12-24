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

def bells (k, E):
	"""the right-hand bell's dressing, into a dgv_kit.Kit: the tube wall over its outside, the hoops brazed on it, the manifolds with their
	joints, the feeds, the rolled exit, the gimbal's actuators"""
	C = Vector ((E['x'], E['y'], 0)); Z = Vector ((0, 0, 1)); X = Vector ((1, 0, 0)); Y = Vector ((0, 1, 0))
	ln = E['exit'] - E['throat']; W = .0045          # (W: how far the tube wall lies over the bell's own skin, whose 48 flats it hides)
	zt = lambda t: E['throat'] + ln * t
	rad = lambda deg: X * math.cos (math.radians (deg)) + Y * math.sin (math.radians (deg))
	def at (t, deg, off=0.0): return C + rad (deg) * (bell_r (E, t) + W + off) + Z * zt (t)
	T = [.03, .07, .13, .21, .31, .42, .54, .68, .83, .985]
	k.turn (C, Z, [(bell_r (E, t) + W, zt (t)) for t in T], 72, 'jacket', exact=True)
	re = bell_r (E, 1.0); z1 = E['exit']
	k.turn (C, Z, [(re + W - .001, z1 + .024), (re + .022, z1 + .024), (re + .021, z1 - .004), (re + .008, z1 - .010), (re - .024, z1 - .008), (re - .0275, z1 + .014)], 72, 'pale', exact=True)          # (the rolled exit)
	# --- the stiffening hoops: a hat section with feet brazed to the tubes, joined by a clamp
	for t in (.336, .58, .82):
		z = zt (t); r = lambda dz: bell_r (E, (z + dz - E['throat']) / ln) + W
		k.turn (C, Z, [(r (.021) + .0010, z + .021), (r (.012) + .0036, z + .012), (r (.008) + .0165, z + .008), (r (-.008) + .0165, z - .008), (r (-.012) + .0036, z - .012), (r (-.021) + .0010, z - .021)], 44, 'pale', exact=True)
		for deg in (22, 202):          # (its two halves' joint: lugs and a bolt)
			d = rad (deg); s = Z.cross (d); q = C + d * (r (0) + .020) + Z * z
			for w in (1, -1): k.box (q + s * w * .013, (.026, .009, .020), 'pale', u=d, v=s, ch=0)
			k.cyl (q - s * .030, q + s * .030, .0045, 8, 'steel'); k.turn (q + s * .018, s, [(.0085, 0), (.0085, .007), (0, .007)], 6, 'steel', exact=True); k.turn (q - s * .018, -s, [(.0085, 0), (.0085, .007), (0, .007)], 6, 'steel', exact=True)
	# --- the coolant manifolds: round the rim and round the throat, each on saddles, welded from arcs
	for t, R, n, m, joints in ((.945, .0215, 48, 12, 4), (.130, .0165, 36, 8, 2)):
		r0 = bell_r (E, t) + .031; z = zt (t); c = C + Z * z
		k.turn (c, Z, [(r0 + R * math.cos (2 * math.pi * i / 8), R * math.sin (2 * math.pi * i / 8)) for i in range (8)], n, 'pale', closed=True, exact=True)
		for i in range (joints):          # (weld beads)
			a = 360 * (i + .5) / joints + 9; d = rad (a); k.band (c + d * r0, Z.cross (d), R - .001, R + .0018, -.0025, .0025, 10, 'steel')
		for i in range (m):
			a = 360 * i / m + 4; d = rad (a); s = Z.cross (d); b = bell_r (E, t) + W
			k.plate ([(b - .004, -.020), (b - .004, .020), (r0 - R * .2, R * .95), (r0 + R * .55, R * .75), (r0 + R * .1, .0), (r0 + R * .55, -R * .75), (r0 - R * .2, -R * .95)], c, d, Z, .005, 'pale')
	# --- two feeds down the bell between them, on standoffs, with a flanged joint and a bellows for the heat's growth
	for deg in (70, 250):
		q = [at (.13 + .815 * i / 14, deg, .0275) for i in range (15)]; k.pipe (q[:3] + q[4::2] + q[-1:], .0125, 10, 'pale', bend=0, caps=False)
		for t in (.13, .945):
			c = at (t, deg, .0275); k.turn (c - Z * .034, Z, [(.0125, 0), (.0190, .006), (.0190, .062), (.0125, .068)], 12, 'pale', exact=True)
		for j, h in ((3, 1), (10, 0)):
			a, b = q[j], q[j + 1]; d = (b - a).normalized (); c = (a + b) / 2
			if h: k.turn (c - d * .010, d, [(.0125, 0), (.0225, .0005), (.0225, .0195), (.0125, .020)], 14, 'pale', exact=True); k.bolts (c + d * .010, d, .0175, 6, .0036, .0035, 'steel'); k.bolts (c - d * .010, -d, .0175, 6, .0036, .0035, 'steel')
			else: k.turn (c - d * .030, d, [(.0125, 0)] + [(.0185 if i % 2 else .0145, .004 + .0074 * i) for i in range (8)] + [(.0125, .060)], 10, 'steel', exact=True)
		for t in (.25, .44, .68, .76): c = at (t, deg, .0275); d = rad (deg); s = Z.cross (d); k.box (c - d * .012, (.012, .030, .016), 'pale', u=d, v=s, ch=0); k.band (c - Z * .008, Z, .0127, .0155, 0, .016, 14, 'steel', inner=False)
	# --- instrument leads: a thin conduit with its probes
	q = [at (.14 + .66 * i / 10, 128, .0045) for i in range (11)]; k.pipe (q, .0036, 6, 'steel', bend=0)
	for t in (.27, .47, .70): c = at (t, 128, .004); d = rad (128); s = Z.cross (d); k.pipe ([c, c + s * .030, c + s * .050 - d * .003], .0028, 5, 'steel', bend=.01); k.turn (c + s * .050 - d * .006, d, [(.0075, 0), (.0075, .009), (.0045, .010), (.0045, .017), (0, .017)], 6, 'brass', exact=True)
	# --- the gimbal's four actuators, from the fairing's tail ring to lugs on the bell's first hoop
	for deg in (45, 135, 225, 315):
		e = rad (deg); t = Z.cross (e); p0 = C + e * .455 + Z * -7.285; p1 = at (.336, deg, .0405); d = (p1 - p0).normalized (); L = (p1 - p0).length; n = d.cross (t).normalized ()
		k.turn (p0, -d, [(0, -.019), (.014, -.013), (.0195, 0), (.014, .013)], 10, 'steel', exact=True)
		k.turn (p0, d, [(.0110, .010), (.0225, .026, 'steel'), (.0215, .046, 'seal'), (.0270, .048, 'alu'), (.0270, .064, 'alu'), (.0245, .065, 'alu'), (.0245, L * .50, 'dark'), (.0275, L * .50 + .001, 'alu'), (.0275, L * .50 + .015, 'alu'), (.0165, L * .50 + .024, 'alu'), (.0118, L * .50 + .026, 'seal'), (.0118, L - .020, 'chrome'), (.0140, L - .012, 'steel')], 12, 'alu', exact=True)
		k.eye (p1, t, .0175, .018, 'steel')
		m = p0 + d * .072 + n * .030; k.turn (m, d, [(0, 0), (.0135, 0), (.0150, .002), (.0150, .040), (.0135, .042), (.0100, .043), (.0100, .052), (0, .052)], 10, 'dark')          # (its motor alongside)
		k.box (p0 + d * .093 + n * .014, (.030, .022, .018), 'alu', u=d, v=n, ch=0)
		for s in (1, -1): k.plate ([(-.024, -.022), (-.030, -.034), (.030, -.034), (.024, -.022), (.0175, .008), (.010, .0165), (-.010, .0165), (-.0175, .008)], p1 + t * (.0135 * s), Z, e, .0065, 'pale')
		k.cyl (p1 - t * .020, p1 + t * .020, .0075, 10, 'steel'); k.turn (p1 + t * .017, t, [(.0125, 0), (.0125, .007), (.0065, .007), (.0065, .012), (0, .012)], 6, 'steel', exact=True); k.turn (p1 - t * .017, -t, [(.0125, 0), (.0125, .005), (0, .005)], 6, 'steel', exact=True)

def rcs (k, ports, ray):
	"""the thruster ports: a coated nozzle with its lip and the injector's face, the flange's screws. ports: [(centre, normal)]; ray (o, d): the fixed skin"""
	for p, n in ports:
		p = V (p); n = V (n).normalized ()
		u, w = frame (n)
		for i in range (4):
			a = 2 * math.pi * (i + .5) / 4; e = u * math.cos (a) + w * math.sin (a)
			h, hn = ray (p + e * .1185 + n * .08, -n)
			if h is None: continue
			if hn.dot (n) < 0: hn = -hn
			k.turn (h, hn, [(.0074, .0), (.0064, .0024), (0, .0024)], 6, 'steel', exact=True)
		# (the nozzle proper stands inside the port's cone: its lip, wall, throat and the injector behind it)
		k.turn (p, n, [(.0606, -.0070), (.0565, -.0058), (.0480, -.040), (.0170, -.106), (.0190, -.116, 'dark'), (0, -.116, 'black')], 16, 'nozzle', exact=True)
