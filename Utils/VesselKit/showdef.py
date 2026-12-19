# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""A plain test vessel showing a hull's mesh with its animations, for pictures in the game before the
vessel's own module uses the mesh:

    python3 Utils/VesselKit/showdef.py <hull.json> <build dir>     -> <build>/TestVessels/<Name>Show/vessel.def

partshow.py ship <Name>Show --line "ANIM bay 1 OPEN" ... then poses it."""

import json, os, sys

def main ():
	hull, build = sys.argv[1:3]
	H = json.load (open (hull))
	cls = H['name'] + 'Show'
	g = H['gear']
	pts = []
	for key, xs in (('nose', (0,)), ('main', (1, -1))):
		x, y, z = g[key]['pos']
		for s in xs: pts.append ([x * s, round (y - g[key]['wheel'], 3), z])
	d = {'format': 1, 'class': cls, 'meta': {'title': H['name'] + ' hull (pictures)'}, 'size': 10.0,
		'parts': [{'id': 'hull', 'mesh': H['mesh'], 'mass': 15000, 'inertia': [15.5, 22.1, 7.7]}],
		'gear': {'sets': [{'id': 'gear', 'points': [{'pos': p, 'stiffness': 1e6, 'damping': 1e5, 'mu': 3, 'muLng': 3} for p in pts]}]},
		'animations': [{'id': a, 'duration': 4.0, 'components': [{'id': '%s%d' % (a, i), 'part': 'hull', 'groups': c['groups'], 'type': 'rotate',
			'ref': c['ref'], 'axis': c['axis'], 'angle': c['angle'], 'range': [0, 1]} for i, c in enumerate (cs)]} for a, cs in H['anims'].items ()],
		'cockpit': {'camera': {'pos': [0, 1.5, 7.0]}}}
	out = os.path.join (build, 'TestVessels', cls)
	os.makedirs (out, exist_ok=True)
	json.dump (d, open (os.path.join (out, 'vessel.def'), 'w'), indent=1)
	print (os.path.join (out, 'vessel.def'))

if __name__ == '__main__':
	main ()
