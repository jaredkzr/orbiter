# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The payloads of the DG-V's bay: Meshes/DeltaGliderV/Payloads/*.msh.

    blender -b --factory-startup -P dgv_payloads.py -- <work dir> [<id> ...]

Drawn in the ship's frame as they stand at the bay's front (x right, y up, z ahead; u = 2.9 - z runs aft from there), then moved to
each payload's own origin, its centre of mass. A payload's body keeps to the box its file draws (Config/DeltaGliderV/Payloads); see
check (). The living module has two meshes: its outside, and living_module_in, a cabin's inside with what day and night move.
Textures: dgv_payload_paint.py. Writes DgvPayloadMesh.h: groups and hinges. The warp drive: dgv_warp.py."""

import json, math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE)
import dgv_seat as S
from dgv_panel_kit import Grp, CLS, ROOT
from dgv_seat import A3, unit, Fr, loop, smooth
from dgv_payload_kit import *
from dgv_payload_kit import places
import dgv_warp
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import orbiter_msh as om

FRONT = 2.9

# ---------------------------------------------------------------- the living module

MX, MB, MT, CH = .97, -.55, 1.17, .115          # its box: half its width, bottom, top, the roof edges' bevel
IX, IB, IT, IC, ZF, ZA = .90, -.50, 1.105, .09, 2.80, -.030          # inside: walls, floor, ceiling, bevel, front and rear wall
DOOR = dict (y=.305, w=.70, h=1.45, r=.11)          # as dgv_lock.OUT: the airlock's outer door
def hull_loop (x, b, t, c, f=.05): return [(x, t - c), (x - c, t), (-x + c, t), (-x, t - c), (-x, b + f), (-x + f, b), (x - f, b), (x, b + f)]
def wall_open (g, z, side, x, b, t, c, d, grow=.012):
	"""an end wall with the door's opening"""
	from mathutils import Vector
	from mathutils.geometry import tessellate_polygon
	out = [(x, b), (x, t - c), (x - c, t), (-x + c, t), (-x, t - c), (-x, b)]; q = [(a, e + d['y']) for a, e in loop (d['w'] + 2 * grow, d['h'] + 2 * grow, d['r'] + grow, 8) (0)][::-1]; P = out + q; m = {}
	for t3 in tessellate_polygon ([[Vector ((*p, 0)) for p in k] for k in (out, q)]):
		V = [A3 (*P[i], z) for i in t3]; n = np.cross (V[1] - V[0], V[2] - V[0]); S.emit (g, m, V if n[2] * side < 0 else V[::-1], 'plate')
def rim (g, d, prof, inward=True):
	"""a band round the opening: (how far out from its edge, z), facing its middle or away from its own core"""
	R = np.array ([[A3 (a, e + d['y'], z) for a, e in loop (d['w'] + 2 * o, d['h'] + 2 * o, d['r'] + o, 8) (0)] for o, z in prof]); core = R.mean (0); mid = A3 (0, d['y'], 0); m = {}
	for a, b in zip (R, R[1:]):
		for i in range (len (a)):
			j = (i + 1) % len (a); q = [a[i], b[i], b[j], a[j]]; c = sum (q) / 4; to = (mid - c) * (1, 1, 0) if inward else c - core[[i, j]].mean (0); n = np.cross (q[1] - q[0], q[3] - q[0]) + np.cross (q[2] - q[1], q[3] - q[1]); S.emit (g, m, q if n @ to < 0 else q[::-1], 'plate')

def quilt (M, mat, f, w, l, h=.019, nu=1, nv=1, part='Body', tape=True, buttons=.30, m=9, e=3.0, n=(13, 13)):
	"""a blanket's field: many layers sewn together, soft at its edges, taped down at the corners, buttons that hold it"""
	p = Pad (f, w, l, h, sew=[(i / nv - .5) * l for i in range (1, nv)], depth=h * .45, m=m, e=e, round=.06); p.make (M (mat, part), None, *n)
	if tape:
		for sx in (1, -1):
			for sy in (1, -1): c, d = A3 (sx * (w / 2 - .055), sy * (l / 2 - .012), 0), .11; piece (M, 'tapekapton', on (Fr (p.at (c[0], c[1] - sy * .022, .0012), f.x, f.y, f.z), 0, 0, 0, .12 * sx * sy), d, .030, part)
	k, j = max (1, round (w / buttons)), max (1, round (l / buttons)); fast (M, [p.at ((a + .5) / k * w - w / 2, (b + .5) / j * l - l / 2, .0008) for a in range (k) for b in range (j)], f.z, 'eyelet', .016, part=part, up=f.y); return p
def module_out (M):
	w, al, dk, ye, an = M ('blanket'), M ('alu'), M ('dark'), M ('yellow'), M ('anod'); z0, z1 = 2.862, -.048; sh = MX - .022
	profile (w, hull_loop (sh, MB + .03, MT - .022, CH - .009), z1 + .004, z0 - .004, caps=(1, 0)); wall_open (an, z0 - .004, 1, sh, MB + .03, MT - .022, CH - .009, DOOR)
	st = [z0 - .032, 2.13, 1.41, .69, z1 + .032]
	for z in st:          # ring frames, with their cap strips and bolts
		for x, h, c in ((MX - .006, .032, CH), (MX, .012, CH)): solid (al, [[A3 (a, b, z + e) for a, b in hull_loop (*q)] for q, e in (((sh - .02, MB + .05, MT - .044, CH - .01), -h), ((x - .002, MB, MT - (MX - x) - .002, c), -h), ((x, MB, MT - (MX - x), c), -h + .002), ((x, MB, MT - (MX - x), c), h - .002), ((x - .002, MB, MT - (MX - x) - .002, c), h), ((sh - .02, MB + .05, MT - .044, CH - .01), h))], 'plate', (0, 0))
		for s in (1, -1): fast (M, [A3 (s * (MX - .006), y, z + e) for y in np.arange (MB + .11, MT - CH - .02, .118) for e in (-.022, .022)], (s, 0, 0), 'hexa', .0125)
		fast (M, [A3 (x, MT - .006, z + e) for x in np.arange (-.78, .79, .12) for e in (-.022, .022)], (0, 1, 0), 'hexa', .0125, up=Z)
	for i, (a, b) in enumerate (zip (st, st[1:])):          # blankets between them, a pad to a field
		zc, zl = (a + b) / 2, a - b - .072
		for s in (1, -1):
			for y0, y1 in ((MB + .075, .285), (.300, MT - CH - .012)): quilt (M, 'blanket', Fr (A3 (s * (sh - .004), (y0 + y1) / 2, zc), Z * s, Y, X * s), zl, y1 - y0, .0225, nv=2, tape=False)
			strip (M, 'tapekapton', A3 (s * (sh + .0004), .2925, zc - zl / 2), A3 (s * (sh + .0004), .2925, zc + zl / 2), Y, X * s, .024)
		for x0, x1 in ((-.83, -.012), (.012, .83)): quilt (M, 'blanket', Fr (A3 ((x0 + x1) / 2, MT - .026, zc), X, Z, Y), x1 - x0, zl, .0225, nv=2, tape=False)
	for s in (1, -1):          # keel rails, on the bay's
		box (al, (s * .575, MB, z1 + .01), (s * .665, MB + .034, z0 - .01), .006, .003)
		for z in (2.45, .33):          # trunnions: a fitting on the wall and its pin
			f = Fr (A3 (s * (sh - .004), .80, z), Z, Y, X * s); slab (al, f, .20, .20, 0, .0225, 'plate', .03, .0035, 3, 6); turned (M ('milled'), Fr (f (0, 0, .012), f.x, f.y, f.z), [(.050, 0), (.050, .0105), (.048, .0125), (.040, .0135), (.018, .0135), (.016, .0115), (0, .0115)], 'plate', 40, (0, 0)); fast (M, [f (a, b, .0225) for a in (-.08, 0, .08) for b in (-.08, .08)], f.z, 'hexa', .018)
	for s in (1, -1): bar (ye, A3 (s * .60, MT - .036, 2.03), A3 (s * .60, MT - .036, 1.51), .024, .0085, Y); bar (ye, A3 (s * .60, MT - .036, .59), A3 (s * .60, MT - .036, .09), .024, .0085, Y)          # (rails on the roof, low enough for the doors)
	# the front: the ring that meets the airlock's door, its soft seal, a keep-out line
	rim (al, DOOR, [(.012, z0 - .06), (.012, z0 + .014)]); rim (al, DOOR, [(.012, z0 + .014), (.090, z0 + .014), (.094, z0 + .010), (.094, z0 - .006)], False); rim (M ('rubber'), DOOR, [(.026, z0 + .012), (.028, z0 + .026), (.032, z0 + .032), (.036, z0 + .033), (.040, z0 + .030), (.042, z0 + .030), (.046, z0 + .033), (.050, z0 + .032), (.054, z0 + .026), (.056, z0 + .012)], False)
	q = [A3 (a, e + DOOR['y'], z0 + .014) for a, e in loop (DOOR['w'] + .150, DOOR['h'] + .150, DOOR['r'] + .07, 8) (0)]; L = np.cumsum ([0] + [np.linalg.norm (q[(i + 1) % len (q)] - q[i]) for i in range (len (q))]); R = []
	for t in np.arange (.04, L[-1], .11): i = int (np.searchsorted (L, t, 'right')) - 1; k = (t - L[i]) / (L[i + 1] - L[i]); R.append (q[i] * (1 - k) + q[(i + 1) % len (q)] * k)
	fast (M, R, Z, 'hexa', .017)
	for s in (1, -1):          # connectors for air, water and power beside the door, their placards, a bonding strap
		f = wallf (A3 (s * .72, .02, z0 - .012), Z); slab (M ('grey'), f, .24, .40, 0, .010, 'plate', .02, .0022, 2, 5); fast (M, [f (a, b, .010) for a, b in frame_line (.24, .40, .016, .18)], Z, 'torx', .0095); [plug (M, on (f, 0, y, .010), r, c) for y, r, c in ((.12, .036, 'blue'), (0, .042, 'orange' if s > 0 else None), (-.125, .031, 'blue'))]
		print_ (M, 'fill' if s > 0 else 'power', f, 0, .180, .010, .060 if s > 0 else .050); print_ (M, 'ground', f, 0, -.182, .010, .055); fast (M, [A3 (s * (.60 + .06 * i), .92, z0 - .004) for i in range (5)], Z, 'rivet', .009)
	# the rear: a pressure dome's ribs, a round hatch plate, the exhaust of its air, two lifting eyes
	f = Fr (A3 (0, .31, z1 + .004), X, Y, -Z); slab (w, f, 1.70, 1.44, 0, .010, 'plate', .10, .008, 3, 7); turned (al, on (f, 0, .02, .008), [(.40, 0), (.40, .010), (.398, .012), (.387, .0165), (.385, .018), (.350, .018), (.346, .016), (.340, .012), (.10, .012)], 'plate', 72, (0, 0)); fast (M, [f (.367 * math.cos (a), .02 + .367 * math.sin (a), .026) for a in np.arange (30) * math.pi / 15], -Z, 'hexa', .018)
	slab (M ('grey'), on (f, 0, .02, .019), .30, .30, 0, .0022, 'plate', .06, .0008, 1, 6); fast (M, [on (f, 0, .02) (a, b, .0212) for a in (-.12, .12) for b in (-.12, .12)], -Z, 'hexa', .014); turned (dk, on (f, 0, .02, .018), [(.075, 0), (.075, .010), (.072, .013), (.060, .014), (.056, .010), (.02, .010)], 'plate', 40)
	for s in (1, -1): grille (M, on (f, s * .62, .48, .009), .26, .16, kind='louv', frame='grey', d=.0062)
	label (M, 'module', (MX + .0005 - .0045, .62, 1.05), X, .085); label (M, 'module', (-MX - .0005 + .0045, .62, 1.05), -X, .085)
	for s in (1, -1):
		o = wallf (A3 (s * (MX - .0055), .14, 1.77), X * s); slab (M ('milled'), Fr (o (0, 0, -.004), o.x, o.y, o.z), .176, .118, 0, .0052, 'plate', .006, .0008, 1, 3); print_ (M, 'module', o, 0, 0, .0014); fast (M, [o (a, b, .0014) for a in (-.081, .081) for b in (-.052, .052)], X * s, 'rivet', .006)
		label (M, 'lift', (s * (MX - .004), .97, 2.45), (s, 0, 0), .05); label (M, 'stripes', (s * .46, MT - .003, 2.55), Y, .040, up=Z)
	label (M, 'keepout', (0, 1.085, z0 - .003), Z, .038); label (M, 'module', (0, MT - .003, 1.05), Y, .10, up=-Z)

SEAT, BEDW = -.02, .56          # the benches' top; a bed's width
# What a hand moves: id, the words to open and to shut it, how (0: slides, 1: turns), a point of its axis, the axis, how far [m or deg], how long [s],
# the part it rides on. A part is modelled shut. Turns are v cos a + (axis x v) sin a + .., as DgvPanel.h's.
MOVES, LAMPS, WATER = [], [], []
def move (part, opens, shuts, turn, at, axis, amount, time, on=''): MOVES.append ((part, opens, shuts, turn, A3 (*at), A3 (*axis), math.radians (amount) if turn else amount, time, on)); return part
def hollow (g, lo, hi, t, open_, shelf=None):
	"""a carcass of plates t thick between two corners, without its `open_` side ('-x', '+x', ..)"""
	lo, hi = np.minimum (lo, hi).astype (float), np.maximum (lo, hi).astype (float)
	for i, c in enumerate ('xyz'):
		for sg_, e in (('-', 0), ('+', 1)):
			if sg_ + c == open_: continue
			a, b = lo.copy (), hi.copy (); (b if e == 0 else a)[i] = lo[i] + t if e == 0 else hi[i] - t; box (g, a, b, .003, .0012, 2)
def sleeper (M, part, o, w, l, s, straps=False):
	"""a sleeping bag lying at o, its head ahead: a quilted sack, a zip down its open side, a collar, arm slits; straps that hold the sleeper"""
	p = Pad (Fr (o, X, Z, Y), w, l, .052, sew=(-.38, -.19, 0, .19, .38), depth=.007, m=4.5, e=3, round=.30); p.make (M ('bag', part), None, 17, 33); [seam (M, p, q, 'x', part, (0,)) for q in p.sew if abs (q) < l * .42]
	zx = -s * w * .30; T = np.linspace (-l * .36, l * .40, 15); x0, y0, w0, h0, wm, _ = PART['zip']; wm *= 1e-3
	for a, b in zip (T, T[1:]): k = min (1, (b - a) / wm); sheet (M ('parts', part), [[p.at (zx + v, t, .0011) for t in (a, b)] for v in (.0065, 0, -.0065)], [[((x0 + .5 + (w0 - 1) * q) / PW, (y0 + h0 * h) / PH) for q in (0, k)] for h in (0, .5, 1)], Y)
	e = p.at (zx, l * .385, .002); slab (M ('milled', part), Fr (e, Z, X, Y), .026, .010, 0, .004, 'plate', .003, .001, 2, 3); ribbon (M ('strap', part), smooth ([e + Y * .003 + Z * .010, e + Y * .006 + Z * .024, e + Y * .001 + Z * .042 + X * .004], 4), X, .009, .0012)
	c = Pad (Fr (o + (0, .010, l / 2 - .045), X, Z, Y), w - .09, .085, .058, m=3.0, e=2.4, round=.48); c.make (M ('bagw', part), None, 13, 9)
	for e in (1, -1):          # the arms' slits, bound
		q = Fr (p.at (e * w * .17, l * .27, .0008), X, Z, Y); slab (M ('webbing', part), q, .115, .020, 0, .0016, 'plate', .006, .0006, 1, 4); strip (M, 'stitch', q (-.050, 0, .0016), q (.050, 0, .0016), Z, Y, part=part)
	print_ (M, 'inv%d' % (1 if s > 0 else 2), Fr (p.at (s * w * .24, -l * .285, .0014), -X, -Z, Y), part=part, w=.054)
	if straps:
		for a in (-.22, .14):
			U = np.linspace (-w / 2 + .008, w / 2 - .008, 13); ribbon (M ('strap', part), [o + (-w / 2 - .004, -.006, a * l)] + [p.at (u, a * l, .0022) for u in U] + [o + (w / 2 + .004, -.006, a * l)], Z, .042, .0022); k = Fr (p.at (s * -.06, a * l, .0032), X, Z, Y); slab (M ('anod', part), k, .054, .052, 0, .0060, 'plate', .006, .002, 2, 4); slab (M ('milled', part), on (k, .006, 0, .0058), .034, .042, 0, .0032, 'plate', .004, .0012, 1, 4); print_ (M, 'load', on (k, .006, 0, .0090), w=.022, part=part)
def module_in (M):
	MOVES.clear (); LAMPS.clear ()
	fl, al, dk, st, wo, tp, wet = M ('grip'), M ('anod'), M ('dark'), M ('grey'), M ('locker'), M ('top'), M ('wet'); zb = 1.930          # (zb: where the living end begins)
	# ---- the shell: walls, ceiling, floor; honeycomb panels with open joints before a dark backing, tracks between them
	W = [(IX, IB), (IX, IT - IC), (IX - IC, IT), (-IX + IC, IT), (-IX, IT - IC), (-IX, IB)]; m = {}; bk = M ('rubber')
	for g, i in ((bk, 0), (bk, 1), (bk, 2), (bk, 3), (bk, 4)):
		a, b = W[i], W[i + 1]; o = .008; q = [A3 (*a, ZA), A3 (*b, ZA), A3 (*b, ZF), A3 (*a, ZF)]; n = np.cross (q[1] - q[0], q[2] - q[0]); to = A3 (0, .3, 1.4) - sum (q) / 4; S.emit (g, m, q if n @ to < 0 else q[::-1], 'plate')
	S.emit (bk, {}, [A3 (-IX, IB, ZA), A3 (IX, IB, ZA), A3 (IX, IB, ZF), A3 (-IX, IB, ZF)][::1], 'plate')
	f = bk.f[-1]; P = [np.array (bk.v[i]) for i in f[0]]; bk.f[-1] = (f[0], *f[1:]) if np.cross (P[1] - P[0], P[2] - P[0])[1] < 0 else (f[0][::-1], *f[1:])
	S.emit (bk, {}, [A3 (*p, ZA - .001) for p in W][::-1], 'plate'); wall_open (M ('wall'), ZF, -1, IX, IB, IT, IC, DOOR); zs = [ZA + .006, .625, 1.28, zb]; bev = lambda s, z: Fr (A3 (s * (IX - IC / 2), IT - IC / 2, z), Z * -s, unit (A3 (-s, 1, 0)), unit (A3 (-s, -1, 0)))
	for k, (a, b) in enumerate (zip (zs, zs[1:])):
		zc, L = (a + b) / 2, b - a - .008
		for s in (1, -1): panel (M, wallf (A3 (s * IX, .738, zc), -X * s), L, .505, id=('id6', 'id7', 'id4')[k] if s > 0 else ('id4', 'id5', 'id7')[k], pitch=.155, seed=k); panel (M, bev (s, zc), L, IC * 1.30, fix='torx', pitch=.20, inset=.012, t=.0095)
		panel (M, Fr (A3 (0, IT, zc), X, Z, -Y), 2 * (IX - IC) - .02, L, pitch=.20, id='id10' if k == 1 else None, seed=k + 2)
	for s in (1, -1): slab (st, wallf (A3 (s * IX, .160, (ZA + zb) / 2), -X * s), zb - ZA - .02, .52, 0, .006, 'plate', .004, .001, 1, 2)
	for s in (1, -1): track (M, A3 (s * IX, .450, zs[0] + .004), A3 (s * IX, .450, zb - .006), Y, -X * s, h=.044)          # (over the seats' backs: what is hung up is hung up here)
	panel (M, Fr (A3 (0, IT, (zb + ZF) / 2), X, Z, -Y), 2 * (IX - IC) - .02, ZF - zb - .01, pitch=.20, seed=5)
	for z0, z1 in ((ZA + .004, .66), (.666, 1.31), (1.316, zb), (zb + .006, ZF - .004)):
		w = .90 if z1 <= zb else .72; slab (fl, Fr (A3 (0, IB, (z0 + z1) / 2), X, Z, Y), w, z1 - z0, 0, .010, 'plate', .01, .0022, 2, 3); fast (M, [A3 (s * x, IB + .010, z) for s in (1, -1) for x in ((w / 2 - .035), .12) for z in (z0 + .030, z1 - .030)], Y, 'dzus', .017, up=Z); c = Fr (A3 (0, IB + .010, (z0 + z1) / 2), X, Z, Y)
		piece (M, 'scuff%d' % (int (z0 * 3) % 4), on (c, .02, -.08, 0, .7), .26, .15); piece (M, 'scuff%d' % (int (z0 * 5 + 2) % 4), on (c, -.12, .14, 0, -.5), .22, .12)
		for s in (1, -1): strip (M, 'dust', A3 (s * (w / 2 - .030), IB + .0104, z0 + .01), A3 (s * (w / 2 - .030), IB + .0104, z1 - .01), -X * s, Y, .055, start=.2 * (z0 > .6))
	for s in (1, -1): track (M, A3 (s * .245, IB + .010, ZA + .05), A3 (s * .245, IB + .010, ZF - .05), X, Y, h=.034)          # tracks for anything that is bolted down, and loops for the feet
	for z in (.42, .98, 1.72, 2.42):
		for s in (1, -1):
			a = A3 (s * .110, IB + .012, z); ribbon (M ('webbing'), smooth ([a + (-.078, .001, 0), a + (-.072, .030, 0), a + (-.045, .053, 0), a + (0, .060, 0), a + (.045, .053, 0), a + (.072, .030, 0), a + (.078, .001, 0)], 4), Z, .038, .0032)
			for e in (1, -1): q = Fr (a + (e * .078, -.0015, 0), X, Z, Y); slab (al, q, .030, .052, 0, .0040, 'plate', .005, .0012, 2, 4); fast (M, [q (0, t, .004) for t in (-.018, .018)], Y, 'torx', .0070, up=Z)
	rim (dk, DOOR, [(.012, ZF + .062), (.012, ZF - .014)]); rim (dk, DOOR, [(.012, ZF - .014), (.014, ZF - .017), (.043, ZF - .017), (.048, ZF - .013), (.052, ZF)], False)
	# the ceiling's lamps between two rails, vents in the bevels
	for s in (1, -1): track (M, A3 (s * .30, IT - .010, ZA + .05), A3 (s * .30, IT - .010, zb - .02), X, -Y, h=.036); [rail (M, A3 (s * .30, IT - .013, z), A3 (s * .30, IT - .013, z + .38), -Y) for z in (.14, .80, 1.46)]
	for z in EMER:          # the emergency lamps, red
		f = Fr (A3 (0, IT - .010, z), X, Z, -Y); slab (dk, f, .20, .075, 0, .010, 'plate', .012, .003); hoop (dk, f, .186, .064, .009, [(0, .009), (0, .0150), (.002, .0165), (.0085, .0165), (.0100, .0140)], 4); lamp (M, f (0, 0, .0146), -Y, .165, .043, 'Emer', mat='emer'); lamp (M, f (0, 0, .0143), -Y, .165, .043, 'Off', mat='redglass'); fast (M, [f (a, 0, .010) for a in (-.0962, .0962)], -Y, 'torx', .0056, up=Z)
	for z in (.27, .92, 1.57, 2.36): lamphouse (M, Fr (A3 (0, IT - .010, z), X, Z, -Y), .46, .20, 'Day', 'Off')
	for s in (1, -1):
		for z in (.30, .95, 1.60): grille (M, bev (s, z), .30, .068, frame='anodark', d=.0145); f = bev (s, z); slab (M ('wall'), on (f, 0, 0, .0), .28, .05, .009, .010, 'plate', .004, .0003, 1, 1)
	# ---- the rear wall: three columns of panels, air vents, outlets, the table's hinge, a handrail, stowage bags
	zr = ZA + .010; R = lambda x, y, z=0.0: wallf (A3 (x, y, ZA + z), Z); busy = lambda x, y: False
	panel (M, R (0, -.095), .890, .560, id='id1', dust='y-', pitch=.18); panel (M, R (0, .3575), .890, .325, id='id2', pitch=.18, skip=lambda x, y: abs (x) < .28 and y < 0); panel (M, R (0, .7725), .890, .485, id='id3', pitch=.18, skip=lambda x, y: abs (x) < .38 and y > .2)
	for s in (1, -1): panel (M, R (s * .670, .020), .430, .790, dust='y-', pitch=.19, seed=s + 2); panel (M, R (s * .670, .7200), .430, .590, id='id8' if s > 0 else 'id9', pitch=.19, seed=s + 1)
	f = R (0, 1.0605); slab (M ('edge'), f, 1.66, .078, 0, .0090, 'plate', .006, .0014, 2, 3); [grille (M, on (f, s * .42, 0, .0088), .70, .062, kind='perf', frame='edge', d=.0040) for s in (1, -1)]; print_ (M, 'air', f, 0, 0, .009, .072); f = R (0, -.440); slab (M ('edge'), f, .92, .105, 0, .0090, 'plate', .006, .0014, 2, 3); fast (M, [f (x, 0, .009) for x in (-.42, -.21, 0, .21, .42)], Z, 'torx', .0088); rail (M, A3 (-.34, .985, zr), A3 (.34, .985, zr), Z)
	for s in (1, -1):
		f = R (s * .60, .860, .010); grille (M, f, .26, .19, d=.012); print_ (M, 'air', f, .0, -.1085, 0, .075)
		# outlets: three sockets on a plate, a breaker beside them; their raceway goes up beside the vent
		f = R (s * .60, .560, .010); slab (st, f, .22, .17, 0, .010, 'plate', .012, .0022, 2, 5); [latch (M, 'Body', on (f, a, b, .010), .0075) for a in (-.094, .094) for b in (-.069, .069)]
		for i in range (3): plug (M, on (f, -.052 + .052 * i, .022, .010), .0165, 'blue' if s > 0 and i == 2 else 'orange' if s < 0 and i == 0 else None)
		print_ (M, 'power' if s > 0 else 'data', f, 0, -.037, .010, .062); q = R (s * .855, .74, .010); slab (M ('polyw'), q, .034, .52, 0, .013, 'plate', .006, .003, 2, 4); fast (M, [q (0, y, .013) for y in (-.23, -.08, .08, .23)], Z, 'torx', .0066); slab (M ('polyw'), R (s * .776, .560, .010), .136, .024, 0, .0095, 'plate', .004, .0022, 2, 3)
	print_ (M, 'table', R (-.330, .240, .010)); print_ (M, 'bunk', R (.330, .240, .010)); piece (M, 'smudge0', R (.30, .44, .010), .30, .24); piece (M, 'smudge1', R (-.02, .955, .010), .52, .13); piece (M, 'scuff1', R (-.31, -.27, .010), .20, .10); piece (M, 'scuff3', R (.24, -.33, .010), .22, .11)
	o = R (0, .700, .010); [bagbox (M, on (o, sx_ * .1225, 0), .232, .268, .115, tag='inv4' if sx_ > 0 else 'inv15', straps=(-.066, .066)) for sx_ in (1, -1)]; print_ (M, 'med', on (o, .1225, .098, .1165), w=.030, out=.004)
	# ---- the living end, both sides: benches with lockers, back cushions, reading lamps, nets
	zc, L = (ZA + zb) / 2 + .005, zb - ZA - .02; x1 = IX - .012; wa = M ('white')
	for s in (1, -1):
		xi = s * (IX - .46); xf = xi + s * .03; n = 'R' if s > 0 else 'L'; y0, y1, yc = IB + .012, SEAT - .115, -.262          # (above yc the second half of a bench is put away)
		box (wa, (xf, yc, ZA + .012), (xf + s * .012, y1, zb - .004), .004, .002); hollow (wa, (xf + s * .002, y0, ZA + .012), (s * x1, yc, zb - .004), .010, '-x' if s > 0 else '+x'); box (dk, (xi + s * .055, IB, ZA + .012), (s * x1, IB + .06, zb - .008), .004, .002); box (al, (xi, SEAT - .118, ZA + .012), (s * x1, SEAT - .088, zb - .004), .008, .004)
		e = wallf (A3 (xi, SEAT - .103, zc), -X * s); fast (M, [e (u, 0, 0) for u in np.linspace (-L / 2 + .05, L / 2 - .05, 9)], e.z, 'torx', .0076)
		for i in range (4): z = ZA + .02 + i * (L / 3); box (wa, (xf, y0, z - .008), (s * x1, yc, z + .012), .004, .002)
		for i in range (3):          # the lockers: a flap that folds down, bags in them
			z0 = ZA + .03 + i * (L / 3); zm = z0 + L / 6 - .01; w = L / 3 - .022; q = move ('Bench%s%d' % (n, i + 1), 'Open the locker', 'Close the locker', 1, (xi + s * .028, -.4225, zm), (0, 0, s), 84, .7)
			f = wallf (A3 (xi + s * .030, -.285, zm), -X * s); front (M, q, f, w, .275, (0, .092), ((.215, -.090, .070, .026),), tag='inv%d' % (i + 1 + (3 if s < 0 else 0)), tag_at=(-.205, -.092), wear=i + (s < 0)); label (M, 'stow%d' % (i + 1), f (-.235, .090, .0104), f.z, .030, part=q, out=.0006); slab (M ('grey', q), Fr (f (0, 0, .0004), f.x, f.y, -f.z), w - .04, .235, 0, .0020, 'plate', .012, .0008, 1, 4)          # (its lining)
			c = (('bag', 'olive', 'bagw'), ('bagw', 'bag', 'olive'), ('bagw', 'olive', 'bagw'))[(i + (s < 0)) % 3]
			for k in range (3): pack (M (c[k]), A3 (xf + s * .17, y0 + .012, zm + (k - 1) * w * .31), .26, .150 - .02 * ((k + i) % 2), w * .29); ribbon (M ('strap'), [A3 (xf + s * .030, y0 + .04, zm + (k - 1) * w * .31), A3 (xf + s * .034, y0 + .08, zm + (k - 1) * w * .31), A3 (xf + s * .036, y0 + .125, zm + (k - 1) * w * .31)], Z, .025); print_ (M, 'inv%d' % ((k * 2 + i * 3 + (s < 0)) % 15 + 1), wallf (A3 (xf + s * .034, y0 + .060, zm + (k - 1) * w * .31 + .045), -X * s), w=.048)
			cushion (M, 'seat', 'seat2', A3 (s * (IX - .235), SEAT - .088, z0 + L / 6 - .012), X, Z, Y, .432, L / 3 - .008, .092, sew=(-.10, .10), hollow=.010, used=1); cushion (M, 'seat', 'seat2', A3 (s * (IX - .012), .235, z0 + L / 6 - .012), Z, Y, -X * s, L / 3 - .008, .36, .062, sew=(-.06, .06), used=1); belt (M, A3 (s * (IX - .070), SEAT + .004, z0 + L / 6 - .012), Z, Y, -X * s, .40)
		for z in (.62, 1.28):          # a reading lamp on a short neck
			o = A3 (s * (IX - IC / 2 - .007), IT - IC / 2 - .007, z); f = Fr (o, Z, unit (A3 (-s, 1, 0)), unit (A3 (-s, -1, 0))); turned (dk, f, [(.026, 0), (.026, .005), (.0245, .0070), (.0140, .0085), (.0110, .0130)], 'plate', 28); p = smooth ([f (0, 0, .010), f (0, .004, .022), f (0, .010, .034)], 6); tube (dk, p, .0055, 'plate', 10); [turned (dk, Fr (p[i], f.x, f.y, f.z), [(.0052, 0), (.0068, .0008), (.0068, .0018), (.0052, .0026)], 'plate', 14, (0, 0)) for i in range (2, 11, 2)]
			q = unit (A3 (-s * .55, -1, 0)); h = Fr (p[-1] - q * .004, Z, np.cross (q, Z), q); turned (al, h, [(.008, -.013), (.0125, -.012), (.0170, -.006), (.0225, .003), (.0252, .010), (.0262, .020), (.0268, .0335), (.0262, .0348), (.0245, .0348), (.0236, .0335), (.0225, .0285)], 'plate', 32, (1, 0)); [turned (M ('anodark'), h, [(.0262, .0130 + .0044 * i), (.0271, .0136 + .0044 * i), (.0271, .0146 + .0044 * i), (.0263, .0154 + .0044 * i)], 'plate', 32, (0, 0)) for i in range (4)]
			lamp (M, h (0, 0, .029), q, .030, .030, 'Read%s%d' % ('R' if s > 0 else 'L', 1 if z < 1 else 2), up=Z, mat='lamp'); LAMPS.append (tuple (h (0, 0, .03)) + tuple (q))
	# ---- night and day: the upper beds, folded against the wall by day (as modelled: night); the benches' second half; the table
	hy = .485
	for s, n in ((1, 'R'), (-1, 'L')):
		p = 'Bunk' + n; xh, xo = s * (IX - .014), s * (IX - .014 - BEDW); al_, ba = M ('anod', p), M ('grey', p); z0, z1 = ZA + .045, zb - .020
		box (al_, (xh, hy - .002, z0), (xo, hy + .036, z0 + .034), .008, .003); box (al_, (xh, hy - .002, z1 - .034), (xo, hy + .036, z1), .008, .003); box (al_, (xo, hy - .002, z0), (xo + s * .036, hy + .036, z1), .008, .003); box (al_, (xh, hy - .002, z0), (xh - s * .036, hy + .036, z1), .008, .003); box (ba, (xh - s * .03, hy + .006, z0 + .03), (xo + s * .03, hy + .030, z1 - .03), .004, .002)
		for i in range (3): l = (z1 - z0 - .08) / 3; cushion (M, 'seat', 'seat2', A3 ((xh + xo) / 2, hy + .006, z0 + .04 + l * (i + .5)), X, Z, -Y, BEDW - .08, l - .010, .040, sew=(-.09, .09), part=p, used=1)          # (its underside: the bench's upper back by day)
		cushion (M, 'linen', None, A3 ((xh + xo) / 2, hy + .030, (z0 + z1) / 2), X, Z, Y, BEDW - .06, z1 - z0 - .06, .060, part=p); Pad (Fr (A3 ((xh + xo) / 2, hy + .078, z1 - .22), X, Z, Y), BEDW - .16, .30, .034, m=2.6, e=2.2).make (M ('canvas', p), None, 13, 13)
		sleeper (M, p, A3 ((xh + xo) / 2, hy + .086, (z0 + z1) / 2 - .16), BEDW - .10, z1 - z0 - .44, s)
		for z in (z0 + .30, z1 - .75):
			c, hw = (xh + xo) / 2, BEDW / 2 - .012; P = smooth ([A3 (c + e * hw, hy + h, z) for e, h in ((-1, .034), (-.97, .080), (-.88, .116), (-.70, .137), (-.35, .1415), (0, .1425), (.35, .1415), (.70, .137), (.88, .116), (.97, .080), (1, .034))], 4)
			ribbon (M ('strap', p), P, Z, .044, .0024); k = Fr (A3 (c - s * .06, hy + .1430, z), X, Z, Y); slab (M ('anod', p), k, .054, .052, 0, .0060, 'plate', .006, .002, 2, 4); slab (M ('milled', p), on (k, .006, 0, .0058), .034, .042, 0, .0032, 'plate', .004, .0012, 1, 4)          # (what holds it all while the bed stands up)
		e = wallf (A3 (xo, hy + .017, .95), -X * s); label (M, 'bunk', e (0, 0, 0), e.z, .024, part=p, out=.0006); hoop (M ('dark', p), on (e, -.34 * s, 0, 0), .140, .028, .008, [(0, -.001), (0, .0022), (.0012, .0032), (.0040, .0032), (.0052, .0010)], 4); slab (M ('rubber', p), on (e, -.34 * s, 0, 0), .132, .021, -.001, .0009, 'plate', .006, .0002, 1, 4); fast (M, [e (u, 0, 0) for u in (-.90, -.60, .60, .90)], e.z, 'torx', .0080, part=p); print_ (M, 'bunk', e, .34 * s, 0, 0, .046, p); strip (M, 'chips', e (-.5, .0175, .0), e (.5, .0175, .0), Y, e.z, .009, p)
		for z in (z0 + .017, z1 - .017): turned (dk, Fr (A3 (xh, hy + .017, z - .024 * (1 if z < 1 else -1) - .02), X, Y, Z), [(.013, 0), (.016, .002), (.016, .038), (.013, .040)], 'plate', 24, (1, 1))
		q = 'Straps' + n          # (up by day)
		for z in (z0 + .12, z1 - .12): a, b = A3 (xo + s * .018, hy + .036, z), A3 (s * (IX - .055), IT - .055, z); ribbon (M ('strap', q), [a, (a + b) / 2, b], Z, .038, .0022); box (M ('anod', q), a - (.012, .006, .026), a + (.012, .014, .026), .004, .002); k = Fr (a * .7 + b * .3, Z, unit (b - a), unit (np.cross (Z, b - a)) * s); slab (M ('anod', q), k, .048, .050, -.0035, .0060, 'plate', .005, .0016, 2, 4, low=True, caps=(1, 1))
		q = 'Ext' + n; xe = s * (IX - .46 - .004); w = BEDW - .46 + .06          # a bench's second half: night, level with it
		box (M ('anod', q), (xe, SEAT - .100, z0), (xe - s * w, SEAT - .078, z1), .008, .004); [cushion (M, 'seat', 'seat2', A3 (xe - s * w / 2, SEAT - .078, z0 + (z1 - z0) / 3 * (i + .5)), X, Z, Y, w - .012, (z1 - z0) / 3 - .010, .080, part=q) for i in range (3)]
		Pad (Fr (A3 (s * (IX - .27), SEAT + .002, zb - .22), X, Z, Y), .42, .30, .055, m=2.6, e=2.2).make (M ('canvas', 'Bedding' + n), None, 13, 13); sleeper (M, 'Bedding' + n, A3 (s * (IX - .275), SEAT + .008, .74), .50, 1.42, s, True)
	ty, za, zm, ze, tw = .205, zr + .030, .690, 1.340, .258          # the table, modelled up: two leaves, the front one folds under the rear, both then hang down the wall
	for p, a, b in (('TableA', za, zm - .002), ('TableB', zm + .002, ze)):
		z_, l = (a + b) / 2, b - a; slab (M ('top', p), Fr (A3 (0, ty, z_), X, Z, Y), 2 * tw, l, -.0115, .010, 'plate', .035 if p == 'TableB' else .012, .0022, 3, 6, low=True, caps=(1, 1)); hoop (M ('anod', p), Fr (A3 (0, ty, z_), X, Z, Y), 2 * tw + .003, l + .001, .035 if p == 'TableB' else .012, [(.0040, -.0122), (.0008, -.0112), (0, -.009), (0, .0080), (.0010, .0104), (.0040, .0106)], 6)
		u = Fr (A3 (0, ty - .0115, z_), -X, Z, -Y); hoop (M ('grey', p), u, 2 * tw - .030, l - .034, .020, [(0, 0), (.001, .0085), (.003, .0098), (.012, .0098), (.014, .0085), (.016, 0)], 5); [slab (M ('grey', p), on (u, 0, v), 2 * tw - .058, .016, 0, .0075, 'plate', .002, .002, 2, 2) for v in (-l * .17, l * .17)]; fast (M, [u (x, y, 0) for x, y in frame_line (2 * tw, l, .040, .22)], -Y, 'insert', .011, part=p, up=Z)          # (its underside: ribs, inserts)
		g = M ('anod', p); [box (g, (s * (tw + .0012), ty - .008, a + .045), (s * (tw + .0075), ty + .0135, b - .06), .003, .0022) for s in (1, -1)]          # (its rails, for clamps)
	print_ (M, 'table', Fr (A3 (0, ty - .0115, (zm + ze) / 2), -X, Z, -Y), part='TableB', w=.11); T = lambda z: Fr (A3 (0, ty + .010, z), X, Z, Y)
	for s in (1, -1): loops (M, 'TableA', on (T ((za + zm) / 2), s * .150, 0), .028, .46); loops (M, 'TableB', on (T ((zm + ze) / 2), s * .150, 0), .028, .44)
	piece (M, 'smudge0', on (T (.42), .04, .02, 0, .8), .34, .30, 'TableA'); piece (M, 'stain', on (T (.24), -.05, .0), part='TableA'); piece (M, 'smudge1', on (T (1.08), -.03, .0, 0, 2.4), .36, .32, 'TableB')
	for q, z in (('TableA', za + .11), ('TableA', zm - .11), ('TableB', zm + .11), ('TableB', ze - .11)):
		tube (M ('webbing', q), [A3 (x, ty + .0128, z) for x in np.linspace (-tw + .014, tw - .014, 5)], .0024, 'plate', 8)
		for e in (1, -1): h = Fr (A3 (e * (tw - .012), ty + .010, z), X, Z, Y); turned (M ('dark', q), h, [(.0085, 0), (.0085, .0016), (.0060, .0024), (.0045, .0052), (.0062, .0062), (.0062, .0075), (.0040, .0085)], 'plate', 18)
	p = 'Leg'; tube (M ('anod', p), [A3 (0, IB + .026, 1.02), A3 (0, IB + .23, 1.02)], .0265, 'plate', 28); tube (M ('milled', p), [A3 (0, IB + .22, 1.02), A3 (0, ty - .022, 1.02)], .0225, 'plate', 28); turned (M ('dark', p), Fr (A3 (0, IB + .205, 1.02), X, Z, Y), [(.0268, 0), (.0320, .002), (.0330, .004), (.0330, .030), (.0320, .032), (.0230, .035)], 'plate', 32, (0, 0)); [turned (M ('dark', p), Fr (A3 (0, IB + .209 + .0052 * k, 1.02), X, Z, Y), [(.0328, 0), (.0342, .0008), (.0342, .0026), (.0328, .0034)], 'plate', 32, (0, 0)) for k in range (5)]
	f = Fr (A3 (0, IB + .010, 1.02), X, Z, Y); turned (M ('anod', p), f, [(.085, 0), (.085, .0062), (.083, .0080), (.060, .0095), (.034, .0170), (.0270, .0200)], 'plate', 40); fast (M, [f (.072 * math.cos (a), .072 * math.sin (a), .0087) for a in np.arange (6) * math.pi / 3], Y, 'torx', .0088, part=p); slab (M ('anod', p), Fr (A3 (0, ty - .022, 1.02), X, Z, -Y), .16, .10, 0, .010, 'plate', .02, .003, 2, 6)
	box (al, (-tw, ty - .040, zr), (tw, ty - .012, za - .006), .006, .003); fast (M, [A3 (x, ty - .026, za - .006) for x in np.linspace (-tw + .03, tw - .03, 6)], Z, 'torx', .0080); turned (M ('milled'), Fr (A3 (-tw + .02, ty - .004, za - .014), Z, Y, X), [(.0045, 0), (.0045, 2 * tw - .04)], 'plate', 14, (1, 1)); [turned (al, Fr (A3 (-tw + .02 + (2 * tw - .04) * i / 9, ty - .004, za - .014), Z, Y, X), [(.0075, .001), (.0088, .002), (.0088, (2 * tw - .04) / 9 - .002), (.0075, (2 * tw - .04) / 9 - .001)], 'plate', 16, (1, 1)) for i in range (9)]          # (a piano hinge)
	# cups and a book, on the table by day
	for x, z, c, q in ((.17, .52, 'coffee', 'CupA'), (-.16, .98, 'juice', 'CupB')): drinkpouch (M, q, A3 (x, ty + .012, z), Z, X * (1 if x > 0 else -1) * -1, Y, .105, .150, 'blue', c)
	b = M ('casedark', 'Book'); box (b, (-.19, ty + .010, .30), (-.06, ty + .0125, .48), .004, .0008); box (b, (-.19, ty + .0258, .30), (-.06, ty + .0283, .48), .004, .0008); box (M ('linen', 'Book'), (-.178, ty + .0125, .304), (-.063, ty + .0258, .476), .002, .0006); [tube (M ('milled', 'Book'), [A3 (-.1845 + .0088 * math.cos (a), ty + .019 + .0125 * math.sin (a), z) for a in np.arange (18) * math.pi / 9], .0010, 'plate', 6, closed=True) for z in np.linspace (.318, .462, 13)]
	k = Fr (A3 (-.122, ty + .0283, .39), Z, -X if 0 else X, Y); slab (M ('polyw', 'Book'), k, .105, .055, 0, .0004, 'plate', .003, .0001, 1, 3); print_ (M, 'inv5', k, 0, 0, .0004, .090, 'Book'); ribbon (M ('strap', 'Book'), [A3 (-.0755, ty + .0098, .299), A3 (-.0755, ty + .0290, .2992), A3 (-.0755, ty + .0292, .39), A3 (-.0755, ty + .0290, .4808), A3 (-.0755, ty + .0098, .481)], X, .008, .0009)
	# ---- the front end, to port: the closed washroom
	xw = -.372; za_, zf_, yb, yt = 2.0775, 2.7125, -.4600, 1.0100; xi_ = xw - .034          # (the doorway)
	box (wet, (-IX + .004, IB + .004, zb), (xw, IT - .004, zb + .034), .006, .003)
	for lo, hi in (((xi_, IB + .004, zb + .02), (xw, IT - .004, za_)), ((xi_, IB + .004, zf_), (xw, IT - .004, ZF - .003)), ((xi_, yt, za_ - .01), (xw, IT - .004, zf_ + .01)), ((xi_, IB + .004, za_ - .01), (xw, yb, zf_ + .01))): box (wet, lo, hi, .004, .002)
	for lo, hi in (((xw - .012, yb, za_ - .002), (xw + .003, yt, za_ + .006)), ((xw - .012, yb, zf_ - .006), (xw + .003, yt, zf_ + .002)), ((xw - .012, yt - .006, za_), (xw + .003, yt + .002, zf_)), ((xw - .012, yb - .002, za_), (xw + .003, yb + .006, zf_))): box (M ('rubber'), lo, hi, .003, .0012)
	e = wallf (A3 (xw, 0, 0), X); fast (M, [A3 (xw, y, z) for z in (za_ - .040, zf_ + .042) for y in np.arange (yb + .02, yt + .05, .18)], X, 'torx', .0084); strip (M, 'dust', A3 (xw, IB + .032, zb + .04), A3 (xw, IB + .032, za_ - .01), Y, X)
	# its door: two leaves that fold out against each other, the front one on the jamb
	zd = 2.395; wa_ = move ('WcA', 'Open the washroom', 'Close the washroom', 1, (xw + .018, 0, zf_ - .006), (0, 1, 0), -81, 1.2); wb_ = move ('WcB', '', '', 1, (xw - .002, 0, zd), (0, 1, 0), 162, 1.2, 'WcA')
	for q, z, hx in ((wa_, zd + .154, -.004), (wb_, zd - .154, -.006)):
		d = Fr (A3 (xw, .275, z), Z, Y, X); slab (M ('wet', q), d, .303, 1.445, 0, .0145, 'plate', .012, .002, caps=(1, 1)); hoop (M ('edge', q), d, .3026, 1.4446, .012, [(0, .0125), (.0004, .0150), (.0014, .0160), (.0080, .0160), (.0092, .0150), (.0094, .0140)], 5)
		for y, h in ((-.40, .46), (.12, .50)):
			pw = .152 if q == wb_ else .19; f = Fr (d (.052 if q == wb_ else 0, y, .0145), d.x, d.y, d.z); slab (M ('wall', q), f, pw, h, 0, .0030, 'plate', .025, .0012, 2, 6); hoop (M ('edge', q), f, pw + .016, h + .016, .032, [(0, 0), (.0004, .0034), (.0014, .0042), (.0066, .0042), (.0078, .0030)], 6)
		fast (M, [d (u, v, .016) for u in (-.142, .142) for v in (-.66, -.33, 0, .33, .66)], X, 'rivet', .0052, part=q)
	d = Fr (A3 (xw, .275, zd), Z, Y, X); r = wallf (A3 (xw + .0145, .275, zd), X)          # (r: x to its reader's right)
	hoop (M ('dark', wb_), d (0, 0, 0) is not None and Fr (d (-.265, -.06, .0145), d.x, d.y, d.z), .062, .175, .018, [(0, 0), (0, .0030), (.0014, .0044), (.0050, .0044), (.0064, .0010)], 5); slab (M ('rubber', wb_), Fr (d (-.265, -.06, .0145), d.x, d.y, d.z), .052, .165, 0, .0012, 'plate', .014, .0004, 1, 5); bar (M ('anod', wb_), d (-.265, -.125, .0155), d (-.265, .005, .0155), .024, .008, X); screen (M, 'vacant', d (-.245, .085, .0155), X, .066, .032, wb_); label (M, 'wc', d (-.155, .60, .0150), X, .050, part=wb_)
	hoop (M ('dark', wb_), wallf (d (-.245, .085, .0145), X), .076, .042, .005, [(0, 0), (0, .0026), (.0008, .0034), (.0036, .0034), (.0048, .0024)], 3); piece (M, 'smudge1', wallf (d (-.215, .02, .0147), X), .11, .30, wb_); piece (M, 'scuff2', wallf (d (.10, -.655, .0147), X), .20, .08, wa_)
	for y in (-.55, 0, .55): turned (M ('anod', wa_), Fr (d (.306, y - .05, .010), X, Z, Y), [(.0085, 0), (.010, .0014), (.010, .0986), (.0085, .10)], 'plate', 20, (1, 1)); turned (M ('anod', wb_), Fr (d (0, y - .05, -.002), X, Z, Y), [(.006, 0), (.006, .10)], 'plate', 12, (1, 1))
	# the washroom itself: lining, seat with its hose, basin under a mirror, rails, a lamp
	zi, zo = zb + .036, ZF - .004; xo_ = -IX + .004; xm = (xi_ + xo_) / 2; wh = M ('polyw')
	slab (fl, Fr (A3 (xm, IB, (zi + zo) / 2), X, Z, Y), xi_ - xo_ - .01, zo - zi - .01, 0, .012, 'plate', .01, .003, 2, 3); panel (M, wallf (A3 (xo_, .27, (zi + zo) / 2), X), zo - zi - .008, 1.48, id='id5', fix='torx', pitch=.20, dust='y-'); slab (M ('wall'), Fr (A3 (-(IX - IC / 2), IT - IC / 2, (zi + zo) / 2), Z, unit (A3 (1, 1, 0)), unit (A3 (1, -1, 0))), zo - zi - .008, IC * 1.30, 0, .010, 'plate', .008, .0015, 2, 4)
	box (wa, (xo_ + .006, IB + .004, zo - .012), (xi_, IT - .01, zo), .004, .002)
	c = A3 (xm - .005, IB + .012, zi + .215); box (wh, c + (-.20, 0, -.205), c + (.20, .36, .19), .05, .012, 5); turned (wh, Fr (c + Y * .36, X, Z, Y), [(.185, 0), (.1875, .004), (.188, .012), (.185, .024), (.176, .031), (.160, .034), (.142, .034), (.130, .032), (.118, .028), (.110, .020), (.104, .010), (.100, .002)], 'plate', 48); turned (dk, Fr (c + Y * .360, X, Z, Y), [(.112, .002), (.030, .0015)], 'plate', 36); hoop (M ('edge'), wallf (c + (0, .17, .190), Z), .30, .24, .02, [(0, 0), (.0006, .0024), (.0020, .0030), (.0080, .0030), (.0096, .0004)], 5); fast (M, [c + (a, b, .1902) for a in (-.132, .132) for b in (.066, .274)], Z, 'dzus', .015); print_ (M, 'waste', wallf (c + (0, .17, .190), Z), 0, .02, .0004, .12)
	slab (wh, Fr (c + (0, .56, -.200), X, Y, Z), .36, .38, 0, .024, 'plate', .16, .006, 5, 9); turned (al, Fr (c + (-.09, .398, -.170), Z, Y, X), [(.0085, 0), (.010, .0014), (.010, .1786), (.0085, .18)], 'plate', 20, (1, 1))          # (the lid up against the wall)
	H = smooth ([c + (-.215, .12, .10), c + (-.225, .30, .13), c + (-.215, .46, .16), c + (-.205, .52, .10), c + (-.200, .60, .02)], 14); tube (M ('grey'), H, [.0165 if i % 2 else .0145 for i in range (len (H))], 'plate', 14); turned (M ('yellow'), Fr (c + (-.200, .60, .02), X, Z, Y), [(.016, 0), (.020, .010), (.036, .060), (.0365, .063), (.0345, .064), (.033, .060), (.016, .012)], 'plate', 32)
	w = A3 (xo_ + .012, .62, zi + .16); box (st, w + (0, -.07, -.07), w + (.012, .07, .07), .015, .003); turned (al, Fr (w + (.012, 0, 0), Z, Y, X), [(.010, 0), (.010, .11), (.022, .1102), (.022, .1130), (.0200, .1140)], 'plate', 20); turned (M ('canvas'), Fr (w + (.014, 0, 0), Z, Y, X), [(.018, 0), (.052, 0), (.054, .003), (.054, .091), (.052, .094), (.018, .094)], 'plate', 36)
	b_ = A3 (xm - .01, .235, zo - .012); box (wo, b_ + (-.200, -.20, -.235), b_ + (.200, -.010, 0), .014, .005); box (st, b_ + (-.205, -.012, -.240), b_ + (.205, .004, 0), .02, .005); print_ (M, 'potable', wallf (b_ + (0, -.10, -.2355), -Z), w=.10)
	e = b_ + (0, .004, -.125); turned (al, Fr (e, X, Z, Y), [(.151, 0), (.151, .008), (.149, .0115), (.141, .0140), (.134, .0140), (.130, .012)], 'plate', 48); turned (dk, Fr (e, X, Z, Y), [(.132, .001), (.030, -.0), (0, 0)], 'plate', 40); [turned (al, Fr (e + (.07 * math.cos (a), .001, .07 * math.sin (a)), X, Z, Y), [(.006, 0), (0, .001)], 'plate', 10) for a in np.arange (8) * math.pi / 4]
	turned (M ('clear'), Fr (e + Y * .012, X, Z, Y), [(.134 * math.cos (a), .150 * math.sin (a)) for a in np.arange (13) * math.pi / 24][:12] + [(.012, .1495)], 'plate', 44)          # (hands go in through two cuffs: the water stays inside)
	for s_ in (1, -1): d_ = unit (A3 (s_ * .45, .42, -1)); g_ = Fr (e + (s_ * .058, .072, -.108), unit (np.cross (Y, d_)), np.cross (d_, unit (np.cross (Y, d_))), d_); turned (M ('rubber'), g_, [(.050, -.006), (.0525, .004), (.0520, .010), (.0490, .0125), (.044, .012), (.030, .006), (.018, .002)], 'plate', 32)
	turned (al, Fr (e + Y * .158, X, Z, Y), [(.020, 0), (.020, .010), (.010, .014), (.010, .030)], 'plate', 24); tube (st, smooth ([e + (0, .186, 0), e + (0, .205, .02), e + (.02, .20, .09), e + (.03, .19, .120)], 6), .009, 'plate', 14)
	box (M ('bagw'), b_ + (-.20, .05, -.035), b_ + (-.175, .20, 0), .006, .003); [loops (M, 'Body', Fr (A3 (xo_ + .010, y, zi + .67), Z, Y, X), .10, .030) for y in (.42, .50)]
	rail (M, A3 (xo_ + .010, .52, zi + .22), A3 (xo_ + .010, .52, zi + .54), X)
	for s_ in (1, -1): tube (M ('rail'), smooth ([c + (s_ * .175, .400, -.17), c + (s_ * .175, .470, -.12), c + (s_ * .165, .475, .02), c + (s_ * .150, .465, .06)], 6), .011, 'plate', 14)          # (over the thighs: they hold one down)
	tube (M ('rail'), [c + (-.17, .045, .265), c + (.17, .045, .265)], .012, 'plate', 14); [box (al, c + (e_ * .17 - .012, -.004, .250), c + (e_ * .17 + .012, .058, .280), .004, .002) for e_ in (1, -1)]
	slab (al, Fr (b_ + (0, .43, .001), X, Y, -Z), .36, .46, 0, .010, 'plate', .03, .003); slab (M ('mirror'), Fr (b_ + (0, .43, -.0085), X, Y, -Z), .335, .435, 0, .002, 'plate', .022, .001)
	p = Pad (Fr (A3 (xo_ + .022, .11, zi + .67), Z, Y, X), .14, .38, .014, sew=(.13,), depth=.004, m=8, e=3); p.make (M ('canvas'), None, 9, 13); box (M ('canvas'), (xo_ + .014, -.08, zi + .60), (xo_ + .023, .30, zi + .74), .01, .003); turned (al, Fr (A3 (xo_ + .010, .30, zi + .67), Z, Y, X), [(.012, 0), (.012, .002), (.006, .004), (.006, .030), (.012, .034), (.011, .036)], 'plate', 20)          # (a towel on its hook)
	lamphouse (M, Fr (A3 (xm, IT - .004, (zi + zo) / 2), X, Z, -Y), .26, .16, 'Day', 'Off')
	# its rear side, over the bench's end: the module's panel with the DAY/NIGHT switch, extinguisher
	f = Fr (A3 (PX, .760, zb), X, Y, -Z); slab (st, f, .44, .43, 0, .016, 'plate', .02, .0035, 3, 6); fast (M, [f (a, b, .016) for a in (-.204, .204) for b in (-.199, 0, .199)], -Z, 'dzus', .0135); q = on (f, 0, .075, .0155); slab (M ('rubber'), q, .332, .216, 0, .0046, 'plate', .010, .0006, 1, 4); hoop (dk, q, .344, .228, .014, [(0, 0), (0, .0052), (.0012, .0072), (.0045, .0078), (.0100, .0066), (.0125, .0044)], 6); screen (M, 'panel', f (0, .075, .021), -Z, .310, .194, 'Panel')
	for k, a in zip (('mode', 'lights', 'emer'), KEYS): q = on (f, a, -.120, .0155); hoop (dk, q, .128, .072, .012, [(0, 0), (0, .0030), (.0012, .0054), (.0040, .0062), (.0058, .0050), (.0062, .001)], 5); slab (M ('poly') if 0 else dk, q, .1135, .0575, 0, .0105, 'plate', .008, .0022, 3, 4); screen (M, k, f (a, -.120, .0268), -Z, .100, .049, 'Panel')
	print_ (M, 'id9', f, .182, .206 - .012, .016, .024); piece (M, 'smudge0', on (f, .02, -.15, .0161), .34, .12)
	# ---- to starboard: the galley
	xg = .372; zw = 2.395          # (aft of zw: the warmer over a drawer's height, a niche in the carcass)
	box (wo, (xg + .026, IB + .07, zw), (IX - .004, .205, ZF - .003), .006, .003); box (wo, (xg + .026, IB + .07, zb + .004), (IX - .004, -.405, zw + .006), .006, .003); box (wo, (xg + .026, .030, zb + .004), (IX - .004, .205, zw + .006), .006, .003); box (wo, (xg + .026, IB + .08, zb + .004), (IX - .004, .20, zb + .018), .003, .001); hollow (M ('milled'), (xg + .027, -.408, zb + .017), (xg + .40, .032, zw + .001), .008, '-x')
	for y in (-.30, -.16):          # (its racks of wire, a meal on the upper one)
		for x in (xg + .062, xg + .378): tube (M ('milled'), [A3 (x, y + .003, zb + .026), A3 (x, y + .003, zw - .008)], .0030, 'plate', 8)
		for z in np.linspace (zb + .045, zw - .027, 13): tube (M ('milled'), [A3 (xg + .062, y + .005, z), A3 (xg + .378, y + .005, z)], .0017, 'plate', 6)
	c = A3 (xg + .19, -.153, (zb + zw) / 2); tr = Fr (c, Z, X, Y); slab (M ('milled'), tr, .30, .22, 0, .003, 'plate', .02, .001); hoop (M ('milled'), tr, .312, .232, .024, [(0, .020), (.001, .0212), (.0035, .0205), (.0060, .006), (.0090, .002)], 6); [Pad (Fr (c + ((x0_ + x1_) / 2, .004, (z0_ + z1_) / 2), Z, X, Y), z1_ - z0_, x1_ - x0_, .026, m=4, e=2.2).make (M (k), None, 11, 11) for k, x0_, z0_, x1_, z1_ in (('foodpack', -.098, -.138, -.002, .02), ('pouch', .006, -.138, .098, -.02), ('foodpack', .006, -.012, .098, .138), ('pouch', -.098, .028, -.002, .138))]; box (st, c + (-.11, -.141, -.14), c + (.11, -.101, .14), .02, .006)
	box (dk, (xg + .060, IB + .004, zb + .01), (IX - .01, IB + .075, ZF - .006), .004, .002); box (tp, (xg, .205, zb), (IX - .004, .237, ZF - .003), .012, .004, 4); hoop (al, wallf (A3 (xg + .0004, .221, (zb + ZF - .003) / 2), -X), ZF - .003 - zb - .004, .026, .004, [(0, -.001), (0, .0012), (.0010, .0022), (.0030, .0022), (.0040, .001)], 2)
	top = Fr (A3 (.636, .237, 2.365), Z, X, Y)          # (the work top: marked by use; a raised edge at the wall keeps crumbs in)
	piece (M, 'stain', on (top, .10, -.11), .14, .14); piece (M, 'smudge1', on (top, -.05, -.16), .55, .20); strip (M, 'dust', A3 (IX - .030, .2371, zb + .02), A3 (IX - .030, .2371, ZF - .02), -X, Y, .05)
	z0, z1, z2 = zb + .012, 2.395, ZF - .012; g = lambda y, z: wallf (A3 (xg + .026, y, z), -X)
	for i, (a, b, y0, y1) in enumerate (((z1 + .004, z2, -.42, -.12), (z1 + .004, z2, -.11, .035), (z1 + .004, z2, .045, .190), (z0, z1 - .004, .045, .190))):
		q = move ('Drawer%d' % (i + 1), 'Open the drawer', 'Close the drawer', 0, (0, 0, 0), (-1, 0, 0), .32, .6); w, h = b - a - .008, y1 - y0 - .006
		f = g ((y0 + y1) / 2, (a + b) / 2); front (M, q, f, w, h, (0, h / 2 - .036), (((.135, -h / 2 + .070, .055, .030),) if i == 0 else ()), tag='inv%d' % (7 + i), tag_at=(-.135, -h / 2 + (.050 if i == 0 else .034)), wear=i + 1)
		xa, xb, ya, yb_, zc_, wd = xg + .030, xg + .355, y0 + .012, y1 - .030, (a + b) / 2, w / 2 - .018; hollow (M ('anod', q), (xa, ya, zc_ - wd), (xb, yb_, zc_ + wd), .006, '+y'); n = 5 if h > .2 else 4; [slab (M ('milled', q), Fr (A3 ((xa + xb) / 2, (ya + yb_) / 2, zc_ + e * (wd + .0002)), X, Y, Z * e), xb - xa - .01, .034, 0, .009, 'plate', .002, .001, 1, 2) for e in (1, -1)]          # (it runs in slides)
		for k in range (n):          # packs in the deep one, tins, cloths, knives and forks in the others
			z = zc_ + (k - (n - 1) / 2) * (2 * wd - .02) / n; t = (2 * wd - .02) / n * .90; o = A3 ((xa + xb) / 2, ya + .008, z)
			if i == 0: pack (M (('foodpack', 'pouch', 'foodpack')[k % 3], q), o, .29, .20, t); print_ (M, 'inv%d' % ((7, 12, 7, 12, 7)[k]), Fr (o + (-.08, .2025, 0), Z, X, Y), w=min (.055, t * .9), part=q)
			elif i == 1: [turned (M ('milled', q), Fr (o + ((j - 1) * .095, 0, 0), X, Z, Y), [(.0362, .0014), (.0350, .0034), (.0350, .0680), (.0362, .0700), (.0350, .0724), (.0325, .0700)], 'plate', 18) for j in range (3)]; [wrap (M, ('ration', 'bottle2', 'ration')[(k + j) % 3], Fr (o + ((j - 1) * .095, .036, 0), X, -Z, Y), .0352, 0, .100, q, at=math.pi, n=9) for j in range (3)]
			elif i == 2: Pad (Fr (o, X, Z, Y), .316, t, .088, sew=(), m=7, e=3).make (M (('linen', 'canvas', 'linen', 'bagw')[k], q), None, 9, 9)
			else: [slab (M ('milled', q), Fr (o + (0, .012, (j - 1.5) * .017), X, Z, Y), .20, .011, 0, .0024, 'plate', .005, .001) for j in range (4)]; [slab (M ('milled', q), Fr (o + (-.085, .012, (j - 1.5) * .017), X, Z, Y), .045, .015, 0, .0034, 'plate', .007, .0012) for j in range (4)]; box (M ('dark', q), o + (-.12, .004, t / 2 + .001), o + (.12, .040, t / 2 + .004), .001, .0005)
	f = g (-.190, (z0 + z1) / 2); q = move ('Warmer', 'Open the food warmer', 'Close the food warmer', 1, (xg + .026, -.408, 0), (0, 0, 1), 86, .8); w = z1 - z0 - .010
	slab (st, on (f, 0, .165, 0), w, .108, 0, .0165, 'plate', .010, .0025, 3, 5); fast (M, [f (a, b, .0165) for a in (-w / 2 + .012, w / 2 - .012) for b in (.124, .206)], f.z, 'torx', .0066); d = on (f, 0, -.058, 0)          # its panel with the dial; its door: a steel frame round the window, a gasket behind, a handle
	slab (M ('grey', q), d, w, .324, 0, .0150, 'plate', .012, .003, 3, 5, caps=(1, 1)); hoop (M ('milled', q), on (d, 0, .010, 0), .352, .237, .028, [(0, .0145), (0, .0165), (.0014, .0182), (.0120, .0186), (.0142, .0172), (.0150, .0145)], 7); slab (M ('glass', q), on (d, 0, .010, .0145), .325, .210, 0, .0016, 'plate', .02, .0006, 1, 6); slab (M ('milled', q), Fr (d (0, 0, 0), d.x, d.y, -d.z), w - .06, .27, 0, .0040, 'plate', .02, .001, 1, 5); hoop (M ('rubber', q), Fr (d (0, 0, 0), d.x, d.y, -d.z), w - .030, .300, .026, [(0, 0), (.001, .0040), (.005, .0062), (.009, .0040), (.010, 0)], 6)
	hoop (M ('rubber'), on (f, -.105, .172, .0165), .114, .062, .006, [(0, 0), (0, .0016), (.0008, .0024), (.0040, .0024), (.0058, .0010)], 3); screen (M, 'warmer', f (-.105, .172, .0168), -X, .100, .05, 'Panel')
	bar (M ('milled', q), d (-.15, .143, .0150), d (.15, .143, .0150), .030, .0078, -X); k = on (f, .055, .168, .0165); turned (dk, k, [(.0215, 0), (.0215, .0020), (.0200, .0030), (.0165, .0036), (.0155, .0150), (.0140, .0165), (0, .0165)], 'plate', 32); slab (M ('polyw'), on (k, 0, .008, .0163), .0024, .011, 0, .0006, 'plate', .0008, .0002, 1, 1); [turned (M ('milled'), on (f, .115 + .035 * i, .168, .0165), [(.0095, 0), (.0095, .0022), (.0080, .0030), (.0068, .0030), (.0066, .0052), (.0055, .0060), (0, .0060)], 'plate', 24) for i in range (2)]
	print_ (M, 'warmer', f, .070, .1285, .0165, .088); print_ (M, 'hot', d, .125, -.133, .0150, .056, q); label (M, 'warm', d (-.12, -.133, .0148), -X, .017, part=q); piece (M, 'smudge0', on (d, .02, .10, .0163), .26, .16, q)
	# over the work top: water, hot or cold, into a pouch pushed on the needle; without weight nothing is poured
	panel (M, wallf (A3 (IX - .012, .435, (zb + ZF) / 2), -X), ZF - zb - .012, .39, fix='torx', pitch=.21, id='id8', mat='white')
	c = A3 (IX - .022, .425, 2.565); f = wallf (c, -X); slab (st, f, .36, .33, 0, .118, 'plate', .018, .005, 4, 6); hoop (M ('edge'), f, .3604, .3304, .018, [(0, .108), (0, .1165), (.0012, .1192), (.0060, .1200), (.0072, .1180)], 6); [latch (M, 'Body', on (f, a, d_, .118), .0088) for a in (-.160, .160) for d_ in (-.145, .145)]
	q = on (f, -.055, -.045, .118); hollow (dk, f (.043, -.138, .117), f (-.153, .048, .175), .006, '-x'); slab (M ('milled'), on (q, 0, 0, 0), .184, .174, 0, .0012, 'plate', .010, .0004, 1, 4); grille (M, Fr (f (-.055, -.1315, .1475), f.x, -f.z, Y), .176, .050, kind='mesh', frame='milled', d=.0030)          # (a drip tray in its foot)
	n = f (-.055, .042, .148); nz = Fr (n, X, Z, -Y); turned (M ('milled'), nz, [(.022, 0), (.022, .008), (.020, .0105), (.0135, .0125), (.0135, .024), (.0120, .0265), (.0085, .0285), (.0050, .032), (.0040, .036), (.0036, .060), (.0026, .062)], 'plate', 28); turned (M ('rubber'), nz, [(.0136, .0140), (.0148, .0148), (.0148, .0220), (.0136, .0228)], 'plate', 26, (0, 0))
	for k, y, t in (('red', .050, 'hot'), ('blue', -.005, 'cold')):
		g_ = on (f, .110, y, .118); hoop (dk, g_, .060, .044, .008, [(0, 0), (0, .0030), (.0010, .0048), (.0034, .0052), (.0052, .0038), (.0056, .001)], 4); slab (M (k), g_, .0475, .0315, 0, .0078, 'plate', .006, .0022, 3, 4)
	k = on (f, .110, -.075, .118); turned (dk, k, [(.0270, 0), (.0270, .0022), (.0255, .0034), (.0190, .0042), (.0180, .0060), (.0165, .0205), (.0150, .0220), (0, .0220)], 'plate', 32); [slab (dk, Fr (k (.0172 * math.cos (a), .0172 * math.sin (a), .012), Z * 0 + k.z, -k.x * math.sin (a) + k.y * math.cos (a), k.x * math.cos (a) + k.y * math.sin (a)), .013, .0024, 0, .0011, 'plate', .0008, .0004, 1, 1) for a in np.arange (12) * math.pi / 6]; slab (M ('polyw'), on (k, 0, .009, .0219), .0022, .011, 0, .0005, 'plate', .0008, .0001, 1, 1)
	hoop (M ('rubber'), on (f, .105, .110, .118), .090, .050, .006, [(0, 0), (0, .0020), (.0008, .0028), (.0040, .0028), (.0055, .0012)], 3); screen (M, 'warmer', f (.105, .110, .1192), -X, .078, .039, 'Panel'); label (M, 'water', f (-.055, .125, .1182), -X, .022, out=.0006); print_ (M, 'potable', f, -.055, .096, .118, .070); print_ (M, 'tap', f, .110, -.114, .118, .062); piece (M, 'smudge1', on (f, .10, .02, .1182), .13, .20); piece (M, 'stain', on (q, .02, .02, .0014), .12, .10)
	tube (st, smooth ([f (.180, -.120, .05), f (.215, -.122, .05), f (.235, -.100, .045), f (.236, .02, .035), f (.236, .17, .030)], 6), .010, 'plate', 14); turned (M ('milled'), Fr (f (.178, -.120, .05), f.y, f.z, f.x), [(.0165, 0), (.0165, .010), (.0125, .0115), (.0125, .018), (.0100, .020)], 'plate', 6, (0, 0)); [slab (al, on (f, .236, y, 0), .040, .014, 0, .046, 'plate', .003, .001) for y in (-.05, .10)]
	WATER[:] = [tuple (n - Y * .062)]; tube (M ('water', 'Stream'), [n - Y * .061, n - Y * .172], .0035, 'plate', 12); turned (M ('water', 'Blob'), Fr (n - Y * .084, X, Z, Y), [(.024 * math.sin (k * math.pi / 14) + 1e-5, -.024 * math.cos (k * math.pi / 14)) for k in range (15)], 'plate', 28)
	t_ = wallf (A3 (.655, .445, ZF - .001), -Z); panel (M, t_, .450, .385, fix='torx', pitch=.18, id='id9', mat='white', seed=3)          # the wall at its end, a towel under a strap
	t_ = on (t_, -.040, -.010, .0100); [slab (M ('linen'), on (t_, a, b, 0), w_, h_, z_, z_ + .0075, 'plate', .010, .0034, 2, 4) for a, b, w_, h_, z_ in ((0, 0, .200, .230, 0), (.004, -.006, .186, .216, .0060))]; [strip (M, 'zigzag', t_ (-.080, v, .0136), t_ (.088, v, .0136), t_.y, t_.z, .006) for v in (-.098, .086)]
	ribbon (M ('webbing'), smooth ([t_ (-.128, .030, .0005), t_ (-.112, .030, .0010), t_ (-.094, .030, .0130), t_ (0, .030, .0160), t_ (.098, .030, .0130), t_ (.112, .030, .0010), t_ (.128, .030, .0005)], 3), t_.y, .025, .0014); [slab (M ('anod'), on (t_, a, .030, 0), .013, .032, 0, .0030, 'plate', .002, .0008, 1, 2) for a in (-.128, .128)]; fast (M, [t_ (a, .030, .0030) for a in (-.128, .128)], t_.z, 'torx', .0070, up=t_.y)
	# pouches ready in a holder, hook-and-loop strips and cords over the work top, a waste flap at its end
	h = A3 (.800, .238, 2.115); box (al, h + (-.075, 0, -.155), h + (.080, .010, .155), .006, .002); box (al, h + (-.080, 0, -.155), h + (-.075, .055, .155), .004, .0015); [box (al, h + (-.075, .008, z - .0012), h + (.080, .046, z + .0012), .004, .0008, 1) for z in (-.1535, -.0512, .0512, .1535)]; box (al, h + (.004, .008, -.1535), h + (.0064, .046, .1535), .004, .0008, 1); n_, u_ = unit (A3 (-1, .26, 0)), unit (A3 (.26, 1, 0)); w_ = wallf (h, n_, u_); [drinkpouch (M, 'Body', h + (x_, .080, (i - 1) * .1023), w_.x, w_.y, w_.z, .092, .138, 'blue', k) for x_, r_ in ((-.030, ('coffee', 'juice', 'tea')), (.048, ('lemon', 'coffee', 'lemon'))) for i, k in enumerate (r_)]; tube (M ('webbing'), [h + (-.0825, .044, -.150), h + (-.0825, .044, .150)], .003, 'plate', 8); print_ (M, 'inv11', wallf (h + (-.080, .026, .0), -X), w=.056)
	loops (M, 'Body', on (top, -.115, -.130), .46, .028); loops (M, 'Body', on (top, -.115, .0), .46, .028)
	for z in (2.06, 2.44):
		tube (M ('webbing'), [A3 (x, .2400, z) for x in np.linspace (.398, .698, 4)], .0024, 'plate', 8)
		for x in (.398, .698): turned (dk, Fr (A3 (x, .237, z), X, Z, Y), [(.0085, 0), (.0085, .0016), (.0060, .0024), (.0045, .0052), (.0062, .0062), (.0062, .0075), (.0040, .0085)], 'plate', 18)
	w = Fr (A3 (.560, .237, 2.680), X, Z, Y); hoop (M ('milled'), w, .250, .150, .020, [(0, 0), (.0004, .0026), (.0020, .0036), (.0180, .0036), (.0200, .0026), (.0204, .0004)], 6); hoop (M ('rubber'), w, .212, .112, .012, [(0, .0004), (.001, .0024), (.004, .0028), (.007, .0008)], 5); slab (M ('milled'), w, .199, .099, 0, .0034, 'plate', .009, .0010, 2, 5); bar (al, w (-.05, -.020, .0034), w (.05, -.020, .0034), .018, .005, Y); print_ (M, 'waste', Fr (A3 (.560, .237, 2.680), -Z if 0 else X, Z, Y), 0, .022, .0034, .070); fast (M, [w (a, b, .0036) for a in (-.115, .115) for b in (-.065, .065)], Y, 'torx', .0070, up=Z)
	# the lockers over it
	x0 = .575; hollow (wo, (x0 + .016, .655, zb + .004), (IX - .004, IT - IC - .012, ZF - .003), .012, '-x'); box (wo, (x0 + .018, .66, 2.357), (IX - .01, .99, 2.373), .003, .001); box (wo, (x0 + .05, .822, zb + .01), (IX - .01, .832, ZF - .01), .003, .001); box (al, (x0 + .010, .640, zb + .002), (IX - .006, .656, ZF - .003), .005, .003); e = Fr (A3 (.72, .640, 2.37), Z, X, -Y); hoop (al, e, .625, .070, .008, [(0, -.001), (0, .0030), (.0010, .0042), (.0060, .0042), (.0085, .0004)], 4); lamp (M, A3 (.72, .640, 2.37), -Y, .60, .05, 'Day', up=X); lamp (M, A3 (.72, .640, 2.37), -Y, .60, .05, 'Off', up=X, mat='glass', out=.0006)
	for i, (a, b_) in enumerate (((zb + .010, 2.362), (2.368, ZF - .010))):
		q = move ('Over%d' % (i + 1), 'Open the locker', 'Close the locker', 1, (x0 + .014, 0, a + .004), (0, 1, 0), -96, .8)
		f = wallf (A3 (x0 + .016, .827, (a + b_) / 2), -X); front (M, q, f, b_ - a, .325, (-.08, -.120), ((.02, .035, .055, .030),), [(e * ((b_ - a) / 2 - .036), y_) for e in (1, -1) for y_ in (.126, -.126)], tag='inv%d' % (12 - i), tag_at=(.105, -.120), wear=i + 2); slab (M ('grey', q), Fr (f (0, 0, .0004), f.x, f.y, -f.z), b_ - a - .04, .285, 0, .0020, 'plate', .012, .0008, 1, 4)
		for y in (-.10, .10): turned (M ('milled', q), Fr (f ((b_ - a) / 2 - .001, y - .025, .008), f.z, f.x, Y), [(.0036, 0), (.0044, .0008), (.0044, .0492), (.0036, .050)], 'plate', 14, (1, 1))
		label (M, ('galley', 'food')[i], f (((-2.19, -2.58)[i] + (a + b_) / 2), .128, .0106), -X, .030, part=q, out=.0006)
		for y in (.668, .833):          # food in packs, plates and bowls
			for k in range (4):
				o = A3 (.735, y, a + (b_ - a) * (k + .5) / 4 + .003)
				if i or y > .8: pack (M (('foodpack', 'pouch', 'foodpack', 'bagw', 'pouch')[(k + 2 * i + (y > .8)) % 5]), o, .23, .115, (b_ - a) / 4 * .90); print_ (M, 'inv%d' % (12 if i else 7), wallf (o + (-.1165, .055, 0), -X), w=.056)
				else: [drinkpouch (M, 'Body', o + (-.055, .012 + .052 * j, 0), Z, X, Y, .085, .125, ('blue', 'orange', 'red', 'olive')[(k + j) % 4]) for j in range (2)]
		for y in (.70, .865): tube (M ('webbing'), [A3 (x0 + .040, y, a + .012), A3 (x0 + .040, y, b_ - .012)], .0032, 'plate', 8)          # (elastic cords hold it all in)
	# an extinguisher by the way in, night lights along the floor
	c = A3 (xw + .058, -.215, zb + .068); x_ = wallf (c, X); extinguisher (M, Fr (c, A3 (0, 0, 1), X, Y)); q = wallf (A3 (xw, -.215, zb + .068), X); slab (st, q, .118, .33, 0, .006, 'plate', .010, .0018, 2, 5); fast (M, [q (a, b, .006) for a in (-.048, .048) for b in (-.150, .150)], X, 'torx', .0076)
	for y in (-.095, .045):          # its bracket's bands
		ring_ = [q (.0485 * math.sin (t), y, .058 - .0485 * math.cos (t)) for t in np.linspace (0, 2 * math.pi, 29)]; ribbon (M ('milled'), ring_, Y, .016, .0014); slab (al, q (0, 0, 0) is not None and on (q, .0485, y, .052), .010, .022, 0, .018, 'plate', .002, .001, 1, 2); slab (al, on (q, 0, y, .005), .044, .022, 0, .006, 'plate', .002, .001, 1, 2)
	for s in (1, -1): lamp (M, A3 (s * .4695, IB + .035, .95), (-s, 0, 0), 1.7, .012, 'Night', up=Y, mat='night', out=0)

# ---------------------------------------------------------------- the others

def cradle (M, x, z0, z1, b=-.55, t=-.50):
	for s in (1, -1): box (M ('alu'), (s * (x - .045), b, z0), (s * (x + .045), t, z1), .006, .004)
WY = -.20, .533          # the satellite's wings: heights of the hinges below (drive, panels 1-2) and above (yoke, panels 2-3)
WING_X = .528, .560          # the yoke; the first panel's back
def radiator (M, f, x, y, nx, ny):
	"""second surface mirrors, tile by tile on a white panel: no two lie quite alike, so each mirrors another piece of the sky"""
	p, r = .0665, np.random.default_rng (nx * 10 + ny); w, h = nx * p + .030, ny * p + .030; c = Fr (f (x, y, 0), f.x, f.y, f.z); slab (M ('white'), c, w, h, -.004, .010, 'plate', .012, .0024, 2, 4); fast (M, [c (a, b, .010) for a, b in frame_line (w, h, .0075, .145)], f.z, 'torx', .0085)
	for i in range (nx * ny): u, v = ((i % nx) - (nx - 1) / 2) * p, ((i // nx) - (ny - 1) / 2) * p; a, b = r.normal (0, .012, 2); grid (M ('osr%d' % r.integers (0, 3)), [[c (u + j * .0322, v + k * .0322, .0114 + max (-.0009, min (.0009, (a * j + b * k) * .0322))) for j in (-1, 1)] for k in (-1, 1)], 'plate', f.z)
def instruments (M, f):
	"""what looks out ahead: a telescope in its hood, a flat antenna, mirrors for ranging lasers, a wide camera, the plugs for its tests on the ground"""
	an, dk, wh, z = M ('anod'), M ('anodark'), M ('white'), f.z; t = on (f, .190, .160, .0); quilt (M, 'foil', on (t, 0, 0, -.003), .290, .290, .0135, tape=True, buttons=.24, m=12, n=(11, 11))
	turned (wh, t, [(.122, .004), (.122, .060), (.1205, .062), (.1135, .062), (.1120, .0605)], 'plate', 72, (0, 0)); turned (an, t, [(.131, .004), (.131, .0125), (.1295, .0140), (.1220, .0140)], 'plate', 72, (0, 0)); fast (M, [t (.1265 * math.cos (a), .1265 * math.sin (a), .0140) for a in np.arange (16) * math.pi / 8 + .1], z, 'torx', .0075)
	turned (M ('void'), t, [(.1120, .0605), (.1120, .0500), (.1000, .0485), (.1110, .0470), (.1100, .0350), (.0960, .0335), (.1080, .0320), (.1060, .0180), (.0900, .0165), (.0900, .0140)], 'plate', 56, (0, 0)); turned (dk, t, [(.0905, .0165), (.0900, .0195), (.0850, .0200), (.0840, .0130)], 'plate', 56, (0, 0)); turned (M ('lens'), t, [(.0845, .0135), (.0700, .0165), (.0450, .0200), (.0200, .0216), (.0, .0220)], 'plate', 48, (0, 1))
	c = on (f, -.265, -.280, 0); slab (wh, c, .172, .172, 0, .0110, 'plate', .008, .0016, 2, 4); fast (M, [c (a, b, .0110) for a in (-.078, .078) for b in (-.078, .078)], z, 'torx', .0085)
	for a in (-.036, .036):
		for b in (-.036, .036): slab (M ('gold'), on (c, a, b), .056, .056, .010, .0118, 'plate', .002, .0004, 1, 2); turned (M ('milled'), on (c, a + .014, b), [(.0032, .0116), (.0030, .0132), (0, .0136)], 'plate', 12)
	c = on (f, -.075, -.285, 0); slab (an, c, .132, .132, 0, .0120, 'plate', .010, .0020, 2, 4); fast (M, [c (a, b, .0120) for a in (-.058, .058) for b in (-.058, .058)], z, 'torx', .0085)
	for a in (-.037, 0, .037):
		for b in (-.037, 0, .037): q = on (c, a, b, 0, a * 20 + b * 9); turned (dk, q, [(.0165, .0116), (.0165, .0134), (.0150, .0140), (.0140, .0126)], 'plate', 24, (0, 0)); [solid (M ('osr%d' % k), [[q (.0143 * math.cos (g), .0143 * math.sin (g), .0128) for g in (k * 2.0944, k * 2.0944 + 1.0472, k * 2.0944 + 2.0944)], [q (0, 0, .0085)] * 3], 'plate', (0, 0)) for k in range (3)]
	c = on (f, .075, -.285, 0); slab (dk, c, .088, .088, 0, .0140, 'plate', .010, .0022, 2, 4); fast (M, [c (a, b, .0140) for a in (-.036, .036) for b in (-.036, .036)], z, 'torx', .0085); turned (wh, c, [(.034, .013), (.034, .040), (.033, .0415), (.030, .0415), (.0285, .0400)], 'plate', 40, (0, 0)); turned (M ('void'), c, [(.0285, .0400), (.0220, .0230), (.0200, .0225)], 'plate', 36, (0, 0)); turned (M ('lens'), c, [(.0205, .0220), (.0150, .0255), (.0080, .0275), (0, .0282)], 'plate', 30, (0, 1))
	c = on (f, .235, -.285, 0); slab (an, c, .150, .092, 0, .0060, 'plate', .008, .0014, 1, 4); fast (M, [c (a, b, .0060) for a in (-.068, .068) for b in (-.039, .039)], z, 'torx', .0075); [plug (M, on (c, a, .006, .0055), .0135, k) for a, k in ((-.043, 'red'), (0, 'blue'), (.043, None))]
def satellite (M):
	fo, al, dk, wh, mi, an = M ('foil'), M ('alu'), M ('dark'), M ('white'), M ('milled'), M ('anod'); u = lambda v: FRONT - v; za, zb = u (.45), u (1.55); zc = (za + zb) / 2; x, y0, y1 = .485, -.285, .605; yc, hy = (y0 + y1) / 2, y1 - y0
	box (M ('rubber'), (-x + .014, y0 + .014, zb + .029), (x - .014, y1 - .014, za - .029), .02, .01, 2)
	for s in (1, -1):          # its blankets: foil in fields, sewn, taped along the seams, vented
		for z in (zc - .265, zc + .265): f = Fr (A3 (s * (x - .013), yc, z), Z * s, Y, X * s); quilt (M, 'foil', f, .505, hy - .05, .0135, nv=3, m=10, n=(15, 13), buttons=.24)
		for z in (zc - .265, zc + .265):
			for xx in (-.225, .225): f = Fr (A3 (xx, y1 - .013 if s > 0 else y0 + .013, z), X, Z * s, Y * s); quilt (M, 'foil', f, .435, .505, .0135, nv=2, m=10, buttons=.24)
	for sx in (1, -1):          # its frame: angles with rows of fasteners
		for y in (y0, y1): box (al, (sx * .5, y - .015, zb), (sx * .47, y + .015, za), .005, .0025, 2)
		for z in (za - .015, zb + .015): box (al, (sx * .5, y0 - .015, z - .015), (sx * .47, y1 + .015, z + .015), .005, .0025, 2)
		fast (M, [A3 (sx * .5, y, z) for y in (y0, y1) for z in np.arange (zb + .06, za - .05, .0815)], X * sx, 'torx', .0095); fast (M, [A3 (sx * .5, y, z) for z in (za - .015, zb + .015) for y in np.arange (y0 + .05, y1 - .04, .079)], X * sx, 'torx', .0095)
	for y in (y0, y1):
		for z in (za - .015, zb + .015): box (al, (-.48, y - .015, z - .015), (.48, y + .015, z + .015), .005, .0025, 2)
	fast (M, [A3 (a, y1 + .015, z) for a in np.arange (-.44, .45, .088) for z in (za - .015, zb + .015)], Y, 'torx', .0095, up=Z)
	for z, s in ((za, 1), (zb, -1)):          # ends: radiators of mirrored tiles, star trackers, thrusters
		f = Fr (A3 (0, .16, z - s * .016), X, Y, Z * s); [quilt (M, 'mli', Fr (f (i * .3105, j * .2130, -.012), X, Y, Z * s), .3075, .4230, .0125, nv=2, tape=False, buttons=.155, m=10, n=(9, 11)) for i in (-1, 0, 1) for j in (-1, 1)]          # silver blankets in six fields, their joints taped
		[strip (M, 'tapekapton', f (i * .15525, -.424, .0004), f (i * .15525, .424, .0004), X, Z * s, .026) for i in (-1, 1)]; strip (M, 'tapekapton', f (-.464, 0, .0002), f (.464, 0, .0002), Y, Z * s, .026)
		if s > 0: radiator (M, f, -.185, .090, 6, 7); instruments (M, f)
		else: radiator (M, f, 0, 0, 8, 7)
		for sx in (1, -1):
			for sy, yy in ((1, y1 - .06), (-1, y0 + .06)):          # two thrusters to a corner: a heat shield, the valve, a drawn nozzle
				h = Fr (A3 (sx * .405, yy, z - s * .012), X, Y, Z * s); slab (al, h, .098, .082, 0, .004, 'plate', .008, .0012, 1, 4); fast (M, [h (a, b, .004) for a in (-.042, .042) for b in (-.034, .034)], Z * s, 'torx', .0085); slab (mi, h, .066, .046, .003, .020, 'plate', .008, .003, 2, 4)
				for a in (-.017, .017): turned (M ('nozzle'), on (h, a, 0, .0195), [(.0085, 0), (.0085, .0050), (.0044, .0095), (.0062, .0180), (.0092, .0275), (.0120, .0420), (.0113, .0420), (.0080, .0260), (.0040, .0130), (0, .0120)], 'plate', 20, (0, 0)); turned (dk, on (h, a, 0, .0195), [(.0098, .0004), (.0108, .0010), (.0108, .0040), (.0098, .0046)], 'plate', 18, (0, 0))
				tube (mi, smooth ([h (0, .020, .012), h (0, sy * -.055, .012), h (-sx * .030, sy * -.095, .006)], 6), .0032, 'plate', 8)
	# the wings, folded (WING below): a drive in the body's side, a yoke that stands up along it, three panels to and fro
	for sx in (1, -1):
		n = 'RL'[sx < 0]; y0_, y1_ = WY; xy, p0 = WING_X[0], 'Drive' + n; h = Fr (A3 (sx * .484, y0_, zc), Z, Y, X * sx); turned (al, h, [(.085, 0), (.085, .0085), (.083, .0100), (.072, .0110), (.070, .014), (.0, .014)], 'plate', 56); fast (M, [h (.0775 * math.cos (a), .0775 * math.sin (a), .0108) for a in np.arange (10) * math.pi / 5], X * sx, 'torx', .0085)
		turned (M ('anodark', p0), Fr (A3 (sx * .498, y0_, zc), Z, Y, X * sx), [(.052, 0), (.052, .0115), (.0500, .0140), (.034, .0150), (.030, .018), (0, .018)], 'plate', 48); [box (M ('milled', p0), (sx * .508, y0_ - .020, zc + e * .062 - .006), (sx * .546, y0_ + .020, zc + e * .062 + .006), .005, .002) for e in (1, -1)]
		tube (M ('milled', p0), [A3 (sx * xy, y0_, zc - .075), A3 (sx * xy, y0_, zc + .075)], .011, 'plate', 20); [turned (M ('milled', p0), Fr (A3 (sx * xy, y0_, zc + e * .075), X, Y, Z * e), [(.0150, -.004), (.0150, .003), (.0125, .0045), (0, .0045)], 'plate', 6, (0, 0)) for e in (1, -1)]
		q = 'Yoke' + n; a = M ('alu', q); f = lambda y, z: A3 (sx * xy, y, zc + z)          # an A of tubes with two cross bars, sleeves where they meet
		for e in (1, -1): tube (a, smooth ([f (y0_ + .004, e * .045), f (y0_ + .10, e * .070), f (y1_ - .10, e * .40), f (y1_, e * .50)], 6), .0105, 'plate', 16)
		tube (a, [f (y1_, -.56), f (y1_, .56)], .0105, 'plate', 16); tube (a, [f (.20, -.235), f (.20, .235)], .007, 'plate', 12); tube (a, [f (y0_ + .01, -.046), f (y0_ + .01, .046)], .013, 'plate', 16); [tube (M ('anodark', q), [f (y1_, z - .022), f (y1_, z + .022)], .0128, 'plate', 16) for z in (-.50, 0, .50)]
		B = [f (y0_ + .02, .02), f (.0, .06), f (.20, .02), f (.38, .10), f (y1_, .06)]; [tube (M ('rubber' if j else 'copper', q), smooth ([p + Z * .0045 * j for p in B], 6), .0021, 'plate', 7) for j in (-1, 0, 1)]          # (its cables)
		for i in range (3):
			q = 'Wing%s%d' % (n, i); back = WING_X[1] + i * .034 + (.016 if i % 2 else 0); o = X * sx * (-1 if i % 2 else 1); g = Fr (A3 (sx * back, .16, zc), Z, Y, o)          # the middle one faces in: out, all three face up
			slab (M ('blanket', q), g, 1.354, .734, 0, .0132, 'plate', .008, .0010, 1, 2, low=True, caps=(1, 1)); hoop (M ('edge', q), g, 1.36, .74, .010, [(.0040, -.0004), (0, .0004), (0, .0136), (.0008, .0144), (.0060, .0144), (.0066, .0130)], 3)          # a honeycomb core, its edge closed; ten cells by five on strings, busbars at the ends
			slab (M ('solar', q), Fr (g (0, 0, .0129), g.x, g.y, g.z), 1.335, .717, 0, .0016, 'plate', .002, .0003, 1, 1); [slab (M ('edge', q), Fr (g (e * .656, 0, .0142), g.x, g.y, g.z), .010, .66, 0, .0008, 'plate', .001, .0002, 1, 1) for e in (1, -1)]
			fast (M, [g (a, b, .0146) for a in (-.50, 0, .50) for b in (-.352, .352)], g.z, 'insert', .014, part=q, up=Y); b_ = Fr (g (0, 0, 0), -g.x, g.y, -g.z); strip (M, 'tapekapton', b_ (-.60, .20, .0004), b_ (.60, .20, .0004), Y, b_.z, .036, q); [tube (M ('copper', q), [b_ (-.56, .20 + v, .0014), b_ (.56, .20 + v, .0014)], .0016, 'plate', 5) for v in (-.008, .008)]          # (its wires, on its back)
			for e in ((1, -1) if i < 2 else (1,)):
				for z in (-.50, .50): c = g (z, e * .370, .0062); box (M ('milled', q), g (z - .032, e * .370 - .012, -.004), g (z + .032, e * .370 + .012, .0165), .004, .0016, 2)
		for z in (-.58, .58): turned (al, Fr (A3 (sx * .484, .16, zc + z * .80), Z, Y, X * sx), [(.030, 0), (.030, .006), (.028, .008), (.016, .010), (.016, .062), (.013, .066), (.0, .066)], 'plate', 28)          # what it lies against
	# on top: the dish on its yoke, a camera, an omni antenna, star trackers
	c = A3 (0, .705, zc); tube (al, [A3 (0, .60, zc), A3 (0, .69, zc)], .035, 'plate', 28); turned (an, Fr (A3 (0, .604, zc), X, Z, Y), [(.075, 0), (.075, .008), (.073, .010), (.040, .012), (.036, .020)], 'plate', 40, (0, 0)); fast (M, [A3 (.060 * math.cos (a), .6152, zc + .060 * math.sin (a)) for a in np.arange (8) * math.pi / 4], Y, 'hexa', .012, up=Z)
	R = .335; dish = lambda r: .115 * (r / R) ** 2; pr = [(r, dish (r)) for r in np.linspace (.03, R, 16)]; turned (wh, Fr (c, X, Z, Y), pr + [(R + .003, .1185), (R + .006, .1175), (R + .006, .1125), (R + .003, .108)] + [(r, dish (r) - .010) for r in np.linspace (R, .03, 10)], 'plate', 72, (1, 1))
	for a in np.arange (12) * math.pi / 6: d = A3 (math.cos (a), 0, math.sin (a)); t = A3 (-math.sin (a), 0, math.cos (a)); solid (an, [[c + d * r + t * s * .0022 + Y * (dish (r) - .010 - h) for s, h in ((-1, -.001), (1, -.001), (1, .014 * (1.1 - r / R)), (-1, .014 * (1.1 - r / R)))] for r in (.045, .12, .20, .27, .325)], 'plate')          # (ribs on its back)
	for a in (math.pi / 6, 5 * math.pi / 6, 3 * math.pi / 2): tube (M ('anodark'), [c + (R * .82 * math.cos (a), .078, R * .82 * math.sin (a)), c + (.022 * math.cos (a), .232, .022 * math.sin (a))], .0045, 'plate', 10); q = Fr (c + (R * .82 * math.cos (a), dish (R * .82), R * .82 * math.sin (a)), X, Z, Y); turned (mi, q, [(.012, 0), (.012, .003), (.0065, .006), (.0065, .014)], 'plate', 16)
	turned (dk, Fr (c + Y * .220, X, Z, Y), [(.034, 0), (.036, .002), (.036, .018), (.034, .020), (.024, .024), (.020, .036), (.006, .038)], 'plate', 32); turned (mi, Fr (c + Y * .004, X, Z, Y), [(.028, 0), (.028, .045), (.030, .050), (.040, .085), (.0385, .0855), (.036, .083), (.024, .045)], 'plate', 32, (1, 0))
	h = Fr (A3 (.36, .605, u (.66)), X, Z, Y); slab (an, h, .16, .16, 0, .045, 'plate', .012, .004, 2, 5); fast (M, [h (a, b, .045) for a, b in frame_line (.16, .16, .013, .14)], Y, 'torx', .0095, up=Z); turned (M ('anodark'), on (h, 0, 0, .044), [(.062, 0), (.062, .010), (.055, .012), (.055, .130), (.0565, .1315), (.0565, .1345), (.053, .1360), (.050, .134), (.049, .100), (.0470, .100), (.0470, .080), (.0430, .080), (.0430, .062)], 'plate', 48, (0, 0)); turned (M ('glass'), on (h, 0, 0, .104), [(.047, 0), (.030, .005), (.0, .008)], 'plate', 32, (0, 0))
	tube (al, [A3 (-.38, .60, u (1.36)), A3 (-.38, .93, u (1.36))], .007, 'plate', 12); turned (wh, Fr (A3 (-.38, .93, u (1.36)), X, Z, Y), [(.012, 0), (.016, .004), (.016, .035), (.012, .043), (.006, .045)], 'plate', 24); turned (an, Fr (A3 (-.38, .604, u (1.36)), X, Z, Y), [(.030, 0), (.030, .006), (.012, .010), (.0095, .024)], 'plate', 24)
	for i, xx in enumerate ((-.36, -.20)):          # two star trackers, their baffles tilted out
		d = unit (A3 (-.42 + .30 * i, 1, .28)); k = Fr (A3 (xx, .612, u (.62)), unit (np.cross (d, Z)), unit (np.cross (d, np.cross (d, Z))), d); slab (an, Fr (A3 (xx, .604, u (.62)), X, Z, Y), .090, .090, 0, .024, 'plate', .010, .003, 2, 4); turned (dk, k, [(.026, .008), (.026, .048), (.030, .052), (.0430, .125), (.0440, .1255), (.0445, .1235), (.0420, .1235), (.0290, .056), (.0220, .052), (0, .052)], 'plate', 36, (0, 0)); [turned (dk, k, [(.0315 + .0036 * j, .068 + .0195 * j), (.0265 + .0036 * j, .069 + .0195 * j)], 'plate', 32, (0, 0)) for j in range (3)]
	cable (M, 'rubber', [A3 (.29, .620, u (.72)), A3 (.20, .622, u (.80)), A3 (.10, .620, u (.95)), A3 (.06, .620, zc)], .0045, .07); cable (M, 'rubber', [A3 (-.36, .620, u (.68)), A3 (-.33, .620, u (.85)), A3 (-.15, .622, u (.97)), A3 (-.05, .620, zc)], .0045, .07); cable (M, 'copper', [A3 (-.38, .620, u (1.34)), A3 (-.30, .620, u (1.22)), A3 (-.12, .620, u (1.08)), A3 (-.04, .620, zc)], .0030, .07)
	o = Fr (A3 (.16, .6215, u (1.38)), -X, Z, Y); slab (mi, Fr (A3 (.16, .6165, u (1.38)), -X, Z, Y), .146, .104, 0, .0050, 'plate', .005, .0008, 1, 3); print_ (M, 'sat', Fr (o (0, 0, 0), np.cross (Y, Z), Z, Y))
	# below: the ring it stands on with the band that lets it go, the cradle that stays with it
	r_ = Fr (A3 (0, y0 - .010, zc), X, Z, -Y); turned (al, r_, [(.33, .0), (.36, 0), (.36, .046), (.364, .050), (.364, .056), (.360, .060), (.360, .090), (.375, .10), (.375, .122), (.372, .125), (.33, .125), (.33, .0)], 'plate', 80, (0, 0)); turned (mi, r_, [(.3645, .0445), (.3705, .0455), (.3705, .0605), (.3645, .0615)], 'plate', 80, (0, 0))
	for a in np.arange (20) * math.pi / 10: d = r_.x * math.cos (a) + r_.y * math.sin (a); slab (an, Fr (r_ (0, 0, .053) + d * .3700, np.cross (r_.z, d), r_.z, d), .052, .030, 0, .0065, 'plate', .003, .0014, 1, 2)
	for a in (.31, .31 + math.pi): d = r_.x * math.cos (a) + r_.y * math.sin (a); q = Fr (r_ (0, 0, .053) + d * .377, np.cross (r_.z, d), r_.z, d); slab (M ('milled'), q, .110, .034, 0, .024, 'plate', .005, .003, 2, 3); tube (dk, [q (-.075, 0, .012), q (.075, 0, .012)], .0070, 'plate', 14)
	print_ (M, 'sep', wallf (r_ (0, 0, .075) + Z * .3605, Z), w=.070, out=.0012); turned (dk, r_, [(.10, 0), (.045, .03), (.040, .045), (.052, .068), (.070, .092), (.085, .118), (.090, .118), (.074, .090), (.048, .045)], 'plate', 48, (0, 0)); [turned (mi, r_, [(p - .001, z - .002), (p + .003, z), (p - .001, z + .002)], 'plate', 48, (0, 0)) for p, z in ((.056, .068), (.0745, .092))]
	for z in (u (.52), u (1.48)):
		box (al, (-.665, -.55, z - .04), (.665, -.505, z + .04), .008, .004); fast (M, [A3 (a, -.505, z + b) for a in (-.63, -.59, .59, .63) for b in (-.024, .024)], Y, 'hexa', .015, up=Z)
		for s in (1, -1): tube (al, [A3 (s * .62, -.51, z), A3 (s * .46, y0 - .01, z)], .018, 'plate', 18); tube (al, [A3 (s * .12, -.51, z), A3 (s * .46, y0 - .01, z)], .013, 'plate', 14); [box (mi, (s * a - .026, -.508, z - .024), (s * a + .026, -.478, z + .024), .005, .003, 2) for a in (.615, .125)]; box (mi, (s * .46 - .030, y0 - .034, z - .026), (s * .46 + .030, y0 - .012, z + .026), .005, .003, 2)
	label (M, 'arrow', (.405, .16, za - .0145), Z, .10); label (M, 'arrow', (.40, .16, zb + .0145), -Z, .12)
def crate (M, id):
	big = id == 'crate_medium'; u0, u1, hw, b, t = (.05, 1.95, .85, -.55, .65) if big else (.06, .94, .62, -.55, .40); z0, z1 = FRONT - u0, FRONT - u1; ca, al, dk, mi, an = M ('case'), M ('alu'), M ('dark'), M ('milled'), M ('anod'); e = .020; lid = t - (.21 if big else .18); y_, zm = (b + .06 + lid) / 2, (z0 + z1) / 2
	box (ca, (-hw + e, b + .06, z1 + e), (hw - e, lid - .006, z0 - e), .03, .012, 5); box (M ('rubber'), (-hw + e + .006, lid - .02, z1 + e + .006), (hw - e - .006, lid + .02, z0 - e - .006), .025, .004); box (ca, (-hw + e, lid + .006, z1 + e), (hw - e, t - .012, z0 - e), .03, .014, 5)
	for x in (hw - .022, -hw + .022):          # corner posts and castings
		for z in (z0 - .022, z1 + .022):
			box (an, (x - .022, b + .05, z - .022), (x + .022, lid - .004, z + .022), .010, .005, 3); sx, sz = np.sign (x), np.sign (z - zm)
			for ya, yb in ((b, b + .085), (lid + .004, lid + .05), (t - .075, t)): box (al, (x - .022 - .03 * (x > 0), ya, z - .022 - .03 * (z > zm)), (x + .022 + .03 * (x < 0), yb, z + .022 + .03 * (z < zm)), .014, .007, 3); fast (M, [A3 (sx * hw, (ya + yb) / 2, z - sz * a) for a in (-.004, .030)], X * sx, 'rivet', .010); fast (M, [A3 (x - sx * a, (ya + yb) / 2, z + sz * .022) for a in (-.004, .030)], Z * sz, 'rivet', .010)
	for y in (b + .075, lid - .022, lid + .026):          # rails round it, riveted
		for z, s in ((z0 - .012, 1), (z1 + .012, -1)): box (an, (-hw + .03, y - .017, z - .012), (hw - .03, y + .017, z + .012), .005, .0025, 2); fast (M, [A3 (a, y, z + s * .012) for a in np.arange (-hw + .085, hw - .07, .098)], Z * s, 'rivet', .0085)
		for s in (1, -1): box (an, (s * (hw - .024), y - .017, z1 + .03), (s * hw, y + .017, z0 - .03), .005, .0025, 2); fast (M, [A3 (s * hw, y, z) for z in np.arange (z1 + .085, z0 - .07, .098)], X * s, 'rivet', .0085)
	n = 3 if big else 1; zz = [z0 + (z1 - z0) * (k + 1) / (n + 1) for k in range (n)]
	for s in (1, -1):          # ribs pressed into the sides
		E = [z0 - .05, *zz, z1 + .05]
		for z_a, z_b in zip (E, E[1:]):
			c, L_ = (z_a + z_b) / 2, abs (z_a - z_b) - .10
			for y in np.arange (b + .13, lid - .07, .085) if big else np.arange (b + .13, lid - .07, .075):
				if .0 < y - y_ + (.03 if big else -.02) < (.30 if big else .24): continue
				slab (ca, Fr (A3 (s * (hw - e - .001), y, c), Z, Y, X * s), L_, .034, 0, .0075, 'plate', .016, .0045, 1, 3)
	for z, s in ((z0, 1), (z1, -1)): [slab (ca, Fr (A3 (0, y, z - s * (e + .001)), X, Y, Z * s), 2 * hw - .20, .034, 0, .0075, 'plate', .016, .0045, 1, 3) for y in np.arange (b + .46, lid - .07, .085)]; [slab (ca, Fr (A3 (0, y, z - s * (e + .001)), X, Y, Z * s), 2 * hw - .20, .034, 0, .0065, 'plate', .016, .0045, 1, 3) for y in np.linspace (lid + .075, t - .055, 2)]
	for z in zz:          # straps over it, with their ratchets
		c_ = lambda sx: [A3 (sx * (hw - .003 - .030 * (1 - math.cos (q))), t - .006 - .030 * (1 - math.sin (q)), z) for q in np.linspace (0, math.pi / 2, 6)]; P = [A3 (-hw + .003, b + .09, z), A3 (-hw + .003, t - .10, z), *c_ (-1), *c_ (1)[::-1], A3 (hw - .003, t - .10, z), A3 (hw - .003, b + .09, z)]; ribbon (M ('strap'), P, Z, .054, .0030)
		for s in (1, -1):
			f = Fr (A3 (s * (hw - .0045), b + .22, z), Z, Y, X * s)
			for a in (-.031, .031): slab (mi, Fr (f (a, 0, 0), f.x, f.y, f.z), .0035, .115, -.006, .0045, 'plate', .001, .0008, 1, 1)
			tube (mi, [f (-.034, .012, -.001), f (.034, .012, -.001)], .0050, 'plate', 14); slab (an, f, .058, .058, -.006, .0030, 'plate', .006, .0016, 1, 3); slab (M ('orange'), on (f, 0, -.032), .050, .036, -.004, .0040, 'plate', .006, .0018, 2, 4); fast (M, [f (0, .012, .0032)], X * s, 'hexa', .016)
			ribbon (M ('strap'), [f (.0, -.055, -.002), f (.004, -.085, .001), f (.002, -.118, -.001)], f.x, .050, .0024); strip (M, 'zigzag', f (-.022, .085, -.0002) , f (.022, .085, -.0002), Y, X * s, .012); box (al, (s * (hw - .012), b + .058, z - .036), (s * (hw - .001), b + .100, z + .036), .006, .003, 2)
	for z, s in ((z0, 1), (z1, -1)):          # latches and handles at the ends
		for x in ((-.5, 0, .5) if big else (-.36, .36)):          # a butterfly latch in its dish
			f = Fr (A3 (x * (1 if big else .9), lid, z - s * .0035), X, Y, Z * s); slab (mi, f, .092, .120, -.020, .0015, 'plate', .012, .0012, 1, 5); hoop (mi, f, .092, .120, .012, [(.002, .0012), (.003, .0034), (.008, .0034), (.010, .0016)], 5); fast (M, [f (a, c, .0016) for a in (-.033, .033) for c in (-.047, .047)], f.z, 'rivet', .0085)
			turned (an, on (f, 0, -.018, .0012), [(.021, 0), (.021, .0008), (.019, .0016), (.0, .0016)], 'plate', 28); [slab (al, on (f, d * .0105, -.018, .0024, d * .06), .018, .026, 0, .0013, 'plate', .005, .0008, 1, 4) for d in (1, -1)]; slab (al, on (f, 0, .026, .0010), .030, .030, 0, .0024, 'plate', .004, .001, 1, 3)
		for x in ((-.32, .32) if big else (0,)):          # a handle in a recess
			f = Fr (A3 (x, b + .30, z - s * (e + .002)), X, Y, Z * s); slab (M ('rubber'), f, .234, .124, 0, .0030, 'plate', .016, .001, 1, 4); hoop (mi, f, .254, .144, .020, [(0, 0), (0, .0042), (.0012, .0052), (.0085, .0052), (.0105, .0032)], 5); fast (M, [f (a, c, .0054) for a in (-.1205, .1205) for c in (-.0655, .0655)], f.z, 'rivet', .0070); bar (al, f (-.08, .02, .002), f (.08, .02, .002), .013, .0075, Z * s); tube (M ('rubber'), [f (-.050, .02, .0150), f (.050, .02, .0150)], .0092, 'plate', 14)
		o = wallf (A3 (.0 if big else .27, b + .30, z - s * e), Z * s); slab (mi, o, .172, .118, 0, .0014, 'plate', .006, .0005, 1, 3); print_ (M, 'crate' if big else 'crate2', o, 0, 0, .0014); fast (M, [o (a, c, .0016) for a in (-.080, .080) for c in (-.053, .053)], Z * s, 'rivet', .0055); [piece (M, 'scuff%d' % i, on (wallf (A3 (.0, b + .17, z - s * e), Z * s), (i - 1.5) * hw * .42, .02 * (i % 2)), .26, .13) for i in range (4)]
	for s in (1, -1):
		w_ = lambda y, z, o=.0: wallf (A3 (s * (hw - e + o), y, z), X * s); label (M, 'cargo' if big else 'cargo2', (s * (hw - e), (b + lid) / 2 + .10, (z0 + (zz[0])) / 2 if big else z0 - .235), (s, 0, 0), .17 if big else .11); label (M, 'arrow', (s * (hw - e), (b + lid) / 2 + .12, (zz[-1] + z1) / 2 if big else z1 + .215), (s, 0, 0), .20 if big else .16); label (M, 'lift', (s * (hw - e), t - .10, (z0 + zz[0]) / 2), (s, 0, 0), .045 if big else .032)
		if big: label (M, 'no1', (s * (hw - e), (b + lid) / 2 + .10, (zz[0] + zz[1]) / 2), (s, 0, 0), .20); o = w_ ((b + lid) / 2 + .10, (zz[1] + zz[2]) / 2); slab (mi, o, .172, .118, 0, .0014, 'plate', .006, .0005, 1, 3); print_ (M, 'crate', o, 0, 0, .0014); fast (M, [o (a, c, .0016) for a in (-.080, .080) for c in (-.053, .053)], X * s, 'rivet', .0055)
		v = w_ (t - .10, (zz[-1] + z1) / 2); turned (an, v, [(.026, 0), (.026, .004), (.024, .006), (.018, .007), (.017, .005), (0, .005)], 'plate', 32); print_ (M, 'relief', v, 0, -.045, .0, .070); [piece (M, 'scuff%d' % ((i + (s > 0)) % 4), w_ (b + .10 + .012 * i, z0 - (z0 - z1) * (i + .5) / 4, .0002), .30, .15) for i in range (4)]; strip (M, 'chips', A3 (s * hw, b + .075, z1 + .05), A3 (s * hw, b + .075, z0 - .05), Y, X * s, .030)
		box (al, (s * .575, b, z1 + .05), (s * .605, b + .061, z0 - .05), .005, .003)
	label (M, 'cargo' if big else 'cargo2', (0, t - .012, z0 - .24), Y, .16 if big else .11, up=-Z); box (M ('yellow'), (-hw + .05, t - .013, z1 + .055), (hw - .05, t - .0095, z1 + .085), .003, .001); T_ = lambda x, z: Fr (A3 (x, t - .012, z), X, Z, Y); piece (M, 'scuff0', on (T_ (.30, z1 + .22), 0, 0, 0, .8), .36, .18); piece (M, 'scuff2', on (T_ (-.25, z0 - .45), 0, 0, 0, 2.2), .36, .18); piece (M, 'smudge0', T_ (.0, zm + .1), hw * 1.3, .55)
	for x in (-hw * .62, hw * .62): slab (ca, Fr (A3 (x, t - .0125, zm), X, Z, Y), .05, z0 - z1 - .18, 0, .0065, 'plate', .02, .0045, 2, 5)
def supply (M):
	al, dk, wh, an, mi = M ('alu'), M ('dark'), M ('white'), M ('anod'), M ('milled'); z0, z1 = FRONT - .05, FRONT - .95; hw, b, t = .85, -.55, .72; r = .022
	for sx in (1, -1):          # an open frame of extrusions in corner blocks
		for z, sz in ((z0 - r, 1), (z1 + r, -1)):
			box (an, (sx * hw, b + .02, z - r), (sx * (hw - 2 * r), t - .02, z + r), .008, .004, 3); strip (M, 'track', A3 (sx * (hw - r), b + .09, z + sz * r), A3 (sx * (hw - r), t - .09, z + sz * r), X, Z * sz, .030); fast (M, [A3 (sx * hw, y, z) for y in np.arange (b + .13, t - .10, .135)], X * sx, 'insert', .013)
			for y in (b + .035, t - .035): box (dk, (sx * hw, y - .035, z - r), (sx * (hw - .07), y + .035, z + r), .01, .005, 3); fast (M, [A3 (sx * (hw - a), y + c, z + sz * r) for a, c in ((.018, .016), (.052, -.016))], Z * sz, 'hexa', .014); fast (M, [A3 (sx * hw, y, z)], X * sx, 'hexa', .018)
		for y in (b + r, .10, t - r): box (an, (sx * hw, y - r, z1 + .02), (sx * (hw - 2 * r), y + r, z0 - .02), .008, .004, 3)
	for z, sz in ((z0 - r, 1), (z1 + r, -1)):
		for y in (b + r, .10, t - r): box (an, (-hw + .03, y - r, z - r), (hw - .03, y + r, z + r), .008, .004, 3)
		for a, c in (((-hw + .06, b + .05), (0, .075)), ((hw - .06, b + .05), (0, .075))): tube (al, [A3 (*a, z), A3 (*c, z)], .011, 'plate', 14); [tube (mi, [A3 (*a, z) * (1 - k) + A3 (*c, z) * k for k in q], .0135, 'plate', 14) for q in ((0, .06), (.94, 1))]
	box (al, (-hw + .03, b + .012, z1 + .03), (hw - .03, b + .030, z0 - .03), .005, .003, 2); box (al, (-hw + .03, .085, z1 + .03), (hw - .03, .100, z0 - .03), .005, .003, 2)
	def bottle (x, y, d, col, k, a=.12, c=.88):          # along z, domed ends, a valve ahead with its wheel and gauge, two clamped bands, a label
		za, zb_ = FRONT - a, FRONT - c; h = d * .62; e_ = [(d * math.cos (q), h * math.sin (q)) for q in np.linspace (0, 1.45, 7)]; f = Fr (A3 (x, y, (za + zb_) / 2), X, Y, Z); H = (za - zb_) / 2; turned (M (col), f, [(p, -H + h - q) for p, q in e_[::-1]] + [(p, H - h + q) for p, q in e_], 'plate', 36, (1, 1)); [turned (M (col), f, [(d - .0002, z - .002), (d + .0010, z), (d - .0002, z + .002)], 'plate', 36, (0, 0)) for z in (-H + h, H - h)]
		wrap (M, 'bottle1' if k else 'bottle2', Fr (f.o, -X, Y, -Z), d, 0, .24, at=math.pi / 2, n=15, out=.0012)
		v = Fr (A3 (x, y, za - .012), X, Y, Z); turned (mi, v, [(.026, 0), (.026, .016), (.024, .018), (.015, .020), (.015, .040), (.012, .042), (.012, .050)], 'plate', 24); turned (M ('red' if k else 'rail'), v, [(.0110, .0490), (.0190, .0500), (.0210, .0530), (.0190, .0565), (.0070, .0575), (0, .0560)], 'plate', 10, (0, 0)); g = Fr (v (.014, 0, .030), Y, Z, X); turned (mi, g, [(.006, 0), (.006, .010), (.004, .012)], 'plate', 12)
		for z in (za - .20, zb_ + .20): turned (mi, Fr (A3 (x, y, z - .012), X, Y, Z), [(d - .001, 0), (d + .0035, .001), (d + .0035, .023), (d - .001, .024)], 'plate', 32, (0, 0)); c_ = Fr (A3 (x, y + d + .003, z), X, Z, Y); slab (mi, c_, .040, .022, 0, .012, 'plate', .003, .0012, 1, 2); fast (M, [c_ (0, 0, .012)], Y, 'torx', .0095, up=Z)
	for k, y in enumerate ((.262, .556)):          # water below, oxygen above, on slotted beams
		for i in range (5): bottle ((i - 2) * .315, y, .143, 'white' if k else 'blue', k)
		for z in (z0 - .20, z1 + .20): box (an, (-hw + .03, y - .160, z - .022), (hw - .03, y - .136, z + .022), .005, .003, 2)
	for i in range (3):          # the food's cases below, their lids held by latches
		x0 = -.78 + i * .53; box (M ('casedark'), (x0, b + .032, z1 + .055), (x0 + .50, -.099, z0 - .055), .03, .012, 4); box (M ('casedark'), (x0, -.087, z1 + .055), (x0 + .50, .062, z0 - .055), .03, .014, 4); box (M ('rubber'), (x0 + .006, -.110, z1 + .061), (x0 + .494, -.076, z0 - .061), .03, .003, 4)
		for z, s in ((z0 - .055, 1), (z1 + .055, -1)):
			f = wallf (A3 (x0 + .25, -.26, z), Z * s); bar (al, f (-.08, .06, 0), f (.08, .06, 0), .016, .007, Z * s); print_ (M, 'ration', f, 0, -.075, 0, .22); [slab (M ('casedark'), Fr (f (0, v, -.002), f.x, f.y, f.z), .44, .016, 0, .0065, 'plate', .008, .003, 1, 4) for v in (-.155, -.185, .145)]
			for q in (-.15, .15): c_ = Fr (A3 (x0 + .25 + q, -.092, z), X, Y, Z * s); slab (mi, c_, .052, .086, 0, .0028, 'plate', .005, .0010, 1, 3); slab (al, on (c_, 0, -.008, .0026), .036, .048, 0, .0058, 'plate', .005, .0020, 2, 4); tube (mi, [c_ (-.016, .024, .0052), c_ (.016, .024, .0052)], .0032, 'plate', 8); fast (M, [c_ (a, d_, .0028) for a in (-.0205, .0205) for d_ in (-.036, .036)], Z * s, 'rivet', .0070)
	for k, y in enumerate ((.262, .556)):          # each row's manifold: tees, unions, a valve at its end
		tube (mi, [A3 (-.70, y - .055, z0 - .006), A3 (.70, y - .055, z0 - .006)], .0085, 'plate', 14)
		for i in range (5): x = (i - 2) * .315; tube (mi, smooth ([A3 (x, y - .055, z0 - .006), A3 (x, y - .028, z0 - .006), A3 (x, y - .010, z0 - .022)], 5), .0062, 'plate', 12); turned (an, Fr (A3 (x - .016, y - .055, z0 - .006), Y, Z, X), [(.0120, 0), (.0135, .0015), (.0135, .0305), (.0120, .032)], 'plate', 6, (1, 1)); turned (an, Fr (A3 (x, y - .040, z0 - .006), X, Z, Y), [(.0095, 0), (.0110, .001), (.0110, .010), (.0095, .011)], 'plate', 6, (1, 1))
		for s in (1, -1): turned (an, Fr (A3 (s * .690, y - .055, z0 - .006), Y, Z, X * s), [(.0120, 0), (.0140, .002), (.0140, .020), (.0115, .022), (0, .022)], 'plate', 6, (1, 0))
	f = wallf (A3 (0, .10, z0 + .0005), Z); slab (M ('grey'), f, .34, .044, 0, .0030, 'plate', .008, .0010, 1, 4); fast (M, [f (a, 0, .003) for a in (-.160, .160)], Z, 'torx', .0085)          # gauges
	for k in range (3): c_ = on (f, -.10 + .10 * k, 0, .0028); turned (mi, c_, [(.0200, 0), (.0200, .0010), (.0188, .0016), (.0172, .0014), (.0170, .0004)], 'plate', 36, (0, 0)); a, d_, cc, dd, _ = LABELS['gauge']; quad (M ('print'), Fr (c_ (0, 0, .0004), c_.x, c_.y, c_.z), .034, .034, (a / LSW, d_ / LSH, (a + cc) / LSW, (d_ + dd) / LSH), .0002); slab (M ('rubber'), on (c_, 0, .003, .0008, -.5 + .4 * k), .0014, .016, 0, .0003, 'plate', .0006, .0001, 1, 1)
	for s in (1, -1):          # side plates that carry its lettering
		f = wallf (A3 (s * (hw - .006), -.225, (z0 + z1) / 2), X * s); slab (wh, f, .80, .56, -.004, .003, 'plate', .02, .0014, 2, 5); fast (M, [f (a, c, .003) for a, c in frame_line (.80, .56, .018, .19)], X * s, 'dzus', .018); label (M, 'pack', f (0, .16, .0034), X * s, .085); label (M, 'food', f (.22, -.05, .0034), X * s, .075); label (M, 'h2o', f (0, -.05, .0034), X * s, .080); label (M, 'o2', f (-.22, -.05, .0034), X * s, .080); print_ (M, 'pack', f, 0, -.185, .003, .150); print_ (M, 'loadbar', f, 0, .235, .003); piece (M, 'scuff1', on (f, -.24, -.20, .0032), .24, .12); piece (M, 'smudge0', on (f, .2, .08, .0032), .4, .4)
		box (al, (s * .665, b, z1 + .05), (s * .575, b + .03, z0 - .05), .005, .003, 2)
def tank (M):
	fo, al, dk, wh, mi, an, ta = M ('foil'), M ('alu'), M ('dark'), M ('blanket'), M ('milled'), M ('anod'), M ('pouch'); u0, u1 = .085, 1.915; hx, cy, hy = .815, .31, .775; N = 64; e = 2.5
	def at_ (a, k, z, g=0.0): return A3 ((hx * k + g) * math.copysign (abs (math.cos (a)) ** (2 / e), math.cos (a)), cy + (hy * k + g) * math.copysign (abs (math.sin (a)) ** (2 / e), math.sin (a)), z)
	def ring_ (k, z, g=0.0): return [at_ (a, k, z, g) for a in np.arange (N) * 2 * math.pi / N]
	z0, z1 = FRONT - u0, FRONT - u1; D = .46; pr = [(math.sin (q) ** .9, D * (1 - math.cos (q))) for q in np.linspace (.12, math.pi / 2, 12)]; za, zb = z0 - D, z1 + D; Q = [z for z in np.linspace (za, zb, 7)[1:-1]]
	puff = [(1 - .0022 * (i % 2 == 0), z) for i, z in enumerate (Q)]; solid (wh, [ring_ (k, z0 - d) for k, d in pr] + [ring_ (k, z) for k, z in puff] + [ring_ (k, z1 + d) for k, d in pr[::-1]], 'plate')
	for z in (za, (za + zb) / 2, zb, z0 - .20, z1 + .20):          # seams, taped over
		k = 1.0 if zb <= z <= za else float (np.interp (min (z0 - z, z - z1), [d for _, d in pr], [k for k, _ in pr])); q = .017; s0 = 0 if zb < z < za else 0; kk = lambda zz: 1.0 if zb <= zz <= za else float (np.interp (min (z0 - zz, zz - z1), [d for _, d in pr], [k_ for k_, _ in pr])); solid (ta, [ring_ (kk (z + q), z + q, .0008), ring_ (kk (z + q), z + q * .96, .0022), ring_ (k, z, .0026), ring_ (kk (z - q), z - q * .96, .0022), ring_ (kk (z - q), z - q, .0008)], 'plate', (0, 0))
	for a in np.arange (8) * math.pi / 4 + .26:          # lengthwise ones too, over the domes
		n_ = unit (at_ (a, 1, 0, .05) - at_ (a, 1, 0)); t_ = unit (np.cross (Z, n_)); [ribbon (ta, [at_ (a, k_, zz, .0008) for k_, zz in P_], t_, .030, .0008) for P_ in ([(k_, z0 - d) for k_, d in pr] + [(1.0, z) for _, z in puff] + [(k_, z1 + d) for k_, d in pr[::-1]],)]
	fast (M, [at_ (a, 1, z, .003) for z in (za - .09, zb + .09, (za + zb) / 2 + .10, (za + zb) / 2 - .10) for a in (0, .06, math.pi, math.pi + .06)], X, 'eyelet') if 0 else None
	for u in (.585, 1.415):          # the two hoops with their feet, on the bay's rails; bolts
		z = FRONT - u; g = al; R0, R1 = [ring_ (1, z + s * .035, .030) for s in (1, -1)], [ring_ (1, z + s * .035, -.01) for s in (1, -1)]; Rb = [ring_ (1, z + s * .032, .033) for s in (1, -1)]; solid (g, [R1[0], R0[0], Rb[0], Rb[1], R0[1], R1[1]], 'plate', (0, 0)); solid (mi, [ring_ (1, z + .010, .012), ring_ (1, z + .010, .035), ring_ (1, z - .010, .035), ring_ (1, z - .010, .012)], 'plate', (0, 0))
		B = [at_ (a, 1, z + c, .0332) for a in (-.05, .05, .20, .35, math.pi - .05, math.pi + .05, math.pi - .20, math.pi - .35) for c in (.021, -.021)]; fast (M, [p for p in B if p[0] > 0], X, 'hexa', .013); fast (M, [p for p in B if p[0] < 0], -X, 'hexa', .013)
		for s in (1, -1):
			box (g, (s * .575, -.55, z - .07), (s * .665, -.515, z + .07), .006, .004); fast (M, [A3 (s * .62 + a, -.515, z + c) for a in (-.030, .030) for c in (-.052, .052)], Y, 'hexa', .016, up=Z); solid (g, [[A3 (s * (.62 + a * w), y, z + c * .03) for a, c in ((1, 1), (-1, 1), (-1, -1), (1, -1))] for y, w in ((-.52, .045), (-.28, .10))], 'plate')
			f = Fr (A3 (s * .826, cy, z), Z, Y, X * s); slab (an, f, .13, .20, 0, .021, 'plate', .02, .004, 2, 5); fast (M, [f (a, b, .021) for a in (-.045, .045) for b in (-.075, 0, .075)], f.z, 'hexa', .018); turned (mi, on (f, 0, 0, .0205), [(.026, 0), (.026, .0040), (.020, .0055), (.012, .0055), (.011, .003), (0, .003)], 'plate', 32); print_ (M, 'shackle', wallf (f (0, .118, .0215), X * s), w=.060) if 0 else None
	turned (al, Fr (A3 (0, cy, z0 - .03), X, Y, Z), [(.20, 0), (.20, .016), (.198, .018), (.19, .024), (.104, .024), (.100, .028), (.10, .040), (.095, .0425), (.075, .046), (.0, .046)], 'plate', 64, (0, 0)); fast (M, [A3 (.165 * math.cos (a), cy + .165 * math.sin (a), z0 - .006) for a in np.arange (18) * math.pi / 9], Z, 'hexa', .017); fast (M, [A3 (.086 * math.cos (a), cy + .086 * math.sin (a), z0 + .0150) for a in np.arange (8) * math.pi / 4], Z, 'torx', .009)
	turned (mi, Fr (A3 (0, cy, z0 + .014), X, Y, Z), [(.055, 0), (.055, .020), (.058, .022), (.058, .034), (.055, .036), (.055, .060), (.053, .064), (.047, .066), (.042, .065), (.040, .060), (.038, .05), (.0, .05)], 'plate', 48, (0, 0)); [turned (M ('rubber'), Fr (A3 (0, cy, z0 + .014), X, Y, Z), [(.0545, z_), (.0565, z_ + .0015), (.0545, z_ + .003)], 'plate', 48, (0, 0)) for z_ in (.044, .050)]          # (the filling and feeding coupling, forward)
	L = lambda p, k=6: smooth ([A3 (*q) for q in p], k); F = L (((0, cy - .18, z0 - .012), (.02, cy - .32, z0 - .030), (.10, cy - .52, z0 - .12), (.22, cy - .72, z0 - .32), (.30, -.485, z0 - .60), (.30, -.490, z0 - 1.2)), 8); tube (fo, F, .026, 'plate', 18); [turned (mi, Fr (F[i], *(lambda d: (unit (np.cross (Y, d)), unit (np.cross (d, np.cross (Y, d))), d)) (unit (F[i + 1] - F[i]))), [(.0262, 0), (.0285, .001), (.0285, .013), (.0262, .014)], 'plate', 24, (0, 0)) for i in range (3, len (F) - 1, 6)]
	V = L (((-.12, cy + .13, z0 - .012), (-.22, cy + .28, z0 - .020), (-.30, cy + .46, z0 - .10), (-.33, cy + .62, z0 - .24), (-.33, cy + .745, z0 - .44)), 8); tube (mi, V, .013, 'plate', 14); [turned (an, Fr (V[i], *(lambda d: (unit (np.cross (X, d)), unit (np.cross (d, np.cross (X, d))), d)) (unit (V[i + 1] - V[i]))), [(.0170, 0), (.0195, .002), (.0195, .022), (.0170, .024)], 'plate', 6, (1, 1)) for i in (4, 20)]
	h = Fr (A3 (-.33, cy + .745, z0 - .47), X, Z, Y); slab (al, h, .12, .12, 0, .030, 'plate', .012, .004, 2, 5); turned (mi, on (h, 0, 0, .029), [(.040, 0), (.040, .004), (.034, .006), (.022, .006), (.020, .004), (0, .004)], 'plate', 36); fast (M, [h (a, b, .030) for a in (-.047, .047) for b in (-.047, .047)], Y, 'hexa', .014, up=Z)
	for s in (1, -1):
		f = Fr (A3 (s * (hx + .0015), cy + .05, 1.90), Z, Y, X * s); slab (wh, Fr (f (0, 0, -.02), f.x, f.y, f.z), .70, .34, 0, .021, 'plate', .02, .002, 2, 5); label (M, 'lh2', f (.0, .07, .0015), X * s, .115); label (M, 'cold', f (-.0, -.085, .0015), X * s, .125); fast (M, [f (a, b, .0012) for a, b in frame_line (.70, .34, .014, .22)], X * s, 'rivet', .010); w_ = wallf (f (0, 0, .0010), X * s); print_ (M, 'tank', w_, -.245, -.085); print_ (M, 'relief', w_, .245, -.085)
	k = wallf (A3 (0, cy - .125, z0 - .0055), Z); print_ (M, 'fill', k, 0, -.014, .0004, .070); print_ (M, 'ground', k, 0, .270, .0004, .055)
	turned (al, Fr (A3 (0, cy, z1 + .03), X, Y, -Z), [(.16, 0), (.16, .014), (.158, .016), (.15, .022), (.0, .022)], 'plate', 56, (0, 0)); fast (M, [A3 (.135 * math.cos (a), cy + .135 * math.sin (a), z1 + .008) for a in np.arange (14) * math.pi / 7], -Z, 'hexa', .017); turned (mi, Fr (A3 (0, cy, z1 + .009), X, Y, -Z), [(.045, 0), (.045, .004), (.036, .007), (0, .007)], 'plate', 36)

# ---------------------------------------------------------------- export

def arrays (g):
	"""triangles with corner normals (faces that turn more than 40 degrees apart keep their edge) and texture places"""
	V = np.array (g.v); T = np.array ([(q[0], q[k], q[k + 1]) for q, *_ in g.f for k in range (1, len (q) - 1)]); P = V[T]; n = -np.cross (P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]); a = np.linalg.norm (n, axis=1); ok = a > 1e-10; T, P, n, a = T[ok], P[ok], n[ok], a[ok]; n /= a[:, None]
	inc = [[] for _ in V]
	for t, q in enumerate (T): [inc[i].append (t) for i in q]
	N = np.zeros ((len (T), 3, 3)); cs = math.cos (math.radians (40))
	for t in range (len (T)):
		for c in range (3): f = np.array (inc[T[t, c]]); w = (n[f] @ n[t] > cs) * a[f]; s = (n[f] * w[:, None]).sum (0); N[t, c] = s / np.linalg.norm (s)
	if g.uvq: uv = np.array ([[g.uvq[i] for i in t] for t in T], float)
	else:
		uv = places (g, P, n, T) / (MATS[g.mat][5] or 1)
	return P, N, uv, n
EMER = .60, 1.96          # [z] the emergency lamps
PX, KEYS = -.600, (-.135, 0, .135)          # the panel's three keys: day or night, the lamps, the emergency lamps
FIRST = {'Body': 0}
MTRL = {}          # the last mesh's materials, by name
def export (M, name, shift, cabin=False):
	m = om.MeshFile (); mats, texs = {}, {}; order = sorted (M.g.values (), key=lambda g: (g.mat in ALPHA, -ALPHA.get (g.mat, 1), g.part, g.mat)); ids = {}
	for g in order:
		if not g.f: continue
		P, N, uv, _ = arrays (g); P = P + shift; F = np.concatenate ([P.round (5), N.round (4), uv.round (5)], -1).reshape (-1, 8) + 0.0; q, ix = np.unique (F, axis=0, return_inverse=True); ix = ix.reshape (-1, 3); G = om.Group (); G.label = g.name; G.flag = 0x08000000 if cabin else 0
		G.vtx = [tuple (map (float, v)) for v in q]; G.tri = [(int (a), int (c), int (b)) for a, b, c in ix if a != b and b != c and a != c]; assert len (G.vtx) < 65536, g.name
		d, sp, pw, em, tex, _ = MATS[g.mat]
		if g.mat not in mats:
			a = om.Material (g.mat); a.diffuse = a.ambient = [*map (float, d), ALPHA.get (g.mat, 1.0)]; a.specular = [float (sp)] * 3 + [1.0]; a.power = float (pw); a.emissive = [*map (float, em)] if isinstance (em, tuple) else [float (em)] * 3 + [1.0]; mats[g.mat] = len (m.materials); m.materials.append (a)
		G.mat = mats[g.mat]
		if tex:
			tx = 'DeltaGliderV/%s.dds' % tex
			if tx not in texs: texs[tx] = len (m.textures); m.textures.append ((tx, 'D' if tex == 'dgvl_screen' else ''))
			G.tex = texs[tx]
		else: G.tex = -1
		ids[g.name] = len (m.groups); m.groups.append (G)
	path = os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'Payloads', name + '.msh'); om.write_msh (path, m); allv = np.array ([v[:3] for g in m.groups for v in g.vtx]); MTRL.clear (); MTRL.update (mats); print ('%-18s %3d groups %7d triangles  x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f' % (name, len (m.groups), sum (len (g.tri) for g in m.groups), *np.stack ([allv.min (0), allv.max (0)], 1).ravel ())); return ids, texs, allv
MAKE = {'living_module': module_out, 'satellite': satellite, 'crate_medium': lambda M: crate (M, 'crate_medium'), 'crate_small': lambda M: crate (M, 'crate_small'), 'supply_pack': supply, 'hydrogen_tank': tank, 'warp_drive': dgv_warp.warp}
def main (work, ids):
	for id in ids or MAKE:
		j = json.load (open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/Config/DeltaGliderV/Payloads', id + '.json'))); R = [s[2:6] for s in j['side'] if s[1] == 'body']; T = [s[2:6] for s in j['top'] if s[1] == 'body']; y0, y1 = min (r[1] for r in R), max (r[3] for r in R); cg = j.get ('cg', j['length'] / 2); shift = A3 (0, -(y0 + y1) / 2, -(FRONT - cg))
		M = Mesh (id); TOL[0] = .0004; MAKE[id] (M); g, _, v = export (M, id, shift)
		if id == 'satellite': sat_header (g, shift)
		if id == 'warp_drive':
			open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvWarpMesh.h'), 'w').write (dgv_warp.header (g, MTRL, shift)); m, z = dgv_warp.weight (); print ('   %d kg, centre of mass at u %.3f, z %.3f' % (m, FRONT - z, z))
			if abs (m - j['mass']) > .5 or abs (FRONT - z - cg) > .002: print ('   NOT WHAT ITS FILE SAYS:', j['mass'], cg)
		v = v - shift; lim = A3 (.98, 1.31 if id == 'warp_drive' else 1.18, FRONT + .002), A3 (-.98, -.551, FRONT - j['length'] - .002); bad = [(a, round (float (w), 3)) for a, w, l in zip ('xyz', v.max (0), lim[0]) if w > l] + [(a, round (float (w), 3)) for a, w, l in zip ('xyz', v.min (0), lim[1]) if w < l]
		if bad: print ('   OUT OF ITS PLACE:', bad)
		if id == 'living_module':
			keep = dict (MATS); indoors (); M = Mesh (id); TOL[0] = .00026; module_in (M); g, tex, _ = export (M, 'living_module_in', shift, True); header (g, tex, shift); MATS.clear (); MATS.update (keep)
def sat_header (g, shift):
	"""DgvSatelliteMesh.h: the satellite's wings, by what turns"""
	parts = {}; zc = FRONT - 1.0; v = lambda *p: '{%.4f, %.4f, %.4f}' % tuple (A3 (*p) + shift)
	for n, i in g.items (): parts.setdefault (n.split ('_')[0], []).append (i)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The satellite's wings (Meshes/DeltaGliderV/Payloads/satellite.msh): groups and hinges in its frame, as modelled: folded.", '// Out: the drive turns all of it about x, the yoke 90 degrees out about HINGE[side][0], the panels 180 to and fro about [1] to [3].', '// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.', '', '#pragma once', '#include "Orbitersdk.h"', '', 'namespace dgvsat {', 'struct Part { UINT grp[8]; UINT n; };']
	o += ['// right, left: drive, yoke, panels 1 to 3', 'static Part PART[2][5] = {'] + ['	{%s},' % ', '.join ('{{%s}, %d}' % (', '.join (map (str, parts[k])), len (parts[k])) for k in ('Drive' + n, 'Yoke' + n, 'Wing%s0' % n, 'Wing%s1' % n, 'Wing%s2' % n)) for n in 'RL'] + ['};']
	xh = WING_X[0], (WING_X[0] + WING_X[1] + .012) / 2 - .003, WING_X[1] + .025, WING_X[1] + .059
	o += ['const VECTOR3 HINGE[2][4] = {'] + ['	{%s},' % ', '.join (v (s * x, y, zc) for x, y in zip (xh, (WY[0], WY[1], WY[0] - .013, WY[1]))) for s in (1, -1)] + ['};', 'const VECTOR3 AXIS = %s;     // a point of the drives\' axis' % v (0, WY[0], zc), 'const double SPAN = %.2f;     // [m] from the middle to a wing\'s tip' % (WING_X[0] + 4 * (WY[1] - WY[0]) + .03), '}', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvSatelliteMesh.h'), 'w').write ('\n'.join (o))
def header (g, tex, shift):
	"""DgvPayloadMesh.h: the living module's inside, by the parts that day and night move"""
	parts = {}
	for n, i in g.items (): parts.setdefault (n.split ('_')[0], []).append (i)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The living module's inside (Meshes/DeltaGliderV/Payloads/living_module_in.msh): its parts' groups and where they turn, in", '// the module\'s frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_payloads.py. Do not edit by hand.', '', '#pragma once', '#include "DgvMove.h"', '', 'namespace dgvliving {', '']
	for p, l in sorted (parts.items ()): o += ['static UINT %s[] = {%s};' % (p, ', '.join (map (str, l))), 'const UINT N%s = %d;' % (p, len (l))]
	v = lambda *p: '{%.4f, %.4f, %.4f}' % tuple (A3 (*p) + shift); zr = ZA + .010; w = lambda q: '{%.4f, %.4f, %.4f}' % tuple (q)
	names = [m[0] for m in MOVES]
	o += ['', '// what a hand opens (DgvMove.h)', 'const dgvmove::Move MOVE[] = {'] + ['	{"%s", "%s", "%s", %s, N%s, %d, %s, %s, %.5f, %.1f, %d},' % (n, a_, b_, n, n, t, v (*at), w (ax), am, tm, names.index (on) if on else -1) for n, a_, b_, t, at, ax, am, tm, on in MOVES] + ['};', 'const int NMOVE = %d;' % len (MOVES)]
	o += ['const struct { VECTOR3 at, dir; } READ[4] = {%s};     // the reading lamps: R1, R2, L1, L2' % ', '.join ('{%s, %s}' % (v (*l[:3]), w (l[3:])) for l in LAMPS), 'const VECTOR3 TAP = %s;     // (the water comes out of it)' % v (*WATER[0]),
		'const VECTOR3 LOOSE_AT[3] = {%s, %s, %s}, LOOSE_UP[3] = {{-0.05, 0.34, 0.10}, {0.06, 0.42, -0.04}, {0.04, 0.30, 0.06}};     // cups A and B, the book: their middles, and where they float' % (v (.17, .255, .52), v (-.16, .255, .98), v (-.125, .224, .39))]
	o += ['', '// as modelled: beds down, table up. By day a bed stands up against the wall (90 degrees about z at BUNK_), a bench\'s second half is', '// down (EXT_DOWN) and in (EXT_IN, to the right side\'s wall); by night the leg shortens (about LEG) and folds, leaf B turns over onto A, both hang down', 'const VECTOR3 BUNK_R = %s, BUNK_L = %s;' % (v (.81, .51, 0), v (-.81, .51, 0)), 'const VECTOR3 EXT_DOWN = {0, -0.125, 0}, EXT_IN = {0.175, 0, 0};',
		'const VECTOR3 TABLE_A = %s, TABLE_B = %s, LEG = %s;' % (v (0, .205 - .004, zr + .016), v (0, .205 + .011, .690), v (0, .205 - .030, 1.02)), 'const VECTOR3 KEY[3] = {%s, %s, %s};     // the panel\'s keys: day or night, lamps, emergency lamps' % tuple (v (PX + a, .640, 1.905) for a in KEYS), 'const VECTOR3 EMER[2] = {%s, %s};     // the emergency lamps' % tuple (v (0, .74, z) for z in EMER), 'const VECTOR3 ORIGIN = %s;     // of this frame in the ship, the module aboard' % ('{%.4f, %.4f, %.4f}' % tuple (-shift)), 'const UINT T_Screen = %d;     // (1-based)' % (tex['DeltaGliderV/dgvl_screen.dds'] + 1), '', '} // namespace dgvliving', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvPayloadMesh.h'), 'w').write ('\n'.join (o))
if __name__ == '__main__': a = sys.argv[sys.argv.index ('--') + 1:]; main (a[0], a[1:])
