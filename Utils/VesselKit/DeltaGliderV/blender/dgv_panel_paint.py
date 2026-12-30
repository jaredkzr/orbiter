#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the modelled panel's textures (outside Blender, after dgv_panel.py):

    out/assetvenv/bin/python dgv_panel_paint.py <work dir> [<Textures dir>] [<what: atlas,plate,pages,small,seat,frost>]

dgvp: the parts' atlas, for all pages (colour, _norm, _rghn: smoothness, _metal). dgvp_plate: the plates' finish, tiling.
For each page: dgvp_<page>_ink, the plates' lettering; dgvp_<page>_wear, their dust, scratches and hand marks; dgvp_<page>_dyn: black, the
vessel draws on it. dgvp_lit: the keys' light bars and the lamps. dgvp_hud: black. dgvp_frost: ice on the
windscreen, _transl: the sunlight it lets through. dgvp_glass: the panes. dgvp_lining: the cabin's cloth.
Everything is drawn anew. No light or shadow is painted: only what the surfaces are, their wear, dust and finger marks."""

import heapq, json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd

HERE = os.path.dirname (os.path.abspath (__file__)); ENC = os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py'))
CLS = {n: i + 1 for i, n in enumerate ('plate placard red key keysm collar steel chrome dark rubber grip knob wheel guard bezel lip black alu lens frame seal stud plateb slateb stripb steelb lampr lampa jewel hazard gkey redh white brass barrel rod'.split ())}
N = 4096; T = 4; SS = 3                         # the atlas; texels a pixel of the drawing; supersampling of the lettering
FONT = '/usr/share/fonts/truetype/liberation/LiberationSans-%s.ttf'
def font (z, b, k): return ImageFont.truetype (FONT % ('Bold' if b else 'Regular'), round (z * k))
TINT = {'plateb': (.43, .44, .51), 'slateb': (.265, .33, .40), 'stripb': (.085, .088, .096)}          # as the materials face_... in dgv_panel.py
PLATE = '#a9aaae'          # the finish itself, before the tint

# ---------------------------------------------------------------- noise

def rng (s): return np.random.default_rng (s)
def fbm (n, cell, oct=4, seed=1, ax=None):
	"""smooth noise, about -1..1, tiling; cell: its largest grain [texels]; ax: stretch (rows, columns)"""
	r = rng (seed); out = np.zeros ((n, n), np.float32); a = 1.0; tot = 0
	for o in range (oct):
		c = max (1.0, cell / 2 ** o); ay, axx = ax or (1, 1); h, w = max (2, int (n / (c * ay))), max (2, int (n / (c * axx)))
		g = r.standard_normal ((h, w)).astype (np.float32); im = np.asarray (Image.fromarray (g).resize ((n, n), Image.BICUBIC)); out += a * im / max (1e-6, im.std ()); tot += a * a; a *= .55
	return out / math.sqrt (tot) / 2.2
def tile (a, x, y): n = a.shape[0]; return a[y % n, x % n]
S01 = lambda a, b, x: (lambda q: q * q * (3 - 2 * q)) (np.clip ((x - a) / (b - a), 0, 1))
def hexc (s): return np.array ([int (s[i:i + 2], 16) for i in (1, 3, 5)], np.float32) / 255

lin = lambda c: np.where (c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)
srgb = lambda c: np.where (c <= .0031308, c * 12.92, 1.055 * np.maximum (c, 0) ** (1 / 2.4) - .055)
def normals (H, gain=.5, inside=None):
	"""of a height field (x: +u, y: +v), tiling"""
	dx = (np.roll (H, -1, 1) - np.roll (H, 1, 1)) * gain; dy = (np.roll (H, -1, 0) - np.roll (H, 1, 0)) * gain
	if inside is not None: dx *= inside; dy *= inside
	return dx, dy
def pack (dx, dy): q = 1 / np.sqrt (1 + dx * dx + dy * dy); return np.stack ([-dx * q, -dy * q, q], -1) * .5 + .5

# ---------------------------------------------------------------- the atlas, per texel: place, class

def bake (Q):
	uv = Q['uv'] * N; pl = Q['pl'].astype (np.float32); cl, ed, dr, ar, isl = Q['cls'], Q['edge'], Q['dir'], Q['art'], Q['isl']; pl = pl.copy (); m = ar > 0; pl[m, :, :2] -= Q['ref'][m][:, None]          # (lettered parts: from their middle)
	o = dict (pos=np.zeros ((N, N, 3), np.float32), cls=np.zeros ((N, N), np.uint8), edge=np.zeros ((N, N), np.uint8), front=np.zeros ((N, N), bool), art=np.zeros ((N, N), np.uint16), mid=np.zeros ((N, N, 2), np.float32)); cls = o['cls']
	order = np.argsort (isl, kind='stable'); st = np.flatnonzero (np.r_[True, np.diff (isl[order]) > 0]); mid = np.zeros ((isl.max () + 1, 2), np.float32)
	lo = np.minimum.reduceat (uv[order].min (1), st); hi = np.maximum.reduceat (uv[order].max (1), st); mid[isl[order][st]] = (lo + hi) / 2
	for t in range (len (uv)):
		p = uv[t]; x0, y0 = np.maximum (np.floor (p.min (0) - 1.5).astype (int), 0); x1, y1 = np.minimum (np.ceil (p.max (0) + 1.5).astype (int), N)
		a = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[1, 1] - p[0, 1]) * (p[2, 0] - p[0, 0])
		if abs (a) < 1e-7: continue
		X = np.arange (x0, x1)[None, :] + .5; Y = np.arange (y0, y1)[:, None] + .5
		w1 = ((X - p[0, 0]) * (p[2, 1] - p[0, 1]) - (Y - p[0, 1]) * (p[2, 0] - p[0, 0])) / a; w2 = ((p[1, 0] - p[0, 0]) * (Y - p[0, 1]) - (p[1, 1] - p[0, 1]) * (X - p[0, 0])) / a; w0 = 1 - w1 - w2
		L = max (np.hypot (*(p[1] - p[0])), np.hypot (*(p[2] - p[1])), np.hypot (*(p[0] - p[2]))); mn = np.minimum (np.minimum (w0, w1), w2); s = np.s_[y0:y1, x0:x1]
		put = (mn >= 0) | ((mn >= -1.4 * L / abs (a)) & (cls[s] == 0))
		if not put.any (): continue
		o['pos'][s][put] = (w0[..., None] * pl[t, 0] + w1[..., None] * pl[t, 1] + w2[..., None] * pl[t, 2])[put]; cls[s][put] = cl[t]; o['edge'][s][put] = ed[t]; o['front'][s][put] = dr[t] == 0; o['art'][s][put] = ar[t]; o['mid'][s][put] = mid[isl[t]]
	return o

def strokes (ops, x0, y0, x1, y1, k):
	"""a part's lettering as colour and cover, k texels a pixel"""
	w, h = max (1, round ((x1 - x0) * k)), max (1, round ((y1 - y0) * k)); im = Image.new ('RGBA', (w * SS, h * SS), (0, 0, 0, 0)); d = ImageDraw.Draw (im); q = k * SS; X = lambda v: (v - x0) * q; Y = lambda v: (v - y0) * q
	for o in ops:
		if o[0] == 't': d.text ((X (o[1]), Y (o[2])), o[3], font=font (o[4], o[6], q), fill=o[7], anchor=o[5] + 's')
		elif o[0] == 'v':          # (turned a quarter: read from above down)
			f = font (o[4], True, q); b = d.textbbox ((0, 0), o[3], font=f, anchor='mm'); g = Image.new ('L', (b[2] - b[0] + 8, b[3] - b[1] + 8)); ImageDraw.Draw (g).text ((4 - b[0], 4 - b[1]), o[3], font=f, fill=255, anchor='mm'); g = g.rotate (-90, expand=True); im.paste (o[5], (round (X (o[1]) - g.width / 2), round (Y (o[2]) - g.height / 2)), g)
		elif o[0] == 'l': d.line ((X (o[1]), Y (o[2]), X (o[3]), Y (o[4])), fill=o[6], width=max (1, round (o[5] * q)))
		elif o[0] == 'r': d.rectangle ((X (o[1]), Y (o[2]), X (o[3]), Y (o[4])), fill=o[5])
	a = np.asarray (im, np.float32).reshape (h, SS, w, SS, 4) / 255; al = a[..., 3].mean ((1, 3)); c = (a[..., :3] * a[..., 3:]).mean ((1, 3)) / np.maximum (al, 1e-4)[..., None]; return c, al

def atlas (Q, arts):
	o = bake (Q); pos, cls, edge, front, ART = o['pos'], o['cls'], o['edge'], o['front'], o['art']; yy, xx = np.mgrid[0:N, 0:N]; C = lambda *n: np.isin (cls, [CLS[k] for k in n]); h = pos[..., 2]
	# noises: g fine grain, mt mottle, bg big, ch chips, br brushed (along u)
	g1, g2, mt, bg, ch = fbm (N, 2.4, 2, 1), fbm (N, 6, 3, 2), fbm (N, 60, 4, 3), fbm (N, 500, 5, 4), fbm (N, 22, 5, 5); br = fbm (N, 3, 3, 6, (1, 40)); hair = fbm (N, 1.6, 2, 7, (1, 90))
	col = np.zeros ((N, N, 3), np.float32); sm = np.full ((N, N), .4, np.float32); me = np.zeros ((N, N), np.float32); H = np.zeros ((N, N), np.float32)
	def base (n, c, s, metal=0., grain=0., mot=.0, sv=.0):
		m = C (*n.split ()); k = 1 + mot * (.6 * mt[m] + .4 * bg[m]) + .02 * g1[m]; col[m] = (hexc (c) if isinstance (c, str) else c)[None, :] * k[:, None]; sm[m] = s + sv * (.5 * mt[m] + .5 * bg[m]); me[m] = metal; H[m] += grain * (g1[m] + .7 * g2[m])
	for n, t in TINT.items (): base (n, srgb (lin (hexc (PLATE)) * np.array (t)).astype (np.float32), .40, 0, .16, .02, .03)
	base ('placard', '#c0c0bb', .42, 0, .05, .04, .03); base ('red', '#971a14', .45, 0, .05, .05, .03)
	base ('key keysm', '#414347', .46, 0, .15, .05, .04)          # moulded, matt
	base ('collar', '#292a2d', .46, 0, .08, .05, .03); base ('bezel', '#3c3e44', .42, 0, .15, .05, .03); base ('steelb', '#4b5662', .44, 0, .13, .04, .03)
	base ('grip', '#3b3c40', .48, 0, .15, .06, .05); base ('knob', '#2c2d30', .47, 0, .13, .05, .04); base ('rubber', '#0e0e0f', .22, 0, .25, .1); base ('dark', '#0b0b0c', .25); base ('black', '#060607', .3)
	base ('steel', '#8f9295', .52, .70, 0, .06, .05); base ('chrome', '#c6c7c9', .66, .80, 0, .04, .05)          # (screws and slots; the bright nickel of toggles and nuts)
	base ('barrel', '#8a9095', .50, 0, .05, .03, .03); base ('rod', '#dcdee0', .68, .45, 0, .02, .03)          # (a gas strut's: painted; chromed, but never black in its slot)
	base ('alu', '#c4c6c9', .56, .6, 0, .03, .03); base ('wheel', '#b2b3b4', .50, .55, .06, .08, .05)
	base ('guard redh', '#a5211a', .56, 0, .05, .05, .05); base ('gkey', '#5c201c', .50, 0, .13, .05, .04); base ('lip', '#4a4b50', .33, 0, .0, .06, .03); base ('lens', '#050506', .7); base ('white', '#e8e8e4', .5, 0, .03, .02)
	base ('frame', '#686a70', .42, 0, .03, .04, .03); base ('stud', '#7d7f83', .55, .6); base ('seal', '#0c0c0d', .30, 0, .02, .04)
	base ('lampr', '#4d100d', .68, 0, .0, .03); base ('lampa', '#5e4312', .68, 0, .0, .03); base ('jewel', '#0f3a1b', .85)
	m = C ('steel'); H[m] += .10 * br[m]; sm[m] += .04 * br[m]; col[m] *= (1 + .05 * hair[m])[:, None]
	m = C ('lip'); q = fbm (N, 3, 2, 8); H[m] += .45 * np.abs (q[m]) ** .7          # (leathergrain)
	m = C ('hazard'); s = ((pos[..., 0] + pos[..., 1]) / math.sqrt (2) / 8) % 2; k = np.clip ((1 - np.abs (s - 1.0) * 2 + .0) * 8 * T * .5 + .5, 0, 1); a = hexc ('#1b1b1d'); b = hexc ('#cda32a'); col[m] = ((a + (b - a) * k[..., None]) * (1 + .03 * mt)[..., None])[m]; sm[m] = .46 + .03 * mt[m]; H[m] += .05 * g1[m]
	m = C ('alu') & front; r = np.hypot (xx + .5 - o['mid'][..., 0], yy + .5 - o['mid'][..., 1]); H[m] += .16 * np.sin (r[m] * 1.9) + .06 * g1[m]          # (turned faces: rings about their middle)
	# lettering, and what else is set into the parts' faces
	dx0 = np.zeros ((N, N), np.float32); dy0 = dx0.copy (); A = np.where (front, ART, 0)
	for i, box in enumerate (nd.find_objects (A)):
		if box is None: continue
		ops = arts[i]; m = A[box] == i + 1; x, y = pos[box][..., 0], pos[box][..., 1]; x0, x1, y0, y1 = x[m].min () - .5, x[m].max () + .5, y[m].min () - .5, y[m].max () + .5
		for q in ops:
			if q[0] == 'lens':
				a0, b0, a1, b1 = q[1:5]; qx = np.abs (x - (a0 + a1) / 2) - (a1 - a0) / 2 + .8; qy = np.abs (y - (b0 + b1) / 2) - (b1 - b0) / 2 + .8; d = np.hypot (np.maximum (qx, 0), np.maximum (qy, 0)) + np.minimum (np.maximum (qx, qy), 0) - .8
				w = (1 - S01 (-.3, .3, d)) * m; rim = np.exp (-(d / .45) ** 2) * m; c = np.empty ((*x.shape, 3), np.float32); c[:] = hexc ('#0a0c0b')
				if q[5]: c += (hexc ('#27332b') - hexc ('#0a0c0b')) * (((np.floor ((x - a0 - 1) / 2) + np.floor ((y - b0 - 1) / 2)) % 2 == 0) & (y > b0 + 1) & (y < b1 - 1))[..., None]
				col[box] += (c - col[box]) * w[..., None]; sm[box] += (.72 - sm[box]) * w; H[box] = H[box] * (1 - w) - .5 * w - .5 * rim
			elif q[0] == 'dish': k = m & C ('key')[box] & (np.abs (x - q[1]) < q[3] - 2) & (np.abs (y - q[2]) < q[4] - 2); dx0[box][k] += -.055 * (x[k] - q[1]) / q[3]; dy0[box][k] += -.075 * (y[k] - q[2]) / q[4]          # (mouldings are never flat: the tops sink a little)
		c, a = strokes ([q for q in ops if q[0] in 'tvlr'], x0, y0, x1, y1, T); jy, jx = np.clip (((y - y0) * T).astype (int), 0, a.shape[0] - 1), np.clip (((x - x0) * T).astype (int), 0, a.shape[1] - 1); a = np.where (m, a[jy, jx], 0); c = c[jy, jx]
		col[box] += (c - col[box]) * (.95 * a)[..., None]; sm[box] += (.38 - sm[box]) * a; H[box] -= .45 * a
	# wear: edges rubbed (paint to primer and metal; mouldings to a paler shine)
	eb = nd.gaussian_filter ((edge > 0).astype (np.float32) * (cls > 0), 2.2) * np.where (C ('bezel', 'steelb', 'hazard'), .7, np.where (C ('placard', 'red', 'collar'), .85, 1)); wn = .55 * ch + .45 * mt
	m = C ('plateb', 'slateb', 'stripb', 'bezel', 'steelb', 'collar', 'placard', 'red', 'guard', 'redh', 'hazard'); rub = np.where (m, S01 (.62, 1.0, eb + .42 * wn - .12), 0); chip = np.where (m, S01 (1.10, 1.17, eb + .42 * wn), 0)
	col += (np.minimum (col * 1.35 + .035, 1) - col) * (.55 * rub)[..., None]; col += (hexc ('#a4a7ab') - col) * chip[..., None]; me = np.maximum (me, chip); sm += (.62 - sm) * chip; H -= .5 * chip
	m = C ('key', 'keysm', 'grip', 'knob', 'gkey'); rub = np.where (m, S01 (.30, 1.0, eb + .30 * wn), 0); col += (col * 1.6 + .05 - col) * (.8 * rub)[..., None]; sm += .16 * rub; H *= 1 - .5 * rub          # (polished by fingers)
	m = C ('wheel', 'steel', 'alu'); rub = np.where (m, S01 (.4, 1.0, eb + .25 * wn), 0); col += (col * 1.3 - col) * (.8 * rub)[..., None]; sm += .08 * rub
	m = C ('wheel') & (edge == 0); col[m] *= .30; sm[m] -= .15          # (the grooves keep their black finish)
	DU = hexc ('#8d8878'); m = C ('rubber', 'dark', 'steel') & (h < 0); col[m] += (DU * .35 - col[m]) * (.35 * np.clip (.4 + .5 * ch[m], 0, 1))[:, None]
	sp = (rng (12).random ((N, N)) > .99965).astype (np.float32); sp = np.clip (nd.gaussian_filter (sp, .8) * 4, 0, 1) * (front & ~C ('chrome', 'black', 'lens', 'jewel')); col += (hexc ('#a09c90') - col) * (.35 * sp)[..., None]          # (specks)
	# finger marks on the keys: in the gloss, hardly in the colour
	r = rng (21); keys = C ('key', 'keysm', 'gkey', 'lampr', 'lampa') & front
	for i, box in enumerate (nd.find_objects (A)):
		if box is None or not (keys[box] & (A[box] == i + 1)).any (): continue
		x, y = pos[box][..., 0] - r.normal (0, 5), pos[box][..., 1] - r.normal (0, 4); an = r.normal (0, .5); u = x * math.cos (an) + y * math.sin (an); v = -x * math.sin (an) + y * math.cos (an); f = np.clip (1 - np.hypot (u / 11, v / 15), 0, 1) ** .5 * (.55 + .45 * np.sin (np.hypot (u, v * .8 + 5) * 2.6 + .8 * np.sin (u * .5))) * r.uniform (.5, 1) * (A[box] == i + 1); sm[box] += .10 * f; col[box] *= (1 + .05 * f)[..., None]
	dx, dy = normals (H * (cls > 0), .5, nd.binary_erosion (cls > 0)); n = pack (dx + dx0, dy + dy0)
	near = nd.distance_transform_edt (cls == 0, return_distances=False, return_indices=True); fill = lambda a: a[near[0], near[1]]          # (outside the charts: the nearest chart's)
	return fill (np.clip (col, 0, 1)), np.clip (fill (sm), .05, .95), np.clip (fill (me), 0, 1), n

def plate (n=2048):
	"""the plates' powder coat: a fine orange peel, hardly mottled"""
	g1, g2, mt = fbm (n, 2.4, 2, 1), fbm (n, 6, 3, 2), fbm (n, 60, 4, 3); c = hexc (PLATE) * (1 + .012 * mt + .02 * g1)[..., None]; sp = np.clip (nd.gaussian_filter ((rng (12).random ((n, n)) > .99985).astype (np.float32), .8) * 4, 0, 1); c += (hexc ('#d8d6cc') - c) * (.25 * sp)[..., None]
	return c, pack (*normals (.16 * (g1 + .7 * g2))), .40 + .018 * mt

# ---------------------------------------------------------------- a page's own: lettering, wear

def ink (P):
	W, H = P['ink']; im = np.zeros ((H, W, 4), np.float32); im[..., :3] = hexc ('#f3f3f0'); q = T * 4; wear = 1 - .22 * S01 (.9, 1.6, fbm (max (W, H), 22, 5, 5))[:H, :W]
	for k, u, v, w, h in P['cells']:
		g = Image.new ('L', (w * 4, h * 4), 0); d = ImageDraw.Draw (g)
		if k[0] == 't': s, z, an, b, c = k[1:]; d.text (({'m': w * 2, 'l': 1.5 * q, 'r': w * 4 - 1.5 * q}[an], z * q), s, font=font (z, b, q), fill=255, anchor=an + 's', stroke_width=0 if b else round (.10 * q))
		else: lw, c = k[1:]; d.rectangle ((0, h * 2 - lw * q / 2, w * 4, h * 2 + lw * q / 2 - 1), fill=255)
		a = np.asarray (g, np.float32).reshape (h, 4, w, 4).mean ((1, 3)) / 255; im[max (0, v - 1):v + h + 1, max (0, u - 1):u + w + 1, :3] = hexc (c); im[v:v + h, u:u + w, 3] = a
	im[..., 3] *= wear; return im

def wear (P, tri):
	"""dust beside what stands proud and what a wipe leaves, fine scratches, hand marks: colour and cover over 1920 x the page's height"""
	W, H = 2048, 1024; y0 = P['top']; hh = P['foot'] - y0; H = 64 if hh < 100 else 512 if hh < 700 else 1024; sx, sy = W / 1920, H / hh; hm = np.full ((H, W), -6, np.float32)
	for t in tri:
		p = t[:, :2] * (sx, sy) - (0, y0 * sy); a0, b0 = np.maximum (np.floor (p.min (0)).astype (int), 0); a1, b1 = np.minimum (np.ceil (p.max (0)).astype (int) + 1, (W, H))
		if a1 <= a0 or b1 <= b0: continue
		a = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[1, 1] - p[0, 1]) * (p[2, 0] - p[0, 0])
		if abs (a) < 1e-6: continue
		X = np.arange (a0, a1)[None] + .5; Y = np.arange (b0, b1)[:, None] + .5; w1 = ((X - p[0, 0]) * (p[2, 1] - p[0, 1]) - (Y - p[0, 1]) * (p[2, 0] - p[0, 0])) / a; w2 = ((p[1, 0] - p[0, 0]) * (Y - p[0, 1]) - (p[1, 1] - p[0, 1]) * (X - p[0, 0])) / a; w0 = 1 - w1 - w2
		z = np.where ((w0 > -.02) & (w1 > -.02) & (w2 > -.02), w0 * t[0, 2] + w1 * t[1, 2] + w2 * t[2, 2], -9); s = np.s_[b0:b1, a0:a1]; hm[s] = np.maximum (hm[s], z)
	on = nd.binary_erosion (np.abs (hm) < .2); up = np.clip (hm, 0, 5); d1 = np.clip (nd.gaussian_filter (up, 1.6) * .9, 0, 1); d2 = np.clip (nd.gaussian_filter (up, 6) * .5, 0, 1); low = np.clip (nd.shift (nd.gaussian_filter (up, 2.5), (-3 * sy, 0)), 0, 1)
	ch, bg = fbm (W, 14, 4, 5)[:H], fbm (W, 160, 4, 4)[:H]; rgb = np.zeros ((H, W, 3), np.float32); al = np.zeros ((H, W), np.float32)
	def over (c, a): nonlocal rgb, al; a = np.clip (a, 0, 1) * on; q = a + al * (1 - a); rgb = np.where (q[..., None] > 1e-4, (hexc (c) * a[..., None] + rgb * (al * (1 - a))[..., None]) / np.maximum (q, 1e-4)[..., None], hexc (c)); al = q
	over ('#0e0e0f', .50 * np.clip (nd.gaussian_filter (up, 1.0) * .8, 0, 1))          # (the shadow where a part meets its plate)
	over ('#1a1a1b', .22 * d2 * np.clip (.8 + .5 * bg, 0, 1.3)); over ('#8d8878', .24 * d1 * np.clip (.5 + .6 * ch, 0, 1) + .14 * low * np.clip (.4 + .7 * ch, 0, 1))
	im = Image.new ('L', (W * 3, H * 3), 0); d = ImageDraw.Draw (im); r = rng (11)
	def scr (px, py, an, L, c): k = r.uniform (-.15, .15); d.line ([((px + L * t * math.cos (an + k * t)) * sx * 3, (py - y0 + L * t * math.sin (an + k * t)) * sy * 3) for t in np.linspace (0, 1, 7)], fill=int (c), width=1)
	for i in range (170 if hh > 100 else 14): scr (r.uniform (0, 1920), r.uniform (y0, P['foot']), r.normal (.5, .9), r.gamma (2., 11), r.uniform (60, 200))
	for n, cx, cy in P['hands']:          # (more where hands work)
		for i in range (18 if n.startswith (('Tog', 'Lever', 'Wheel', 'Knob', 'Rot')) else 2): scr (r.normal (cx, 26), r.normal (cy, 30), r.uniform (0, 3.1), r.gamma (2., 6), r.uniform (60, 200))
	over ('#c9cbcf', .55 * np.asarray (im, np.float32).reshape (H, 3, W, 3).mean ((1, 3)) / 255)
	return np.concatenate ([rgb, al[..., None]], -1)

# ---------------------------------------------------------------- the small ones

LAMPS = {'warning': (0, 72, 368, 176), 'caution': (376, 72, 368, 176), 'dot': (752, 72, 128, 128), 'scram': (0, 256, 352, 352), 'hold': (360, 256, 384, 192)}
def lit (n=1024, k=3):
	im = Image.new ('RGB', (n * k, n * k)); d = ImageDraw.Draw (im)          # (light bars: 8 texels a pixel; the hatch's cells are 2 pixels)
	for i in range (64):
		for j in range (3):
			if (i + j) % 2 == 0: x0, y0 = 8 + i * 16, 8 + j * 16; d.rounded_rectangle ([v * k for v in (x0 + .8, y0 + .8, x0 + 15.2, y0 + 15.2)], 2 * k, fill='#a0f0b4')
	a = np.asarray (im.resize ((n, n), Image.BOX), np.float32) / 255; a = np.clip (a * .92 + nd.gaussian_filter (a, (5, 5, 0)) * .22, 0, 1); y, x = np.mgrid[0:n, 0:n].astype (np.float32); f = fbm (n, 90, 3, 9)
	for name, s, c, ribs, z, tc in (('warning', 'MASTER|WARNING', '#e0241c', 8, 12, '#ffffff'), ('caution', 'MASTER|CAUTION', '#eb9a10', 8, 12, '#1a0f02'), ('scram', 'SCRAM', '#e0241c', 8, 13, '#ffffff'), ('hold', 'HOLD', '#eb9a10', 0, 12, '#1a0f02')):
		u, v, w, h = LAMPS[name]; X, Y = (x[v:v + h, u:u + w] - u + .5) / w, (y[v:v + h, u:u + w] - v + .5) / h; g = .62 + .38 * np.exp (-((X - .5) ** 2 * 5 + (Y - .5) ** 2 * 4)) + .02 * f[v:v + h, u:u + w]          # (the bulb behind)
		if ribs: g = g * (1 - .30 * np.exp (-(((X * ribs + .5) % 1 - .5) / .09) ** 2) * (np.abs (X - .5) < .5 - .4 / ribs))
		b = hexc (c) * np.clip (g, 0, 1.1)[..., None]; t = Image.new ('L', (w * k, h * k)); q = ImageDraw.Draw (t); p = s.split ('|'); zz = z * 4 * k
		for i, l in enumerate (p): q.text ((w * k / 2, h * k / 2 + (z * .36 - (len (p) - 1) * (z + 1) / 2 + i * (z + 1)) * 4 * k), l, font=font (z, True, 4 * k), fill=255, anchor='ms')
		t = np.asarray (t.resize ((w, h), Image.BOX), np.float32)[..., None] / 255; a[v:v + h, u:u + w] = b + (hexc (tc) - b) * t
	u, v, w, h = LAMPS['dot']; X, Y = (x[v:v + h, u:u + w] - u + .5) / w * 2 - 1, (y[v:v + h, u:u + w] - v + .5) / h * 2 - 1; r = np.hypot (X, Y); a[v:v + h, u:u + w] = (hexc ('#28e05a') * (.55 + .45 * np.exp (-r * r * 2))[..., None] + .35 * np.exp (-((X + .2) ** 2 + (Y + .25) ** 2) * 14)[..., None]) * (1 - S01 (.88, .99, r))[..., None]
	return np.clip (a, 0, 1)

def pads (n=1024):
	"""the seat's cover: a pale fine-grained hide, 22 cm a repeat (the materials tint it)"""
	r = rng (51); k = 46000; P = r.uniform (0, n, (k, 2)); from_ = np.concatenate ([P + (a * n, b * n) for a in (-1, 0, 1) for b in (-1, 0, 1)])
	from scipy.spatial import cKDTree
	y, x = np.mgrid[0:n, 0:n]; d, _ = cKDTree (from_).query (np.stack ([x.ravel () + 2.5 * fbm (n, 12, 2, 52).ravel (), y.ravel () + 2.5 * fbm (n, 12, 2, 53).ravel ()], -1), k=2); e = np.clip ((d[:, 1] - d[:, 0]).reshape (n, n) / 2.0, 0, 1) ** .7          # (cells of the grain, creased between)
	h = 1.2 * e + .12 * fbm (n, 3, 2, 54); mt = fbm (n, 180, 4, 55); c = hexc ('#d2d2d0') * (.93 + .05 * e + .012 * mt + .012 * fbm (n, 2, 1, 56))[..., None]; return np.clip (c, 0, 1), pack (*normals (h, .22)), .36 + .10 * e + .012 * mt

def lining (n=1024):
	"""the cabin's lining: a dark woven cloth, 24 cm a repeat"""
	y, x = np.mgrid[0:n, 0:n] * (2 * math.pi / n); k = 128
	over = (np.sin (k * x / 2) * np.sin (k * y / 2) > 0).astype (np.float32); weave = over * np.abs (np.cos (k * x / 2)) + (1 - over) * np.abs (np.cos (k * y / 2))
	h = weave + .25 * fbm (n, 3, 2, 41); c = hexc ('#75777c') * (.89 + .10 * weave + .015 * fbm (n, 40, 4, 42) + .04 * fbm (n, 2, 1, 43))[..., None]
	dx = (np.roll (h, -1, 1) - np.roll (h, 1, 1)) * .20; dy = (np.roll (h, -1, 0) - np.roll (h, 1, 0)) * .20; q = 1 / np.sqrt (1 + dx * dx + dy * dy)
	return c, np.stack ([-dx * q, -dy * q, q], -1) * .5 + .5, .16 + .05 * weave

# ---------------------------------------------------------------- frost on the windscreen

def crystals (mask, seed, vm):
	"""ice growing inwards from a pane's edge: tips that run on, bend a little and throw side branches at some 60 degrees, each stopped by what
	is there already. Gives when each place was reached (inf: not), by which order of branch and of which stem's feather"""
	r = rng (seed); h, w = mask.shape; T = np.full ((h, w), np.inf, np.float32); L = np.full ((h, w), 9, np.uint8); own = np.zeros ((h, w), np.int32); F = np.zeros ((h, w), np.int32); fa = [0]; D = nd.distance_transform_edt (mask); gy, gx = np.gradient (nd.gaussian_filter (D, 12)); q = []; n = 0
	def tip (t, x, y, a, lv, v, left, par):
		nonlocal n; n += 1; fa.append (n if lv == 0 else fa[par]); heapq.heappush (q, (t, n, x, y, a, lv, v, left, par, r.normal (0, (.0013, .0030, .004, .004)[lv]), 0.0, 1 if r.random () < .5 else -1))
	ed = np.argwhere ((D > 0) & (D <= 1.5)); some = fbm (max (h, w), 260, 3, seed + 1)[:h, :w]          # (it does not start everywhere at once)
	for y, x in ed[r.permutation (len (ed))[:len (ed) // 14]]:
		a = math.atan2 (gy[y, x], gx[y, x]); tip (max (0, 45 - 55 * some[y, x] + r.exponential (40)), x + .5, y + .5, a + r.normal (0, .42), 0, r.uniform (.55, 1.0), 9e9, 0)
	step = 1.0; gap = (9.0, 6.0, 4.5, 9e9)
	while q:
		t, i, x, y, a, lv, v, left, par, bend, run, side = heapq.heappop (q); run_on = 0
		while run_on < 6:          # (six steps at a time: near enough to the order of growth)
			run_on += 1; x += step * math.cos (a); y += step * math.sin (a); a += bend + r.normal (0, .007 + .010 * lv); t += step / (v * vm); left -= step; run += step; xi, yi = int (x), int (y)
			if left < 0 or not (0 <= xi < w and 0 <= yi < h) or not mask[yi, xi]: break
			o = own[yi, xi]
			if o and o != i and not (o == par and run < 4): break
			own[yi, xi] = i; F[yi, xi] = fa[i]; T[yi, xi] = min (T[yi, xi], t); L[yi, xi] = min (L[yi, xi], lv)
			if lv < 3 and run - math.floor (run / gap[lv]) * gap[lv] < step and run > 4:
				side = -side; tip (t + r.exponential (3), x, y, a + side * (math.pi / 3 + r.normal (0, .07)), lv + 1, v * (.62 if lv == 0 else .5) * r.uniform (.8, 1.15), (260, 60, 14)[lv] * r.uniform (.5, 1.3), i)
				if lv == 0 and r.random () < .012: tip (t, x, y, a - side * r.uniform (.3, .7), 0, v * r.uniform (.8, 1.05), 9e9, i)          # (a stem that forks)
		else: heapq.heappush (q, (t, i, x, y, a, lv, v, left, par, bend, run, side))
	return T, L, F

FROST_N = 10          # as in dgv_panel.py: the sheets that show it one over the other
def frost (panes, W=4096, H=1024, ppm=1700):
	"""colour, and in alpha how early a place freezes. The sheets close up as 1 - (1 - alpha * opacity) ^ FROST_N"""
	out = np.zeros ((H, W, 4), np.float32); w0 = W // len (panes)
	for k, p in enumerate (panes):
		w, h = (round (v * ppm) for v in p['size']); m = Image.new ('L', (w0, H)); ImageDraw.Draw (m).polygon ([tuple (q) for q in p['poly']], fill=255); mask = np.asarray (m.resize ((w, h), Image.BOX)) > 100
		T, L, F = crystals (mask, 71 + 13 * k, 1.0); D = nd.distance_transform_edt (mask); far = D.max (); got = np.isfinite (T); d, ij = nd.distance_transform_edt (~got, return_indices=True); t = T[ij[0], ij[1]] + d * 2.0; lv = L[ij[0], ij[1]]
		f = F[ij[0], ij[1]]; tone = rng (61 + k).uniform (0, 1, F.max () + 1)[f]          # (every feather has its own density)
		t = nd.gaussian_filter (np.where (mask, t, 0), 2) / np.maximum (nd.gaussian_filter (mask.astype (np.float32), 2), .05); patch = fbm (max (w, h), 150, 4, 91 + k)[:h, :w]; t = t * (1 + .12 * patch) + 45 * (tone - .5)
		R = np.interp (t, np.quantile (t[mask], np.linspace (0, 1, 400)), np.linspace (0, 1, 400))          # (0..1: the share of the pane frozen before)
		wid = np.array ([1.7, 1.15, .85, .7] + [.7] * 6)[lv]; s = np.array ([1.0, .72, .50, .36] + [.3] * 6)[lv]; ridge = nd.gaussian_filter (s * np.exp (-(d / wid) ** 2), .55); soft = nd.gaussian_filter (ridge, 5); soft /= np.percentile (soft[mask], 98)
		hoar = np.clip (.5 + .5 * fbm (max (w, h), 3, 2, 81 + k)[:h, :w], 0, 1); D = D * (1 + .5 * fbm (max (w, h), 40, 3, 95 + k)[:h, :w]); rim = np.exp (-np.maximum (D, 0) / (.012 * ppm))
		body = np.interp (R, (0, .08, .22, .45, .75, 1), (.95, .62, .34, .20, .13, .10)); film = .42 + .30 * tone + .28 * np.clip (soft, 0, 1); a = body * (film * (.80 + .4 * hoar) + 1.15 * ridge) + .45 * rim * (.7 + .6 * hoar); a = np.clip (a, 0, 1)
		g = np.clip (.66 + .10 * tone + .20 * ridge + .10 * hoar, 0, 1); c = np.stack ([g * .955, g * .985, g], -1); im = np.concatenate ([c, a[..., None]], -1); c = np.stack ([np.asarray (Image.fromarray (im[..., i].astype (np.float32)).resize ((w0, H), Image.LANCZOS)) for i in range (4)], -1); out[:, k * w0:(k + 1) * w0] = np.clip (c, 0, 1)
	return out

def main ():
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 else None; what = sys.argv[3].split (',') if len (sys.argv) > 3 else ['atlas', 'plate', 'pages', 'small', 'seat', 'frost']; jobs = []; J = json.load (open (os.path.join (work, 'panel.json')))
	def save (name, im, kind): p = os.path.join (work, name + '.png'); im.save (p, compress_level=1); jobs.append ((p, name, kind))
	u8 = lambda a: Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8)); half = lambda a, k=2: u8 (a.reshape (a.shape[0] // k, k, a.shape[1] // k, k).mean ((1, 3)))
	if 'atlas' in what: c, s, m, n = atlas (np.load (os.path.join (work, 'panel.npz')), J['arts']); save ('dgvp', u8 (c), 'color'); save ('dgvp_norm', u8 (n), 'normal'); save ('dgvp_rghn', half (s), 'gray'); save ('dgvp_metal', half (m), 'gray')
	if 'plate' in what: c, n, s = plate (); save ('dgvp_plate', u8 (c), 'color'); save ('dgvp_plate_norm', u8 (n), 'normal'); save ('dgvp_plate_rghn', half (s), 'gray'); save ('dgvp_plate_metal', Image.new ('L', (64, 64), 0), 'gray')
	if 'pages' in what:
		for k, P in J['pages'].items (): save ('dgvp_%s_ink' % k, u8 (ink (P)), 'color'); save ('dgvp_%s_wear' % k, u8 (wear (P, np.load (os.path.join (work, 'relief_%s.npy' % k)))), 'color'); P['dyn'] and save ('dgvp_%s_dyn' % k, Image.new ('RGB', tuple (P['dyn'])), 'color')
		save ('dgvp_dock_view', Image.new ('RGB', (8, 8)), 'color')          # (the external viewer's, before its first picture)
	if 'small' in what:
		c, n, s = lining (); save ('dgvp_lining', u8 (c), 'color'); save ('dgvp_lining_norm', u8 (n), 'normal'); save ('dgvp_lining_rghn', u8 (s), 'gray'); save ('dgvp_lining_metal', Image.new ('L', (64, 64), 0), 'gray'); save ('dgvp_lit', u8 (lit ()), 'color'); save ('dgvp_hud', Image.new ('RGB', (64, 64)), 'color')
		r = fbm (512, 200, 4, 31); q = fbm (512, 30, 4, 32); save ('dgvp_glass', Image.new ('RGB', (64, 64), (255, 255, 255)), 'color'); save ('dgvp_glass_rghn', u8 (.94 - .025 * np.clip (r, 0, 1) - .015 * np.clip (q, 0, 1)), 'gray'); save ('dgvp_glass_metal', Image.new ('L', (64, 64), 0), 'gray')
	if 'seat' in what:
		c, n, s = pads (); save ('dgvp_seat', u8 (c), 'color'); save ('dgvp_seat_norm', u8 (n), 'normal'); save ('dgvp_seat_rghn', u8 (s), 'gray'); save ('dgvp_seat_metal', Image.new ('L', (64, 64), 0), 'gray')
		y, x = np.mgrid[0:256, 0:128]; g = .80 + .20 * np.exp (-((x / 127 - .5) ** 2 * 6 + (y / 255 - .5) ** 2 * 5)) - .05 * ((x % 8 < 1) | (y % 8 < 1)); save ('dgvp_seat_lamp', u8 (g[..., None] * hexc ('#fff3de')), 'color')
	if 'frost' in what: save ('dgvp_frost', u8 (frost (J['pages']['main']['frost'])), 'color'); save ('dgvp_frost_transl', Image.new ('RGB', (64, 64), (150, 154, 158)), 'color')
	if tex:
		ps = [subprocess.Popen ([sys.executable, ENC, p, os.path.join (tex, 'DeltaGliderV' if os.path.isdir (os.path.join (tex, 'DeltaGliderV')) else '', name + '.dds'), kind], stdout=subprocess.DEVNULL) for p, name, kind in jobs]
		if any ([p.wait () for p in ps]): sys.exit ('ddsenc failed')

if __name__ == '__main__': main ()
