#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the payloads' textures (outside Blender): out/assetvenv/bin/python dgv_payload_paint.py <work dir> [<Textures dir>] [<names>]

dgvl_decal: stencils (alpha); dgvl_screen: small displays; dgvl_labels: printed labels (dgv_payload_labels.py); the tiling materials and the
sheet of fasteners, stitching and wear: dgv_payload_mats.py. No light or shadow is painted. DECAL: each label's place on its sheet, read by dgv_payloads.py."""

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
	import dgv_panel_paint as P
	fbm, pack, hexc, font = P.fbm, P.pack, P.hexc, P.font
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 and sys.argv[2] != '-' else None; want = sys.argv[3].split (',') if len (sys.argv) > 3 else None; os.makedirs (work, exist_ok=True); jobs = []
	u8 = lambda a: Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8))
	def save (name, im, kind): p = os.path.join (work, name + '.png'); im.save (p, compress_level=1); jobs.append ((p, name, kind))
	on = lambda q: not want or q in want
	def tiled (name, c, dx, dy, s, m): save (name, u8 (c), 'fine'); save (name + '_norm', u8 (pack (dx, dy)), 'normal'); save (name + '_rghn', u8 (s), 'gray'); save (name + '_metal', u8 (m) if np.ptp (m) > .004 else u8 (m[:16, :16]), 'gray')
	import dgv_payload_mats, dgv_payload_labels, dgv_warp_paint
	dgv_payload_mats.paint (on, tiled, save, u8, P); dgv_warp_paint.paint (on, tiled, save, u8, P)
	if on ('labels'): dgv_payload_labels.paint (save, P)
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
		u, v, w, h = box ('stripes'); col[v:v + h, u:u + w] = hexc ('#d9a514'); [q.polygon ([((u + a) * K, v * K), ((u + a + 32) * K, v * K), ((u + a + 32 - 64) * K, (v + h) * K), ((u + a - 64) * K, (v + h) * K)], fill=255) for a in range (0, w + 64, 64)]; q.rectangle ([(u + w) * K, v * K, (u + w + 80) * K, (v + h) * K], fill=0)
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
