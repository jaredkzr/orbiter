# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""What makes the cabin a place to live in: the camera, three meals, the rack on the bulkhead's left side they are kept in and the
audio panel under it, the photo board in the living module with a panel of its own, a drop of water. Built by dgv_loose.py's run
(Meshes/DeltaGliderV/loose_*.msh, dgvp_comfort.msh, dgvp_board.msh); the lettering: dgv_comfort_paint.py. A thing in its own
frame: metres, 0 its centre of mass; the camera looks along z, y up; a meal has z up and its label on y."""

import math
import numpy as np
import dgv_payloads as D
from dgv_payloads import *
D.MATS.update ({'coat': ((.016, .013, .030), .9, 80, 0, None, 1), 'mealtag': ((1, 1, 1), .1, 12, 0, 'dgvl_comfort', None), 'photo': ((.80, .80, .78), .12, 14, .10, 'dgvl_photo', None), 'audio': ((.02, .02, .02), .3, 40, 1, 'dgvl_audio', None),
	'camscreen': ((.02, .02, .02), .3, 40, 1, 'dgvl_camera', None), 'drop': ((.10, .13, .15), .55, 250, 0, None, None), 'foilbag': T ('pouch', '#b9bcbf', .8, .8, 45), 'rice': T ('poly', '#d8c49a', .15, .15, 20), 'sauce': T ('poly', '#8a4a22', .15, .5, 60), 'berry': T ('poly', '#5a2033', .1, .5, 60), 'leaf': T ('poly', '#5d7034', .1, .3, 30)})
D.ALPHA.update (mealtag=.998, drop=.42)
F0 = Fr ((0, 0, 0), X, Y, Z)

def camera (M):
	"""a hand camera: grip, lens with its hood ahead, viewfinder hump, shutter button and dials, the screen and keys on its back"""
	d, g, ml = M ('casedark'), M ('gripdark'), M ('milled'); slab (d, F0, .112, .060, -.016, .016, 'plate', .010, .0035, 3, 7, low=True, caps=(1, 1)); slab (M ('anodark'), Fr ((0, .0235, 0), X, Z, Y), .1116, .0318, 0, .0095, 'plate', .010, .0030, 3, 7)          # (body; its top plate)
	p = Pad (Fr ((.0425, -.004, .0140), X, Y, Z), .026, .052, .0150, m=3.4, e=2.6); p.make (M ('rubber'), None, 13, 17); slab (g, Fr ((-.0480, -.004, .0158), X, Y, Z), .0125, .046, 0, .0010, 'plate', .003, .0004, 1, 4)
	solid (M ('anodark'), [[A3 (-.006 + a * w, .0330 + h, -.002 + b * l) for a, b in ((-1, -.7), (-.7, -1), (.7, -1), (1, -.7), (1, .7), (.7, 1), (-.7, 1), (-1, .7))] for h, w, l in ((-.001, .0225, .0160), (.004, .0205, .0155), (.0085, .0165, .0140), (.0100, .0150, .0128))], 'plate', (0, 1))          # (the hump)
	hoop (M ('rubber'), Fr ((-.006, .0372, -.0165), X, Y, -Z), .0270, .0165, .004, [(0, -.0010), (.0002, .0030), (.0012, .0040), (.0030, .0040), (.0042, .0010), (0, -.0010)], 4); slab (M ('glass'), Fr ((-.006, .0372, -.0165), X, Y, -Z), .0185, .0085, -.001, .0008, 'plate', .002, .0002, 1, 3); [slab (ml, Fr ((-.006 + s * .0085, .0428, -.002), X, Z, Y), .0022, .0180, 0, .0018, 'plate', .0006, .0003, 1, 1) for s in (1, -1)]
	c = Fr ((-.010, -.002, .016), X, Y, Z); turned (ml, c, [(.0270, -.0001), (.0300, -.0001), (.0300, .0016), (.0292, .0022), (.0278, .0022)], 'plate', 56, (0, 0)); turned (M ('anodark'), c, [(.0276, .0020), (.0276, .0075), (.0270, .0078), (.0270, .0086)], 'plate', 56, (0, 0)); turned (M ('knurl'), c, [(.0270, .0086)] + ribs (.0088, .0208, 9, .0273, .0008, .42) + [(.0270, .0212)], 'plate', 56, (0, 0))
	turned (M ('anodark'), c, [(.0270, .0212), (.0276, .0216), (.0276, .0330), (.0284, .0345), (.0290, .0355), (.0290, .0465), (.0284, .0475), (.0272, .0475), (.0266, .0468), (.0262, .0420), (.0230, .0400), (.0190, .0385), (.0180, .0380)], 'plate', 56, (0, 0)); turned (M ('orange'), c, [(.0275, .0336), (.0287, .0338), (.0287, .0350), (.0280, .0352)], 'plate', 56, (0, 0)); turned (M ('glass'), c, [(.0190, .0384), (.0150, .0400)], 'plate', 48, (0, 0)); turned (M ('coat'), c, [(.0150, .0400), (.0120, .0408), (.0090, .0414)], 'plate', 48, (0, 0)); turned (M ('glass'), c, [(.0090, .0414), (.0050, .0418), (0, .0420)], 'plate', 40, (0, 0)); turned (M ('anod'), c, [(.0204, .0386), (.0202, .0392), (.0192, .0392), (.0189, .0384)], 'plate', 56, (0, 0), inside=True)          # (its front element: a coated ring in the glass, the ring that keeps it)
	wrap (M, 'lens', c, .0276, .0275, .084, at=math.pi / 2, n=22); e = Fr ((.0415, .0329, .0050), X, Z, Y); turned (ml, e, [(.0088, 0), (.0088, .0010), (.0080, .0016), (.0066, .0018)], 'plate', 30, (0, 0)); turned (M ('orange'), e, [(.0062, .0008), (.0060, .0034), (.0048, .0044), (.0020, .0040), (0, .0038)], 'plate', 28, (0, 0))
	for x, z, r, h in ((-.0400, -.0010, .0100, .0062), (.0245, -.0060, .0072, .0048)): turned (M ('knurl') if r > .008 else ml, Fr ((x, .0328, z), X, Z, Y), [(r, 0), (r, h - .0008), (r - .0008, h), (r - .0020, h + .0002), (r - .0024, h - .0004), (0, h - .0004)], 'plate', 32, (0, 0)); slab (M ('polyw'), Fr ((x, .0328 + h - .0004, z + r * .45), X, Z, Y), .0010, r * .5, 0, .0003, 'plate', .0004, .0001, 1, 1)
	hoop (d, Fr ((-.008, -.003, -.016), X, Y, -Z), .0850, .0580, .004, [(.0040, -.0001), (0, -.0001), (0, .0018), (.0008, .0026), (.0034, .0026), (.0042, .0018)], 4); slab (M ('glass'), Fr ((-.008, -.003, -.016), X, Y, -Z), .0785, .0530, 0, .0020, 'plate', .001, .0002, 1, 1); quad (M ('camscreen', 'Screen'), Fr ((-.008, -.003, -.0182), X, Y, -Z), .0765, .0510, (0, 0, 1, 1), .0004)
	for i in range (3): k = Fr ((.0445, .012 - .013 * i, -.016), X, Y, -Z); turned (M ('rubber'), k, [(.0050, 0), (.0050, .0006), (.0044, .0009)], 'plate', 22, (0, 0)); turned (ml, k, [(.0038, .0004), (.0037, .0018), (.0030, .0022), (0, .0021)], 'plate', 20, (0, 0))
	print_ (M, 'cam', wallf (A3 (-.006, .0382, .0141), unit (A3 (0, .30, 1))), w=.0200, out=.0003)
	for s in (1, -1): slab (ml, Fr ((s * .0555, .0200, 0), Y, Z, X * s), .0070, .0090, 0, .0010, 'plate', .002, .0004, 1, 3); tube (ml, [A3 (s * (.0590 + .0040 * math.cos (a)), .0200, .0040 * math.sin (a)) for a in np.arange (18) * math.pi / 9], .0008, 'plate', 7, closed=True)
	return [((x, y, 0), .016) for x in (.040, -.040) for y in (.016, -.018)] + [((-.010, -.002, .044), .026)], .040, .30

MEALS = (('meal1', 'chicken with rice', 'orange', 0), ('meal2', 'vegetable curry', 'olive', 1), ('meal3', 'oats with berries', 'blue', 2))
MW, MH = .068, .116
def chunk (g, o, r, rng, t=.8):
	"""a bite of something: a lump with soft edges, lying anyhow"""
	z = unit (rng.normal (0, 1, 3)); x = unit (np.cross (z, rng.normal (0, 1, 3))); f = Fr (o, x, np.cross (z, x), z); n = 7; k = rng.uniform (.8, 1.15, n); solid (g, [[f (r * w * k[i] * math.cos (i * 2 * math.pi / n), r * w * k[i] * math.sin (i * 2 * math.pi / n), r * h * t) for i in range (n)] for h, w in ((-.9, .55), (-.45, .95), (.35, 1.0), (.85, .6))], 'plate')
def lying (M, mat, p, w, h, y0, up, r=.003, uv=None, nx=13, ny=17):
	"""a label stuck to a cushion p, following it: w x h about y0, `up` off it, round corners r; uv: its place on a texture (else its edge goes down into the cushion)"""
	q = Pad (p.fr, w, h, 0, round=r / min (w, h)); U, V = np.linspace (-.5, .5, nx), np.linspace (.5, -.5, ny)
	at = lambda u, v, z: p.at (*(lambda x, y: (x, y + y0)) (*q.out (u * w, v * h)), z); P = [[at (u, v, up) for u in U] for v in V]
	if uv: sheet (M (mat), P, [[(uv[0] + (uv[2] - uv[0]) * (u + .5), uv[1] + (uv[3] - uv[1]) * (.5 - v)) for u in U] for v in V], p.fr.z); return
	low = lambda u, v: at (u, v, -.0010); P = [[low (u, V[0]) for u in U]] + P + [[low (u, V[-1]) for u in U]]; P = [[(low (U[0], V[min (max (i - 1, 0), ny - 1)]))] + r_ + [low (U[-1], V[min (max (i - 1, 0), ny - 1)])] for i, r_ in enumerate (P)]
	grid (M (mat), P, 'plate', p.fr.z)
def meal (M, colour, row):
	"""a packet: foil, a label; Shut: its top as sealed. Open: torn off, a spoon in it; Food: what is still in it"""
	fo = M ('foilbag'); f = Fr ((0, 0, 0), X, Z, Y); fb = Fr ((0, 0, 0), -X, Z, -Y); p, pb = (Pad (q, MW - .006, MH, .0135, m=4.2, e=2.1) for q in (f, fb)); [q.make (fo, None, 17, 21) for q in (p, pb)]; slab (fo, f, MW, MH - .004, -.0006, .0006, 'plate', .003, .0003, 1, 3, low=True, caps=(1, 1))          # (its welded sides)
	for k in range (3): [slab (fo, Fr ((0, s * .0006, -MH / 2 - .0008 + .0026 * k), X, Z, Y * s), MW - .004, .0012, -.0001, .0005, 'plate', .0004, .0002, 1, 1) for s in (1, -1)]
	slab (fo, Fr ((0, 0, -MH / 2 + .0015), X, Z, Y), MW - .002, .012, -.0007, .0007, 'plate', .002, .0003, 1, 2, low=True, caps=(1, 1)); lying (M, colour, p, .054, .072, -.001, .0007, .004); lying (M, 'mealtag', p, .0465, .0688, -.001, .0010, .001, (row / 3, 0, (row + 1) / 3, 1))
	a, b, c, d, _ = LABELS['inv%d' % (7 if row < 2 else 12)]; lying (M, 'print', pb, .046, .046 * d / c, -.004, .0010, .0005, (a / LSW, b / LSH, (a + c) / LSW, (b + d) / LSH), ny=9); lying (M, 'polyw', pb, .050, .022, -.004, .0007, .002, ny=9)
	slab (M ('foilbag', 'Shut'), Fr ((0, 0, MH / 2 + .004), X, Z, Y), MW - .002, .018, -.0007, .0007, 'plate', .002, .0003, 1, 2, low=True, caps=(1, 1)); slab (M (colour, 'Shut'), Fr ((0, 0, MH / 2 + .0055), X, Z, Y), MW - .0015, .0050, -.0010, .0010, 'plate', .0008, .0003, 1, 1, low=True, caps=(1, 1)); [slab (M ('foilbag', 'Shut'), Fr ((0, s * .0006, MH / 2 - .001 + .0022 * k), X, Z, Y * s), MW - .004, .0011, 0, .0005, 'plate', .0004, .0002, 1, 1) for s in (1, -1) for k in range (2)]
	n = 32; rag = np.random.default_rng (row + 11).normal (0, .0007, n); mouth = lambda k, dz, e=0.0, r=0.0: [A3 ((MW * .43 - e) * math.cos (a), (.0125 - e) * math.sin (a) * k, MH / 2 - .010 + dz + r * (.0014 * math.sin (5 * a) + rag[i])) for i, a in enumerate (np.arange (n) * 2 * math.pi / n)]
	solid (M ('foilbag', 'Open'), [mouth (.8, -.004), mouth (.95, .004), mouth (1.0, .012, 0, 1)], 'plate', (0, 0)); solid (M ('foilbag', 'Open'), [mouth (1.0, .012, .0004, 1), mouth (.92, .002, .0008), mouth (.7, -.010, .0012)], 'plate', (0, 0), inside=True); solid (M ('sauce' if row < 2 else 'berry', 'Open'), [mouth (.75, -.012, .002), mouth (.75, -.0115, .002)], 'plate', (0, 1))
	solid (M ('rice' if row != 1 else 'sauce', 'Food'), [mouth (.75, -.010, .002), mouth (.70, -.003, .003), mouth (.45, -.0005, .009)], 'plate', (0, 1)); r = np.random.default_rng (row + 4); m = (('orange', 'rice', 'leaf', 'kraft'), ('leaf', 'orange', 'yellow', 'rice'), ('berry', 'rice', 'berry', 'kraft'))[row]
	for i in range (26): a, b = r.uniform (-.023, .023), r.uniform (-.0052, .0052); chunk (M (m[i % 4], 'Food'), A3 (a, b, MH / 2 - .0115 + r.uniform (0, .0022)), r.uniform (.0020, .0034), r)
	for i in range (22): a, b = r.uniform (-.024, .024), r.uniform (-.0058, .0058); chunk (M ('rice', 'Food'), A3 (a, b, MH / 2 - .0092 + r.uniform (0, .0012)), .0012, r, 2.0) if row != 2 or i % 2 else None
	d = unit (A3 (.30, .05, 1)); o = A3 (.004, 0, MH / 2 - .014); s = Fr (o + d * .040, unit (np.cross (Y, d)), d, Y); q = M ('milled', 'Open'); slab (q, on (s, 0, .010), .0062, .070, -.0006, .0008, 'plate', .0030, .0005, 1, 5, low=True, caps=(1, 1)); slab (q, on (s, 0, -.034), .0046, .024, -.0005, .0007, 'plate', .0016, .0004, 1, 3, low=True, caps=(1, 1)); slab (M ('rubber', 'Open'), on (s, 0, .034, .0007), .0022, .014, 0, .0002, 'plate', .0010, .0001, 1, 3)
	return [((x, 0, z), .0140) for x in (.020, -.020) for z in (-.042, 0, .042)], .038, .16

def drop (M):
	"""a drop of water, 1 m across its half: the ship gives it its size and its wobble"""
	turned (M ('drop'), Fr ((0, 0, 0), X, Z, Y), [(math.sin (k * math.pi / 18) + 1e-4, -math.cos (k * math.pi / 18)) for k in range (19)], 'plate', 32, (0, 0))

# ---------------------------------------------------------------- the audio panel: a grille, the screen, six keys (dgvl_audio.dds: DgvComfort)

KEYS = [.040 + .0292 * i for i in range (6)]
def audio (M, f):
	"""on a wall: f's x along it as its reader sees it, y up, z out of it. Returns the keys' middles and the speaker's"""
	slab (M ('grey'), f, .400, .066, 0, .012, 'plate', .008, .0028, 3, 6); q = lambda x, y, z: Fr (f (x, y, z), f.x, f.y, f.z); fast (M, [f (a, b, .012) for a in (-.193, .193) for b in (-.026, .026)], f.z, 'torx', .0072, up=f.y)
	grille (M, q (-.155, 0, .0116), .066, .054, kind='perf', frame='dark', d=.0032)
	hoop (M ('dark'), q (-.051, 0, .0115), .140, .053, .006, [(0, -.001), (0, .0026), (.0010, .0040), (.0034, .0042), (.0052, .0028), (.0056, .0008)], 5); slab (M ('glass'), q (-.051, 0, .0115), .130, .043, 0, .0029, 'plate', .002, .0003, 1, 2); quad (M ('audio', 'Audio'), q (-.051, 0, .0145), .128, .040, (0, 0, 768 / 1024, 240 / 512), .0005)
	for i, x in enumerate (KEYS): hoop (M ('dark'), q (x, 0, .0115), .0286, .0385, .004, [(0, 0), (0, .0016), (.0006, .0026), (.0016, .0026), (.0022, .0004)], 3); slab (M ('rubber'), q (x, 0, .0115), .0240, .0330, 0, .0050, 'plate', .003, .0010, 2, 4); quad (M ('audio', 'Audio'), q (x, 0, .0165), .0225, .0281, (i / 8, 256 / 512, (i + 1) / 8, 416 / 512), .0005)
	piece (M, 'smudge0', on (f, .11, 0, .0121), .14, .055); return [f (x, 0, .014) for x in KEYS], f (-.155, 0, .02)

# ---------------------------------------------------------------- the rack on the bulkhead's left side

WALL = 3.909; RACK = A3 (-.655, 1.236, WALL); PLACE = {'camera': (-.122, .024), 'meal1': (-.026, .0150), 'meal2': (.056, .0150), 'meal3': (.138, .0150)}; FACE = .0105
def home (id): x, off = PLACE[id]; return RACK + A3 (x, -.004 if id != 'camera' else 0, FACE + off)
def rack (M):
	from dgv_loose import elastic, backplate
	f = Fr (RACK, X, Y, Z); backplate (M, f, .400, .158)
	for id, (x, _) in PLACE.items ():
		w = .108 if id == 'camera' else .068; slab (M ('velcro'), on (f, x, 0, .0080), w * .84, .100, 0, .0022, 'plate', .004, .0009, 1, 4)
		if id != 'camera': [elastic (M, f, x, v, w, (.0325, .0123, .0345, 3.2), .012) for v in (-.0455, .0435)]; continue
		k = w / 2          # (a clip at either end: its lens is free)
		for s in (1, -1): ribbon (M ('strap'), [f (x + s * a, -.018, c) for a, c in smooth ([(-k - .010, .0095), (-k - .003, .0100), (-k - .002, .0268), (-k + .008, .0465), (-k + .022, .0465)], 6)], Y, .013, .0014); slab (M ('webbing'), Fr (f (x - s * (k + .009), -.018, .0092), X, Y, Z), .009, .015, 0, .0020, 'plate', .001, .0005, 1, 2); slab (M ('dark'), Fr (f (x - s * (k - .017), -.018, .0466), X, Y, Z), .010, .013, 0, .0022, 'plate', .002, .0006, 1, 3)
	piece (M, 'smudge1', on (f, .05, 0, .0086), .22, .12); return audio (M, Fr (A3 (-.655, 1.113, WALL), -X, Y, Z))

# ---------------------------------------------------------------- the photo board on the washroom's rear wall, under the module's panel

ZB = 1.930; BOARD = A3 (PX, .345, ZB); BW, BH = .440, .330; CARDS = [(-.140 + .140 * (i % 3), .076 - .152 * (i // 3), (1.6, -1.1, .7, -1.4, .9, -.5)[i]) for i in range (6)]
def board (M):
	"""a felt board, six photographs under clips; dgvl_photo.dds: 3 x 2 cards (DgvComfort)"""
	f = Fr (BOARD, X, Y, -Z); slab (M ('grey'), f, BW, BH, 0, .0085, 'plate', .014, .0020, 2, 6); hoop (M ('anod'), f, BW, BH, .014, [(0, .0060), (0, .0100), (.0014, .0114), (.0076, .0114), (.0092, .0102), (.0094, .0080)], 7); slab (M ('felt'), f, BW - .0190, BH - .0190, .008, .0108, 'plate', .006, .0004, 1, 4); fast (M, [f (a, b, .0114) for a in (-.2150, 0, .2150) for b in (-.1600, .1600)], -Z, 'torx', .0060)
	for i, (x, y, t) in enumerate (CARDS):
		t = math.radians (t); u = Fr (f (x, y, .0115), X * math.cos (t) + Y * math.sin (t), Y * math.cos (t) - X * math.sin (t), -Z); slab (M ('white', 'Card%d' % i), u, .132, .108, 0, .0006, 'plate', .002, .0002, 1, 3); quad (M ('photo', 'Card%d' % i), Fr (u (0, 0, .0006), u.x, u.y, u.z), .130, .1066, ((i % 3) / 3, (i // 3) / 2, (i % 3 + 1) / 3, (i // 3 + 1) / 2), .0004)
		k = Fr (f (x, y + .054, .0112), X, Y, -Z); slab (M ('milled'), k, .022, .011, 0, .0030, 'plate', .002, .0009, 2, 3); ribbon (M ('milled'), [k (0, .004, .0030), k (0, .0000, .0048), k (0, -.006, .0040), k (0, -.0085, .0050)], X, .010, .0006)
	return audio (M, Fr (A3 (PX, .140, ZB), X, Y, -Z))
