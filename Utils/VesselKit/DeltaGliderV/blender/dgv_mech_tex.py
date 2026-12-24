#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's instruments and its engines' throats (outside Blender; after dgv_paint.py, whose lower atlas throat () reads).

    out/assetvenv/bin/python dgv_mech_tex.py <work dir> [<Textures dir>]

dgvb_console: the screens as they look when lit, 4 x 2 cells (dgv_mech.cabin has their order: primary flight, systems,
standby, navigation, keypad, engines, status, switches). Plain drawings of our own. The vessel lights them by the
material's emission. dgvb_throat: see throat ()."""

import json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname (os.path.abspath (__file__))
ENC = os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py'))

def font (px, bold=False, mono=False):
	for p in ('/usr/share/fonts/truetype/dejavu/DejaVuSans%s%s.ttf' % ('Mono' if mono else '', '-Bold' if bold else ''), '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'):
		if os.path.exists (p): return ImageFont.truetype (p, px)
	return ImageFont.load_default ()

def console (size=2048):
	"""the screens, 4 x 2 cells; each drawn at twice its size and reduced"""
	C = size // 4; K = 2; N = 512; im = Image.new ('RGB', (size, size // 2), (3, 4, 6))
	G, W, B, A, M, D, L = (96, 222, 140), (222, 228, 232), (92, 170, 236), (240, 176, 72), (214, 104, 196), (104, 116, 128), (44, 52, 62)
	BG = (7, 10, 14); rnd = np.random.default_rng (3)
	class Cell:
		def __init__ (self): self.i = Image.new ('RGB', (N * K, N * K), BG); self.d = ImageDraw.Draw (self.i)
		def s (self, q): return [tuple (v * K for v in p) for p in q]
		def line (self, q, c=W, w=2): self.d.line (self.s (q), fill=c, width=round (w * K), joint='curve')
		def box (self, x0, y0, x1, y1, c=None, fill=None, w=2, r=0): self.d.rounded_rectangle ((x0 * K, y0 * K, x1 * K, y1 * K), r * K, outline=c, fill=fill, width=round (w * K))
		def poly (self, q, fill): self.d.polygon (self.s (q), fill=fill)
		def arc (self, x, y, r, a0, a1, c=W, w=2): self.d.arc (((x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K), a0, a1, fill=c, width=round (w * K))
		def dot (self, x, y, r, c=None, fill=None, w=2): self.d.ellipse (((x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K), outline=c, fill=fill, width=round (w * K))
		def text (self, x, y, t, c=W, px=18, a='la', bold=False, mono=True): self.d.text ((x * K, y * K), t, font=font (px * K, bold, mono), fill=c, anchor=a)
		def head (self, t, r=''): self.box (0, 0, N, 34, fill=(16, 22, 30), w=0); self.text (12, 17, t, W, 19, 'lm', True, False); self.text (N - 12, 17, r, B, 17, 'rm'); self.line (((0, 34), (N, 34)), L, 1.5)
		def put (self, k): im.paste (self.i.resize ((C, C), Image.LANCZOS), (k % 4 * C, k // 4 * C))
	# 0: primary flight: attitude with its ladder, speed and height tapes, the compass arc below
	t = Cell (); sky, gnd = (28, 74, 124), (92, 66, 42); cx, cy, r = 256, 196, 140; tilt = math.radians (-4)
	lay = Cell (); lay.box (0, 0, N, N, fill=sky, w=0); hx, hy = math.cos (tilt), math.sin (tilt); H0 = 14
	pt = lambda x, y: (cx + x * hx - (y + H0) * hy, cy + x * hy + (y + H0) * hx)
	lay.poly ((pt (-400, 0), pt (400, 0), pt (400, 500), pt (-400, 500)), gnd); lay.line ((pt (-400, 0), pt (400, 0)), W, 2.5)
	for k in range (-5, 6):
		if k: x = 46 if k % 2 == 0 else 24; lay.line ((pt (-x, -k * 26), pt (x, -k * 26)), W, 1.6)
		if k and k % 2 == 0: q = pt (62, -k * 26); lay.text (q[0], q[1], str (abs (k) * 5), W, 14, 'mm')
	mk = Image.new ('L', lay.i.size, 0); ImageDraw.Draw (mk).rounded_rectangle ([v * K for v in (cx - r, 52, cx + r, 340)], 22 * K, fill=255); t.i.paste (lay.i, (0, 0), mk)
	t.line (((cx - 74, cy), (cx - 30, cy), (cx - 30, cy + 12)), A, 4.5); t.line (((cx + 74, cy), (cx + 30, cy), (cx + 30, cy + 12)), A, 4.5); t.dot (cx, cy, 4, fill=A)
	t.dot (cx + 20, cy - 34, 11, G, w=2.5); t.line (((cx - 6, cy - 34), (cx + 9, cy - 34)), G, 2.5); t.line (((cx + 31, cy - 34), (cx + 46, cy - 34)), G, 2.5)
	for x0, x1, tick, v, st, lab in ((14, 92, 80, 0, 20, 'IAS'), (420, 498, 432, 0, 100, 'ALT')):
		t.box (x0, 52, x1, 340, L, (14, 19, 26), 1.5)
		for k in range (-6, 7):
			y = cy - k * 22; e = 14 if k % 2 == 0 else 8; t.line (((tick, y), (tick + (e if x0 < 100 else -0) , y)) if x0 < 100 else ((x0, y), (x0 + e, y)), D, 1.5)
			if k % 2 == 0 and k and k * st >= 0: t.text (tick - 6 if x0 < 100 else x0 + 20, y, str (k * st), W, 14, 'rm' if x0 < 100 else 'lm')
		t.box (x0, cy - 17, x1, cy + 17, W, (0, 0, 0), 2); t.text (x1 - 10 if x0 < 100 else x1 - 10, cy, '0', G, 22, 'rm', True); t.text ((x0 + x1) / 2, 354, lab, D, 14, 'mm')
	t.text (12, 26, 'ATT HOLD', G, 17, 'lm', True); t.text (256, 26, 'SURF', B, 17, 'mm', True); t.text (500, 26, 'AP OFF', A, 17, 'rm', True)
	t.arc (256, 540, 160, 214, 326, W, 2.5)
	for k in range (-5, 6): a = math.radians (270 + k * 10); e = 16 if k % 3 == 0 else 9; t.line (((256 + 160 * math.cos (a), 540 + 160 * math.sin (a)), (256 + (160 - e) * math.cos (a), 540 + (160 - e) * math.sin (a))), W, 1.8); k % 3 == 0 and t.text (256 + 130 * math.cos (a), 540 + 130 * math.sin (a), '%02d' % (15 + k), W, 15, 'mm')
	t.poly (((256, 376), (247, 362), (265, 362)), A); t.box (226, 480, 286, 506, W, (0, 0, 0), 1.8); t.text (256, 493, '154', G, 19, 'mm', True); t.put (0)
	# 1: systems: reactors, buses, tanks, loops
	t = Cell (); t.head ('SYSTEMS', 'PWR / PROP / THERM')
	for k, n in enumerate ('AB'):
		x = 26 + k * 104; t.box (x, 52, x + 78, 128, G, (12, 30, 22), 2.2, 10); t.text (x + 39, 74, 'RX ' + n, W, 16, 'mm', True); t.text (x + 39, 102, '2.0 %', G, 17, 'mm'); t.line (((x + 39, 128), (x + 39, 154)), G, 3)
	t.line (((22, 154), (214, 154)), G, 5); t.text (222, 154, 'MAIN', D, 13, 'lm')
	for k, (n, c) in enumerate ((('AV', G), ('LSS', G), ('RCS', G), ('AUX', A))): x = 26 + k * 48; t.line (((x + 18, 154), (x + 18, 178)), c, 3); t.box (x, 178, x + 37, 206, c, (13, 18, 24), 2, 4); t.text (x + 18, 192, n, c, 13, 'mm', True)
	t.text (300, 54, 'LH2', D, 15); t.text (440, 54, 'O2', D, 15)
	for k, (f, c) in enumerate (((1, B), (1, B), (.98, B), (.97, W))): x = 286 + k * 54; t.box (x, 78, x + 38, 184, c, None, 2, 8); t.box (x + 5, 84 + (1 - f) * 90, x + 33, 179, fill=tuple (v // 2 for v in c), w=0, r=5); t.text (x + 19, 198, '%d' % (f * 100), c, 14, 'mm')
	t.line (((14, 224), (498, 224)), L, 1.5)
	for k, (a, v, u, c) in enumerate ((('CABIN PRESS', '101.3', 'kPa', G), ('CABIN TEMP', '294', 'K', G), ('LOOP A', '291', 'K', G), ('LOOP B', '294', 'K', G), ('RADIATOR', 'STOWED', '', A), ('O2 PARTIAL', '21.2', 'kPa', G), ('CO2', '0.31', 'kPa', G))):
		y = 250 + k * 36; t.text (18, y, a, D, 18, 'lm'); t.text (300, y, v, c, 20, 'rm', True); t.text (308, y, u, D, 15, 'lm'); t.box (376, y - 7, 494, y + 7, L, None, 1.5)
		if u: t.box (378, y - 5, 378 + 22 + 12 * ((k * 5) % 7), y + 5, fill=c, w=0)
	t.put (1)
	# 2: standby: clock, small horizon
	t = Cell (); t.text (256, 34, 'MET', D, 28, 'mm'); t.text (256, 84, '000:00:00', G, 66, 'mm', True); t.line (((30, 134), (482, 134)), L, 2); t.text (30, 164, 'UTC', D, 24, 'lm'); t.text (482, 164, '14:25:12', W, 32, 'rm')
	t.dot (256, 340, 130, D, sky, 3); t.d.pieslice ([v * K for v in (126, 210, 386, 470)], 0, 180, fill=gnd); t.dot (256, 340, 130, W, None, 3); t.line (((126, 340), (386, 340)), W, 3); t.line (((186, 340), (236, 340), (256, 356), (276, 340), (326, 340)), A, 6); t.put (2)
	# 3: navigation: ground track over a grid, orbit figures
	t = Cell (); t.head ('NAV', 'EARTH')
	t.box (10, 46, 502, 300, L, (10, 20, 32), 1.5)
	for pts in (((60, 90), (120, 80), (160, 104), (150, 140), (118, 150), (128, 184), (152, 210), (140, 262), (122, 240), (112, 190), (84, 150), (56, 120)), ((248, 96), (300, 84), (390, 80), (452, 100), (440, 134), (400, 150), (372, 142), (350, 172), (330, 150), (300, 132), (262, 130)), ((254, 144), (300, 146), (318, 176), (296, 232), (280, 238), (268, 196), (246, 174)), ((418, 214), (452, 206), (466, 232), (440, 246), (416, 238))): t.poly (pts, (28, 46, 50)); t.line ((*pts, pts[0]), (58, 88, 88), 1.5)
	for k in range (1, 6): t.line (((10 + k * 82, 46), (10 + k * 82, 300)), (24, 38, 54), 1)
	for k in range (1, 4): t.line (((10, 46 + k * 63), (502, 46 + k * 63)), (24, 38, 54), 1)
	for ph, c in ((0, G), (22, (50, 118, 78)), (44, (34, 78, 54))): t.line ([(12 + i * 4, 173 - 72 * math.sin ((i * 4 - ph) / 78.3)) for i in range (123)], c, 2.6 if ph == 0 else 1.8)
	t.dot (150, 104, 8, A, None, 3); t.line (((150, 90), (150, 118)), A, 1.8); t.line (((136, 104), (164, 104)), A, 1.8); t.poly (((330, 238), (322, 254), (338, 254)), M)
	for k, (a, v, c) in enumerate ((('APO', '---.- km', B), ('PER', '---.- km', B), ('INC', '28.52 deg', G), ('LAN', '---.- deg', G), ('TGT', 'NONE', A))): t.text (18, 326 + k * 37, a, D, 20, 'lm'); t.text (236, 326 + k * 37, v, c, 20, 'rm')
	t.box (268, 312, 498, 496, L, (11, 16, 22), 1.5); t.dot (383, 404, 46, B, (16, 38, 62), 2); t.arc (383, 404, 70, 0, 360, G, 2); t.dot (443, 368, 5, fill=W); t.put (3)
	# 4: keypad
	t = Cell (); t.box (12, 12, 500, 96, L, (9, 20, 15), 2, 4); t.text (28, 54, 'PROG 00', G, 38, 'lm', True); t.text (484, 54, 'READY', G, 26, 'rm')
	for j in range (4):
		for i in range (6): x, y = 12 + i * 83, 112 + j * 100; e = j == 3 and i > 3; t.box (x, y, x + 73, y + 88, (58, 66, 76), (24, 42, 34) if e else (25, 30, 37), 2, 9); t.text (x + 36, y + 45, ('A 1 2 3 LAT CLR B 4 5 6 LNG DEL C 7 8 9 ALT BRT D - 0 . EXE ENT').split ()[j * 6 + i], G if e else W, 24 if i == 4 or i == 5 else 34, 'mm', True)
	t.put (4)
	# 5: engines
	t = Cell (); t.head ('ENGINES', 'NTR 1 + 2')
	for k in (0, 1):
		x = 132 + k * 248; t.arc (x, 152, 88, 135, 405, L, 14); t.arc (x, 152, 88, 135, 141, G, 14); t.arc (x, 152, 88, 378, 405, (120, 52, 44), 14)
		for q in range (11): a = math.radians (135 + 27 * q); t.line (((x + 76 * math.cos (a), 152 + 76 * math.sin (a)), (x + 68 * math.cos (a), 152 + 68 * math.sin (a))), D, 1.8)
		t.text (x, 146, '0.0', G, 40, 'mm', True); t.text (x, 180, '% THRUST', D, 14, 'mm'); t.text (x, 226, 'ENG %d' % (k + 1), W, 18, 'mm', True)
	for k, (a, v, u, f) in enumerate ((('CORE', '412', 'K', .14), ('CHAMBER', '0.0', 'MPa', .02), ('TURBOPUMP', '0', 'rpm', .02), ('NOZZLE', '296', 'K', .10), ('GIMBAL', '0.0', 'deg', .5))):
		y = 270 + k * 48; t.text (16, y, a, D, 19, 'lm')
		for q in (0, 1): x = 170 + q * 170; t.box (x, y - 9, x + 84, y + 9, L, (13, 18, 24), 1.5); t.box (x + 2, y - 7, x + 2 + 80 * f, y + 7, fill=G, w=0) if a != 'GIMBAL' else t.line (((x + 42, y - 8), (x + 42, y + 8)), G, 3); t.text (x + 154, y, v, G, 19, 'rm', True)
		t.text (505, y + 17, u, D, 11, 'rm')
	t.put (5)
	# 6: status
	t = Cell (); t.head ('STATUS', '1 / 3')
	for k, (a, v, c) in enumerate ((('GEAR', 'DOWN LOCKED', G), ('NOSE DOORS', 'CLOSED', G), ('BAY DOORS', 'CLOSED', G), ('HATCH', 'LOCKED', G), ('RCS', 'ARMED', B), ('AIRBRAKE', 'STOWED', G), ('PARK BRAKE', 'SET', A), ('LIFE SUPPORT', 'NOMINAL', G), ('DATA LINK', 'STANDBY', D))): y = 62 + k * 46; t.dot (24, y, 7, fill=c); t.text (46, y, a, W, 21, 'lm'); t.text (498, y, v, c, 21, 'rm', True); t.line (((14, y + 23), (498, y + 23)), (22, 28, 36), 1.2)
	t.box (14, 472, 498, 504, None, (14, 34, 24), 0, 4); t.text (256, 488, 'NO FAULTS', G, 20, 'mm', True); t.put (6)
	# 7: overhead: legends of the lit switches
	t = Cell (); nm = 'BUS A,BUS B,XTIE,FAN 1,FAN 2,O2,PUMP A,PUMP B,HTR,DUMP,COM 1,COM 2,STROBE,NAV LT,CABIN'.split (',')
	for j in range (5):
		for i in range (3): c = A if nm[j * 3 + i] in ('XTIE', 'DUMP') else W; x, y = 14 + i * 166, 14 + j * 100; t.box (x, y, x + 152, y + 84, (52, 60, 70), (20, 25, 31), 2.5, 8); t.text (x + 76, y + 32, nm[j * 3 + i], c, 27, 'mm', True); on = nm[j * 3 + i] not in ('XTIE', 'DUMP', 'HTR'); t.box (x + 34, y + 58, x + 118, y + 68, None, G if on else (40, 46, 54), 0, 3)
	t.put (7)
	return im

def throat (work, size=512, t0=0.10):
	"""the bells' throats (dgv_build.throats has the layout): from the lining's own painted tone at the seam, sampled round
	the bell from the finished atlas, to a pale chamber; the core's face with its coolant channels in the corner.
	The vessel lights this texture by the material's emission: where it is dark nothing glows."""
	D = json.load (open (os.path.join (work, 'design.json')))['eng']; Q = np.load (os.path.join (work, 'atlas_low.npz'))
	pos = Q['pos']; ok = (Q['cls'] > 0) & (np.abs (pos[..., 0]) > .8)
	t = (pos[..., 2] - D['throat']) / (D['exit'] - D['throat']); dx = np.abs (pos[..., 0]) - D['x']; dy = pos[..., 1] - D['y']; r = np.hypot (dx, dy)
	rb = .22 + (D['exit_r'] - .22) * (1 - (1 - np.clip (t, 0, 1)) ** 2) ** .75
	y, x = np.nonzero (ok & (t > t0) & (t < t0 + .025) & (np.abs (r - rb + .022) < .008))
	k = ((np.arctan2 (dy[y, x], dx[y, x]) / (2 * math.pi)) % 1 * size).astype (int) % size
	def ring (name, div):
		im = np.asarray (Image.open (os.path.join (work, name)), np.float32); im = im.reshape (im.shape[0], im.shape[1], -1)[y // div, x // div]
		w = np.bincount (k, minlength=size); a = np.stack ([np.bincount (k, im[:, c], size) for c in range (im.shape[1])], 1)
		g = np.exp (-.5 * (np.arange (-12, 13) / 5.) ** 2); pad = lambda v: np.convolve (np.concatenate ([v[-12:], v, v[:12]]), g, 'valid')
		return np.stack ([pad (a[:, c]) / np.maximum (pad (w), 1e-6) for c in range (a.shape[1])], 1)
	print ('throat: %d texels of the lining at the seam' % len (y))
	base, sm0, mt0 = ring ('dgvb_low.png', 1), ring ('dgvb_low_rghn.png', 2), ring ('dgvb_low_metal.png', 4)
	h = int (size * .7); s = np.clip ((np.arange (size) + .5) / h, 0, 1)[:, None]          # 0 at the seam, 1 at the chamber's end
	S = lambda a, b: (lambda q: q * q * (3 - 2 * q)) (np.clip ((s - a) / (b - a), 0, 1))
	w = S (.24, .66) ** 1.25;          # (nothing before .24, a quarter of the way in: no edge to be seen where the group begins; the throat is at .5)
	an = np.arange (size) / size * 2 * math.pi          # (0 up to the seam's row, v 0.97)
	tubes = 1 - .10 * (.5 + .5 * np.cos (72 * an))[None, :]          # (the chamber wall's channels)
	rgb = np.array ((206, 192, 170), np.float32) * (w * tubes)[..., None]
	sm = sm0[None, :, 0] * (1 - w) + 70 * w; mt = mt0[None, :, 0] * (1 - w)
	# the core's face: pale, with rings of channels
	n = int (size * .28); yy, xx = np.mgrid[0:n, 0:n]; px = (xx + .5) / n * 2 - 1; py = 1 - (yy + .5) / n * 2; rr = np.hypot (px, py)
	f = np.ones ((n, n), np.float32)
	for i in range (0, 6):
		m = max (1, 6 * i); q = i * .155
		for j in range (m): a = 2 * math.pi * (j + .5 * (i % 2)) / m; f = np.minimum (f, .22 + .78 * np.clip ((np.hypot (px - q * math.cos (a), py - q * math.sin (a)) - .036) / .02, 0, 1))
	rgb[size - n:, :n] = np.array ((214, 200, 178), np.float32) * (f * (1 - .25 * np.clip ((rr - .75) / .25, 0, 1)))[..., None]; sm[size - n:, :n] = 70; mt[size - n:, :n] = 0
	im = lambda a: Image.fromarray (np.clip (a, 0, 255).astype (np.uint8))
	return im (rgb), im (sm), im (mt)

def main ():
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 else None
	os.makedirs (work, exist_ok=True)
	g = Image.new ('L', (64, 64), round (.80 * 255)); z = Image.new ('L', (64, 64), 0)
	ta, tb, tc = throat (work)
	for name, img, kind in (('throat', ta, 'color'), ('throat_rghn', tb, 'gray'), ('throat_metal', tc, 'gray'), ('console', console (), 'color'), ('console_rghn', g, 'gray'), ('console_metal', z, 'gray')):
		p = os.path.join (work, 'dgvb_%s.png' % name); img.save (p)
		if tex: subprocess.check_call ([sys.executable, ENC, p, os.path.join (tex, 'DeltaGliderV', 'dgvb_%s.dds' % name), kind])

if __name__ == '__main__': main ()
