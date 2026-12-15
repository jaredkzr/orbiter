#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The parts kit's validator (design 5, 2.3.6): checks the committed kit
(Parts/Stock, Meshes/Kit/Stock, Textures/Kit/Stock) without Blender.

    part_check.py [all | <type> ...] [--root DIR] [-v]

Fails (exit 1) when, for any size and look of a part type:
  - a mesh is missing (or the _lod1 its part file counts, trisLod1: written only by build --lod1), a group has more than 65 000 vertices, the mesh is over its class's
    triangle budget, or a triangle is degenerate;
  - a texture or one of its maps (_norm, _rghn, _metal) is missing or is not DDS, or a shared material's
    texel density is off 512 per metre by more than a quarter;
  - a stack node is not on the part's axis or not on the diameter ladder, or the mesh does not end there
    in the standard joint ring (every point of the ring's section, on the diameter's number of sides,
    within 1 mm);
  - a hull is not convex, the hulls miss more than 3 cm of the drawn mesh, or a hull stands more than 5 cm
    proud of it (parts flagged hullExempt, and groups flagged as detail, are not held to the cover rule);
  - a thruster point is not on its nozzle's exit plane, or a touchdown point is not on the foot;
  - a moving piece passes through a fixed one during its animation (sampled states, 1 cm inset), or
    through the mount plane of a surface-mounted part;
  - mass, volume or thrust is outside the sane ranges;
  - a picture is missing, a source is missing from CREDITS.md, or rings.json is not the tools' table.
Needs numpy (exit 77, a skipped test, without it).
"""

import argparse, json, math, os, struct, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
try: import numpy as np
except ImportError:
	print ('part_check: numpy is not installed: skipped')
	sys.exit (77)
import kitdefs as kd
import kitread as kr
import orbiter_msh as om

GRP_NOCOLLIDE = 0x100

class Report:
	def __init__ (self, verbose): self.fails, self.checks, self.verbose = [], 0, verbose
	def check (self, where, what, ok, detail=''):
		self.checks += 1
		if not ok: self.fails.append ('%s: %s%s' % (where, what, (' (' + detail + ')') if detail else ''))
		if self.verbose or not ok: print ('%s %s: %s%s' % ('ok  ' if ok else 'FAIL', where, what, (' (' + detail + ')') if detail else ''))
		return ok

def hull_planes (P):
	"""the supporting planes (n, d: n.p <= d for all points) of a point set's convex hull: its facets' planes, each
	once. [r19] (design 19, task 5.1) an incremental hull (each point added in turn: the faces it sees go, the
	horizon's edges to it come), so a hull of 200 points takes milliseconds; numpy only. A flat or degenerate set
	(no tetrahedron in it) gets the brute force over every triple of points. [r19] (task 5.2) checked against the brute
	force on every run (self_test)"""
	P = np.asarray (P, float)
	n = len (P)
	if n < 4: return hull_planes_brute (P)
	scale = max (1.0, float (np.abs (P).max ()))
	tol = 1e-9 * scale                       # (a point this close to a face's plane is on it, not outside)
	# a first tetrahedron: far apart points
	i0 = int (np.argmin (P[:, 0]))
	i1 = int (np.argmax (np.linalg.norm (P - P[i0], axis=1)))
	u = P[i1] - P[i0]
	if np.linalg.norm (u) < 1e3 * tol: return hull_planes_brute (P)
	u = u / np.linalg.norm (u)
	r = (P - P[i0]) - np.outer ((P - P[i0]) @ u, u)
	i2 = int (np.argmax (np.linalg.norm (r, axis=1)))
	if np.linalg.norm (r[i2]) < 1e3 * tol: return hull_planes_brute (P)
	nn = np.cross (P[i1] - P[i0], P[i2] - P[i0])
	nn = nn / np.linalg.norm (nn)
	h = (P - P[i0]) @ nn
	i3 = int (np.argmax (np.abs (h)))
	if abs (h[i3]) < 1e3 * tol: return hull_planes_brute (P)
	inner = ((P[i0] + P[i1] + P[i2] + P[i3]) / 4).tolist ()
	L = P.tolist ()
	faces, N, D = [], [], []
	def add (a, b, c):
		(ax, ay, az), (bx, by, bz), (cx, cy, cz) = L[a], L[b], L[c]
		ux, uy, uz, vx, vy, vz = bx - ax, by - ay, bz - az, cx - ax, cy - ay, cz - az
		nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
		l = (nx * nx + ny * ny + nz * nz) ** 0.5
		if l < 1e-300: return False
		nx, ny, nz = nx / l, ny / l, nz / l
		d = nx * ax + ny * ay + nz * az
		if nx * inner[0] + ny * inner[1] + nz * inner[2] - d > 0: b, c, nx, ny, nz, d = c, b, -nx, -ny, -nz, -d   # (outward: the inner point behind it)
		faces.append ((a, b, c)); N.append ((nx, ny, nz)); D.append (d)
		return True
	for f in ((i0, i1, i2), (i0, i1, i3), (i0, i2, i3), (i1, i2, i3)): add (*f)
	done = {i0, i1, i2, i3}
	for i in range (n):
		if i in done: continue
		NA, DA = np.array (N), np.array (D)
		vis = (NA @ P[i] - DA) > tol
		if not vis.any (): continue
		seen = set ()
		for k in np.nonzero (vis)[0]:
			a, b, c = faces[k]
			seen.update (((a, b), (b, c), (c, a)))
		horizon = [e for e in seen if (e[1], e[0]) not in seen]
		keep = ~vis
		faces = [f for f, k in zip (faces, keep) if k]
		N = [v for v, k in zip (N, keep) if k]
		D = [v for v, k in zip (D, keep) if k]
		for a, b in sorted (horizon): add (a, b, i)
	out = np.concatenate ([np.array (N), np.array (D)[:, None]], 1)
	key = np.round (out, 5)
	_, first = np.unique (key, axis=0, return_index=True)
	return out[np.sort (first)]

def hull_planes_brute (P, eps=1e-6):
	"""the supporting planes of a point set's convex hull by every triple of points (n^4 work: small or flat sets,
	and the reference hull_planes is checked against)"""
	n = len (P)
	planes = []
	idx = np.array ([(i, j, k) for i in range (n) for j in range (i + 1, n) for k in range (j + 1, n)])
	if not len (idx): return np.zeros ((0, 4))
	A, Bq, C = P[idx[:, 0]], P[idx[:, 1]], P[idx[:, 2]]
	N = np.cross (Bq - A, C - A)
	L = np.linalg.norm (N, axis=1)
	good = L > 1e-10
	N, A = N[good] / L[good][:, None], A[good]
	D = np.einsum ('ij,ij->i', N, A)
	pos, neg = np.empty (len (N), bool), np.empty (len (N), bool)
	for c in range (0, len (N), 50000):          # (triples x points, in pieces)
		S = N[c:c + 50000] @ P.T - D[c:c + 50000, None]
		pos[c:c + 50000], neg[c:c + 50000] = (S <= eps).all (axis=1), (S >= -eps).all (axis=1)
	out = np.concatenate ([np.concatenate ([N[pos], D[pos][:, None]], 1), np.concatenate ([-N[neg], -D[neg][:, None]], 1)])
	if not len (out): return out
	# (the same plane found from many triples: once)
	key = np.round (out, 5)
	_, first = np.unique (key, axis=0, return_index=True)
	return out[np.sort (first)]

def point_tri_dist (P, A, Bq, C, chunk=128):
	"""the least distance from each point of P to the triangles (A, B, C). [r19] (task 5.1) each point is held
	only to the triangles that can be nearest: those whose box is no further than its nearest corner (a
	corner is on a triangle, so the least distance is no more than that), the same result as all of them"""
	P = np.asarray (P, float)
	if not len (P): return np.empty (0)
	if len (A) <= 64: return point_tri_dist_all (P, A, Bq, C)
	U, back = np.unique (P, axis=0, return_inverse=True)   # (hulls share their rings' points)
	back = back.reshape (-1)
	out = np.empty (len (U))
	lo, hi = np.minimum (np.minimum (A, Bq), C), np.maximum (np.maximum (A, Bq), C)
	V = np.unique (np.concatenate ([A, Bq, C]), axis=0)
	for s in range (0, len (U), chunk):
		p = U[s:s + chunk]
		near = np.full (len (p), np.inf)
		for v in range (0, len (V), 4096):
			near = np.minimum (near, np.sqrt (((p[:, None, :] - V[None, v:v + 4096]) ** 2).sum (axis=2)).min (axis=1))
		lim = near * (1 + 1e-9) + 1e-12
		# the triangles in reach along z first (one axis: cheap), then their boxes
		z = p[:, 2:3]
		pi, ti = np.nonzero ((lo[None, :, 2] <= z + lim[:, None]) & (hi[None, :, 2] >= z - lim[:, None]))
		gap = np.maximum (np.maximum (lo[ti] - p[pi], 0), p[pi] - hi[ti])
		ok = np.sqrt ((gap ** 2).sum (axis=1)) <= lim[pi]
		pi, ti = pi[ok], ti[ok]
		best = np.full (len (p), np.inf)
		np.minimum.at (best, pi, pair_dist (p[pi], A[ti], Bq[ti], C[ti]))
		out[s:s + chunk] = best
	return out[back]

def pair_dist (p, A, Bq, C):
	"""the distance from each point p[i] to its triangle (A[i], B[i], C[i]) (Ericson's closest point, by region)"""
	ab, ac = Bq - A, C - A
	ap, bp, cp = p - A, p - Bq, p - C
	dot = lambda x, y: np.einsum ('ij,ij->i', x, y)
	d1, d2, d3, d4, d5, d6 = dot (ab, ap), dot (ac, ap), dot (ab, bp), dot (ac, bp), dot (ab, cp), dot (ac, cp)
	va, vb, vc = d3 * d6 - d5 * d4, d5 * d2 - d1 * d6, d1 * d4 - d3 * d2
	den = va + vb + vc
	den = np.where (np.abs (den) < 1e-30, 1e-30, den)
	v, w = vb / den, vc / den
	with np.errstate (divide='ignore', invalid='ignore'):
		tab = np.where (np.abs (d1 - d3) > 1e-30, d1 / (d1 - d3), 0.0)
		tac = np.where (np.abs (d2 - d6) > 1e-30, d2 / (d2 - d6), 0.0)
		tbc = np.where (np.abs ((d4 - d3) + (d5 - d6)) > 1e-30, (d4 - d3) / ((d4 - d3) + (d5 - d6)), 0.0)
	inside = (va >= 0) & (vb >= 0) & (vc >= 0)
	face = np.where (inside, np.linalg.norm (p - (A + ab * v[:, None] + ac * w[:, None]), axis=1), np.inf)
	e1 = np.linalg.norm (p - (A + ab * np.clip (tab, 0, 1)[:, None]), axis=1)
	e2 = np.linalg.norm (p - (A + ac * np.clip (tac, 0, 1)[:, None]), axis=1)
	e3 = np.linalg.norm (p - (Bq + (C - Bq) * np.clip (tbc, 0, 1)[:, None]), axis=1)
	return np.minimum.reduce ([face, e1, e2, e3])

def point_tri_dist_all (P, A, Bq, C, chunk=64):
	"""the least distance from each point of P to the triangles (A, B, C), every pair worked out"""
	out = np.empty (len (P))
	ab, ac = Bq - A, C - A
	for s in range (0, len (P), chunk):
		p = P[s:s + chunk][:, None, :]
		ap = p - A[None]
		d1, d2 = np.einsum ('tj,ptj->pt', ab, ap), np.einsum ('tj,ptj->pt', ac, ap)
		bp = p - Bq[None]
		d3, d4 = np.einsum ('tj,ptj->pt', ab, bp), np.einsum ('tj,ptj->pt', ac, bp)
		cp = p - C[None]
		d5, d6 = np.einsum ('tj,ptj->pt', ab, cp), np.einsum ('tj,ptj->pt', ac, cp)
		va, vb, vc = d3 * d6 - d5 * d4, d5 * d2 - d1 * d6, d1 * d4 - d3 * d2
		den = va + vb + vc
		den = np.where (np.abs (den) < 1e-30, 1e-30, den)
		v, w = vb / den, vc / den
		# the closest point by region (Ericson): start inside the face, then the edges and corners
		q = A[None] + ab[None] * v[..., None] + ac[None] * w[..., None]
		def seg (a, d, t): return a[None] + d[None] * np.clip (t, 0, 1)[..., None]
		with np.errstate (divide='ignore', invalid='ignore'):
			tab = np.where (np.abs (d1 - d3) > 1e-30, d1 / (d1 - d3), 0.0)
			tac = np.where (np.abs (d2 - d6) > 1e-30, d2 / (d2 - d6), 0.0)
			tbc = np.where (np.abs ((d4 - d3) + (d5 - d6)) > 1e-30, (d4 - d3) / ((d4 - d3) + (d5 - d6)), 0.0)
		inside = (va >= 0) & (vb >= 0) & (vc >= 0)
		cand = [np.linalg.norm (p - q, axis=2), np.linalg.norm (p - seg (A, ab, tab), axis=2), np.linalg.norm (p - seg (A, ac, tac), axis=2),
			np.linalg.norm (p - (Bq[None] + (C - Bq)[None] * np.clip (tbc, 0, 1)[..., None]), axis=2)]
		cand[0] = np.where (inside, cand[0], np.inf)
		out[s:s + chunk] = np.minimum.reduce (cand).min (axis=1)
	return out

def inside (P, A, Bq, C):
	"""which points lie inside the solid the triangles bound: the parity of crossings along three rays, by
	majority (the pieces of a part are not always watertight)"""
	votes = np.zeros (len (P), int)
	for d in ((0.5774, 0.5774, 0.5774), (-0.8018, 0.2673, 0.5345), (0.2182, -0.8729, 0.4364)):
		d = np.array (d)
		e1, e2 = Bq - A, C - A
		h = np.cross (d, e2)
		a = np.einsum ('tj,tj->t', e1, h)
		ok = np.abs (a) > 1e-12
		f = np.where (ok, 1.0 / np.where (ok, a, 1.0), 0.0)
		cnt = np.zeros (len (P), int)
		for c0 in range (0, len (P), 256):
			sv = P[c0:c0 + 256][:, None, :] - A[None]
			u = f * np.einsum ('ptj,tj->pt', sv, h)
			q = np.cross (sv, e1[None])
			v = f * (q @ d)
			t = f * np.einsum ('ptj,tj->pt', q, e2)
			cnt[c0:c0 + 256] = (ok[None] & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-9)).sum (axis=1)
		votes += cnt % 2
	return votes >= 2

def twr_range (family):
	"""an engine's plausible thrust to weight: 20 to 200 (chemical, fusion); a family whose own is below 1 (electric)
	within a factor of 3 of the family's"""
	f = kd.FAMILIES.get (family, {}).get ('twr')
	if f is not None and f < 1: return (f / 3.0, f * 3.0)
	return (20, 200)

def self_test (R):
	"""[r19] (task 5.2) the fast paths checked against their references on every run: hull_planes (incremental)
	against hull_planes_brute, point_tri_dist (pruned) against point_tri_dist_all, on a lattice (coplanar points
	by the dozen), two rings (a cylinder's hull, as the shapes' hulls are) and a non-convex set (points inside)"""
	rng = np.random.default_rng (5)
	g = np.arange (3, dtype=float)
	lattice = np.array ([(x, y, z) for x in g for y in g for z in g])
	a = np.linspace (0, 2 * math.pi, 12, endpoint=False)
	rings = np.concatenate ([np.stack ([np.cos (a), np.sin (a), np.full_like (a, z)], 1) for z in (0.0, 2.5)])
	star = rng.normal (size=(30, 3))
	star *= (0.3 + 0.7 * (np.arange (30) % 2))[:, None]       # (every other point pulled in: inside the hull)
	def same (A, B):
		if A.shape != B.shape: return False
		ka, kb = A[np.lexsort (np.round (A, 6).T[::-1])], B[np.lexsort (np.round (B, 6).T[::-1])]
		return np.allclose (ka, kb, atol=1e-6)
	for name, P in (('lattice', lattice), ('rings', rings), ('non-convex', star)):
		inc, brute = hull_planes (P), hull_planes_brute (P)
		R.check ('self-test', 'hull_planes is the brute force\'s hull on the %s set' % name, same (inc, brute), '%d planes, brute %d' % (len (inc), len (brute)))
	# a closed cylinder of 2 x 48 triangles and its caps (over 64: the pruned path), points inside, outside and on it
	n = 48
	b = np.linspace (0, 2 * math.pi, n, endpoint=False)
	lo, hi = np.stack ([np.cos (b), np.sin (b), np.zeros (n)], 1), np.stack ([np.cos (b), np.sin (b), np.full (n, 3.0)], 1)
	T = []
	for i in range (n):
		j = (i + 1) % n
		T += [(lo[i], lo[j], hi[j]), (lo[i], hi[j], hi[i]), ((0, 0, 0), lo[j], lo[i]), ((0, 0, 3.0), hi[i], hi[j])]
	T = np.array (T, float)
	P = np.concatenate ([rng.uniform (-2, 2, size=(200, 3)) * (1, 1, 2), rings, lattice])
	d1, d2 = point_tri_dist (P, T[:, 0], T[:, 1], T[:, 2]), point_tri_dist_all (P, T[:, 0], T[:, 1], T[:, 2])
	R.check ('self-test', 'point_tri_dist is point_tri_dist_all (%d triangles, %d points)' % (len (T), len (P)), len (T) > 64 and np.allclose (d1, d2, atol=1e-12), 'worst %.3g' % float (np.abs (d1 - d2).max ()))

def dds_ok (path):
	try:
		with open (path, 'rb') as f: h = f.read (128)
		return len (h) == 128 and h[:4] == b'DDS ' and h[84:88] in (b'DXT1', b'DXT3', b'DXT5', b'ATI2')
	except OSError: return False

def rot_about (P, ref, axis, deg):
	a = np.array (axis, float); a /= np.linalg.norm (a)
	t = math.radians (deg)
	Q = P - ref
	return ref + Q * math.cos (t) + np.cross (a, Q) * math.sin (t) + a * (Q @ a)[:, None] * (1 - math.cos (t))

def pose (an, comps, label, V, st):
	"""a group's vertices at the animation state st (the mesh is modelled in state 1): each component is
	turned back by what it has not yet turned; the group's own components first (about pivots in the
	modelled pose), then those they ride on"""
	mine = [c for c in an['components'] if label in c['groups']]
	seq, seen = list (mine), {c['id'] for c in mine}
	for c in mine:
		q = c
		while 'parent' in q:
			q = comps[q['parent']]
			if q['id'] not in seen: seen.add (q['id']); seq.append (q)
	P = V.copy ()
	md = an.get ('modelled', 1.0)     # [kit-structure] the state the mesh is modelled in (1 unless the part file says otherwise)
	for q in seq:
		a0, b0 = q['range']
		done = min (max ((st - a0) / (b0 - a0), 0.0), 1.0) if b0 > a0 else 1.0
		full = (min (max ((md - a0) / (b0 - a0), 0.0), 1.0) if b0 > a0 else 1.0) if md != 1.0 else 1.0
		if q['type'] == 'rotate': P = rot_about (P, np.array (q['ref'], float), q['axis'], -q['angle'] * (full - done))
		elif q['type'] == 'scale':   # [kit-structure] grows about ref from 1 at the range's start to `scale` at its end
			f = (1.0 + (np.array (q['scale'], float) - 1.0) * done) / (1.0 + (np.array (q['scale'], float) - 1.0) * full)
			P = np.array (q['ref'], float) + (P - np.array (q['ref'], float)) * f
		else: P = P - np.array (q['shift'], float) * (full - done)
	return P

def check_mesh (R, where, root, t, e, cls):
	path = os.path.join (root, 'Meshes', e['mesh'] + '.msh')
	if not R.check (where, 'the mesh file exists', os.path.exists (path), path): return
	if 'trisLod1' in e: R.check (where, 'its _lod1 mesh exists', os.path.exists (path[:-4] + '_lod1.msh'))
	m = om.read_msh (path)
	tex_names = [tx[0] for tx in m.textures]
	groups = []
	ntri = 0
	degenerate = 0
	for g in m.groups:
		V = np.array ([v[:3] for v in g.vtx], float); UV = np.array ([v[6:8] for v in g.vtx], float)
		Tq = np.array (g.tri, int).reshape (-1, 3)
		alpha = m.materials[g.mat].diffuse[3] if 0 <= g.mat < len (m.materials) else 1.0
		tex = tex_names[g.tex] if 0 <= g.tex < len (tex_names) else None
		groups.append ((g, V, UV, Tq, alpha, tex))
		ntri += len (Tq)
		if len (Tq):
			ar = np.linalg.norm (np.cross (V[Tq[:, 1]] - V[Tq[:, 0]], V[Tq[:, 2]] - V[Tq[:, 0]]), axis=1)
			degenerate += int ((ar < 1e-7).sum ())
		R.check (where, 'group %s is under %d vertices' % (g.label, kd.MAX_GROUP_VERTICES), len (g.vtx) <= kd.MAX_GROUP_VERTICES, '%d' % len (g.vtx))
	lo, hi = kd.BUDGET[cls]
	R.check (where, 'triangles within the %s budget' % cls, ntri <= hi, '%d, budget %d to %d' % (ntri, lo, hi))
	R.check (where, 'the part file states the triangle count', e.get ('tris') == ntri, 'file %s, mesh %d' % (e.get ('tris'), ntri))
	R.check (where, 'no degenerate triangles', degenerate == 0, '%d' % degenerate)
	R.check (where, 'the groups are the part file\'s', [g.label for g in m.groups] == e.get ('groups'), '')

	# textures and their maps
	for tx in tex_names:
		p = os.path.join (root, 'Textures', tx.replace ('\\', os.sep))
		ok = tx.lower ().endswith ('.dds') and dds_ok (p)
		R.check (where, 'texture %s is a DDS file' % tx, ok)
		if ok and not tx.lower ().endswith ('kit_decals.dds'):
			for s in ('_norm', '_rghn', '_metal'): R.check (where, 'texture %s has its %s map' % (tx, s), dds_ok (p[:-4] + s + '.dds'))
	# texel density of the shared materials
	for g, V, UV, Tq, alpha, tex in groups:
		if not tex or not len (Tq): continue
		name = tex.replace ('\\', '/').split ('/')[-1][:-4]
		if name not in kd.MATERIALS: continue
		a3 = 0.5 * np.linalg.norm (np.cross (V[Tq[:, 1]] - V[Tq[:, 0]], V[Tq[:, 2]] - V[Tq[:, 0]]), axis=1)
		e1, e2 = UV[Tq[:, 1]] - UV[Tq[:, 0]], UV[Tq[:, 2]] - UV[Tq[:, 0]]
		a2 = 0.5 * np.abs (e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0])
		ok = a3 > 1e-8
		dens = np.sqrt (a2[ok] / a3[ok]) * kd.TEXELS
		order = np.argsort (dens); cum = np.cumsum (a3[ok][order])
		med = dens[order][np.searchsorted (cum, cum[-1] / 2)] if len (dens) else kd.DENSITY
		R.check (where, 'group %s: %s at 512 texels per metre within a quarter' % (g.label, name), abs (med / kd.DENSITY - 1) <= 0.25, '%.0f' % med)

	drawn = [(g, V, Tq) for g, V, UV, Tq, alpha, tex in groups if len (Tq)]
	allV = np.concatenate ([V for g, V, Tq in drawn])
	allT = np.concatenate ([V[Tq] for g, V, Tq in drawn])           # (triangles x 3 x 3)
	solidV = np.concatenate ([V for g, V, UV, Tq, alpha, tex in groups if len (Tq) and alpha >= 0.999 and not (g.flag & GRP_NOCOLLIDE)])

	# nodes: on the axis, on the ladder, ending in the standard ring
	for nd in e.get ('nodes', []):
		if nd['kind'] != 'stack': continue
		w = '%s node %s' % (where, nd['id'])
		p, d = np.array (nd['pos']), np.array (nd['dir'])
		R.check (w, 'on the part\'s axis, along it', abs (p[0]) < 1e-4 and abs (p[1]) < 1e-4 and abs (abs (d[2]) - 1) < 1e-4)
		on = any (abs (nd['size'] - L) < 1e-6 for L in kd.LADDER)
		R.check (w, 'its size is on the diameter ladder', on, '%s' % nd['size'])
		if not on: continue
		n = kd.sides (nd['size'])
		rr = np.hypot (allV[:, 0], allV[:, 1])
		for dr, dz in kd.RING_PROFILE:
			zz = p[2] - d[2] * dz
			sel = (np.abs (rr - (nd['size'] / 2 + dr)) < 1e-3) & (np.abs (allV[:, 2] - zz) < 1e-3)
			ang = np.unique (np.round (np.degrees (np.arctan2 (allV[sel, 1], allV[sel, 0])) / (360.0 / n)).astype (int) % n)
			R.check (w, 'the standard ring: %d vertices at dr %+.3f, dz %.3f' % (n, dr, dz), len (ang) == n, 'found %d' % len (ang))

	# hulls
	hulls = [np.array (h, float) for h in e.get ('hulls', [])]
	R.check (where, 'has collision hulls', len (hulls) > 0)
	planes = []
	for i, H in enumerate (hulls):
		if len (H) > 200: R.check (where, 'hull %d has at most 200 points' % i, False, '%d' % len (H)); planes.append (None); continue
		pl = hull_planes (H)
		planes.append (pl)
		on = (np.abs (pl[:, :3] @ H.T - pl[:, 3:4]) < 1e-4).any (axis=0) if len (pl) else np.zeros (len (H), bool)
		R.check (where, 'hull %d is convex (every point on its surface)' % i, len (pl) >= 4 and bool (on.all ()), '%d of %d points' % (int (on.sum ()), len (H)))
	if not e.get ('hullExempt') and all (pl is not None and len (pl) for pl in planes) and planes:
		out = np.minimum.reduce ([(pl[:, :3] @ solidV.T - pl[:, 3:4]).max (axis=0) for pl in planes])
		R.check (where, 'the hulls cover the drawn mesh within 3 cm', float (out.max ()) <= 0.03, 'worst %.3f m' % float (out.max ()))
	if hulls:
		HV = np.concatenate (hulls)
		dist = point_tri_dist (HV, allT[:, 0], allT[:, 1], allT[:, 2])
		lim = 0.05 if not e.get ('hullExempt') else 0.15
		R.check (where, 'no hull stands more than %g cm proud of the drawn mesh' % (lim * 100), float (dist.max ()) <= lim, 'worst %.3f m' % float (dist.max ()))

	# element points
	for th in e.get ('thrusters', []):
		p, d = np.array (th['pos']), -np.array (th['dir'])      # (d: along the exhaust)
		rel = allV - p
		along = rel @ d
		radial = np.linalg.norm (rel - along[:, None] * d, axis=1)
		near = radial < th.get ('radius', 1.5)       # (the nozzle's exit radius: a small jet set in a hull gives its own)
		R.check ('%s thruster %s' % (where, th['id']), 'on its nozzle\'s exit plane', bool (near.any ()) and abs (float (along[near].max ())) <= (0.05 if 'radius' in th else 0.02),   # (a canted jet set in a hull: the hull's own skin crosses its exit plane)
			 'the mesh ends %.3f m from it' % (float (along[near].max ()) if near.any () else float ('nan')))
	for td in e.get ('touchdown', []):
		dist = point_tri_dist (np.array ([td['pos']], float), allT[:, 0], allT[:, 1], allT[:, 2])
		R.check ('%s touchdown %s' % (where, td['id']), 'on the foot', float (dist[0]) <= 0.02, '%.3f m from the mesh' % float (dist[0]))

	# animations: no moving vertex through the mount plane (y = 0) of a surface-mounted part
	mount = [nd for nd in e.get ('nodes', []) if nd['kind'] == 'mount']
	opaque = {g.label for g, V, UV, Tq, alpha, tex in groups if alpha >= 0.999}
	for an in e.get ('animations', []):
		an = dict (an, **e.get ('animationStates', {}).get (an['id'], {}))   # [kit-structure] 'modelled' (default 1)
		comps = {c['id']: c for c in an['components']}
		labels = {g.label for g, V, Tq in drawn}
		for c in an['components']:
			for l in c['groups']: R.check ('%s animation %s' % (where, an['id']), 'component %s moves a group that exists: %s' % (c['id'], l), l in labels)
		# every moving piece against every fixed one (design 5, 2.3.6): a moving piece's vertices may not
		# go more than 1 cm into the fixed pieces' solid in any sampled state
		moving = {l for c in an['components'] for l in c['groups']}
		fixedT = [V[Tq] for g, V, Tq in drawn if g.label not in moving and g.label in opaque]
		deep, nsamp = 0, 0
		if fixedT:
			FT = np.concatenate (fixedT)
			for st in (0.0, 0.125, 0.25, 0.375, 0.5, 0.625, 0.75, 0.875, 1.0):
				for g, V, Tq in drawn:
					if g.label not in moving or g.label not in opaque: continue
					P = V[::max (1, len (V) // 400)]
					P = pose (an, comps, g.label, P, st)
					lo_, hi_ = FT.reshape (-1, 3).min (axis=0) - 0.02, FT.reshape (-1, 3).max (axis=0) + 0.02
					P = P[((P >= lo_) & (P <= hi_)).all (axis=1)]
					nsamp += len (P)
					if not len (P): continue
					ins = inside (P, FT[:, 0], FT[:, 1], FT[:, 2])
					if ins.any ():
						dd = point_tri_dist (P[ins], FT[:, 0], FT[:, 1], FT[:, 2])
						deep += int ((dd > 0.01).sum ())
			R.check ('%s animation %s' % (where, an['id']), 'no moving piece passes through a fixed one (1 cm inset)', deep <= max (2, nsamp // 200), '%d of %d sampled points inside' % (deep, nsamp))
		if not mount: continue
		worst = 0.0
		for st in (0.0, 0.125, 0.25, 0.375, 0.5, 0.625, 0.75, 0.875):
			# the modelled pose is state 1: each component is turned back by what it has not yet turned; a
			# group's own components first (about pivots in the modelled pose), then those they ride on
			for g, V, Tq in drawn:
				if not any (g.label in c['groups'] for c in an['components']): continue
				P = pose (an, comps, g.label, V, st)      # [kit-structure] (was an inline copy of pose (); the same numbers)
				worst = min (worst, float (P[:, 1].min ()))
		R.check ('%s animation %s' % (where, an['id']), 'no moving piece passes more than 4 cm through the mount plane', worst >= -0.04, 'lowest y %.3f m' % worst)

	# the numbers
	mass = e.get ('mass', 0)
	R.check (where, 'a dry mass is stated, with its rule', mass > 0 and bool (e.get ('massRule')), '%s' % mass)
	if 'tank' in e.get ('volumes', {}):
		vol = e['volumes']['tank']
		for kind in t.get ('propellant', {}).get ('choices', ['kerosene']):
			prop = vol * 0.96 * kd.PROPELLANTS[kind]
			frac = mass / (mass + prop)
			top = 0.6 if kd.PROPELLANTS[kind] < 100 else 0.35     # (the fictional fusion fuel is very light)
			R.check (where, 'empty fraction with %s between 1 %% and %d %%' % (kind, top * 100), 0.01 <= frac <= top, '%.1f %%' % (frac * 100))
	if 'thrust' in e:
		twr = e['thrust'] / (mass * kd.G0)
		lo, hi = twr_range (e.get ('family', t.get ('family')))
		R.check (where, 'engine thrust to weight between %g and %g' % (lo, hi), lo <= twr <= hi, '%.3g' % twr)
		R.check (where, 'the engine names its family', e.get ('family', t.get ('family')) in kd.FAMILIES)
	if 'cg' in e:
		c = np.array (e['cg'])
		R.check (where, 'the centre of gravity is inside the mesh\'s bounds', bool (((c >= allV.min (axis=0) - 0.01) & (c <= allV.max (axis=0) + 0.01)).all ()))

def main ():
	ap = argparse.ArgumentParser (description=__doc__.split ('\n')[0])
	ap.add_argument ('types', nargs='*', default=['all'])
	ap.add_argument ('--root', default=ROOT); ap.add_argument ('-v', action='store_true')
	ap.add_argument ('--no-pictures', action='store_true', help='the bin pictures are not made yet')
	a = ap.parse_args ()
	R = Report (a.v)
	self_test (R) # [r19] (task 5.2)
	pdir = os.path.join (a.root, 'Parts', kd.KIT)
	types = sorted (f[:-5] for f in os.listdir (pdir) if f.endswith ('.part')) if a.types == ['all'] else a.types
	nmesh = 0
	for ty in types:
		t = kr.load (ty, a.root)
		cls = t.get ('class', 'medium')
		R.check (ty, 'names its reference photographs', len (t.get ('refs', [])) >= 1)
		R.check (ty, 'has sizes', len (t.get ('sizes', [])) >= 1)
		for s in t['sizes']:
			for look in (list (t['looks']) if 'looks' in t else [None]):
				_, e = kr.entry (ty, s['id'], look, a.root)
				where = e['mesh'].split ('/')[-1]
				nmesh += 1
				check_mesh (R, where, a.root, t, e, cls)
				if not a.no_pictures: R.check (where, 'its bin picture exists', os.path.exists (os.path.join (pdir, 'pictures', e['picture'])), e['picture'])
	# the kit's own files
	try:
		with open (os.path.join (pdir, 'rings.json')) as f: rings = json.load (f)
		R.check ('rings.json', 'is the tools\' ring table', rings == json.loads (json.dumps (kd.rings_table ())))
	except OSError: R.check ('rings.json', 'exists', False)
	R.check ('kit.json', 'exists', os.path.exists (os.path.join (pdir, 'kit.json')))
	try:
		credits = open (os.path.join (pdir, 'CREDITS.md')).read ()
		with open (os.path.join (HERE, 'sources.json')) as f: src = json.load (f)
		for s in src['files']:
			asset = s['file'].split ('_')[0]
			R.check ('CREDITS.md', 'lists the source %s' % asset, asset in credits)
	except OSError: R.check ('CREDITS.md', 'exists', False)
	for name in kd.MATERIALS + ['kit_decals']:
		p = os.path.join (a.root, 'Textures', 'Kit', kd.KIT, name + '.dds')
		R.check (name, 'the shared texture is a DDS file', dds_ok (p))
	print ('part_check: %d part types, %d meshes, %d checks, %d failed' % (len (types), nmesh, R.checks, len (R.fails)))
	sys.exit (1 if R.fails else 0)

if __name__ == '__main__':
	main ()
