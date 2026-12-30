# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Small things that lie about in the cabin, and the rack on the bulkhead they are kept in: Meshes/DeltaGliderV/loose_*.msh, dgvp_rack.msh
and Src/Vessel/DeltaGliderV/DgvLooseMesh.h.

    blender -b --factory-startup -P dgv_loose.py

Each thing in its own frame: metres, 0 its centre of mass, z along it, y out of the rack's face when stowed. The rack in the vessel's.
Made of the payloads' tiling materials (dgv_payloads.py). The mascot has a sheet of its own: dgv_capybara_game.py."""

import math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE)
import dgv_payloads as D
import dgv_comfort as K
from dgv_payloads import *
F0 = Fr ((0, 0, 0), X, Y, Z)
WALL = 3.909          # the bulkhead's face, its way out ahead
RACK = A3 (.655, 1.200, WALL)
def band (M, name, f, r, w, part='Body', at=0.0, n=14):
	"""a printed label bent along a circle on a flat side, f.z out of it"""
	a, b, c, d, _ = LABELS[name]; h = w * d / c; t = w / r; T_ = np.linspace (-t / 2, t / 2, n); P = [[f (q * math.cos (at + s), q * math.sin (at + s), .0003) for s in T_] for q in (r + h / 2, r - h / 2)]
	sheet (M ('print', part), P, [[((a + c * i / (n - 1)) / LSW, (b + d * k) / LSH) for i in range (n)] for k in (0, 1)], f.z)
def elastic (M, f, x, v, w, sec, wide=.013, z=.0096, part='Body'):
	"""an elastic band on a rack's face, drawn over a thing and sewn down at both ends w apart; sec: the thing's section there: half its
	width, half its depth, its middle's height, how square it is (2: round). The band runs straight to it and lies on it"""
	k = w / 2; a, b, c, e = sec; P = [(-k - .010, z), (-k - .004, z), (k + .004, z), (k + .010, z)] + [((a + .0008) * math.copysign (abs (math.cos (t)) ** (2 / e), math.cos (t)), c + (b + .0008) * math.sin (t) ** (2 / e)) for t in np.linspace (0, math.pi, 33)]; q = []
	for p in sorted (P):          # (their upper hull)
		while len (q) > 1 and (q[-1][0] - q[-2][0]) * (p[1] - q[-2][1]) - (q[-1][1] - q[-2][1]) * (p[0] - q[-2][0]) >= -1e-9: q.pop ()
		q.append (p)
	q = [q[0], (-k - .004, z)] + q[1:-1] + [(k + .004, z), q[-1]]; q = [p for i, p in enumerate (q) if i == 0 or p[0] - q[i - 1][0] > 4e-4]
	ribbon (M ('strap', part), [f (x + a_, v, c_) for a_, c_ in q], f.y, wide, .0013)
	for s in (1, -1): slab (M ('webbing', part), Fr (f (x + s * (k + .009), v, z - .0004), f.x, f.y, f.z), .009, wide + .002, 0, .0020, 'plate', .001, .0005, 1, 2); strip (M, 'zigzag', f (x + s * (k + .009), v + wide * .42, z + .0016), f (x + s * (k + .009), v - wide * .42, z + .0016), f.x, f.z, .005, part, out=.0002)
def backplate (M, f, w, h):
	"""a rack's plate on the bulkhead: anodised, with a loop-lined field and quarter-turn fasteners"""
	slab (M ('anod'), f, w, h, 0, .0080, 'plate', .014, .0022, 3, 6); slab (M ('slate'), f, w - .006, h - .006, .004, .0085, 'plate', .012, .0012, 2, 6); fast (M, [f (a, b, .0085) for a in (-w / 2 + .011, 0, w / 2 - .011) for b in (-h / 2 + .0095, h / 2 - .0095)], f.z, 'dzus', .0115, up=f.y)

def pen (M):
	"""a pressurised pen: a steel tip, a grooved grip, a satin barrel with its clip, the button"""
	turned (M ('milled'), F0, [(.00035, -.0668), (.0006, -.0664), (.0007, -.0652), (.0012, -.0648), (.0014, -.0636), (.0030, -.0572), (.0041, -.0520), (.0046, -.0500), (.0046, -.0490)], 'plate', 24, (1, 0))
	turned (M ('knurl'), F0, [(.0046, -.0492), (.0050, -.0486)] + ribs (-.0470, -.0240, 12, .00485, .00035) + [(.0050, -.0232), (.0050, -.0228)], 'plate', 28, (0, 0)); turned (M ('anodark'), F0, [(.0050, -.0229), (.0053, -.0225), (.0053, .0360), (.0050, .0364)], 'plate', 32, (0, 0)); turned (M ('orange'), F0, [(.0049, .0362), (.0052, .0366), (.0052, .0392), (.0049, .0396)], 'plate', 28, (0, 0))
	turned (M ('anodark'), F0, [(.0050, .0394), (.0053, .0398), (.0053, .0470), (.0049, .0500), (.0042, .0520), (.0034, .0524)], 'plate', 32, (0, 0)); turned (M ('milled'), F0, [(.0030, .0515), (.0030, .0610), (.0027, .0628), (.0019, .0636), (0, .0637)], 'plate', 22, (0, 0))
	c = M ('milled'); solid (c, [[A3 (x, y + t, z) for x, t in ((-.0021, 0), (.0021, 0), (.0021, .0007), (.0017, .0009), (-.0017, .0009), (-.0021, .0007))] for z, y in ((.0510, .0036), (.0505, .0064), (.0490, .0075), (.0460, .0078), (.0200, .0066), (.0145, .0058), (.0125, .0056), (.0105, .0064))], 'plate')
	print_ (M, 'pen', Fr ((-.0052, 0, .006), Z, -Y, -X), w=.030, out=.0001); piece (M, 'scratch1', Fr ((.0049, .002, .010), Z, Y, X), .018, .004, out=.0005)
	return [((0, 0, z), .0056) for z in np.linspace (-.059, .057, 7)], .036, .30

def torch (M):
	"""a small torch: a knurled barrel, cooling fins, the head with its reflector and lens ahead, a side switch, a tail cap with a cord"""
	g = M ('anodark'); turned (g, F0, [(.0106, -.0620), (.0118, -.0616), (.0124, -.0605), (.0124, -.0530), (.0118, -.0526), (.0118, -.0516), (.0123, -.0512), (.0123, -.0490)], 'plate', 44, (0, 0)); turned (M ('knurl'), F0, [(.0123, -.0490), (.0128, -.0484), (.0128, -.0010), (.0123, -.0004)], 'plate', 44, (0, 0))
	turned (g, F0, [(.0123, -.0006), (.0123, .0100)] + ribs (.0100, .0220, 4, .0123, .0022, .30) + [(.0123, .0225), (.0126, .0240), (.0168, .0360), (.0177, .0390), (.0180, .0415), (.0180, .0580), (.0176, .0602), (.0168, .0610), (.0160, .0606), (.0156, .0590), (.0155, .0575)], 'plate', 48, (0, 0))
	turned (M ('mirror'), F0, [(.0155, .0586), (.0135, .0545), (.0095, .0505), (.0040, .0482), (.0030, .0482)], 'plate', 36, (0, 0)); slab (M ('yellow'), Fr ((0, 0, .0478), X, Y, Z), .0042, .0042, 0, .0008, 'plate', .0004, .0002, 1, 1); turned (M ('clear'), F0, [(.0156, .0585), (.0080, .0588), (0, .0589)], 'plate', 32, (0, 0)); lamp (M, (0, 0, .0569), Z, .0205, .0205, 'Lens', up=Y, mat='night')
	for a in np.arange (10) * math.pi / 5: r = X * math.cos (a) + Y * math.sin (a); slab (M ('rubber'), Fr (r * .01795 + Z * .0498, np.cross (Z, r), Z, r), .0044, .0125, 0, .0008, 'plate', .0018, .0004, 1, 4)
	b = Fr ((0, .0121, .0045), X, Z, Y); slab (M ('rubber'), b, .0135, .0135, -.002, .0016, 'plate', .0055, .0006, 1, 6); turned (M ('orange'), Fr (b (0, 0, .0010), X, Z, Y), [(.0048, 0), (.0046, .0014), (.0036, .0019), (.0030, .0017), (0, .0016)], 'plate', 24)
	turned (M ('rubber'), Fr ((0, 0, -.0615), X, Y, -Z), [(.0108, 0), (.0104, .0010), (.0080, .0016), (.0074, .0010), (.0070, .0010), (.0062, .0018), (0, .0021)], 'plate', 30); turned (M ('milled'), F0, [(.0123, -.0570), (.0133, -.0566), (.0133, -.0544), (.0123, -.0540)], 'plate', 36, (0, 0)); slab (M ('milled'), Fr ((0, -.0125, -.0555), X, Z, -Y), .0060, .0034, 0, .0040, 'plate', .0012, .0008, 1, 3)
	tube (M ('strap'), smooth ([A3 (.0022, -.0148, -.0555), A3 (.0050, -.0140, -.0610), A3 (.0035, -.0110, -.0665), A3 (-.0035, -.0110, -.0665), A3 (-.0050, -.0140, -.0610), A3 (-.0022, -.0148, -.0555)], 5), .0008, 'plate', 6); print_ (M, 'torch', Fr ((-.0179, 0, .0498), -Y, Z, -X) if 0 else Fr ((-.0128, 0, -.025), Z, -Y, -X), w=.040, out=.0002)
	piece (M, 'scratch0', Fr ((.0181, 0, .049), Y, Z, X), .010, .012, out=.0002)
	return [((0, 0, z), r) for z, r in ((-.050, .0125), (-.026, .0125), (-.002, .0125), (.022, .0130), (.044, .0180))], .036, .30

def tape (M):
	"""a roll of grey cloth tape on its cardboard core, part of it used, its end turned up"""
	f = Fr ((0, 0, 0), Z, X, Y); d = M ('duct'); turned (d, f, [(.0398, -.0117), (.0425, -.0120), (.0455, -.0118), (.0474, -.0119), (.0481, -.0115), (.0483, -.0105), (.0483, .0105), (.0481, .0115), (.0474, .0119), (.0455, .0118), (.0425, .0120), (.0398, .0117)], 'plate', 72, (0, 0))
	turned (M ('kraft'), f, [(.0398, .0116), (.0396, .0124), (.0374, .0124), (.0371, .0118), (.0371, -.0118), (.0374, -.0124), (.0396, -.0124), (.0398, -.0116)], 'plate', 64, (0, 0), inside=True); [turned (M ('rubber'), Fr (Y * s * .01185, Z, X * s, Y * s), [(r, -.0002), (r + .00015, .0002), (r + .0003, -.0002)], 'plate', 64, (0, 0)) for s in (1, -1) for r in (.0412, .0436, .0451, .0467)]
	[band (M, 'tape', Fr (Y * s * .0121, Z, X * s, Y * s), .0385 if 0 else .0440, .056, at=a) for s, a in ((1, 1.2), (-1, 2.4))]
	T_ = [(-.30, .0000), (-.18, .0002), (-.08, .0010), (0, .0030), (.06, .0062), (.10, .0098)]; ribbon (d, [f ((.0484 + h) * math.cos (a), (.0484 + h) * math.sin (a), 0) for a, h in T_], Y, .0228, .0004); return [((.040 * math.cos (a), 0, .040 * math.sin (a)), .0120) for a in np.arange (8) * math.pi / 4], .038, .25

def tool (M):
	"""a multitool, folded: two steel handles with their blades in them, the pliers' jaws ahead, pivots, a lanyard ring"""
	mi, ad, st = M ('milled'), M ('anodark'), M ('alu')
	for s in (1, -1):
		x = s * .0089
		for e in (1, -1):          # the handle's two cheeks, a dark inlay with grooves, the pivots' screws
			f = Fr ((x, e * .0068, -.0115), X, Z * e, Y * e) if 0 else Fr ((x, e * .0066, -.0115), X, Z, Y * e); slab (mi, f, .0150, .0930, 0, .0020, 'plate', .0055, .0009, 2, 6, caps=(1, 1)); slab (ad, on (f, 0, -.002), .0088, .0600, .0018, .0024, 'plate', .0035, .0003, 1, 5)
			for k in range (7): slab (M ('rubber'), on (f, 0, -.026 + .0070 * k + (.0 if e * s > 0 else .0)), .0062, .0014, .0020, .0026, 'plate', .0006, .0002, 1, 2) if not (e > 0 and s > 0) else None
			for z in (-.0405, .0400): turned (st, on (f, 0, z, .0018), [(.0036, 0), (.0036, .0005), (.0031, .0010), (.0016, .0010), (.0014, .0003), (0, .0003)], 'plate', 22, (0, 0)); fast (M, [f (0, z, .0026)], f.z, 'torx', .0038, up=Z, out=.0004)
		for k, (y, a, b) in enumerate (((-.0047, -.052, .026), (-.0016, -.049, .020), (.0016, -.054, .028), (.0047, -.047, .024))):          # its blades, folded in: their backs, a nail's nick in each
			slab (st, Fr ((x, y, (a + b) / 2), X, Z, Y), .0126 - .0012 * (k % 2), b - a, -.0010, .0010, 'plate', .003, .0004, 1, 4, low=True, caps=(1, 1))
		slab (M ('rubber'), Fr ((x - s * .0020, 0, -.0115), X, Z, Y), .0090, .084, -.0066, .0066, 'plate', .002, .0002, 1, 1, low=True, caps=(1, 1))
		jaw = ((.0290, .0112, .0052), (.0400, .0113, .0053), (.0480, .0104, .0050), (.0560, .0082, .0044), (.0640, .0056, .0036), (.0705, .0038, .0029), (.0725, .0030, .0024))          # half the pliers, its inner side towards the other
		solid (st, [[A3 (s * x_, y_, z) for x_, y_ in ((.0004, -h * .8), (.0010, -h), (w * .62, -h), (w * .92, -h * .72), (w, -h * .3), (w, h * .3), (w * .92, h * .72), (w * .62, h), (.0010, h), (.0004, h * .8))] for z, w, h in jaw], 'plate')
	print_ (M, 'tool', Fr ((.0089, .0090, -.0125), Z, X * -1, Y) if 0 else Fr ((.0089, .0090, -.0135), -Z, X, Y), w=.044, out=.0002); turned (mi, Fr ((0, -.0064, .0385), X, Z, Y), [(0, -.0002), (.0050, 0), (.0056, .0008), (.0056, .0120), (.0050, .0128), (.0026, .0128), (.0022, .0120), (0, .0120)], 'plate', 28, (0, 0)); fast (M, [A3 (0, .0066, .0385)], Y, 'torx', .0044, up=Z, out=.0002)
	tube (st, [A3 (.0089 + .0058 * math.cos (a), 0, -.0615 + .0058 * math.sin (a)) for a in np.arange (24) * math.pi / 12], .0009, 'plate', 8, closed=True); piece (M, 'scratch2', Fr ((-.0089, .0091, -.012), Z, X, Y), .060, .010, out=.0002)
	return [((x, 0, z), .0095) for x in (.0075, -.0075) for z in (-.048, -.012, .024)] + [((0, 0, .058), .0065)], .037, .30

def drink (M):
	"""a drink pouch with its straw"""
	drinkpouch (M, 'Body', A3 (0, -.0115, -.012), X, Z, Y, .078, .120, 'blue', 'coffee', True); return [((x, 0, z), .0125) for x in (.024, -.024) for z in (-.056, -.012, .032)] + [((0, .004, .074), .006)], .040, .18

def ext (M):
	"""the extinguisher: water mist, a red bottle with its handle, a gauge, the nozzle ahead (y)"""
	extinguisher (M, F0); return [((0, 0, z), .0445) for z in (-.105, -.060, -.015, .030, .050)] + [((0, 0, .110), .022), ((0, .052, .128), .013), ((0, -.050, .140), .012)], .085, .15

# where each is kept: x along the rack from its middle, how it turns there (its z up the wall, y out of it) and what holds it
THINGS = [('pen', 'pen', pen, -.150, .0075), ('torch', 'torch', torch, -.095, .0205), ('tool', 'multitool', tool, -.030, .0120), ('tape', 'tape', tape, .046, .0145), ('drink', 'drink', drink, .130, .0165)]
FACE = .0105          # the rack's plate stands this far off the wall

def rack (M):
	"""a plate on the bulkhead: hook-and-loop patches, elastic straps over what it keeps, a title"""
	f = Fr (RACK, X, Y, Z); backplate (M, f, .400, .176)
	for _, n, _, x, o in THINGS:
		w = {'pen': .022, 'torch': .034, 'multitool': .044, 'tape': .070, 'drink': .080}[n]; slab (M ('velcro'), on (f, x, -.006, .0080), w * .9, .104, 0, .0022, 'plate', .004, .0009, 1, 4)
		if n == 'tape': continue
		for v in ((-.050, .024) if n != 'drink' else (-.0565,)): elastic (M, f, x, v, w * (.72 if n == 'pen' else 1), {'pen': (.0056, .0092, .027, 2), 'torch': (.0170 if v < 0 else .0192, .0172 if v < 0 else .0192, .040, 2), 'multitool': (.0166, .0100, .0315, 5), 'drink': (.0385, .0100, .036, 2.8)}[n], .010 if n == 'pen' else .013)
	q = f (.046, .034, .0085); turned (M ('anod'), Fr (q, X, Y, Z), [(.0095, 0), (.0095, .0012), (.0085, .0022), (.0045, .0026)], 'plate', 28); tube (M ('milled'), smooth ([q + Z * .001, q + Z * .022, q + Z * .028 + Y * .003, q + Z * .030 + Y * .010], 6), .0032, 'plate', 14)          # (the tape hangs on a hook)
	print_ (M, 'tools', wallf (f (-.062, .0745, .0085), Z), w=.050); piece (M, 'smudge1', on (f, .05, .0, .0086), .20, .13)

# on the ceiling: the hook the mascot hangs from, and what moves on the overhead pod (dgv_seat.py overhead): its lamps' glow, its outlets' shutters
HOOK, DOWN = A3 (.30, 1.372, 6.25), unit (A3 (0, -.84, -.55)); PZ = unit (A3 (0, -.95, -.30)); POD = Fr (A3 (0, 1.5018, 5.8501), X, unit (np.cross (PZ, X)), PZ); CORD = .035
def pod_lamp (s): return POD (s * .150, -.062, 0)
def pod_vent (s): return POD (s * .150, .058, 0)
def ceiling (M):
	u = X; g = Fr (HOOK, u, np.cross (DOWN, u), DOWN); turned (M ('milled'), g, [(.0085, -.002), (.0085, .0012), (.0075, .0022), (.0030, .0024), (.0024, .0060)], 'plate', 28); c = g (0, 0, .0092); tube (M ('milled'), [c + (X * math.cos (a) + DOWN * math.sin (a)) * .0036 for a in np.arange (22) * math.pi / 11], .0011, 'plate', 8, closed=True)
	for s, n in ((-1, 'L'), (1, 'R')):
		q = Fr (pod_lamp (s), POD.x, POD.y, POD.z); turned (M ('night', 'Lamp' + n), q, [(.0190, .0004), (.0176, .0062), (.0106, .0082), (.002, .0087)], 'plate', 28, (0, 1)); turned (M ('casedark', 'Dead' + n), q, [(.0190, .0004), (.0176, .0062), (.0106, .0082), (.002, .0087)], 'plate', 28, (0, 1))
		d = unit (POD.z - POD.y * .35 - POD.x * s * .25); e = Fr (pod_vent (s) + POD.z * .004, unit (np.cross (POD.y, d)), unit (np.cross (d, np.cross (POD.y, d))), d); turned (M ('dark', 'Shut' + n), e, [(.0178, .0070), (.0176, .0128), (.0150, .0137), (.0060, .0139), (.0052, .0130), (.001, .0130)], 'plate', 28, (0, 1))
def cord (M): tube (M ('strap'), [Y * -CORD * t for t in (0, .25, .5, .75, 1)], .0009, 'plate', 8)

def main ():
	indoors ()
	TOL[0] = .00006
	v = lambda q: '{%s}' % ', '.join ('%.4f' % float (a) for a in q)
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', '// The small things in the cabin and the rack on its bulkhead (Meshes/DeltaGliderV/loose_*.msh, dgvp_rack.msh). Written by', '// Utils/VesselKit/DeltaGliderV/blender/dgv_loose.py. Do not edit by hand.', '', '#pragma once', '#include "Loose.h"', '', 'namespace dgvloose {', '']
	rows = []; tris = lambda M: sum (len (g.f) for g in M.g.values ())
	row = lambda id, name, balls, gyr, bounce, home: rows.append ('	{"%s", "%s", {%s}, %.3f, %.2f, %s},' % (id, name, ', '.join ('{%s, %.4f}' % (v (c), r) for c, r in balls), gyr, bounce, v (home)))
	for id, name, fn, x, off in THINGS:
		M = D.Mesh (id); balls, gyr, bounce = fn (M); ids, _, _ = D.export (M, os.path.join ('..', 'loose_' + id), A3 (0, 0, 0), True)
		if id == 'torch': o += ['const unsigned LENS = %d;                  // (of loose_torch.msh: its glowing face)' % ids['Lens_night'], 'const person::Vec BEAM = {0, 0, 0.060};    // where its light leaves it, along its z', '']
		row (id, name, balls, gyr, bounce, RACK + A3 (x, -.006 + (-.012 if id == 'tape' else 0), FACE + off))
	part = lambda ids, n: '{%s}' % ', '.join (str (i) for k, i in sorted (ids.items (), key=lambda e: e[1]) if k.startswith (n + '_')); tex = lambda texs, n: texs['DeltaGliderV/%s.dds' % n] + 1
	M = D.Mesh ('camera'); q = K.camera (M); _, texs, _ = D.export (M, os.path.join ('..', 'loose_camera'), A3 (0, 0, 0), True); row ('camera', 'camera', *q, K.home ('camera')); extra = ['const unsigned CAMERA_TEX = %d;           // (of loose_camera.msh, 1-based: its screen)' % tex (texs, 'dgvl_camera')]
	M = D.Mesh ('ext'); q = ext (M); D.export (M, os.path.join ('..', 'loose_ext'), A3 (0, 0, 0), True); keep = [q, A3 (.970, .985, 3.909 + .052)]          # (its bracket: dgv_safety.py)
	gs = []
	for id, name, colour, k in K.MEALS: M = D.Mesh (id); q = K.meal (M, colour, k); ids, _, _ = D.export (M, os.path.join ('..', 'loose_' + id), A3 (0, 0, 0), True); row (id, name, *q, K.home (id)); gs.append ('{%s, %s, %s}' % tuple (part (ids, n) for n in ('Shut', 'Open', 'Food')))
	row ('ext', 'extinguisher', *keep[0], keep[1])
	extra += ['inline const std::vector<unsigned> MEAL_GROUP[3][3] = {%s};      // of loose_meal1..3.msh: its top as sealed, torn open, the food' % ', '.join (gs)]
	M = D.Mesh ('comfort'); a1 = K.rack (M); ids, t1, _ = D.export (M, os.path.join ('..', 'dgvp_comfort'), A3 (0, 0, 0), True); n1 = len (ids); M = D.Mesh ('board'); a2 = K.board (M); ids, t2, _ = D.export (M, os.path.join ('..', 'dgvp_board'), A3 (0, 0, 0), True)
	extra += ['// the audio panels, in the cabin (dgvp_comfort.msh) and in the living module (dgvp_board.msh, with the photo board): their keys, speakers, textures', 'const unsigned COMFORT_GROUPS = %d, BOARD_GROUPS = %d, AUDIO_TEX[2] = {%d, %d}, PHOTO_TEX = %d;' % (n1, len (ids), tex (t1, 'dgvl_audio'), tex (t2, 'dgvl_audio'), tex (t2, 'dgvl_photo')),
		'const person::Vec AUDIO_KEY[2][6] = {{%s}, {%s}}, SPEAKER[2] = {%s, %s}, BOARD = %s;' % (', '.join (map (v, a1[0])), ', '.join (map (v, a2[0])), v (a1[1]), v (a2[1]), v (K.BOARD)), 'inline const std::vector<unsigned> CARD[6] = {%s};     // the photographs on the board' % ', '.join (part (ids, 'Card%d' % i) for i in range (6)), '']
	M = D.Mesh ('water'); K.drop (M); D.export (M, os.path.join ('..', 'loose_water'), A3 (0, 0, 0), True)
	o += ['// a thing: its balls and radius of gyration, how it bounces, where it is kept (its z up the wall, y out of it; the camera: z out of it)', 'struct Kind { const char *id, *name; std::vector<person::Ball> shape; double gyr, bounce; person::Vec home; };', 'inline const std::vector<Kind> KIND = {'] + rows + ['};', ''] + extra
	M = D.Mesh ('rack'); rack (M); ceiling (M); ids, _, _ = D.export (M, os.path.join ('..', 'dgvp_rack'), A3 (0, 0, 0), True); g = [ids[k] for k in ('LampL_night', 'LampR_night', 'ShutL_dark', 'ShutR_dark', 'DeadL_casedark', 'DeadR_casedark')]; at = [v (q (s)) for q in (pod_lamp, pod_vent) for s in (-1, 1)]
	o.append ('const unsigned RACK_GROUPS = %d;' % len (ids)); o.append ('const unsigned LAMP[2] = {%d, %d}, SHUT[2] = {%d, %d}, DEAD[2] = {%d, %d};      // (of the rack: the pod\'s lamps lit, its outlets shut, its lamps out; left, right)' % tuple (g)); o.append ('const person::Vec LAMP_AT[2] = {%s, %s}, VENT_AT[2] = {%s, %s}, POD_DOWN = %s;' % (*at, v (PZ)))
	o.append ('const person::Vec HOOK = %s;       // the mascot hangs from here' % v (HOOK + DOWN * .0125)); o.append ('const double CORD = %.3f;                 // [m] its cord (loose_cord.msh: from 0 down)' % CORD); o += ['', '} // namespace dgvloose', '']
	M = D.Mesh ('cord'); cord (M); D.export (M, os.path.join ('..', 'loose_cord'), A3 (0, 0, 0), True)
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvLooseMesh.h'), 'w').write ('\n'.join (o))
if __name__ == '__main__': main ()
