# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Landing leg: a three-strut leg in the manner of lunar landers' gear, in
three sizes (large and medium, for 3 m stages; small, for 2 m landers).

A stout primary strut (a foil-wrapped outer cylinder, a polished piston:
the shock stroke) runs from an upper hard point on the host down and out to
a broad dished footpad on a ball joint. Two side braces, a wide V seen from
outside, run from two lower hard points to the primary strut, where they
are pinned to a carriage that rides on two rails along the outer cylinder.
Deployed, the carriage sits locked against a collar clamped to the
cylinder (the downlock), and the three struts are a rigid tripod.

The base is three small fittings, each on its own foot with its own skirt:
the upper one (the primary strut's hinge, with the rotary deploy actuator)
on the mount plane, the two lower ones on feet that follow the round hull
the size is made for (3 m, 2 m): each foot's plate is tangent to that hull
at its own place and its skirt reaches 3 cm below it there.

The mechanism (why a carriage): the leg folds UP against the host, the
primary strut turning about its upper hinge. A point of the strut then
moves AWAY from the lower hard points all the way (2.9 times as far when
stowed as when deployed, for the large leg), so a brace from below cannot
be a folding knee that stands straight when the leg is down (straight is
the longest a brace can be), nor a plain telescope. So it is built as an
umbrella is: the braces are rigid and turn about the lower hard points'
common axis, and their meeting point runs along the strut. All axes are
parallel to x (the two braces' hard points share one axis, so the splayed
pair turns as one rigid V), which the game shows exactly: the strut turns
linearly with the animation state; the V's angle and the carriage's place
along the strut follow from the geometry (Linkage) and are given as
rotations and shifts over consecutive ranges of the state (PIECES of them,
the knots put where the carriage's pin and the V's eye would part most).
The pad turns on its ball as the leg folds, to lie flatter against the host.

A baked part: one family sheet per size (leg_l, leg_s).
"""

import math, os
import numpy as np
import bpy, bmesh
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
	('Lunar module on the surface: primary strut, side braces, foil wrap, pads', 'https://images.nasa.gov/details/as11-40-5927'),
	('Lunar module footpad on the surface: dished pad wrapped in foil, the strut\'s lower end', 'https://images.nasa.gov/details/as11-40-5917'),
	('Lunar module in flight with its gear down: the tripod\'s proportions', 'https://images.nasa.gov/details/as9-21-3199'),
	('Lander on its legs in assembly: bare metal struts, telescoping primary strut, dished pads', 'https://images.nasa.gov/details/PIA22572'),
	('Lander leg test article: machined joints, hinge fittings, tubular links', 'https://images.nasa.gov/details/PIA26010'),
	('Surveyor footpad on the lunar soil', 'https://images.nasa.gov/details/PIA02978'),
	('Lunar module strut and footpad on the surface: the foil wrap about the lower end of the strut and over the pad', 'https://images.nasa.gov/details/as16-107-17442'),
	('Lunar module forward leg: the foil wrap of the primary strut and its tapes', 'https://images.nasa.gov/details/as11-40-5899'),
	('Lunar module in flight with its gear down: primary strut and side braces', 'https://images.nasa.gov/details/as09-21-3212'),
]

PIECES = 20      # pieces of the V's rotation and of the carriage's travel over the animation (the half-way state is a knot)
PIN_TOL = 0.005  # the carriage's pin and the V's eye stay this close [m]
PAD_BY = 0.45    # the pad has turned to its landing attitude by this state

def sizes ():
	return [
		{'id': 'l', 'title': 'Large', 'for': 3.0,
			'_p': dict (f=1.0, node=0.5, U=(0.24, 0.55), HL=(0.12, -0.75), xs=0.85, sole=(2.5, -4.0), hb=0.16, padR=0.45, ro=0.100, rpis=0.072, ra=0.062,
				Bs_y=0.315, s0=0.34, ptilt=50.0, ystow=0.66, n=28, mload=5000.0, defl=0.04)},
		# (medium: added in M2a at the user's request; on a 3 m tank 6 m long it stows below the tank's top)
		{'id': 'm', 'title': 'Medium', 'for': 3.0,
			'_p': dict (f=0.86, node=0.4, U=(0.21, 0.47), HL=(0.10, -0.64), xs=0.73, sole=(2.0, -3.55), hb=0.14, padR=0.39, ro=0.086, rpis=0.062, ra=0.053,
				Bs_y=0.27, s0=0.29, ptilt=50.0, ystow=0.57, n=26, mload=3000.0, defl=0.035)},
		{'id': 's', 'title': 'Small', 'for': 2.0,
			'_p': dict (f=0.64, node=0.3, U=(0.155, 0.33), HL=(0.08, -0.42), xs=0.52, sole=(1.4, -2.2), hb=0.10, padR=0.275, ro=0.064, rpis=0.046, ra=0.040,
				Bs_y=0.205, s0=0.22, ptilt=50.0, ystow=0.43, n=24, mload=1250.0, defl=0.03)},
	]

ALU = pl.zone ('base_metal', (0.80, 0.81, 0.83), 'alu')
BRIGHT = pl.zone ('base_metal', (0.93, 0.94, 0.96), 'machined', rough=-0.12)
ALODINE = pl.zone ('base_steel', (1.22, 1.04, 0.60), 'alodine', rough=-0.1, metal=0.9, bump=0.5)
PAINT = pl.zone ('base_paint', (0.84, 0.85, 0.84), 'paint')
STEEL = pl.zone ('base_steel', (0.72, 0.72, 0.75), 'steel')
CHROME = pl.zone ('base_metal', (0.97, 0.97, 0.98), 'chrome', rough=-0.75, metal=1.0, bump=0.0, scale=4.0)
DARK = pl.zone ('base_metal', (0.10, 0.11, 0.13), 'anodised', rough=0.15)
RUBBER = pl.zone ('base_rubber', (1.0, 1.0, 1.0), 'rubber')
FOIL = pl.zone ('base_foil', (1.0, 0.62, 0.17), 'foil', metal=0.88, rough=0.06)
FOIL_S = pl.zone ('base_foil', (0.93, 0.94, 0.96), 'foil_silver', metal=1.0, rough=0.04)
TAPE = pl.zone ('base_metal', (0.93, 0.93, 0.95), 'tape', rough=-0.25, metal=1.0, bump=0.3)
TAPE_K = pl.zone ('base_paint', (0.95, 0.60, 0.16), 'tape_amber', rough=-0.2)
SOLE = pl.zone ('base_steel', (0.62, 0.61, 0.60), 'sole', rough=0.2)

def foil_material (zone):
	"""a foil's Blender material. mattex's base_foil colour map comes out all but black (its mean is 3 of
	255), which would bake a black blanket whatever the tint: while that is so, the tint alone is the
	colour (the map's crinkles still come through its height and smoothness maps)"""
	bm_ = pl.blender_material (zone)
	nt = bm_.node_tree
	for nd in nt.nodes:
		if nd.type == 'TEX_IMAGE' and nd.image and nd.image.name.split ('.')[0] == 'base_foil':
			a = np.empty (nd.image.size[0] * nd.image.size[1] * 4, np.float32)
			nd.image.pixels.foreach_get (a)
			if float (a.reshape (-1, 4)[:, :3].mean ()) < 0.1:
				for l in list (nt.links):
					if l.from_node == nd and l.to_node.type == 'MIX':
						sock = l.to_socket
						nt.links.remove (l)
						sock.default_value = (1.0, 1.0, 1.0, 1.0)
	return bm_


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
	"""U: the primary strut's hinge; HL: the braces' hinge axis; B: the foot's ball, deployed; Bs_y: the ball's
	distance from the host, stowed; s0: the carriage's distance from U along the strut, stowed (which sets the
	braces' length v: longer than |U - HL|, so the carriage never reaches the hinge)."""
	def __init__ (self, U, HL, B, Bs_y, s0):
		self.U, self.HL, self.B = U, HL, B
		self.L = _len (_sub (B, U))
		self.th1 = _ang (_sub (B, U))
		self.th0 = math.acos ((Bs_y - U[0]) / self.L)
		self.w = _sub (U, HL)
		self.v = _len (_sub (_add (U, _mul (_dir (self.th0), s0)), HL))
		assert self.v > _len (self.w) + 0.5 * s0
		self.c1, self.psi1 = self.c (1.0), self.psi (1.0)
	def frame (self, s): return self.th0 + (self.th1 - self.th0) * s
	def c (self, s):
		"""the carriage's pin: its distance from U along the strut (where the strut's line meets the circle
		of radius v about HL, on the foot's side)"""
		u = _dir (self.frame (s))
		wu = self.w[0] * u[0] + self.w[1] * u[1]
		return -wu + math.sqrt (wu * wu - self.w[0] ** 2 - self.w[1] ** 2 + self.v ** 2)
	def P (self, s, c=None): return _add (self.U, _mul (_dir (self.frame (s)), self.c (s) if c is None else c))
	def psi (self, s): return _ang (_sub (self.P (s), self.HL))
	def linear (self, knots, s):
		"""(the carriage's place, the V's angle) as the game shows them: linear between the knots"""
		if s >= 1.0: return self.c1, self.psi1
		i = max (j for j in range (len (knots) - 1) if knots[j] <= s)
		t = (s - knots[i]) / (knots[i + 1] - knots[i])
		return self.c (knots[i]) + (self.c (knots[i + 1]) - self.c (knots[i])) * t, self.psi (knots[i]) + (self.psi (knots[i + 1]) - self.psi (knots[i])) * t
	def gap (self, knots, s):
		"""how far the carriage's pin and the V's eye are apart at state s"""
		c, q = self.linear (knots, s)
		return _len (_sub (self.P (s, c), _add (self.HL, _mul (_dir (q), self.v))))
	def knots (self, n, samples=2000):
		"""n pieces: a knot added where the pin and the eye part most, again and again; (knots, the worst gap left)"""
		kn = [0.0, 0.5, 1.0]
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
	if x1 < x0: x0, x1 = x1, x0
	b = pl.prism (outline, x1 - x0)
	return pl.transform (b, pl.Matrix (((0, 0, 1, x0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))

def yprism (outline, y0, y1):
	"""an outline [(x, z), ...] extruded from y0 to y1"""
	b = pl.prism (outline, y1 - y0)
	return pl.transform (b, pl.Matrix (((1, 0, 0, 0), (0, 0, 1, y0), (0, 1, 0, 0), (0, 0, 0, 1))))

def xcyl (x0, x1, c, r, n=20, dens=1.0):
	return pl.rod ((x0, c[0], c[1]), (x1, c[0], c[1]), r, n=n, dens=dens)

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

def lay (bm, P, phi, x=0.0):
	"""a piece built in a link's frame (z along the link, y across it in the plane, x sideways), laid
	from the plane's point P in the direction phi [rad]; +y becomes the direction phi - 90 deg"""
	pl.rot (bm, 'x', math.degrees (phi) - 90.0)
	return pl.move (bm, (x, P[0], P[1]))

def _hash (i, k, seed=0.0):
	x = math.sin (i * 12.9898 + k * 78.233 + seed * 37.719) * 43758.5453
	return x - math.floor (x)

def foil_wrap (r, z0, z1, n, seg, amp, seed=0.0, dens=1.0):
	"""a foil blanket wrapped about a cylinder (about z): a tube whose rings bulge and sag (the folds that
	catch the light; the fine crinkles are the surface's), cinched under a tape every fifth ring and at both
	ends; (the blanket, the tapes' places)"""
	K = max (2, int (round ((z1 - z0) / seg)))
	bm = pl.lathe ([(r, z0 + (z1 - z0) * j / K) for j in range (K + 1)], n, dens=dens)
	for q in bm.verts:
		j = int (round ((q.co.z - z0) / (z1 - z0) * K))
		a = math.atan2 (q.co.y, q.co.x)
		i = int (round (a / (2 * math.pi) * n)) % n
		if j % 5 == 0 or j == K: d = -0.35 * amp          # (cinched under a tape)
		else: d = amp * (1.3 * _hash (i, j, seed) - 0.5) + 0.5 * amp * math.sin (3 * a + 2.1 * j + seed) + (0.5 * amp if j % 5 in (2, 3) else 0.0)
		s = (r + d) / math.hypot (q.co.x, q.co.y)
		q.co.x *= s; q.co.y *= s
	bm.normal_update ()
	return bm, [z0 + (z1 - z0) * j / K for j in range (0, K, 5) if K - j > 2] + [z1]

def planes_of (bm):
	"""the planes (n, d) of a convex piece's hull: inside is n.p < d"""
	b = bmesh.new ()
	for q in bm.verts: b.verts.new (q.co)
	bmesh.ops.convex_hull (b, input=b.verts[:])
	b.normal_update ()
	c = sum ((q.co for q in b.verts), pl.Vector ((0, 0, 0))) / len (b.verts)
	out = []
	for fc in b.faces:
		nn = fc.normal.copy ()
		d = nn.dot (fc.verts[0].co)
		if nn.dot (c) > d: nn, d = -nn, -d
		out.append ((nn.x, nn.y, nn.z, d))
	b.free ()
	return np.array (out)


# ----------------------------------------------------------------------

def build (part, sz, look):
	p = sz['_p']
	g = lambda key: p[key]
	f = g ('f')
	m = lambda val: val * f
	big = sz['id'] == 'l'
	U, HL, xs, sole = g ('U'), g ('HL'), g ('xs'), g ('sole')
	R, hb = g ('padR'), g ('hb')
	B = (sole[0], sole[1] + hb)
	k = Linkage (U, HL, B, g ('Bs_y'), g ('s0'))
	L, th1, th0, c1, v, psi1 = k.L, k.th1, k.th0, k.c1, k.v, k.psi1
	P1 = k.P (1.0)
	knots, worst = k.knots (PIECES)
	assert worst < PIN_TOL, 'the carriage\'s pin and the V\'s eye part by %.1f mm' % (worst * 1000)
	assert abs (k.c (0.0) - g ('s0')) < 1e-9 and abs (_len (_sub (P1, HL)) - v) < 1e-9
	# (just off the fold the strut passes the line from the braces' axis through its hinge: the carriage is nearest the hinge there)
	assert min (k.c (i / 400) for i in range (401)) > g ('s0') - 0.012 * f, 'the carriage runs off the rails\' upper end'
	# the pad on its ball: sole horizontal when the leg is down (its axis, sole to ball, is +z); stowed it leans
	# ptilt from the strut's axis
	rho1 = math.pi / 2 - (th1 + math.pi)
	pad_turn = rho1 + math.radians (g ('ptilt'))
	print ('PARTKIT leg_%s mechanism: strut %.3f m, turns %.2f deg; braces %.3f m, turn %.2f deg; carriage from %.3f to %.3f m along the strut; pin within %.1f mm over %d pieces; pad turns %.1f deg' % (
		sz['id'], L, math.degrees (th1 - th0), v, math.degrees (psi1 - k.psi (0.0)), k.c (0.0), c1, worst * 1000, PIECES, math.degrees (pad_turn)))
	foil_material (FOIL); foil_material (FOIL_S)

	verts, fixed = {}, []
	def put (bm, mat, label, solid=False, **kw):
		if bm is None: return
		if label == 'base':
			if solid: fixed.append (planes_of (bm))
		else: verts.setdefault (label, []).extend ((q.co.x, q.co.y, q.co.z) for q in bm.verts)
		part.add (bm, mat, label, **kw)
	def high (bm, mat): part.add_high (bm, mat)

	ro, rpis, ra, n = g ('ro'), g ('rpis'), g ('ra'), g ('n')
	yt = 0.022 if big else 0.016       # a foot plate's upper face
	bolt = 0.011 if big else 0.008
	rpin = m (0.028)
	Rh = sz['for'] / 2                  # the round hull the side feet are made for

	# ------------------------------------------------------------ the base: three fittings on three feet
	def plate_outline (w, za, zb, c):
		return [(-w + c, za), (w - c, za), (w, za + c), (w, zb - c), (w - c, zb), (-w + c, zb), (-w, zb - c), (-w, za + c)]
	# the upper fitting: a foot sunk into the host (its skirt to 3 cm below the mount plane), two ears carrying
	# the primary strut's hinge pin, the rotary deploy actuator on one ear and the angle sensor on the other
	uw, uz, ch = m (0.17), m (0.24), m (0.035)
	put (yprism (plate_outline (uw + 0.02, U[1] - uz - 0.02, U[1] + uz + 0.02, ch), -0.030, 0.006), PAINT, 'base', bevel=0.003)
	put (yprism (plate_outline (uw, U[1] - uz, U[1] + uz, ch), 0.004, yt), PAINT, 'base', solid=True, bevel=0.003)
	lw, ew = m (0.043), m (0.030)       # the strut's lug (half width), an ear
	xe = lw + 0.004 + ew / 2
	rboss = m (0.075)
	ear = hull2 (circle2 (U, rboss, 28) + [(yt - 0.002, U[1] - m (0.20)), (yt - 0.002, U[1] + m (0.20))])
	for sx in (-1, 1):
		put (xprism (ear, sx * xe - ew / 2, sx * xe + ew / 2), ALODINE, 'base', solid=True, bevel=0.003)
		# (a raised boss about the pin, a flange foot along the plate)
		put (xcyl (sx * (xe + ew / 2 - 0.001), sx * (xe + ew / 2 + m (0.008)), U, rboss * 0.72, 24), ALODINE, 'base', bevel=0.002)
		put (pl.box (m (0.05), m (0.014), m (0.44), (sx * (xe + ew / 2 + m (0.02)), yt + m (0.007), U[1]), bevel=0.003), ALODINE, 'base', bevel=0.002)
		put (pl.join (*[ybolt (sx * (xe + ew / 2 + m (0.024)), U[1] + dz * m (0.19), yt + m (0.014), bolt) for dz in (-1, -0.36, 0.36, 1)]), STEEL, 'base', lod=False, high=False)
	put (pl.box (2 * xe, m (0.045), m (0.36), (0, yt + m (0.022), U[1]), bevel=0.004), ALODINE, 'base', solid=True, bevel=0.003)       # (the web between the ears)
	xo = xe + ew / 2 + m (0.008)
	put (xpin (-xo - m (0.012), xo + m (0.004), U, rpin), STEEL, 'base', lod=False)
	ract = m (0.056)
	xa0, xa1 = xo + 0.002, xo + m (0.125)
	la = xa1 - xa0
	act = pl.lathe ([(ract * 0.5, 0), (ract * 1.22, 0.0), (ract * 1.22, la * 0.10), (ract, la * 0.12), (ract, la * 0.62), (ract * 1.1, la * 0.62), (ract * 1.1, la * 0.74),
		(ract * 0.86, la * 0.76), (ract * 0.86, la - 0.006), (ract * 0.78, la), (0, la)], 28)
	put (pl.move (pl.rot (act, 'y', 90), (xa0, U[0], U[1])), DARK, 'base', solid=True, bevel=0.002)
	put (pl.move (pl.rot (pl.bolts_on_circle (ract * 1.08, 8, la * 0.10, r=bolt * 0.5, h=bolt * 0.4), 'y', 90), (xa0, U[0], U[1])), STEEL, 'base', lod=False, high=False)
	sen = pl.lathe ([(ract * 0.66, 0), (ract * 0.66, m (0.034)), (ract * 0.48, m (0.042)), (0, m (0.042))], 18)
	put (pl.move (pl.rot (sen, 'y', -90), (-xo - m (0.012), U[0], U[1])), DARK, 'base', bevel=0.002)
	# (the plate's bolts to the host; the harness: a connector on the plate, cables to the actuator and the sensor)
	put (pl.join (*[ybolt (sx * (uw - m (0.03)), U[1] + dz * (uz - m (0.035)), yt, bolt) for sx in (-1, 1) for dz in (-1, 1)]), STEEL, 'base', lod=False, high=False)
	rows = [ybolt (dx * uw * 0.42, U[1] + dz * (uz - m (0.022)), yt, bolt * 0.7) for dx in (-1, 0, 1) for dz in (-1, 1)]
	rows += [ybolt (sx * (uw + 0.010), U[1] + dz * uz * 0.5, 0.006, bolt * 0.5, washer=False) for sx in (-1, 1) for dz in (-1.5, -0.5, 0.5, 1.5)]
	high (pl.join (*rows), STEEL)
	cz = U[1] - uz + m (0.075)
	rl = 0.006 if big else 0.0045
	for sx, xend in ((1, (xa0 + xa1) / 2), (-1, -xo - m (0.03))):
		cxn = sx * (uw - m (0.045))
		con = pl.lathe ([(m (0.019), 0), (m (0.019), m (0.02)), (m (0.015), m (0.024)), (m (0.015), m (0.04)), (0.0, m (0.04))], 12)
		put (pl.move (pl.rot (con, 'x', -90), (cxn, yt + m (0.012), cz)), ALU, 'base', lod=False, bevel=0.0015)
		put (pl.box (m (0.055), m (0.012), m (0.055), (cxn, yt + m (0.006), cz), bevel=0.002), ALU, 'base', lod=False, bevel=0.0015)
		put (pl.tube ([(cxn, yt + m (0.05), cz), (cxn, yt + m (0.085), cz), (cxn, yt + m (0.085), U[1] - m (0.11)), (xend, U[0] - ract * 0.55, U[1] - m (0.11)), (xend, U[0] - ract * 0.55, U[1] - ract * 0.6)],
			rl, n=8, bend=m (0.03)), RUBBER, 'base', lod=False)

	# the two lower fittings, one for each brace: a foot tangent to the round hull at its own place (skirt
	# 3 cm below the hull there), a single thick lug standing on it, its pin along x
	al = math.asin (xs / Rh)
	ys = -(Rh - math.sqrt (Rh * Rh - xs * xs))      # the hull's surface at the foot's middle
	lt_ = m (0.050)                                   # the lug's thickness
	rlug = m (0.058)
	fw, fz = m (0.27), m (0.36)
	foot_hull = []
	for sx in (-1, 1):
		def onfoot (bm):
			pl.rot (bm, 'z', -sx * math.degrees (al))
			return pl.move (bm, (sx * xs, ys, HL[1]))
		put (onfoot (pl.box (fw + 0.036, 0.036, fz + 0.036, (0, -0.012, 0), bevel=0.01)), PAINT, 'base', bevel=0.003)
		put (onfoot (pl.box (fw, yt - 0.004, fz, (0, (yt + 0.004) / 2, 0), bevel=0.012)), PAINT, 'base', bevel=0.003)
		put (onfoot (pl.box (m (0.13), m (0.03), m (0.31), (0, yt + m (0.015), 0), bevel=0.004)), ALODINE, 'base', bevel=0.003)
		put (onfoot (pl.join (*[ybolt (dx * (fw / 2 - m (0.032)), dz * (fz / 2 - m (0.035)), yt, bolt) for dx in (-1, 1) for dz in (-1, 1)])), STEEL, 'base', lod=False, high=False)
		high (onfoot (pl.join (*[ybolt (dx * m (0.045), dz * m (0.125), yt + m (0.03), bolt * 0.7) for dx in (-1, 1) for dz in (-1, 0, 1)])), STEEL)
		lug = hull2 (circle2 (HL, rlug, 28) + [(ys - 0.02, HL[1] - m (0.15)), (ys - 0.02, HL[1] + m (0.15))])
		put (xprism (lug, sx * xs - lt_ / 2, sx * xs + lt_ / 2), ALODINE, 'base', solid=True, bevel=0.004)
		put (xcyl (sx * xs - lt_ / 2 - m (0.003), sx * xs + lt_ / 2 + m (0.003), HL, rlug * 0.8, 24), ALODINE, 'base', bevel=0.002)
		# (a gusset each side of the lug's middle, down to the foot)
		gw, ta_ = m (0.115), math.tan (al)
		for dz in (-1, 1):
			gs = pl.prism ([(sx * xs - gw, ys + yt - 0.004 + sx * gw * ta_), (sx * xs + gw, ys + yt - 0.004 - sx * gw * ta_), (sx * xs + lt_ / 2, HL[0] - rlug * 1.5), (sx * xs - lt_ / 2, HL[0] - rlug * 1.5)], m (0.014))
			put (pl.move (gs, (0, 0, HL[1] + dz * m (0.085) - m (0.007))), ALODINE, 'base', bevel=0.002)
		foot_hull.append ([tuple (q.co) for q in onfoot (pl.box (fw + 0.036, 0.054, fz + 0.036, (0, -0.003, 0))).verts] +
			[(sx * xs + dx * lt_ / 2, HL[0] + dy * rlug, HL[1] + dz * rlug) for dx in (-1, 1) for dy in (-1, 1) for dz in (-1, 1)])

	# ------------------------------------------------------------ the primary strut (turns about U), in its
	# own coordinates: z along it from U, +y its underside (towards the lower hard points), x sideways
	fr = {}
	def F (bm, mat): fr.setdefault (mat, []).append (bm)
	def Fhigh (bm, mat): high (lay (bm, U, th1), mat)
	rfo = ro + m (0.016)               # the foil blanket's mean radius
	ri = ro + m (0.032)                # the carriage's ring clears the blanket and the harness
	rq = ri + m (0.020)
	hl = m (0.10)                      # the carriage's half length
	xr, rt = ro + m (0.035), m (0.011) # the rails: their middle, half their thickness
	rfl = ro + m (0.032)
	# the head: the lug between the ears, its neck, a cone to the flange the cylinder is bolted to
	F (xprism (hull2 (circle2 ((0, 0), m (0.058), 24) + [(-m (0.062), m (0.15)), (m (0.062), m (0.15))]), -lw, lw), ALODINE)
	F (xcyl (-lw - 0.002, lw + 0.002, (0, 0), m (0.047), 24), ALODINE)
	t_f0, t_f1 = m (0.200), m (0.226)
	F (pl.lathe ([(m (0.060), m (0.105)), (m (0.078), m (0.13)), (ro + m (0.006), t_f0 - m (0.012)), (rfl, t_f0 - m (0.012)), (rfl, t_f1), (ro, t_f1)], n, caps=(True, False)), ALODINE)
	F (pl.bolts_on_circle (ro + m (0.02), 10, t_f0 - m (0.012), r=bolt * 0.55, h=bolt * 0.45, down=True), STEEL)
	# the outer cylinder's blanket: gold foil, taped at its ends and along its length, between the rails
	z_f0, z_f1 = t_f1 + m (0.012), c1 - hl - m (0.035)
	famp = m (0.011)
	wrap, tapes = foil_wrap (rfo, z_f0, z_f1, n, m (0.085), famp, seed=1.0 if big else 2.0, dens=0.85)
	F (wrap, FOIL)
	rtp = rfo - 0.35 * famp + m (0.0025)
	for i, zt in enumerate (tapes):
		zt += m (0.012) if i == 0 else -m (0.012) if i == len (tapes) - 1 else 0.0
		F (pl.lathe ([(rtp - m (0.004), zt - m (0.017)), (rtp, zt - m (0.014)), (rtp, zt + m (0.014)), (rtp - m (0.004), zt + m (0.017))], n, dens=0.7), TAPE)
	# the cylinder where it shows: under the carriage's place, and below the collar to the gland
	tg = 0.735 * L
	z_c0, z_c1 = c1 + hl + m (0.006), c1 + hl + m (0.092)      # the collar
	F (pl.lathe ([(ro, z_f1 - m (0.01)), (ro, tg - m (0.085))], n, dens=0.8), PAINT)
	# the rails the carriage rides on, one each side, on standoffs through the blanket
	z_r0, z_r1 = t_f1 + m (0.008), z_c0 + m (0.01)
	for sx in (-1, 1):
		F (pl.box (2 * rt, m (0.044), z_r1 - z_r0, (sx * xr, 0, (z_r0 + z_r1) / 2), dens=0.6), DARK)
		nst = max (3, int (round ((z_r1 - z_r0) / m (0.40))))
		F (pl.join (*[pl.box (xr - rt - ro + m (0.012), m (0.036), m (0.06), (sx * (ro - m (0.012) + xr - rt) / 2, 0, z_r0 + m (0.045) + (z_r1 - z_r0 - m (0.09)) * i / nst)) for i in range (nst + 1)]), ALU)
		Fhigh (pl.join (*[pl.move (pl.rot (pl.bolt (bolt * 0.42, bolt * 0.3), 'y', 90 * sx), (sx * (xr + rt), dy * m (0.012), z_r0 + m (0.045) + (z_r1 - z_r0 - m (0.09)) * i / nst)) for i in range (nst + 1) for dy in (-1, 1)]), STEEL)
	# the collar clamped to the cylinder: the carriage's stop, with the downlock's two latch boxes (a pawl in
	# each takes the carriage's shoe), their sensor and its harness up the strut's back
	F (pl.lathe ([(ro + 0.001, z_c0), (rq, z_c0), (rq + m (0.006), z_c0 + m (0.012)), (rq + m (0.006), z_c1 - m (0.012)), (rq, z_c1), (ro + 0.001, z_c1)], n), ALU)
	Fhigh (pl.bolts_on_circle ((ro + rq) / 2, 12, z_c1, r=bolt * 0.5, h=bolt * 0.4), STEEL)
	F (pl.box (m (0.05), m (0.04), z_c1 - z_c0 - m (0.02), (0, -(rq + m (0.012)), (z_c0 + z_c1) / 2), bevel=m (0.004)), ALU)                 # (the clamp's ears, on the strut's back)
	F (pl.rod ((-m (0.034), -(rq + m (0.016)), (z_c0 + z_c1) / 2), (m (0.034), -(rq + m (0.016)), (z_c0 + z_c1) / 2), bolt * 0.62, n=6), STEEL)
	for sx in (-1, 1):
		xb = sx * (xr + m (0.012))
		F (pl.box (m (0.066), m (0.10), z_c1 - z_c0 + m (0.03), (xb, 0, (z_c0 + z_c1) / 2 + m (0.015)), bevel=m (0.006)), DARK)
		F (xprism ([(m (0.012), z_c0 - m (0.03)), (m (0.034), z_c0 - m (0.03)), (m (0.034), z_c0 + 0.002), (m (0.012), z_c0 + 0.002)], xb - m (0.012), xb + m (0.012)), STEEL)        # (the pawl)
		Fhigh (pl.join (*[pl.move (pl.rot (pl.bolt (bolt * 0.45, bolt * 0.3), 'y', 90 * sx), (xb + sx * m (0.033), dy * m (0.034), (z_c0 + z_c1) / 2 + m (0.015) + dz * m (0.036))) for dy in (-1, 1) for dz in (-1, 1)]), STEEL)
	rh_ = rfo + m (0.0095)
	xh_ = m (0.042)
	F (pl.tube ([(xh_, -ro - m (0.03), t_f0 - m (0.05)), (xh_, -rh_, t_f1 + m (0.06)), (xh_, -rh_, z_c0 - m (0.05)), (xh_, -(rq + m (0.030)), z_c0 + m (0.02)), (xr * 0.8, -(rq + m (0.022)), z_c0 + m (0.045))],
		0.0045 if big else 0.0035, n=6, bend=m (0.03), dens=0.5), RUBBER)
	# the gland: its nut and wiper; the polished piston (the shock stroke), the stud and the ball
	F (pl.lathe ([(ro, tg - m (0.09)), (ro + m (0.011), tg - m (0.084)), (ro + m (0.011), tg - m (0.022)), (ro * 0.95, tg - m (0.012)), (rpis + m (0.010), tg - m (0.004)), (rpis + m (0.004), tg)], n), ALU)
	F (pl.lathe ([(ro + m (0.0115), tg - m (0.072)), (ro + m (0.019), tg - m (0.068)), (ro + m (0.019), tg - m (0.034)), (ro + m (0.0115), tg - m (0.030))], 12), STEEL)
	F (pl.lathe ([(rpis + m (0.004), tg - 0.001), (rpis + m (0.007), tg + m (0.007)), (rpis + 0.001, tg + m (0.011))], n), RUBBER)
	rball = rpis * 0.92
	t_p1 = L - rball * 2.3
	F (pl.lathe ([(rpis, tg), (rpis, t_p1)], n, dens=0.45), CHROME)
	F (pl.lathe ([(rpis, t_p1 - m (0.05)), (rpis + m (0.007), t_p1 - m (0.046)), (rpis + m (0.007), t_p1), (rball * 0.40, L - rball * 1.2), (rball * 0.40, L - rball * 0.6)], n), STEEL)
	F (pl.sphere (rball, (0, 0, L), 20, 10), CHROME)
	# (the charge valve under its guard, a band clamp)
	tv = tg - m (0.30)
	F (pl.rod ((0, -ro + 0.004, tv), (0, -ro - m (0.030), tv), m (0.010), n=10), STEEL)
	F (pl.rod ((0, -ro - m (0.024), tv), (0, -ro - m (0.042), tv), m (0.0065), n=8), ALU)
	F (pl.box (m (0.056), m (0.012), m (0.08), (0, -ro - m (0.002), tv), bevel=m (0.003)), ALU)
	F (pl.lathe ([(ro + 0.001, tg - m (0.20)), (ro + m (0.005), tg - m (0.198)), (ro + m (0.005), tg - m (0.172)), (ro + 0.001, tg - m (0.17))], n), STEEL)
	for mat, bms in fr.items ():
		put (lay (pl.join (*bms), U, th1), mat, 'primary', bevel=0.0025 if mat in (ALU, ALODINE, DARK) else 0.0, smooth=50 if mat is FOIL else 35)
	# (a warning band about the cylinder below the collar: its seam on the underside)
	hz = m (0.05)
	Rb = ro + 0.0005
	part.add (lay (pl.decal_cyl ('hazard', Rb, z_c1 + m (0.07), hz, 270.0, wrap=True, reps=2 * math.pi * Rb / (hz * 16.0), lift=0.002), U, th1), pl.DECAL, 'primary_marks')

	# ------------------------------------------------------------ the carriage (rides along the strut): a ring
	# about the blanket with a shoe on each rail, a trunnion on each shoe for a brace's eye
	ca = {}
	def Cg (bm, mat): ca.setdefault (mat, []).append (bm)
	Cg (pl.lathe ([(ri, c1 - hl * 0.8), (rq, c1 - hl * 0.8), (rq, c1 + hl * 0.8), (ri, c1 + hl * 0.8), (ri, c1 - hl * 0.8)], n), BRIGHT)
	xsh = xr + m (0.045)                # the shoe's outer face
	eye_w = m (0.050)
	cx = xsh + m (0.016) + eye_w / 2    # the brace's eye
	for sx in (-1, 1):
		Cg (pl.box (xsh - ro - m (0.014), m (0.092), 2 * hl, (sx * (xsh + ro + m (0.014)) / 2, 0, c1), bevel=m (0.006)), BRIGHT)
		Cg (pl.rod ((sx * (xsh - 0.002), 0, c1), (sx * (xsh + m (0.012)), 0, c1), m (0.044), n=22), BRIGHT)
		Cg (pl.rod ((sx * xsh, 0, c1), (sx * (cx + eye_w / 2 + m (0.010)), 0, c1), rpin * 0.86, n=12), STEEL)
		hd = pl.lathe ([(rpin * 1.6, 0), (rpin * 1.6, rpin * 0.25), (rpin * 1.3, rpin * 0.25), (rpin * 1.3, rpin * 0.95), (0, rpin * 0.95)], 6)
		Cg (pl.move (pl.rot (hd, 'y', 90 * sx), (sx * (cx + eye_w / 2 + m (0.006)), 0, c1)), STEEL)
		high (lay (pl.join (*[pl.move (pl.rot (pl.bolt (bolt * 0.5, bolt * 0.35), 'y', 90 * sx), (sx * xsh, dy * m (0.034), c1 + dz * hl * 0.78)) for dy in (-1, 1) for dz in (-1, 1)]), U, th1), STEEL)
	for mat, bms in ca.items ():
		put (lay (pl.join (*bms), U, th1), mat, 'carriage', bevel=0.0025 if mat is BRIGHT else 0.0, smooth=35)

	# ------------------------------------------------------------ the two side braces (one rigid V about the
	# lower hard points' axis): a fork on the lug, an adjusting barrel, the tube, an eye on the carriage's trunnion
	br = {}
	def Bg (bm, mat): br.setdefault (mat, []).append (bm)
	sock = ra + m (0.008)
	pt = m (0.018)                      # a fork's prong
	us = _dir (psi1); ns_ = (-us[1], us[0])
	def sp (t, w): return _add (HL, _add (_mul (us, t), _mul (ns_, w)))
	for sx in (-1, 1):
		A3 = pl.Vector ((sx * xs, HL[0], HL[1])); T3 = pl.Vector ((sx * cx, P1[0], P1[1]))
		d = (T3 - A3).normalized ()
		la_ = (T3 - A3).length
		prong = hull2 (circle2 (HL, m (0.052), 24) + [sp (m (0.105), -m (0.046)), sp (m (0.105), m (0.046))])
		for sd in (-1, 1):
			xp = sx * xs + sd * (lt_ / 2 + m (0.004) + pt / 2)
			Bg (xprism (prong, xp - pt / 2, xp + pt / 2), BRIGHT)
		go = lt_ / 2 + m (0.004) + pt
		shift = abs (d.x) * m (0.15)
		Bg (xprism ([sp (m (0.088), -m (0.05)), sp (m (0.15), -m (0.05)), sp (m (0.15), m (0.05)), sp (m (0.088), m (0.05))], sx * xs + sx * go, sx * xs - sx * (shift + m (0.058))), BRIGHT)
		Bg (pl.rod (A3 + d * m (0.135), A3 + d * m (0.25), m (0.052), n=20, r2=sock), BRIGHT)
		Bg (xpin (sx * xs - go - m (0.012), sx * xs + go + m (0.012), HL, rpin * 0.9), STEEL)
		# (the barrel that sets the brace's length: hexagon flats, a lock nut at each end)
		t0 = m (0.25)
		Bg (pl.along (pl.lathe ([(sock, 0), (sock, m (0.05)), (ra + m (0.004), m (0.058))], 20), A3 + d * t0, T3), BRIGHT)
		Bg (pl.along (pl.lathe ([(ra + m (0.012), 0), (ra + m (0.016), m (0.004)), (ra + m (0.016), m (0.026)), (ra + m (0.012), m (0.03))], 6), A3 + d * (t0 + m (0.065)), T3), STEEL)
		Bg (pl.along (pl.lathe ([(ra + m (0.004), 0), (ra + m (0.009), m (0.006)), (ra + m (0.009), m (0.115)), (ra + m (0.004), m (0.121))], 8), A3 + d * (t0 + m (0.10)), T3), DARK)
		Bg (pl.along (pl.lathe ([(ra + m (0.012), 0), (ra + m (0.016), m (0.004)), (ra + m (0.016), m (0.026)), (ra + m (0.012), m (0.03))], 6), A3 + d * (t0 + m (0.226)), T3), STEEL)
		# the tube, its socket and the eye at the carriage
		e0 = la_ - m (0.30)
		Bg (pl.rod (A3 + d * (t0 + m (0.05)), A3 + d * (t0 + m (0.30)), ra, n=20, caps=False, dens=0.6), ALU)
		# (the tube's blanket: silver foil, taped)
		wrap, tapes = foil_wrap (ra + m (0.007), 0.0, e0 + m (0.012) - (t0 + m (0.275)), 20, m (0.08), m (0.006), seed=3.0 + sx, dens=0.8)
		Bg (pl.along (wrap, A3 + d * (t0 + m (0.275)), T3), FOIL_S)
		rtb = ra + m (0.007) - 0.35 * m (0.006) + m (0.002)
		for zt in tapes[1:-1]:
			Bg (pl.along (pl.lathe ([(rtb - m (0.003), -m (0.015)), (rtb, -m (0.012)), (rtb, m (0.012)), (rtb - m (0.003), m (0.015))], 20, dens=0.7), A3 + d * (t0 + m (0.275) + zt), T3), TAPE_K)
		Bg (pl.along (pl.lathe ([(ra + 0.002, 0), (sock, m (0.02)), (sock, m (0.14)), (m (0.036), m (0.21)), (m (0.036), m (0.27))], 20), A3 + d * e0, T3), BRIGHT)
		high (pl.along (pl.bolts_on_circle (sock, 8, m (0.08), r=0.004, h=0.0025, outward=True), A3 + d * e0, T3), STEEL)
		Bg (xcyl (sx * (cx - eye_w / 2), sx * (cx + eye_w / 2), P1, m (0.046), 22), BRIGHT)
	for mat, bms in br.items ():
		put (pl.join (*bms), mat, 'braces', bevel=0.0025 if mat in (ALU, BRIGHT, DARK) else 0.0, smooth=50 if mat is FOIL_S else 35)

	# ------------------------------------------------------------ the pad, on the ball (turns on it as the leg
	# folds): a spun dish with a rolled rim, radial ribs from the ball's socket to the rim, foil over its top
	zs = sole[1]
	npad = 44 if big else 36
	rr = m (0.016)                      # the rim's roll
	hr = 0.22 * R                       # the rim's height
	th_d = m (0.011)
	rcup = rball * 1.9
	def onpad (bm): return pl.move (bm, (0, sole[0], 0))
	dish = [(0.0, zs), (0.60 * R, zs), (0.75 * R, zs + 0.03 * R), (0.88 * R, zs + 0.09 * R), (0.96 * R, zs + 0.17 * R), (R, zs + hr)]
	roll = [(R + rr * 0.9, zs + hr + rr * 0.35), (R + rr, zs + hr + rr * 1.1), (R + rr * 0.45, zs + hr + rr * 1.9), (R - rr * 0.5, zs + hr + rr * 1.9), (R - rr * 1.2, zs + hr + rr * 1.1), (R - rr * 1.3, zs + hr + rr * 0.1)]
	put (onpad (pl.lathe (dish, npad, sectors=2, dens=0.7)), SOLE, 'pad')
	put (onpad (pl.lathe ([dish[-1]] + roll, npad, sectors=2)), ALU, 'pad')
	# (the blanket over the dish's inside, taped under the rim and about the socket)
	inner = [(R - rr * 1.25, zs + hr + rr * 0.2), (0.945 * R, zs + 0.17 * R + th_d), (0.865 * R, zs + 0.09 * R + th_d), (0.74 * R, zs + 0.03 * R + th_d), (0.59 * R, zs + th_d), (0.40 * R, zs + th_d), (rcup * 0.95, zs + th_d)]
	fb = pl.lathe (inner, npad, sectors=2)
	for q in fb.verts:
		rq_ = math.hypot (q.co.x, q.co.y)
		if rq_ > 0.93 * R or rq_ < rcup: continue
		a = math.atan2 (q.co.y, q.co.x)
		q.co.z += m (0.004) + m (0.006) * (1.3 * _hash (int (round (a / (2 * math.pi) * npad)) % npad, int (round (rq_ * 100)), 5.0) - 0.4) + m (0.003) * math.sin (5 * a + 20 * rq_)
	fb.normal_update ()
	put (onpad (fb), FOIL, 'pad', smooth=50)
	put (onpad (pl.lathe ([(R - rr * 1.3, zs + hr + rr * 0.1), (0.955 * R, zs + 0.195 * R + th_d + m (0.006)), (0.925 * R, zs + 0.15 * R + th_d + m (0.008))], npad)), TAPE, 'pad')
	# (the socket: a cup, the ball's seat and its retaining ring, open wide for the pad to swing)
	cup = [(rcup, zs + th_d - 0.002), (rcup, B[1] - rball * 0.55), (rball * 1.28, B[1] - rball * 0.30), (rball * 1.28, B[1] + rball * 0.30), (rball * 0.96, B[1] + rball * 0.30),
		(rball * 0.90, B[1] - rball * 0.1), (0.0, B[1] - rball * 0.35)]
	put (onpad (pl.lathe (cup, 28, sectors=2)), ALU, 'pad', bevel=0.002)
	high (onpad (pl.bolts_on_circle (rball * 1.62, 8, B[1] - rball * 0.44, r=bolt * 0.5, h=bolt * 0.4)), STEEL)
	nr = 8
	def ribm (i, ang):
		tr_ = m (0.009)
		M = pl.Matrix (((1, 0, 0, 0), (0, 0, 1, -tr_ / 2), (0, 1, 0, 0), (0, 0, 0, 1)))
		o1 = [(rcup * 0.98, zs + th_d), (0.59 * R, zs + th_d), (0.59 * R, zs + 0.085 * R + th_d), (rcup * 0.98, B[1] - rball * 0.6)]
		o2 = [(0.59 * R, zs + th_d), (0.74 * R, zs + 0.03 * R + th_d), (0.865 * R, zs + 0.09 * R + th_d), (0.94 * R, zs + 0.165 * R + th_d), (0.95 * R, zs + hr + rr * 0.6), (0.59 * R, zs + 0.085 * R + th_d)]
		return pl.join (pl.transform (pl.prism (o1, tr_), M), pl.transform (pl.prism (o2, tr_), M))
	put (onpad (pl.ring_of (nr, ribm, a0=22.5)), ALU, 'pad', bevel=0.0015)

	# ------------------------------------------------------------ the poses checked on the model's points
	V_ = {lab: np.array (vs) for lab, vs in verts.items ()}
	def turn (Pts, c, a):
		y, z = Pts[:, 1] - c[0], Pts[:, 2] - c[1]
		return np.stack ([Pts[:, 0], c[0] + y * math.cos (a) - z * math.sin (a), c[1] + y * math.sin (a) + z * math.cos (a)], 1)
	u1 = _dir (th1)
	def posed (s):
		"""the moving groups' points at state s, as the game moves them (linear between the knots)"""
		cs, qs = k.linear (knots, s)
		dth = k.frame (s) - th1
		out = {'primary': turn (V_['primary'], U, dth)}
		out['pad'] = turn (turn (V_['pad'], B, -pad_turn * (1.0 - min (s / PAD_BY, 1.0))), U, dth)
		out['carriage'] = turn (V_['carriage'] - np.array ([0.0, u1[0], u1[1]]) * (c1 - cs), U, dth)
		out['braces'] = turn (V_['braces'], HL, qs - psi1)
		return out
	st = posed (0.0)
	lo_y = {lab: float (vs[:, 1].min ()) for lab, vs in st.items ()}
	hi_y = {lab: float (vs[:, 1].max ()) for lab, vs in st.items ()}
	print ('PARTKIT leg_%s stowed: y from %s to %s; top z %.2f' % (sz['id'], {l: round (q, 3) for l, q in lo_y.items ()}, {l: round (q, 3) for l, q in hi_y.items ()},
		max (float (vs[:, 2].max ()) for vs in st.values ())))
	assert max (hi_y.values ()) < g ('ystow'), 'stowed: standing too far off the host'
	for s in [0.0, 0.004, 0.01, 0.02, 0.035] + [i / 40 for i in range (2, 40)]:
		ps = posed (s)
		for lab, vs in ps.items ():
			assert float (vs[:, 1].min ()) > 0.012, 'state %.3f: %s passes through the host (y %.3f)' % (s, lab, float (vs[:, 1].min ()))
			for pln in fixed:
				ins = (vs @ pln[:, :3].T - pln[:, 3] < -0.002).all (axis=1)
				assert not ins.any (), 'state %.3f: %s passes through a base fitting' % (s, lab)
		# (the braces and the pad stay clear of the strut: its blanket and rails, its piston)
		uu = _dir (k.frame (s)); nn = (-uu[1], uu[0])
		for lab, rmin, ta, tb in (('braces', xr + rt + 0.002, t_f1, tg), ('pad', rpis + 0.001, tg, L - rball * 1.3)):
			vs = ps[lab]
			t = (vs[:, 1] - U[0]) * uu[0] + (vs[:, 2] - U[1]) * uu[1]
			w = (vs[:, 1] - U[0]) * nn[0] + (vs[:, 2] - U[1]) * nn[1]
			bad = (t > ta) & (t < tb) & (np.hypot (vs[:, 0], w) < rmin)
			assert not bad.any (), 'state %.3f: %s passes through the strut' % (s, lab)
	assert abs (float (V_['pad'][:, 2].min ()) - zs) < 1e-6

	# ------------------------------------------------------------ the sheet, the nodes, the animation
	if not os.environ.get ('LEG_NOBAKE'): pl.bake (part, 'leg_' + sz['id'], 1024, pl._work)
	part.hull_exempt = True
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), g ('node'), up=(0, 0, 1))
	part.touchdown ('foot', (0, sole[0], sole[1]))
	part.pivot ('deploy', 'primary', ['primary', 'primary_marks'], (0, U[0], U[1]), (1, 0, 0), angle=math.degrees (th1 - th0), range_=(0.0, 1.0))
	part.pivot ('deploy', 'pad', ['pad'], (0, B[0], B[1]), (1, 0, 0), angle=math.degrees (pad_turn), range_=(0.0, PAD_BY), parent='primary')
	for i in range (PIECES):
		# (the V turns about a fixed axis: its pieces all name its group. The carriage's pieces are a chain
		# under the strut, its group on the last one only: a group named by several components that share a
		# parent would be given the parent's turn once for each)
		part.pivot ('deploy', 'brace%02d' % i, ['braces'], (0, HL[0], HL[1]), (1, 0, 0), angle=math.degrees (k.psi (knots[i + 1]) - k.psi (knots[i])), range_=(knots[i], knots[i + 1]))
		dc = k.c (knots[i + 1]) - k.c (knots[i])
		part.pivot ('deploy', 'carriage%02d' % i, ['carriage'] if i == PIECES - 1 else [], (0, P1[0], P1[1]), (1, 0, 0), shift=(0.0, u1[0] * dc, u1[1] * dc),
			range_=(knots[i], knots[i + 1]), parent='primary' if i == 0 else 'carriage%02d' % (i - 1))

	# collision shapes (deployed): the three fittings, the strut, the two braces, the pad
	part.hull ([(sx * (uw + 0.02), yy, U[1] + dz * (uz + 0.02)) for sx in (-1, 1) for yy in (-0.03, yt) for dz in (-1, 1)] +
		[(sx * (xe + ew / 2), U[0] + dy * rboss, U[1] + dz * rboss) for sx in (-1, 1) for dy in (-1, 1) for dz in (-1, 1)])
	for pts in foot_hull: part.hull (pts)
	def P3 (x, q): return (x, q[0], q[1])
	nu = (-u1[1], u1[0])
	def fp (t, w): return _add (U, _add (_mul (u1, t), _mul (nu, w)))
	part.hull ([P3 (sx * ro, fp (t, w)) for sx in (-1, 1) for w in (-ro, ro) for t in (0.0, tg)] + [P3 (sx * rpis, fp (t, w)) for sx in (-1, 1) for w in (-rpis, rpis) for t in (tg, L)])
	for sx in (-1, 1):
		A3 = pl.Vector ((sx * xs, HL[0], HL[1])); T3 = pl.Vector ((sx * cx, P1[0], P1[1]))
		part.hull ([tuple (q + pl.Vector ((dx * ra, dy * ns_[0] * ra, dy * ns_[1] * ra))) for q in (A3, T3) for dx in (-1, 1) for dy in (-1, 1)])
	part.hull ([(R * math.cos (2 * math.pi * i / 16), sole[0] + R * math.sin (2 * math.pi * i / 16), zs + hr) for i in range (16)] +
		[(R * 0.62 * math.cos (2 * math.pi * i / 16), sole[0] + R * 0.62 * math.sin (2 * math.pi * i / 16), zs) for i in range (16)] + [(0, B[0], B[1] + rball)])

	# the numbers. Mass: 10 kg x (hinge to foot length [m]) squared (struts, braces and fittings sized by a load
	# that grows with the leg's length squared), rounded to 5 kg. CG: deployed, 0.40 of the way from the upper
	# hinge to the foot (the fittings and the braces near the host, the pad at the far end).
	mass = 5.0 * round (10.0 * L * L / 5.0)
	cgp = _add (U, _mul (_sub (B, U), 0.40))
	# the touchdown spring: this leg's share of the ship (a quarter of 20 t, or of 5 t) sinks 'defl' at rest;
	# damping 0.8 of critical for that mass
	ml = g ('mload')
	stiff = ml * 9.81 / g ('defl')
	damp = 0.8 * 2.0 * math.sqrt (stiff * ml)
	return {
		'mass': mass, 'massRule': '10 kg x (hinge-to-foot length %.2f m) squared' % L,
		'cg': [0, pl.rnd (cgp[0], 2), pl.rnd (cgp[1], 2)], 'inertia': 'auto',
		'structure': {'loadFactor': 6},
		'touchdownSpec': {'stiffness': float ('%.3g' % stiff), 'damping': float ('%.3g' % damp), 'mu': 1.0},
		'reach': {'out': sole[0], 'down': -sole[1]},
		'mechanism': {'strutLength': pl.rnd (L, 4), 'braceLength': pl.rnd (v, 4), 'carriageTravel': pl.rnd (c1 - k.c (0.0), 4), 'pieces': PIECES, 'pinWithin': pl.rnd (worst, 4),
			'hullDiameter': sz['for'], 'braceSpread': pl.rnd (2 * xs, 3)},
	}
