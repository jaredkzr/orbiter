# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Paints the DG-V's machinery (outside Blender), after dgv_mech_uv.bake:

    out/assetvenv/bin/python dgv_mech_paint.py <work dir> [<Textures dir>]

dgvb_mech with its _rghn, _metal and _norm maps. Each finish of dgv_kit.FINISH has a rule of its own: enamel on the
gear, anodised and machined metal, chrome, primer, rubber, sleeving. Over it, everywhere and lightly: edges rubbed
bright, dirt where little air gets, grease round the pins. All by each texel's place on the ship."""

import math, os, subprocess, sys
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
	'white':  ((203, 204, 198), .56, 0, 'enamel'), 'grey': ((112, 117, 121), .36, 0, 'enamel'), 'dark': ((56, 58, 61), .44, .55, 'metal'), 'panel': ((66, 70, 75), .32, 0, 'enamel'),
	'yellow': ((190, 146, 38), .42, 0, 'enamel'), 'red': ((146, 36, 30), .42, 0, 'enamel'), 'whitemark': ((228, 229, 225), .40, 0, 'enamel'), 'black': ((34, 35, 37), .34, 0, 'dull'),
	'primer': ((108, 117, 88), .27, 0, 'primer'), 'alu': ((164, 167, 170), .50, 1, 'metal'), 'steel': ((146, 147, 149), .60, 1, 'metal'), 'chrome': ((206, 209, 213), .92, 1, 'chrome'),
	'titan': ((138, 130, 122), .50, 1, 'metal'), 'brass': ((172, 142, 92), .55, 1, 'metal'), 'copper': ((158, 108, 82), .52, 1, 'metal'), 'gold': ((192, 152, 84), .72, 1, 'metal'),
	'blue': ((58, 78, 118), .54, .75, 'metal'), 'blued': ((84, 86, 108), .56, .95, 'metal'), 'hot': ((108, 97, 92), .46, .9, 'metal'), 'carbon': ((47, 46, 47), .34, .1, 'dull'),
	'rubber': ((38, 37, 36), .24, 0, 'dull'), 'seal': ((42, 43, 45), .22, 0, 'dull'), 'silicone': ((104, 55, 45), .32, 0, 'dull'), 'orange': ((74, 75, 77), .30, 0, 'sleeve'),
	'cloth': ((200, 198, 190), .15, 0, 'dull'), 'mirror': ((226, 228, 230), .95, 1, 'chrome'), 'pale': ((178, 174, 166), .56, 1, 'hoop'), 'machined': ((158, 161, 165), .62, 1, 'turned'),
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
		if kind == 'enamel':
			rgb[m] *= t[:, None]; sm[m] += .10 * (mid[m] - .5) + .05 * (part2[m] - .5)
			put (m, np.minimum (np.asarray (col) * 1.13, 238), .75 * edge)          # (thin at the edges, bright where it is handled)
			chip = edge * smoothstep (.66, .78, vnoise (p, .014, 29)) * smoothstep (.5, .7, big)
			put (m, (150, 152, 152), .9 * chip); mt[m] = np.maximum (mt[m], .8 * chip[m])
			put (m, (104, 97, 86), .62 * dirt); sm[m] -= .22 * np.clip (dirt[m], 0, 1)
			h[m] += .00006 * (fine[m] - .5)
		elif kind == 'primer':
			rgb[m] *= (t + .10 * (mid[m] - .5))[:, None]
			put (m, (134, 141, 112), .55 * edge); put (m, (62, 64, 54), .75 * dirt); h[m] += .00005 * fine[m]
		elif kind in ('metal', 'turned', 'hoop'):
			b = brush if kind != 'turned' else .5 * brush + .5 * brush2
			rgb[m] *= (t * (.90 + .13 * b[m] + .07 * brush2[m]))[:, None]
			sm[m] += .16 * (b[m] - .5) + .16 * (mid[m] - .5) + .10 * (part2[m] - .5)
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
			deep = np.clip ((.9915 - f) / .008, 0, 1) * (np.abs (dx) < W * .29) * (f > .955); col *= (1 - .45 * deep)[:, None]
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

if __name__ == '__main__': main ()
