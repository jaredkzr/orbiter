# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The warp drive's textures, painted from nothing. Called by dgv_payload_paint.py; places read by dgv_warp.py.

dgvl_warp: one sheet: an emitter leaf's front (ceramic tiles, seams, frame) and its back (a ribbed panel with its wiring), plain patches
(white, steel, dark), printed plates. dgvl_wind: copper windings, tiling. dgvl_warpglow: what shines, bright along its middle."""

SW, SH = 2048, 2048
LEAF_LEN, LEAF_W = 1.92, .435          # [m] a leaf
FRONT, BACK = (0, 0, 2048, 464), (0, 464, 2048, 464)          # x, y, w, h [texels]; x along the leaf, y from its hinge to its free edge
PLAIN = {'white': (0, 928, 256, 256), 'steel': (256, 928, 256, 256), 'black': (512, 928, 256, 256), 'grey': (768, 928, 256, 256), 'gold': (1024, 928, 256, 256), 'orange': (1280, 928, 256, 256), 'dark': (1536, 928, 256, 256)}
SEAMS = .147, .289                     # [m] from the hinge: the two long seams that shine
SEAM = .016                            # ... their width
COLS = 8                               # tiles along a leaf; the middle row's cross seams shine too
CROSS = .011
RIM = .022                             # the frame's width round the tiles
# printed plates: name: w, h [texels], width in place [mm]
_P = {'title': (640, 300, 200), 'wheel': (420, 170, 150), 'hv': (420, 150, 150), 'cold': (420, 150, 150), 'coolant': (420, 110, 140), 'pinch': (420, 110, 120), 'lock': (300, 110, 100), 'emitter': (420, 110, 130), 'pcu': (420, 170, 150), 'mast': (300, 110, 100), 'boom': (300, 110, 100), 'step': (300, 110, 100),
	**{'%s%d' % (s, i): (150, 84, 72) for s in 'RL' for i in range (1, 13)}, **{'bus%d' % i: (150, 60, 50) for i in range (1, 5)}}
def _pack ():
	x, y, h, o = 0, 1196, 0, {}
	for n, (w, t, mm) in _P.items ():
		if x + w > SW: x, y, h = 0, y + h + 8, 0
		o[n] = (x, y, w, t, mm); x += w + 8; h = max (h, t)
	assert y + h <= SH; return o
PLATES = _pack ()

def paint (on, tiled, save, u8, P):
	import math
	import numpy as np
	from PIL import Image, ImageDraw
	fbm, hexc, S01, pack = P.fbm, P.hexc, P.S01, P.pack
	if on ('wind'):          # 4 cm: eight turns of square wire, varnished, held by a lacing every so often
		n, mm = 256, .15625; y, x = np.mgrid[0:n, 0:n].astype (np.float32); k = y / 32; f = np.abs (k % 1 - .5) * 2; r = np.random.default_rng (71).normal (0, 1, 8)[k.astype (int)]; d = fbm (n, 24, 3, 72, ax=(.15, 3)); wire = S01 (1.0, .72, f); h = .9 * np.sqrt (np.clip (1 - (f * .96) ** 2, 0, 1))
		c = hexc ('#b06a40') * (.42 + .58 * wire + .05 * r + .05 * d)[..., None]; c = np.clip (c, 0, 1); gy, gx = np.gradient (h); tiled ('dgvl_wind', c, gx / mm, gy / mm, .50 + .10 * wire + .03 * d, .15 + .60 * wire)
	if on ('warpglow'):          # along its middle nearly white, its edges deep blue
		y, x = np.mgrid[0:64, 0:64].astype (np.float32); f = np.abs ((y + .5) / 32 - 1); a = np.exp (-(f / .42) ** 2)[..., None]; b = np.clip (1.15 - f ** 3, 0, 1)[..., None]; save ('dgvl_warpglow', u8 (np.clip (hexc ('#1e50ff') * b * (1 - a) + hexc ('#c4e6ff') * a, 0, 1)), 'color')
	if not on ('warp'): return
	C = np.zeros ((SH, SW, 3), np.float32); H = np.zeros ((SH, SW), np.float32); S = np.full ((SH, SW), .4, np.float32); M = np.zeros ((SH, SW), np.float32); mm = np.full ((SH, SW), 1000 * LEAF_LEN / FRONT[2], np.float32)
	n1, n2, n3 = (fbm (2048, k, 3, 80 + i) for i, k in enumerate ((400, 60, 5)))
	mix = lambda a, b, t: a + (b - a) * t[..., None]
	# the front: rows of dark tiles, each a shade of its own, chamfered; gaps between them; the frame with its fasteners
	x0, y0, w, h = FRONT; q = np.s_[y0:y0 + h, x0:x0 + w]; v, u = np.mgrid[0:h, 0:w].astype (np.float32); a, b = (u + .5) / w * LEAF_LEN, (v + .5) / h * LEAF_W; N1, N2, N3 = n1[:h, :w], n2[:h, :w], n3[:h, :w]
	lo = np.array ((RIM, SEAMS[0] + SEAM / 2, SEAMS[1] + SEAM / 2)); hi = np.array ((SEAMS[0] - SEAM / 2, SEAMS[1] - SEAM / 2, LEAF_W - RIM)); row = np.where (b < SEAMS[0], 0, np.where (b < SEAMS[1], 1, 2)); pitch = (LEAF_LEN - 2 * RIM) / COLS; t = (a - RIM) / pitch * np.where (row == 1, 1, 2); col = np.floor (t).astype (int); half = pitch / np.where (row == 1, 1, 2)
	gap = np.where (row == 1, CROSS / 2, .0016); da = np.minimum (t % 1, 1 - t % 1) * half - gap; db = np.minimum (b - lo[row], hi[row] - b); d = np.minimum (da, db); tile = S01 (0, .0008, d) * ((a > RIM) & (a < LEAF_LEN - RIM))
	shade = np.random.default_rng (81).normal (0, 1, (3, 40))[row, col.clip (0, 39)]; glassy = np.random.default_rng (82).random ((3, 40))[row, col.clip (0, 39)]
	c = np.broadcast_to (hexc ('#0b0f18'), (h, w, 3)); c = mix (c, hexc ('#24282f') * (1 + .13 * shade + .05 * N2 + .05 * N3)[..., None], tile); c = c + hexc ('#5a626e') * (.35 * np.exp (-((d - .0022) / .0011) ** 2) * tile)[..., None]
	frame = 1 - S01 (-.0004, .0004, np.minimum (np.minimum (a, LEAF_LEN - a), np.minimum (b, LEAF_W - b)) - RIM + .002); c = mix (c, hexc ('#c9cacb') * (.96 + .02 * N2 + .02 * N3)[..., None], frame); z = 1.6 * S01 (0, .0030, d) * tile; z = np.where (frame > .5, 1.4, z); sm = np.where (frame > .5, .50, .46 + .16 * glassy + .03 * N2); me = .55 * frame
	along = np.abs ((a / .0958) % 1 - .5) * .0958; for_b = np.minimum (np.abs (b - RIM * .45), np.abs (LEAF_W - RIM * .45 - b)); up = np.abs ((b / .0725) % 1 - .5) * .0725; for_a = np.minimum (np.abs (a - RIM * .45), np.abs (LEAF_LEN - RIM * .45 - a)); bolt = np.minimum (np.hypot (along, for_b), np.hypot (up, for_a)); hole = S01 (.0046, .0040, bolt) * frame; c = mix (c, hexc ('#5e6164') * (.8 + .4 * S01 (.0038, .001, bolt))[..., None], hole); z = z - .5 * S01 (.0050, .0042, bolt) * frame + .4 * S01 (.0040, .0034, bolt) * frame
	bolt_t = np.hypot (np.minimum (t % 1, 1 - t % 1) * half - .016, db - .012); pin = S01 (.0032, .0026, bolt_t) * tile; c = mix (c, hexc ('#7d8186'), pin); z = z - .4 * pin          # (each tile's four studs)
	C[q], H[q], S[q], M[q] = c, z, sm, np.maximum (me, .6 * pin)
	# the back: a white panel milled with ribs, triangles between them, a harness in its channel, brackets
	x0, y0, w, h = BACK; q = np.s_[y0:y0 + h, x0:x0 + w]; N1, N2, N3 = n1[600:600 + h, :w], n2[600:600 + h, :w], n3[600:600 + h, :w]; s = .118; e = np.minimum.reduce ([np.abs (((a * math.cos (k) + b * math.sin (k)) / (s * .866)) % 1 - .5) for k in (math.pi / 2, math.pi / 6, -math.pi / 6)]) * s * .866
	field = np.minimum (np.minimum (a, LEAF_LEN - a), np.minimum (b, LEAF_W - b)); pocket = S01 (.0052, .0072, e) * S01 (.024, .026, field); wire = np.abs (b - .085); ch = S01 (.021, .019, wire) * S01 (.03, .034, field); pocket = pocket * (1 - S01 (.027, .025, wire) * S01 (.03, .034, field)); c = mix (np.broadcast_to (hexc ('#d6d5cf'), (h, w, 3)) * (.97 + .02 * N2 + .015 * N3)[..., None], hexc ('#a9aaa8') * (.95 + .04 * N1 + .02 * N3)[..., None], pocket); z = -4.0 * pocket
	c = mix (c, np.broadcast_to (hexc ('#2b2e33'), c.shape), ch); z = z - 2.0 * ch; r3 = np.stack ([np.abs (b - .085 - k) for k in (-.011, -.0035, .0040, .0115)]); k = r3.argmin (0); ca = S01 (.0034, .0028, r3.min (0)) * S01 (.03, .034, field); c = mix (c, np.stack ([hexc (i) for i in ('#b06a40', '#d0701c', '#d9d7d0', '#33363b')])[k] * (.9 + .1 * np.cos (r3.min (0) / .0034 * 1.4))[..., None], ca); z = z + 3.0 * np.sqrt (np.clip (1 - (r3.min (0) / .0034) ** 2, 0, 1)) * ca
	tie = S01 (.0052, .0044, np.abs ((a / .16) % 1 - .5) * .16) * ch; c = mix (c, hexc ('#c4c6c8') * np.ones_like (c), tie); z = z + 2.5 * tie; along = np.abs ((a / .118 + .5) % 1 - .5) * .118; bolt = np.hypot (along, np.minimum (np.abs (b - .012), np.abs (LEAF_W - .012 - b))); bo = S01 (.0046, .0038, bolt); c = mix (c, hexc ('#8d9093') * np.ones_like (c), bo); z = z + .8 * bo
	C[q], H[q], S[q], M[q] = c, z, .44 + .04 * N2 - .05 * pocket + .05 * tie, np.maximum (.5 * tie, .5 * bo)
	for n, col_, sm, me in (('white', '#d8d7d1', .50, 0), ('steel', '#a9acb0', .60, .8), ('black', '#24262a', .42, 0), ('grey', '#83878c', .52, .35), ('gold', '#b48f55', .66, .85), ('orange', '#c46a20', .45, 0), ('dark', '#43474d', .50, .30)): x, y, w, h = PLAIN[n]; q = np.s_[y:y + h, x:x + w]; C[q] = hexc (col_) * (.97 + .02 * n2[q] + .02 * n3[q])[..., None]; S[q] = sm + .03 * n2[q]; M[q] = me; H[q] = .01 * n3[q]
	# the plates
	KK = 2; im = Image.new ('RGB', (SW * KK, 860 * KK), (198, 199, 198)); g = ImageDraw.Draw (im); oy = 1188; ink, paper, amber, red, blue, white = (26, 29, 34), (230, 229, 223), (226, 164, 28), (168, 34, 26), (30, 66, 132), (240, 240, 236)
	def at (n, a, b): x, y, *_ = PLATES[n]; return (x + a) * KK, (y - oy + b) * KK
	def rect (n, a, b, c, d, col): g.rectangle ([*at (n, a, b), *(k - 1 for k in at (n, c, d))], fill=col)
	def text (n, a, b, s, z, col=ink, bold=True, an='mm'): g.text (at (n, a, b), s, font=P.font (z, bold, KK), fill=col, anchor=an)
	def fit (z, s, w, bold=True): return min (z, z * w / max (P.font (z, bold, 1).getlength (s), 1))          # (no wider than its plate)
	def back (n, col): x, y, w, h, _ = PLATES[n]; rect (n, 0, 0, w, h, col)
	n = 'title'; back (n, (196, 197, 196)); rect (n, 10, 10, 630, 80, ink); text (n, 320, 46, 'WARP FIELD DRIVE', 46, (196, 197, 196))
	for i, (a_, b_) in enumerate ((('RING', '21.3 x 10.5 m'), ('FLYWHEEL STORE', '100 MJ'), ('FEED', '540 V DC   20 kW'), ('LIMIT LOAD', '3 g / 5 g'), ('SERIAL', 'WD 001'))): text (n, 26, 108 + 40 * i, a_, 26, ink, False, 'lm'); text (n, 614, 108 + 40 * i, b_, 28, ink, True, 'rm'); rect (n, 24, 127 + 40 * i, 616, 128.5 + 40 * i, ink)
	def plate (n, a, b_, col, on_=white, third=None):
		x, y, w, h, _ = PLATES[n]; back (n, paper); t = h * (.52 if third is None else .40); rect (n, 0, 0, w, t, col); text (n, w / 2, t / 2, a, fit (t * .66, a, w * .93), on_); r_ = [b_] if third is None else [b_, third]; [text (n, w / 2, t + (h - t) * (i + .5) / len (r_), s_, fit ((h - t) / len (r_) * .66, s_, w * .93, False), ink, False) for i, s_ in enumerate (r_)]
	plate ('wheel', 'FLYWHEEL UNIT', '25 MJ   48 000 rpm', blue, white, 'SPIN DOWN BEFORE SERVICE'); plate ('hv', 'HIGH VOLTAGE', '540 V DC   DISCHARGE FIRST', amber, ink); plate ('cold', 'HELIUM', '4.2 K   RELIEF 1.8 bar', blue); plate ('coolant', 'COIL COOLANT', 'SUPPLY   4.5 K', blue); plate ('pinch', 'PINCH POINT', 'HINGE MOVES', amber, ink); plate ('lock', 'LAUNCH LOCK', 'TORQUE 40 Nm', (60, 64, 70)); plate ('emitter', 'EMITTER FACE', 'DO NOT TOUCH', red); plate ('pcu', 'POWER CONDITIONER', 'IN 540 V   OUT 0 - 900 V', (60, 64, 70), white, '4 x 90 kW'); plate ('mast', 'MAST', 'STAGES 5', (60, 64, 70)); plate ('boom', 'BOOM', 'STAGES 4', (60, 64, 70)); plate ('step', 'NO STEP', 'COMPOSITE', red)
	for s_ in 'RL': [(back ('%s%d' % (s_, i), paper), rect ('%s%d' % (s_, i), 0, 0, 16, 84, blue if s_ == 'R' else red), text ('%s%d' % (s_, i), 82, 43, '%s%02d' % (s_, i), 50)) for i in range (1, 13)]
	for i in range (1, 5): back ('bus%d' % i, amber); text ('bus%d' % i, 75, 31, 'HV-%d' % i, 36)
	a = np.asarray (im.resize ((SW, 860), Image.BOX), np.float32) / 255; C[oy:] = a * (.985 + .015 * n2[oy:])[..., None]; S[oy:] = .45; H[oy:] = 0
	gy, gx = np.gradient (H); save ('dgvl_warp', u8 (C), 'fine'); save ('dgvl_warp_norm', u8 (pack (gx / mm, gy / mm)), 'normal'); half = lambda k: u8 (k).resize ((1024, 1024), Image.BOX); save ('dgvl_warp_rghn', half (S), 'gray'); save ('dgvl_warp_metal', half (M), 'gray')
