# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the DG-V's machinery (outside Blender), after dgv_mech_uv.bake:

    out/assetvenv/bin/python dgv_mech_paint.py <work dir> [<Textures dir>]

dgvb_mech with its _rghn, _metal and _norm maps. Each finish of dgv_kit.FINISH has a rule of its own: enamel on the
gear, anodised and machined metal, chrome, primer, rubber, sleeving. Over it, everywhere and lightly: edges rubbed
bright, dirt where little air gets, grease round the pins. All by each texel's place on the ship."""

import json, math, os, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.spatial import cKDTree
HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, HERE)
from dgv_paint import hash01, vnoise, smoothstep, line_d, font_at
ENC = os.path.normpath (os.path.join (HERE, '..', '..', '..', 'BlenderMsh', 'ddsenc.py'))
SWATCH = 32

def fbm (p, s, seed, n=3):
	a = 0.0; w = 0.0
	for i in range (n): a = a + vnoise (p, s / 2 ** i, seed + i) / 2 ** i; w += 1 / 2 ** i
	return a / w

# finish: colour, smoothness, metalness, and how: enamel | metal | dull
LOOK = {
	'white':  ((203, 204, 198), .56, 0, 'enamel'), 'grey': ((112, 117, 121), .36, 0, 'enamel'), 'dark': ((66, 68, 71), .42, .35, 'metal'), 'panel': ((66, 70, 75), .32, 0, 'enamel'),
	'yellow': ((190, 146, 38), .42, 0, 'enamel'), 'red': ((146, 36, 30), .42, 0, 'enamel'), 'whitemark': ((228, 229, 225), .40, 0, 'enamel'), 'black': ((34, 35, 37), .34, 0, 'dull'),
	'primer': ((108, 117, 88), .27, 0, 'primer'), 'alu': ((176, 179, 182), .46, .62, 'metal'), 'steel': ((160, 161, 163), .56, .68, 'metal'), 'chrome': ((212, 215, 218), .86, .85, 'chrome'),
	'titan': ((150, 142, 133), .48, .7, 'metal'), 'brass': ((184, 152, 98), .52, .7, 'metal'), 'copper': ((168, 114, 86), .50, .7, 'metal'), 'gold': ((192, 152, 84), .72, 1, 'metal'),
	'blue': ((58, 78, 118), .54, .75, 'metal'), 'blued': ((84, 86, 108), .56, .95, 'metal'), 'hot': ((108, 97, 92), .46, .9, 'metal'), 'carbon': ((47, 46, 47), .34, .1, 'dull'),
	'rubber': ((38, 37, 36), .24, 0, 'dull'), 'seal': ((42, 43, 45), .22, 0, 'dull'), 'silicone': ((104, 55, 45), .32, 0, 'dull'), 'orange': ((74, 75, 77), .30, 0, 'sleeve'),
	'cloth': ((200, 198, 190), .15, 0, 'dull'), 'mirror': ((226, 228, 230), .95, 1, 'chrome'), 'pale': ((182, 178, 170), .54, .8, 'hoop'), 'machined': ((158, 161, 165), .62, 1, 'turned'),
	'quilt': ((214, 211, 201), .16, 0, 'own'), 'web': ((150, 157, 132), .36, 0, 'own'), 'sheet': ((116, 125, 95), .28, 0, 'own'), 'honey': ((216, 217, 213), .44, 0, 'own'), 'mli': ((200, 160, 96), .68, .8, 'own'),
	'jacket': ((118, 108, 96), .52, .8, 'own'), 'placard': ((178, 180, 181), .46, .5, 'own'), 'braid': ((128, 130, 133), .46, .5, 'braid'), 'cast': ((200, 201, 195), .46, 0, 'cast'), 'reflect': ((226, 228, 230), .96, 1, 'chrome'),
	'nozzle': ((76, 73, 73), .42, .85, 'nozzle'), 'lining': ((148, 150, 146), .22, 0, 'lining'), 'seat': ((86, 90, 98), .20, 0, 'seat'),
}

def main ():
	work = sys.argv[1]; tex = sys.argv[2] if len (sys.argv) > 2 else None
	Z = np.load (os.path.join (work, 'atlas_mech.npz')); names = [str (n) for n in Z['names']]; F = [str (n) for n in Z['finish']]
	isl = Z['isl']; S = isl.shape[0]; ys, xs = np.nonzero (isl >= 0); I = isl[ys, xs]
	g = lambda k: Z[k][ys, xs]
	p, n, en, ed, ei, fin, obj = g ('pos'), g ('nrm'), g ('en'), g ('ed'), g ('ei'), g ('fin').astype (int) - 1, g ('obj').astype (int)
	ts = 1.0 / Z['scale'][I]; e1, e2 = Z['e1'][I], Z['e2'][I]; comp = Z['comp'][I]
	# how open: spread from the samples over each island (never across to the next: nearest first, then smoothed)
	pick = Z['pick']; a = Z['ao']
	_, (iy, ix) = ndimage.distance_transform_edt (~pick, return_indices=True)
	near = a[iy, ix]; f = (isl >= 0).astype (np.float32)
	ao = (ndimage.gaussian_filter (near * f, 2.5) / np.maximum (ndimage.gaussian_filter (f, 2.5), 1e-3))[ys, xs]
	N = len (p); print ('mech: %d texels, %.2f mm' % (N, 1000 * float (np.median (ts))))
	ON = np.array (names)[obj]
	is_ = lambda *k: np.isin (fin, [F.index (x) for x in k])
	ao = np.where (is_ ('lining'), np.maximum (ao, .82), ao)          # (the bake finds the lining shut in by what stands close to it)
	rgb = np.zeros ((N, 3), np.float32); sm = np.zeros (N, np.float32); mt = np.zeros (N, np.float32); h = np.zeros (N, np.float32)
	gx = xs.astype (np.float32); gy = ys.astype (np.float32)
	part = hash01 (comp, obj, 3); part2 = hash01 (comp, obj, 5)
	big = vnoise (p, .16, 11); mid = fbm (p, .045, 13); fine = vnoise (p, .011, 17)
	# (tooling marks along each island's long side: a machined, drawn or brushed surface)
	brush = vnoise (np.stack ([gx / 60, gy / 1.6, I * 7.0], 1), 1.0, 19); brush2 = vnoise (np.stack ([gx / 14, gy / 1.2, I * 3.0], 1), 1.0, 23)
	dirt = np.clip (1.15 - ao, 0, 1) ** 1.5 * (.55 + .9 * mid) + .45 * np.exp (-ei / .006) * (.4 + mid)
	edge = np.exp (-(ed / .0028) ** 2)
	def put (m, col, k):
		k = np.clip (k[m], 0, 1)[:, None] if np.ndim (k) else k
		rgb[m] = rgb[m] * (1 - k) + np.asarray (col, np.float32) * k
	for i, name in enumerate (F):
		m = fin == i
		if not m.any (): continue
		col, s0, m0, kind = LOOK[name]
		rgb[m] = col; sm[m] = s0; mt[m] = m0
		t = 1 + .07 * (part[m] - .5) + .05 * (big[m] - .5)
		if kind in ('enamel', 'cast'):
			rgb[m] *= t[:, None]; sm[m] += .10 * (mid[m] - .5) + .05 * (part2[m] - .5)
			put (m, np.minimum (np.asarray (col) * 1.13, 238), .75 * edge)          # (thin at the edges, bright where it is handled)
			chip = edge * smoothstep (.66, .78, vnoise (p, .014, 29)) * smoothstep (.5, .7, big)
			put (m, (150, 152, 152), .9 * chip); mt[m] = np.maximum (mt[m], .8 * chip[m])
			put (m, (104, 97, 86), .62 * dirt); sm[m] -= .22 * np.clip (dirt[m], 0, 1)
			h[m] += .00006 * (fine[m] - .5) if kind == 'enamel' else .00030 * (vnoise (p[m], .0075, 61) - .5) + .00018 * (fine[m] - .5)          # (a casting keeps its skin under the paint)
		elif kind == 'braid':          # (steel braid over the hose)
			w = np.sin ((gx[m] + gy[m] * 1.4) * 1.9) * np.sin ((gx[m] - gy[m] * 1.4) * 1.9); rgb[m] *= (t * (.88 + .22 * w))[:, None]; put (m, (44, 40, 36), .75 * dirt); sm[m] += .14 * w; h[m] += .00012 * w
		elif kind == 'primer':
			rgb[m] *= (t + .10 * (mid[m] - .5))[:, None]
			put (m, (134, 141, 112), .55 * edge); put (m, (62, 64, 54), .75 * dirt); h[m] += .00005 * fine[m]
		elif kind in ('metal', 'turned', 'hoop'):
			b = brush if kind != 'turned' else .5 * brush + .5 * brush2
			calm = .45 if name == 'pale' else 1.0          # (the bells' rings: laid in many short pieces, which must not show)
			rgb[m] *= (t * (1 + calm * (-.10 + .13 * b[m] + .07 * brush2[m])))[:, None]
			sm[m] += calm * .16 * (b[m] - .5) + .16 * (mid[m] - .5) + .10 * (part2[m] - .5)
			put (m, np.minimum (np.asarray (col) * 1.28, 236), .7 * edge); sm[m] += .10 * edge[m]
			put (m, (66, 60, 54), .70 * dirt); sm[m] -= .30 * np.clip (dirt[m], 0, 1); mt[m] *= 1 - .45 * np.clip (dirt[m], 0, 1)
			h[m] += .00004 * brush[m]
		elif kind == 'chrome':
			rgb[m] *= (.97 + .04 * brush[m])[:, None]; sm[m] -= .10 * smoothstep (.6, .9, mid[m])
			put (m, (92, 86, 78), .5 * dirt * (ao < .6))
		elif kind == 'dull':
			rgb[m] *= (t + .16 * (mid[m] - .5))[:, None]; put (m, np.asarray (col) * 1.5, .55 * edge); put (m, (30, 28, 26), .4 * dirt); sm[m] += .10 * (mid[m] - .5)
		elif kind == 'nozzle':          # (silicide-coated niobium: dark, with a blue and straw bloom)
			q = fbm (p, .07, 31)
			rgb[m] *= (t * (.86 + .3 * q[m]))[:, None]; put (m, (74, 78, 98), .5 * smoothstep (.5, .75, q)); put (m, (112, 94, 74), .4 * smoothstep (.42, .25, q))
			put (m, (132, 128, 124), .5 * edge); put (m, (26, 24, 23), .7 * dirt); sm[m] += .14 * (q[m] - .5)
	own_surfaces (dict (Z=Z, S=S, F=F, fin=fin, I=I, gx=gx, gy=gy, ts=ts, p=p, n=n, en=en, ed=ed, ao=ao, rgb=rgb, sm=sm, mt=mt, h=h, dirt=dirt, mid=mid, fine=fine, put=put, is_=is_, brush=brush))
	# harness sleeves and the few marks on them: braid, and a slim orange band every 60 cm (the fire loops' own colour)
	m = is_ ('orange')
	if m.any ():
		s = p[:, 0] + p[:, 1] + p[:, 2]
		rgb[m] *= (.85 + .3 * (np.sin ((gx + gy) * 1.6) * np.sin ((gx - gy) * 1.6) > 0) * .5 + .15 * mid)[m][:, None]
		put (m, (182, 92, 34), .95 * (line_d (s, .6) < .022)); put (m, (140, 141, 140), .8 * (np.abs (line_d (s, .6) - .034) < .006)); put (m, (34, 32, 30), .5 * dirt)
	# hoops: a nickel alloy; straw and blue faintly near the throat, and the welds at their clamps
	m = is_ ('pale')
	if m.any ():
		k = smoothstep (-7.55, -7.15, p[:, 2]); put (m, (166, 146, 112), .34 * k * (.4 + mid)); put (m, (118, 120, 140), .30 * smoothstep (-7.25, -7.05, p[:, 2]) * mid)
	m = is_ ('machined')          # (the docking ring: turned, its lines about the ship's axis)
	if m.any ():
		c = p[m].copy (); r = np.hypot (c[:, 0], c[:, 1] - (c[:, 1].min () + c[:, 1].max ()) / 2)
		l = vnoise (np.stack ([r / .0035, c[:, 2] / .0035, r * 0], 1).astype (np.float32), 1.0, 37); rgb[m] *= (.92 + .12 * l)[:, None]; sm[m] += .12 * (l - .5); h[m] += .00006 * l
	# grease: a dark film round the pins, thrown a little way
	pin = is_ ('steel') & (np.char.startswith (ON, 'Gear') | np.char.find (ON, 'Jack') >= 0) | (is_ ('steel') & np.char.startswith (ON, 'Main'))
	tgt = is_ ('white', 'alu', 'titan', 'grey')
	if pin.any ():
		d, _ = cKDTree (p[pin][::5]).query (p[tgt], k=1, distance_upper_bound=.05, workers=-1)
		k = np.zeros (N, np.float32); k[tgt] = np.exp (-np.minimum (d, .05) / .009) * smoothstep (.25, .7, mid[tgt])
		put (tgt, (84, 74, 60), .55 * k); sm[tgt] += .12 * k[tgt]
	# ---- the tyres: ribs, raised marks, the tread dusty from the runway
	for oi, name in enumerate (names):
		if not name.endswith ('_tyre'): continue
		t = np.nonzero ((obj == oi))[0]
		for c in np.unique (comp[t]):
			q = t[comp[t] == c]; P = p[q]; lo, hi = P.min (0), P.max (0); C = (lo + hi) / 2; R = (hi[1] - lo[1]) / 2; W = hi[0] - lo[0]
			dx, dy, dz = (P - C).T; r = np.hypot (dy, dz); side = np.sign (dx); f = r / R; a = np.arctan2 (dz * side, dy)
			wall = (np.abs (dx) > W * .33) & (f < .955)
			col = np.array ((35, 35, 36), np.float32) * (1 + .22 * (mid[q] - .5) + .10 * (fine[q] - .5))[:, None]
			for rr in (.70, .735, .90, .925): h[q] += .0011 * np.exp (-((f - rr) * R / .003) ** 2) * wall
			H = .034; rm = .815 * R; L = 2 * math.pi * rm; bw = 2048
			im = Image.new ('L', (bw, max (8, round (bw * H / L))), 0); dr = ImageDraw.Draw (im); ft = font_at (im.height * 1.05)
			for x, s in ((.02, '34x10.75-16'), (.27, '28 PR'), (.42, 'NITROGEN ONLY'), (.72, 'TUBELESS'), (.90, '245')): dr.text ((x * bw, -im.height * .12), s, fill=255, font=ft)
			T = np.asarray (im, np.float32) / 255; u = (a / (2 * math.pi) + .5) * (bw - 1); v = (.5 - (r - rm) / H) * (im.height - 1)
			k = np.where (wall & (v > 0) & (v < im.height - 1), ndimage.map_coordinates (ndimage.gaussian_filter (T, .5 * float (np.median (ts[q])) * bw / L), [np.clip (v, 0, im.height - 1), u], order=1), 0)
			h[q] += .0012 * k; col = col * (1 + .55 * k[:, None])
			tread = smoothstep (.955, .985, f); dust = np.clip (tread * (.22 + .45 * vnoise (p[q], .05, 41)) + .20 * smoothstep (.93, .99, f) + .04 * mid[q], 0, 1)
			col = col * (1 - .32 * dust[:, None]) + np.array ((92, 89, 84)) * .32 * dust[:, None]
			scuff = vnoise (np.stack ([dx / .02, a * 1.2, a * 0], 1).astype (np.float32), 1.0, 43); col *= (1 + .16 * tread * (scuff - .5))[:, None]
			gv = np.zeros (len (q), np.float32)
			for c_, w_ in ((.145, .030), (.450, .032)): gv = np.maximum (gv, np.clip ((w_ + .012 - np.abs (np.abs (dx) / (W / 2) - c_)) / .020, 0, 1))
			gv *= f > .975; h[q] -= .0040 * gv; col *= (1 - .62 * gv)[:, None]
			rgb[q] = col; sm[q] = .25 + .12 * k - .10 * dust; mt[q] = 0
	# ---- the cabin: panelled lining, cloth seats
	m = is_ ('lining')
	if m.any ():
		d = np.minimum (line_d (p[:, 2], .46), line_d (p[:, 1], .38, .1)); s = np.exp (-(d / .004) ** 2)
		big = np.bincount (comp[m]).argmax (); wall = comp == big; s = s * wall          # (panelled: the lining proper; the window reveals are plain)
		rgb[m] *= (.94 + .08 * hash01 (np.floor (p[:, 2] / .46), np.floor ((p[:, 1] - .1) / .38), 47)[m])[:, None]; put (m, (62, 64, 66), .8 * s); h[m] -= .002 * s[m]; put (m, (92, 90, 84), .45 * dirt)
		sc = np.exp (-((np.hypot (line_d (p[:, 2], .115), d - .02)) / .0045) ** 2) * wall; put (m, (96, 98, 100), .8 * sc)
	m = is_ ('seat')
	if m.any ():
		w = np.sin (gx * math.pi / 1.5) * np.sin (gy * math.pi / 1.5); rgb[m] *= (.95 + .10 * w + .14 * (mid - .5))[m][:, None]
		s = np.exp (-(np.minimum (line_d (p[:, 1], .16, .05), line_d (p[:, 2], .16)) / .004) ** 2); put (m, (52, 55, 62), .6 * s); h[m] -= .0025 * s[m]
	# ---- light and shade that the renderer's own occlusion is too coarse for
	rgb *= (.62 + .38 * np.clip (ao * 1.15, 0, 1))[:, None]
	sm = np.clip (sm, .05, .97); mt = np.clip (mt, 0, 1)
	# ---- normals: rounded edges, and the relief
	re = np.clip (1.25 * ts, .0016, .0045); w = .5 * np.clip (1 - ed / re, 0, 1)
	M = n + en * w[:, None]; M /= np.linalg.norm (M, axis=1, keepdims=True)
	hm = np.zeros ((S, S), np.float32); hm[ys, xs] = h
	def grad (ax):
		A = np.roll (hm, -1, ax); C = np.roll (hm, 1, ax); ia = np.roll (isl, -1, ax) == isl; ic = np.roll (isl, 1, ax) == isl
		return np.where (ia & ic, (A - C) / 2, np.where (ia, A - hm, np.where (ic, hm - C, 0)))[ys, xs] / ts
	hu, hv = grad (1), grad (0)
	T = e1 - n * (e1 * n).sum (1)[:, None]; B = e2 - n * (e2 * n).sum (1)[:, None]          # (the texture's axes on the surface; the client's are these made unit)
	M = M - T * hu[:, None] - B * hv[:, None]
	T /= np.maximum (np.linalg.norm (T, axis=1), 1e-4)[:, None]; B /= np.maximum (np.linalg.norm (B, axis=1), 1e-4)[:, None]
	mz = np.maximum ((M * n).sum (1), .05); mt_ = (M * T).sum (1) / mz; mb = (M * B).sum (1) / mz; c = np.clip ((T * B).sum (1), -.95, .95)
	x = (mt_ - c * mb) / (1 - c * c); y = (mb - c * mt_) / (1 - c * c); l = np.sqrt (x * x + y * y + 1)
	nx, ny = np.clip (x / l, -.92, .92), np.clip (y / l, -.92, .92)
	# ---- the images: the islands run on into the gaps; the last rows are the small parts' patches
	_, (iy, ix) = ndimage.distance_transform_edt (isl < 0, return_indices=True)
	def image (v, div=1):
		v = np.atleast_2d (v.T).T; o = np.zeros ((S, S, v.shape[1]), np.float32); o[ys, xs] = v; o = o[iy, ix]; return o
	R = image (rgb); G = image (np.stack ([sm, mt], 1) * 255); NN = image (np.stack ([nx, ny], 1) * 127.5 + 127.5)
	per = S // SWATCH; rows = 1 + 2 * len (F) // per + 1; R[S - rows * SWATCH:] = 90; NN[S - rows * SWATCH:] = 127.5
	yy, xx = np.mgrid[0:SWATCH, 0:SWATCH]
	for i, name in enumerate (F):
		col, s0, m0, kind = LOOK[name]
		for top in (0, 1):
			k = 2 * i + top; y, x = S - (k // per + 1) * SWATCH, k % per * SWATCH
			R[y:y + SWATCH, x:x + SWATCH] = np.asarray (col) * (1.05 if top else .66); G[y:y + SWATCH, x:x + SWATCH] = (255 * s0 * (1 if top else .8), 255 * m0)
	u8 = lambda a: np.clip (a + .5, 0, 255).astype (np.uint8)
	out = [('', Image.fromarray (u8 (R)), 1, 'color'), ('_rghn', Image.fromarray (u8 (G[..., 0])), 2, 'gray'), ('_metal', Image.fromarray (u8 (G[..., 1])), 4, 'gray'),
	       ('_norm', Image.fromarray (u8 (np.dstack ([NN, np.full ((S, S), 255, np.float32)]))), NORM_DIV, 'normal')]
	for sfx, im, div, kind in out:
		if div > 1: im = im.resize ((S // div, S // div), Image.BOX)
		f = os.path.join (work, 'dgvb_mech%s.png' % sfx); im.save (f)
		if tex: subprocess.check_call ([sys.executable, ENC, f, os.path.join (tex, 'DeltaGliderV', 'dgvb_mech%s.dds' % sfx), kind])

NORM_DIV = 1

def own_surfaces (q):
	"""the finishes that are drawn: each panel in its own frame (u along its long side, v across, from its corner, in metres)"""
	I, ts, p, n, en, ed, rgb, sm, mt, h, dirt, mid, fine, put, is_, brush = (q[k] for k in ('I', 'ts', 'p', 'n', 'en', 'ed', 'rgb', 'sm', 'mt', 'h', 'dirt', 'mid', 'fine', 'put', 'is_', 'brush'))
	gx, gy = q['gx'], q['gy']; K = int (I.max ()) + 1; ix = np.arange (K)
	x0, x1, y0, y1 = (f (g, I, ix).astype (np.float32) for g in (gx, gy) for f in (ndimage.minimum, ndimage.maximum))
	def local (m):
		i = I[m]; t = ts[m]
		return (gx[m] - x0[i]) * t, (gy[m] - y0[i]) * t, (x1[i] - x0[i]) * t, (y1[i] - y0[i]) * t, i
	def share (d, w, t): return np.clip ((w + .5 * t - d) / t, 0, 1)          # (how much of a texel a mark reaching w from its middle covers)
	def cells (x, L, pitch):          # (a whole number of equal cells over a length: the cell's phase 0..1, its size)
		k = np.maximum (np.round (L / pitch), 1); return x / L * k, L / k
	def mix (m, col, k): rgb[m] = rgb[m] * (1 - k[:, None]) + np.asarray (col, np.float32) * k[:, None]
	def row (m, d, along, at, pitch, r, t, H=.0009, metal=None, col=None):          # (a row of fasteners `at` from an edge)
		s = np.abs ((along / pitch) % 1 - .5) * pitch; e = np.hypot (d - at, s); k = share (e, r, t)
		h[m] += H * np.sqrt (np.clip (1 - (e / (1.25 * r)) ** 2, 0, 1)); rgb[m] *= (1 - .30 * np.clip (1 - np.abs (e - r * 1.15) / (.6 * r), 0, 1))[:, None]
		if col is not None: mix (m, col, k * .9)
		if metal is not None: mt[m] = np.maximum (mt[m], k * metal)
		return k
	# ---- beta cloth: quilted, hemmed, laced down through grommets
	m = is_ ('quilt')
	if m.any ():
		u, v, W, H, i = local (m); t = ts[m]; d = np.minimum (np.minimum (u, W - u), np.minimum (v, H - v)); big = np.minimum (W, H) > .07
		a, ca = cells (u, W, .150); b, cb = cells (v, H, .115); fa, fb = np.abs ((a + .5) % 1 - .5) * ca, np.abs ((b + .5) % 1 - .5) * cb; e = np.minimum (fa, fb)          # (distance to the nearest quilting seam)
		pil = (np.abs (np.sin (math.pi * a)) * np.abs (np.sin (math.pi * b))) ** .55 * (.75 + .5 * hash01 (np.floor (a + .001).astype (int) + 57 * np.floor (b + .001).astype (int), i, i * 0 + 8)); w = fbm (p[m], .075, 71) - .5; w2 = vnoise (p[m], .018, 73) - .5; fold = (1 - np.abs (2 * vnoise (p[m] + .05 * w[:, None], .085, 79) - 1)) ** 7
		inn = smoothstep (.020, .034, d) * big
		tone = hash01 (i, i * 0 + 7, i * 0 + 1)
		rgb[m] *= (.965 + .05 * tone + .05 * (mid[m] - .5) + .05 * w)[:, None]
		h[m] += inn * (.0082 * pil + .0090 * w * smoothstep (.004, .03, e) + .0022 * fold * smoothstep (.006, .025, e) + .0010 * w2) + (1 - inn) * .0012 * (vnoise (p[m], .03, 75) - .5)
		# (puckers run out from each seam)
		al = np.where (fa < fb, v, u); h[m] += inn * .0010 * np.sin (al * 2 * math.pi / .017 + 5 * w) * np.exp (-e / .010)
		st = share (e, .0010, t) * inn * (((al / .0085) % 1) < .62); hem = np.where (big, np.abs (d - .021), .2); hs = share (hem, .0012, t) * (((np.where (np.minimum (u, W - u) < np.minimum (v, H - v), v, u) / .0085) % 1) < .62)
		mix (m, (150, 146, 134), .55 * np.maximum (st, hs)); mix (m, (176, 171, 157), .26 * inn * np.exp (-(e / .0065) ** 2)); h[m] -= .0016 * np.exp (-(hem / .0022) ** 2)
		# grommets in the hem: at the corners and every 25 cm between
		def grom (x, L): k = np.maximum (np.round ((L - .022) / .25), 1); c = (L - .022) / k; return np.abs (((x - .011) / c + .5) % 1 - .5) * c
		side = np.minimum (u, W - u) < np.minimum (v, H - v); g = np.where (side, np.hypot (np.minimum (u, W - u) - .011, grom (v, H)), np.hypot (np.minimum (v, H - v) - .011, grom (u, W))); g = np.where (big, g, .2)
		k = share (g, .0075, t); hole = share (g, .0028, t); mix (m, (150, 140, 112), k); mt[m] = np.maximum (mt[m], .8 * k); sm[m] = sm[m] * (1 - k) + .55 * k; mix (m, (26, 25, 24), hole); h[m] += .0012 * np.clip (1 - np.abs (g - .0055) / .0025, 0, 1)
		# handled and a little soiled
		so = smoothstep (.52, .80, vnoise (p[m], .22, 77)) * (.5 + mid[m]); mix (m, (170, 162, 142), .26 * so); mix (m, (112, 105, 92), np.clip (.62 * dirt[m], 0, .7)); sm[m] += .05 * w2
	# ---- the foil blanket: thin film, creased, with its taped seams
	m = is_ ('mli')
	if m.any ():
		u, v, W, H, i = local (m); t = ts[m]; P = p[m]; d = np.minimum (np.minimum (u, W - u), np.minimum (v, H - v)); big = np.minimum (W, H) > .06
		def crease (s, sd): return 1 - np.abs (2 * vnoise (P + .5 * s * (vnoise (P, s * 1.7, sd + 5)[:, None] - .5), s, sd) - 1)
		c1, c2, c3 = crease (.13, 81) ** 5, crease (.052, 83) ** 6, crease (.024, 85) ** 6; c = c1 + .55 * c2 + .22 * c3
		a, ca = cells (u, W, .50); b, cb = cells (v, H, .50); e = np.minimum (np.abs ((a + .5) % 1 - .5) * ca, np.abs ((b + .5) % 1 - .5) * cb); e = np.where (big, np.minimum (e, d), .2); tape = share (e, .013, t)
		fa_ = lambda s, sd: np.abs (((P @ np.array (AX_[sd % 5], np.float32)) / s + 1.7 * vnoise (P, s * 2.3, sd)) % 1 - .5)          # (folds: straight runs that break off where the next begins)
		h[m] += (.0062 * np.maximum (fa_ (.21, 82), fa_ (.17, 86)) + .0022 * np.maximum (fa_ (.085, 88), fa_ (.070, 84)) + .0005 * fa_ (.030, 80) + .0010 * c1 + .0004 * c2) * (1 - .8 * tape) + .0006 * tape
		rgb[m] *= (.93 + .10 * vnoise (P, .3, 89) + .09 * np.clip (c, 0, 1))[:, None]; mix (m, (176, 146, 92), .8 * tape); mix (m, (84, 62, 34), .55 * share (np.abs (e - .0135), .0008, t)); sm[m] += -.20 * tape + .10 * (fine[m] - .5)
		b2 = np.hypot (((u / .25) % 1 - .5) * .25, ((v / .25) % 1 - .5) * .25); bt = share (b2, .007, t) * (1 - tape) * big; mix (m, (152, 126, 80), bt); h[m] -= .0035 * np.exp (-(b2 / .016) ** 2) * (1 - tape)
		mix (m, (74, 58, 38), np.clip (.6 * dirt[m], 0, .6))
	# ---- a machined frame: end-milled faces, fasteners along its edges
	m = is_ ('web')
	if m.any ():
		u, v, W, H, i = local (m); t = ts[m]; d = np.minimum (np.minimum (u, W - u), np.minimum (v, H - v)); side = np.minimum (u, W - u) < np.minimum (v, H - v); al = np.where (side, v, u)
		rgb[m] *= (.97 + .06 * hash01 (i, i * 0 + 3, i * 0 + 9) + .08 * (mid[m] - .5) + .04 * (brush[m] - .5))[:, None]; h[m] += .00006 * brush[m]
		deep_ = (H > .17) & (H < .30) & (W > 1.0)
		if deep_.any ():
			c, cc = cells (u, W, .29); s_ = (c % 1 - .5) * cc; r_ = np.hypot (s_, v - H / 2); R_ = .235 * H; rb = np.abs (np.abs (s_) - cc / 2)
			hole = share (r_, R_, t) * deep_; lip = np.clip (1 - np.abs (r_ - R_ - .006) / .006, 0, 1) * deep_ * (r_ > R_); h[m] += .0050 * np.sqrt (np.clip (lip, 0, 1)) * (1 - hole) - .004 * hole
			mix (m, (24, 25, 22), .93 * hole); mix (m, (74, 77, 64), .45 * np.exp (-np.clip (r_ - R_ - .012, 0, 1) / .010) * (r_ > R_ + .010) * deep_); mix (m, (190, 196, 174), .5 * lip * (1 - hole)); sm[m] -= .25 * hole
			k = share (rb, .004, t) * deep_; h[m] += .0045 * k; mix (m, (84, 87, 72), .40 * np.exp (-(np.clip (rb - .004, 0, 1) / .006)) * (1 - k) * deep_)
		wide = np.minimum (W, H) > .034; k = row (m, np.where (wide, d, .2), al, .011, .046, .0042, t, col=(150, 152, 150), metal=.7)
		mix (m, (186, 192, 170), .55 * np.exp (-(ed[m] / .0026) ** 2)); mix (m, (66, 66, 54), np.clip (.75 * dirt[m], 0, .8)); sm[m] += .10 * (mid[m] - .5) + .12 * k
	# ---- a well's sheet: beads pressed into it between rows of rivets
	m = is_ ('sheet')
	if m.any ():
		u, v, W, H, i = local (m); t = ts[m]; d = np.minimum (np.minimum (u, W - u), np.minimum (v, H - v)); side = np.minimum (u, W - u) < np.minimum (v, H - v); al = np.where (side, v, u)
		rgb[m] *= (.95 + .10 * hash01 (i, i * 0 + 5, i * 0 + 2) + .12 * (mid[m] - .5))[:, None]
		room = (np.minimum (W, H) > .13); b, cb = cells (v - .035, np.maximum (H - .07, .02), .075); f = np.abs (b % 1 - .5) * cb; end = np.maximum (0, np.maximum (.050 - u, u - (W - .050))); r = np.hypot (f, end)
		ins = room & (v > .035) & (v < H - .035); bd = np.where (ins, np.clip (1 - (r / .0135) ** 2, 0, 1), 0); h[m] += .0040 * np.sqrt (bd); mix (m, (150, 158, 126), .22 * bd); mix (m, (72, 74, 60), .30 * np.where (ins, np.exp (-((r - .0155) / .004) ** 2), 0))
		row (m, np.where (np.minimum (W, H) > .05, d, .2), al, .013, .030, .0045, t, H=.0010, col=(128, 136, 108))
		mix (m, (62, 63, 52), np.clip (.80 * dirt[m], 0, .85)); so = smoothstep (.60, .85, vnoise (p[m], .16, 91)); mix (m, (84, 80, 64), .25 * so); sm[m] += .10 * so + .08 * (mid[m] - .5)
	# ---- a radiator's face: white coat on a honeycomb panel, its flow tubes under it, screwed down along the edges
	m = is_ ('honey')
	if m.any ():
		u, v, W, H, i = local (m); t = ts[m]; d = np.minimum (np.minimum (u, W - u), np.minimum (v, H - v)); side = np.minimum (u, W - u) < np.minimum (v, H - v); al = np.where (side, v, u); big = np.minimum (W, H) > .09
		rgb[m] *= (.985 + .03 * hash01 (i, i * 0 + 5, i * 0 + 6) + .035 * (mid[m] - .5))[:, None]
		# (the cells' walls just show through the skin)
		s = .0125; a = u / (s * 1.7320508); b = v / (3 * s)
		def hexd (a, b): x = (a % 1 - .5) * s * 1.7320508; y = (b % 1 - .5) * 3 * s; return np.maximum (np.abs (x), np.abs (x) * .5 + np.abs (y) * .8660254)
		hx = np.minimum (hexd (a, b), hexd (a + .5, b + .5)) / (s * .8660254); cell = np.clip ((np.minimum (hx, 1) - .72) / .28, 0, 1) * big
		h[m] += .00030 * cell; rgb[m] *= (1 - .085 * cell)[:, None]
		b, cb = cells (v - .03, np.maximum (H - .06, .02), .105); f = np.abs (b % 1 - .5) * cb; ins = big & (v > .03) & (v < H - .03); run = ins & (u > .035) & (u < W - .035); tb = np.where (run, np.clip (1 - (f / .0065) ** 2, 0, 1), 0)
		end = big & (np.abs (np.minimum (u, W - u) - .035) < .0065) & (v > .03 + cb / 2) & (v < H - .03 - cb / 2)
		h[m] += .0021 * np.sqrt (tb); rgb[m] *= (1 - .30 * np.where (run, np.exp (-((f - .0088) / .0036) ** 2), 0))[:, None]; mix (m, (196, 199, 200), .45 * tb); rgb[m] *= (1 - .22 * np.exp (-(np.clip (d, 0, 1) / .006) ** 2))[:, None]
		k = row (m, np.where (big, d, .2), al, .010, .083, .0042, t, H=.0006, col=(140, 142, 144), metal=.8); sm[m] += .12 * k + .10 * (mid[m] - .5)
		so = smoothstep (.58, .85, vnoise (p[m] * np.array ((1, 1, .35), np.float32), .12, 93)); mix (m, (190, 184, 170), .22 * so); mix (m, (110, 106, 98), np.clip (.55 * dirt[m], 0, .6))
	# ---- the bell's tube wall: 180 tubes at the throat, each parting in two on the way down; the heat's tint
	m = is_ ('jacket')
	if m.any ():
		E = ENG_; P = p[m]; x = np.abs (P[:, 0]) - E['x']; y = P[:, 1] - E['y']; an = np.arctan2 (y, x); r = np.hypot (x, y); tt = np.clip ((P[:, 2] - E['throat']) / (E['exit'] - E['throat']), 0, 1); t = ts[m]
		ring = lambda k, lt, seed, s=.05: vnoise (np.stack ([np.cos (an) * k, np.sin (an) * k, tt * lt], 1).astype (np.float32), s, seed)
		stain = .6 * ring (.3, .25, 43) + .4 * ring (.9, .8, 44); keys = [(0.0, (92, 92, 108)), (0.10, (104, 88, 96)), (0.22, (138, 108, 80)), (0.40, (140, 121, 94)), (0.66, (124, 118, 109)), (1.0, (116, 115, 114))]
		q_ = np.clip (tt + .10 * (stain - .5), 0, 1); col = np.stack ([np.interp (q_, [a for a, _ in keys], [c[k] for _, c in keys]) for k in range (3)], 1)
		two = tt > .46; nt = np.where (two, 360, 180); ph = an / (2 * math.pi) * nt; f = np.abs ((ph + .5) % 1 - .5) * 2; hw = math.pi * r / nt; one = hash01 (np.floor (ph + .5).astype (int), nt, nt * 0 + 3)          # (f: 0 on a tube's crown, 1 between two)
		tube = np.sqrt (np.clip (1 - (f * .985) ** 2, 0, 1)); h[m] += .62 * hw * tube
		rgb[m] = col * (.80 + .16 * stain + .20 * tube + .08 * (one - .5))[:, None]; mix (m, (38, 34, 32), .55 * smoothstep (.80, 1.0, f)); mt[m] = .8; sm[m] = .54 + .12 * (stain - .5) + .10 * (one - .5) - .16 * smoothstep (.7, 1, f)
		# (the row of joints where the tubes part, and the braze along each hoop's edges)
		j = np.exp (-((tt - .46) / .006) ** 2); h[m] += .0012 * j; mix (m, (150, 138, 118), .45 * j)
		for a in (.336, .58, .82, .945, .13):
			b_ = np.exp (-((np.abs (tt - a) - .0175) / .0040) ** 2); h[m] += .0011 * b_ * (.7 + .6 * vnoise (P, .006, 95)); mix (m, (160, 150, 134), .40 * b_); mix (m, (52, 46, 42), .35 * np.exp (-((np.abs (tt - a) - .027) / .008) ** 2) * stain)
		mix (m, (40, 36, 34), np.clip (.5 * dirt[m], 0, .6))
	# ---- the placards
	m = np.nonzero (is_ ('placard'))[0]
	LB = json.loads (str (q['Z']['labels'])) if 'labels' in q['Z'] else []
	INK = {'black': (28, 29, 31), 'white': (232, 233, 230), 'red': (166, 34, 28), 'yellow': (214, 168, 36), 'alu': (176, 179, 181), 'blue': (34, 62, 116), 'green': (46, 92, 58), 'steel': (150, 152, 154)}
	if len (m) and LB:
		C = np.array ([l['p'] for l in LB], np.float64); order = m[np.argsort (I[m], kind='stable')]; cut = np.nonzero (np.diff (I[order]))[0] + 1
		for ix_ in np.split (order, cut):
			P = p[ix_]; c = (P.min (0) + P.max (0)) / 2; best = min (((np.linalg.norm (C[k] * (s, 1, 1) - c), k, s) for k in range (len (LB)) for s in (1, -1)))
			if best[0] > .02: continue
			l = LB[best[1]]; s = np.array ((best[2], 1, 1)); nn = np.array (l['n']) * s; up = np.array (l['up']) * s; rt = np.cross (nn, up); w, hh = l['w'], l['h']; c = C[best[1]] * s
			ppm = 6000.0; im = Image.new ('L', (max (8, int (w * ppm)), max (8, int (hh * ppm))), 0); dr = ImageDraw.Draw (im); L_ = l['text']; bh = im.height / (len (L_) + .5)
			for k, tx in enumerate (L_):
				px = bh * .86; ft = font_at (max (6, int (px))); tw = dr.textlength (tx, font=ft)
				if tw > im.width * .88: ft = font_at (max (6, int (px * im.width * .88 / tw))); tw = dr.textlength (tx, font=ft)
				dr.text ((im.width / 2, bh * (.25 + k + .5)), tx, fill=255, font=ft, anchor='mm')
			if l.get ('frame'): e = int (.035 * im.height) + 2; dr.rectangle ((e, e, im.width - 1 - e, im.height - 1 - e), outline=255, width=max (2, e // 2))
			T = ndimage.gaussian_filter (np.asarray (im, np.float32) / 255, .42 * float (np.median (ts[ix_])) * ppm); a = (P - c) @ rt; b = (P - c) @ up
			k = ndimage.map_coordinates (T, [(.5 - b / hh) * (im.height - 1), (a / w + .5) * (im.width - 1)], order=1, mode='nearest'); k = np.clip (k * 1.25 - .06, 0, 1)
			rgb[ix_] = np.asarray (INK[l['bg']], np.float32) * (.95 + .08 * (mid[ix_] - .5))[:, None]; metal = l['bg'] in ('alu', 'steel'); mt[ix_] = .6 * metal * (1 - k); sm[ix_] = .46
			rgb[ix_] = rgb[ix_] * (1 - k[:, None]) + np.asarray (INK[l['fg']], np.float32) * k[:, None]; dd = np.minimum (w / 2 - np.abs (a), hh / 2 - np.abs (b)); e = np.exp (-(np.clip (dd, 0, 1) / .0012) ** 2); rgb[ix_] *= (1 - .25 * e)[:, None]

AX_ = ((.62, .35, .70), (-.55, .30, .78), (.20, .10, .97), (.90, .30, -.30), (.40, -.35, .85))
ENG_ = dict (x=1.9, y=-.05, throat=-7.2, exit=-8.45)          # (dgv_build.ENG)

if __name__ == '__main__': main ()
