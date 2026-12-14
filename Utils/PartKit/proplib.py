# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""What the kit's propulsion builders share (run inside Blender, beside
partlib): the engines' table (thrust, mount, envelope, sheet region), a
bell's contour, and the small construction helpers the large kerosene
engine's builder first wrote for itself (flanges, bellows, beads, lines,
hull shapes).

The small engines share one 2048 family sheet (eng_small), a quarter each:
bake () bakes a part's zones into its own region of it.
"""

import math, os
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd

# The engines of the first kit beside the large kerosene engine. thrust: vacuum [N]; mount: the forward
# node's kind and size [m]; length: the node to the nozzle's exit plane [m]; exit: the bell's exit radius
# (inner wall) [m]; gimbal [deg]; envelope: the largest radius of anything below the mount [m].
ENGINES = {
	'engine_kero_s':  {'family': 'kerosene', 'thrust': 250e3, 'length': 1.45, 'exit': 0.35, 'gimbal': 6.0, 'envelope': 0.45},
	'engine_h2_vac':  {'family': 'hydrogen', 'thrust': 180e3, 'length': 2.00, 'exit': 0.70, 'gimbal': 4.0, 'envelope': 0.95, 'mount': ('stack', 2.0)},
	'engine_h2_land': {'family': 'hydrogen', 'thrust': 60e3, 'length': 1.00, 'exit': 0.38, 'gimbal': 6.0, 'envelope': 0.62, 'mount': ('stack', 1.3),
		'throttle': [0.1, 1.0]},
	'engine_fusion':  {'family': 'fusion', 'thrust': 200e3, 'length': 2.40, 'exit': 0.50, 'gimbal': 2.0, 'envelope': 0.65, 'mount': ('mount', 0.9)},
	# (fixed, no gimbal: an inline thruster steered by the ship's attitude jets; exit: the outer channel's rim)
	'engine_hall':    {'family': 'electric', 'thrust': 1.0, 'length': 0.60, 'exit': 0.31, 'gimbal': 0.0, 'envelope': 0.435, 'mount': ('stack', 0.6),
		'throttle': [0.02, 1.0]},
}
FRAME_KG_PER_KN = 0.12     # a thrust frame's mass (as the large engine's)

def engine_mass (key, frame=True):
	"""(mass [kg], the rule's text): thrust / (the family's thrust to weight x g0), plus the thrust frame"""
	e = ENGINES[key]; fam = kd.FAMILIES[e['family']]
	eng = e['thrust'] / (fam['twr'] * kd.G0)
	fr = FRAME_KG_PER_KN * e['thrust'] / 1000.0 if frame else 0.0
	rule = 'engine: thrust / (%g x g0) = %.0f kg' % (fam['twr'], eng)
	if frame: rule += '; thrust frame: %.2f kg per kN = %.0f kg' % (FRAME_KG_PER_KN, fr)
	return round ((eng + fr) / 5.0) * 5.0, rule

# family sheets: (sheet, size, region (x0, y0, x1, y1) in UV), a few texels inside each quarter
_E = 8.0 / 2048.0
SHEETS = {
	'engine_kero_s':  ('eng_small', 2048, (0.0 + _E, 0.5 + _E, 0.5 - _E, 1.0 - _E)),
	'engine_h2_vac':  ('eng_small', 2048, (0.5 + _E, 0.5 + _E, 1.0 - _E, 1.0 - _E)),
	'engine_h2_land': ('eng_small', 2048, (0.0 + _E, 0.0 + _E, 0.5 - _E, 0.5 - _E)),
	'engine_fusion':  ('eng_small', 2048, (0.5 + _E, 0.0 + _E, 1.0 - _E, 0.5 - _E)),
	'engine_hall':    ('electric', 1024, (0.0 + 2 * _E, 0.0 + 2 * _E, 1.0 - 2 * _E, 1.0 - 2 * _E)),
	'rcs_block':      ('rcs', 1024, (0.0 + 2 * _E, 0.40 + 2 * _E, 1.0 - 2 * _E, 1.0 - 2 * _E)),
	'rcs_jet':        ('rcs', 1024, (0.0 + 2 * _E, 0.0 + 2 * _E, 0.5 - 2 * _E, 0.40 - 2 * _E)),
}

def bake (part, key, **kw):
	"""bake the part's zones into its region of its family sheet. Environment, for quick looks while
	modelling: PROP_NOBAKE (no bake: the zones stay untextured; never for a committed build), PROP_FAST
	(6 samples). kw: pl.bake's (ao_dist, extrusion, ray, margin)"""
	if os.environ.get ('PROP_NOBAKE'): return None
	sheet, size, region = SHEETS[key]
	if os.environ.get ('PROP_FAST'): kw['samples'] = 6
	return pl.bake (part, sheet, size, pl._work, region=region, **kw)


def S (r, g, b):
	"""an sRGB colour as the linear tint a zone wants"""
	f = lambda c: c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
	return (f (r), f (g), f (b))

def P (r, az, z):
	"""a point at radius r, azimuth az [deg, from +x towards +y], height z"""
	a = math.radians (az)
	return (r * math.cos (a), r * math.sin (a), z)

def V (p): return Vector (p)

def unit (p): return Vector (p).normalized ()


class Bell:
	"""a thrust chamber's and bell's contour by s = -z: the injector face at s_inj, a cylindrical chamber to
	s_ch, a cosine convergent to the throat at s_th, a throat arc, then a parabola (leaving the arc at tn,
	reaching the exit at te [deg]) to the exit plane at s_ex. r_in (s) is the inner wall, r_out (s) the outer."""
	def __init__ (self, s_inj, s_ch, s_th, s_ex, r_ch, r_th, r_ex, wall=0.010, ra=None, tn=32.0, te=10.0):
		self.s_inj, self.s_ch, self.s_th, self.s_ex, self.r_ch, self.r_th, self.r_ex, self.wall = s_inj, s_ch, s_th, s_ex, r_ch, r_th, r_ex, wall
		self.ra = ra if ra is not None else 0.38 * r_th
		tn, te = math.radians (tn), math.radians (te)
		self.sn, self.rn = s_th + self.ra * math.sin (tn), r_th + self.ra * (1 - math.cos (tn))
		self.sq = (r_ex - self.rn + math.tan (tn) * self.sn - math.tan (te) * s_ex) / (math.tan (tn) - math.tan (te))
		self.rq = self.rn + math.tan (tn) * (self.sq - self.sn)

	def r_in (self, s):
		if s <= self.s_ch: return self.r_ch
		if s <= self.s_th: return self.r_th + (self.r_ch - self.r_th) * (1 + math.cos (math.pi * (s - self.s_ch) / (self.s_th - self.s_ch))) / 2
		if s <= self.sn: return self.r_th + self.ra * (1 - math.cos (math.asin ((s - self.s_th) / self.ra)))
		a, b, c = self.sn - 2 * self.sq + self.s_ex, 2 * (self.sq - self.sn), self.sn - s
		t = (-b + math.sqrt (max (0.0, b * b - 4 * a * c))) / (2 * a) if abs (a) > 1e-9 else -c / b
		return (1 - t) ** 2 * self.rn + 2 * t * (1 - t) * self.rq + t * t * self.r_ex

	def r_out (self, s): return self.r_in (s) + self.wall

	def stations (self, n_div=12, n_conv=4):
		"""s values from the chamber's end to just above the exit, closer where the wall curves"""
		out = [self.s_ch + (self.s_th - self.s_ch) * k / n_conv for k in range (n_conv + 1)] + [self.sn]
		for k in range (1, n_div + 1):
			f = (k / n_div) ** 1.3
			out.append (self.sn + (self.s_ex - self.sn) * f)
		return out


def orient_out (bm, centre):
	"""an open shell's faces turned to face away from a point inside it (recalc_face_normals is free to
	choose either side of an open shell, and does not choose the same one every run: the same-bytes rule)"""
	import bmesh
	c = Vector (centre)
	bm.normal_update ()
	flip = [f for f in bm.faces if f.normal.dot (f.calc_center_median () - c) < 0]
	if flip: bmesh.ops.reverse_faces (bm, faces=flip)
	bm.normal_update ()
	return bm

def place (bm, p0, p1, side=(0, 0, 1)):
	"""a shape built along +z from the origin laid from p0 towards p1, its local x turned towards side"""
	w = (V (p1) - V (p0)).normalized ()
	u = V (side) - w * V (side).dot (w)
	u = u.normalized () if u.length > 1e-6 else w.orthogonal ().normalized ()
	v = w.cross (u)
	M = Matrix ((u, v, w)).transposed ().to_4x4 ()
	M.translation = V (p0)
	return pl.transform (bm, M)

def flange (p, d, rp, rf, t, n=16, nb=12, br=0.0065, bh=0.006, dens=1.0, both=True):
	"""a bolted flange (pair) about the point p on a pipe along d: (the drawn disc, its bolt heads for the bake)"""
	low = pl.lathe ([(rp, -t / 2), (rf, -t / 2), (rf, t / 2), (rp, t / 2)], n, dens=dens)
	rb = (rp + rf) / 2 + 0.004
	hi = pl.bolts_on_circle (rb, nb, t / 2, r=br, h=bh)
	if both: hi = pl.join (hi, pl.bolts_on_circle (rb, nb, -t / 2, r=br, h=bh, down=True))
	# (the pair's seam: a groove cannot be cut, so a proud gasket line)
	hi = pl.join (hi, pl.lathe ([(rf, -0.002), (rf + 0.0025, -0.002), (rf + 0.0025, 0.002), (rf, 0.002)], n))
	q = V (p) + unit (d)
	return pl.along (low, p, q), pl.along (hi, p, q)

def ring_band (r, z0, z1, n=24, h=0.005):
	"""a strap or weld land about z (bake detail)"""
	e = min (0.004, (z1 - z0) / 3)
	return pl.lathe ([(r - 0.002, z0), (r + h, z0 + e), (r + h, z1 - e), (r - 0.002, z1)], n)

def torus (R, r, n=48, m=10, z=0.0, dens=1.0):
	"""a torus about z, its outside out (pl.torus comes inside out)"""
	prof = [(R + r * math.cos (2 * math.pi * k / m), z + r * math.sin (2 * math.pi * k / m)) for k in range (m + 1)]
	return pl.lathe (prof, n, dens=dens)

def bead (r, z, n=24, rr=0.004):
	"""a weld bead about z (bake detail)"""
	return torus (r, rr, n=n, m=6, z=z)

def bellows (r, L, conv, amp=0.016, n=16, dens=1.0):
	"""a metal bellows along +z from the origin: end collars and conv convolutions"""
	c = 0.035
	prof = [(r, 0.0), (r + 0.008, 0.004), (r + 0.008, c - 0.004), (r, c)]
	pitch = (L - 2 * c) / conv
	for i in range (conv):
		z = c + pitch * i
		prof += [(r + amp, z + pitch * 0.25), (r + amp, z + pitch * 0.55), (r, z + pitch * 0.8)]
	prof += [(r, L - c), (r + 0.008, L - c + 0.004), (r + 0.008, L - 0.004), (r, L)]
	return pl.lathe (prof, n, dens=dens)

def path_frames (pts):
	"""(point, direction) at the ends of a path"""
	return (V (pts[0]), unit (V (pts[1]) - V (pts[0]))), (V (pts[-1]), unit (V (pts[-1]) - V (pts[-2])))

def clamp_block (p, d, r):
	"""a line's clamp: a cushioned loop about the line at p (the line along d)"""
	loop = pl.lathe ([(r + 0.001, -0.009), (r + 0.007, -0.009), (r + 0.007, 0.009), (r + 0.001, 0.009)], 8, dens=0.6)
	return pl.along (loop, V (p), V (p) + unit (d))

def rounded (points, bend, segs=5):
	"""a path with its corners rounded as pl.tube rounds them (segs = 5), or in fewer segments"""
	pts = [V (p) for p in points]
	out = [pts[0]]
	for k in range (1, len (pts) - 1):
		a, b, c = pts[k - 1], pts[k], pts[k + 1]
		d0, d1 = (a - b).normalized (), (c - b).normalized ()
		ang = d0.angle (d1)
		t = min (bend / math.tan (ang / 2), 0.45 * (a - b).length, 0.45 * (c - b).length) if ang < math.pi - 1e-3 else 0
		if t < 1e-6: out.append (b); continue
		p0, p1 = b + d0 * t, b + d1 * t
		for i in range (segs + 1):
			f = i / segs
			out.append ((1 - f) ** 2 * p0 + 2 * f * (1 - f) * b + f * f * p1)
	out.append (pts[-1])
	return out

def line (points, r, bend=0.05, n=5, dens=0.6, segs=2):
	"""a thin line or hose: pl.tube with each corner rounded in a few segments only"""
	return pl.tube (rounded (points, bend, segs), r, n=n, dens=dens)

def hull_path (part, points, r, n=8):
	"""a bent duct's hull: rings about the path's points"""
	pts = [V (p) for p in points]
	out = []
	for k, p in enumerate (pts):
		w = (pts[min (k + 1, len (pts) - 1)] - pts[max (k - 1, 0)]).normalized ()
		u = w.orthogonal ().normalized (); v = w.cross (u)
		out += [tuple (p + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * r) for i in range (n)]
	part.hull (out)

def hull_rev (part, prof, p0, p1, n=12):
	"""a body of revolution's hull about the axis from p0 towards p1: prof [(r, distance along the axis from p0)]"""
	w = (V (p1) - V (p0)).normalized ()
	u = w.orthogonal ().normalized (); v = w.cross (u)
	part.hull ([tuple (V (p0) + w * t + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * (r / math.cos (math.pi / n))) for r, t in prof for i in range (n)])

def hull_cyl (part, p0, p1, r, n=10):
	"""a (slanted) cylinder's hull"""
	w = (V (p1) - V (p0)).normalized ()
	u = w.orthogonal ().normalized (); v = w.cross (u)
	rr = r / math.cos (math.pi / n)
	part.hull ([tuple (V (p) + (u * math.cos (2 * math.pi * i / n) + v * math.sin (2 * math.pi * i / n)) * rr) for p in (p0, p1) for i in range (n)])

def on_skin (bm, R, azd, z):
	"""a shape built about the origin with +z outwards and +y along the part's axis, set on a round skin of
	radius R at azimuth azd [deg], height z"""
	pl.transform (bm, Matrix (((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))))   # (x, y, z) -> (z, x, y): out along +x
	pl.move (bm, (R, 0, z))
	return pl.rot (bm, 'z', azd)


# ----------------------------------------------------------------------
# fittings on a round skin (as the tank builder makes them; mapped for the shared tiling materials)

def skin_plate (R, zc, azd, w, h, proud=0.012, m=6, bolt_r=0.007):
	"""a bolted cover plate or doubler following a round skin about z, centred at height zc and azimuth azd
	[deg], w along the circumference, h along the axis, standing proud of the skin: (plate, bolt heads)"""
	a0 = math.radians (azd) - w / (2 * R)
	b = pl.new_bm ()
	uvl, chl, _ = pl._layers (b)
	rows = []
	for zz in (zc - h / 2, zc + h / 2):
		rows.append ([b.verts.new (((R + proud) * math.cos (a0 + w / R * i / m), (R + proud) * math.sin (a0 + w / R * i / m), zz)) for i in range (m + 1)])
	for i in range (m):
		f = b.faces.new ([rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]])
		f[chl] = 2
		for loop, (u, v) in zip (f.loops, ((i, 0), (i + 1, 0), (i + 1, 1), (i, 1))): loop[uvl].uv = (0.1 + u * w / m / pl.T, 0.1 + v * h / pl.T)
	# its edge: a rim down to the skin (each face wound by hand: the same bytes every build)
	per = rows[0] + rows[1][::-1]
	low = [b.verts.new ((v.co.x * (R - 0.002) / math.hypot (v.co.x, v.co.y), v.co.y * (R - 0.002) / math.hypot (v.co.x, v.co.y), v.co.z)) for v in per]
	for q in range (len (per)):
		q1 = (q + 1) % len (per)
		f = b.faces.new ([per[q1], per[q], low[q], low[q1]])
		f[chl] = 2
		for loop, (u, v) in zip (f.loops, ((q1, 0), (q, 0), (q, 1), (q1, 1))): loop[uvl].uv = (0.6 + u * 0.01, 0.6 + v * (proud + 0.002) / pl.T)
	b.normal_update ()
	bl = []
	e = min (0.025, w / 6, h / 6)
	for i in range (0, m + 1, 2):
		for zz in (zc - h / 2 + e, zc + h / 2 - e):
			a = a0 + (e + (w - 2 * e) * i / m) / R
			bl.append (pl.along (pl.bolt (bolt_r, 0.005), ((R + proud) * math.cos (a), (R + proud) * math.sin (a), zz), ((R + 1) * math.cos (a), (R + 1) * math.sin (a), zz)))
	return b, pl.uv_box (pl.join (*bl))

def raceway (R, z0, z1, rw, rh, ramp=0.12, strap=0.75):
	"""a cable tunnel along +y on a round skin from z0 to z1 (half width rw, height rh) with ramped ends:
	(tunnel, straps), both mapped by uv_box"""
	a = math.asin (rw / R)
	yb = R * math.cos (a) - 0.004
	race = pl.move (pl.prism ([(-rw, yb), (rw, yb), (rw * 0.8, R + rh), (-rw * 0.8, R + rh)], (z1 - ramp) - (z0 + ramp)), (0, 0, z0 + ramp))
	for za, zb in ((z0, z0 + ramp), (z1, z1 - ramp)):
		tip = [(-rw * 0.8, yb, za), (rw * 0.8, yb, za)]
		end = [(-rw, yb, zb), (rw, yb, zb), (rw * 0.8, R + rh, zb), (-rw * 0.8, R + rh, zb)]
		b = pl.new_bm ()
		vt = [b.verts.new (p) for p in tip]; ve = [b.verts.new (p) for p in end]
		b.faces.new ([vt[0], vt[1], ve[2], ve[3]]); b.faces.new ([vt[0], ve[3], ve[0]]); b.faces.new ([vt[1], ve[1], ve[2]])
		orient_out (b, (0.0, 0.0, (za + zb) / 2))
		race = pl.join (race, b)
	straps = []
	zs = z0 + ramp + 0.3 * strap
	while zs < z1 - ramp - 0.2 * strap:
		straps.append (pl.move (pl.box (2 * rw + 0.05, 0.012, 0.04, (0, R + rh + 0.004, 0)), (0, 0, zs)))
		for sx in (-1, 1): straps.append (pl.move (pl.box (0.012, rh + 0.02, 0.04, (sx * (rw + 0.02), R + rh / 2 - 0.012, 0)), (0, 0, zs)))
		zs += strap
	return pl.uv_box (race), pl.uv_box (pl.join (*straps))

def dome_profile (R, z_rim, depth, n=7):
	"""an elliptical dome from its apex (on the axis) to its rim at z_rim; depth < 0: the apex below the rim"""
	return [(R * math.sin (math.pi / 2 * k / n), z_rim - depth * math.cos (math.pi / 2 * k / n)) for k in range (n + 1)]
