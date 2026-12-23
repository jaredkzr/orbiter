#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the payloads' textures (outside Blender): out/assetvenv/bin/python dgv_payload_paint.py <work dir> [<Textures dir>] [<names>]

dgvl_blanket: quilted white insulation; dgvl_foil: gold film; dgvl_solar: solar cells; dgvl_alu: worn aluminium; dgvl_wood: the galley's
laminate; dgvl_grip: floor and case covering; dgvl_decal: stencils and labels (alpha); dgvl_screen: small displays. All but the last two
tile. No light or shadow is painted. DECAL: each label's place on its sheet, read by dgv_payloads.py."""

import math, os, subprocess, sys
import numpy as np

DW, DH = 2048, 2048          # the labels' sheet; name: x, y, w, h [texels]
DECAL = {'module': (0, 0, 1024, 128), 'keepout': (0, 140, 640, 110), 'hatch': (660, 140, 360, 110), 'stripes': (0, 260, 1024, 64), 'no1': (1040, 0, 300, 300), 'cargo': (0, 340, 512, 256), 'cargo2': (530, 340, 512, 256),
	'lh2': (0, 610, 1024, 200), 'cold': (1060, 340, 300, 300), 'o2': (1380, 340, 220, 100), 'h2o': (1380, 450, 220, 100), 'food': (1380, 560, 220, 100), 'arrow': (1360, 0, 160, 300), 'sat': (0, 820, 760, 130), 'lift': (780, 820, 260, 130),
	'galley': (0, 970, 300, 60), 'wc': (320, 970, 200, 60), 'water': (540, 970, 200, 60), 'warm': (760, 970, 200, 60), 'stow1': (0, 1050, 120, 60), 'stow2': (140, 1050, 120, 60), 'stow3': (280, 1050, 120, 60), 'bunk': (420, 1050, 300, 60),
	'light': (740, 1050, 260, 60), 'ext': (1060, 970, 160, 200), 'plate': (1240, 970, 400, 240), 'pack': (0, 1130, 1024, 130), 'day': (1060, 1190, 120, 50), 'night': (1190, 1190, 40, 40), 'suit1': (0, 1280, 260, 90), 'suit2': (280, 1280, 260, 90)}
SCREEN = {'panel': (0, 0, 512, 320), 'mode': (0, 330, 160, 80), 'lights': (170, 330, 160, 80), 'emer': (340, 330, 160, 80), 'warmer': (0, 420, 140, 70), 'vacant': (160, 420, 120, 60)}

def main ():
	from PIL import Image, ImageDraw
	from scipy import ndimage as nd
	import dgv_panel_paint as P
	fbm, normals, pack, hexc, S01, font = P.fbm, P.normals, P.pack, P.hexc, P.S01, P.font
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 and sys.argv[2] != '-' else None; want = sys.argv[3].split (',') if len (sys.argv) > 3 else None; os.makedirs (work, exist_ok=True); jobs = []
	u8 = lambda a: Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8))
	def save (name, im, kind): p = os.path.join (work, name + '.png'); im.save (p, compress_level=1); jobs.append ((p, name, kind))
	def put (name, c, h, gain, s, m): save (name, u8 (c), 'color'); save (name + '_norm', u8 (pack (*normals (h, gain))), 'normal'); save (name + '_rghn', u8 (s), 'gray'); save (name + '_metal', u8 (m), 'gray')
	n = 1024; y, x = np.mgrid[0:n, 0:n].astype (np.float32); one = np.ones ((n, n), np.float32); on = lambda q: not want or q in want
	ridge = lambda a: 1 - np.abs (a)
	if on ('blanket'):          # 50 cm: four quilted fields, sewn, with buttons at the crossings and fine creases
		k = n // 4; X, Y = (x % k) / k * 2 - 1, (y % k) / k * 2 - 1; e = np.minimum (1 - np.abs (X), 1 - np.abs (Y)); puff = np.clip (e * 3.2, 0, 1) ** .55
		cr = nd.gaussian_filter (np.maximum (ridge (fbm (n, 90, 3, 301) * 2.2), 0) ** 6 + .7 * np.maximum (ridge (fbm (n, 60, 3, 302) * 2.4), 0) ** 6, 1.2, mode='wrap'); weave = (np.sin (x * math.pi / 2) * np.sin (y * math.pi / 2))
		st = (np.minimum (1 - np.abs (X), 1 - np.abs (Y)) * k / 2 < 1.6) & (((x + y) % 10) < 6); h = 15 * puff + 2.6 * cr * np.clip (e * 6, 0, 1) + 1.6 * fbm (n, 120, 3, 303) + .12 * weave - 1.0 * st
		d = fbm (n, 220, 4, 304); c = hexc ('#dcdad4') * (.96 + .025 * d - .035 * np.exp (-e * 14) - .05 * st + .012 * fbm (n, 3, 2, 305))[..., None]; put ('dgvl_blanket', c, h, .32, .34 + .04 * d + .06 * cr, .0 * one)
	if on ('foil'):          # 60 cm: film with sharp creases between flat facets
		r = np.random.default_rng (7); from scipy.spatial import cKDTree
		def facets (k, amp, seed):
			q = np.random.default_rng (seed); p = q.uniform (0, n, (k, 2)); g = q.normal (0, amp, (k, 2)); a = np.concatenate ([p + (i * n, j * n) for i in (-1, 0, 1) for j in (-1, 0, 1)]); _, i = cKDTree (a).query (np.stack ([x.ravel (), y.ravel ()], -1)); i = i.reshape (n, n); return g[i % k, 0], g[i % k, 1]
		dx, dy = 0, 0
		for k, a, s in ((60, .10, 1), (420, .16, 2), (2600, .13, 3)): u, v = facets (k, a, s); dx, dy = dx + nd.gaussian_filter (u, 1.3, mode='wrap'), dy + nd.gaussian_filter (v, 1.3, mode='wrap')
		sew = np.minimum (np.minimum (x % 512, 512 - x % 512), np.minimum (y % 512, 512 - y % 512)); w = np.exp (-(sew / 9) ** 2); d = fbm (n, 260, 4, 306)
		c = hexc ('#cf9c3c') * (.97 + .03 * d + .02 * fbm (n, 30, 3, 307))[..., None]; save ('dgvl_foil', u8 (c), 'color'); save ('dgvl_foil_norm', u8 (pack (dx * (1 - .5 * w), dy * (1 - .5 * w))), 'normal'); save ('dgvl_foil_rghn', u8 (.74 + .04 * d - .18 * w), 'gray'); save ('dgvl_foil_metal', u8 (.92 * one), 'gray')
	if on ('solar'):          # 48 cm: six by six cells, dark blue, with their silver fingers
		k = n / 6; X, Y = x % k, y % k; e = np.minimum (np.minimum (X, k - X), np.minimum (Y, k - Y)); cut = np.minimum (X, k - X) + np.minimum (Y, k - Y); cell = S01 (2.2, 3.4, e) * S01 (16, 18, cut); tone = np.random.default_rng (5).normal (0, 1, (6, 6))[(y // k).astype (int) % 6, (x // k).astype (int) % 6]
		fin = (np.abs ((Y % 14.2) - 7.1) < .55) * .55; bus = np.maximum (np.abs (X - k * .3) < 1.7, np.abs (X - k * .7) < 1.7); s_ = np.clip (np.maximum (fin, bus), 0, 1) * cell
		c = hexc ('#17171a') * (1 - cell)[..., None] + (hexc ('#0c1a40') * (1 + .10 * tone + .06 * fbm (n, 24, 3, 308))[..., None]) * cell[..., None]; c = c + (hexc ('#a9abb0') - c) * s_[..., None]; put ('dgvl_solar', c, 1.2 * nd.gaussian_filter (cell, .8, mode='wrap'), .3, .80 * cell + .35 * (1 - cell), .55 * s_)
	if on ('alu'):          # 40 cm: anodised plate, brushed one way, rubbed and scratched
		b = fbm (n, 60, 3, 311, ax=(.04, 8)); d = fbm (n, 200, 4, 312); im = Image.new ('L', (n, n)); q = ImageDraw.Draw (im); r = np.random.default_rng (3)
		for _ in range (150): a, l, u, v = r.normal (0, .5), r.exponential (34) + 6, r.uniform (0, n), r.uniform (0, n); q.line ((u, v, u + l * math.cos (a), v + l * math.sin (a)), fill=int (r.uniform (50, 200)))
		sc = nd.gaussian_filter (np.asarray (im, np.float32) / 255, .5); c = hexc ('#b4b6ba') * (.95 + .03 * b + .03 * d + .10 * sc)[..., None]; put ('dgvl_alu', c, .35 * b - .9 * sc, .3, .50 + .05 * b + .06 * d - .10 * sc, (.80 - .06 * d))
	if on ('wood'):          # 60 cm: a pale laminate, its grain along v
		g = fbm (n, 300, 5, 321, ax=(9, .10)); f = fbm (n, 40, 3, 322, ax=(9, .06)); po = np.maximum (0, fbm (n, 8, 2, 323, ax=(8, .5)) - .85); t = np.sin (x / n * 2 * math.pi * 7 + 3.2 * fbm (n, 500, 2, 324, ax=(3, .8)))
		c = hexc ('#c39a68') * (.93 + .055 * g + .035 * f + .03 * t - .16 * po)[..., None]; put ('dgvl_wood', c, .5 * f - 1.5 * po, .12, .46 + .03 * f - .08 * po, .0 * one)
	if on ('grip'):          # 16 cm: a hard-wearing cover with a small raised pattern
		k = 32; X, Y = (x + (y // k % 2) * k / 2) % k - k / 2, y % k - k / 2; bump = S01 (9.5, 6.5, np.hypot (X, Y * 1.0)); d = fbm (n, 260, 4, 331); c = hexc ('#8e9094') * (.93 + .05 * bump + .012 * d + .02 * fbm (n, 2, 1, 332))[..., None]; put ('dgvl_grip', c, 2.2 * bump + .3 * fbm (n, 3, 2, 333), .28, .30 + .10 * bump + .015 * d, .0 * one)
	if on ('decal'):
		K = 2; im = Image.new ('L', (DW * K, DH * K)); q = ImageDraw.Draw (im); col = np.zeros ((DH, DW, 3), np.float32); dark, red, white = hexc ('#23262b'), hexc ('#b3231b'), hexc ('#e9e9e6')
		def box (k): return DECAL[k]
		def text (k, s, z, c=dark, b=True, dx=0, dy=0, at='mm'):
			u, v, w, h = box (k); col[v:v + h, u:u + w] = c; q.text (((u + (w / 2 if at == 'mm' else 8) + dx) * K, (v + h / 2 + dy) * K), s, font=font (z, b, K), fill=255, anchor=at)
		text ('module', 'LIVING MODULE', 104); text ('keepout', 'KEEP CLEAR OF SEAL', 50, red); text ('hatch', 'AIRLOCK', 72); text ('no1', '1', 280); text ('cargo', 'CARGO', 110, dy=-60); text ('cargo', 'MAX 800 kg', 66, b=False, dy=50); text ('cargo2', 'CARGO', 110, dy=-60); text ('cargo2', 'MAX 350 kg', 66, b=False, dy=50)
		text ('lh2', 'LIQUID HYDROGEN', 108, red); text ('o2', 'O₂', 80); text ('h2o', 'H₂O', 80); text ('food', 'FOOD', 66); text ('sat', 'REMOVE BEFORE FLIGHT', 56, red); text ('lift', 'LIFT HERE', 44); text ('galley', 'GALLEY', 40); text ('wc', 'WC', 44); text ('water', 'WATER', 36); text ('warm', 'WARMER', 36)
		for i in (1, 2, 3): text ('stow%d' % i, 'S%d' % i, 44)
		for i in (1, 2): text ('suit%d' % i, 'EVA %d' % i, 64)
		text ('bunk', 'PULL TO LOWER', 32); text ('light', 'DAY   NIGHT', 36); text ('pack', 'SUPPLY PACK', 104); text ('ext', 'FIRE', 60, white); text ('day', 'DAY', 34)
		u, v, w, h = box ('stripes'); col[v:v + h, u:u + w] = hexc ('#d9a514'); [q.polygon ([((u + a) * K, v * K), ((u + a + 32) * K, v * K), ((u + a + 32 - 64) * K, (v + h) * K), ((u + a - 64) * K, (v + h) * K)], fill=255) for a in range (0, w + 64, 64)]
		u, v, w, h = box ('cold'); col[v:v + h, u:u + w] = red; q.polygon ([((u + w / 2) * K, (v + 12) * K), ((u + w - 10) * K, (v + h - 24) * K), ((u + 10) * K, (v + h - 24) * K)], outline=255, width=16 * K); q.text (((u + w / 2) * K, (v + h * .64) * K), '−253°', font=font (62, True, K), fill=255, anchor='mm')
		u, v, w, h = box ('arrow'); col[v:v + h, u:u + w] = dark; q.polygon ([((u + a) * K, (v + b) * K) for a, b in ((80, 10), (150, 110), (105, 110), (105, 290), (55, 290), (55, 110), (10, 110))], fill=255)
		u, v, w, h = box ('plate'); col[v:v + h, u:u + w] = dark; [q.text (((u + 10) * K, (v + 24 + 40 * i) * K), s, font=font (28, i == 0, K), fill=255, anchor='lm') for i, s in enumerate (('DGV PAYLOAD', 'MASS  SEE MANIFEST', 'LIMIT  3 g / 5 g', 'TRUNNIONS  4', 'INSPECTED  2001'))]
		a = np.asarray (im.resize ((DW, DH), Image.BOX), np.float32) / 255; w = np.asarray (Image.fromarray (fbm (1024, 40, 4, 341)).resize ((DW, DH), Image.BICUBIC)); a = a * np.clip (1.02 - .22 * np.maximum (0, w - .5), 0, 1); u, v, ww, h = box ('stripes'); m = a[v:v + h, u:u + ww, None]; col[v:v + h, u:u + ww] = col[v:v + h, u:u + ww] * (1 - m) + dark * m; a[v:v + h, u:u + ww] = .97
		save ('dgvl_decal', u8 (np.concatenate ([col, a[..., None]], -1)), 'color')
	if on ('screen'):
		K = 3; im = Image.new ('RGB', (512 * K, 512 * K)); q = ImageDraw.Draw (im); g, am, w_, dim = '#7fe0a0', '#f0b040', '#d8e4ea', '#33505c'
		def t (x0, y0, s, z, c, at='lm', b=False): q.text ((x0 * K, y0 * K), s, font=font (z, b, K), fill=c, anchor=at)
		q.rectangle ([0, 0, 512 * K, 320 * K], fill='#06161c'); t (20, 28, 'LIVING MODULE', 26, w_, b=True)
		q.line ([(20 * K, 50 * K), (492 * K, 50 * K)], fill=dim, width=2 * K)
		for i, (a, b, c, f) in enumerate ((('PRESSURE', '101 kPa', g, .74), ('OXYGEN', '21.0 kPa', g, .70), ('CO2', '0.3 kPa', g, .12), ('CABIN', '22 °C', g, .55), ('SUPPLIES', '9 d', g, .60))):
			yy = 80 + 46 * i; t (20, yy, a, 22, w_); q.rectangle ([190 * K, (yy - 9) * K, 370 * K, (yy + 9) * K], outline=dim, width=2 * K); q.rectangle ([193 * K, (yy - 6) * K, (193 + 174 * f) * K, (yy + 6) * K], fill=c); t (492, yy, b, 24, c, 'rm', True)
		for k, s, c, lit_ in (('mode', 'DAY', '#fff0cc', 1), ('lights', 'LIGHTS', '#fff0cc', 1), ('emer', 'EMER', '#c03020', 0), ('warmer', '65 °C', am, 0)):
			u, v, w, h = SCREEN[k]; q.rectangle ([u * K, v * K, (u + w) * K, (v + h) * K], fill=c if lit_ else '#0a0c0e'); t (u + w / 2, v + h / 2, s, 36, '#1a1a1a' if lit_ else c, 'mm', True)
		u, v, w, h = SCREEN['vacant']; q.rectangle ([u * K, v * K, (u + w) * K, (v + h) * K], fill='#1f7a3c'); t (u + w / 2, v + h / 2, 'VACANT', 24, '#eafff0', 'mm', True)
		save ('dgvl_screen', im.resize ((512, 512), Image.BOX), 'color')
	if tex:
		ps = [subprocess.Popen ([sys.executable, P.ENC, p, os.path.join (tex, 'DeltaGliderV', name + '.dds'), kind], stdout=subprocess.DEVNULL) for p, name, kind in jobs]; print ('encoded', len (ps), 'failed', sum (q.wait () != 0 for q in ps))
if __name__ == '__main__': main ()
