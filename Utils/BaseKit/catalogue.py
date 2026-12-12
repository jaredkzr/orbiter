#!/usr/bin/env python3
# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""The base-kit piece catalogue the game reads (Config/BaseKit/Catalogue.cfg),
made from the offline tools' records: footprints.json (each piece's box in
its own frame, x south, y up, z east [m]) and kit_lights.json (its lights).
Base builder, docs/superpowers/specs/2026-12-08-base-builder-design.md
sections 4, 7 and 9.

    PIECE <mesh>               (file name under Meshes/BaseKit, no .msh)
      NAME <display name>
      CATEGORY launch|earth|offworld|floating|hidden
      BOX lox loy loz hix hiy hiz
      GROUP <group> <variant>  (pieces made in body versions)
      LIGHT x y z  r g b  size
      PORT x y z  dx dz        (a snap point, its outward direction: kit_snaps.json)
      PAD r h scale            (a launch mount's raised pad: kit_snaps.json)
    END
    VARIANT_BODY <body> <variant>     (a body's version of the variant pieces)
    VARIANT_CLASS <SurfaceClass> <variant>  (a procedural world's, by its class)
    VARIANT_DEFAULT <variant>

    catalogue.py [--root DIR]
"""

import argparse, glob, json, os, re, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))

VARIANTS = ['moon', 'mars', 'europa', 'titan', 'callisto', 'ceres', 'mercury']
CORRIDORS = ['s4', 's8', 's16', 'bend', 'tee', 'cross', 'airlock']
GROUPS = dict ([('space_hab_', 'hab'), ('space_isru_', 'isru'), ('space_padberm_', 'padberm')]
	+ [('space_corridor_%s_' % k, 'corridor_' + k) for k in CORRIDORS])
LAUNCH = {'klc39b', 'vab', 'assembly', 'assembly_small', 'launch_mount_small', 'launch_mount_medium'}
HIDDEN = {'space_walkway_span', 'space_walkway_end'}  # (placed by the builder's walkway tool)
FLOATING = {'space_aerostat', 'space_aerostat_terminal'}

NAMES = {
	'klc39b': 'Launch complex', 'vab': 'Vehicle assembly building', 'assembly': 'Assembly hall',
	'assembly_small': 'Small assembly hall', 'control': 'Control centre', 'hangar': 'Hangar',
	'mast': 'Lightning mast', 'office': 'Office', 'radome': 'Radome', 'spheres': 'Spherical tanks',
	'tanks': 'Tanks', 'tower_grey': 'Tower (grey)', 'tower_red': 'Tower (red)', 'watertower': 'Water tower',
	'space_aerostat': 'Aerostat', 'space_aerostat_terminal': 'Aerostat terminal', 'space_comms': 'Comms dish',
	'space_dome': 'Dome', 'space_garage': 'Rover garage', 'space_greenhouse': 'Greenhouse',
	'space_massdriver': 'Mass driver', 'space_radiator': 'Radiator', 'space_radioarray': 'Radio array',
	'space_reactor': 'Reactor', 'space_solar': 'Solar array', 'space_solar_tower': 'Solar tower',
	'launch_mount_small': 'Launch mount (small)', 'launch_mount_medium': 'Launch mount (medium)',
	'space_mount_small': 'Launch mount (small)', 'space_mount_medium': 'Launch mount (medium)',
	'space_walkway_span': 'Walkway span', 'space_walkway_end': 'Walkway end',
	'klc39a': 'Launch complex 39A', 'klc39bground': 'Launch complex 39B ground', 'mlp': 'Mobile launcher',
}
GROUP_NAMES = {'hab': 'Habitat', 'isru': 'ISRU plant', 'padberm': 'Pad berm',
	'corridor_s4': 'Corridor 4 m', 'corridor_s8': 'Corridor 8 m', 'corridor_s16': 'Corridor 16 m',
	'corridor_bend': 'Corridor bend', 'corridor_tee': 'Corridor T', 'corridor_cross': 'Corridor cross',
	'corridor_airlock': 'Corridor airlock'}

# The variant pieces' version for the solar system's bodies with a solid
# surface (closest by surface type: icy moons europa, dark icy callisto,
# small dark rocky ceres, hot rocky mercury); procedural worlds by their
# SurfaceClass; anything else moon
BODIES = {
	'Moon': 'moon', 'Mars': 'mars', 'Europa': 'europa', 'Titan': 'titan', 'Callisto': 'callisto',
	'Ceres': 'ceres', 'Mercury': 'mercury',
	'Venus': 'mercury', 'Io': 'mercury',
	'Phobos': 'ceres', 'Deimos': 'ceres', 'Vesta': 'ceres',
	'Ganymede': 'callisto', 'Iapetus': 'callisto', 'Umbriel': 'callisto', 'Nereid': 'callisto', 'Proteus': 'callisto',
	'Enceladus': 'europa', 'Mimas': 'europa', 'Tethys': 'europa', 'Dione': 'europa', 'Rhea': 'europa',
	'Hyperion': 'europa', 'Ariel': 'europa', 'Titania': 'europa', 'Oberon': 'europa', 'Miranda': 'europa',
	'Triton': 'europa',
}
CLASSES = {'Rock': 'moon', 'Ocean': 'europa', 'Ice': 'europa', 'Desert': 'mars', 'Lava': 'mercury', 'Gas': 'moon'}
DEFAULT = 'moon'


def display (key):
	for pre, g in GROUPS.items ():
		if key.startswith (pre): return '%s (%s)' % (GROUP_NAMES[g], key[len (pre):].capitalize ())
	if key in NAMES: return NAMES[key]
	words = key.replace ('space_', '').replace ('_', ' ').split ()
	return ' '.join (w.capitalize () for w in words)


def category (key, has_box):
	if not has_box or key in HIDDEN: return 'hidden'
	if key in LAUNCH: return 'launch'
	if key in FLOATING: return 'floating'
	if key.startswith ('space_'): return 'offworld'
	return 'earth'


def num (v):
	s = '%.10g' % v  # (full precision: the lights are placed as kitlights.py places them)
	return '0' if s == '-0' else s


def build (root):
	foot = json.load (open (os.path.join (root, 'Utils', 'BaseKit', 'footprints.json')))
	lights = json.load (open (os.path.join (root, 'Utils', 'BaseKit', 'kit_lights.json')))
	meshes = {os.path.splitext (os.path.basename (p))[0].lower (): os.path.splitext (os.path.basename (p))[0]
		for p in glob.glob (os.path.join (root, 'Meshes', 'BaseKit', '*.msh'))}
	foot = {k.lower (): v for k, v in foot.items ()}
	lights = {k.lower (): v for k, v in lights.items ()}
	snaps_path = os.path.join (root, 'Utils', 'BaseKit', 'kit_snaps.json')
	snaps = {k.lower (): v for k, v in (json.load (open (snaps_path)) if os.path.exists (snaps_path) else {}).items ()}
	keys = sorted (set (foot) | set (lights))
	missing = [k for k in keys if k not in meshes]
	if missing:
		sys.exit ('catalogue.py: no mesh in Meshes/BaseKit for: ' + ', '.join (missing))
	out = ['; Base-kit piece catalogue - generated by Utils/BaseKit/catalogue.py from\n',
		'; footprints.json, kit_lights.json and kit_snaps.json. Do not edit by hand.\n']
	for k in keys:
		if k.endswith ('_ground') or k.endswith ('_tubes'): continue
		box = foot.get (k)
		out.append ('PIECE %s\n' % meshes[k])
		out.append ('  NAME %s\n' % display (k))
		out.append ('  CATEGORY %s\n' % category (k, box is not None))
		if box:
			out.append ('  BOX %s\n' % ' '.join (num (v) for v in box['lo'] + box['hi']))
		for pre, g in GROUPS.items ():
			if k.startswith (pre): out.append ('  GROUP %s %s\n' % (g, k[len (pre):]))
		for (x, y, z), (r, g_, b), size in lights.get (k, []):
			out.append ('  LIGHT %s %s %s  %s %s %s  %s\n' % tuple (num (v) for v in (x, y, z, r, g_, b, size)))
		for pt in snaps.get (k, {}).get ('ports', []):
			out.append ('  PORT %s %s %s  %s %s\n' % tuple (num (v) for v in pt))
		if 'pad' in snaps.get (k, {}):
			out.append ('  PAD %s %s %s\n' % tuple (num (v) for v in snaps[k]['pad']))
		out.append ('END\n')
	for body, v in sorted (BODIES.items ()): out.append ('VARIANT_BODY %s %s\n' % (body, v))
	for cls, v in sorted (CLASSES.items ()): out.append ('VARIANT_CLASS %s %s\n' % (cls, v))
	out.append ('VARIANT_DEFAULT %s\n' % DEFAULT)
	return ''.join (out)


def main ():
	ap = argparse.ArgumentParser (description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument ('--root', default=ROOT)
	a = ap.parse_args ()
	text = build (a.root)
	path = os.path.join (a.root, 'Config', 'BaseKit', 'Catalogue.cfg')
	os.makedirs (os.path.dirname (path), exist_ok=True)
	open (path, 'w').write (text)
	print ('%s: %d pieces' % (path, text.count ('\nPIECE ')))


if __name__ == '__main__':
	main ()
