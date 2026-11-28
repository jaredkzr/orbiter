# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Reading the kit's part files (Parts/<Kit>/<type>.part) and turning a part
into vessel.def pieces, as the editor's catalogue will (design 5, 2.7): used
by the review tool (partshow.py), the pilot ship's generator (pilotdef.py)
and the validator. No dependencies."""

import json, math, os

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))

def load (ptype, root=ROOT, kit='Stock'):
	with open (os.path.join (root, 'Parts', kit, ptype + '.part')) as f: return json.load (f)

def entry (ptype, size, look=None, root=ROOT, kit='Stock'):
	"""a size's entry with the look's values chosen: (type-level dict, entry)"""
	t = load (ptype, root, kit)
	for s in t['sizes']:
		if s['id'] != size: continue
		e = dict (s)
		if 'perLook' in e:
			look = look or next (iter (t['looks']))
			for k in e['perLook']: e[k] = e[k][look]
		e['look'] = look
		return t, e
	raise KeyError ('%s has no size %s' % (ptype, size))

def mesh_by_name (name, root=ROOT, kit='Stock'):
	"""(type, size id, look) of a kit mesh name such as tank_30x06_p"""
	pdir = os.path.join (root, 'Parts', kit)
	for f in sorted (os.listdir (pdir)):
		if not f.endswith ('.part'): continue
		t = load (f[:-5], root, kit)
		for s in t['sizes']:
			m = s['mesh']
			for look, mn in (m.items () if isinstance (m, dict) else [(None, m)]):
				if mn.split ('/')[-1] == name: return t['type'], s['id'], look
	raise KeyError (name)

def rot_matrix (rot):
	"""a part's rot [deg] as the definition reads it: R = Rz Ry Rx (numbers as right-handed)"""
	rx, ry, rz = [math.radians (a) for a in rot]
	cx, sx, cy, sy, cz, sz = math.cos (rx), math.sin (rx), math.cos (ry), math.sin (ry), math.cos (rz), math.sin (rz)
	Rx = [[1, 0, 0], [0, cx, -sx], [0, sx, cx]]; Ry = [[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]; Rz = [[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]]
	mul = lambda A, B: [[sum (A[i][k] * B[k][j] for k in range (3)) for j in range (3)] for i in range (3)]
	return mul (Rz, mul (Ry, Rx))

def place (pos, rot, p):
	R = rot_matrix (rot)
	return [round (pos[i] + sum (R[i][j] * p[j] for j in range (3)), 5) for i in range (3)]

def turn (rot, v):
	R = rot_matrix (rot)
	return [round (sum (R[i][j] * v[j] for j in range (3)), 6) for i in range (3)]

def def_part (pid, t, e, pos=(0, 0, 0), rot=(0, 0, 0), attach=None, extra=None):
	"""a vessel.def part from a kit entry: the kit's mesh by name, a copy of its mass, nodes and hulls"""
	p = {'id': pid, 'mesh': e['mesh']}
	if attach: p['attach'] = attach
	if any (pos): p['pos'] = [round (c, 5) for c in pos]
	if any (rot): p['rot'] = list (rot)
	p['mass'] = e['mass']
	if 'cg' in e: p['cg'] = e['cg']
	p['inertia'] = e.get ('inertia', 'auto')
	p['collision'] = {'hulls': e['hulls']}
	if e.get ('nodes'): p['nodes'] = [{k: n[k] for k in ('id', 'pos', 'dir', 'up', 'size') if k in n} for n in e['nodes']]
	if 'drag' in e: p['drag'] = e['drag']
	if 'structure' in e: p['structure'] = e['structure']
	p['kit'] = {'type': 'Stock/' + t['type'], 'size': e['id'], 'version': t['version']}
	if e.get ('look'): p['kit']['look'] = e['look']
	if extra: p.update (extra)
	return p

def def_animation (aid, pid, anim, **keys):
	"""a part's animation as a definition's (its components moving the part pid's groups)"""
	comps = []
	for c in anim['components']:
		d = {'id': c['id'], 'part': pid, 'groups': c['groups'], 'type': c['type']}
		if c['type'] == 'rotate': d.update (ref=c['ref'], axis=c['axis'], angle=c['angle'])
		elif c['type'] == 'scale': d.update (ref=c['ref'], scale=c['scale'])   # [kit-structure]
		else: d.update (shift=c['shift'])
		d['range'] = c['range']
		if 'parent' in c: d['parent'] = c['parent']
		comps.append (d)
	a = {'id': aid}
	a.update (keys)
	a['components'] = comps
	return a

def read_msh_bounds (path):
	"""(lo, hi) of a mesh file's vertices"""
	lo, hi = [1e30] * 3, [-1e30] * 3
	with open (path, encoding='latin-1') as f:
		lines = f.read ().split ('\n')
	i = 0
	while i < len (lines):
		l = lines[i]
		if l.startswith ('GEOM'):
			nv, nt = [int (x) for x in l.split (';')[0].split ()[1:3]]
			for k in range (i + 1, i + 1 + nv):
				x, y, z = [float (c) for c in lines[k].split ()[:3]]
				for a, c in enumerate ((x, y, z)): lo[a] = min (lo[a], c); hi[a] = max (hi[a], c)
			i += nv + nt
		i += 1
	return lo, hi
