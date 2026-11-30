# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Solid booster, 1.3 m: a segmented solid rocket motor in two lengths. The
case is its own tank: the part makes a propellant store (the cast grain)
and the thruster that burns it; a solid neither throttles nor shuts down.

Built as such motors are: a steel case in segments, joined by pinned field
joints under retainer bands, painted white; a forward skirt over the
forward dome with the igniter and its safe-and-arm device; a stiffened aft
skirt on four hold-down posts over the aft dome; a fixed nozzle whose
carbon exit cone, with its stiffening rings, stands out below the aft
skirt; a systems tunnel along the case; attach doublers on the side that
faces the core. A big skin: shared tiling materials only, its individuality
from geometry and decal quads. An original, generic design.

Frame: the aft node (the aft skirt's ring) is at the origin, the forward
node at z = length; the nozzle's exit plane is NOZ below the aft node. The
tunnel is on +y; the core's side is -y (the `side` node).
"""

import math
import partlib as pl
import kitdefs as kd
import proplib as pp

FAM = kd.FAMILIES['solid']
D = 1.3
BURN = 55.0          # [s]: the thrust follows from the grain's mass and the family's vacuum Isp
NOZ = 0.50           # the exit plane below the aft node [m]
AFT, FWD = 0.60, 0.40    # the skirts' lengths [m]

TYPE = {
	'type': 'solid', 'title': 'Solid booster', 'category': 'Engines', 'class': 'medium',
	'family': 'solid',
	'propellant': {'choices': ['solid'], 'default': 'solid'},
	'surface': 'host',
	'makes': {'tank': {'fill': 1.0}, 'thruster': {'group': 'main', 'gimbal': 0, 'plume': FAM['plume'], 'tank': 'own'}},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('Strap-on solid motors on a Delta II at the pad: white cases, nozzles, attach fittings', 'https://images.nasa.gov/details/KSC-07pd2167'),
	('A strap-on solid motor raised from its transporter: case, nose, nozzle', 'https://images.nasa.gov/details/KSC-08pd0864'),
	('A solid motor on its work stand: case, aft skirt, nozzle', 'https://images.nasa.gov/details/KSC-2009-5456'),
	('Solid motors being attached to a first stage', 'https://images.nasa.gov/details/KSC-2014-3607'),
	("An aft skirt mated to a booster's aft segment: stiffening rings, field joints", 'https://images.nasa.gov/details/KSC-2009-3694'),
	('A booster motor segment in processing: the case and its joints', 'https://images.nasa.gov/details/KSC-20200624-PH-KLS01_0002'),
]

def sizes ():
	return [{'id': '13x%02d' % round (L), 'title': '1.3 m, %s' % word, 'diameter': D, 'length': L} for L, word in ((5.2, 'short'), (10.4, 'long'))]

WHITE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
BAND = pl.shared ('kit_metal', (0.80, 0.81, 0.83), 'joint_band')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PRIMER = pl.shared ('kit_stiffened', (0.62, 0.60, 0.22), 'primer')
DOME = pl.shared ('kit_composite', (1.9, 1.75, 1.45), 'dome_insulation')      # a tan insulation coat over the domes
CONE = pl.shared ('kit_composite', (0.80, 0.80, 0.82), 'exit_cone')
CONE_IN = pl.shared ('kit_composite', (0.42, 0.40, 0.40), 'exit_cone_inside')
BOOT = pl.shared ('kit_composite', (0.30, 0.30, 0.31), 'boot')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def build (part, sz, look):
	L = sz['length']
	R, n = D / 2, kd.sides (D)
	k = pl.tiles_about (R)
	Ri = R - 0.022
	lip = kd.RING_PROFILE[-1][1]

	# the joint rings
	for z, up in ((0.0, True), (L, False)):
		ring, bolts = pl.joint_ring (D, z, up)
		part.add (ring, METAL, 'rings')
		part.add (bolts, METAL, 'ring_bolts', lod=False)

	# the outer skin: aft skirt, case in segments, forward skirt. The case is a hand's breadth slimmer than
	# the skirts (the skirts' ends step in to it)
	Rc = R - 0.012
	z_c0, z_c1 = AFT, L - FWD
	part.add (pl.lathe ([(R, lip), (R, AFT - 0.035), (Rc, AFT)], n, tiles=k), WHITE, 'skirts', smooth=30)
	part.add (pl.lathe ([(Rc, z_c1), (R, z_c1 + 0.035), (R, L - lip)], n, tiles=k), WHITE, 'skirts', smooth=30)
	nseg = max (2, round ((z_c1 - z_c0) / 1.55))
	seg = (z_c1 - z_c0) / nseg
	part.add (pl.lathe ([(Rc, z_c0 + seg * i) for i in range (nseg + 1)], n, tiles=k, v0=0.31), WHITE, 'case', smooth=30)
	# field joints: a retainer band over the pins, a bolt head on every second side
	bw, bh = 0.085, 0.011
	for i in range (1, nseg):
		zj = z_c0 + seg * i
		part.add (pl.lathe ([(Rc - 0.001, zj - bw / 2 - 0.012), (Rc + bh, zj - bw / 2), (Rc + bh, zj + bw / 2), (Rc - 0.001, zj + bw / 2 + 0.012)], n, tiles=k), BAND, 'joints', smooth=30)
		part.add (pl.uv_box (pl.bolts_on_circle ((Rc + bh) * math.cos (math.pi / n), n // 2, zj, r=0.008, h=0.006, outward=True, a0=180.0 / n)), METAL, 'joint_pins', lod=False)
	# the aft skirt's stiffening rings (T sections) and its four hold-down posts
	for zr in (0.20, 0.40):
		part.add (pl.lathe ([(R - 0.001, zr - 0.022), (R + 0.006, zr - 0.016), (R + 0.006, zr - 0.006), (R + 0.034, zr - 0.006), (R + 0.034, zr + 0.006), (R + 0.006, zr + 0.006), (R + 0.006, zr + 0.016), (R - 0.001, zr + 0.022)], n, tiles=k),
			WHITE, 'skirt_rings', smooth=30)
	def post (i, a):
		b = pl.join (pl.box (0.085, 0.11, 0.17, (R + 0.030, 0, 0.165), bevel=0.008), pl.box (0.060, 0.15, 0.03, (R + 0.020, 0, 0.095)))
		b = pl.join (b, pl.along (pl.bolt (0.016, 0.012, washer=True), (R + 0.04, 0, 0.25), (R + 0.04, 0, 1.0)))
		return b
	part.add (pl.uv_box (pl.ring_of (4, post, a0=45.0)), METAL, 'posts', smooth=30, detail=True)
	# the forward skirt's ring frame (outside: a doubler band) and its access door
	part.add (pl.lathe ([(R - 0.001, L - 0.205), (R + 0.006, L - 0.20), (R + 0.006, L - 0.16), (R - 0.001, L - 0.155)], n, tiles=k), WHITE, 'skirt_rings', smooth=30)
	dr, bl = pp.skin_plate (R, L - 0.285, 200.0, 0.26, 0.15, proud=0.010)
	part.add (dr, METAL, 'doors', smooth=30)
	part.add (bl, METAL, 'door_bolts', lod=False)

	# inside the skirts: the wall, the domes
	e = kd.RING_PROFILE[0]
	part.add (pl.lathe ([(Ri, AFT), (Ri, 0.025), (R + e[0], 0.025)], n, tiles=k), PRIMER, 'skirt_inside')
	part.add (pl.lathe ([(R + e[0], L - 0.025), (Ri, L - 0.025), (Ri, z_c1)], n, tiles=k), PRIMER, 'skirt_inside')
	kd_ = pl.tiles_about (Ri * 0.7)
	# the forward dome and the igniter: a bolted boss, the safe-and-arm device on it, its cable to the tunnel
	zf = z_c1 + 0.01
	part.add (pl.lathe (pp.dome_profile (Ri, zf, -0.24)[::-1], n, tiles=kd_), DOME, 'domes', smooth=40)
	za = zf + 0.24
	boss = pl.lathe ([(0.17, za - 0.03), (0.17, za + 0.012), (0.11, za + 0.012), (0.11, za + 0.07), (0.0, za + 0.07)], 24)
	part.add (pl.uv_box (boss), METAL, 'igniter')
	part.add (pl.uv_box (pl.bolts_on_circle (0.14, 12, za + 0.012, r=0.009, h=0.007)), METAL, 'igniter_bolts', lod=False)
	sa = pl.join (pl.box (0.13, 0.09, 0.055, (0.0, 0.0, za + 0.0975), bevel=0.006), pl.rod ((0.0, 0.045, za + 0.0975), (0.0, 0.09, za + 0.0975), 0.016, n=8))
	part.add (pl.uv_box (sa), DARK, 'igniter', smooth=30)
	cable = pl.tube ([(0.0, 0.09, za + 0.0975), (0.0, 0.25, za + 0.0975), (0.0, Ri - 0.05, z_c1 + 0.10), (0.0, Ri - 0.03, L - 0.12), (0.0, Ri + 0.005, L - 0.12)], 0.011, n=6, bend=0.05)
	part.add (pl.uv_box (cable), DARK, 'harness', detail=True)
	# the aft dome with the nozzle through it
	zd = AFT - 0.01
	rb = 0.30                                     # the dome's opening about the nozzle
	prof = [p for p in pp.dome_profile (Ri, zd, 0.22) if p[0] >= rb]
	zb = zd - 0.22 * math.sqrt (1 - (rb / Ri) ** 2)
	part.add (pl.lathe ([(rb, zb)] + prof, n, tiles=kd_), DOME, 'domes', smooth=40)

	# the nozzle: a fixed exit cone from the throat (inside the aft dome) to the exit plane, its wall carbon
	# cloth; stiffening rings, a compliance ring at the exit; a boot between cone and dome
	r_th, z_th, r_ex, wall = 0.150, 0.47, 0.455, 0.028
	half = math.atan2 (r_ex - r_th, z_th + NOZ)
	def r_in (z): return r_th + (r_ex - r_th) * (z_th - z) / (z_th + NOZ)
	def r_out (z): return r_in (z) + wall / math.cos (half)
	kc = pl.tiles_about (r_out (-0.1))
	zs = [-NOZ, -0.36, -0.18, 0.0, 0.18, zb + 0.02]
	part.add (pl.lathe ([(r_out (z), z) for z in zs], n, tiles=kc), CONE, 'nozzle', smooth=40)
	part.add (pl.lathe ([(r_in (z), z) for z in ([z_th] + zs[::-1])], n, tiles=kc), CONE_IN, 'nozzle_inside', smooth=40)
	# the throat's entry, seen up the nozzle: a short convergent to the grain's bore, closed dark
	part.add (pl.lathe ([(0.0, z_th + 0.16), (0.21, z_th + 0.16), (r_th + 0.02, z_th + 0.05), (r_th, z_th)], 32, tiles=1), BOOT, 'nozzle_inside', smooth=40, lod=False)
	# the exit's rim: flat in the exit plane, a compliance ring behind it
	part.add (pl.lathe ([(r_in (-NOZ), -NOZ), (r_out (-NOZ) + 0.012, -NOZ), (r_out (-NOZ) + 0.016, -NOZ + 0.012), (r_out (-NOZ + 0.05) + 0.016, -NOZ + 0.05), (r_out (-NOZ + 0.06) - 0.001, -NOZ + 0.06)], n, tiles=kc),
		METAL, 'nozzle_rings', smooth=40)
	for zr in (-0.22, 0.02):
		part.add (pl.lathe ([(r_out (zr - 0.03) - 0.001, zr - 0.03), (r_out (zr - 0.02) + 0.014, zr - 0.02), (r_out (zr + 0.02) + 0.014, zr + 0.02), (r_out (zr + 0.03) - 0.001, zr + 0.03)], n, tiles=kc),
			METAL, 'nozzle_rings', smooth=40)
	part.add (pl.lathe ([(r_out (zb - 0.10) - 0.002, zb - 0.10), (r_out (zb - 0.08) + 0.03, zb - 0.07), (rb + 0.03, zb - 0.02), (rb + 0.03, zb + 0.012), (rb - 0.004, zb + 0.014)], n, tiles=kc), BOOT, 'boot', smooth=50)
	part.add (pl.uv_box (pl.bolts_on_circle (rb + 0.055, 24, zb + 0.004, r=0.008, h=0.006, down=True)), METAL, 'boot_bolts', lod=False)

	# the systems tunnel along +y, strapped; the attach doublers on the core's side (-y)
	race, straps = pp.raceway (R, 0.30, L - 0.14, 0.075, 0.05, ramp=0.10, strap=0.65)
	part.add (race, WHITE, 'tunnel', smooth=20)
	part.add (straps, METAL, 'straps', detail=True, lod=False)
	for zc, hh in ((L - FWD - 0.30, 0.34), (AFT + 0.34, 0.30)):
		dr, bl = pp.skin_plate (R, zc, 270.0, 0.42, hh, proud=0.012, m=8, bolt_r=0.009)
		part.add (dr, BAND, 'doublers', smooth=30)
		part.add (bl, METAL, 'doubler_bolts', lod=False)

	# markings: stencils at the igniter's door and on the tunnel
	part.add (pl.decal_cyl ('txt_caution', R, L - 0.385, 0.05, 200.0, lift=0.004), pl.DECAL, 'decals')
	part.add (pl.decal_cyl ('txt_nostep', R, AFT + 0.62, 0.045, 68.0, lift=0.004), pl.DECAL, 'decals')

	# nodes, the thruster, collision shapes, the grain's volume
	part.node ('fwd', 'stack', (0, 0, L), (0, 0, 1), D, up=(0, 1, 0))
	part.node ('aft', 'stack', (0, 0, 0), (0, 0, -1), D, up=(0, 1, 0))
	part.node ('side', 'side', (0, -R, L / 2), (0, -1, 0), 0.5, up=(0, 0, 1))
	part.thruster ('main', (0, 0, -NOZ), (0, 0, -1))
	part.hull_lathe ([(R + 0.010, 0.0), (R + 0.010, L)], 24)
	part.hull_lathe ([(r_out (-NOZ) + 0.014, -NOZ), (r_out (0.0) + 0.012, 0.0)], 20)
	part.hull ([(x, y, z) for x in (-0.075, 0.075) for y in (R - 0.05, R + 0.05) for z in (0.40, L - 0.24)])
	# the grain: cast in the case between the domes, a bore down its middle
	g0, g1, rg, bore = AFT + 0.10, L - FWD - 0.08, Rc - 0.035, 0.13
	part.volume ('tank', pl.lathe ([(bore, g0), (rg, g0), (rg, g1), (bore, g1), (bore, g0)], 32))

	# the numbers. Propellant = the grain's volume x the cast density; thrust = propellant x vacuum Isp x g0 / burn time;
	# dry mass = 9 % of the propellant (case, insulation, skirts) + the nozzle
	vol = math.pi * (rg * rg - bore * bore) * (g1 - g0)
	prop = vol * kd.PROPELLANTS['solid']
	thrust = round (prop * FAM['ispVac'] * kd.G0 / BURN / 1e4) * 1e4
	mass = round ((0.09 * prop + 140.0) / 10.0) * 10.0
	return {
		'family': 'solid', 'thrust': thrust, 'burn': BURN,
		'mass': mass, 'massRule': '9 %% of the grain (%.0f kg) for case, insulation and skirts + nozzle 140 kg; thrust: the grain burnt in %d s at the vacuum Isp' % (prop, BURN),
		'cg': [0, 0, pl.rnd (L / 2 - 0.1)], 'inertia': 'auto',
		'drag': {'cw': 0.5, 'area': pl.rnd (math.pi * R * R, 3)},
		'structure': {'loadFactor': 8},
	}
