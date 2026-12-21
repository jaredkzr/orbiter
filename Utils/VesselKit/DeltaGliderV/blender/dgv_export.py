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
import dgv_struct as ST
import orbiter_msh as om

COLLECTION = 'DGV'
POSES = {
	'game':   {},             # (every animation at 0, gear up: the mesh the vessel loads, its animations' default state)
	'closed': {'gear': 1},
	'flight': {'gear': 0},
	'open':   {'gear': 1, 'bay': 1, 'radiator': 1, 'nose': 1, 'hatch': 1},
	'dock':   {'gear': 0, 'nose': 1},
	'all':    {'gear': 1, 'bay': 1, 'radiator': 1, 'nose': 1, 'hatch': 1, 'brake': 1, 'retro': 1, 'hover': 1, 'elevonR': 1, 'elevonL': 0.4, 'rudderR': 1, 'rudderL': 1},
}
FIRST = ['Hull', 'HullTps']
LAST = ['Glass']          # (see-through: drawn after what is behind it)

def _order (col):
	obs = [o for o in col.all_objects if o.type == 'MESH']
	obs.sort (key=lambda o: (FIRST.index (o.name) if o.name in FIRST else len (FIRST) + (o.name in LAST), o.name))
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
		if "dgv_anim" not in o or "dgv_chain" in o: continue
		comps = anims.setdefault (o["dgv_anim"], {})
		if "dgv_shift" in o:
			key = (tuple (o["dgv_shift"]), tuple (o.get ("dgv_t", ())))
			c = comps.get (key)
			if c is None:
				c = comps[key] = {'groups': [], 'shift': list (o["dgv_shift"]), 'modelledAt': o["dgv_rest"]}
				if "dgv_t" in o: c['t'] = list (o["dgv_t"])
			c['groups'].append (o.name)
			continue
		key = (tuple (o["dgv_ref"]), tuple (o["dgv_axis"]), o["dgv_angle"], o.get ("dgv_parent", ''))
		c = comps.get (key)
		if c is None:
			c = comps[key] = {'groups': [], 'ref': list (o["dgv_ref"]), 'axis': list (o["dgv_axis"]), 'angle': o["dgv_angle"], 'modelledAt': o["dgv_rest"]}
			if "dgv_parent" in o: c['parent'] = o["dgv_parent"]
			if "dgv_t" in o: c['t'] = list (o["dgv_t"])
			if "dgv_range" in o: c['range'] = list (o["dgv_range"])
			if "dgv_close" in o: c['closes'] = list (o["dgv_close"])
		c['groups'].append (o.name)
	links = {}          # the jacks and braces: every group with the steps of its motion
	for o in sorted (col.all_objects, key=lambda o: o.name):
		if "dgv_chain" in o: links.setdefault (o["dgv_anim"], []).append ({'group': o.name, 'steps': json.loads (o["dgv_chain"])})
	L.pose (POSES['closed'])
	lo, hi = bounds ()
	out = {
		'notes': ["Orbiter frame: x right, y up, z forward; metres; origin at the centre of mass.",
		          "Hinges: the angle turns right-handed about the axis in these coordinates as written (as hulllib.rotate does), from state 0 to 1.",
		          "modelledAt: the state the groups are modelled at (the gear is modelled down = 1; everything else closed = 0).",
		          "closes: the groups turn back to 0 over this state range (the main wheel doors shut again behind the lowered legs).",
		          "parent: this hinge rides on the named group's hinge (the radiator's second panel).",
		          "shift: the groups slide by this vector from state 0 to 1 instead of turning (the docking collar).",
		          "t: the part moves over this range of the animation's state (0..1) only.",
		          "links: the jacks and folding braces: each group's motion as steps, every one riding on the step before: a turn about ref and axis to deg at the states t, or a slide along dir to m [m] at the states t (linear between; as the groups stand at state 0).",
		          "lamps: the lamps' places and the way they point (gear down for the lamps on the nose leg), the circuit that switches them and the lens group.",
		          "meshGroups: the mesh's groups in order (their indices in the .msh files export_msh writes)."],
		'bounds': {'min': lo, 'max': hi},
		'anims': {k: list (v.values ()) for k, v in sorted (anims.items ())},
		'links': links,
		'meshGroups': [o.name for o in _order (col)],
	}
	if info: out.update (info)
	with open (path, 'w') as f: json.dump (out, f, indent=1, sort_keys=True); f.write ('\n')
	return out

DAMAGE_HEADER = """; Structure of the DeltaGlider V (see README.txt): written by Utils/VesselKit/DeltaGliderV/blender/dgv_export.py
; for the hull modelled in Blender (dgv_struct.py has the design). Do not edit by hand.
;
; The parts follow the airframe's joints, on the structure's cell boundaries (0.4 m). Each is convex and none
; lies inside another, as a piece of debris has one convex hull per part. The skin runs across the joints (it
; is torn there); frames stand 0.36 m inside each joint; tanks, the cabin's pressure shell and the reactors'
; containment vessels end short of the joints and are never cut.
; The core part is the centre body (the bay section, at the centre of mass).
LOADFACTOR 12
"""

def group_index ():
	return {o.name: i for i, o in enumerate (_order (bpy.data.collections[COLLECTION]))}

def export_damage (path):
	"""Config/Damage/<class>.cfg for the mesh as export_msh writes it"""
	os.makedirs (os.path.dirname (path), exist_ok=True)
	with open (path, 'w') as f: f.write (ST.damage_cfg (group_index (), DAMAGE_HEADER.rstrip ('\n').split ('\n')))
	return path

def export_materials (path, mesh):
	"""Config/GC/<name>.cfg: the plain (untextured) materials' smoothness and metalness for the Vulkan client,
	by their numbers in the written mesh (a .msh material has only a specular colour and power, which the
	client reads as a dielectric)"""
	m = om.read_msh (mesh)
	rel = os.path.splitext (mesh.replace ('\\', '/').split ('/Meshes/')[-1])[0].replace ('/', '\\')
	out = ['; Materials of the DeltaGlider V hull for the Vulkan client: written by Utils/VesselKit/DeltaGliderV/blender/dgv_export.py',
	       '; (dgv_lib.PBR). Do not edit by hand.', 'CONFIG_VERSION 3', 'MESH ' + rel, 'SHADER Metalness']
	for i, mat in enumerate (m.materials):
		if mat.name not in L.PBR: continue
		s, mt = L.PBR[mat.name]
		out += ['; ' + mat.name, 'MATERIAL %d' % i, 'SMOOTHNESS %.3f 1.0' % s, 'METALNESS %.3f' % mt]
	os.makedirs (os.path.dirname (path), exist_ok=True)
	with open (path, 'w') as f: f.write ('\n'.join (out) + '\n')
	return path

def _palette (n):
	import colorsys
	out = []
	for i in range (n):
		h = (i * 0.6180339887) % 1.0
		out.append (colorsys.hsv_to_rgb (h, 0.55 + 0.35 * ((i * 7) % 3) / 2, 0.95 - 0.3 * ((i * 5) % 4) / 3))
	return out

def part_colours (inside=False):
	"""colour every face by the part it breaks off with (a colour attribute 'part' on each mesh): the cell of
	its centre, small groups whole, as the game does. Returns the legend [(name, rgb)]."""
	parts = ST.part_list ()
	cols = _palette (len (parts))
	byname = {}
	for i, (name, box, kw) in enumerate (parts):
		if isinstance (box, str):
			for n in box.split (':')[1].split (): byname[n] = i
	L.pose ({'gear': 1})          # (the structure is made from the mesh as modelled)
	for o in bpy.data.collections[COLLECTION].all_objects:
		if o.type != 'MESH': continue
		me = o.data
		a = me.color_attributes.get ('part') or me.color_attributes.new ('part', 'BYTE_COLOR', 'CORNER')
		me.color_attributes.active_color = a
		lo = Vector ((1e9,) * 3); hi = -lo
		for v in me.vertices:
			for k in range (3): lo[k] = min (lo[k], v.co[k]); hi[k] = max (hi[k], v.co[k])
		small = (hi - lo).length < 3.0
		fp, area = [], {}
		for p in me.polygons:
			i = byname.get (o.name, None)
			if i is None: i = ST.cell_part (L.B (p.center), parts)
			fp.append (i); area[i] = area.get (i, 0.0) + p.area
		if small and area:
			best = max (area, key=lambda k: area[k]); fp = [best] * len (fp)
		for p, i in zip (me.polygons, fp):
			c = cols[i] if i >= 0 else (0.5, 0.5, 0.5)
			for li in p.loop_indices: a.data[li].color = (*c, 1.0)
	return [(parts[i][0], cols[i]) for i in range (len (parts))]

if __name__ == '__main__':
	out = sys.argv[sys.argv.index ('--') + 1] if '--' in sys.argv else HERE
	for name, st in POSES.items ():
		print (name, export_msh (os.path.join (out, 'dgvg_%s.msh' % name), st))
