#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the modelled panel's textures (outside Blender, after dgv_panel.py):

    out/assetvenv/bin/python dgv_panel_paint.py <work dir> [<Textures dir>] [rough]

dgvp: colour, _norm, _rghn (smoothness), _metal. dgvp_back: the plates' silk-screened lettering alone, for the panel light.
dgvp_lit: the keys' light bars and the retro door window's legends. dgvp_dyn: black, the vessel draws on it. dgvp_glass: the panes.
Everything is drawn anew. No light or shadow is painted: only what the surfaces are, their wear, dust and finger marks."""

import math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd

HERE = os.path.dirname (os.path.abspath (__file__)); ENC = os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py'))
CLS = {n: i + 1 for i, n in enumerate ('plate placard red key keysm collar steel chrome dark rubber grip knob wheel guard bezel lip black alu lens blank frame seal stud'.split ())}
N = 4096; T = 4; AW, AH = 1000, 1100          # the art covers px 0..1000 of the drawing, T texels a pixel
SS = 2                                         # its supersampling
FONT = '/usr/share/fonts/truetype/liberation/LiberationSans-%s.ttf'

# ---------------------------------------------------------------- the lettering

class Art:
	def __init__ (self): self.i = Image.new ('L', (AW * T * SS, AH * T * SS), 0); self.d = ImageDraw.Draw (self.i); self.k = T * SS
	def font (self, z, b): return ImageFont.truetype (FONT % ('Bold' if b else 'Regular'), round (z * self.k))
	def t (self, x, y, s, z=12, an='m', b=False, c=255):          # (y: the first line's base line; lines z + 1 apart, as in the drawing)
		for i, l in enumerate (s.split ('|')): self.d.text ((x * self.k, (y + i * (z + 1)) * self.k), l, font=self.font (z, b), fill=c, anchor=an + 's')
	def vt (self, x, y, s, z=14, gap=None, b=True):
		g = gap or z + 2; y0 = y - (len (s) - 1) * g / 2 + z * .36
		for i, l in enumerate (s): self.t (x, y0 + i * g, l, z, b=b)
	def line (self, *p, w=1.5, c=255):
		q = [(p[i] * self.k, p[i + 1] * self.k) for i in range (0, len (p), 2)]; self.d.line (q, fill=c, width=round (w * self.k), joint='curve')
		for x, y in (q[0], q[-1]): r = w * self.k / 2; self.d.ellipse ((x - r, y - r, x + r, y + r), fill=c)
	def rect (self, x0, y0, x1, y1, r=0, c=255): self.d.rounded_rectangle ([v * self.k for v in (x0, y0, x1, y1)], r * self.k, fill=c)
	def cap (self, x1, x2, y, l, z=15):
		m, w = (x1 + x2) / 2, len (l) * z * .35 + 10; self.t (m, y + z * .36, l, z)
		if x2 - x1 > 2 * w + 16: self.line (x1, y, m - w, y); self.line (m + w, y, x2, y)
	def out (self): return np.asarray (self.i.resize ((AW * T, AH * T), Image.BOX), np.float32) / 255

def lettering ():
	I = Art (); K = Art (); W = Art ()          # white ink on the plates; black ink on the placards; white ink on parts
	for x, s, g in ((35, 'MAIN LEFT', 19), (103, 'MAIN RIGHT', 17.5)): K.vt (x, 635, s, 15, g)
	K.vt (203, 673, 'HOVER', 16, 34)
	for x in (35, 103): W.vt (x, 768, 'RET', 15, 21)
	I.t (286, 569, 'RETRO|DOORS', 13); I.t (286, 602, 'OPEN', 11); I.t (286, 677, 'CLOSE', 11)
	I.cap (18, 334, 836, 'HOVER STABILISATION'); I.line (66, 914, 66, 926, 176, 926, 176, 914); I.line (121, 926, 121, 939)
	I.t (24, 966, 'V/S', 14, 'l'); I.t (190, 967, 'm/s', 12, 'l'); I.t (268, 942, '+   SET   −', 13); I.t (24, 1020, 'ALT', 14, 'l'); I.t (190, 1021, 'm', 12, 'l')
	I.cap (374, 760, 935, 'ATTITUDE PROGRAM')
	x = 835.5; I.t (x, 548, 'BAY|DOORS', 13); I.t (x, 595, 'OPEN', 11); I.t (x, 702, 'CLOSE', 11); I.cap (794, 877, 733, 'LIGHTS', 13)
	I.t (x, 906, 'PANEL', 13)
	for k in range (11):
		a = math.radians (-135 + 27 * k); r1 = 41 if k % 5 == 0 else 38; I.line (x + 33 * math.sin (a), 972 - 33 * math.cos (a), x + r1 * math.sin (a), 972 - r1 * math.cos (a), w=1.7 if k % 5 == 0 else 1.2)
	I.t (x - 33, 1014, 'DIM', 11); I.t (x + 33, 1014, 'BRT', 11)
	for i in range (6):
		y = 578 + i * 48.8
		for a, b in ((393.9, 397.0), (737.0, 740.1)): I.line (a, y, b, y, w=2.2)          # (ticks: from the keys to the glass, on the frame)
	def key (cx, y0, h, s, z=12, lit=True): n = s.count ('|'); W.t (cx, y0 + h / 2 + z * .36 - n * (z + 1) / 2 - (4 if lit else 0), s, z, b=True)
	for i, s in enumerate (('LEVEL', 'HOLD|V/S', 'HOLD|ALT')): key (66 + i * 110, 858, 46, s)
	for i, s in enumerate (('KILL-R', 'HRLVL', 'PRO-G', 'RET-G', 'NML +', 'NML −')): key (396 + i * 68.5, 976, 46, s, 11)
	key (x, 756, 42, 'LANDING', 11.5); key (x, 814, 42, 'CABIN', 11.5)
	for cx, s in ((428, 'PWR'), (668, 'SEL'), (710, 'MNU')): key (cx, 880, 22, s, 12, False)
	W.t (63.9, 744, 'L', 9.5, b=True); W.t (90, 744, 'R', 9.5, b=True)
	W.line (x, 953.2, x, 962.0, w=2.6)          # (the knob's pointer)
	return I.out (), K.out (), W.out ()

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

# ---------------------------------------------------------------- per texel: place, class

def bake (work):
	Q = np.load (os.path.join (work, 'panel.npz')); uv = Q['uv'] * N; pl = Q['pl'].astype (np.float32); cl, ed, dr, gr, names = Q['cls'], Q['edge'], Q['dir'], Q['grp'], list (Q['names'])
	pos = np.zeros ((N, N, 3), np.float32); cls = np.zeros ((N, N), np.uint8); edge = np.zeros ((N, N), np.uint8); front = np.zeros ((N, N), bool); grp = np.zeros ((N, N), np.uint8)
	for t in range (len (uv)):
		p = uv[t]; x0, y0 = np.maximum (np.floor (p.min (0) - 1.5).astype (int), 0); x1, y1 = np.minimum (np.ceil (p.max (0) + 1.5).astype (int), N)
		a = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[1, 1] - p[0, 1]) * (p[2, 0] - p[0, 0])
		if abs (a) < 1e-7: continue
		X = np.arange (x0, x1)[None, :] + .5; Y = np.arange (y0, y1)[:, None] + .5
		w1 = ((X - p[0, 0]) * (p[2, 1] - p[0, 1]) - (Y - p[0, 1]) * (p[2, 0] - p[0, 0])) / a; w2 = ((p[1, 0] - p[0, 0]) * (Y - p[0, 1]) - (p[1, 1] - p[0, 1]) * (X - p[0, 0])) / a; w0 = 1 - w1 - w2
		L = max (np.hypot (*(p[1] - p[0])), np.hypot (*(p[2] - p[1])), np.hypot (*(p[0] - p[2]))); m = -1.4 * L / abs (a); mn = np.minimum (np.minimum (w0, w1), w2)
		sub = cls[y0:y1, x0:x1]; put = (mn >= 0) | ((mn >= m) & (sub == 0))
		if not put.any (): continue
		pos[y0:y1, x0:x1][put] = (w0[..., None] * pl[t, 0] + w1[..., None] * pl[t, 1] + w2[..., None] * pl[t, 2])[put]
		sub[put] = cl[t]; edge[y0:y1, x0:x1][put] = ed[t]; front[y0:y1, x0:x1][put] = dr[t] == 0; grp[y0:y1, x0:x1][put] = gr[t]
	return pos, cls, edge, front, grp, names

def paint (work):
	pos, cls, edge, front, grp, names = bake (work); ink, blk, wht = lettering ()
	yy, xx = np.mgrid[0:N, 0:N]
	ax = np.clip (np.round (pos[..., 0] * T - .5).astype (int), 0, AW * T - 1); ay = np.clip (np.round (pos[..., 1] * T - .5).astype (int), 0, AH * T - 1)          # (the texel's own place in the art)
	C = lambda *n: np.isin (cls, [CLS[k] for k in n]); static = np.isin (grp, [names.index (n) for n in ('Panel', 'Panel2', 'Panel3')])
	# how deep each place lies among its neighbours (on the drawing's grid, 2 cells a pixel): where dust stays
	hm = np.full ((AH * 2, AW * 2), -6, np.float32); s = front & (cls > 0) & (pos[..., 0] > 0) & (pos[..., 0] < AW - 1); np.maximum.at (hm, (np.clip (pos[..., 1][s] * 2, 0, AH * 2 - 1).astype (int), (pos[..., 0][s] * 2).astype (int)), np.clip (pos[..., 2][s], -6, 8))
	hm = np.maximum (hm, nd.grey_closing (hm, 3)); gx, gy = np.clip (pos[..., 0] * 2, 0, AW * 2 - 1).astype (int), np.clip (pos[..., 1] * 2, 0, AH * 2 - 1).astype (int)
	dp1 = nd.gaussian_filter (np.clip (hm, -1, 4), 3)[gy, gx]; dp2 = nd.gaussian_filter (np.clip (hm, -1, 4), 9)[gy, gx]; h = pos[..., 2]
	near = np.clip (dp1 - np.clip (h, -1, 4), 0, 3) / 3; far = np.clip (dp2 - np.clip (h, -1, 4), 0, 3) / 3
	# noises: g fine grain, m mottle, b big, c chips, sm smears, br brushed (along u)
	g1, g2, mt, bg, ch = fbm (N, 2.4, 2, 1), fbm (N, 6, 3, 2), fbm (N, 60, 4, 3), fbm (N, 500, 5, 4), fbm (N, 22, 5, 5); br = fbm (N, 3, 3, 6, (1, 40)); hair = fbm (N, 1.6, 2, 7, (1, 90))
	col = np.zeros ((N, N, 3), np.float32); sm = np.full ((N, N), .4, np.float32); me = np.zeros ((N, N), np.float32); H = np.zeros ((N, N), np.float32)
	def base (m, c, s, metal=0., grain=0., mot=.0, sv=.0):
		k = 1 + mot * (.6 * mt[m] + .4 * bg[m]) + .02 * g1[m]; col[m] = hexc (c)[None, :] * k[:, None]; sm[m] = s + sv * (.5 * mt[m] + .5 * bg[m]); me[m] = metal; H[m] += grain * (g1[m] + .7 * g2[m])
	base (C ('plate', 'blank'), '#86878f', .40, 0, .16, .028, .035)          # powder coat: blue-grey, a fine orange peel
	base (C ('placard'), '#b3b3ae', .42, 0, .05, .04, .03); base (C ('red'), '#8f1712', .45, 0, .05, .05, .03)
	base (C ('key'), '#303235', .43, 0, .17, .05, .04); base (C ('keysm'), '#313336', .43, 0, .17, .05, .04)          # moulded, matt
	base (C ('collar'), '#1f2023', .44, 0, .08, .05, .03); base (C ('bezel'), '#3a3c42', .42, 0, .15, .05, .03)
	base (C ('grip'), '#2b2c2f', .46, 0, .16, .06, .05); base (C ('knob'), '#1b1c1e', .45, 0, .14, .05, .04); base (C ('rubber'), '#0e0e0f', .22, 0, .25, .1); base (C ('dark'), '#0b0b0c', .25); base (C ('black'), '#060607', .3)
	base (C ('steel'), '#a9abad', .56, .65, 0, .06, .05); base (C ('chrome'), '#eceded', .72, .70, 0, .03, .04); base (C ('alu'), '#c4c6c9', .56, .6, 0, .03, .03); base (C ('wheel'), '#b2b3b4', .50, .55, .06, .08, .05)
	base (C ('guard'), '#9c1d16', .56, 0, .05, .05, .05); base (C ('lip'), '#2c2d31', .33, 0, .0, .06, .03); base (C ('lens'), '#050506', .7)
	base (C ('frame'), '#686a70', .42, 0, .03, .04, .03); base (C ('stud'), '#7d7f83', .55, .6); base (C ('seal'), '#0c0c0d', .30, 0, .02, .04)
	m = C ('steel'); H[m] += .10 * br[m]; sm[m] += .04 * br[m]; col[m] *= (1 + .05 * hair[m])[:, None]
	m = C ('lip'); q = fbm (N, 3, 2, 8); H[m] += .45 * np.abs (q[m]) ** .7          # (leathergrain)
	m = C ('blank'); H[m] *= .35          # (its texels are four times as large)
	# turned faces: rings about their own middle
	m = C ('alu') & front; r = np.hypot (pos[..., 0] - 835.5, pos[..., 1] - 972); H[m] += .16 * np.sin (r[m] * T * 1.9) + .06 * g1[m]
	# brushed streaks on the blank and the plates' finish are left out: powder coat has none
	# lettering
	a = np.where (static & front & C ('plate', 'bezel'), ink[ay, ax], 0); wear = 1 - .30 * S01 (.75, 1.5, ch) - .06 * (g1 > .8)
	INK = hexc ('#f1f1ee'); col += (INK - col) * (a * wear)[..., None]; sm += (.36 - sm) * a; H += .22 * a          # (silk-screen ink stands a little proud)
	a = np.where (static & front & C ('placard'), blk[ay, ax], 0); col += (hexc ('#17181a') - col) * a[..., None]; sm += (.3 - sm) * a; H -= .9 * a          # (engraved, filled with black)
	a = np.where (static & front & C ('red'), wht[ay, ax], 0); col += (hexc ('#e9e6e0') - col) * (.95 * a)[..., None]; H -= .9 * a
	mv = ~static & front & C ('key', 'keysm', 'grip', 'knob'); a = np.where (mv, wht[ay, ax], 0); leg = np.empty ((N, N, 3), np.float32); leg[:] = hexc ('#cdf0d6')
	leg[C ('grip', 'knob')] = hexc ('#dcdcd8'); leg[grp == names.index ('MfdPwr')] = hexc ('#ff3d30')
	for n in ('MfdSel', 'MfdMnu'): leg[grp == names.index (n)] = hexc ('#f0f1f2')
	col += (leg - col) * (.94 * a)[..., None]; sm += (.40 - sm) * a; H -= .45 * a
	# keys: the light bar's dark lens with its hatch, the legend inserts of the side keys
	x, y = pos[..., 0], pos[..., 1]
	def rbox (x0, y0, x1, y1, r=1.0):          # signed distance [px], inside negative
		qx = np.abs (x - (x0 + x1) / 2) - (x1 - x0) / 2 + r; qy = np.abs (y - (y0 + y1) / 2) - (y1 - y0) / 2 + r; return np.hypot (np.maximum (qx, 0), np.maximum (qy, 0)) + np.minimum (np.maximum (qx, qy), 0) - r
	def lens (m, d, hatch=None):
		w = (1 - S01 (-.3, .3, d)) * m; rim = np.exp (-(d / .45) ** 2) * m
		c = np.empty ((N, N, 3), np.float32); c[:] = hexc ('#0a0c0b')
		if hatch is not None: c += (hexc ('#27332b') - hexc ('#0a0c0b')) * hatch[..., None]
		col[:] = col + (c - col) * w[..., None]; sm[:] = sm + (.72 - sm) * w; H[:] = H * (1 - w) - .5 * w - .5 * rim
	hat = lambda x0, y0, y1: (((np.floor ((x - x0) / 2) + np.floor ((y - y0) / 2)) % 2 == 0) & (y > y0) & (y < y1)).astype (np.float32)
	kx = [(66 + i * 110, 46, 904) for i in range (3)] + [(396 + i * 68.5, 29.5, 1022) for i in range (6)] + [(835.5, 37.5, 798), (835.5, 37.5, 856)]
	for cx, w2, y1 in kx:
		x0 = cx - w2 + 8; mk = C ('key') & ~static & front & (np.abs (x - cx) < w2) & (np.abs (y - y1 + 8) < 9); lens (mk, rbox (x0, y1 - 11.5, cx + w2 - 8, y1 - 3.5, .8), hat (x0 + 1, y1 - 10.5, y1 - 4.5))
	for cx in (374, 762):
		for i in range (6): cy = 578 + i * 48.8; mk = C ('keysm') & front & (np.abs (x - cx) < 16) & (np.abs (y - cy) < 13); lens (mk, rbox (cx - 11.6, cy - 7.5, cx + 11.6, cy + 7.5, .8))
	# wear: edges rubbed (paint to primer and metal; mouldings to a paler shine)
	eb = nd.gaussian_filter ((edge > 0).astype (np.float32) * (cls > 0), 2.2) * np.where (C ('bezel'), .6, np.where (C ('placard', 'red', 'collar'), .85, 1)); wn = .55 * ch + .45 * mt
	m = C ('plate', 'blank', 'bezel', 'collar', 'placard', 'red', 'guard'); rub = np.where (m, S01 (.62, 1.0, eb * (1 + .0 * eb) + .42 * wn - .12), 0); chip = np.where (m, S01 (1.10, 1.17, eb + .42 * wn), 0) * np.where (C ('blank'), .5, 1)
	col += (np.minimum (col * 1.35 + .035, 1) - col) * (.55 * rub)[..., None]; col += (hexc ('#a4a7ab') - col) * chip[..., None]; me = np.maximum (me, chip); sm += (.62 - sm) * chip; H -= .5 * chip
	m = C ('key', 'keysm', 'grip', 'knob'); rub = np.where (m, S01 (.35, 1.05, eb + .30 * wn), 0); col += (col * 1.7 + .03 - col) * (.8 * rub)[..., None]; sm += .18 * rub; H *= 1 - .5 * rub          # (polished by fingers)
	m = C ('wheel', 'steel', 'alu'); rub = np.where (m, S01 (.4, 1.0, eb + .25 * wn), 0); col += (col * 1.3 - col) * (.8 * rub)[..., None]; sm += .08 * rub
	m = C ('wheel') & (edge == 0) ; col[m] *= .30; sm[m] -= .15          # (the grooves keep their black finish)
	# scratches: a few fine ones on the plates
	sc = Image.new ('L', (AW * T, AH * T), 0); d = ImageDraw.Draw (sc); r = rng (11)
	for i in range (150):
		px, py = r.uniform (0, 890) * T, r.uniform (515, 1078) * T; an = r.normal (.5, .9); L = r.gamma (2., 14) * T; k = r.uniform (-.3, .3); q = [(px + L * t * math.cos (an + k * t), py + L * t * math.sin (an + k * t)) for t in np.linspace (0, 1, 7)]; d.line (q, fill=int (r.uniform (40, 170)), width=1)
	for cx, cy in ((286, 620), (120, 640), (836, 640), (268, 964)):          # (more where hands work)
		for i in range (26): px, py = r.normal (cx, 26) * T, r.normal (cy, 30) * T; an = r.uniform (0, 3.1); L = r.gamma (2., 6) * T; d.line ((px, py, px + L * math.cos (an), py + L * math.sin (an)), fill=int (r.uniform (40, 150)), width=1)
	a = np.where (static & front & C ('plate', 'bezel', 'placard', 'red'), np.asarray (sc, np.float32)[ay, ax] / 255, 0); col += (np.minimum (col * 1.3 + .05, 1) - col) * (.6 * a)[..., None]; H -= .35 * a; sm += .1 * a
	# dust: in the corners beside what stands proud, and what a wipe leaves
	d1 = np.where (static & front & C ('plate', 'blank', 'bezel', 'placard', 'red'), S01 (.05, .55, near * 1.5 + .22 * ch * (near > .02)), 0); d2 = np.where (static & front & C ('plate', 'blank', 'placard', 'red'), far, 0)
	col *= (1 - .16 * np.clip (d2 * 1.5, 0, 1))[..., None]; DU = hexc ('#8d8878'); col += (DU - col) * (.17 * d1 * (.6 + .4 * np.clip (g2 + .5, 0, 1)))[..., None]; sm -= .14 * d1
	m = C ('rubber', 'dark', 'steel') & (h < 0); col[m] += (DU * .35 - col[m]) * (.35 * np.clip (.4 + .5 * ch[m], 0, 1))[:, None]
	sp = (rng (12).random ((N, N)) > .99965).astype (np.float32); sp = np.clip (nd.gaussian_filter (sp, .8) * 4, 0, 1) * (front & ~C ('chrome', 'black', 'lens')); col += (hexc ('#a09c90') - col) * (.35 * sp)[..., None]          # (specks)
	# finger marks: in the gloss, hardly in the colour
	fm = np.zeros ((AH * T // 2, AW * T // 2), np.float32); r = rng (21); k2 = T // 2; Yf, Xf = np.mgrid[-22:22, -16:16].astype (np.float32)
	spots = [(66 + i * 110, 880) for i in range (3)] * 2 + [(396 + i * 68.5, 1000) for i in range (6)] * 2 + [(836, 780), (836, 838), (374, 600), (762, 640), (428, 890), (690, 890), (300, 660), (836, 655), (56, 730), (82, 728), (170, 784), (268, 990), (230, 620), (560, 1050), (320, 1040), (590, 895)]
	for cx, cy in spots:
		cx += r.normal (0, 5); cy += r.normal (0, 4); an = r.normal (0, .5); u = Xf * math.cos (an) + Yf * math.sin (an); v = -Xf * math.sin (an) + Yf * math.cos (an); e = np.hypot (u / 11, v / 15); ridge = .55 + .45 * np.sin (np.hypot (u, v * .8 + 5) * 2.6 + .8 * np.sin (u * .5)); q = np.clip (1 - e, 0, 1) ** .5 * ridge * r.uniform (.5, 1)
		big = np.kron (q, np.ones ((k2, k2), np.float32)); big = nd.gaussian_filter (big, .8); x0, y0 = int (cx * k2) - big.shape[1] // 2, int (cy * k2) - big.shape[0] // 2; fm[y0:y0 + big.shape[0], x0:x0 + big.shape[1]] = np.maximum (fm[y0:y0 + big.shape[0], x0:x0 + big.shape[1]], big)
	f = np.where (front & ~C ('black', 'dark', 'rubber'), fm[np.clip (ay // 2, 0, fm.shape[0] - 1), np.clip (ax // 2, 0, fm.shape[1] - 1)], 0) * np.clip (.7 + .5 * mt, .2, 1); sm += .10 * f; col *= (1 + .05 * f)[..., None]
	# the sides under the edges and everything not seen from the front: a little darker with dirt, nothing else
	# normals from the height field (x: +u, y: +v)
	g = H * (cls > 0); dx = (np.roll (g, -1, 1) - np.roll (g, 1, 1)) * .5; dy = (np.roll (g, -1, 0) - np.roll (g, 1, 0)) * .5; inside = nd.binary_erosion (cls > 0, iterations=1); dx *= inside; dy *= inside
	# mouldings are never flat: the key tops sink a little towards their middle
	kc = C ('key') & front & ~static
	for cx, w2, y1 in kx: mk = kc & (np.abs (x - cx) < w2 - 2) & (np.abs (y - (y1 - 23 if y1 > 860 else y1 - 21)) < 21); dx[mk] += -.055 * (x[mk] - cx) / w2; dy[mk] += -.075 * (y[mk] - (y1 - 23 if y1 > 860 else y1 - 21)) / 23
	nz = 1 / np.sqrt (1 + dx * dx + dy * dy); nrm = np.stack ([-dx * nz, -dy * nz, nz], -1) * .5 + .5
	# texels outside the charts: the nearest chart's
	miss = cls == 0; near_i = nd.distance_transform_edt (miss[::1, ::1], return_distances=False, return_indices=True) if miss.any () else None
	def fill (a): return a[near_i[0], near_i[1]] if near_i is not None else a
	return fill (np.clip (col, 0, 1)), np.clip (fill (sm), .05, .95), np.clip (fill (me), 0, 1), nrm, ink

def lit ():
	k = 4; im = Image.new ('L', (1024 * k, 256 * k), 0); d = ImageDraw.Draw (im)          # (light bars: 8 texels a pixel; the hatch's cells are 2 pixels)
	for i in range (0, 64):
		for j in range (3):
			if (i + j) % 2 == 0: x0, y0 = 8 + i * 16, 8 + j * 16; d.rounded_rectangle ([v * k for v in (x0 + .8, y0 + .8, x0 + 15.2, y0 + 15.2)], 2 * k, fill=255)
	f = ImageFont.truetype (FONT % 'Bold', 60 * k)
	for x, s in ((0, 'OPEN'), (430, 'CLOSED')): d.text (((x + 200) * k, 130 * k), s, font=f, fill=255, anchor='mm')
	a = np.asarray (im.resize ((1024, 256), Image.BOX), np.float32) / 255; soft = nd.gaussian_filter (a, 5); a = np.clip (a * .92 + soft * .22, 0, 1); return Image.fromarray ((a * 255).astype (np.uint8)).convert ('RGB')

def lining (n=1024):
	"""the cabin's lining: a dark woven cloth, 24 cm a repeat"""
	y, x = np.mgrid[0:n, 0:n] * (2 * math.pi / n); k = 128
	over = (np.sin (k * x / 2) * np.sin (k * y / 2) > 0).astype (np.float32); weave = over * np.abs (np.cos (k * x / 2)) + (1 - over) * np.abs (np.cos (k * y / 2))
	h = weave + .25 * fbm (n, 3, 2, 41); c = hexc ('#75777c') * (.80 + .20 * weave + .015 * fbm (n, 40, 4, 42) + .04 * fbm (n, 2, 1, 43))[..., None]
	dx = (np.roll (h, -1, 1) - np.roll (h, 1, 1)) * .35; dy = (np.roll (h, -1, 0) - np.roll (h, 1, 0)) * .35; q = 1 / np.sqrt (1 + dx * dx + dy * dy)
	return c, np.stack ([-dx * q, -dy * q, q], -1) * .5 + .5, .16 + .05 * weave

def main ():
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 else None; jobs = []
	def save (name, im, kind): p = os.path.join (work, name + '.png'); im.save (p, compress_level=1); jobs.append ((p, name, kind))
	u8 = lambda a: Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8))
	c, s, m, n, e = paint (work)
	save ('dgvp', u8 (c), 'color'); save ('dgvp_norm', u8 (n), 'normal'); half = lambda a, k: u8 (a.reshape (N // k, k, N // k, k).mean ((1, 3)))
	save ('dgvp_rghn', half (s, 2), 'gray'); save ('dgvp_metal', half (m, 2), 'gray')
	b = np.zeros ((1024, 2048), np.float32)
	for x0, y0, x1, y1, u, v in np.load (os.path.join (work, 'back.npy')): ax, ay = round (x0 * T), round (y0 * T); w, h = round ((x1 - x0) * T), round ((y1 - y0) * T); b[int (v):int (v) + h, int (u):int (u) + w] = e[ay:ay + h, ax:ax + w]
	save ('dgvp_back', u8 (b[..., None] * np.array ([1.0, .93, .80])), 'color')
	c, n, s = lining (); save ('dgvp_lining', u8 (c), 'color'); save ('dgvp_lining_norm', u8 (n), 'normal'); save ('dgvp_lining_rghn', u8 (s), 'gray'); save ('dgvp_lining_metal', Image.new ('L', (64, 64), 0), 'gray')
	save ('dgvp_lit', lit (), 'color'); save ('dgvp_dyn', Image.new ('RGB', (1024, 512)), 'color')
	r = fbm (512, 200, 4, 31); q = fbm (512, 30, 4, 32); save ('dgvp_glass', Image.new ('RGB', (64, 64), (255, 255, 255)), 'color'); save ('dgvp_glass_rghn', u8 (.90 - .05 * np.clip (r, 0, 1) - .03 * np.clip (q, 0, 1)), 'gray'); save ('dgvp_glass_metal', Image.new ('L', (64, 64), 0), 'gray')
	if tex:
		ps = [subprocess.Popen ([sys.executable, ENC, p, os.path.join (tex, 'DeltaGliderV', name + '.dds'), kind], stdout=subprocess.DEVNULL) for p, name, kind in jobs]
		if any (p.wait () for p in ps): sys.exit ('ddsenc failed')

if __name__ == '__main__': main ()
