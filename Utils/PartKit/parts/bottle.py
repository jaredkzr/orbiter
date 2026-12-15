# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Attitude-propellant bottle: a small overwrapped pressure tank on a
cradle, mounted on a host's skin; it holds the attitude propellant that RCS
blocks and jets burn.

Built as such bottles are: a metal liner with hemispherical ends under a
filament-wound carbon overwrap, a polar boss at each end; it lies in two
padded saddles of a base plate under two tensioned metal straps with
turnbuckles; at the forward boss an isolation valve with its connector and
an outlet line down through the base; at the aft boss a fill and drain
valve with a cap; a pressure transducer with its lead. Shared tiling
materials only. An original, generic design.

Frame (surface-mounted): the mount plane is y = 0, +y away from the host,
+z towards the host's nose; the bottle's axis runs along z at y = YC.
"""

import math
import partlib as pl
import kitdefs as kd
import proplib as pp

RB = 0.22           # the bottle's radius [m]
CYL = 0.50          # its cylindrical length [m]
YC = 0.265          # its axis above the mount plane [m]

TYPE = {
	'type': 'bottle', 'title': 'Attitude-propellant bottle', 'category': 'Tanks', 'class': 'small',
	'propellant': {'choices': ['attitude', 'krypton'], 'default': 'attitude'},
	'surface': 'attach',
	'makes': {'tank': {'fill': 0.96}},
}

# what the proportions and details were taken from (public domain, NASA; linked, not copied)
REFS = [
	('A composite overwrapped pressure vessel with a titanium liner', 'https://images.nasa.gov/details/PIA12025'),
	('Pressurant tanks being integrated onto a propulsion module', 'https://images.nasa.gov/details/PIA24782'),
	("A carrier for an electric propulsion system's propellant tanks", 'https://images.nasa.gov/details/jsc2024e044854'),
]

def sizes ():
	return [{'id': 's', 'title': 'Small', 'length': CYL + 2 * RB}]

WRAP = pl.shared ('kit_composite', (1.15, 1.15, 1.18), 'overwrap')
METAL = pl.shared ('kit_metal', (1, 1, 1), 'metal')
PLATE = pl.shared ('kit_skin', (0.93, 0.93, 0.92), 'white')
STRAP = pl.shared ('kit_metal', (1.1, 1.1, 1.12), 'strap')
PAD = pl.shared ('kit_composite', (0.45, 0.45, 0.46), 'pad')
LINE = pl.shared ('kit_metal', (1.05, 1.05, 1.08), 'line')
DARK = pl.shared ('kit_composite', (1, 1, 1), 'dark')

def build (part, sz, look):
	n = 32
	def up (b):
		"""a shape built about the z axis moved onto the bottle's axis"""
		return pl.move (b, (0, YC, 0))

	# the bottle: overwrapped cylinder and domes, a metal boss at each pole
	nr = 6
	prof = [(RB * math.sin (math.pi / 2 * i / nr), -CYL / 2 - RB * math.cos (math.pi / 2 * i / nr)) for i in range (nr + 1)]
	prof += [(RB * math.cos (math.pi / 2 * i / nr), CYL / 2 + RB * math.sin (math.pi / 2 * i / nr)) for i in range (nr + 1)]
	rbm = 0.062
	prof = [p for p in prof if p[0] >= rbm]
	zc0, zc1 = -CYL / 2 - math.sqrt (RB * RB - rbm * rbm), CYL / 2 + math.sqrt (RB * RB - rbm * rbm)
	prof = [(rbm, zc0)] + prof + [(rbm, zc1)]
	part.add (up (pl.lathe (prof, n, tiles=1)), WRAP, 'bottle', smooth=60)
	for s, zc in ((-1, zc0), (1, zc1)):
		boss = [(rbm + 0.004, zc - s * 0.004), (rbm + 0.004, zc + s * 0.012), (0.040, zc + s * 0.012), (0.040, zc + s * 0.045), (0.050, zc + s * 0.045), (0.050, zc + s * 0.062), (0.0, zc + s * 0.062)]
		part.add (pl.uv_box (up (pl.lathe (boss if s > 0 else boss[::-1], 16, flip=(s > 0)))), METAL, 'bosses', smooth=30)

	# the base plate (its skirt 3 cm below the mount plane) and two saddles with their pads
	bw, bl = 0.36, 0.66
	part.add (pl.uv_box (pl.box (bw, 0.042, bl, (0, -0.009, 0), bevel=0.006)), PLATE, 'base', smooth=30)
	bolts = [pl.along (pl.bolt (0.009, 0.006, washer=True), (sx * (bw / 2 - 0.028), 0.012, sz_ * (bl / 2 - 0.03)), (sx * (bw / 2 - 0.028), 1, sz_ * (bl / 2 - 0.03))) for sx in (-1, 1) for sz_ in (-1, 0, 1)]
	part.add (pl.uv_box (pl.join (*bolts)), METAL, 'base_bolts', lod=False)
	ZS = 0.17
	a_s = math.radians (50.0)
	for zs in (-ZS, ZS):
		# a saddle: a block whose top follows the bottle (an arc of 100 degrees), a pad on it
		m = 8
		arc = [(-(RB + 0.012) * math.sin (a_s - 2 * a_s * i / m), YC - (RB + 0.012) * math.cos (a_s - 2 * a_s * i / m)) for i in range (m + 1)]
		outline = [(-(RB + 0.012) * math.sin (a_s) - 0.01, 0.010)] + [(arc[0][0] - 0.01, arc[0][1])] + arc + [(arc[-1][0] + 0.01, arc[-1][1]), ((RB + 0.012) * math.sin (a_s) + 0.01, 0.010)]
		sad = pl.move (pl.prism (outline[::-1], 0.07), (0, 0, zs - 0.035))
		part.add (pl.uv_box (sad), PLATE, 'saddles', smooth=30)
		pad = [((RB + r) * math.sin (a), YC - (RB + r) * math.cos (a)) for r, aa in ((0.013, 1), (0.001, -1)) for a in ([-a_s + 2 * a_s * i / m for i in range (m + 1)][::aa])]
		part.add (pl.uv_box (pl.move (pl.prism (pad, 0.076), (0, 0, zs - 0.038))), PAD, 'pads', smooth=50)
		# the strap over the bottle: a band from one side of the saddle over the top to the other, a turnbuckle on +x
		ms = 14
		a0 = math.radians (62.0)
		outer = [((RB + 0.0045) * math.sin (a), YC - (RB + 0.0045) * math.cos (a)) for a in [a0 + (2 * math.pi - 2 * a0) * i / ms for i in range (ms + 1)]]
		inner = [((RB + 0.0005) * math.sin (a), YC - (RB + 0.0005) * math.cos (a)) for a in [a0 + (2 * math.pi - 2 * a0) * i / ms for i in range (ms + 1)]]
		part.add (pl.uv_box (pl.move (pl.prism (outer + inner[::-1], 0.034), (0, 0, zs - 0.017))), STRAP, 'straps', smooth=50)
		for sx in (-1, 1):
			# the strap's end: a trunnion on the saddle, a threaded rod with a nut
			p0 = (sx * (RB + 0.004) * math.sin (a0), YC - (RB + 0.004) * math.cos (a0), zs)
			p1 = (sx * ((RB + 0.012) * math.sin (a_s) + 0.002), 0.035, zs)
			part.add (pl.uv_box (pl.join (pl.rod (p0, p1, 0.006, n=6), pl.along (pl.lathe ([(0.012, 0), (0.012, 0.016)], 6, caps=(True, True)), p1, p0), pl.rod ((p1[0], p1[1], zs - 0.03), (p1[0], p1[1], zs + 0.03), 0.009, n=6))), METAL, 'strap_ends', detail=True, lod=False)

	# the forward boss: an isolation valve (a body with a solenoid and its connector), the outlet line down through the base
	zv = zc1 + 0.062
	body = pl.join (pl.box (0.07, 0.07, 0.06, (0, YC, zv + 0.03), bevel=0.006), pl.along (pl.lathe ([(0.026, 0.0), (0.026, 0.075), (0.019, 0.085), (0.0, 0.085)], 10), (0, YC + 0.035, zv + 0.03), (0, YC + 1, zv + 0.03)),
		pl.along (pl.lathe ([(0.014, 0.0), (0.014, 0.03), (0.010, 0.03), (0.010, 0.045)], 8), (0.035, YC, zv + 0.03), (1, YC, zv + 0.03)))
	part.add (pl.uv_box (body), METAL, 'valves', smooth=40, detail=True)
	zl = bl / 2 - 0.045
	out = [(0, YC - 0.035, zv + 0.03), (0, YC - 0.12, zv + 0.03), (0, 0.06, zl), (0, 0.010, zl)]
	part.add (pl.uv_box (pl.tube (out, 0.011, n=8, bend=0.035)), LINE, 'lines', smooth=50, detail=True)
	part.add (pl.uv_box (pl.along (pl.lathe ([(0.026, 0.0), (0.026, 0.010), (0.018, 0.010), (0.018, 0.028), (0.011, 0.028)], 8), (0, 0.011, zl), (0, 1, zl))), METAL, 'fittings', smooth=30, detail=True)
	# the valve's lead and the transducer: a harness along the base to a connector at its aft end
	lead = [(0.08, YC, zv + 0.03), (0.13, YC - 0.03, zv + 0.0), (bw / 2 - 0.06, 0.05, zl - 0.03), (bw / 2 - 0.06, 0.022, zl - 0.08), (bw / 2 - 0.06, 0.022, -bl / 2 + 0.09)]
	part.add (pl.uv_box (pl.tube (lead, 0.006, n=6, bend=0.03)), DARK, 'harness', detail=True)
	part.add (pl.uv_box (pl.box (0.04, 0.03, 0.055, (bw / 2 - 0.06, 0.027, -bl / 2 + 0.065), bevel=0.004)), DARK, 'harness', detail=True)
	# the aft boss: a fill and drain valve with a cap, a pressure transducer
	za = zc0 - 0.062
	fd = pl.join (pl.box (0.06, 0.06, 0.05, (0, YC, za - 0.025), bevel=0.005),
		pl.along (pl.lathe ([(0.020, 0.0), (0.020, 0.03), (0.026, 0.03), (0.026, 0.055), (0.0, 0.055)], 6), (0, YC, za - 0.05), (0, YC, za - 1)),
		pl.along (pl.lathe ([(0.012, 0.0), (0.012, 0.05), (0.016, 0.05), (0.016, 0.085), (0.0, 0.085)], 8), (0, YC + 0.03, za - 0.025), (0, YC + 1, za - 0.025)))
	part.add (pl.uv_box (fd), METAL, 'valves', smooth=40, detail=True)

	# markings
	part.add (up (pl.decal_cyl ('txt_caution', RB, -0.02, 0.04, 20.0, lift=0.003)), pl.DECAL, 'decals')
	part.add (up (pl.decal_cyl ('txt_fill', RB, -CYL / 2 + 0.01, 0.035, 150.0, lift=0.003)), pl.DECAL, 'decals')

	# the node, collision shapes, the volume
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.4, up=(0, 0, 1))
	pp.hull_rev (part, [(0.05, -CYL / 2 - RB - 0.05), (0.06, -CYL / 2 - RB + 0.002), (RB * 0.72, -CYL / 2 - RB * 0.70), (RB + 0.004, -CYL / 2), (RB + 0.004, CYL / 2), (RB * 0.72, CYL / 2 + RB * 0.70), (0.06, CYL / 2 + RB - 0.002), (0.05, CYL / 2 + RB + 0.05)], (0, YC, 0), (0, YC, 1), 12)
	part.hull_box ((-bw / 2, -0.03, -bl / 2), (bw / 2, 0.06, bl / 2))
	ri = RB - 0.012
	vp = [(ri * math.sin (math.pi / 2 * i / 8), -CYL / 2 - ri * math.cos (math.pi / 2 * i / 8)) for i in range (9)] + [(ri * math.cos (math.pi / 2 * i / 8), CYL / 2 + ri * math.sin (math.pi / 2 * i / 8)) for i in range (9)]
	vp[0] = (0.0, -CYL / 2 - ri); vp[-1] = (0.0, CYL / 2 + ri)
	part.volume ('tank', up (pl.lathe (vp, 24)))

	# the numbers: the bottle (liner and overwrap) 7 % of the propellant it holds, cradle, straps and valves 5 kg
	vol = math.pi * ri * ri * CYL + 4.0 / 3.0 * math.pi * ri ** 3
	prop = vol * 0.96 * kd.PROPELLANTS['attitude']
	mass = round (0.07 * prop + 5.0)
	return {
		'mass': mass, 'massRule': 'bottle 7 %% of its %.0f kg of propellant + cradle, straps and valves 5 kg' % prop,
		'cg': [0, pl.rnd (YC - 0.03), 0], 'inertia': 'auto',
		'drag': {'cw': 0.8, 'area': pl.rnd (2 * RB * (CYL + 2 * RB) * 0.5, 3)},
		'structure': {'loadFactor': 8},
	}
