# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Dish antenna: a 1.0 m parabolic reflector on a two-axis gimbal at the
end of a short boom, surface mounted; it deploys.

Deployed (the modelled pose) the boom stands straight out of the host
(+y) on a root hinge between two lugs on the base plate; on its end an
azimuth drive and a fork carry the dish on its elevation shaft, the dish
looking straight out. The reflector is a thin white shell with six ribs
and a hub behind it and a feed horn on three struts at its focus.

Stowed, the boom lies along the host towards its tail (-z) and the dish
has turned about its elevation shaft by as much the other way: it faces
outward all the time and comes to lie flat over the boom. Two turns, the
dish's riding on the boom's (pivot empties).

An original, generic design. Everything is baked into a region of the
family sheet 'utility' (1024 px, shared with the solar panel and the
lights).
"""

import math, os
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'dish', 'title': 'Dish antenna', 'category': 'Utility', 'class': 'medium',
	'surface': 'attach',
	'makes': {
		# (stowed at the start, as it is launched; the ship's author may start it open)
		'animation': {'id': 'deploy', 'initial': 0, 'start': 0, 'duration': 8.0, 'sound': 'gear'},
		'action': {'id': 'antenna', 'label': 'Antenna stow/deploy', 'do': {'toggle': 'deploy'}, 'once': True},
		'antenna': {'when': 'anim:deploy >= 1', 'note': 'communication is not simulated: the part is equipment and mass'},
	},
}

# what the construction was taken from (public domain, NASA; linked, not copied)
REFS = [
	('Solar Dynamics Observatory: the high-gain dish on its gimbal, moved in a range-of-motion test', 'https://images.nasa.gov/details/KSC-2009-4589'),
	('Mars Reconnaissance Orbiter: the high-gain antenna before its gimbal test', 'https://images.nasa.gov/details/05pd1112'),
	('Lunar Reconnaissance Orbiter: the high-gain dish on its boom, secured for stowage', 'https://images.nasa.gov/details/KSC-2009-2701'),
]

SHEET = 'utility'
REGION = (0.604, 0.004, 0.996, 0.396)

TOP = 0.012      # the base plate's top
H0 = 0.10        # the root hinge's height
LB = 0.55        # root hinge to elevation shaft
RD = 0.50        # the reflector's radius
F = 0.35         # its focal length
VX = 0.10        # its vertex, above the elevation shaft
TH = 0.006       # the shell's thickness

def sizes ():
	return [{'id': 'm', 'title': '1.0 m', 'diameter': 2 * RD}]

PAINT = pl.zone ('base_paint', (0.90, 0.90, 0.89), 'paint', rough=0.05)
REFL = pl.zone ('base_paint', (0.94, 0.94, 0.93), 'reflector', rough=-0.1)
ALU = pl.zone ('base_metal', (0.83, 0.84, 0.86), 'alu')
BRIGHT = pl.zone ('base_metal', (0.93, 0.94, 0.96), 'machined', rough=-0.12)
DARK = pl.zone ('base_metal', (0.12, 0.125, 0.14), 'anodised', rough=0.12)
STEEL = pl.zone ('base_steel', (0.78, 0.78, 0.80), 'steel')
CARBON = pl.zone ('base_composite', (1.0, 1.0, 1.0), 'carbon')
RUBBER = pl.zone ('base_rubber', (0.7, 0.7, 0.7), 'cable')
AMBER = pl.zone ('base_paint', (0.92, 0.56, 0.13), 'tape', rough=-0.25, metal=0.2)

def Y (bm, y=0.0):
	"""a shape built about +z laid about +y (out of the host), its z = 0 at the height y"""
	return pl.along (bm, (0, y, 0), (0, y + 1, 0))

def build (part, sz, look):
	highs = []
	PY = H0 + LB                 # the elevation shaft's height
	YV = PY + VX                 # the reflector's vertex
	par = lambda r: r * r / (4 * F)

	# ---- the base: a plate whose skirt reaches 3 cm below the mount plane, two lugs, the deploy drive
	part.add (pl.box (0.24, TOP + 0.030, 0.24, (0, (TOP - 0.030) / 2, 0)), PAINT, 'base', smooth=30, bevel=0.003)
	for sx in (-1, 1):
		for s2 in (-1, 1): highs.append ((pl.move (Y (pl.bolt (0.006, 0.003), TOP), (sx * 0.10, 0, s2 * 0.10)), STEEL))
	for sx in (-1, 1):
		part.add (pl.box (0.014, H0 + 0.030 - TOP, 0.070, (sx * 0.052, (H0 + 0.030 + TOP) / 2, 0)), ALU, 'base', smooth=30, bevel=0.002)
		part.add (pl.box (0.040, 0.010, 0.100, (sx * 0.062, TOP + 0.005, 0)), ALU, 'base', smooth=30, bevel=0.002)
	part.add (pl.rod ((0.059, H0, 0), (0.118, H0, 0), 0.032, n=16), DARK, 'base', smooth=40, bevel=0.002)
	part.add (pl.rod ((-0.059, H0, 0), (-0.080, H0, 0), 0.018, n=12), BRIGHT, 'base', smooth=40, bevel=0.001)
	highs.append ((pl.along (pl.bolts_on_circle (0.023, 6, 0.0, r=0.0035, h=0.003), (0.118, H0, 0), (1.0, H0, 0)), STEEL))
	# the connector and the cable to the boom's foot
	part.add (pl.box (0.050, 0.028, 0.070, (-0.075, TOP + 0.014, 0.070)), DARK, 'base', smooth=30, bevel=0.003)
	part.add (pl.tube ([(-0.075, TOP + 0.020, 0.035), (-0.075, TOP + 0.020, -0.050), (-0.020, TOP + 0.030, -0.085), (0.0, H0 - 0.010, -0.050)], 0.006, n=6, bend=0.03),
		RUBBER, 'harness', smooth=50, detail=True, lod=False)

	# ---- the boom: a knuckle on the root pin, a carbon tube, the azimuth drive, the fork
	part.add (pl.rod ((-0.043, H0, 0), (0.043, H0, 0), 0.027, n=14), ALU, 'boom', smooth=40, bevel=0.002)
	part.add (pl.rod ((0, H0 + 0.020, 0), (0, PY - 0.150, 0), 0.022, n=12), CARBON, 'boom', smooth=50)
	part.add (Y (pl.lathe ([(0.022, 0.0), (0.030, 0.006), (0.030, 0.040), (0.022, 0.046)], 12), H0 + 0.020), ALU, 'boom', smooth=40, bevel=0.001)
	az = [(0.024, 0.0), (0.030, 0.006), (0.030, 0.030), (0.046, 0.034), (0.046, 0.082), (0.040, 0.088), (0.0, 0.088)]
	part.add (Y (pl.lathe (az, 16), PY - 0.166), DARK, 'boom', smooth=40, bevel=0.0015)
	part.add (pl.box (0.215, 0.018, 0.050, (0, PY - 0.069, 0)), ALU, 'boom', smooth=30, bevel=0.002)
	for sx in (-1, 1):
		part.add (pl.box (0.014, 0.100, 0.050, (sx * 0.100, PY - 0.020, 0)), ALU, 'boom', smooth=30, bevel=0.002)
	part.add (pl.rod ((0.107, PY, 0), (0.150, PY, 0), 0.028, n=14), DARK, 'boom', smooth=40, bevel=0.002)      # the elevation drive
	highs.append ((pl.along (pl.bolts_on_circle (0.020, 6, 0.0, r=0.003, h=0.0025), (0.150, PY, 0), (1.0, PY, 0)), STEEL))
	# (the cable up the boom, under tape bands)
	part.add (pl.tube ([(0.0, H0 + 0.060, -0.027), (0.0, PY - 0.170, -0.027), (0.0, PY - 0.150, -0.050), (0.0, PY - 0.075, -0.050)], 0.005, n=6, bend=0.02), RUBBER, 'boom', smooth=50, lod=False)
	for yy in (H0 + 0.12, H0 + 0.24, H0 + 0.36):
		highs.append ((Y (pl.lathe ([(0.0228, 0.0), (0.0228, 0.016)], 12), yy), AMBER))

	# ---- the dish: the elevation shaft, the hub, the shell, six ribs, the feed on three struts
	part.add (pl.rod ((-0.093, PY, 0), (0.093, PY, 0), 0.011, n=10), BRIGHT, 'dish', smooth=50)
	hub = [(0.0, -0.040), (0.050, -0.040), (0.062, -0.028), (0.062, VX - 0.004), (0.085, VX + par (0.085) - 0.002)]
	part.add (Y (pl.lathe (hub, 16), PY), ALU, 'dish', smooth=40, bevel=0.002)
	rs = [0.0, 0.06, 0.13, 0.20, 0.27, 0.34, 0.41, 0.47, RD]
	back = [(r, par (r)) for r in rs]
	front = [(r, par (r) + TH) for r in rs]
	part.add (Y (pl.lathe (back, 48), YV), PAINT, 'dish', smooth=60)
	part.add (Y (pl.lathe (front, 48, flip=True), YV), REFL, 'dish', smooth=60)
	rim = [(RD, par (RD)), (RD + 0.006, par (RD) + 0.001), (RD + 0.006, par (RD) + TH + 0.003), (RD, par (RD) + TH)]
	part.add (Y (pl.lathe (rim, 48), YV), ALU, 'dish', smooth=40)
	for k in range (6):
		pts = [(0.070, YV - 0.050), (0.470, YV + par (0.470) - 0.014)] + [(r, YV + par (r) + 0.001) for r in (0.47, 0.41, 0.34, 0.27, 0.20, 0.13, 0.07)]
		rib = pl.move (pl.prism (pts, 0.005), (0, 0, -0.0025))
		part.add (pl.rot (rib, 'y', 60.0 * k + 30.0), PAINT, 'dish', smooth=30)
	# (bake only: two stiffening rings on the back, the rim's rivets)
	for r in (0.22, 0.38):
		highs.append ((Y (pl.lathe ([(r - 0.012, par (r - 0.012) - 0.0002), (r - 0.008, par (r) - 0.004), (r + 0.008, par (r) - 0.004), (r + 0.012, par (r + 0.012) - 0.0002)], 48), YV), PAINT))
	highs.append ((Y (pl.bolts_on_circle (RD + 0.006, 24, par (RD) + TH / 2 + 0.001, r=0.003, h=0.002, outward=True), YV), STEEL))
	YF = YV + F
	for k in range (3):
		a = math.radians (120.0 * k + 90.0)
		r0 = 0.44
		part.add (pl.rod ((r0 * math.cos (a), YV + par (r0) + TH, r0 * math.sin (a)), (0.030 * math.cos (a), YF + 0.050, 0.030 * math.sin (a)), 0.006, n=6), ALU, 'dish', smooth=50, lod=False)
		highs.append ((pl.move (Y (pl.lathe ([(0.014, 0.0), (0.014, 0.004), (0.0, 0.004)], 10), YV + par (r0) + TH - 0.001), (r0 * math.cos (a), 0, r0 * math.sin (a))), ALU))
	horn = [(0.0, -0.012), (0.036, -0.012), (0.036, -0.006), (0.020, 0.030), (0.020, 0.062), (0.034, 0.066), (0.034, 0.092), (0.0, 0.092)]
	part.add (Y (pl.lathe (horn, 14), YF), DARK, 'dish', smooth=40, bevel=0.001)
	part.add (Y (pl.lathe ([(0.0, 0.004), (0.022, 0.004), (0.022, 0.016), (0.0, 0.016)], 12), YV + TH), ALU, 'dish', smooth=40, bevel=0.001)

	for bm_, mat in highs: part.add_high (bm_, mat, bevel=0.0)

	if not os.environ.get ('UTIL_NOBAKE'):
		pl.bake (part, SHEET, 1024, pl._work, samples=6 if os.environ.get ('UTIL_FAST') else 24, region=REGION, extrusion=0.006, ray=0.016, ao_dist=0.3)

	# ---- the mechanism: the boom turns up 90 degrees about the root pin (stowed it lies towards -z); the
	# dish turns the other way about its elevation shaft, riding on the boom: it faces outward all the way
	part.pivot ('deploy', 'boom', ['boom'], (0, H0, 0), (1, 0, 0), angle=90.0)
	part.pivot ('deploy', 'tilt', ['dish'], (0, PY, 0), (1, 0, 0), angle=-90.0, parent='boom')

	part.hull_exempt = True
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.24, up=(0, 0, 1))
	part.hull_box ((-0.12, -0.03, -0.12), (0.12, TOP, 0.12))
	part.hull_box ((-0.05, TOP, -0.035), (0.05, PY - 0.08, 0.035))
	part.hull ([(r * math.cos (2 * math.pi * i / 12), y, r * math.sin (2 * math.pi * i / 12)) for i in range (12) for r, y in ((0.06, PY - 0.04), (RD, YV + par (RD)), (0.03, YF + 0.09))])
	return {
		'mass': 14.0, 'massRule': 'reflector and feed 5 + gimbal drives 5 + boom, root fitting and harness 4 kg',
		'cg': [0, pl.rnd (H0 + 0.45, 2), 0], 'inertia': 'auto',
		'drag': {'cw': 1.2, 'area': pl.rnd (math.pi * RD * RD, 2)},
		'structure': {'loadFactor': 4},
		'reach': {'out': pl.rnd (YF + 0.092, 3)}, 'stowed': {'height': pl.rnd (H0 + VX + par (RD) + F, 3)},
	}
