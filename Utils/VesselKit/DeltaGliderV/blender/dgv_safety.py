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
D.MATS.update ({'safety': ((1, 1, 1), .1, 12, 0, 'dgvl_safety', None), 'ledg': ((.05, .3, .1), .2, 30, (.10, .95, .30, 1), None, None), 'ledr': ((.4, .05, .03), .2, 30, (1.0, .10, .05, 1), None, None), 'fuse': T ('poly', '#d9cfae', .2, .4, 50),
	'cup': T ('poly', '#d9a02a', .25, .25, 30), 'reservoir': ((.40, .44, .46), .35, 80, 0, None, None), 'silicone': T ('poly', '#3a3d42', .2, .25, 25), 'black': ((.01, .01, .012), .05, 8, 0, None, None), 'ice': T ('poly', '#e8eef2', .2, .5, 60),
	'smoke': ((.62, .61, .60), 0, 1, 0, 'dgvl_smoke', None), 'mist': ((2.2, 2.3, 2.4), 0, 1, 0, 'dgvl_smoke', None), 'flame': ((0, 0, 0), 0, 1, 1, 'dgvl_flame', None)})
D.ALPHA.update (safety=.998, reservoir=.24, smoke=.97, mist=.96, flame=.95)
def tag (M, name, f, x, y, z, h, part='Body'): a, b, w, t = LABEL[name]; quad (M ('safety', part), Fr (f (x, y, z), f.x, f.y, f.z), h * w / t, h, (a / LW, b / LH, (a + w) / LW, (b + t) / LH), .0005)
MOVES = []
def move (part, opens, shuts, at, axis, deg, t): MOVES.append ((part, opens, shuts, at, axis, math.radians (deg), t)); return part

# ---------------------------------------------------------------- access panels: a tray on the wall, its door hinged at one side

def frame_ (M, f, w, l, z0, z1, t=.007, mat='slate', floor='casedark', fz=.0):
	"""a box let into a wall: its rim turned over, a seal in it, the floor"""
	hoop (M (mat), f, w, l, .007, [(0, z0), (0, z1 - .0012), (.0012, z1), (t - .0012, z1), (t, z1 - .0012), (t, z0)], 4); hoop (M ('rubber'), f, w - 2 * t + .0016, l - 2 * t + .0016, .005, [(0, z1 - .010), (0, z1 - .0008), (.0010, z1 + .0004), (.0026, z1 + .0004), (.0034, z1 - .0010), (.0034, z1 - .010)], 4); slab (M (floor), f, w - .006, l - .006, fz, fz + .004, 'plate', .003, .0008, 1, 2)
def hinge (M, part, p, axis, z, L, r=.0040, n=5):
	"""a piano hinge's knuckles along `axis` from p on: by turns the door's and the wall's"""
	axis = unit (axis); u = unit (np.cross (axis, z)); [turned (M ('milled', part if i % 2 else 'Body'), Fr (p + axis * (L * i / n), u, np.cross (axis, u), axis), [(r * .86, .0002), (r, .0009), (r, L / n - .0004)], 'plate', 12, (0, 1)) for i in range (n)]
def door (M, part, q, w, h, t=.0075, mat='slate', placard=None, turn=1):
	"""a pressed door: its rim, a stiffened inner face with a placard; q: its middle, at its back"""
	slab (M (mat, part), q, w, h, 0, t, 'plate', .007, .0018, 2, 5, low=True, caps=(1, 1)); b = Fr (q (0, 0, 0), -q.x, q.y, -q.z); m = min (w, h); hoop (M ('grey', part), b, w - .016, h - .016, .008, [(0, -.0002), (.0010, .0016), (.0050, .0016), (.0064, .0004), (.0066, -.0002)], 4)
	if m > .10: [hoop (M ('grey', part), on (b, x * w * .5, y * h * .5), w * .34, h * .30, .012, [(0, -.0002), (.0012, .0014), (.0040, .0014), (.0052, -.0002)], 5) for x, y in ((.44, .40), (-.44, .40), (.44, -.40), (-.44, -.40))] if placard is None else None
	fast (M, [b (x, y, .0002) for x, y in frame_line (w, h, .0045, .085)], b.z, 'rivet', .0044, part=part, up=q.y)
	if placard: a = min (w * .62, .150); k = LABELS[placard]; ph = a * k[3] / k[2]; slab (M ('polyw', part), b, a + .008, ph + .008, 0, .0010, 'plate', .003, .0003, 1, 3); print_ (M, placard, b, 0, 0, .0010, a, part); fast (M, [b (s * (a / 2 + .001), 0, .0012) for s in (1, -1)], b.z, 'rivet', .0036, part=part, up=q.y); strip (M, 'chips', b (-w * .46, -h / 2 + .006, .0), b (w * .46, -h / 2 + .006, .0), q.y, b.z, .008, part)

def tray (M, f, w, h, d, part, title, right=False):
	"""f: x to its reader's right, z out of the wall. The door's hinge at the reader's left (right: right)"""
	frame_ (M, f, w, h, 0, d); fast (M, [f (x, y, d) for x, y in frame_line (w, h, .0036, .11)], f.z, 'torx', .0050, up=f.y); s = 1 if right else -1; hx = s * (w / 2 - .001)
	move (part, 'Open the access panel', 'Close the access panel', f (hx, 0, d + .004), f.y, -118 if right else 118, .8)
	q = Fr (f (0, 0, d + .0008), f.x, f.y, f.z); door (M, part, q, w + .004, h + .004, placard='access'); hinge (M, part, f (hx, -h * .40, d + .004), f.y, f.z, h * .80, n=9)
	l = Fr (q (-s * (w / 2 - .022), 0, .0075), f.x, f.y, f.z); latch (M, part, l, .010); [latch (M, part, on (l, 0, y), .0062) for y in (-h * .38, h * .38)]; x0 = -w * .02; grille (M, on (q, x0, -h * .20, .0055), min (w * .52, .30), h * .42, part, 'louv', 'dark', .0044)          # (louvres: the smoke finds its way out of them)
	tag (M, title, q, x0, h * .24, .0079, min (.020, w * .08), part); piece (M, 'smudge1', on (q, -s * w * .28, .01, .0077), w * .34, h * .5, part); return q (x0, -h * .20, .012)
def loom (M, f, w, h, seed):
	"""what is behind a panel: a controller with its plugs, a terminal block, bundles of cable tied to the wall, a breaker"""
	r = np.random.default_rng (seed); b = Fr (f (-w * .22, h * .16, .004), f.x, f.y, f.z); a, c = w * .40, h * .42; slab (M ('anod'), b, a, c, 0, .0165, 'plate', .003, .0012, 2, 3); fast (M, [b (x, y, .0165) for x, y in frame_line (a, c, .0055, .2)], f.z, 'torx', .0052, up=f.y); k = min (a * .8, .055); print_ (M, ('power', 'data')[seed % 2], b, 0, c * .14, .0165, k * .8)
	P = [b ((i - 1) * a * .29, -c * .28, .0165) for i in range (3)]; pr = min (.0056, a * .10); [plug (M, Fr (p, f.x, f.y, f.z), pr, 'dark') for p in P]
	t = Fr (f (w * .27, -h * .20, .004), f.x, f.y, f.z); tw, th = w * .30, h * .36; slab (M ('polyw'), t, tw, th, 0, .0100, 'plate', .002, .0008, 1, 2); n = 6
	for i in range (n): e = on (t, (i - (n - 1) / 2) * tw * .155, 0, .0098); slab (M ('milled'), e, tw * .105, th * .70, 0, .0016, 'plate', .0008, .0003, 1, 1); fast (M, [e (0, v * th * .22, .0016) for v in (1, -1)], f.z, 'slot', tw * .085, up=f.y)
	for i, p in enumerate (P):          # from each plug a sleeved bundle, over the ties to the terminals; single wires fan out at its end
		o = (i - 1) * .0062; e0 = p + f.z * .010; S_ = [p + f.z * .006, e0 + f.z * .003, e0 - f.y * h * .10 + f.z * .001 + f.x * o * .4, f (-w * .06 + o, -h * .30 + o * .6, .0125), f (w * .06, -h * .43 + (i - 1) * .0052, .0115)]; tube (M ('rubber'), smooth (S_, 7), .0026, 'plate', 9); turned (M ('dark'), Fr (S_[-1], f.y, f.z, f.x), [(.0026, -.004), (.0031, -.0035), (.0031, .0035), (.0022, .005)], 'plate', 12, (1, 1))
		for j in range (2): m = i * 2 + j; q = t ((m - (n - 1) / 2) * tw * .155, -th * .30, .0112); c_ = ('white', 'orange', 'blue', 'red', 'white', 'yellow')[m]; tube (M (c_), smooth ([S_[-1] + f.x * .003, S_[-1] + f.x * (.010 + .004 * j) + f.z * r.uniform (0, .003), q - f.y * th * .22 + f.z * .002, q], 6), .00105, 'plate', 7); turned (M ('milled'), Fr (q - f.y * .001, f.x, f.z, -f.y), [(.0013, -.003), (.0016, 0), (.0016, .005), (.0011, .0055)], 'plate', 9, (1, 1))
	B = smooth ([f (-w * .44, h * .44, .008), f (-w * .02, h * .46, .010), f (w * .20, h * .38, .012), f (w * .27, h * .20, .012), f (w * .27, h * .06, .0110), f (w * .27, -h * .03, .0095)], 6)          # a bundle along the top: seven wires laid together, ties
	for j in range (7): g = j * 2 * math.pi / 6; o = (f.y * math.cos (g) + f.z * math.sin (g)) * (.0025 if j < 6 else 0); tube (M (('white', 'orange', 'white', 'blue', 'white', 'red', 'white')[j]), [p + o + f.x * .35 * (o @ f.y) for p in B], .00125, 'plate', 7)
	for i in (3, 9, 16, 23):
		if i + 1 < len (B): u = unit (B[i + 1] - B[i]); v = unit (np.cross (u, f.z)); tube (M ('dark'), [B[i] + v * .0044 * math.cos (g) + f.z * .0044 * math.sin (g) for g in np.arange (10) * math.pi / 5], .0007, 'plate', 5, closed=True); slab (M ('dark'), Fr (B[i] + f.z * .0040, u, v, f.z), .0034, .0030, 0, .0018, 'plate', .0006, .0003, 1, 1)
	strip (M, 'dust', f (-w * .47, -h * .46, .0043), f (w * .47, -h * .46, .0043), f.y, f.z, h * .10)

FUSES = ('lamps', 'fan', 'heater', 'gas', 'module', 'display'); PANEL = Fr (A3 (0, 1.435, 3.902), -X, Y, Z); FW, FH, FD = .430, .205, .046
FX = [-.170 + .047 * i for i in range (6)]; SX = [.128 + .020 * i for i in range (4)]
def fuse (M, part, f, l=.052):
	"""a cartridge: a ceramic tube between two caps, its rating printed on it"""
	turned (M ('fuse', part), f, [(.0074, -l / 2 + .010), (.0074, l / 2 - .010)], 'plate', 24, (0, 0)); q = f.y if abs (f.y @ Z) > .5 else f.x; wrap (M, 'fuse', f, .0074, 0, .0125, part, math.atan2 (Z @ f.y, Z @ f.x), 7)
	for s in (1, -1): c = Fr (f (0, 0, s * (l / 2 - .012)), f.x, f.y * s, f.z * s); turned (M ('milled', part), c, [(.0075, -.0002), (.0086, .0006), (.0083, .0018), (.0083, .0098), (.0072, .0114), (.0028, .0118), (0, .0125)], 'plate', 20, (0, 0))
def fuses (M):
	f = PANEL; vent = tray (M, f, FW, FH, FD, 'Access1', 'fuses'); q = Fr (f (0, 0, .004), f.x, f.y, f.z); at = []; dome = [(.0050, 0), (.0049, .0008), (.0041, .0024), (.0024, .0034), (0, .0037)]
	slab (M ('grey'), q, FW - .018, FH - .018, 0, .003, 'plate', .003, .0008, 2, 2); fast (M, [q (x, y, .003) for x, y in frame_line (FW - .018, FH - .018, .007, .20)], f.z, 'dzus', .0088, up=f.y); tag (M, 'fuse_title', q, -.0525, .0765, .0032, .0105); tag (M, 'spares', q, .158, .080, .0032, .010)
	for x in (-.1935, .0885): slab (M ('dark'), on (q, x, .008, .0029), .0012, .110, 0, .0006, 'plate', .0004, .0002, 1, 1)
	for i, x in enumerate (FX):
		tag (M, FUSES[i], q, x, .057, .0032, .0125); slab (M ('dark'), on (q, x, .008, .003), .026, .068, 0, .0042, 'plate', .003, .0010, 1, 3)
		for s in (1, -1):          # a holder: its foot, two springs that clasp the cap, a screw with the wire's lug under it
			c = on (q, x, .008 + s * .023, .003); slab (M ('milled'), on (c, 0, 0, .0040), .0165, .0100, 0, .0014, 'plate', .001, .0004, 1, 1)
			for a in (1, -1): solid (M ('milled'), [[c (a * u, v, z) for u, v in ((r_, -.0045), (r_ + .0009, -.0045), (r_ + .0009, .0045), (r_, .0045))] for r_, z in ((.0050, .0052), (.0078, .0068), (.0088, .0110), (.0087, .0160), (.0076, .0212), (.0088, .0238))], 'plate')
			fast (M, [c (0, s * .0085, .0042)], f.z, 'slot', .0062, up=f.y)
		fuse (M, 'Fuse%d' % i, Fr (q (x, .008, .0195), f.z, f.x, f.y)); at.append (q (x, .008, .0195)); l = Fr (q (x, -.052, .003), f.x, f.y, f.z); turned (M ('anodark'), l, [(.0088, 0), (.0088, .0010), (.0080, .0018), (.0072, .0030), (.0062, .0034), (.0052, .0032)], 'plate', 28, (0, 0)); turned (M ('dark'), l, [(.0054, .0026), (.0010, .0026)], 'plate', 16)
		for part, m in (('Good%d' % i, 'ledg'), ('Bad%d' % i, 'ledr'), ('Dark%d' % i, 'casedark')): turned (M (m, part), Fr (q (x, -.052, .0058), f.x, f.y, f.z), dome, 'plate', 20, (0, 0))
	b = on (q, .158, 0, .0025); slab (M ('dark'), b, .086, .130, 0, .0060, 'plate', .004, .0012, 2, 4); hoop (M ('dark'), b, .086, .130, .004, [(0, .004), (0, .0095), (.0010, .0105), (.0028, .0105), (.0036, .0095), (.0036, .005)], 3); ribbon (M ('strap'), [b (-.042, .008 + .0, .0060), b (-.0405, .008, .0150), b (-.0345, .008, .0222), b (0, .008, .0236), b (.0345, .008, .0222), b (.0405, .008, .0150), b (.042, .008, .0060)], f.y, .0095, .0009)
	for i, x in enumerate (SX): slab (M ('rubber'), on (q, x, .008, .0080), .0150, .044, 0, .0030, 'plate', .003, .0010, 1, 2); fuse (M, 'Spare%d' % i, Fr (q (x, .008, .0165), f.z, f.x, f.y))
	return at, vent

EXT = A3 (.970, .985, 3.909); BOX = Fr (A3 (0, 1.668, 4.55), X, -Z, -Y); BW, BL, BD = .360, .250, .044; DOWN = unit (A3 (0, -.84, -.55)); PBOX = Fr (A3 (-.300, 1.372, 6.25), X, unit (np.cross (X, DOWN)), DOWN); PW, PL, PD = .150, .120, .040
def bracket (M):
	f = Fr (EXT, -X, Y, Z); slab (M ('grey'), f, .130, .370, 0, .0080, 'plate', .010, .0022, 3, 6); fast (M, [f (a, b, .0080) for a in (-.055, .055) for b in (-.174, 0, .174)], Z, 'dzus', .0125); tag (M, 'ext', Fr (f (0, .150, .0082), f.x, f.y, f.z), 0, 0, 0, .028)
	slab (M ('rubber'), Fr (f (0, -.1535, .0075), f.x, f.z, -f.y), .064, .066, 0, .0050, 'plate', .010, .0016, 2, 4) if 0 else None; piece (M, 'scuff1', on (f, 0, -.12, .0081), .10, .06)
	for y in (-.088, .030):          # spring clips, rubber where they hold; over each a strap with an over-centre latch would hide the label: they do without
		slab (M ('milled'), Fr (f (0, y, .0078), f.x, f.y, f.z), .058, .024, 0, .0052, 'plate', .002, .0010, 1, 2); fast (M, [f (x, y, .0130) for x in (-.018, .018)], Z, 'torx', .0070)
		for s in (1, -1): c = smooth ([(.026, .0118), (.0415, .0190), (.0480, .032), (.0495, .052), (.0470, .068), (.0500, .0770), (.0545, .0810)], 5); ribbon (M ('milled'), [f (s * a, y, z) for a, z in c], f.y, .018, .0016); ribbon (M ('rubber'), [f (s * (a - .0016), y, z) for a, z in c[8:24]], f.y, .020, .0014)
def boxes (M):
	"""the mask boxes: over the passengers, two flaps that fall open; the pilot's own, beside the overhead pod"""
	def shell (f, w, l, d): frame_ (M, f, w, l, -.02, d, .006, 'polyw', 'grey', -.018); fast (M, [f (x, y, -.0140) for x, y in frame_line (w - .012, l - .012, .010, .16)], f.z, 'torx', .0066, up=f.y)
	def port (q): turned (M ('anod'), q, [(.0120, 0), (.0120, .0016), (.0104, .0024), (.0070, .0026), (.0070, .0080), (.0060, .0090), (.0036, .0090)], 'plate', 24); turned (M ('silicone'), q, [(.0042, .0080), (.0042, .0200), (.0034, .0205)], 'plate', 14)
	def flap (n, q, w, l): door (M, n, q, w, l, .0065, 'locker', 'maskbox'); hoop (M ('edge', n), q, w - .0006, l - .0006, .007, [(0, .0050), (.0004, .0068), (.0012, .0074), (.0040, .0074), (.0050, .0066), (.0052, .0058)], 4)
	f = BOX; shell (f, BW, BL, BD); slab (M ('polyw'), on (f, 0, 0, -.0185), .003, BL - .014, 0, BD + .012, 'plate', .001, .0004, 1, 1); [port (on (f, x, y, -.0140)) for x in (-.095, .095) for y in (-.092, .092)]
	for s in (1, -1): cable (M, 'silicone', [f (s * .095, -.092, -.0095), f (s * .140, -.060, -.0095), f (s * .140, .060, -.0095), f (s * .095, .092, -.0095)], .0030)
	for s, n in ((-1, 'MasksL'), (1, 'MasksR')):
		move (n, 'Let the oxygen masks down', 'Stow the oxygen masks', f (s * BW / 2, 0, BD + .002), Z, 105 * s, .35); q = Fr (f (s * BW / 4, 0, BD + .0008), f.x, f.y, f.z); flap (n, q, BW / 2 - .002, BL + .003); hinge (M, n, f (s * BW / 2, -BL * .40, BD + .002), f.y, f.z, BL * .80, .0030, 9); tag (M, 'oxygen', q, 0, .02, .0066, .030, n); latch (M, n, Fr (q (-s * (BW / 4 - .020), -.075, .0065), f.x, f.y, f.z), .0085); latch (M, n, Fr (q (-s * (BW / 4 - .020), .075, .0065), f.x, f.y, f.z), .0085)
	f = PBOX; shell (f, PW, PL, PD); port (on (f, .045, .035, -.0140)); move ('MaskP', 'Let the oxygen mask down', 'Stow the oxygen mask', f (0, -PL / 2, PD + .002), -X, 105, .35)
	q = Fr (f (0, 0, PD + .0008), f.x, f.y, f.z); flap ('MaskP', q, PW + .003, PL + .003); hinge (M, 'MaskP', f (-PW * .40, -PL / 2, PD + .002), f.x, f.z, PW * .80, .0028, 7); tag (M, 'oxygen', q, 0, -.012, .0066, .022, 'MaskP'); latch (M, 'MaskP', Fr (q (0, .040, .0065), f.x, f.y, f.z), .0075)
	return [BOX (x, y, BD - .012) for x in (-.095, .095) for y in (-.060, .060)] + [PBOX (0, 0, PD - .012)]

# ---------------------------------------------------------------- small things

EYE = A3 (0, .062, .004)
def mask (M):
	"""an oxygen mask: a yellow cup (its open side along -z, to the face), elastic, the reservoir bag under it; it hangs by EYE"""
	n = 72; ring = lambda a, b, z, y=0.0: [A3 (a * math.cos (t), b * math.sin (t) * (1 - .10 * math.sin (t)) + y, z - .004 * math.cos (2 * t) * (z < -.02)) for t in np.arange (n) * 2 * math.pi / n]; cu = M ('cup')
	solid (cu, [ring (.0452, .0522, -.0300), ring (.0454, .0526, -.0285), ring (.0436, .0506, -.0262), ring (.0430, .0500, -.0180), ring (.0424, .0492, -.0080), ring (.0432, .0500, -.0066), ring (.0430, .0497, -.0040), ring (.0412, .0474, -.0026), ring (.0392, .0450, .0080), ring (.0352, .0400, .0180), ring (.0280, .0312, .0258), ring (.0190, .0205, .0300), ring (.0130, .0130, .0312)], 'plate', (0, 1))
	solid (cu, [ring (.0130, .0130, .0292), ring (.0250, .0280, .0240), ring (.0365, .0420, .0110), ring (.0405, .0475, -.0100), ring (.0414, .0484, -.0290)], 'plate', (1, 0), inside=True); solid (M ('silicone'), [ring (.0412, .0482, -.0285), ring (.0436, .0506, -.0325), ring (.0456, .0526, -.0318), ring (.0452, .0522, -.0298)], 'plate', (0, 0), inside=True); solid (M ('silicone'), [ring (.0436, .0506, -.0325), ring (.0380, .0448, -.0312), ring (.0372, .0440, -.0290)], 'plate', (0, 0), inside=True)
	h = Fr ((0, 0, .0290), X, Y, Z); turned (M ('polyw'), h, [(.0142, 0), (.0142, .0030), (.0130, .0036), (.0130, .0095), (.0122, .0110), (.0080, .0116), (.0070, .0112)], 'plate', 32); [slab (M ('polyw'), Fr (h (.0128 * math.cos (a), .0128 * math.sin (a), .0066), Z, unit (A3 (-math.sin (a), math.cos (a), 0)), A3 (math.cos (a), math.sin (a), 0)), .0055, .0016, 0, .0010, 'plate', .0004, .0003, 1, 1) for a in np.arange (12) * math.pi / 6]; turned (M ('rubber'), h, [(.0068, .0108), (.0066, .0114), (0, .0118)], 'plate', 20)
	for s in (1, -1):          # valves in its cheeks, the elastic's lugs with their buckles
		z = unit (A3 (s * .66, .28, .70)); x = unit (np.cross (Y, z)); v = Fr (A3 (s * .0310, .0140, .0215), x, np.cross (z, x), z); turned (M ('polyw'), v, [(.0092, -.002), (.0092, .0016), (.0082, .0026), (.0070, .0026), (.0066, .0014), (0, .0014)], 'plate', 48, (0, 0)); [slab (M ('polyw'), Fr (v (0, 0, .0014), v.x * math.cos (a) + v.y * math.sin (a), v.y * math.cos (a) - v.x * math.sin (a), v.z), .0130, .0012, 0, .0008, 'plate', .0004, .0002, 1, 1) for a in (0, math.pi / 3, 2 * math.pi / 3)]
		slab (cu, Fr ((s * .0465, .006, -.0190), Z, Y, X * s), .0125, .0160, -.003, .0012, 'plate', .003, .0006, 1, 4); slab (M ('milled'), Fr ((s * .0478, .0072, -.0240), Z, Y, X * s), .0060, .0130, 0, .0014, 'plate', .0014, .0005, 1, 2)
	B = smooth ([(.0480, .007, -.022), (.066, .012, -.060), (.030, .018, -.108), (-.030, .018, -.108), (-.066, .012, -.060), (-.0480, .007, -.022)], 7); ribbon (M ('strap'), B, Y, .0072, .0009)
	tube (M ('silicone'), smooth ([(0, -.003, .0465), (0, -.016, .0480), (0, -.034, .0465), (0, -.053, .0385)], 5), .0045, 'plate', 12); turned (M ('polyw'), Fr ((0, 0, .0385), X, Y, Z), [(.0092, 0), (.0092, .0030), (.0084, .0040), (.0084, .0110), (.0074, .0136), (.0050, .0148), (0, .0150)], 'plate', 28); [turned (M ('polyw'), Fr ((0, 0, .0465), X, Z * -s, Y * s), [(.0058, .004), (.0058, .0125), (.0050, .0135)], 'plate', 22, (0, 1)) for s in (1, -1)]; re = M ('reservoir'); [Pad (Fr (A3 (0, -.098, .034), X * s, Y, Z * s), .054, .088, .012, m=3.6, e=2.0).make (re, None, 13, 15) for s in (1, -1)]; slab (M ('polyw'), Fr ((0, -.0555, .0370), X, Y, Z), .0170, .0075, -.0040, .0040, 'plate', .002, .001, 1, 3, low=True, caps=(1, 1)); slab (re, Fr ((0, -.098, .034), X, Y, Z), .060, .094, -.0003, .0003, 'plate', .008, .0001, 1, 4, low=True, caps=(1, 1)); print_ (M, 'mask', wallf (A3 (0, -.100, .0462), Z), w=.034)
	q = smooth ([(0, .006, .0465), (0, .016, .0463), (0, .028, .0400), (0, .040, .0290), (0, .0485, .0160), (0, .0530, .0075), (0, .0560, .0045), tuple (EYE - Y * .003)], 5); tube (M ('silicone'), q, .0032, 'plate', 16)          # up over the cup to its top, there held in a clip; the ship's hose goes on from EYE, straight up
	turned (M ('polyw'), Fr (EYE - Y * .0085, X, Z, Y), [(.0036, -.0010), (.0048, .0000), (.0054, .0008), (.0054, .0048), (.0048, .0058), (.0046, .0100), (.0042, .0108), (.0034, .0108)], 'plate', 32, (1, 1)); slab (M ('polyw'), Fr ((0, .0515, .0040), X, Z, Y), .0135, .0115, -.0050, .0030, 'plate', .0035, .0010, 2, 4, low=True, caps=(1, 1))
	return [((0, 0, 0), .044), ((0, -.098, .034), .026), ((0, -.060, .036), .014)], .05, .18
def maskrim (M):
	"""the worn mask, as far as its wearer sees it: x right, y up, z ahead; its upper edge's middle at 0"""
	p = lambda t, y, z: A3 (.115 * t, y - .030 * abs (t) ** 1.7 + .008 * math.exp (-(t / .30) ** 2), z - .070 * t * t)
	T_ = np.linspace (-1, 1, 49); solid (M ('cup'), [[p (t, y, z) for y, z in ((-.006, .002), (-.0052, .0075), (-.0052, .0095), (-.0075, .0115), (-.0088, .0160), (-.0115, .0205), (-.0110, .0230), (-.0135, .0250), (-.0200, .0290), (-.030, .034), (-.045, .040), (-.060, .044), (-.060, -.004))] for t in T_], 'plate')
	tube (M ('silicone'), [p (t, -.004, .002) for t in T_], .0052, 'plate', 14); h = Fr (A3 (0, -.030, .028), X, unit (A3 (0, 1, .5)), unit (A3 (0, .5, 1))); turned (M ('polyw'), h, [(.0215, 0), (.0215, .0045), (.0200, .0055), (.0200, .0120), (.0188, .0140), (.0130, .0146), (.0118, .0136), (0, .0136)], 'plate', 40, (0, 0)); [slab (M ('polyw'), Fr (h (.0199 * math.cos (a), .0199 * math.sin (a), .0085), h.z, h.y * math.cos (a) - h.x * math.sin (a), h.x * math.cos (a) + h.y * math.sin (a)), .0055, .0020, 0, .0010, 'plate', .0004, .0003, 1, 1) for a in np.arange (16) * math.pi / 8]
	[turned (M ('orange'), h, [(.0214, .0012), (.0220, .0016), (.0220, .0032), (.0214, .0036)], 'plate', 40, (0, 0))]
def leak (M):
	"""a hole a grain of dust has made: z out of the wall"""
	r = np.random.default_rng (11); turned (M ('black'), Fr ((0, 0, .0006), X, Y, Z), [(.0032, 0), (.0002, .0002)], 'plate', 14); turned (M ('alu'), Fr ((0, 0, 0), X, Y, Z), [(.0075, 0), (.0056, .0016), (.0036, .0014), (.0030, .0004)], 'plate', 17, (0, 0))
	for i in range (11): a = i * 2 * math.pi / 11 + r.uniform (-.2, .2); l = r.uniform (.010, .021); u = A3 (math.cos (a), math.sin (a), 0); w = A3 (-u[1], u[0], 0); solid (M ('alu' if i % 3 else 'dark'), [[u * .005 + w * s * .0011 + Z * z for s, z in ((-1, 0), (0, .0013), (1, 0))], [u * l + w * s * .0002 + Z * z for s, z in ((-1, 0), (0, .0003), (1, 0))]], 'plate')
	for i in range (46): a, q = r.uniform (0, 2 * math.pi), r.uniform (.007, .024); s = r.uniform (.0006, .0017) * (1.3 - q * 25); s = max (s, .0005); c, k = A3 (q * math.cos (a), q * math.sin (a), 0), r.uniform (.7, 1.2, 6); solid (M ('ice'), [[c + A3 (s * w * k[j] * math.cos (j * math.pi / 3 + a), s * w * k[j] * math.sin (j * math.pi / 3 + a), s * h) for j in range (6)] for h, w in ((-.2, 1.1), (.8, .95), (1.4, .45))], 'plate', (0, 1))
def patch (M):
	for a, k in ((.10, 0), (.10 + math.pi / 2, 1)): u = A3 (math.cos (a), math.sin (a), 0); v = np.cross (Z, u); f = Fr (Z * .0014 * k, u, v, Z); P = [[f (x, y + .0006 * math.sin (x * 900), .0009 + .0014 * math.exp (-((x * x + y * y) / .00012)) + .0004 * math.sin (x * 230 + k) * math.sin (y * 190)) for x in np.linspace (-.047, .047, 25)] for y in np.linspace (-.024, .024, 13)]; grid (M ('duct'), P, 'plate', Z)
RINGS, SIDES, HOSE = 25, 14, .0032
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
	indoors ()
	TOL[0] = .00018
	v = lambda q: '{%s}' % ', '.join ('%.4f' % float (a) for a in q); up = lambda n: os.path.join ('..', n)
	M = D.Mesh ('safety'); at, vent1 = fuses (M); f2 = Fr (A3 (-.970, 1.020, 3.909), -X, Y, Z); vent2 = tray (M, f2, .170, .260, .034, 'Access2', 'access2', True); loom (M, f2, .150, .240, 3); bracket (M); hooks = boxes (M); n1 = len (MOVES); ids, _, _ = D.export (M, up ('dgvp_safety'), A3 (0, 0, 0), True)
	M = D.Mesh ('safety_mod'); f3 = Fr (A3 (0, .385, -.020), -X, Y, Z); vent3 = tray (M, f3, .340, .180, .034, 'Access3', 'access3'); loom (M, f3, .320, .160, 8); idm, _, _ = D.export (M, up ('dgvp_safety_mod'), A3 (0, 0, 0), True)
	small = {}; TOL[0] = .00004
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
