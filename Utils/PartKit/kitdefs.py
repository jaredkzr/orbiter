# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""What the stock parts kit's tools share (no Blender, no numpy needed):
the diameter ladder, the standard joint ring, the shared materials, the
decal sheet's layout, the triangle budgets, the engine families.

Design: out/vessel-format/design5/DESIGN.md section 2.3. Read by the
builders (partlib.py, in Blender), the texture maker (mattex.py), the
validator (part_check.py) and written out for the game and the shape
generators as Parts/Stock/rings.json (partkit.py).
"""

KIT = 'Stock'
VERSION = 1

# round parts: the diameters [m] and their number of sides (shared with the
# shape generators, so silhouettes agree at a joint)
LADDER = [0.6, 0.9, 1.3, 2.0, 3.0, 4.0, 5.0]

def sides (diameter):
	return 48 if diameter <= 1.3 + 1e-6 else 64 if diameter <= 3.0 + 1e-6 else 96

# The standard joint ring: every stack node of every part ends in this
# section, turned about the axis with the diameter's number of sides. Points
# are (dr, dz): dr outwards from the skin line (the nominal radius), dz back
# from the joint plane into the part; in order from the flange's inner edge,
# across its face in the joint plane, up the lip to the skin. Two rings
# meeting show a banded field joint with a bolt row on each lip.
RING_PROFILE = [(-0.060, 0.025), (-0.060, 0.0), (0.014, 0.0), (0.014, 0.044), (0.0, 0.052), (0.0, 0.070)]
RING_BOLT_DZ = 0.022     # the bolt row on the lip, from the joint plane

def ring_bolts (diameter):
	"""bolts on a ring's lip: one every other side, on the facets' middles"""
	return sides (diameter) // 2

def rings_table ():
	return {
		'version': VERSION,
		'profile': [list (p) for p in RING_PROFILE],
		'boltHeight': RING_BOLT_DZ,
		'material': 'kit_metal',
		'diameters': [{'diameter': d, 'sides': sides (d), 'bolts': ring_bolts (d)} for d in LADDER],
	}

# shared materials: tileable, in world units; every one TILE metres at TEXELS
# px (512 texels per metre)
TILE = 2.0
TEXELS = 1024
DENSITY = TEXELS / TILE
MATERIALS = [
	'kit_skin',       # painted skin: weld seams, rivet rows (white: tinted by the mesh material)
	'kit_foam',       # sprayed foam insulation
	'kit_stiffened',  # hat-stringer skin (skirts, intertanks), painted
	'kit_nozzle',     # brazed-tube nozzle wall
	'kit_metal',      # machined metal
	'kit_tiles',      # thermal tiles
	'kit_blanket',    # quilted insulation blanket
	'kit_composite',  # dark composite
]
# plain surfaces the baked family sheets are made from (not shipped: PNG only,
# in the work folder)
BASES = ['base_paint', 'base_metal', 'base_steel', 'base_foil', 'base_cloth', 'base_composite', 'base_ablator', 'base_tubes', 'base_rubber']

# the decal sheet: name: (x, y, w, h) [px, top-left origin] on DECAL_SIZE, and
# for sizing a quad the height the mark is meant to have [m] (None: any)
DECAL_SIZE = (2048, 1024)
DECALS = {
	'flag_us': (8, 8, 304, 160), 'flag_jp': (328, 8, 240, 160), 'flag_de': (584, 8, 256, 160), 'flag_fr': (856, 8, 240, 160),
	'flag_it': (1112, 8, 240, 160), 'flag_gb': (1368, 8, 320, 160), 'flag_in': (1704, 8, 240, 160),
	'txt_lox': (8, 184, 200, 80), 'txt_rp1': (216, 184, 232, 80), 'txt_lh2': (456, 184, 200, 80), 'txt_vent': (664, 184, 240, 80),
	'txt_nostep': (912, 184, 400, 80), 'txt_caution': (1320, 184, 400, 80), 'txt_fill': (1728, 184, 200, 80),
	'txt_rescue': (8, 280, 480, 144), 'arrow': (504, 280, 240, 96), 'arrow_w': (760, 280, 240, 96),
	'txt_drain': (1016, 280, 280, 80), 'txt_hatch': (1304, 280, 280, 80), 'txt_dock': (1592, 280, 240, 80),
	'black': (1848, 280, 64, 64), 'red': (1920, 280, 64, 64), 'white': (1848, 352, 64, 64), 'grey': (1920, 352, 64, 64),
	'hazard': (8, 440, 1024, 64),        # tileable along u
	'checker': (1048, 440, 256, 128),
	'soot_band': (8, 520, 1024, 240),    # tileable along u; ragged towards the top
	'frost_band': (8, 776, 1024, 240),   # tileable along u; ragged towards the bottom
	'soot_streak': (1320, 440, 224, 576), 'frost_streak': (1560, 440, 224, 576), 'stain': (1800, 440, 240, 240),
	'scorch': (1048, 584, 256, 432),
}

def decal_uv (name):
	"""(u0, v0, u1, v1), v down (the .msh's), half a texel inside"""
	x, y, w, h = DECALS[name]
	W, H = DECAL_SIZE
	return ((x + 0.5) / W, (y + 0.5) / H, (x + w - 0.5) / W, (y + h - 0.5) / H)

# The kit's finish (the M1 review): factory clean. Baked zones get no crevice
# dirt and no edge wear (partlib ignores a zone's dirt and wear); engines keep
# their heat tint; no soot, stain or scorch decals. Baked occlusion stays, as
# shading, at this strength.
FACTORY_CLEAN = True
BAKED_AO = 0.55
# a 2048 family sheet's smoothness and metalness maps are written at this size
SHEET_MAP_SIZE = 1024

# triangle budgets by class (2.3.2)
BUDGET = {'small': (300, 5000), 'medium': (2000, 15000), 'hero': (8000, 30000)}   # (medium: 15 000 since the M1 review)
MAX_GROUP_VERTICES = 65000

# engine families (decision 3): Isp at sea level and in vacuum [s], throttle
# range, plume type (the Vulkan client's), thrust to weight of the engine
G0 = 9.80665
FAMILIES = {
	'kerosene': {'title': 'Kerosene', 'ispSl': 300, 'ispVac': 340, 'throttle': [0.4, 1.0], 'plume': 'kerolox', 'twr': 110, 'propellant': 'kerosene'},
	'hydrogen': {'title': 'Hydrogen', 'ispSl': 380, 'ispVac': 450, 'throttle': [0.3, 1.0], 'plume': 'hydrolox', 'twr': 60, 'propellant': 'hydrogen'},
	'solid': {'title': 'Solid', 'ispSl': 240, 'ispVac': 270, 'throttle': [1.0, 1.0], 'plume': 'solid', 'twr': None, 'propellant': 'solid'},
	'fusion': {'title': 'Fusion (fictional)', 'fictional': True, 'ispSl': 4000, 'ispVac': 4000, 'throttle': [0.0, 1.0], 'plume': 'plasma', 'twr': 25, 'propellant': 'fusion'},
	# a Hall thruster (a flight one today: about 1 N at 1800 s on 20 kW); the plume is given, the client's guess
	# (Isp >= 15 km/s) misses it; electrical power is not simulated yet
	'electric': {'title': 'Electric (Hall)', 'ispSl': 100, 'ispVac': 1800, 'throttle': [0.02, 1.0], 'plume': 'ion', 'twr': 0.001, 'propellant': 'krypton'},
}
# propellant kinds: mean bulk density of the loaded mix [kg/m3]
PROPELLANTS = {'kerosene': 1030.0, 'hydrogen': 360.0, 'fusion': 75.0, 'attitude': 1000.0}
PROPELLANTS['solid'] = 1750.0     # a cast grain (the solid booster's case is its own tank)
PROPELLANTS['krypton'] = 675.0    # supercritical krypton at 150 bar, 300 K (NIST WebBook: 674.70 kg/m3)
# attitude jets (RCS blocks, single jets, a pod's own): not an engine family; they burn the attitude propellant
# of their own tanks (a pod's, the attitude-propellant bottle)
ATTITUDE = {'title': 'Attitude jets', 'isp': 220, 'thrust': 400.0, 'plume': 'rcs', 'propellant': 'attitude'}
