# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Landing leg: a deployable A-frame leg with an over-centre folding brace,
in two sizes (large, for 3 m stages; small, for 2 m landers).

Built as deployable gear is: a strongback plate bolted to the host carries
two hinge clevises low down (the main hinge H1) and one lug high up (H2).
The main leg is an A-frame of two carbon tubes bonded into machined end
fittings, meeting in an apex block that carries the shock strut (barrel,
polished piston) and, on a ball joint, the dished foot pad. A two-link brace
(an upper fork from H2, a lower bar pinned to a clevis on the frame's cross
tube at C) folds flat along the host under the stowed frame and stands in
line, on its stop plate, when the leg is down. A rotary actuator at H2
drives the upper link; an uplock hook on the plate holds a roller on the
frame's lower cross tube.

The mechanism is planar (the part's y-z plane) and worked out here
(Linkage): the frame turns linearly with the animation state, the links'
angles come from two-link inverse kinematics, given to the game as rotations
over consecutive ranges of the state (PIECES of them, the knots put where
the knee's two halves would part most).

A baked part: one family sheet per size (leg_l, leg_s).
"""

import math
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'leg', 'title': 'Landing leg', 'category': 'Ground', 'class': 'hero',
	'surface': 'attach',
	'makes': {
		'touchdown': {'point': 'foot', 'when': 'anim:deploy >= 1'},
		'animation': {'id': 'deploy', 'initial': 1, 'start': 1, 'duration': 5.0, 'sound': 'gear'},
		'action': {'id': 'gear', 'label': 'Landing legs up/down', 'key': 'G', 'do': {'toggle': 'deploy'}, 'event': 'GEAR', 'once': True},
	},
}

# what the construction and the surfaces were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Lander on its legs in assembly: bare metal struts, telescoping primary strut, dished pads', 'https://images.nasa.gov/details/PIA22572'),
	('Lander leg test article: machined joints, hinge fittings, tubular links', 'https://images.nasa.gov/details/PIA26010'),
	('Lunar module on the surface: primary strut, folding side braces, pads', 'https://images.nasa.gov/details/as11-40-5927'),
	('Lunar module footpad on the surface: dished pad, ball joint, dust', 'https://images.nasa.gov/details/as11-40-5917'),
	('Lunar module in flight with its gear down: struts and braces in line', 'https://images.nasa.gov/details/as9-21-3199'),
	('Surveyor footpad on the lunar soil', 'https://images.nasa.gov/details/PIA02978'),
]

PIECES = 12      # pieces of each link's rotation over the animation
KNEE_TOL = 0.005 # the knee's two halves stay this close [m]

def sizes ():
	return [
		{'id': 'l', 'title': 'Large', 'for': 3.0,
			'_p': dict (W=0.25, z0=-0.70, z1=0.90, H1=(0.175, -0.52), H2z=0.75, sole=(2.5, -4.0), hb=0.12, padR=0.27, Bs_y=0.24, c=2.0, e=0.12,
				xh=0.195, rs=0.050, ta=3.0, xa=0.072, rbar=0.078, rpis=0.048, tb=3.52, lugt=0.016, bd=0.070, ux=0.052, ut=0.020, lt=0.040, rpin=0.022,
				tx=0.50, rx=0.028, bolt=0.011, ract=0.045, ystow=0.60, mload=5000.0, defl=0.04)},
		{'id': 's', 'title': 'Small', 'for': 2.0,
			'_p': dict (W=0.15, z0=-0.40, z1=0.50, H1=(0.136, -0.30), H2z=0.40, sole=(1.4, -2.2), hb=0.09, padR=0.19, Bs_y=0.182, c=1.10, e=0.088,
				xh=0.112, rs=0.036, ta=1.52, xa=0.052, rbar=0.058, rpis=0.037, tb=1.84, lugt=0.013, bd=0.056, ux=0.040, ut=0.016, lt=0.030, rpin=0.017,
				tx=0.33, rx=0.021, bolt=0.009, ract=0.034, ystow=0.45, mload=1250.0, defl=0.03)},
	]

ALU = pl.zone ('base_metal', (0.80, 0.81, 0.83), 'alu', wear=0.25, dirt=0.55)
ALODINE = pl.zone ('base_steel', (1.22, 1.04, 0.60), 'alodine', wear=0.5, dirt=0.4, rough=-0.1, metal=0.9, bump=0.5)
PAINT = pl.zone ('base_paint', (0.80, 0.81, 0.80), 'paint', wear=0.8, dirt=0.65)
CARBON = pl.zone ('base_composite', (1.0, 1.0, 1.0), 'carbon', dirt=0.4)
STEEL = pl.zone ('base_steel', (0.72, 0.72, 0.75), 'steel', dirt=0.7, dirt_col=(0.03, 0.025, 0.02))
CHROME = pl.zone ('base_metal', (0.97, 0.97, 0.98), 'chrome', rough=-0.75, dirt=0.15, metal=1.0, bump=0.0, scale=4.0)
DARK = pl.zone ('base_metal', (0.10, 0.11, 0.13), 'anodised', wear=0.7, dirt=0.3, rough=0.15)
RUBBER = pl.zone ('base_rubber', (1.0, 1.0, 1.0), 'rubber', dirt=0.3)
PADM = pl.zone ('base_metal', (0.66, 0.64, 0.60), 'pad', wear=0.5, dirt=1.0, dirt_col=(0.20, 0.16, 0.12), rough=0.3)
SOLE = pl.zone ('base_steel', (0.50, 0.46, 0.42), 'sole', dirt=1.0, dirt_col=(0.18, 0.14, 0.10), rough=0.3)


# ----------------------------------------------------------------------
# the mechanism, in its plane: points are (y, z), angles from +y towards +z

def _rot2 (v, a): return (v[0] * math.cos (a) - v[1] * math.sin (a), v[0] * math.sin (a) + v[1] * math.cos (a))
def _add (a, b): return (a[0] + b[0], a[1] + b[1])
def _sub (a, b): return (a[0] - b[0], a[1] - b[1])
def _mul (a, k): return (a[0] * k, a[1] * k)
def _len (a): return math.hypot (a[0], a[1])
def _ang (a): return math.atan2 (a[1], a[0])
def _dir (a): return (math.cos (a), math.sin (a))

class Linkage:
	"""H1: the frame's hinge; B: the foot's ball, deployed; Bs_y: the ball's distance from the host, stowed;
	c: the collar's distance along the frame from H1; e: the collar pin's offset from the frame's centreline
	(towards the brace); H2z: the brace's upper hinge's height. The links' lengths a (upper) and b (lower):
	a + b = |C - H2| deployed (in line), a - b = |C - H2| stowed (folded flat, the knee above both); H2 lies
	straight below the stowed C, so the folded brace runs along the host."""
	def __init__ (self, H1, H2z, B, Bs_y, c, e):
		self.H1, self.B = H1, B
		self.L = _len (_sub (B, H1))
		self.th1 = _ang (_sub (B, H1))
		self.th0 = math.acos ((Bs_y - H1[0]) / self.L)
		u = _dir (self.th1)
		self.C1 = _add (H1, _add (_mul (u, c), _mul ((-u[1], u[0]), e)))
		C0 = self.C (0.0)
		self.H2 = (C0[0], H2z)
		D1, D0 = _len (_sub (self.C1, self.H2)), _len (_sub (C0, self.H2))
		self.a, self.b = (D1 + D0) / 2, (D1 - D0) / 2
		self.phi1, self.psi1 = self.angles (1.0)
	def frame (self, s): return self.th0 + (self.th1 - self.th0) * s
	def turn (self, P, s):
		"""a point of the frame (given deployed) at state s"""
		return _add (self.H1, _rot2 (_sub (P, self.H1), self.frame (s) - self.th1))
	def C (self, s): return self.turn (self.C1, s)
	def pose (self, s):
		"""(C, the knee, the upper link's angle, the lower link's angle from C to the knee): the branch with
		the knee on the side away from the frame's hinge (the brace swings out above the frame)"""
		C = self.C (s); v = _sub (C, self.H2)
		D = min (max (_len (v), self.a - self.b), self.a + self.b)
		al = math.acos (max (-1.0, min (1.0, (self.a ** 2 + D * D - self.b ** 2) / (2 * self.a * D))))
		phi = _ang (v) + al
		K = _add (self.H2, _mul (_dir (phi), self.a))
		return C, K, phi, _ang (_sub (K, C))
	def angles (self, s):
		"""(the upper link's angle, the lower link's angle relative to the frame), continuous in s"""
		C, K, phi, chi = self.pose (s)
		psi = chi - self.frame (s)
		while psi < -0.5: psi += 2 * math.pi
		while psi > 2 * math.pi - 0.5: psi -= 2 * math.pi
		return phi, psi
	def linear (self, knots, s):
		"""the two angles as the game shows them: linear between the knots"""
		i = max (k for k in range (len (knots) - 1) if knots[k] <= s)
		f = (s - knots[i]) / (knots[i + 1] - knots[i])
		p0, q0 = self.angles (knots[i]); p1, q1 = self.angles (knots[i + 1])
		return p0 + (p1 - p0) * f, q0 + (q1 - q0) * f
	def gap (self, knots, s):
		"""how far the knee's two halves are apart at state s"""
		p, q = self.linear (knots, s)
		Ku = _add (self.H2, _mul (_dir (p), self.a))
		Kl = _add (self.C (s), _mul (_dir (q + self.frame (s)), self.b))
		return _len (_sub (Ku, Kl))
	def knots (self, n, samples=2000):
		"""n pieces: a knot added where the knee parts most, again and again; (knots, the worst gap left)"""
		kn = [0.0, 1.0]
		while len (kn) < n + 1:
			worst = max ((self.gap (kn, i / samples), i / samples) for i in range (samples))
			kn = sorted (kn + [worst[1]])
		return kn, max (self.gap (kn, i / samples) for i in range (samples))


# ----------------------------------------------------------------------
# shapes

def hull2 (pts):
	"""the convex outline of 2D points, counter-clockwise"""
	pts = sorted (set ((round (x, 6), round (y, 6)) for x, y in pts))
	def half (ps):
		out = []
		for p in ps:
			while len (out) >= 2 and (out[-1][0] - out[-2][0]) * (p[1] - out[-2][1]) - (out[-1][1] - out[-2][1]) * (p[0] - out[-2][0]) <= 1e-12: out.pop ()
			out.append (p)
		return out[:-1]
	return half (pts) + half (pts[::-1])

def circle2 (c, r, n=20, a0=0.0, a1=360.0):
	return [(c[0] + r * math.cos (math.radians (a0 + (a1 - a0) * i / n)), c[1] + r * math.sin (math.radians (a0 + (a1 - a0) * i / n))) for i in range (n + (0 if a1 - a0 >= 360 else 1))]

def xprism (outline, x0, x1):
	"""an outline [(y, z), ...] in the mechanism's plane, extruded from x0 to x1"""
	b = pl.prism (outline, x1 - x0)
	return pl.transform (b, pl.Matrix (((0, 0, 1, x0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))

def yprism (outline, y0, y1):
	"""an outline [(x, z), ...] extruded from y0 to y1"""
	b = pl.prism (outline, y1 - y0)
	return pl.transform (b, pl.Matrix (((1, 0, 0, 0), (0, 0, 1, y0), (0, 1, 0, 0), (0, 0, 0, 1))))

def xcyl (x0, x1, c, r, n=20, dens=1.0):
	return pl.rod ((x0, c[0], c[1]), (x1, c[0], c[1]), r, n=n, dens=dens)

def stadium (p0, p1, r0, r1, x0, x1, n=20):
	"""a flat link: the hull of two circles in the plane, between x0 and x1"""
	return xprism (hull2 (circle2 (p0, r0, n) + circle2 (p1, r1, n)), x0, x1)

def xpin (x0, x1, c, r, head=True):
	"""a pin along x with a hexagon head and a nut"""
	out = [xcyl (x0, x1, c, r, 12)]
	if head:
		for x, sgn in ((x0, -1), (x1, 1)):
			h = pl.lathe ([(r * 1.9, 0), (r * 1.9, r * 0.25), (r * 1.55, r * 0.25), (r * 1.55, r * 1.1), (0, r * 1.1)], 6)
			pl.rot (h, 'y', 90 * sgn)
			out.append (pl.move (h, (x, c[0], c[1])))
	return pl.join (*out)

def ybolt (x, z, y, r, washer=True):
	"""a bolt head standing on the plane y, its axis +y"""
	return pl.move (pl.rot (pl.bolt (r, r * 0.8, washer=washer), 'x', -90), (x, y, z))

def thin (bm, test, dens=0.12):
	"""faces nobody sees (test (normal, centre)) take little of the sheet"""
	dl = bm.faces.layers.float['dens']
	bm.normal_update ()
	for f in bm.faces:
		if test (f.normal, f.calc_center_median ()): f[dl] = dens
	return bm

def lay (bm, P, phi, x=0.0):
	"""a piece built in a link's frame (z along the link, y across it in the plane, x sideways), laid
	from the plane's point P in the direction phi [rad]; +y becomes the direction phi - 90 deg"""
	pl.rot (bm, 'x', math.degrees (phi) - 90.0)
	return pl.move (bm, (x, P[0], P[1]))


# ----------------------------------------------------------------------

def build (part, sz, look):
	p = sz['_p']
	g = lambda k: p[k]
	W, z0, z1, H1 = g ('W'), g ('z0'), g ('z1'), g ('H1')
	sole = g ('sole')
	B = (sole[0], sole[1] + g ('hb'))
	k = Linkage (H1, g ('H2z'), B, g ('Bs_y'), g ('c'), g ('e'))
	H2, C1, a, b, L = k.H2, k.C1, k.a, k.b, k.L
	th1, phi1 = k.th1, k.phi1
	chi1 = phi1 + math.pi             # the lower link, from C to the knee
	K1 = _add (H2, _mul (_dir (phi1), a))
	knots, worst = k.knots (PIECES)
	# the mechanism's checks
	assert abs (_len (_sub (C1, H2)) - (a + b)) < 1e-9 and abs (_len (_sub (k.C (0), H2)) - (a - b)) < 1e-9
	assert _len (_sub (_add (C1, _mul (_dir (chi1), b)), K1)) < 1e-6, 'deployed: the links are in line'
	C0, K0, f0, x0 = k.pose (0.0)
	assert abs (K0[0] - H2[0]) < 1e-6 and K0[1] > C0[1] > H2[1] > H1[1], 'stowed: the knee along the host, above both hinges'
	assert worst < KNEE_TOL, 'knee apart by %.1f mm' % (worst * 1000)
	for i in range (0, 201):
		C, K, f, x = k.pose (i / 200)
		# (just off the fold the knee leans a little towards the host before it swings out: it must stay clear)
		assert K[0] > g ('bd') / 2 + 0.012 and C[0] > H2[0] - 2e-3, 'the brace passes through the host'
		# (the knee stays on the brace's side of the frame: nothing passes through the A-frame)
		u = _dir (k.frame (i / 200))
		assert (-u[1]) * (K[0] - H1[0]) + u[0] * (K[1] - H1[1]) > g ('e') - 1e-3, 'the knee crosses the frame'
	print ('PARTKIT leg_%s mechanism: L %.3f, frame %.2f deg, a %.3f, b %.3f, H2 (%.3f, %.3f), C (%.3f, %.3f), knee within %.1f mm over %d pieces' % (
		sz['id'], L, math.degrees (th1 - k.th0), a, b, H2[0], H2[1], C1[0], C1[1], worst * 1000, PIECES))

	verts = {}
	def put (bm, mat, label, **kw):
		if bm is None: return
		verts.setdefault (label, []).extend ((v.co.x, v.co.y, v.co.z) for v in bm.verts)
		part.add (bm, mat, label, **kw)
	def high (bm, mat): part.add_high (bm, mat)

	rs, rpin, lugt, bd, ux, ut, lt, bolt = g ('rs'), g ('rpin'), g ('lugt'), g ('bd'), g ('ux'), g ('ut'), g ('lt'), g ('bolt')
	yt = 0.020          # the plate's upper face
	big = sz['id'] == 'l'

	# ------------------------------------------------------------ the base (fixed)
	ch = 0.04 if big else 0.028
	def plate_outline (w, za, zb, c):
		return [(-w + c, za), (w - c, za), (w, za + c), (w, zb - c), (w - c, zb), (-w + c, zb), (-w, zb - c), (-w, za + c)]
	# the foot sunk into the host (a skirt to 3 cm below the mount plane), the strongback on it
	put (thin (yprism (plate_outline (W + 0.022, z0 - 0.022, z1 + 0.022, ch), -0.030, 0.006), lambda n, c: n.y < -0.5), PAINT, 'base', bevel=0.003)
	put (thin (yprism (plate_outline (W, z0, z1, ch), 0.004, yt), lambda n, c: n.y < -0.5), PAINT, 'base', bevel=0.003)
	# two stiffening ribs along the plate's edges, cross ribs under the hinges
	rib = 0.016 if big else 0.012
	for sx in (-1, 1):
		put (pl.box (rib, 0.018, z1 - z0 - 2.4 * ch, (sx * (W - 0.035), yt + 0.008, (z0 + z1) / 2), bevel=0.003), PAINT, 'base', bevel=0.002)
	for zc in (H1[1] + 0.20, (H1[1] + H2[1]) / 2 + 0.12, H2[1] - 0.16):
		put (pl.box (2 * (W - 0.035) - rib, 0.012, rib, (0, yt + 0.005, zc)), PAINT, 'base', bevel=0.002)
	# the plate's bolts to the host: the perimeter row (in the bake), at the hinges real heads
	rows = []
	nz = int ((z1 - z0 - 0.12) / 0.11)
	for i in range (nz + 1):
		zc = z0 + 0.06 + (z1 - z0 - 0.12) * i / nz
		for sx in (-1, 1): rows.append (ybolt (sx * (W - 0.012), zc, yt, bolt * 0.62))
	nx = max (2, int ((2 * W - 0.14) / 0.10))
	for i in range (nx + 1):
		xc = -W + 0.07 + (2 * W - 0.14) * i / nx
		for zc in (z0 + 0.014, z1 - 0.014): rows.append (ybolt (xc, zc, yt, bolt * 0.62))
	high (pl.join (*rows), STEEL)
	rows = []
	for i in range (int ((z1 - z0) / 0.16) + 1):
		zc = z0 + 0.02 + (z1 - z0 - 0.04) * i / int ((z1 - z0) / 0.16)
		for sx in (-1, 1): rows.append (ybolt (sx * (W + 0.011), zc, 0.006, bolt * 0.5, washer=False))
	high (pl.join (*rows), STEEL)

	# the main hinge H1: a clevis for each strut (two ears on a foot), the pin with head and nut
	eye_r = rs * 0.92            # the strut's eye
	eye_w = 0.030 if big else 0.023
	ear_r = eye_r + 0.012
	for sx in (-1, 1):
		xc = sx * g ('xh')
		for sd in (-1, 1):
			xe = xc + sd * (eye_w + 0.004 + lugt / 2)
			out = hull2 (circle2 (H1, ear_r, 24) + [(yt, H1[1] - ear_r * 3.0), (yt, H1[1] + ear_r * 2.0)])
			put (xprism (out, xe - lugt / 2, xe + lugt / 2), ALODINE, 'base', bevel=0.003)
		fw = eye_w + lugt + 0.03
		put (pl.box (2 * fw, 0.014, ear_r * 6.2, (xc, yt + 0.007, H1[1] - ear_r * 0.5), bevel=0.003), ALODINE, 'base', bevel=0.002)
		put (xpin (xc - eye_w - lugt - 0.012, xc + eye_w + lugt + 0.012, H1, rpin), STEEL, 'base', lod=False)
		bl = [ybolt (xc + dx * (fw - 0.014), H1[1] - ear_r * 0.5 + dz * ear_r * 2.6, yt + 0.014, bolt) for dx in (-1, 1) for dz in (-1, 1)]
		put (pl.join (*bl), STEEL, 'base', lod=False, high=False)
	# the brace's hinge H2: a lug between the upper link's two bars, the rotary deploy actuator beside it
	lug_w = ux - ut / 2 - 0.004
	out = hull2 (circle2 (H2, bd / 2 + 0.006, 24) + [(yt, H2[1] - bd * 1.5), (yt, H2[1] + bd * 1.5)])
	put (xprism (out, -lug_w, lug_w), ALODINE, 'base', bevel=0.003)
	put (pl.box (2 * lug_w + 0.05, 0.012, bd * 3.6, (0, yt + 0.006, H2[1]), bevel=0.003), ALODINE, 'base', bevel=0.002)
	xo = ux + ut / 2 + 0.006
	put (xpin (-xo - 0.004, xo, H2, rpin * 0.9), STEEL, 'base', lod=False)
	ra = g ('ract')
	xa0, xa1 = xo + 0.004, min (W - 0.01, xo + (0.15 if big else 0.105))
	act = pl.lathe ([(ra * 0.55, 0), (ra * 0.9, 0.0), (ra * 0.9, 0.012), (ra, 0.016), (ra, (xa1 - xa0) * 0.62), (ra * 1.12, (xa1 - xa0) * 0.62), (ra * 1.12, (xa1 - xa0) * 0.74),
		(ra * 0.86, (xa1 - xa0) * 0.76), (ra * 0.86, (xa1 - xa0) - 0.006), (ra * 0.80, xa1 - xa0), (0, xa1 - xa0)], 28)
	put (pl.move (pl.rot (act, 'y', 90), (xa0, H2[0], H2[1])), DARK, 'base', bevel=0.002)
	high (pl.move (pl.rot (pl.bolts_on_circle (ra * 0.99, 8, (xa1 - xa0) * 0.74, r=0.005, h=0.004), 'y', 90), (xa0, H2[0], H2[1])), STEEL)
	# (its saddle on the plate, two bolts)
	xs = (xa0 + xa1) / 2
	put (pl.box ((xa1 - xa0) * 0.5, H2[0] - yt, ra * 1.3, (xs, (H2[0] + yt) / 2, H2[1]), bevel=0.004), ALODINE, 'base', bevel=0.002)
	put (pl.box ((xa1 - xa0) * 0.62, 0.010, ra * 3.4, (xs, yt + 0.005, H2[1]), bevel=0.003), ALODINE, 'base', bevel=0.002)
	put (pl.join (*[ybolt (xs, H2[1] + dz * ra * 1.35, yt + 0.010, bolt * 0.8) for dz in (-1, 1)]), STEEL, 'base', lod=False, high=False)
	# (the angle sensor on the other side)
	sen = pl.lathe ([(ra * 0.62, 0), (ra * 0.62, 0.03), (ra * 0.45, 0.036), (0, 0.036)], 16)
	put (pl.move (pl.rot (sen, 'y', -90), (-xo - 0.004, H2[0], H2[1])), DARK, 'base', bevel=0.002)

	# the uplock: a hook between two cheeks on the plate, holding the roller on the frame's lower cross tube
	# when the leg is up; a small release cylinder
	tx = g ('tx')
	U0 = k.turn (_add (H1, _mul (_dir (th1), tx)), 0.0)        # the cross tube's centre, stowed
	rol_off = g ('rx') + 0.030                                  # the roller hangs under the tube
	R0 = (U0[0] - rol_off, U0[1])
	rr = 0.016 if big else 0.013
	chk = 0.008
	for sx in (-1, 1):
		out = hull2 (circle2 ((R0[0] - 0.004, R0[1] - 0.035), rr + 0.012, 16) + [(yt, R0[1] - 0.11), (yt, R0[1] + 0.03)])
		put (xprism (out, sx * 0.024 - chk / 2, sx * 0.024 + chk / 2), ALODINE, 'base', bevel=0.002)
	# (the hook: a jaw over the roller's place, pivoted between the cheeks)
	hook = [(R0[0] - 0.030, R0[1] - 0.050), (R0[0] + rr + 0.016, R0[1] - 0.050), (R0[0] + rr + 0.016, R0[1] + rr + 0.004), (R0[0] + 0.002, R0[1] + rr + 0.012),
		(R0[0] + 0.002, R0[1] + rr - 0.002), (R0[0] + rr + 0.004, R0[1] + rr - 0.006), (R0[0] + rr + 0.004, R0[1] - rr - 0.004), (R0[0] - 0.030, R0[1] - rr - 0.010)]
	put (xprism (hook, -0.016, 0.016), STEEL, 'base', bevel=0.002)
	put (xpin (-0.036, 0.036, (R0[0] - 0.004, R0[1] - 0.035), 0.007), STEEL, 'base', lod=False)
	put (pl.box (0.09, 0.010, 0.17, (0, yt + 0.005, R0[1] - 0.04), bevel=0.003), ALODINE, 'base', bevel=0.002)
	rel0, rel1 = (0.0, yt + 0.030, R0[1] - 0.20), (0.0, R0[0] - 0.020, R0[1] - 0.060)
	put (pl.rod (rel0, (0.0, rel0[1] + (rel1[1] - rel0[1]) * 0.6, rel0[2] + (rel1[2] - rel0[2]) * 0.6), 0.014, n=14), DARK, 'base', bevel=0.002)
	put (pl.rod (rel0, rel1, 0.006, n=10), CHROME, 'base')
	put (pl.box (0.04, 0.03, 0.04, (0, yt + 0.015, R0[1] - 0.215), bevel=0.004), ALODINE, 'base', bevel=0.002)

	# hydraulics: a manifold block on the plate, lines to the actuator and the uplock's cylinder, the supply
	# through a bulkhead fitting into the host; an electrical connector with its harness to the sensor
	mz = (H1[1] + H2[1]) / 2 + 0.02
	mx = W - 0.085 if big else W - 0.062
	msz = (0.07, 0.045, 0.11) if big else (0.05, 0.035, 0.08)
	put (pl.box (msz[0], msz[1], msz[2], (mx, yt + msz[1] / 2, mz), bevel=0.005), ALU, 'base', bevel=0.003)
	high (pl.join (*[ybolt (mx + dx * (msz[0] / 2 - 0.010), mz + dz * (msz[2] / 2 - 0.010), yt + msz[1], 0.0045) for dx in (-1, 1) for dz in (-1, 1)]), STEEL)
	rl = 0.0065 if big else 0.0055
	yl = yt + rl + 0.004
	def line (pts, mat=STEEL):
		put (pl.tube (pts, rl, n=8, bend=0.025), mat, 'base', lod=False)
		# (a union nut at each end)
		for q, q2 in ((pts[0], pts[1]), (pts[-1], pts[-2])):
			d = pl.Vector (q2) - pl.Vector (q)
			put (pl.along (pl.lathe ([(rl * 1.9, 0.0), (rl * 1.9, 0.016), (rl * 1.3, 0.020)], 6, caps=(True, False)), q, pl.Vector (q) + d.normalized ()), ALU, 'base', lod=False, high=False)
	ytop = yt + msz[1] * 0.55
	# (to the actuator: two lines, pressure and return)
	for dx in (-0.014, 0.014):
		line ([(mx + dx, ytop, mz + msz[2] / 2), (mx + dx, ytop, H2[1] - ra * 1.9), (xs + dx, H2[0] - ra * 0.2, H2[1] - ra * 1.9), (xs + dx, H2[0] - ra * 0.2, H2[1] - ra * 0.80)])
	# (to the uplock's cylinder)
	line ([(mx - msz[0] / 2, ytop, mz - msz[2] * 0.2), (0.055, ytop, mz - msz[2] * 0.2), (0.055, yl, R0[1] - 0.215), (0.02, yt + 0.015, R0[1] - 0.215)])
	# (the supply and return, down to a bulkhead fitting)
	zb = z0 + (0.13 if big else 0.09)
	for dx in (-0.014, 0.014):
		line ([(mx + dx, ytop, mz - msz[2] / 2), (mx + dx, yl, mz - msz[2] / 2 - 0.06), (mx + dx, yl, zb + 0.05), (mx + dx, yt + 0.004, zb)])
		put (pl.move (pl.rot (pl.lathe ([(0.017, 0), (0.017, 0.006), (0.011, 0.006), (0.011, 0.016)], 6, caps=(False, True)), 'x', -90), (mx + dx, yt, zb)), ALU, 'base', lod=False, high=False)
	# (clips on the lines)
	clips = []
	zc = zb + 0.10
	while zc < mz - msz[2] / 2 - 0.10:
		clips.append (pl.box (0.062, 2 * rl + 0.008, 0.014, (mx, yt + rl + 0.004, zc)))
		zc += 0.13
	if clips: put (pl.join (*clips), ALU, 'base', lod=False, bevel=0.002)
	# (the connector and the harness, on the other side)
	cx = -(W - 0.075) if big else -(W - 0.055)
	cz = H2[1] - (0.30 if big else 0.21)
	put (pl.box (0.05, 0.03, 0.06, (cx, yt + 0.015, cz), bevel=0.004), DARK, 'base', bevel=0.002)
	con = pl.lathe ([(0.016, 0), (0.016, 0.022), (0.013, 0.024), (0.013, 0.034), (0.0, 0.034)], 12)
	put (pl.move (con, (cx, yt + 0.016, cz + 0.03)), ALU, 'base', lod=False)
	put (pl.tube ([(cx, yt + 0.016, cz + 0.064), (cx, yt + 0.012, H2[1] - bd * 2.2), (-xo - 0.022, yt + 0.012, H2[1] - bd * 2.2), (-xo - 0.022, H2[0] - ra * 0.3, H2[1] - ra * 0.5)], 0.006, n=8, bend=0.03),
		RUBBER, 'base', lod=False)
	# a stencil beside the hinge line
	th = 0.045 if big else 0.032
	part.add (pl.decal_flat ('txt_caution', (-th * 2.5, yt, H1[1] + ear_r * 2.0 + 0.05), (1, 0, 0), (0, 0, 1), th, lift=0.002), pl.DECAL, 'decals')

	# ------------------------------------------------------------ the frame (turns about H1), in its own
	# coordinates: z along it from H1, y its underside (towards the host when the leg is up), -y the brace's side
	fr = {}
	def F (bm, mat): fr.setdefault (mat, []).append (bm)
	ta, xa, xh = g ('ta'), g ('xa'), g ('xh')
	def sx_at (t): return xh + (xa - xh) * t / ta
	sock = rs + (0.010 if big else 0.008)
	for sx in (-1, 1):
		P0, P1 = pl.Vector ((sx * xh, 0, 0)), pl.Vector ((sx * xa, 0, ta))
		d = (P1 - P0).normalized ()
		# the eye in the clevis, its neck, the socket the tube is bonded into (a row of rivets, in the bake)
		F (pl.rod ((sx * xh - eye_w, 0, 0), (sx * xh + eye_w, 0, 0), eye_r, n=24), ALU)
		neck = hull2 (circle2 ((0, 0), eye_r * 0.98, 20) + [(-sock * 0.9, eye_r * 2.1), (sock * 0.9, eye_r * 2.1)])
		F (xprism (neck, sx * xh - eye_w * 0.8, sx * xh + eye_w * 0.8), ALU)
		s0, s1 = eye_r * 1.7, eye_r * 1.7 + (0.19 if big else 0.14)
		F (pl.along (pl.lathe ([(sock * 0.8, 0), (sock, 0.012), (sock, s1 - s0 - 0.02), (rs + 0.003, s1 - s0)], 24, caps=(True, False)), P0 + d * s0, P1), ALU)
		high (lay (pl.along (pl.bolts_on_circle (sock, 10, (s1 - s0) * 0.72, r=0.004, h=0.0025, outward=True), P0 + d * s0, P1), H1, th1), STEEL)
		# the tube
		F (pl.rod (P0 + d * (s1 - 0.03), P1 - d * (0.16 if big else 0.12), rs, n=24, caps=False, dens=0.62), CARBON)
		# the socket at the apex
		e0 = (P1 - P0).length - (0.30 if big else 0.22)
		F (pl.along (pl.lathe ([(rs + 0.003, 0), (sock, 0.02), (sock, 0.29 if big else 0.21)], 24), P0 + d * e0, P1), ALU)
		high (lay (pl.along (pl.bolts_on_circle (sock, 10, 0.05, r=0.004, h=0.0025, outward=True), P0 + d * e0, P1), H1, th1), STEEL)
	# the touchdown sensor's harness along one strut's back: from a connector on the hinge fitting to the
	# sensor's box on the apex block, tied to the tube
	P0, P1 = pl.Vector ((xh, 0, 0)), pl.Vector ((xa, 0, ta))
	d = (P1 - P0).normalized ()
	off = pl.Vector ((0, -(rs + 0.007), 0))
	ha, hb_ = eye_r * 1.7 + (0.10 if big else 0.07), (P1 - P0).length - (0.12 if big else 0.09)
	F (pl.tube ([P0 + d * ha + off * 1.25, P0 + d * (ha + 0.12) + off, P0 + d * (hb_ - 0.14) + off, P0 + d * hb_ + off * 1.35], 0.0055, n=6, bend=0.03), RUBBER)
	F (pl.along (pl.lathe ([(0.011, 0), (0.011, 0.03), (0.008, 0.034)], 10, caps=(True, True)), P0 + d * (ha - 0.03) + off * 1.25, P0 + d * ha + off * 1.25), ALU)
	nt = int ((hb_ - ha - 0.3) / (0.42 if big else 0.30))
	for i in range (nt + 1):
		q = P0 + d * (ha + 0.2 + (hb_ - ha - 0.4) * i / max (1, nt))
		F (pl.along (pl.lathe ([(rs + 0.0015, 0), (rs + 0.0035, 0.001), (rs + 0.0035, 0.011), (rs + 0.0015, 0.012)], 24), q, q + d), STEEL)
		F (pl.box (0.018, 0.012, 0.016, tuple (q + d * 0.006 + off * 1.05)), STEEL)
	F (pl.box (0.05, 0.03, 0.07, (xa * 0.6, -(sock + 0.008) - 0.015, ta - 0.02), bevel=0.004), DARK)
	# the apex block: the two sockets' roots and the shock strut's head
	rbar, rpis, tb = g ('rbar'), g ('rpis'), g ('tb')
	aw = xa + sock + 0.012
	apex = [(-aw, ta - 0.10), (aw, ta - 0.10), (aw, ta + 0.03), (rbar + 0.012, ta + 0.13), (-rbar - 0.012, ta + 0.13), (-aw, ta + 0.03)]
	ab = pl.prism (apex, 2 * sock + 0.016)
	# (prism: (x, z) outline extruded along the local y)
	pl.transform (ab, pl.Matrix (((1, 0, 0, 0), (0, 0, 1, -sock - 0.008), (0, 1, 0, 0), (0, 0, 0, 1))))
	F (ab, ALU)
	high (lay (pl.join (*[pl.move (pl.rot (pl.bolt (bolt * 0.8, bolt * 0.6, washer=True), 'x', 90 * sy), (dx * aw * 0.55, -sy * (sock + 0.008), ta - 0.03)) for dx in (-1, 1) for sy in (-1, 1)]), H1, th1), STEEL)
	# the shock strut: barrel with its gland nut, the polished piston, the ball stud
	F (pl.lathe ([(rbar * 0.95, ta + 0.10), (rbar, ta + 0.14), (rbar, tb - 0.085), (rbar + 0.010, tb - 0.080), (rbar + 0.010, tb - 0.020), (rbar * 0.92, tb - 0.012),
		(rpis + 0.010, tb - 0.004), (rpis + 0.004, tb)], 28, sectors=2), ALU)
	F (pl.lathe ([(rbar + 0.0105, tb - 0.070), (rbar + 0.016, tb - 0.066), (rbar + 0.016, tb - 0.034), (rbar + 0.0105, tb - 0.030)], 12), STEEL)    # (the gland nut's flats)
	F (pl.lathe ([(rpis + 0.004, tb - 0.001), (rpis + 0.006, tb + 0.006), (rpis + 0.001, tb + 0.010)], 24), RUBBER)        # (the wiper)
	rball = rpis * 0.95
	F (pl.lathe ([(rpis, tb), (rpis, L - rball * 1.9)], 24), CHROME)
	F (pl.lathe ([(rpis, L - rball * 1.9 - 0.004), (rpis + 0.008, L - rball * 1.9), (rpis + 0.008, L - rball * 1.5), (rball * 0.62, L - rball * 1.1), (rball * 0.62, L - rball * 0.5)], 24), STEEL)
	# (the charge valve and its guard on the barrel's upper side)
	tv = ta + 0.24
	F (pl.rod ((0, -rbar + 0.004, tv), (0, -rbar - 0.030, tv), 0.009, n=10), STEEL)
	F (pl.rod ((0, -rbar - 0.024, tv), (0, -rbar - 0.040, tv), 0.006, n=8), ALU)
	F (pl.box (0.05, 0.012, 0.07, (0, -rbar - 0.002, tv), bevel=0.003), ALU)
	# (a band clamp with the placard's plate, further down)
	F (pl.lathe ([(rbar + 0.001, tb - 0.20), (rbar + 0.005, tb - 0.198), (rbar + 0.005, tb - 0.172), (rbar + 0.001, tb - 0.17)], 28), STEEL)
	# the lower cross tube with the uplock's roller, and the collar's cross tube with the brace's clevis
	rx = g ('rx')
	def cross (t, r):
		xe = sx_at (t)
		F (pl.rod ((-xe, 0, t), (xe, 0, t), r, n=18), ALU)
		for sx in (-1, 1):
			F (pl.rod ((sx * (xe - rs - 0.012), 0, t), (sx * (xe + 0.002), 0, t), r + 0.008, n=18, caps=True), ALU)      # (the saddle on the strut)
			F (pl.along (pl.lathe ([(rs + 0.002, 0), (rs + 0.007, 0.002), (rs + 0.007, 2 * r + 0.040), (rs + 0.002, 2 * r + 0.042)], 24),
				pl.Vector ((sx * sx_at (t - r - 0.021), 0, t - r - 0.021)), pl.Vector ((sx * xa, 0, ta))), ALU)                # (a clamp band about the strut)
	cross (tx, rx)
	# (the roller on two tabs under the tube: local +y)
	for sx in (-1, 1):
		F (xprism (hull2 (circle2 ((rol_off, tx), rr * 0.9, 12) + circle2 ((0, tx), rx + 0.004, 16)), sx * 0.033 - 0.004, sx * 0.033 + 0.004), ALU)
	F (xcyl (-0.026, 0.026, (rol_off, tx), rr, 16), STEEL)
	F (xpin (-0.040, 0.040, (rol_off, tx), 0.006), STEEL)
	c, e = g ('c'), g ('e')
	rc = rx + 0.006
	cross (c, rc)
	cl_t = 0.012 if big else 0.010
	for sx in (-1, 1):
		xe = sx * (lt / 2 + 0.004 + cl_t / 2)
		F (xprism (hull2 (circle2 ((-e, c), bd / 2 + 0.004, 20) + circle2 ((0, c), rc + 0.014, 20)), xe - cl_t / 2, xe + cl_t / 2), ALODINE)
	F (xpin (-(lt / 2 + cl_t + 0.014), lt / 2 + cl_t + 0.014, (-e, c), rpin * 0.9), STEEL)
	F (pl.rod ((-(lt / 2 + cl_t + 0.03), 0, c), (lt / 2 + cl_t + 0.03, 0, c), rc + 0.010, n=18), ALODINE)
	for mat, bms in fr.items ():
		put (lay (pl.join (*bms), H1, th1), mat, 'frame', bevel=0.0025 if mat in (ALU, ALODINE) else 0.0, smooth=35)

	# ------------------------------------------------------------ the pad, on the ball (rigid with the frame)
	R, hb = g ('padR'), g ('hb')
	zs = sole[1]
	rb = rball * 1.45       # the socket's cup
	dish = [(0.0, zs), (R * 0.70, zs), (R * 0.88, zs + R * 0.07), (R * 0.985, zs + R * 0.20), (R, zs + R * 0.26), (R - 0.004, zs + R * 0.275)]
	inner = [(R - 0.010, zs + R * 0.262), (R * 0.955, zs + R * 0.20), (R * 0.86, zs + R * 0.09), (R * 0.69, zs + 0.016), (rb * 1.5, zs + 0.016)]
	put (pl.move (pl.lathe (dish, 48, sectors=2), (0, sole[0], 0)), SOLE, 'pad')
	put (pl.move (pl.lathe ([dish[-1]] + inner, 48, sectors=2), (0, sole[0], 0)), PADM, 'pad')
	cup = [(rb * 1.5, zs + 0.016), (rb * 1.5, zs + 0.028), (rb * 1.12, zs + 0.034), (rb * 1.12, B[1] - rball * 0.25), (rb, B[1] + rball * 0.10), (rball * 0.86, B[1] + rball * 0.10),
		(rball * 0.86, B[1] - rball * 0.2), (0.0, B[1] - rball * 0.2)]
	put (pl.move (pl.lathe (cup, 28, sectors=2), (0, sole[0], 0)), ALU, 'pad', bevel=0.002)
	put (pl.sphere (rball, (0, B[0], B[1]), 24, 12), CHROME, 'pad')
	high (pl.move (pl.bolts_on_circle (rb * 1.31, 8, zs + 0.028, r=0.0055, h=0.004), (0, sole[0], 0)), STEEL)
	# (ribs from the cup to the rim, a ring half-way)
	nr = 12 if big else 10
	def ribm (i, ang):
		# (two convex pieces: over the flat floor, and up the dish's wall to the rim)
		th_ = 0.007 if big else 0.006
		M = pl.Matrix (((1, 0, 0, 0), (0, 0, 1, -th_ / 2), (0, 1, 0, 0), (0, 0, 0, 1)))
		o1 = [(rb * 1.1, zs + 0.012), (R * 0.70, zs + 0.012), (R * 0.70, zs + R * 0.16), (rb * 1.1, zs + hb * 0.62)]
		o2 = [(R * 0.70, zs + 0.012), (R * 0.86, zs + R * 0.085), (R * 0.95, zs + R * 0.19), (R * 0.962, zs + R * 0.25), (R * 0.70, zs + R * 0.16)]
		return pl.join (pl.transform (pl.prism (o1, th_), M), pl.transform (pl.prism (o2, th_), M))
	put (pl.move (pl.ring_of (nr, ribm, a0=15.0), (0, sole[0], 0)), PADM, 'pad', bevel=0.0015)
	put (pl.move (pl.lathe ([(R * 0.50, zs + 0.014), (R * 0.50, zs + 0.040), (R * 0.515, zs + 0.040), (R * 0.515, zs + 0.014)], 40), (0, sole[0], 0)), PADM, 'pad')

	# ------------------------------------------------------------ the brace's upper link: two bars from H2
	# to the knee, tied by spacers and a web over the part the lower link does not fold onto
	up = {}
	def U (bm, mat): up.setdefault (mat, []).append (bm)
	rbo = bd / 2 + 0.008
	for sx in (-1, 1):
		U (stadium ((0, 0), (0, a), bd / 2, bd / 2, sx * ux - ut / 2, sx * ux + ut / 2), ALODINE)
		for t in (0.0, a):
			U (xcyl (sx * ux - ut / 2 - 0.003, sx * ux + ut / 2 + 0.003, (0, t), rbo, 24), ALODINE)
		# (lightening pockets: sunk panels, in the bake as raised rims would be wrong: a flange line each side)
	free = a - b - rbo - 0.03          # the stretch the folded lower link leaves free
	U (pl.box (2 * ux - ut, 0.008, free - rbo - 0.02, (0, 0, (rbo + 0.02 + free) / 2)), ALODINE)
	for t in (rbo + 0.03, free - 0.01):
		U (xcyl (-ux + ut / 2, ux - ut / 2, (0, t), 0.014 if big else 0.011, 14), ALU)
	nb = max (3, int (a / 0.22))
	high (lay (pl.join (*[pl.move (pl.rot (pl.bolt (0.005, 0.003), 'y', 90 * sx), (sx * (ux + ut / 2), 0, a * (i + 0.5) / nb)) for i in range (nb) for sx in (-1, 1)]), H2, phi1), STEEL)
	# the knee's pin
	U (xpin (-ux - ut / 2 - 0.012, ux + ut / 2 + 0.012, (0, a), rpin * 0.85), STEEL)
	for mat, bms in up.items ():
		put (lay (pl.join (*bms), H2, phi1), mat, 'brace_upper', bevel=0.0025 if mat is ALODINE else 0.0, smooth=35)

	# ------------------------------------------------------------ the brace's lower link: one bar from the
	# collar's pin C to the knee, between the upper link's bars when folded; its stop plate lands on the
	# upper bars' backs when the links come into line, the lock's spring box on it
	lo = {}
	def Lw (bm, mat): lo.setdefault (mat, []).append (bm)
	Lw (stadium ((0, 0), (0, b), bd / 2 - 0.004, bd / 2 - 0.004, -lt / 2, lt / 2), ALODINE)
	for t in (0.0, b):
		Lw (xcyl (-lt / 2 - 0.003, lt / 2 + 0.003, (0, t), bd / 2 + 0.002, 24), ALODINE)
	sp_w = ux + ut / 2 + 0.006
	ys = bd / 2 + 0.004                  # (the link's +y here is the brace's back: away from the frame's hinge)
	Lw (pl.box (2 * sp_w, 0.012, 0.24 if big else 0.18, (0, ys + 0.006, b + 0.035)), STEEL)
	Lw (pl.box (lt, 0.03, 0.07, (0, bd / 2 + 0.002, b - 0.075)), ALODINE)
	Lw (pl.rod ((0, ys + 0.012 + 0.016, b - 0.07), (0, ys + 0.012 + 0.016, b + 0.07), 0.015, n=14), DARK)        # (the lock's spring box)
	Lw (pl.box (0.036, 0.016, 0.03, (0, ys + 0.018, b - 0.06)), ALU)
	Lw (pl.box (0.036, 0.016, 0.03, (0, ys + 0.018, b + 0.06)), ALU)
	high (lay (pl.join (*[pl.move (pl.rot (pl.bolt (0.005, 0.0035, washer=True), 'x', -90), (dx * (sp_w - 0.012), ys + 0.012, b + dz)) for dx in (-1, 1) for dz in (-0.05, 0.12 if big else 0.09)]), C1, chi1), STEEL)
	for mat, bms in lo.items ():
		put (lay (pl.join (*bms), C1, chi1), mat, 'brace_lower', bevel=0.0025, smooth=35)

	# ------------------------------------------------------------ the poses checked on the model's points
	def posed (s):
		"""the moving groups' points at state s, as the game turns them (the links linear between knots)"""
		pu, qu = k.linear (knots, s) if s < 1 else k.angles (1.0)
		out = {}
		dth = k.frame (s) - th1
		for lab in ('frame', 'pad'):
			out[lab] = [(x,) + _add (H1, _rot2 (_sub ((y, z), H1), dth)) for x, y, z in verts[lab]]
		out['brace_upper'] = [(x,) + _add (H2, _rot2 (_sub ((y, z), H2), pu - phi1)) for x, y, z in verts['brace_upper']]
		out['brace_lower'] = [(x,) + _add (H1, _rot2 (_sub (_add (C1, _rot2 (_sub ((y, z), C1), qu - k.psi1)), H1), dth)) for x, y, z in verts['brace_lower']]
		return out
	st = posed (0.0)
	lo_y = {lab: min (v[1] for v in vs) for lab, vs in st.items ()}
	hi_y = {lab: max (v[1] for v in vs) for lab, vs in st.items ()}
	print ('PARTKIT leg_%s stowed: y from %s to %s; top z %.2f' % (sz['id'], {l: round (v, 3) for l, v in lo_y.items ()}, {l: round (v, 3) for l, v in hi_y.items ()},
		max (v[2] for vs in st.values () for v in vs)))
	assert min (lo_y.values ()) > 0.015, 'stowed: something below the mount plane'
	assert max (hi_y.values ()) < g ('ystow'), 'stowed: standing too far off the host'
	for s in (0.0, 0.005, 0.01, 0.02, 0.05, 0.1, 0.25, 0.5, 0.75, 0.9):
		for lab, vs in posed (s).items ():
			assert all (v[1] > yt - 1e-4 for v in vs if z0 - 0.03 < v[2] < z1 + 0.03 and abs (v[0]) < W + 0.03) , 'state %.2f: %s passes through the base plate' % (s, lab)
			assert all (v[1] > 0.0 for v in vs), 'state %.2f: %s passes through the host' % (s, lab)
	assert abs (min (v[2] for v in verts['pad']) - zs) < 1e-6

	# ------------------------------------------------------------ the sheet, the nodes, the animation
	pl.bake (part, 'leg_' + sz['id'], 1024, pl._work)
	part.hull_exempt = True
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), g ('W') * 2, up=(0, 0, 1))
	part.touchdown ('foot', (0, sole[0], sole[1]))
	part.pivot ('deploy', 'frame', ['frame', 'pad'], (0, H1[0], H1[1]), (1, 0, 0), angle=math.degrees (th1 - k.th0), range_=(0.0, 1.0))
	for i in range (PIECES):
		p0, q0 = k.angles (knots[i]); p1, q1 = k.angles (knots[i + 1])
		part.pivot ('deploy', 'upper%02d' % i, ['brace_upper'], (0, H2[0], H2[1]), (1, 0, 0), angle=math.degrees (p1 - p0), range_=(knots[i], knots[i + 1]))
		# (the lower link's pieces are a chain under the frame, the link's group on the last one only: a group
		# named by several components that share a parent would be given the parent's turn once for each)
		part.pivot ('deploy', 'lower%02d' % i, ['brace_lower'] if i == PIECES - 1 else [], (0, C1[0], C1[1]), (1, 0, 0), angle=math.degrees (q1 - q0),
			range_=(knots[i], knots[i + 1]), parent='frame' if i == 0 else 'lower%02d' % (i - 1))

	# collision shapes (deployed): the plate, the A-frame, the shock strut, the brace, the pad
	part.hull_box ((-W - 0.022, -0.03, z0 - 0.022), (W + 0.022, yt + 0.02, z1 + 0.022))
	def P3 (x, q): return (x, q[0], q[1])
	u = _dir (th1); n = (-u[1], u[0])
	def fp (t, w): return _add (H1, _add (_mul (u, t), _mul (n, w)))
	part.hull ([P3 (sx * (xh + rs), fp (0.0, w)) for sx in (-1, 1) for w in (-rs, rs)] + [P3 (sx * (xa + rs), fp (ta, w)) for sx in (-1, 1) for w in (-rs, rs)])
	part.hull ([P3 (sx * rbar, fp (t, w)) for sx in (-1, 1) for w in (-rbar, rbar) for t in (ta, L - rball)])
	ub = _dir (phi1); nb_ = (-ub[1], ub[0])
	part.hull ([P3 (sx * (ux + ut / 2), _add (H2, _add (_mul (ub, t), _mul (nb_, w)))) for sx in (-1, 1) for w in (-bd / 2, bd / 2) for t in (0.0, a + b)])
	part.hull ([(R * math.cos (2 * math.pi * i / 16), sole[0] + R * math.sin (2 * math.pi * i / 16), zz) for i in range (16) for zz in (zs + R * 0.26,)] +
		[(R * 0.72 * math.cos (2 * math.pi * i / 16), sole[0] + R * 0.72 * math.sin (2 * math.pi * i / 16), zs) for i in range (16)] + [(0, B[0], B[1] + rball)])

	# the numbers. Mass: 11 kg x (hinge to foot length [m]) squared (struts, brace and fittings sized by a load
	# that grows with the leg's length squared), rounded to 5 kg. CG: deployed, 0.36 of the way from the main
	# hinge to the foot (the plate and the brace near the hinge, the pad at the far end).
	mass = 5.0 * round (11.0 * L * L / 5.0)
	cgp = _add (H1, _mul (_sub (B, H1), 0.36))
	# the touchdown spring: this leg's share of the ship (a quarter of 20 t, or of 5 t) sinks 'defl' at rest;
	# damping 0.8 of critical for that mass
	m = g ('mload')
	stiff = m * 9.81 / g ('defl')
	damp = 0.8 * 2.0 * math.sqrt (stiff * m)
	return {
		'mass': mass, 'massRule': '11 kg x (hinge-to-foot length %.2f m) squared' % L,
		'cg': [0, pl.rnd (cgp[0], 2), pl.rnd (cgp[1], 2)], 'inertia': 'auto',
		'structure': {'loadFactor': 6},
		'touchdownSpec': {'stiffness': float ('%.3g' % stiff), 'damping': float ('%.3g' % damp), 'mu': 1.0},
		'reach': {'out': sole[0], 'down': -sole[1]},
		'mechanism': {'frameLength': pl.rnd (L, 4), 'upperLink': pl.rnd (a, 4), 'lowerLink': pl.rnd (b, 4), 'pieces': PIECES, 'kneeWithin': pl.rnd (worst, 4)},
	}
