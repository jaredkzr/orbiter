# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Lights: three small surface-mounted lamps.

  spot    a spotlight (landing or docking lamp): a finned housing with a
          glass front in a tilt fork, aimed 45 degrees aft of straight out
  beacon  a strobe: a clear dome on a short body
  nav     a position lamp: a small capsule, its forward half the lens (white
          by default; the colour is the ship's choice)

Each stands on a base plate whose skirt reaches 3 cm below the mount plane,
and carries one `light` point (the definition's light keys: type, colour,
range, cone). Original, generic designs; everything but the lenses is baked
into a region of the family sheet 'utility' (1024 px, shared with the solar
panel and the dish antenna).
"""

import math, os
import partlib as pl
import kitdefs as kd

TYPE = {
	'type': 'lights', 'title': 'Lights', 'category': 'Utility', 'class': 'small',
	'surface': 'attach',
	'makes': {
		'light': {'light': 'lamp', 'on': 'switch:lights'},
		'action': {'id': 'lights', 'label': 'Lights on/off', 'key': 'N', 'do': {'toggle': 'switch:lights'}, 'once': True},
	},
}

REFS = [
	('Orion crew module forward bay and docking hardware in processing: small lamps and sensors on brackets', 'https://images.nasa.gov/details/KSC-20240223-PH-RNS01_0003'),
	('Spacesuit helmet lamps during a spacewalk: small lamp housings, lit', 'https://images.nasa.gov/details/iss075e0252441'),
]

# the family sheet 'utility' (1024 px): each mesh's square region (u0, v0, u1, v1), a few texels apart
SHEET = 'utility'
REGION = {'spot': (0.612, 0.408, 0.796, 0.592), 'beacon': (0.812, 0.408, 0.996, 0.592), 'nav': (0.612, 0.608, 0.796, 0.792)}

def sizes ():
	return [
		{'id': 'spot', 'title': 'Spotlight'},
		{'id': 'beacon', 'title': 'Strobe beacon'},
		{'id': 'nav', 'title': 'Position lamp'},
	]

BODY = pl.zone ('base_paint', (0.90, 0.90, 0.89), 'paint', rough=0.05)
ALU = pl.zone ('base_metal', (0.82, 0.83, 0.85), 'alu')
DARK = pl.zone ('base_metal', (0.11, 0.115, 0.13), 'anodised', rough=0.12)
STEEL = pl.zone ('base_steel', (0.78, 0.78, 0.80), 'steel')
RUBBER = pl.zone ('base_rubber', (0.75, 0.75, 0.75), 'cable')
REFL = pl.zone ('base_metal', (0.97, 0.97, 0.98), 'reflector', rough=-0.6, metal=1.0, bump=0.0)
LENS = pl.plain ('lens', (0.90, 0.93, 0.95), alpha=0.35, power=90.0, emissive=(0.10, 0.10, 0.09))        # the spotlight's front glass
BULB = pl.plain ('bulb', (0.98, 0.97, 0.92), power=60.0, emissive=(0.55, 0.54, 0.48))
DOME = pl.plain ('dome', (0.93, 0.95, 0.97), alpha=0.45, power=90.0, emissive=(0.16, 0.16, 0.16))          # a clear dome

def Y (bm, y=0.0):
	"""a shape built about +z laid about +y (out of the host), its z = 0 at the height y"""
	return pl.along (bm, (0, y, 0), (0, y + 1, 0))

def base_plate (part, sx, sz, top=0.010, r_bolt=0.004):
	"""the foot: a plate on the mount plane whose skirt reaches 3 cm below it, four screws"""
	part.add (pl.box (sx, top + 0.030, sz, (0, (top - 0.030) / 2, 0)), BODY, 'base', smooth=30, bevel=0.002)
	for sxn in (-1, 1):
		for szn in (-1, 1):
			part.add_high (Y (pl.bolt (r_bolt, 0.0025), top), STEEL).location = pl.B ((sxn * (sx / 2 - 0.012), 0, szn * (sz / 2 - 0.012)))
	return top

def build (part, sz, look):
	kind = sz['id']
	if kind == 'spot':
		top = base_plate (part, 0.13, 0.13)
		# the tilt fork: a foot and two cheeks
		PV = (0.0, 0.092, 0.0)                         # the tilt axis (along x)
		part.add (pl.box (0.150, 0.008, 0.040, (0, top + 0.004, 0)), ALU, 'base', smooth=30, bevel=0.001)
		for s in (-1, 1):
			part.add (pl.box (0.007, 0.105, 0.036, (s * 0.0715, top + 0.0525, 0)), ALU, 'base', smooth=30, bevel=0.001)
			part.add (pl.rod ((s * 0.066, PV[1], 0), (s * 0.084, PV[1], 0), 0.011, n=10), DARK, 'base', smooth=40, bevel=0.001)
			part.add_high (pl.rod ((s * 0.084, PV[1], 0), (s * 0.087, PV[1], 0), 0.006, n=6), STEEL)
		# the lamp: aimed 45 degrees aft (-z) of straight out
		aim = (0.0, math.cos (math.radians (45.0)), -math.sin (math.radians (45.0)))
		at = lambda d: (PV[0] + aim[0] * d, PV[1] + aim[1] * d, PV[2] + aim[2] * d)
		prof = [(0.0, -0.066), (0.030, -0.066), (0.038, -0.058), (0.038, -0.046)]
		for k in range (5):                               # cooling fins about the body
			z0 = -0.046 + 0.013 * k
			prof += [(0.056, z0), (0.056, z0 + 0.005), (0.044, z0 + 0.005), (0.044, z0 + 0.013)]
		prof += [(0.059, 0.019), (0.063, 0.024), (0.063, 0.046), (0.054, 0.046)]
		part.add (pl.along (pl.lathe (prof[:4], 20), at (0.0), at (1.0)), DARK, 'lamp', smooth=35, bevel=0.0008)
		part.add (pl.along (pl.lathe (prof[3:-4], 20), at (0.0), at (1.0)), ALU, 'lamp', smooth=35, bevel=0.0008)
		part.add (pl.along (pl.lathe (prof[-5:], 20), at (0.0), at (1.0)), DARK, 'lamp', smooth=35, bevel=0.0008)
		# the reflector's bowl behind the glass, the bulb
		bowl = [(0.054, 0.046), (0.050, 0.030), (0.036, 0.012), (0.012, 0.004), (0.0, 0.004)]
		part.add (pl.along (pl.lathe (bowl, 20), at (0.0), at (1.0)), REFL, 'lamp', smooth=50)
		part.add (pl.along (pl.lathe ([(0.009, 0.004), (0.009, 0.018), (0.0, 0.023)], 8), at (0.0), at (1.0)), BULB, 'bulb', smooth=50)
		part.add (pl.along (pl.lathe ([(0.0545, 0.040), (0.0, 0.040)], 20), at (0.0), at (1.0)), LENS, 'lens', smooth=None)
		part.add_high (pl.along (pl.bolts_on_circle (0.0585, 8, 0.046, r=0.0028, h=0.002), at (0.0), at (1.0)), STEEL)
		# the cable from the back of the lamp to the base
		b = at (-0.066)
		part.add (pl.tube ([b, at (-0.085), (0.0, top + 0.035, 0.045), (0.0, top - 0.002, 0.045)], 0.005, n=6, bend=0.012), RUBBER, 'cable', smooth=50, detail=True, lod=False)
		part.light ('lamp', at (0.047), aim, type='spot', colour=[1.0, 0.97, 0.90], range=300.0, umbra=30.0, penumbra=45.0)
		part.hull_box ((-0.065, -0.03, -0.065), (0.065, top, 0.065))
		part.hull_box ((-0.085, top, -0.075), (0.085, 0.14, 0.045))
		data = {'mass': 1.4, 'massRule': 'a 60 W lamp head 0.9 kg + fork and foot 0.5 kg', 'cg': [0, 0.06, 0]}
	elif kind == 'beacon':
		top = base_plate (part, 0.10, 0.10)
		body = [(0.040, 0.0), (0.040, 0.006), (0.033, 0.009), (0.033, 0.030), (0.036, 0.033), (0.036, 0.040), (0.029, 0.040)]
		part.add (Y (pl.lathe (body, 20), top), DARK, 'base', smooth=35, bevel=0.0008)
		part.add_high (Y (pl.bolts_on_circle (0.0365, 6, 0.006, r=0.0025, h=0.002), top), STEEL)
		# the flash tube's seat and the tube under the dome
		part.add (Y (pl.lathe ([(0.029, 0.040), (0.0, 0.040)], 20), top), REFL, 'base', smooth=50)
		part.add (Y (pl.lathe ([(0.007, 0.040), (0.007, 0.064), (0.0, 0.069)], 8), top), BULB, 'bulb', smooth=50)
		dome = [(0.029, 0.040)] + [(0.029 * math.cos (math.radians (a)), 0.050 + 0.034 * math.sin (math.radians (a))) for a in range (0, 90, 15)] + [(0.0, 0.084)]
		part.add (Y (pl.lathe (dome, 20), top), DOME, 'lens', smooth=60)
		part.light ('lamp', (0, top + 0.060, 0), (0, 1, 0), type='beacon', shape='star', colour=[1.0, 1.0, 1.0], size=0.5, falloff=0.4, period=1.2, duration=0.06)
		part.hull_box ((-0.05, -0.03, -0.05), (0.05, top, 0.05))
		part.hull_box ((-0.036, top, -0.036), (0.036, top + 0.084, 0.036))
		data = {'mass': 0.5, 'massRule': 'a flash tube, its supply and dome 0.5 kg', 'cg': [0, 0.03, 0]}
	else:
		top = base_plate (part, 0.07, 0.15, r_bolt=0.0032)
		# a saddle and the capsule on it: the forward (+z) half is the lens
		H, R = top + 0.030, 0.021
		part.add (pl.box (0.036, 0.022, 0.100, (0, top + 0.011, 0)), BODY, 'base', smooth=30, bevel=0.002)
		rear = [(0.0, -0.052), (R * 0.6, -0.049), (R * 0.92, -0.040), (R, -0.028), (R, 0.0), (R + 0.0025, 0.0), (R + 0.0025, 0.006), (R - 0.001, 0.006)]
		part.add (pl.move (pl.lathe (rear, 16), (0, H, 0)), DARK, 'base', smooth=40, bevel=0.0008)
		part.add (pl.move (pl.lathe ([(R - 0.001, 0.006), (0.0, 0.006)], 16), (0, H, 0)), REFL, 'base', smooth=50)
		part.add (pl.move (pl.lathe ([(0.006, 0.006), (0.006, 0.026), (0.0, 0.030)], 8), (0, H, 0)), BULB, 'bulb', smooth=50)
		lens = [(R - 0.001, 0.006), (R - 0.001, 0.030)] + [((R - 0.001) * math.cos (math.radians (a)), 0.030 + 0.020 * math.sin (math.radians (a))) for a in range (15, 90, 15)] + [(0.0, 0.050)]
		part.add (pl.move (pl.lathe (lens, 16), (0, H, 0)), DOME, 'lens', smooth=60)
		part.light ('lamp', (0, H, 0.028), (0, 0, 1), type='beacon', shape='diffuse', colour=[1.0, 1.0, 1.0], size=0.3, falloff=0.4, period=0)
		part.hull_box ((-0.035, -0.03, -0.075), (0.035, top, 0.075))
		part.hull_box ((-0.022, top, -0.052), (0.022, H + R, 0.050))
		data = {'mass': 0.3, 'massRule': 'a lamp and its housing 0.3 kg', 'cg': [0, 0.02, 0]}

	if not os.environ.get ('UTIL_NOBAKE'):
		away = [o for o in part.col.objects if o.type == 'MESH' and o.get ('orb_kind') in ('decal', 'plain')]
		for o in away: o.hide_render = True
		pl.bake (part, SHEET, 1024, pl._work, samples=6 if os.environ.get ('UTIL_FAST') else 24, region=REGION[kind], extrusion=0.006, ray=0.02, ao_dist=0.25)
		for o in away: o.hide_render = False
	part.hull_exempt = True
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.1, up=(0, 0, 1))
	data.update ({'inertia': 'auto', 'drag': {'cw': 0.8, 'area': 0.01}, 'structure': {'loadFactor': 15}})
	return data
