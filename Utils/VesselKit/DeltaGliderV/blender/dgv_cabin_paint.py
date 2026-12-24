#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the cabin's two atlases (outside Blender, after dgv_panel.py):

    out/assetvenv/bin/python dgv_cabin_paint.py <work dir> [<Textures dir>] [hard,soft,detail]

dgvp_hard: moulded, painted and metal parts; dgvp_soft: cloth, hide, padding, webbing (colour, _norm, _rghn: smoothness, _metal,
_detail and _detnorm: the grain close by, tiling). The colour carries the contact shadow of the nearest 11 cm (dgv_cabin_uv.bake);
all else is what the surfaces are: grain, stitches, weave, handling marks, dust in the corners."""

import json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from dgv_panel_paint import fbm, hexc, lin, srgb, S01, normals, pack, font, CLS, PLATE, ENC, rng

CLS = dict (CLS)
for n in 'mould matt fab fabdark hide hidedark cover trim anod retain reveal fast decal web slate strip grip2 track loop'.split (): CLS.setdefault (n, max (CLS.values ()) + 1)          # (as dgv_cabin_kit.py)
N = 4096

def inship (pos, size, seed):
	"""soft noise in the ship's own space (mean 0, spread 1); size: its coarsest grain [m]"""
	r = np.random.default_rng (seed); v = sum (a * (lambda q: q / q.std ()) (nd.gaussian_filter (r.standard_normal ((96, 96, 96)).astype (np.float32), g, mode='wrap')) for g, a in ((6, 1), (3, .55), (1.5, .3))); v = (v - v.mean ()) / v.std (); out = np.empty (pos.shape[:2], np.float32)
	for y in range (0, len (pos), 512): out[y:y + 512] = nd.map_coordinates (v, np.moveaxis (pos[y:y + 512], -1, 0) * (15 / size), order=1, mode='grid-wrap')
	return out

def raster (J, P):
	"""the charts' texels: place on the ship, class, edge, along the rim and away from it, chart, way out"""
	uv = P['uv'] * N; o = dict (pos=np.zeros ((N, N, 3), np.float32), ad=np.zeros ((N, N, 2), np.float32), cls=np.zeros ((N, N), np.uint8), edge=np.zeros ((N, N), np.uint8), ch=np.zeros ((N, N), np.int32), up=np.zeros ((N, N), np.float32)); cl = o['cls']; o['ad'][...] = (0, .5)
	pos, ad, cls, edge, ch, nr = P['pos'].astype (np.float32), P['ad'].astype (np.float32), P['cls'], P['edge'], P['ch'], P['nrm'][..., 1].mean (1)
	for t in range (len (uv)):
		p = uv[t]; x0, y0 = np.maximum (np.floor (p.min (0) - 1.5).astype (int), 0); x1, y1 = np.minimum (np.ceil (p.max (0) + 1.5).astype (int), N); a = (p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[1, 1] - p[0, 1]) * (p[2, 0] - p[0, 0])
		if abs (a) < 1e-7: continue
		X = np.arange (x0, x1)[None, :] + .5; Y = np.arange (y0, y1)[:, None] + .5; w1 = ((X - p[0, 0]) * (p[2, 1] - p[0, 1]) - (Y - p[0, 1]) * (p[2, 0] - p[0, 0])) / a; w2 = ((p[1, 0] - p[0, 0]) * (Y - p[0, 1]) - (p[1, 1] - p[0, 1]) * (X - p[0, 0])) / a; w0 = 1 - w1 - w2
		L = max (np.hypot (*(p[1] - p[0])), np.hypot (*(p[2] - p[1])), np.hypot (*(p[0] - p[2]))); mn = np.minimum (np.minimum (w0, w1), w2); s = np.s_[y0:y1, x0:x1]; put = (mn >= 0) | ((mn >= -1.4 * L / abs (a)) & (cl[s] == 0))
		if not put.any (): continue
		W = np.stack ([w0 + 0 * w1, w1, w2], -1)[put].astype (np.float32); o['pos'][s][put] = W @ pos[t]; o['ad'][s][put] = W @ ad[t]; cl[s][put] = cls[t]; o['edge'][s][put] = edge[t]; o['ch'][s][put] = ch[t]; o['up'][s][put] = nr[t]
	return o

def seams (l, w, on=.0050, off=.0022, dash=True):
	"""stitched lines on the atlas: how much thread, how deep the seam (0..1); l: polylines [texels] with their scale last"""
	th = Image.new ('L', (N, N), 0); cr = Image.new ('L', (N, N), 0); d, c = ImageDraw.Draw (th), ImageDraw.Draw (cr)
	for q in l:
		k = q[-1][0]; P = np.array (q[:-1]); c.line ([tuple (p) for p in P], fill=255, width=max (2, round (.0022 * k)))
		if not dash: continue
		seg = np.hypot (*np.diff (P, axis=0).T); L = np.r_[0, np.cumsum (seg)]; at = lambda t: (np.interp (t, L, P[:, 0]), np.interp (t, L, P[:, 1])); n = np.array ((-(P[-1] - P[0])[1], (P[-1] - P[0])[0])); n = n / max (1e-6, np.hypot (*n)) * .0050 * k
		for t in np.arange (0, L[-1], (on + off) * k):
			for s in (-1, 1): a, b = np.array (at (t)) + n * s, np.array (at (min (L[-1], t + on * k))) + n * s; d.line ([tuple (a), tuple (b)], fill=255, width=max (1, round (w * k)))
	f = lambda im, s: nd.gaussian_filter (np.asarray (im, np.float32) / 255, s); return f (th, .5), f (cr, 1.0)

class Ground:
	def __init__ (s, work, mat, J):
		P = np.load (os.path.join (work, 'cabin.npz')); P = {k[len (mat) + 1:]: P[k] for k in P.files if k.startswith (mat)}; s.J = J[mat]; s.k = s.J['k']; o = raster (s.J, P); s.o = o; s.cls = o['cls']; s.used = s.cls > 0
		s.col = np.zeros ((N, N, 3), np.float32); s.sm = np.full ((N, N), .35, np.float32); s.me = np.zeros ((N, N), np.float32); s.H = np.zeros ((N, N), np.float32)
		f = os.path.join (work, 'ao_%s.npy' % mat); a = np.load (f).astype (np.float32) / 255 if os.path.exists (f) else np.ones ((N // 2, N // 2), np.float32); s.ao = np.asarray (Image.fromarray (a).resize ((N, N), Image.BICUBIC))
		s.g1 = fbm (N, 2.2, 2, 101); s.mt, s.bg, s.ch = (inship (o['pos'], *q) for q in ((.075, 103), (.62, 104), (.026, 105)))          # (tone by the place on the ship: no step from chart to chart)
		s.grain = .14 if mat == 'cabhard' else .20
	def m (s, *n): return np.isin (s.cls, [CLS[k] for k in n])
	def base (s, n, c, sm, metal=0., grain=0., mot=.0, sv=.0):
		m = s.m (*n.split ()); c = hexc (c) if isinstance (c, str) else np.asarray (c, np.float32); s.col[m] = c[None] * (1 + .30 * mot * (.5 * s.mt[m] + .5 * s.bg[m]) + .012 * s.g1[m])[:, None]; s.sm[m] = sm + sv * (.5 * s.mt[m] + .5 * s.bg[m]); s.me[m] = metal; s.H[m] += grain * s.grain * s.g1[m]; return m
	def mix (s, c, a): s.col += ((hexc (c) if isinstance (c, str) else c) - s.col) * a[..., None]
	def finish (s, floor=.50, power=.9):
		ao = np.where (s.free, 1.0, floor + (1 - floor) * np.clip (s.ao / .80, 0, 1) ** power); s.dust = np.clip (1 - s.ao, 0, 1); s.col *= ao[..., None]; s.sm *= .80 + .20 * ao
		dx, dy = normals (s.H * s.used, .5, nd.binary_erosion (s.used)); n = pack (dx, dy); near = nd.distance_transform_edt (~s.used, return_distances=False, return_indices=True); f = lambda a: a[near[0], near[1]]; return tuple (np.clip (f (a), 0, 1) for a in (s.col, s.sm, s.me, n))

TONE = {'plate': '#8f9095', 'placard': '#c0c0bb', 'red': '#971a14', 'key': '#414347', 'white': '#dcdcd6', 'guard': '#a5211a', 'redh': '#a5211a', 'brass': '#a58a4c', 'lens': '#07080a', 'yellow': '#c89b2c'}
def tint (t): return srgb (lin (hexc (PLATE)) * np.array (t)).astype (np.float32)

def fasteners (g):
	"""the heads, drawn once a kind: a six-lobed recess, a flush screw in its washer, a quarter-turn stud with its slot and lock mark"""
	yy, xx = np.mgrid[0:N, 0:N]
	for name, (ox, oy, k) in g.J['named'].items ():
		if not name.startswith ('fast'): continue
		_, kind, r = name.split (':'); r = float (r); R = int (1.2 * r * k) + 2; s = np.s_[max (0, int (oy) - R):int (oy) + R, max (0, int (ox) - R):int (ox) + R]; x, y = (xx[s] + .5 - ox) / (k * r), (yy[s] + .5 - oy) / (k * r); q = np.hypot (x, y); a = np.arctan2 (y, x); m = g.cls[s] == CLS['fast']; px = 1 / (k * r)
		c = np.empty ((*x.shape, 3), np.float32); sm = np.full (x.shape, .62, np.float32); h = np.zeros (x.shape, np.float32); me = np.full (x.shape, .50, np.float32); st = hexc ('#adafb2')
		if kind == 'hex': c[:] = st; rec = 1 - S01 (-px, px, q - (.36 + .055 * np.cos (6 * a))); c *= (1 - .85 * rec)[..., None]; h -= 1.6 * rec; sm -= .25 * rec; c *= (1 + .10 * np.exp (-((q - .72) / .08) ** 2))[..., None]
		elif kind == 'flush': c[:] = hexc ('#8b8d91'); rim = np.exp (-((q - .92) / (.05 + px)) ** 2); c *= (1 - .55 * rim)[..., None]; h -= .7 * rim; rec = 1 - S01 (-px, px, q - (.44 + .07 * np.cos (6 * a))); c *= (1 - .82 * rec)[..., None]; h -= 1.4 * rec; sm -= .2 * rec
		else: c[:] = hexc ('#6d6f74'); rim = np.exp (-((q - .84) / (.045 + px)) ** 2); c *= (1 - .55 * rim)[..., None]; h -= .7 * rim; sl = (1 - S01 (.11 - px, .11 + px, np.abs (y))) * (1 - S01 (.66 - px, .66 + px, np.abs (x))); c += (hexc ('#141416') - c) * sl[..., None]; h -= 1.5 * sl; ed = np.exp (-((np.abs (y) - .15) / .05) ** 2) * (np.abs (x) < .6); c += (hexc ('#a9abad') - c) * (.35 * ed)[..., None]; dot = 1 - S01 (.05, .10, np.hypot (x, y + .94)); c += (hexc ('#b8bab8') - c) * (.8 * dot)[..., None]
		g.col[s][m] = c[m]; g.sm[s][m] = sm[m]; g.me[s][m] = me[m]; g.H[s][m] = h[m] * min (1.5, k * r / 8)

LOOK = {'plate': ('#a6a8aa', '#17181a', .55, .55), 'black': ('#18191b', '#cfd0cc', .42, 0), 'white': ('#d9d9d3', '#1b1c1e', .40, 0), 'grey': ('#a9a7a1', '#4a4c50', .36, 0), 'yellow': ('#c9a02e', '#17181a', .42, 0), 'red': ('#8f1b15', '#e6e4dc', .42, 0)}
def decals (g, D):
	for key, d in D.items ():
		at = g.J['named'].get ('decal:' + key)
		if not at: continue
		ox, oy, k = at; SS = 4; w, h = round (d['w'] * k), round (d['h'] * k); bgc, fg, sm, me = LOOK[d['look']]; im = Image.new ('L', (w * SS, h * SS), 0); dr = ImageDraw.Draw (im); q = k * SS; y = 0; L = d['lines']; dr.rounded_rectangle ((.0015 * q, .0015 * q, w * SS - .0015 * q, h * SS - .0015 * q), radius=.0015 * q, outline=255, width=max (2, round (.0004 * q)))
		tot = sum (l[1] * 1.45 for l in L); y = (d['h'] - tot) / 2
		for l in L:
			t, z, b = l[0], l[1], l[2]; f = font (z, b, q * 1.38); wd = f.getlength (t); f = font (z * min (1, (w * SS - .008 * q) / max (wd, 1)), b, q * 1.38); an = l[3] if len (l) > 3 else 'm'; x = {'m': w * SS / 2, 'l': .004 * q}[an]; dr.text ((x, (y + z * 1.12) * q), t, font=f, fill=255, anchor=an + 's'); y += z * 1.45
		a = np.asarray (im.resize ((w, h), Image.BOX), np.float32) / 255; x0, y0 = round (ox - w / 2), round (oy - h / 2); s = np.s_[max (0, y0 - 3):y0 + h + 3, max (0, x0 - 3):x0 + w + 3]; m = g.cls[s] == CLS['decal']; A = np.zeros (m.shape, np.float32); A[y0 - s[0].start:y0 - s[0].start + h, x0 - s[1].start:x0 - s[1].start + w] = a[:A.shape[0], :A.shape[1]]
		c = hexc (bgc) + (hexc (fg) - hexc (bgc)) * A[..., None]; g.col[s][m] = (c * (1 + .03 * g.mt[s])[..., None])[m]; g.sm[s][m] = (sm + .05 * g.mt[s])[m]; g.me[s][m] = (me * (1 - A))[m]; g.H[s][m] = (-.25 * A)[m] if d['look'] == 'plate' else 0

def hard (work, J):
	g = Ground (work, 'cabhard', J); o = g.o; a, d = o['ad'][..., 0], o['ad'][..., 1]; k = g.k; mm = 1e-3; pos = o['pos']
	g.base ('mould', '#b4b2ac', .36, 0, .10, .030, .035); g.base ('matt', '#62656a', .24, 0, .16, .05, .03); g.base ('trim', '#5b5e63', .30, 0, .20, .05, .03); g.base ('reveal', '#6d7075', .30, 0, .14, .04, .03)
	g.base ('slate', tint ((.29, .36, .435)), .40, 0, .14, .035, .03); g.base ('strip', '#47494e', .30, 0, .18, .06, .03); g.base ('plate', '#8f9095', .40, 0, .1, .03, .03)
	an = g.base ('anod', '#5c5e63', .56, .35, .02, .05, .04); re = g.base ('retain', '#b4b6b9', .60, .45, .02, .04, .04); g.base ('seal', '#121213', .26, 0, .06, .10, .03); g.base ('rubber', '#242426', .22, 0, .15, .12, .03)
	g.base ('steel', '#b9babd', .66, .50, 0, .04, .06); g.base ('chrome', '#c4c5c7', .78, .60, 0, .02, .04); g.base ('alu', '#c4c5c7', .62, .50, 0, .03, .03); g.base ('frame', '#6a6d72', .42, .25, .04, .04, .03); g.base ('stud', '#a7a9ac', .60, .50, 0, .04)
	g2 = g.base ('grip2', '#47494d', .28, 0, .10, .06, .03); g.base ('track', '#b0b2b5', .58, .45, .02, .04, .04)
	g.base ('black dark', '#1a1a1c', .38, 0, .10, .06, .04); g.base ('grip', '#26272a', .34, 0, .35, .06, .05); g.base ('knob', '#2c2d30', .47, 0, .13, .05, .04)
	for n, c in TONE.items ():
		if n in CLS and n != 'plate': g.base (n, c, .72 if n == 'lens' else .46, .7 if n == 'brass' else 0, .04, .04, .04)
	# extruded and drawn metal: lines along the section
	hair = fbm (N, 1.6, 2, 7, (1, 90)); m = an | re; ln = np.sin (d * k * 1.7) * .5 + hair * .7; g.H[m] += .06 * ln[m]; g.col[m] *= (1 + .05 * hair[m])[:, None]; m = g.m ('steel', 'alu', 'chrome'); g.col[m] *= (1 + .035 * hair[m])[:, None]; g.sm[m] += .03 * hair[m]
	fasteners (g); decals (g, J['decals']); g.free = g.m ('fast', 'decal', 'lens')
	# edges: rubbed paler on moulded parts, to the metal where hands go; a hair of dirt in the joints
	e = nd.gaussian_filter ((o['edge'] > 0).astype (np.float32) * g.used, 1.6); wn = .35 * g.ch + .35 * g.mt; pl = g.m ('mould', 'matt', 'trim', 'reveal', 'slate', 'strip', 'plate', 'frame', 'black'); rub = np.where (pl, S01 (.55, 1.25, e + .35 * wn), 0); g.col += (np.minimum (g.col * 1.14 + .012, 1) - g.col) * (.26 * rub)[..., None]; g.sm += .07 * rub
	m = an; rub = np.where (m, S01 (.6, 1.3, e + .45 * wn), 0); g.mix ('#7d7f83', .5 * rub)
	touch = np.clip (.5 + .6 * g.bg, 0, 1) * np.clip (.45 + .5 * g.mt, 0, 1); m = g.m ('mould', 'slate', 'reveal', 'trim'); g.sm += np.where (m, .055 * touch, 0)          # (polished here and there by sleeves and hands)
	low = S01 (.55, -.05, pos[..., 1]) * np.clip (.5 + .16 * g.ch + .12 * g.mt, 0, 1); sc = np.where (g.m ('slate', 'strip', 'mould') & (np.abs (o['up']) < .6), low, 0); g.mix ('#26272a', .06 * sc); g.sm -= .05 * sc
	# the deck's grip: small raised lozenges, two ways by turns; the tracks' lock holes
	u, v = pos[..., 0] * 1e3 / 17, pos[..., 2] * 1e3 / 17; iu, iv = np.floor (u), np.floor (v); fu, fv = u - iu - .5, v - iv - .5; sw = (iu + iv) % 2 > 0; p, q = np.where (sw, (fu + fv) * .7071, (fu - fv) * .7071), np.where (sw, (fu - fv) * .7071, (fu + fv) * .7071); rise = 1 - S01 (.10, .16, np.hypot (np.maximum (np.abs (p) - .26, 0), q)); inn = g2 & (np.abs (o['ad'][..., 1] - .5) < .02); g.H += np.where (inn, 1.0 * rise, 0); g.col *= np.where (inn, 1 + .16 * rise * np.clip (.7 + .5 * g.mt, 0, 1.4), 1)[..., None]; g.sm += np.where (inn, .10 * rise, 0)
	m = g.m ('track') & (np.abs (o['up']) > .9); z = (pos[..., 2] * 1e3 / 25.4) % 1 - .5; xc = d - .0263; r = np.hypot (z * 25.4, 0); w = np.clip ((d - .004) / .001, 0, 1) if False else 1.0; hole = m & (np.hypot (z * 25.4e-3, d - d[m].max () if m.any () else d) < .0085); g.col[hole] *= .16; g.me[hole] = .1; g.sm[hole] = .3; g.H[hole] -= 1.5
	# floor: dust and scuffs where feet rest
	fl = g.m ('strip', 'rubber', 'grip2') & (o['up'] > .8); g.mix ('#8a867a', np.where (fl, .10 * np.clip (.3 + .6 * g.ch + .4 * g.bg, 0, 1), 0)); g.sm += np.where (fl, .05 * g.bg, 0)
	corner = np.clip (1 - g.ao, 0, 1); g.mix ('#5d5a52', np.where (g.free, 0, .10 * corner * np.clip (.6 + .25 * g.ch, 0, 1)))
	return g.finish ()

def soft (work, J):
	g = Ground (work, 'cabsoft', J); o = g.o; a, d = o['ad'][..., 0], o['ad'][..., 1]; k = g.k
	g.base ('fab', '#a3a4a6', .16, 0, .30, .030, .02); g.base ('fabdark', '#5e6268', .17, 0, .30, .04, .02); g.base ('hide lip', '#8d9095', .33, 0, .10, .030, .03); g.base ('hidedark', '#52555b', .33, 0, .12, .04, .03); g.base ('cover', '#46474b', .13, 0, .30, .05, .015); g.base ('web', '#5f5d50', .22, 0, .05, .04, .02); g.base ('rubber', '#1b1b1c', .25, 0, .1, .1); g.base ('loop', '#26272a', .08, 0, 1.6, .06, .01)
	slub = fbm (N, 3, 2, 121, (1, 14)) + fbm (N, 3, 2, 122, (14, 1)); m = g.m ('fab', 'fabdark'); g.col[m] *= (1 + .013 * slub[m])[:, None]; g.H[m] += .05 * slub[m]
	# webbing: herringbone in the width, bound selvedges
	m = g.m ('web'); wv = np.sin ((a + np.abs ((d * 1e3 % 7.4) - 3.7) * 1e-3) * 2 * math.pi / .0026); sel = S01 (.0052, .0038, d); g.col[m] *= (1 + .11 * wv[m] * (1 - sel[m]) - .18 * sel[m])[:, None]; g.H[m] += .55 * wv[m]; st = m & (np.abs (d - .0062) < .0006) & ((a % .0058) < .0040); g.mix ('#8d8a78', .75 * st.astype (np.float32))
	# the stitched rims of cushions and panels: a double row of thread
	for n, thr, ds in (('fab', '#b4b5b6', (.0165,)), ('fabdark', '#85888d', (.0165, .0215)), ('cover', '#8f9196', (.012, .017)), ('hidedark', '#6d7076', (.0105,))):
		m = g.m (n)
		for q in ds: t = np.where (m, np.clip (1.2 - np.abs (d - q) / .0006, 0, 1) * (1 - S01 (.0044, .0050, a % .0070)), 0); gr = np.where (m, np.exp (-((d - q) / .0016) ** 2), 0); g.H += 1.1 * t - 1.0 * gr; g.mix (thr, .6 * t); g.col *= (1 - .16 * gr * (1 - t))[..., None]
	t, c = seams (g.J['seams'], .0009); t *= g.used; c *= g.used; g.H += 1.0 * t - 1.6 * c; g.col *= (1 - .42 * c)[..., None]; g.mix ('#b3b5b8', .60 * t * g.m ('hide', 'lip')); g.mix ('#7a7d83', .60 * t * g.m ('hidedark', 'fabdark', 'cover'))
	# use: a shine and a slight darkening where one sits, pulls in the hide
	m = g.m ('hide', 'lip', 'hidedark'); u = np.clip (.5 + .6 * g.bg, 0, 1); g.sm += np.where (m, .06 * u, 0); g.col *= np.where (m, 1 - .05 * u, 1)[..., None]; cr = np.abs (fbm (N, 60, 4, 131)); w = np.where (m, np.exp (-(cr / .05) ** 2) * np.clip (g.bg - .2, 0, 1), 0); g.H -= .22 * w
	g.free = np.zeros ((N, N), bool); return g.finish (.46, .95)

def detail (n=1024):
	"""the grain close by, for eight texels to one of the atlases': tooth of mouldings and paint; weave of cloth"""
	out = {}; h = np.abs (fbm (n, 7, 2, 201)) ** .8 + .2 * fbm (n, 3, 2, 202); h -= h.mean (); out['hard'] = (.5 + .014 * h + .008 * fbm (n, 2, 1, 203), pack (*normals (h, .11)))
	y, x = np.mgrid[0:n, 0:n] * (2 * math.pi / n); q = 64; over = (np.sin (q * x / 2) * np.sin (q * y / 2) > 0).astype (np.float32); w = over * np.abs (np.cos (q * x / 2)) + (1 - over) * np.abs (np.cos (q * y / 2)); w = nd.gaussian_filter (w, .8, mode='wrap') + .22 * fbm (n, 5, 3, 204); w -= w.mean (); out['soft'] = (.5 + .075 * w + .012 * fbm (n, 2, 1, 205), pack (*normals (w, .30)))
	return out

def main ():
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 else None; what = sys.argv[3].split (',') if len (sys.argv) > 3 else ['hard', 'soft', 'detail']; J = json.load (open (os.path.join (work, 'cabin.json'))); jobs = []
	def save (name, im, kind): p = os.path.join (work, name + '.png'); im.save (p, compress_level=1); jobs.append ((p, name, kind))
	u8 = lambda a: Image.fromarray ((np.clip (a, 0, 1) * 255 + .5).astype (np.uint8)); small = lambda a, k: a.reshape (a.shape[0] // k, k, a.shape[1] // k, k, *a.shape[2:]).mean ((1, 3))
	for w, fn, kn in (('hard', hard, 1), ('soft', soft, 2)):
		if w not in what: continue
		c, s, m, n = fn (work, J); save ('dgvp_' + w, u8 (c), 'color'); save ('dgvp_%s_norm' % w, u8 (n if kn == 1 else small (n, kn)), 'normal'); save ('dgvp_%s_rghn' % w, u8 (small (s, 2)), 'gray'); save ('dgvp_%s_metal' % w, u8 (small (m, 4)) if w == 'hard' else Image.new ('L', (64, 64), 0), 'gray')
	if 'detail' in what:
		for w, (a, n) in detail ().items (): save ('dgvp_%s_detail' % w, u8 (a), 'gray'); save ('dgvp_%s_detnorm' % w, u8 (n), 'normal')
	if tex:
		ps = [subprocess.Popen ([sys.executable, ENC, p, os.path.join (tex, 'DeltaGliderV' if os.path.isdir (os.path.join (tex, 'DeltaGliderV')) else '', name + '.dds'), kind], stdout=subprocess.DEVNULL) for p, name, kind in jobs]
		if any ([p.wait () for p in ps]): sys.exit ('ddsenc failed')

if __name__ == '__main__': main ()
