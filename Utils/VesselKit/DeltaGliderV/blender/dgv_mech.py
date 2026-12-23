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
	m.diffuse_color = (0.62, 0.64, 0.66, 1)
	m["orb_mat_name"] = name
	m["orb_mat_diffuse"] = [0.62, 0.64, 0.66, 1.0]; m["orb_mat_ambient"] = [0.62, 0.64, 0.66, 1.0]
	m["orb_mat_specular"] = [0.9, 0.9, 0.9, 1.0]; m["orb_mat_power"] = 80.0
	m["orb_mat_emissive"] = [0.0, 0.0, 0.0, 1.0]
	return m

def console_material ():
	m = lamp_material ('console')
	m["orb_mat_diffuse"] = [1.0, 1.0, 1.0, 1.0]; m["orb_mat_ambient"] = [1.0, 1.0, 1.0, 1.0]
	m["orb_tex"] = 'DeltaGliderV/dgvb_console.dds'
	return m

def round_lamp (h, l, p, d, r, depth, fin='dark', bezel='alu', n=20):
	"""a round lamp: its housing in kit h, its lens (a shallow dome behind a bezel) in kit l"""
	p = Vector (p); d = Vector (d).normalized ()
	h.turn (p, d, [(0, -depth), (r * 0.45, -depth), (r * 0.72, -depth * 0.8), (r * 1.12, -depth * 0.25), (r * 1.18, -0.004), (r * 1.18, 0.004, fin), (r * 1.10, 0.008), (r * 0.98, 0.006), (r * 0.93, -0.006, bezel)], n, fin)
	l.turn (p, d, [(r * 0.96, -0.005), (r * 0.80, 0.001), (r * 0.5, 0.005), (0, 0.007)], n)
	for f in l.bm.faces: f.normal_update ()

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

# ================================================================ the landing gear

def wheel (k, t, c, r, w, out, brake):
	"""a wheel: the tyre in kit t; rim, spokes, brake stack in kit k. out: +1 if its outer face looks to +x"""
	c = Vector (c); X = Vector ((out, 0, 0))
	g = 0.009; h = w / 2
	half = [(0.62, .86), (0.80, 1.0), (0.90, .95), (0.965, .78), (0.992, .60)]
	prof = [(r * a, h * b) for a, b in half]          # (then the tread's three grooves)
	prof += [(r - g, h * .54), (r - g, h * .38), (r, h * .35), (r, h * .11), (r - g, h * .08)]
	t.turn (c, (1, 0, 0), prof + [(a, -b) for a, b in prof[::-1]], 36, 'rubber', exact=True)
	# the rim: outer flange, the well of the barrel, inner flange (a hoop, open inside)
	a = [(0.655, .90), (0.60, .92), (0.565, .55), (0.55, -.55), (0.60, -.90), (0.655, -.90)]
	k.turn (c, X, [(r * p, h * q) for p, q in a], 34, 'white', exact=True)
	# the spoked disc and the hub
	k.turn (c, X, [(0, h * .98, 'steel'), (r * .10, h * .98, 'steel'), (r * .115, h * .92, 'steel'), (r * .115, h * .66), (r * .17, h * .62), (r * .29, h * .50), (r * .29, h * .30)], 24, 'white')
	u, v = Vector ((0, 1, 0)), Vector ((0, 0, 1))
	for i in range (8):
		a = 2 * math.pi * i / 8; d = u * math.cos (a) + v * math.sin (a); s = X.cross (d)
		k.plate ([(r * .27, -r * .055), (r * .56, -r * .095), (r * .56, r * .095), (r * .27, r * .055)], c + X * h * .40, d, s, h * .22, 'white', ch=0)
	k.bolts (c + X * h * .53, X, r * .225, 6, 0.0085, 0.008, 'steel', a0=math.pi / 9)
	k.cyl (c + X * h * .5 + u * r * .47 + v * r * .16, c + X * h * .95 + u * r * .50 + v * r * .17, 0.004, 6, 'brass')          # (the valve)
	if brake:
		# the stack: carbon discs with steel wear bands between them, glimpsed through the spokes
		pr = []
		for i in range (2):
			x = h * (.24 - .32 * i)
			pr += [(r * .47, x, 'carbon'), (r * .47, x - h * .17, 'hot'), (r * .42, x - h * .17, 'carbon')]
		k.turn (c, X, [(r * .2, h * .24)] + pr, 24, 'carbon')
		k.band (c, X, r * .22, r * .50, -h * .98, -h * .66, 28, 'steel')
		for i in range (5):
			a = 2 * math.pi * (i + 0.5) / 5; q = c + (u * math.cos (a) + v * math.sin (a)) * r * .37
			k.turn (q, -X, [(0.026, h * .9), (0.024, h * 1.10), (0, h * 1.10)], 12, 'alu')
	else: k.turn (c, X, [(r * .56, -h * .10), (r * .3, -h * .16), (r * .12, -h * .3)], 32, 'white')

def torque_links (k, up, lo, knee, x0, x1, fin='white'):
	"""scissor links: two A-shaped forgings from the lugs `up` (on the cylinder) and `lo` (on the axle's collar), each
	x0 wide there, to the knee, x1 wide"""
	X = Vector ((1, 0, 0))
	for a in (up, lo):
		a = Vector (a); d = Vector (knee) - a; ln = d.length
		k.plate ([(-x0, 0.0), (-x0, 0.018), (-x1, ln - 0.012), (-x1, ln + 0.008), (x1, ln + 0.008), (x1, ln - 0.012), (x0, 0.018), (x0, 0.0)], a, X, d, 0.017, fin,
		         holes=[[(-x0 * .55, 0.035), (-x1 * .45, ln * .72), (x1 * .45, ln * .72), (x0 * .55, 0.035)]], ch=0.003)
		for s in (1, -1): k.strip ([a + X * s * x0 * .88 + d * .06, a + X * s * x1 * .85 + d * .92], X.cross (d) * (1 if (Vector (knee) - Vector (up)).z * X.cross (d).z > 0 else -1), 0.008, 0.017, fin)
		k.cyl (a - X * (x0 + 0.014), a + X * (x0 + 0.014), 0.013, 12, 'steel')
	q = Vector (knee)
	k.cyl (q - X * (x1 + 0.016), q + X * (x1 + 0.016), 0.015, 12, 'steel')
	for s in (1, -1): k.cyl (q + X * s * (x1 + 0.013), q + X * s * (x1 + 0.024), 0.021, 6, 'steel')

def link_maker (w, t, fin='white', zs=0.0, spring=False):
	"""a brace link: an I-section arm with forked ends, thickness w along the pin"""
	def make (k, a, b, ax):
		o = ax * zs; a = a + o; b = b + o; d = (b - a); ln = d.length; d.normalize (); s = ax.cross (d)
		k.eye (a, ax, t * .78, w * 1.7, fin); k.eye (b, ax, t * .78, w * 1.7, fin)
		k.cyl (a - ax * w * 1.4, a + ax * w * 1.4, t * .34, 10, 'steel'); k.cyl (b - ax * w * 1.4, b + ax * w * 1.4, t * .34, 10, 'steel')
		k.box ((a + b) / 2, (ln - t * .9, t * .72, w * .5), fin, u=d, v=s, ch=0.002)
		for q in (1, -1): k.box ((a + b) / 2 + s * (q * t * .40), (ln - t * 1.2, t * .2, w), fin, u=d, v=s, ch=0.002)
		if spring:
			for i in range (4): k.hoop (a + d * (ln * .30 + i * 0.028) + s * t * .95, d, 0.010, 0.0035, 6, 4, 'steel')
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
	# --- the main fitting: cylinder with its forged rings, gland nut, the bright piston
	k.turn (C (0), ax, [(0, d0), (R0 * .6, d0), (R0 * .95, d0 + .012), (R0, d0 + .03), (R0, dj - .10), (R1 * 1.16, dj - .04), (R1 * 1.16, dj + .04), (R1, dj + .09), (R1, dg - .22), (R1 * 1.13, dg - .205),
	                    (R1 * 1.13, dg - .13), (R1, dg - .115), (R1, dg - .06), (R1 * 1.18, dg - .05, 'white'), (R1 * 1.18, dg - .005, 'steel'), (R1 * 1.05, dg, 'steel'), (R1 * .85, dg + .012, 'seal'), (Rp, dg + .012, 'seal')], 28, 'white')
	k.turn (C (0), ax, [(Rp, dg - .01), (Rp, dc - .04, 'chrome'), (Rp * 1.12, dc - .035, 'steel'), (R1 * .98, dc - .01, 'white'), (R1 * .98, dc + .05, 'white'), (Rp * 1.18, dc + .08, 'white'), (Rp * 1.18, LN - .055, 'white'), (Rp * 1.3, LN - .035, 'white'),
	                    (Rp * 1.3, LN + .035, 'white'), (Rp * .9, LN + .055, 'white'), (0, LN + .055, 'white')], 24, 'white')
	k.bolts (C (dg - .028) , ax, R1 * 1.16, 0)
	# the axle, through its lug
	k.cyl (A - X * (g['track'] + w * .3), A + X * (g['track'] + w * .3), 0.030, 16, 'steel')
	k.cyl (A - X * .062, A + X * .062, 0.052, 20, 'white')
	# --- the trunnion and its arms
	if main:
		for s in (1, -1):
			b = P + Z * (s * .32)
			k.pipe ([b, b + Vector ((-.058, -.045, 0)), C (.20, 0, s * .20), C (dj, 0, s * .035)], 0.024, 12, 'white', bend=.05)
			k.cyl (P + Z * (s * .285), P + Z * (s * .455), 0.021, 16, 'steel')
			k.cyl (P + Z * (s * .40), P + Z * (s * .43), 0.026, 16, 'white')
		k.pipe ([C (.20, 0, -.20), C (.20, 0, .20)], 0.017, 10, 'white')
	else:
		k.cyl (P - X * .30, P + X * .30, 0.034, 20, 'white')
		for s in (1, -1):
			k.cyl (P + X * (s * .245), P + X * (s * .275), 0.046, 20, 'white'); k.cyl (P + X * (s * .28), P + X * (s * .322), 0.026, 16, 'steel')
			k.pipe ([P + X * (s * .23), C (dj, s * .035)], 0.021, 12, 'white')
	# --- the torque links, opposite the lines
	zl = -F
	up = C (dg - .165, 0, zl * (R1 + .018)); lo = C (dc + .02, 0, zl * (R1 + .012)); knee = C ((dg - .165 + dc + .02) / 2 + .01, 0, zl * .235)
	torque_links (k, up, lo, knee, 0.050, 0.022)
	for q in (up, lo):
		for s in (1, -1): k.box (q + Vector ((s * .030, 0, -zl * .012)), (.013, .034, .044), 'white', ch=.003)
	# --- lines: two hydraulic pipes and a cable down the cylinder, a hose loop past the sliding part, on to the axle
	for i, (x, rr, fin) in enumerate (((-.022, .0055, 'steel'), (0.0, .0055, 'steel'), (.022, .0045, 'orange'))):
		z = F * math.sqrt (max (0.0, R1 * R1 - x * x)) + F * .009
		top = C (dj + .13, x, z)
		k.pipe ([C (dj + .10, x, F * (R1 * .9)), top, C (dg - .27, x, z)], rr, 7, fin)
		k.cyl (C (dg - .275, x, z), C (dg - .245, x, z), .0085, 6, 'blue' if fin == 'steel' else 'dark')
		if i < 2 or not main:          # (hose: slack enough for the strut's stroke)
			k.pipe ([C (dg - .25, x, z), C (dg + .02, x * 1.8, F * .150), C ((dg + dc) / 2 + .08, x * 2.0, F * .150), C (dc - .02, x * 1.6, F * (R1 + .040)), C (dc + .02, x, F * (R1 + .008))], .0072, 8, 'rubber', bend=.12, seg=4)
	for d in (dj + .19, dg - .30): k.box (C (d, 0, F * (R1 + .008)), (.066, .014, .022), 'dark', ch=.003)
	k.box (C (dc + .02, 0, F * (R1 + .004)), (.062, .046, .024), 'alu', ch=.004)
	if main:
		for s in (1, -1):          # (from the manifold round to each brake)
			k.pipe ([C (dc + .04, s * .018, F * (R1 + .004)), C (dc + .12, s * .040, F * .058), Vector ((A.x + s * .050, A.y + .19, A.z + F * .05)), Vector ((A.x + s * .058, A.y + .135, A.z + F * .02))], .005, 7, 'steel')
			k.cyl (Vector ((A.x + s * .046, A.y + .13, A.z + F * .02)), Vector ((A.x + s * .068, A.y + .13, A.z + F * .02)), .011, 8, 'blue')
	# --- the charging valve, a data plate, the tow lug
	k.cyl (C (dg - .09, R1 * .7, F * R1 * .7), C (dg - .09, R1 * 1.05, F * R1 * 1.05), .007, 6, 'brass')
	k.box (C (dj + .20, -R1 - .001, 0), (.004, .07, .038), 'alu', ch=.001)
	for s in (1, -1): k.plate ([(-.016, 0), (-.016, .03), (-.008, .043), (.008, .043), (.016, .03), (.016, 0)], A + Vector ((s * .017, -.045, 0)), Z, -Y, .009, 'steel')
	# --- wheels
	for s in (1, -1): wheel (k, t, A + X * (s * g['track']), r, w, s, main)
	return k, t, C, dict (d0=d0, dj=dj, dg=dg, dc=dc, R1=R1, R0=R0, off=off, F=F)

def landing_gear (col, S, lens, GEAR):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	# ---------------- the nose leg
	g = GEAR['nose']
	k, t, C, q = leg (col, 'GearNose', g, False)
	P = Vector (g['pivot'])
	# the steering: a collar with two push-pull rams
	k.turn (C (.60), -Y, [(q['R1'], 0), (.082, .004), (.086, .010), (.086, .050), (.082, .056), (q['R1'], .060)], 28, 'alu')
	k.bolts (C (.630), Y, .0835, 0)
	for s in (1, -1):
		k.box (C (.63, s * .092, .010), (.030, .036, .030), 'alu', ch=.004)
		a = C (.63, s * .098, .024); b = C (.63, s * .050, .118)
		k.cyl (C (.655, s * .098, .020), C (.60, s * .098, .020), .009, 10, 'steel')
		k.cyl (C (.615, s * .098, .020), C (.50, s * .078, .062), .007, 10, 'chrome'); k.cyl (C (.53, s * .083, .052), C (.36, s * .056, .070), .0165, 14, 'white'); k.cyl (C (.535, s * .084, .050), C (.52, s * .081, .055), .0185, 14, 'steel')
		k.box (C (.35, s * .052, .058), (.022, .036, .034), 'white', ch=.004)
	# the landing lamps: two on a crossbar, the taxi lamp between and above them
	yb = .845; l = lens.kit ('LampLand')
	k.cyl (C (yb, -.150, .092), C (yb, .150, .092), .013, 12, 'white')
	for s in (1, -1): k.box (C (yb, s * .026, .074), (.014, .040, .052), 'white', ch=.003)
	for s in (1, -1):
		d = Vector ((s * .05, -.10, 1.0)); p = C (yb, s * .150, .150)
		round_lamp (k, l, p, d, .056, .062, 'dark', 'chrome', 24)
		k.box (C (yb, s * .150, .098), (.030, .030, .020), 'white', ch=.003)
		lamp ('Landing' + ('R' if s > 0 else 'L'), 'land', p, d, 'LampLand')
		k.pipe ([p + Vector ((0, 0, -.058)), C (yb - .05, s * .12, .085), C (yb - .07, s * .03, .072)], .004, 6, 'rubber')
	p = C (yb - .115, 0, .140); d = Vector ((0, -.22, 1.0))
	round_lamp (k, l, p, d, .040, .045, 'dark', 'chrome', 20)
	k.box (C (yb - .10, 0, .085), (.020, .050, .050), 'white', ch=.003)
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
	kk.cyl (C (.70, -.150), C (.70, .150), .016, 14, 'steel'); kk.cyl (C (.70, -.105), C (.70, .105), .026, 16, 'white')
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
		k.strip ([(-.33, up (z), z), (.33, up (z), z)], -Y, .018, .032 if z > 5.7 else .020, 'primer', lip=.012)
		for s in (1, -1): k.strip ([(s * .33, up (z), z), (s * .33, bot (z) + .09, z)], -X * s, .016, .024, 'primer', lip=.011)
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
	k.box ((.24, -.445, 5.05), (.10, .034, .16), 'yellow', ch=.004)          # (the uplock)
	k.plate ([(-.02, 0), (-.025, .05), (0, .075), (.03, .06), (.02, .045), (.012, .05), (.02, 0)], (.0, -.445, 5.47), Z, -Y, .014, 'steel')
	for s in (1, -1):
		p = Vector ((s * .285, -.452, 6.62 if s > 0 else 5.45)); d = Vector ((-s * .45, -1, 0)); bar_lamp (k, lw, p, d, Z, .20)
		lamp ('NoseWell' + ('R' if s > 0 else 'L'), 'well', p + d.normalized () * .02, d, 'LampWell')

	# ---------------- a main wheel's well (right; mirrored)
	r = S.r
	x0, x1, z0, z1 = GEAR['main']['well']; top = GEAR['main']['top']
	mb = lambda x: float (S.hull.bottom (x, z0 - .02) or -.7)
	for x in (.72, 1.42, 1.66, 2.42, 2.72):
		r.strip ([(x, top, z0), (x, top, z1)], -Y, .016, .018 if x > 1.4 else .012, 'primer', lip=.011)
	for z, n in ((z0, Z), (z1, -Z)):
		for x in (.62, .90, 1.18, 1.46, 1.74, 2.02, 2.30):
			r.strip ([(x, top, z), (x, mb (x) + .075, z)], n, .014, .020, 'primer', lip=.010)
		pts = [(x, mb (x) + .085, z) for x in (.56, .9, 1.2, 1.5, 1.75, 2.0, 2.3, 2.6)]
		r.strip (pts, n, .018, .012, 'alu')
	for y in (-.80, -1.02, -1.20): r.strip ([(x0, y, z0), (x0, y, z1)], X, .014, .018, 'primer', lip=.010)
	r.line ([(x0, -.70, z0 + .02), (x0, -.70, z1 - .02)], .010, X, 'alu', off=.030, every=.3)
	r.line ([(.60, -.70, z1), (1.95, -.70, z1), (2.05, -.645, z1), (2.86, -.625, z1)], .0085, -Z, 'steel', off=.030)
	r.line ([(.60, -.735, z1), (1.95, -.735, z1), (2.07, -.67, z1), (2.80, -.65, z1)], .0085, -Z, 'steel', off=.030)
	r.line ([(.60, -.76, z1), (1.60, -.76, z1)], .006, -Z, 'orange', off=.028, every=.2)
	r.line ([(.60, -.66, z0), (1.60, -.66, z0), (1.70, -.62, z0), (2.60, -.62, z0)], .012, Z, 'alu', off=.032)
	r.line ([(.60, -.69, z0), (1.60, -.69, z0), (1.75, -.65, z0), (2.60, -.65, z0)], .006, Z, 'orange', off=.030, every=.2)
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
	r.box ((1.52, -.985, z0 + .040), (.18, .11, .066), 'alu', ch=.006)
	for i in range (4): r.cyl ((1.46 + .04 * i, -1.040, z0 + .045), (1.46 + .04 * i, -1.080, z0 + .045), .012, 10, 'dark' if i % 2 else 'brass')
	r.box ((1.56, -.90, z1 - .030), (.16, .12, .050), 'grey', ch=.005); r.bolts ((1.56, -.90, z1 - .055), -Z, .055, 4, .004, .003)
	r.box ((x0 + .028, -.92, -.60), (.046, .13, .20), 'grey', u=X, ch=.006)
	r.box ((1.62, -.578, -.60), (.10, .030, .10), 'yellow', ch=.004)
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
		for z in (4.82, 5.2, 5.48, 6.05, 6.35, 6.88, 7.04):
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
	for z in (-1.02, -.80, -.70, -.50, -.40, -.18):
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
	for z in (-1.02, -.84, -.60, -.36, -.18):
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
	for y, rr, fin in ((-.10, .008, 'orange'), (-.13, .010, 'black')):
		for a, b in S.gaps (z0, z1): r.line ([(xh, y, a), (xh, y, b)], rr, -X, fin, off=.016, every=.8)
	# frames: caps and lightening rims; the payload's latches on the sills; the floor's rails
	for i in range (6):
		z = z0 + (z1 - z0) * (i + 0.5) / 6
		r.strip ([(1.0, fl + .005, z), (1.0, min (H.y - .10, 1.17) - .015, z)], -X, .100, .006, 'primer', ch=.002)
		if i in (1, 4):
			r.box ((.965, .92, z), (.060, .075, .105), 'alu', ch=.006); r.cyl ((.945, .985, z - .045), (.945, .985, z + .045), .016, 14, 'steel')
			for q in (1, -1): r.plate ([(-.025, -.03), (-.030, .06), (.0, .09), (.030, .075), (.020, .058), (.0, .062), (-.010, .045), (-.006, -.03)], (.945, .955, z + q * .036), X, Y, .012, 'yellow')
	r.strip ([(.62, fl, z0 + .03), (.62, fl, z1 - .03)], Y, .050, .022, 'alu', lip=.02)
	for i in range (6): r.bolt ((.585, fl + .003, z0 + .3 + i * .84), Y, .006, .005); r.bolt ((.655, fl + .003, z0 + .3 + i * .84), Y, .006, .005)
	for i in range (4): r.turn ((.30, fl, z0 + .7 + i * 1.2), Y, [(.055, 0), (.050, .010), (.022, .010), (.020, .002), (0, .002)], 20, 'alu')
	# the bulkheads: ribs, a utility panel aft, a hatch-like cover ahead
	for z, n in ((z0, Z), (z1, -Z)):
		for x in (.25, .75): r.strip ([(x, fl + .02, z), (x, 1.15, z)], n, .018, .028, 'primer', lip=.014)
		r.strip ([(0.0, .25, z), (1.2, .25, z)], n, .018, .022, 'primer', lip=.014); r.strip ([(0.0, .80, z), (1.2, .80, z)], n, .018, .022, 'primer', lip=.014)
	k.box ((-.49, .52, z0 + .030), (.40, .30, .055), 'grey', ch=.008)
	for i in range (4): k.turn ((-.62 + .087 * i, .57, z0 + .055), Z, [(.028, 0), (.028, .016), (.022, .020), (.020, .006), (0, .006)], 16, 'alu' if i % 2 else 'brass')
	for i in range (3): k.box ((-.60 + .11 * i, .45, z0 + .062), (.07, .05, .012), 'dark', ch=.003)
	k.box ((-.36, .45, z0 + .062), (.05, .05, .014), 'yellow', ch=.003)
	for i in range (3): k.pipe ([(-.60 + .11 * i, .37, z0 + .03), (-.60 + .11 * i, .27, z0 + .045), (-.60 + .11 * i, -.40, z0 + .045), (-.60 + .11 * i, fl + .03, z0 + .09)], .010, 8, ('steel', 'alu', 'black')[i], bend=.05)
	k.box ((.49, .52, z1 - .016), (.42, .46, .026), 'white', ch=.006); [k.bolt ((.49 + x, .52 + y, z1 - .030), -Z, .006, .005) for x in (-.18, 0, .18) for y in (-.20, .20)]
	k.pipe ([(.42, .56, z1 - .03), (.42, .56, z1 - .065), (.56, .56, z1 - .065), (.56, .56, z1 - .03)], .008, 8, 'yellow')
	# lamps: three each side, under the longeron, looking in and down
	for i in (0, 2, 5):
		z = z0 + (z1 - z0) * (i + (1.0 if i < 5 else 0.0)) / 6
		p = Vector ((xh - .030, .62, z)); d = Vector ((-1, -.75, 0)); r.box ((xh - .012, .62, z), (.022, .09, .16), 'alu', ch=.004)
		bar_lamp (r, lb, p + Vector ((-.012, 0, 0)), d, Z, .24, w=.050, depth=.026); S.lamp2 ('Bay%d' % (1 + (0, 2, 5).index (i)), 'bay', p + d * .03, d, 'LampBay')
	# --- the doors: goosenecks, frames, the centre line's latches, the seal
	for seg, a, b in (('_a', zm, z1), ('_b', z0, zm)):
		d = bpy.data.objects['BayDoorR' + seg]; I = Inner (d.name); g = Kit ()
		for z in hz:
			if not a < z < b: continue
			P, N = I.run ((xh - .10, H.y - .5, z), (xh - .50, H.y - .5, z), Y, 3)
			g.gooseneck ((H.x, H.y - .004, z), Z, P, -Y, w=.024, h=.040, eye=.015)
		n = 6
		for i in range (n):
			z = a + (b - a) * (i + .5) / n
			if min (abs (z - q) for q in hz) < .06: z += .10
			P, N = I.run ((xh - .05, H.y - .5, z), (.03, H.y - .5, z), Y, 6); g.strip (P, N, .016, .024, 'primer', lip=.014)
		for x in (.42, .82):
			P, N = I.run ((x, H.y - .5, a + .03), (x, H.y - .5, b - .03), Y, 6); g.strip (P, N, .014, .016, 'primer', lip=.012)
		P, N = I.run ((.012, H.y - .5, a + .01), (.012, H.y - .5, b - .01), Y, 4); g.strip (P, N, .016, .010, 'seal')
		for t in (.2, .5, .8):          # (latches: the hook's housing, a roller, the pushrod between them)
			z = a + (b - a) * t; q, m = I.at ((.075, H.y - .5, z), Y)
			g.box (q + m * .020, (.090, .040, .070), 'alu', ch=.005); g.cyl (q + m * .036 + Vector ((-.050, 0, -.040)), q + m * .036 + Vector ((-.050, 0, .040)), .010, 12, 'yellow')
		P, N = I.run ((.11, H.y - .5, a + (b - a) * .2), (.11, H.y - .5, a + (b - a) * .8), Y, 3); g.pipe ([p + m * .044 for p, m in zip (P, N)], .007, 8, 'steel')
		S.reg (g.object (d.name + '_mech', col, like=d)); S.twin.append (bpy.data.objects[d.name + '_mech'])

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
	for i in range (7):
		z = z0 + .30 + i * (z1 - z0 - .6) / 6
		r.strip ([W (.05, z), W (xe - .03, z)], up, .016, .014, 'primer', lip=.012)
	for x, fin, rr in ((.19, 'copper', .0125), (.24, 'blue', .0125), (.62, 'alu', .009)):
		r.pipe ([W (x, z0 + .06, rr + .001), W (x, z1 - .06, rr + .001)], rr, 10, fin)
		for i in range (4): r.clamp (W (x, z0 + .40 + i * 1.05, rr), ax, up, rr, 'dark')
	sw = [z0 + .20, (z0 + z1) / 2 - .16, (z0 + z1) / 2 + .16, z1 - .20]
	for i, z in enumerate (sw):
		fin = 'copper' if i % 2 else 'blue'; x = .19 if i % 2 else .24; sg = 1 if i in (0, 2) else -1
		H = at (R1, z) - up * .012
		r.turn (H, ax, [(0, -.026), (.0115, -.026), (.0115, -.012), (.0145, -.012), (.0145, .012, 'brass'), (.0115, .012), (.0115, .026), (0, .026)], 14, 'steel')
		e = H - ax * (sg * .038)
		r.pipe ([H - ax * (sg * .020), e, e - up * .070 + X * .010, W (x, z - sg * .038, .013)], .0075, 8, fin, bend=.02)
	for z in (z0 + .55, z0 + 1.15, z0 + 1.55, z1 - 1.55, z1 - 1.15, z1 - .55):          # (hinge knuckles on the spine)
		H = at (R1, z) - up * .010; r.cyl (H - ax * .045, H + ax * .045, .0105, 12, 'alu'); r.box (H - up * .045 + X * -.010, (.018, .070, .070), 'alu', u=X, v=up, ch=.003)
	# --- on the panels: panel 1 swivel arms and manifolds on its under side, panel 2's on its upper (inner) side
	for seg in ('_a', '_b'):
		p1 = bpy.data.objects['Radiator1R' + seg]; p2 = bpy.data.objects['Radiator2R' + seg]
		za, zb = ((z0 + z1) / 2, z1) if seg == '_a' else (z0, (z0 + z1) / 2)
		I1 = Inner (p1.name); I2 = Inner (p2.name)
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
		for fn, kk in ((under1, a), (over2, b)):
			for x in (.10, xe - .10):
				P, N = fn (x, za + .05, x, zb - .05)
				if len (P) > 2: kk.strip (P, N, .022, .0055, 'copper' if x < .5 else 'blue', ch=.002)
			for i in range (6):
				x = .20 + i * (xe - .36) / 5
				P, N = fn (x, za + .07, x, zb - .07)
				if len (P) > 2: kk.strip (P, N, .008, .0035, 'alu', ch=.001)
			for z in (za + .035, zb - .035):
				P, N = fn (.06, z, xe - .08, z)
				if len (P) > 2: kk.strip (P, N, .030, .0050, 'white', ch=.002)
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
		for z in (9.02, 9.42, 9.86, 10.18):
			P2, N2 = [], []
			for i in range (11):
				a = math.pi * (i + .5) / 11; q, n = I.at (Vector ((s * .012, YLE, z)), (s * math.sin (a), math.cos (a), 0))
				if q is not None and q.x * s > .008: P2.append (q); N2.append (-Vector ((s * math.sin (a), math.cos (a), 0)))
			if len (P2) > 3: g.strip (P2, N2, .014, .018 if z < 10 else .012, 'primer', lip=.011)
		for z, up in ((9.10, 1), (9.62, 1), (9.10, -1), (9.62, -1)):
			q, n = I.at (Vector ((s * .035, YLE, z)), (0, up, 0))
			if q is None: continue
			g.box (q - Y * up * .016, (.050, .032, .070), 'steel', ch=.004)
			if s > 0: g.cyl (q - Y * up * .024 + Vector ((-s * .034, 0, -.02)), q - Y * up * .024 + Vector ((s * .0, 0, -.02)), .007, 10, 'yellow')
		q, n = I.at (Vector ((s * .02, YLE, 9.3)), (s, 0, 0))
		g.pipe ([p for p in [I.at (Vector ((s * .02, YLE + .12, z)), (s, 0, 0))[0] - X * s * .012 for z in (8.98, 9.3, 9.6, 9.85)]], .006, 7, 'orange')
		S.reg (g.object ('Nose%s_mech' % side, col, like=pt))

# ================================================================ engines, thrusters, control surfaces

def engines (col, S, ENG, HINGE, SURF, YLE, RCS_INFO, RETRO, FIN_DENSE, FIN):
	X, Y, Z = Vector ((1, 0, 0)), Vector ((0, 1, 0)), Vector ((0, 0, 1))
	r = S.r; e = ENG
	c = Vector ((e['x'], e['y'], 0))
	# --- the bells' manifolds, feeds, hoops and gimbal jacks; the thruster ports' liners, injectors and bolts (dgv_bells.py)
	r.absorb (DB.bells (e), 'pale')
	skin = Inner (*[o.name for o in col.objects if o.type == 'MESH' and not o.get ('dgv_mech') and "dgv_anim" not in o and o.data.materials and o.data.materials[0].name in ('skin', 'tps', 'tps2', 'panel')])
	S.k.absorb (DB.rcs ([(Vector (t['pos']), S.port_n[t['name']]) for t in RCS_INFO], skin.at), 'pale')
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
		k.turn (a, d, [(R * .45, -h), (R * .94, -h, ends), (R, -h + .010, ends), (R, -h * .14), (R * .9, -h * .10, ends), (R * .9, h * .10, ends), (R, h * .14), (R, h - .010),
		                (R * .94, h, ends), (R * .45, h, ends)], 28, fin)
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
		for s in (1, -1): r.cyl ((x - .045, YLE + s * .0585, HINGE - .010), (x + .045, YLE + s * .0585, HINGE - .010), .0085, 10, 'steel')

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

class Shop:
	"""what the builders share: the kits of the fixed parts (k: both sides as built; r: right, mirrored), the lenses,
	the parts to mirror"""
	def __init__ (self, col, reg, sol, hull, W):
		self.col, self.reg, self.W = col, reg, W
		self.sol = sol; self.hull = hull          # (Surf of the uncut body)
		self.k = Kit (); self.r = Kit (); self.lens = Lens ()
		self.rl, self.rb, self.rf = Kit (), Kit (), Kit ()          # right-hand lenses: wells, bay, floods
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
		both (self.r, self.k); both (self.rl, self.lens.kit ('LampWell')); both (self.rb, self.lens.kit ('LampBay')); both (self.rf, self.lens.kit ('LampFlood'))
		for o in self.twin: self.reg (K.mirror (o, col))
		out = self.zones (col)
		for name, kit in self.lens.k.items ():
			o = kit.object (name, col, sharp=50.0, like=self.like.get (name))
			o.data.materials.clear ()
			o.data.materials.append (console_material () if name == 'Console' else lamp_material (LENS[name]))
			if name in ('LampCabin', 'Console'): o["dgv_inside"] = 1
			out.append (o)
		return out

LENS = {'LampLand': 'lamp_land', 'LampDock': 'lamp_dock', 'LampFlood': 'lamp_flood', 'LampBay': 'lamp_bay', 'LampWell': 'lamp_well', 'LampCabin': 'lamp_cabin'}

def build (S, D):
	"""all the machinery (D: dgv_build). Before the fixed parts are merged; the cabin's after (cabin_parts)"""
	col = S.col
	for f, a in ((landing_gear, (S.lens, D.GEAR)), (wells, (D.GEAR, D.HOVER, D.EYE)), (gear_doors, (D.GEAR,)), (hover_doors, (D.HOVER,)), (bay, (D.BAY,)), (radiator, (D.RAD,)),
	             (dock, (D.NOSEP, D.W, D.YLE)), (brake_faces, (D.SURF, D.HINGE, D.YLE)), (engines, (D.ENG, D.HINGE, D.SURF, D.YLE, D.INFO['rcs'], D.INFO['retro'], D.FIN_DENSE, D.FIN)), (hatch, ()), (floods, (S.sol,))):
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
	"""the outer airlock door's opening in the bay's front wall (its frame, dgv_lock.py, covers the cut's edges); the junction box
	that hung there moves aside"""
	n = {}
	for name in ('BayTub', 'MechBay'):
		o = bpy.data.objects[name]; M = o.matrix_world; inv = M.inverted (); bm = bmesh.new (); bm.from_mesh (o.data); P = lambda v: L.B (M @ v.co)
		if name == 'MechBay':
			for v in bm.verts:
				p = P (v)
				if p.z > z and .279 < p.x < .701 and .28 < p.y < .76 and not .22 < p.x < .2735: v.co = inv @ L.B (Vector ((p.x + .50, p.y, p.z)))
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
