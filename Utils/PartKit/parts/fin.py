# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Fin: a fixed rocket fin, surface-mounted, in two sizes.

Built as metal fins are: a swept trapezoid with a real section (round
leading edge, greatest thickness at 30 % chord, sharp trailing edge; 6 % of
the chord thick at the root, 5 % at the tip), skin panels riveted over
ribs and spars (butt seams along the spars, rivet rows along every rib and
spar, real geometry), a separate bare-metal leading-edge strip lapped over
the skin, a dark composite tip cap, and a root fairing: a fillet that
flares into a bolted base plate.

The foot (design 5, 2.3.8). The base plate is kept narrow: it reaches no
more than 16 cm to either side of the fin's plane. A round host falls away
from the mount plane by R - sqrt (R2 - x2): 13 mm at 16 cm on a 2.0 m
tank, 9 mm on a 3.0 m tank. The plate's skirt reaches 3 cm below the mount
plane all round, so on a flat it is buried and on a round tank it still
closes the gap at the plate's edges with more than 1.5 cm to spare; along
the tank (z) the host is straight.

A big skin: shared tiling materials, geometry and decal quads; no baked
sheet. The helpers here (the blade, the root loft, rivets, seams, the
planform's numbers) are shared with the steerable fin (fin_steer.py).
"""

import math
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'fin', 'title': 'Fin', 'category': 'Aero', 'class': 'medium',
	'surface': 'attach',
	'makes': {'airfoil': {'model': 'flatplate'}},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Saturn I at lift-off: eight riveted metal fins on the thrust structure', 'https://images.nasa.gov/details/6401129'),
	('Saturn I (Block II) launch: swept trapezoid fins, bare leading edges', 'https://images.nasa.gov/details/6412621'),
	('A winged launcher\'s fin carried by hand: section, thickness, the root rib', 'https://images.nasa.gov/details/KSC-2011-7764'),
	('Three fins installed on a first stage, seen from aft: thin sections, root fairings', 'https://images.nasa.gov/details/KSC-2011-7871'),
	('A fin before installation: planform, tip, trailing edge', 'https://images.nasa.gov/details/VAFB-20160921-PH_RNB01_0006'),
]

# the two sizes: root and tip chord, span, the leading edge's rearward offset at the tip, thickness at
# root and tip (of the chord), rib count, rivet pitch and radius, the base plate's width beyond the
# section, its thickness above the mount plane, the fillet's height
SIZES = {
	's': dict (title='Small', cr=1.0, ct=0.5, span=0.70, off=0.42, tr=0.060, tt=0.050, ribs=4, spars=(0.30, 0.66), pitch=0.050, rivet=0.0050,
		D=0.055, fh=0.012, hf=0.075, bolt=0.0075, node=0.6),
	'l': dict (title='Large', cr=2.0, ct=0.9, span=1.40, off=0.90, tr=0.060, tt=0.050, ribs=6, spars=(0.24, 0.48, 0.72), pitch=0.075, rivet=0.0065,
		D=0.095, fh=0.016, hf=0.130, bolt=0.0100, node=1.2),
}

def sizes ():
	return [{'id': k, 'title': SIZES[k]['title']} for k in ('s', 'l')]

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
FILLET = pl.shared ('kit_skin', (0.74, 0.76, 0.78), 'fairing_paint')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
LEAD = pl.shared ('kit_metal', (0.80, 0.81, 0.84), 'leading_edge')
RIVET = pl.shared ('kit_metal', (0.70, 0.71, 0.73), 'rivets')
PLATE = pl.shared ('kit_metal', (0.62, 0.63, 0.66), 'base_plate')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

LIFT = 0.0018    # a lapped strip stands this proud of the skin [m]


# ----------------------------------------------------------------------
# shared helpers (also used by fin_steer.py)

def _h (u):
	"""half thickness of the section at chord fraction u from the leading edge, as a fraction of the
	section's thickness (0.5 at 30 % chord; closed at the trailing edge)"""
	u = min (max (u, 0.0), 1.0)
	return max (0.0, 5.0 * (0.2969 * math.sqrt (u) - 0.1260 * u - 0.3516 * u * u + 0.2843 * u ** 3 - 0.1036 * u ** 4))

def _dh (u):
	u = min (max (u, 1e-9), 1.0)
	return 5.0 * (0.14845 / math.sqrt (u) - 0.1260 - 0.7032 * u + 0.8529 * u * u - 0.4144 * u ** 3)

class Blade:
	"""a tapered, swept fin blade standing along +y from y0: the leading edge at z = zle at the root and
	`off` further aft at the tip; chord cr to ct; thickness tr, tt (fractions of the chord)"""
	def __init__ (self, cr, ct, span, off, tr, tt, y0=0.0, zle=None):
		self.cr, self.ct, self.span, self.off, self.tr, self.tt, self.y0 = cr, ct, span, off, tr, tt, y0
		self.zle = cr / 2 if zle is None else zle
		self.y1 = y0 + span

	def at (self, y):
		"""(leading edge z, chord, thickness) at the height y"""
		s = (y - self.y0) / self.span
		return self.zle - s * self.off, self.cr + s * (self.ct - self.cr), self.cr * self.tr + s * (self.ct * self.tt - self.cr * self.tr)

	def normal (self, y, u, side, thick=1.0):
		zl, c, t = self.at (y)
		if u < 1e-7: return pl.Vector ((0.0, 0.0, 1.0))
		return pl.Vector ((side * c, 0.0, t * thick * _dh (u))).normalized ()

	def pt (self, y, u, side, lift=0.0, thick=1.0):
		"""a point of the surface: side +1 (+x) or -1, lifted off it by lift; thick scales the section"""
		zl, c, t = self.at (y)
		p = pl.Vector ((side * t * thick * _h (u), y, zl - u * c))
		if lift: p += self.normal (y, u, side, thick) * lift
		return p

	def ref (self, p):
		"""the nearest point of the blade's middle surface, kept well inside (to tell outside from inside)"""
		y = min (max (p[1], self.y0 + 1e-4), self.y1 - 1e-4)
		zl, c, t = self.at (y)
		return pl.Vector ((0.0, y, min (max (p[2], zl - 0.85 * c), zl - 0.12 * c)))

	def outline (self, y, d, us):
		"""the section at y offset outwards by d: a closed loop of points from the +x side's trailing edge
		forward round the leading edge and back along -x, with a short squared tail behind the trailing edge"""
		zl, c, t = self.at (y)
		pts = [pl.Vector ((0.5 * d, y, zl - c - d))]
		for u in reversed (us): pts.append (self.pt (y, u, 1, d))
		for u in us[1:]: pts.append (self.pt (y, u, -1, d))
		pts.append (pl.Vector ((-0.5 * d, y, zl - c - d)))
		return pts

	def planform (self):
		"""the numbers of the planform (a trapezoid): area, aspect ratio of the single fin, leading-edge
		sweep, mean chord, and the centre of pressure (the quarter point of the mean chord, at the mean
		chord's span station) in the part frame"""
		cr, ct, b = self.cr, self.ct, self.span
		area = (cr + ct) / 2 * b
		lam = ct / cr
		mac = 2.0 / 3.0 * cr * (1 + lam + lam * lam) / (1 + lam)
		ym = b / 3.0 * (1 + 2 * lam) / (1 + lam)
		zl = self.zle - ym / b * self.off
		return {'area': pl.rnd (area, 4), 'aspect': pl.rnd (b * b / area, 3), 'sweepDeg': pl.rnd (math.degrees (math.atan2 (self.off, b)), 2),
			'chord': pl.rnd (mac, 4), 'cp': [0.0, pl.rnd (self.y0 + ym, 4), pl.rnd (zl - 0.25 * mac, 4)]}

def orient (bm, ref):
	"""an open shell's faces turned to face away from ref (centre) -> the nearest inside point (wound by
	rule, not by recalc_face_normals: the same bytes every build)"""
	import bmesh
	bm.normal_update ()
	flip = [f for f in bm.faces if f.normal.dot (f.calc_center_median () - ref (f.calc_center_median ())) < 0]
	if flip: bmesh.ops.reverse_faces (bm, faces=flip)
	bm.normal_update ()
	return bm

def grid (rows, closed=False, bm=None):
	"""quads between consecutive rows of points (closed: each row is a loop)"""
	bm = bm or pl.new_bm ()
	vr = [[bm.verts.new (p) for p in r] for r in rows]
	n = len (rows[0])
	for i in range (len (vr) - 1):
		for j in range (n if closed else n - 1):
			k = (j + 1) % n
			bm.faces.new ([vr[i][j], vr[i][k], vr[i + 1][k], vr[i + 1][j]])
	return bm

def seg_ref (y, z0, z1):
	"""ref () for a shell about the segment (0, y, z0..z1)"""
	return lambda p: pl.Vector ((0.0, y, min (max (p[2], z0), z1)))

def studs (bm, items, r, h, n=6):
	"""fastener heads: items [(point, normal)], each a low round head of radius r and height h standing on
	the surface (a frustum with a domed top: 18 triangles)"""
	for P, nv in items:
		P, nv = pl.Vector (P), pl.Vector (nv).normalized ()
		a = nv.orthogonal ().normalized ()
		b = nv.cross (a)
		lo = [bm.verts.new (P + (a * math.cos (2 * math.pi * i / n) + b * math.sin (2 * math.pi * i / n)) * r - nv * 0.0005) for i in range (n)]
		hi = [bm.verts.new (P + (a * math.cos (2 * math.pi * i / n) + b * math.sin (2 * math.pi * i / n)) * r * 0.62 + nv * h) for i in range (n)]
		top = bm.verts.new (P + nv * h * 1.2)
		for i in range (n):
			j = (i + 1) % n
			bm.faces.new ([lo[i], lo[j], hi[j], hi[i]])
			bm.faces.new ([hi[i], hi[j], top])
	return bm

def seam (name, pts, nrms, width, lift=0.0022):
	"""a thin line of a plain decal colour along a path on a surface (points and the surface's normals)"""
	bot, top = [], []
	for k, (p, nv) in enumerate (zip (pts, nrms)):
		t = (pts[min (k + 1, len (pts) - 1)] - pts[max (k - 1, 0)]).normalized ()
		d = t.cross (nv).normalized () * (width / 2)
		bot.append (p - d); top.append (p + d)
	return pl.decal_patch (name, bot, top, 1.0, lift)

def frange (a, b, pitch):
	"""evenly spaced values from a to b, about pitch apart, ends included"""
	n = max (1, int (round (abs (b - a) / pitch)))
	return [a + (b - a) * i / n for i in range (n + 1)]

US_LE = [0.0, 0.004, 0.014, 0.032, 0.060, 0.100]                   # the leading-edge strip's stations
US_SKIN = [0.100, 0.16, 0.24, 0.32, 0.42, 0.54, 0.66, 0.78, 0.90, 1.0]
US_ALL = US_LE + US_SKIN[1:]

def blade_pieces (part, bl, g, label='', root_rib=False, skin_from=None, cap_h=None):
	"""the blade's drawn pieces: skins, leading-edge strip, tip cap, rivet rows, seams. label: a prefix
	for the groups' labels (the steerable fin's moving groups); returns the labels used"""
	L = lambda s: label + s
	ya = bl.y0 if skin_from is None else skin_from
	ys = [ya + (bl.y1 - ya) * i / 4 for i in range (5)]
	# the two skins, from the strip's edge to the trailing edge
	skin = pl.new_bm ()
	for side in (1, -1):
		grid ([[bl.pt (y, u, side) for u in US_SKIN] for y in ys], bm=skin)
	orient (skin, bl.ref)
	part.add (pl.uv_box (skin), WHITE, L ('skin'), smooth=40)
	# the leading-edge strip, lapped over the skins (a step at its edges)
	def le_row (y):
		row = [bl.pt (y, US_LE[-1], -1, -0.0006)]
		row += [bl.pt (y, u, -1, LIFT) for u in reversed (US_LE[1:])]
		row += [bl.pt (y, u, 1, LIFT) for u in US_LE]
		row.append (bl.pt (y, US_LE[-1], 1, -0.0006))
		return row
	strip = grid ([le_row (y) for y in ys])
	orient (strip, bl.ref)
	part.add (pl.uv_box (strip), LEAD, L ('leading_edge'), smooth=40)
	# the tip cap: a band lapped over the skins' ends, rounded over to a ridge
	zl, c, t = bl.at (bl.y1)
	band = 0.035 * (bl.cr / 1.0) ** 0.5
	ch = cap_h if cap_h is not None else 0.55 * t
	def cap_row (y, lift, thick):
		row = [bl.pt (y, u, -1, lift, thick) for u in reversed (US_ALL[1:])]
		row += [bl.pt (y, u, 1, lift, thick) for u in US_ALL]
		return row
	y1 = bl.y1
	rows = [cap_row (y1 - band, -0.0006, 1.0), cap_row (y1 - band, LIFT + 0.0006, 1.0), cap_row (y1, LIFT + 0.0006, 1.0),
		cap_row (y1 + 0.55 * ch, LIFT, 0.72), cap_row (y1 + 0.9 * ch, 0.0008, 0.36)]
	cap = grid (rows)
	# (the ridge: the last row's two sides joined across)
	import bmesh
	last = rows[-1]
	nn = len (last)
	vs = [cap.verts.new (p) for p in last]
	for j in range (nn // 2):
		a, b_, c_, d_ = vs[j], vs[j + 1], vs[nn - 2 - j], vs[nn - 1 - j]
		if j + 1 == nn - 2 - j: cap.faces.new ([a, b_, d_])
		else: cap.faces.new ([a, b_, c_, d_])
	bmesh.ops.remove_doubles (cap, verts=cap.verts[:], dist=1e-7)
	orient (cap, lambda p: pl.Vector ((0.0, min (p[1], y1 - 0.2 * band), min (max (p[2], zl - 0.85 * c), zl - 0.12 * c))))
	part.add (pl.uv_box (cap), DARK, L ('tip_cap'), smooth=50)
	if root_rib:
		# the root rib: the section closed at the blade's root (seen in the gap over the fairing)
		rb = pl.new_bm ()
		loop = [bl.pt (bl.y0, u, 1) for u in reversed (US_ALL)] + [bl.pt (bl.y0, u, -1) for u in US_ALL[1:-1]]
		rb.faces.new ([rb.verts.new (p) for p in loop])
		rb.normal_update ()
		if rb.faces[:][0].normal[1] > 0: bmesh.ops.reverse_faces (rb, faces=rb.faces[:])
		part.add (pl.uv_box (rb), PLATE, L ('root_rib'), smooth=None)

	# rivet rows: along every rib (chordwise), both sides of every spar seam (spanwise), along the strip's
	# edge and the trailing edge; seams along the spars
	r, pitch = g['rivet'], g['pitch']
	items = []
	yr0 = ya + (0.0 if root_rib else g['fh'] + g['hf'] + 0.03)
	ribs = [yr0 + (bl.y1 - band - 0.02 - yr0) * i / (g['ribs'] - 1) for i in range (g['ribs'])]
	if root_rib: ribs[0] = bl.y0 + 0.022
	spars = list (g['spars'])
	for side in (1, -1):
		for y in ribs:
			zl_, c_, t_ = bl.at (y)
			for u in frange (0.135, 0.955, pitch / c_):
				if any (abs (u - s) * c_ < 0.030 for s in spars): continue
				items.append ((bl.pt (y, u, side), bl.normal (y, u, side)))
		for s in spars:
			for du in (-1, 1):
				for y in frange (ribs[0], ribs[-1], pitch)[0:]:
					zl_, c_, t_ = bl.at (y)
					u = s + du * 0.016 / c_
					items.append ((bl.pt (y, u, side), bl.normal (y, u, side)))
		for y in frange (ribs[0], bl.y1 - band - 0.02, pitch):
			zl_, c_, t_ = bl.at (y)
			u = US_LE[-1] - 0.016 / c_
			items.append ((bl.pt (y, u, side, LIFT), bl.normal (y, u, side)))
			items.append ((bl.pt (y, 0.975, side), bl.normal (y, 0.975, side)))
		for u in frange (0.14, 0.95, pitch / c):
			items.append ((bl.pt (bl.y1 - band / 2, u, side, LIFT + 0.0006), bl.normal (bl.y1, u, side)))
	part.add (pl.uv_box (studs (pl.new_bm (), items, r, r * 0.45)), RIVET, L ('rivets'), smooth=60, lod=False)
	for side in (1, -1):
		for s in spars:
			yy = frange (ya + (0.004 if root_rib else g['fh'] + g['hf'] * 0.6), bl.y1 - band, 0.12)
			part.add (seam ('grey', [bl.pt (y, s, side) for y in yy], [bl.normal (y, s, side) for y in yy], 0.0045 if r < 0.006 else 0.006), pl.DECAL, L ('seams'))
	return [L (s) for s in ('skin', 'leading_edge', 'tip_cap', 'rivets', 'seams')] + ([L ('root_rib')] if root_rib else [])

def base_loft (part, bl, g, rows, mats, labels, ybolt=None):
	"""a root fairing lofted about the blade's section: rows [(y, offset)], drawn in runs of rows
	mats [(first row, last row, material)]; bolts on the flange face"""
	us = [0.0, 0.004, 0.014, 0.032, 0.06, 0.10, 0.18, 0.30, 0.44, 0.58, 0.72, 0.86, 1.0]
	zl, c, t = bl.at (0.0)
	ref = seg_ref (-0.012, zl - 0.9 * c, zl - 0.1 * c)
	for (a, b, m), lab in zip (mats, labels):
		sh = grid ([bl.outline (y, d, us) for y, d in rows[a:b + 1]], closed=True)
		orient (sh, ref)
		part.add (pl.uv_box (sh), m, lab, smooth=40)

def flange_bolts (bl, y, d, pitch, us_n=60):
	"""points along the section's outline at y, offset d, about pitch apart (for the base plate's bolts)"""
	us = [i / us_n for i in range (us_n + 1)]
	loop = bl.outline (y, d, us)
	loop.append (loop[0])
	L = [0.0]
	for k in range (1, len (loop)): L.append (L[-1] + (loop[k] - loop[k - 1]).length)
	n = max (6, int (round (L[-1] / pitch)))
	out = []
	for i in range (n):
		s = L[-1] * (i + 0.5) / n
		k = max (j for j in range (len (L) - 1) if L[j] <= s)
		f = (s - L[k]) / max (L[k + 1] - L[k], 1e-9)
		out.append (loop[k] + (loop[k + 1] - loop[k]) * f)
	return out

def blade_hull (part, bl, ytop):
	pts = []
	for y in (bl.y0, ytop):
		yy = min (y, bl.y1)
		for u in (-0.008, 0.10, 0.30, 0.62, 1.008):
			for side in ((1, -1) if 0 < u < 1 else (1,)):
				p = bl.pt (yy, u, side, 0.006)
				pts.append ((p[0], y, p[2]))
	return part.hull (pts)

def numbers (bl, g, extra_mass, rule):
	"""mass and its rule, cg, drag and the airfoil block of a blade"""
	pf = bl.planform ()
	zl, c, t = bl.at ((bl.y0 + bl.y1) / 2)
	mass = round (pf['area'] * 24.0 + extra_mass, 1)
	return pf, {
		'mass': mass, 'massRule': 'planform area %.3f m2 x 24 kg/m2 (skins, ribs and spars) + %s' % (pf['area'], rule),
		'inertia': 'auto',
		'drag': {'cw': 0.3, 'area': pl.rnd (t * bl.span, 4)},
		'structure': {'loadFactor': 6},
		'airfoil': pf,
	}


# ----------------------------------------------------------------------

def build (part, sz, look):
	g = SIZES[sz['id']]
	bl = Blade (g['cr'], g['ct'], g['span'], g['off'], g['tr'], g['tt'])
	D, fh, hf = g['D'], g['fh'], g['hf']
	blade_pieces (part, bl, g, skin_from=fh)

	# the root fairing: skirt (3 cm below the mount plane), base plate with its bolt row, fillet up to the skin
	rows = [(-0.030, D), (fh, D), (fh, D * 0.50), (fh + 0.10 * hf, D * 0.30), (fh + 0.30 * hf, D * 0.16), (fh + 0.62 * hf, D * 0.07),
		(fh + hf, 0.0035), (fh + hf, -0.002)]
	base_loft (part, bl, g, rows, [(0, 2, PLATE), (2, 7, FILLET)], ['base_plate', 'fairing'])
	bolts = flange_bolts (bl, fh, D * 0.76, 0.085 if D < 0.07 else 0.12)
	bb = pl.new_bm ()
	studs (bb, [(p - pl.Vector ((0, 0.0005, 0)), (0, 1, 0)) for p in bolts], g['bolt'] * 1.55, 0.0025, n=10)
	studs (bb, [(p + pl.Vector ((0, 0.002, 0)), (0, 1, 0)) for p in bolts], g['bolt'], g['bolt'] * 0.75, n=6)
	part.add (pl.uv_box (bb), METAL, 'bolts', smooth=30, lod=False)
	# rivets where the fillet's upper edge laps the skin
	items = []
	for side in (1, -1):
		zl, c, t = bl.at (fh + hf)
		for u in frange (0.06, 0.96, g['pitch'] / c):
			y = fh + hf * 0.80
			items.append ((bl.pt (y, u, side, D * 0.035), bl.normal (y, u, side)))
	part.add (pl.uv_box (studs (pl.new_bm (), items, g['rivet'], g['rivet'] * 0.45)), RIVET, 'rivets', smooth=60, lod=False)

	# an inspection cover on each side over the rear spar's root fitting, and a stencil
	zl, c, t = bl.at (fh + hf)
	for side in (1, -1):
		u0, u1 = g['spars'][-1] + 0.05, g['spars'][-1] + 0.05 + 0.13 / c * (2 if c > 1.5 else 1)
		ya, yb = fh + hf + 0.05, fh + hf + 0.05 + (0.09 if c < 1.5 else 0.16)
		us = frange (u0, u1, 0.03)
		cov = pl.new_bm ()
		grid ([[bl.pt (y, u, side, 0.0016) for u in us] for y in (ya, yb)], bm=cov)
		per = [bl.pt (ya, u, side, 0.0016) for u in us] + [bl.pt (yb, u, side, 0.0016) for u in reversed (us)]
		low = [bl.pt (ya, u, side, -0.0005) for u in us] + [bl.pt (yb, u, side, -0.0005) for u in reversed (us)]
		vp = [cov.verts.new (p) for p in per]; vl = [cov.verts.new (p) for p in low]
		for q in range (len (per)):
			q1 = (q + 1) % len (per)
			cov.faces.new ([vp[q], vp[q1], vl[q1], vl[q]])
		import bmesh
		bmesh.ops.remove_doubles (cov, verts=cov.verts[:], dist=1e-7)
		ym = (ya + yb) / 2
		um = (u0 + u1) / 2
		centre = bl.pt (ym, um, side, -0.02)
		orient (cov, lambda p, cc=centre: cc)
		part.add (pl.uv_box (cov), LEAD, 'covers', smooth=30)
		ci = []
		for u in (u0 + 0.012 / c, um, u1 - 0.012 / c):
			for y in (ya + 0.012, yb - 0.012): ci.append ((bl.pt (y, u, side, 0.0016), bl.normal (y, u, side)))
		part.add (pl.uv_box (studs (pl.new_bm (), ci, g['rivet'] * 0.9, g['rivet'] * 0.4)), RIVET, 'rivets', smooth=60, lod=False)
		# CAUTION beside it, reading towards the nose on the +x side
		hgt = 0.035 if c < 1.5 else 0.06
		uo = g['spars'][0] + 0.07
		yo = fh + hf + 0.06
		p0 = bl.pt (yo, uo if side < 0 else uo + hgt * 5.2 / c, side)
		p0 = pl.Vector ((side * max (abs (p0[0]), abs (bl.pt (yo, 0.3, side)[0])), yo, p0[2]))
		part.add (pl.decal_flat ('txt_caution', p0, (0, 0, side), (0, 1, 0), hgt, lift=0.0035), pl.DECAL, 'decals')

	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), g['node'], up=(0, 0, 1))
	# hulls: the blade; the root fairing and base plate
	blade_hull (part, bl, bl.y1 + 0.5 * bl.at (bl.y1)[2])
	us = [0.0, 0.008, 0.03, 0.065, 0.12, 0.35, 0.7, 1.0]
	hp = [tuple (p) for p in bl.outline (-0.030, D, us) + bl.outline (fh, D, us)]
	hp += [tuple (p) for p in bl.outline (fh + hf, 0.0, [0.0, 0.3, 1.0])[1:-1]]
	hp += [tuple (p) for p in bl.outline (fh + 0.25 * hf, D * 0.22, [0.0, 0.12, 0.35, 0.7, 1.0])]
	part.hull (hp)

	pf, d = numbers (bl, g, 0.0, '18 % for the root fairing and base plate')
	d['mass'] = round (pf['area'] * 24.0 * 1.18, 1)
	# the centre of gravity: the planform's centroid, a little towards the root (the base plate)
	lam = bl.ct / bl.cr
	yc = bl.span / 3.0 * (1 + 2 * lam) / (1 + lam) * 0.9
	zc = bl.at (yc)[0] - 0.45 * bl.at (yc)[1]
	d['cg'] = [0, pl.rnd (yc, 3), pl.rnd (zc, 3)]
	d.update ({'span': g['span'], 'rootChord': g['cr'], 'tipChord': g['ct'], 'footHalfWidth': pl.rnd (bl.cr * bl.tr / 2 + D, 3)})
	return d
