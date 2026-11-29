# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""RCS block of 4: an attitude-thruster quad as service modules carry, four
radiation-cooled thrusters of the 400 N class on one housing that stands on
the host's skin.

Built as such blocks are: a base plate bolted to the skin (its skirt sinks
3 cm into it), a painted housing over the propellant manifolds, a
conversion-coated mounting block on top with four faces leaning 10 degrees,
and on each face a thruster: a machined injector head carrying its two
solenoid valves (fuel and oxidiser, plugged into the block, each with its
electrical connector), a coated refractory-metal chamber, throat and bell
with a rolled lip. The feed lines come out of the base and enter the
housing through two fittings; the harness comes out of a connector on the
base, runs up the housing and the block to a junction on top, from which a
lead goes to every valve.

The nozzles fire forward (+z), aft (-z) and to both sides (+x, -x), each
canted 10 degrees away from the host so that its plume clears the skin.
Factory clean: the nozzles carry heat tint only (blue at the throat, straw
on the bell, the coating's grey towards the lip).

Frame: surface-mounted. The mount plane is y = 0, +y away from the host,
+z towards the host's nose; the mount node is at the origin.

Labels: block (base, housing, mounting block), nozzles, valves, lines
(valves and lines are thin detail: flagged, no hulls), base_bolts, decals.

thruster () and its helpers are shared with the single jet (rcs_jet.py).
"""

import math
import bmesh
from mathutils import Vector, Matrix
import partlib as pl
import kitdefs as kd
import proplib as pp

ATT = kd.ATTITUDE

TYPE = {
	'type': 'rcs_block', 'title': 'RCS block of 4', 'category': 'Thrusters', 'class': 'small',
	'surface': 'attach',
	'makes': {'rcs': dict (ATT)},
}

# what the construction, proportions and finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Service module in lunar orbit: the reaction control quads on its side, a housing with four radiating nozzles', 'https://images.nasa.gov/details/as17-145-22254'),
	('Command and service modules in lunar orbit: a quad\'s proportions against the hull', 'https://images.nasa.gov/details/as15-88-11961'),
	('Docked command and service modules: a quad seen close, nozzle bells and their mounting', 'https://images.nasa.gov/details/as09-20-3064'),
	('Lunar module ascent stage, forward section: a thruster\'s bell with its stiffening bands', 'https://images.nasa.gov/details/as14-64-9193'),
	('A service module\'s engines in flight: small thrusters in pods, matt grey coated bells', 'https://images.nasa.gov/details/FD%2022%20art001e002199'),
	('A reaction control thruster in the laboratory: coated refractory-metal chamber and nozzle, bolted flange', 'https://images.nasa.gov/details/GRC-2005-C-01164'),
	('Thruster pods on the bench before installation: housings, covers, harness', 'https://images.nasa.gov/details/KSC-2013-3145'),
	('A service module\'s propulsion test article: thrusters, valves and lines in the open', 'https://images.nasa.gov/details/jsc2022e045171'),
]

def sizes ():
	return [{'id': 'q', 'title': 'Block of 4'}]

CANT = 10.0         # the nozzles lean away from the host [deg]
YC = 0.150          # the height of the point the four axes meet in

# ----------------------------------------------------------------------
# the thruster, along its axis: s is the distance from the mounting face's block centre (the block's face is s = S0)
S0, S_CF, S_INJ, S_CH, S_TH, S_EX = 0.050, 0.084, 0.090, 0.116, 0.142, 0.265
R_FL, R_HD, R_CFL = 0.041, 0.030, 0.036          # the injector head: mounting flange, body, chamber flange
R_CH, R_TH, R_EX = 0.021, 0.0105, 0.055            # inner wall: chamber, throat, exit
NS = 16                                            # sides
BELL = pp.Bell (S_INJ, S_CH, S_TH, S_EX, R_CH, R_TH, R_EX, wall=0.0, tn=30.0, te=9.0)
OUT = [0.090, 0.116, 0.129, 0.142, 0.152, 0.168, 0.190, 0.220, 0.257]     # the outer wall's stations
CUTS = [0.090, 0.129, 0.152, 0.190, 0.257]                                # where its heat tint's pieces meet
INS = [0.265, 0.215, 0.168, 0.142, 0.116]                                 # the inner wall's
SV = 0.0705         # the valves' station on the injector head
VALVE_L = 0.042     # a valve's body; its connector stands 0.012 beyond

def wall (s): return 0.0035 - 0.0015 * (s - S_INJ) / (S_EX - S_INJ)
def r_in (s): return BELL.r_in (s)
def r_out (s): return BELL.r_in (s) + wall (s)

# heat tint along the nozzle, over the coating's grey: (tint at a piece's start, at its end), for base_steel
COAT = (0.98, 0.93, 0.84)
TINTS = [((0.80, 0.82, 0.90), (0.50, 0.60, 1.00)),     # chamber: grey-blue to the throat's blue
	((0.50, 0.60, 1.00), (1.05, 0.74, 0.78)),          # throat: blue to violet-bronze
	((1.05, 0.74, 0.78), (1.42, 1.12, 0.62)),          # bell: bronze to straw
	((1.42, 1.12, 0.62), COAT)]                        # bell: straw to the coating's grey at the lip

def nozzle_mats (C, e, tag):
	"""the four heat-tinted zones of one nozzle on the axis from C along e: each a gradient ALONG THE AXIS"""
	a0 = pp.V (C).dot (pp.unit (e))
	return [pl.zone ('base_steel', t0, 'nozzle_%s_%d' % (tag, k), rough=0.12, metal=0.45, grad=(a0 + CUTS[k], a0 + CUTS[k + 1], t1))
		for k, (t0, t1) in enumerate (TINTS)]

def axis_grad (mat, axis):
	"""a zone's gradient turned from the part's z to any axis: partlib's grad runs along the part's z only
	(the Separate XYZ node's y in Blender), and three of the four nozzles do not point that way. The factor
	is taken from the position's projection on the axis instead (the zone's z0, z1 are then distances along it)"""
	bmat = pl.blender_material (mat)
	nt = bmat.node_tree
	sep = next (n for n in nt.nodes if n.bl_idname == 'ShaderNodeSeparateXYZ')
	tc = next (n for n in nt.nodes if n.bl_idname == 'ShaderNodeTexCoord')
	dot = nt.nodes.new ('ShaderNodeVectorMath'); dot.operation = 'DOT_PRODUCT'
	nt.links.new (tc.outputs['Object'], dot.inputs[0])
	dot.inputs[1].default_value = pl.B (pp.unit (axis))
	for l in list (nt.links):
		if l.from_node == sep:
			sock = l.to_socket
			nt.links.remove (l)
			nt.links.new (dot.outputs['Value'], sock)
	return bmat

MACH = pl.zone ('base_metal', (0.92, 0.93, 0.95), 'machined', metal=0.6)
STEEL = pl.zone ('base_metal', (0.86, 0.87, 0.90), 'stainless', metal=0.65)
ALODINE = pl.zone ('base_steel', (1.30, 1.10, 0.62), 'alodine', rough=-0.05, metal=0.6, bump=0.5)
PAINT = pl.zone ('base_paint', (0.86, 0.87, 0.86), 'paint')
BLACK = pl.zone ('base_paint', pp.S (0.10, 0.10, 0.11), 'black')
CADMIUM = pl.zone ('base_metal', pp.S (0.88, 0.78, 0.48), 'cadmium', metal=0.5)
RUBBER = pl.zone ('base_rubber', (1, 1, 1), 'rubber')
AN_BLUE = pl.zone ('base_metal', pp.S (0.16, 0.30, 0.72), 'an_blue', metal=0.5)
INNER = pl.zone ('base_steel', (0.80, 0.76, 0.72), 'nozzle_inside', rough=0.15, metal=0.4)
THROAT = pl.zone ('base_steel', (0.36, 0.38, 0.46), 'nozzle_deep', rough=0.15, metal=0.4)


def up (bm):
	"""a shape built about +z, stood on the mount plane: its z becomes the part's +y"""
	return pl.rot (bm, 'x', -90)

def roty (bm, az):
	"""turned about y so that +x goes to the azimuth az [deg, from +x towards +z]"""
	return pl.rot (bm, 'y', -az)

def hdir (az): return Vector ((math.cos (math.radians (az)), 0.0, math.sin (math.radians (az))))

def rrect (w, h, r, seg=3):
	"""a rounded rectangle's outline, counter-clockwise"""
	hw, hh = w / 2 - r, h / 2 - r
	pts = []
	for (cx, cy, a0) in ((hw, -hh, -90), (hw, hh, 0), (-hw, hh, 90), (-hw, -hh, 180)):
		for i in range (seg + 1):
			a = math.radians (a0 + 90.0 * i / seg)
			pts.append ((cx + r * math.cos (a), cy + r * math.sin (a)))
	return pts

def yprism (outline, y0, y1, dens=1.0, hidden=None):
	"""an outline [(x, z), ...] extruded from y0 to y1; hidden: the density of its lower face (inside the host)"""
	b = pl.prism ([(x, -z) for x, z in outline][::-1], y1 - y0, dens=dens)
	up (b); pl.move (b, (0, y0, 0))
	if hidden is not None:
		b.normal_update ()
		for f in b.faces:
			if f.normal.y < -0.9: f[b.faces.layers.float['dens']] = hidden
	return b

def ybolt (x, z, y, r, washer=False):
	"""a bolt head standing on the plane y, its axis +y"""
	return pl.move (up (pl.bolt (r, r * 0.8, washer=washer)), (x, y, z))

def frustum8 (a0, y0, a1, y1, c):
	"""a square post with chamfered corners (chamfer c): half-width a0 at y0, a1 at y1; closed on top"""
	bm = pl.new_bm ()
	def ring (a, y):
		q = [(a, -(a - c)), (a, a - c), (a - c, a), (-(a - c), a), (-a, a - c), (-a, -(a - c)), (-(a - c), -a), (a - c, -a)]
		return [bm.verts.new ((x, y, z)) for x, z in q]
	lo, hi = ring (a0, y0), ring (a1, y1)
	for i in range (8): bm.faces.new ([lo[i], lo[(i + 1) % 8], hi[(i + 1) % 8], hi[i]])
	bm.faces.new (hi)
	return pp.orient_out (bm, (0, (y0 + y1) / 2, 0))


def thruster (part, C, e, n, mats, high, spread=28.0, label='nozzles'):
	"""one thruster on the axis from C along e (its mounting face at C + e S0), its valves' side towards n:
	the injector head with its valve pair, chamber, throat, bell and lip. mats: nozzle_mats' zones.
	high (bm, mat): takes bake-only detail. Returns (the exit plane's centre, the valves' connector tips and axes)"""
	C, e = pp.V (C), pp.unit (e)
	def put (bm): return pp.place (bm, C, C + e, n)
	# the injector head: a mounting flange on the block, the body the valves stand on, the chamber's flange
	head = pl.lathe ([(R_FL, S0), (R_FL, S0 + 0.007), (R_HD, S0 + 0.007), (R_HD, S_CF), (R_CFL, S_CF), (R_CFL, S_INJ), (r_out (S_INJ), S_INJ)], NS)
	part.add (put (head), STEEL, label, smooth=40, bevel=0.0012)
	high (put (pl.bolts_on_circle (0.0358, 8, S0 + 0.007, r=0.0032, h=0.003, a0=22.5)), CADMIUM)
	high (put (pl.bolts_on_circle (0.0332, 8, S_CF, r=0.0026, h=0.0025, down=True)), CADMIUM)
	high (put (pl.join (pp.ring_band (R_HD, S0 + 0.012, S0 + 0.016, NS, 0.001), pp.ring_band (R_HD, S_CF - 0.008, S_CF - 0.004, NS, 0.001))), STEEL)
	# chamber, throat and bell: the outer wall in four heat-tinted pieces, a rolled lip at the exit
	for k in range (4):
		seg = [s for s in OUT if CUTS[k] - 1e-9 <= s <= CUTS[k + 1] + 1e-9]
		prof = [(r_out (s), s) for s in seg]
		if k == 3:
			ro = r_out (S_EX) + 0.0022
			prof += [(ro, S_EX - 0.004), (ro, S_EX), (r_in (S_EX), S_EX)]
		part.add (put (pl.lathe (prof, NS)), mats[k], label, smooth=60, bevel=0.0008 if k == 3 else 0.0)
	high (put (pl.join (pp.bead (r_out (0.152), 0.152, NS, 0.0013), pp.ring_band (r_out (0.220) - 0.0006, 0.217, 0.223, NS, 0.0012))), mats[2])
	high (put (pp.ring_band (r_out (0.116), 0.100, 0.106, NS, 0.0012)), mats[0])
	# the inner wall, down to the injector's face
	part.add (put (pl.lathe ([(r_in (s), s) for s in INS], NS, dens=0.5)), INNER, label, smooth=60, lod=False)   # (INS runs from the lip inwards: a profile given backwards faces the axis; no flip)
	part.add (put (pl.lathe ([(r_in (INS[-1]), INS[-1]), (0.0, INS[-1])], NS, dens=0.4)), THROAT, label, lod=False)
	# the valve pair: solenoid valves standing off the head's body, plugged into the block behind them
	tips = []
	bodies, plugs, conns, sleeves = [], [], [], []
	for sg in (-1, 1):
		a = math.radians (sg * spread)
		d = Vector ((math.cos (a), math.sin (a), 0.0))
		p0 = d * 0.027 + Vector ((0, 0, SV))
		v = pl.lathe ([(0.0145, 0.0), (0.0145, 0.008), (0.012, 0.010), (0.012, VALVE_L), (0.0, VALVE_L)], 8, dens=0.8)
		bodies.append (pl.along (v, p0, p0 + d))
		conns.append (pl.along (pl.lathe ([(0.0068, VALVE_L), (0.0068, VALVE_L + 0.012), (0.0, VALVE_L + 0.012)], 6, dens=0.8), p0, p0 + d))
		sleeves.append (pl.along (pl.lathe ([(0.0112, 0.014), (0.0128, 0.015), (0.0128, 0.036), (0.0112, 0.037)], 8), p0, p0 + d))
		# (the inlet: a fitting from the valve's flank back into the block's face)
		q = p0 + d * 0.022
		plugs.append (pl.rod (q + Vector ((0, 0, -0.008)), Vector ((q.x, q.y, S0 - 0.001)), 0.0075, n=6, dens=0.7))
		tips.append ((C + pp.place_dir (e, n, p0 + d * (VALVE_L + 0.012)), pp.place_dir (e, n, d)))
	part.add (put (pl.join (*bodies)), STEEL, 'valves', smooth=40, bevel=0.0012, detail=True)
	part.add (put (pl.join (*conns)), CADMIUM, 'valves', smooth=40, detail=True, lod=False)
	part.add (put (pl.join (*plugs)), AN_BLUE, 'valves', detail=True, lod=False)
	high (put (pl.join (*sleeves)), BLACK)
	return C + e * S_EX, tips

def _place_dir (e, n, v):
	"""a thruster's local vector (z along its axis e, x towards n) in the part's frame"""
	w = pp.unit (e)
	u = pp.V (n) - w * pp.V (n).dot (w)
	u = u.normalized ()
	return u * v[0] + w.cross (u) * v[1] + w * v[2]
pp.place_dir = _place_dir     # (beside proplib.place, which it follows: a candidate for the library)


def build (part, sz, look):
	highs = {}
	def high (bm, mat): highs.setdefault (mat, []).append (bm)

	# ------------------------------------------------------------------
	# the base: a plate bolted to the skin, its skirt sunk 3 cm into it
	part.add (yprism (rrect (0.340, 0.340, 0.050), -0.030, 0.006, dens=0.6, hidden=0.1), PAINT, 'block', bevel=0.002)
	part.add (yprism (rrect (0.320, 0.320, 0.040), 0.004, 0.014), MACH, 'block', bevel=0.0015)
	bolts = [(sx * a, sz_ * b) for sx in (-1, 1) for sz_ in (-1, 1) for a, b in ((0.143, 0.085), (0.085, 0.143))]
	part.add (pl.join (*[ybolt (x, z, 0.014, 0.0075) for x, z in bolts]), CADMIUM, 'base_bolts', lod=False, high=True)
	high (pl.join (*[pl.move (up (pl.lathe ([(0.013, 0.0), (0.013, 0.0015), (0.0, 0.0015)], 12)), (x, 0.014, z)) for x, z in bolts]), STEEL)

	# the housing: an octagonal painted box over the manifolds, on a foot flange
	AP = 0.125                                       # across flats: 0.25
	RV = AP / math.cos (math.radians (22.5))
	hs = pl.lathe ([(RV + 0.013, 0.014), (RV + 0.013, 0.021), (RV, 0.023), (RV, 0.084), (0.80 * RV, 0.105), (0.0, 0.105)], 8, a0=22.5, sectors=4)
	part.add (up (hs), PAINT, 'block', smooth=30, bevel=0.002)
	FW = 2 * AP * math.tan (math.radians (22.5))     # a flat's width
	for k in range (8):
		az = 45.0 * k
		det = []
		# (the foot flange's screws; a cover with its screws on the diagonal flats, a screw row on the others)
		for t in (-0.3, 0.3): det.append (ybolt (AP + 0.007, t * FW, 0.021, 0.0035))
		if k % 2:
			det.append (pl.box (0.003, 0.046, 0.076, (AP + 0.0005, 0.053, 0), bevel=0.0008))
			for sy in (-1, 1):
				for sz_ in (-1, 1): det.append (pl.along (pl.bolt (0.0028, 0.0022), (AP + 0.002, 0.053 + sy * 0.017, sz_ * 0.032), (AP + 1, 0.053 + sy * 0.017, sz_ * 0.032)))
		else:
			for t in (-0.34, 0.0, 0.34): det.append (pl.along (pl.bolt (0.003, 0.0022), (AP, 0.075, t * FW), (AP + 1, 0.075, t * FW)))
			for t in (-0.34, 0.34): det.append (pl.along (pl.bolt (0.003, 0.0022), (AP, 0.033, t * FW), (AP + 1, 0.033, t * FW)))
		high (roty (pl.join (*det), az), PAINT if k % 2 else CADMIUM)

	# the mounting block on top: four faces leaning with the nozzles, a cover on top
	c10, s10 = math.cos (math.radians (CANT)), math.sin (math.radians (CANT))
	def half (y): return (S0 - (y - YC) * s10) / c10
	Y0, Y1 = 0.100, 0.205
	part.add (frustum8 (half (Y0), Y0, half (Y1), Y1, 0.012), ALODINE, 'block', smooth=30, bevel=0.002)
	at = half (Y1)
	high (pl.join (yprism (rrect (2 * at - 0.012, 2 * at - 0.012, 0.008), Y1 - 0.001, Y1 + 0.002),
		*[ybolt (sx * (at - 0.014), sz_ * (at - 0.014), Y1 + 0.002, 0.003) for sx in (-1, 1) for sz_ in (-1, 1)]), MACH)

	# ------------------------------------------------------------------
	# the four thrusters: forward, aft, +x, -x
	C = Vector ((0, YC, 0))
	jets, tips = [], []
	for k, az in enumerate ((90.0, 270.0, 0.0, 180.0)):
		h = hdir (az)
		e = h * c10 + Vector ((0, s10, 0))
		n = Vector ((0, c10, 0)) - h * s10
		mats = nozzle_mats (C, e, 'j%d' % (k + 1))
		for m in mats: axis_grad (m, e)
		ex, tp = thruster (part, C, e, n, mats, high)
		jets.append (('j%d' % (k + 1), ex, e))
		tips += tp

	# ------------------------------------------------------------------
	# the harness: a connector on the base (the aft -x corner), up the housing and the block to a junction on top,
	# a lead from the junction to every valve
	JY = Y1 + 0.011
	part.add (pl.move (up (pl.lathe ([(0.017, 0.0), (0.017, 0.016), (0.012, 0.020), (0.0, 0.020)], 10)), (0, Y1, 0)), BLACK, 'block', smooth=40, bevel=0.001)
	uA = Vector ((-1, 0, -1)).normalized ()
	def dA (d, y): return uA * d + Vector ((0, y, 0))
	con = pl.lathe ([(0.014, 0.0), (0.014, 0.014), (0.0105, 0.016), (0.0105, 0.026), (0.0, 0.026)], 8)
	part.add (pl.move (up (con), dA (0.172, 0.014)), CADMIUM, 'lines', smooth=40, bevel=0.001, detail=True)
	cable = [dA (0.172, 0.038), dA (0.172, 0.064), dA (0.136, 0.084), dA (0.110, 0.111), dA (0.084, 0.114), dA (0.0575, 0.204), dA (0.046, JY + 0.002), dA (0.014, JY)]
	part.add (pp.line (cable, 0.006, bend=0.012, n=5, dens=0.7), RUBBER, 'lines', smooth=60, detail=True)
	cl = []
	for d, y in ((0.133, 0.050), (0.070, 0.158)):     # (clamps: a strap over the cable, on the housing and on the block)
		cl.append (pl.move (roty (pl.box (0.010, 0.012, 0.026, (0, 0, 0)), 225.0), dA (d, y)))
	high (pl.join (*cl), MACH)
	leads = []
	for p, d in tips:
		hz = Vector ((p.x, 0, p.z)).normalized ()
		leads.append (pp.line ([p - d * 0.002, p + d * 0.012, hz * 0.034 + Vector ((0, p.y + 0.006, 0)), hz * 0.015 + Vector ((0, JY + 0.001, 0))], 0.003, bend=0.012, n=4, dens=0.6))
	part.add (pl.join (*leads), RUBBER, 'lines', smooth=60, detail=True, lod=False)

	# the feed lines: two bulkhead fittings on the base (the aft +x corner), a line from each into the housing
	uB, tB = Vector ((1, 0, -1)).normalized (), Vector ((1, 0, 1)).normalized ()
	feed, nuts = [], []
	for sg in (-1, 1):
		o = tB * (sg * 0.017)
		def dB (d, y): return uB * d + o + Vector ((0, y, 0))
		feed.append (pp.line ([dB (0.170, 0.016), dB (0.170, 0.050), dB (0.127, 0.062)], 0.005, bend=0.016, n=5, dens=0.7, segs=3))
		nuts.append (pl.move (up (pl.lathe ([(0.0095, 0.0), (0.0095, 0.009), (0.0, 0.009)], 6, dens=0.7)), dB (0.170, 0.014)))
		nuts.append (pl.along (pl.lathe ([(0.0095, 0.0), (0.0095, 0.009)], 6, caps=(False, True), dens=0.7), dB (0.124, 0.062), dB (0.2, 0.062)))
	part.add (pl.join (*feed), STEEL, 'lines', smooth=60, detail=True)
	part.add (pl.join (*nuts), AN_BLUE, 'lines', detail=True, lod=False)

	# ------------------------------------------------------------------
	# bake-only detail, by surface; the bake
	for mat, bms in highs.items (): part.add_high (pl.join (*bms), mat, bevel=0.0006)
	pp.bake (part, 'rcs_block', extrusion=0.006, ray=0.02, ao_dist=0.15)

	# markings: a stencil on the housing's two forward diagonal flats
	for az in (45.0, 135.0):
		N = hdir (az)
		right = N.cross (Vector ((0, 1, 0)))
		hgt = 0.016
		wd = hgt * kd.DECALS['txt_caution'][2] / kd.DECALS['txt_caution'][3]
		part.add (pl.decal_flat ('txt_caution', N * AP + Vector ((0, 0.045, 0)) - right * (wd / 2), right, (0, 1, 0), hgt, lift=0.004), pl.DECAL, 'decals')

	# ------------------------------------------------------------------
	# the node, the thrusters, collision shapes
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.3, up=(0, 0, 1))
	for tid, pos, e in jets: part.thruster (tid, pos, e, group='rcs', radius=R_EX)
	part.hull ([(x, y, z) for x, z in rrect (0.340, 0.340, 0.050, 2) for y in (-0.030, 0.014)])                 # the base
	oct_ = lambda r, y: [(r * math.cos (math.radians (22.5 + 45.0 * i)), y, r * math.sin (math.radians (22.5 + 45.0 * i))) for i in range (8)]
	part.hull (oct_ (RV, 0.014) + oct_ (RV, 0.084) + oct_ (0.80 * RV, 0.105))                                    # the housing
	part.hull ([(sx * half (y), y, sz_ * half (y)) for y in (0.105, Y1) for sx in (-1, 1) for sz_ in (-1, 1)])   # the mounting block
	for tid, pos, e in jets:                                                                                      # each thruster
		pp.hull_rev (part, [(R_FL, S0), (r_out (S_EX) + 0.002, S_EX)], C, C + e, 10)

	# the numbers. Mass: four thrusters with their valves at 1.4 kg, the housing with its manifolds, the mounting
	# block, the base and the harness 3.4 kg
	return {
		'mass': 9.0, 'massRule': '4 thrusters with valves x 1.4 kg + housing, manifolds, mounting block, base and harness 3.4 kg',
		'cg': [0, 0.11, 0], 'inertia': 'auto',
		'structure': {'loadFactor': 8},
	}
