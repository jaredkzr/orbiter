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
D.MATS.update ({'mealtag': ((1, 1, 1), .1, 12, 0, 'dgvl_comfort', None), 'photo': ((.80, .80, .78), .12, 14, .10, 'dgvl_photo', None), 'audio': ((.02, .02, .02), .3, 40, 1, 'dgvl_audio', None),
	'camscreen': ((.02, .02, .02), .3, 40, 1, 'dgvl_camera', None), 'drop': ((.10, .13, .15), .55, 250, 0, None, None), 'foilbag': ((.60, .61, .63), .8, 45, 0, 'dgvp_lining', .30), 'rice': ((1.7, 1.45, .95), .1, 10, 0, 'dgvp_lining', .05)})
D.ALPHA.update (mealtag=.998, drop=.42)
F0 = Fr ((0, 0, 0), X, Y, Z)

def camera (M):
	"""a hand camera: grip, lens with its hood ahead, viewfinder hump, shutter button, the screen on its back"""
	d, g = M ('dark'), M ('grip'); slab (d, F0, .112, .066, -.016, .016, 'plate', .010, .004, 4, 6, low=True, caps=(1, 1)); slab (g, Fr ((.042, -.002, .016), X, Y, Z), .024, .056, -.004, .013, 'plate', .009, .005, 4, 6)
	slab (d, Fr ((-.006, .033, -.002), X, Z, Y), .040, .028, -.004, .013, 'plate', .006, .004, 3, 6); slab (M ('glass'), Fr ((-.006, .039, -.0155), X, Y, -Z), .020, .010, 0, .002, 'plate', .002, .0006)
	turned (d, Fr ((-.010, -.002, .016), X, Y, Z), [(.0290, 0), (.0290, .006), (.0275, .007), (.0275, .034), (.0290, .035), (.0290, .046), (.0265, .047), (.0255, .040)], 'plate', 40, (0, 0)); turned (M ('glass'), Fr ((-.010, -.002, .054), X, Y, Z), [(.0258, 0), (.018, .0028), (.009, .0044), (.0005, .0050)], 'plate', 32, (0, 1))
	for z in np.arange (.026, .048, .0034): turned (g, Fr ((-.010, -.002, z), X, Y, Z), [(.0274, 0), (.0284, .0003), (.0284, .0018), (.0274, .0021)], 'plate', 40, (0, 0))
	turned (M ('orange'), Fr ((-.010, -.002, .0625), X, Y, Z), [(.0283, -.0035), (.0294, -.0033), (.0294, -.0019), (.0283, -.0017)], 'plate', 40, (0, 0)); turned (M ('orange'), Fr ((.040, .033, .006), X, Z, Y), [(.0065, 0), (.0065, .0030), (.0052, .0042)], 'plate', 24); turned (M ('alu'), Fr ((-.040, .033, -.001), X, Z, Y), [(.0100, 0), (.0100, .0050), (.0090, .0060)], 'plate', 28)
	slab (M ('grey'), Fr ((-.008, -.003, -.016), X, Y, -Z), .084, .058, 0, .0022, 'plate', .004, .0010); quad (M ('camscreen', 'Screen'), Fr ((-.008, -.003, -.0182), X, Y, -Z), .0765, .0510, (0, 0, 1, 1), .0004)
	for i in range (3): turned (M ('alu'), Fr ((.0445, .012 - .013 * i, -.016), X, Y, -Z), [(.0036, 0), (.0034, .0016)], 'plate', 16)
	for s in (1, -1): tube (M ('alu'), [A3 (s * (.0575 + .0042 * math.cos (a)), .020, .0042 * math.sin (a)) for a in np.arange (14) * math.pi / 7], .0009, 'plate', 6, closed=True)
	return [((x, y, 0), .016) for x in (.040, -.040) for y in (.016, -.018)] + [((-.010, -.002, .044), .026)], .040, .30

MEALS = (('meal1', 'chicken with rice', 'orange', 0), ('meal2', 'vegetable curry', 'olive', 1), ('meal3', 'oats with berries', 'blue', 2))
MW, MH = .068, .116
def meal (M, colour, row):
	"""a packet: foil, a label; Shut: its top as sealed. Open: torn off, a spoon in it; Food: what is still in it"""
	f = Fr ((0, 0, 0), X, Z, Y); fb = Fr ((0, 0, 0), -X, Z, -Y); [Pad (q, MW, MH, .0135, m=5, e=2.4).make (M ('foilbag'), None, 13, 15) for q in (f, fb)]
	slab (M ('foilbag'), Fr ((0, 0, -MH / 2 - .001), X, Z, Y), MW - .004, .010, -.0008, .0008, 'plate', .002, .0004, low=True, caps=(1, 1)); slab (M (colour), Fr ((0, .0130, -.004), X, Z, Y), .054, .078, 0, .0008, 'plate', .004, .0003)
	quad (M ('mealtag'), Fr ((0, .0138, -.004), X, Z, Y), .050, .074, (row / 3, 0, (row + 1) / 3, 1), .0004)
	slab (M ('foilbag', 'Shut'), Fr ((0, 0, MH / 2 + .004), X, Z, Y), MW - .003, .018, -.0008, .0008, 'plate', .002, .0004, low=True, caps=(1, 1)); slab (M (colour, 'Shut'), Fr ((0, 0, MH / 2 + .006), X, Z, Y), MW - .002, .005, -.0011, .0011, 'plate', .001, .0004, low=True, caps=(1, 1))
	n = 22; mouth = lambda k, dz, e=0.0: [A3 ((MW * .43 - e) * math.cos (a), (.0125 - e) * math.sin (a) * k, MH / 2 - .010 + dz + .0016 * math.sin (5 * a)) for a in np.arange (n) * 2 * math.pi / n]
	solid (M ('foilbag', 'Open'), [mouth (.8, -.004), mouth (1.0, .012)], 'plate', (0, 0)); solid (M ('foilbag', 'Open'), [mouth (1.0, .012, .0006), mouth (.7, -.010, .0012)], 'plate', (0, 0)); solid (M ('dark', 'Open'), [mouth (.75, -.012, .002), mouth (.75, -.0115, .002)], 'plate', (0, 1))
	solid (M ('rice', 'Food'), [mouth (.75, -.010, .002), mouth (.70, -.002, .003), mouth (.45, .0015, .009)], 'plate', (0, 1)); r = np.random.default_rng (row + 4)
	for i in range (16): a, b = r.uniform (-.021, .021), r.uniform (-.005, .005); c = ('orange', 'olive', 'rice', 'red')[(i + row) % 4]; box (M (c, 'Food'), A3 (a - .003, b - .0022, MH / 2 - .012), A3 (a + .003, b + .0022, MH / 2 - .0055 + r.uniform (0, .002)), .0015, .0008)
	d = unit (A3 (.30, .05, 1)); o = A3 (.004, 0, MH / 2 - .014); s = Fr (o + d * .040, unit (np.cross (Y, d)), d, Y); slab (M ('alu', 'Open'), s, .0060, .090, -.0006, .0008, 'plate', .0028, .0004, low=True, caps=(1, 1))
	return [((x, 0, z), .0140) for x in (.020, -.020) for z in (-.042, 0, .042)], .038, .16

def drop (M):
	"""a drop of water, 1 m across its half: the ship gives it its size and its wobble"""
	turned (M ('drop'), Fr ((0, 0, 0), X, Z, Y), [(math.sin (k * math.pi / 18) + 1e-4, -math.cos (k * math.pi / 18)) for k in range (19)], 'plate', 32, (0, 0))

# ---------------------------------------------------------------- the audio panel: a grille, the screen, six keys (dgvl_audio.dds: DgvComfort)

KEYS = [.040 + .0292 * i for i in range (6)]
def audio (M, f):
	"""on a wall: f's x along it as its reader sees it, y up, z out of it. Returns the keys' middles and the speaker's"""
	slab (M ('grey'), f, .400, .066, 0, .012, 'plate', .008, .003, 4, 6); q = lambda x, y, z: Fr (f (x, y, z), f.x, f.y, f.z); bolts (M ('alu'), [f (a, b, .012) for a in (-.193, .193) for b in (-.026, .026)], f.z, .0034)
	slab (M ('dark'), q (-.155, 0, .0115), .060, .050, 0, .0012, 'plate', .006, .0005)
	for i in range (7): slab (M ('casedark'), q (-.155, -.0195 + .0065 * i, .0125), .050, .0030, 0, .0022, 'plate', .0014, .0008)
	slab (M ('dark'), q (-.051, 0, .0115), .138, .052, 0, .0030, 'plate', .005, .0010); quad (M ('audio', 'Audio'), q (-.051, 0, .0145), .128, .040, (0, 0, 768 / 1024, 240 / 512), .0005)
	for i, x in enumerate (KEYS): slab (M ('dark'), q (x, 0, .0115), .0262, .036, 0, .0050, 'plate', .004, .0012); quad (M ('audio', 'Audio'), q (x, 0, .0165), .0225, .0281, (i / 8, 256 / 512, (i + 1) / 8, 416 / 512), .0005)
	return [f (x, 0, .014) for x in KEYS], f (-.155, 0, .02)

# ---------------------------------------------------------------- the rack on the bulkhead's left side

WALL = 3.909; RACK = A3 (-.655, 1.236, WALL); PLACE = {'camera': (-.122, .024), 'meal1': (-.026, .0150), 'meal2': (.056, .0150), 'meal3': (.138, .0150)}; FACE = .0105
def home (id): x, off = PLACE[id]; return RACK + A3 (x, -.004 if id != 'camera' else 0, FACE + off)
def rack (M):
	f = Fr (RACK, X, Y, Z); slab (M ('slate'), f, .400, .158, 0, .0085, 'plate', .014, .003, 3, 5); slab (M ('dark'), Fr (f (0, 0, .0083), X, Y, Z), .384, .138, 0, .0012, 'plate', .009, .0006); bolts (M ('alu'), [f (a, b, .0085) for a in (-.193, .193) for b in (-.072, .072)], Z, .0040)
	for id, (x, _) in PLACE.items ():
		w = .108 if id == 'camera' else .068; loops (M, 'Body', Fr (f (x, 0, .0092), X, Y, Z), w * .8, .100)
		for v in ((-.024,) if id == 'camera' else (-.030, .026)):          # elastic, over what it holds
			h = .0345 if id == 'camera' else .0310; k = w / 2; q = smooth ([(-k - .004, .0095), (-k * .97, .013 + h * .35), (-k * .80, .0085 + h * .92), (0, .0105 + h), (k * .80, .0085 + h * .92), (k * .97, .013 + h * .35), (k + .004, .0095)], 5)
			if id == 'camera': q = smooth ([(-k - .003, .0095), (-k - .002, .020 + h * .5), (-k + .008, .0095 + h + .002), (-k + .022, .0095 + h + .002)], 5)          # (a clip at either end: its lens is free)
			for s in ((1, -1) if id == 'camera' else (1,)): solid (M ('strap'), [[f (x + s * a, v + e, c + t) for e, t in ((-.006, 0), (.006, 0), (.006, .0012), (-.006, .0012))] for a, c in q], 'plate')
	return audio (M, Fr (A3 (-.655, 1.113, WALL), -X, Y, Z))

# ---------------------------------------------------------------- the photo board on the washroom's rear wall, under the module's panel

ZB = 1.930; BOARD = A3 (PX, .345, ZB); BW, BH = .440, .330; CARDS = [(-.140 + .140 * (i % 3), .076 - .152 * (i // 3), (1.6, -1.1, .7, -1.4, .9, -.5)[i]) for i in range (6)]
def board (M):
	"""a felt board, six photographs under clips; dgvl_photo.dds: 3 x 2 cards (DgvComfort)"""
	f = Fr (BOARD, X, Y, -Z); slab (M ('grey'), f, BW, BH, 0, .010, 'plate', .014, .003, 4, 6); slab (M ('casedark'), Fr (f (0, 0, .0098), X, Y, -Z), BW - .020, BH - .020, 0, .0010, 'plate', .008, .0004); bolts (M ('alu'), [f (a, b, .010) for a in (-.212, .212) for b in (-.157, .157)], -Z, .0040)
	for i, (x, y, t) in enumerate (CARDS):
		t = math.radians (t); u = Fr (f (x, y, .0115), X * math.cos (t) + Y * math.sin (t), Y * math.cos (t) - X * math.sin (t), -Z); slab (M ('white', 'Card%d' % i), u, .132, .108, 0, .0006, 'plate', .002, .0002); quad (M ('photo', 'Card%d' % i), Fr (u (0, 0, .0006), u.x, u.y, u.z), .130, .1066, ((i % 3) / 3, (i // 3) / 2, (i % 3 + 1) / 3, (i // 3 + 1) / 2), .0004)
		slab (M ('alu'), Fr (f (x, y + .054, .0118), X, Y, -Z), .020, .010, 0, .0026, 'plate', .002, .0008)
	return audio (M, Fr (A3 (PX, .140, ZB), X, Y, -Z))
