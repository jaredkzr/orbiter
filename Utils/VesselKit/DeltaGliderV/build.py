# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's hull (DG-V M3): geometry from hull.json, every moving part its own groups.

    python3 Utils/VesselKit/DeltaGliderV/build.py --grey [--out DIR] [--pose anim=state,...] [--name dgv_open]

    -> DIR/Meshes/DeltaGliderV/dgv_grey.msh (default DIR: the repository)

The body is one blended surface (body.py): an upper and a lower skin over one plan form; doors, panels
and control surfaces are cut out of the skins, so they follow the body's curve. Each part is built in its
MODELLED state: doors, petals, hatch, covers and radiator closed, gear down with its doors open (the
module's animations start from these states). --grey writes the untextured model in a few plain greys
(the shape's review); the textured build (paint.py, compose.py) waits for the shape's approval.
"""

import argparse, fnmatch, json, math, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.dirname (HERE))
import hulllib as hl
import body as bd

H = json.load (open (os.path.join (HERE, 'hull.json')))
TE, YLE = bd.TE, bd.YLE

# plain materials (polygons without a chart): (diffuse, specular, power, emissive)
MATS = {
	'tex':   ((1, 1, 1, 1), (0.2, 0.2, 0.2, 1), 20, (0, 0, 0, 1)),
	'glass': ((0.03, 0.04, 0.055, 0.72), (0.9, 0.9, 0.9, 1), 90, (0, 0, 0, 1)),
	'decal': ((1, 1, 1, 0.998), (0.2, 0.2, 0.2, 1), 20, (0, 0, 0, 1)),
}
# the grey model's materials, and which charts and swatches take which (the rest: the skin's grey)
GREY = {
	'skin':  ((0.30, 0.31, 0.32, 1), (0.12, 0.12, 0.12, 1), 12, (0, 0, 0, 1)),
	'part':  ((0.37, 0.38, 0.39, 1), (0.12, 0.12, 0.12, 1), 12, (0, 0, 0, 1)),
	'light': ((0.46, 0.46, 0.46, 1), (0.12, 0.12, 0.12, 1), 12, (0, 0, 0, 1)),
	'mid':   ((0.19, 0.20, 0.21, 1), (0.25, 0.25, 0.25, 1), 30, (0, 0, 0, 1)),
	'dark':  ((0.04, 0.04, 0.05, 1), (0.10, 0.10, 0.10, 1), 10, (0, 0, 0, 1)),
	'glass': ((0.03, 0.04, 0.055, 0.72), (0.9, 0.9, 0.9, 1), 90, (0, 0, 0, 1)),
}
GREY_OF = (('light', ('sw_white', 'sw_primer', 'sw_radedge', 'sw_rccin', 'sw_foilrib', 'sw_rib', 'rad*', 'doorin', 'bay*', 'hatchIn', 'bulk', 'sw_yellow')),
	('mid', ('sw_steel', 'sw_chrome', 'sw_alu', 'sw_nozmetal', 'sw_hub', 'sw_frame', 'sw_edge', 'bell*', 'dock*', 'sw_cabin', 'fairend')),
	('dark', ('sw_soot', 'sw_rcs', 'sw_duct', 'sw_lens', 'sw_seat', 'sw_glare', 'sw_panel', 'tyre*', 'sw_lamp', 'sw_navgreen', 'sw_navred')))

GRP_NOCOLLIDE = 0x100

CUTS = []        # the openings cut into the skins, for the painter: {name, O, U, V, poly, kind}
HARD = {}        # hardpoints as built (hardpoints.json)
SW = hl.swatch


def v3 (a): return np.array (a, float)

def both (m):
	"""a right-side piece and its mirror"""
	return hl.Mesh ().extend (m).extend (m.mirrored_x ())

def mirror_name (n):
	return n[:-1] + ('L' if n[-1] == 'R' else 'R') if n[-1] in 'LR' else n

def slab (sheet, t, sw='primer', keep_in=None):
	"""a skin panel with a thickness t behind it: the back and the edges in the plain material sw (the
	back in the chart keep_in instead, with the skin's uv)"""
	full = hl.thicken (sheet, t, ch_in=keep_in)
	nf, nv = len (sheet.f), len (sheet.v)
	for k in range (nf, len (full.f)):
		if keep_in and k < 2 * nf: continue
		full.ch[k] = 'sw_' + sw
		for i in full.f[k]:
			if i >= nv and not (keep_in and i < 2 * nv): full.uv[i] = (0.03, 0.03)
	if not keep_in:
		for i in range (nv, 2 * nv): full.uv[i] = (0.03, 0.03)
	return full

def orient_parts (m, key):
	"""m's polygons grouped by key (tag), each group turned to face away from m's centre"""
	c = np.array (m.v).mean (0)
	out = hl.Mesh ()
	for kk in sorted (set (key (t) for t in m.tag), key=str):
		out.extend (hl.orient (m.select (lambda t: key (t) == kk), c))
	return out

def bar (path, normals, w, h, d0):
	"""a box-section stiffener along path (points on a skin), standing h high on the skin's inside from
	the depth d0 (against the normals), w wide"""
	P = np.array (path, float); N = np.array (normals, float)
	T = np.gradient (P, axis=0); T /= np.linalg.norm (T, axis=1)[:, None]
	rings = []
	for p, n, t in zip (P, N, T):
		s = np.cross (n, t); s /= np.linalg.norm (s)
		a, b = p - n * (d0 - 0.004), p - n * (d0 + h)
		rings.append ([(a - s * w / 2, 0), (a + s * w / 2, 0), (b + s * w * 0.3, 0), (b - s * w * 0.3, 0)])
	m = hl.sweep (rings, closed=True, cap0=True, cap1=True, tagf=lambda a, b, i, j: 'rib')
	V = np.array (m.v); f = m.f[0]
	n0 = hl._face_normal (V[list (f)]); c = V[list (f)].mean (0)
	return m if n0 @ (c - (P[0] - N[0] * (d0 + 0.5 * h))) >= 0 else m.flipped ()

def door_panel (sheet, t, inset=0.045, sw='primer'):
	"""a door (modelled closed, a piece of the lower skin): the skin with its thickness and, on the
	inside, a pressed inner pan: a frame round the edge and cross ribs with lightening troughs between"""
	out = slab (sheet, t, sw)
	V = np.array (sheet.v); lo, hi = V.min (0), V.max (0)
	x0, x1, z0, z1 = lo[0] + inset, hi[0] - inset, lo[2] + inset, hi[2] - inset
	if x1 - x0 < 0.12 or z1 - z0 < 0.12: return out
	ym = float (V[:, 1].mean ())
	def line (a, b, n=7):
		pts = [(a[0] + (b[0] - a[0]) * i / (n - 1), ym, a[1] + (b[1] - a[1]) * i / (n - 1)) for i in range (n)]
		near = hl.nearest (sheet, pts)
		return [q for q, _, _ in near], [nn if nn[1] < 0 else -nn for _, nn, _ in near]
	ribs = hl.Mesh ()
	for a, b in (((x0, z0), (x1, z0)), ((x1, z0), (x1, z1)), ((x1, z1), (x0, z1)), ((x0, z1), (x0, z0))):
		ribs.extend (bar (*line (a, b), 0.05, 0.045, t))
	# (cross ribs across the short way, about 0.3 m apart; one spine the long way)
	across_x = (x1 - x0) <= (z1 - z0)
	L = (z1 - z0) if across_x else (x1 - x0)
	n = max (1, int (round (L / 0.3)) - 1)
	for i in range (n):
		f = (i + 1) / (n + 1)
		a, b = ((x0, z0 + L * f), (x1, z0 + L * f)) if across_x else ((x0 + L * f, z0), (x0 + L * f, z1))
		ribs.extend (bar (*line (a, b), 0.035, 0.035, t))
	a, b = ((0.5 * (x0 + x1), z0), (0.5 * (x0 + x1), z1)) if across_x else ((x0, 0.5 * (z0 + z1)), (x1, 0.5 * (z0 + z1)))
	ribs.extend (bar (*line (a, b, 9), 0.03, 0.03, t))
	return out.extend (SW (ribs, 'rib'))

def cyl (a, b, r, n=12, sw='steel', caps=True):
	return SW (hl.tube ([a, b], r, n, caps=caps), sw)

def record_cut (name, O, U, V, poly, kind, depth=0.3, facing=None):
	W = np.cross (v3 (U), v3 (V))
	CUTS.append ({'name': name, 'O': v3 (O), 'U': v3 (U), 'V': v3 (V), 'poly': np.array (poly, float), 'kind': kind, 'depth': depth,
		'facing': v3 (facing) if facing is not None else W})

def cutter (meshes, name, O, U, V, poly, facing, kind, depth=0.3, record=True):
	"""the opening poly cut into each of meshes (a dict name -> mesh, changed in place) where they face
	along facing near the plane; returns the pieces cut out as one mesh"""
	O, U, V, facing = v3 (O), v3 (U), v3 (V), v3 (facing)
	W = np.cross (U, V)
	sel = lambda c, n, t: n @ facing > 0.3 and abs ((c - O) @ W) < depth
	got = hl.Mesh ()
	for k in list (meshes):
		o, i = hl.cut (meshes[k], O, U, V, poly, sel)
		if i.f: meshes[k] = o; got.extend (i)
	if record: record_cut (name, O, U, V, poly, kind, depth, facing)
	return got


# ----------------------------------------------------------------------
# the blended body: its two skins, the wall across its trailing edge

def cut1 (skins, key, name, O, U, V, poly, facing, kind, depth=0.3, record=True):
	"""cutter on one skin"""
	sk = {key: skins[key]}
	got = cutter (sk, name, O, U, V, poly, facing, kind, depth, record)
	skins[key] = sk[key]
	return got

def edge_line (m, axis, val, key):
	"""the points of m's open edges that lie on the plane (coordinate axis = val), in the order of the coordinate key"""
	return hl.rim_points (m, lambda p: abs (p[axis] - val) < 2e-5, key)

def rect_xz (x0, x1, z0, z1):
	return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]

def body ():
	"""(skins {top, bot, base}, the right petal's skins (upper, lower), the rings' z, the rings of the upper and the lower skin)"""
	zs = bd.stations ()
	n = H['body']['columns']
	top, rt = hl.field_skin (zs, bd.plan, bd.top, n[0], 'top', 1.0)
	bot, rb = hl.field_skin (zs, bd.plan, bd.bottom, n[1], 'bot', -1.0)
	top.chart ('hullT'); bot.chart ('hullB')
	zb = H['nose']['dock']['base']
	if round (zb, 6) not in zs or round (H['body']['hingeZ'], 6) not in zs: raise SystemExit ('the dock bulkhead and the hinge line must be rings (body.rings)')
	pu = top.select (lambda t: t[1] > zb).chart ('noseT'); top = top.select (lambda t: t[1] < zb)
	pl = bot.select (lambda t: t[1] > zb).chart ('noseB'); bot = bot.select (lambda t: t[1] < zb)
	base = hl.face_dir (hl.curtain (rt[-1], rb[-1], 0, 'base', uv=(0, 1)), (0, 0, -1)).chart ('base')
	return {'top': top, 'bot': bot, 'base': base}, (pu, pl), zs, rt, rb

def ring_of (zs, rings, z):
	return rings[zs.index (round (z, 6))]


def inset_poly (q, d, r, k=3):
	"""the convex polygon q with its edge i moved inward by d[i], corners rounded by r: counter-clockwise"""
	q = [np.array (p, float) for p in q]
	area = sum (q[i][0] * q[(i + 1) % len (q)][1] - q[(i + 1) % len (q)][0] * q[i][1] for i in range (len (q)))
	if area < 0: q = q[::-1]; d = list (d[-2::-1]) + [d[-1]]
	n = len (q); lines = []
	for i in range (n):
		a, b = q[i], q[(i + 1) % n]
		e = (b - a) / np.linalg.norm (b - a); nrm = np.array ((-e[1], e[0]))   # (inward for a counter-clockwise polygon)
		lines.append ((a + nrm * d[i], e))
	pts = []
	for i in range (n):
		(p1, e1), (p2, e2) = lines[i - 1], lines[i]
		A = np.array (((e1[0], -e2[0]), (e1[1], -e2[1])))
		t = np.linalg.solve (A, p2 - p1)
		pts.append (p1 + e1 * t[0])
	return [(x, y) for x, y, _ in hl.fillet_polyline ([(p[0], p[1], r) for p in pts], k, closed=True)]


def windows (skins, parts):
	Wd = H['windows']; rec = Wd['recess']
	glass = hl.Mesh (); frames = hl.Mesh ()
	def pane (name, O, U, V, W, poly):
		ck = cut1 (skins, 'top', name, O, U, V, poly, W, 'window', 0.25)
		loops = hl.rim_loops (ck)
		frames.extend (SW (hl.wall (loops, -W * (rec + 0.05), inward=True), 'frame'))
		g = hl.translate (ck, -W * rec); g.ch = [None] * len (g.f)
		glass.extend (g)
	for key in ('front', 'quarter'):
		# a flat pane of the cabin (body.cabin): the window's corners are given in plan (x, z)
		p = H['body']['cabin'][key]
		pts = [v3 ((x, float (bd.pane (p, x, z)), z)) for x, z in Wd[key]]
		for q in pts:
			off = bd.top1 (q[0], q[2]) - q[1]
			if abs (off) > 0.012: print ('  window %s: the skin is %.0f mm off the pane at (%.2f, %.2f)' % (key, off * 1000, q[0], q[2]))
		W = v3 ((p[4], 1.0, p[2])); W /= np.linalg.norm (W)
		U = v3 ((1.0, -p[4], 0.0)); U /= np.linalg.norm (U)
		V = np.cross (W, U)
		O = np.mean (pts, 0)
		pane ('Window_' + key, O, U, V, W, inset_poly ([((q - O) @ U, (q - O) @ V) for q in pts], [0.0] * len (pts), Wd['radius']))
	for i, p in enumerate (Wd['portholes']):
		pos, n, _ = hl.nearest (skins['top'], [p['pos']])[0]
		U, V, W = hl.frame (n, (0, 0, 1))
		pane ('Porthole%d' % i, pos, U, V, W, hl.rrect (p['size'][0], p['size'][1], p['r'], 4) if 'size' in p else hl.ngon (p['r'], 20))
	parts.add ('Glass', both (glass), 'glass')
	parts.add ('Hull', both (frames))


def hatch (skins, parts):
	h = H['hatch']; p = v3 (h['pos'])
	poly = hl.rrect (h['size'][0], h['size'][1], h['radius'], 4)
	ck = cut1 (skins, 'top', 'Hatch', p, (1, 0, 0), (0, 0, 1), poly, (0, 1, 0), 'hatch', 0.4)
	lid = both (ck)
	parts.add ('Hatch', slab (lid, 0.05, 'white'))
	loops = hl.rim_loops (lid)
	parts.add ('Hull', SW (hl.wall (loops, (0, -0.4, 0), inward=True, taper=0.92), 'frame'))
	fl = hl.fan (np.mean (loops[0], 0) + (loops[0] - np.mean (loops[0], 0)) * 0.92 + v3 ((0, -0.4, 0)), (0, 1, 0))
	parts.add ('Hull', fl.chart ('hatchIn'))
	# the lid's window, handle and hinge
	y = float (np.array (lid.v)[:, 1].max ())
	parts.add ('Hatch', SW (hl.prism (hl.ngon (0.11, 16), (p[0], y - 0.012, p[2] + 0.08), (1, 0, 0), (0, 0, -1), 0.02), 'lens'))
	parts.add ('Hatch', SW (hl.tube ([(-0.12, y, p[2] - 0.26), (-0.12, y + 0.05, p[2] - 0.24), (0.12, y + 0.05, p[2] - 0.24), (0.12, y, p[2] - 0.26)], 0.012, 6), 'yellow'))
	for x in (-0.25, 0.25):
		parts.add ('Hull', cyl ((x - 0.07, y - 0.035, h['hingeZ']), (x + 0.07, y - 0.035, h['hingeZ']), 0.03, 10))
	# handholds beside the hatch and on the way to the bay
	for s in (1, -1):
		for z0, z1, x in ((p[2] - 0.3, p[2] + 0.3, 0.6), (3.5, 4.1, 0.5)):
			ys = [bd.top1 (abs (x), z) for z in (z0, z1)]
			parts.add ('Hull', SW (hl.tube ([(s * x, ys[0] - 0.01, z0), (s * x, ys[0] + 0.07, z0 + 0.03), (s * x, ys[1] + 0.07, z1 - 0.03), (s * x, ys[1] - 0.01, z1)], 0.013, 6), 'yellow'))


# ----------------------------------------------------------------------
# the bay and the radiator

def bay (skins, parts):
	B = H['bay']
	z0, z1 = B['z']; w = B['halfWidth']; fl = B['floor']; hx = B['hingeX']
	# the doors: the crown's skin between the hinge lines (they follow the body's curve)
	door = cut1 (skins, 'top', 'BayDoor', (0, 0, 0), (1, 0, 0), (0, 0, 1), rect_xz (-0.1, hx, z0, z1), (0, 1, 0), 'baydoor', 4.0)
	sl = float (np.array (door.v)[:, 1].min ()) - 0.035      # (the sill: just under the door's edge)
	m = hl.Mesh ()
	def quad (a, b, c, d, ch, O, U, V):
		q = hl.Mesh (); q.add_f ([q.add_v (p) for p in (a, b, c, d)], ch, ch)
		q.uv_planar (O, U, V); m.extend (hl.orient (q, (0, 0.5, 0.4), inward=True))
	# (the liner, seen from inside)
	quad ((-w, fl, z0), (w, fl, z0), (w, fl, z1), (-w, fl, z1), 'bayfloor', (0, fl, z1), (1, 0, 0), (0, 0, -1))
	quad ((w, fl, z0), (w, sl, z0), (w, sl, z1), (w, fl, z1), 'baywall', (w, sl, z1), (0, -1, 0), (0, 0, -1))
	quad ((-w, sl, z1), (w, sl, z1), (w, fl, z1), (-w, fl, z1), 'bayfwd', (0, sl, z1), (1, 0, 0), (0, -1, 0))
	quad ((-w, fl, z0), (w, fl, z0), (w, sl, z0), (-w, sl, z0), 'bayaft', (0, sl, z0), (1, 0, 0), (0, -1, 0))
	lw = m.select (lambda t: t == 'baywall').mirrored_x ()
	m.extend (lw)
	# the sills from the walls out to the door hinges, and the bulkheads' tops up to the doors' underside
	for s in (1, -1):
		q = hl.Mesh (); q.add_f ([q.add_v (p) for p in ((s * w, sl, z0), (s * hx, sl, z0), (s * hx, sl, z1), (s * w, sl, z1))], 'sill', 'baysill')
		q.uv_planar ((w, sl, z1), (s, 0, 0), (0, 0, -1))
		m.extend (hl.face_dir (q, (0, 1, 0)))
	for z, fz in ((z1, -1), (z0, 1)):
		A = edge_line (door, 2, z, 0)
		q = hl.curtain (A, [(0, sl, z), (hx, sl, z)], 0, 'arch').chart ('bayfwd' if fz < 0 else 'bayaft')
		q.uv_planar ((0, sl, z), (1, 0, 0), (0, -1, 0))
		m.extend (both (hl.face_dir (q, (0, 0, fz))))
	A = edge_line (door, 0, hx, 2)
	m.extend (both (hl.face_dir (hl.curtain (A, [(hx, sl, z0), (hx, sl, z1)], 2, 'sillwall'), (-1, 0, 0)).chart ('baysill').uv_planar ((hx, sl, z1), (0, 1, 0), (0, 0, -1))))
	parts.add ('Bay', m, crease=20)
	# frames: ribs on the walls and the floor
	n = B['frames']
	ribs = hl.Mesh ()
	for i in range (1, n):
		z = z1 + (z0 - z1) * i / n
		for s in (1, -1): ribs.extend (hl.box ((s * (w - 0.025), 0.5 * (fl + sl), z), (0.05, sl - fl, 0.07)))
		ribs.extend (hl.box ((0, fl + 0.02, z), (2 * w, 0.04, 0.07)))
	parts.add ('Bay', SW (ribs, 'foilrib'))
	# longeron fittings: payload trunnion latches on the sills, a keel fitting line on the floor
	fit = hl.Mesh ()
	for i in range (n):
		z = z1 + (z0 - z1) * (i + 0.5) / n
		for s in (1, -1):
			fit.extend (hl.box ((s * (w - 0.06), sl - 0.1, z), (0.12, 0.08, 0.22)))
			fit.extend (hl.tube ([(s * (w - 0.09), sl - 0.05, z - 0.07), (s * (w - 0.09), sl - 0.05, z + 0.07)], 0.035, 8))
		if i % 2 == 0: fit.extend (hl.box ((0, fl + 0.05, z), (0.16, 0.06, 0.3)))
	parts.add ('Bay', SW (fit, 'steel'))
	# the forward bulkhead: floodlights and a handrail (the airlock hatch is painted)
	det = hl.Mesh ()
	for s in (1, -1):
		det.extend (SW (hl.box ((s * 0.78, sl - 0.3, z1 - 0.05), (0.16, 0.1, 0.1)), 'white'))
		det.extend (SW (hl.plate (hl.rrect (0.13, 0.07, 0.01, 1), (s * 0.78, sl - 0.3, z1 - 0.101), (1, 0, 0), (0, 1, 0)).flipped (), 'lamp'))
		det.extend (SW (hl.tube ([(s * 0.55, 0.9, z1), (s * 0.55, 0.9, z1 - 0.08), (s * 0.55, 0.1, z1 - 0.08), (s * 0.55, 0.1, z1)], 0.014, 6), 'yellow'))
	parts.add ('Bay', det)
	# the doors: skin, a foil-lined inside, hinge knuckles on the sill
	t = B['doorThickness']
	dR = slab (door.copy ().chart ('hullT'), t, 'white', keep_in='doorin')
	parts.add ('BayDoorR', dR); parts.add ('BayDoorL', dR.mirrored_x ())
	hy = float (bd.top1 (hx, 0.5 * (z0 + z1)))
	hinge = hl.Mesh ()
	for i in range (n):
		z = z1 + (z0 - z1) * (i + 0.5) / n
		for s in (1, -1): hinge.extend (hl.tube ([(s * (hx + 0.012), hy - 0.03, z - 0.1), (s * (hx + 0.012), hy - 0.03, z + 0.1)], 0.026, 8))
	parts.add ('Bay', SW (hinge, 'steel'))
	return hy


def radiator (skins, parts):
	"""two flat panels stowed as the aft deck's skin between the engine swellings, hinged on the spine"""
	R = H['radiator']; t = R['thickness']
	r0, r1 = R['z']; x0, x1 = R['x']
	radp = cut1 (skins, 'top', 'Radiator', (0, 0, 0), (1, 0, 0), (0, 0, 1), rect_xz (x0, x1, r0, r1), (0, 1, 0), 'radiator', 4.0)
	Vp = np.array (radp.v)
	dev = float (np.abs (Vp[:, 1] - bd.aft_deck (Vp[:, 2])).max ())
	if dev > 0.015: print ('  radiator: its skin leaves the deck\'s plane by %.0f mm (make it narrower or shorter)' % (dev * 1000))
	sl = H['body']['cabin']['aftSlope']
	ax = v3 ((0, sl, 1.0)); ax /= np.linalg.norm (ax)           # (along the deck, forward)
	dn = v3 ((0, -1.0, sl)); dn /= np.linalg.norm (dn)          # (into the deck)
	def deck (x, z, d=0.0): return v3 ((x, float (bd.aft_deck (z)), z)) + dn * d
	top = radp.copy ().chart ('radT')
	pan = hl.thicken (top, t, ch_in='radB')
	nf = len (top.f)
	for k in range (2 * nf, len (pan.f)):
		pan.ch[k] = 'sw_radedge'
		for i in pan.f[k]: pan.uv[i] = (0.03, 0.03)
	# the fluid headers: a manifold tube along the root, a return manifold along the outer edge
	hd = hl.Mesh ()
	hd.extend (hl.tube ([deck (x0 + 0.06, r0 + 0.08, t + 0.012), deck (x0 + 0.06, r1 - 0.08, t + 0.012)], 0.028, 8))
	hd.extend (hl.tube ([deck (x1 - 0.09, r0 + 0.08, t + 0.01), deck (x1 - 0.09, r1 - 0.08, t + 0.01)], 0.022, 8))
	pan.extend (SW (hd, 'alu'))
	parts.add ('RadiatorR', pan); parts.add ('RadiatorL', pan.mirrored_x ())
	# the bed under the stowed panels, its rim, the hinge line's knuckles and the flex lines to the headers
	bd_ = t + 0.05
	bed = hl.Mesh (); bed.add_f ([bed.add_v (p) for p in (deck (-x1, r0, bd_), deck (x1, r0, bd_), deck (x1, r1, bd_), deck (-x1, r1, bd_))], 'bed', 'radbed')
	bed.uv_planar (deck (0, r1, bd_), (1, 0, 0), -ax)
	parts.add ('Hull', hl.face_dir (bed, (0, 1, 0)))
	loops = hl.rim_loops (radp)
	parts.add ('Hull', SW (both (hl.wall (loops, dn * bd_, inward=True)), 'frame'))
	kn = hl.Mesh ()
	for i in range (4):
		z = r1 + (r0 - r1) * (i + 0.5) / 4
		for s in (1, -1):
			kn.extend (hl.tube ([deck (s * x0, z - 0.14, 0.03), deck (s * x0, z + 0.14, 0.03)], 0.032, 8))
			kn.extend (hl.tube ([deck (s * (x0 + 0.06), z + 0.3, t + 0.012), deck (s * (x0 + 0.12), z + 0.36, bd_ - 0.02), deck (s * (x0 + 0.26), z + 0.36, bd_ - 0.015)], 0.014, 6))
	parts.add ('Hull', SW (kn, 'steel'))
	zm = 0.5 * (r0 + r1)
	return {'ref': [float (c) for c in deck (x0, zm, 0.03)], 'axis': [float (c) for c in ax], 'area': 2 * (x1 - x0) * (r1 - r0) / abs (ax[2])}


# ----------------------------------------------------------------------
# control surfaces (cut out of the body's skins) and the fins

def control (skins, parts, name, chart, xa, xb, half=0):
	"""the surface behind the hinge line between the spans xa, xb, cut out of the skins; the body gets the
	cove's walls. half 0: the whole section, a list of (+1, name), (-1, name): its upper and lower halves
	(a split brake). Returns the pieces as {part name: mesh} (the right side's)"""
	hz = H['body']['hingeZ']; gap = H['surfaces']['gap']; sg = 0.012
	pt = cut1 (skins, 'top', name, (0, 0, 0), (1, 0, 0), (0, 0, 1), rect_xz (xa, xb, TE - 1, hz), (0, 1, 0), 'surface', 4.0)
	pb = cut1 (skins, 'bot', name, (0, 0, 0), (1, 0, 0), (0, 0, 1), rect_xz (xa, xb, TE - 1, hz), (0, -1, 0), 'surface', 4.0, record=False)
	cut1 (skins, 'base', name, (0, 0, TE), (1, 0, 0), (0, 1, 0), [(xa, -5), (xb, -5), (xb, 5), (xa, 5)], (0, 0, -1), 'surface', 0.1, record=False)
	# the cove: the wall on the hinge line and the two ribs at the surface's ends
	cove = hl.Mesh ()
	cove.extend (hl.face_dir (hl.curtain (edge_line (pt, 2, hz, 0), edge_line (pb, 2, hz, 0), 0), (0, 0, -1)))
	for x, fx in ((xa, 1), (xb, -1)):
		cove.extend (hl.face_dir (hl.curtain (edge_line (pt, 0, x, 2), edge_line (pb, 0, x, 2), 2), (fx, 0, 0)))
	parts.add ('Hull', both (SW (cove, 'edge')))
	# the surface itself: the skins trimmed by the gaps
	def trim (m):
		m, _ = hl.clip (m, (0, 0, hz - gap), (0, 0, -1))
		m, _ = hl.clip (m, (xa + sg, 0, 0), (1, 0, 0))
		m, _ = hl.clip (m, (xb - sg, 0, 0), (-1, 0, 0))
		return m
	pt, pb = trim (pt).chart (chart + 'T'), trim (pb).chart (chart + 'B')
	zf = hz - gap
	def shell (upper, lower, bull):
		"""the closed surface between an upper and a lower sheet (meshes); bull: a rounded nose"""
		m = hl.Mesh ().extend (upper).extend (lower)
		w = hl.Mesh ()
		A, Bq = edge_line (upper, 2, zf, 0), edge_line (lower, 2, zf, 0)
		if bull:
			xs = np.unique (np.round (np.concatenate ((A[:, 0], Bq[:, 0])), 7))
			ya = np.interp (xs, A[:, 0], A[:, 1]); yb = np.interp (xs, Bq[:, 0], Bq[:, 1])
			M = np.stack ((xs, 0.5 * (ya + yb), zf + 0.3 * (ya - yb)), 1)
			w.extend (hl.face_dir (hl.curtain (A, M, 0), (0, 0.5, 1))).extend (hl.face_dir (hl.curtain (M, Bq, 0), (0, -0.5, 1)))
			for i, fx in ((0, -1), (-1, 1)):
				q = hl.Mesh (); q.add_f ([q.add_v (p) for p in ((xs[i], ya[i], zf), M[i], (xs[i], yb[i], zf))], 'wall')
				w.extend (hl.face_dir (q, (fx, 0, 0)))
		else: w.extend (hl.face_dir (hl.curtain (A, Bq, 0), (0, 0, 1)))
		w.extend (hl.face_dir (hl.curtain (edge_line (upper, 2, TE, 0), edge_line (lower, 2, TE, 0), 0), (0, 0, -1)))
		for x, fx in ((xa + sg, -1), (xb - sg, 1)):
			w.extend (hl.face_dir (hl.curtain (edge_line (upper, 0, x, 2), edge_line (lower, 0, x, 2), 2), (fx, 0, 0)))
		return m.extend (SW (w, 'edge'))
	if not half:
		parts.add (name + 'R', shell (pt, pb, True)); parts.add (name + 'L', shell (pt, pb, True).mirrored_x ())
		return
	def mid (y, up):
		q = hl.Mesh (); q.add_f ([q.add_v (p) for p in ((xa + sg, y, TE), (xb - sg, y, TE), (xb - sg, y, zf), (xa + sg, y, zf))], 'in')
		return SW (hl.face_dir (q, (0, up, 0)), 'edge')
	for sgn, nm in half:
		m = shell (pt, mid (YLE + 0.006, -1), False) if sgn > 0 else shell (mid (YLE - 0.006, 1), pb, False)
		parts.add (nm + 'R', m); parts.add (nm + 'L', m.mirrored_x ())

def surfaces (skins, parts):
	S = H['surfaces']
	control (skins, parts, 'Elevon', 'elev', S['elevon'][0], S['elevon'][1])
	control (skins, parts, 'Brake', 'brk', S['brake'][0], S['brake'][1], half=((1, 'BrakeUp'), (-1, 'BrakeDown')))

def fin_geom ():
	"""(the fin's thickness direction, its hinge line's foot and direction)"""
	F = H['fin']; fr, ft = F['root'], F['tip']
	cant = v3 ((ft['le'][0] - fr['le'][0], ft['le'][1] - fr['le'][1], 0))
	nrm = v3 ((cant[1], -cant[0], 0.0)); nrm /= np.linalg.norm (nrm)   # (outboard)
	h0 = v3 (fr['le']) + (0, 0, -(fr['chord'] - F['rudderChord'])); h1 = v3 (ft['le']) + (0, 0, -(ft['chord'] - F['rudderChord']))
	ax = (h1 - h0) / np.linalg.norm (h1 - h0)
	return nrm, h0, ax

def fins (parts):
	F = H['fin']
	fr, ft = F['root'], F['tip']
	nrm, _, _ = fin_geom ()
	rc = F['rudderChord']
	secs = []
	for i in range (5):
		f = i / 4
		le = v3 (fr['le']) + f * (v3 (ft['le']) - v3 (fr['le'])); ch = fr['chord'] + f * (ft['chord'] - fr['chord']); th = fr['t'] + f * (ft['t'] - fr['t'])
		secs.append ({'pos': le, 'chord': ch, 't': th, 'up': tuple (nrm), 'fh': (ch - rc - 0.025) / ch, 'nose': 0.12, 'aft': 0.5, 'te': 0.2, 'span': f, 'kn': 12})
	fin = hl.wing (secs, 'fin')
	fin = orient_parts (fin, lambda tg: tg[1] in ('base', 'end') and tg[1])
	# (the outboard face is the section's upper side)
	fin.chart ('finO', lambda tg: tg[1] in ('top', 'le')); fin.chart ('finI', lambda tg: tg[1] == 'bot')
	fin = hl.Mesh ().extend (fin.select (lambda tg: tg[1] not in ('base', 'end'))).extend (SW (fin.select (lambda tg: tg[1] in ('base', 'end')), 'edge'))
	parts.add ('FinR', fin, crease=60); parts.add ('FinL', fin.mirrored_x (), crease=60)
	rings, prs = [], []
	for f in (0.0, 1.0):
		le = v3 (fr['le']) + f * (v3 (ft['le']) - v3 (fr['le'])); ch = fr['chord'] + f * (ft['chord'] - fr['chord']); th = fr['t'] + f * (ft['t'] - fr['t'])
		fh = (ch - rc) / ch
		h0 = 0.5 * th * (1.0 + (0.2 - 1.0) * (fh - 0.5) / 0.5) - 0.003; h1 = 0.5 * th * 0.2
		pts = [(ch, h1, 1.0), (ch - rc, h0, fh), (ch - rc - 0.6 * h0, 0, fh), (ch - rc, -h0, -fh), (ch, -h1, -1.0)]
		rings.append ([(le + v3 ((0, 0, -1)) * c + nrm * y, s) for c, y, s in pts]); prs.append ([(s, f) for c, y, s in pts])
	m = hl.sweep (rings, closed=True, cap0='end', cap1='end', tagf=lambda a, b, i, j: ('top', 'nose', 'nose', 'bot', 'base')[j], prs=prs)
	m = hl.orient (m)
	rud = hl.Mesh ().extend (m.select (lambda tg: tg == 'top').chart ('rudO')).extend (m.select (lambda tg: tg == 'bot').chart ('rudI'))
	rud.extend (SW (m.select (lambda tg: tg in ('nose', 'base', 'end')), 'edge'))
	parts.add ('RudderR', rud); parts.add ('RudderL', rud.mirrored_x ())
	# navigation lights at the fin tips' leading edges, a strobe on top
	tipc = v3 (ft['le'])
	for s, col in ((1, 'navgreen'), (-1, 'navred')):
		p = v3 ((s * tipc[0], tipc[1] - 0.12, tipc[2] + 0.015))
		parts.add ('FinR' if s > 0 else 'FinL', SW (hl.orient (hl.lathe ([(0.035, -0.05), (0.04, 0.0), (0.03, 0.035), (0.0, 0.05)], 10, p, 'z')), col))
		q = v3 ((s * (tipc[0] + 0.0), tipc[1] + 0.01, tipc[2] - 0.6))
		parts.add ('FinR' if s > 0 else 'FinL', SW (hl.orient (hl.lathe ([(0.03, -0.02), (0.032, 0.02), (0.02, 0.045), (0.0, 0.055)], 10, q, 'y')), 'lamp'))
		HARD.setdefault ('lights', []).append ({'name': 'Nav' + ('Green' if s > 0 else 'Red'), 'pos': [float (x) for x in p + (0, 0, 0.05)], 'colour': 'green' if s > 0 else 'red'})
		HARD['lights'].append ({'name': 'Strobe' + ('R' if s > 0 else 'L'), 'pos': [float (x) for x in q + (0, 0.06, 0)], 'colour': 'white', 'strobe': True})


# ----------------------------------------------------------------------
# engines: the swellings are the body's; behind its trailing edge a short boat-tail, the close-out, the bell

def bell_profile (E, n=18):
	zt, rt, ze, re = E['throatZ'], E['throatR'], E['exitZ'], E['exitR']
	out = []
	for i in range (n + 1):
		t = i / n
		out.append ((rt + (re - rt) * (0.8 * (2 * t - t * t) ** 0.9 + 0.2 * t), zt + (ze - zt) * t))
	return out

def engines (parts):
	E = H['engines']; PD = H['body']['pod']
	c = v3 ((PD['x'], PD['y'], 0)); R = float (bd.pod_r (TE)); rc = E['closeOut']
	hull = hl.Mesh (); bell = hl.Mesh ()
	prof = [(R, TE + 0.03), (R, TE - 0.04), (R * 0.985, TE - 0.12), (R * 0.94, TE - 0.2)]
	f = hl.orient (hl.lathe (prof, 48, c, 'z', 'fair'), c + (0, 0, TE)).chart ('fair')
	prof2 = [(R * 0.94, TE - 0.2), (R * 0.9, TE - 0.25), (0.62, TE - 0.27), (0.5, TE - 0.17), (rc, TE - 0.13)]
	co = hl.lathe (prof2, 48, c, 'z', 'close').flipped ()
	co = hl.face_dir (co, (0, 0, -1)).chart ('fairend')
	hull.extend (f).extend (co)
	# the nozzle: a tube-wall bell with stiffening bands, a coolant manifold at the lip and its feed lines
	bp = bell_profile (E)
	b = hl.orient (hl.lathe (bp, 48, c, 'z', 'bell'), c + (0, 0, 0.5 * (E['throatZ'] + E['exitZ']))).chart ('bell')
	bell.extend (hl.thicken (b, 0.022, ch_in='bellI', ch_edge=None))
	for k in range (len (bell.f)):
		if bell.ch[k] is None:
			bell.ch[k] = 'sw_nozmetal'
			for i in bell.f[k]: bell.uv[i] = (0.03, 0.03)
	def r_at (z): return float (np.interp (-z, [-p[1] for p in bp], [p[0] for p in bp]))
	bands = hl.Mesh ()
	for z in E['bands']:
		r = r_at (z); w = 0.022 if z != E['bands'][-1] else 0.035
		h = 0.028 if z != E['bands'][-1] else 0.04
		bands.extend (hl.orient (hl.lathe ([(r_at (z + w) + 0.004, z + w), (r_at (z + w) + h, z + w * 0.8), (r_at (z - w) + h, z - w * 0.8), (r_at (z - w) + 0.004, z - w)], 48, c, 'z'), c + (0, 0, z)))
	# (the chamber and the neck up into the close-out)
	bands.extend (hl.orient (hl.lathe ([(rc, TE - 0.07), (rc, TE - 0.17), (E['throatR'] + 0.03, E['throatZ'])], 24, c, 'z'), c + (0, 0, TE - 0.17)))
	for a in (35, 215):
		ca, sa = math.cos (math.radians (a)), math.sin (math.radians (a))
		zs = np.linspace (TE - 0.2, E['exitZ'] + 0.12, 5)
		path = [c + ((max (r_at (z), 0.3) + 0.055) * ca, (max (r_at (z), 0.3) + 0.055) * sa, z) for z in zs]
		bands.extend (hl.tube (path, 0.022, 6))
	bell.extend (SW (bands, 'nozmetal'))
	# the throat, seen up the bell
	th = hl.fan ([c + (E['throatR'] * math.cos (2 * math.pi * i / 16), E['throatR'] * math.sin (2 * math.pi * i / 16), E['throatZ'] + 0.01) for i in range (16)], (0, 0, -1))
	bell.extend (SW (th, 'soot'))
	parts.add ('Hull', both (hull))
	parts.add ('EngineBells', both (bell), crease=50)
	HARD['main'] = [{'name': 'Main' + n, 'pos': [s * PD['x'], PD['y'], E['exitZ']], 'dir': [0, 0, -1], 'exitRadius': E['exitR']} for s, n in ((1, 'R'), (-1, 'L'))]


# ----------------------------------------------------------------------
# the nose: two clamshell petals (the nose cap's right and left half) over the docking port

def nose (parts, petals, zs, rt, rb):
	N = H['nose']
	D = N['dock']; dp = v3 (D['pos']); zb = D['base']
	t = N['petalThickness']
	# (the petals part on the centre plane and swing out sideways about the chine's ends: clear of the
	# ground, of the view ahead and of the other ship)
	pr = slab (hl.Mesh ().extend (petals[0]).extend (petals[1]), t, 'rccin')
	parts.add ('NoseRight', pr); parts.add ('NoseLeft', pr.mirrored_x ())
	# the bulkhead behind the petals and the docking port on it (an IDSS-style ring: soft-capture ring
	# with three guide petals, the hatch down the tunnel)
	bk = hl.curtain (ring_of (zs, rt, zb), ring_of (zs, rb, zb), 0, 'bulk').chart ('bulk')
	bk.uv_planar ((0, dp[1], zb), (1, 0, 0), (0, -1, 0))
	parts.add ('Hull', both (hl.face_dir (bk, (0, 0, 1))))
	ro, ri = D['ringOuter'], D['ringInner']
	zf = dp[2]
	prof = [(ro + 0.07, zb), (ro + 0.07, zb + 0.16), (ro, zb + 0.22), (ro, zf), (ri, zf), (ri, zb + 0.06), (0.0, zb + 0.06)]
	dk = hl.lathe (prof, 36, (dp[0], dp[1], 0), 'z', 'dock')
	dk = hl.orient (dk.select (lambda tg: tg[1] < 3), (dp[0], dp[1], zb + 0.2)).extend (hl.face_dir (dk.select (lambda tg: tg[1] == 3), (0, 0, 1))) \
		.extend (hl.orient (dk.select (lambda tg: tg[1] == 4), (dp[0], dp[1], zb + 0.2), inward=True)).extend (hl.face_dir (dk.select (lambda tg: tg[1] == 5), (0, 0, 1)))
	dk.chart ('dock', lambda tg: tg[1] != 5); dk.chart ('dockhatch', lambda tg: tg[1] == 5)
	# (the hatch's chart: its own plane)
	for k, tg in enumerate (dk.tag):
		if tg[1] == 5:
			for i in dk.f[k]: dk.uv[i] = (dk.v[i][0] - dp[0], -(dk.v[i][1] - dp[1]))
	parts.add ('Dock', dk)
	pet = hl.Mesh ()
	for a in (90, 210, 330):
		ca, sa = math.cos (math.radians (a)), math.sin (math.radians (a))
		rad = v3 ((ca, sa, 0)); tan = v3 ((-sa, ca, 0))
		lean = rad * -0.5 + v3 ((0, 0, 0.87))
		O = dp + rad * (ri + 0.03)
		poly = [(-0.17, 0.0), (0.17, 0.0), (0.09, 0.2), (-0.09, 0.2)]
		pet.extend (hl.prism (poly, O - np.cross (tan, lean) * 0.008, tan, lean, 0.016))
	parts.add ('Dock', SW (pet, 'alu'))
	HARD['dock'] = {'pos': [float (x) for x in dp], 'dir': D['dir'], 'up': D['up']}
	# the docking light beside the ring
	lp = v3 ((0.5, dp[1] + 0.42, zb))
	HARD.setdefault ('lights', []).append ({'name': 'Docking', 'pos': [float (lp[0]), float (lp[1]), zb + 0.05], 'dir': [0, 0, 1], 'colour': 'white'})
	parts.add ('Hull', SW (hl.orient (hl.lathe ([(0.045, zb), (0.045, zb + 0.05), (0.036, zb + 0.06)], 10, (lp[0], lp[1], 0), 'z')), 'white'))
	parts.add ('Hull', SW (hl.fan ([(lp[0] + 0.036 * math.cos (i * math.pi / 5), lp[1] + 0.036 * math.sin (i * math.pi / 5), zb + 0.06) for i in range (10)], (0, 0, 1)), 'lamp'))


# ----------------------------------------------------------------------
# openings in the skins: wells, doors, ports

def gear_wells (skins, parts):
	G = H['gear']
	# the nose well: two doors hinged along its sides (modelled open)
	w = G['nose']['well']
	poly = [(w['x'][0], w['z'][0]), (w['x'][1], w['z'][0]), (w['x'][1], w['z'][1]), (w['x'][0], w['z'][1])]
	ck = cut1 (skins, 'bot', 'GearWellNose', (0, 0, 0), (1, 0, 0), (0, 0, 1), poly, (0, -1, 0), 'geardoor', 3.0)
	a = next (c for c in H['anims']['gear'] if c['parts'] == ['GearDoorNoseR'])
	d = hl.rotate (door_panel (ck, 0.03), a['ref'], a['axis'], -a['angle'])
	parts.add ('GearDoorNoseR', d); parts.add ('GearDoorNoseL', d.mirrored_x ())
	loops = hl.rim_loops (both (ck))
	parts.add ('Hull', SW (hl.wall (loops, (0, 0.5, 0), inward=True, level=(1, w['top'])), 'primer'))
	for L in loops: parts.add ('Hull', SW (hl.fan (L * (1, 0, 1) + (0, w['top'], 0), (0, -1, 0)), 'primer'))
	# the main wells: across the body's belly and the wing's underside; the body's door hangs from its
	# inboard edge, the wing's is carried by the leg
	w = G['main']['well']
	sp = w['split']
	polyB = [(w['x'][0], w['z'][0]), (sp, w['z'][0]), (sp, w['z'][1]), (w['x'][0], w['z'][1])]
	polyW = [(sp, w['z'][0]), (w['x'][1], w['z'][0]), (w['x'][1], w['z'][1]), (sp, w['z'][1])]
	ckb = cut1 (skins, 'bot', 'GearWellMainBody', (0, 0, 0), (1, 0, 0), (0, 0, 1), polyB, (0, -1, 0), 'geardoor', 3.0)
	ckw = cut1 (skins, 'bot', 'GearWellMainWing', (0, 0, 0), (1, 0, 0), (0, 0, 1), polyW, (0, -1, 0), 'geardoor', 3.0)
	half = 0.5 * (w['x'][0] + sp)
	dout, din = hl.clip (ckb, (half, 0, 0), (1, 0, 0))
	for nm, pc in (('GearDoorMainInR', din), ('GearDoorMainOutR', dout)):
		a = next (c for c in H['anims']['gear'] if c['parts'] == [nm])
		d = hl.rotate (door_panel (pc, 0.035), a['ref'], a['axis'], -a['angle'])
		parts.add (nm, d); parts.add (mirror_name (nm), d.mirrored_x ())
	for ck, top in ((ckb, w['topBody']), (ckw, w['topWing'])):
		loops = hl.rim_loops (ck)
		for L in loops:
			wl = SW (hl.wall ([L], (0, 0.3, 0), inward=True, level=(1, top)), 'primer')
			cap = SW (hl.fan (L * (1, 0, 1) + (0, top, 0), (0, -1, 0)), 'primer')
			parts.add ('Hull', both (wl)); parts.add ('Hull', both (cap))
	# (the leg's door: the wing's piece outboard of the body's door, less the opening the leg stands in)
	legdoor, _ = hl.clip (ckw, (G['main']['pivot'][0] - 0.2, 0, 0), (-1, 0, 0))
	return legdoor


def hover (skins, parts):
	Hv = H['hover']
	HARD['hover'] = []
	for d in Hv['doors']:
		p = v3 (d['pos'])
		if p[0] < 0: continue
		sx, sz = d['size']
		poly = [(p[0] - sx / 2, p[2] - sz / 2), (p[0] + sx / 2, p[2] - sz / 2), (p[0] + sx / 2, p[2] + sz / 2), (p[0] - sx / 2, p[2] + sz / 2)]
		ck = cut1 (skins, 'bot', d['name'], (0, 0, 0), (1, 0, 0), (0, 0, 1), poly, (0, -1, 0), 'hoverdoor', 3.0)
		centre = p[0] == 0
		if centre:
			parts.add (d['name'] + 'DoorR', slab (ck, 0.03, 'primer')); parts.add (d['name'] + 'DoorL', slab (ck, 0.03, 'primer').mirrored_x ())
			full = both (ck)
		else:
			a, b = hl.clip (ck, (p[0], 0, 0), (1, 0, 0))
			parts.add (d['name'] + 'DoorR', slab (a, 0.03, 'primer')); parts.add (d['name'] + 'DoorL', slab (b, 0.03, 'primer'))
			ml = mirror_name (d['name'])
			parts.add (ml + 'DoorL', slab (a, 0.03, 'primer').mirrored_x ()); parts.add (ml + 'DoorR', slab (b, 0.03, 'primer').mirrored_x ())
			full = ck
		loops = hl.rim_loops (full)
		ylo = min (float (L[:, 1].min ()) for L in loops)
		duct = hl.Mesh ()
		duct.extend (SW (hl.wall (loops, (0, Hv['depth'], 0), inward=True, level=(1, ylo + Hv['depth'])), 'duct'))
		for L in loops: duct.extend (SW (hl.fan (L * (1, 0, 1) + (0, ylo + Hv['depth'], 0), (0, -1, 0)), 'duct'))
		# (the nozzle up in the duct)
		r = Hv['nozzleR']
		nz = hl.lathe ([(r, ylo + 0.06), (r * 0.9, ylo + 0.2), (r * 0.62, ylo + 0.36), (r * 0.36, ylo + 0.46)], 20, (p[0], 0, p[2]), 'y')
		duct.extend (SW (hl.orient (nz, (p[0], ylo + 0.2, p[2]), inward=True), 'nozmetal'))
		duct.extend (SW (hl.orient (nz, (p[0], ylo + 0.2, p[2])), 'nozmetal'))
		duct.extend (SW (hl.fan ([(p[0] + r * 0.36 * math.cos (2 * math.pi * i / 12), ylo + 0.46, p[2] + r * 0.36 * math.sin (2 * math.pi * i / 12)) for i in range (12)], (0, -1, 0)), 'soot'))
		parts.add ('Hull', duct if centre else both (duct))
		for s in ((1,) if centre else (1, -1)):
			HARD['hover'].append ({'name': d['name'] if s > 0 else mirror_name (d['name']), 'pos': [s * float (p[0]), float (ylo + 0.06), float (p[2])], 'dir': [0, -1, 0], 'exitRadius': r})


def retro (skins, parts):
	R = H['retro']; p = v3 (R['pos'])
	pos, n, _ = hl.nearest (skins['bot'], [p])[0]
	sz, sy = R['size']
	poly = hl.rrect (sz, sy, 0.05, 3)
	ck = cut1 (skins, 'bot', 'RetroPort', pos, (0, 0, 1), (0, 1, 0), poly, (1, 0, 0), 'retro', 0.3)
	cov = slab (ck, 0.025, 'primer')
	parts.add ('RetroCoverR', cov); parts.add ('RetroCoverL', cov.mirrored_x ())
	loops = hl.rim_loops (ck)
	inw = v3 ((-0.3, 0, -0.04))
	rc = hl.Mesh ()
	rc.extend (SW (hl.wall (loops, inw, inward=True, taper=0.8), 'duct'))
	for L in loops: rc.extend (SW (hl.fan (L.mean (0) + (L - L.mean (0)) * 0.8 + inw, (1, 0, 0)), 'duct'))
	d = v3 (R['dir']); d /= np.linalg.norm (d)
	U, V, Wd = hl.frame (d)
	r = R['nozzleR']
	exitp = pos + v3 ((-0.05, 0, 0.02))
	nz = hl.lathe ([(r * 0.4, -0.3), (r * 0.7, -0.18), (r * 0.92, -0.07), (r, 0.0)], 16, (0, 0, 0), 'z')
	nz = hl.align (nz, exitp, U, V, Wd)
	rc.extend (SW (hl.orient (nz, exitp - d * 0.1, inward=True), 'nozmetal')).extend (SW (hl.orient (nz, exitp - d * 0.1), 'nozmetal'))
	rc.extend (SW (hl.fan ([exitp - d * 0.3 + r * 0.4 * (math.cos (2 * math.pi * i / 10) * U + math.sin (2 * math.pi * i / 10) * V) for i in range (10)], d), 'soot'))
	parts.add ('Hull', both (rc))
	HARD['retro'] = [{'name': 'Retro' + nm, 'pos': [s * float (exitp[0]), float (exitp[1]), float (exitp[2])], 'dir': [s * float (d[0]), float (d[1]), float (d[2])], 'exitRadius': r} for s, nm in ((1, 'R'), (-1, 'L'))]


def rcs (skins, parts):
	R = H['rcs']; r = R['r']
	cups = hl.Mesh ()
	HARD['rcs'] = []
	for th in R['thrusters']:
		d = v3 (th['dir']); d /= np.linalg.norm (d)
		best = None
		for k in ('top', 'bot', 'base'):
			q, n, _ = hl.nearest (skins[k], [th['pos']])[0]
			dist = np.linalg.norm (q - v3 (th['pos']))
			if n @ d > 0.2 and (best is None or dist < best[0]): best = (dist, q, k)
		if best is None: raise SystemExit ('RCS %s: no skin faces its exhaust near %s' % (th['name'], th['pos']))
		_, pos, k = best
		U, V, W = hl.frame (d)
		sk = {k: skins[k]}
		ck = cutter (sk, 'RCS_' + th['name'], pos, U, V, hl.ngon (r, 12), d, 'rcs', 0.15)
		skins[k] = sk[k]
		loops = hl.rim_loops (ck)
		depth = R['depth'] if k == 'base' else min (R['depth'], 0.4 * (bd.top1 (abs (pos[0]), pos[2]) - bd.bottom1 (abs (pos[0]), pos[2])))
		for L in loops:
			c = L.mean (0)
			# (the bell's lip standing a little proud is left out: the cup runs in from the skin)
			cups.extend (hl.wall ([L], -d * depth - (c - pos) * 0.0, inward=True, taper=0.42))
			cups.extend (hl.fan (c + (L - c) * 0.42 - d * depth, d))
		for s, sfx in (((1, ''),) if abs (th['pos'][0]) < 1e-6 else ((1, 'R'), (-1, 'L'))):
			HARD['rcs'].append ({'name': th['name'] + sfx, 'pos': [s * float (pos[0]), float (pos[1]), float (pos[2])], 'dir': [s * float (d[0]), float (d[1]), float (d[2])]})
	parts.add ('Hull', SW (both (cups), 'rcs'))


def trackers (skins, parts):
	"""two star tracker apertures ahead of the windscreen, and blade antennas on the spine"""
	cups = hl.Mesh ()
	HARD['sensors'] = []
	for nm, p in (('StarTrackerR', (0.42, 0.9, 7.95)),):
		pos, n, _ = hl.nearest (skins['top'], [p])[0]
		U, V, W = hl.frame (n)
		ck = cut1 (skins, 'top', nm, pos, U, V, hl.ngon (0.055, 12), n, 'port', 0.15)
		for L in hl.rim_loops (ck):
			c = L.mean (0)
			cups.extend (SW (hl.wall ([L], -n * 0.06, inward=True, taper=0.8), 'frame'))
			cups.extend (SW (hl.fan (c + (L - c) * 0.8 - n * 0.06, n), 'lens'))
		for s in (1, -1): HARD['sensors'].append ({'name': nm if s > 0 else mirror_name (nm), 'pos': [s * float (pos[0]), float (pos[1]), float (pos[2])], 'dir': [s * float (n[0]), float (n[1]), float (n[2])]})
	parts.add ('Hull', both (cups))
	ant = hl.Mesh ()
	for z in (4.5, 3.6):
		y = bd.top1 (0.0, z)
		poly = [(-0.13, 0.0), (0.11, 0.0), (0.02, 0.17), (-0.07, 0.17)]
		ant.extend (hl.prism (poly, (-0.009, y - 0.01, z), (0, 0, -1), (0, 1, 0), 0.018))
	parts.add ('Hull', SW (ant, 'white'))


def access_panels (skins):
	"""servicing panels: outlines for the painter (nothing is cut)"""
	for nm, k, p, size in (('AvionicsFwd', 'hull', (1.45, 0.45, 7.2), (0.7, 0.42)), ('AvionicsAft', 'hull', (1.7, 0.5, 5.35), (0.55, 0.5)),
			('RcsService', 'hull', (0.95, 0.3, 9.05), (0.3, 0.2)), ('LH2Service', 'hull', (2.05, -0.12, -3.0), (0.55, 0.3)),
			('ReactorAccess', 'hull', (2.05, 0.0, -4.9), (0.8, 0.42)), ('ShieldAccess', 'hull', (1.9, 0.9, -3.55), (0.5, 0.4)),
			('ElevonActIn', 'wing', (4.4, 0.5, -4.85), (0.3, 0.55)), ('ElevonActOut', 'wing', (6.9, 0.5, -4.85), (0.3, 0.55)),
			('GearUplock', 'wing', (3.4, 0.5, -0.6), (0.6, 0.6))):
		pos, n, _ = hl.nearest (skins[k], [p])[0]
		U, V, W = hl.frame (n, (0, 0, 1))
		record_cut (nm, pos, U, V, hl.rrect (size[0], size[1], 0.04, 3), 'panel', 0.12, n)


# ----------------------------------------------------------------------
# landing gear (modelled down)

def wheel (c, R, w, n=24):
	"""a wheel about the x axis through c: (tyre, hub)"""
	prof = [(0.0, -0.3 * w), (0.22 * R, -0.3 * w), (0.26 * R, -0.18 * w), (0.5 * R, -0.18 * w), (0.56 * R, -0.42 * w),
		(0.6 * R, -0.5 * w), (0.8 * R, -0.52 * w), (0.94 * R, -0.4 * w), (R, -0.18 * w), (R, 0.18 * w), (0.94 * R, 0.4 * w), (0.8 * R, 0.52 * w), (0.6 * R, 0.5 * w),
		(0.56 * R, 0.42 * w), (0.5 * R, 0.18 * w), (0.26 * R, 0.18 * w), (0.22 * R, 0.3 * w), (0.0, 0.3 * w)]
	m = hl.lathe (prof, n, c, 'x', 'wheel')
	m = hl.orient (m, c)
	# (the hub's dished faces look inward of the wheel's centre: turn each band by its own outward sense)
	tyre = m.select (lambda t: 4 <= t[1] <= 12).chart ('tyre')
	hub = SW (m.select (lambda t: not 4 <= t[1] <= 12), 'hub')
	return tyre, hub

def leg (g, axis, lights=False):
	A, P = v3 (g['axle']), v3 (g['pivot'])
	R, w, tr = g['wheel'], g['tyre'], g['track']
	m = hl.Mesh ()
	L = P[1] - A[1]
	ymid = A[1] + 0.42 * L
	m.extend (cyl (P + (0, 0.02, 0), (P[0], ymid, P[2]), 0.085 if not lights else 0.07, 14, 'white'))
	m.extend (cyl ((P[0], ymid + 0.03, P[2]), (P[0], ymid - 0.03, P[2]), 0.1 if not lights else 0.085, 14, 'steel'))
	m.extend (cyl ((P[0], ymid, P[2]), A + (0, 0.02, 0), 0.055 if not lights else 0.045, 12, 'chrome'))
	m.extend (cyl (A - (tr + 0.5 * w + 0.03, 0, 0), A + (tr + 0.5 * w + 0.03, 0, 0), 0.05, 10, 'steel'))
	T = v3 (axis) * (0.26 if lights else 0.36)   # (the trunnion, along the retraction's axis)
	m.extend (cyl (P - T, P + T, 0.06, 10, 'steel'))
	for s in (1, -1):
		ty, hub = wheel (A + (s * tr, 0, 0), R, w)
		m.extend (ty).extend (hub)
	# torque links behind the leg
	k = 0.05
	m.extend (SW (hl.tube ([(P[0], ymid - 0.05, P[2] - 0.08), (P[0], 0.5 * (ymid + A[1]) + 0.02, P[2] - 0.3), (P[0], A[1] + 0.06, P[2] - 0.05)], 0.022, 6), 'steel'))
	# the brace
	# the braces: an A-frame from the leg to the trunnion's ends, so that it turns with the leg
	b0 = v3 ((P[0], ymid + 0.12, P[2]))
	for s in (1, -1):
		b1 = P + s * T * 0.92
		m.extend (cyl (b0, b1, 0.03, 8, 'white'))
		m.extend (cyl (b0 + (b1 - b0) * 0.02, b0 + (b1 - b0) * 0.1, 0.04, 8, 'steel'))
	if lights:
		for s in (1, -1):
			c = v3 ((P[0] + s * 0.13, ymid + 0.3, P[2] + 0.05))
			m.extend (SW (hl.orient (hl.lathe ([(0.035, -0.06), (0.06, 0.0), (0.06, 0.03)], 12, c, 'z'), c), 'white'))
			m.extend (SW (hl.fan ([c + (0.06 * math.cos (i * math.pi / 6), 0.06 * math.sin (i * math.pi / 6), 0.03) for i in range (12)], (0, 0, 1)), 'lamp'))
			HARD.setdefault ('lights', []).append ({'name': 'Landing' + ('R' if s > 0 else 'L'), 'pos': [float (x) for x in c + (0, 0, 0.03)], 'dir': [0, 0, 1], 'colour': 'white', 'on': 'gear'})
	return m

def gear (parts, legdoor):
	G = H['gear']
	gn = G['nose']; P = gn['pivot']
	parts.add ('GearNose', leg (gn, (1, 0, 0), lights=True), crease=50)
	gm = G['main']; P = gm['pivot']
	m = leg (gm, (0, 0, 1))
	a = next (c for c in H['anims']['gear'] if c['parts'] == ['GearMainR'])
	m.extend (hl.rotate (door_panel (legdoor, 0.03), a['ref'], a['axis'], -a['angle']))
	parts.add ('GearMainR', m, crease=50); parts.add ('GearMainL', m.mirrored_x (), crease=50)
	HARD['touchdown'] = [[gn['axle'][0], gn['axle'][1] - gn['wheel'], gn['axle'][2]], [-gm['axle'][0], gm['axle'][1] - gm['wheel'], gm['axle'][2]], [gm['axle'][0], gm['axle'][1] - gm['wheel'], gm['axle'][2]]]


# ----------------------------------------------------------------------
# the cabin behind the windows (a shell with seats and a console: M4 replaces it), and the markings

def cabin (parts, top):
	z0, z1, fy = 4.0, 7.8, H['windows']['floor']
	sh = top.select (lambda t: isinstance (t, tuple) and t[0] == 'top' and z0 < t[1] < z1)
	sh, _ = hl.clip (sh, (0, fy - 0.05, 0), (0, 1, 0))
	m = hl.Mesh ().extend (SW (both (hl.offset (sh, -0.07).flipped ()), 'cabin'))
	# the floor out to the liner, and a bulkhead at each end
	def half_width (z):
		x = np.linspace (0.0, float (bd.plan (z)), 400)
		ins = bd.top (x, np.full (400, z)) - 0.07 > fy
		return float (x[ins][-1]) if ins.any () else 0.0
	zz = np.linspace (z0, z1, 24)
	edge = np.array ([(half_width (z), fy, z) for z in zz]); mid = np.array ([(0.0, fy, z) for z in zz])
	m.extend (SW (both (hl.face_dir (hl.curtain (mid, edge, 2), (0, 1, 0))), 'cabin'))
	for z, fz in ((z0 + 0.01, 1), (z1 - 0.01, -1)):
		x = np.linspace (0.0, half_width (z), 24)
		A = np.stack ((x, bd.top (x, np.full (24, z)) - 0.06, np.full (24, z)), 1); Bq = np.stack ((x, np.full (24, fy), np.full (24, z)), 1)
		m.extend (SW (both (hl.face_dir (hl.curtain (A, Bq, 0), (0, 0, fz))), 'cabin'))
	inner = hl.Mesh ()
	seats = hl.Mesh ()
	for x in (-0.36, 0.36):
		seats.extend (hl.box ((x, 0.62, 5.85), (0.5, 0.12, 0.5)))
		seats.extend (hl.rotate (hl.box ((x, 1.05, 5.58), (0.48, 0.85, 0.1)), (x, 0.62, 5.6), (1, 0, 0), 12))
		seats.extend (hl.box ((x, 1.52, 5.5), (0.26, 0.2, 0.1)))
	for x in (-0.6, 0.6): seats.extend (hl.box ((x, 0.62, 4.6), (0.5, 0.12, 0.5))).extend (hl.box ((x, 1.05, 4.33), (0.48, 0.85, 0.1)))
	inner.extend (SW (seats, 'seat'))
	# the glareshield and the centre console
	inner.extend (SW (hl.rotate (hl.box ((0, 1.1, 6.65), (1.0, 0.05, 0.6)), (0, 1.1, 6.65), (1, 0, 0), 14), 'glare'))
	inner.extend (SW (hl.box ((0, 0.6, 6.35), (0.3, 0.6, 0.9)), 'seat'))
	inner.extend (SW (hl.rotate (hl.box ((0, 0.92, 6.42), (0.95, 0.36, 0.04)), (0, 0.92, 6.42), (1, 0, 0), -20), 'panel'))
	m.extend (hl.translate (inner, (0, fy - 0.2, 0)))
	parts.add ('Cabin', m)


def decals (parts):
	D = json.load (open (os.path.join (HERE, 'paint', 'decals.json')))
	n = float (D['size'])
	out = hl.Mesh ()
	def put (name, part, anchor, reading, height, lift=0.004):
		x, y, w, h = D['rects'][name]
		surf = parts.m[part]
		q0, N, _ = hl.nearest (surf, [anchor])[0]
		U = v3 (reading); U = U - N * (U @ N); U /= np.linalg.norm (U)
		V = np.cross (U, N)
		wm = height * w / h
		nu = max (1, int (math.ceil (wm / 0.2))); nv = max (1, int (math.ceil (height / 0.2)))
		m = hl.Mesh (); ids = []
		pts = [q0 + U * wm * (a / nu - 0.5) + V * height * (b / nv - 0.5) for b in range (nv + 1) for a in range (nu + 1)]
		near = hl.nearest (surf, [p + N * 0.05 for p in pts])
		k = 0
		for b in range (nv + 1):
			row = []
			for a in range (nu + 1):
				q, nn, _ = near[k]; k += 1
				row.append (m.add_v (q + nn * lift, ((x + w * a / nu) / n, (y + h * (1 - b / nv)) / n)))
			ids.append (row)
		for b in range (nv):
			for a in range (nu): m.add_f ((ids[b][a], ids[b][a + 1], ids[b + 1][a + 1], ids[b + 1][a]), 'decal', 'decal')
		out.extend (hl.face_dir (m, N))
	def sides (name, part, anchor, reading, height):
		"""on the right side and, reading the right way round, on the left"""
		put (name, part, anchor, reading, height)
		a = (-anchor[0], anchor[1], anchor[2]); r = (reading[0], reading[1], -reading[2])
		put (name, mirror_name (part), a, r, height)
	sides ('reg', 'FinR', (8.9, 1.0, -5.72), (0, 0, 1), 0.36)
	sides ('name', 'Hull', (1.35, 0.42, 7.95), (0, 0, 1), 0.13)
	sides ('reg_small', 'Hull', (1.8, 1.0, -2.9), (0, 0, 1), 0.2)
	sides ('trefoil', 'Hull', (1.95, 0.98, -4.3), (0, 0, 1), 0.42)
	sides ('reactor', 'Hull', (1.8, 0.63, -4.3), (0, 0, 1), 0.27)
	sides ('hotgas', 'Hull', (1.3, -0.55, 8.55), (0, 0, 1), 0.1)
	sides ('rcswarn', 'Hull', (1.1, 0.14, 9.02), (0, 0, 1), 0.08)
	sides ('lh2', 'Hull', (2.0, 0.05, -3.0), (0, 0, 1), 0.12)
	sides ('plate', 'Hull', (1.75, 0.3, 6.6), (0, 0, 1), 0.13)
	put ('rescue', 'Hull', (0.0, 2.1, 4.85), (0, 0, -1), 0.13)
	put ('cuthere', 'Hull', (0.0, 2.1, 5.35), (0, 0, -1), 0.09)
	for x in (5.2, -5.2): put ('nostep', 'Wing', (x, 0.5, -5.05), (1, 0, 0), 0.1)
	parts.add ('Decals', out, '!decal', flag=GRP_NOCOLLIDE)


# ----------------------------------------------------------------------

class Parts:
	def __init__ (self): self.order = []; self.m = {}; self.meta = {}
	def add (self, label, mesh, mat=None, crease=40.0, flag=0):
		if label not in self.m:
			self.order.append (label); self.m[label] = hl.Mesh (); self.meta[label] = [mat, crease, flag]
		self.m[label].extend (mesh)
		if mat: self.meta[label][0] = mat
	def groups (self):
		return [(l, self.m[l], self.meta[l][0], self.meta[l][1], self.meta[l][2]) for l in self.order]


ORDER = ['Hull', 'Bay', 'BayDoorR', 'BayDoorL', 'RadiatorR', 'RadiatorL', 'ElevonR', 'ElevonL', 'BrakeUpR', 'BrakeUpL', 'BrakeDownR', 'BrakeDownL',
	'FinR', 'FinL', 'RudderR', 'RudderL', 'EngineBells', 'NoseRight', 'NoseLeft', 'Dock', 'Hatch', 'RetroCoverR', 'RetroCoverL',
	'HoverFwdDoorR', 'HoverFwdDoorL', 'HoverAftRDoorR', 'HoverAftRDoorL', 'HoverAftLDoorR', 'HoverAftLDoorL',
	'GearNose', 'GearMainR', 'GearMainL', 'GearDoorNoseR', 'GearDoorNoseL', 'GearDoorMainInR', 'GearDoorMainInL', 'GearDoorMainOutR', 'GearDoorMainOutL', 'Cabin', 'Glass', 'Decals']

FACTS = {}      # numbers of the build for the report (bounds, bay, radiator, hinges as built)


def geometry (grey=False):
	"""Parts (and CUTS, HARD, FACTS filled)"""
	CUTS.clear (); HARD.clear (); FACTS.clear ()
	parts = Parts ()
	skins, petals, zs, rt, rb = body ()
	windows (skins, parts)
	hatch (skins, parts)
	FACTS['bayHingeY'] = bay (skins, parts)
	FACTS['radiator'] = radiator (skins, parts)
	surfaces (skins, parts)
	legdoor = gear_wells (skins, parts)
	hover (skins, parts)
	retro (skins, parts)
	rcs (skins, parts)
	trackers (skins, parts)
	if not grey: access_panels (skins)
	cabin (parts, skins['top'])
	for k in ('top', 'bot', 'base'): parts.add ('Hull', both (skins[k]))
	fins (parts)
	engines (parts)
	nose (parts, petals, zs, rt, rb)
	gear (parts, legdoor)
	if not grey: decals (parts)
	HARD['camera'] = {'eye': H['windows']['eye'], 'dir': [0, 0, 1]}
	check_hinges (parts)
	# a part's plain materials live in the atlas of its charts (one mesh group per part where that can be)
	for l in parts.order:
		m = parts.m[l]
		keys = set (k for c in set (m.ch) if c and not c.startswith ('sw_') for k, A in H['atlases'].items () if any (fnmatch.fnmatchcase (c, p) for p in A['charts']) and k == next (kk for kk, AA in H['atlases'].items () if any (fnmatch.fnmatchcase (c, p) for p in AA['charts'])))
		key = 'd' if 'd' in keys or not keys else sorted (keys)[0] if len (keys) == 1 else 'd'
		m.ch = [('sw%s_%s' % (key, c[3:])) if c and c.startswith ('sw_') else c for c in m.ch]
	missing = [l for l in parts.order if l not in ORDER]
	if missing: raise SystemExit ('parts without a place in ORDER: %s' % missing)
	parts.order = [l for l in ORDER if l in parts.m]
	return parts


def check_hinges (parts):
	"""says where an animation's hinge line lies off its part (more than 6 cm from the part's nearest point)"""
	for name, comps in H['anims'].items ():
		for c in comps:
			for p in c['parts']:
				if p not in parts.m or p.startswith ('Gear') and 'Door' not in p: continue
				V = np.array (parts.m[p].v); ax = v3 (c['axis']); ax /= np.linalg.norm (ax)
				d = V - v3 (c['ref']); d -= np.outer (d @ ax, ax)
				dist = float (np.linalg.norm (d, axis=1).min ())
				if dist > 0.06: print ('  hinge %s/%s: %.2f m off its part' % (name, p, dist))


def resolve_atlases (meshes):
	"""hull.json's atlases with their chart patterns resolved to the charts in use: {key: {size, texture, charts {name: ppm}}}"""
	used = sorted (set (c for m in meshes for c in m.ch if c))
	out = {}; taken = set ()
	for key, A in H['atlases'].items ():
		ch = {}
		for name in used:
			if name in taken: continue
			for pat, ppm in A['charts'].items ():
				if fnmatch.fnmatchcase (name, pat): ch[name] = ppm; taken.add (name); break
		out[key] = {'size': A['size'], 'normalSize': A.get ('normalSize', A['size']), 'texture': A['texture'], 'charts': ch}
	return out


def parts_of (anim_comp, labels):
	return [l for l in labels for p in anim_comp['parts'] if l == p or l.startswith (p + '_')]


def posed (G, pose):
	"""the groups with the animations of pose {anim: state 0..1} applied"""
	out = []
	for label, m, mat, crease, flag in G:
		for name, st in pose.items ():
			for c in H['anims'][name]:
				if label in c['parts']:
					t0, t1 = c.get ('t', (0.0, 1.0))
					s = min (1.0, max (0.0, (st - t0) / (t1 - t0)))
					m = hl.rotate (m, c['ref'], c['axis'], c['angle'] * s)
		out.append ((label, m, mat, crease, flag))
	return out


def layout_of (parts):
	import atlas as at
	meshes = [parts.m[l] for l in parts.order]
	A = resolve_atlases (meshes)
	layout, info = at.pack (meshes, A)
	return A, layout, info


def grey_groups (G):
	"""the groups split by the grey model's materials, without charts"""
	def cls (c):
		if c is None: return None
		n = 'sw_' + c.split ('_', 1)[1] if c.startswith ('sw') and '_' in c else c
		for k, pats in GREY_OF:
			if any (fnmatch.fnmatchcase (n, p) for p in pats): return k
		return 'skin'
	out = []
	for label, m, mat, crease, flag in G:
		kinds = [cls (c) or (mat or 'skin').lstrip ('!') for c in m.ch]
		kinds = [k if k in GREY else 'skin' for k in kinds]
		for k in ('skin', 'light', 'mid', 'dark', 'glass'):
			if k not in kinds: continue
			part = m._pick ([q == k for q in kinds]); part.ch = [None] * len (part.f)
			# (the skins of the parts that move: a shade lighter, so that they can be told on the closed model)
			out.append ((label if k == 'skin' else '%s_%s' % (label, k), part, 'part' if k == 'skin' and label not in ('Hull', 'FinR', 'FinL') else k, crease, flag))
	return out


def textured_labels (parts):
	"""the mesh groups' labels of the textured build (<Part>_<atlas key>), without packing an atlas"""
	A = resolve_atlases ([parts.m[l] for l in parts.order])
	keys = list (A); chart_tex = {c: keys.index (k) for k in keys for c in A[k]['charts']}
	out = []
	for l in parts.order:
		for ti in sorted (set (chart_tex.get (c, -1) for c in parts.m[l].ch)):
			out.append (l if ti < 0 else '%s_%s' % (l, keys[ti]))
	return out


def write_hardpoints (parts, labels):
	hp = os.path.join (HERE, 'hardpoints.json')
	with open (hp, 'w', newline='\n') as f:
		json.dump ({'notes': 'generated by build.py from hull.json: the hardpoints as built (thrusters snapped to the skin, both sides), the mesh groups of each animated part', 'hardpoints': HARD,
			'groups': labels, 'anims': {n: [dict (c, groups=parts_of (c, labels)) for c in comps] for n, comps in H['anims'].items ()}}, f, indent=1, sort_keys=True)
		f.write ('\n')


def facts (parts, ntri, table):
	V = np.concatenate ([np.array (parts.m[l].v) for l in parts.order if parts.m[l].v])
	lo, hi = V.min (0), V.max (0)
	B = H['bay']; R = FACTS['radiator']
	td = HARD['touchdown']
	print ('FACTS bounds x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f  (length %.2f, span %.2f, height %.2f)' % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], hi[2] - lo[2], hi[0] - lo[0], hi[1] - lo[1]))
	print ('FACTS triangles %d, groups %d, largest group %d vertices' % (ntri, len (table), max (t[1] for t in table)))
	print ('FACTS bay %.2f long x %.2f wide (doors %.2f) x %.2f deep under the crown (sill %.2f above the floor)' % (B['z'][1] - B['z'][0], 2 * B['halfWidth'], 2 * B['hingeX'],
		bd.top1 (0, 0.5 * (B['z'][0] + B['z'][1])) - B['floor'], FACTS['bayHingeY'] - 0.035 - B['floor']))
	print ('FACTS radiator 2 panels %.2f x %.2f m: %.1f m2 one face; hinge ref %s axis %s' % (H['radiator']['x'][1] - H['radiator']['x'][0], (H['radiator']['z'][1] - H['radiator']['z'][0]) / abs (R['axis'][2]), R['area'],
		[round (c, 3) for c in R['ref']], [round (c, 4) for c in R['axis']]))
	print ('FACTS gear: nose wheel at z %.2f, mains at x +-%.2f z %.2f; ground at y %.2f; belly %.2f above it; roof %.2f above the belly' % (td[0][2], td[2][0], td[2][2], td[0][1],
		bd.bottom1 (0, 0) - td[0][1], max (bd.top1 (0, z) for z in np.linspace (4.0, 7.0, 61)) - bd.bottom1 (0, 5.5)))


def build (out_dir, pose=None, name=None, tex=True, png=None, grey=False):
	if not grey:
		raise SystemExit ('the hull was reshaped (the grey-model checkpoint): its painted layers, markings and atlases are not redone yet.\nBuild the grey model: build.py --grey [--out DIR]')
	parts = geometry (grey)
	G = parts.groups ()
	if pose: G = posed (G, pose)
	mesh = H['mesh'].rsplit ('/', 1)[0] + '/' + (name or 'dgv_grey')
	path = os.path.join (out_dir, 'Meshes', mesh.replace ('/', os.sep) + '.msh')
	os.makedirs (os.path.dirname (path), exist_ok=True)
	ntri, table = hl.write (path, grey_groups (G), GREY)
	for lab, nv, nt in table: print ('  %-26s %6d vertices %6d triangles' % (lab, nv, nt))
	print ('VESSELKIT %s: %d triangles, %d groups (grey model)' % (path, ntri, len (table)))
	facts (parts, ntri, table)
	if not pose and not name: write_hardpoints (parts, textured_labels (parts))
	return path


if __name__ == '__main__':
	ap = argparse.ArgumentParser ()
	ap.add_argument ('--out', default=hl.ROOT)
	ap.add_argument ('--grey', action='store_true', help='the untextured model in plain greys (Meshes/DeltaGliderV/dgv_grey.msh)')
	ap.add_argument ('--pose', help='anim=state,... (pictures only: the mesh is written posed)')
	ap.add_argument ('--name', help='the mesh file\'s name (posed copies for pictures)')
	ap.add_argument ('--no-tex', action='store_true')
	ap.add_argument ('--png', help='a folder for the composited colour and normal maps as PNG (to look at)')
	a = ap.parse_args ()
	build (a.out, {k: float (v) for k, v in (x.split ('=') for x in a.pose.split (','))} if a.pose else None, a.name, not a.no_tex, a.png, a.grey)
