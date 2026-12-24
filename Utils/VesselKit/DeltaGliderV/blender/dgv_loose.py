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
def ring (g, z, r, t=.0006, w=.002): turned (g, Fr ((0, 0, z), X, Y, Z), [(r, 0), (r + t, .0003), (r + t, w - .0003), (r, w)], 'plate', 24, (0, 0))

def pen (M):
	"""a pressurised pen: a knurled barrel, a steel tip and button, its clip"""
	turned (M ('dark'), F0, [(.0030, -.052), (.0048, -.047), (.0052, -.030), (.0052, .048), (.0046, .052)], 'plate', 24, (1, 1)); turned (M ('alu'), F0, [(.0006, -.0665), (.0011, -.0640), (.0030, -.0560), (.0041, -.0505)], 'plate', 20, (1, 1)); turned (M ('alu'), F0, [(.0030, .051), (.0030, .0625), (.0024, .0635)], 'plate', 18, (0, 1))
	for z in np.arange (-.044, -.022, .0028): ring (M ('alu'), z, .0050, .0005, .0012)
	ring (M ('orange'), .040, .0052, .0005, .005); slab (M ('alu'), Fr ((0, .0072, .030), X, Z, Y), .0038, .040, 0, .0011, 'plate', .0018, .0004); slab (M ('alu'), Fr ((0, .0048, .0485), X, Z, Y), .0038, .0045, 0, .0030, 'plate', .001, .0004)
	return [((0, 0, z), .0056) for z in np.linspace (-.059, .057, 7)], .036, .30

def torch (M):
	"""a small torch: a ribbed barrel, the head with its lens ahead, a tail switch, a cord loop"""
	g = M ('dark'); turned (g, F0, [(.0112, -.062), (.0125, -.060), (.0125, .026), (.0172, .038), (.0180, .042), (.0180, .058), (.0168, .0605)], 'plate', 36, (1, 0)); turned (M ('alu'), F0, [(.0168, .0600), (.0160, .0610), (.0150, .0600), (.0150, .0560)], 'plate', 36, (0, 0))
	turned (M ('glass'), F0, [(.0150, .0565), (.0149, .0566)], 'plate', 28, (0, 1)); lamp (M, (0, 0, .0569), Z, .0205, .0205, 'Lens', up=Y, mat='night')
	for z in np.arange (-.044, .014, .0052): ring (M ('grip'), z, .0123, .0011, .0032)
	for a in np.arange (12) * math.pi / 6: r = X * math.cos (a) + Y * math.sin (a); slab (g, Fr (r * .0178 + Z * .050, np.cross (Z, r), Z, r), .0042, .013, 0, .0014, 'plate', .001, .0005)
	turned (M ('orange'), Fr ((0, 0, -.062), X, Y, -Z), [(.0075, 0), (.0072, .0022), (.0050, .0032)], 'plate', 24); slab (M ('orange'), Fr ((0, .0120, .020), X, Z, Y), .009, .012, 0, .0022, 'plate', .002, .0008)
	return [((0, 0, z), r) for z, r in ((-.050, .0125), (-.026, .0125), (-.002, .0125), (.022, .0130), (.044, .0180))], .036, .30

def tape (M):
	"""a roll of grey tape, its end turned up"""
	f = Fr ((0, 0, 0), Z, X, Y); turned (M ('grey'), f, [(.0390, -.012), (.0480, -.012), (.0482, -.0115), (.0482, .0115), (.0480, .012), (.0390, .012)], 'plate', 56, (0, 0)); turned (M ('case'), f, [(.0390, .012), (.0372, .012), (.0372, -.012), (.0390, -.012)], 'plate', 56, (0, 0))
	for r in (.0415, .0440, .0462): [turned (M ('dark'), Fr (Y * s * .01205, Z, X * s, Y * s), [(r, -.0002), (r + .0003, .0001), (r + .0006, -.0002)], 'plate', 56, (0, 0)) for s in (1, -1)]
	slab (M ('grey'), Fr ((0, 0, .0492), Y, unit (X + .35 * Z), unit (Z - .35 * X)), .023, .020, -.0003, .0003, 'plate', .001, .0001, low=True, caps=(1, 1))
	return [((.040 * math.cos (a), 0, .040 * math.sin (a)), .0120) for a in np.arange (8) * math.pi / 4], .038, .25

def tool (M):
	"""a multitool, folded: two handles, the pliers' jaws ahead, pivots, a lanyard ring"""
	for s in (1, -1): slab (M ('alu'), Fr ((s * .0088, 0, -.012), X, Z, Y), .0150, .092, -.0085, .0085, 'plate', .006, .002, low=True, caps=(1, 1)); slab (M ('dark'), Fr ((s * .0088, .0083, -.014), X, Z, Y), .0085, .062, 0, .0012, 'plate', .004, .0005); slab (M ('dark'), Fr ((s * .0088, -.0083, -.014), X, Z, -Y), .0085, .062, 0, .0012, 'plate', .004, .0005); solid (M ('grey'), [[A3 (s * x, y, z) for x, y in ((.0006, -h), (w, -h), (w, h), (.0006, h))] for z, w, h in ((.030, .0110, .0050), (.045, .0105, .0050), (.060, .0070, .0040), (.072, .0030, .0026))], 'plate')
	turned (M ('alu'), Fr ((0, -.0068, .038), X, Z, Y), [(.0052, 0), (.0055, .0004), (.0055, .0132), (.0050, .0136)], 'plate', 24, (1, 1)); [turned (M ('alu'), Fr ((s * .0088, .0083, z), X, Z, Y), [(.0032, 0), (.0030, .0014)], 'plate', 16) for s in (1, -1) for z in (-.052, .028)]
	tube (M ('alu'), [A3 (.0088 + .0062 * math.cos (a), 0, -.0630 + .0062 * math.sin (a)) for a in np.arange (18) * math.pi / 9], .0010, 'plate', 8, closed=True)
	return [((x, 0, z), .0095) for x in (.0075, -.0075) for z in (-.048, -.012, .024)] + [((0, 0, .058), .0065)], .037, .30

def drink (M):
	"""a drink pouch with its straw"""
	pouch (M, 'Body', A3 (0, -.013, -.012), X, Z, Y, .078, .120, 'blue'); Pad (Fr (A3 (0, -.013, -.012), -X, Z, -Y), .078, .120, .0035, m=4.5, e=2.2).make (M ('pouch'), None, 13, 13); return [((x, 0, z), .0125) for x in (.024, -.024) for z in (-.056, -.012, .032)] + [((0, .004, .074), .006)], .040, .18

def ext (M):
	"""the extinguisher: water mist, a red bottle with its handle, a gauge, the nozzle ahead (y)"""
	g = M ('red'); turned (g, F0, [(.030, -.150), (.040, -.146), (.0445, -.134), (.0445, .066), (.040, .084), (.026, .098), (.017, .102)], 'plate', 40, (1, 1)); turned (M ('dark'), F0, [(.0452, -.128), (.0452, -.112)], 'plate', 40, (0, 0)); turned (M ('white'), F0, [(.0449, -.060), (.0452, -.058), (.0452, .012), (.0449, .014)], 'plate', 40, (0, 0))
	h = M ('dark'); turned (h, F0, [(.017, .100), (.017, .118), (.013, .124)], 'plate', 24, (1, 1)); slab (h, Fr ((0, -.020, .134), X, Y, Z), .018, .094, -.004, .004, 'plate', .006, .002, low=True, caps=(1, 1)); slab (M ('alu'), Fr ((0, -.026, .152), X, unit (A3 (0, 1, .16)), unit (A3 (0, -.16, 1))), .016, .090, -.0025, .0025, 'plate', .006, .0015, low=True, caps=(1, 1)); turned (h, Fr ((-.012, .012, .142), Y, Z, X), [(.006, 0), (.006, .024)], 'plate', 14, (1, 1))
	turned (h, Fr ((0, .012, .128), X, Z, Y), [(.009, 0), (.009, .030), (.0075, .034), (.0075, .046), (.013, .062), (.0115, .062), (.004, .050)], 'plate', 24, (1, 1)); q = Fr ((.016, .002, .112), Y, Z, X); turned (M ('alu'), q, [(.0115, 0), (.0115, .006), (.0100, .008)], 'plate', 24); turned (M ('white'), q, [(.0092, .0080), (.0090, .0083)], 'plate', 24); slab (M ('red'), Fr (q (.002, .002, .0084), q.x, q.y, q.z), .0012, .010, 0, .0004, 'plate', .0004, .0001)
	turned (M ('orange'), Fr ((-.010, -.012, .143), Y, Z, X), [(.0022, 0), (.0022, .024)], 'plate', 10, (1, 1)); tube (M ('orange'), [A3 (-.012, -.012 + .009 * math.cos (a), .134 + .009 * math.sin (a)) for a in np.arange (16) * math.pi / 8], .0013, 'plate', 6, closed=True)
	return [((0, 0, z), .0445) for z in (-.105, -.060, -.015, .030, .050)] + [((0, 0, .110), .022), ((0, .052, .128), .013), ((0, -.050, .140), .012)], .085, .15

# where each is kept: x along the rack from its middle, how it turns there (its z up the wall, y out of it) and what holds it
THINGS = [('pen', 'pen', pen, -.150, .0075), ('torch', 'torch', torch, -.095, .0205), ('tool', 'multitool', tool, -.030, .0120), ('tape', 'tape', tape, .046, .0145), ('drink', 'drink', drink, .130, .0165)]
FACE = .0105          # the rack's plate stands this far off the wall

def rack (M):
	"""a plate on the bulkhead: hook-and-loop patches, elastic straps over what it keeps, a title"""
	f = Fr (RACK, X, Y, Z); slab (M ('slate'), f, .400, .176, 0, .0085, 'plate', .014, .003, 3, 5); slab (M ('dark'), Fr (f (0, -.006, .0083), X, Y, Z), .380, .142, 0, .0012, 'plate', .009, .0006)
	bolts (M ('alu'), [f (a, b, .0085) for a in (-.191, .191) for b in (-.079, .079)], Z, .0042)
	for _, n, _, x, o in THINGS:
		w = {'pen': .022, 'torch': .034, 'multitool': .044, 'tape': .070, 'drink': .080}[n]; loops (M, 'Body', Fr (f (x, -.006, .0092), X, Y, Z), w * .9, .100)
		if n == 'tape': continue
		for v in ((-.044, .030) if n != 'drink' else (-.030,)):          # elastic: up from the plate, over the thing, down again
			h = {'pen': .0175, 'torch': .0400, 'multitool': .0235, 'drink': .0325}[n]; k = w / 2; q = smooth ([(-k - .004, .0095), (-k * .92, .013 + h * .25), (-k * .55, .0085 + h * .92), (0, .0105 + h), (k * .55, .0085 + h * .92), (k * .92, .013 + h * .25), (k + .004, .0095)], 5)
			solid (M ('strap'), [[f (x + a, v + e - .006, c + t) for e, t in ((-.006, 0), (.006, 0), (.006, .0012), (-.006, .0012))] for a, c in q], 'plate')
	q = f (.046, .034, .0092); bar (M ('alu'), q - Z * .001, q + Z * .032, .0001, .0001, Y) if 0 else tube (M ('alu'), smooth ([q, q + Z * .022, q + Z * .028 + Y * .003, q + Z * .030 + Y * .010], 5), .0032, 'plate', 12)          # (the tape hangs on a hook)

# on the ceiling: the hook the mascot hangs from, and what moves on the overhead pod (dgv_seat.py overhead): its lamps' glow, its outlets' shutters
HOOK, DOWN = A3 (.30, 1.372, 6.25), unit (A3 (0, -.84, -.55)); PZ = unit (A3 (0, -.95, -.30)); POD = Fr (A3 (0, 1.5018, 5.8501), X, unit (np.cross (PZ, X)), PZ); CORD = .035
def pod_lamp (s): return POD (s * .150, -.062, 0)
def pod_vent (s): return POD (s * .150, .058, 0)
def ceiling (M):
	u = X; g = Fr (HOOK, u, np.cross (DOWN, u), DOWN); turned (M ('alu'), g, [(.0085, -.002), (.0085, .0012), (.0075, .0022), (.0030, .0024), (.0024, .0060)], 'plate', 24); c = g (0, 0, .0092); tube (M ('alu'), [c + (X * math.cos (a) + DOWN * math.sin (a)) * .0036 for a in np.arange (18) * math.pi / 9], .0011, 'plate', 8, closed=True)
	for s, n in ((-1, 'L'), (1, 'R')):
		q = Fr (pod_lamp (s), POD.x, POD.y, POD.z); turned (M ('night', 'Lamp' + n), q, [(.0190, .0004), (.0176, .0062), (.0106, .0082), (.002, .0087)], 'plate', 28, (0, 1)); turned (M ('casedark', 'Dead' + n), q, [(.0190, .0004), (.0176, .0062), (.0106, .0082), (.002, .0087)], 'plate', 28, (0, 1))
		d = unit (POD.z - POD.y * .35 - POD.x * s * .25); e = Fr (pod_vent (s) + POD.z * .004, unit (np.cross (POD.y, d)), unit (np.cross (d, np.cross (POD.y, d))), d); turned (M ('dark', 'Shut' + n), e, [(.0178, .0070), (.0176, .0128), (.0150, .0137), (.0060, .0139), (.0052, .0130), (.001, .0130)], 'plate', 28, (0, 1))
def cord (M): tube (M ('strap'), [Y * -CORD * t for t in (0, .25, .5, .75, 1)], .0009, 'plate', 8)

def main ():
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
