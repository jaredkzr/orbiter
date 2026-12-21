# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Does every moving part of the DG-V clear the rest through its whole travel? (run in Blender, on the built scene)

    blender -b dgv.blend -P dgv_clear.py [-- anim ...]

Steps each animation from 0 to 1 and looks for triangles of a moving group that cross those of any other group that
moves otherwise. Prints every pair that touches: at which states, and where the crossing triangles lie at its worst
(a pin in its fork always does: read the place). Parts bolted together move alike and are not compared."""

import os, sys
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname (os.path.abspath (__file__))
if HERE not in sys.path: sys.path.insert (0, HERE)
import dgv_lib as L

STEPS = 50
SKIP = {'Structure', 'Tanks', 'Reactors', 'CabinShell', 'CabinLining', 'CabinSeats', 'CabinMech', 'Console', 'LampCabin'}

def _key (o):
	"""parts with the same key move together"""
	return tuple (str (list (o[k]) if hasattr (o[k], 'to_list') or hasattr (o[k], '__len__') and not isinstance (o[k], str) else o[k])
	              for k in ('dgv_anim', 'dgv_ref', 'dgv_axis', 'dgv_angle', 'dgv_shift', 'dgv_parent', 'dgv_chain', 'dgv_t') if k in o)

def check (anims=None, steps=STEPS, base=None):
	obs = [o for o in bpy.data.collections['DGV'].all_objects if o.type == 'MESH' and o.name not in SKIP]
	geo = {}
	for o in obs:
		me = o.data; me.calc_loop_triangles ()
		geo[o.name] = ([v.co.copy () for v in me.vertices], [tuple (t.vertices) for t in me.loop_triangles])
	base = dict (base or {'gear': 1})
	out = {}
	def tree (o, M):
		v, t = geo[o.name]; w = [M @ p for p in v]
		lo = Vector ([min (p[i] for p in w) for i in range (3)]); hi = Vector ([max (p[i] for p in w) for i in range (3)])
		return BVHTree.FromPolygons (w, t), w, t, lo, hi
	names = sorted ({o["dgv_anim"] for o in obs if "dgv_anim" in o})
	for an in names:
		if anims and an not in anims: continue
		L.pose (base); I = None
		mov = [o for o in obs if o.get ("dgv_anim") == an]
		still = {o.name: tree (o, o.matrix_world) for o in obs if o.get ("dgv_anim") != an}
		lo_s = -1.0 if an.startswith (('elevon', 'rudder')) else 0.0
		for i in range (steps + 1):
			s = lo_s + (1 - lo_s) * i / steps
			cur = {o.name: tree (o, L._hinge_matrix (o, {an: s})) for o in mov}
			for ai, a in enumerate (mov):
				A = cur[a.name]
				for nm, C in list (still.items ()) + [(b.name, cur[b.name]) for b in mov[ai + 1:] if _key (b) != _key (a)]:
					if any (A[3][k] > C[4][k] or C[3][k] > A[4][k] for k in range (3)): continue
					ov = A[0].overlap (C[0])
					if not ov: continue
					pts = [(A[1][A[2][p][0]] + A[1][A[2][p][1]] + A[1][A[2][p][2]]) / 3 for p, _ in ov]
					r = out.setdefault ((an, a.name, nm), [0, None, 0.0, None, []])
					r[4].append (round (s, 2))
					if len (ov) > r[0]:
						c = [L.B (p) for p in pts]
						r[0] = len (ov); r[1] = [(round (min (p[k] for p in c), 2), round (max (p[k] for p in c), 2)) for k in range (3)]; r[2] = round (s, 2)
	L.pose ({'gear': 1})
	return out

if __name__ == '__main__':
	a = sys.argv[sys.argv.index ('--') + 1:] if '--' in sys.argv else None
	for (an, m, o), r in sorted (check (a).items ()):
		print ('CLEAR %-9s %-24s %-24s %4d at %.2f  x %s y %s z %s  states %.2f..%.2f (%d)' % (an, m, o, r[0], r[2], *r[1], r[4][0], r[4][-1], len (r[4])))
