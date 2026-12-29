# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Write Src/Vessel/DeltaGliderV/DgvHull.h: what the DG-V's module needs from its hull.

    python3 dgv_hull_h.py            write the header
    python3 dgv_hull_h.py --check    fail (exit 1) if the header is not what the hull gives (ctest VesselKit.DGVHull)

From hinges.json (exported by dgv_export.export_json) it takes the hinges and the hardpoints; from the game's
mesh, Meshes/DeltaGliderV/dgvb.msh (every animation at 0, gear up), it measures what the vessel needs as numbers:
the hull's touchdown points (the points the hull reaches furthest in a set of directions), the cross-sections
(the outer skin's shadow along each axis), the principal moments of inertia per unit mass (the hull taken as a
solid of uniform density), the places of the navigation lights and the aerodynamics (dgv_aero.py). Plain
Python with numpy, outside Blender."""

import json, math, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
REPO = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..'))
sys.path.insert (0, os.path.join (REPO, 'Utils', 'BlenderMsh'))
import orbiter_msh as om
sys.path.insert (0, HERE)
import dgv_aero

HINGES = os.path.join (HERE, 'hinges.json')
MESH = os.path.join (REPO, 'Meshes', 'DeltaGliderV', 'dgvb.msh')
HEADER = os.path.join (REPO, 'Src', 'Vessel', 'DeltaGliderV', 'DgvHull.h')
DAMAGE = os.path.join (REPO, 'Config', 'Damage', 'DeltaGliderV.cfg')

# groups that are not the outer skin (inside it, or seen through the glass)
INSIDE = {'Structure', 'Tanks', 'Reactors', 'CabinShell', 'CabinLining', 'CabinSeats', 'Inner', 'BayTub'}
CELL = 0.05             # [m] the raster for the cross-sections and the solid

BELLS = {'BellL', 'BellR', 'ThroatL', 'ThroatR'}          # open sheets, not a solid: the crossings of their two sides would fill them

def outer_triangles (m, without=()):
	tris = []
	for g in m.groups:
		if g.label in INSIDE or g.label in without or (g.flag & 0x100): continue
		v = np.array ([p[:3] for p in g.vtx], float)
		t = np.array (g.tri, int)
		if len (t): tris.append (v[t])
	return np.concatenate (tris)          # (n, 3 corners, 3)

def fin_triangles (m):
	"""the right fin's skin (rudder included): the outer triangles beyond the wing's tip"""
	T = outer_triangles (m)
	return T[T[:, :, 0].min (1) > 7.9]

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

def solid_columns (T):
	"""the solid the skin encloses as columns along y: (x, z, y0, y1) for each, on the raster CELL"""
	P = T[:, :, [0, 2]]
	lo = P.min (axis=(0, 1))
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
	cols = []
	for (i, j), ys in hits.items ():
		ys = sorted (set (round (y, 4) for y in ys))
		for k in range (0, len (ys) - 1, 2):
			cols.append ((lo[0] + (i + 0.5) * CELL, lo[1] + (j + 0.5) * CELL, ys[k], ys[k + 1]))
	return np.array (cols)

def mass_model (m, T):
	"""where the hull's masses are along z: the break parts (Config/Damage/DeltaGliderV.cfg, its masses, each at
	the centroid of the hull's solid inside its box; a part outside the solid, as the gear, at its box's centre),
	the core part (the rest of the empty mass) and the hydrogen tanks (the Tanks group's volume)"""
	cols = solid_columns (T)
	x, z, y0, y1 = cols.T
	h = y1 - y0
	parts, core = [], None
	for line in open (DAMAGE):
		w = line.split ()
		if not w or w[0] != 'PART' or 'BOX' not in w: continue
		b = [float (v) for v in w[w.index ('BOX') + 1:w.index ('BOX') + 7]]
		ya, yb = np.maximum (y0, b[1]), np.minimum (y1, b[4])
		sel = (x >= b[0]) & (x <= b[3]) & (z >= b[2]) & (z <= b[5]) & (yb > ya)
		zc = float ((z[sel] * (yb - ya)[sel]).sum () / (yb - ya)[sel].sum ()) if sel.any () else 0.5 * (max (b[2], -12) + min (b[5], 12))
		if 'MASS' in w: parts.append ((float (w[w.index ('MASS') + 1]), zc))
		else: core = zc
	g = next (g for g in m.groups if g.label == 'Tanks')
	v = np.array ([p[:3] for p in g.vtx], float); t = v[np.array (g.tri, int)]
	v6 = np.einsum ('ij,ij->i', t[:, 0], np.cross (t[:, 1], t[:, 2]))
	tank = float ((t.sum (1)[:, 2] * v6).sum () / (4 * v6.sum ()))
	pm = sum (p[0] for p in parts)
	return {'partMass': pm, 'partZ': sum (p[0] * p[1] for p in parts) / pm, 'coreZ': core, 'tankZ': tank}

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
	pmi, centroid, vol = solid_pmi (outer_triangles (m, BELLS))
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
	for name in sorted (set (H['anims']) | set (H.get ('links', {}))):          # (the radiator's panels have steps only)
		comps = H['anims'].get (name, []); rows = []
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
		# the jacks and braces: each step of a group's motion a row that rides on the row before it; steps two
		# groups have in common (a rod's barrel) are the same rows. Only the last row of a chain has groups
		tree = {}; gl = {}
		for ln in H.get ('links', {}).get (name, []):
			par = -1; pre = ()
			for st in ln['steps']:
				x = st['deg'] if 'deg' in st else st['m']
				for k in range (len (x) - 1):
					pre += (json.dumps ((k, st), sort_keys=True),)
					if pre not in tree:
						tree[pre] = len (rows)
						d = x[k + 1] - x[k]
						if 'deg' in st: rows.append ([False, st['t'][k], st['t'][k + 1], st['ref'], st['axis'], d, par, None, 0])
						else: rows.append ([True, st['t'][k], st['t'][k + 1], (0, 0, 0), [c * d for c in st['dir']], 0.0, par, None, 0])
					par = tree[pre]
			gl.setdefault (par, []).append (ln['group'])
		if tree: w ('static const UINT g_%s_none[] = {0};' % name)          # (a row without groups of its own: its count is 0)
		for i, r in enumerate (rows):
			if r[7] is not None: continue
			r[7] = 'g_%s_none' % name
			if i in gl:
				r[7] = 'g_%s_%d' % (name, i); r[8] = len (gl[i])
				w ('static const UINT %s[] = {%s};' % (r[7], ', '.join ('G_%s' % x for x in gl[i])))
		w ('static const Hinge h_%s[] = {' % name)
		for r in rows:
			w ('\t{%s, %.3f, %.3f, %s, %s, %.3f, %d, %s, %d},' % ('true' if r[0] else 'false', r[1], r[2], v3 (r[3]), v3 (r[4]), r[5], r[6], r[7], r[8]))
		w ('};')
		rng = comps[0].get ('range', (0, 0)) if comps else (0, 0)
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
	w ('')
	w ('// ---- lamps (pos: the lens, on the ship with the gear down; dir: the way it points; circuit: land, dock, flood, area,')
	w ('// cabin, bay or well). Lamps of a circuit light together: their lenses are the groups G_Lamp*')
	w ('struct Lamp { const char *name, *circuit; VECTOR3 pos, dir; };')
	w ('static const Lamp LAMP[] = {')
	for l in H['lamps']: w ('\t{"%s", "%s", %s, %s},' % (l['name'], l['circuit'], v3 (l['pos']), v3 (l['dir'])))
	w ('};')
	w ('const int NLAMP = %d;' % len (H['lamps']))
	d = H['dock']
	w ('')
	w ('// ---- docking port (the ring slid out, as the nose animation leaves it at 1) and the pilot\'s eye')
	w ('const VECTOR3 DOCK_POS = %s, DOCK_DIR = %s, DOCK_UP = %s;' % (v3 (d['pos']), v3 (d['dir']), v3 (d['up'])))
	w ('const VECTOR3 EYE = %s;' % v3 (H['eye']))
	w ('')
	w ('// ---- touchdown: the wheels (gear down) or the belly (gear up) first, then the hull\'s outermost points')
	w ('static const VECTOR3 WHEELS[3] = {%s};' % ', '.join (v3 (p) for p in H['gear']['touchdown']))
	w ('// the legs, in the order of WHEELS, as the mesh stands (gear up): the groups that slide with the wheel and the torque')
	w ('// links, their pins on the cylinder (up), on the piston (lo) and between them (knee), the way the piston slides in (dir)')
	w ('// and the links\' axis (dir x the side the knee is on); the axle, about which wheel and tyre turn (+: rolling ahead)')
	w ('struct Strut { UINT piston, linkU, linkL, turn[2]; VECTOR3 up, lo, knee, dir, axis, axle, spin; double radius; };')
	w ('static const Strut STRUT[3] = {')
	for leg in ('GearNose', 'GearMainL', 'GearMainR'):
		s = H['gear']['strut'][leg]; c = next (c for c in H['anims']['gear'] if leg in c['groups']); a = math.radians (-c['angle']); n = c['axis']
		def rot (v):          # (from gear down, as modelled, back to up)
			d = sum (x * y for x, y in zip (n, v)); x = (n[1]*v[2] - n[2]*v[1], n[2]*v[0] - n[0]*v[2], n[0]*v[1] - n[1]*v[0])
			return [v[i] * math.cos (a) + x[i] * math.sin (a) + n[i] * d * (1 - math.cos (a)) for i in range (3)]
		pt = lambda v: [r + q for r, q in zip (c['ref'], rot ([x - r for x, r in zip (v, c['ref'])]))]
		u = s['dir']; k = 1 if s['knee'][2] > s['up'][2] else -1; ax = [u[1] * k, -u[0] * k, 0.0]          # (dir x (0, 0, k))
		w ('\t{G_%s_piston, G_%s_linkU, G_%s_linkL, {G_%s_tyre, G_%s_wheel}, %s, %g},' % (leg, leg, leg, leg, leg, ', '.join (v3 (q) for q in (pt (s['up']), pt (s['lo']), pt (s['knee']), rot (u), rot (ax), pt (s['axle']), rot ((1.0, 0.0, 0.0)))), H['gear']['nose' if leg == 'GearNose' else 'main']['wheelRadius']))
	w ('};')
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
	mm = M['mass']
	w ('// ---- where the masses are along z (the centre of mass the aerodynamics turn about): the break parts that have')
	w ('// a mass of their own (Config/Damage/DeltaGliderV.cfg: their sum and its centre), the core part (the rest of')
	w ('// the empty mass) and the hydrogen tanks (the Tanks group)')
	w ('const double MASS_PARTS = %.1f, MASS_PARTS_Z = %.3f, MASS_CORE_Z = %.3f, MASS_TANKS_Z = %.3f;' % (mm['partMass'], mm['partZ'], mm['coreZ'], mm['tankZ']))
	w ('')
	A = M['aero']
	w ('// ---- aerodynamics, measured from the hull (dgv_aero.py). Reference: the planform (the skin\'s shadow from')
	w ('// above): area S, span B, mean aerodynamic chord C, its centroid at z = ZC. Moments are Orbiter\'s (F x r,')
	w ('// about the origin): pitch positive nose up, per S C; yaw and roll per S B.')
	w ('const double AERO_S = %.3f, AERO_B = %.3f, AERO_C = %.3f, AERO_ZC = %.3f;' % (A['S'], A['B'], A['C'], A['zc']))
	w ('// subsonic, a vortex lattice on the flat planform (Goethert rule for Mach): per radian of angle of attack the')
	w ('// lift CLa, acting at z = zac; per radian of both elevons (trailing edge down) the lift CLe at z = zce; per')
	w ('// radian of one elevon the rolling moment Cre')
	w ('struct AeroSub { double M, CLa, zac, CLe, zce, Cre; };')
	w ('static const AeroSub AERO_SUB[] = {')
	for r in A['sub']: w ('\t{%.2f, %.4f, %.4f, %.4f, %.4f, %.4f},' % (r['M'], r['CLa'], r['zac'], r['CLe'], r['zce'], r['Cre']))
	w ('};')
	w ('const int NAERO_SUB = %d;' % len (A['sub']))
	w ('// hypersonic, Newtonian impact on the skin the flow reaches (Cp = 1.84 sin^2): over the angle of attack [deg]')
	w ('// the normal force (+y), the axial force (-z) and the pitching moment about the origin; over the sideslip')
	w ('// [deg] (Orbiter\'s beta, at zero angle of attack) the side force (+x), the axial force, yaw and roll')
	w ('struct AeroPitch { double alpha, CN, CA, Cm; };')
	w ('static const AeroPitch AERO_NEWTON[] = {')
	for r in A['pitch']: w ('\t{%.0f, %.4f, %.4f, %.4f},' % r)
	w ('};')
	w ('const int NAERO_NEWTON = %d;' % len (A['pitch']))
	w ('struct AeroSide { double beta, CY, CA, Cn, Cl; };')
	w ('static const AeroSide AERO_NEWTON_SIDE[] = {')
	for r in A['side']: w ('\t{%.0f, %.4f, %.4f, %.4f, %.4f},' % r)
	w ('};')
	w ('const int NAERO_NEWTON_SIDE = %d;' % len (A['side']))
	l = A['lat']
	w ('// a fin: its area [m2] (one face), span, cant from upright [deg], lift slope [/rad] (the wing an end plate at')
	w ('// its root) and its quarter chord\'s place; the body inboard of the fins: the apparent volume for a sideways')
	w ('// flow (sum of pi (h/2)^2 dz, h its height), its centre, its side area and that area\'s centre')
	w ('const double FIN_AREA = %.3f, FIN_SPAN = %.3f, FIN_CANT = %.2f, FIN_SLOPE = %.4f, FIN_Z = %.3f, FIN_Y = %.3f;' % (l['finArea'], l['finSpan'], l['finCant'], l['finSlope'], l['finZ'], l['finY']))
	w ('const double BODY_VLAT = %.2f, BODY_ZLAT = %.3f, BODY_SIDE = %.2f, BODY_SIDE_Z = %.3f;' % (l['bodyVlat'], l['bodyZ'], l['bodySide'], l['bodySideZ']))
	w ('const double ELEVON_MAX = %.1f, ELEVON_AREA = %.3f;     // [deg] travel; [m2] one elevon, from above' % (A['elevonMax'], A['elevonArea']))
	w ('')
	w ('} // namespace dgvhull')
	return '\n'.join (L) + '\n'

def main ():
	H = json.load (open (HINGES))
	m = om.read_msh (MESH)
	M = measure (m)
	M['aero'] = dgv_aero.measure (outer_triangles (m), fin_triangles (m))
	M['mass'] = mass_model (m, outer_triangles (m))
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
	print (json.dumps ({k: v for k, v in M.items () if k != 'aero'}, indent=1))

if __name__ == '__main__':
	main ()
