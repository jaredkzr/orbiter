#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The textures of the DG-V's machinery and of its instruments (outside Blender).

    out/assetvenv/bin/python dgv_mech_tex.py <work dir> [<Textures dir>]

dgvb_mech: the palette of finishes (dgv_kit.FINISH): one square each, with its smoothness (_rghn) and metalness
(_metal). dgvb_console: the instrument screens as they look when lit, 4 x 4 cells (dgv_mech.cabin has their order:
primary flight, systems, clock, navigation, keypad, engine, status, switches). Plain drawings of our own."""

import ast, json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname (os.path.abspath (__file__))
ENC = os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py'))

def finishes ():
	"""PALETTE and FINISH out of dgv_kit.py (which only runs inside Blender)"""
	out = {}
	for n in ast.parse (open (os.path.join (HERE, 'dgv_kit.py')).read ()).body:
		if isinstance (n, ast.Assign) and n.targets[0].id in ('PALETTE', 'FINISH'): out[n.targets[0].id] = ast.literal_eval (n.value)
	return out['PALETTE'], out['FINISH']

def palette (size=512):
	n, F = finishes (); c = size // n
	rgb = np.full ((size, size, 3), 90, np.uint8); sm = np.full ((size, size), 90, np.uint8); mt = np.zeros ((size, size), np.uint8)
	for i, (col, s, m) in enumerate (F.values ()):
		y, x = i // n * c, i % n * c
		rgb[y:y + c, x:x + c] = col; sm[y:y + c, x:x + c] = round (s * 255); mt[y:y + c, x:x + c] = round (m * 255)
	return Image.fromarray (rgb), Image.fromarray (sm), Image.fromarray (mt)

def font (px):
	for p in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/TTF/DejaVuSans-Bold.ttf'):
		if os.path.exists (p): return ImageFont.truetype (p, px)
	return ImageFont.load_default ()

def console (size=1024):
	im = Image.new ('RGB', (size, size), (4, 6, 9)); C = size // 4
	G, W, B, A, M, D = (60, 230, 120), (225, 232, 238), (70, 160, 250), (250, 175, 50), (230, 80, 200), (70, 84, 98)
	def cell (i):
		t = Image.new ('RGB', (C, C), (5, 9, 14)); return t, ImageDraw.Draw (t)
	def put (i, t): im.paste (t, (i % 4 * C, i // 4 * C))
	f1, f2, f3 = font (C // 14), font (C // 9), font (C // 20)
	# 0: attitude, tapes
	t, d = cell (0)
	d.rectangle ((44, 30, C - 44, 170), fill=(22, 78, 150)); d.polygon (((44, 112), (C - 44, 92), (C - 44, 170), (44, 170)), fill=(112, 72, 34)); d.line (((44, 112), (C - 44, 92)), fill=W, width=2)
	for k in (-2, -1, 1, 2): y = 102 + k * 20; d.line (((C / 2 - 22, y + 2), (C / 2 + 22, y - 2)), fill=W, width=1)
	d.line (((C / 2 - 40, 102), (C / 2 - 14, 102), (C / 2 - 8, 110)), fill=A, width=3); d.line (((C / 2 + 40, 102), (C / 2 + 14, 102), (C / 2 + 8, 110)), fill=A, width=3)
	for x in (6, C - 38):
		d.rectangle ((x, 30, x + 32, 170), fill=(18, 24, 32))
		for k in range (7): d.line (((x + (22 if x < 50 else 0), 40 + k * 20), (x + (32 if x < 50 else 10), 40 + k * 20)), fill=W, width=1)
		d.rectangle ((x, 92, x + 32, 112), outline=W, fill=(0, 0, 0)); d.text ((x + 3, 94), '000', font=f1, fill=G)
	d.arc ((C / 2 - 60, 182, C / 2 + 60, 302), 180, 360, fill=W, width=2)
	for k in range (9): a = math.pi * k / 8; d.line (((C / 2 + 60 * math.cos (a), 242 - 60 * math.sin (a)), (C / 2 + 52 * math.cos (a), 242 - 52 * math.sin (a))), fill=W, width=1)
	d.line (((C / 2, 188), (C / 2, 242)), fill=M, width=3); d.text ((8, 6), 'ATT  HOLD', font=f1, fill=G); d.text ((C - 90, 6), 'SURFACE', font=f1, fill=B); put (0, t)
	# 1: the ship's systems: tanks, reactors, buses
	t, d = cell (1); d.text ((8, 6), 'POWER', font=f1, fill=W); d.text ((C // 2 + 6, 6), 'LH2', font=f1, fill=W)
	for k in (0, 1):
		x = 26 + k * 56; d.rounded_rectangle ((x, 34, x + 36, 96), 8, outline=G, width=2); d.rectangle ((x + 6, 60, x + 30, 90), fill=(24, 110, 60)); d.text ((x + 8, 38), 'AB'[k], font=f1, fill=G); d.line (((x + 18, 96), (x + 18, 120)), fill=G, width=2)
	d.line (((20, 120), (122, 120)), fill=G, width=4)
	for k in range (4): x = 24 + k * 26; d.line (((x + 6, 120), (x + 6, 142)), fill=G, width=2); d.rectangle ((x, 142, x + 14, 160), outline=A if k == 3 else G, width=2)
	for k in range (3): x = C // 2 + 12 + k * 36; d.rectangle ((x, 34, x + 24, 160), outline=B, width=2); d.rectangle ((x + 3, 62 + 14 * k, x + 21, 157), fill=(36, 92, 160))
	for k, (a, b, c) in enumerate ((('CABIN', '101.3 kPa', G), ('LOOP A', '291 K', G), ('LOOP B', '294 K', G), ('RADIATOR', 'STOWED', A))): d.text ((8, 176 + k * 19), a, font=f1, fill=D); d.text ((118, 176 + k * 19), b, font=f1, fill=c)
	put (1, t)
	# 2: clock and standby
	t, d = cell (2); d.text ((70, 20), 'MET', font=f2, fill=D); d.text ((30, 66), '00:00:00', font=font (C // 7), fill=G); d.line (((20, 120), (C - 20, 120)), fill=D, width=2); d.ellipse ((58, 136, 198, 246), outline=W, width=3); d.line (((70, 192), (186, 192)), fill=A, width=3); put (2, t)
	# 3: map, ground track
	t, d = cell (3); d.rectangle ((6, 30, C - 6, 160), fill=(10, 30, 52), outline=D)
	for k in range (1, 6): d.line (((6 + k * 41, 30), (6 + k * 41, 160)), fill=(28, 52, 78)); d.line (((6, 30 + k * 22), (C - 6, 30 + k * 22)), fill=(28, 52, 78))
	d.line ([(6 + i * 2, 95 - 42 * math.sin (i / 19)) for i in range (122)], fill=G, width=2); d.ellipse ((118, 60, 130, 72), outline=A, width=3)
	d.text ((8, 6), 'NAV', font=f1, fill=W); [d.text ((8, 170 + k * 20), s, font=f1, fill=c) for k, (s, c) in enumerate ((('APO  ---', B), ('PER  ---', B), ('INC  28.5', G), ('TGT  NONE', A)))]; put (3, t)
	# 4: keypad
	t, d = cell (4)
	for j in range (4):
		for i in range (6): x, y = 8 + i * 41, 10 + j * 60; d.rounded_rectangle ((x, y, x + 34, y + 50), 5, fill=(26, 32, 40), outline=D); d.text ((x + 11, y + 13), 'ABCDEF123456789+-0.<>#=*'[j * 6 + i], font=f2, fill=W)
	put (4, t)
	# 5: engines
	t, d = cell (5); d.text ((8, 6), 'ENGINES', font=f1, fill=W)
	for k in range (2):
		cx = 66 + k * 124; d.arc ((cx - 46, 40, cx + 46, 132), 140, 400, fill=D, width=8); d.arc ((cx - 46, 40, cx + 46, 132), 140, 150, fill=G, width=8); d.text ((cx - 12, 74), '0', font=f2, fill=G); d.text ((cx - 14, 104), '% N', font=f3, fill=D)
	for k, s in enumerate (('CORE T', 'CHAMBER', 'TURBINE')): d.text ((8, 150 + k * 32), s, font=f1, fill=D); d.rectangle ((100, 154 + k * 32, 240, 166 + k * 32), outline=D); d.rectangle ((100, 154 + k * 32, 122 + 14 * k, 166 + k * 32), fill=G)
	put (5, t)
	# 6: status list
	t, d = cell (6); d.text ((8, 6), 'STATUS', font=f1, fill=W)
	for k, (s, c) in enumerate ((('GEAR DOWN', G), ('NOSE CLOSED', G), ('BAY CLOSED', G), ('HATCH LOCKED', G), ('RCS ARMED', B), ('SAFE: BRAKE', A), ('NO FAULTS', G))): d.rectangle ((10, 36 + k * 30, 24, 50 + k * 30), fill=c); d.text ((34, 34 + k * 30), s, font=f1, fill=c)
	put (6, t)
	# 7: lit switch legends
	t, d = cell (7)
	for j in range (5):
		for i in range (3): x, y = 10 + i * 82, 10 + j * 48; c = (G, G, A, B, G, D, G)[(i + 2 * j) % 7]; d.rectangle ((x, y, x + 70, y + 36), fill=tuple (v // 7 for v in c), outline=c, width=2); d.text ((x + 8, y + 9), ('PWR', 'LTS', 'VENT', 'COM', 'O2', 'SPR', 'HTR')[(i + 2 * j) % 7], font=f1, fill=c)
	put (7, t)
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
	w = S (.06, .92) ** 1.4; an = np.arange (size) / size * 2 * math.pi          # (0 up to the seam's row, v 0.97)
	tubes = 1 - .10 * (.5 + .5 * np.cos (72 * an))[None, :]          # (the chamber wall's channels)
	rgb = base[None] * (1 - w[..., None]) + np.array ((206, 192, 170), np.float32) * (w * tubes)[..., None]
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
	a, b, c = palette (); con = console ()
	g = Image.new ('L', (64, 64), round (.82 * 255)); z = Image.new ('L', (64, 64), 0)
	ta, tb, tc = throat (work)
	for name, img, kind in (('throat', ta, 'color'), ('throat_rghn', tb, 'gray'), ('throat_metal', tc, 'gray'), ('mech', a, 'color'), ('mech_rghn', b, 'gray'), ('mech_metal', c, 'gray'), ('console', con, 'color'), ('console_rghn', g, 'gray'), ('console_metal', z, 'gray')):
		p = os.path.join (work, 'dgvb_%s.png' % name); img.save (p)
		if tex: subprocess.check_call ([sys.executable, ENC, p, os.path.join (tex, 'DeltaGliderV', 'dgvb_%s.dds' % name), kind])

if __name__ == '__main__': main ()
