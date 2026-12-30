# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""What the living module, the payloads and the small things are built with: their materials, solids that know which way their grain runs,
and pieces that come again: fasteners, panels, latches, locker fronts, rails, webbing, seams on cushions, labels, wear.

Two kinds of pieces: solids with tiling materials (MATS), and flat ones laid on them (`piece`, `print_`): cut from the sheets dgvl_parts and
dgvl_labels, with normals of their own, so a fastener or a seam costs two triangles. Used through dgv_payloads.py."""

import math, zlib
import numpy as np
import dgv_seat as S
from dgv_panel_kit import Grp, CLS, ROOT
from dgv_seat import A3, unit, Fr, loop, smooth
from dgv_payload_paint import DECAL, SCREEN, DW, DH
from dgv_payload_mats import PART, PW, PH
from dgv_payload_labels import LABELS, LSW, LSH
S.unplace = lambda q: tuple (float (v) for v in q)          # (dgv_seat draws on the panel's page: here straight into the ship)

# a texture's mean colour (linear): a material is given by the colour one is to see
MEAN = {'paint': (.603, .603, .583), 'panel': (.624, .618, .585), 'anod': (.487, .498, .516), 'alu': (.452, .450, .435), 'fabric': (.445, .455, .465), 'nylon': (.558, .564, .570), 'web': (.472, .477, .488), 'loop': (.423, .428, .442), 'poly': (.535, .541, .547), 'pouch': (.520, .532, .550), 'film': (.520, .532, .550), 'case': (.499, .499, .483), 'grip': (.230, .238, .252), 'chrome': (.799, .799, .799)}
SIZE = {'paint': .32, 'panel': .32, 'anod': .25, 'alu': .40, 'fabric': .128, 'nylon': .128, 'web': .064, 'loop': .05, 'poly': .20, 'pouch': .25, 'film': .25, 'case': .25, 'grip': .16, 'chrome': .10}
def lin (h): return tuple ((lambda c: c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4) (int (h[i:i + 2], 16) / 255) for i in (1, 3, 5))
def T (tex, colour, k=1.0, spec=.12, power=15): return tuple (round (a / b, 4) for a, b in zip (lin (colour), MEAN[tex])), spec, power, 0, 'dgvl_' + tex, SIZE[tex] * k
# name: diffuse, specular, power, emission, texture, one repeat of it [m]
MATS = {
	'blanket': ((1, 1, 1), .10, 10, 0, 'dgvl_blanket', .50), 'foil': ((1, 1, 1), .8, 40, 0, 'dgvl_foil', .60), 'solar': ((1, 1, 1), .6, 60, 0, 'dgvl_solar', .48), 'alu': T ('alu', '#b4b5b6', 1, .5, 30), 'anod': T ('anod', '#a4a7ab', 1, .4, 30), 'anodark': T ('anod', '#4a4e54', 1, .4, 30), 'milled': T ('alu', '#c3c4c5', .5, .5, 40),
	'white': T ('paint', '#dddbd5'), 'grey': T ('paint', '#9b9da0'), 'dark': T ('poly', '#2e3033', 1, .2, 25), 'yellow': T ('paint', '#d9a81c'), 'red': T ('paint', '#b32219', 1, .2, 25), 'orange': T ('paint', '#d07a1e'), 'blue': T ('paint', '#5a7f97'), 'olive': T ('nylon', '#767b66'), 'wall': T ('panel', '#d3d1ca'), 'edge': T ('anod', '#a3a6a9'), 'wet': T ('paint', '#aebfc6'),
	'locker': T ('paint', '#dedcd6', 1, .16, 22), 'top': T ('paint', '#b4babe', .8, .2, 30), 'grip': T ('grip', '#7c7f84', 1, .1, 10), 'gripdark': T ('grip', '#44464a', 1, .1, 10), 'case': T ('case', '#8b8674', 1, .1, 12), 'casedark': T ('case', '#46494e', .7, .1, 12), 'slate': T ('paint', '#67717c'), 'poly': T ('poly', '#a6a8aa'), 'polyw': T ('poly', '#d6d5d0'),
	'seat': T ('fabric', '#75828f', 1, .08, 8), 'seat2': T ('fabric', '#4d5966', 1, .08, 8), 'webbing': T ('web', '#3f444b', 1, .08, 8), 'strap': T ('web', '#a88a52', 1, .08, 8), 'velcro': T ('loop', '#3f4c60', 1, .03, 6), 'linen': T ('fabric', '#cbc8bf', .6, .05, 8), 'bag': T ('nylon', '#54687e', 1, .05, 8), 'bagw': T ('nylon', '#d5d3cc', 1.6, .05, 8), 'canvas': T ('fabric', '#c9c6bd', .7, .05, 8), 'felt': T ('loop', '#a6a8a9', .8, .05, 8), 'duct': T ('fabric', '#8f9397', .35, .2, 20), 'kraft': T ('fabric', '#a58a62', .5, .05, 8), 'knurl': T ('grip', '#2b2d30', .22, .3, 25),
	'suit': T ('nylon', '#dedbd3', 1.4, .08, 10),
	'rail': T ('paint', '#35609c', .6, .4, 40), 'pouch': T ('pouch', '#c9cbcd', 1, .7, 50), 'rubber': T ('poly', '#1d1e20', .6, .1, 12), 'foodpack': T ('pouch', '#c0a880', 1, .5, 30), 'cable': T ('poly', '#d8d6cf', .4), 'nozzle': T ('anod', '#4a4540', .5, .4, 30), 'copper': T ('alu', '#b9774f', .5, .5, 40), 'mli': T ('pouch', '#cfd1d4', 2, .8, 45), 'void': T ('poly', '#0c0d0e', 1, .05, 6), 'osr0': T ('chrome', '#dfe2ee', 1, .9, 90), 'osr1': T ('chrome', '#cdd3e4', 1, .9, 90), 'osr2': T ('chrome', '#d9d6e6', 1, .9, 90), 'lens': ((.030, .018, .055), .9, 80, 0, None, 1),
	'glass': ((.02, .022, .026), .9, 80, 0, None, 1), 'clear': ((.75, .82, .86), .9, 90, 0, None, 1), 'gold': T ('chrome', '#d8a64a', 1, .9, 90), 'mirror': T ('chrome', '#dfe1e3', 1, .9, 90), 'water': ((.10, .13, .15), .55, 250, 0, None, None), 'redglass': ((.16, .012, .010), .8, 60, 0, None, 1),
	'emer': ((.16, .012, .010), 0, 0, (1, .07, .04), None, 1), 'lamp': ((.02, .02, .02), 0, 0, 1, 'dgvp_seat_lamp', None), 'night': ((.02, .02, .02), 0, 0, .35, 'dgvp_seat_lamp', None), 'decal': ((1, 1, 1), .1, 12, 0, 'dgvl_decal', None), 'print': ((1, 1, 1), .1, 12, 0, 'dgvl_labels', None), 'parts': ((1, 1, 1), .3, 25, 0, 'dgvl_parts', None), 'wear': ((1, 1, 1), .1, 12, 0, 'dgvl_parts', None),
	'screen': ((.02, .02, .02), .3, 40, 1, 'dgvl_screen', None),
}
TRUE_METAL = True          # the cabin's lamps make highlights (meshshade.glsl CabinHighlights). False: a renderer whose lamps light only a surface's colour
def indoors ():
	"""for what stands in the cabin: without highlights from its lamps bare metal and foil would be black there, so they are given matt finishes"""
	if not TRUE_METAL: MATS.update ({'milled': T ('anod', '#bfc0c1', .5, .5, 40), 'alu': T ('anod', '#b0b2b4', 1, .5, 30), 'pouch': T ('film', '#c9cbcd', 1, .7, 50), 'foodpack': T ('film', '#c0a880', 1, .5, 30)})
ALPHA = {'wear': .9985, 'parts': .998, 'decal': .9979, 'print': .9978, 'clear': .16, 'water': .42}          # (the others are opaque; drawn in this order: wear, fasteners, lettering, glass)
X, Y, Z = A3 (1, 0, 0), A3 (0, 1, 0), A3 (0, 0, 1)

# ---------------------------------------------------------------- solids that know their grain

TOL = [.00016]          # [m] how far a round thing's facets may fall short of the circle (dgv_loose: less, for what is held close to the eye)
class Fine (Grp):
	"""a group whose points are told apart to a hundredth of a millimetre (the panel's: to one)"""
	def __init__ (s, name, mat): super ().__init__ (name, mat); s.frames = []
	def _i (s, m, p):
		k = tuple (round (v, 5) for v in p)
		if k not in m: m[k] = len (s.v); s.v.append (p)
		return m[k]
def _mark (g, i, *how):
	if len (g.v) > i: g.frames.append ((i, len (g.v), *how))
def slab (g, fr, w, h, z0, z1, cls, r=.01, b=.003, n=3, k=4, caps=(0, 1), low=False, grain=None):
	"""as dgv_seat's; its grain along its longer side (grain: 'x' or 'y' to say so)"""
	if TOL[0] < .0001: n, k = min (n, 1 if b < .0011 else 2 if b < .0035 else 9), min (k, 2 if r < .0032 else 3 if r < .0062 else 9)          # (small roundings need few steps)
	else: n, k = min (n, 1 if b < .0026 else 2 if b < .0062 else 3), min (k, 1 if r < .0024 else 2 if r < .0062 else 3 if r < .013 else 4 if r < .04 else 9)
	i = len (g.v); S.slab (g, fr, w, h, z0, z1, cls, r, b, n, k, caps, low); a, c = (fr.x, fr.y) if (grain or ('x' if abs (w) >= abs (h) else 'y')) == 'x' else (fr.y, fr.x); _mark (g, i, 'box', fr.o, a, c, fr.z)
def _round (n, r): return n if n <= 6 else max (6, min (n, math.ceil (math.pi / math.acos (1 - min (.5, TOL[0] / max (r, 1e-6))) / 2) * 2))
def turned (g, fr, pr, cls, n=24, caps=(0, 1), inside=False): n = _round (n, max (r for r, _ in pr)); i = len (g.v); S.turned (g, fr, pr, cls, n, caps, inside); _mark (g, i, 'cyl', fr.o, fr.x, fr.y, fr.z, max (r for r, _ in pr))
def tube (g, P, r, cls, n=10, caps=(1, 1), closed=False): n = _round (n, max (r) if isinstance (r, (list, tuple)) else r); i = len (g.v); S.tube (g, P, r, cls, n, caps, closed); _mark (g, i, 'path', np.array (P, float), None)
def solid (g, rings, cls, caps=(1, 1), closed=False, edge=(), inside=False): i = len (g.v); S.solid (g, rings, cls, caps, closed, edge, inside); _mark (g, i, 'free')
def grid (g, P, cls, to):
	i = len (g.v); S.grid (g, P, cls, to); P = np.asarray (P, float); u = unit (P[:, -1].mean (0) - P[:, 0].mean (0)); v = P[-1].mean (0) - P[0].mean (0); v = unit (v - u * (u @ v)); _mark (g, i, 'box', P.mean ((0, 1)), u, v, np.cross (u, v))
class Pad (S.Pad):
	def make (s, g, piping=None, nu=17, nv=23):
		i = len (g.v); ys = sorted ({round (q * s.l / 2, 5) for q in S.ease (nv) if all (abs (q * s.l / 2 - c) > .016 for c in s.sew)} | {round (q + d, 5) for q in s.sew for d in (-.015, -.005, 0, .005, .015) if abs (q + d) < s.l / 2}); xs = [q * s.w / 2 for q in S.ease (nu)]
		S.grid (g, [[s.fr (*s.out (x, y), s.hgt (x, y)) for x in xs] for y in ys], 'lip', s.fr.z); _mark (g, i, 'box', s.fr.o, s.fr.x, s.fr.y, s.fr.z)
		if piping: tube (piping, [s.fr (x, y, .0035) for x, y in loop (s.w, s.l, min (s.w, s.l) * s.round, 5) (0)], .0045, 'rubber', 6, closed=True)
def ribbon (g, P, side, w, t=.0016, close=0):
	"""webbing along the points P, w wide along `side` (one, or one a point), t thick, its thickness to both sides"""
	P = [np.array (p, float) for p in P]; R = []; Q = []
	for i, p in enumerate (P):
		d = unit (P[min (len (P) - 1, i + 1)] - P[max (0, i - 1)]); s = np.array (side[i] if isinstance (side, list) else side, float); s = unit (s - d * (s @ d)); n = np.cross (s, d); Q.append (s); h = w / 2
		R.append ([p + s * a + n * b for a, b in ((-h, 0), (-h + t * .4, -t / 2), (h - t * .4, -t / 2), (h, 0), (h - t * .4, t / 2), (-h + t * .4, t / 2))])
	i = len (g.v); S.solid (g, R, 'lip', (1, 1)); _mark (g, i, 'path', np.array (P), np.array (Q))
def places (g, P, n, tri):
	"""texture coordinates [m] of a group's triangles (P: corners, n: normals, tri: vertex numbers), by how each solid was made"""
	uv = np.zeros ((*P.shape[:2], 2)); done = np.zeros (len (P), bool); first = tri[:, 0]
	fr = list (getattr (g, 'frames', ()))
	for e in fr:
		q = np.flatnonzero ((first >= e[0]) & (first < e[1])); kind = e[2]
		if not len (q): continue
		p, m = P[q], n[q]; off = np.array ([zlib.crc32 (b'%s%d' % (g.name.encode (), e[0])) % 997, zlib.crc32 (b'v%d%s' % (e[0], g.name.encode ())) % 991]) / 991. * 7
		if kind == 'free':
			a = np.linalg.norm (np.cross (p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1); w, V = np.linalg.eigh ((m[:, :, None] * m[:, None] * a[:, None, None]).sum (0)); c = p.reshape (-1, 3); z = V[:, 2]; ex = [np.ptp (c @ V[:, k]) for k in (0, 1)]; x, y = (V[:, 0], V[:, 1]) if ex[0] >= ex[1] else (V[:, 1], V[:, 0]); o = c.mean (0); kind = 'box'
		elif kind == 'box': o, x, y, z = e[3:7]
		if kind == 'box':
			d = p - o; k = np.abs (np.stack ([m @ x, m @ y, m @ z], -1)); k[:, 2] *= 1.05; k = k.argmax (1)[:, None]; a, b, c = d @ x, d @ y, d @ z
			uv[q] = np.stack ([np.where (k == 0, b, a), np.where (k == 2, b, c)], -1) + off
		elif kind == 'cyl':
			o, x, y, z, R = e[3:8]; d = p - o; c = d @ z; t = np.arctan2 (d @ y, d @ x); t0 = np.arctan2 ((d.mean (1) @ y), (d.mean (1) @ x))[:, None]; t = t0 + (t - t0 + math.pi) % (2 * math.pi) - math.pi; flat = (np.abs (m @ z) > .72)[:, None]
			uv[q] = np.stack ([np.where (flat, d @ x, t * R), np.where (flat, d @ y, c)], -1) + off
		elif kind == 'path':
			L, side = e[3], e[4]; s = np.r_[0, np.cumsum (np.linalg.norm (np.diff (L, axis=0), axis=1))]; mid = p.mean (1); A, B = L[:-1], L[1:]; D = B - A; l2 = np.maximum ((D * D).sum (1), 1e-14); h = np.clip (((mid[:, None] - A) * D).sum (-1) / l2, 0, 1); j = np.linalg.norm (mid[:, None] - A - D * h[..., None], axis=-1).argmin (1)
			t = D[j] / np.sqrt (l2[j])[:, None]; u = s[j][:, None] + ((p - A[j][:, None]) * t[:, None]).sum (-1)
			if side is None:
				r = np.cross (t, (.31, .52, .79)); r /= np.linalg.norm (r, axis=1)[:, None]; f = np.cross (t, r); d = p - A[j][:, None]; a = np.arctan2 ((d * f[:, None]).sum (-1), (d * r[:, None]).sum (-1)); a0 = np.arctan2 ((d.mean (1) * f).sum (-1), (d.mean (1) * r).sum (-1))[:, None]; a = a0 + (a - a0 + math.pi) % (2 * math.pi) - math.pi; v = a * np.linalg.norm (d - t[:, None] * (d * t[:, None]).sum (-1)[..., None], axis=-1).mean ()
			else: v = ((p - A[j][:, None]) * side[j][:, None]).sum (-1)
			uv[q] = np.stack ([u, v], -1) + (off * (1, 0) if side is not None else off)
		done[q] = True
	if not done.all ():
		q = ~done; k = np.abs (n[q]).argmax (1)[:, None]; p = P[q]; uv[q] = np.stack ([np.where (k == 0, p[..., 2], p[..., 0]), np.where (k == 1, -p[..., 2], -p[..., 1])], -1)
	return uv
def screw (g, p, n, r=.0045, cls='stud'): n = unit (np.array (n, float)); u = unit (np.cross (n, (.3, .5, .8))); turned (g, Fr (p, u, np.cross (n, u), n), [(r, 0), (r * .92, r * .30), (r * .6, r * .48)], cls, 14)

class Mesh:
	"""a payload: its groups, by name and material"""
	def __init__ (s, id): s.id = id; Grp.all = s.g = {}
	def __call__ (s, mat, part='Body'):
		"""the group of a material in a part that moves as one"""
		n = part + '_' + mat
		if n not in s.g: s.g[n] = Fine (n, mat); s.g[n].part = part
		return s.g[n]
def box (g, lo, hi, r=.012, b=.004, k=3):
	"""a box between two corners with all its edges rounded"""
	lo, hi = np.minimum (lo, hi).astype (float), np.maximum (lo, hi).astype (float); d = hi - lo; c = (lo + hi) / 2; a = int (np.argmin (d)); ax = (X, Y, Z); u, v = [i for i in range (3) if i != a]; m = min (d[u], d[v]) * .49
	slab (g, Fr (c, ax[u], ax[v], ax[a]), d[u], d[v], -d[a] / 2, d[a] / 2, 'plate', min (r, m), min (b, d[a] * .45), 3, k, low=True, caps=(1, 1))
def face (o, n, up=Y): n = np.array (n, float); return Fr (o, np.cross (up, n) if abs (up @ n) < .9 else X, up, n)          # a frame on a wall: x along it, z out of it
def on (f, x, y, z=0.0, turn=0.0):
	"""a frame at a place of another, turned about its z"""
	c, s = math.cos (turn), math.sin (turn); return Fr (f (x, y, z), f.x * c + f.y * s, f.y * c - f.x * s, f.z)
def quad (g, fr, w, h, uv, out=.0012):
	"""a flat piece with its own place on a texture (x0, y0, x1, y1; v down), readable from its front"""
	if g.uvq is None: g.uvq = {}
	P = [fr (a, b, out) for a, b in ((-w / 2, h / 2), (w / 2, h / 2), (w / 2, -h / 2), (-w / 2, -h / 2))]; T = [(uv[0], uv[1]), (uv[2], uv[1]), (uv[2], uv[3]), (uv[0], uv[3])]; i = len (g.v); g.v += [tuple (p) for p in P]
	for k, t in enumerate (T): g.uvq[i + k] = t
	n = np.cross (P[1] - P[0], P[2] - P[0]); f = [i, i + 1, i + 2, i + 3]; g.f.append ((f if n @ fr.z < 0 else f[::-1], 1, 0, 0))
def sheet (g, P, uv, to):
	"""a surface [rows, columns] with its places on a texture"""
	if g.uvq is None: g.uvq = {}
	P = np.asarray (P, float); i0 = len (g.v); a, b = P.shape[:2]
	for i in range (a):
		for j in range (b): g.uvq[len (g.v)] = tuple (uv[i][j]); g.v.append (tuple (P[i, j]))
	n = np.cross (P[1:, :-1] - P[:-1, :-1], P[:-1, 1:] - P[:-1, :-1]).sum ((0, 1)); s = 1 if n @ np.array (to, float) < 0 else -1
	for i in range (a - 1):
		for j in range (b - 1): q = [i0 + i * b + j, i0 + (i + 1) * b + j, i0 + (i + 1) * b + j + 1, i0 + i * b + j + 1]; g.f.append ((q[::s], 1, 0, 0))

# ---------------------------------------------------------------- flat pieces: fasteners, seams, wear, print

WEAR = ('dust', 'chips', 'smudge0', 'smudge1', 'sheen', 'stain', *('scuff%d' % i for i in range (4)), *('scratch%d' % i for i in range (4)))
def _uv (n, a=0.0, b=1.0, flip=False, half=.5): x, y, w, h, _, _ = PART[n]; q = [(x + half + (w - 2 * half) * a) / PW, (y + half) / PH, (x + half + (w - 2 * half) * b) / PW, (y + h - half) / PH]; return (q[2], q[1], q[0], q[3]) if flip else tuple (q)
def piece (M, n, f, w=None, h=None, part='Body', out=.0004, flip=False):
	"""a piece of the sheet on a frame (z out of the surface), at its true size or w x h"""
	_, _, _, _, a, b = PART[n]; quad (M ('wear' if n in WEAR else 'parts', part), f, w or a * 1e-3, h or (b * 1e-3 * (w / (a * 1e-3) if w else 1)), _uv (n, flip=flip), out)
def strip (M, n, a, b, up, z, wide=None, part='Body', out=.0004, start=0.0, scale=1.0):
	"""a piece that runs from a to b, as often as it takes (up: its upper side; z: out of the surface)"""
	a, b, up, z = (np.array (q, float) for q in (a, b, up, z)); _, _, _, _, pw, ph = PART[n]; pw, h = pw * 1e-3 * scale, wide or ph * 1e-3 * scale; L = float (np.linalg.norm (b - a)); d = (b - a) / L; s = 0.0; p = start
	while s < L - 1e-6: l = min (L - s, pw * (1 - p)); quad (M ('wear' if n in WEAR else 'parts', part), Fr (a + d * (s + l / 2), d, up, z), l, h, _uv (n, p, p + l / pw, half=.5), out); s += l; p = 0.0
def bolts (g, P, n, r=.007): [screw (g, p, n, r) for p in P]
def fast (M, P, n, kind='torx', d=None, up=Y, part='Body', out=.0005, seed=0):
	"""flush fasteners at the points P, each a little different"""
	n = unit (np.array (n, float)); up = np.array (up, float); up = X if abs (up @ n) > .9 else up; up = unit (up - n * (up @ n)); s = d / {'dzus': .0188, 'torx': .0088, 'rivet': .0058, 'insert': .0132, 'hexa': .0132, 'slot': .0064, 'eyelet': .016}[kind] if d else 1.0
	for i, p in enumerate (P): nm = kind + str ((i * 7 + seed) % {'dzus': 4, 'torx': 2, 'slot': 2}[kind]) if kind in ('dzus', 'torx', 'slot') else kind; piece (M, nm, Fr (p, np.cross (n, up), up, n), PART[nm][4] * 1e-3 * s, part=part, out=out)
def frame_line (w, h, inset, pitch):
	"""places along a rectangle's edge, `inset` within it, about `pitch` apart, one at each corner"""
	a, b = w / 2 - inset, h / 2 - inset; m, k = max (1, round (2 * a / pitch)), max (1, round (2 * b / pitch)); return [(-a + 2 * a * i / m, s * b) for s in (1, -1) for i in range (m + 1)] + [(s * a, -b + 2 * b * i / k) for s in (1, -1) for i in range (1, k)]
def print_ (M, name, f, x=0.0, y=0.0, z=0.0, w=None, part='Body', out=.0006, turn=0.0):
	"""a printed label on a frame whose x is its reader's right"""
	a, b, c, d, mm = LABELS[name]; w = w or mm * 1e-3; quad (M ('print', part), on (f, x, y, z, turn), w, w * d / c, (a / LSW, b / LSH, (a + c) / LSW, (b + d) / LSH), out)
def wrap (M, name, f, r, z, w, part='Body', at=0.0, n=9, mat='print', out=.0003):
	"""a label round a turned part (f.z: its axis): its middle at the angle `at`, z along the axis; w: along the circumference"""
	a, b, c, d, _ = LABELS[name]; h = w * d / c; t = w / r; q = -1 if np.cross (f.x, f.y) @ f.z > 0 else 1; T = np.linspace (-q * t / 2, q * t / 2, n); P = [[f ((r + out) * math.cos (at + s), (r + out) * math.sin (at + s), z + v) for s in T] for v in (h / 2, -h / 2)]
	sheet (M (mat, part), P, [[((a + c * i / (n - 1)) / LSW, (b + d * k) / LSH) for i in range (n)] for k in (0, 1)], f.x * math.cos (at) + f.y * math.sin (at))
def label (M, name, o, n, h, up=Y, part='Body', out=.0012, right=None):
	"""a stencil h high; `right`: the way it reads (else as seen from in front, Orbiter's frame being left-handed)"""
	x, y, w, t = DECAL[name]; n = np.array (n, float); up = np.array (up, float); r = np.cross (n, up) if right is None else np.array (right, float); quad (M ('decal', part), Fr (o, r, up, n), h * w / t, h, (x / DW, y / DH, (x + w) / DW, (y + t) / DH), out)
def screen (M, name, o, n, w, h, part, out=.0012, up=Y, mat='screen'): x, y, a, b = SCREEN[name]; n = np.array (n, float); quad (M (mat, part), Fr (o, np.cross (n, up), up, n), w, h, (x / 512, y / 512, (x + a) / 512, (y + b) / 512), out)
def lamp (M, o, n, w, h, part, up=Z, mat='lamp', out=.001): n = np.array (n, float); quad (M (mat, part), Fr (o, np.cross (n, up), up, n), w, h, (0, 0, 1, 1), out)

# ---------------------------------------------------------------- pieces that come again

def profile (g, pts, z0, z1, b=.0, caps=(1, 1)): solid (g, [[A3 (x, y, z) for x, y in pts] for z in (z0, z1)], 'plate', caps)
def hoop (g, f, w, h, r, prof, k=5, inside=False):
	"""a band round a rectangle with round corners; prof: (how far in from its edge, height)"""
	solid (g, [[f (x, y, z) for x, y in loop (w, h, r, k) (d)] for d, z in prof], 'plate', (0, 0), inside=inside)
def bar (g, a, b, h=.045, r=.011, n=None):
	"""a grab rail from a to b, h off its wall (n: its normal)"""
	a, b, n = np.array (a, float), np.array (b, float), np.array (n, float); d = unit (b - a); k = min (h * .55, .3 * np.linalg.norm (b - a)); q = lambda p, s: [p + n * (h - k), p + n * (h - k * .29) + d * s * k * .29, p + n * h + d * s * k]; tube (g, [a, *q (a, 1), *q (b, -1)[::-1], b], r, 'plate', 12)
	for p in (a, b): turned (g, Fr (p, d, np.cross (n, d), n), [(r * 2.1, 0), (r * 2.1, .0026), (r * 1.95, .004), (r * 1.05, .0060)], 'plate', 18, (0, 0))
def panel (M, f, w, h, part='Body', mat='wall', pitch=.17, id=None, r=.012, t=.010, fix='dzus', dust=None, inset=.017, seed=0, skip=lambda x, y: False):
	"""a honeycomb panel on its frame: closed at the edges by a metal cap, the skin a little proud of it, quarter-turn fasteners; `dust`: the side ('x+', 'y-' ..) it gathers at"""
	slab (M ('edge', part), f, w, h, 0, t - .0014, 'plate', r, .0012, 2, 4); slab (M (mat, part), f, w - .007, h - .007, t * .4, t, 'plate', max (r - .0035, .002), .0012, 2, 4)
	if fix: fast (M, [f (x, y, t) for x, y in frame_line (w, h, inset, pitch) if not skip (x, y)], f.z, fix, part=part, seed=seed, up=f.y)
	if id: print_ (M, id, f, w / 2 - .052, -h / 2 + .011, t, .030, part)
	if dust: a, s = dust[0], 1 if dust[1] == '+' else -1; e = on (f, *((0, s * (h / 2 - .0225)) if a == 'y' else (s * (w / 2 - .0225), 0)), t); strip (M, 'dust', *(((e (-w / 2 + .006, 0), e (w / 2 - .006, 0)) if a == 'y' else (e (0, -h / 2 + .006), e (0, h / 2 - .006)))), (f.y if a == 'y' else f.x) * -s, f.z, part=part, start=(seed * .13) % .6)
def latch (M, part, f, r=.013):
	"""a quarter-turn latch: a bezel, a dial with a bar to turn it by, the mark that it is shut"""
	turned (M ('dark', part), f, [(r * 1.62, 0), (r * 1.62, .0012), (r * 1.48, .0028), (r * 1.18, .0028), (r * 1.10, .0004)], 'plate', 20, (0, 0)); turned (M ('anod', part), f, [(r * 1.08, .0012), (r * 1.0, .0020)], 'plate', 20)
	slab (M ('anod', part), on (f, 0, 0, .0016), r * 1.86, r * .50, 0, .0062, 'plate', r * .24, .0010, 1, 3); slab (M ('orange', part), on (f, 0, r * 1.36, .0027), r * .30, r * .20, 0, .0005, 'plate', .0004, .0002, 1, 1)
def loops (M, part, f, w, h):
	"""a patch of hook and loop, its edge stitched or glued"""
	slab (M ('velcro', part), f, w, h, 0, .0022, 'plate', .004, .0010, 2, 4)
def pull (M, part, f, w=.112, h=.040):
	"""a flush paddle in its frame: fingers go in under it"""
	hoop (M ('dark', part), f, w, h, .010, [(0, 0), (0, .0012), (.0010, .0024), (.0036, .0026), (.0048, .0016), (.0050, .0002)], 4); slab (M ('rubber', part), f, w - .009, h - .009, 0, .0004, 'plate', .006, .0001, 1, 4)
	p = Fr (f (0, .0045, .0004), f.x, unit (f.y - f.z * .10), unit (f.z + f.y * .10)); slab (M ('anod', part), p, w - .0125, h - .021, .0002, .0032, 'plate', .004, .0010, 2, 4)
def front (M, part, f, w, h, pull_=(0, .1), patches=(), latches=None, tag=None, tag_at=None, wear=0):
	"""a locker's front: a honeycomb door closed at its edge by a frame, its gasket, latches, a paddle, an inventory label"""
	slab (M ('locker', part), f, w, h, 0, .0104, 'plate', .010, .0014, 2, 5, caps=(1, 1)); hoop (M ('edge', part), f, w - .0004, h - .0004, .010, [(.0, .0088), (.0004, .0112), (.0014, .0122), (.0074, .0122), (.0084, .0114), (.0086, .0100)], 5)
	for x, y in latches or [(sx_ * (w / 2 - .036), h / 2 - .034) for sx_ in (1, -1)]: latch (M, part, on (f, x, y, .0104), .0118)
	pull (M, part, on (f, *pull_, .0104)); [loops (M, part, on (f, x, y, .0104), a, b) for x, y, a, b in patches]
	if tag: print_ (M, tag, f, *(tag_at or (0, 0)), .0104, part=part)
	x, y = pull_; piece (M, 'smudge%d' % (wear % 2), on (f, x + .02 * (wear % 3 - 1), y - .012, .0104, .3 * wear), min (.20, h * .9, w * .5), min (.16, h * .8), part=part, flip=bool (wear & 1))
def drinkpouch (M, part, o, x, y, z, w, h, c, name=None, both=False):
	"""a drink pouch lying at o (x across, y towards its straw, z up): laminated foil, welded edges, a label, a fitment with its clamp and straw"""
	p = Pad (Fr (o, x, y, z), w - .010, h - .012, .026, m=3.6, e=2.0); p.make (M ('pouch', part), None, *((19, 23) if both else (11, 13))); slab (M ('pouch', part), Fr (o, x, y, z), w, h, -.0005, .0009, 'plate', .008, .0004, 1, 4, low=True, caps=(1, 1))
	n = {'orange': 'juice', 'olive': 'lemon', 'red': 'tea'}.get (c, 'coffee') if name is None else name; a, b, cc, d, _ = LABELS[n]; lw, lh = w * .60, w * .60 * d / cc; lh = min (lh, h * .74); lw = lh * cc / d; k = 15 if both else 7; U, V = np.linspace (-.5, .5, k), np.linspace (.5, -.5, k); up = .0004 if both else .0008          # (one to take in the hand: its label lies close)
	sheet (M ('print', part), [[p.at (u * lw, v * lh - h * .02, up) for u in U] for v in V], [[((a + cc * (u + .5)) / LSW, (b + d * (.5 - v)) / LSH) for u in U] for v in V], z)
	e = Fr (o + y * (h / 2 - .003), x, y, z); slab (M ('polyw', part), e, .030, .016, -.0045, .0055, 'plate', .003, .0018, 2, 3, low=True, caps=(1, 1)); q = smooth ([o + y * (h / 2) + z * .0006, o + y * (h / 2 + .024) + z * .0010, o + y * (h / 2 + .046) + z * .008, o + y * (h / 2 + .066) + z * .024], 6); tube (M ('polyw', part), q, .0030, 'plate', 12, (1, 1))
	s = Fr (o + y * (h / 2 + .021) + z * .001, x, y, z); slab (M ('orange', part), s, .021, .0075, -.0048, .0052, 'plate', .002, .0010, 2, 3, low=True, caps=(1, 1)); slab (M ('orange', part), Fr (s (.0135, 0, .0008), x, y, z), .010, .0062, -.0030, .0030, 'plate', .002, .0010, 1, 3, low=True, caps=(1, 1))
def pouch (M, part, o, x, y, z, w, h, c): drinkpouch (M, part, o, x, y, z, w, h, c)
def rail (M, a, b, n, part='Body'):
	"""a grab rail as in a space station: a flat bar on two posts, worn where hands take it"""
	a, b, n = np.array (a, float), np.array (b, float), np.array (n, float); d = unit (b - a); L = np.linalg.norm (b - a); f = Fr ((a + b) / 2 + n * .040, d, np.cross (n, d), n); slab (M ('rail', part), f, L, .032, -.007, .007, 'plate', .0155, .0058, 3, 5, low=True, caps=(1, 1))
	for p in (a + d * .035, b - d * .035): g = Fr (p, d, np.cross (n, d), n); slab (M ('anod', part), g, .054, .040, 0, .0055, 'plate', .010, .0018, 2, 5); slab (M ('anod', part), g, .024, .020, .004, .035, 'plate', .007, .001, 1, 5); fast (M, [p + d * s * .0195 + n * .0055 for s in (1, -1)], n, 'torx', .0072, part=part, up=g.y)
	strip (M, 'chips', f (-L * .30, .0125, .0066), f (L * .30, .0125, .0066), f.y, f.z, .008, part, out=.0004, start=(abs (a[2]) * 1.7) % .7)
def belt (M, o, x, n, y, w):
	"""a lap belt lying over a seat: two webs from its rear edge, tongue and lift-lever buckle in the middle, the free end tucked in"""
	for s in (1, -1):
		a, b = o + x * (s * w / 2), o + x * (s * .026) + y * .10; d = b - a; q = smooth ([a - n * .012, a + n * .0035 + d * .06, a + n * .0032 + d * .5, b + n * .007], 5); ribbon (M ('webbing'), q, unit (np.cross (n, unit (d))), .046, .0022); m = Fr (a + d * .10 + n * .004, unit (d), unit (np.cross (n, unit (d))), n); strip (M, 'zigzag', m (-.018, 0, 0), m (.018, 0, 0), m.y, n, .012, out=.0012)
	f = Fr (o + y * .10 + n * .004, x, y, n); slab (M ('anod'), f, .062, .056, 0, .009, 'plate', .006, .0025, 3, 5); slab (M ('milled'), Fr (f (.004, 0, .0088), unit (x + n * .05), y, unit (n - x * .05)), .050, .046, 0, .0034, 'plate', .006, .0014, 2, 5); slab (M ('anod'), f (0, 0, 0) is not None and Fr (f (-.040, 0, .003), x, y, n), .026, .050, 0, .0030, 'plate', .004, .0010, 2, 4); print_ (M, 'load', f, .004, 0, .0124, .024)
def seam (M, p, q, along='x', part='Body', stitch=(-.0065, .0065), pucker=True):
	"""on a cushion p (a Pad): the seam at q of its other axis: the cloth drawn in, a row of stitches either side"""
	L = (p.w if along == 'x' else p.l) / 2 * .955; step = .03; n = max (2, round (2 * L / step)); T = np.linspace (-L, L, n + 1); at = (lambda t, v, up: p.at (*p.out (t, q + v), up)) if along == 'x' else (lambda t, v, up: p.at (*p.out (q + v, t), up))
	def run (name, off, half, up, scale=1.0):
		x, y, w, h, wm, hm = PART[name]; wm *= scale * 1e-3; V = np.linspace (-half, half, 5 if name == 'pucker' else 3); g = M ('wear' if name in WEAR else 'parts', part); s = 0.0
		for i in range (n):
			a = (s % wm) / wm; b = a + (T[i + 1] - T[i]) / wm
			if b > 1: a, b = 0.0, b - a; s = 0.0
			s += T[i + 1] - T[i]; sheet (g, [[at (t, off + v, up) for t in (T[i], T[i + 1])] for v in V], [[((x + .5 + (w - 1) * k) / PW, (y + .5 + (h - 1) * (.5 + .5 * v / half)) / PH) for k in (a, b)] for v in V], p.fr.z)
	if pucker: run ('pucker', 0, .0125, .0004)
	for o in stitch: run ('stitch', o, .0050, .0007)
def cushion (M, mat, piping, o, x, y, z, w, l, h, sew=(), hollow=0.0, part='Body', used=0.0, stitched=True):
	"""a stuffed cushion with its seams; used: how far it shows where people sit"""
	p = Pad (Fr (o, x, y, z), w, l, h, sew=sew, depth=.010, hollow=hollow); p.make (M (mat, part), M (piping, part) if piping else None, 15, 17)
	if stitched: [seam (M, p, q, 'x', part) for q in sew]
	if used:
		U, V = np.linspace (-1, 1, 13), np.linspace (-1, 1, 13); a, b = w * .43, l * .42; x0, y0, x1, y1 = _uv ('sheen'); sheet (M ('wear', part), [[p.at (u * a, v * b, .0022) for u in U] for v in V], [[(x0 + (x1 - x0) * (u + 1) / 2, y0 + (y1 - y0) * (v + 1) / 2) for u in U] for v in V], z)
	return p
def cable (M, mat, P, r, ties=.16, part='Body', n=8, tie='dark'):
	"""a cable along the points P, with a tie every so often"""
	q = smooth (P, 6); tube (M (mat, part), q, r, 'plate', n); s = 0.0
	if ties:
		for a, b in zip (q, q[1:]):
			l = float (np.linalg.norm (b - a)); s += l
			if s > ties: s = 0.0; d = unit (b - a); u = unit (np.cross (d, (.31, .52, .79))); turned (M (tie, part), Fr (b, u, np.cross (d, u), d), [(r * 1.02, -.0014), (r * 1.28, -.0012), (r * 1.28, .0012), (r * 1.02, .0014)], 'plate', 10, (0, 0))
def plug (M, f, r, cap=None, part='Body', key=None):
	"""a round connector: its flange, the coupling ring with grips, pins or a cap on a lanyard"""
	slab (M ('anod', part), f, r * 2.7, r * 2.7, 0, .0022, 'plate', r * .5, .0007, 1, 4); fast (M, [f (a * r * 1.06, b * r * 1.06, .0022) for a in (1, -1) for b in (1, -1)], f.z, 'torx', r * .34, part=part, up=f.y); k = 14
	i = len (M ('anodark', part).v); g = M ('anodark', part); S.solid (g, [[f ((R * (1 + (.035 if j % 2 else -.035) * w)) * math.cos (2 * math.pi * j / (2 * k)), (R * (1 + (.035 if j % 2 else -.035) * w)) * math.sin (2 * math.pi * j / (2 * k)), z) for j in range (2 * k)] for R, z, w in ((r, .002, 0), (r, .0035, 1), (r, r * .62, 1), (r * .95, r * .70, 0), (r * .80, r * .70, 0), (r * .80, .004, 0))], 'plate', (0, 0)); _mark (g, i, 'cyl', f.o, f.x, f.y, f.z, r)
	if cap: turned (M (cap, part), f, [(r * .80, .004), (r * .80, r * .74), (r * .72, r * .82), (0, r * .82)], 'plate', 28)
	else: turned (M ('rubber', part), f, [(r * .80, .004), (0, .0041)], 'plate', 24); [turned (M ('gold', part), on (f, r * .44 * math.cos (a), r * .44 * math.sin (a), .004), [(r * .085, 0), (r * .085, r * .34), (r * .05, r * .40)], 'plate', 8) for a in np.arange (6) * math.pi / 3]
def pack (g, o, w, h, d, m=5): Pad (Fr (o, X, Z, Y), w, d, h, m=m, e=2.4).make (g, None, 9, 9)          # a soft bag standing at o

def ribs (z0, z1, n, r, t, land=.55):
	"""a turned part's outline from z0 to z1 with n ribs t high on the radius r"""
	p = (z1 - z0) / n; return [q for i in range (n) for q in ((r, z0 + p * i + p * .02), (r + t, z0 + p * (i + .16)), (r + t, z0 + p * (i + .16 + land)), (r, z0 + p * (i + .32 + land)))]
def wallf (o, n, up=Y): n, up = np.array (n, float), np.array (up, float); return Fr (o, np.cross (n, up), up, n)          # a frame on a wall, x to its reader's right
def track (M, a, b, up, z, part='Body', h=.032):
	"""a seat track from a to b: an extrusion with a slot and a round hole every inch"""
	a, b, up, z = (np.array (q, float) for q in (a, b, up, z)); L = float (np.linalg.norm (b - a)); f = Fr ((a + b) / 2, (b - a) / L, up, z); slab (M ('anod', part), f, L, h, 0, .0030, 'plate', .0015, .0008, 1, 1); strip (M, 'track', a + z * .003, b + z * .003, up, z, h - .002, part, out=.0003)
def grille (M, f, w, h, part='Body', kind='louv', frame='grey', d=.008):
	"""an air grille: its frame with screws, the slats or the perforated sheet a little sunk in it"""
	hoop (M (frame, part), f, w, h, .012, [(0, 0), (0, d - .0016), (.0016, d), (.0125, d), (.0140, d - .0014), (.0145, .002)], 5); _, _, _, _, pw, ph = PART[kind]; W, H = w - .027, h - .027; pw, ph = pw * 1e-3, ph * 1e-3; nx, ny = math.ceil (W / pw - 1e-6), math.ceil (H / ph - 1e-6)
	slab (M ('rubber', part), f, W, H, 0, .0018, 'plate', .003, .0004, 1, 2)
	for i in range (nx):
		for j in range (ny):
			a, b = min (pw, W - i * pw), min (ph, H - j * ph); u = _uv (kind); quad (M ('parts', part), on (f, -W / 2 + i * pw + a / 2, H / 2 - j * ph - b / 2, .0021), a, b, (u[0], u[1], u[0] + (u[2] - u[0]) * a / pw, u[1] + (u[3] - u[1]) * b / ph), .0002)
	fast (M, [f (x, y, d) for x, y in frame_line (w, h, .0072, .12)], f.z, 'torx', .0066, part=part, up=f.y)
def lamphouse (M, f, w, h, day, off, up=Z, d=.012):
	"""a flat lamp: its housing, the bezel round the diffuser; lit and dark"""
	slab (M ('white'), f, w, h, 0, d * .72, 'plate', .030, .003, 3, 6); hoop (M ('anod'), f, w - .020, h - .020, .022, [(0, d * .6), (0, d), (.002, d + .0022), (.010, d + .0022), (.0125, d + .0002), (.0130, d * .7)], 6); W, H = w - .050, h - .050
	lamp (M, f (0, 0, d - .0002), f.z, W, H, day, mat='lamp', up=up); lamp (M, f (0, 0, d - .0005), f.z, W, H, off, mat='glass', up=up); fast (M, [f (sx * (w / 2 - .015), sy * (h / 2 - .015), d + .0022) for sx in (1, -1) for sy in (1, -1)], f.z, 'torx', .0062, up=f.y)
def bagbox (M, f, w, h, d, part='Body', tag=None, straps=(), mat='bagw', extra=None):
	"""a cargo bag of the space station's kind on a wall: soft sides, a zipped front, binding along its edges, a handle, a window with its label"""
	x, y, z = f.x, f.y, f.z; p = Pad (Fr (f (0, 0, d * .5), x, y, z), w, h, d * .5, m=9, e=3.2, round=.14); p.make (M (mat, part), None, 17, 17); r = min (w, h) * .14
	solid (M (mat, part), [[f (a, b, c) for a, b in loop (w, h, r, 6) (-e)] for c, e in ((.002, -.004), (d * .12, .002), (d * .3, .004), (d * .5, 0))], 'plate', (0, 0)); tube (M ('webbing', part), [f (a, b, d * .5) for a, b in loop (w, h, r, 7) (-.0005)], .0048, 'plate', 8, closed=True)
	L = w * .36; zy = h * .33; n = 6; T = np.linspace (-L, L, n + 1); x0, y0, w0, h0, wm, hm = PART['zip']; sheet (M ('parts', part), [[p.at (t, zy + v, .0006) for t in T] for v in (.0065, 0, -.0065)], [[((x0 + (((t + L) / (2 * L)) * min (1, 2 * L / (wm * 1e-3)) if 1 else 0) * (w0 - 1)) / PW, (y0 + h0 * k) / PH) for t in T] for k in (0, .5, 1)], z); slab (M ('milled', part), Fr (p.at (L * .86, zy, .001), x, y, z), .020, .008, 0, .0035, 'plate', .002, .001, 1, 3)
	hy = -h * .36; ribbon (M ('webbing', part), smooth ([p.at (-w * .17, hy, .0012), p.at (-w * .11, hy, .010), p.at (0, hy, .017), p.at (w * .11, hy, .010), p.at (w * .17, hy, .0012)], 5), y, .024, .0024)
	for s in (1, -1): e = Fr (p.at (s * w * .185, hy, .0010), x, y, z); slab (M ('webbing', part), e, .026, .025, 0, .0014, 'plate', .002, .0005, 1, 2); strip (M, 'zigzag', e (-.010, 0, .0014), e (.010, 0, .0014), y, z, .010, part)
	for q in straps:          # a web over it, held at both ends, a cam buckle on it
		U = np.linspace (-h / 2, h / 2, 11); ribbon (M ('webbing', part), [f (q, -h / 2 - .012, .002)] + [p.at (q, u, .0025) for u in U] + [f (q, h / 2 + .012, .002)], x, .025, .0020); b = p.at (q, h * .17, .0036); k = Fr (b, y, x, z); slab (M ('anod', part), k, .036, .032, 0, .0060, 'plate', .003, .0018, 2, 3); slab (M ('milled', part), on (k, -.004, 0, .0058), .024, .026, 0, .0026, 'plate', .003, .001, 1, 3)
	if tag: l = Fr (p.at (0, 0, .0012), x, y, z); slab (M ('pouch', part) if 0 else M ('polyw', part), l, .070, .034, 0, .0008, 'plate', .003, .0003, 1, 3); print_ (M, tag, l, 0, 0, .0008, .060, part)
	return p
def extinguisher (M, f, part='Body'):
	"""water mist: a red bottle along the frame's z, its middle at 0; the valve's nozzle to its y; the label faces y"""
	at = lambda x, y, z, *a: Fr (f (x, y, z), *a); g, n = M ('red', part), 48; x, y, z = f.x, f.y, f.z
	turned (g, f, [(.012, -.1465), (.030, -.1500), (.0385, -.1480), (.0428, -.1425), (.0445, -.134), (.0445, .066), (.0436, .0745), (.0405, .0825), (.0350, .0900), (.0270, .0960), (.0185, .0990)], 'plate', n, (1, 1)); [turned (g, f, [(.0444, c - .0012), (.0451, c - .0004), (.0451, c + .0004), (.0444, c + .0012)], 'plate', n, (0, 0)) for c in (-.1335, .0655)]          # (its weld beads)
	turned (M ('rubber', part), f, [(.0395, -.1462), (.0408, -.1497), (.0446, -.1500), (.0466, -.1490), (.0468, -.1270), (.0458, -.1255), (.0446, -.1255)], 'plate', n, (0, 0)); wrap (M, 'exting', f, .0446, -.028, .076, part, math.pi / 2, 13); wrap (M, 'exting2', f, .0446, -.030, .052, part, -math.pi / 2, 9)
	v = M ('milled', part); turned (v, f, [(.0185, .0980), (.0185, .1010), (.0150, .1020), (.0150, .1080), (.0175, .1088), (.0175, .1230), (.0160, .1245)], 'plate', 32, (1, 1)); turned (M ('anodark', part), f, [(.0190, .1000), (.0196, .1006), (.0196, .1040), (.0190, .1046)], 'plate', 32, (1, 1))
	slab (v, at (0, -.002, .128, x, y, z), .020, .038, -.012, .008, 'plate', .005, .0018, 2, 4, low=True, caps=(1, 1)); h = M ('dark', part)          # the valve's block; the carrying handle under the lever
	solid (h, [[f (a, b, c + t) for a, t in ((-.0085, -.0030), (.0085, -.0030), (.0095, -.0010), (.0095, .0012), (.0080, .0028), (-.0080, .0028), (-.0095, .0012), (-.0095, -.0010))] for b, c in ((.016, .1295), (0, .1300), (-.020, .1285), (-.045, .1240), (-.064, .1195), (-.070, .1150))], 'plate')
	solid (M ('anod', part), [[f (a * w, b, c + t) for a, t in ((-1, 0), (-.9, .0022), (.9, .0022), (1, 0), (1, -.0060), (.86, -.0060), (.86, -.0010), (-.86, -.0010), (-.86, -.0060), (-1, -.0060))] for b, c, w in ((.017, .1435, .0080), (.004, .1475, .0085), (-.020, .1520, .0090), (-.048, .1545, .0085), (-.066, .1540, .0070))], 'plate'); turned (v, at (-.0115, .010, .1415, y, z, x), [(.0030, 0), (.0042, .0008), (.0042, .0222), (.0030, .0230)], 'plate', 16, (1, 1))
	turned (h, at (0, .016, .126, x, z, y), [(.0092, 0), (.0092, .004), (.0078, .006), (.0078, .020), (.0088, .023), (.0128, .044), (.0134, .052), (.0126, .0528), (.0112, .050), (.0050, .030), (.0002, .030)], 'plate', 28, (1, 0)); [turned (h, at (0, .016 + k, .126, x, z, y), [(.0077, 0), (.0086, .0006), (.0086, .0016), (.0077, .0022)], 'plate', 24, (0, 0)) for k in (.0085, .0120, .0155)]
	q = at (.0100, .0, .1255, y, z, x); turned (v, q, [(.0060, -.002), (.0060, .0030), (.0115, .0032), (.0120, .0040), (.0120, .0092), (.0112, .0102), (.0104, .0102), (.0102, .0088)], 'plate', 30, (0, 0)); a, b, c, d, _ = LABELS['gauge']; r = Fr (q (0, 0, .0085), -y if 0 else np.cross (x, z), z, x); quad (M ('print', part), r, .0205, .0205, (a / LSW, b / LSH, (a + c) / LSW, (b + d) / LSH), .0002); slab (M ('rubber', part), Fr (r (.0010, .0022, .0004), unit (r.x * .45 + r.y), unit (r.y * .45 - r.x), x), .0095, .0010, 0, .0003, 'plate', .0004, .0001, 1, 1); turned (M ('dark', part), on (r, 0, 0, .0003), [(.0013, 0), (.0009, .0008)], 'plate', 12)
	o = M ('milled', part); tube (o, [f (-.016, -.013, .1395), f (.0125, -.013, .1395)], .0016, 'plate', 10); tube (o, [f (-.0265 + .0110 * math.cos (t), -.013, .1395 + .0110 * math.sin (t)) for t in np.arange (20) * math.pi / 10], .0011, 'plate', 8, closed=True); tube (M ('yellow', part), smooth ([f (.0118, -.013, .1395), f (.0150, -.006, .137), f (.0135, .004, .139), f (.0118, .006, .1425)], 5), .0009, 'plate', 6)          # the pin with its ring; the seal
