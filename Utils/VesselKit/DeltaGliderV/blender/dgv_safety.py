# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""What the cabin has for a bad day: the fuse panel over the airlock's door, two more access panels, the overhead boxes with the oxygen
masks, the extinguisher's bracket. Meshes/DeltaGliderV/dgvp_safety.msh, dgvp_safety_mod.msh (the living module's access panel),
loose_mask.msh, loose_maskrim.msh (a worn mask's edge, as the eye sees it), loose_leak.msh, loose_patch.msh, loose_hose.msh, dgvp_smoke.msh, and
Src/Vessel/DeltaGliderV/DgvSafetyMesh.h. The extinguisher itself is a loose thing: dgv_loose.py.

    blender -b --factory-startup -P dgv_safety.py

In the vessel's frame, metres; the small things in their own. Lettering, smoke: dgv_safety_paint.py."""

import math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE)
import dgv_payloads as D
from dgv_payloads import *
from dgv_safety_paint import LABEL, LW, LH, SMOKE, MIST, FLAME
D.MATS.update ({'safety': ((1, 1, 1), .1, 12, 0, 'dgvl_safety', None), 'ledg': ((.05, .3, .1), .2, 30, (.10, .95, .30, 1), None, None), 'ledr': ((.4, .05, .03), .2, 30, (1.0, .10, .05, 1), None, None), 'fuse': ((.80, .74, .60), .5, 60, 0, 'dgvp_plate', .42),
	'cup': ((1.5, 1.02, .16), .25, 30, 0, 'dgvp_lining', .10), 'reservoir': ((.40, .44, .46), .35, 80, 0, None, None), 'silicone': ((.17, .18, .20), .25, 25, 0, 'dgvl_grip', .16), 'black': ((.01, .01, .012), .05, 8, 0, None, None), 'ice': ((1.6, 1.7, 1.8), .5, 60, 0, 'dgvp_lining', .05),
	'smoke': ((.62, .61, .60), 0, 1, 0, 'dgvl_smoke', None), 'mist': ((2.2, 2.3, 2.4), 0, 1, 0, 'dgvl_smoke', None), 'flame': ((0, 0, 0), 0, 1, 1, 'dgvl_flame', None)})
D.ALPHA.update (safety=.998, reservoir=.24, smoke=.97, mist=.96, flame=.95)
def tag (M, name, f, x, y, z, h, part='Body'): a, b, w, t = LABEL[name]; quad (M ('safety', part), Fr (f (x, y, z), f.x, f.y, f.z), h * w / t, h, (a / LW, b / LH, (a + w) / LW, (b + t) / LH), .0005)
MOVES = []
def move (part, opens, shuts, at, axis, deg, t): MOVES.append ((part, opens, shuts, at, axis, math.radians (deg), t)); return part

# ---------------------------------------------------------------- access panels: a tray on the wall, its door hinged at one side

def tray (M, f, w, h, d, part, title, right=False):
	"""f: x to its reader's right, z out of the wall. The door's hinge at the reader's left (right: right)"""
	g = M ('slate'); t = .007
	for x, y, a, b in ((0, h / 2 - t / 2, w, t), (0, -h / 2 + t / 2, w, t), (w / 2 - t / 2, 0, t, h - 2 * t + .001), (-w / 2 + t / 2, 0, t, h - 2 * t + .001)): slab (g, Fr (f (x, y, 0), f.x, f.y, f.z), a, b, 0, d, 'plate', .002, .001)
	slab (M ('casedark'), f, w - .004, h - .004, 0, .004, 'plate', .002, .001); s = 1 if right else -1; hx = s * (w / 2 - .001)
	move (part, 'Open the access panel', 'Close the access panel', f (hx, 0, d + .004), f.y, -118 if right else 118, .8)
	q = Fr (f (0, 0, d + .0008), f.x, f.y, f.z); slab (M ('slate', part), q, w + .004, h + .004, 0, .0075, 'plate', .006, .002, low=True, caps=(1, 1)); slab (M ('grey', part), Fr (q (0, 0, -.0006), f.x, f.y, f.z), w - .03, h - .03, 0, .0004, 'plate', .004, .0002, low=True, caps=(1, 1))
	for y in (-h * .32, h * .32): turned (M ('alu'), Fr (f (hx, y - .016, d + .004), f.z, f.x, f.y), [(.0042, 0), (.0042, .032)], 'plate', 14, (1, 1))
	D.latch (M, part, Fr (q (-s * (w / 2 - .022), 0, .0075), f.x, f.y, f.z), .010); n = max (3, int (w * .4 / .012)); x0 = -w * .02
	for i in range (n): slab (M ('dark', part), Fr (q (x0 + (i - (n - 1) / 2) * .012, -h * .20, .0072), f.x, f.y, f.z), .0060, h * .34, 0, .0010, 'plate', .0028, .0004)          # (louvres: the smoke finds its way out of them)
	tag (M, title, q, x0, h * .24, .0079, min (.020, w * .08), part); return q (x0, -h * .20, .012)
def loom (M, f, w, h, seed):
	"""what is behind a panel: boxes, bundles of cable with their ties"""
	r = np.random.default_rng (seed); slab (M ('alu'), Fr (f (-w * .22, h * .12, .004), f.x, f.y, f.z), w * .36, h * .40, 0, .020, 'plate', .003, .001); bolts (M ('dark'), [f (-w * .22 + a * w * .15, h * .12 + b * h * .16, .024) for a in (-1, 1) for b in (-1, 1)], f.z, .0026); slab (M ('grey'), Fr (f (w * .24, -h * .16, .004), f.x, f.y, f.z), w * .28, h * .34, 0, .016, 'plate', .003, .001)
	for k, c in enumerate (('orange', 'white', 'blue', 'dark', 'red', 'orange', 'white')):
		o = (k - 3) * .0052; tube (M (c), smooth ([f (-w * .42, -h * .30 + o, .010), f (-w * .10, -h * .28 + o + r.uniform (-.002, .002), .013), f (w * .04 + o, h * .05 + o, .017), f (w * .12 + o, h * .30, .013), f (w * .13 + o, h * .44, .010)], 6), .0023, 'plate', 6)
	for t in ((-.27, -.29), (.125, .33)): slab (M ('dark'), Fr (f (w * t[0], h * t[1], .008), f.x, f.y, f.z), .006 if t[0] < 0 else .044, .044 if t[0] < 0 else .006, 0, .0085, 'plate', .002, .001)

FUSES = ('lamps', 'fan', 'heater', 'gas', 'module', 'display'); PANEL = Fr (A3 (0, 1.435, 3.902), -X, Y, Z); FW, FH, FD = .430, .205, .046
FX = [-.170 + .047 * i for i in range (6)]; SX = [.128 + .020 * i for i in range (4)]
def fuse (M, part, f, l=.052):
	"""a cartridge: a ceramic tube between two caps"""
	turned (M ('fuse', part), f, [(.0074, -l / 2 + .010), (.0074, l / 2 - .010)], 'plate', 20); [turned (M ('alu', part), Fr (f (0, 0, s * (l / 2 - .012)), f.x, f.y * s, f.z * s), [(.0085, 0), (.0085, .0110), (.0072, .0124)], 'plate', 20, (1, 1)) for s in (1, -1)]
def fuses (M):
	f = PANEL; vent = tray (M, f, FW, FH, FD, 'Access1', 'fuses'); q = Fr (f (0, 0, .004), f.x, f.y, f.z); at = []
	slab (M ('grey'), q, FW - .02, FH - .02, 0, .003, 'plate', .003, .001); tag (M, 'fuse_title', q, -.052, .080, .0032, .012); tag (M, 'spares', q, .158, .080, .0032, .010)
	for i, x in enumerate (FX):
		tag (M, FUSES[i], q, x, .057, .0032, .0125)
		for s in (1, -1): slab (M ('dark'), Fr (q (x, .008 + s * .023, .003), f.x, f.y, f.z), .024, .016, 0, .008, 'plate', .002, .001); [slab (M ('alu'), Fr (q (x + a * .0088, .008 + s * .023, .010), f.x, f.y, f.z), .0014, .010, 0, .012, 'plate', .0005, .0004) for a in (1, -1)]
		fuse (M, 'Fuse%d' % i, Fr (q (x, .008, .0195), f.z, f.x, f.y)); at.append (q (x, .008, .0195)); l = Fr (q (x, -.052, .003), f.x, f.y, f.z); turned (M ('dark'), l, [(.0068, 0), (.0068, .0030), (.0052, .0034)], 'plate', 20)
		for part, m in (('Good%d' % i, 'ledg'), ('Bad%d' % i, 'ledr')): turned (M (m, part), Fr (q (x, -.052, .0062), f.x, f.y, f.z), [(.0050, 0), (.0040, .0024), (.0015, .0034)], 'plate', 16)
		turned (M ('casedark', 'Dark%d' % i), Fr (q (x, -.052, .0062), f.x, f.y, f.z), [(.0050, 0), (.0040, .0024), (.0015, .0034)], 'plate', 16)
	slab (M ('dark'), Fr (q (.158, 0, .0025), f.x, f.y, f.z), .086, .130, 0, .006, 'plate', .004, .001)
	for i, x in enumerate (SX): fuse (M, 'Spare%d' % i, Fr (q (x, .008, .0165), f.z, f.x, f.y))
	return at, vent

EXT = A3 (.970, .985, 3.909); BOX = Fr (A3 (0, 1.668, 4.55), X, -Z, -Y); BW, BL, BD = .360, .250, .044; DOWN = unit (A3 (0, -.84, -.55)); PBOX = Fr (A3 (-.300, 1.372, 6.25), X, unit (np.cross (X, DOWN)), DOWN); PW, PL, PD = .150, .120, .040
def bracket (M):
	f = Fr (EXT, -X, Y, Z); slab (M ('slate'), f, .130, .370, 0, .0085, 'plate', .010, .003, 3, 5); bolts (M ('alu'), [f (a, b, .0085) for a in (-.054, .054) for b in (-.174, .174)], Z, .0038); tag (M, 'ext', Fr (f (0, .150, .0088), f.x, f.y, f.z), 0, 0, 0, .028)
	for y in (-.075, .045):
		slab (M ('alu'), Fr (f (0, y, .008), f.x, f.y, f.z), .060, .020, 0, .006, 'plate', .002, .001)
		for s in (1, -1): solid (M ('alu'), [[f (s * a, y + e, c) + (f.x * s * u + f.z * v) for e, u, v in ((-.008, 0, 0), (.008, 0, 0), (.008, .0016, .0004), (-.008, .0016, .0004))] for a, c in smooth ([(.028, .012), (.046, .026), (.0520, .052), (.0490, .074), (.0535, .082)], 4)], 'plate')          # (spring clips)
def boxes (M):
	"""the mask boxes: over the passengers, two flaps that fall open; the pilot's own, beside the overhead pod"""
	def shell (f, w, l, d):
		t = .006
		for x, y, a, b in ((0, l / 2 - t / 2, w, t), (0, -l / 2 + t / 2, w, t), (w / 2 - t / 2, 0, t, l - 2 * t + .001), (-w / 2 + t / 2, 0, t, l - 2 * t + .001)): slab (M ('grey'), Fr (f (x, y, -.02), f.x, f.y, f.z), a, b, 0, d + .02, 'plate', .002, .001)
		slab (M ('dark'), f, w - .008, l - .008, -.018, .002, 'plate', .002, .001)
	f = BOX; shell (f, BW, BL, BD)
	for s, n in ((-1, 'MasksL'), (1, 'MasksR')):
		move (n, 'Let the oxygen masks down', 'Stow the oxygen masks', f (s * BW / 2, 0, BD + .002), Z, 105 * s, .35); q = Fr (f (s * BW / 4, 0, BD + .0008), f.x, f.y, f.z); slab (M ('locker', n), q, BW / 2 - .002, BL + .003, 0, .006, 'plate', .006, .0025, low=True, caps=(1, 1)); tag (M, 'oxygen', q, 0, .02, .0062, .030, n); D.latch (M, n, Fr (q (-s * (BW / 4 - .020), -.075, .006), f.x, f.y, f.z), .008)
	f = PBOX; shell (f, PW, PL, PD); move ('MaskP', 'Let the oxygen mask down', 'Stow the oxygen mask', f (0, -PL / 2, PD + .002), -X, 105, .35)
	q = Fr (f (0, 0, PD + .0008), f.x, f.y, f.z); slab (M ('locker', 'MaskP'), q, PW + .003, PL + .003, 0, .006, 'plate', .006, .0025, low=True, caps=(1, 1)); tag (M, 'oxygen', q, 0, -.012, .0062, .022, 'MaskP'); D.latch (M, 'MaskP', Fr (q (0, .040, .006), f.x, f.y, f.z), .007)
	return [BOX (x, y, BD - .012) for x in (-.095, .095) for y in (-.060, .060)] + [PBOX (0, 0, PD - .012)]

# ---------------------------------------------------------------- small things

EYE = A3 (0, .062, .004)
def mask (M):
	"""an oxygen mask: a yellow cup (its open side along -z, to the face), elastic, the reservoir bag under it; it hangs by EYE"""
	n = 28; ring = lambda a, b, z, y=0.0: [A3 (a * math.cos (t), b * math.sin (t) * (1 - .10 * math.sin (t)) + y, z) for t in np.arange (n) * 2 * math.pi / n]
	solid (M ('cup'), [ring (.0430, .0500, -.030), ring (.0425, .0495, -.010), ring (.0385, .0440, .012), ring (.0270, .0300, .026), ring (.0130, .0130, .031)], 'plate', (0, 1)); solid (M ('cup'), [ring (.0130, .0130, .029), ring (.0250, .0280, .024), ring (.0365, .0420, .011), ring (.0405, .0475, -.010), ring (.0410, .0480, -.030)], 'plate', (1, 0)); tube (M ('silicone'), ring (.0425, .0495, -.031), .0040, 'plate', 8, closed=True)
	turned (M ('white'), Fr ((0, 0, .029), X, Y, Z), [(.0130, 0), (.0130, .010), (.0100, .012)], 'plate', 22); tube (M ('reservoir'), smooth ([(0, -.004, .040), (0, -.030, .046), (0, -.052, .040)], 5), .0045, 'plate', 10); Pad (Fr (A3 (0, -.098, .034), X, Y, Z), .056, .090, .012, m=4, e=2.2).make (M ('reservoir'), None, 11, 13); Pad (Fr (A3 (0, -.098, .034), -X, Y, -Z), .056, .090, .012, m=4, e=2.2).make (M ('reservoir'), None, 11, 13)
	tube (M ('reservoir'), smooth ([(0, .004, .040), (.004, .034, .040), tuple (EYE)], 6), .0032, 'plate', 8); tube (M ('strap'), smooth ([(.044, .006, -.018), (.066, .012, -.060), (.030, .018, -.108), (-.030, .018, -.108), (-.066, .012, -.060), (-.044, .006, -.018)], 6), .0022, 'plate', 6)
	return [((0, 0, 0), .044), ((0, -.098, .034), .026), ((0, -.060, .036), .014)], .05, .18
def maskrim (M):
	"""the worn mask, as far as its wearer sees it: x right, y up, z ahead; its upper edge's middle at 0"""
	p = lambda t, y, z: A3 (.115 * t, y - .030 * abs (t) ** 1.7 + .008 * math.exp (-(t / .30) ** 2), z - .070 * t * t)
	T = np.linspace (-1, 1, 41); solid (M ('cup'), [[p (t, y, z) for y, z in ((-.006, .002), (-.006, .012), (-.014, .024), (-.030, .034), (-.060, .044), (-.060, -.004))] for t in T], 'plate'); tube (M ('silicone'), [p (t, -.004, .002) for t in T], .0055, 'plate', 10); turned (M ('white'), Fr (A3 (0, -.030, .028), X, unit (A3 (0, 1, .5)), unit (A3 (0, .5, 1))), [(.020, 0), (.020, .012), (.016, .015)], 'plate', 26); turned (M ('orange'), Fr (A3 (0, -.030, .028), X, unit (A3 (0, 1, .5)), unit (A3 (0, .5, 1))), [(.0215, .003), (.0215, .007)], 'plate', 26)
def leak (M):
	"""a hole a grain of dust has made: z out of the wall"""
	r = np.random.default_rng (11); turned (M ('black'), Fr ((0, 0, .0006), X, Y, Z), [(.0032, 0), (.0002, .0002)], 'plate', 14); turned (M ('alu'), Fr ((0, 0, 0), X, Y, Z), [(.0075, 0), (.0056, .0016), (.0036, .0014), (.0030, .0004)], 'plate', 17, (0, 0))
	for i in range (11): a = i * 2 * math.pi / 11 + r.uniform (-.2, .2); l = r.uniform (.010, .021); u = A3 (math.cos (a), math.sin (a), 0); w = A3 (-u[1], u[0], 0); solid (M ('alu' if i % 3 else 'dark'), [[u * .005 + w * s * .0011 + Z * z for s, z in ((-1, 0), (0, .0013), (1, 0))], [u * l + w * s * .0002 + Z * z for s, z in ((-1, 0), (0, .0003), (1, 0))]], 'plate')
	for i in range (46): a, q = r.uniform (0, 2 * math.pi), r.uniform (.007, .024); s = r.uniform (.0006, .0017) * (1.3 - q * 25); s = max (s, .0005); box (M ('ice'), A3 (q * math.cos (a) - s, q * math.sin (a) - s, -.0002), A3 (q * math.cos (a) + s, q * math.sin (a) + s, s * 1.5), s * .4, s * .4)
def patch (M):
	for a, k in ((.10, 0), (.10 + math.pi / 2, 1)): u = A3 (math.cos (a), math.sin (a), 0); v = np.cross (Z, u); f = Fr (Z * .0014 * k, u, v, Z); P = [[f (x, y + .0006 * math.sin (x * 900), .0009 + .0014 * math.exp (-((x * x + y * y) / .00012)) + .0004 * math.sin (x * 230 + k) * math.sin (y * 190)) for x in np.linspace (-.047, .047, 25)] for y in np.linspace (-.024, .024, 13)]; grid (M ('grey'), P, 'plate', Z)
RINGS, SIDES, HOSE = 17, 7, .0032
def hose (M):
	"""a mask's hose, straight and a metre long: the ship bends it (DgvSafety). A corner's ring is its -y x (RINGS - 1)"""
	turned (M ('silicone'), Fr ((0, 0, 0), X, Z, -Y), [(HOSE, k / (RINGS - 1)) for k in range (RINGS)], 'plate', SIDES)
def smoke (M):
	"""quads for the ship to lay out itself (DgvSafety): the number of one and its corner are in where it is written; they span the cabin, for its bounds"""
	for m, n in (('smoke', SMOKE), ('mist', MIST), ('flame', FLAME)):
		g = M (m, m.capitalize ()); g.uvq = {}
		for i in range (n):
			k = len (g.v); g.v += [(-1.75 + .125 * i, 1.7 if c & 1 else -.5, 8.5 if c & 2 else -.2) for c in range (4)]
			for c in range (4): g.uvq[k + c] = (c & 1, c >> 1)
			g.f.append (([k, k + 2, k + 3, k + 1], 1, 0, 0))

def main ():
	v = lambda q: '{%s}' % ', '.join ('%.4f' % float (a) for a in q); up = lambda n: os.path.join ('..', n)
	M = D.Mesh ('safety'); at, vent1 = fuses (M); f2 = Fr (A3 (-.970, 1.020, 3.909), -X, Y, Z); vent2 = tray (M, f2, .170, .260, .034, 'Access2', 'access2', True); loom (M, f2, .150, .240, 3); bracket (M); hooks = boxes (M); n1 = len (MOVES); ids, _, _ = D.export (M, up ('dgvp_safety'), A3 (0, 0, 0), True)
	M = D.Mesh ('safety_mod'); f3 = Fr (A3 (0, .385, -.020), -X, Y, Z); vent3 = tray (M, f3, .340, .180, .034, 'Access3', 'access3'); loom (M, f3, .320, .160, 8); idm, _, _ = D.export (M, up ('dgvp_safety_mod'), A3 (0, 0, 0), True)
	small = {}
	for n, fn in (('mask', mask), ('maskrim', maskrim), ('leak', leak), ('patch', patch), ('hose', hose)): M = D.Mesh (n); small[n] = fn (M); D.export (M, up ('loose_' + n), A3 (0, 0, 0), True)
	M = D.Mesh ('smoke'); smoke (M); ids_s, _, _ = D.export (M, up ('dgvp_smoke'), A3 (0, 0, 0), True)
	parts = lambda d: {p: [i for k, i in d.items () if k.split ('_')[0] == p] for p in {k.split ('_')[0] for k in d}}; P, Q = parts (ids), parts (idm); own = {m[0] for m in MOVES}; shown = lambda p: any (p.startswith (k) for k in ('Fuse', 'Good', 'Bad', 'Dark', 'Spare')); arr = lambda l: '{%s}' % ', '.join (map (str, sorted (l)))
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The cabin's fuse and access panels, mask boxes and the extinguisher's bracket (Meshes/DeltaGliderV/dgvp_safety.msh, the living", '// module\'s panel: dgvp_safety_mod.msh), in the vessel\'s frame. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_safety.py. Do not edit by hand.', '', '#pragma once', '#include "DgvMove.h"', '#include "Loose.h"', '', 'namespace dgvsafety {', '']
	o += ['static UINT Body[] = %s, BodyMod[] = %s;' % (arr ([i for p, l in P.items () if p not in own and not shown (p) for i in l]), arr ([i for p, l in Q.items () if p not in own for i in l])), 'const UINT NBody = sizeof Body / sizeof *Body, NBodyMod = sizeof BodyMod / sizeof *BodyMod;']
	for p, *_ in MOVES: o.append ('static UINT %s[] = %s;' % (p, arr ((P if p in P else Q)[p])))
	row = lambda m: '	{"%s", "%s", "%s", %s, sizeof %s / sizeof *%s, 1, %s, %s, %.5f, %.2f, -1},' % (m[0], m[1], m[2], m[0], m[0], m[0], v (m[3]), v (m[4]), m[5], m[6])
	o += ['', '// what opens (DgvMove.h); the last: in the living module', 'const dgvmove::Move MOVE[] = {'] + [row (m) for m in MOVES] + ['};', 'enum { %s, NMOVE };' % ', '.join (m[0].upper () for m in MOVES), '']
	o += ['// the fuse panel: each fuse, its lamp green, red, dark; the spares', 'const int NFUSE = 6, NSPARE = 4;'] + ['inline const std::vector<unsigned> %s[%d] = {%s};' % (k.upper (), n, ', '.join (arr (P['%s%d' % (k, i)]) for i in range (n))) for k, n in (('Fuse', 6), ('Good', 6), ('Bad', 6), ('Dark', 6), ('Spare', 4))]
	o += ['const person::Vec FUSE_AT[NFUSE] = {%s};' % ', '.join (map (v, at)), '', '// the louvres of the three access panels: where smoke comes out', 'const person::Vec VENT[3] = {%s, %s, %s};' % (v (vent1), v (vent2), v (vent3)), '', '// the masks: four over the passengers, the pilot\'s; they hang from here, by their own point', 'const int NMASK = 5;', 'const person::Vec MASK_HOOK[NMASK] = {%s}, MASK_EYE = %s;' % (', '.join (map (v, hooks)), v (EYE))]
	b, gy, bo = small['mask']; o += ['inline const std::vector<person::Ball> MASK_SHAPE = {%s};' % ', '.join ('{%s, %.4f}' % (v (c), r) for c, r in b), 'const double MASK_GYR = %.3f, MASK_BOUNCE = %.2f, HOSE_R = %.4f;' % (gy, bo, HOSE), 'const int HOSE_RINGS = %d;' % RINGS, '', '// dgvp_smoke.msh: groups and how many quads; a vertex x = -1.75 + 0.125 i, y > 0: right, z > 0: down', 'const unsigned G_SMOKE = %d, G_MIST = %d, G_FLAME = %d;' % tuple (ids_s[k] for k in ('Smoke_smoke', 'Mist_mist', 'Flame_flame')), 'const int NQ[3] = {%d, %d, %d};' % (SMOKE, MIST, FLAME), '', '} // namespace dgvsafety', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvSafetyMesh.h'), 'w').write ('\n'.join (o))
if __name__ == '__main__': main ()
