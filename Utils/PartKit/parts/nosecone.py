# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Nose cone: an ogive nose for the top of a stack, 1.3 and 2.0 m; the
standard joint ring at its base (its only node: the part's origin).

Built as nose fairings are: a base frame, the ogive skin in courses joined
under doubler bands with rivet rows, a machined metal tip carrying an air
data probe; an access door, two static ports, a closing bulkhead with
radial stiffeners inside the base ring. A big skin: shared tiling
materials and decal quads.
"""

import math
import partlib as pl
import kitdefs as kd
import structlib as sl

TYPE = {
	'type': 'nosecone', 'title': 'Nose cone', 'category': 'Structure', 'class': 'medium',
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('A booster nose cone stacked: white cone, base frame, joint', 'https://images.nasa.gov/details/KSC-20250219-PH-KLS01_0007'),
	('A booster nose cone before stacking: skin, fasteners, base ring', 'https://images.nasa.gov/details/KSC-20250219-PH-KLS01_0012'),
	('Solid rocket motor on its trailer: an ogive nose cone, joint bands', 'https://images.nasa.gov/details/VAFB-20170404-PH_JCP01_0064'),
	('Solid rocket motor arriving: nose cone and case joints', 'https://images.nasa.gov/details/KSC-2014-2127'),
	('Solid rocket motor hoisted beside its stage: the nose cone in proportion', 'https://images.nasa.gov/details/VAFB-20160719-PH_JND01_0139'),
]

def sizes ():
	return [
		{'id': '13', 'title': '1.3 m', 'diameter': 1.3, 'length': 2.2},
		{'id': '20', 'title': '2.0 m', 'diameter': 2.0, 'length': 3.2},
	]

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
TIP = pl.shared ('kit_metal', (0.80, 0.80, 0.84), 'tip')
PRIMER = pl.shared ('kit_skin', (0.62, 0.60, 0.22), 'primer')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def build (part, sz, look):
	d, L = sz['diameter'], sz['length']
	R, n = d / 2, kd.sides (d)
	lip = kd.RING_PROFILE[-1][1]
	fl = kd.RING_PROFILE[0][0]
	zc = 0.20                               # the base frame's top: the ogive starts here, tangent to the cylinder
	rt = 0.11 * R                           # where the metal tip takes over
	tipl = 0.16 * R + 0.05                  # the tip's length
	Lo = L - zc                             # the ogive, as if it ran on sharp to the apex...
	# ...but it is blunted: the sharp ogive is longer by what the tip cuts off. Solve for the sharp length Ls
	# whose radius is rt at L - tipl
	def ogive (Ls):
		rho = (R * R + Ls * Ls) / (2 * R)
		return lambda z: R if z <= zc else max (0.0, math.sqrt (max (rho * rho - (z - zc) ** 2, 0.0)) + R - rho)
	lo, hi = Lo, Lo * 1.5
	for _ in range (60):
		mid = (lo + hi) / 2
		if ogive (mid) (L - tipl) < rt: lo = mid
		else: hi = mid
	rf = ogive ((lo + hi) / 2)
	zt = L - tipl

	ring, bolts = pl.joint_ring (d, 0.0, True)
	part.add (ring, METAL, 'rings')
	part.add (bolts, METAL, 'ring_bolts', lod=False)
	k0 = pl.tiles_about (R)
	part.add (sl.band (rf, lip - 0.004, zc, n, k0), METAL, 'bands', smooth=30)
	part.add (pl.uv_box (pl.bolts_on_circle ((R + 0.006) * math.cos (math.pi / n), n // 2, (lip + zc) / 2, r=0.006, h=0.004, outward=True, a0=180.0 / n)), METAL, 'band_rivets', lod=False)

	# the skin's courses (each about a metre of arc), joined under doubler bands; each course mapped with
	# whole tiles about its own mean radius, the material's weld seam under the band at its base
	arc_total = 0.0
	N = 200
	zz = [zc + (zt - zc) * i / N for i in range (N + 1)]
	arcs = [0.0]
	for i in range (1, N + 1): arcs.append (arcs[-1] + math.hypot (zz[i] - zz[i - 1], rf (zz[i]) - rf (zz[i - 1])))
	nc = max (2, int (round (arcs[-1] / 1.0)))
	def z_at (a):
		for i in range (1, N + 1):
			if arcs[i] >= a: return zz[i - 1] + (zz[i] - zz[i - 1]) * (a - arcs[i - 1]) / (arcs[i] - arcs[i - 1])
		return zz[-1]
	cuts = [z_at (arcs[-1] * j / nc) for j in range (nc + 1)]
	bw = 0.035
	for j in range (nc):
		z0, z1 = cuts[j] + (bw - 0.008 if j else -0.004), cuts[j + 1] - (bw - 0.008 if j < nc - 1 else 0.0)
		rows = 6
		prof = [(rf (z0 + (z1 - z0) * i / rows), z0 + (z1 - z0) * i / rows) for i in range (rows + 1)]
		kc = pl.tiles_about (rf ((z0 + z1) / 2))
		part.add (pl.lathe (prof, n, tiles=kc, v0=0.03), WHITE, 'skin', smooth=30)
		if j:
			zb = cuts[j]
			part.add (sl.band (rf, zb - bw, zb + bw, n, pl.tiles_about (rf (zb)), proud=0.005), METAL, 'bands', smooth=30)
			nb = n // 2 if rf (zb) > 0.35 else n // 4
			for dz in (-0.018, 0.018):
				part.add (pl.uv_box (pl.bolts_on_circle ((rf (zb + dz) + 0.005) * math.cos (math.pi / n), nb, zb + dz, r=0.005, h=0.0035, outward=True, a0=180.0 / n)), METAL, 'band_rivets', lod=False)
	# the tip: machined metal, a rounded end, an air data probe
	rp = 0.011 if d < 1.9 else 0.014
	tip = [(rt + 0.003, zt - 0.03), (rt + 0.003, zt), (rt * 0.86, zt + tipl * 0.30), (rt * 0.62, zt + tipl * 0.58), (rt * 0.36, zt + tipl * 0.80), (rp * 2.2, zt + tipl * 0.94), (rp * 1.6, L)]
	part.add (pl.uv_box (pl.lathe (tip, n // 2)), TIP, 'tip', smooth=50)
	lp = 0.16 * R + 0.12
	probe = [(rp * 1.6, L - 0.002), (rp, L + 0.02), (rp, L + lp - 0.03), (rp * 0.55, L + lp), (0.0, L + lp)]
	part.add (pl.uv_box (pl.lathe (probe, 10)), METAL, 'probe', smooth=50, detail=True)

	# the base: a closing bulkhead inside the ring, radial stiffeners on it
	Rb = R + fl + 0.004
	part.add (pl.uv_box (pl.lathe ([(0.0, 0.025), (Rb, 0.025)], n)), PRIMER, 'bulkhead')
	def rib (i, a):
		return pl.box (Rb - 0.20, 0.03, 0.018, (0.14 + (Rb - 0.20) / 2, 0, 0.016))
	part.add (pl.uv_box (pl.ring_of (8, rib, a0=22.5)), PRIMER, 'bulkhead', lod=False)
	part.add (pl.uv_box (pl.lathe ([(0.0, 0.006), (0.14, 0.006), (0.14, 0.025)], 16)), METAL, 'bulkhead_hub')

	# an access door on the first course, two static ports, a blade antenna
	zd = zc + 0.34
	dr, bl = sl.door (rf, zd, 135.0, 0.42 if d > 1.9 else 0.34, 0.30, proud=0.006)
	part.add (dr, METAL, 'doors', smooth=30)
	part.add (bl, METAL, 'door_bolts', lod=False)
	zp = cuts[1] + 0.22
	def static_port (azd):
		b = pl.uv_box (pl.lathe ([(0.045, 0.0), (0.045, 0.006), (0.012, 0.006), (0.012, 0.002), (0.0, 0.002)], 12))
		a = math.radians (azd)
		r = rf (zp)
		sl_ = math.radians (sl.slope_deg (rf, zp))
		nx, nz = math.cos (sl_), math.sin (sl_)
		p0 = (math.cos (a) * (r - 0.002), math.sin (a) * (r - 0.002), zp)
		return pl.along (b, p0, (p0[0] + math.cos (a) * nx, p0[1] + math.sin (a) * nx, zp + nz))
	part.add (pl.join (static_port (250.0), static_port (70.0)), METAL, 'ports', detail=True)

	# markings
	part.add (pl.decal_cyl ('txt_nostep', rf (zd + 0.21), zd + 0.21, 0.055, 135.0, lift=0.004, R1=rf (zd + 0.265)), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_caution', rf (zp - 0.13), zp - 0.13, 0.045, 250.0, lift=0.004, R1=rf (zp - 0.085)), pl.DECAL, 'decals')

	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), d, up=(0, 1, 0))
	hp = [(R + 0.012, 0.0), (R + 0.012, zc)] + [(rf (zc + (zt - zc) * i / 5) + 0.008, zc + (zt - zc) * i / 5) for i in range (1, 6)] + [(0.0, L)]
	part.hull_lathe (hp, 16)

	# the numbers: mass = the shell's area x 10 kg/m2 + 8 % (tip, frame, bulkhead)
	area = sum (math.pi * (rf (zz[i]) + rf (zz[i - 1])) * (arcs[i] - arcs[i - 1]) for i in range (1, N + 1)) + 2 * math.pi * R * zc
	mass = round (area * 10.0 * 1.08 / 5.0) * 5.0
	return {
		'mass': mass, 'massRule': 'shell area %.1f m2 x 10 kg/m2 + 8 %% (tip, frame, bulkhead)' % area,
		'cg': [0, 0, pl.rnd (0.36 * L, 3)], 'inertia': 'auto',
		'drag': {'cw': 0.2, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 6},
	}
