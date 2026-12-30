# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's break parts and the structure inside its skin (run inside Blender; called by dgv_build).

The game's damage model (Config/Damage/README.txt) hangs parts from a core part by joints; a part that
breaks off takes the triangles in its cells (0.4 m: the vessel's size / 25) and gets ONE convex hull.
So the parts here are convex and never nested, their joints lie on cell boundaries (multiples of 0.4 m)
along real structural joints, and what a break exposes is modelled:

- the skin runs across the joints (the client tears it along a noisy surface, up to 0.32 m off the joint);
- so do spars and keels (torn with it);
- frames stand 0.36 m inside each joint, whole, behind the torn skin's edge;
- tanks, the cabin's pressure shell, the bay and the reactors end short of the joints: never cut.

Moving panels are mesh groups under 3 m (0.3 x the vessel's size): the game never cuts those.
All numbers in Orbiter's frame (x right, y up, z forward)."""

import math
import dgv_nosevessel as NV
import bpy, bmesh
from mathutils import Vector, Matrix
import dgv_lib as L
from dgv_lib import B

CELL = 0.4
INSET = 0.36           # frames stand this far inside a joint
# the joints
Z_NOSE, Z_CAB, Z_FWD, Z_AFT, Z_TE, Z_BELL = 8.8, 7.2, 3.6, -2.8, -6.0, -7.2
X_POD0, X_POD1, X_BODY, X_WING, X_FIN = 1.2, 2.8, 3.2, 4.8, 7.6

# name, box (lo, hi) or 'groups', options. The first that fits a cell takes it. Masses [kg] where the
# surface is a bad guide (the game shares the rest of the empty mass out by area: here all of it goes
# to the centre body, the one part without a mass of its own).
BIG = 30.0
def _lr (name, lo, hi, **kw):
	"""a part on the right (as given) and its mirror image on the left"""
	return [('right_' + name, (lo, hi), kw), ('left_' + name, ((-hi[0], lo[1], lo[2]), (-lo[0], hi[1], hi[2])), kw)]

def part_list ():
	p = []
	p += _lr ('nose_petal', (0, -BIG, Z_NOSE), (BIG, BIG, BIG), mass=40, strength=5e4, leaf=True)
	p += [('nose_gear', ((-0.4, -BIG, 6.4), (0.4, -1.6, 7.6)), dict (mass=150, leaf=True))]
	p += _lr ('main_gear', (2.4, -BIG, -1.2), (3.6, -1.6, 0.0), mass=300, strength=1.5e5, leaf=True)
	p += _lr ('elevon', (X_WING, -BIG, -7.2), (X_FIN, BIG, Z_TE), mass=60, strength=6e4, leaf=True)
	p += _lr ('air_brake', (X_POD1, -BIG, -7.2), (X_WING, BIG, Z_TE), mass=50, strength=5e4, leaf=True)
	p += _lr ('engine_bell', (0.8, -BIG, -BIG), (X_POD1 + 0.4, BIG, Z_BELL), mass=110, leaf=True)
	p += _lr ('fin', (X_FIN, -BIG, -BIG), (BIG, BIG, BIG), mass=150, leaf=True)
	p += _lr ('reactor_pod', (X_POD0, -BIG, Z_BELL), (X_POD1, BIG, Z_AFT), mass=1400)
	p += [('right_radiator', 'groups:Radiator1R_a Radiator1R_b Radiator2R_a Radiator2R_b Radiator1R_a_mech Radiator1R_b_mech Radiator2R_a_mech Radiator2R_b_mech', dict (mass=90, leaf=True)),
	      ('left_radiator', 'groups:Radiator1L_a Radiator1L_b Radiator2L_a Radiator2L_b Radiator1L_a_mech Radiator1L_b_mech Radiator2L_a_mech Radiator2L_b_mech', dict (mass=90, leaf=True))]
	p += _lr ('bay_door', (0, 1.2, Z_AFT + CELL), (1.2, BIG, Z_FWD - CELL), mass=110, strength=1e5, leaf=True)
	p += [('nose_section', ((-BIG, -BIG, Z_CAB), (BIG, BIG, Z_NOSE)), dict (mass=450)),
	      ('cockpit', ((-X_BODY, -BIG, Z_FWD), (X_BODY, BIG, Z_CAB)), dict (mass=1300)),
	      ('centre_body', ((-X_BODY, -BIG, Z_AFT), (X_BODY, BIG, Z_FWD)), dict ()),
	      ('aft_body', ((-X_POD0, -BIG, Z_BELL), (X_POD0, BIG, Z_AFT)), dict (mass=800, strength=3.6e5))]
	p += _lr ('inner_wing', (X_POD1, -BIG, Z_TE), (X_WING, BIG, Z_FWD), mass=420)
	p += _lr ('outer_wing', (X_WING, -BIG, Z_TE), (X_FIN, BIG, Z_FWD), mass=300)
	return p

def heat_points ():
	"""the points of the skin whose temperature the game follows (HEATPOINT, Config/Damage/README.txt): name, position,
	the way it faces, radius of curvature [m], what it stands [K], heat capacity [J/(m2 K)], the parts it is on, what covers it.
	The outside is ceramic, carbon at the edges; what is behind it is titanium and aluminium, which does not stand the flow.
	The cabin burnt through is the end of the ship: centre_body, the core part"""
	p = []
	def lr (name, pos, n, r, T, c, on, behind=()):
		for s, side in ((1, 'right_'), (-1, 'left_')):
			p.append ((side + name, (s * pos[0],) + pos[1:], (s * n[0],) + n[1:], r, T, c, [o if o == 'centre_body' else side + o for o in on], [side + o for o in behind]))
	lr ('nose_cap', (0.25, -0.45, 10.6), (0.25, -0.25, 1), 0.4, 2900, 1.2e4, ['nose_petal'])
	p.append (('forward_belly', (0, -1.33, 5.8), (0, -1, 0.08), 2.0, 2100, 1.0e4, ['centre_body', 'cockpit'], []))
	p.append (('mid_belly', (0, -1.32, 0.6), (0, -1, 0), 3.0, 2100, 1.0e4, ['centre_body'], []))
	p.append (('aft_belly', (0, -1.15, -5.0), (0, -1, 0), 3.0, 2100, 1.0e4, ['aft_body'], []))
	p.append (('windscreen', (0, 1.55, 6.3), (0, 0.88, 0.47), 1.5, 1900, 1.6e4, ['centre_body', 'cockpit'], []))
	p.append (('upper_body', (0, 1.92, 0.4), (0, 1, 0), 2.0, 1500, 7.5e3, ['right_bay_door', 'left_bay_door'], []))
	lr ('wing_edge', (5.6, -0.4, -0.7), (0.6, -0.1, 0.8), 0.35, 2900, 1.2e4, ['outer_wing'])
	lr ('wing_belly', (5.6, -0.75, -4.0), (0, -1, 0), 2.0, 2100, 1.0e4, ['outer_wing'])
	lr ('elevon_belly', (6.2, -0.6, -6.6), (0, -1, 0), 1.0, 2100, 1.0e4, ['elevon'])
	lr ('fin_edge', (8.8, 1.2, -5.2), (0.3, 0.3, 0.9), 0.35, 2900, 1.2e4, ['fin'])
	# behind the skin: in the flow only when what covers it is gone, or a door is open (DeltaGliderV::SkinTemps)
	p.append (('docking_port', (0, -0.385, 9.89), (0, 0, 1), 0.5, 1150, 1.8e4, [], ['right_nose_petal', 'left_nose_petal']))
	p.append (('nose_bulkhead', (0, -0.3, 8.7), (0, 0, 1), 0.8, 1000, 1.4e4, ['nose_section'], ['docking_port']))
	p.append (('cabin_bulkhead', (0, 0, 7.0), (0, 0, 1), 1.0, 950, 1.4e4, ['centre_body', 'cockpit'], ['nose_section']))
	p.append (('forward_spar', (0, 0, 3.4), (0, 0, 1), 1.0, 950, 1.4e4, ['centre_body'], ['cockpit']))
	p.append (('gear_wells', (0, -0.6, -0.6), (0, -1, 0.1), 1.0, 1150, 1.6e4, ['centre_body'], ['right_main_gear', 'left_main_gear']))
	p.append (('payload_bay', (0, 0.3, 0.4), (0, 1, 0), 2.0, 1050, 1.2e4, ['centre_body'], ['right_bay_door', 'left_bay_door']))
	lr ('wing_spar', (4.7, -0.3, -1.5), (0.6, -0.1, 0.8), 0.5, 1150, 1.6e4, ['inner_wing'], ['outer_wing'])
	lr ('body_side', (2.8, -0.3, 0.5), (0.6, 0, 0.8), 0.8, 1050, 1.6e4, ['centre_body'], ['inner_wing'])
	return p

# ---------------------------------------------------------------- where nothing may be: the wells

def keepouts (deck):
	"""boxes (lo, hi) the structure stays out of (bay, wheel and engine wells, the docking well, the hatch)
	and a test for the radiator's trays (deck (z): the aft deck's height)"""
	boxes = [((-1.265, -0.64, -2.14), (1.265, 9, 2.94)),
	         ((-0.37, -9, 4.71), (0.37, -0.38, 7.39)),
	         ((0.51, -9, -1.09), (3.19, -0.52, -0.11)), ((-3.19, -9, -1.09), (-0.51, -0.52, -0.11)),
	         ((-0.40, -9, 3.71), (0.40, -0.86, 4.69)),
	         ((0.35, -9, -3.39), (1.15, -0.84, -2.41)), ((-1.15, -9, -3.39), (-0.35, -0.84, -2.41)),
	         ((-0.62, -1.0, 7.74), (0.62, 0.23, 9)),
	         ((-0.46, 1.60, 4.29), (0.46, 9, 5.21)),
	         ((0.5, -1.15, 7.5), (1.2, -0.4, 8.3)), ((-1.2, -1.15, 7.5), (-0.5, -0.4, 8.3))]
	def out (p):
		for lo, hi in boxes:
			if lo[0] <= p[0] <= hi[0] and lo[1] <= p[1] <= hi[1] and lo[2] <= p[2] <= hi[2]: return False
		if abs (p[0]) < 1.10 and -6.8 < p[2] < -2.7 and p[1] > deck (p[2]) - 0.20: return False
		return True
	return out

# ---------------------------------------------------------------- pieces of structure

class Maker:
	def __init__ (self, col, sol, more=()):
		self.col, self.sol = col, sol
		self.more = list (more)          # (right-hand solids besides the body: the engine fairing)
		t = sol.t
		def top (x, z):
			h = t.ray_cast (B ((x, 20.0, z)), Vector ((0, 0, -1)))
			return h[0].z if h[0] is not None else None
		def bottom (x, z):
			h = t.ray_cast (B ((x, -20.0, z)), Vector ((0, 0, 1)))
			return h[0].z if h[0] is not None else None
		self.top, self.bottom = top, bottom
		self.out = keepouts (lambda z: top (0.3, z) or 0.0)
		self.bms = {}
		self.report = []
		self.volumes = []          # (name, m3) of the fitted tanks
		self.fit = {}              # name: (least depth, least width across)

	def bm (self, mat):
		if mat not in self.bms: self.bms[mat] = bmesh.new ()
		return self.bms[mat]

	def depth (self, p):
		"""how far inside the skin an Orbiter point is (> 0 inside)"""
		d = -self.sol.near (B (p))[2]
		for m in self.more: d = max (d, -m.near (B ((abs (p[0]), p[1], p[2])))[2])
		return d

	def slab (self, mat, a0, a1, b1, b0, t, check=True):
		"""a plate: the quad a0 a1 b1 b0 (Orbiter points) with thickness t (both faces and the edges along a and b)"""
		pts = [Vector (p) for p in (a0, a1, b1, b0)]
		if check:
			for p in pts:
				if not self.out (p): return False
		n = (pts[1] - pts[0]).cross (pts[3] - pts[0])
		if n.length < 1e-9: return False
		n = n.normalized () * (t / 2)
		bm = self.bm (mat)
		f = [bm.verts.new (B (p + n)) for p in pts]; k = [bm.verts.new (B (p - n)) for p in pts]
		for vs in ((f[0], f[1], f[2], f[3]), (k[3], k[2], k[1], k[0]), (f[1], f[0], k[0], k[1]), (f[3], f[2], k[2], k[3])):
			bm.faces.new (vs)
		return True

	def ring (self, z, xmax=BIG, w=0.20, t=0.05, inset=0.04, n=96, mat='struct', ymin=-BIG, ymax=BIG):
		"""a ring frame of the body's section at station z (within |x| < xmax, between ymin and ymax)"""
		yc = ((self.top (0, z) or 0) + (self.bottom (0, z) or 0)) / 2
		c = Vector ((0, yc, z))
		pts = []
		for i in range (n):
			a = 2 * math.pi * i / n
			d = Vector ((math.cos (a), math.sin (a), 0))
			h = self.sol.t.ray_cast (B (c), B (d))
			if h[0] is None: pts.append (None); continue
			r = (B (h[0]) - c).length
			# the skin's slope to the ray: the inset is measured square to the skin
			cosa = max (0.3, abs (B (h[1]).dot (d)))
			r -= inset / cosa
			if abs (d.x) * r > xmax: r = xmax / abs (d.x)
			if d.y * r + yc < ymin: r = (ymin - yc) / d.y
			if d.y * r + yc > ymax: r = (ymax - yc) / d.y
			for _ in range (30):          # (where the section is not seen whole from its middle: back under the skin)
				if min (self.depth (c + d * r + Vector ((0, 0, k * (t / 2 + 0.01)))) for k in (-1, 0, 1)) >= inset * 0.8 or r < 0.3: break   # (both faces of the plate: the body tapers)
				r -= 0.02
			pts.append ((c + d * r, c + d * max (0.05, r - w)))
		m = 0
		for i in range (n):
			a, b = pts[i], pts[(i + 1) % n]
			if a is None or b is None: continue
			if self.slab (mat, a[0], b[0], b[1], a[1], t): m += 1
		return m

	def rib (self, x, z0, z1, t=0.03, inset=0.025, step=0.3, mat='struct', hole=None):
		"""a rib: a plate of the wing's section at x from z0 back to z1"""
		n = max (1, int (round ((z0 - z1) / step)))
		rows = []
		for i in range (n + 1):
			z = z0 + (z1 - z0) * i / n
			tp, bt = self.top (x, z), self.bottom (x, z)
			if tp is None or bt is None or tp - bt < 2 * inset + 0.02: rows.append (None); continue
			rows.append ((Vector ((x, tp - inset, z)), Vector ((x, bt + inset, z))))
		for a, b in zip (rows, rows[1:]):
			if a is None or b is None: continue
			self.slab (mat, a[0], b[0], b[1], a[1], t)

	def spar (self, line, x0, x1, t=0.03, inset=0.025, step=0.2, mat='struct'):
		"""a spar web along the wing from x0 to x1 (line (x) -> z), both sides"""
		n = int (round ((x1 - x0) / step))
		for s in (1, -1):
			rows = []
			for i in range (n + 1):
				x = x0 + (x1 - x0) * i / n; z = line (x)
				tp, bt = self.top (s * x, z), self.bottom (s * x, z)
				if tp is None or bt is None or tp - bt < 2 * inset + 0.02: rows.append (None); continue
				rows.append ((Vector ((s * x, tp - inset, z)), Vector ((s * x, bt + inset, z))))
			for a, b in zip (rows, rows[1:]):
				if a is None or b is None: continue
				self.slab (mat, a[0], b[0], b[1], a[1], t)

	def beam (self, path, w=0.07, h=0.12, mat='struct'):
		"""a box beam along a path of Orbiter points (its sides vertical)"""
		pts = [Vector (p) for p in path]
		for p in pts:                 # (kept under the skin: moved towards the body's middle where it is not)
			for _ in range (40):
				if self.depth (p) >= 0.09: break
				p.x -= 0.02 * (1 if p.x > 0 else -1); p.y += 0.006 * (1 if p.y < 0.2 else -1)
		for a, b in zip (pts, pts[1:]):
			d = (b - a).normalized ()
			sx = Vector ((0, 1, 0)).cross (d).normalized () * (w / 2); sy = Vector ((0, h / 2, 0))
			self.slab (mat, a + sy - sx, b + sy - sx, b + sy + sx, a + sy + sx, 0.012)
			self.slab (mat, a - sy + sx, b - sy + sx, b - sy - sx, a - sy - sx, 0.012)
			self.slab (mat, a + sx + sy, b + sx + sy, b + sx - sy, a + sx - sy, 0.012)
			self.slab (mat, a - sx - sy, b - sx - sy, b - sx + sy, a - sx + sy, 0.012)

	def body (self, name, profile, origin, axis=(0, 0, 1), mat='tank', n=28, mirror=True, bands=None):
		"""a body of revolution (a tank, a reactor): checked to lie inside the skin and out of the wells"""
		ob = L.revolve (profile, 'tmp', self.col, mat, origin, n=n, axis=axis)
		worst, bad = 1e9, 0
		for v in ob.data.vertices:
			p = B (v.co)
			worst = min (worst, self.depth (p))
			if not self.out (p): bad += 1
		self.report.append ('%-18s least depth under the skin %.3f m%s' % (name, worst, ', %d points in a well' % bad if bad else ''))
		for s in ((1, -1) if mirror else (1,)):
			bm = self.bm (mat)
			tmp = bmesh.new (); tmp.from_mesh (ob.data)
			if s < 0:
				for v in tmp.verts: v.co.x = -v.co.x
				bmesh.ops.reverse_faces (tmp, faces=tmp.faces)
			me = bpy.data.meshes.new ('tmp'); tmp.to_mesh (me); tmp.free ()
			bm.from_mesh (me); bpy.data.meshes.remove (me)
		bpy.data.objects.remove (ob, do_unlink=True)

	def fitted (self, name, rings, mat='tank', n=24, inset=0.10, expo=4.0, mirror=True, clip=None, axis='z', dome=0.22, ends=(True, True), vol=True):
		"""a body lofted through rings that fits itself to the room there is: each ring (s, a, b, ra, rb) is
		a rounded box at station s along the axis ('z': centre (x a, y b), half width ra, half height rb;
		'x': centre (z a, y b)); every point is drawn towards its ring's centre until it lies `inset` under
		the skin, out of the wells and inside `clip`. The ends are domed. Returns its volume [m3]"""
		def P (s, u, v): return Vector ((u, v, s)) if axis == 'z' else Vector ((s, v, u))
		rr = list (rings)
		# the domes: two smaller rings beyond each end
		for end, k in ((0, 0), (-1, len (rr))):
			if not ends[end]: continue
			s, a, b, ra, rb = rr[0 if end == 0 else -1]
			d = dome * min (ra, rb) * 2 * (1 if (end == 0) == (rr[0][0] > rr[-1][0]) else -1)
			extra = [(s + d * 0.55, a, b, ra * 0.86, rb * 0.86), (s + d, a, b, ra * 0.5, rb * 0.5)]
			rr = (extra[::-1] + rr) if end == 0 else (rr + extra)
		tmp = bmesh.new ()
		loops = []; cents = []
		worst, span = 1e9, {}
		for s, a, b, ra, rb in rr:
			c = P (s, a, b)
			loop = []
			for i in range (n):
				t = 2 * math.pi * (i + 0.5) / n
				cu, cv = math.cos (t), math.sin (t)
				r = 1.0 / ((abs (cu) / ra) ** expo + (abs (cv) / rb) ** expo) ** (1.0 / expo)
				for _ in range (200):
					p = c + (P (s, a + cu * r, b + cv * r) - c)
					if (self.depth (p) >= inset and self.out (p) and (clip is None or clip (p))) or r < 0.04: break
					r -= 0.015
				loop.append (tmp.verts.new (B (p)))
				span.setdefault (s, []).append (r)
			loops.append (loop); cents.append (B (c))
		# the faces between the points too: where the skin is hollow (a fillet) a flat face between two points
		# that fit would stand out of it
		def ok (q):
			p = B (q)
			return self.depth (p) >= inset * 0.6 and self.out (p)
		for _ in range (12):
			pull = set ()
			for k in range (len (loops) - 1):
				for i in range (n):
					q = [(k, i), (k, (i + 1) % n), (k + 1, (i + 1) % n), (k + 1, i)]
					co = [loops[a][b].co for a, b in q]
					mids = [(co[0] + co[1] + co[2] + co[3]) / 4] + [(co[j] + co[(j + 1) % 4]) / 2 for j in range (4)] + [(co[0] + co[2]) / 2, (co[1] + co[3]) / 2]
					if not all (ok (m) for m in mids): pull.update (q)
			if not pull: break
			for a, b in pull:
				vt = loops[a][b]; d = cents[a] - vt.co
				if d.length > 0.06: vt.co += d.normalized () * 0.02
		for k, loop in enumerate (loops):
			for vt in loop: worst = min (worst, self.depth (B (vt.co)))
		# (least depth under the skin; the least clear width through the body's own rings: opposite points)
		clear = min (min ((loops[k][i].co - cents[k]).length + (loops[k][i + n // 2].co - cents[k]).length for i in range (n // 2)) for k in range (len (rr)) if rr[k] in rings)
		self.fit[name] = (round (worst, 3), round (clear, 2))
		for la, lb in zip (loops, loops[1:]):
			for i in range (n): tmp.faces.new ((la[i], la[(i + 1) % n], lb[(i + 1) % n], lb[i]))
		tmp.faces.new (loops[0][::-1]); tmp.faces.new (loops[-1])
		bmesh.ops.recalc_face_normals (tmp, faces=tmp.faces)
		v = abs (tmp.calc_volume ())
		bmesh.ops.triangulate (tmp, faces=[f for f in tmp.faces if len (f.verts) > 4])
		me = bpy.data.meshes.new ('tmp'); tmp.to_mesh (me)
		bm = self.bm (mat)
		bm.from_mesh (me)
		if mirror:
			for vt in tmp.verts: vt.co.x = -vt.co.x
			bmesh.ops.reverse_faces (tmp, faces=tmp.faces)
			tmp.to_mesh (me); bm.from_mesh (me)
		bpy.data.meshes.remove (me); tmp.free ()
		tot = v * (2 if mirror else 1)
		if vol: self.volumes.append ((name, round (tot, 2)))
		return tot

	def finish (self, names):
		out = []
		for mat, bm in self.bms.items ():
			bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
			ob = L.new_object (names.get (mat, mat), bm, self.col, mat, sharp=35.0)
			ob["orb_flag"] = 0x100           # (no collision hull of its own: it is inside the skin)
			ob["dgv_inside"] = 1
			out.append (ob)
		return out

def capsule (r, z0, z1, dome0=0.5, dome1=0.5, k=6, r1=None):
	"""the profile of a tank with elliptical ends from z0 (front) back to z1: [(r, z)] front to back
	(r1: its radius at the back, if it tapers)"""
	r1 = r if r1 is None else r1
	p = [(r * math.sin (math.pi / 2 * i / k), z0 - r * dome0 * (1 - math.cos (math.pi / 2 * i / k))) for i in range (k + 1)]
	q = [(r1 * math.cos (math.pi / 2 * i / k), z1 + r1 * dome1 * (1 - math.sin (math.pi / 2 * i / k))) for i in range (k + 1)]
	p[0] = (0.0, z0); q[-1] = (0.0, z1)
	return p + q

# ---------------------------------------------------------------- the structure

MATS = {'struct': 'Structure', 'tank': 'Tanks', 'reactor': 'Reactors', 'shell': 'CabinShell'}
VOLUMES = {}
CABIN_Z = [6.8, 3.98]  # the pressure shell's front and back bulkheads (set by cabin_shell)
DOCK_Y = -0.385      # the docking collar's axis (dgv_build.NOSEP)

def cabin_shell (mk, section):
	"""the cabin's pressure shell: the cabin's own shape, 0.14 m inside the skin, with a flat floor and
	flat pressure bulkheads fore and aft"""
	zs = [6.80, 6.5, 6.15, 5.8, 5.4, 4.9, 4.5, Z_FWD + INSET + 0.02]
	floor = -0.28
	rows = []
	for z in zs:
		pts = [Vector ((x, y, z)) for x, y, _ in section (z)[:5]]
		c = Vector ((0, 0.45, z))
		row = []
		for p in pts:
			q = Vector ((p.x, max (p.y, floor + 0.3), z))
			for _ in range (60):
				if mk.depth (q) >= 0.13: break
				d = c - q; d.z = 0
				q = q + d.normalized () * 0.02
			row.append (q)
		row.append (Vector ((row[-1].x, floor, z)))
		rows.append (row)
	bm = mk.bm ('shell')
	n = len (rows[0])
	vr = []
	for row in rows:
		right = [bm.verts.new (B (p)) for p in row]
		left = [bm.verts.new (B ((-p.x, p.y, p.z))) for p in row[1:]]
		vr.append (left[::-1] + right)          # (from the left floor corner over the roof to the right one)
	m = len (vr[0])
	for a, b in zip (vr, vr[1:]):
		for k in range (m - 1): bm.faces.new ((a[k], a[k + 1], b[k + 1], b[k]))
		bm.faces.new ((a[m - 1], a[0], b[0], b[m - 1]))          # the floor
	bm.faces.new (vr[0]); bm.faces.new (vr[-1][::-1])
	CABIN_Z[:] = [zs[0], zs[-1]]
	return zs[0], zs[-1]

def build (col, sol, section, W, fin_dense=None, more=()):
	"""the structure inside the skin. Returns the objects (one per material) and a report."""
	mk = Maker (col, sol, more)
	zle = lambda x: 3.6 - (x - 2.75) / 5.25 * 7.5          # the wing's leading edge
	spars = [lambda x: zle (x) - 0.55 - 0.03 * (x - 3.0), lambda x: (zle (x) - 0.5 + Z_TE + 0.45) / 2, lambda x: Z_TE + 0.42]

	# --- frames each side of the body's joints, and the keels and sills that run through them
	mk.ring (Z_NOSE - 0.03 - INSET, w=0.16)                 # (the nose section: behind its front bulkhead)
	mk.ring (Z_CAB + INSET, w=0.16); mk.ring (Z_CAB - INSET, xmax=1.6, ymax=0.84)          # (the second under the windscreen's lower edge)
	mk.ring (Z_FWD + INSET, xmax=1.9); mk.ring (Z_FWD - INSET, xmax=2.0)
	mk.ring (Z_AFT + INSET, xmax=2.5); mk.ring (Z_AFT - INSET, xmax=X_POD0 - 0.06)
	mk.ring (-6.55, xmax=X_POD0 - 0.06, w=0.14)
	for z in (1.6, 0.4, -0.9):                              # (the bay's own frames stand in the bay; these are the body's lower frames between)
		mk.ring (z, xmax=2.5, w=0.16)
	for s in (1, -1):
		keel = []
		for i in range (0, 72):
			z = -6.6 + i * 0.2
			# (between the aft hover wells, then outside the forward one and the nose wheel's)
			x = 0.26 if z < 3.0 else min (0.46, 0.26 + (z - 3.0) * 0.4) if z < 7.4 else 0.46 - (z - 7.4) * 0.12
			keel.append ((s * x, mk.bottom (s * x, z) + 0.12, z))
		mk.beam (keel)
		sill = [(s * 1.36, 1.10, z * 0.2) for z in range (-12, 17)]          # along the bay's sill, through both of the centre body's joints
		sill = [(s * 1.03, mk.top (s * 1.03, -4.0) - 0.42, -4.0), (s * 1.2, 1.0, -3.2)] + sill + [(s * 1.25, 1.12, 3.7), (s * 1.05, 1.05, 4.1)]
		mk.beam (sill, w=0.06, h=0.10)

	# --- the cabin's pressure shell
	z_a, z_b = cabin_shell (mk, section)

	# --- hydrogen tanks: they fill the room there is in each break part and none crosses a joint (each ends
	# 0.5 m short of the body's joints, behind the frames there, and 0.1 m under the skin)
	def run (z0, z1, step=0.3):
		k = max (2, int (round ((z0 - z1) / step)) + 1)
		return [z0 + (z1 - z0) * i / (k - 1) for i in range (k)]
	G = 0.50
	# the centre body: under the bay's floor, and along both sides of the bay (over the main wheel wells)
	zc = run (Z_FWD - G, Z_AFT + G)
	mk.fitted ('belly tank', [(z, 0, -1.00, 1.22, 0.40) for z in zc], mirror=False, n=32, clip=lambda p: abs (p.x) <= 1.22 and p.y <= -0.69)
	mk.fitted ('side tanks', [(z, 1.86 - 0.45 * max (0.0, z - 2.4), 0.10, 0.80, 1.35) for z in zc], n=28, clip=lambda p: p.x >= 1.30 and p.y <= 1.02)
	# the cockpit section: under the cabin's floor, each side of the nose wheel's well
	mk.fitted ('floor tanks', [(z, 0.92, -0.82, 0.62, 0.46) for z in run (Z_CAB - G - 0.1, Z_FWD + G)], clip=lambda p: p.x >= 0.43 and p.y <= -0.38)
	# the aft body, under the radiator's trays and between the pods
	mk.fitted ('aft tank', [(z, 0, -0.30, 1.10, 1.10) for z in run (Z_AFT - G, -6.2)], mirror=False, n=32, clip=lambda p: abs (p.x) <= 1.12)
	# the pods, ahead of the reactors' shields
	mk.fitted ('pod tanks', [(z, 1.95, -0.08, 0.68, 0.80) for z in run (Z_AFT - G, -3.98, 0.25)], clip=lambda p: p.x >= 1.28 and p.x <= 2.72)
	# the wing roots: two tanks in each inner wing, between the spars and the ribs
	for za, zb in ((0, 1), (1, 2)):
		rings = []
		for x in (X_BODY + INSET + 0.08, 3.85, 4.15, X_WING - INSET - 0.08):
			z0 = spars[za] (x) - 0.10; z1 = spars[zb] (x) + 0.10
			rings.append ((x, (z0 + z1) / 2, -0.5, (z0 - z1) / 2, 0.30))
		mk.fitted ('wing tanks %d' % (za + 1), rings, axis='x', n=28, inset=0.05, dome=0.05)
	# (attitude-control propellant, in the nose: not hydrogen)
	mk.fitted ('rcs tanks', [(z, 0.74, -0.04, 0.15, 0.15) for z in (7.62, 7.48, 7.36)], n=14, expo=2.0, inset=0.05, vol=False)
	VOLUMES.clear ()
	VOLUMES.update ({'tanks': mk.volumes, 'hydrogen m3': round (sum (v for _, v in mk.volumes), 2), 'fit': mk.fit})

	# --- the airlock in the nose (dgv_nosevessel): over and ahead of the nose wheel's well, to the docking collar. Part of the
	# pressure shell's group: cut at the nose section's joint with it
	bm = mk.bm ('shell'); rows = []
	for z in [NV.Z0 - NV.WALL] + sorted ({p[0] for p in NV.PROF} | {7.03, 7.15, 7.48, 8.0}): rows.append ([bm.verts.new (B ((x, y, z))) for x, y in NV.section (z, NV.WALL)])
	m = len (rows[0])
	for a, b in zip (rows, rows[1:]):
		for k in range (m): bm.faces.new ((a[k], b[k], b[(k + 1) % m], a[(k + 1) % m]))
	for z, cy, cr, row, f in ((NV.Z0 - NV.WALL, NV.HATCH_Y, NV.HATCH_R, rows[0], 1), (NV.Z1, NV.DOCK_Y, NV.MOUTH, rows[-1], -1)):
		inn = [bm.verts.new (B ((q[0], q[1], z))) for _, q in NV.wall (z, cy, cr, NV.WALL)]
		for k in range (m): bm.faces.new ((row[k], row[(k + 1) % m], inn[(k + 1) % m], inn[k])[::f])

	# --- the reactors: a thick containment vessel in each pod, between its thrust frames
	rz = [(-4.62, 0.0), (-4.66, 0.30), (-4.74, 0.47), (-4.86, 0.53)]
	prof = [(r, z) for z, r in rz]
	for i in range (6):            # (ribbed: the vessel's hoops)
		z = -4.95 - i * 0.24
		prof += [(0.53, z), (0.57, z - 0.01), (0.57, z - 0.07), (0.53, z - 0.08)]
	prof += [(0.53, -6.40), (0.45, -6.52), (0.30, -6.60), (0.22, -6.95), (0.24, -7.02), (0.0, -7.02)]
	mk.body ('reactors', prof, (1.9, -0.05, 0), mat='reactor', n=32)
	# (its shadow shield, ahead; and the thrust frames it hangs in)
	mk.body ('shields', [(0.0, -4.42), (0.46, -4.42), (0.46, -4.54), (0.0, -4.54)], (1.9, -0.05, 0), mat='reactor', n=32)
	for s in (1, -1):
		for z in (-4.70, -6.46):
			for i in range (32):
				a0, a1 = 2 * math.pi * i / 32, 2 * math.pi * (i + 1) / 32
				c = Vector ((s * 1.9, -0.05, z))
				d0 = Vector ((math.cos (a0), math.sin (a0), 0)); d1 = Vector ((math.cos (a1), math.sin (a1), 0))
				mk.slab ('struct', c + d0 * 0.73, c + d1 * 0.73, c + d1 * 0.56, c + d0 * 0.56, 0.05, check=False)

	# --- the wing: three spars (torn at the joints), ribs each side of the joints and between
	for line in spars: mk.spar (line, X_BODY - 0.4, X_FIN + 0.2)
	for x in (X_BODY - INSET, X_BODY + INSET, 4.0, X_WING - INSET, X_WING + INSET, 5.8, 6.5, X_FIN - INSET - 0.2):
		for s in (1, -1):
			z0 = spars[0] (x); z1 = spars[2] (x)
			if x < X_BODY: z0 = min (z0, Z_FWD - 0.5)
			if x < X_POD1 + 0.5: z1 = max (z1, Z_AFT + 0.45)
			mk.rib (s * x, z0, z1)

	# --- the fins: a spar web up each
	if fin_dense:
		for s in (1, -1):
			rows = []
			for stn, n in fin_dense:
				x, y, zl, ch, t, turn = stn
				if x < X_FIN + 0.1: continue
				p = Vector ((x, y, zl - ch * 0.36))
				rows.append ((Vector (((p + n * (t * 0.5 - 0.02)).x * s, (p + n * (t * 0.5 - 0.02)).y, p.z)), Vector (((p - n * (t * 0.5 - 0.02)).x * s, (p - n * (t * 0.5 - 0.02)).y, p.z))))
			for a, b in zip (rows, rows[1:]): mk.slab ('struct', a[0], b[0], b[1], a[1], 0.03, check=False)

	obs = mk.finish (MATS)
	# (how deep everything lies: nothing may show through the skin)
	for ob in obs:
		worst = min ((mk.depth (B (v.co)) for v in ob.data.vertices if abs (v.co.x) < X_FIN), default=0.0)
		bad = sum (1 for v in ob.data.vertices if not mk.out (B (v.co)))
		mk.report.append ('%-18s %6d triangles, least depth %.3f m, %d points in a well' % (ob.name, sum (len (p.vertices) - 2 for p in ob.data.polygons), worst, bad))
	return obs, mk.report

# ---------------------------------------------------------------- the damage configuration and the parts map

def cell_part (p, parts):
	"""the part a point's cell falls to (boxes only)"""
	c = [(math.floor (v / CELL) + 0.5) * CELL for v in p]
	for i, (name, box, kw) in enumerate (parts):
		if isinstance (box, str): continue
		lo, hi = box
		if all (lo[k] <= c[k] <= hi[k] for k in range (3)): return i
	return -1

def damage_cfg (group_index, header):
	"""Config/Damage/<class>.cfg (group_index: mesh group number by object name)"""
	out = list (header)
	for name, box, kw in part_list ():
		if isinstance (box, str):
			names = box.split (':')[1].split ()
			s = 'PART %s GROUPS %s' % (name, ' '.join ('0:%d' % group_index[n] for n in names))
		else:
			lo, hi = box
			s = 'PART %s BOX %s  %s' % (name, ' '.join ('%g' % v for v in lo), ' '.join ('%g' % v for v in hi))
		if 'loadfactor' in kw: s += ' LOADFACTOR %g' % kw['loadfactor']
		if 'strength' in kw: s += ' STRENGTH %g' % kw['strength']
		if 'mass' in kw: s += ' MASS %g' % kw['mass']
		if kw.get ('leaf'): s += ' LEAF'
		out.append (s)
	out.append ('; the skin, and what lies behind it: in the flow only when what it is BEHIND is gone, or a door is open')
	for name, pos, n, r, T, c, on, behind in heat_points ():
		s = 'HEATPOINT %s POS %s  NORMAL %s  RADIUS %g MAXTEMP %g SKIN %g' % (name, ' '.join ('%g' % v for v in pos), ' '.join ('%g' % v for v in n), r, T, c)
		if on: s += ' ON ' + ' '.join (on)
		if behind: s += ' BEHIND ' + ' '.join (behind)
		out.append (s)
	return '\n'.join (out) + '\n'
