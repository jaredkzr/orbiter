#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The materials of the living module, the payloads and the small things (dgvl_*), painted from nothing. Called by dgv_payload_paint.py.

Tiling ones: a texel's size is known, heights are in millimetres, so a relief has the slopes of the real thing. What varies over more than
a hand's breadth is left out of them (it would repeat): wear, dust and stains are pieces of their own on the `parts` sheet, which also holds
fasteners, stitching and grilles (colour with alpha, normal, smoothness, metalness), laid on a surface where there is a reason for them.
PART: each piece's place on that sheet and its size in millimetres, read by dgv_payload_kit.py."""

import math
import numpy as np

PW, PH = 2048, 2048
# name: x, y, w, h [texels], width, height [mm]
PART = {}
def _row (y, h, items):
	x = 0
	for n, w, wm, hm in items: PART[n] = (x, y, w, h, wm, hm); x += w
	assert x <= PW, (y, x)
_row (0, 128, [('dzus%d' % i, 128, 24, 24) for i in range (4)] + [('torx%d' % i, 128, 13, 13) for i in range (4)] + [('rivet', 128, 9, 9), ('insert', 128, 16, 16), ('hexa', 128, 16, 16), ('slot0', 128, 9, 9), ('slot1', 128, 9, 9), ('eyelet', 128, 20, 20)])
_row (128, 256, [('perf', 1024, 200, 50), ('mesh', 512, 60, 30), ('louv', 512, 100, 50)])
_row (384, 64, [('stitch', 1024, 200, 12.5), ('zigzag', 1024, 200, 12.5)])
_row (448, 128, [('pucker', 2048, 400, 25)])
_row (576, 128, [('dust', 2048, 600, 37.5)])
_row (704, 64, [('chips', 2048, 400, 12.5)])
_row (768, 512, [('smudge0', 512, 220, 220), ('smudge1', 512, 220, 220), ('sheen', 512, 360, 360), ('stain', 512, 160, 160)])
_row (1280, 256, [('scuff%d' % i, 512, 160, 80) for i in range (4)])
_row (1536, 256, [('scratch%d' % i, 512, 160, 80) for i in range (4)])
_row (1792, 128, [('track', 1024, 254, 31.75), ('zip', 1024, 100, 12.5)])
_row (1920, 128, [('hook', 512, 60, 15), ('tapekapton', 1024, 400, 50), ('laces', 512, 120, 30)])

def paint (on, put, save, u8, P):
	"""the tiling materials and the sheet of pieces. put (name, colour, normal's slopes x, y, smoothness, metalness)"""
	from scipy import ndimage as nd
	from PIL import Image, ImageDraw
	fbm, hexc, S01 = P.fbm, P.hexc, P.S01
	blur = lambda a, s: nd.gaussian_filter (a, s, mode='wrap')
	def slopes (h, mm): return (np.roll (h, -1, 1) - np.roll (h, 1, 1)) / (2 * mm), (np.roll (h, -1, 0) - np.roll (h, 1, 0)) / (2 * mm)
	def grid (n): return np.mgrid[0:n, 0:n].astype (np.float32)[::-1]          # x, y
	def lines (n, k, seed, length, angle=None, width=1, rnd=(40, 220)):
		"""k scratches that tile"""
		im = Image.new ('L', (3 * n, 3 * n)); q = ImageDraw.Draw (im); r = np.random.default_rng (seed)
		for _ in range (k):
			a = r.uniform (0, math.pi) if angle is None else r.normal (0, angle); l, u, v, c = r.exponential (length) + 4, r.uniform (0, n), r.uniform (0, n), int (r.uniform (*rnd)); b = a + r.normal (0, .06)
			for i in (0, 1, 2):
				for j in (0, 1, 2): q.line ([(u + i * n, v + j * n), (u + i * n + l * .5 * math.cos (a), v + j * n + l * .5 * math.sin (a)), (u + i * n + l * .5 * (math.cos (a) + math.cos (b)), v + j * n + l * .5 * (math.sin (a) + math.sin (b)))], fill=c, width=width)
		return np.asarray (im, np.float32)[n:2 * n, n:2 * n] / 255
	def crumple (n, mm, k, slope, seed, soft=1.0):
		"""a sheet that has been folded and laid flat again: k corners a tile at random heights, straight creases between them; its height [mm]"""
		from scipy.interpolate import LinearNDInterpolator
		r = np.random.default_rng (seed); g = int (math.sqrt (k)); p = (np.stack (np.meshgrid (np.arange (g), np.arange (g)), -1).reshape (-1, 2) + r.uniform (.02, .98, (g * g, 2))) * n / g; z = r.normal (0, slope * n * mm / g * .5, g * g)
		o = [(i * n, j * n) for i in (-1, 0, 1) for j in (-1, 0, 1)]; a = np.concatenate ([p + q for q in o]); b = np.tile (z, 9); m = ((a > -.3 * n) & (a < 1.3 * n)).all (1); x, y = grid (n); return blur (LinearNDInterpolator (a[m], b[m]) (x, y).astype (np.float32), soft)
	one = lambda n: np.ones ((n, n), np.float32); grey = lambda c, f: hexc (c) * f[..., None]
	tint = lambda a, b, t: a + (b - a) * t[..., None]

	if on ('paint'):          # 32 cm: powder coat on metal: an even skin with its fine orange peel, wiped
		n, mm = 1024, .3125; peel = fbm (n, 6, 2, 401) * .0035 + fbm (n, 2.4, 1, 402) * .0010; wipe = fbm (n, 170, 3, 404, ax=(.5, 1.6)); speck = (blur (np.random.default_rng (405).random ((n, n)).astype (np.float32), .9) > .755).astype (np.float32)
		put ('dgvl_paint', grey ('#cfcfcc', .985 + .008 * fbm (n, 260, 3, 406) + .006 * fbm (n, 3, 2, 407) - .10 * blur (speck, .6)), *slopes (peel, mm), .53 + .045 * wipe, 0 * one (n))
	if on ('panel'):          # 32 cm: the skin of a honeycomb panel: embossed film over glass cloth, the cells under it just to be felt
		n, mm = 1024, .3125; x, y = grid (n); k = n / 304; X, Y = x / k, y / k          # (a weave of 304 threads)
		w = np.sin (X * math.pi) * np.sin (Y * math.pi); w = np.abs (w) ** .7 * np.sign (w); warp = fbm (n, 40, 2, 411) * .25 + 1; w2, h2 = n / 32, n / 36          # (cells 10 x 8.9 mm)
		def hexd (x, y): u = (x / w2 - np.round (y / h2) % 2 / 2 + .5) % 1 - .5; v = (y / h2 + .5) % 1 - .5; return np.maximum (np.abs (v) * h2 / w2 * 1.155, np.abs (u) + np.abs (v) * .45)
		cell = blur (S01 (.36, .50, hexd (x, y)).astype (np.float32), 1.6); h = .012 * w * warp + .009 * cell + .02 * fbm (n, 90, 3, 412) * .3
		put ('dgvl_panel', grey ('#d2d1cc', .985 + .012 * w + .006 * fbm (n, 200, 3, 413) + .008 * fbm (n, 2.5, 1, 414)), *slopes (h, mm), .36 + .03 * fbm (n, 140, 3, 415, ax=(.6, 1.4)) + .02 * w, 0 * one (n))
	if on ('anod'):          # 25 cm: clear anodised, satin: a fine grain that runs along u, handled
		n, mm = 1024, .244; b = fbm (n, 40, 3, 421, ax=(.05, 7)); g = fbm (n, 2, 1, 422); d = fbm (n, 150, 3, 423); sc = blur (lines (n, 70, 424, 40, .02), .5)
		put ('dgvl_anod', grey ('#bfc1c4', .97 + .016 * b + .012 * g + .012 * d + .04 * sc), *slopes (.0016 * b + .0018 * g - .004 * sc, mm), .50 + .025 * b + .05 * d - .10 * sc, .30 - .03 * d)
	if on ('alu'):          # 40 cm: conversion-coated aluminium in the open: milled, a faint gold cast here and there, rubbed
		n, mm = 1024, .39; b = fbm (n, 50, 3, 311, ax=(.05, 7)); d = fbm (n, 200, 4, 312); g = fbm (n, 2.2, 1, 313); sc = blur (lines (n, 110, 3, 34, .02), .5)
		c = tint (hexc ('#b9bbbe'), hexc ('#bdb9ae'), np.clip (.4 + .3 * d, 0, 1)) * (.96 + .018 * b + .012 * g + .04 * sc)[..., None]; put ('dgvl_alu', c, *slopes (.0022 * b + .002 * g - .005 * sc, mm), .52 + .03 * b + .07 * d - .10 * sc, .80 - .05 * d)
	if on ('fabric'):          # 12.8 cm: a wool blend in 2/2 twill, two tones of yarn
		n, mm = 1024, .125; x, y = grid (n); p = 8; i, j = (x // p).astype (int), (y // p).astype (int); u, v = (x % p + .5) / p * 2 - 1, (y % p + .5) / p * 2 - 1; over = ((i + j) % 4) < 2; r = np.random.default_rng (431); N = n // p
		jit = fbm (n, 14, 2, 432); across, along = np.where (over, v, u), np.where (over, u, v); arch = np.sqrt (np.clip (1 - (across * .94) ** 2, 0, 1)); ends = np.where (over, ((i + j) % 4) * 1.0 + (u + 1) / 2, ((j - i) % 4 if False else (i + j) % 4 - 2) * 1.0 + (v + 1) / 2) / 2; bow = np.sqrt (np.clip (1 - (ends * 2 - 1) ** 2 * .75, 0, 1)); h = .30 * arch * bow
		twist = np.sin ((along * 1.0 + across * 1.6 + jit * .5) * math.pi * 1.5); wa, we = r.normal (0, 1, N), r.normal (0, 1, N); ya = np.where (over, wa[j % N], we[i % N]); slub = blur (np.random.default_rng (433).normal (0, 1, (n, n)).astype (np.float32), (2, 2)) * 4
		light = .80 + .20 * np.clip (h / .30, 0, 1) + .035 * twist * arch; tone = np.where (over, 1.0, .86) + .045 * ya + .03 * slub + .02 * jit; h = h + .018 * twist + .02 * jit
		fuzz = blur (lines (n, 900, 434, 9), .5); put ('dgvl_fabric', grey ('#c9cbcd', light * tone + .05 * fuzz), *(a * .8 for a in slopes (blur (h, .7), mm)), .17 + .05 * h, 0 * one (n))
	if on ('nylon'):          # 12.8 cm: coated ripstop, a little crumpled
		n, mm = 1024, .125; x, y = grid (n); p = 4; i, j = (x // p).astype (int), (y // p).astype (int); w = np.where ((i + j) % 2 == 0, 1.0, -1.0) * np.abs (np.sin ((x + .5) / p * math.pi) * np.sin ((y + .5) / p * math.pi)); rip = np.maximum (np.exp (-((x % 64 - 32) / 2.6) ** 2), np.exp (-((y % 64 - 32) / 2.6) ** 2)); cr = crumple (n, mm, 30, .10, 441, 7) + crumple (n, mm, 160, .07, 442, 3.5)
		put ('dgvl_nylon', grey ('#cfd0d1', .955 + .025 * w - .03 * rip + .02 * fbm (n, 3, 1, 443)), *slopes (.022 * w + .05 * rip + cr, mm), .34 - .05 * rip + .02 * w, 0 * one (n))
	if on ('web'):          # 6.4 cm, along u: woven webbing, chevrons
		n, mm = 512, .125; x, y = grid (n); rib = 16; k = (y // rib).astype (int) % 2; v = (y % rib + .5) / rib * 2 - 1; ph = ((x + np.where (k, 1, -1) * v * 9) % 10.667) / 10.667; yarn = np.sin (ph * math.pi) ** .8; edge = np.clip ((1 - np.abs (v)) * 5, 0, 1); h = .22 * yarn * (.45 + .55 * edge)
		put ('dgvl_web', grey ('#cbccce', .74 + .24 * yarn * (.6 + .4 * edge) + .03 * fbm (n, 3, 2, 451)), *(a * .8 for a in slopes (blur (h, .6), mm)), .24 + .10 * yarn, 0 * one (n))
	if on ('loop'):          # 5 cm: the soft half of hook and loop
		n, mm = 512, .098; im = Image.new ('L', (3 * n, 3 * n)); q = ImageDraw.Draw (im); r = np.random.default_rng (461); m = 128          # (loops of a millimetre, one every .4 mm, lying all ways)
		for i in r.permutation (m * m):
			u, v = ((i % m + r.uniform (0, 1)) * n / m, (i // m + r.uniform (0, 1)) * n / m); w, h, a, c = r.uniform (5, 9), r.uniform (5, 9), r.uniform (0, 360), int (r.uniform (120, 255))
			for x in (u, u + n, u + 2 * n):
				for y in (v, v + n, v + 2 * n): q.arc ((x - w / 2, y - h / 2, x + w / 2, y + h / 2), a, a + 250, c, 1)
		f = blur (np.asarray (im, np.float32)[n:2 * n, n:2 * n] / 255, .5); g = fbm (n, 12, 3, 462); put ('dgvl_loop', grey ('#c6c7ca', .74 + .30 * f + .03 * g), *(a * .6 for a in slopes (.12 * f + .03 * g, mm)), .07 + .03 * f, 0 * one (n))
	if on ('poly'):          # 20 cm: moulded plastic with a spark-eroded grain, rubbed smoother in places
		n, mm = 1024, .195; g = fbm (n, 3.4, 2, 471); d = fbm (n, 170, 3, 472); rub = S01 (.35, 1.3, d); put ('dgvl_poly', grey ('#c8c9ca', .970 + .012 * g + .006 * d), *slopes (.007 * g * (1 - .5 * rub), mm), .36 + .10 * rub + .02 * g, 0 * one (n))
	if on ('pouch'):          # 25 cm: laminated foil, crumpled softly
		n, mm = 1024, .244; m = S01 (-.4, .9, fbm (n, 200, 2, 485)); h = crumple (n, mm, 70, .16, 483, 5) + crumple (n, mm, 500, .13, 484, 1.8) * (.2 + .8 * m); dx, dy = slopes (h, mm); f = blur (np.abs (nd.laplace (crumple (n, mm, 500, .13, 484, 1.2), mode='wrap')), .8); f = np.clip (f / np.percentile (f, 99), 0, 1)
		put ('dgvl_pouch', grey ('#c4c6c9', .97 + .02 * fbm (n, 150, 3, 486) + .05 * f * m), dx, dy, .62 + .05 * fbm (n, 120, 3, 487) - .06 * f * m, .42 * one (n))
		half = lambda v: (v[::2, ::2] + v[1::2, ::2] + v[::2, 1::2] + v[1::2, 1::2]) / 4; put ('dgvl_film', *(half (v) for v in (grey ('#c4c6c9', .97 + .02 * fbm (n, 150, 3, 486) + .05 * f * m), dx, dy, .62 - .06 * f * m, .06 * one (n))))          # (the same for the cabin: its lamps give metal no gloss, only a dark face)
	if on ('case'):          # 25 cm: rotomoulded polyethylene: a pebbled skin, scuffed
		n, mm = 1024, .244; g = fbm (n, 7, 2, 491); peb = blur (np.maximum (0, .55 - np.abs (g)), .8); d = fbm (n, 170, 3, 492); sc = blur (lines (n, 900, 493, 12, .5), 1.2)
		put ('dgvl_case', grey ('#c8c8c5', .95 - .07 * peb + .02 * d + .05 * sc), *slopes (-.045 * peb - .004 * sc + .02 * d * .1, mm), .34 + .04 * d + .05 * (1 - peb) - .06 * sc, 0 * one (n))
	if on ('blanket'):          # 50 cm: woven glass cloth over the insulation, quilted, drawn in at the seams
		n, mm = 1024, .488; x, y = grid (n); k = n // 4; X, Y = (x % k) / k * 2 - 1, (y % k) / k * 2 - 1; ex, ey = 1 - np.abs (X), 1 - np.abs (Y); e = np.minimum (ex, ey); puff = np.clip (e * 2.6, 0, 1) ** .6; near = np.exp (-e * 7)
		wob = fbm (n, 70, 2, 501); pk = np.where (ex < ey, np.sin (Y * 40 + 5 * wob), np.sin (X * 40 + 5 * wob)) * near * np.clip (e * 14, 0, 1); cr = (crumple (n, mm, 140, .09, 502, 3) + crumple (n, mm, 900, .06, 503, 1.5)) * np.clip (e * 5, 0, 1)
		st = (e * k / 2 < 1.5) & (((x + y) % 9) < 5.5); h = 5.0 * puff + .30 * pk + cr + .5 * fbm (n, 120, 3, 504); weave = np.where (((x // 2 + y // 2) % 2) > 0, 1.0, -1.0); put ('dgvl_blanket', grey ('#dad9d3', .965 + .015 * fbm (n, 220, 4, 505) - .06 * np.exp (-e * 22) - .10 * st + .010 * weave), *slopes (h, mm * 1.6), .30 + .03 * fbm (n, 200, 3, 506), 0 * one (n))
	if on ('foil'):          # 60 cm: aluminised polyimide film: it hangs in broad folds, with sharp creases where it was handled
		n, mm = 1024, .586; m = S01 (-.5, 1.0, fbm (n, 190, 3, 513)); m2 = m * S01 (-.3, .8, fbm (n, 120, 3, 514)); fine = crumple (n, mm, 1500, .30, 3, .9); h = 3.0 * fbm (n, 260, 2, 511) + crumple (n, mm, 36, .20, 1, 5) + crumple (n, mm, 260, .26, 2, 1.6) * (.25 + .75 * m) + fine * m2; f = np.abs (nd.laplace (fine, mode='wrap')); f = blur (np.clip (f / np.percentile (f, 99), 0, 1), .7)
		put ('dgvl_foil', tint (hexc ('#a97f45'), hexc ('#c39c62'), np.clip (.5 + .35 * fbm (n, 240, 3, 515), 0, 1)) * (.985 + .02 * fbm (n, 30, 3, 516) - .10 * f * m2)[..., None], *slopes (h, mm), .67 + .04 * fbm (n, 200, 3, 517) - .10 * f * m2, .88 * one (n))
	if on ('solar'):          # 48 cm: strings of cells 80 x 40 mm with two cropped corners, their cover glass, welded tabs, the laminate between
		n, mm = 2048, .2344; x, y = grid (n); a, b = n / 6, n / 12; ci, cj = (x // a).astype (int), (y // b).astype (int); X, Y = x % a, y % b; e = np.minimum (np.minimum (X, a - X), np.minimum (Y, b - Y)); cut = np.minimum (X, a - X) + (b - Y); cell = S01 (2.2, 3.4, e) * S01 (30, 32, cut)
		t = np.random.default_rng (521).normal (0, 1, (12, 6))[cj % 12, ci % 6]; fin = (np.abs (X % 9.0 - 4.5) < .7) * .16; bus = (np.abs (Y - 9) < 2.4) * .55; tab = np.zeros ((n, n), bool)
		for f in (.22, .5, .78): tab |= (np.abs (X - a * f) < 7) & ((Y < 7) | (Y > b - 6)) & (np.abs ((X - a * f)) > 1.5)
		kap = tint (hexc ('#3b3226'), hexc ('#2a241d'), np.clip (.5 + fbm (n, 60, 3, 522), 0, 1)); blue = hexc ('#0d1426') * (1 + .10 * t + .05 * fbm (n, 260, 3, 523))[..., None]; c = tint (kap, blue, cell); met = np.clip (np.maximum (fin, bus) * cell, 0, 1); c = tint (c, hexc ('#8d9096'), met); c = np.where (tab[..., None], hexc ('#b7b5ae'), c)
		h = .16 * blur (cell, .9) + .08 * blur (tab.astype (np.float32), .8); dx, dy = slopes (h, mm); r = np.random.default_rng (524).normal (0, .006, (2, 12, 6)); dx, dy = dx + r[0][cj % 12, ci % 6] * cell, dy + r[1][cj % 12, ci % 6] * cell; half = lambda v: (v[::2, ::2] + v[1::2, ::2] + v[::2, 1::2] + v[1::2, 1::2]) / 4; put ('dgvl_solar', *(half (v) for v in (c, dx, dy, .86 * cell + .40 * (1 - cell), np.maximum (.35 * met, tab * .7))))          # (painted at twice its size)
	if on ('chrome'):          # 10 cm: a mirror's coat (a material without maps of its own is no metal at all)
		n = 64; put ('dgvl_chrome', grey ('#e7e7e7', one (n)), 0 * one (n), 0 * one (n), .93 * one (n), .85 * one (n))
	if on ('grip'):          # 16 cm: the floor's cover: hard rubber with low studs, trodden
		n, mm = 1024, .156; x, y = grid (n); k = 64; X, Y = (x + (y // k % 2) * k / 2) % k - k / 2, y % k - k / 2; q = np.hypot (X, Y); bump = S01 (17, 13, q); g = fbm (n, 3, 2, 333); d = fbm (n, 260, 4, 331)
		put ('dgvl_grip', grey ('#8e9094', .93 + .05 * bump - .07 * S01 (22, 17, q) * (1 - bump) + .015 * d + .02 * g), *slopes (.45 * blur (bump, 1.6) + .010 * g, mm), .27 + .11 * bump + .02 * d, 0 * one (n))
	if on ('parts'): parts (save, u8, P, nd, Image, ImageDraw)

def parts (save, u8, P, nd, Image, ImageDraw):
	"""the sheet of pieces, each drawn in millimetres"""
	fbm, hexc, S01 = P.fbm, P.hexc, P.S01; C = np.zeros ((PH, PW, 3), np.float32) + .5; A, DX, DY, M = (np.zeros ((PH, PW), np.float32) for _ in range (4)); S = np.zeros ((PH, PW), np.float32) + .4
	noise = {c: fbm (2048, c, 3, 600 + c) for c in (3, 10, 40, 140, 400)}
	def piece (n, c, a, h=None, s=.4, m=0.0):
		"""colour, alpha, height [mm], smoothness, metalness over its place"""
		x, y, w, t, wm, hm = PART[n]; q = np.s_[y:y + t, x:x + w]; C[q] = c; A[q] = a; S[q] = s; M[q] = m
		if h is not None: gy, gx = np.gradient (h.astype (np.float32)); DX[q], DY[q] = gx / (wm / w), gy / (hm / t)
	def at (n): x, y, w, t, wm, hm = PART[n]; v, u = np.mgrid[0:t, 0:w].astype (np.float32); return (u + .5) / w * wm - wm / 2, (v + .5) / t * hm - hm / 2, wm / w
	def nz (n, c, k=0): x, y, w, t, *_ = PART[n]; return noise[c][(y + 311 * k) % (2049 - t):, (x + 173 * k) % (2049 - w):][:t, :w]
	aa = lambda d, px: np.clip (.5 - d / px, 0, 1)          # (inside: d < 0)
	steel, dark = hexc ('#b4b5b6'), hexc ('#1b1d20')
	r = np.random.default_rng (61)
	for i in range (4):          # quarter-turn fasteners: a cup set into the skin, the stud with its slot, a witness mark
		n = 'dzus%d' % i; X, Y, p = at (n); q = np.hypot (X, Y); t = (.0, .06, 1.571, -.05)[i]; u, v = X * math.cos (t) + Y * math.sin (t), Y * math.cos (t) - X * math.sin (t); slot = np.maximum (np.abs (v) - .85, np.abs (u) - 5.4)
		cup = aa (q - 9.4, p); stud = aa (q - 7.0, p); ring = cup * (1 - stud); sl = aa (slot, p) * stud; h = -.5 * S01 (9.4, 8.6, q) + .35 * S01 (7.4, 6.6, q) - 1.1 * S01 (.25, -.45, slot) * stud + .12 * np.exp (-((q - 10.0) / .5) ** 2); wear = np.clip (nz (n, 10, i) * .5, -.5, .5)
		c = hexc ('#8f9193') * (1 + .06 * wear)[..., None]; c = c + (steel * (1 + .08 * wear + .05 * np.sin (q * 14))[..., None] - c) * stud[..., None]; c = c * (1 - .45 * (np.exp (-((q - 7.25) / .35) ** 2) + np.exp (-((q - 9.5) / .3) ** 2)))[..., None]; c = c + (dark - c) * sl[..., None]; mark = aa (np.maximum (np.abs (u) - 1.4, np.abs (v - 8.2) - .55), p); c = c + (hexc ('#b5402c') - c) * (mark * ring)[..., None]
		a = np.maximum (cup, .30 * np.exp (-np.maximum (q - 9.4, 0) / .7)); c = np.where ((q > 9.4)[..., None], dark, c); piece (n, c, a, h, .5 + .12 * stud - .3 * sl + .05 * wear, (.55 * stud * (1 - sl) + .30 * ring) * (q < 9.4))
	for i in range (4):          # small countersunk screws, six-lobed
		n = 'torx%d' % i; X, Y, p = at (n); q = np.hypot (X, Y); a_ = np.arctan2 (Y, X) + r.uniform (0, 1); lobe = q - (1.75 + .32 * np.cos (6 * a_)); head = aa (q - 4.4, p); s_ = aa (lobe, p); h = -.10 * S01 (4.9, 4.3, q) - 1.0 * S01 (.15, -.3, lobe); c = steel * (.98 + .05 * nz (n, 10, i) - .03 * np.cos (q * 9))[..., None] * (.92 if i < 2 else .55)
		c = c * (1 - .55 * np.exp (-((q - 4.5) / .22) ** 2))[..., None]; c = c + (dark * .6 - c) * s_[..., None]; c = np.where ((q > 4.4)[..., None], dark, c); piece (n, c, np.maximum (head, .30 * np.exp (-np.maximum (q - 4.4, 0) / .5)), h, .55 - .3 * s_, .55 * head * (1 - s_))
	n = 'rivet'; X, Y, p = at (n); q = np.hypot (X, Y); d = aa (q - 2.9, p); c = np.where ((q > 2.9)[..., None], dark, np.array ([.62, .62, .61]) * (1 - .3 * S01 (2.4, 2.9, q))[..., None]); piece (n, c, np.maximum (d, .3 * np.exp (-np.maximum (q - 2.9, 0) / .5)), .55 * np.sqrt (np.clip (1 - (q / 3.0) ** 2, 0, 1)), .45, .35 * d)
	n = 'insert'; X, Y, p = at (n); q = np.hypot (X, Y); d = aa (q - 6.6, p); hole = aa (q - 2.4, p); c = np.zeros ((*q.shape, 3)) + hexc ('#a9a08a'); c = c + (steel - c) * aa (q - 4.4, p)[..., None]; c = c + (dark * .4 - c) * hole[..., None]; c = c * (1 - .4 * np.exp (-((q - 4.5) / .3) ** 2) - .3 * np.exp (-((q - 6.5) / .3) ** 2))[..., None]; piece (n, c, d, -.8 * S01 (2.6, 1.9, q) - .08 * S01 (6.8, 6.3, q), .42 - .2 * hole, .45 * aa (q - 4.4, p) * (1 - hole))
	n = 'hexa'; X, Y, p = at (n); q = np.hypot (X, Y); hx = lambda k: np.max ([np.abs (X * math.cos (t) + Y * math.sin (t)) for t in (0, math.pi / 3, 2 * math.pi / 3)], 0) - k; b = aa (hx (4.0), p); w_ = aa (q - 6.6, p); h = .5 * S01 (6.8, 6.3, q) + 2.2 * S01 (.3, -.4, hx (4.0)) - .3 * S01 (3.0, 4.6, q) * b; c = np.zeros ((*q.shape, 3)) + steel * .95; c = c * (1 - .62 * np.exp (-np.maximum (hx (4.0), 0) / .7) * (hx (4.0) > 0) * (q < 6.6) - .25 * np.exp (-((q - 3.6) / .3) ** 2) * b)[..., None]; c = np.where ((q > 6.6)[..., None], dark, c); piece (n, c, np.maximum (w_, .35 * np.exp (-np.maximum (q - 6.6, 0) / .5)), h, .52, .5 * w_)
	for i in range (2):          # little slotted screws, black
		n = 'slot%d' % i; X, Y, p = at (n); q = np.hypot (X, Y); t = (.5, 2.2)[i]; v = Y * math.cos (t) - X * math.sin (t); d = aa (q - 3.2, p); s_ = aa (np.abs (v) - .42, p) * d; c = np.zeros ((*q.shape, 3)) + hexc ('#55585c'); c = c + (dark * .5 - c) * s_[..., None]; piece (n, c, d, .35 * np.sqrt (np.clip (1 - (q / 3.6) ** 2, 0, 1)) - .6 * s_, .5 - .3 * s_, .35 * d)
	n = 'eyelet'; X, Y, p = at (n); q = np.hypot (X, Y); d = aa (q - 8.0, p); hole = aa (q - 4.0, p); c = np.zeros ((*q.shape, 3)) + hexc ('#a5a7a9'); c = c + (dark * .3 - c) * hole[..., None]; c = np.where ((q > 8)[..., None], dark, c); piece (n, c, np.maximum (d, .3 * np.exp (-np.maximum (q - 8, 0) / .7)), 1.1 * np.sqrt (np.clip (1 - ((q - 6) / 2.1) ** 2, 0, 1)), .58 - .4 * hole, .5 * (1 - hole) * d)
	# sheets of holes: air goes through them
	def holes (n, pitch, rad, deep, frame=0.0):
		X, Y, p = at (n); ry = pitch * .866; j = np.round (Y / ry); u = (X / pitch - (j % 2) / 2 + .5) % 1 * pitch - pitch / 2; v = Y - j * ry; q = np.hypot (u, v); ho = aa (q - rad, p); c = np.zeros ((*q.shape, 3)) + hexc ('#c4c5c5'); c = c * (1 - .35 * np.exp (-((q - rad) / (rad * .25)) ** 2))[..., None]; c = c + (hexc ('#0b0c0d') - c) * ho[..., None]; piece (n, c, 1.0, -deep * S01 (rad * 1.12, rad * .8, q), .45 * (1 - ho) + .1 * ho, .25 * (1 - ho))
	holes ('perf', 5.0, 1.5, .5); holes ('mesh', 1.6, .52, .25)
	n = 'louv'; X, Y, p = at (n); y_ = (Y / 6.25) % 1; c = np.zeros ((*X.shape, 3)) + hexc ('#8c8e90'); sh = S01 (.45, .78, y_) * (1 - S01 (.90, 1.0, y_)); c = c * (1 - .93 * sh)[..., None]; piece (n, c, 1.0, 1.6 * np.where (y_ < .5, y_ * 2, 2 - 2 * y_), .42 * (1 - sh), .2 * (1 - sh))
	# sewing: a row of lockstitches in its groove; a cross stitch; the puckers a seam draws in the cloth beside it
	for n in ('stitch', 'zigzag'):
		X, Y, p = at (n); L = 3.572 if n == 'stitch' else 2.5; k = np.floor (X / L); u = (X / L - k) * 2 - 1; off = 0 if n == 'stitch' else np.where (k % 2 == 0, 1, -1) * u * 2.2; d = np.hypot (np.maximum (np.abs (u) * L / 2 - L * .32, 0) if n == 'stitch' else 0 * X, Y - off - (.12 * np.sin (k * 2.4) if n == 'stitch' else 0)) - .42
		th = aa (d, p * 1.3); g = np.exp (-(Y / 1.5) ** 2) if n == 'stitch' else 0 * X; tw = .06 * np.sin ((X + Y * 1.2) * 7); c = np.zeros ((*X.shape, 3)) + dark * 1.2; c = c + (hexc ('#d6d5cf') * (.93 + tw)[..., None] - c) * th[..., None]; piece (n, c, np.maximum (th, .34 * g * np.clip (1 - np.abs (Y) / 5, 0, 1)), -.7 * g + .55 * np.sqrt (np.clip (1 - ((d + .42) / .5) ** 2, 0, 1)) * (d < .1), .28)
	n = 'pucker'; X, Y, p = at (n); wob = nz (n, 140); ph = X / 11 * math.pi + 2.4 * wob + 1.2 * nz (n, 400); env = np.exp (-np.abs (Y) / 4.2) * np.clip ((12.5 - np.abs (Y)) / 3, 0, 1); side = np.where (Y > 0, 1.0, 1.3); h = 1.0 * env * np.sin (ph * side) * (.6 + .5 * nz (n, 140, 2)); piece (n, dark, env * np.clip (.10 - .16 * np.sin (ph * side), 0, .24) + .30 * np.exp (-(Y / .7) ** 2), None, .16); x, y, w, t, wm, hm = PART[n]; gy, gx = np.gradient (h); DX[y:y + t, x:x + w], DY[y:y + t, x:x + w] = gx / (wm / w), gy / (hm / t)
	# dust that gathers along a joint (its foot at the lower edge); paint gone from an edge
	n = 'dust'; X, Y, p = at (n); d = (18.7 - Y); piece (n, hexc ('#5a5348'), np.clip (.36 * np.exp (-d / (4.5 + 3.0 * nz (n, 140))) * (1 + .5 * nz (n, 40)) + .05 * np.exp (-d / 14) * (1 + nz (n, 10)), 0, .5), None, .14)
	n = 'chips'; X, Y, p = at (n); d = np.abs (Y); f = nz (n, 40) * .9 + nz (n, 10) * .7 + 1.1 * nz (n, 400, 1) - .75 - d * .85; ch = S01 (0, .18, f); rim_ = S01 (-.28, 0, f) * (1 - ch); piece (n, hexc ('#a5a7a8') * (1 - .55 * rim_)[..., None], np.clip (ch * .92 + rim_ * .45, 0, 1), -.05 * ch, .45, .35 * ch)
	# hands: grey film, darker where it is touched most; a sheen on cloth; a dried drop
	for i in range (2):
		n = 'smudge%d' % i; X, Y, p = at (n); q = np.hypot (X / (1.0 + .15 * i), Y / .8) / 100; edge = np.clip (1.02 - q - .22 * nz (n, 140, i) - .10 * nz (n, 40, i), 0, 1) * np.clip ((1 - np.maximum (np.abs (X), np.abs (Y)) / 110) * 6, 0, 1); f = np.zeros_like (X)
		for _ in range (9 + 5 * i):          # (fingers' marks among it)
			a, b, t = r.normal (0, 34), r.normal (0, 30), r.normal (.3, .5); u, v = (X - a) * math.cos (t) + (Y - b) * math.sin (t), (Y - b) * math.cos (t) - (X - a) * math.sin (t); e = (u / 7.5) ** 2 + (v / 10.5) ** 2; f = np.maximum (f, S01 (1.1, .7, e) * (.6 + .4 * np.sin ((np.hypot (u, v + 9)) * 5.5)) * r.uniform (.4, 1))
		piece (n, hexc ('#4a4238'), np.clip (.13 * edge ** 1.3 * (1 + .4 * nz (n, 10, i)) + .055 * f * edge, 0, .3), None, .30 + .22 * f)
	n = 'sheen'; X, Y, p = at (n); q = np.hypot (X / 1.1, Y) / 165; piece (n, hexc ('#2c2d30'), np.clip (.20 * np.clip (1 - q - .16 * nz (n, 140), 0, 1) ** 1.2 * (1 + .12 * nz (n, 10)), 0, .3), None, .34)
	n = 'stain'; X, Y, p = at (n); a = np.zeros_like (X)
	for _ in range (7): u, v, k = r.normal (0, 30), r.normal (0, 26), r.uniform (4, 17); q = np.hypot (X - u, (Y - v) * r.uniform (.8, 1.2)) + 1.2 * nz (n, 40); a = np.maximum (a, .30 * np.exp (-((q - k) / .7) ** 2) + .07 * aa (q - k, 1.5))
	piece (n, hexc ('#6d5b42'), a * np.clip ((78 - np.maximum (np.abs (X), np.abs (Y))) / 6, 0, 1), None, .5)
	for i in range (4):          # rub marks of boots and cases; scratches
		n = 'scuff%d' % i; X, Y, p = at (n); a = np.zeros_like (X); env = np.clip ((76 - np.abs (X)) / 14, 0, 1) * np.clip ((38 - np.abs (Y)) / 8, 0, 1)
		for _ in range (5): t, b, l, u0, w_ = r.normal (.1, .16), r.uniform (-22, 22), r.uniform (14, 46), r.normal (0, 22), r.uniform (.8, 5); u, v = (X - u0) * math.cos (t) + (Y - b) * math.sin (t), (Y - b) * math.cos (t) - (X - u0) * math.sin (t); f = np.exp (-(v / w_) ** 2) * np.clip ((l - np.abs (u)) / l * 2, 0, 1); a = np.maximum (a, f * np.clip (.6 + .5 * noise[10][:, :][(np.clip (v * 6 + 700, 0, 2047)).astype (int), (np.clip (u * 1.2 + 900, 0, 2047)).astype (int)], 0, 1))
		piece (n, hexc ('#26241f'), np.clip (.24 * a * env * (.8 + .3 * nz (n, 10, i)), 0, .3), None, .42)
		n = 'scratch%d' % i; X, Y, p = at (n); R = (150, 220, 180, 260)[i]; q = np.hypot (X - 12 * i + 18, Y + R) - R; t = X / 60          # what a cloth leaves: an arc of fine streaks, more to be felt in the gloss than seen
		a = np.clip (1 - (q / 24) ** 2, 0, 1) * np.clip ((74 - np.abs (X)) / 40, 0, 1) * np.clip ((38 - np.abs (Y)) / 10, 0, 1); st = noise[3][(np.clip (q * 14 + 900 + 97 * i, 0, 2047)).astype (int), (np.clip (t * 60 + 700, 0, 2047)).astype (int)]; piece (n, hexc ('#8f9092') if i % 2 else hexc ('#4b4a48'), a * np.clip (.05 + .05 * st, 0, .14), None, .30)
	n = 'track'; X, Y, p = at (n); u = (X / 25.4) % 1 * 25.4 - 12.7; q = np.hypot (u, Y); slot = np.minimum (q - 9.6, np.abs (Y) - 5.2); o = aa (slot, p); c = hexc ('#a9abad') * (.97 + .03 * nz (n, 10) + .03 * np.sin (Y * 9))[..., None]; c = c * (1 - .35 * np.exp (-np.maximum (slot, 0) / .5) * (1 - o))[..., None]; c = c + (hexc ('#101113') * (1 + .5 * (np.abs (Y) < 1.2))[..., None] - c) * o[..., None]          # a seat track: a slot with a round every inch
	piece (n, c, 1.0, -2.2 * S01 (.35, -.35, slot) + .5 * S01 (15.8, 14.6, np.abs (Y)), .52 * (1 - o) + .2 * o, .45 * (1 - o))
	n = 'zip'; X, Y, p = at (n); k = X / 2.083; f = np.abs ((k % 1) - .5); side = np.where (np.floor (k) % 2 == 0, 1.0, -1.0); te = aa (np.maximum (np.abs (Y - side * .9) - 1.9, (f - .36) * 2.083), p); c = np.zeros ((*X.shape, 3)) + hexc ('#2a2c30') * (.9 + .15 * np.sin (Y * 9))[..., None]; c = c + (hexc ('#77797c') - c) * te[..., None]; piece (n, c, 1.0, 1.0 * te + .25 * np.exp (-((np.abs (Y) - 4.2) / .5) ** 2), .22 + .25 * te, .3 * te)
	n = 'hook'; X, Y, p = at (n); k = nz (n, 3); piece (n, hexc ('#24262a') * (1 + .5 * np.maximum (k, 0))[..., None], aa (np.maximum (np.abs (X) - 29.4, np.abs (Y) - 7.0), p), .25 * k, .3)
	n = 'tapekapton'; X, Y, p = at (n); e = aa (np.maximum (np.abs (X) - 196, np.abs (Y) - 23.5 - .4 * nz (n, 140)), p); wr = np.maximum (0, 1 - np.abs (nz (n, 140, 1)) * 3) ** 3; piece (n, hexc ('#b27a2c') * (1 + .10 * nz (n, 400))[..., None], e * .93, .20 * wr + .06 * nz (n, 40), .70, .55)
	n = 'laces'; X, Y, p = at (n); k = np.floor (X / 12); u = (X / 12 - k) * 2 - 1; d = np.abs (Y - np.where (k % 2 == 0, 1, -1) * u * 9) - 1.3; th = aa (d, p); piece (n, hexc ('#c9c7c0') * (.9 + .1 * np.sin ((X + Y) * 5))[..., None], th, 1.2 * np.sqrt (np.clip (1 - ((d + 1.3) / 1.4) ** 2, 0, 1)), .2)
	q = 1 / np.sqrt (1 + DX * DX + DY * DY); N = np.stack ([-DX * q, -DY * q, q], -1) * .5 + .5
	# (colour bleeds a little past the alpha's edge so that no dark or light fringe is mixed in)
	save ('dgvl_parts', u8 (np.concatenate ([C, A[..., None]], -1)), 'color'); save ('dgvl_parts_norm', u8 (N), 'normal'); half = lambda a: u8 (a).resize ((1024, 1024), Image.BOX); save ('dgvl_parts_rghn', half (S), 'gray'); save ('dgvl_parts_metal', half (M), 'gray')
