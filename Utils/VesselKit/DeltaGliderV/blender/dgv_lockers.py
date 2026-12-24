# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The two suit lockers in the sides of the nose's airlock: Meshes/DeltaGliderV/dgvp_lockers.msh and Src/Vessel/DeltaGliderV/DgvLockerMesh.h.

    blender -b --factory-startup -P dgv_lockers.py

Each a recess behind the opening dgv_nose.py leaves in the chamber's wall, with a suit in it, and its door. Made of the payloads' tiling
materials (dgv_payloads.py). Vessel frame, metres (x right, y up, z ahead)."""

import math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE)
import dgv_payloads as D
from dgv_payloads import *
from dgv_nose import LK
DEEP = .345          # how far they go back

def lockers (M):
	D.MOVES.clear (); y, z, h, w = LK['y'], LK['z'], LK['h'], LK['w']; wa, dk, al, wh, st = M ('wall'), M ('dark'), M ('alu'), M ('white'), M ('grey')
	for sx, n in ((1, 'R'), (-1, 'L')):
		f = Fr ((sx * .55, y, z), (0, 0, 1), (0, 1, 0), (-sx, 0, 0)); lo, hi = A3 (sx * .546, y - h / 2 - .012, z - w / 2 - .012), A3 (sx * (.55 + DEEP), y + h / 2 + .012, z + w / 2 + .012); hollow (wa, lo, hi, .012, '-x' if sx > 0 else '+x')
		at = lambda d, v, u: A3 (sx * (.55 + d), y + v - (.036 if abs (v) < .25 else 0), z + u)          # d deep in it
		box (al, at (.035, .092, -w / 2), at (DEEP - .01, .100, w / 2), .003, .001); lamp (M, at (.055, h / 2 - .0005, 0), -Y, .20, .02, 'Body', up=X); lamp (M, at (.055, .0915, 0), -Y, .20, .012, 'Body', up=X)
		# the helmet on its shelf, looking out: a shell, its neck ring, the gold visor in its rim, a lamp to each side
		c = at (.185, .100 + .128, 0); o = A3 (-sx, 0, 0); ball = lambda r, a0, a1, k: [(r * math.sin (a0 + (a1 - a0) * i / k) + 1e-5, -r * math.cos (a0 + (a1 - a0) * i / k)) for i in range (k + 1)]
		turned (wh, Fr (c, X, Z, Y), ball (.112, .62, math.pi, 18), 'plate', 40); turned (al, Fr (c - Y * .127, X, Z, Y), [(.088, 0), (.092, .004), (.092, .022), (.084, .026), (.070, .026)], 'plate', 40)
		v = Fr (c, Y, np.cross (o, Y), o); turned (M ('gold'), v, [(r_, -z_) for r_, z_ in ball (.1165, 1e-3, 1.02, 10)][::-1], 'plate', 40); tube (dk, [v (.1005 * math.cos (a), .1005 * math.sin (a), .0605) for a in np.arange (40) * math.pi / 20], .005, 'plate', 10, closed=True)
		for s in (1, -1): box (st, c + (-sx * .035 - .025, .055, s * .104 - .012), c + (-sx * .035 + .025, .087, s * .104 + .012), .008, .003); lamp (M, c + (-sx * .0605, .071, s * .104), o, .016, .020, 'Body', up=Y, mat='night')
		# the suit under it, folded over its bar: the chest with its connectors, the sleeves, the legs, boots below
		p = at (.185, .070, 0); tube (al, [at (.185, .072, -w / 2 + .002), at (.185, .072, w / 2 - .002)], .009, 'plate', 14)
		Pad (Fr (at (.135, -.045, 0), Z * -sx, Y, o), w - .035, .225, .075, m=4, e=2.6).make (M ('suit'), None, 17, 17); Pad (Fr (at (.245, -.085, 0), Z * -sx, Y, o), w - .055, .300, .075, m=4, e=2.6).make (M ('suit'), None, 13, 17)
		for s in (1, -1): Pad (Fr (at (.115, -.070, s * .086), Z * -sx, Y, o), .070, .260, .085, m=3, e=2.4).make (M ('suit'), None, 11, 17); box (M ('orange'), at (.028, -.125, s * .086 - .0365), at (.118, -.105, s * .086 + .0365), .012, .004); turned (al, Fr (at (.075, -.200, s * .086), X, Z, -Y), [(.030, 0), (.032, .004), (.032, .016), (.026, .018)], 'plate', 24)
		for u, v_, m in ((-.040, .010, 'blue'), (.040, .010, 'red'), (0, -.050, 'alu')): q = Fr (at (.060, v_, u), Z, Y, o); turned (al, q, [(.017, -.010), (.017, .008), (.013, .011), (.010, .011)], 'plate', 22); turned (M (m), Fr (q (0, 0, .008), q.x, q.y, q.z), [(.011, 0), (.010, .006), (.004, .007)], 'plate', 18)
		box (st, at (.038, -.130, -.045), at (.075, -.078, .045), .008, .003); box (dk, at (.0365, -.118, -.032), at (.040, -.090, .012), .003, .001)
		for s in (1, -1): q = at (.150, -h / 2 + .002, s * .062); Pad (Fr (q + A3 (-sx * .015, .018, 0), X, Z, Y), .235, .098, .060, m=3.2, e=2.6).make (wh, None, 13, 11); box (dk, q + (-.125 - sx * .010, 0, -.052), q + (.125 - sx * .010, .020, .052), .030, .005); tube (M ('suit'), [q + (sx * .040, .055, 0), q + (sx * .040, .145, 0)], .046, 'plate', 20); turned (al, Fr (q + (sx * .040, .140, 0), X, Z, Y), [(.047, 0), (.050, .004), (.050, .016), (.040, .018), (.036, .004)], 'plate', 24)
		# its door, hinged at its front edge: a leaf, vents, a latch, a name plate; gloves in a net inside
		q = move ('Suit' + n, 'Open the suit locker', 'Close the suit locker', 1, (sx * .546, 0, z + w / 2), (0, 1, 0), sx * 100, .9); g = lambda m: M (m, q); b = Fr (f (0, 0, .002), f.x, f.y, f.z)
		slab (g ('slate'), b, w - .006, h - .006, 0, .016, 'plate', .022, .005, 3, 6, caps=(1, 1)); slab (g ('dark'), Fr (b (0, -h / 2 + .125, .0155), f.x, f.y, f.z), w - .09, .150, 0, .0015, 'plate', .010, .001); [slab (g ('slate'), Fr (b (0, -h / 2 + .070 + k * .022, .016), f.x, unit (Y + .5 * f.z), unit (f.z - .5 * Y)), w - .10, .015, 0, .002, 'plate', .003, .001, 1, 2) for k in range (6)]
		slab (g ('dark'), Fr (b (-w / 2 + .045, .02, .016), f.x, f.y, f.z), .050, .130, 0, .004, 'plate', .012, .002); bar (g ('alu'), b (-w / 2 + .045, -.030, .018), b (-w / 2 + .045, .070, .018), .024, .008, f.z); slab (g ('white'), Fr (b (.0, h / 2 - .090, .016), f.x, f.y, f.z), .130, .046, 0, .0015, 'plate', .004, .0005); label (M, 'suit' + ('1' if sx > 0 else '2'), b (.0, h / 2 - .090, .0177), f.z, .030, part=q)
		for v_ in (-h / 2 + .10, h / 2 - .10): turned (g ('alu'), Fr (b (w / 2 - .002, v_ - .035, .012), X, Z, Y), [(.008, 0), (.008, .070)], 'plate', 14, (1, 1))
		box (g ('strap'), b (-.085, -.115, -.036), b (.085, -.085, -.002), .010, .003); [Pad (Fr (b (s * .042, -.075, -.002), -f.x, f.y, -f.z), .066, .160, .028, m=3, e=2.4).make (g ('suit'), None, 11, 13) for s in (1, -1)]

def main ():
	M = D.Mesh ('lockers'); lockers (M); ids, _, _ = D.export (M, os.path.join ('..', 'dgvp_lockers'), A3 (0, 0, 0), True); parts = {}
	for n, i in ids.items (): parts.setdefault (n.split ('_')[0], []).append (i)
	v = lambda q: '{%.4f, %.4f, %.4f}' % tuple (q)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The suit lockers in the nose's airlock (Meshes/DeltaGliderV/dgvp_lockers.msh), vessel frame. Written by", '// Utils/VesselKit/DeltaGliderV/blender/dgv_lockers.py. Do not edit by hand.', '', '#pragma once', '#include "DgvMove.h"', '', 'namespace dgvlockers {', '']
	for p, l in sorted (parts.items ()): o += ['static UINT %s[] = {%s};' % (p, ', '.join (map (str, l))), 'const UINT N%s = %d;' % (p, len (l))]
	o += ['', 'const dgvmove::Move MOVE[] = {'] + ['	{"%s", "%s", "%s", %s, N%s, %d, %s, %s, %.5f, %.1f, -1},' % (n, a, b, n, n, t, v (at), v (ax), am, tm) for n, a, b, t, at, ax, am, tm, _ in D.MOVES] + ['};', 'const int NMOVE = %d;' % len (D.MOVES), '', '} // namespace dgvlockers', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvLockerMesh.h'), 'w').write ('\n'.join (o))
if __name__ == '__main__': main ()
