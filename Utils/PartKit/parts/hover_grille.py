# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Hover grille: a lift engine set nearly flush in a spaceplane's belly,
firing straight away from the hull through one round nozzle exit, slightly
recessed, as a delta-glider's hover engines are. Two sizes: m (0.84 m
across, a delta-glider's nose hover engine) and s (0.55 m, its two aft
ones, or a smaller craft's).

Rework 2 (the user's look review U15): the game draws a hover engine's
plume as one large round plume from the thruster point, as wide as the exit
(the thruster's radius), so the face is one round exit of that radius
(0.30 m on m). Built round and low: a painted ring bolted to the skin (its
skirt sinks 3 cm into it, its outer edge a shallow ramp), a lip standing
1.8 cm proud, and inside it the exit, a shallow dish 1.2 cm deep. The two
families differ at a glance:

- look fusion (fictional): a dark ceramic heat-shield ring for the lip, a
  blued liner, the magnet's copper coil showing in the dish round a tungsten
  emitter;
- look hydrogen: a bright, heat-tinted rolled metal lip with a bolt circle,
  a tube-wall cooled bell tinted blue towards a dark throat.

Factory clean: heat tint only. The engine itself is inside the host.

Frame: surface-mounted. The mount plane is y = 0, +y away from the host,
+z towards the host's nose; the mount node is at the origin; the exhaust
goes along +y, so the thrust pushes into the host (under a belly: up).

Labels: frame (the painted ring), nozzle (the lip and the exit).

Size s is size m's model and texels, scaled after the bake; the looks bake
into quarters of the 2048 sheet flush, shared with the retro port
(retro_port.py).
"""

import math, os
import bmesh
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp
import rcs_block as rb

KEY = 'hover_grille'

TYPE = {
	'type': KEY, 'title': 'Hover grille', 'category': 'Engines', 'class': 'medium',
	'surface': 'attach',
	'looks': {'fusion': 'Fusion (fictional)', 'hydrogen': 'Hydrogen'},
	'makes': {'thruster': {'group': 'hover'}},
}

# what the construction and proportions were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Fan-in-wing lift model from above: flush round lift bays with their grilles in the wing', 'https://images.nasa.gov/details/A-28399'),
	('Lift-engine fighter model: three flush lift-engine bays in a row in the fuselage', 'https://images.nasa.gov/details/A-38524'),
	('XV-5A lift-fan aircraft: the wing fans\' bays and the nose fan\'s louvred doors', 'https://images.nasa.gov/details/A-32745'),
	('VZ-11 fan-in-wing aircraft on its struts: wing lift bays and their exit vanes', 'https://images.nasa.gov/details/AC-30211'),
	('XV-5B in flight: the fan bays flush in the wing and the nose', 'https://images.nasa.gov/details/ARC-1971-AC71-2429'),
	('A jet-lift aircraft in the hover: its nozzles under the fuselage', 'https://images.nasa.gov/details/ARC-1990-AC90-0686-2'),
	('A Hall thruster on its mount: magnet poles about the exit, harness', 'https://images.nasa.gov/details/GRC-2017-C-01056'),
	('A nozzle for a nuclear rocket engine being made: regeneratively cooled wall, heat-tinted metal', 'https://images.nasa.gov/details/GRC-1964-C-69680'),
]

# kit thrust: on a Future ship the fusion family scales by its main engine's size (160 kN / 200 kN), giving the DG's
# 110 kN nose hover engine and 36 kN aft ones (task 7.1 step 5)
THRUST = {'m': 137.5e3, 's': 45e3}
SCALE = {'m': 1.0, 's': 0.65}

def sizes ():
	return [{'id': 'm', 'title': 'Large, 0.84 m'}, {'id': 's', 'title': 'Small, 0.55 m'}]

# ----------------------------------------------------------------------
# the sheet the flush parts share: a quarter for each part and look (pl.bake's region)
SHEET, SHEET_PX = 'flush', 2048
_E = 8.0 / 2048.0
REGIONS = {
	('hover_grille', 'fusion'): (0.0 + _E, 0.5 + _E, 0.5 - _E, 1.0 - _E),
	('hover_grille', 'hydrogen'): (0.5 + _E, 0.5 + _E, 1.0 - _E, 1.0 - _E),
	('retro_port', 'fusion'): (0.0 + _E, 0.0 + _E, 0.5 - _E, 0.5 - _E),
	('retro_port', 'hydrogen'): (0.5 + _E, 0.0 + _E, 1.0 - _E, 0.5 - _E),
}

def bake (part, look, **kw):
	"""the part's zones baked into its look's quarter of the sheet flush (PROP_NOBAKE, PROP_FAST as proplib.bake)"""
	if os.environ.get ('PROP_NOBAKE'): return None
	if os.environ.get ('PROP_FAST'): kw['samples'] = 6
	return pl.bake (part, SHEET, SHEET_PX, pl._work, region=REGIONS[(part.type, look)], **kw)

def mass (thrust, family, extra=0.0, what='housing'):
	"""(mass [kg], rule): the engine by its family's thrust to weight, plus its housing (as an engine's thrust frame)"""
	fam = kd.FAMILIES[family]
	eng = thrust / (fam['twr'] * kd.G0)
	fr = pp.FRAME_KG_PER_KN * thrust / 1000.0
	rule = 'engine: thrust / (%d x g0) = %.0f kg; %s: %.2f kg per kN = %.0f kg' % (fam['twr'], eng, what, pp.FRAME_KG_PER_KN, fr)
	if extra: rule += '; doors and hinges %.0f kg' % extra
	return round ((eng + fr + extra) / 5.0) * 5.0, rule

# ----------------------------------------------------------------------
# shapes

def rr (w, l, r, seg=5):
	"""a rounded rectangle [(x, z)] about the origin, w along x, l along z, corner radius r"""
	hw, hl = w / 2 - r, l / 2 - r
	pts = []
	for cx, cz, a0 in ((hw, -hl, -90), (hw, hl, 0), (-hw, hl, 90), (-hw, -hl, 180)):
		for i in range (seg + 1):
			a = math.radians (a0 + 90.0 * i / seg)
			pts.append ((cx + r * math.cos (a), cz + r * math.sin (a)))
	return pts

def ellipse (A, B, n=64):
	return [(A * math.cos (2 * math.pi * i / n), B * math.sin (2 * math.pi * i / n)) for i in range (n)]

def sweep (loop, profile, ref, expect, dens=1.0):
	"""a band swept round a closed loop: loop (o) -> [(x, z)] (the loop offset outwards by o, the same number of
	points for every o); profile [(o, y)]. The faces are wound so that the face (segment ref, first quad) faces
	expect: 'up', 'down', 'out' or 'in' (all faces of a sweep share one sense: the same bytes every run)"""
	bm = pl.new_bm ()
	uvl, chl, dnl = pl._layers (bm)
	rings = [[bm.verts.new ((x, y, z)) for x, z in loop (o)] for o, y in profile]
	n = len (rings[0])
	faces = []
	for k in range (len (rings) - 1):
		for i in range (n):
			j = (i + 1) % n
			f = bm.faces.new ([rings[k][i], rings[k][j], rings[k + 1][j], rings[k + 1][i]])
			f[dnl] = dens
			faces.append (f)
	bm.normal_update ()
	f = faces[ref * n]
	c = f.calc_center_median ()
	want = {'up': Vector ((0, 1, 0)), 'down': Vector ((0, -1, 0)), 'out': Vector ((c.x, 0, c.z)), 'in': Vector ((-c.x, 0, -c.z))}[expect]
	if f.normal.dot (want) < 0: bmesh.ops.reverse_faces (bm, faces=bm.faces[:])
	bm.normal_update ()
	return bm

def cup (prof, n=24):
	"""a profile [(r, h)] turned about the part's y (h along +y)"""
	return rb.up (pl.lathe (prof, n))

def path_points (pts, step):
	"""points spaced step along a closed polyline"""
	P = [Vector ((x, 0, z)) for x, z in pts] + [Vector ((pts[0][0], 0, pts[0][1]))]
	L = sum ((P[i + 1] - P[i]).length for i in range (len (P) - 1))
	m = max (4, int (round (L / step)))
	out, d, i, acc = [], 0.0, 0, 0.0
	for k in range (m):
		t = k * L / m
		while acc + (P[i + 1] - P[i]).length < t: acc += (P[i + 1] - P[i]).length; i += 1
		u = (t - acc) / max (1e-9, (P[i + 1] - P[i]).length)
		q = P[i].lerp (P[i + 1], u)
		out.append ((q.x, q.z))
	return out

# ----------------------------------------------------------------------
# materials (zones: baked into the sheet flush)

S = pp.S
PAINT = pl.zone ('base_paint', (0.86, 0.87, 0.86), 'paint')
MACH = pl.zone ('base_metal', (0.80, 0.81, 0.84), 'machined', metal=0.6)
STEEL = pl.zone ('base_metal', (0.86, 0.87, 0.90), 'stainless', metal=0.65)
CADMIUM = pl.zone ('base_metal', S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)
STRAW, BLUE, BRONZE, COAT = (1.42, 1.12, 0.62), (0.50, 0.60, 1.00), (1.05, 0.74, 0.78), (0.95, 0.95, 0.97)
EMITTER = pl.zone ('base_composite', S (0.17, 0.17, 0.19), 'ceramic')
COPPER = pl.zone ('base_metal', S (0.86, 0.52, 0.34), 'copper', metal=0.85)
TUNGSTEN = pl.zone ('base_metal', S (0.46, 0.46, 0.49), 'tungsten', metal=0.7)
PLATE = pl.zone ('base_steel', (0.82, 0.82, 0.84), 'manifold', metal=0.5)
THROAT = pl.zone ('base_steel', (0.36, 0.38, 0.46), 'throat', rough=0.15, metal=0.4)
LIP = pl.zone ('base_steel', STRAW, 'lip', rough=0.1, metal=0.45)
CERAMIC_RING = pl.zone ('base_composite', S (0.13, 0.13, 0.15), 'ceramic_ring')
SLOTDARK = pl.zone ('base_metal', S (0.07, 0.07, 0.08), 'slot_dark', metal=0.3)

# the nozzle (m): the profile from the skirt to the axis, (radius, y), in pieces by material; the exit's radius (the
# plume's), the lip's top
RO, R_EX, Y_LIP = 0.42, 0.30, 0.018
P_FRAME = [(RO, -0.03), (RO, 0.0), (0.372, 0.014)]
P_LIP = [(0.372, 0.014), (0.362, 0.018), (0.318, 0.018), (0.306, 0.0155), (R_EX, 0.012)]
P_DISH = [(R_EX, 0.012), (0.285, 0.0095), (0.255, 0.0075), (0.20, 0.0063), (0.12, 0.006)]
P_CENTRE = [(0.12, 0.006), (0.0, 0.006)]
N = 64

def frame (part, high):
	part.add (cup (P_FRAME, N), PAINT, 'frame', smooth=50, bevel=0.002)
	for i in range (24):
		a = 2 * math.pi * (i + 0.5) / 24
		r = 0.395
		high (pl.along (pl.bolt (0.005, 0.0035), (r * math.cos (a), 0.0075 - 0.001, r * math.sin (a)), (r * math.cos (a) * 1.3, 0.0075 + 0.4, r * math.sin (a) * 1.3)), STEEL)

def nozzle (part, high, look):
	fus = look == 'fusion'
	part.add (cup (P_LIP, N), CERAMIC_RING if fus else LIP, 'nozzle', smooth=50, bevel=0.0015)
	dish = pl.zone ('base_steel' if fus else 'base_tubes', (0.26, 0.28, 0.55) if fus else BLUE, 'dish_' + look, rough=0.12, metal=0.5,
		grad=(0.006, 0.012, (0.42, 0.42, 0.48) if fus else STRAW))
	rb.axis_grad (dish, (0, 1, 0))
	part.add (cup (P_DISH, N), dish, 'nozzle', smooth=60)
	if fus:
		part.add (cup (P_CENTRE, N), SLOTDARK, 'nozzle')
		# the coil: a copper torus half sunk in the dish; the emitter: a low tungsten cone; banding on the coil (bake)
		part.add (rb.up (pp.torus (0.18, 0.012, 64, 10, 0.006)), COPPER, 'nozzle', smooth=60)
		part.add (cup ([(0.05, 0.006), (0.035, 0.012), (0.0, 0.0145)], 24), TUNGSTEN, 'nozzle', smooth=50)
		for i in range (16):
			a = 2 * math.pi * i / 16
			high (pl.move (pl.rot (pl.box (0.034, 0.028, 0.007), 'y', -math.degrees (a)), (0.18 * math.cos (a), 0.008, 0.18 * math.sin (a))), MACH)
		# the ceramic ring's tiles (bake): radial seams
		for i in range (12):
			a = 2 * math.pi * i / 12
			c, s_ = math.cos (a), math.sin (a)
			high (pl.move (pl.rot (pl.box (0.05, 0.002, 0.004), 'y', -math.degrees (a)), (0.34 * c, Y_LIP, 0.34 * s_)), CERAMIC_RING)
	else:
		part.add (cup (P_CENTRE, N), THROAT, 'nozzle')
		# the lip's bolt circle, the cooling tubes' bands (bake)
		for i in range (20):
			a = 2 * math.pi * (i + 0.5) / 20
			high (rb.ybolt (0.340 * math.cos (a), 0.340 * math.sin (a), Y_LIP, 0.005), STEEL)
		for r in (0.27, 0.21, 0.15):
			y = 0.006 + (0.012 - 0.006) * max (0.0, (r - 0.12) / (R_EX - 0.12)) ** 1.2
			high (rb.up (pp.torus (r, 0.0015, 64, 6, y)), LIP)

def build (part, sz, look):
	k = SCALE[sz['id']]
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)
	frame (part, high)
	nozzle (part, high, look)
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0006)
	bake (part, look, extrusion=0.004, ray=0.008, ao_dist=0.25)
	# (size s: the same model and texels, scaled)
	if k != 1.0:
		M = Matrix.Scale (k, 4)
		for o in part.col.objects:
			if o.type == 'MESH': o.data.transform (M)

	# the node; the thruster at the lip's top, its radius the exit's (the plume's width); the collision hull
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), round (2 * RO * k, 2), up=(0, 0, 1))
	part.thruster ('hover', (0, Y_LIP * k, 0), (0, 1, 0), group='hover', radius=R_EX * k)
	n = 16
	pts = []
	for r, y in ((RO, -0.03), (RO, 0.0), (0.362, Y_LIP)):
		rr = r / math.cos (math.pi / n)
		pts += [(rr * math.cos (2 * math.pi * i / n) * k, y * k, rr * math.sin (2 * math.pi * i / n) * k) for i in range (n)]
	part.hull (pts)

	T = THRUST[sz['id']]
	m, rule = mass (T, look, what='bay, frame and nozzle exit')
	return {
		'thrust': T, 'family': look,
		'mass': m, 'massRule': rule,
		'cg': [0, round (0.008 * k, 4), 0], 'inertia': 'auto',
		'structure': {'loadFactor': 8},
		'showGround': 'y',
	}
