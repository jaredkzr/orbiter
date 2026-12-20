# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Write the DG-V model as Orbiter meshes and its hinges and hardpoints as JSON (run inside Blender).

    import dgv_export
    dgv_export.export_msh ('/path/dgv.msh')                          everything closed, gear down
    dgv_export.export_msh ('/path/dgv_open.msh', {'bay': 1, ...})    posed (pictures)
    dgv_export.export_json ('/path/hinges.json')

Or without the GUI:  blender -b dgv.blend -P dgv_export.py -- <out dir>

Each object of the DGV collection is one mesh group, in name order (the hull first); modifiers are
applied. Blender's (x, y, z) is written as Orbiter's (x, z, y)."""

import json, math, os, sys
import bpy
from mathutils import Vector

HERE = os.path.dirname (os.path.abspath (__file__))
for p in (HERE, os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh'))):
	if p not in sys.path: sys.path.insert (0, p)
import dgv_lib as L
import orbiter_msh as om

COLLECTION = 'DGV'
POSES = {
	'closed': {'gear': 1},
	'flight': {'gear': 0},
	'open':   {'gear': 1, 'bay': 1, 'radiator': 1, 'nose': 1, 'hatch': 1},
	'all':    {'gear': 1, 'bay': 1, 'radiator': 1, 'nose': 1, 'hatch': 1, 'brake': 1, 'retro': 1, 'hover': 1, 'elevonR': 1, 'elevonL': 0.4, 'rudderR': 1, 'rudderL': 1},
}
FIRST = ['Hull', 'HullTps', 'Windscreen']

def _order (col):
	obs = [o for o in col.all_objects if o.type == 'MESH']
	obs.sort (key=lambda o: (FIRST.index (o.name) if o.name in FIRST else len (FIRST), o.name))
	for i, o in enumerate (obs):
		o["orb_index"] = i; o["orb_label"] = o.name
	return obs

def _canonical (g):
	"""the same group with its vertices and triangles in a fixed order (Blender's own order of new
	geometry is not the same from run to run), so that two builds write the same bytes"""
	key = [tuple (round (c, 4) for c in v) for v in g.vtx]
	order = sorted (range (len (g.vtx)), key=lambda i: key[i])
	new = {old: k for k, old in enumerate (order)}
	g.vtx = [g.vtx[i] for i in order]
	tris = []
	for t in g.tri:
		t = [new[i] for i in t]
		k = t.index (min (t))
		tris.append (tuple (t[k:] + t[:k]))
	g.tri = sorted (tris)

def export_msh (path, states=None):
	col = bpy.data.collections[COLLECTION]
	obs = _order (col)
	for o in obs:
		if len (o.data.materials) != 1: raise ValueError ('%s: %d materials' % (o.name, len (o.data.materials)))
	L.pose (states if states is not None else POSES['closed'])
	os.makedirs (os.path.dirname (path), exist_ok=True)
	m = om.export_msh (path, col)
	for g in m.groups: _canonical (g)
	om.write_msh (path, m)
	L.pose (POSES['closed'])
	nt = sum (len (g.tri) for g in m.groups); nv = max (len (g.vtx) for g in m.groups)
	return {'groups': len (m.groups), 'triangles': nt, 'maxVertices': nv}

def bounds ():
	lo = Vector ((1e9, 1e9, 1e9)); hi = -lo
	dg = bpy.context.evaluated_depsgraph_get ()
	for o in bpy.data.collections[COLLECTION].all_objects:
		if o.type != 'MESH': continue
		for v in o.data.vertices:
			p = L.B (o.matrix_world @ v.co)
			for i in range (3): lo[i] = min (lo[i], p[i]); hi[i] = max (hi[i], p[i])
	return [round (c, 3) for c in lo], [round (c, 3) for c in hi]

def export_json (path, info=None):
	"""the hinges (per animation, with the groups each moves) and the hardpoints"""
	col = bpy.data.collections[COLLECTION]
	anims = {}
	for o in sorted (col.all_objects, key=lambda o: o.name):
		if "dgv_anim" not in o: continue
		key = (tuple (o["dgv_ref"]), tuple (o["dgv_axis"]), o["dgv_angle"], o.get ("dgv_parent", ''))
		comps = anims.setdefault (o["dgv_anim"], {})
		c = comps.get (key)
		if c is None:
			c = comps[key] = {'groups': [], 'ref': list (o["dgv_ref"]), 'axis': list (o["dgv_axis"]), 'angle': o["dgv_angle"], 'modelledAt': o["dgv_rest"]}
			if "dgv_parent" in o: c['parent'] = o["dgv_parent"]
			if "dgv_t" in o: c['t'] = list (o["dgv_t"])
			if "dgv_range" in o: c['range'] = list (o["dgv_range"])
			if "dgv_close" in o: c['closes'] = list (o["dgv_close"])
		c['groups'].append (o.name)
	L.pose (POSES['closed'])
	lo, hi = bounds ()
	out = {
		'notes': ["Orbiter frame: x right, y up, z forward; metres; origin at the centre of mass.",
		          "Hinges: the angle turns right-handed about the axis in these coordinates as written (as hulllib.rotate does), from state 0 to 1.",
		          "modelledAt: the state the groups are modelled at (the gear is modelled down = 1; everything else closed = 0).",
		          "closes: the groups turn back to 0 over this state range (the main wheel doors shut again behind the lowered legs).",
		          "parent: this hinge rides on the named group's hinge (the radiator's second panel)."],
		'bounds': {'min': lo, 'max': hi},
		'anims': {k: list (v.values ()) for k, v in sorted (anims.items ())},
	}
	if info: out.update (info)
	with open (path, 'w') as f: json.dump (out, f, indent=1, sort_keys=True); f.write ('\n')
	return out

if __name__ == '__main__':
	out = sys.argv[sys.argv.index ('--') + 1] if '--' in sys.argv else HERE
	for name, st in POSES.items ():
		print (name, export_msh (os.path.join (out, 'dgvg_%s.msh' % name), st))
