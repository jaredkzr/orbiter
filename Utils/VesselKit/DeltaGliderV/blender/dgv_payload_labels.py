#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The printed matter of the living module, the payloads and the small things: dgvl_labels (colour with alpha). Called by
dgv_payload_paint.py; LABELS: each label's place on the sheet and its width in millimetres, read by dgv_payload_kit.py."""

LSW, LSH = 2048, 2048
_SIZE = {          # name: texels wide, high; width [mm]
	**{'inv%d' % i: (400, 160, 60) for i in range (1, 16)}, **{'id%d' % i: (200, 50, 34) for i in range (1, 11)},
	'air': (460, 110, 80), 'power': (300, 110, 52), 'data': (300, 110, 52), 'hot': (460, 150, 80), 'waste': (380, 110, 66), 'potable': (420, 110, 72), 'table': (460, 130, 80), 'bunk': (460, 130, 80), 'load': (300, 90, 52), 'med': (300, 300, 60), 'tools': (400, 120, 70),
	'warmer': (560, 100, 100), 'tap': (440, 90, 70), 'exting': (560, 620, 84), 'exting2': (420, 300, 70), 'gauge': (180, 180, 17), 'torch': (520, 60, 38), 'pen': (520, 44, 32), 'tape': (520, 60, 60), 'tool': (420, 60, 42), 'lens': (512, 32, 88), 'cam': (300, 70, 26), 'camkeys': (110, 300, 9),
	'coffee': (300, 420, 46), 'tea': (300, 420, 46), 'juice': (300, 420, 46), 'lemon': (300, 420, 46), 'mask': (420, 200, 60), 'maskbox': (520, 150, 100), 'fuse': (120, 60, 12), 'crate': (640, 420, 160), 'crate2': (640, 420, 160), 'tank': (640, 420, 160), 'pack': (640, 420, 160), 'sat': (640, 420, 130), 'module': (640, 420, 160),
	'relief': (420, 200, 90), 'fill': (420, 200, 90), 'ground': (300, 110, 60), 'shackle': (300, 110, 70), 'bottle1': (560, 180, 180), 'bottle2': (560, 180, 180), 'ration': (560, 180, 180), 'knee': (420, 60, 60), 'sep': (460, 150, 110), 'access': (460, 180, 70), 'spare': (300, 60, 40), 'loadbar': (512, 40, 120)}
_SMALL = {'crate': .56, 'crate2': .56, 'tank': .56, 'pack': .56, 'sat': .56, 'module': .56, 'bottle1': .6, 'bottle2': .6, 'ration': .6, 'exting': .75, 'exting2': .7, 'coffee': .8, 'tea': .8, 'juice': .8, 'lemon': .8, 'relief': .6, 'fill': .6, 'ground': .6, 'shackle': .6, 'med': .7, 'sep': .6, **{'inv%d' % i: .8 for i in range (1, 16)}}          # drawn at _SIZE, printed so much smaller
def _pack ():
	out, x, y, h = {}, 0, 0, 0
	for n, (w, t, mm) in sorted (((n, (round (w * _SMALL.get (n, 1)), round (t * _SMALL.get (n, 1)), mm)) for n, (w, t, mm) in _SIZE.items ()), key=lambda e: (-e[1][1], -e[1][0], e[0])):
		if x + w > LSW: x, y, h = 0, y + h + 6, 0
		out[n] = (x, y, w, t, mm); x += w + 6; h = max (h, t)
	assert y + h <= LSH, ('labels', y + h); return out
LABELS = _pack ()

INV = (('S1', 'CLOTHING', 'CREW 1 - 2', '0101'), ('S2', 'CLOTHING', 'CREW 3 - 4', '0102'), ('S3', 'TOWELS, WIPES', '24 EA', '0103'), ('S4', 'MEDICAL KIT', 'SEAL INTACT', '0204'), ('S5', 'TOOLS, SPARES', 'SEE LIST INSIDE', '0205'), ('S6', 'FILTERS CO2', '6 EA', '0206'), ('G1', 'MEALS', 'DAYS 1 - 5', '0301'), ('G2', 'CUPS, TINS', '12 EA', '0302'),
	('G3', 'WIPES, DRY', '80 EA', '0303'), ('G4', 'CUTLERY', '4 SETS', '0304'), ('G5', 'DRINKS', '24 EA', '0305'), ('G6', 'MEALS', 'DAYS 6 - 10', '0306'), ('W1', 'HYGIENE KIT', '4 EA', '0401'), ('E1', 'EMERGENCY LIGHTS', '2 EA', '0501'), ('E2', 'REPAIR KIT', 'HULL PATCHES 6', '0502'))

def paint (save, P):
	from PIL import Image, ImageDraw
	import numpy as np
	K = 2; im = Image.new ('RGBA', (LSW * K, LSH * K), (235, 234, 229, 0)); q = ImageDraw.Draw (im); paper, ink, red, green, amber, blue, white = (233, 232, 226, 255), (28, 31, 36, 255), (172, 34, 26, 255), (24, 104, 62, 255), (226, 164, 28, 255), (36, 72, 122, 255), (240, 240, 236, 255)
	f = lambda n: K * _SMALL.get (n, 1)          # (a label's own scale; places on it as in _SIZE)
	def P_ (n, *uv): x, y, *_ = LABELS[n]; return [(x * K + u * f (n), y * K + v * f (n)) for u, v in uv]
	def back (n, col, r=8, edge=None): w, h, _ = _SIZE[n]; q.rounded_rectangle ([*P_ (n, (0, 0), (w, h))[0], *(a - 1 for a in P_ (n, (w, h))[0])], r * f (n), fill=col, outline=edge, width=3 * K)
	def t (n, u, v, s, z, col=ink, bold=True, at='lm'): q.text (P_ (n, (u, v))[0], s, font=P.font (z, bold, f (n)), fill=col, anchor=at)
	def rect (n, a, b, c, d, col): q.rectangle (P_ (n, (a, b), (c, d)), fill=col)
	def bars (n, u, v, w, h, seed, col=ink):
		r = np.random.default_rng (seed); x = 0.0
		while x < w: b = float (r.choice ((2, 2, 3, 5))); rect (n, u + x, v, u + min (x + b, w), v + h, col); x += b + float (r.choice ((2, 3, 4)))
	def plate (n, title, rows, col=(196, 197, 196, 255), code=1):
		"""a data plate, etched: a title in a dark band, names and values on lines, a serial"""
		w, h, _ = _SIZE[n]; back (n, col, 12, ink); rect (n, 10, 10, w - 10, 78, ink); t (n, w / 2, 45, title, 38, col, True, 'mm'); k = (h - 100) / len (rows)
		for i, (a, b) in enumerate (rows): v = 92 + k * (i + .5); t (n, 26, v, a, 25, ink, False); t (n, w - 26, v, b, 27, ink, True, 'rm'); rect (n, 24, v + k / 2, w - 24, v + k / 2 + 1.5, ink)
	for i, (a, b, c, d) in enumerate (INV): n = 'inv%d' % (i + 1); back (n, paper, 7); rect (n, 0, 14, 84, 146, blue if a[0] == 'S' else green if a[0] == 'G' else red if a[0] == 'E' else ink); t (n, 42, 80, a, 46, white, True, 'mm'); t (n, 98, 34, b, 30 if len (b) < 14 else 25); t (n, 98, 68, c, 23, ink, False); bars (n, 98, 90, 200, 34, i + 7); t (n, 98, 143, 'DGV-501  LIVING MODULE', 15, ink, False); t (n, 390, 112, d, 24, ink, True, 'rm')
	for i, s in enumerate (('LM-A1', 'LM-A2', 'LM-A3', 'LM-P1', 'LM-P2', 'LM-S1', 'LM-S2', 'LM-F1', 'LM-F2', 'LM-C1')): n = 'id%d' % (i + 1); t (n, 100, 26, s, 34, (60, 63, 68, 255), True, 'mm')
	t ('air', 0, 32, 'CABIN AIR RETURN', 44); t ('air', 0, 80, 'KEEP CLEAR OF LOOSE ITEMS', 27, ink, False)
	for n, a, b in (('power', '28 V DC', '10 A MAX EACH'), ('data', 'DATA', 'NET A   NET B')): t (n, 150, 34, a, 46, ink, True, 'mm'); t (n, 150, 82, b, 26, ink, False, 'mm')
	back ('hot', amber, 8, ink); rect ('hot', 14, 14, 446, 62, ink); t ('hot', 230, 39, 'CAUTION  HOT SURFACE', 34, amber, True, 'mm'); t ('hot', 230, 88, 'PLATES REACH 65 °C', 28, ink, True, 'mm'); t ('hot', 230, 124, 'OPEN SLOWLY', 24, ink, False, 'mm')
	t ('waste', 0, 34, 'WET WASTE', 50); t ('waste', 0, 84, 'SEAL BAG, CLOSE LID', 28, ink, False); t ('potable', 0, 34, 'POTABLE WATER', 46); t ('potable', 0, 84, 'FILTER DUE  90 DAYS', 28, ink, False)
	for n, a, b, c in (('table', 'TABLE', 'FOLD LEG FIRST', 'MAX 40 kg AT 1 g'), ('bunk', 'BERTH', 'STRAPS CLOSED BEFORE BURN', 'MAX 120 kg AT 3 g')): back (n, paper, 7); rect (n, 0, 0, 14, 130, blue); t (n, 28, 30, a, 32); t (n, 28, 68, b, 26, ink, False); t (n, 28, 102, c, 26, ink, False)
	t ('load', 150, 30, 'MAX 25 kg', 40, ink, True, 'mm'); t ('load', 150, 68, 'AT 3 g', 26, ink, False, 'mm')
	back ('med', white, 14); rect ('med', 36, 14, 264, 242, green); rect ('med', 124, 46, 176, 210, white); rect ('med', 68, 102, 232, 154, white); t ('med', 150, 270, 'MEDICAL', 42, ink, True, 'mm'); t ('tools', 200, 40, 'TOOLS', 60, ink, True, 'mm'); t ('tools', 200, 92, 'AND SPARES', 34, ink, False, 'mm')
	t ('warmer', 0, 34, 'OFF', 28); [t ('warmer', a, 34, s, 28, ink, True, 'mm') for a, s in ((180, '45'), (300, '65'), (420, '80'))]; t ('warmer', 520, 34, '°C', 28, ink, False, 'mm'); t ('warmer', 280, 76, 'FOOD WARMER', 26, ink, False, 'mm')
	t ('tap', 0, 45, 'HOT', 38, red); t ('tap', 150, 45, 'COLD', 38, blue); t ('tap', 440, 45, '25 - 250 ml', 34, ink, False, 'rm')
	n = 'exting'; back (n, white, 0); rect (n, 0, 0, 560, 104, red); t (n, 280, 52, 'FIRE EXTINGUISHER', 50, white, True, 'mm'); t (n, 280, 136, 'WATER MIST   1.3 l', 38, ink, True, 'mm')
	for i, (a, b) in enumerate ((('1', 'PULL THE PIN'), ('2', 'AIM AT THE BASE OF THE FIRE'), ('3', 'SQUEEZE, SWEEP SIDE TO SIDE'))): v = 206 + 76 * i; q.ellipse (P_ (n, (22, v - 28), (78, v + 28)), fill=red); t (n, 50, v, a, 40, white, True, 'mm'); t (n, 94, v, b, 27)
	for i, (a, b, c) in enumerate ((('A', green, 'SOLIDS'), ('B', red, 'LIQUIDS'), ('C', blue, 'ELECTRICAL'))): u = 100 + 180 * i; rect (n, u - 44, 430, u + 44, 518, b); t (n, u, 474, a, 62, white, True, 'mm'); t (n, u, 544, c, 25, ink, True, 'mm')
	t (n, 280, 592, 'DGV-501   CHECK GAUGE BEFORE EACH FLIGHT', 21, ink, False, 'mm')
	n = 'exting2'; back (n, paper, 6); t (n, 210, 34, 'INSPECTION', 30, ink, True, 'mm'); [(rect (n, 20, 62 + 44 * i, 400, 64 + 44 * i, ink), t (n, 30, 86 + 44 * i, s, 24, ink, False), t (n, 390, 86 + 44 * i, 'OK', 26, blue, True, 'rm')) for i, s in enumerate (('PRESSURE  12.4 bar', 'MASS  4.1 kg', 'PIN AND SEAL', 'NOZZLE CLEAR', 'BRACKET'))]
	n = 'gauge'; x, y, w, h, _ = LABELS[n]; q.ellipse ([x * K, y * K, (x + w) * K, (y + h) * K], fill=white)
	for a, b, c in ((135, 200, red), (200, 320, green), (320, 405, red)): q.arc ([(x + 18) * K, (y + 18) * K, (x + 162) * K, (y + 162) * K], a, b, fill=c, width=24 * K)
	t (n, 90, 132, 'bar', 24, ink, False, 'mm')
	t ('torch', 0, 30, 'DGV-501', 34, white); t ('torch', 520, 30, '320 lm   2 x CR123', 30, white, False, 'rm'); t ('pen', 0, 22, 'PRESSURISED  -40 / +120 °C', 28, white, False); t ('tape', 260, 30, 'CLOTH TAPE   50 mm x 10 m', 34, (90, 84, 70, 255), True, 'mm'); t ('tool', 210, 30, 'DGV-501  TOOL 07', 36, (66, 68, 72, 255), True, 'mm')
	t ('lens', 256, 16, '24 - 70 mm   1:2.8   Ø 58', 24, (214, 214, 210, 255), False, 'mm'); t ('cam', 150, 34, 'DGV-501', 44, (214, 214, 210, 255), True, 'mm'); [t ('camkeys', 55, 45 + 105 * i, s, 30, (200, 200, 198, 255), True, 'mm') for i, s in enumerate (('MENU', 'VIEW', 'DEL'))]
	for n, a, b, c in (('coffee', 'COFFEE', 'WHITE, NO SUGAR', (92, 58, 36, 255)), ('tea', 'TEA', 'BLACK', (142, 62, 30, 255)), ('juice', 'ORANGE', 'DRINK', (212, 116, 22, 255)), ('lemon', 'LEMON', 'DRINK', (196, 168, 32, 255))): back (n, paper, 10); rect (n, 0, 40, 300, 150, c); t (n, 150, 97, a, 54, white, True, 'mm'); t (n, 150, 184, b, 28, ink, True, 'mm'); t (n, 150, 232, 'ADD 200 ml WATER', 26, ink, False, 'mm'); t (n, 150, 266, 'WAIT 3 MIN', 26, ink, False, 'mm'); bars (n, 50, 300, 200, 60, len (a)); t (n, 150, 388, 'CLOSE CLAMP AFTER USE', 19, ink, False, 'mm')
	t ('mask', 210, 40, 'OXYGEN', 56, ink, True, 'mm'); t ('mask', 210, 100, 'PULL TO START FLOW', 32, ink, True, 'mm'); t ('mask', 210, 150, 'BAG MAY NOT INFLATE', 26, ink, False, 'mm')
	n = 'maskbox'; t (n, 260, 34, 'MASK: PULL DOWN, PLACE OVER NOSE AND MOUTH', 20, ink, True, 'mm'); t (n, 260, 74, 'STRAP BEHIND HEAD.  BREATHE NORMALLY.', 22, ink, False, 'mm'); t (n, 260, 116, 'YOUR OWN MASK FIRST', 28, green, True, 'mm')
	t ('fuse', 60, 20, '15 A', 34, ink, True, 'mm'); t ('fuse', 60, 47, '28 V', 22, ink, False, 'mm')
	plate ('crate', 'CARGO CONTAINER  MEDIUM', (('MASS EMPTY', '64 kg'), ('MASS MAX', '800 kg'), ('LIMIT LOAD', '3 g / 5 g'), ('TIE-DOWNS', '4'), ('SEAL', 'NOT PRESSURISED'), ('SERIAL', 'CC-M 014'))); plate ('crate2', 'CARGO CONTAINER  SMALL', (('MASS EMPTY', '31 kg'), ('MASS MAX', '350 kg'), ('LIMIT LOAD', '3 g / 5 g'), ('TIE-DOWNS', '4'), ('SEAL', 'NOT PRESSURISED'), ('SERIAL', 'CC-S 022')))
	plate ('tank', 'HYDROGEN TANK', (('CONTENTS', 'LIQUID H2'), ('TEMPERATURE', '20 K'), ('WORKING PRESSURE', '2.4 bar'), ('RELIEF', '3.1 bar'), ('INSULATION', '40 LAYERS'), ('SERIAL', 'HT 006'))); plate ('pack', 'SUPPLY PACK', (('OXYGEN', '5 x 20 l   200 bar'), ('WATER', '5 x 20 l'), ('FOOD', '3 CASES'), ('LIMIT LOAD', '3 g / 5 g'), ('FEED', 'MANIFOLD A, B'), ('SERIAL', 'SP 009')))
	plate ('sat', 'SPACECRAFT', (('LAUNCH LOCKS', '6'), ('ARRAY', '2 x 3 PANELS'), ('BUS', '28 V'), ('PROPELLANT', 'N2H4'), ('SEPARATION', 'CLAMP BAND'), ('SERIAL', 'FM 2'))); plate ('module', 'LIVING MODULE', (('CREW', '4'), ('ENDURANCE', '10 DAYS'), ('WORKING PRESSURE', '101 kPa'), ('LIMIT LOAD', '3 g / 5 g'), ('POWER', '28 V   1.8 kW'), ('SERIAL', 'LM 003')))
	for n, a, b, c in (('relief', 'RELIEF VALVE', 'DO NOT COVER', red), ('fill', 'FILL / FEED', 'LH2 ONLY', red)): back (n, white, 8, c); t (n, 210, 70, a, 50, c, True, 'mm'); t (n, 210, 138, b, 38, ink, True, 'mm')
	t ('ground', 150, 32, 'BOND HERE', 40, ink, True, 'mm'); t ('ground', 150, 80, 'BEFORE FILLING', 28, ink, False, 'mm'); t ('shackle', 150, 32, 'TIE DOWN', 44, ink, True, 'mm'); t ('shackle', 150, 80, '20 kN', 34, ink, False, 'mm')
	for n, a, b, c in (('bottle1', 'O₂  OXYGEN', '20 l   200 bar   NO OIL, NO GREASE', green), ('bottle2', 'H₂O  WATER', '20 l   POTABLE   5 bar', blue)): back (n, white, 6); rect (n, 0, 0, 560, 100, c); t (n, 280, 52, a, 62, white, True, 'mm'); t (n, 280, 142, b, 28, ink, True, 'mm')
	n = 'ration'; back (n, paper, 6); rect (n, 0, 0, 150, 180, green); t (n, 75, 90, 'FOOD', 48, white, True, 'mm'); t (n, 170, 40, 'MEALS   36 EA', 38); t (n, 170, 84, 'KEEP BELOW 30 °C', 28, ink, False); bars (n, 170, 112, 300, 48, 5)
	t ('knee', 210, 30, 'DGV-501   KNEEBOARD', 34, (206, 207, 206, 255), True, 'mm')
	n = 'sep'; back (n, amber, 6, ink); t (n, 230, 50, 'SEPARATION PLANE', 42, ink, True, 'mm'); t (n, 230, 106, 'KEEP FINGERS CLEAR', 32, ink, False, 'mm')
	n = 'access'; back (n, amber, 8, ink); rect (n, 14, 14, 446, 66, ink); t (n, 230, 41, 'CAUTION  28 V DC', 38, amber, True, 'mm'); t (n, 230, 100, 'OPEN BUS TIE BEFORE WORK', 27, ink, True, 'mm'); t (n, 230, 142, 'WIRING LIST: SYSTEMS PAGE', 25, ink, False, 'mm')
	t ('spare', 150, 30, '4 x 15 A', 36, ink, True, 'mm'); [rect ('loadbar', a, 14, a + 34, 26, ink) for a in range (0, 512, 64)]
	a = np.asarray (im.resize ((LSW, LSH), Image.BOX), np.float32) / 255; m = a[..., 3:]
	from scipy import ndimage as nd          # (what is transparent takes the colour of what is next to it: no pale fringe)
	i = nd.distance_transform_edt (m[..., 0] < .6, return_distances=False, return_indices=True); near = a[i[0], i[1], :3]; a[..., :3] = np.where (m < .6, near, a[..., :3])
	w = P.fbm (2048, 30, 4, 700)[:LSH, :LSW]; a[..., :3] *= (1 + .02 * w)[..., None]; a[..., 3] *= np.clip (1.0 - .35 * np.maximum (0, w - 1.1), 0, 1); save ('dgvl_labels', Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8)), 'color')
