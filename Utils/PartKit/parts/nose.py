# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Cockpit nose section: the crew nose of a hull ship (a spaceplane), on
the 2.0 m ring. Its only node is the aft one: it closes the forward end of
a fuselage fitted to 2.0 m (design 5, 2.3.8).

An original, generic design in the manner of re-entry spaceplanes' noses,
new from the factory, in the crew pod's finish: a blunt ogive of three
cones blended by two shallow knuckles, ending in a grey carbon nose cap.
The upper side carries white coated thermal panels, a few and large, their
joints taped, a flush plug inside each corner; the underside (the lower
135 degrees) carries dark thermal tiles laid as bricks. A windshield of
six panes wraps the upper half of the middle cone: thin dark frames,
flush, the glass set back in its reveal. Behind it: flush service panels,
antenna patches, vents, two optical sensors; forward of it, air-data
ports. The aft end is closed by a plain ribbed bulkhead with a crawl
hatch, set just inside the joint ring.

Everything except the joint ring, the glass and the decals is baked into
the family sheet 'nose' (2048 px). Panels, tiles, plugs, tape and the
bulkhead's ribs exist only in the bake; frames, reveals and fittings are
real geometry. The surface helpers (a cone laid out flat) are the crew
pod's (parts/pod.py).

No attitude jets: a hull ship carries the kit's RCS jets where its
builder wants them.
"""

import math, os
import bmesh
from mathutils import Vector
import partlib as pl
import kitdefs as kd
import pod as pd
from pod import Surf, Patch, region, loft, band, plate, studs, rrect, oval, bbox, grid, weld, setdens, planar_uv, drape, place, slab, inside

TYPE = {
	'type': 'nose', 'title': 'Cockpit nose section', 'category': 'Command', 'class': 'hero',
	'makes': {
		'camera': {'view': 'pilot'},
		'panel': {'panel': 'main', 'layout': 'default'},
		'crew': 2,
	},
}

# what the construction and the surface finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Two orbiters nose to nose: white upper surface, black tiles below, the wrap of the windshield', 'https://images.nasa.gov/details/KSC-2012-1732'),
	('A cover taken off an orbiter\'s forward window: the frames close up, the glass set back', 'https://images.nasa.gov/details/KSC-06pd0316'),
	('An orbiter\'s nose from the station, close: the grey carbon nose cap, the tiles round it', 'https://images.nasa.gov/details/iss026e029861'),
	('An orbiter\'s nose in processing: new tiles, panel lines, the forward module', 'https://images.nasa.gov/details/KSC-04pd1334'),
	('A lifting-body spaceplane in processing: black tiles, white upper surface, a small blunt nose', 'https://images.nasa.gov/details/KSC-20240520-PH-KLS01_0015'),
	('Three lifting bodies on the lakebed: blunt noses with wrapped canopies', 'https://images.nasa.gov/details/ECN-2359'),
]

def sizes ():
	return [{'id': '20', 'title': '2.0 m', 'diameter': 2.0, 'length': LEN}]

NOBAKE = bool (os.environ.get ('NOSE_NOBAKE'))

# ----------------------------------------------------------------------
# materials (the pod's, so the two are one kit; the nose's own below)

METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
TPS, SEAM, FOIL, PLUG, WFR, REV, INT, PODM, LATCH, ANT, OPT, GLASS = pd.TPS, pd.SEAM, pd.FOIL, pd.PLUG, pd.WFR, pd.REV, pd.INT, pd.PODM, pd.LATCH, pd.ANT, pd.OPT, pd.GLASS
TILE = [pl.zone ('base_ablator', t, 'tile%d' % i, rough=0.05) for i, t in enumerate (((0.115, 0.12, 0.135), (0.10, 0.105, 0.12), (0.13, 0.135, 0.15)))]   # new black tiles, each batch a hair different
TGAP = pl.zone ('base_rubber', (0.55, 0.55, 0.57), 'tile_joint')               # the filler between tiles
CAP = pl.zone ('base_composite', (1.9, 1.95, 2.05), 'cap', rough=0.1)          # the carbon nose cap: an even grey
CAPRING = pl.zone ('base_metal', (0.30, 0.30, 0.32), 'cap_ring', rough=0.1)
BULK = pl.zone ('base_metal', (0.62, 0.63, 0.65), 'bulkhead', rough=0.2)
PRIMER = pl.zone ('base_paint', (0.55, 0.62, 0.36), 'primer')

# ----------------------------------------------------------------------
# the outline: three cones, two knuckles, a spherical cap

P0 = (1.000, 0.070)          # the ring's lip
P1 = (0.930, 1.150)          # (the cones' corners, before the knuckles)
P2 = (0.560, 2.050)
P3 = (0.300, 2.500)          # the cap's edge
RF1, RF2 = 0.50, 0.60        # the knuckles' radii

def _unit (a, b):
	l = math.hypot (b[0] - a[0], b[1] - a[1])
	return ((b[0] - a[0]) / l, (b[1] - a[1]) / l)

def _knuckle (A, C, D, rf, seg=4):
	"""the rounding of the corner C between A and D: (the point where it leaves AC, where it meets CD, its points)"""
	u, v = _unit (A, C), _unit (C, D)
	dth = math.acos (max (-1.0, min (1.0, u[0] * v[0] + u[1] * v[1])))
	t = rf * math.tan (dth / 2)
	a = (C[0] - u[0] * t, C[1] - u[1] * t); b = (C[0] + v[0] * t, C[1] + v[1] * t)
	pts = [((1 - f) ** 2 * a[0] + 2 * f * (1 - f) * C[0] + f * f * b[0], (1 - f) ** 2 * a[1] + 2 * f * (1 - f) * C[1] + f * f * b[1]) for f in (k / seg for k in range (seg + 1))]
	return a, b, pts

K1A, K1B, K1 = _knuckle (P0, P1, P2, RF1)
K2A, K2B, K2 = _knuckle (P1, P2, P3, RF2)
_A3 = math.atan2 (P2[0] - P3[0], P3[1] - P2[1])     # the forward cone's half angle
RS = P3[0] / math.cos (_A3)                         # the cap: a sphere tangent to it
ZS = P3[1] - RS * math.sin (_A3)
LEN = round (ZS + RS, 3)

PANEL_H = 0.0012     # the thermal panels' height over the shell (in the bake)
SEAMW = 0.008        # the taped joint between panels
TGAPW = 0.005        # the joint between tiles
A0, A1 = -22.5, 202.5       # the white upper side's azimuths (the top is 90); the tiles take the rest
FW = 0.012           # a window frame's width

def shell (s, a0, a1, za, zb, holes, nsec, dens=1.0):
	"""a cone's skin between two azimuths and two stations, the openings cut out: one triangulation of the
	developed cone, its vertices on the 64 sides; a chart per sector"""
	ref = (a0 + a1) / 2
	na = round ((a1 - a0) / 5.625); nz = max (2, round ((zb - za) / 0.06))
	zs = [za + (zb - za) * k / nz for k in range (nz + 1)]
	azs = [a0 + 5.625 * i for i in range (na + 1)]
	outer = [s.dev (a, zs[0], ref) for a in azs] + [s.dev (azs[-1], z, ref) for z in zs[1:-1]] + \
		[s.dev (a, zs[-1], ref) for a in reversed (azs)] + [s.dev (azs[0], z, ref) for z in reversed (zs[1:-1])]
	pts = [s.dev (a, z, ref) for z in zs[1:-1] for a in azs[1:-1]]
	w = (a1 - a0) / nsec
	lines = [[s.dev (a0 + w * k, z, ref) for z in zs] for k in range (1, nsec)]
	def uvf (x, y, cx, cy):
		az, z = s.und (x, y, ref)
		azc, _ = s.und (cx, cy, ref)
		k = min (nsec - 1, max (0, int ((azc - a0) // w)))
		u, v = s.dev (az, z, a0 + w * (k + 0.5))
		return (u + 10.0 * k, v)
	return weld (region (s.at (ref), outer, [p.to (o, ref) for p, o in holes if p.s is s], pts, lines=lines, uvf=uvf, tol=0.022, dens=dens))

def build (part, sz, look):
	S1 = Surf (P0[0], P0[1], K1A[0], K1A[1])
	S2 = Surf (K1B[0], K1B[1], K2A[0], K2A[1])
	S3 = Surf (K2B[0], K2B[1], P3[0], P3[1])
	keep = []      # (patch, outline): where the thermal panels are cut away
	holes = []     # (patch, outline): openings in the shell
	highs = []     # (bmesh, material): bake-only detail
	plugs = []

	# ---- the joint ring
	ring, bolts = pl.joint_ring (2.0, 0.0, True)
	part.add (ring, METAL, 'rings')
	part.add (bolts, METAL, 'ring_bolts', lod=False)

	# ---- the windshield: six panes about the top, each a piece of the cone between two meridians
	def pane (azc, daz, z0, z1, rc):
		zc = (z0 + z1) / 2
		p = Patch (S2, azc, zc)
		def o (g):
			out = []
			for u, v in rrect (math.radians (daz) * S2.r (zc) + 2 * g, (z1 - z0) / S2.ca + 2 * g, rc + g, 5, 3, 3):
				x, y = S2.dev (azc - math.degrees (u / S2.r (zc)), zc + v * S2.ca, azc)
				out.append ((x, y - p.y0))
			return out
		return p, o
	windows = []
	# (the look review: panes a third of their first area, as real flight-deck windows are: broad pillars between them)
	for off, z0, z1 in ((16.25, 1.440, 1.800), (46.75, 1.450, 1.790), (77.25, 1.470, 1.760)):
		for sgn in (-1, 1):
			wp, o = pane (90.0 + sgn * off, 15.0, z0, z1, 0.050)
			windows.append ((wp, o))
			holes.append ((wp, o (0.003)))
			keep.append ((wp, o (FW + 0.003)))

	# ---- fittings behind and ahead of the windshield (patches; the nose is symmetric about its top line)
	ants = [(Patch (S1, 90.0, 0.42), (0.22, 0.30)), (Patch (S1, 20.0, 0.80), (0.16, 0.16)), (Patch (S1, 160.0, 0.80), (0.16, 0.16))]
	for ap, (w, h) in ants: keep.append ((ap, rrect (w + 0.008, h + 0.008, 0.029, 3, 3, 3)))
	vents = [Patch (S1, 58.0, 0.30), Patch (S1, 122.0, 0.30)]
	for vp in vents:
		holes.append ((vp, oval (0.022, 0.022, 16)))
		keep.append ((vp, oval (0.035, 0.035, 20)))
	optics = [Patch (S1, 74.0, 0.93), Patch (S1, 67.0, 0.93)]
	for op in optics: keep.append ((op, oval (0.043, 0.043, 20)))
	ports = [Patch (S3, 14.0, 2.27), Patch (S3, 166.0, 2.27), Patch (S3, 90.0, 2.30)]     # air-data ports
	for op in ports: keep.append ((op, oval (0.040, 0.040, 20)))
	access = [(Patch (S1, 30.0, 0.36), (0.30, 0.20)), (Patch (S1, 150.0, 0.36), (0.30, 0.20)), (Patch (S1, 100.0, 0.86), (0.20, 0.14)), (Patch (S2, -8.0, 1.52), (0.16, 0.22)), (Patch (S2, 188.0, 1.52), (0.16, 0.22))]
	for sp, (w, h) in access: keep.append ((sp, rrect (w + 0.008, h + 0.008, 0.024, 3, 3, 3)))

	# ---- the skin. Above: its surface is the joints' tape, the panels lie on it (bake only). Below: the
	# tiles' filler. The knuckles between the cones are plain close-out strips.
	for s in (S1, S2, S3):
		part.add (shell (s, A0, A1, s.z0, s.z1, holes, 2), SEAM, 'shell', smooth=40)
		part.add (shell (s, A1, A0 + 360.0, s.z0, s.z1, (), 2, dens=0.8), TGAP, 'belly', smooth=40)
	for kn in (K1, K2):
		part.add (pl.lathe (kn, 40, a0=A0, a1=A1, sectors=2), TPS[0], 'shell', smooth=40)
		part.add (setdens (pl.lathe (kn, 24, a0=A1, a1=A0 + 360.0, sectors=2), 0.8), TILE[0], 'belly', smooth=40)

	# ---- the thermal panels (bake only): a few large coated panels, their joints taped; a plug inside each corner
	def panel (surf, b0, b1, z0, z1, mat, m=0.045):
		g0 = math.degrees (SEAMW / 2 / surf.r ((z0 + z1) / 2))
		highs.append ((slab (surf, b0 + g0, b1 - g0, z0 + SEAMW / 2, z1 - SEAMW / 2, PANEL_H, keep), mat))
		ref = (b0 + b1) / 2
		kh = [p.to (o, ref) for p, o in keep if p.s is surf and abs ((p.az - ref + 180.0) % 360.0 - 180.0) < 100.0]
		cand = []
		for zz in (z0 + m, z1 - m):
			ma = math.degrees (m / surf.r (zz))
			cand += [(b0 + ma, zz), (b1 - ma, zz)]
			if math.radians (b1 - b0) * surf.r (zz) > 0.75: cand.append (((b0 + b1) / 2, zz))
		if z1 - z0 > 0.75:
			ma = math.degrees (m / surf.r ((z0 + z1) / 2))
			cand += [(b0 + ma, (z0 + z1) / 2), (b1 - ma, (z0 + z1) / 2)]
		for aa, zz in cand:
			d = surf.dev (aa, zz, ref)
			if any (inside (d, o) or min ((d[0] - q[0]) ** 2 + (d[1] - q[1]) ** 2 for q in o) < 0.02 ** 2 for o in kh): continue
			plugs.append ((surf, aa, zz))
	ZB = S1.z0 + 0.062
	layout = [
		(S1, ZB, 0.60, [A0, 22.0, 62.0, 118.0, 158.0, A1]),
		(S1, 0.60, S1.z1 - 0.004, [A0, 38.0, 90.0, 142.0, A1]),
		(S2, S2.z0 + 0.004, S2.z1 - 0.004, [A0, 90.0, A1]),
		(S3, S3.z0 + 0.004, S3.z1 - 0.012, [A0, 52.0, 128.0, A1]),
	]
	n = 0
	for surf, z0, z1, br in layout:
		for b0, b1 in zip (br[:-1], br[1:]):
			panel (surf, b0, b1, z0, z1, TPS[(n * 3 + n // 4) % len (TPS)])
			n += 1
	# a band of reflective tape at the skin's aft edge, in lengths that overlap
	for i in range (3):
		highs.append ((slab (S1, A0 + 75.0 * i + 0.4, A0 + 75.0 * (i + 1) + (0.6 if i < 2 else -0.4), S1.z0 + 0.003, ZB - 0.004 + 0.001 * (i % 2), PANEL_H + 0.0003 * (i % 2), base=-0.001), FOIL))

	# ---- the tiles (bake only): bricks of about 16 cm, the rows staggered
	def tiles (surf, za, zb, size=0.16):
		rows = max (1, round ((zb - za) / surf.ca / size))
		gz = TGAPW / 2 * surf.ca
		for j in range (rows):
			z0, z1 = za + (zb - za) * j / rows, za + (zb - za) * (j + 1) / rows
			r = surf.r ((z0 + z1) / 2)
			cols = max (2, round (math.radians (A0 + 360.0 - A1) * r / size))
			da = (A0 + 360.0 - A1) / cols
			ga = math.degrees (TGAPW / 2 / r)
			edges = [A1 + da * k for k in range (cols + 1)]
			if j % 2: edges = [A1] + [A1 + da * (k + 0.5) for k in range (cols)] + [A0 + 360.0]
			for k in range (len (edges) - 1):
				highs.append ((slab (surf, edges[k] + ga, edges[k + 1] - ga, z0 + gz, z1 - gz, 0.003, (), base=-0.001), TILE[(j * 5 + k * 3 + (k * k) % 2) % len (TILE)]))
	tiles (S1, S1.z0 + 0.003, S1.z1)
	tiles (S2, S2.z0, S2.z1)
	tiles (S3, S3.z0, S3.z1 - 0.010)

	# ---- windows: a thin dark frame, flush; the glass set back in its reveal, a dark pocket behind it
	def window (wp, glass_o, frame_o, depth, top, base=0.0, retainer=0.90):
		D, D2, Dg, Dr = -depth, -depth - 0.16, -depth + 0.003, -depth + 0.006
		nn = len (glass_o)
		cx, cy = sum (p[0] for p in glass_o) / nn, sum (p[1] for p in glass_o) / nn
		sc = lambda o, k: [(cx + (x - cx) * k, cy + (y - cy) * k) for x, y in o]
		part.add (band (wp, glass_o, frame_o, top, base, None), WFR, 'frames', smooth=40, bevel=0.001)
		part.add (weld (pl.join (loft (wp, glass_o, base, glass_o, D, 'in'), loft (wp, glass_o, Dr, sc (glass_o, retainer), Dr, 'up'),
			loft (wp, sc (glass_o, retainer), Dr, sc (glass_o, retainer), D, 'in'))), REV, 'reveals', smooth=40, bevel=0.001)
		lean = lambda hh: (lambda x, y, h=0.0: wp (x, y, hh + h))
		part.add (region (lean (Dg), glass_o), GLASS, 'glass', smooth=None)
		pocket = pl.join (loft (wp, sc (glass_o, 0.99), D, sc (glass_o, 0.75), D2, 'in', dens=0.25), region (lean (D2), sc (glass_o, 0.75), dens=0.25))
		part.add (pocket, INT, 'inside', smooth=40, lod=False)
	for wp, o in windows:
		window (wp, o (0.0), o (FW), 0.018, PANEL_H + 0.002)

	# ---- vents: a thin ring, flush, round a short dark duct
	for vp in vents:
		part.add (band (vp, oval (0.021, 0.021, 16), oval (0.031, 0.031, 16), PANEL_H + 0.001, 0.0, -0.002), PODM, 'frames', smooth=40, bevel=0.001)
		part.add (weld (pl.join (loft (vp, oval (0.021, 0.021, 16), -0.002, oval (0.017, 0.017, 16), -0.05, 'in', dens=0.5), region (vp, oval (0.017, 0.017, 16), h=-0.05, dens=0.5))),
			REV, 'reveals', smooth=50, lod=False)

	# ---- antenna patches: a flush dielectric cover, screwed down at its corners
	for ap, (w, h) in ants:
		o = rrect (w, h, 0.025, 3, 3, 3)
		b = bbox (o)
		part.add (weld (plate (ap, o, 0.003, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.08))), ANT, 'frames', smooth=40, bevel=0.001)
		highs.append ((studs (ap, [(sx * (w / 2 - 0.02), sy * (h / 2 - 0.02)) for sx in (-1, 1) for sy in (-1, 1)], 0.004, 0.0008, 0.003, 6), PLUG))

	# ---- service panels (bake only): a fine joint, a plug inside each corner
	for i, (sp, (w, h)) in enumerate (access):
		highs.append ((plate (sp, rrect (w, h, 0.02, 3, 3, 3), PANEL_H, -0.001, pts=grid (-w / 2, -h / 2, w / 2, h / 2, 0.035)), TPS[(i // 2 + 2) % len (TPS)]))
		for sx in (-1, 1):
			for sy in (-1, 1): plugs.append ((sp, sx * (w / 2 - 0.022), sy * (h / 2 - 0.022)))

	# ---- optical sensors and air-data ports: a dark window, or a drilled disc, in a thin ring (bake only)
	for op in optics:
		highs.append ((drape (pl.lathe ([(0.039, 0.0), (0.039, 0.0028), (0.030, 0.0028), (0.030, 0.0)], 24), op), PODM))
		highs.append ((drape (pl.lathe ([(0.030, 0.0), (0.030, 0.0012), (0.0, 0.0012)], 24), op), OPT))
	for op in ports:
		highs.append ((drape (pl.lathe ([(0.036, 0.0), (0.036, 0.0022), (0.0, 0.0022)], 24), op), PODM))
		highs.append ((studs (op, [(0.022 * math.cos (math.radians (a)), 0.022 * math.sin (math.radians (a))) for a in range (0, 360, 60)], 0.003, 0.0006, 0.0022, 6), LATCH))
		highs.append ((drape (pl.lathe ([(0.008, 0.0), (0.008, 0.0026), (0.0, 0.0026)], 12), op), OPT))

	pb = []
	for pg in plugs:
		b = pl.lathe ([(0.006, 0.0), (0.006, 0.0006), (0.0035, 0.0006), (0.0035, 0.0002), (0.0, 0.0002)], 8)
		if isinstance (pg[0], Surf): M = Patch (pg[0], pg[1], pg[2]).frame (0, 0, PANEL_H)
		else: M = pg[0].frame (pg[1], pg[2], PANEL_H + 0.0004)
		pb.append (pl.transform (b, M))
	highs.append ((pl.join (*pb), PLUG))

	# ---- the nose cap: carbon, an even grey; a thin retaining ring where it meets the skin
	th0 = math.pi / 2 - _A3
	capp = [P3] + [(RS * math.sin (th0 * (1 - k / 8.0)), ZS + RS * math.cos (th0 * (1 - k / 8.0))) for k in range (1, 8)] + [(0.0, ZS + RS)]
	part.add (setdens (planar_uv (pl.lathe (capp, 64), (60.0, 0.0)), 1.4), CAP, 'cap', smooth=60)
	highs.append ((pl.lathe ([(S3.r (P3[1] - 0.012) - 0.001, P3[1] - 0.012), (S3.r (P3[1] - 0.012) + 0.0016, P3[1] - 0.0115), (P3[0] + 0.0016, P3[1] - 0.0005), (P3[0] - 0.001, P3[1])], 64), CAPRING))
	highs.append ((pl.ring_of (24, lambda i, a: pl.transform (pl.bolt (0.0035, 0.0012, 6), Patch (S3, 0.0, P3[1] - 0.006).frame (0, 0, 0.0016)), a0=7.5), PLUG))

	# ---- the aft bulkhead, just inside the ring: a ribbed pressure wall with a crawl hatch (ribs in the bake)
	ZBK = kd.RING_PROFILE[0][1]
	RBK = 1.0 + kd.RING_PROFILE[0][0]
	part.add (setdens (planar_uv (pl.lathe ([(0.0, ZBK), (RBK, ZBK)], 64), (80.0, 0.0)), 0.35), BULK, 'bulkhead', smooth=40)
	def down (bm_):
		"""a shape built on z = 0 upwards, hung under the bulkhead (facing aft)"""
		pl.rot (bm_, 'x', 180.0)
		return pl.move (bm_, (0, 0, ZBK))
	highs.append ((down (pl.ring_of (12, lambda i, a: pl.box (0.50, 0.022, 0.014, (0.67, 0, 0.007)), a0=15.0)), BULK))
	highs.append ((down (pl.lathe ([(0.40, 0.0), (0.40, 0.016), (0.42, 0.016), (0.42, 0.0)], 48)), BULK))
	highs.append ((down (pl.lathe ([(0.905, 0.0), (0.905, 0.010), (0.93, 0.010)], 64)), BULK))
	highs.append ((down (pl.lathe ([(0.34, 0.0), (0.34, 0.010), (0.0, 0.010)], 40)), PRIMER))
	highs.append ((down (pl.bolts_on_circle (0.37, 20, 0.0, r=0.007, h=0.005)), PODM))
	highs.append ((down (pl.bolts_on_circle (0.918, 48, 0.010, r=0.006, h=0.004)), PODM))
	highs.append ((down (pl.move (pl.box (0.16, 0.035, 0.022, (0, 0, 0.011), bevel=0.004), (0.0, -0.20, 0.010))), LATCH))

	for bm_, mat in highs:
		if len (bm_.faces): part.add_high (bm_, mat, bevel=0.0007 if mat in TPS or mat in TILE or mat is FOIL else 0.0)

	# ---- markings (decal quads): stencils only, set to read with the nose level (the part's +y up)
	if not os.environ.get ('NOSE_NODECALS'):
		D = lambda bm_: part.add (bm_, pl.DECAL, 'decals')
		for sgn, turn in ((-1, 90.0), (1, -90.0)):     # (the right side, the left side)
			D (pd.decal (Patch (S1, 90.0 + sgn * 84.0, 0.99), 'txt_rescue', 0.0, 0.0, 0.20, turn=turn, lift=0.004, nx=5))
			D (pd.decal (Patch (S1, 90.0 + sgn * 60.0, 0.36), 'txt_nostep', 0.0, 0.0, 0.16, turn=turn, lift=0.004, nx=4))
			D (pd.decal (Patch (S1, 90.0 + sgn * 32.0, 0.30), 'txt_vent', 0.0, 0.075, 0.07, turn=turn, lift=0.004))
			D (pd.decal (Patch (S3, 90.0 + sgn * 76.0, 2.17), 'txt_caution', 0.0, 0.0, 0.11, turn=turn, lift=0.004, nx=3))

	# ---- the bake
	if not NOBAKE:
		fast = bool (os.environ.get ('NOSE_FAST'))     # (a quick look while modelling: a quarter of the texels, fewer samples)
		away = [o for o in part.col.objects if o.type == 'MESH' and o.get ('orb_kind') in ('decal', 'plain')]
		for o in away: o.hide_render = True
		pl.bake (part, 'nose', 1024 if fast else 2048, pl._work, samples=6 if fast else 24, extrusion=0.02, ray=0.06)
		for o in away: o.hide_render = False

	# ---- node, elements, hulls
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), 2.0, up=(0, 1, 0))
	part.view ('pilot', (-0.28, 0.55, 1.15), (0.0, 0.10, 0.995))
	part.panel ('main', (0.0, 0.24, 1.52), (0.0, 0.26, -0.966), (0.0, 0.966, 0.26), 0.90, 0.36)
	cab = pl.lathe ([(0.0, 0.10), (0.90, 0.10), (0.86, 1.12), (0.52, 2.00), (0.0, 2.00)], 32)
	part.volume ('cabin', cab)
	part.hull_lathe ([(1.014, 0.0), (1.014, 0.05), (P1[0] + 0.003, P1[1]), (P2[0] + 0.004, P2[1])], 20)
	part.hull_lathe ([(P2[0] + 0.004, P2[1]), (P3[0] + 0.003, P3[1]), (RS * math.sin (math.radians (35.0)), ZS + RS * math.cos (math.radians (35.0))), (0.0, ZS + RS)], 20)
	# pressure cabin and shell 700 kg + thermal protection (panels, tiles, cap) 250 kg + systems (avionics, life
	# support, seats, windows) 650 kg + crew allowance 2 x 90 kg
	return {
		'mass': 1780, 'massRule': 'structure 700 + thermal protection 250 + systems 650 + crew allowance 2 x 90 kg',
		'cg': [0, 0, 0.95], 'inertia': 'auto',
		'drag': {'cw': 0.25, 'area': pl.rnd (math.pi * 1.0 * 1.0, 3)},
		'structure': {'loadFactor': 8, 'maxTemp': 1900},
		'crew': 2,
	}
