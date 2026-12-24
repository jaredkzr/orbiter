#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints what dgv_safety.py needs: dgvl_safety (labels, alpha), dgvl_smoke (a puff at eight strengths, plain haze at eight), dgvl_flame
(four shapes of a flame, over them four of one without weight). Outside Blender:
out/assetvenv/bin/python dgv_safety_paint.py <work dir> <Textures dir>. LABEL: each label's place, read by dgv_safety.py."""

LW, LH = 1024, 512
SMOKE, MIST, FLAME = 28, 24, 4          # quads of each kind (dgvp_smoke.msh)
LABEL = {'fuses': (0, 0, 480, 80), 'access2': (500, 0, 480, 80), 'access3': (0, 90, 480, 80), 'oxygen': (500, 90, 480, 160), 'ext': (0, 180, 400, 150), 'fuse_title': (0, 340, 400, 50), 'spares': (420, 340, 200, 50),
	'lamps': (0, 400, 160, 100), 'fan': (168, 400, 160, 100), 'heater': (336, 400, 160, 100), 'gas': (504, 400, 160, 100), 'module': (672, 400, 160, 100), 'display': (840, 400, 160, 100)}
def main ():
	import os, subprocess, sys
	import numpy as np
	from PIL import Image, ImageDraw
	import dgv_panel_paint as P
	work, tex = sys.argv[1:3]; os.makedirs (work, exist_ok=True); k = 2; im = Image.new ('RGBA', (LW * k, LH * k), (235, 234, 228, 0)); q = ImageDraw.Draw (im); light, dark, red, green = (235, 234, 228, 255), (24, 28, 34, 255), (190, 30, 22, 255), (18, 112, 62, 255)
	def text (n, rows, col):
		x, y, w, h = LABEL[n]
		for s, z, cy, b in rows: q.text (((x + w / 2) * k, (y + cy) * k), s, font=P.font (z, b, k), fill=col, anchor='mm')
	text ('fuses', [('FUSES', 58, 42, True)], light); text ('access2', [('ACCESS 2', 58, 42, True)], light); text ('access3', [('ACCESS 3', 58, 42, True)], light); text ('fuse_title', [('PULL TO CHECK', 38, 26, True)], dark); text ('spares', [('SPARES', 40, 26, True)], dark)
	x, y, w, h = LABEL['oxygen']; q.rounded_rectangle ([x * k, y * k, (x + w) * k - 1, (y + h) * k - 1], 18 * k, fill=green); text ('oxygen', [('OXYGEN', 82, 62, True), ('MASKS INSIDE', 40, 126, False)], light)
	x, y, w, h = LABEL['ext']; q.rounded_rectangle ([x * k, y * k, (x + w) * k - 1, (y + h) * k - 1], 14 * k, fill=red); text ('ext', [('FIRE', 74, 48, True), ('WATER MIST', 48, 112, True)], light)
	for n, a, b in (('lamps', 'CABIN', 'LAMPS'), ('fan', 'CABIN', 'FAN'), ('heater', 'CABIN', 'HEATER'), ('gas', 'O2 / N2', 'SUPPLY'), ('module', 'LIVING', 'MODULE'), ('display', 'RIGHT', 'DISPLAY')): text (n, [(a, 38, 28, True), (b, 38, 72, True)], dark)
	# smoke: 8 x 2 cells of 128
	n = 128; yy, xx = np.mgrid[0:n, 0:n] / (n - 1) * 2 - 1; r = np.hypot (xx, yy); S = np.zeros ((2 * n, 8 * n, 4), np.float32); S[..., :3] = 1
	for i in range (8):
		c = P.fbm (n, 48, 4, 20 + i); a = np.clip (1 - r / (.86 + .10 * c), 0, 1) ** 1.5 * np.clip (.78 + .32 * c, .2, 1.2) * np.clip ((.985 - r) / .12, 0, 1); S[:n, i * n:(i + 1) * n, 3] = np.clip (a, 0, 1) * (i + 1) / 8 * .62; S[:n, i * n:(i + 1) * n, :3] = np.clip (.86 + .10 * P.fbm (n, 30, 3, 40 + i), .6, 1)[..., None]
		S[n:, i * n:(i + 1) * n, 3] = (i + 1) / 8 * .55; S[n:, i * n:(i + 1) * n, :3] = .62          # (sRGB: the haze is darker than a puff)
	# flames: 4 x 2 cells of 128: with weight a tongue; without, a pale round flame
	F = np.zeros ((2 * n, 4 * n, 4), np.float32); mix = lambda a, b, t: np.array (a) * (1 - t[..., None]) + np.array (b) * t[..., None]
	for i in range (4):
		c = P.fbm (n, 40, 3, 60 + i); h = (1 - yy) / 2; wd = .55 * np.sqrt (np.clip (h, 0, 1)) * np.clip (1.05 - h, 0, 1) ** .8 * 1.5 + 1e-3; d = np.abs (xx + .22 * c * h) / wd; a = np.clip (1.15 - d, 0, 1) * np.clip (h * 9, 0, 1) * np.clip ((1 - h) * 6, 0, 1); a *= np.clip ((1 - np.abs (xx)) * 8, 0, 1)
		core = np.clip (1.25 - d - h * .6, 0, 1); F[:n, i * n:(i + 1) * n, :3] = mix ((1, .28, .04), (1, .86, .48), core); F[:n, i * n:(i + 1) * n, 3] = np.clip (a * 1.3, 0, 1) * .85
		q = r * (1 + .10 * P.fbm (n, 60, 3, 80 + i)) + .10 * c * np.abs (xx); F[n:, i * n:(i + 1) * n, :3] = mix ((1, .50, .16), (.22, .36, .95), np.clip ((q - .22) / .45, 0, 1)); F[n:, i * n:(i + 1) * n, 3] = np.clip (1 - q / .88, 0, 1) ** 1.1 * .9 * np.clip ((.97 - r) / .1, 0, 1)
	img = lambda a: Image.fromarray ((np.clip (a, 0, 1) * 255).astype (np.uint8), 'RGBA')
	for nm, i in (('dgvl_safety', im.resize ((LW, LH), Image.LANCZOS)), ('dgvl_smoke', img (S)), ('dgvl_flame', img (F))): p = os.path.join (work, nm + '.png'); i.save (p); subprocess.run ([sys.executable, P.ENC, p, os.path.join (tex, 'DeltaGliderV', nm + '.dds'), 'color'], check=True, stdout=subprocess.DEVNULL)
if __name__ == '__main__': main ()
