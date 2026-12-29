# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's machinery (run inside Blender; called by dgv_build): landing gear, hinges, jacks and lines of the
doors, the radiator's coolant circuit, the docking port, the engines' plumbing, thruster nozzles, actuators, lamps
and the console. Built with dgv_kit; Orbiter's frame.

Everything here is inside the skin or in an opening; the outer skin is not touched. Parts that move share the hinge
of what they are bolted to, or have their own linkage (dgv_kit.jack, brace). What stands still becomes the group
`Mech`. right-hand parts are built and mirrored."""

import math
import dgv_nosevessel as NV
import bpy, bmesh
from mathutils import Vector, Matrix
import dgv_lib as L
from dgv_lib import B
import dgv_kit as K
import dgv_bells as DB
from dgv_kit import Kit

LAMPS = []          # {name, circuit, pos, dir, group}

def lamp (name, circuit, pos, d, group):
	LAMPS.append ({'name': name, 'circuit': circuit, 'pos': [round (c, 3) for c in pos], 'dir': [round (c, 4) for c in Vector (d).normalized ()], 'group': group})

def rot (v, axis, deg): return Matrix.Rotation (math.radians (deg), 3, Vector (axis)) @ Vector (v)

class Lens:
	"""the lens group of a circuit: its own material, white glass, dark until the module lights it"""
	def __init__ (self): self.k = {}
	def kit (self, name):
		if name not in self.k: self.k[name] = Kit ()
		return self.k[name]

def lamp_material (name):
	m = bpy.data.materials.get (name)
	if m: return m
	m = bpy.data.materials.new (name); m.use_nodes = True
	c = [0.13, 0.145, 0.165, 1.0] if name in ('lamp_land', 'lamp_dock', 'lamp_flood') else [0.62, 0.64, 0.66, 1.0]          # (clear glass over its reflector looks dark until it is lit; the bars' is frosted)
	m.diffuse_color = c; m["orb_mat_name"] = name; m["orb_mat_diffuse"] = c; m["orb_mat_ambient"] = list (c)
	m["orb_mat_specular"] = [0.9, 0.9, 0.9, 1.0]; m["orb_mat_power"] = 80.0
	m["orb_mat_emissive"] = [0.0, 0.0, 0.0, 1.0]
	return m

def console_material ():
	m = lamp_material ('console')
	m["orb_mat_diffuse"] = [1.0, 1.0, 1.0, 1.0]; m["orb_mat_ambient"] = [1.0, 1.0, 1.0, 1.0]
	m["orb_tex"] = 'DeltaGliderV/dgvb_console.dds'
	return m

def round_lamp (h, l, p, d, r, depth, fin='dark', bezel='alu', n=26):
	"""a round lamp: a finned can in kit h with a screwed bezel; behind it seven reflector cups in a dark plate, each with its
	ribbed lens in kit l"""
	p = Vector (p); d = Vector (d).normalized (); u, v = K.ortho (d)
	h.turn (p, d, [(0, -depth, fin), (r * .42, -depth, fin), (r * .50, -depth * .94, fin), (r * .86, -depth * .52, fin), (r * 1.02, -depth * .46, fin), (r * 1.06, -.010, fin), (r * 1.20, -.008, bezel), (r * 1.20, .003, bezel), (r * 1.15, .007, bezel), (r * 1.01, .007, bezel),
	               (r * .98, -.004, 'seal'), (0, -.004, 'black')], n, fin, exact=True, fine=True)
	for i in range (2): h.band (p - d * depth * (.60 + .14 * i), d, r * (.70 - .12 * i), r * (.92 - .11 * i), 0, .0022, 18, fin)          # (cooling fins)
	h.bolts (p + d * .007, d, r * 1.085, 6, .0034, .0018, 'steel', a0=.3)
	for i in range (7):
		a = math.pi / 3 * i; c = p + ((u * math.cos (a) + v * math.sin (a)) * r * .635 if i < 6 else Vector ()); q = r * .295
		h.turn (c, d, [(q * 1.06, -.0035), (q * 1.02, .0005), (q * .90, -.0015)], 12, 'reflect', exact=True, fine=True)
		l.turn (c, d, [(q * .94, -.0030), (q * .72, .0014), (0, .0030)], 12, exact=True, fine=True)

def bar_lamp (h, l, p, d, u, length, w=0.034, depth=0.02):
	"""a strip lamp: a channel with a lens, facing d, long along u"""
	p = Vector (p); d = Vector (d).normalized (); u = Vector (u).normalized (); s = d.cross (u)
	h.box (p - d * depth * 0.5, (length, w, depth), 'white', u=u, v=s, ch=0.003)
	for k in (1, -1): h.box (p + u * (k * (length / 2 + 0.006)), (0.014, w * 0.9, 0.012), 'dark', u=u, v=s, ch=0.002)
	l.box (p + d * 0.002, (length * 0.94, w * 0.66, 0.008), u=u, v=s, ch=0.003)

class Inner:
	"""the inner face of a panel: points on it, seen from inside the ship"""
	def __init__ (self, *obs):
		bm = bmesh.new ()
		for o in obs: bm.from_mesh (bpy.data.objects[o].data)
		self.t = L.BVHTree.FromBMesh (bm); bm.free ()
	def at (self, p, d):
		"""the first point the ray from p along d meets, and the panel's normal there towards p"""
		h = self.t.ray_cast (B (p), B (d).normalized ())
		if h[0] is None: return None, None
		n = B (h[1]); d = Vector (d)
		return B (h[0]), (n if n.dot (d) < 0 else -n)
	def run (self, p0, p1, d, n):
		"""points on the panel under the line p0 p1, looking along d: ([points], [normals])"""
		P, N = [], []
		for i in range (n + 1):
			q, m = self.at (Vector (p0).lerp (Vector (p1), i / n), d)
			if q is not None: P.append (q + m * -0.0005); N.append (m)
		return P, N

class Both:
	"""the inner faces of a right-hand part and of its twin on the left, looked at as one on the right: the face that stands
	higher counts (the two are cut into triangles differently, and what lies on the right one goes on the left one too)"""
	def __init__ (self, name): self.a, self.b = Inner (name), Inner (K.left (name))
	def at (self, p, d):
		p, d = Vector (p), Vector (d); m = lambda v: Vector ((-v.x, v.y, v.z)); q, n = self.a.at (p, d); r, s = self.b.at (m (p), m (d))
		if q is None or r is None: return None, None
		return (q, n) if (q - p).length <= (r - Vector ((-p.x, p.y, p.z))).length else (m (r), m (s))

def lined (k, I, at, us, ws, d, t, fin, lift=0.0):
	"""a panel of the finish fin, t high, on a part's curved inner face: at (u, w) = a point before it, d = which way to look. Nothing
	where the face ends"""
	P, N = [], []
	for u in us:
		q = [I.at (at (u, w), d) for w in ws]
		if any (p is None for p, _ in q): return False
		P.append ([p + n * lift for p, n in q]); N.append ([n for _, n in q])
	k.shell (P, N, t, fin); return True

def steps (a, b, n): return [a + (b - a) * i / n for i in range (n + 1)]

# ================================================================ the landing gear

def wheel (k, t, c, r, w, out, brake):
	"""a wheel: the tyre in kit t, standing on the ground (its foot pressed flat); rim, disc, tie bolts and brake in kit k.
	out: +1 if its outer face looks to +x"""
	c = Vector (c); X = Vector ((out, 0, 0)); u, v = Vector ((0, 1, 0)), Vector ((0, 0, 1))
	h = w / 2
	half = [(.640, .82), (.72, .975), (.80, 1.0), (.915, .905), (.985, .66)]
	prof = [(r * a, h * b) for a, b in half]          # (then the tread; its four grooves are drawn)
	prof += [(r, h * .36)]
	n0 = len (t.bm.verts); t.turn (c, (1, 0, 0), prof + [(a, -b) for a, b in prof[::-1]], 48, 'rubber', exact=True)
	t.bm.verts.ensure_lookup_table ()
	for q in t.bm.verts[n0:]:          # (the foot: the tyre grows a little there and is laid flat on the ground, its walls bulging)
		p = B (q.co) - c; rr = math.hypot (p.y, p.z); s = max (0.0, 1 - math.acos (max (-1.0, min (1.0, -p.y / rr))) / .62); s = s * s * (3 - 2 * s); f = max (0.0, (rr / r - .62) / .38)
		k_ = 1 + .017 * s * f; q.co = B (c + Vector ((p.x * (1 + .075 * s * math.sin (math.pi * min (1.0, f * 1.15))), max (p.y * k_, -r), p.z * k_)))
	# the rim: two half wheels with their flanges, open inside
	k.turn (c, X, [(r * a, h * b) for a, b in ((.604, .905), (.655, .930), (.668, .880))][::-1] + [(r * .572, h * .22)], 48, 'cast', exact=True, inward=True)
	k.turn (c, X, [(r * .572, h * .22), (r * .562, -h * .60), (r * .604, -h * .90), (r * .655, -h * .92)], 24, 'white', exact=True, inward=True)
	# its disc: dished, with eight windows, and the ring of tie bolts that holds the halves together
	win = [[((r * a) * math.cos (m + b), (r * a) * math.sin (m + b)) for a, b in ((.302, -.14), (.345, -.225), (.445, -.232), (.478, -.13), (.478, .13), (.445, .232), (.345, .225), (.302, .14))] for m in (math.pi / 4 * i for i in range (8))]
	rim = [(r * .590 * math.cos (math.pi / 24 * i), r * .590 * math.sin (math.pi / 24 * i)) for i in range (48)]; hub = [(r * .150 * math.cos (math.pi / 6 * i), r * .150 * math.sin (math.pi / 6 * i)) for i in range (12)]
	k.plate (rim, c + X * h * .40, u, X.cross (u), .018, 'cast', holes=win + [hub], ch=.0032, back=False)
	def dish (rad): return 0.0
	at = lambda a, rad: u * (rad * math.cos (a)) + v * (rad * math.sin (a))
	for i in range (10):
		a = 2 * math.pi * (i + .5) / 10; q = c + at (a, r * .527) + X * (h * .40 + .009 + dish (r * .527)); k.bolt (q, X, .0092, .0085)
	# the hub: bearing housing, dust cover with its screws, the axle's end nut
	z = h * .40 + dish (r * .15)
	k.turn (c, X, [(r * .285, z + .008, 'cast'), (r * .215, z + .016, 'cast'), (r * .200, z + .020, 'cast'), (r * .172, z + .024, 'alu'), (r * .120, z + .030, 'alu'), (r * .110, z + .045, 'alu'), (0, z + .047, 'alu')], 20, 'cast', exact=True)
	k.bolts (c + X * (z + .0275), X, r * .146, 5, .0050, .0040, 'steel', a0=.2)
	k.turn (c + X * (z + .046), X, [(r * .046, 0), (r * .042, .010), (0, .012)], 6, 'steel', exact=True)
	k.cyl (c + X * (h * .40) + at (.39, r * .500), c + X * (h * .40 + .034) + at (.39, r * .515), .0045, 8, 'brass'); k.cyl (c + X * (h * .40 + .030) + at (.39, r * .514), c + X * (h * .40 + .042) + at (.39, r * .518), .0062, 8, 'yellow')          # (the valve and its cap)
	for a in (1.96, 3.53, 5.10): k.turn (c + at (a, r * .500) + X * (h * .40 + .009 + dish (r * .5)), X, [(.0090, -.002), (.0085, .003), (.0050, .003), (0, .0022, 'brass')], 10, 'steel')          # (fuse plugs: they let the tyre down before it bursts)
	if brake:
		# the stack: carbon rotors and stators, their edges seen through the windows; drive keys along the barrel; the housing with its pistons inboard
		pr = []
		for i in range (3): x = h * (.20 - .26 * i); pr += [(r * .478, x, 'carbon'), (r * .478, x - h * .100, 'hot'), (r * .430, x - h * .102, 'carbon'), (r * .430, x - h * .160, 'carbon')]
		k.turn (c, X, [(r * .20, h * .20, 'carbon')] + pr, 14, 'carbon', exact=True)
		for i in range (8): a = 2 * math.pi * (i + .5) / 8; k.box (c + at (a, r * .520) - X * h * .22, (h * .92, .016, .026), 'steel', u=X, v=at (a, 1.0), ch=.002)
		k.turn (c, X, [(r * .515, -h * .64, 'steel'), (r * .515, -h * .78, 'steel'), (r * .47, -h * .92, 'cast'), (r * .24, -h * .98, 'cast'), (r * .20, -h * .98, 'cast')], 24, 'cast', exact=True)
		for i in range (7):
			a = 2 * math.pi * (i + .5) / 7; q = c + at (a, r * .365); k.turn (q, -X, [(.0285, h * .92), (.0275, h * 1.13), (0, h * 1.13)], 10, 'alu', exact=True)
		k.hoop (c - X * h * 1.02, X, r * .275, .0045, 16, 5, 'steel')
	else:
		k.turn (c, X, [(r * .56, -h * .10), (r * .3, -h * .16), (r * .16, -h * .34), (r * .16, -h * .80), (r * .10, -h * .84)], 24, 'white')
		for i in range (8): a = 2 * math.pi * (i + .5) / 8; d = at (a, 1.0); k.strip ([c + d * r * .17 - X * h * .20, c + d * r * .53 - X * h * .13], -X, .010, .018, 'white')

def torque_links (k, up, lo, knee, x0, x1, fin='cast'):
	"""scissor links: two A-shaped forgings from the lugs `up` (on the cylinder) and `lo` (on the axle's collar), each
	x0 wide there, to the knee, x1 wide"""
	X = Vector ((1, 0, 0))
	for a in (up, lo):
		a = Vector (a); d = Vector (knee) - a; ln = d.length; e = d.normalized (); nn = X.cross (e)
		k.plate ([(-x0, -.010), (-x0 * 1.02, .020), (-x0 * .80, ln * .36), (-x1 * 1.05, ln * .80), (-x1, ln + .010), (x1, ln + .010), (x1 * 1.05, ln * .80), (x0 * .80, ln * .36), (x0 * 1.02, .020), (x0, -.010)], a, X, d, .013, fin,
		         holes=[[(-x0 * .56, .034), (-x0 * .50, ln * .36), (-x1 * .50, ln * .70), (0, ln * .75), (x1 * .50, ln * .70), (x0 * .50, ln * .36), (x0 * .56, .034), (0, .026)]], ch=.003)
		for q in (1, -1):          # (the forging's flanges stand both ways)
			for s in (1, -1): k.strip ([a + X * s * x0 * .93 + d * .03, a + X * s * x0 * .74 + d * .36, a + X * s * x1 * .96 + d * .80, a + X * s * x1 * .92 + d * .97], nn * q, .0075, .017, fin)
		k.turn (a - X * (x0 + .004), X, [(0, 0), (.0215, 0), (.0225, .002), (.0225, .020), (.0215, .022)], 18, fin); k.turn (a + X * (x0 + .004), -X, [(0, 0), (.0215, 0), (.0225, .002), (.0225, .020), (.0215, .022)], 18, fin)
		for s in (1, -1): k.turn (a + X * s * (x0 + .003), X * s, [(.017, 0), (.017, .003), (.0125, .003), (.0125, .012), (.0075, .012), (.0075, .017), (0, .017)], 6, 'steel', exact=True); k.cyl (a + X * s * (x0 + .017) - e * .010, a + X * s * (x0 + .017) + e * .010, .0014, 4, 'steel')
	q = Vector (knee)
	k.turn (q - X * (x1 + .012), X, [(0, 0), (.0195, 0), (.0205, .0015), (.0205, 2 * x1 + .0225), (.0195, 2 * x1 + .024), (0, 2 * x1 + .024)], 18, 'steel')
	for s in (1, -1): k.turn (q + X * s * (x1 + .012), X * s, [(.0175, 0), (.0175, .009), (.0090, .010), (.0090, .018), (0, .018)], 6, 'steel', exact=True)
	k.cyl (q + X * .0 + Vector ((0, .0205, 0)), q + Vector ((0, .030, 0)), .0032, 6, 'brass')          # (its grease nipple)

def link_maker (w, t, fin='white', zs=0.0, spring=False):
	"""a brace link: an I-section arm with forked ends, thickness w along the pin"""
	def make (k, a, b, ax):
		o = ax * zs; a = a + o; b = b + o; d = (b - a); ln = d.length; d.normalize (); s = ax.cross (d)
		k.eye (a, ax, t * .78, w * 1.7, fin, n=12); k.eye (b, ax, t * .78, w * 1.7, fin, n=12)
		k.cyl (a - ax * w * 1.4, a + ax * w * 1.4, t * .34, 10, 'steel'); k.cyl (b - ax * w * 1.4, b + ax * w * 1.4, t * .34, 10, 'steel')
		k.box ((a + b) / 2, (ln - t * .9, t * .72, w * .5), fin, u=d, v=s, ch=0.002)
		for q in (1, -1): k.box ((a + b) / 2 + s * (q * t * .40), (ln - t * 1.2, t * .2, w), fin, u=d, v=s, ch=0.002)
		if spring:
			for i in range (3): k.hoop (a + d * (ln * .30 + i * 0.034) + s * t * .95, d, 0.010, 0.0035, 6, 4, 'steel')
			k.cyl (a + d * ln * .24 + s * t * .95, a + d * (ln * .30 + 0.13) + s * t * .95, 0.0045, 8, 'steel')
			for h in (ln * .24, ln * .30 + 0.13): k.box (a + d * h + s * t * .65, (0.012, t * .75, w * .8), fin, u=d, v=s, ch=0.002)
	return make

def leg (col, name, g, main):
	"""a leg, modelled down. The strut leans in to its trunnion on the main gear, so that it lies between the outer
	door and the well's roof when it is up."""
	P = Vector (g['pivot']); A = Vector (g['axle']); LN = P.y - A.y
	k = Kit (); t = Kit ()
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	off = (lambda d: 0.078 * (1 - d / LN)) if main else (lambda d: 0.0)
	C = lambda d, x=0.0, z=0.0: Vector ((P.x - off (d) + x, P.y - d, P.z + z))
	ax = (C (LN) - C (0)).normalized ()
	F = -1.0 if main else 1.0          # (the lines run down the side away from the torque links)
	r, w = g['r'], g['w']
	if main:
		d0, dj, dg, dc = 0.075, 0.52, 1.14, 1.585           # the strut's head, the arms' joint, the gland, the axle's collar
		R0, R1, Rp = 0.050, 0.064, 0.043
	else:
		d0, dj, dg, dc = -0.03, 0.42, 0.99, 1.40
		R0, R1, Rp = 0.060, 0.062, 0.042
	# --- the main fitting: a cast cylinder with its forged lands, the gland nut with its spanner slots, the bright piston
	k.turn (C (0), ax, [(0, d0), (R0 * .55, d0), (R0 * .62, d0 + .004), (R0 * .62, d0 + .010), (R0 * .95, d0 + .014), (R0, d0 + .03), (R0, dj - .12), (R0 * 1.05, dj - .10), (R1 * 1.17, dj - .05), (R1 * 1.20, dj - .03), (R1 * 1.20, dj + .03), (R1 * 1.17, dj + .05), (R1 * 1.03, dj + .10), (R1, dj + .12),
	                    (R1, dg - .235), (R1 * 1.05, dg - .228), (R1 * 1.14, dg - .205), (R1 * 1.14, dg - .130), (R1 * 1.05, dg - .107), (R1, dg - .100), (R1, dg - .062), (R1 * 1.06, dg - .060, 'alu'), (R1 * 1.20, dg - .052, 'alu'), (R1 * 1.20, dg - .010, 'alu'), (R1 * 1.12, dg, 'alu'), (R1 * .90, dg + .002, 'alu'), (R1 * .86, dg + .014, 'seal'), (Rp, dg + .016, 'seal')], 28, 'cast', exact=True)
	for i in range (10):          # (the nut's slots, and its locking tab)
		a = 2 * math.pi * i / 10; u_ = X * math.cos (a) + Z * math.sin (a); k.box (C (dg - .031) + u_ * R1 * 1.195, (.012, .040, .0035), 'dark', u=u_.cross (ax), v=ax, ch=0)
	k.turn (C (0), ax, [(Rp, dg - .01), (Rp, dc - .040, 'chrome'), (Rp * 1.10, dc - .036, 'steel'), (Rp * 1.10, dc - .028, 'steel'), (R1 * .92, dc - .020), (R1 * 1.0, dc - .008), (R1 * 1.0, dc + .046), (R1 * .92, dc + .060), (Rp * 1.20, dc + .085), (Rp * 1.18, LN - .075), (Rp * 1.34, LN - .050),
	                    (Rp * 1.40, LN - .030), (Rp * 1.40, LN + .030), (Rp * 1.2, LN + .050), (Rp * .60, LN + .058), (Rp * .55, LN + .066, 'steel'), (0, LN + .066, 'steel')], 24, 'cast', exact=True)
	# the axle, through its lug
	k.cyl (A - X * (g['track'] + w * .3), A + X * (g['track'] + w * .3), 0.030, 16, 'steel')
	k.turn (A - X * .070, X, [(.030, 0), (.050, .002), (.054, .008), (.054, .040), (.050, .050), (.050, .090), (.054, .100), (.054, .132), (.050, .138), (.030, .140)], 30, 'cast')
	for s in (1, -1): k.turn (A + X * s * .070, X * s, [(.044, 0), (.044, .006), (.036, .007), (.036, .012), (.030, .012)], 18, 'steel')
	# --- the trunnion and its arms
	if main:
		for s in (1, -1):
			b = P + Z * (s * .32)
			k.pipe ([b, b + Vector ((-.058, -.045, 0)), C (.20, 0, s * .20), C (dj, 0, s * .035)], 0.024, 14, 'cast', bend=.06, seg=5)
			k.plate ([(.050, -.060), (.050, .125), (.085, .150), (.170, -.030), (.170, -.050), (.075, -.085)], C (.29), Z * s, Y, .009, 'cast', holes=[[(.078 + .017 * math.cos (q), .035 + .028 * math.sin (q)) for q in (math.tau * i / 10 for i in range (10))]], ch=0)          # (the web between arm and strut)
			k.turn (C (.20, 0, s * .20) - ax * .028, ax, [(.024, 0), (.029, .004), (.029, .052), (.024, .056)], 16, 'cast')
			k.cyl (P + Z * (s * .285), P + Z * (s * .455), 0.021, 16, 'steel')
			k.turn (P + Z * (s * .392), Z * s, [(.021, 0), (.029, .001), (.029, .012), (.024, .014), (.024, .030), (.029, .032), (.029, .040), (.021, .041)], 20, 'cast')
		k.pipe ([C (.20, 0, -.20), C (.20, 0, .20)], 0.017, 10, 'white')
	else:
		k.cyl (P - X * .30, P + X * .30, 0.034, 26, 'cast')
		for s in (1, -1):
			k.cyl (P + X * (s * .245), P + X * (s * .275), 0.046, 20, 'white'); k.cyl (P + X * (s * .28), P + X * (s * .322), 0.026, 16, 'steel')
			k.pipe ([P + X * (s * .23), C (dj, s * .035)], 0.021, 14, 'cast')
			k.plate ([(.055, -.018), (.215, -.020), (.225, -.050), (.085, -.300), (.055, -.320)], C (0), X * s, Y, .010, 'cast', holes=[[(.088, -.050), (.170, -.052), (.176, -.066), (.094, -.200), (.085, -.200)]], ch=0)          # (the web between crossbeam, strut and brace)
			k.turn (P + X * (s * .150), X * s, [(.034, 0), (.040, .003), (.040, .018), (.034, .021)], 22, 'cast')
	# --- the torque links, opposite the lines
	zl = -F
	up = C (dg - .165, 0, zl * (R1 + .018)); lo = C (dc + .02, 0, zl * (R1 + .012)); knee = C ((dg - .165 + dc + .02) / 2 + .01, 0, zl * .235)
	torque_links (k, up, lo, knee, 0.050, 0.022)
	for q in (up, lo):
		for s in (1, -1): k.plate ([(-.026, -.022), (-.026, .022), (.004, .020), (.016, .009), (.016, -.009), (.004, -.020)], q + X * s * .029, Z * zl, Y, .013, 'cast', ch=.0025)
	# --- lines: two hydraulic pipes and two cables down the cylinder, hoses past the sliding part, on to the axle
	for i, (x, rr, fin) in enumerate (((-.027, .0055, 'steel'), (-.009, .0055, 'steel'), (.010, .0050, 'orange'), (.025, .0040, 'black'))):
		z = F * math.sqrt (max (0.0, R1 * R1 - x * x)) + F * .010
		k.pipe ([C (dj + .095 if main else .492, x, z), C (dg - .27, x, z)], rr, 8, fin)
		if i < 3: k.turn (C (dg - .285, x, z), ax, [(rr, 0), (.0088, .002), (.0088, .012), (.0070, .013), (.0070, .020), (.0092, .021), (.0092, .034), (rr, .036)], 6, 'blue' if i < 2 else 'dark', exact=True)
		if i < 2 or not main:          # (hose: slack enough for the strut's stroke)
			P_ = [C (dg - .252, x, z), C (dg - .15, x * 1.15, z + F * .018), C (dg + .02, x * 1.9, F * .150), C ((dg + dc) / 2 + .08, x * 2.1, F * .150), C (dc - .02, x * 1.6, F * (R1 + .040)), C (dc + .02, x, F * (R1 + .010))]
			if i < 2: k.hose (P_, .0070, 'braid', bend=.12, seg=3, end='steel', nut='blue')
			else: k.pipe (P_, .0062 if i == 2 else .0045, 8, 'rubber', bend=.12, seg=5)
	if main:          # (the strut's upper half: forged lands, ribs down both flanks, the lines and the harness from the trunnion on its inboard side, the side brace's lug)
		for d in (.185, .345): k.turn (C (d), ax, [(R0 * .98, 0), (R0 * 1.13, .007), (R0 * 1.13, .025), (R0 * .98, .032)], 22, 'cast', exact=True)
		for s in (1, -1): k.strip ([C (.217, 0, s * (R0 - .003)), C (.345, 0, s * (R0 - .003))], Z * s, .016, .013, 'cast', ch=.003); k.strip ([C (.377, 0, s * (R0 - .002)), C (dj - .085, 0, s * R0)], Z * s, .016, .013, 'cast', ch=.003)
		q_ = lambda d, a, h: C (d, -(R0 + h) * math.cos (a), (R0 + h) * math.sin (a))
		for a, rr, fin in ((-.42, .0060, 'steel'), (-.08, .0060, 'steel'), (.30, .0080, 'orange')):
			k.pipe ([q_ (.100, a, .004), q_ (.150, a, .014), q_ (dj - .130, a, .014), q_ (dj - .060, a, .030), q_ (dj + .045, a, .034), q_ (dj + .100, a, .021)], rr, 8, fin, bend=.03, seg=1)
		for d in (.268, .425):
			k.box (q_ (d, -.06, .013), (.070, .020, .022), 'alu', u=Z, v=-X, ch=.003); [k.bolt (q_ (d, a, .0225), -X, .0045, .004) for a in (-.245, .105)]
		for s in (1, -1): k.plate ([(.520, -.020), (.560, -.058), (.602, -.034), (.640, -.034), (.690, -.058), (.735, -.020)], Vector ((P.x, P.y, P.z)) + Z * s * .016 - X * off (.62), Y * -1, X, .008, 'cast', ch=0)
		c_ = C (dg - .165, 0, zl * (R1 + .018)) + X * .046; k.box (c_, (.022, .040, .026), 'grey', ch=.003); k.pipe ([c_ + Y * .020, c_ + Y * .060 - Z * zl * .010, C (dg - .30, .050, zl * .046), C (dj + .13, .046, zl * .050)], .0042, 6, 'black', bend=.02, seg=1)          # (the switch that knows the weight is on the wheels)
	if main:          # (they come down the rear arm to a junction block)
		k.box (C (dj + .085, 0, F * (R1 + .012)), (.080, .034, .036), 'alu', ch=.004); [k.bolt (C (dj + .085, x, F * (R1 + .030)), Z * F, .0045, .004) for x in (-.030, .033)]
	for d in (dj + .175, dj + .29, dg - .315):          # (clamp blocks: two halves and their screws)
		if d > dg - .30: continue
		k.box (C (d, 0, F * (R1 + .009)), (.074, .016, .024), 'dark', ch=.003); [k.bolt (C (d, x, F * (R1 + .021)), Z * F, .0042, .004) for x in (-.018, .001, .033)]
	k.box (C ((dg + dc) / 2 + .02, -.038 if main else 0, F * .1505), (.056 if main else .082, .012, .018), 'dark', ch=0)          # (the hoses' spacer)
	k.box (C (dc + .02, 0, F * (R1 + .006)), (.070, .050, .026), 'alu', ch=.004); [k.bolt (C (dc + .02 + b * .017, a_ * .028, F * (R1 + .019)), Z * F, .0045, .004) for a_ in (1, -1) for b in (1, -1)]
	if main:
		for s in (1, -1):          # (from the manifold round to each brake)
			k.pipe ([C (dc + .04, s * .018, F * (R1 + .004)), C (dc + .12, s * .040, F * .058), Vector ((A.x + s * .050, A.y + .19, A.z + F * .05)), Vector ((A.x + s * .058, A.y + .135, A.z + F * .02))], .0055, 8, 'steel')
			k.turn (Vector ((A.x + s * .044, A.y + .133, A.z + F * .02)), X * s, [(0, 0), (.0115, 0), (.0115, .012), (.008, .013), (.008, .026), (0, .026)], 6, 'blue', exact=True)
	# --- the charging valve in its guarded boss, the data plates, the jacking dome, the tow lug
	b_ = C (dg - .168, R1 * .80, F * R1 * .80); e_ = (X + Z * F).normalized (); k.turn (b_, e_, [(.017, 0), (.016, .012), (.009, .013), (.009, .020), (.0065, .021), (.0065, .032), (0, .032)], 12, 'brass')
	sd = -1 if main else 1          # (the side a reader stands on)
	k.label (C (dj + .20, sd * (R1 + .0006), 0), X * sd, Y, .074, .046, ['MAIN LANDING GEAR' if main else 'NOSE LANDING GEAR', 'P/N 501-32-' + ('110' if main else '210'), 'S/N 0004  INSP 214'], bg='alu')
	k.label (C (dg - .168, sd * (R1 * 1.14 + .0006), 0), X * sd, Y, .080, .042, ['STRUT: NITROGEN ONLY', '%s BAR EXTENDED' % ('124' if main else '86')], fg='white', bg='red')
	k.label (C (dc + .02, sd * (R1 + .0008), 0), X * sd, Y, .066, .036, ['TYRE %s BAR' % ('14.5' if main else '11.0'), 'COLD, LOADED'], fg='black', bg='yellow')
	for s in (1, -1): k.plate ([(-.018, 0), (-.018, .026), (-.010, .040), (.010, .040), (.018, .026), (.018, 0)], A + Vector ((s * .017, -.045, 0)), Z, -Y, .009, 'steel', holes=[[(.008 * math.cos (q), .024 + .008 * math.sin (q)) for q in (math.tau * i / 8 for i in range (8))]], ch=0)
	if not main:          # (the tow bar's pins, ahead of the axle's lug)
		for s in (1, -1): k.turn (A + Vector ((s * .056, .0, .040)), X * s, [(0, 0), (.013, 0), (.013, .010), (.009, .011), (.009, .016), (.014, .017), (.014, .020), (0, .020)], 14, 'steel')
		k.box (A + Vector ((0, 0, .044)), (.112, .030, .034), 'cast', ch=.005)
	# --- wheels
	for s in (1, -1): wheel (k, t, A + X * (s * g['track']), r, w, s, main)
	return k, t, C, dict (d0=d0, dj=dj, dg=dg, dc=dc, R1=R1, R0=R0, off=off, F=F)

def landing_gear (col, S, lens, GEAR):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	# ---------------- the nose leg
	g = GEAR['nose']
	k, t, C, q = leg (col, 'GearNose', g, False)
	P = Vector (g['pivot'])
	# the steering: a toothed collar in two halves, turned by two push-pull rams with their valve block between them
	R1 = q['R1']
	k.turn (C (.592), -Y, [(R1, 0), (.078, .001), (.082, .005), (.082, .014), (.087, .016), (.087, .052), (.082, .054), (.082, .063), (.078, .067), (R1, .068)], 40, 'alu')
	for s in (1, -1):
		k.box (C (.626, s * .086, -.012), (.022, .040, .030), 'alu', ch=.004)
		for w_ in (1, -1): k.bolt (C (.626 + w_ * .011, s * .0975, -.012), X * s, .0062, .006)
		k.plate ([(-.020, -.016), (-.020, .016), (.020, .020), (.034, .010), (.034, -.010), (.020, -.020)], C (.626, s * .084, .010) , X * s, Z, .016, 'alu', ch=.003); k.turn (C (.644, s * .100, .012), Y, [(0, 0), (.0135, 0), (.0135, .005), (.0095, .006), (.0095, .036), (.0135, .037), (.0135, .042), (0, .042)], 8, 'steel')
		u0 = C (.606, s * .100, .014); u1 = C (.350, s * .056, .072); d_ = u1 - u0; L_ = d_.length
		k.eye (u0, Y, .015, .016, 'steel'); k.turn (u0, d_, [(.0095, .010), (.0095, .030, 'steel'), (.0078, .031), (.0078, .105, 'chrome')], 14, 'chrome')
		k.turn (u0, d_, [(.0078, .092, 'seal'), (.0185, .092, 'alu'), (.0195, .095, 'alu'), (.0195, .112, 'alu'), (.0172, .114, 'alu'), (.0172, L_ - .050, 'white'), (.0195, L_ - .048, 'alu'), (.0195, L_ - .030, 'alu'), (.0120, L_ - .024, 'alu'), (.0120, L_ - .010, 'steel')], 20, 'alu')
		k.eye (u1, Y, .015, .018, 'steel'); k.box (C (.35, s * .052, .050), (.026, .046, .030), 'cast', ch=.004); k.cyl (C (.327, s * .056, .072), C (.373, s * .056, .072), .0075, 8, 'steel')
		sv = d_.normalized ().cross (Y).normalized ()
		for f_ in (.120, L_ - .040): k.pipe ([u0 + d_.normalized () * f_ + Z * .018, u0 + d_.normalized () * f_ + Z * .032 - X * s * .012, C (.47, s * .024, .098)], .0040, 6, 'steel')
	k.box (C (.47, 0, .092), (.060, .070, .034), 'alu', ch=.004); [k.bolt (C (.47 + a_ * .027, b_ * .023, .109), Z, .0045, .004) for a_ in (1, -1) for b_ in (1, -1)]; k.cyl (C (.47, 0, .108), C (.47, 0, .124), .012, 14, 'dark')
	k.label (C (.47, 0, .1262), Z, Y, .028, .028, ['STEER'], fg='white', bg='black')
	[k.label (C (.782, 0, 0) + (X * s * .82 - Z * .57).normalized () * (R1 + .0012), (X * s * .82 - Z * .57), Y, .084, .038, ['TOW LIMIT 60 DEG', 'STEERING OFF'], fg='white', bg='red') for s in (1, -1)]
	# the landing lamps: two in yokes on a crossbar, the taxi lamp between and above them
	yb = .845; l = lens.kit ('LampLand')
	k.cyl (C (yb, -.128, .092), C (yb, .128, .092), .0125, 16, 'cast')
	k.turn (C (yb + .024), Y, [(R1, 0), (R1 + .012, .002), (R1 + .012, .046), (R1, .048)], 32, 'alu')          # (its clamp round the cylinder)
	for s in (1, -1): k.box (C (yb, s * .030, .078), (.018, .044, .040), 'alu', ch=.003); k.bolt (C (yb - .012, s * .030, .098), Z, .005, .005); k.bolt (C (yb + .012, s * .030, .098), Z, .005, .005)
	def yoke (p, d, r_, depth, at):          # (a fork round the lamp's can on a stem from `at`)
		d = Vector (d).normalized (); sx = Y.cross (d).normalized (); up_ = d.cross (sx); b0 = p - d * (depth + .012)
		for q_ in (1, -1): k.strip ([b0, b0 + up_ * q_ * r_ * .62, p - d * depth * .55 + up_ * q_ * (r_ * 1.12), p - d * .012 + up_ * q_ * (r_ * 1.12)], [-d, (-d + up_ * q_).normalized (), up_ * q_, up_ * q_], .020, .004, 'alu'); k.turn (p - d * .018 + up_ * q_ * r_ * 1.10, up_ * q_, [(.0085, 0), (.0085, .009), (0, .009)], 6, 'steel', exact=True)
		k.turn (b0 + d * .004, -d, [(.013, 0), (.013, .012), (.009, .013), (.009, .022), (0, .022)], 12, 'steel')
		e_ = b0 - d * .016; k.cyl (e_, Vector (at), .0095, 10, 'cast')
	for s in (1, -1):
		d = Vector ((s * .05, -.10, 1.0)); p = C (yb, s * .150, .150)
		round_lamp (k, l, p, d, .056, .058, 'dark', 'alu')
		yoke (p, d, .056, .058, C (yb, s * .128, .092))
		lamp ('Landing' + ('R' if s > 0 else 'L'), 'land', p, d, 'LampLand')
		c_ = p + Vector ((-s * .030, .030, -.040)); k.turn (c_, Vector ((-s * .5, .5, -1)), [(.0085, -.004), (.0085, .012), (.0060, .014), (.0060, .024), (.0040, .026)], 8, 'dark')
		k.pipe ([c_ + Vector ((-s * .010, .010, -.020)), C (yb - .055, s * .090, .095), C (yb - .075, s * .045, .082), C (yb - .12, s * .030, .072)], .0040, 7, 'black')
	p = C (yb - .115, 0, .140); d = Vector ((0, -.22, 1.0))
	round_lamp (k, l, p, d, .040, .042, 'dark', 'alu', 26); yoke (p, d, .040, .042, C (yb - .10, 0, .070))
	k.box (C (yb - .10, 0, .072), (.040, .050, .020), 'alu', ch=.003)
	lamp ('Taxi', 'land', p, d, 'LampLand')
	m = k.object ('GearNose', col, flag=False); S.reg (m)
	a = math.degrees (math.atan2 (1, 0))
	L.hinge (m, 'gear', P, (1, 0, 0), 95, toward=(0, 0, -1), rest=1.0, t=(0.2, 1.0)); m["dgv_angle"] = -m["dgv_angle"]
	ty = t.object ('GearNose_tyre', col, flag=False); L.same_hinge (ty, m); ty["dgv_mech"] = 1; S.reg (ty)
	S.like['LampLand'] = m
	# its folding drag brace (two, each side of the leg) and the retraction jack between them
	mk = S.k
	for s, n in ((1, 'NoseBraceR'), (-1, 'NoseBraceL')):
		a, b = K.brace (col, n, m, (s * .128, -.525, 6.26), (s * .128, P.y - .70, 7.0), (1, 0, 0), .682, .682, -1, link_maker (.020, .044, spring=(s > 0)), link_maker (.020, .044))
		mk.clevis ((s * .128, -.525, 6.26), X, (0, .100, 0), r=.024, gap=.038, t=.010, fin='alu')
	K.jack (col, 'NoseGearJack', m, (0, -.525, 5.84), (0, P.y - .30, 7.0 - .088), (1, 0, 0), r=.027, body='white')
	mk.clevis ((0, -.525, 5.84), X, (0, .100, 0), r=.028, gap=.034, t=.011)
	# (the lugs on the leg)
	kk = Kit ()
	kk.cyl (C (.70, -.150), C (.70, .150), .016, 16, 'steel'); kk.turn (C (.70, -.108), X, [(.020, 0), (.026, .001), (.026, .030), (.034, .046), (.034, .170), (.026, .186), (.026, .215), (.020, .216)], 24, 'cast')
	for s in (1, -1): kk.turn (C (.70, s * .150), X * s, [(.020, -.003), (.020, .002), (.0125, .002), (.0125, .010), (0, .010)], 6, 'steel', exact=True)
	for s in (1, -1): kk.plate ([(-.02, .05), (-.022, .092), (-.010, .108), (.010, .108), (.022, .092), (.02, .05)], C (.30, s * .024), Y, -Z, .012, 'white')
	kk.cyl (C (.30, -.034, -.088), C (.30, .034, -.088), .011, 10, 'steel')
	S.join_into (m, kk)
	# the trunnion's bearings on the well's walls
	for s in (1, -1):
		mk.box ((s * .322, -.95, 7.0), (.016, .15, .15), 'alu', ch=.004); mk.turn ((s * .328, -.95, 7.0), (-s, 0, 0), [(.052, 0), (.052, .020), (.046, .026), (.028, .026)], 20, 'alu')
		mk.bolts ((s * .314, -.95, 7.0), (-s, 0, 0), .064, 6, .007, .006)

	# ---------------- the main leg (right), then its mirror image
	g = GEAR['main']
	k, t, C, q = leg (col, 'GearMainR', g, True)
	P = Vector (g['pivot'])
	# lugs: the side brace's (aft of the strut), the jack's (ahead of it)
	zb, zj = -.115, .262
	k.cyl (C (.62, -.012, zb - .030), C (.62, -.012, -.02), .017, 14, 'white'); k.cyl (C (.62, -.012, zb - .036), C (.62, -.012, zb + .034), .013, 12, 'steel')
	k.cyl (C (.20, 0, .19), C (.20, 0, zj - .020), .019, 14, 'white'); k.cyl (C (.20, 0, zj - .024), C (.20, 0, zj + .022), .012, 12, 'steel')          # (outside the trunnion's arm: the barrel lies beside the leg)
	m = k.object ('GearMainR', col, flag=False); S.reg (m)
	L.hinge (m, 'gear', P, (0, 0, 1), 84, toward=(-1, 0, 0), rest=1.0, t=(0.2, 1.0)); m["dgv_angle"] = -m["dgv_angle"]
	ty = t.object ('GearMainR_tyre', col, flag=False); L.same_hinge (ty, m); ty["dgv_mech"] = 1; S.reg (ty)
	for o in (m, ty):
		c = L.mirrored (o, K.left (o.name), col); L.shade (c, True, 38.0); c["dgv_mech"] = 1; S.reg (c)
	z0 = P.z
	b = K.brace (col, 'MainBraceR', m, (2.372, -.604, z0 + zb), C (.62, -.012, zb), (0, 0, 1), .452, .452, S.side, link_maker (.018, .038, spring=True), link_maker (.018, .038))
	j = K.jack (col, 'MainGearJackR', m, (1.84, -.606, z0 + zj), C (.20, 0, zj), (0, 0, 1), r=.024, body='white')
	S.twin += list (b) + list (j)
	r = S.r
	r.clevis ((2.372, -.604, z0 + zb), Z, (0, .042, 0), r=.022, gap=.034, t=.010)
	r.clevis ((1.84, -.606, z0 + zj), Z, (0, .044, 0), r=.022, gap=.030, t=.010)
	for s in (1, -1):
		r.box ((2.99, -.632, z0 + s * .441), (.11, .125, .014), 'alu', ch=.004)
		r.bolts ((2.94, -.60, z0 + s * .434), (0, 0, -s), .02, 3, .006, .005)

# ================================================================ wells

def wells (col, S, GEAR, HOVER, EYE):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	k = S.k; lw = S.lens.kit ('LampWell')
	# ---------------- the nose wheel's well: frames on roof and walls, lines, boxes
	x0, x1, z0, z1 = GEAR['nose']['well']; top = GEAR['nose']['top']
	bot = lambda z: float (S.hull.bottom (0.345, z) or -1.25)
	up = lambda z: min (top, NV.floor (z, NV.WALL)) if z > NV.Z0 else top          # (ahead the airlock's floor is its roof)
	for z in (4.95, 5.30, 5.65, 6.02, 6.50, 6.72, 7.24):
		hh = .032 if z > 5.7 else .020; y = up (z)
		k.strip ([(-.33, y, z), (.33, y, z)], -Y, .005, hh, 'web'); k.strip ([(-.325, y - hh, z + .008), (.325, y - hh, z + .008)], -Y, .022, .003, 'web')
		for s in (1, -1): k.strip ([(s * .33, up (z), z), (s * .33, bot (z) + .09, z)], -X * s, .005, .024, 'web'); k.strip ([(s * .306, up (z), z + .008), (s * .306, bot (z) + .095, z + .008)], -X * s, .020, .003, 'web')
	zs = [4.755, 4.95, 5.30, 5.65, 6.02, 6.50, 6.72, 7.24, 7.345]          # (beaded sheets between them)
	for a, b in zip (zs, zs[1:]):
		if b < 6.8 and b - a > .1: k.pad ((0, top, (a + b) / 2), X, Z, .640, b - a - .012, .0022, 'sheet', n=-Y)
		for s in (1, -1):
			hi, lo = min (up (a + .01), up (b - .01)), max (bot (a), bot (b)) + .118
			for y0, y1 in ((lo, -.788), (-.772, hi)):
				if y1 - y0 > .05 and b - a > .1: k.pad ((s * .33, (y0 + y1) / 2, (a + b) / 2), Z, Y, b - a - .012, y1 - y0 - .008, .0022, 'sheet', n=-X * s)
	for s in (1, -1):
		k.strip ([(s * .33, -.78, 4.76), (s * .33, -.78, 6.90)], -X * s, .014, .017, 'primer', lip=.010)
		k.strip ([(s * .33, bot (6.0) + .100, 4.76), (s * .33, bot (7.0) + .100, 7.34)], -X * s, .020, .014, 'alu')          # (the door's landing, with its seal)
		for z in (4.85, 5.48, 6.2, 6.85): k.bolt ((s * .316, -.78, z), -X * s, .006, .005)
	R = .33
	k.line ([(R, -.58, 4.80), (R, -.58, 5.75), (R, -.68, 5.85), (R, -.68, 6.74), (R, -1.0, 6.82)], .0085, -X, 'steel', off=.032)
	k.line ([(R, -.61, 4.80), (R, -.61, 5.74), (R, -.71, 5.84), (R, -.71, 6.72), (R, -1.03, 6.80)], .0085, -X, 'steel', off=.032)
	k.line ([(-R, -.55, 4.80), (-R, -.55, 6.30), (-R, -.66, 6.45), (-R, -.66, 6.86), (-R, -.97, 7.06), (-R, -1.0, 7.32)], .011, X, 'alu', off=.034)
	k.line ([(-R, -.60, 4.80), (-R, -.60, 6.80), (-R, -.72, 6.92), (-R, -1.03, 7.06), (-R, -1.06, 7.32)], .006, X, 'orange', off=.032, every=.2)
	k.line ([(-R, -.625, 4.80), (-R, -.625, 6.4)], .006, X, 'black', off=.032, every=.25)
	# on the front wall, under the airlock's floor: the valve block
	k.box ((.10, -1.04, 7.322), (.30, .09, .050), 'alu', ch=.006)
	for i in range (4): k.cyl ((.01 + .06 * i, -.992, 7.322), (.01 + .06 * i, -.965, 7.322), .012, 10, 'dark' if i % 2 else 'brass')
	k.box ((0, -.60, 4.775), (.30, .18, .044), 'grey', ch=.006); k.box ((0, -.60, 4.802), (.25, .13, .010), 'dark', ch=.003)
	for i in range (3): k.pipe ([(-.09 + .09 * i, -.69, 4.785), (-.09 + .09 * i, -.86, 4.785), (-.20 + .09 * i, -1.0, 4.775)], .009, 8, 'black')
	for q in (1, -1): k.plate ([(-.055, 0), (-.060, .030), (-.020, .060), (.040, .060), (.055, .030), (.050, 0)], (q * .024, -.422, 5.47), Z, -Y, .006, 'alu')          # (the uplock)
	k.turn ((0, -.446, 5.40), -Z, [(0, 0), (.0135, 0), (.0145, .003), (.0145, .085), (.0135, .088), (.0065, .089), (.0065, .104), (0, .104)], 14, 'white')
	k.label ((.18, -.4246, 5.14), -Y, Z, .150, .070, ['GEAR UPLOCK', 'RELEASE: PULL HANDLE'], fg='white', bg='red'); k.label ((-.327, -.90, 5.14), X, Y, .130, .046, ['HYD SYS B', '207 BAR'], fg='white', bg='blue'); k.label ((.327, -.90, 5.48), -X, Y, .130, .046, ['DOORS MOVE', 'STAND CLEAR'], fg='black', bg='yellow')
	k.plate ([(-.02, 0), (-.025, .05), (0, .075), (.03, .06), (.02, .045), (.012, .05), (.02, 0)], (.0, -.445, 5.47), Z, -Y, .014, 'steel')
	for s in (1, -1):
		p = Vector ((s * .285, -.452, 6.62 if s > 0 else 5.45)); d = Vector ((-s * .45, -1, 0)); bar_lamp (k, lw, p, d, Z, .20)
		lamp ('NoseWell' + ('R' if s > 0 else 'L'), 'well', p + d.normalized () * .02, d, 'LampWell')

	# ---------------- a main wheel's well (right; mirrored)
	r = S.r
	x0, x1, z0, z1 = GEAR['main']['well']; top = GEAR['main']['top']
	mb = lambda x: float (S.hull.bottom (x, z0 - .02) or -.7)
	# (its lining: beaded sheets between the frames, on roof and walls)
	fx = (.72, 1.08, 1.42, 1.66, 2.03, 2.38, 2.73); XE = [.56] + list (fx) + [3.14]
	def tp (x): return -.6005 if x < 1.25 else top          # (inboard the payload bay's floor cuts across the well under its roof: the lining hangs below that)
	XE = sorted (XE + [1.25])
	for a, b in zip (XE, XE[1:]): r.pad (((a + b) / 2, tp ((a + b) / 2), (z0 + z1) / 2), Z, X, z1 - z0 - .012, b - a - .012, .0025, 'sheet', n=-Y)
	r.strip ([(1.25, -.560, z0), (1.25, -.560, z1)], -Y, .010, .046, 'web')
	for i, x in enumerate (fx):          # (the frames: a deep web with a cap, clipped to the roof)
		hh = (.012, .012, .018, .020, .024, .024, .024)[i]; tx = tp (x)
		r.strip ([(x, tx - .002, z0), (x, tx - .002, z1)], -Y, .005, hh, 'web'); r.strip ([(x + .008, tx - hh, z0 + .02), (x + .008, tx - hh, z1 - .02)], -Y, .022, .003, 'web')
		for q in (.14, .33, .57, .76): r.box ((x - .010, tx - .008, z0 + q), (.018, .010, .030), 'alu', ch=0)
	for z, n in ((z0, Z), (z1, -Z)):
		XS = [.62, .90, 1.18, 1.46, 1.74, 2.02, 2.30, 2.58]
		for a, b in zip (XS, XS[1:]):
			lo = max (mb (a), mb (b)) + .098
			if top - lo > .06: r.pad (((a + b) / 2, (top + lo) / 2 - .003, z), X, Y, b - a - .010, top - lo - .012, .0022, 'sheet', n=n)
		for x in XS[:-1]:
			r.strip ([(x, top, z), (x, mb (x) + .075, z)], n, .005, .020, 'web'); r.strip ([(x + .007, top, z + n.z * .020), (x + .007, mb (x) + .080, z + n.z * .020)], n, .020, .003, 'web')
		pts = [(x, mb (x) + .085, z) for x in (.56, .9, 1.2, 1.5, 1.75, 2.0, 2.3, 2.6, 2.85, 3.10)]
		r.strip (pts, n, .020, .010, 'alu'); r.strip ([Vector (p) + n * .010 for p in pts], n, .010, .005, 'seal')
	for a, b in ((-.60, -.795), (-.805, -1.015), (-1.025, -1.195)): r.pad ((x0, (a + b) / 2, (z0 + z1) / 2), Z, Y, z1 - z0 - .012, a - b, .0022, 'sheet', n=X)
	for y in (-.80, -1.02, -1.20): r.strip ([(x0, y, z0), (x0, y, z1)], X, .005, .018, 'web'); r.strip ([(x0 + .018, y - .006, z0), (x0 + .018, y - .006, z1)], X, .018, .003, 'web')
	# pressure and return lines along the front wall, the brakes' line and the harness aft
	r.line ([(x0, -.70, z0 + .02), (x0, -.70, z1 - .02)], .010, X, 'alu', off=.034, every=.2)
	r.line ([(.60, -.70, z1), (1.95, -.70, z1), (2.05, -.645, z1), (2.86, -.625, z1)], .0085, -Z, 'steel', off=.034, every=.22)
	r.line ([(.60, -.735, z1), (1.95, -.735, z1), (2.07, -.67, z1), (2.80, -.65, z1)], .0085, -Z, 'steel', off=.034, every=.22)
	r.line ([(.60, -.76, z1), (1.60, -.76, z1)], .006, -Z, 'orange', off=.030, every=.14)
	r.line ([(.60, -.66, z0), (1.60, -.66, z0), (1.70, -.62, z0), (2.60, -.62, z0)], .012, Z, 'alu', off=.034, every=.22)
	r.line ([(.60, -.69, z0), (1.60, -.69, z0), (1.75, -.65, z0), (2.60, -.65, z0)], .006, Z, 'orange', off=.032, every=.14)
	# on the roof outboard, where the well stays open: the brakes' valve block with its lines, the harness with its connectors, the uplock
	bx, bz = 2.21, -.485          # (behind the retraction jack's rod, which passes at z -.34)
	r.box ((bx, top - .030, bz), (.150, .044, .110), 'alu', ch=.005); r.box ((bx, top - .008, bz), (.185, .008, .140), 'alu', ch=0)
	for q in (1, -1):
		for w in (1, -1): r.bolt ((bx + q * .082, top - .012, bz + w * .058), -Y, .0055, .005)
	for i in range (3): r.turn ((bx - .045 + .045 * i, top - .052, bz + .012), -Y, [(0, 0), (.0155, 0), (.0155, .003), (.0125, .004), (.0125, .014), (.0070, .015), (0, .015)], 14, 'dark' if i % 2 else 'brass'); r.turn ((bx - .045 + .045 * i, top - .036, bz - .055), -Z, [(.0065, 0), (.0105, .001), (.0105, .012), (.0080, .013), (.0080, .022), (0, .022)], 6, 'blue', exact=True)
	r.label ((bx, top - .0522, bz - .032), -Y, -Z, .090, .022, ['BRAKE METERING VALVE'], fg='black', bg='alu')
	for i in range (3):
		x = bx - .045 + .045 * i; zz = bz - .070; yy = top - .036
		r.pipe ([(x, yy, zz), (x, yy, zz - .020 - .022 * (2 - i)), (2.62 + .022 * i, yy, zz - .020 - .022 * (2 - i)), (2.62 + .022 * i, yy, -.90)], .0060, 8, 'steel', bend=.03)
		r.pclip ((2.62 + .022 * i, yy, -.80 - .02 * i), Z, -Y, .0060)
	hp = [(1.80, top - .014, -.205), (2.06, top - .014, -.205), (2.10, top - .030, -.215), (2.80, top - .030, -.215), (2.88, top - .030, -.28)]
	r.pipe (hp, .0105, 10, 'orange', bend=.04)
	for x in (2.14, 2.38, 2.70): r.pclip ((x, top - .030, -.215), X, -Y, .0105)
	r.box ((2.56, top - .024, -.300), (.120, .040, .075), 'grey', ch=.005); r.label ((2.56, top - .0446, -.300), -Y, -Z, .070, .034, ['J12 MLG', 'PROX / WOW'], fg='white', bg='black')
	for i in range (2): r.turn ((2.535 + .05 * i, top - .024, -.262), Z, [(.012, 0), (.012, .010), (.010, .011), (.010, .024), (.0075, .026)], 12, 'dark')
	r.pipe ([(2.535, top - .024, -.238), (2.535, top - .028, -.222), (2.50, top - .030, -.216)], .0060, 8, 'black', bend=.012); r.pipe ([(2.585, top - .024, -.238), (2.585, top - .028, -.222), (2.62, top - .030, -.216)], .0060, 8, 'black', bend=.012)
	# (the uplock: two cheeks, the hook, its release cylinder)
	for q in (1, -1): r.plate ([(-.050, 0), (-.055, .020), (-.020, .046), (.030, .046), (.050, .022), (.045, 0)], (1.90, top - .003, -.665 + q * .024), X, -Y, .006, 'alu')
	r.plate ([(-.018, .010), (-.030, .034), (-.010, .056), (.022, .054), (.026, .040), (.004, .042), (-.008, .034), (.004, .010)], (1.90, top - .003, -.665), X, -Y, .016, 'steel'); r.cyl ((1.89, top - .022, -.700), (1.89, top - .022, -.630), .0065, 10, 'steel')
	r.turn ((1.945, top - .024, -.665), X, [(0, 0), (.0135, 0), (.0145, .003), (.0145, .070), (.0135, .073), (.0065, .074), (.0065, .088), (0, .088)], 14, 'white')
	r.label ((1.88, -.79, z1 - .0030), -Z, Y, .110, .046, ['DOOR SAFETY PIN', 'INSERT HERE'], fg='white', bg='red'); r.label ((1.88, -.76, z0 + .0030), Z, Y, .110, .046, ['HYD SYS A', '207 BAR'], fg='white', bg='blue')
	# fairings over the propellant tank, whose shoulders come through the well's upper corners: behind, a folded
	# cover with a flange screwed to roof and wall; in front, where it is 5 cm at most, a sloping strip
	def cover (inside, *faces):
		q = B (inside); vs = {}
		for f in faces:
			g = r.face ([vs.setdefault (p, None) or vs.__setitem__ (p, r.V (p)) or vs[p] for p in f], 'primer'); g.normal_update ()
			if g.normal.dot (g.calc_center_median () - q) < 0: g.normal_flip ()
	a, b, c, d, e = (1.45, top, z0 + .155), (1.73, top, z0 + .155), (2.07, top, z0), (1.73, -.885, z0), (1.45, -.885, z0)
	cover ((1.55, top + .02, z0 + .02), (a, b, d, e), (b, c, d), (a, e, (1.45, top, z0)))
	t = .003
	def flange (inn, out, n):          # (its face, and its edge down to the plate it lies on)
		n = Vector (n); up = lambda p: tuple (Vector (p) + n * t)
		mid = sum ((Vector (p) for p in inn), Vector ()) / len (inn) - n * .02
		cover (mid, *[(up (i), up (j), up (l), up (k_)) for i, j, k_, l in zip (inn, inn[1:], out, out[1:])], *[(up (k_), up (l), l, k_) for k_, l in zip (out, out[1:])])
	flange (((1.45, top, z0), a, b, c), ((1.434, top, z0), (1.434, top, z0 + .173), (1.735, top, z0 + .173), (2.11, top, z0)), -Y)
	flange (((1.45, top, z0), e, d, c), ((1.434, top, z0), (1.434, -.903, z0), (1.736, -.903, z0), (2.095, top, z0)), Z)
	for p, n in (((1.50, top - t, z0 + .164), -Y), ((1.60, top - t, z0 + .164), -Y), ((1.70, top - t, z0 + .164), -Y)): r.bolt (p, n, .0055, .004)
	a, b, c, d = (1.645, top, z1 - .058), (2.24, top, z1 - .058), (2.24, -.658, z1), (1.645, -.658, z1); e, f = (1.50, top, z1 - .030), (1.50, -.602, z1)
	cover ((1.9, top + .02, z1 - .01), (a, b, c, d), (e, a, d, f), (e, f, (1.50, top, z1)), (b, c, (2.24, top, z1)))
	# (and its inboard end, through the corners between the side wall and the two ends)
	for z, dz, xe, ya, yb in ((z0, .155, .90, -.755, -1.210), (z1, -.045, .635, -.705, -1.270)):
		a, b, c, d = (x0, ya, z + dz), (x0, yb, z + dz), (xe, yb, z), (xe, ya, z)
		cover ((x0 + .01, (ya + yb) / 2, z + dz * .1), (a, b, c, d), (a, d, (x0, ya, z)), (b, c, (x0, yb, z)))
	r.box ((1.52, -.985, z0 + .040), (.18, .11, .066), 'alu', ch=.006); r.label ((1.52, -.965, z0 + .0735), Z, Y, .110, .030, ['SELECTOR VALVE'], fg='black', bg='alu')
	for i in range (4): r.pipe ([(1.46 + .04 * i, -.930, z0 + .045), (1.46 + .04 * i, -.900 + .010 * i, z0 + .045), (1.36, -.880 + .012 * i, z0 + .038), (1.24 - .03 * i, -.86, z0 + .032), (1.24 - .03 * i, -.665, z0 + .032)], .0050, 7, 'steel', bend=.02)
	for i in range (4): r.cyl ((1.46 + .04 * i, -1.040, z0 + .045), (1.46 + .04 * i, -1.080, z0 + .045), .012, 10, 'dark' if i % 2 else 'brass')
	r.box ((1.56, -.90, z1 - .030), (.16, .12, .050), 'grey', ch=.005); r.bolts ((1.56, -.90, z1 - .055), -Z, .055, 4, .004, .003)
	r.box ((x0 + .028, -.92, -.60), (.046, .13, .20), 'grey', u=X, ch=.006)
	for x, zc in ((1.55, z1 - .035), (.80, z0 + .035)):
		n = Vector ((0, -1, -.6 if zc > -.6 else .6)); p = Vector ((x, -.590, zc))
		bar_lamp (r, S.rl, p, n, X, .18, w=.030)
		S.lamp2 ('MainWell' + ('Out' if x > 1 else 'In'), 'well', p, n, 'LampWell')

	# ---------------- hover engines
	for name, x, z in HOVER:
		y = float (S.hull.bottom (x, z)); hw, hl = .72 / 2, .9 / 2
		yn = y + .10          # (clear of the doors' ribs when they are shut)
		k.band ((x, yn, z), Y, .298, .316, -.004, .022, 36, 'titan')
		k.pipe ([(x + .205, yn + .345, z), (x + .25, yn + .345, z + .10), (x + .25, yn + .345, z + .36)], .016, 10, 'steel')
		k.bolts ((x, yn + .365, z), -Y, .235, 0)
		for i in range (4):
			a = math.pi / 4 + i * math.pi / 2; c, s = math.cos (a), math.sin (a)
			p = Vector ((x + c * .235, yn + .24, z + s * .235)); q = Vector ((x + c * .36, yn + .33, z + s * .44))
			k.cyl (p, q, .014, 10, 'steel')
		# (stiffeners inside the nozzle: its cooling channels' ends)
		for s in (1, -1):
			y = max (float (S.hull.bottom (x + s * (hw - .03), z + q)) for q in (-hl, 0, hl)) + .025
			k.strip ([(x + s * (hw - .014), y + .20, z - hl + .03), (x + s * (hw - .014), y + .20, z + hl - .03)], -X * s, .016, .012, 'alu', lip=.008)
			k.cyl ((x + s * (hw - .042), y + .058, z - hl + .02), (x + s * (hw - .042), y + .058, z + hl - .02), .011, 12, 'steel')          # (the doors' torque tube)
			for zz in (-.36, .36): k.box ((x + s * (hw - .030), y + .062, z + zz), (.040, .046, .024), 'alu', ch=.004)
			k.cyl ((x + s * (hw - .042), y + .058, z - .09), (x + s * (hw - .042), y + .058, z + .09), .024, 16, 'white'); k.box ((x + s * (hw - .040), y + .090, z), (.036, .036, .10), 'dark', ch=.004)

def hover_doors (col, S, HOVER):
	Z = Vector ((0, 0, 1)); Y = Vector ((0, 1, 0))
	for name, x, z in HOVER:
		for sfx, s in (('_a', 1), ('_b', -1)):
			d = bpy.data.objects['HoverDoor%s%s' % (name, sfx)]; H = Vector (d["dgv_ref"]); I = Inner (d.name)
			k = Kit ()
			for zz in (-.25, .25):
				P, N = I.run ((H.x - s * .07, H.y + .3, z + zz), (H.x - s * .27, H.y + .3, z + zz), -Y, 3)
				if len (P) > 2: k.gooseneck ((H.x, H.y + .002, z + zz), Z, P, Y, w=.014, h=.022, eye=.010)
			for a_, b_ in ((-.435, -.006), (.006, .435)): lined (k, I, lambda u, w: (H.x - s * w, H.y + .3, z + u), [a_, b_], (.045, .13, .23, .325), -Y, .0020, 'sheet')
			for zz in (-.38, 0, .38):
				P, N = I.run ((H.x - s * .05, H.y + .3, z + zz), (H.x - s * .325, H.y + .3, z + zz), -Y, 2)
				if len (P) > 2: k.strip (P, N, .012, .013, 'alu', lip=.010)
			P, N = I.run ((H.x - s * .335, H.y + .3, z - .42), (H.x - s * .335, H.y + .3, z + .42), -Y, 4)
			if len (P) > 2: k.strip (P, N, .012, .012, 'seal')
			S.reg (k.object (d.name + '_mech', col, like=d))

# ================================================================ gear doors, bay doors

def ribbed (k, I, H, axis, s, reach, zs, d_in, x_near=.05, n=5, w=.014, h=.018, fin='alu'):
	"""ribs across a door's inner face at the stations zs, from the hinge side in"""
	for z in zs:
		P, N = I.run ((H.x - s * x_near, H.y - d_in.y * -.45, z), (H.x - s * reach, H.y - d_in.y * -.45, z), -d_in, n)
		if len (P) > 2: k.strip (P, N, w, h, fin, lip=.012)

def gear_doors (col, S, GEAR):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	ST = S.k
	# the nose wheel's doors
	for side, s in (('R', 1), ('L', -1)):
		d = bpy.data.objects['GearDoorNose' + side]; H = Vector (d["dgv_ref"]); I = Inner (d.name); k = Kit ()
		HB = lambda z: float (S.hull.bottom (s * .335, z))
		for z in (4.98, 5.78, 6.62, 7.22):
			hy = H.y
			P, N = I.run ((s * .27, H.y + .5, z), (s * .10, H.y + .5, z), -Y, 3)
			k.gooseneck ((H.x, H.y + .006, z), Z, P, Y, w=.018, h=.028, eye=.013)
			ST.box ((s * .325, H.y + .075, z), (.012, .075, .066), 'alu', ch=.003)
			for q in (1, -1): ST.plate ([(-.006, .05), (-.012, .0), (-.004, -.012), (.010, -.010), (.014, .05)], (H.x - s * .008, H.y + .018, z + q * .016), -X * s, Y, .007, 'alu')
		zz = [4.80, 5.2, 5.48, 6.05, 6.35, 6.88, 7.04, 7.31]
		for a, b in zip (zz, zz[1:]): lined (k, I, lambda u, w: (s * w, H.y + .5, u), [a + .007, b - .007], (.022, .10, .20, .30), -Y, .0022, 'sheet')
		for z in (5.2, 5.48, 6.05, 6.35, 6.88, 7.04):
			P, N = I.run ((s * .30, H.y + .5, z), (s * .025, H.y + .5, z), -Y, 2)
			if len (P) > 2: k.strip (P, N, .013, .015, 'alu', lip=.011)
		P, N = I.run ((s * .165, H.y + .5, 4.79), (s * .165, H.y + .5, 7.31), -Y, 8); k.strip (P, N, .014, .017, 'alu', lip=.011)
		P, N = I.run ((s * .010, H.y + .5, 4.77), (s * .010, H.y + .5, 7.33), -Y, 8); k.strip (P, N, .014, .012, 'seal')
		for z in (5.68, 6.52): 
			q, n = I.at ((s * .035, H.y + .5, z), -Y); k.box (q + n * .013, (.034, .026, .05), 'steel', ch=.003); k.cyl (q + n * .026 + Z * -.03, q + n * .026 + Z * .03, .008, 10, 'yellow')
		# the jack's lug
		zj = 5.70; M = Vector ((s * .215, H.y + .105, zj)); q, n = I.at ((M.x, H.y + .5, zj), -Y)
		k.clevis (M, Z, q - M + Vector ((0, .004, 0)), r=.014, gap=.018, t=.006)
		o = S.reg (k.object (d.name + '_mech', col, like=d))
		F = Vector ((s * .275, -.735, zj))
		K.jack (col, 'NoseDoorJack' + side, d, F, M, (0, 0, 1), r=.0165, body='white')
		ST.clevis (F, Z, (s * .052, 0, 0), r=.014, gap=.018, t=.006)
	# the main wheel's doors (right; mirrored)
	r = S.r
	d = bpy.data.objects['GearDoorMainInR']; H = Vector (d["dgv_ref"]); I = Inner (d.name); k = Kit ()
	for z in (-.94, -.60, -.26):
		P, N = I.run ((H.x + .08, H.y + .5, z), (H.x + .34, H.y + .5, z), -Y, 3)
		k.gooseneck ((H.x, H.y + .006, z), Z, P, Y, w=.018, h=.028, eye=.013)
		r.box ((H.x + .006, H.y + .075, z), (.012, .075, .066), 'alu', ch=.003)
		for q in (1, -1): r.plate ([(-.006, .05), (-.012, .0), (-.004, -.012), (.010, -.010), (.014, .05)], (H.x + .008, H.y + .018, z + q * .016), X, Y, .007, 'alu')
	for a, b in ((-1.035, -.805), (-.795, -.705), (-.695, -.505), (-.495, -.405), (-.395, -.165)):
		for q in ((.585, .72, .943), (.957, 1.15, 1.343), (1.357, 1.54, 1.722)): lined (k, I, lambda u, w: (w, H.y + .5, u), [a, b], steps (q[0], q[-1], 4), -Y, .0022, 'sheet', .0025)
	for z in (-.80, -.70, -.50, -.40):
		P, N = I.run ((H.x + .05, H.y + .5, z), (1.72, H.y + .5, z), -Y, 5); k.strip (P, N, .014, .016, 'alu', lip=.011)
	for x in (.95, 1.35):
		P, N = I.run ((x, H.y + .5, -1.03), (x, H.y + .5, -.17), -Y, 5); k.strip (P, N, .014, .016, 'alu', lip=.011)
	P, N = I.run ((1.735, H.y + .6, -1.03), (1.735, H.y + .6, -.17), -Y, 5); k.strip (P, N, .014, .012, 'seal')
	M = Vector ((.87, H.y + .10, -.205)); q, n = I.at ((M.x, H.y + .5, M.z), -Y); k.clevis (M, Z, q - M + Vector ((0, .004, 0)), r=.014, gap=.018, t=.006)
	S.reg (k.object ('GearDoorMainInR_mech', col, like=d)); S.twin.append (bpy.data.objects['GearDoorMainInR_mech'])
	F = Vector ((.612, -.645, -.205))
	S.twin += K.jack (col, 'MainDoorInJackR', d, F, M, (0, 0, 1), r=.0165, body='white')
	r.clevis (F, Z, (0, .083, 0), r=.014, gap=.018, t=.006)
	d = bpy.data.objects['GearDoorMainOutR']; H = Vector (d["dgv_ref"]); I = Inner (d.name); k = Kit ()
	for z in (-.99, -.21):
		P, N = I.run ((H.x - .09, H.y + .13, z), (H.x - .33, H.y + .13, z), -Y, 3)
		k.gooseneck ((H.x, H.y + .004, z), Z, P, Y, w=.016, h=.013, eye=.011)
		r.box ((H.x - .008, H.y + .065, z), (.014, .06, .06), 'alu', ch=.003)
	for a, b in ((-1.035, -.845), (-.835, -.605), (-.595, -.365), (-.355, -.165)):
		for q in ((1.78, 1.92, 2.053), (2.067, 2.23, 2.40, 2.55), (2.56, 2.72, 2.88, 3.02)): lined (k, I, lambda u, w: (w, H.y + .13, u), [a, b], steps (q[0], q[-1], 5), -Y, .0020, 'sheet', .0025)
	for z in (-.84, -.60, -.36):
		P, N = I.run ((2.36, H.y + .12, z), (1.78, H.y + .12, z), -Y, 6); k.strip (P, N, .013, .013, 'alu', lip=.010)
	P, N = I.run ((2.06, H.y + .12, -1.03), (2.06, H.y + .12, -.17), -Y, 4); k.strip (P, N, .013, .013, 'alu', lip=.010)
	P, N = I.run ((1.765, H.y + .12, -1.03), (1.765, H.y + .12, -.17), -Y, 4); k.strip (P, N, .014, .012, 'seal')
	M = Vector ((2.62, -.700, -.262)); q, n = I.at ((M.x, -.60, M.z), -Y); k.clevis (M, Z, q - M + Vector ((0, .003, 0)), r=.012, gap=.016, t=.006)
	S.reg (k.object ('GearDoorMainOutR_mech', col, like=d)); S.twin.append (bpy.data.objects['GearDoorMainOutR_mech'])
	F = Vector ((1.86, -.612, -.262))
	S.twin += K.jack (col, 'MainDoorOutJackR', d, F, M, (0, 0, 1), r=.015, body='white')
	r.clevis (F, Z, (0, .050, 0), r=.014, gap=.018, t=.006)

def bay (col, S, BAY):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	r = S.r; lb = S.rb; k = S.k
	z0, z1, xh, fl = BAY['z0'], BAY['z1'], BAY['hinge'], BAY['floor']
	zm = (z0 + z1) / 2
	H = Vector (bpy.data.objects['BayDoorR_a']["dgv_ref"])
	# the sill: longeron, torque tube with its drive units, the hinges' brackets
	xt = xh - .070; yt = H.y - .165
	fz = [z0 + (z1 - z0) * (i + .5) / 6 for i in range (6)]          # (the frames)
	bay_lining (S, BAY, H, fz)
	r.strip ([(xh, H.y - .078, z0 + .01), (xh, H.y - .078, z1 - .01)], -X, .030, .014, 'alu')          # (the seal's landing)
	r.strip ([(xh - .014, H.y - .070, z0 + .01), (xh - .014, H.y - .070, z1 - .01)], -X, .012, .008, 'seal')
	r.cyl ((xt, yt, z0 + .06), (xt, yt, z1 - .06), .0135, 14, 'steel')
	hz = [z0 + .32, zm - .92, zm - .22, zm + .22, zm + .92, z1 - .32]
	for z in hz:
		r.box ((xh - .010, H.y - .13, z), (.018, .15, .13), 'alu', ch=.004)
		for q in (1, -1): r.plate ([(.004, -.17), (.004, .0), (-.006, .010), (-.020, .006), (-.040, -.05), (-.095, -.12), (-.095, -.17)], (H.x - .004, H.y - .018, z + q * .021), X, Y, .009, 'alu')
		r.bolts ((xh - .020, H.y - .10, z), -X, .045, 0)
		for q in (1, -1): r.bolt ((xh - .019, H.y - .18, z + q * .050), -X, .007, .006); r.bolt ((xh - .019, H.y - .08, z + q * .050), -X, .007, .006)
		r.turn ((xt, yt, z - .016), Z, [(.0135, 0), (.026, .002), (.026, .030), (.0135, .032)], 16, 'steel')
	for z in (z0 + .75, zm, z1 - .75):          # (rotary drives on the tube)
		if abs (z - zm) < .01:
			r.box ((xt, yt - .012, z), (.095, .115, .20), 'white', ch=.010); r.turn ((xt, yt, z - .135), Z, [(.0135, 0), (.040, .004), (.040, .035)], 18, 'alu'); r.turn ((xt, yt, z + .135), -Z, [(.0135, 0), (.040, .004), (.040, .035)], 18, 'alu')
			r.cyl ((xt - .010, yt - .070, z), (xt - .010, yt - .19, z), .036, 18, 'dark'); r.band ((xt - .010, yt - .10, z), Y, .036, .040, -.006, .006, 18, 'alu'); r.band ((xt - .010, yt - .16, z), Y, .036, .040, -.006, .006, 18, 'alu')
			r.pipe ([(xt - .010, yt - .185, z), (xt - .010, yt - .25, z), (xh - .03, yt - .30, z + .05), (xh - .03, yt - .42, z + .05)], .010, 8, 'black')
		else: r.turn ((xt, yt, z - .09), Z, [(.0135, 0), (.034, .006), (.034, .174), (.0135, .18)], 20, 'alu'); r.band ((xt, yt, z), Z, .034, .038, -.006, .006, 20, 'steel')
	# lines along the wall under the tube
	for y, rr, fin in ((yt - .10, .011, 'alu'), (yt - .135, .011, 'alu'), (yt - .165, .007, 'steel')):
		for a, b in S.gaps (z0, z1): r.line ([(xh, y, a), (xh, y, b)], rr, -X, fin, off=.022, every=.8)
	for a, b in S.gaps (z0, z1):          # (a cable tray: three bundles in a channel, tied down)
		m = (a + b) / 2; r.pad ((xh, -.115, m), Z, Y, b - a, .118, .0030, 'web', n=-X)
		for y in (-.170, -.060): r.strip ([(xh, y, a), (xh, y, b)], -X, .0035, .030, 'web')
		for y, rr, fin in ((-.146, .0095, 'black'), (-.119, .0080, 'orange'), (-.092, .0110, 'black'), (-.072, .0055, 'orange')): r.pipe ([(xh - .003 - rr, y, a - .02), (xh - .003 - rr, y, b + .02)], rr, 8, fin)
		n_ = max (1, int ((b - a) / .16))
		for i in range (n_): zz = a + (b - a) * (i + .5) / n_; r.strip ([(xh - .024, -.172, zz), (xh - .024, -.058, zz)], -X, .014, .0035, 'alu')
	# the frames: machined webs in pockets, caps; the payload's latches on them; the floor's rails
	yt_ = min (H.y - .10, 1.17)
	for i, z in enumerate (fz):
		r.strip ([(1.0, fl + .005, z), (1.0, yt_ - .015, z)], -X, .100, .006, 'web', ch=.002)
		r.pad ((1.118, yt_ + .0002, z), X, Z, .250, .084, .0030, 'web', n=Y)
		for q in (1, -1):
			n = Z * q; zf = z + q * .040
			r.pad ((1.122, (fl + yt_) / 2, zf), Y, X, yt_ - fl - .012, .236, .0015, 'web', n=n)
			r.strip ([(1.006, fl + .004, zf), (1.006, yt_ - .004, zf)], n, .010, .013, 'web')
		r.label ((.9938, .30, z), -X, Y, .070, .034, ['FRAME %d' % (6 - i), 'STA %d' % (4100 + 833 * (5 - i))], fg='black', bg='alu')
		if i in (1, 4): latch (r, z, BAY)
	for a, b in ((z0 + .03, -1.075), (-.125, z1 - .03)):          # (they stop at the wheel well's cover)
		r.strip ([(.62, fl, a), (.62, fl, b)], Y, .062, .006, 'alu', ch=.002)
		for x in (.600, .640): r.strip ([(x, fl + .004, a), (x, fl + .004, b)], Y, .012, .018, 'alu', ch=.003)
		for zz in (a, b): r.box ((.62, fl + .010, zz), (.074, .018, .030), 'steel', ch=.003)
		n_ = int ((b - a) / .21)
		for i in range (n_):
			zz = a + (b - a) * (i + .5) / n_; r.box ((.62, fl + .0065, zz), (.024, .003, .030), 'dark', ch=0)
	for i in range (4): r.turn ((.30, fl, z0 + .7 + i * 1.2), Y, [(.058, .0082), (.052, .0115), (.027, .0118), (.024, .0088), (0, .0088, 'dark')], 20, 'alu'); r.cyl ((.276, fl + .0105, z0 + .7 + i * 1.2), (.324, fl + .0105, z0 + .7 + i * 1.2), .0032, 6, 'steel')
	for i, z in enumerate (fz):          # (the keel's fittings on the centre line)
		k.pad ((0, fl, z), X, Z, .150, .220, .0100, 'web', n=Y); k.turn ((0, fl + .0100, z), Y, [(.050, 0), (.046, .0032), (.035, .0032), (.033, .0006, 'steel'), (0, .0006, 'black')], 24, 'steel')
		for a_ in (1, -1):
			for b_ in (1, -1): k.bolt ((a_ * .058, fl + .0100, z + b_ * .090), Y, .0070, .0030)
	# the bulkheads: caps between their quilts, a utility panel aft, a junction box ahead beside the airlock's door
	for x in (.25, .75): r.strip ([(x, fl + .02, z0), (x, 1.22, z0)], Z, .006, .028, 'web'); r.strip ([(x + .010, fl + .02, z0 + .026), (x + .010, 1.22, z0 + .026)], Z, .028, .003, 'web')
	for y in (.25, .80): r.strip ([(0, y, z0), (1.2, y, z0)], Z, .006, .022, 'web'); r.strip ([(0, y + .008, z0 + .020), (1.2, y + .008, z0 + .020)], Z, .024, .003, 'web')
	r.strip ([(.75, fl + .02, z1), (.75, 1.22, z1)], -Z, .006, .028, 'web'); r.strip ([(.760, fl + .02, z1 - .026), (.760, 1.22, z1 - .026)], -Z, .028, .003, 'web')
	for y in (.25, .80): r.strip ([(.47, y, z1), (1.2, y, z1)], -Z, .006, .022, 'web'); r.strip ([(.47, y + .008, z1 - .020), (1.2, y + .008, z1 - .020)], -Z, .024, .003, 'web')
	zp = z0 + .058; k.box ((-.49, .52, z0 + .030), (.40, .30, .055), 'grey', ch=.006)
	for a_ in (1, -1):
		for b_ in (1, -1): k.bolt ((-.49 + a_ * .185, .52 + b_ * .135, zp - .001), Z, .0055, .003)
	for i in range (4): x = -.62 + .087 * i; k.turn ((x, .575, zp - .003), Z, [(.031, 0), (.031, .004), (.026, .005), (.026, .018), (.0225, .021), (.0205, .009), (0, .009, 'dark')], 20, 'alu' if i % 2 else 'brass')
	for i, t_ in enumerate (('28V A', '28V B', 'DATA', 'COOLANT')): k.label ((-.62 + .087 * i, .632, zp - .0004), Z, Y, .062, .030, [t_], fg='white', bg='black')
	for i in range (3): k.box ((-.60 + .11 * i, .455, zp + .002), (.074, .050, .010), 'dark', ch=.002); k.box ((-.60 + .11 * i, .455, zp + .010), (.012, .026, .010), 'whitemark', ch=0)
	k.label ((-.49, .402, zp - .0004), Z, Y, .240, .030, ['PAYLOAD SERVICES'], fg='white', bg='black')
	for i in range (3): k.pipe ([(-.60 + .11 * i, .38, z0 + .032), (-.60 + .11 * i, .27, z0 + .046), (-.60 + .11 * i, -.40, z0 + .046), (-.60 + .11 * i, fl + .03, z0 + .046)], .0095, 10, ('braid', 'braid', 'black')[i], bend=.05); [k.pclip ((-.60 + .11 * i, y, z0 + .046), Y, Z, .0095) for y in (.10, -.12, -.34)]
	xb, yb = .985, .52; k.box ((xb, yb, z1 - .018), (.36, .42, .030), 'white', ch=.005); [k.bolt ((xb + x, yb + y, z1 - .0325), -Z, .0055, .003) for x in (-.16, 0, .16) for y in (-.19, .19)]
	for y in (.10, -.10): k.turn ((xb - .188, yb + y - .025, z1 - .018), Y, [(0, 0), (.007, 0), (.007, .050), (0, .050)], 8, 'steel')
	k.label ((xb, yb + .13, z1 - .0332), -Z, Y, .240, .060, ['BAY JUNCTION BOX', 'DISCONNECT BEFORE OPENING'], fg='black', bg='yellow'); k.pipe ([(xb - .07, yb - .02, z1 - .03), (xb - .07, yb - .02, z1 - .062), (xb + .07, yb - .02, z1 - .062), (xb + .07, yb - .02, z1 - .03)], .0075, 10, 'yellow')
	# handholds on the walls, between the frames
	for a, b in zip (fz, fz[1:]):
		m = (a + b) / 2; r.pipe ([(xh - .010, .26, m - .17), (xh - .062, .26, m - .17), (xh - .062, .26, m + .17), (xh - .010, .26, m + .17)], .0095, 10, 'yellow', bend=.022)
		for q in (1, -1): r.turn ((xh - .011, .26, m + q * .17), -X, [(.024, 0), (.022, .004), (.011, .008)], 12, 'alu')
	# lamps: three each side, under the longeron, looking in and down
	for i in (0, 2, 5):
		z = z0 + (z1 - z0) * (i + (1.0 if i < 5 else 0.0)) / 6
		p = Vector ((xh - .030, .62, z)); d = Vector ((-1, -.75, 0)); r.box ((xh - .012, .62, z), (.022, .09, .16), 'alu', ch=.004); r.pipe ([(xh - .018, .665, z + .05), (xh - .018, .74, z + .05), (xh - .018, .80, z + .02), (xh - .018, .97, z + .02)], .0050, 7, 'black', bend=.03)
		bar_lamp (r, lb, p + Vector ((-.012, 0, 0)), d, Z, .24, w=.050, depth=.026); S.lamp2 ('Bay%d' % (1 + (0, 2, 5).index (i)), 'bay', p + d * .03, d, 'LampBay')
	# --- the doors: honeycomb panels between machined ribs, goosenecks, the centre line's latches, the seal
	for seg, a, b in (('_a', zm, z1), ('_b', z0, zm)):
		d = bpy.data.objects['BayDoorR' + seg]; I = Inner (d.name); g = Kit ()
		n = 4; rz = [a + (b - a) * i / n for i in range (n + 1)]; rx = [.105, .62, 1.135]
		at = lambda u, w: (w, H.y - .5, u)
		for za, zb in zip (rz, rz[1:]):
			ia, ib = za + (.030 if za == a else .013), zb - (.030 if zb == b else .013)
			for xa, xb in zip (rx, rx[1:]): lined (g, I, at, [ia, ib], steps (xa + .013, xb - .013, 5), Y, .0100, 'honey')
		for i, z in enumerate (rz):          # (the ribs: a web with a cap)
			zz = z + (.016 if i == 0 else -.016 if i == n else 0)
			P, N = I.run ((xh - .05, H.y - .5, zz), (.035, H.y - .5, zz), Y, 5); g.strip (P, N, .006, .020, 'web'); g.strip ([p + m * .019 for p, m in zip (P, N)], N, .026, .0035, 'web')
		for x in rx:
			P, N = I.run ((x, H.y - .5, a + .012), (x, H.y - .5, b - .012), Y, 6); g.strip (P, N, .022, .0130, 'web')
		for z in hz:
			if not a < z < b: continue
			P, N = I.run ((xh - .10, H.y - .5, z), (xh - .50, H.y - .5, z), Y, 4)
			g.gooseneck ((H.x, H.y - .004, z), Z, P, -Y, w=.024, h=.036, eye=.012)
			g.eye ((H.x, H.y - .019, z), Z, .0125, .030, 'steel')
			for q in (0, 1, 2):          # (its feet, bolted through the panel)
				p, m = P[1 + q], N[1 + q]; g.box (p + m * .012, (.090, .006, .044), 'alu', u=Z, v=m, ch=.002)
				for w in ((1, -1)[q % 2],): g.bolt (p + m * .015 + Z * w * .034, m, .0060, .0045)
		P, N = I.run ((.012, H.y - .5, a + .01), (.012, H.y - .5, b - .01), Y, 4); g.strip (P, N, .016, .010, 'seal'); P, N = I.run ((.034, H.y - .5, a + .01), (.034, H.y - .5, b - .01), Y, 4); g.strip (P, N, .012, .0065, 'alu')
		for t in (.2, .5, .8):          # (latches: a housing with its two rollers and hook, a bellcrank on the pushrod between them)
			z = a + (b - a) * t; q, m = I.at ((.070, H.y - .5, z), Y); e = X
			g.box (q + m * .0045, (.105, .007, .098), 'alu', u=e, v=m, ch=.002); [g.bolt (q + m * .008 + e * x_ + Z * z_, m, .0045, .003) for x_ in (-.042, .044) for z_ in (-.040, .040)]
			for w in (1, -1): g.plate ([(-.048, .006), (-.050, .030), (-.036, .040), (.020, .040), (.040, .020), (.042, .006)], q + Z * w * .026, e, m, .006, 'alu')
			g.cyl (q + m * .030 - e * .040 - Z * .034, q + m * .030 - e * .040 + Z * .034, .0055, 10, 'steel'); g.turn (q + m * .030 - e * .040 - Z * .014, Z, [(0, 0), (.0125, 0), (.0125, .028), (0, .028)], 14, 'yellow'); g.cyl (q + m * .026 + e * .016 - Z * .032, q + m * .026 + e * .016 + Z * .032, .0050, 10, 'steel')
			g.plate ([(-.020, .016), (-.012, .036), (.016, .032), (.030, .038), (.034, .030), (.018, .018)], q + Z * .0, e, m, .012, 'steel')
		P, N = I.run ((.094, H.y - .5, a + (b - a) * .2), (.094, H.y - .5, a + (b - a) * .8), Y, 3); g.pipe ([p + m * .036 for p, m in zip (P, N)], .0065, 10, 'steel')
		for t in (.35, .65): q, m = I.at ((.094, H.y - .5, a + (b - a) * t), Y); g.box (q + m * .024, (.016, .028, .020), 'alu', u=X, v=m, ch=0); g.turn (q + m * .036 - Z * .012, Z, [(.0065, 0), (.0115, .001), (.0115, .023), (.0065, .024)], 12, 'alu')
		q, m = I.at ((.36, H.y - .5, a + .14 * (b - a)), Y); g.label (q + m * .0102, m, X, .16, .060, ['NO HANDHOLD', 'RADIATOR COATING'], fg='red', bg='white')
		S.reg (g.object (d.name + '_mech', col, like=d)); S.twin.append (bpy.data.objects[d.name + '_mech'])

def bay_lining (S, BAY, H, fz):
	"""the bay's lining: beta cloth quilts laced over walls, floor and bulkheads between the frames, the cover over the main wheel's well"""
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1)); r, k = S.r, S.k
	z0, z1, xh, fl = BAY['z0'], BAY['z1'], BAY['hinge'], BAY['floor']; g = .006; T = .0085
	def quilt (c, u, v, w, h, n, t=T): r.pad (c, u, v, w, h, t, 'quilt', n=n)
	ed = [z0 + .006] + [q for f in fz for q in (f - .056, f + .056)] + [z1 - .006]; bays = list (zip (ed[::2], ed[1::2]))
	for a, b in bays:          # (the walls)
		m = (a + b) / 2
		for lo, hi in ((-.586, -.180), (-.050, .440), (.448, .925)): quilt ((xh, (lo + hi) / 2, m), Z, Y, b - a, hi - lo, -X)
		r.pad ((xh, 1.082, m), Z, Y, b - a, .285, .0022, 'web', n=-X); r.pad ((xh, 1.2735, m), Z, Y, b - a + .110, .056, .0022, 'web', n=-X)
	wa, wb = -1.062, -.138          # (the wheel well comes up through the floor here: a sheet cover over it)
	r.pad ((.895, fl, (wa + wb) / 2), Z, X, wb - wa, .702, .0445, 'sheet', n=Y, bev=.012)
	r.label ((.80, fl + .0447, wa + .16), Y, X, .160, .060, ['MAIN GEAR WELL', 'NO STEP  NO LOAD'], fg='black', bg='yellow')
	cells = [z0 + .006] + [f for f in fz] + [z1 - .006]
	for i, (a, b) in enumerate (zip (cells, cells[1:])):          # (the floor: beside the keel, under the frames' feet and between them)
		a_, b_ = a + (.114 if i else 0), b - (.114 if i < 6 else 0)
		quilt ((.076 + .2515, fl, (a + b) / 2), Z, X, b - a - g, .497, Y)
		k.pad ((0, fl, (a_ + b_) / 2), Z, X, b_ - a_, .140, T, 'quilt', n=Y)
		for c, d in ((a, b),) if b < wa or a > wb else ((a, wa - .004),) if a < wa < b else ((wb + .004, b),) if a < wb < b else ():
			if d - c > .06: quilt ((.658 + .163, fl, (c + d) / 2), Z, X, d - c - g, .326, Y)
	for a, b in bays:
		for c, d in ((a, b),) if b < wa or a > wb else ((a, min (b, wa - .004)), (max (a, wb + .004), b)):
			if d - c > .06: quilt ((1.116, fl, (c + d) / 2), Z, X, d - c, .252, Y)
	for lo, hi in ((-.586, .238), (.264, .788), (.814, 1.215)):          # (the bulkheads)
		m, h = (lo + hi) / 2, hi - lo
		k.pad ((0, m, z0), X, Y, .476, h, T, 'quilt', n=Z)
		for a, b in ((.262, .738), (.774, 1.240)): quilt (((a + b) / 2, m, z0), X, Y, b - a, h, Z)
		for a, b in ((.452, .738), (.774, 1.240)): quilt (((a + b) / 2, m, z1), X, Y, b - a, h, -Z)
	for z, n in ((z0, Z), (z1, -Z)):          # (above the doors' hinges: up under their curve)
		xs = [.004, .30, .60, .85, 1.05, 1.20]; tops = [S.deck_y (Vector ((x, 1.3, z + n.z * .05))) - .080 for x in xs]
		P = [[Vector ((x, 1.232 + (max (t, 1.245) - 1.232) * f, z)) for x, t in zip (xs, tops)] for f in (0, 1)]; g_ = [[n] * len (xs)] * 2; r.shell (P, g_, T, 'quilt')
		P = [[Vector ((x, max (t, 1.245) + h, z)) for x, t in zip (xs, tops)] for h in (.002, .040)]; r.shell (P, g_, .0015, 'web')          # (the doors' landing over them)
	k.pad ((0, 1.158, z1), X, Y, .880, .114, T, 'quilt', n=-Z)
	r.pad ((.4245, .318, z1), Y, X, 1.560, .047, .0045, 'web', n=-Z); k.pad ((0, 1.0845, z1), X, Y, .800, .027, .0045, 'web', n=-Z); k.pad ((0, -.529, z1), X, Y, .800, .130, .0045, 'web', n=-Z)          # (the airlock door's coaming)
	for f in fz: r.pad ((xh, 1.205, f), Z, Y, .110, .080, .0020, 'web', n=-X)          # (the wall over the frames' heads)

def latch (r, z, BAY):
	"""a latch for a payload's trunnion on a frame's cap: base, two jaws round the roller bearing, its gearbox, the guides that lead the trunnion in"""
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1)); x = .955
	r.box ((.978, .900, z), (.030, .170, .108), 'alu', ch=.005)
	for a in (1, -1):
		for b in (1, -1): r.bolt ((.9632, .900 + a * .072, z + b * .042), -X, .0065, .005)
	circle = lambda y, q, a0, a1, n: [(q * math.cos (math.radians (a0 + (a1 - a0) * i / n)), y + q * math.sin (math.radians (a0 + (a1 - a0) * i / n))) for i in range (n + 1)]
	r.plate (circle (.985, .044, 180, 360, 10) + circle (.985, .024, 0, -180, 8), (x, 0, z), Z, Y, .034, 'alu', ch=.003)          # (the cradle)
	r.box ((x, .925, z), (.034, .050, .060), 'alu', ch=.004)
	r.turn ((x - .0175, .985, z), X, [(.0235, 0), (.0235, .035), (.0175, .035), (.0175, 0)], 20, 'brass', closed=True)
	for s in (1, -1):          # (the jaws, open; the ramps outside them)
		r.plate ([(s * .026, .985), (s * .046, .985), (s * .049, 1.012), (s * .038, 1.036), (s * .026, 1.030), (s * .034, 1.008)], (x, 0, z), Z, Y, .016, 'steel', ch=.002)
		r.plate ([(s * .036, .960), (s * .052, .960), (s * .054, 1.030), (s * .047, 1.043), (s * .043, 1.030)], (x + .015, 0, z), Z, Y, .007, 'yellow'); r.plate ([(s * .036, .960), (s * .052, .960), (s * .054, 1.030), (s * .047, 1.043), (s * .043, 1.030)], (x - .015, 0, z), Z, Y, .007, 'yellow')
		r.cyl ((x - .018, .975, z + s * .040), (x + .018, .975, z + s * .040), .0065, 10, 'steel')
	r.turn ((x + .006, .842, z - .046), Z, [(0, 0), (.017, 0), (.018, .002), (.018, .060), (.0145, .062), (.0145, .090), (0, .090)], 18, 'white'); r.box ((x + .006, .868, z), (.034, .044, .040), 'dark', ch=.003)
	r.pipe ([(x + .006, .842, z - .046), (x + .006, .842, z - .068), (x + .016, .800, z - .066), (1.01, .760, z - .062)], .0050, 7, 'black', bend=.02)
	r.label ((.9936, .780, z), -X, Y, .080, .032, ['PAYLOAD LATCH'], fg='white', bg='black')

# ================================================================ the radiator

def radiator (col, S, RAD):
	r = S.r; k = S.k
	h1 = bpy.data.objects['Radiator1R_a']; h2 = bpy.data.objects['Radiator2R_a']
	ax = Vector (h1["dgv_axis"]).normalized ()
	if ax.z < 0: ax = -ax
	R1 = Vector (h1["dgv_ref"]); R2 = Vector (h2["dgv_ref"])
	X = Vector ((1, 0, 0)); up = ax.cross (X).normalized ()
	if up.y < 0: up = -up
	at = lambda R, z: R + ax * ((z - R.z) / ax.z)
	z0, z1, xe = RAD['z0'], RAD['z1'], RAD['x1']; t = RAD['t']
	# in the well, under the folded panels: feed and return headers, cross ribs, the pump unit, the swivels at the hinge
	fy = -.13
	W = lambda x, z, h=0.0: at (Vector ((x, R1.y, R1.z)), z) + up * (fy + h)
	IW = Both ('RadiatorWellR')
	def F (x, z, h=0.0):          # (on the well's own floor, which falls outboard: the folded panels and their blanket pass close above)
		q, n = IW.at (W (x, z, .055), -up); w = W (x, z)
		return (q if q is not None and abs ((q - w).dot (up)) < .09 else w) + up * (.0040 + h)
	XW = steps (.05, xe - .05, 8)
	for i in range (7):
		z = z0 + .30 + i * (z1 - z0 - .6) / 6
		r.strip ([F (x, z) for x in XW], up, .005, .012, 'web'); r.strip ([F (x, z + .007, .0115) for x in XW], up, .020, .0028, 'web')
		if i < 6:          # (the well's floor between the ribs, sheeted)
			zn = z + (z1 - z0 - .6) / 6; r.shell ([[F (x, w) for x in XW] for w in (z + .007, zn - .007)], [[up] * len (XW)] * 2, .0018, 'sheet')
	for x, fin, rr in ((.19, 'copper', .0125), (.24, 'blue', .0125), (.62, 'alu', .009)):
		r.pipe ([F (x, w, rr + .001) for w in steps (z0 + .06, z1 - .06, 4)], rr, 8, fin)
		for i in range (4): r.clamp (F (x, z0 + .40 + i * 1.05, rr), ax, up, rr, 'dark')
	sw = [z0 + .20, (z0 + z1) / 2 - .16, (z0 + z1) / 2 + .16, z1 - .20]
	for i, z in enumerate (sw):
		fin = 'copper' if i % 2 else 'blue'; x = .19 if i % 2 else .24; sg = 1 if i in (0, 2) else -1
		H = at (R1, z) - up * .012
		r.turn (H, ax, [(0, -.026), (.0115, -.026), (.0115, -.012), (.0145, -.012), (.0145, .012, 'brass'), (.0115, .012), (.0115, .026), (0, .026)], 14, 'steel')
		e = H - ax * (sg * .038)
		r.hose ([H - ax * (sg * .024), e, e - up * .104 + X * .004, F (x, z - sg * .038, .0065)], .0070, 'braid', bend=.03, nut=fin, seg=2)
	for z in (z0 + .55, z0 + 1.15, z0 + 1.55, z1 - 1.55, z1 - 1.15, z1 - .55):          # (hinge knuckles on the spine)
		H = at (R1, z) - up * .010; r.cyl (H - ax * .045, H + ax * .045, .0105, 8, 'alu'); r.box (H - up * .045 + X * -.010, (.018, .070, .070), 'alu', u=X, v=up, ch=.003)
	# --- on the panels: panel 1 swivel arms and manifolds on its under side, panel 2's on its upper (inner) side
	for seg in ('_a', '_b'):
		p1 = bpy.data.objects['Radiator1R' + seg]; p2 = bpy.data.objects['Radiator2R' + seg]
		za, zb = ((z0 + z1) / 2, z1) if seg == '_a' else (z0, (z0 + z1) / 2)
		I1 = Inner (p1.name); I2 = Inner (p2.name); B1, B2 = Both (p1.name), Both (p2.name)
		a = Kit (); b = Kit ()
		for i, z in enumerate (sw):
			if not za < z < zb: continue
			fin = 'copper' if i % 2 else 'blue'; sg = 1 if i in (0, 2) else -1
			H = at (R1, z) - up * .012
			q, n = I1.at (at (Vector ((.075, R1.y, R1.z)), z + sg * .036) - up * .07, up)
			if q is not None: a.pipe ([H + ax * (sg * .020), H + ax * (sg * .036), q + n * .0035 - X * .012, q + n * .0035 + X * .03], .0060, 8, fin, bend=.015)
		# (thin headers and the panels' stiffening edges: 5 mm, in the 15 mm between the folded panels)
		def on (I, x0, z0_, x1, z1_, d, n=3):
			P, N = I.run (at (Vector ((x0, R1.y, R1.z)), z0_) + d * -.08 * 1.0, at (Vector ((x1, R1.y, R1.z)), z1_) + d * -.08, d, n); return P, N
		def under1 (x0, za_, x1, zb_): 
			P, N = [], []
			for i in range (4):
				q = at (Vector ((x0 + (x1 - x0) * i / 3, R1.y, R1.z)), za_ + (zb_ - za_) * i / 3) - up * .20; h, m = I1.at (q, up)
				if h is not None: P.append (h); N.append (m)
			return P, N
		def over2 (x0, za_, x1, zb_):
			P, N = [], []
			for i in range (4):
				q = at (Vector ((x0 + (x1 - x0) * i / 3, R1.y, R1.z)), za_ + (zb_ - za_) * i / 3) + up * .02; h, m = I2.at (q, -up)
				if h is not None: P.append (h); N.append (m)
			return P, N
		# (honeycomb panels on the two faces that look at each other when folded; a foil blanket on the back of the outer panel)
		def grid (I, d, lift, x0, x1, za_, zb_, t, fin, kk, nx=5, off=.0022):
			P, N = [], []
			for z in steps (za_, zb_, 2):
				for cut in range (32):          # (the panels end square to the ship, not to their slope: rows at the ends move in a little; their corners are drawn in)
					w = z + ((za_ + zb_) / 2 - z) * .04 * (cut % 8)
					q = [I.at (at (Vector ((x, R1.y, R1.z)), w) + up * lift, up * d) for x in steps (x0, x1 - .03 * (cut // 8), nx)]
					if all (p is not None for p, _ in q): break
				else: return
				P.append ([p + m * off for p, m in q]); N.append ([m for _, m in q])          # (clear of the skin, which bows between these points)
			kk.shell (P, N, t, fin)
		zz = steps (za + .014, zb - .014, 2)
		for z_, y_ in zip (zz, zz[1:]):
			grid (B1, 1, -.20, .075, xe - .045, z_ + .006, y_ - .006, .0020, 'honey', a, 5, off=.0012); grid (B2, -1, .02, .075, xe - .045, z_ + .006, y_ - .006, .0020, 'honey', b, 5, off=.0012)
			grid (B2, 1, -.30, .045, xe - .040, z_ + .003, y_ - .003, .0012, 'mli', b, 9, off=.0024)
		for fn, kk, xo, ho in ((under1, a, xe - .032, .0032), (over2, b, xe - .046, .0014)):          # (edge members: the manifolds along both sides, the closing strips)
			for x in (.060, xo):
				P, N = fn (x, za + .02, x, zb - .02)
				if len (P) > 2: kk.strip (P, N, .016, ho, 'copper' if x < .5 else 'blue', ch=0)
			for z in (za + .008, zb - .008):
				P, N = fn (.06, z, xe - .02, z)
				if len (P) > 2: kk.strip (P, N, .012, .0045, 'alu', ch=.001)
		# the outer hinge: knuckles and a swivel, coaxial with it, in the slot between the panels' edges
		for j, z in enumerate ((za + .30, za + .98, (za + zb) / 2 + .02, zb - .30)):
			H = at (R2, z) - X * .004 - up * .0125          # (flush: nothing stands out of the closed panels)
			(b if j % 2 else a).cyl (H - ax * .040, H - ax * .001, .0042, 10, 'steel'); (a if j % 2 else b).cyl (H + ax * .001, H + ax * .040, .0042, 10, 'steel')
		S.reg (a.object (p1.name + '_mech', col, like=p1)); S.reg (b.object (p2.name + '_mech', col, like=p2))
		S.twin += [bpy.data.objects[p1.name + '_mech'], bpy.data.objects[p2.name + '_mech']]

# ================================================================ the nose and the docking port

def dock (col, S, NOSEP, W, YLE):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	nz = NOSEP; c = Vector ((0, nz['dock_y'], nz['z0'])); zf = nz['face']; R = nz['ring_r']; bo = nz['bore']
	F = c + Z * zf
	k = Kit (); st = S.k; ring = bpy.data.objects['DockRing']
	P = lambda a, r, h=0.0: F + (X * math.sin (a) + Y * math.cos (a)) * r + Z * h
	rad = lambda a: X * math.sin (a) + Y * math.cos (a)
	tan = lambda a: X * math.cos (a) - Y * math.sin (a)
	# the face: two seal beads in their groove, the hooks between, bolts, pushers, connectors
	k.band (F, Z, .432, .470, -.004, .0025, 96, 'dark', back=True)
	for r in (.441, .460): k.turn (F, Z, [(r - .0055, .002), (r - .003, .0085), (r + .003, .0085), (r + .0055, .002)], 56, 'silicone')
	for i in range (12):
		a = 2 * math.pi * (i + .5) / 12
		k.box (P (a, .512, -.012), (.082, .052, .040), 'alu', u=tan (a), v=rad (a), ch=.005)
		k.box (P (a, .512, .0085), (.046, .026, .003), 'black', u=tan (a), v=rad (a), ch=.001)
		if i % 2: k.plate ([(-.012, -.02), (-.012, .022), (-.002, .034), (.016, .034), (.016, .026), (.004, .022), (.004, -.02)], P (a, .512, .006), rad (a), Z, .018, 'steel')
		else: k.cyl (P (a, .512, .012) - tan (a) * .014, P (a, .512, .012) + tan (a) * .014, .006, 10, 'steel')
		b = 2 * math.pi * i / 12
		if i % 3: k.bolt (P (b - .06, .512, -.026), Z, .008, .007); k.bolt (P (b + .06, .512, -.026), Z, .008, .007)
	for i in (0, 3, 6, 9):          # (umbilical plates top and bottom, separation springs left and right)
		a = 2 * math.pi * i / 12
		if i % 6 == 0:
			k.box (P (a, .512, -.018), (.13, .050, .040), 'grey', u=tan (a), v=rad (a), ch=.004)
			for x in (-.036, 0, .036): k.turn (P (a, .512, .001) + tan (a) * x, Z, [(.015, 0), (.015, .008), (.011, .009), (.010, .003), (0, .003)], 14, 'brass')
		else: k.cyl (P (a, .512, -.03), P (a, .512, .016), .013, 14, 'steel'); k.cyl (P (a, .512, .012), P (a, .512, .020), .009, 12, 'chrome')
	# the guide ring and its three petals, leaning in, with their capture latches; six struts behind it
	k.band (F, Z, .392, .425, -.055, .006, 72, 'alu', inner=True)
	for i in range (3):
		a = 2 * math.pi * i / 3; n = 8; w = .36
		rows = []
		pts = []
		for hh, rr, ww in ((.002, .414, 1.0), (.035, .410, .92), (.075, .392, .72), (.100, .374, .50)):
			rows.append ([(a + (j / n - .5) * 2 * w * ww, rr, hh) for j in range (n + 1)])
		for off, fl in ((0.0, 1), (-.012, -1)):
			vs = [[k.V (P (q, rr + off, hh)) for q, rr, hh in row] for row in rows]
			fs = []
			for A, C in zip (vs, vs[1:]):
				for j in range (n): fs.append (k.face ([A[j], A[j + 1], C[j + 1], C[j]], 'alu'))
			for f in fs:
				f.normal_update ()
				if f.normal.dot (B (rad (a))) * fl < 0: f.normal_flip ()
		edge = [P (q, rr - .006, hh) for q, rr, hh in ([r[0] for r in rows] + rows[-1][1:] + [r[-1] for r in rows[::-1]][1:])]
		k.pipe (edge, .0068, 8, 'steel', bend=.0)
		k.plate ([(-.10, 0), (-.06, .062), (.06, .062), (.10, 0)], P (a, .3965, .006), tan (a), Z, .004, 'dark', holes=[[(-.05, .012), (-.03, .046), (.03, .046), (.05, .012)]])
		k.box (P (a, .398, .030), (.040, .012, .034), 'yellow', u=tan (a), v=rad (a), ch=.003)
	# the hatch, set back in the bore: eight petals, each hinged at the rim, that open outwards past the ring's face (they stand
	# between the guide petals); closed, their seams at the top, bottom and sides are the alignment target's cross
	zh = zf - .22; H = c + Z * zh; ai, th = .368, .020; hw = ai * math.tan (math.pi / 8)
	oct_ = [(ai / math.cos (math.pi / 8) * math.sin (math.pi / 4 * i), ai / math.cos (math.pi / 8) * math.cos (math.pi / 4 * i)) for i in range (8)]
	k.plate ([(.401 * math.cos (2 * math.pi * i / 64), .401 * math.sin (2 * math.pi * i / 64)) for i in range (64)], H - Z * .024, X, Y, .040, 'alu', holes=[oct_], ch=0)
	# (seals on the inner side, which the petals lift off as they open: round the frame, and on each petal over its seam with the next)
	for i in range (8):
		q0, q1 = [H + X * x * .994 + Y * y * .994 - Z * (th + .0035) for x, y in (oct_[i], oct_[(i + 1) % 8])]; k.strip ([q0, q1], -Z, .022, .004, 'dark')
	for i in range (8):
		a = math.pi / 8 + math.pi / 4 * i; u, v = rad (a), tan (a); g = Kit (); M_ = H - Z * th / 2; e = .0015
		w_ = rad (math.pi / 4 * (i + 1)); g.strip ([M_ + w_ * .010 - Z * (th / 2 + .001), M_ + w_ * (ai / math.cos (math.pi / 8) - .014) - Z * (th / 2 + .001)], -Z, .014, .003, 'dark')
		g.plate ([(.012, -.004), (ai - .002, -hw + 2 * e), (ai - .002, hw - 2 * e), (.012, .004)], M_, u, v, th, 'white', ch=.002)
		for sg in (1, -1):          # (each face: a stiffened pan, a latch at the rim)
			F_ = M_ + Z * sg * th / 2; g.plate ([(.13, -.034), (.30, -.100), (.325, -.100), (.325, .100), (.30, .100), (.13, .034)], F_ + Z * sg * .002, u, v, .005, 'alu')
			g.strip ([F_ + u * .10 + Z * sg * .004, F_ + u * .315 + Z * sg * .004], Z * sg, .012, .005, 'white')
			g.box (F_ + u * .345 + Z * sg * .004, (.050, .016, .007), 'steel', u=v, v=u, ch=.002)
			for q in (-.075, .075): g.bolt (F_ + u * .313 + v * q + Z * sg * .0045, Z * sg, .005, .003)
		# its half of a white line along the seam at 0, 90, 180 or 270 degrees
		w = Vector ((math.sin (math.radians (90 * ((i + 1) // 2))), math.cos (math.radians (90 * ((i + 1) // 2))), 0)); t_ = (u - w * u.dot (w)).normalized ()
		g.box (M_ + w * .085 + t_ * .0068 + Z * (th / 2 + .001), (.130, .008, .002), 'whitemark', u=w, v=t_, ch=0)
		g.cyl (H + u * ai - v * .11, H + u * ai + v * .11, .0045, 8, 'steel')
		o = g.object ('DockPetal%d' % (i + 1), col); L.hinge (o, 'nosehatch', H + u * ai, v, 86, toward=(0, 0, 1)); S.reg (o)
	# (the bore's wall: rails and cable runs)
	for i in range (6):
		a = 2 * math.pi * (i + .25) / 6; k.strip ([P (a, .3985, -.20), P (a, .3985, -.06)], -rad (a), .022, .008, 'alu')
	# the ring's flank: stiffening bands and latch covers
	S.reg (k.object ('DockMech', col, like=ring))
	# --- fixed: the mouth of the tunnel. rollers that guide the ring, the seal, bolts, the lamps
	bh = nz['z0'] - .03; rw = nz['ring_r'] + .025; C = Vector ((0, nz['dock_y'], bh))
	st.band (C, Z, rw + .001, rw + .024, 0, .012, 96, 'alu', back=True)
	for i in range (24):
		a = 2 * math.pi * (i + .5) / 24; q = C + rad (a) * (rw + .042)
		if S.nose_room (q, .012): st.bolt (q, Z, .007, .006)
	for i in range (24):          # (ribs out to the skin)
		a = 2 * math.pi * i / 24; l_ = 0
		while l_ < .30 and S.nose_room (C + rad (a) * (rw + .036 + l_ + .020), .022): l_ += .015
		if l_ > .06: st.strip ([C + rad (a) * (rw + .030), C + rad (a) * (rw + .030 + l_)], Z, .005, .014, 'web')
	for i in range (24):
		q_ = [2 * math.pi * (i + j / 2) / 24 for j in range (3)]
		if all (S.nose_room (C + rad (a) * (rw + .085), .028) for a in q_): st.pipe ([C + rad (a) * (rw + .075) + Z * .020 for a in q_], .0065, 6, 'orange', caps=False)
	for i in range (8):          # (tracks along the tunnel's wall behind the stowed ring, with a guide block at the end)
		a = 2 * math.pi * (i + .5) / 8
		st.strip ([C + rad (a) * rw + Z * -.36, C + rad (a) * rw + Z * -.46], -rad (a), .030, .012, 'alu', lip=.010)
		st.box (C + rad (a) * (rw - .016) + Z * -.40, (.044, .030, .060), 'steel', u=tan (a), v=rad (a), ch=.004)
	st.band (C + Z * -.468, Z, NV.MOUTH - .004, NV.MOUTH + .030, 0, .012, 72, 'dark')          # (the seal round the collar)
	for i in range (4):
		a = math.pi / 4 + i * math.pi / 2; d = -rad (a) + Z * .9; p = C + rad (a) * (rw - .014) + Z * -.385
		a2 = a + .20; p = C + rad (a2) * (rw - .016) + Z * -.42; d = -rad (a2) * .5 + Z
		bar_lamp (st, S.lens.kit ('LampWell'), p, d, tan (a2), .14, w=.024, depth=.016); lamp ('Tunnel%d' % (i + 1), 'well', p + d * .02, d, 'LampWell')
	# the docking floodlights, on the bulkhead each side of the port
	ld = S.lens.kit ('LampDock')
	for s, nm in ((1, 'R'), (-1, 'L')):
		p = Vector ((s * .678, -.562, bh + .016)); d = Vector ((-s * .14, .03, 1.0))
		round_lamp (st, ld, p, d, .036, .036, 'dark', 'chrome', 20); st.box (Vector ((s * .678, -.562, bh + .006)), (.078, .078, .012), 'alu', ch=.003)
		lamp ('Dock' + nm, 'dock', p, d, 'LampDock')
	# --- the petals: hinge arms, frames, the latches on the joint
	for s, side in ((1, 'R'), (-1, 'L')):
		pt = bpy.data.objects['Nose%s_tps' % side]; Hg = Vector (pt["dgv_ref"]); I = Inner ('Nose' + side, pt.name); g = Kit ()
		# the hinge line lies 2 cm outside the skin and the panel's root turns about it, so each arm is held by a
		# swinging link from the bulkhead: fold, reach out round the root, and nothing crosses the skin
		E = Vector ((Hg.x - s * .0946, Hg.y, Hg.z)); A = Vector ((Hg.x - s * .1206, Hg.y, Hg.z - .015)); ys = (.034, -.032)
		for dy in ys:
			y = Hg.y + dy
			q, n = I.at ((s * .05, y, Hg.z + .12), X * s); q2, n2 = I.at ((s * .05, y, Hg.z + .42), X * s)
			g.eye ((E.x, y, E.z), Y, .010, .012, 'alu')
			g.strip ([(E.x + s * .003, y, E.z + .010), q + n * .012, q2 + n2 * .002], [(-s, 0, .2), n, n2], .012, .022, 'alu')
			g.box (q2 + n2 * .006, (.050, .050, .010), 'alu', u=Y, v=n2.cross (Y), ch=.003)
			for q_ in (1, -1): st.plate ([(-.012, -.034), (-.007, .008), (.007, .008), (.012, -.034)], (A.x, y + q_ * .011, A.z), X * s, Z, .006, 'alu')
			st.box ((A.x, y, bh + .004), (.030, .036, .008), 'alu', ch=0)
		g.cyl ((E.x, Hg.y - .044, E.z), (E.x, Hg.y + .046, E.z), .0055, 8, 'steel'); st.cyl ((A.x, Hg.y - .046, A.z), (A.x, Hg.y + .050, A.z), .0055, 8, 'steel')
		if s > 0:
			def link (w, off):
				def make (k, a, b, ax):
					d = (b - a).normalized ()
					for dy in ys:
						o = ax * (dy + off * (1 if dy > 0 else -1)); k.eye (a + o, ax, .010, w, 'steel'); k.eye (b + o, ax, .010, w, 'steel')
						k.box ((a + b) / 2 + o, ((b - a).length - .012, w, .013), 'alu', u=d, v=ax, ch=0)
					k.cyl (b - ax * .044, b + ax * .046, .0050, 8, 'steel')
				return make
			S.twin += K.brace (col, 'NoseLinkR', pt, A, E, (0, 1, 0), .168, .168, -1, link (.010, 0), link (.008, -.012))
		zr = (9.02, 9.42, 9.86, 10.18)
		def rim (a, z, off=.012):          # (the petal's inner face at the angle a round the port's axis)
			q, n = I.at (Vector ((s * .012, YLE, z)), (s * math.sin (a), math.cos (a), 0)); return (q, -Vector ((s * math.sin (a), math.cos (a), 0))) if q is not None and q.x * s > .008 else (None, None)
		for z in zr:
			P2, N2 = [], []
			for i in range (15):
				q, n = rim (math.pi * (i + .5) / 15, z)
				if q is not None: P2.append (q); N2.append (n)
			if len (P2) > 3: g.strip (P2, N2, .005, .018 if z < 10 else .012, 'web'); g.strip ([p + n * (.017 if z < 10 else .011) for p, n in zip (P2, N2)], N2, .020, .003, 'web')
		for za, zb in zip ((8.95,) + zr, zr + (10.40,)):          # (blankets between the frames)
			for i0 in range (1, 13, 3):
				P2, N2 = [], []
				for z in steps (za + .016, zb - .016, 2):
					q = [rim (math.pi * (i0 + .10 + .933 * j) / 14, z) for j in range (4)]
					if any (p is None for p, _ in q): break
					P2.append ([p + n * .001 for p, n in q]); N2.append ([n for _, n in q])
				if len (P2) == 3: g.shell (P2, N2, .006, 'quilt')
		for z, up in ((9.10, 1), (9.62, 1), (9.10, -1), (9.62, -1)):
			q, n = I.at (Vector ((s * .043, YLE, z)), (0, up, 0))
			if q is None: continue
			g.box (q - Y * up * .004, (.072, .008, .100), 'alu', ch=0); [g.plate ([(-.040, 0), (-.034, .030), (.020, .034), (.036, .020), (.040, 0)], q - Y * up * .008 + X * w * .019, Z, -Y * up, .008, 'alu') for w in (1, -1)]; [g.bolt (q - Y * up * .008 + X * w * .030 + Z * w2 * .040, -Y * up, .0045, .003) for w in (1, -1) for w2 in (1, -1)]; g.cyl (q - Y * up * .028 - X * .027 + Z * .006, q - Y * up * .028 + X * .027 + Z * .006, .006, 10, 'steel')
			if s > 0: g.cyl (q - Y * up * .024 + Vector ((-s * .034, 0, -.02)), q - Y * up * .024 + Vector ((-s * .006, 0, -.02)), .007, 10, 'yellow')
		q, n = I.at (Vector ((s * .02, YLE, 9.3)), (s, 0, 0))
		g.pipe ([p for p in [I.at (Vector ((s * .02, YLE + .12, z)), (s, 0, 0))[0] - X * s * .012 for z in (8.98, 9.3, 9.6, 9.85)]], .006, 7, 'orange')
		S.reg (g.object ('Nose%s_mech' % side, col, like=pt))

# ================================================================ engines, thrusters, control surfaces

def engines (col, S, ENG, HINGE, SURF, YLE, RCS_INFO, RETRO, FIN_DENSE, FIN):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	r = S.r; e = ENG
	c = Vector ((e['x'], e['y'], 0))
	# --- the bells' manifolds, feeds, hoops and gimbal jacks; the thruster ports' liners, injectors and bolts (dgv_bells.py)
	DB.bells (r, e)
	skin = Inner (*[o.name for o in col.objects if o.type == 'MESH' and not o.get ('dgv_mech') and "dgv_anim" not in o and o.data.materials and o.data.materials[0].name in ('skin', 'tps', 'tps2', 'panel')])
	DB.rcs (S.k, [(Vector (t['pos']), S.port_n[t['name']]) for t in RCS_INFO], skin.at)
	# --- the retro engines, behind their covers
	for t in RETRO:
		s = 1 if t['pos'][0] > 0 else -1; k = S.k
		o = bpy.data.objects['RetroCover' + t['name'][-1]]; H = Vector (o["dgv_ref"]); u = Vector (o["dgv_axis"]).normalized (); I = Inner (o.name)
		p = Vector (t['pos']); n = S.retro_n[t['name']]; d = Vector (t['dir']).normalized (); O = p - n * .24 - d * .1
		k.band (O + d * .22, d, .099, .127, -.010, .006, 28, 'titan'); k.hoop (O + d * .15, d, .104, .006, 24, 6, 'hot')
		k.turn (O, d, [(.10, .20), (.055, .06), (.020, .045), (0, .045)], 20, 'black')
		g = Kit (); vv = (p - H); vv = (vv - u * vv.dot (u)); vv.normalize ()
		for q in (-.16, .16):
			P2, N2 = I.run (H + u * q + vv * .05 - n * .12, H + u * q + vv * .28 - n * .12, n, 3)
			if len (P2) > 2: g.gooseneck (H + u * q - n * .003, u, P2, -n, w=.012, h=.018, eye=.009, straight=True)
		for q in (-.22, 0, .22):
			P2, N2 = I.run (H + u * q + vv * .03 - n * .12, H + u * q + vv * .31 - n * .12, n, 4)
			if len (P2) > 2: g.strip (P2, N2, .012, .012, 'alu', lip=.009)
		S.reg (g.object (o.name + '_mech', col, like=o))
		for q in (-.16, .16): k.box (H + u * q - n * .045 - vv * .022, (.030, .050, .014), 'alu', u=u, v=n, ch=.003)
	# --- the elevon's rotary actuators and hinges, round its nose, coaxial with the hinge: they may stand still
	def rotary (k, a, d, ln, R, fin='carbon', ends='dark'):
		"""a geared rotary actuator, ln long about a along d"""
		h = ln / 2 - .006
		k.turn (a, d, [(R * .45, -h), (R * .94, -h, ends), (R, -h + .010, ends), (R, -h * .14), (R, h - .010),
		                (R * .94, h, ends), (R * .45, h, ends)], 14, fin)
	for x in S.elevon_at: rotary (r, Vector ((x, YLE, HINGE)), X, .19, .078)
	xa, xb = SURF['elevon']
	for x in [xa + .10, (S.elevon_at[0] + S.elevon_at[1]) / 2, xb - .10]:
		r.cyl ((x - .035, YLE, HINGE - .004), (x + .035, YLE, HINGE - .004), .016, 12, 'dark')
	# the rudder's: two along its hinge
	a = Vector (S.rud_ref); d = Vector (S.rud_axis).normalized ()
	for h in S.rudder_at: rotary (r, a + d * h, d, .16, S.rudder_R (h) + .006, 'dark')
	# --- the air brakes: two rams a side between their halves, and the clevises on their inner faces
	for nm, x, sg in (('Up', None, 1), ('Down', None, -1)):
		o = bpy.data.objects['Brake%sR' % nm]
		for i, xx in enumerate ((SURF['brake'][0] + .50, SURF['brake'][1] - .50)):
			x = xx + sg * .070
			M = Vector ((x, YLE - sg * BRAKE_RAM['m'], HINGE - .250)); Fp = Vector ((x, YLE - sg * BRAKE_RAM['f'], HINGE - .002))          # (in its slot in the other half: dgv_build.brake_slots)
			S.twin += K.jack (col, 'Brake%sJack%dR' % (nm, i + 1), o, Fp, M, (1, 0, 0), r=BRAKE_RAM['r'], body='white')
			r.clevis (Fp, X, (0, 0, .018), r=.012, gap=.018, t=.006)
	# (the hinge's knuckles)
	for i in range (7):
		x = SURF['brake'][0] + .12 + i * (SURF['brake'][1] - SURF['brake'][0] - .24) / 6
		for s in (1, -1): r.cyl ((x - .045, YLE + s * .0585, HINGE - .010), (x + .045, YLE + s * .0585, HINGE - .010), .0085, 6, 'steel')

BRAKE_RAM = dict (r=.012, f=.035, m=.011, w=.026)          # the air brakes' rams: radius, their pins' distance from the parting plane (foot, eye), half the slot's width

def brake_faces (col, S, SURF, HINGE, YLE):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	xa, xb = SURF['brake']
	for nm, sg in (('Up', 1), ('Down', -1)):
		o = bpy.data.objects['Brake%sR' % nm]; I = Inner (o.name); k = Kit ()
		# (stiffeners 3 mm high: the halves shut on each other)
		rams = [xa + .50 + d for d in (-.07, .07)] + [xb - .50 + d for d in (-.07, .07)]; slots = [xa + .50 - sg * .07, xb - .50 - sg * .07]
		for i in range (9):
			x = xa + .05 + i * (xb - xa - .10) / 8
			for q in ((rams[0] + rams[1]) / 2, (rams[2] + rams[3]) / 2):
				if abs (x - q) < .11: x = q          # (between the two rams)
			P, N = I.run ((x, YLE - sg * .2, HINGE - .05), (x, YLE - sg * .2, SURF['te'] + .05), Y * sg, 3)
			if len (P) > 2: k.strip (P, N, .012, .0032, 'alu', ch=.001)
		for z in (HINGE - .06, HINGE - .42, SURF['te'] + .06):
			cut = slots if z > HINGE - .30 else []; h = BRAKE_RAM['w'] + .006
			for a, b in zip ([xa + .04] + [c + h for c in cut], [c - h for c in cut] + [xb - .04]):
				P, N = I.run ((a, YLE - sg * .2, z), (b, YLE - sg * .2, z), Y * sg, 1)
				if len (P) > 1: k.strip (P, N, .016, .0030, 'alu', ch=.001)
		for xx in (xa + .50, xb - .50):
			x = xx + sg * .070; q, n = I.at ((x, YLE - sg * .2, HINGE - .250), Y * sg)
			for s in (1, -1): k.box (Vector ((x + s * .0165, q.y + n.y * .010, HINGE - .250)), (.007, .024, .034), 'steel', ch=.001)
		S.reg (k.object (o.name + '_mech', col, like=o)); S.twin.append (bpy.data.objects[o.name + '_mech'])

def hatch (col, S, z=4.75, w=.84):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	o = bpy.data.objects['Hatch']; H = Vector (o["dgv_ref"]); I = Inner (o.name); k = Kit (); st = S.k
	for x in (-.22, .22):
		P, N = I.run ((x, H.y - .5, H.z + .07), (x, H.y - .5, H.z + .30), Y, 3); k.gooseneck ((x, H.y - .004, H.z), X, P, -Y, w=.020, h=.024, eye=.012)
		for q in (1, -1): st.plate ([(-.004, -.080), (-.004, .004), (.010, .010), (.022, -.010), (.022, -.080)], (x + q * .018, H.y - .015, H.z), Z, Y, .007, 'alu')
	for x in (-.10, .10):
		P, N = I.run ((x, H.y - .5, H.z + .06), (x, H.y - .5, H.z + w - .06), Y, 3); k.strip (P, N, .014, .012, 'white', lip=.010)
	for zz in (-.26, .26):
		P, N = I.run ((-.33, H.y - .5, z + zz), (.33, H.y - .5, z + zz), Y, 4); k.strip (P, N, .014, .012, 'white', lip=.010)
	q, n = I.at ((0, H.y - .5, z), Y)
	k.turn (q, -Y, [(.075, 0), (.075, .010), (.062, .016), (.020, .016), (.020, .026), (0, .026)], 24, 'alu')
	for a in range (3): d = X * math.cos (a * 2.094) + Z * math.sin (a * 2.094); k.strip ([q - Y * .017 + d * .015, q - Y * .017 + d * .072], -Y, .014, .012, 'yellow')
	for x, zz in ((-.33, 0), (.33, 0), (0, .33), (-.33, .24), (.33, .24), (-.33, -.24), (.33, -.24)):
		p, n = I.at ((x, H.y - .5, z + zz), Y)
		if p is None: continue
		k.box (p - Y * .011, (.045, .020, .045), 'steel', ch=.003); k.pipe ([p - Y * .014, (q + (p - q) * .2) - Y * .010], .0045, 6, 'steel')
	S.reg (k.object ('Hatch_mech', col, like=o))
	# the coaming: the seal and the strikers; in its floor the inner hatch
	y = H.y - .078
	pts = [Vector (p) for p in L.rounded_rect ((0, 0, z), X, Z, w - .075, w - .075, .14)]
	st.pipe ([Vector ((p.x, S.deck_y (p) - .082, p.z)) for p in pts + pts[:1]], .010, 8, 'seal', bend=0, caps=False)
	c = Vector ((0, S.deck_y (Vector ((0, 0, z))) - .110, z))
	st.turn (c, Y, [(.30, .0), (.295, .012), (.23, .012), (.21, .005), (0, .005)], 36, 'white'); st.bolts (c + Y * .013, Y, .258, 16, .007, .006)
	st.pipe ([c + Vector ((-.07, .006, 0)), c + Vector ((-.07, .028, 0)), c + Vector ((.07, .028, 0)), c + Vector ((.07, .006, 0))], .008, 8, 'yellow', bend=.02)

# ================================================================ floodlights, cabin

def floods (col, S, sol):
	"""floodlights in low housings on the skin: two that light the wings, two the fins"""
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	h = S.r; l = S.rf
	for name, p0, look, u in (('Wing', (1.78, .62, .35), (6.2, -.47, -2.9), Z), ('Fin', None, (8.6, .85, -5.7), Z)):
		if p0 is not None:
			s = L.Surf (sol.bm); p, n = s.ray ((4.0, p0[1], p0[2]), (-1, 0, 0))
		else:          # (on the engine fairing's flank)
			a = math.radians (24); n = Vector ((math.cos (a), math.sin (a), 0)); p = Vector ((S.eng['x'], S.eng['y'], -5.35)) + n * S.eng['r']
		u, v = L.frame (n, u)
		d = (Vector (look) - p).normalized ()
		h.plate (S.rrect (.150, .078, .020), p + n * .004, u, v, .010, 'white', ch=.003)
		h.plate (S.rrect (.128, .058, .014), p + n * .0095, u, v, .005, 'dark', ch=.0015)
		for q in (1, -1): l.plate (S.rrect (.054, .046, .010), p + n * .0125 + u * (q * .030), u, v, .005, ch=.002)
		for q in (1, -1):
			for w in (1, -1): h.bolt (p + n * .009 + u * (q * .0685) + v * (w * .032), n, .0035, .002)
		S.lamp2 ('Flood' + name, 'flood', p + n * .02, d, 'LampFlood')

def areas (col, S, sol):
	"""the area lights: flat lamps on the black underside that light the ground round the parked ship. Beside the cabin, under
	the wing's root and its outer half, and under the engines. Their light starts 10 cm off the skin (its map must begin outside the
	hull); too small for texels of their own: plain patches of the atlas, which stays as it is"""
	h = S.r; l = S.ra; s = L.Surf (sol.bm); down = Vector ((0, -1, 0))
	def side (tilt, at):          # (from straight down, towards at: 0 outward, 90 forward. Chosen together, for an even light under the ship and about it)
		a, b = math.radians (tilt), math.radians (at); return Vector ((math.sin (a) * math.cos (b), -math.cos (a), math.sin (a) * math.sin (b)))
	a = math.radians (-68); n = Vector ((math.cos (a), math.sin (a), 0)); aft = (Vector ((S.eng['x'], S.eng['y'], -5.35)) + n * S.eng['r'], n)
	for name, (p, n), d in (('Cabin', s.ray ((3.2, -2.2, 5.6), (-1, .95, 0)), side (30, 38)), ('Root', s.ray ((3.5, -3, .9), (0, 1, 0)), side (16, -51)),
	                        ('Wing', s.ray ((5.5, -3, -3.6), (0, 1, 0)), side (17, -58)), ('Engine', aft, side (69, -82))):
		u, v = L.frame (n, (0, 0, 1)); n0 = len (h.bm.faces)
		h.plate (S.rrect (.150, .052, .016), p + n * .002, u, v, .008, 'carbon', ch=.002)
		h.plate (S.rrect (.132, .036, .010), p + n * .0065, u, v, .003, 'titan', ch=.001)
		for q in (1, -1): h.bolt (p + n * .006 + u * (q * .0695), n, .0032, .0015)
		h.bm.faces.ensure_lookup_table ()
		for f in h.bm.faces[n0:]: f[h.thin] = 1
		l.plate (S.rrect (.122, .026, .007), p + n * .008, u, v, .004, ch=.0015)
		S.lamp2 ('Area' + name, 'area', p + n * .10, d, 'LampArea')

SCREENS = []

def cabin (col, S, EYE):
	"""the cabin's lamps and the instruments: the four panels, plain, for the look from outside"""
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	k = Kit (); c = S.lens.kit ('Console'); lc = S.lens.kit ('LampCabin')
	lin = bpy.data.objects['CabinLining']; bm = L.bm_of (lin); T = L.BVHTree.FromBMesh (bm); bm.free ()
	def ceil (x, z):
		h = T.ray_cast (B ((x, .6, z)), B ((0, 1, 0))); return h[0].z if h[0] is not None else None
	# two strips along the roof each side of the hatch, in two lengths
	for s, nm in ((1, 'R'), (-1, 'L')):
		for i, (za, zb) in enumerate (((4.75, 5.25), (4.10, 4.60))):
			y = min (y for y in (ceil (s * .50, za), ceil (s * .50, zb), ceil (s * .50, (za + zb) / 2)) if y is not None) - .016
			p = Vector ((s * .50, y, (za + zb) / 2)); tilt = Vector ((0, (ceil (s * .5, zb) or y) - (ceil (s * .5, za) or y), zb - za)).normalized ()
			d = Vector ((-s * .25, -1, 0)); d = (d - tilt * d.dot (tilt)).normalized ()
			bar_lamp (k, lc, p, d, tilt, zb - za, w=.050, depth=.022); lamp ('Cabin%s%d' % (nm, i + 1), 'cabin', p + d * .03, d, 'LampCabin')
	# the instruments. A screen: a bezel in the machinery's kit, its glass in the console's with a cell of the texture
	def screen (o, u, v, w, h, cell):
		o = Vector (o); u = Vector (u).normalized (); v = Vector (v).normalized (); n = u.cross (v)
		k.box (o - n * .006, (w + .024, h + .024, .016), 'dark', u=u, v=v, ch=.004)
		q = [c.V (o + n * .003 + u * (a * w / 2) + v * (b * h / 2)) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
		f = c.bm.faces.new (q)
		cx, cy = cell % 4, cell // 4
		for lp, (a, b) in zip (f.loops, ((0, 0), (1, 0), (1, 1), (0, 1))): lp[c.uv].uv = ((cx + .98 - a * .96) / 4, 1 - (cy + 1 - .02 - b * .96) / 2)          # (4 x 2 cells; u runs to the reader's left: the ship's frame is left-handed)
		f.normal_update ()
		if f.normal.dot (B (n)) < 0: f.normal_flip ()
	def axes (yaw, pitch): t, p = math.radians (yaw), math.radians (pitch); return Vector ((math.cos (t), 0, -math.sin (t))), Vector ((math.sin (t) * math.sin (p), math.cos (p), math.cos (t) * math.sin (p))), Vector ((-math.sin (t) * math.cos (p), math.sin (p), -math.cos (t) * math.cos (p)))
	# the panels where the cockpit has them (dgv_panel_kit.PLACE): the main one, facing aft and a little up
	x, v, n = axes (0, 17); pc = Vector ((0, .83, 6.53))
	k.box (pc - n * .012, (.98, .38, .024), 'panel', u=-X, v=v, ch=.006)
	for px, w, cell in ((.37, .18, 0), (.16, .18, 1), (-.16, .18, 1), (-.37, .18, 0)): screen (pc + X * px + v * .045 + n * .010, -X, v, w, .18, cell)
	screen (pc + n * .010 + v * .045, -X, v, .085, .18, 2)
	for i in range (12): k.box (pc + X * (-.44 + i * .08) - v * .125 + n * .006, (.036, .022, .014), ('grey', 'dark', 'grey', 'yellow')[i % 4], u=-X, v=v, ch=.003)
	# the one under it, over the pilot's knees, and one at each wall
	for c0, yaw, pitch, w, h, cells in (((0, .625, 6.215), 0, 75, .66, .36, (3, 4)), ((.80, .50, 5.98), 73, 48, .62, .34, (5, 6)), ((-.80, .50, 5.98), -73, 48, .62, .34, (5, 6))):
		x, v, n = axes (yaw, pitch); c0 = Vector (c0); k.box (c0 - n * .022, (w, h, .044), 'panel', u=-x, v=v, ch=.006)
		for px, cell in zip ((-.15, .15), cells): screen (c0 + x * px + v * .05 + n * .010, -x, v, .22, .17, cell)
		for i in range (8): k.box (c0 + x * (-.24 + i * .068) - v * .11 + n * .006, (.030, .022, .014), 'grey', u=-x, v=v, ch=.003)
	# the pilot's side stick
	k.cyl ((.35, .50, 5.90), (.345, .61, 5.915), .014, 10, 'dark'); k.turn ((.35, .498, 5.90), Y, [(.032, 0), (.028, .012), (.016, .022)], 14, 'rubber')
	k.cyl ((0, .2, 6.0), (0, .2, 6.001), .001, 3)
	o = k.object ('CabinMech', col); o["dgv_inside"] = 1

# ================================================================ all of it

def bell_skins (t0=.045, t1=.965):
	"""the bells' own outer skin goes where the tube wall (dgv_bells) covers it"""
	import dgv_build as D
	n = 0; E = D.ENG
	for q in 'LR':
		o = bpy.data.objects['Bell' + q]; bm = bmesh.new (); bm.from_mesh (o.data); s = 1 if q == 'R' else -1; dead = []
		for f in bm.faces:
			p = [L.B (o.matrix_world @ v.co) - Vector ((s * E['x'], E['y'], 0)) for v in f.verts]; N = L.B (o.matrix_world.to_3x3 () @ f.normal); c = sum (p, Vector ()) / len (p)
			t = [(v.z - E['throat']) / (E['exit'] - E['throat']) for v in p]
			if min (t) > t0 - .03 and max (t) < t1 + .02 and N.x * c.x + N.y * c.y > 0 and min (math.hypot (v.x, v.y) - DB.bell_r (E, w) for v, w in zip (p, t)) > -.004: dead.append (f)
		n += sum (len (f.verts) - 2 for f in dead); bmesh.ops.delete (bm, geom=dead, context='FACES'); bm.to_mesh (o.data); bm.free ()
	return n

def buried (col):
	"""takes away the faces nobody can see: inside another solid, or lying on one (box bottoms, bolt heads' undersides, pipe ends).
	The fixed parts are judged together with the hull, every door open and nothing in the wells: there a face from which no way
	leads outside goes too. Each moving part is judged on its own. Before the unwrap, so that they cost no texels either"""
	from mathutils.bvhtree import BVHTree
	NEAR = .010; fixed = [o for o in col.objects if o.name.startswith ('Mech')]; rest = [o for o in col.objects if o.get ('dgv_mech') and o not in fixed and o.name.split ('_')[0] not in ('Console',)]
	ga = math.pi * (3 - math.sqrt (5)); rays = [(math.sqrt (1 - z * z) * math.cos (ga * i), math.sqrt (1 - z * z) * math.sin (ga * i), z) for i in range (22) for z in ((i + .8) / 22.6,)][::-1]; n = 0; many = [(math.sqrt (1 - z * z) * math.cos (ga * i), math.sqrt (1 - z * z) * math.sin (ga * i), z) for i in range (90) for z in ((i + .6) / 91,)][::-1]; tot = {}
	for group in [fixed] + [[o] for o in rest]:
		if not group: continue
		vs, ps = [], []
		hide = [bpy.data.objects[n_] for n_ in (('Hull', 'HullTps', 'Inner', 'Tps2', 'BellL', 'BellR', 'Dark', 'ThroatL', 'ThroatR') if group is fixed else (group[0].get ('dgv_like', ''),)) if n_ in bpy.data.objects]          # (the skins they stand on)
		for o in group + hide: k0 = len (vs); vs += [o.matrix_world @ v.co for v in o.data.vertices]; ps += [[k0 + i for i in p.vertices] for p in o.data.polygons if not (o.name == 'Inner' and abs (B (p.center).x) < 1.26 and -2.15 < B (p.center).z < 2.95 and max (B (o.data.vertices[i].co).y for i in p.vertices) < -.59 and p.normal.z > .9)]          # (the bay's floor cuts across the main wells under their roofs, and shows no back)
		tree = BVHTree.FromPolygons (vs, ps, epsilon=0.0); i0 = 0
		for o in group:
			dead = []
			for p in o.data.polygons:
				q = [vs[i] for i in ps[i0 + p.index]]; c = sum (q, Vector ()) / len (q); N = (q[1] - q[0]).cross (q[2] - q[0])
				if len (q) > 3: N = N + (q[2] - q[0]).cross (q[3] - q[0])
				if N.length < 1e-14: dead.append (p.index); continue
				N.normalize (); T = N.orthogonal ().normalized (); U = N.cross (T); pts = [c]
				for a, b in zip (q, q[1:] + q[:1]): m = max (1, min (24, int ((b - a).length / .03))); pts += [a.lerp (b, j / m).lerp (c, .08) for j in range (m)]
				def seen ():
					for e in pts:
						for x, y, z in rays:
							d = T * x + U * y + N * z; h, hn, _, t = tree.ray_cast (e + N * .0003, d)
							if h is None or (hn.dot (d) < 0 and t > NEAR): return True
					return False
				def open_ ():          # (a way out of the ship)
					for e in pts:
						for x, y, z in many:
							if tree.ray_cast (e + N * .0003, T * x + U * y + N * z)[0] is None: return True
					return False
				if not seen () or (group is fixed and not open_ ()): dead.append (p.index); tot[o.name] = tot.get (o.name, 0) + len (q) - 2
			i0 += len (o.data.polygons)
			if dead:
				bm = bmesh.new (); bm.from_mesh (o.data); bm.faces.ensure_lookup_table (); n += sum (len (bm.faces[i].verts) - 2 for i in dead)
				bmesh.ops.delete (bm, geom=[bm.faces[i] for i in dead], context='FACES'); bm.to_mesh (o.data); bm.free ()
	print ('buried', {k: v for k, v in tot.items () if v > 60}); return n

class Shop:
	"""what the builders share: the kits of the fixed parts (k: both sides as built; r: right, mirrored), the lenses,
	the parts to mirror"""
	def __init__ (self, col, reg, sol, hull, W):
		self.col, self.reg, self.W = col, reg, W
		self.sol = sol; self.hull = hull          # (Surf of the uncut body)
		self.k = Kit (); self.r = Kit (); self.lens = Lens ()
		self.rl, self.rb, self.rf, self.ra = Kit (), Kit (), Kit (), Kit ()          # right-hand lenses: wells, bay, floods, area lights
		self.twin = []; self.tally = {}; self.like = {}; self.side = -1
	def count (self, what, before):
		"""the triangles of a builder's work, for the report (the mirrored halves included)"""
		a, b = self.k.tris (), 2 * self.r.tris (); f = self.tally.setdefault ('_', [0, 0])
		m = {o.name for o in self.twin}
		mv = sum ((2 if o.name in m else 1) * sum (len (p.vertices) - 2 for p in o.data.polygons) for o in self.col.objects if o.name not in before and o.get ('dgv_mech'))
		self.tally[what] = (a - f[0] + b - f[1], mv); self.tally['_'] = [a, b]
	def lamp2 (self, name, circuit, p, d, group):
		p = Vector (p); d = Vector (d)
		lamp (name + 'R', circuit, p, d, group); lamp (name + 'L', circuit, (-p.x, p.y, p.z), (-d.x, d.y, d.z), group)
	def rrect (self, w, h, r, n=3):
		out = []
		for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
			for i in range (n + 1): a = math.radians (a0 + 90 * i / n); out.append ((cx + r * math.cos (a), cy + r * math.sin (a)))
		return out
	def join_into (self, ob, kit):
		"""a kit's faces added to a finished object (its state is the one it is modelled at)"""
		bm = L.bm_of (ob); me = bpy.data.meshes.new ('tmp'); kit.bm.normal_update (); kit.bm.to_mesh (me); kit.bm.free ()
		bm.from_mesh (me); bpy.data.meshes.remove (me); L.put (bm, ob); bm.free (); L.shade (ob, True, 38.0)
	def gaps (self, z0, z1):
		"""the bay's wall between its frames"""
		f = [z0 + (z1 - z0) * (i + .5) / 6 for i in range (6)]; e = [z0 + .01] + f + [z1 - .01]
		return [(a + .045, b - .045) for a, b in zip (e, e[1:])]
	def nose_room (self, p, r):
		"""is there bulkhead under this point (the section at the nose's joint)"""
		return self.sol.near (B (p))[2] < -(r + .02)
	def deck_y (self, p): return float (self.hull.top (p.x, p.z))
	def zones (self, col):
		"""the fixed parts as one group for each stretch of the body between its break joints, every piece whole"""
		cut = [('MechNose', 7.2, 99), ('MechFwd', 3.6, 7.2), ('MechBay', -2.8, 3.6), ('MechAft', -99, -2.8)]
		zone = {}
		for f0 in self.k.bm.faces:
			if f0 in zone: continue
			isl = [f0]; zone[f0] = None
			for f in isl:
				for v in f.verts:
					for g in v.link_faces:
						if g not in zone: zone[g] = None; isl.append (g)
			vs = {v for f in isl for v in f.verts}; z = sum (v.co.y for v in vs) / len (vs)
			nm = next (n for n, a, b in cut if a <= z < b)
			for f in isl: zone[f] = nm
		fl = [zone[f] for f in self.k.bm.faces]; out = []
		for n, _, _ in cut:
			kit = Kit (); kit.bm.free (); kit.bm = self.k.bm.copy ()
			bmesh.ops.delete (kit.bm, geom=[f for f, q in zip (list (kit.bm.faces), fl) if q != n], context='FACES')
			if kit.bm.faces: out.append (kit.object (n, col))
		self.k.bm.free ()
		return out
	def finish (self, col):
		def both (kit, into):
			o = kit.object ('tmpR', col); m = L.bm_of (o)
			for v in m.verts: v.co.x = -v.co.x
			bmesh.ops.reverse_faces (m, faces=m.faces)
			me = bpy.data.meshes.new ('t'); m.to_mesh (me); m.free ()
			into.bm.from_mesh (o.data); into.bm.from_mesh (me)
			bpy.data.objects.remove (o, do_unlink=True); bpy.data.meshes.remove (me)
		both (self.r, self.k); both (self.rl, self.lens.kit ('LampWell')); both (self.rb, self.lens.kit ('LampBay')); both (self.rf, self.lens.kit ('LampFlood')); both (self.ra, self.lens.kit ('LampArea'))
		for o in self.twin: self.reg (K.mirror (o, col))
		out = self.zones (col)
		for name, kit in self.lens.k.items ():
			o = kit.object (name, col, sharp=50.0, like=self.like.get (name))
			o.data.materials.clear ()
			o.data.materials.append (console_material () if name == 'Console' else lamp_material (LENS[name]))
			if name in ('LampCabin', 'Console'): o["dgv_inside"] = 1
			out.append (o)
		print ('buried:', buried (col), 'under the jackets:', bell_skins ())
		return out

LENS = {'LampLand': 'lamp_land', 'LampDock': 'lamp_dock', 'LampFlood': 'lamp_flood', 'LampArea': 'lamp_area', 'LampBay': 'lamp_bay', 'LampWell': 'lamp_well', 'LampCabin': 'lamp_cabin'}

def build (S, D):
	"""all the machinery (D: dgv_build). Before the fixed parts are merged; the cabin's after (cabin_parts)"""
	col = S.col; K.LABELS.clear ()
	for f, a in ((landing_gear, (S.lens, D.GEAR)), (wells, (D.GEAR, D.HOVER, D.EYE)), (gear_doors, (D.GEAR,)), (hover_doors, (D.HOVER,)), (bay, (D.BAY,)), (radiator, (D.RAD,)),
	             (dock, (D.NOSEP, D.W, D.YLE)), (brake_faces, (D.SURF, D.HINGE, D.YLE)), (engines, (D.ENG, D.HINGE, D.SURF, D.YLE, D.INFO['rcs'], D.INFO['retro'], D.FIN_DENSE, D.FIN)), (hatch, ()), (floods, (S.sol,)), (areas, (S.sol,))):
		n0 = {o.name for o in col.objects}
		f (col, S, *a)
		S.count (f.__name__, n0)

def split_bells (col, axis=(1.9, -.05), front=-7.33, r=.9):
	"""what is fixed to the engines' bells (bands, pipes, the gimbal rods) out of MechAft into MechBellL and MechBellR: it turns
	with the bells. After the unwraps and the shading, which stay as they are"""
	src = bpy.data.objects['MechAft']
	def side (isl):
		p = [L.B (src.matrix_world @ v.co) for v in {v for f in isl for v in f.verts}]
		if min (q.z for q in p) > front or max (math.hypot (abs (q.x) - axis[0], q.y - axis[1]) for q in p) > r: return ''
		return 'R' if p[0].x > 0 else 'L'
	bm = bmesh.new (); bm.from_mesh (src.data); at = {}; seat = {}
	for v in bm.verts: at.setdefault (tuple (round (c, 4) for c in v.co), []).append (v)          # (pieces cut at a seam are one)
	for f0 in bm.faces:
		if f0 in seat: continue
		isl = [f0]; seat[f0] = None
		for f in isl:
			for v in f.verts:
				for u in at[tuple (round (c, 4) for c in v.co)]:
					for g in u.link_faces:
						if g not in seat: seat[g] = None; isl.append (g)
		s = side (isl)
		for f in isl: seat[f] = s
	which = [seat[f] for f in bm.faces]; bm.free (); out = {}
	for s in ('L', 'R', ''):
		o = src if not s else src.copy ()
		if s:
			o.data = src.data.copy (); o.name = o.data.name = 'MechBell' + s; col.objects.link (o)
		out[s] = o
	for s, o in out.items ():
		b = bmesh.new (); b.from_mesh (o.data); fs = list (b.faces)
		bmesh.ops.delete (b, geom=[f for f, q in zip (fs, which) if q != s], context='FACES'); b.to_mesh (o.data); b.free ()
	return {s or 'rest': which.count (s) for s in out}

def split_bay (col, z0=-2.15, z1=2.95):
	"""the payload bay's walls and floor out of Inner into BayTub: the cockpit, which hides the rest of Inner, sees them through the airlock"""
	src = bpy.data.objects['Inner']; o = src.copy (); o.data = src.data.copy (); o.name = o.data.name = 'BayTub'; col.objects.link (o); n = []
	for q, keep in ((o, True), (src, False)):
		b = bmesh.new (); b.from_mesh (q.data); M = q.matrix_world
		def bay (f):
			p = [L.B (M @ v.co) for v in f.verts]; return min (c.z for c in p) > z0 and max (c.z for c in p) < z1 and max (abs (c.x) for c in p) < 1.27 and min (c.y for c in p) > -.61
		fs = [f for f in b.faces if bay (f) != keep]; n.append (len (b.faces) - len (fs)); bmesh.ops.delete (b, geom=fs, context='FACES'); b.to_mesh (q.data); b.free ()
	return n

def airlock_opening (w=.80, y0=-.46, y1=1.07, z=2.82):
	"""the outer airlock door's opening in the bay's front wall (its frame, dgv_lock.py, covers the cut's edges)"""
	n = {}
	for name in ('BayTub', 'MechBay'):
		o = bpy.data.objects[name]; M = o.matrix_world; inv = M.inverted (); bm = bmesh.new (); bm.from_mesh (o.data); P = lambda v: L.B (M @ v.co)
		def near ():
			out = []
			for f in bm.faces:
				p = [P (v) for v in f.verts]
				if min (q.z for q in p) > z and min (q.x for q in p) < w / 2 and max (q.x for q in p) > -w / 2 and min (q.y for q in p) < y1 and max (q.y for q in p) > y0: out.append (f)
			return out
		for co, no in (((w / 2, 0, 0), (1, 0, 0)), ((-w / 2, 0, 0), (1, 0, 0)), ((0, y0, 0), (0, 1, 0)), ((0, y1, 0), (0, 1, 0))):
			fs = near (); geom = list ({e for f in fs for e in [f, *f.edges, *f.verts]}); bmesh.ops.bisect_plane (bm, geom=geom, dist=1e-5, plane_co=inv @ L.B (Vector (co)), plane_no=(inv.to_3x3 () @ L.B (Vector (no))).normalized ())
		dead = []
		for f in near ():
			c = L.B (M @ f.calc_center_median ())
			if abs (c.x) < w / 2 and y0 < c.y < y1: dead.append (f)
		n[name] = len (dead); bmesh.ops.delete (bm, geom=dead, context='FACES'); bm.to_mesh (o.data); bm.free ()
	return n

def nose_chamber ():
	"""the fixed parts make way for the airlock in the nose (dgv_nosevessel): the well's roof, frames and what else stood there"""
	n = {}
	for name in ('Inner', 'MechFwd', 'MechNose', 'Structure'):
		o = bpy.data.objects[name]; M = o.matrix_world; inv = M.inverted (); bm = bmesh.new (); bm.from_mesh (o.data); g = NV.WALL - .004
		lo, hi = NV.Z0 - g, NV.Z1
		def near ():
			out = []
			for f in bm.faces:
				p = [L.B (M @ v.co) for v in f.verts]
				if max (q.z for q in p) > lo and min (q.z for q in p) < hi and min (abs (q.x) for q in p) < .60 and min (q.y for q in p) < .70 and max (q.y for q in p) > -1.0: out.append (f)
			return out
		if name in ('Inner', 'Structure'):          # (small pieces go whole)
			cut = [((0, 0, z), (0, 0, 1)) for z in [lo] + [p[0] for p in NV.PROF[1:]]] + [((sx * (.55 + g), 0, 0), (1, 0, 0)) for sx in (1, -1)]
			for a, b in zip (NV.PROF, NV.PROF[1:]):
				for k, q in ((1, -1), (2, 1)): cut.append (((0, a[k] + q * g, a[0]), (0, b[0] - a[0], a[k] - b[k])))
			for co, no in cut:
				geom = list ({e for f in near () for e in [f, *f.edges, *f.verts]}); bmesh.ops.bisect_plane (bm, geom=geom, dist=1e-5, plane_co=inv @ L.B (Vector (co)), plane_no=(inv.to_3x3 () @ L.B (Vector (no))).normalized ())
		dead = [f for f in near () if NV.inside (L.B (M @ f.calc_center_median ()), g - .002)]
		n[name] = len (dead); bmesh.ops.delete (bm, geom=dead, context='FACES'); bm.to_mesh (o.data); bm.free ()
	return n

# ---------------------------------------------------------------- the legs' struts

STRUT = {}          # by leg (GearNose, GearMainR, GearMainL): the numbers the vessel moves it by (deployed pose; hardpoints ())

def strut_numbers (g, main):
	"""along the strut (d) and out towards the torque links (z): the links' pins as leg () sets them"""
	dg, dc, R1 = (1.14, 1.585, 0.064) if main else (0.99, 1.40, 0.062)
	return dict (dg=dg, dc=dc, R1=R1, F=-1.0 if main else 1.0, up=(dg - .165, R1 + .018), lo=(dc + .02, R1 + .012), knee=((dg - .165 + dc + .02) / 2 + .01, .235))

def split_gear (col, GEAR):
	"""what slides and what folds out of each leg, for the suspension: the piston with the axle and hubs (GearX_piston), the
	upper and the lower torque link (GearX_linkU, _linkL), and what turns with the tyres: rims, discs, hubs (GearX_wheel). The hoses slide with the piston, up over the pipes they are joined
	to. After the unwraps and the shading, which stay as they are"""
	near = lambda p, q: math.hypot (p[0] - q[0], p[1] - q[1]); n = {}
	for leg_, key, mx in (('GearNose', 'nose', 1), ('GearMainR', 'main', 1), ('GearMainL', 'main', -1)):
		main = key == 'main'; g = GEAR[key]; P = Vector (g['pivot']); LN = P.y - g['axle'][1]; q = strut_numbers (g, main)
		ax = Vector ((-.078 * -1 / LN if main else 0, -1, 0)).normalized (); org = Vector ((P.x - (.078 if main else 0), P.y, P.z)); zl = -q['F']
		src = bpy.data.objects[leg_]
		def at (v):          # (d along the strut, z towards the links)
			p = L.B (src.matrix_world @ v.co); p = Vector ((p.x * mx, p.y, p.z)); return (P.y - p.y, (p.z - P.z) * zl)
		def turns (isl):          # (a wheel's own: the rim, the disc with its bolts and valve, the hub, the brake's drive keys; its stack and housing stand)
			for s in (1, -1):
				q_ = [L.B (src.matrix_world @ v.co) - Vector ((mx * P.x + s * g['track'], g['axle'][1], P.z)) for v in {v for f in isl for v in f.verts}]; h = g['w'] / 2
				rr = max (math.hypot (c.y, c.z) for c in q_); x0 = min (c.x * s for c in q_); x1 = max (c.x * s for c in q_)
				if rr < g['r'] * .70 and x0 > -h and x1 < h * 1.5 and (rr > g['r'] * .53 or x0 > h * .22 or not main and x0 > -h * .30): return True
			return False
		def which (isl):
			if turns (isl): return 'wheel'
			p = [at (v) for v in {v for f in isl for v in f.verts}]; d = [a for a, _ in p]; z = [b for _, b in p]; mz = sum (z) / len (z); lo, hi = min (d), max (d)
			if mz > q['R1'] and lo > q['up'][0] - .04 and hi < q['lo'][0] + .04 and max (abs (c) for c in z) < .30:          # (the links; what sits on the pins only goes with the lugs)
				if max (near (a, q['up']) for a in p) < .036: return ''
				if max (near (a, q['lo']) for a in p) < .036: return 'piston'
				on = (lo + hi) / 2
				if hi < q['knee'][0] + .045 and lo > q['knee'][0] - .045: return 'linkL'          # (the knee's pin)
				if lo > q['up'][0] - .035 and min (z) > q['R1'] - .004: return 'linkU' if on < q['knee'][0] else 'linkL'
			if -mz > q['R1'] + .006 and lo > q['dg'] - .264:          # (the hoses, their upper nuts and their spacer slide; the nose leg's lamps, beside the nuts, stand)
				x_ = max (abs (L.B (src.matrix_world @ v.co).x - mx * P.x) for f in isl for v in f.verts)
				if main or hi > q['dg'] + .10 or max (-c for c in z) < q['R1'] + .032 and x_ < .040: return 'piston'
				return ''
			return 'piston' if lo > q['dg'] - .012 else ''
		bm = bmesh.new (); bm.from_mesh (src.data); key_ = lambda v: tuple (round (c, 4) for c in v.co); pos = {}; seat = {}
		for v in bm.verts: pos.setdefault (key_ (v), []).append (v)          # (pieces cut at a seam are one)
		for f0 in bm.faces:
			if f0 in seat: continue
			isl = [f0]; seat[f0] = None
			for f in isl:
				for v in f.verts:
					for u in pos[key_ (v)]:
						for h in u.link_faces:
							if h not in seat: seat[h] = None; isl.append (h)
			s = which (isl)
			for f in isl: seat[f] = s
		w = [seat[f] for f in bm.faces]; bm.free (); out = {}
		for s in ('piston', 'linkU', 'linkL', 'wheel', ''):
			o = src if not s else src.copy ()
			if s: o.data = src.data.copy (); o.name = o.data.name = leg_ + '_' + s; col.objects.link (o)
			out[s] = o
		for s, o in out.items ():
			b = bmesh.new (); b.from_mesh (o.data); fs = list (b.faces)
			bmesh.ops.delete (b, geom=[f for f, x in zip (fs, w) if x != s], context='FACES'); b.to_mesh (o.data); b.free ()
		# the tyre turns now: its foot, laid flat on the ground by wheel (), round again (every vertex back to its place in the profile)
		me = bpy.data.objects[leg_ + '_tyre'].data; r, h, R_ = g['r'], g['w'] / 2, 2 * math.pi / 48; mw = bpy.data.objects[leg_ + '_tyre'].matrix_world; mi = mw.inverted ()
		prof = [(r * a, h * b) for a, b in ((.640, .82), (.72, .975), (.80, 1.0), (.915, .905), (.985, .66))] + [(r, h * .36)]; prof += [(a, -b) for a, b in prof]
		for v in me.vertices:
			p = L.B (mw @ v.co); s = 1 if p.x > mx * P.x else -1; c = Vector ((mx * P.x + s * g['track'], g['axle'][1], P.z)); e = p - c; rr = math.hypot (e.y, e.z)
			if e.y > -.5 * rr: continue
			a, b = min (prof, key=lambda q: math.hypot (q[0] - rr, q[1] - e.x)); w_ = round (math.atan2 (e.z, e.y) / R_) * R_
			v.co = mi @ B (c + Vector ((b, a * math.cos (w_), a * math.sin (w_))))
		me.update ()
		C = lambda dz: [round (mx * (org.x + ax.x / -ax.y * dz[0]), 4), round (P.y - dz[0], 4), round (P.z + zl * dz[1], 4)]
		STRUT[leg_] = dict (up=C (q['up']), lo=C (q['lo']), knee=C (q['knee']), dir=[round (-mx * ax.x, 5), round (-ax.y, 5), 0.0], axle=[mx * P.x, g['axle'][1], P.z]); n[leg_] = {s or 'rest': w.count (s) for s in out}
	return n

def tuck (col, pose, margin=.005, reach=.16):
	"""small fittings whose tips stand out through the skin of the closed ship (hinge arms at the doors' edges, the main legs'
	head pins, the sun visors' arms at the panes, frames' corners): every point of theirs outside goes to just under the
	skin. pose: sets the closed ship. After the unwraps, which stay as they are. (dgv_clear.py lists the parts that cross)"""
	from mathutils.bvhtree import BVHTree
	pose (); bpy.context.view_layer.update ()
	skins = [o for o in col.all_objects if o.type == 'MESH' and not o.name.endswith ('_mech') and (o.name in ('Hull', 'HullTps', 'Tps2', 'Glass', 'SideWindows') or o.name.startswith (('GearDoor', 'HoverDoor', 'BayDoor')))]
	vs, ts = [], []
	for o in skins:
		k = len (vs); vs += [L.B (o.matrix_world @ v.co) for v in o.data.vertices]; o.data.calc_loop_triangles (); ts += [tuple (i + k for i in t.vertices) for t in o.data.loop_triangles]
	al = BVHTree.FromPolygons (vs, ts); outer = []
	for i, t in enumerate (ts):          # (the faces that look out: nothing of the skin before them)
		a, b, c = (vs[j] for j in t); n = (b - a).cross (c - a)
		if n.length < 1e-9: continue
		m = (a + b + c) / 3; h = al.ray_cast (m, m)          # (which way the triangle faces, by the ship's middle: the winding is not relied on)
		n.normalize (); s = 1 if n.dot (Vector ((m.x, m.y - .1, 0)) if abs (m.z) < 7 else m) > 0 else -1; n = n * s
		if al.ray_cast (m + n * .002, n)[0] is None: outer.append (t if s > 0 else t[::-1])
	sk = BVHTree.FromPolygons (vs, outer)
	near = lambda *c: (lambda p: any (math.dist ((abs (p.x), p.y, p.z), q) < r for q, r in c))
	what = {'GearMainL': near (((3.0, -.70, -.2), .25)), 'GearMainR': near (((3.0, -.70, -.2), .25)), 'MechNose': near (((.32, -1.26, 7.22), .2)), 'MechFwd': near (((.32, -1.31, 6.63), .15)),
	        'CabinSeats': near (((.52, 1.02, 6.74), .16)), 'Structure': lambda p: True, 'MechBay': lambda p: abs (p.x) > 1.2 and p.y > 1.22 and -2.2 < p.z < 3.0}
	n = {}
	for o in col.all_objects:
		f = what.get (o.name) or ((lambda p: True) if o.name.startswith (('HoverDoorAft', 'GearDoorNose', 'BayDoor')) and o.name.endswith ('_mech') else None)
		if not f: continue
		mw = o.matrix_world; mi = mw.inverted (); far = 0
		for v in o.data.vertices:
			p = L.B (mw @ v.co)
			if not f (p): continue
			q, nn, _, d = sk.find_nearest (p, reach)
			if q is None: continue
			h = (p - q).dot (nn)
			if h <= -margin or h < .6 * d and d > margin: continue          # (inside, or beside an edge)
			far = max (far, h); v.co = mi @ B (q - nn * margin); n[o.name] = n.get (o.name, 0) + 1
		o.data.update ()
		if o.name in n: n[o.name] = (n[o.name], round (far, 3))
	return n
