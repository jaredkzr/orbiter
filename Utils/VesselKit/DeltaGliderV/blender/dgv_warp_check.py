# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The warp drive's clearances: its mesh against the ship's, and its parts against each other.

    blender -b dgv.blend -P dgv_warp_check.py -- [steps of the way: 20] [stowed,open,travel,self]

stowed: folded, gear up, the bay doors shut. open: folded, the doors and the radiator open. travel: the way out and the open ring, doors and
radiator open. self: its own parts, at the same steps (what turns on one pin is left out). Nothing is written."""

import math, os, sys, time
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE); sys.dont_write_bytecode = True
import dgv_lib as Lib
from mathutils.bvhtree import BVHTree
import dgv_payload_kit as Kit
import dgv_warp, dgv_warp_ring as W
import bpy

SWAP = np.array (((1, 0, 0), (0, 0, 1), (0, 1, 0)), float)          # Blender <-> Orbiter
def ship (state):
	"""one tree of all the ship's triangles in Orbiter's axes, and each triangle's object"""
	Lib.pose (state); V, F, who = [], [], []
	for o in bpy.data.collections['DGV'].all_objects:
		if o.type != 'MESH' or o.name in ('LampCabin',): continue
		o.data.calc_loop_triangles (); M = np.array (o.matrix_world); v = np.empty (len (o.data.vertices) * 3); o.data.vertices.foreach_get ('co', v); v = v.reshape (-1, 3) @ M[:3, :3].T + M[:3, 3]
		t = [tuple (len (V) + i for i in q.vertices) for q in o.data.loop_triangles]; V += [tuple (p) for p in v @ SWAP]; F += t; who += [o.name] * len (t)
	return BVHTree.FromPolygons (V, F), who, np.array (V)
def parts ():
	M = Kit.Mesh ('warp_drive'); dgv_warp.warp (M); P = {}
	for g in M.g.values ():
		if g.mat in ('parts', 'wear') or not g.f: continue
		v, f = P.setdefault (g.part, ([], [])); n = len (v); v += g.v; f += [(q[0] + n, q[i] + n, q[i + 1] + n) for q, *_ in g.f for i in range (1, len (q) - 1)]
	return {k: (np.array (v, float), f) for k, (v, f) in P.items ()}
def at (P, pose, k): M = pose.get (k); v = P[k][0]; return v if M is None else v @ M[:3, :3].T + M[:3, 3]
def against (P, pose, S, reach, still=True):
	"""[(distance, part, the ship's object, place)], nearest first; 0: they cross"""
	T, who, SV = S; out = []
	for k, (v0, f) in P.items ():
		if k == 'Body' and not still: continue
		v = at (P, pose, k); lo, hi = v.min (0) - reach, v.max (0) + reach; near = SV[((SV > lo) & (SV < hi)).all (1)]; A = BVHTree.FromPolygons ([tuple (p) for p in v], f); x = A.overlap (T)
		if x: out.append ((0.0, k, sorted ({who[b] for _, b in x}), tuple (v[f[x[0][0]][0]].round (2)))); continue
		best = reach, None, None
		for p in np.unique (v.round (3), axis=0):
			h = T.find_nearest (p, best[0])
			if h[0] is not None and h[3] < best[0]: best = h[3], who[h[2]], tuple (p.round (2))
		for p in near:
			h = A.find_nearest (p, best[0])
			if h[0] is not None and h[3] < best[0]: best = h[3], 'vertex', tuple (p.round (2))
		if best[1]: out.append ((round (best[0], 4), k, best[1], best[2]))
	return sorted (out, key=lambda q: q[0])
def link (n): return (n[0], int (''.join (c for c in n[1:] if c.isdigit ()))) if n[0] in 'RL' else ('Hub', 0) if n.startswith ('Hub') else (n, None)
def pinned (a, b):
	if {a, b} in ({'R12', 'L12'}, {'R2', 'BoomR3'}, {'L2', 'BoomL3'}): return True          # (the ring's lock; the booms' heads in their cups)
	(s, i), (t, j) = link (a), link (b)
	if 'Hub' in (a, b) and (a + b).replace ('Hub', '')[:4] in ('Post', 'Tray', 'Truc'): return True          # (the posts' pivots, the tray's catches, the carriages' rails)
	if a[:4] in ('Post', 'Tray') and b[:4] in ('Post', 'Tray'): return a[4:5] == b[4:5]          # (the tray's shoes run on its posts)
	if 'Truck' in a[:5] + b[:5] and (i or j): return a[5:6] == t or b[5:6] == s          # (they hold the links' pins)
	if i is None or j is None: return {a, b} in ({'Mast4', 'Hub'},) or a[:5] == b[:5] == 'BoomR' or a[:5] == b[:5] == 'BoomL'
	return abs (i - j) <= 1 and (s == t or 0 in (i, j)) and not (a[-1] in 'pm' and b[-1] in 'pm') or a.rstrip ('pm') == b.rstrip ('pm')
def itself (P, pose, skip=()):
	w = {k: at (P, pose, k) for k in P}; box = {k: (v.min (0), v.max (0)) for k, v in w.items ()}; T = {k: BVHTree.FromPolygons ([tuple (p) for p in w[k]], P[k][1]) for k in P}; ks = list (P); out = []
	for i, a in enumerate (ks):
		for b in ks[i + 1:]:
			if pinned (a, b) or (box[a][0] > box[b][1]).any () or (box[b][0] > box[a][1]).any (): continue
			x = T[a].overlap (T[b])
			if x: out.append ((a, b, len (x), tuple (w[a][P[a][1][x[0][0]][0]].round (2))))
	return out

if __name__ == '__main__':
	a = sys.argv[sys.argv.index ('--') + 1:] if '--' in sys.argv else []; steps = int (a[0]) if a else 20; what = a[1].split (',') if len (a) > 1 else ('stowed', 'open', 'travel', 'self'); R = dgv_warp.R; P = parts (); t0 = time.time ()
	fmt = lambda q: '  '.join ('%s %.3f %s %s' % (k, d, w, p) for d, k, w, p in q)
	if 'stowed' in what:
		q = against (P, W.pose (R, 0), ship ({'gear': 0}), .12); print ('STOWED, DOORS SHUT  least', fmt (q[:5])); print ('   moving', fmt ([k for k in q if k[1] != 'Body'][:5]))
	if 'open' in what or 'travel' in what: S = ship ({'gear': 0, 'bay': 1, 'radiator': 1})
	if 'open' in what: q = against (P, W.pose (R, 0), S, .12); print ('STOWED, DOORS OPEN  least', fmt (q[:4])); print ('   moving', fmt ([k for k in q if k[1] != 'Body'][:4]))
	if 'travel' in what:
		least = []
		for i in range (1, steps + 1):
			q = against (P, W.pose (R, i / steps), S, .6 if i < steps else 3, False); least += [(d, i / steps, k, w, p) for d, k, w, p in q[:3]]; print ('  way %.3f  least' % (i / steps), fmt (q[:2]))
		print ('TRAVEL least', sorted (least, key=lambda q: q[0])[:4])
	if 'self' in what:
		seen = {}
		for i in range (steps + 1):
			for a_, b, n, p in itself (P, W.pose (R, i / steps)): seen.setdefault ((a_, b), []).append ((round (i / steps, 3), n, p))
		print ('SELF', len (seen), 'pairs cross'); [print ('  ', k, [(t, n) for t, n, _ in v][:6], v[0][2]) for k, v in list (seen.items ())[:40]]
	print ('%.0f s' % (time.time () - t0))
