# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Lander cabin: a two-seat crew cabin for a lander, on the 2.0 m ring, with
a 0.9 m ring on its roof (for a docking port).

An original, generic design, made to stand beside the crew pod as the same
kit: an upright drum (the crew stand at two large forward windows, looking
out and down past the stage below), a conical roof up to the docking
tunnel, a flat stiffened bulkhead inside the aft ring. The finish is the
pod's: a few large white coated panels of unequal sizes with taped joints
(the tape is the shell's own surface; the panels lie on it in the bake), a
flush plug inside each corner; bands of reflective tape at the wall's foot,
round the roof's edge and at the tunnel's step; windows with thin dark
frames, flush, and recessed glass; a flush EVA hatch at the front between
the windows, outlined by its joint, with a small window, latch points and a
grab recess; four attitude thruster pods in the roof (three scarfed nozzles
each in the floor of a shallow metal-lined pocket, heat-tinted lips); an
overhead rendezvous window, two small side windows, an umbilical plate,
flush vents, antenna patches, two optical sensors (the landing sensors'
windows), a hatch lamp.

Everything except the joint rings, the glass and the decals is baked into
the family sheet 'cabin' (2048 px). The surface helpers and the materials
are the pod's (parts/pod.py): a cylinder is a Surf whose two radii agree.
"""

import math, os
import bmesh
from mathutils import Vector
import partlib as pl
import kitdefs as kd
import pod as P
from pod import Surf, Patch, Sub, Off, rrect, oval, bbox, grid, region, loft, band, plate, studs, decal, weld, setdens, planar_uv, place, drape, slab

TYPE = {
	'type': 'cabin', 'title': 'Lander cabin', 'category': 'Command', 'class': 'hero',
	'makes': {
		'camera': {'view': 'pilot'},
		'panel': {'panel': 'main', 'layout': 'default'},
		'lights': [{'light': 'hatch', 'kind': 'spot', 'colour': [1.0, 0.95, 0.85], 'range': 10.0, 'cone': 90.0}],
		'crew': 2,
	},
}

# what the construction and the surface finish were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Lunar module ascent stage in lunar orbit: a lander\'s crew cabin, forward windows, hatch below them, docking tunnel above', 'https://images.nasa.gov/details/as11-44-6642'),
	('Ascent stage of a lunar module seen from the command module: the cabin from ahead', 'https://images.nasa.gov/details/as10-34-5112'),
	('Lunar module in earth orbit: the cabin on its descent stage, windows and hatch', 'https://images.nasa.gov/details/as09-21-3212'),
	('Lunar module ascent stage moved from its work stand: new hardware, the cabin\'s size beside people', 'https://images.nasa.gov/details/S69-25979'),
	('Lunar module ascent stage in final assembly', 'https://images.nasa.gov/details/s69-19644'),
	('Orion crew module in processing: white backshell panels, taped joints, thin black window frames', 'https://images.nasa.gov/details/KSC-20240223-PH-RNS01_0003'),
]

def sizes ():
	return [{'id': '20', 'title': '2.0 m', 'diameter': 2.0, 'length': LEN}]

NOBAKE = bool (os.environ.get ('CABIN_NOBAKE'))

# the pod's materials: the same finish
METAL, TPS, SEAM, FOIL, PLUG, DOOR, SEAL, WFR, REV, INT = P.METAL, P.TPS, P.SEAM, P.FOIL, P.PLUG, P.DOOR, P.SEAL, P.WFR, P.REV, P.INT
INT = pl.zone ('base_rubber', (0.10, 0.11, 0.14), 'inside_dark')     # (the pockets behind the glass: dark, so that the sun in a window does not show a bright box)
PODM, POCK, LATCH, LIP, NOZ, CONN, ANT, OPT, DECK, GLASS, LENS = P.PODM, P.POCK, P.LATCH, P.LIP, P.NOZ, P.CONN, P.ANT, P.OPT, P.DECK, P.GLASS, P.LENS
BULK = pl.zone ('base_metal', (0.80, 0.81, 0.83), 'bulkhead', rough=0.12)       # the aft bulkhead: bare machined plate

R_WALL = 1.0
Z_W0, Z_W1 = 0.070, 1.200            # the wall: a drum from the aft ring's lip
Z_R0, R_R0 = 1.290, 0.965            # the roof: a cone ...
Z_R1, R_R1 = 1.700, 0.520
Z_F0, R_F0 = 1.724, 0.500            # ... and the tunnel's covers up to the 0.9 m ring
Z_F1, R_F1 = 1.790, 0.450
LEN = 1.86
PANEL_H = P.PANEL_H
SEAMW = P.SEAMW
REF = 112.5

def build (part, sz, look):
	wall = Surf (R_WALL, Z_W0, R_WALL, Z_W1)
	roof = Surf (R_R0, Z_R0, R_R1, Z_R1)
	fwd = Surf (R_F0, Z_F0, R_F1, Z_F1)
	keep = []      # (patch, outline): where the thermal panels are cut away
	holes = []     # (patch, outline): openings in the shell
	highs = []     # (bmesh, material): bake-only detail
	plugs = []

	# ---- the joint rings
	for d, z, up in ((2.0, 0.0, True), (0.9, LEN, False)):
		ring, bolts = pl.joint_ring (d, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)

	# ---- the aft bulkhead inside the ring: a flat machined plate with ring frames, radial stiffeners, a
	# bolted centre cover and four fluid and cable feed-throughs (it faces the stage below)
	ZB0 = 0.060
	bh = [(0.0, ZB0), (0.30, ZB0), (0.60, ZB0), (0.895, ZB0), (0.925, 0.045), (0.94, 0.025)]
	part.add (setdens (planar_uv (pl.lathe (bh, 64)), 0.55), BULK, 'bulkhead', smooth=40)
	for r0, r1, hh in ((0.885, 0.900, 0.018), (0.585, 0.600, 0.014), (0.300, 0.312, 0.014)):
		highs.append ((pl.lathe ([(r0, ZB0 + 0.001), (r0, ZB0 - hh), (r1, ZB0 - hh), (r1, ZB0 + 0.001)], 64), BULK))
	def rib (r0, r1, a, w=0.012, hh=0.014):
		b = pl.box (r1 - r0, w, hh, ((r0 + r1) / 2, 0, ZB0 - hh / 2 + 0.001))
		return pl.rot (b, 'z', a)
	for i in range (16): highs.append ((rib (0.312, 0.585, 22.5 * i), BULK))
	for i in range (32): highs.append ((rib (0.600, 0.885, 11.25 * i + 5.625), BULK))
	cover = pl.lathe ([(0.0, ZB0 - 0.006), (0.215, ZB0 - 0.006), (0.215, ZB0 + 0.001)], 36)
	highs.append ((cover, PODM))
	highs.append ((pl.bolts_on_circle (0.19, 16, ZB0 - 0.006, r=0.007, h=0.004, down=True), LATCH))
	highs.append ((pl.bolts_on_circle (0.91, 48, ZB0 - 0.004, r=0.006, h=0.004, down=True), LATCH))
	for a in (45.0, 135.0, 225.0, 315.0):
		c, s = math.cos (math.radians (a)), math.sin (math.radians (a))
		ft = pl.lathe ([(0.0, -0.022), (0.030, -0.022), (0.030, -0.014), (0.038, -0.014), (0.038, -0.004), (0.052, -0.004), (0.052, 0.001)], 16)
		highs.append ((pl.move (ft, (0.45 * c, 0.45 * s, ZB0)), CONN))

	# ---- features of the wall (patches). The front is azimuth 90 (+y)
	hatch = Patch (wall, 90.0, 0.510)
	DW, DH, DR = 0.64, 0.70, 0.15
	door_o = rrect (DW, DH, DR, 6, 6, 8)
	seat_o = rrect (DW + 0.012, DH + 0.012, DR + 0.006, 6, 6, 8)
	holes.append ((hatch, seat_o))
	keep.append ((hatch, rrect (DW + 0.024, DH + 0.024, DR + 0.012, 6, 6, 8)))

	# windows: (patch, glass (width, height, corner), the dark pocket's depth behind the glass)
	FW = 0.012
	windows = []
	for az in (50.0, 130.0): windows.append ((Patch (wall, az, 0.825), (0.50, 0.62, 0.11), 0.30))      # the crew's forward windows
	for az in (0.0, 180.0): windows.append ((Patch (wall, az, 0.900), (0.25, 0.25, 0.085), 0.16))      # side ports
	windows.append ((Patch (roof, 90.0, 1.500), (0.21, 0.30, 0.08), 0.16))                             # the overhead rendezvous window
	for wp, (w, h, r), dp in windows:
		holes.append ((wp, rrect (w + 0.006, h + 0.006, r + 0.003, 5, 4, 5)))
		keep.append ((wp, rrect (w + 2 * FW + 0.006, h + 2 * FW + 0.006, r + FW + 0.003, 5, 4, 5)))

	# thruster pods in the roof: three scarfed nozzles each in the floor of a shallow pocket
	RE, RT, NL = 0.042, 0.014, 0.13
	PKW, PKH, DP = 0.47, 0.25, 0.018
	pk_o = rrect (PKW, PKH, 0.07, 5, 6, 3)
	fl_o = rrect (PKW - 0.044, PKH - 0.044, 0.05, 5, 6, 3)
	trim_o = rrect (PKW + 0.010, PKH + 0.010, 0.075, 5, 6, 3)
	clusters = []
	for k, az in enumerate ((45.0, 135.0, 225.0, 315.0)):
		cp = Patch (roof, az, 1.475)
		ports = [(-0.118, 0.014, 180.0, 42.0), (0.118, 0.014, 0.0, 42.0), (0.0, -0.045, 270.0, 28.0)]
		clusters.append ((k, cp, ports))
		holes.append ((cp, pk_o))
		keep.append ((cp, rrect (PKW + 0.016, PKH + 0.016, 0.078, 5, 6, 3)))

	# the umbilical plate, vents, antenna patches, optical sensors, the hatch lamp, service panels
	umb = Patch (wall, 270.0, 0.420)
	umb_o = rrect (0.30, 0.18, 0.03, 3, 5, 3)
	keep.append ((umb, rrect (0.308, 0.188, 0.034, 3, 5, 3)))
	vents = [Patch (wall, 212.0, 0.980), Patch (wall, 328.0, 0.980), Patch (roof, 180.0, 1.520), Patch (roof, 0.0, 1.520)]
	for vp in vents:
		holes.append ((vp, oval (0.022, 0.022, 16)))
		keep.append ((vp, oval (0.035, 0.035, 20)))
	ants = [(Patch (wall, 20.0, 0.420), (0.20, 0.13)), (Patch (wall, 160.0, 0.420), (0.20, 0.13)), (Patch (wall, 250.0, 0.900), (0.16, 0.22)), (Patch (roof, 270.0, 1.490), (0.18, 0.16))]
	for ap, (w, h) in ants: keep.append ((ap, rrect (w + 0.008, h + 0.008, 0.029, 3, 3, 3)))
	optics = [Patch (wall, 27.0, 0.215), Patch (wall, 153.0, 0.215)]
	for op in optics: keep.append ((op, oval (0.043, 0.043, 20)))
	lamp = Patch (wall, 90.0, 0.975)
	keep.append ((lamp, rrect (0.078, 0.048, 0.012, 2, 2, 2)))
	access = [(Patch (wall, 232.0, 0.330), (0.24, 0.17)), (Patch (wall, 312.0, 0.340), (0.18, 0.20)), (Patch (wall, 183.0, 0.400), (0.22, 0.15)), (Patch (wall, 357.0, 0.400), (0.22, 0.15)),
		(Patch (wall, 278.0, 0.900), (0.17, 0.20))]
	for sp, (w, h) in access: keep.append ((sp, rrect (w + 0.008, h + 0.008, 0.024, 3, 3, 3)))

	# ---- the shells: one triangulation of each developed surface, the openings cut out. Their surface is
	# the joints' tape: the panels lie on it (bake only)
	def shell (surf, z0, z1, nz, label):
		zs = [z0 + (z1 - z0) * k / nz for k in range (nz + 1)]
		azs = [REF - 180.0 + 5.625 * i for i in range (65)]
		outer = [surf.dev (a, zs[0], REF) for a in azs] + [surf.dev (azs[-1], z, REF) for z in zs[1:-1]] + \
			[surf.dev (a, zs[-1], REF) for a in reversed (azs)] + [surf.dev (azs[0], z, REF) for z in reversed (zs[1:-1])]
		pts = [surf.dev (a, z, REF) for z in zs[1:-1] for a in azs[1:-1]]
		lines = [[surf.dev (REF - 180.0 + 90.0 * s, z, REF) for z in zs] for s in (1, 2, 3)]
		def uv (x, y, cx, cy):
			az, z = surf.und (x, y, REF)
			azc, _ = surf.und (cx, cy, REF)
			s = min (3, max (0, int ((azc - (REF - 180.0)) // 90.0)))
			u, v = surf.dev (az, z, REF - 135.0 + 90.0 * s)
			return (u + 10.0 * s, v)
		sh = region (surf.at (REF), outer, [p.to (o, REF) for p, o in holes if p.s is surf], pts, lines=lines, uvf=uv, tol=0.022)
		part.add (weld (sh), SEAM, label, smooth=40)
	shell (wall, Z_W0, Z_W1, 8, 'shell')
	shell (roof, Z_R0, Z_R1, 6, 'roof')

	# ---- the thermal panels (bake only), a flush fastener plug inside each corner
	def panel (surf, b0, b1, z0, z1, mat, kp, m=0.045):
		g0 = math.degrees (SEAMW / 2 / surf.r ((z0 + z1) / 2))
		highs.append ((slab (surf, b0 + g0, b1 - g0, z0 + SEAMW / 2, z1 - SEAMW / 2, PANEL_H, kp), mat))
		ref = (b0 + b1) / 2
		kh = [p.to (o, ref) for p, o in kp if p.s is surf and abs ((p.az - ref + 180.0) % 360.0 - 180.0) < 100.0]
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
			if any (P.inside (d, o) or min ((d[0] - q[0]) ** 2 + (d[1] - q[1]) ** 2 for q in o) < 0.02 ** 2 for o in kh): continue
			plugs.append ((surf, aa, zz))
	ZB, ZT = 0.137, Z_W1 - 0.004
	layout = [   # rows of the wall: (z0, z1, [azimuth breaks])
		(ZB, ZT, [20.0, 66.0, 114.0, 160.0]),                                   # the front: a window, the hatch, a window
		(ZB, 0.66, [160.0, 204.0]), (0.66, ZT, [160.0, 204.0]),
		(ZB, 0.56, [204.0, 252.0, 296.0, 336.0]), (0.56, ZT, [204.0, 238.0, 264.0, 336.0]),
		(ZB, 0.66, [336.0, 380.0]), (0.66, ZT, [336.0, 380.0]),
	]
	n = 0
	for z0, z1, br in layout:
		for b0, b1 in zip (br[:-1], br[1:]):
			panel (wall, b0, b1, z0, z1, TPS[(n * 3 + n // 4) % len (TPS)], keep)
			n += 1
	for b0, b1 in zip ((0.0, 65.0, 115.0, 180.0, 270.0), (65.0, 115.0, 180.0, 270.0, 360.0)):
		panel (roof, b0, b1, Z_R0 + 0.006, Z_R1 - 0.004, TPS[(n * 3 + n // 4) % len (TPS)], keep)
		n += 1
	# a band of reflective tape at the wall's foot, in lengths that overlap
	for i in range (5):
		highs.append ((slab (wall, 72.0 * i + 20.0, 72.0 * i + 92.3, Z_W0 + 0.003, ZB - 0.004 + 0.001 * (i % 2), PANEL_H + 0.0003 * (i % 2), base=-0.001), FOIL))

	# ---- the roof's edge: a rounded shoulder taped in reflective foil
	sho = [(R_WALL, Z_W1), (0.998, 1.228), (0.991, 1.252), (0.980, 1.273), (R_R0, Z_R0)]
	part.add (pl.lathe (sho, 64, sectors=2), FOIL, 'shoulder', smooth=50, bevel=0.002)

	# ---- the hatch: a flush door outlined by its joint; a small window, latch points, a grab recess
	f = hatch
	part.add (weld (pl.join (loft (f, seat_o, 0.0, seat_o, -0.030, 'in', dens=0.6), loft (f, seat_o, -0.030, rrect (DW - 0.05, DH - 0.05, DR - 0.025, 6, 6, 8), -0.030, 'up', dens=0.6))),
		SEAL, 'hatch_seat', smooth=40)
	hw = (0.0, 0.14)
	WR = 0.085
	gc = (0.19, -0.20)
	win_o = oval (WR + 0.004, WR + 0.004, 28, *hw)
	grab_o = rrect (0.13, 0.055, 0.022, 3, 3, 2, *gc)
	grab_i = rrect (0.112, 0.037, 0.013, 3, 3, 2, *gc)
	b = bbox (door_o)
	door = region (f, door_o, [win_o, grab_o], grid (b[0], b[1], b[2], b[3], 0.07), h=PANEL_H, skirt=0.030, wall_dens=0.6)
	part.add (weld (door), DOOR, 'hatch', smooth=40, bevel=0.0012)
	part.add (weld (pl.join (loft (f, grab_o, PANEL_H, grab_i, -0.022, 'in'), region (f, grab_i, h=-0.022))), LATCH, 'hatch', smooth=40)
	for lx, ly, tn in ((-0.21, 0.31, 0), (0.21, 0.31, 0), (0.282, 0.03, 1), (-0.282, 0.03, 1), (-0.21, -0.31, 0), (0.06, -0.315, 0)):
		o = rrect (0.016, 0.036, 0.006, 2, 2, 2, lx, ly) if tn else rrect (0.036, 0.016, 0.006, 2, 2, 2, lx, ly)
		highs.append ((plate (f, o, PANEL_H + 0.0004, PANEL_H - 0.0004), LATCH))
	highs.append ((drape (pl.move (pl.lathe ([(0.017, 0.0), (0.017, 0.0012), (0.011, 0.0012), (0.011, 0.0004), (0.0, 0.0004)], 16), (-0.19, -0.21, PANEL_H)), f), PODM))

	# ---- windows: a thin dark frame, flush; the glass set back in its reveal, a dark pocket behind it
	def window (wp, glass_o, frame_o, depth, top, pocket_d, base=0.0, retainer=0.90):
		D, D2, Dg, Dr = -depth, -depth - pocket_d, -depth + 0.003, -depth + 0.006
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
	for wp, (w, h, r), dp in windows:
		big = w > 0.4
		window (wp, rrect (w, h, r, 5, 4, 5), rrect (w + 2 * FW, h + 2 * FW, r + FW, 5, 4, 5), 0.016, PANEL_H + 0.002, dp, retainer=0.95 if big else 0.90)
	window (Sub (hatch, *hw), oval (WR, WR, 28), oval (WR + 0.010, WR + 0.010, 28), 0.016, PANEL_H + 0.002, 0.16, base=0.0)

	# ---- thruster pods
	thr = []
	for k, cp, ports in clusters:
		cf = Off (cp, DP)
		part.add (band (cp, pk_o, trim_o, PANEL_H + 0.001, 0.0, -0.002), PODM, 'ports', smooth=40, bevel=0.001)
		ph = []
		for x, y, cd, cant in ports:
			a = RE / math.cos (math.radians (cant))
			c, s = math.cos (math.radians (cd)), math.sin (math.radians (cd))
			ex_o = oval (a, RE, 20, x, y, cd)
			lip_o = oval (a + 0.007, RE + 0.007, 20, x, y, cd)
			ph.append (oval (a + 0.003, RE + 0.003, 20, x, y, cd))
			part.add (band (cf, ex_o, lip_o, 0.003, 0.0, -0.004), LIP, 'ports', smooth=40, bevel=0.001)
			sn, cs = math.sin (math.radians (cant)), math.cos (math.radians (cant))
			def ring_at (t, rr):
				d = NL * t
				return oval (rr / cs, rr, 20, x - c * sn * d, y - s * sn * d, cd), -0.004 - cs * d
			r1, h1 = ring_at (0.45, RE * 0.62)
			r2, h2 = ring_at (1.0, RT)
			nz = pl.join (loft (cf, ex_o, -0.004, r1, h1, 'in', dens=0.6), loft (cf, r1, h1, r2, h2, 'in', dens=0.6), region (cf, r2, h=h2, dens=0.6))
			part.add (weld (nz), NOZ, 'ports', smooth=50)
			e = cp.dir (x, y, (c * sn, s * sn, cs))
			back = 0.45 * NL - 0.62 * RE * math.tan (math.radians (cant))
			thr.append (('r%d%s' % (k + 1, 'abc'[len (thr) % 3]), cf (x, y, -0.004) - e * back, e))
		b = bbox (fl_o)
		pocket = pl.join (loft (cp, pk_o, 0.0, fl_o, -DP, 'in'), region (cf, fl_o, ph, grid (b[0], b[1], b[2], b[3], 0.05), tol=0.012))
		part.add (weld (pocket), POCK, 'ports', smooth=40, bevel=0.001)
		highs.append ((studs (cf, [(sx * 0.178, sy * 0.078) for sx in (-1, 1) for sy in (-1, 1)], 0.0045, 0.0012, 0.0, 6), LATCH))
	for tid, pos, e in thr: part.thruster (tid, pos, e, group='rcs', radius=0.033)

	# ---- the umbilical plate
	f = umb
	b = bbox (umb_o)
	part.add (weld (plate (f, umb_o, 0.004, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.09))), PODM, 'frames', smooth=40, bevel=0.001)
	conns = [(-0.09, 0.036, 0.022), (-0.03, 0.036, 0.022), (0.03, 0.036, 0.022), (-0.09, -0.04, 0.016), (-0.04, -0.04, 0.016), (0.09, -0.004, 0.034)]
	for x, y, r in conns:
		cb = pl.lathe ([(r, 0.0), (r, 0.007), (r * 0.8, 0.009), (r * 0.8, 0.003), (0.0, 0.003)], 14)
		part.add (place (cb, f, x, y, 0.004), CONN, 'fittings', smooth=40, bevel=0.001, lod=False)
		highs.append ((place (pl.ring_of (4, lambda i, a, r=r: pl.move (pl.bolt (r * 0.10, 0.004, 6), (r * 0.45, 0, 0.003))), f, x, y, 0.004), LATCH))
	highs.append ((studs (f, [(sx * 0.132, sy * 0.072) for sx in (-1, 1) for sy in (-1, 1)], 0.0045, 0.0012, 0.004, 6), LATCH))

	# ---- vents
	for vp in vents:
		part.add (band (vp, oval (0.021, 0.021, 16), oval (0.031, 0.031, 16), PANEL_H + 0.001, 0.0, -0.002), PODM, 'ports', smooth=40, bevel=0.001)
		part.add (weld (pl.join (loft (vp, oval (0.021, 0.021, 16), -0.002, oval (0.017, 0.017, 16), -0.05, 'in', dens=0.5), region (vp, oval (0.017, 0.017, 16), h=-0.05, dens=0.5))),
			REV, 'ports', smooth=50, lod=False)

	# ---- antenna patches
	for ap, (w, h) in ants:
		o = rrect (w, h, 0.025, 3, 3, 3)
		b = bbox (o)
		part.add (weld (plate (ap, o, 0.003, 0.0, pts=grid (b[0], b[1], b[2], b[3], 0.08))), ANT, 'frames', smooth=40, bevel=0.001)
		highs.append ((studs (ap, [(sx * (w / 2 - 0.02), sy * (h / 2 - 0.02)) for sx in (-1, 1) for sy in (-1, 1)], 0.004, 0.0008, 0.003, 6), PLUG))

	# ---- service panels (bake only)
	for i, (sp, (w, h)) in enumerate (access):
		highs.append ((plate (sp, rrect (w, h, 0.02, 3, 3, 3), PANEL_H, -0.001, pts=grid (-w / 2, -h / 2, w / 2, h / 2, 0.035)), TPS[(i + 2) % len (TPS)]))
		for sx in (-1, 1):
			for sy in (-1, 1): plugs.append ((sp, sx * (w / 2 - 0.022), sy * (h / 2 - 0.022)))

	# ---- optical sensors (the landing sensors' windows; bake only)
	for op in optics:
		highs.append ((drape (pl.lathe ([(0.039, 0.0), (0.039, 0.0028), (0.030, 0.0028), (0.030, 0.0)], 24), op), PODM))
		highs.append ((drape (pl.lathe ([(0.030, 0.0), (0.030, 0.0012), (0.0, 0.0012)], 24), op), OPT))

	# ---- the hatch lamp: a small flush housing over the hatch
	part.add (place (pl.box (0.07, 0.04, 0.010, (0, 0, 0.005), bevel=0.003), lamp), DOOR, 'fittings', smooth=40, bevel=0.001)
	part.add (place (pl.box (0.048, 0.020, 0.003, (0, -0.002, 0.0105)), lamp), LENS, 'lamp', smooth=None)
	lpos = lamp (0.0, -0.002, 0.016)
	part.light ('hatch', lpos, tuple (lamp.dir (0, 0, (0.0, -0.6, 0.8))), kind='spot', colour=[1.0, 0.95, 0.85], range=10.0, cone=90.0)

	# ---- the docking tunnel: a small step taped in reflective foil, then four light covers up to the ring
	col = [(R_R1, Z_R1), (R_R1 + 0.001, Z_R1 + 0.007), (R_R1 - 0.002, Z_R1 + 0.016), (R_R1 - 0.008, Z_F0), (R_F0 - 0.001, Z_F0)]
	part.add (pl.lathe (col, 64, sectors=2), FOIL, 'collar', smooth=40, bevel=0.002)
	part.add (pl.lathe ([(R_F0, Z_F0), (R_F1, Z_F1)], 64, sectors=2), SEAM, 'tunnel', smooth=40)
	for i, (a0, a1) in enumerate (((25.0, 115.0), (115.0, 205.0), (205.0, 295.0), (295.0, 385.0))):
		g0 = math.degrees (SEAMW / 2 / R_F0)
		highs.append ((slab (fwd, a0 + g0, a1 - g0, Z_F0 + 0.006, Z_F1 - 0.003, PANEL_H, ()), TPS[(i * 2 + 1) % len (TPS)]))
	pb = []
	for pg in plugs:
		b = pl.lathe ([(0.006, 0.0), (0.006, 0.0006), (0.0035, 0.0006), (0.0035, 0.0002), (0.0, 0.0002)], 8)
		if isinstance (pg[0], Surf): M = Patch (pg[0], pg[1], pg[2]).frame (0, 0, PANEL_H)
		else: M = pg[0].frame (pg[1], pg[2], PANEL_H + 0.0004)
		pb.append (pl.transform (b, M))
	highs.append ((pl.join (*pb), PLUG))
	# (the deck inside the ring: a bolted cover with the tunnel's hatch ring)
	deck = [(0.39, LEN - 0.025), (0.39, LEN - 0.050), (0.31, LEN - 0.050), (0.31, LEN - 0.034), (0.27, LEN - 0.034), (0.27, LEN - 0.046), (0.0, LEN - 0.046)]
	part.add (planar_uv (pl.lathe (deck, 48), (40.0, 0.0)), DECK, 'deck', smooth=40, bevel=0.003)
	highs.append ((pl.bolts_on_circle (0.35, 24, LEN - 0.050, r=0.007, h=0.004), PODM))
	highs.append ((pl.bolts_on_circle (0.29, 18, LEN - 0.034, r=0.006, h=0.003), PODM))
	highs.append ((pl.lathe ([(0.20, LEN - 0.047), (0.20, LEN - 0.042), (0.185, LEN - 0.042), (0.185, LEN - 0.047)], 36), PODM))
	highs.append ((pl.bolts_on_circle (0.14, 6, LEN - 0.046, r=0.012, h=0.004), PODM))

	for bm_, mat in highs:
		if len (bm_.faces): part.add_high (bm_, mat, bevel=0.0007 if mat in TPS or mat is FOIL else 0.0)

	# ---- markings (decal quads): stencils only, no flag
	if not os.environ.get ('CABIN_NODECALS'):
		D = lambda bm_: part.add (bm_, pl.DECAL, 'decals')
		D (decal (hatch, 'txt_hatch', 0.0, -0.03, 0.12, lift=0.004, nx=3))
		for k, cp, ports in clusters:
			D (decal (cp, 'txt_caution', 0.0, 0.165, 0.12, lift=0.004, nx=3))
		for vp in vents[:2]: D (decal (vp, 'txt_vent', 0.0, 0.06, 0.08, lift=0.004))
		D (decal (umb, 'txt_fill', -0.09, 0.125, 0.07, lift=0.004))
		D (decal (umb, 'txt_drain', 0.09, 0.125, 0.09, lift=0.004))
		D (decal (Patch (roof, 20.0, 1.60), 'txt_nostep', 0.0, 0.0, 0.16, lift=0.004, nx=4))
		D (decal (Patch (roof, 160.0, 1.60), 'txt_nostep', 0.0, 0.0, 0.16, lift=0.004, nx=4))
		D (decal (Patch (roof, 90.0, 1.655), 'txt_dock', -0.10, 0.0, 0.10, lift=0.004, nx=3))
		D (decal (Patch (roof, 90.0, 1.655), 'arrow', 0.03, 0.0, 0.08, turn=90.0, lift=0.004))

	# ---- the bake
	if not NOBAKE:
		fast = bool (os.environ.get ('CABIN_FAST'))
		away = [o for o in part.col.objects if o.type == 'MESH' and o.get ('orb_kind') in ('decal', 'plain')]
		for o in away: o.hide_render = True
		pl.bake (part, 'cabin', 1024 if fast else 2048, pl._work, samples=6 if fast else 24, extrusion=0.02, ray=0.06)
		for o in away: o.hide_render = False

	# ---- nodes, elements, hulls
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), 2.0, up=(0, 1, 0))
	part.node ('fwd', 'stack', (0, 0, LEN), (0, 0, 1), 0.9, up=(0, 1, 0))
	# (the commander stands at the left forward window, looking ahead and down past the stage below)
	part.view ('pilot', (-0.33, 0.42, 1.00), (0.0, 0.94, -0.342))
	part.panel ('main', (0.0, 0.86, 1.02), (0.0, -1.0, 0.0), (0.0, 0.0, 1.0), 0.56, 0.30)
	cab = pl.lathe ([(0.0, 0.10), (0.94, 0.10), (0.94, 1.19), (0.50, 1.66), (0.40, 1.78), (0.0, 1.78)], 32)
	part.volume ('cabin', cab)
	part.hull_lathe ([(1.014, 0.0), (1.014, Z_W1), (R_R0 + 0.006, Z_R0)], 20)
	part.hull_lathe ([(R_R0 + 0.006, Z_R0), (R_R1 + 0.006, Z_R1)], 20)
	part.hull_lathe ([(R_R1 + 0.006, Z_R1), (0.464, LEN - 0.05), (0.464, LEN)], 20)
	# pressure vessel and shell 850 kg + systems (life support, avionics, attitude system, docking tunnel)
	# 870 kg + crew allowance 2 x 90 kg
	return {
		'mass': 1900, 'massRule': 'structure 850 + systems 870 + crew allowance 2 x 90 kg',
		'cg': [0, 0, 0.8], 'inertia': 'auto',
		'drag': {'cw': 0.9, 'area': pl.rnd (math.pi * 1.0 * 1.0, 3)},
		'structure': {'loadFactor': 8},
		'crew': 2,
	}
