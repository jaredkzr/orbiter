# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Write Src/Vessel/DeltaGliderV/DgvHull.h: what the DG-V's module needs from its hull.

    python3 dgv_hull_h.py            write the header
    python3 dgv_hull_h.py --check    fail (exit 1) if the header is not what the hull gives (ctest VesselKit.DGVHull)

From hinges.json (exported by dgv_export.export_json) it takes the hinges and the hardpoints; from the game's
mesh, Meshes/DeltaGliderV/dgvb.msh (every animation at 0, gear up), it measures what the vessel needs as numbers:
the hull's touchdown points (the points the hull reaches furthest in a set of directions), the cross-sections
(the outer skin's shadow along each axis), the principal moments of inertia per unit mass (the hull taken as a
solid of uniform density) and the places of the navigation lights. Plain Python with numpy, outside Blender."""

import json, math, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
REPO = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..'))
sys.path.insert (0, os.path.join (REPO, 'Utils', 'BlenderMsh'))
import orbiter_msh as om

HINGES = os.path.join (HERE, 'hinges.json')
MESH = os.path.join (REPO, 'Meshes', 'DeltaGliderV', 'dgvb.msh')
HEADER = os.path.join (REPO, 'Src', 'Vessel', 'DeltaGliderV', 'DgvHull.h')

# groups that are not the outer skin (inside it, or seen through the glass)
INSIDE = {'Structure', 'Tanks', 'Reactors', 'CabinShell', 'CabinLining', 'CabinSeats', 'Inner'}
CELL = 0.05             # [m] the raster for the cross-sections and the solid

def outer_triangles (m):
	tris = []
	for g in m.groups:
		if g.label in INSIDE or (g.flag & 0x100): continue
		v = np.array ([p[:3] for p in g.vtx], float)
		t = np.array (g.tri, int)
		if len (t): tris.append (v[t])
	return np.concatenate (tris)          # (n, 3 corners, 3)

def shadow_area (T, a, b):
	"""the area [m2] the triangles cover seen along the axis that is neither a nor b: cells whose centre a
	triangle covers"""
	P = T[:, :, [a, b]]
	lo = P.min (axis=(0, 1)); hi = P.max (axis=(0, 1))
	n = np.ceil ((hi - lo) / CELL).astype (int) + 1
	cov = np.zeros (n, bool)
	for tri in P:
		mn = np.floor ((tri.min (0) - lo) / CELL).astype (int); mx = np.ceil ((tri.max (0) - lo) / CELL).astype (int)
		ii, jj = np.meshgrid (np.arange (mn[0], mx[0] + 1), np.arange (mn[1], mx[1] + 1), indexing='ij')
		c = lo + (np.stack ([ii, jj], -1) + 0.5) * CELL
		v0, v1, v2 = tri
		d = (v1[0] - v0[0]) * (v2[1] - v0[1]) - (v2[0] - v0[0]) * (v1[1] - v0[1])
		if abs (d) < 1e-12: continue
		l1 = ((c[..., 0] - v0[0]) * (v2[1] - v0[1]) - (v2[0] - v0[0]) * (c[..., 1] - v0[1])) / d
		l2 = ((v1[0] - v0[0]) * (c[..., 1] - v0[1]) - (c[..., 0] - v0[0]) * (v1[1] - v0[1])) / d
		inside = (l1 >= 0) & (l2 >= 0) & (l1 + l2 <= 1)
		ok = (ii < n[0]) & (jj < n[1])
		cov[ii[inside & ok], jj[inside & ok]] = True
	return cov.sum () * CELL * CELL

def solid_pmi (T):
	"""principal moments of inertia per unit mass [m2] and the centroid of the solid the skin encloses, with
	uniform density: columns along y through a raster in x and z, the skin's crossings paired (in, out)"""
	P = T[:, :, [0, 2]]
	lo = P.min (axis=(0, 1)); hi = P.max (axis=(0, 1))
	n = np.ceil ((hi - lo) / CELL).astype (int) + 1
	hits = {}
	for tri in T:
		q = tri[:, [0, 2]]
		mn = np.floor ((q.min (0) - lo) / CELL).astype (int); mx = np.ceil ((q.max (0) - lo) / CELL).astype (int)
		ii, jj = np.meshgrid (np.arange (mn[0], mx[0] + 1), np.arange (mn[1], mx[1] + 1), indexing='ij')
		c = lo + (np.stack ([ii, jj], -1) + 0.5) * CELL
		v0, v1, v2 = q
		d = (v1[0] - v0[0]) * (v2[1] - v0[1]) - (v2[0] - v0[0]) * (v1[1] - v0[1])
		if abs (d) < 1e-12: continue
		l1 = ((c[..., 0] - v0[0]) * (v2[1] - v0[1]) - (v2[0] - v0[0]) * (c[..., 1] - v0[1])) / d
		l2 = ((v1[0] - v0[0]) * (c[..., 1] - v0[1]) - (c[..., 0] - v0[0]) * (v1[1] - v0[1])) / d
		inside = (l1 >= 0) & (l2 >= 0) & (l1 + l2 <= 1)
		y = tri[0, 1] + l1 * (tri[1, 1] - tri[0, 1]) + l2 * (tri[2, 1] - tri[0, 1])
		for i, j, yy in zip (ii[inside], jj[inside], y[inside]): hits.setdefault ((int (i), int (j)), []).append (float (yy))
	m = 0.0; s1 = np.zeros (3); s2 = np.zeros (3)          # mass, first and second moments (x, y, z)
	dv = CELL * CELL
	for (i, j), ys in hits.items ():
		ys = sorted (set (round (y, 4) for y in ys))
		x = lo[0] + (i + 0.5) * CELL; z = lo[1] + (j + 0.5) * CELL
		for k in range (0, len (ys) - 1, 2):
			a, b = ys[k], ys[k + 1]; h = b - a
			m += h * dv
			s1 += np.array ([x * h, (b * b - a * a) / 2, z * h]) * dv
			s2 += np.array ([x * x * h, (b ** 3 - a ** 3) / 3, z * z * h]) * dv
	c = s1 / m
	var = s2 / m - c * c                       # <x2>, <y2>, <z2> about the centroid
	pmi = np.array ([var[1] + var[2], var[0] + var[2], var[0] + var[1]])
	return pmi, c, m

def support_points (V, dirs):
	out = []
	for d in dirs:
		d = np.array (d, float); d /= np.linalg.norm (d)
		p = V[np.argmax (V @ d)]
		if not any (np.linalg.norm (p - q) < 0.3 for q in out): out.append (p)
	return out

def r3 (v): return [round (float (c), 3) for c in v]

def measure (m):
	T = outer_triangles (m)
	V = T.reshape (-1, 3)
	# ---- the hull's touchdown points (gear up: the first three are the belly's: the nose's lowest point and
	# the lowest aft on each side)
	nose = V[V[:, 2] > 4.0]; aftL = V[(V[:, 2] < -2.0) & (V[:, 0] < -1.0)]; aftR = V[(V[:, 2] < -2.0) & (V[:, 0] > 1.0)]
	belly = [nose[np.argmin (nose[:, 1])], aftL[np.argmin (aftL[:, 1])], aftR[np.argmin (aftR[:, 1])]]
	dirs = [(0, 0, 1), (0, 0, -1), (1, 0, 0), (-1, 0, 0), (0, 1, 0), (1, 1, 0), (-1, 1, 0), (1, 0, 1), (-1, 0, 1), (1, 0, -1), (-1, 0, -1),
	        (1, -1, 0), (-1, -1, 0), (0, 1, 1), (0, 1, -1), (1, 1, -1), (-1, 1, -1), (0, -1, 1), (1, -0.3, 0.3), (-1, -0.3, 0.3)]
	pts = support_points (V, dirs)
	ctr = V[np.abs (V[:, 0]) < 1.5]                    # (the body's own top and tail: the fins reach higher)
	pts += support_points (ctr, [(0, 1, 0), (0, 1, -1), (0, 0, -1), (0, -1, -1)])
	hull = []
	for p in pts:
		for q in (p, p * np.array ([-1, 1, 1])):          # (both sides: the ship is symmetric)
			if not any (np.linalg.norm (q - r) < 0.3 for r in belly + hull): hull.append (q)
	# ---- cross-sections (x: seen from the side, y: from above, z: from ahead)
	cs = [shadow_area (T, 1, 2), shadow_area (T, 0, 2), shadow_area (T, 0, 1)]
	pmi, centroid, vol = solid_pmi (T)
	# ---- lights: red on the left wing's tip, green on the right's, white on the tail; strobes atop the fins
	wing = V[V[:, 1] < 0.0]                    # (the wing's own tips, below the fins)
	tipR = wing[np.argmax (wing[:, 0])]; tipL = wing[np.argmin (wing[:, 0])]
	finR = V[np.argmax (V[:, 1] + 0.001 * V[:, 0])]; finL = V[np.argmax (V[:, 1] - 0.001 * V[:, 0])]
	mid = V[np.abs (V[:, 0]) < 0.3]; tail = mid[np.argmin (mid[:, 2])]
	return {'belly': [r3 (p) for p in belly], 'hull': [r3 (p) for p in hull], 'cs': [round (c, 1) for c in cs],
	        'pmi': [round (float (c), 2) for c in pmi], 'centroid': r3 (centroid), 'volume': round (vol, 1),
	        'lights': {'left': r3 (tipL), 'right': r3 (tipR), 'tail': r3 (tail), 'finL': r3 (finL), 'finR': r3 (finR)}}

# ---------------------------------------------------------------- the header

def v3 (v): return '_V(%s)' % ', '.join ('%.4f' % float (c) for c in v)

def header (H, M):
	idx = {n: i for i, n in enumerate (H['meshGroups'])}
	L = []
	w = L.append
	w ('// DgvHull.h: written by Utils/VesselKit/DeltaGliderV/blender/dgv_hull_h.py from hinges.json and')
	w ('// Meshes/DeltaGliderV/dgvb.msh (the hull modelled in Blender). Do not edit by hand: change the hull, export it')
	w ('// and run the script again (ctest VesselKit.DGVHull checks this file is current).')
	w ('// Orbiter frame: x right, y up, z forward; metres; origin at the centre of mass.')
	w ('#pragma once')
	w ('#include "Orbitersdk.h"')
	w ('')
	w ('namespace dgvhull {')
	w ('')
	w ('// ---- mesh groups')
	for n, i in idx.items (): w ('const UINT G_%s = %d;' % (n, i))
	w ('const UINT NGROUP = %d;' % len (idx))
	w ('')
	w ('// ---- hinges: every moving part as the hull models it. A hinge turns its groups by angle [deg] about the')
	w ('// axis through ref (right-handed in these coordinates) or slides them by shift, as the animation runs')
	w ('// over [t0, t1]; parent: the index of the hinge in the same list it rides on (-1: none). The mesh is')
	w ('// stored with every animation at 0.')
	w ('struct Hinge { bool slide; double t0, t1; VECTOR3 ref, vec; double angle; int parent; const UINT *grp; UINT ngrp; };')
	w ('struct Anim { const char *name; const Hinge *hinge; int n; double lo, hi; };   // lo, hi: a control surface\'s range [deg] (0, 0: none)')
	anims = []
	for name, comps in H['anims'].items ():
		rows = []
		for c in comps:
			g = '{%s}' % ', '.join ('G_%s' % x for x in c['groups'])
			gname = 'g_%s_%d' % (name, len (rows))
			w ('static const UINT %s[] = %s;' % (gname, g))
			t0, t1 = c.get ('t', (0.0, 1.0))
			if 'shift' in c:
				rows.append ((True, t0, t1, (0, 0, 0), c['shift'], 0.0, -1, gname, len (c['groups'])))
				continue
			par = -1
			if 'parent' in c:
				for k, oc in enumerate (comps):
					if c['parent'] in oc['groups']: par = k
			rows.append ((False, t0, t1, c['ref'], c['axis'], c['angle'], par, gname, len (c['groups'])))
		# a door that shuts again: its own turn back, over the closing range (after the others: indices kept)
		for c in comps:
			if 'closes' in c:
				gname = 'g_%s_%d' % (name, len (rows))
				w ('static const UINT %s[] = {%s};' % (gname, ', '.join ('G_%s' % x for x in c['groups'])))
				rows.append ((False, c['closes'][0], c['closes'][1], c['ref'], c['axis'], -c['angle'], -1, gname, len (c['groups'])))
		w ('static const Hinge h_%s[] = {' % name)
		for r in rows:
			w ('\t{%s, %.3f, %.3f, %s, %s, %.2f, %d, %s, %d},' % ('true' if r[0] else 'false', r[1], r[2], v3 (r[3]), v3 (r[4]), r[5], r[6], r[7], r[8]))
		w ('};')
		rng = comps[0].get ('range', (0, 0))
		anims.append ('\t{"%s", h_%s, %d, %.1f, %.1f},' % (name, name, len (rows), rng[0], rng[1]))
	w ('static const Anim ANIMS[] = {')
	L.extend (anims)
	w ('};')
	w ('const int NANIM = %d;' % len (anims))
	w ('')
	w ('// ---- engines (pos: the nozzle exit; jet: the direction the exhaust leaves in)')
	w ('struct Jet { const char *name; VECTOR3 pos, jet; double r; };')
	for key, arr in (('MAIN', H['engines']), ('HOVER', H['hover']), ('RETRO', H['retro']), ('RCS', H['rcs'])):
		w ('static const Jet %s[] = {' % key)
		for e in arr: w ('\t{"%s", %s, %s, %.3f},' % (e['name'], v3 (e['pos']), v3 (e['dir']), e.get ('exitR', 0.0)))
		w ('};')
		w ('const int N%s = %d;' % (key, len (arr)))
	d = H['dock']
	w ('')
	w ('// ---- docking port (the ring slid out, as the nose animation leaves it at 1) and the pilot\'s eye')
	w ('const VECTOR3 DOCK_POS = %s, DOCK_DIR = %s, DOCK_UP = %s;' % (v3 (d['pos']), v3 (d['dir']), v3 (d['up'])))
	w ('const VECTOR3 EYE = %s;' % v3 (H['eye']))
	w ('')
	w ('// ---- touchdown: the wheels (gear down) or the belly (gear up) first, then the hull\'s outermost points')
	w ('static const VECTOR3 WHEELS[3] = {%s};' % ', '.join (v3 (p) for p in H['gear']['touchdown']))
	w ('static const VECTOR3 BELLY[3] = {%s};' % ', '.join (v3 (p) for p in M['belly']))
	w ('static const VECTOR3 HULLPT[] = {')
	for p in M['hull']: w ('\t%s,' % v3 (p))
	w ('};')
	w ('const int NHULLPT = %d;' % len (M['hull']))
	w ('')
	w ('// ---- measured from the mesh: the skin\'s cross-sections [m2] (seen along x, y, z), the principal moments')
	w ('// of inertia per unit mass [m2] of the hull as a uniform solid (its volume %.1f m3, centroid %s),' % (M['volume'], M['centroid']))
	w ('// the bounding box')
	w ('const VECTOR3 CROSS_SECTIONS = %s;' % v3 (M['cs']))
	w ('const VECTOR3 PMI = %s;' % v3 (M['pmi']))
	w ('const VECTOR3 BOX_MIN = %s, BOX_MAX = %s;' % (v3 (H['bounds']['min']), v3 (H['bounds']['max'])))
	w ('')
	w ('// ---- navigation lights: on the wing tips, the tail, atop the fins')
	lt = M['lights']
	w ('const VECTOR3 LIGHT_LEFT = %s, LIGHT_RIGHT = %s, LIGHT_TAIL = %s;' % (v3 (lt['left']), v3 (lt['right']), v3 (lt['tail'])))
	w ('const VECTOR3 STROBE_LEFT = %s, STROBE_RIGHT = %s;' % (v3 (lt['finL']), v3 (lt['finR'])))
	w ('')
	w ('} // namespace dgvhull')
	return '\n'.join (L) + '\n'

def main ():
	H = json.load (open (HINGES))
	M = measure (om.read_msh (MESH))
	text = header (H, M)
	if '--check' in sys.argv:
		old = open (HEADER).read () if os.path.exists (HEADER) else ''
		if old != text:
			print ('%s is not what the hull gives: run %s' % (HEADER, os.path.basename (__file__)))
			sys.exit (1)
		print ('DgvHull.h is current')
		return
	with open (HEADER, 'w') as f: f.write (text)
	print ('wrote', HEADER)
	print (json.dumps (M, indent=1))

if __name__ == '__main__':
	main ()
