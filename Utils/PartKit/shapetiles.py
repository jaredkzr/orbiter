#!/usr/bin/env python3
# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""[shape-edit] The bin's tile pictures of the shape starters (design 5, 3; M4b):
Parts/Shapes/pictures/<shape>_<starter>.jpg, 256 x 256, each starter rendered in the game as the kit
parts' tiles are (partshow.py: one Orbiter run per picture, offscreen, under the lock). The M4a starters
stand on their axis; [r19] design 19's airframe templates (task 5.1: the bin's "Airframe" group) lie as
they sit on a ship, on their belly (a wing flat, a tail fin standing on its root).

    shapetiles.py [--build DIR] [--tool ShapeGenTool] [name ...]
"""

import argparse, json, os, shutil, subprocess, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
import kitread as kr
import partshow as ps

# the M4a starters' tiles: stood on their axis, as they were first rendered
UPRIGHT = {'loft_tube', 'loft_tapered', 'loft_body', 'loft_capsule', 'panel_wing', 'panel_delta', 'panel_tail', 'panel_canard',
	'revolution_ogive', 'revolution_cone', 'revolution_adapter', 'revolution_dome', 'fairing_f30', 'fairing_f20', 'plate_deck', 'plate_beam', 'plate_pylon'}
# [r19] tails: turned up on their root (the panel's span, +x, up: rot z 90)
FINS = {'panel_fin', 'panel_dg_tipfins'}
# [r19] noses: turned about (rot y 180) to show their point; the camera's stand-off (in sizes) per tile
NOSES = {'loft_dg_nose', 'loft_blunt_nose', 'loft_pointed_nose'}
STANDOFF = {'panel_fin': 1.7, 'panel_dg_tipfins': 1.7, 'loft_dg_nose': 1.4, 'loft_blunt_nose': 1.4, 'loft_pointed_nose': 1.4,
	'revolution_ext_tank': 0.7, 'revolution_srb': 0.7}

def bounds (lo, hi, fin, nose=False):
	"""a box's bounds turned by rot z 90 (+x to +y), by rot y 180, or not"""
	if fin: return [-hi[1], lo[0], lo[2]], [-lo[1], hi[0], hi[2]]
	if nose: return [-hi[0], lo[1], -hi[2]], [-lo[0], hi[1], -lo[2]]
	return lo, hi

def main ():
	ap = argparse.ArgumentParser (description=__doc__.split ('\n')[0])
	ap.add_argument ('names', nargs='*')
	ap.add_argument ('--build', default=os.path.join (ROOT, 'out', 'build', 'cpu'))
	ap.add_argument ('--tool')
	ap.add_argument ('--out', default=os.path.join (ROOT, 'out', 'partkit-work', 'shapetiles'))
	a = ap.parse_args ()
	from PIL import Image
	if not ps.mem_ok (): raise SystemExit ('less than 6 GB of memory available: not starting Orbiter')
	tool = a.tool or os.path.join (a.build, 'ShapeGenTool')
	os.makedirs (a.out, exist_ok=True)
	pdir = os.path.join (ROOT, 'Parts', 'Shapes', 'pictures')
	os.makedirs (pdir, exist_ok=True)
	work = os.path.join (a.out, 'starters')
	shutil.rmtree (work, ignore_errors=True)
	subprocess.check_call ([tool, 'starters', work], stdout=subprocess.DEVNULL)
	entries = json.load (open (os.path.join (work, 'shapes.json')))
	tv = os.path.join (a.build, 'TestVessels')
	for e in entries:
		name = '%s_%s' % (e['shape'], e['starter'])
		if a.names and name not in a.names: continue
		cls = 'ShapeTile_' + name
		vdir = os.path.join (tv, cls)
		shutil.rmtree (vdir, ignore_errors=True)
		os.makedirs (os.path.join (vdir, 'gen'))
		shutil.copy (os.path.join (work, e['mesh'] + '.msh'), os.path.join (vdir, 'gen'))
		upright, fin, nose = name in UPRIGHT, name in FINS, name in NOSES
		lo, hi = bounds (*kr.read_msh_bounds (os.path.join (vdir, e['mesh'] + '.msh')), fin, nose)
		h = hi[2] - lo[2]
		w = max (hi[0] - lo[0], hi[1] - lo[1])
		mid = [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2]
		r = max (3.0, w)
		sink = 5e5 * 9.81 / (3 * 4e7)
		if upright: floor = [[r * x, r * y, lo[2] - sink] for x, y in ((0, 1), (0.866, -0.5), (-0.866, -0.5))]
		else: # [r19] (on its belly: the floor under its lowest point, y)
			w = max (hi[0] - lo[0], hi[2] - lo[2])
			h = hi[1] - lo[1]
			r = max (3.0, w / 2)
			floor = [[r * x, lo[1] - mid[1] - sink, r * z] for x, z in ((0, 1), (-0.866, -0.5), (0.866, -0.5))]   # (front, left, right: y up)
		part = {'id': 'part', 'parent': 'base', 'mesh': e['mesh'], 'mass': e['mass'], 'collision': {'hulls': e['hulls']}}
		if fin: part['rot'] = [0, 0, 90]
		if nose: part['rot'] = [0, 180, 0]
		if not upright: part['pos'], mid = [-mid[0], -mid[1], -mid[2]], [0, 0, 0]   # ([r19] its middle at the ship's centre, where the camera looks)
		d = {'format': 1, 'class': cls, 'meta': {'title': 'Shape tile ' + name}, 'size': round (max (h, w) / 2 * STANDOFF.get (name, 1.0), 2),   # (the camera stands off in sizes)
			'parts': [{'id': 'base', 'mass': 5e5, 'cg': mid, 'inertia': [10, 10, 10]}, part],
			'gear': {'sets': [{'id': 'floor', 'points': [{'pos': p, 'stiffness': 4e7, 'damping': 4e6, 'mu': 3, 'muLng': 3} for p in floor]}]},
			'cockpit': {'camera': {'pos': [0, 0, 0]}}}
		for k in range (1, e.get ('copies', 1)):   # (a fairing: all its petals, turned copies)
			d['parts'].append ({'id': 'petal%d' % (k + 1), 'parent': 'base', 'mesh': e['mesh'], 'mass': e['mass'], 'rot': [0, 0, 360.0 * k / e['copies']], 'collision': {'hulls': e['hulls']}})
		with open (os.path.join (vdir, 'vessel.def'), 'w') as f: json.dump (d, f, indent=1)
		png = ps.run (a.build, cls, [('tile_' + name, ps.TILE_VIEW)], max (h, w), [], a.out, '51981.6008401528',
			(153.89 + 180.0 + ps.TILE_VIEW[1] + 40.0) % 360.0, 120, size=(768, 768))[0]
		shutil.rmtree (vdir, ignore_errors=True)
		if png: Image.open (png).convert ('RGB').resize ((256, 256), Image.LANCZOS).save (os.path.join (pdir, name + '.jpg'), quality=88)

if __name__ == '__main__':
	main ()
