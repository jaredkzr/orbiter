# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's hull (DG-V M3): geometry from hull.json, every moving part its own groups.

    python3 Utils/VesselKit/DeltaGliderV/build.py [--out DIR] [--pose anim=state,...] [--name dgv_open] [--no-tex]

    -> DIR/Meshes/DeltaGliderV/dgv.msh, DIR/Textures/DeltaGliderV/dgv_*.dds (default DIR: the repository)

Each part is built in its MODELLED state: doors, petals, hatch, covers and radiator closed, gear down
with its doors open (the module's animations start from these states). The textures are composited
from the painted layers in paint/ (paint.py draws them; see README.md).
"""

import argparse, fnmatch, json, math, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.dirname (HERE))
import hulllib as hl

H = json.load (open (os.path.join (HERE, 'hull.json')))

# plain materials (polygons without a chart): (diffuse, specular, power, emissive)
MATS = {
	'tex':   ((1, 1, 1, 1), (0.2, 0.2, 0.2, 1), 20, (0, 0, 0, 1)),
	'glass': ((0.03, 0.04, 0.055, 0.72), (0.9, 0.9, 0.9, 1), 90, (0, 0, 0, 1)),
	'decal': ((1, 1, 1, 0.998), (0.2, 0.2, 0.2, 1), 20, (0, 0, 0, 1)),
}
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
# the fuselage

def station_ring (i):
	return hl.fillet_polyline (H['fuselage']['stations'][i]['pts'], H['fuselage']['k'])

def fuselage ():
	F = H['fuselage']
	m, zr = hl.loft (F['stations'], F['k'])
	m = hl.orient (m, (0, 0.2, 2.0))
	m.chart ('fusF', lambda t: t[1] <= 3 and t[2] > -1.6); m.chart ('fusA', lambda t: t[1] <= 3 and t[2] < -1.6); m.chart ('belly', lambda t: t[1] >= 4)
	bay, rad = H['bay']['z'], H['radiator']['z']
	hull = m.select (lambda t: not (t[1] == 0 and (bay[0] < t[2] < bay[1] or rad[0] < t[2] < rad[1])))
	door = m.select (lambda t: t[1] == 0 and bay[0] < t[2] < bay[1])
	radp = m.select (lambda t: t[1] == 0 and rad[0] < t[2] < rad[1])
	# the spine between the radiator panels stays with the hull
	radp, spine = hl.clip (radp, (0.05, 0, 0), (1, 0, 0))
	hull.extend (spine)
	# the tail's end cap (half)
	last = F['stations'][-1]
	ring = hl.fillet_polyline (last['pts'], F['k'])
	cap = hl.Mesh ()
	cy = 0.15
	ci = cap.add_v ((0, cy, last['z']), (0, cy))
	ids = [cap.add_v ((x, y, last['z']), (x, y)) for x, y, _ in ring]
	for j in range (len (ids) - 1): cap.add_f ((ci, ids[j], ids[j + 1]), 'cap', 'aftcap')
	hull.extend (hl.face_dir (cap, (0, 0, -1)))
	return hull, door, radp


def facet (ia, ib, seg):
	"""the flat panel between the stations ia, ib on the section edge seg (right side): (O, U, V, W, the
	four corners in (U, V)), W out of the hull"""
	S = H['fuselage']['stations']
	P = [v3 ((S[i]['pts'][seg + d][0], S[i]['pts'][seg + d][1], S[i]['z'])) for i in (ia, ib) for d in (0, 1)]   # a0 a1 b0 b1
	O = np.mean (P, 0)
	U = (P[1] - P[0]) + (P[3] - P[2]); U /= np.linalg.norm (U)
	V = (P[2] + P[3]) - (P[0] + P[1]); V -= U * (V @ U); V /= np.linalg.norm (V)
	W = np.cross (U, V)
	if W @ (O - v3 ((0, 0.3, O[2]))) < 0: V = -V; W = -W
	q = [((p - O) @ U, (p - O) @ V) for p in (P[0], P[1], P[3], P[2])]
	return O, U, V, W, q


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
		ck = cutter (skins, name, O, U, V, poly, W, 'window', 0.25)
		loops = hl.rim_loops (ck)
		frames.extend (SW (hl.wall (loops, -W * (rec + 0.05), inward=True), 'frame'))
		g = hl.translate (ck, -W * rec); g.ch = [None] * len (g.f)
		glass.extend (g)
	for key in ('front', 'side'):
		w = Wd[key]
		O, U, V, W, q = facet (w['stations'][0], w['stations'][1], w['seg'])
		pane ('Window_' + key, O, U, V, W, inset_poly (q, w['inset'], w['radius']))
	for i, p in enumerate (Wd['portholes']):
		pos, n, _ = hl.nearest (skins['hull'], [p['pos']])[0]
		U, V, W = hl.frame (n, (0, 0, 1))
		pane ('Porthole%d' % i, pos, U, V, W, hl.ngon (p['r'], 20))
	parts.add ('Glass', both (glass), 'glass')
	parts.add ('Hull', both (frames))


def hatch (skins, parts):
	h = H['hatch']; p = v3 (h['pos'])
	poly = hl.rrect (h['size'][0], h['size'][1], h['radius'], 4)
	ck = cutter (skins, 'Hatch', p, (1, 0, 0), (0, 0, 1), poly, (0, 1, 0), 'hatch', 0.4)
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
		for z0, z1, x in ((3.75, 4.35, 0.62), (4.6, 5.2, 0.5)):
			ys = [hl.nearest (skins['hull'], [(abs (x), 3.0, z)])[0][0][1] for z in (z0, z1)]
			parts.add ('Hull', SW (hl.tube ([(s * x, ys[0] - 0.01, z0), (s * x, ys[0] + 0.07, z0 + 0.03), (s * x, ys[1] + 0.07, z1 - 0.03), (s * x, ys[1] - 0.01, z1)], 0.013, 6), 'yellow'))


# ----------------------------------------------------------------------
# the bay and the radiator

def bay (parts, door, radp):
	B = H['bay']
	z0, z1 = B['z']; w = B['halfWidth']; fl = B['floor']; sl = B['sill']; hx = 1.2
	m = hl.Mesh ()
	def quad (a, b, c, d, ch, O, U, V):
		q = hl.Mesh (); q.add_f ([q.add_v (p) for p in (a, b, c, d)], ch, ch)
		q.uv_planar (O, U, V); m.extend (hl.orient (q, (0, 0.5, 0.9), inward=True))
	# (the liner, seen from inside)
	quad ((-w, fl, z0), (w, fl, z0), (w, fl, z1), (-w, fl, z1), 'bayfloor', (0, fl, z1), (1, 0, 0), (0, 0, -1))
	quad ((w, fl, z0), (w, sl, z0), (w, sl, z1), (w, fl, z1), 'baywall', (w, sl, z1), (0, -1, 0), (0, 0, -1))
	quad ((-w, sl, z1), (w, sl, z1), (w, fl, z1), (-w, fl, z1), 'bayfwd', (0, sl, z1), (1, 0, 0), (0, -1, 0))
	quad ((-w, fl, z0), (w, fl, z0), (w, sl, z0), (-w, sl, z0), 'bayaft', (0, sl, z0), (1, 0, 0), (0, -1, 0))
	lw = m.select (lambda t: t == 'baywall').mirrored_x ()
	m.extend (lw)
	# the sills from the walls out to the door hinges, and the bulkheads' tops up to the roof line
	for s in (1, -1):
		q = hl.Mesh (); q.add_f ([q.add_v (p) for p in ((s * w, sl, z0), (s * hx, sl, z0), (s * hx, sl, z1), (s * w, sl, z1))], 'sill', 'baysill')
		q.uv_planar ((w, sl, z1), (s, 0, 0), (0, 0, -1))
		m.extend (hl.face_dir (q, (0, 1, 0)))
	for z, fz in ((z1, -1), (z0, 1)):
		# (the arch between the sill line and the doors' underside)
		ring = [(x, y) for x, y, s in station_ring (6) if s <= 1.0]
		q = hl.Mesh ()
		ci = q.add_v ((0, sl, z))
		ids = [q.add_v ((x, y, z)) for x, y in ring] + [q.add_v ((hx, sl, z))]
		for j in range (len (ids) - 1): q.add_f ((ci, ids[j], ids[j + 1]), 'arch', 'bayfwd' if fz < 0 else 'bayaft')
		q.uv_planar ((0, sl, z), (1, 0, 0), (0, -1, 0))
		m.extend (both (hl.face_dir (q, (0, 0, fz))))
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
		det.extend (SW (hl.box ((s * 0.78, 1.2, z1 - 0.05), (0.16, 0.1, 0.1)), 'white'))
		det.extend (SW (hl.plate (hl.rrect (0.13, 0.07, 0.01, 1), (s * 0.78, 1.2, z1 - 0.101), (1, 0, 0), (0, 1, 0)).flipped (), 'lamp'))
		det.extend (SW (hl.tube ([(s * 0.55, 0.9, z1), (s * 0.55, 0.9, z1 - 0.08), (s * 0.55, 0.1, z1 - 0.08), (s * 0.55, 0.1, z1)], 0.014, 6), 'yellow'))
	parts.add ('Bay', det)
	# the doors: skin, a foil-lined inside, hinge knuckles on the sill
	t = B['doorThickness']
	dR = slab (door, t, 'white', keep_in='doorin')
	parts.add ('BayDoorR', dR); parts.add ('BayDoorL', dR.mirrored_x ())
	hinge = hl.Mesh ()
	for i in range (n):
		z = z1 + (z0 - z1) * (i + 0.5) / n
		for s in (1, -1): hinge.extend (hl.tube ([(s * (hx + 0.012), sl - 0.012, z - 0.1), (s * (hx + 0.012), sl - 0.012, z + 0.1)], 0.026, 8))
	parts.add ('Bay', SW (hinge, 'steel'))


def radiator (parts, radp):
	R = H['radiator']; t = R['thickness']
	r0, r1 = R['z']; y = R['hingeY']; w = R['width']
	top = radp.copy ().chart ('radT')
	pan = hl.thicken (top, t, ch_in='radB')
	nf = len (top.f)
	for k in range (2 * nf, len (pan.f)):
		pan.ch[k] = 'sw_radedge'
		for i in pan.f[k]: pan.uv[i] = (0.03, 0.03)
	# the fluid headers: a manifold tube along the root, a return manifold along the outer edge
	hd = hl.Mesh ()
	hd.extend (hl.tube ([(0.1, y - t - 0.012, r0 + 0.08), (0.1, y - t - 0.012, r1 - 0.08)], 0.028, 8))
	hd.extend (hl.tube ([(w - 0.09, y - t - 0.01, r0 + 0.08), (w - 0.09, y - t - 0.01, r1 - 0.08)], 0.022, 8))
	pan.extend (SW (hd, 'alu'))
	parts.add ('RadiatorR', pan); parts.add ('RadiatorL', pan.mirrored_x ())
	# the bed under the stowed panels, its rim, the hinge line's knuckles and the flex lines to the headers
	by = y - t - 0.05
	bed = hl.Mesh (); bed.add_f ([bed.add_v (p) for p in ((-w, by, r0), (w, by, r0), (w, by, r1), (-w, by, r1))], 'bed', 'radbed')
	bed.uv_planar ((0, by, r1), (1, 0, 0), (0, 0, -1))
	parts.add ('Hull', hl.face_dir (bed, (0, 1, 0)))
	loops = hl.rim_loops (both (radp))
	parts.add ('Hull', SW (hl.wall (loops, (0, -(t + 0.05), 0), inward=True), 'frame'))
	kn = hl.Mesh ()
	for i in range (4):
		z = r1 + (r0 - r1) * (i + 0.5) / 4
		for s in (1, -1):
			kn.extend (hl.tube ([(s * 0.05, y - 0.03, z - 0.14), (s * 0.05, y - 0.03, z + 0.14)], 0.032, 8))
			kn.extend (hl.tube ([(s * 0.1, y - t - 0.012, z + 0.3), (s * 0.16, by + 0.02, z + 0.36), (s * 0.3, by + 0.015, z + 0.36)], 0.014, 6))
	parts.add ('Hull', SW (kn, 'steel'))


# ----------------------------------------------------------------------
# wings, fins and their surfaces

def wing_geom ():
	W = H['wing']
	r, t = W['root'], W['tip']
	hz, te = W['hingeZ'], W['te']
	def at (x):
		f = (x - r['le'][0]) / (t['le'][0] - r['le'][0])
		return v3 (r['le']) + f * (v3 (t['le']) - v3 (r['le'])), r['t'] + f * (t['t'] - r['t'])
	return W, hz, te, at

def half_t (f, nose=0.10, aft=0.55, tef=0.12):
	if f < nose: return math.sqrt (max (0.0, 1 - (1 - f / nose) ** 2))
	if f <= aft: return 1.0
	return 1.0 + (tef - 1.0) * (f - aft) / (1.0 - aft)

def wings (parts, skins):
	W, hz, te, at = wing_geom ()
	x0, x1 = W['root']['le'][0], W['tip']['le'][0]
	secs = []
	for i in range (9):
		x = x0 + (x1 - x0) * i / 8
		p, th = at (x)
		chord = p[2] - te
		secs.append ({'pos': p, 'chord': chord, 't': th, 'fh': (p[2] - hz) / chord, 'span': x})
	m = hl.wing (secs, 'wing')
	m = orient_parts (m, lambda tg: tg[1] in ('base', 'end') and tg[1])
	m.chart ('wingT', lambda tg: tg[1] in ('top', 'le')); m.chart ('wingB', lambda tg: tg[1] == 'bot')
	m.chart ('wendBase', lambda tg: tg[1] == 'base'); m.chart ('wendTip', lambda tg: tg[1] == 'end')
	skins['wing'] = m

def surface (xa, xb, name, half=0):
	"""a control surface behind the hinge line between the spans xa, xb: half 0 the whole section,
	+1 / -1 its upper / lower half (a split brake). Parameters as the wing's (chord fraction, span)"""
	W, hz, te, at = wing_geom ()
	gap = 0.025
	rings, prs = [], []
	for x in (xa, xb):
		p, th = at (x)
		chord = p[2] - te; fh = (p[2] - hz) / chord
		h0 = 0.5 * th * half_t (fh) - 0.004; h1 = 0.5 * th * 0.12
		zc = hz - gap
		if half == 0: pts = [(te, h1, 1.0), (zc, h0, fh), (zc + 0.6 * h0, 0.0, fh), (zc, -h0, -fh), (te, -h1, -1.0)]
		elif half > 0: pts = [(te, h1, 1.0), (zc, h0, fh), (zc, 0.006, fh), (te, 0.006, 1.0)]
		else: pts = [(te, -0.006, -1.0), (zc, -0.006, -fh), (zc, -h0, -fh), (te, -h1, -1.0)]
		rings.append ([((x, p[1] + y, z), s) for z, y, s in pts]); prs.append ([(s, x) for z, y, s in pts])
	def tagf (sa, sb, i, j):
		if half == 0: return (name, ('top', 'nose', 'nose', 'bot', 'base')[j])
		return (name, ('top', 'nose', 'in', 'base')[j] if half > 0 else ('in', 'nose', 'bot', 'base')[j])
	m = hl.sweep (rings, closed=True, cap0='end', cap1='end', tagf=tagf, prs=prs)
	for k, tg in enumerate (m.tag):
		if tg == 'end': m.tag[k] = (name, 'end')
	m = hl.orient (m)
	out = hl.Mesh ()
	out.extend (m.select (lambda tg: tg[1] == 'top').chart (name + 'T'))
	out.extend (m.select (lambda tg: tg[1] == 'bot').chart (name + 'B'))
	out.extend (SW (m.select (lambda tg: tg[1] in ('nose', 'base', 'end', 'in')), 'edge'))
	return out

def surfaces (parts):
	W = H['wing']
	e = surface (W['elevon'][0], W['elevon'][1], 'elev')
	parts.add ('ElevonR', e); parts.add ('ElevonL', e.mirrored_x ())
	for half, nm in ((1, 'BrakeUp'), (-1, 'BrakeDown')):
		b = surface (W['brake'][0], W['brake'][1], 'brk', half)
		parts.add (nm + 'R', b); parts.add (nm + 'L', b.mirrored_x ())

def fins (parts):
	F = H['fin']
	fr, ft = F['root'], F['tip']
	cant = v3 ((ft['le'][0] - fr['le'][0], ft['le'][1] - fr['le'][1], 0))
	nrm = v3 ((cant[1], -cant[0], 0.0)); nrm /= np.linalg.norm (nrm)   # (the fin's thickness direction: outboard)
	rc = F['rudderChord']
	secs = []
	for i in range (5):
		f = i / 4
		le = v3 (fr['le']) + f * (v3 (ft['le']) - v3 (fr['le'])); ch = fr['chord'] + f * (ft['chord'] - fr['chord']); th = fr['t'] + f * (ft['t'] - fr['t'])
		secs.append ({'pos': le, 'chord': ch, 't': th, 'up': tuple (nrm), 'fh': (ch - rc - 0.025) / ch, 'nose': 0.12, 'aft': 0.5, 'te': 0.2, 'span': f})
	fin = hl.wing (secs, 'fin')
	fin = orient_parts (fin, lambda tg: tg[1] in ('base', 'end') and tg[1])
	# (the outboard face is the section's upper side)
	fin.chart ('finO', lambda tg: tg[1] in ('top', 'le')); fin.chart ('finI', lambda tg: tg[1] == 'bot')
	fin = hl.Mesh ().extend (fin.select (lambda tg: tg[1] not in ('base', 'end'))).extend (SW (fin.select (lambda tg: tg[1] in ('base', 'end')), 'edge'))
	parts.add ('FinR', fin); parts.add ('FinL', fin.mirrored_x ())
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
# engines

def bell_profile (E, n=18):
	zt, rt, ze, re = E['throatZ'], E['throatR'], E['exitZ'], E['exitR']
	out = []
	for i in range (n + 1):
		t = i / n
		out.append ((rt + (re - rt) * (0.8 * (2 * t - t * t) ** 0.9 + 0.2 * t), zt + (ze - zt) * t))
	return out

def engines (parts):
	E = H['engines']
	c = v3 ((E['x'], E['y'], 0))
	hull = hl.Mesh (); bell = hl.Mesh ()
	# the nacelle's end behind the body, and its close-out around the nozzle
	prof = [(0.95, -5.5), (0.95, -6.2), (0.9, -6.62)]
	f = hl.orient (hl.lathe (prof, 40, c, 'z', 'fair'), c + (0, 0, -6.0)).chart ('fair')
	prof2 = [(0.9, -6.62), (0.86, -6.68), (0.62, -6.7), (0.5, -6.6), (0.34, -6.56)]
	co = hl.lathe (prof2, 40, c, 'z', 'close').flipped ()
	co = hl.face_dir (co, (0, 0, -1)).chart ('fairend')
	hull.extend (f).extend (co)
	# the nozzle: a tube-wall bell with stiffening bands, a coolant manifold at the lip and its feed lines
	bp = bell_profile (E)
	b = hl.orient (hl.lathe (bp, 40, c, 'z', 'bell'), c + (0, 0, -7.5)).chart ('bell')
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
		bands.extend (hl.orient (hl.lathe ([(r_at (z + w) + 0.004, z + w), (r_at (z + w) + h, z + w * 0.8), (r_at (z - w) + h, z - w * 0.8), (r_at (z - w) + 0.004, z - w)], 40, c, 'z'), c + (0, 0, z)))
	# (the chamber and the neck up into the close-out)
	bands.extend (hl.orient (hl.lathe ([(0.34, -6.5), (0.34, -6.6), (E['throatR'] + 0.03, E['throatZ'])], 24, c, 'z'), c + (0, 0, -6.6)))
	for a in (35, 215):
		ca, sa = math.cos (math.radians (a)), math.sin (math.radians (a))
		path = [c + ((r_at (z) + 0.055) * ca, (r_at (z) + 0.055) * sa, z) for z in (-6.62, -6.9, -7.3, -7.8, -8.2)]
		bands.extend (hl.tube (path, 0.022, 6))
	bell.extend (SW (bands, 'nozmetal'))
	# the throat, seen up the bell
	th = hl.fan ([c + (E['throatR'] * math.cos (2 * math.pi * i / 16), E['throatR'] * math.sin (2 * math.pi * i / 16), E['throatZ'] + 0.01) for i in range (16)], (0, 0, -1))
	bell.extend (SW (th, 'soot'))
	parts.add ('Hull', both (hull))
	parts.add ('EngineBells', both (bell), crease=50)
	HARD['main'] = [{'name': 'Main' + n, 'pos': [s * E['x'], E['y'], E['exitZ']], 'dir': [0, 0, -1], 'exitRadius': E['exitR']} for s, n in ((1, 'R'), (-1, 'L'))]


# ----------------------------------------------------------------------
# the nose: clamshell petals over the docking port

def nose (parts):
	N = H['nose']; F = H['fuselage']
	cy = N['centre'][1]
	collar = F['stations'][0]
	sts = []
	for z, sc in N['cone']:
		sts.append ({'z': z, 'smooth': True, 'div': 2, 'pts': [[x * sc, cy + (y - cy) * sc, r * sc] for x, y, r in collar['pts']]})
	m, _ = hl.loft (sts, F['k'], tag='nose')
	tip = sts[-1]
	ring = hl.fillet_polyline (tip['pts'], F['k'])
	ci = m.add_v ((0, cy, tip['z'] + 0.015), m.uv[len (m.v) - len (ring)], (3.0, tip['z']))
	base = len (m.v) - 1 - len (ring)
	for j in range (len (ring) - 1): m.add_f ((ci, base + j, base + j + 1), ('nose', 9, tip['z']))
	m = hl.orient (m, (0, cy, 9.9)).chart ('nose')
	up, lo = hl.clip (m, (0, cy, 0), (0, 1, 0))
	t = N['petalThickness']
	for nm, pc in (('NoseUpper', up), ('NoseLower', lo)):
		parts.add (nm, slab (both (pc), t, 'rccin'))
	# the bulkhead behind the petals and the docking port on it (an IDSS-style ring: soft-capture ring
	# with three guide petals, the hatch down the tunnel)
	D = N['dock']; dp = v3 (D['pos'])
	ringc = hl.fillet_polyline (collar['pts'], F['k'])
	bk = hl.Mesh ()
	ci = bk.add_v ((0, cy, D['base']))
	ids = [bk.add_v ((x, y, D['base'])) for x, y, _ in ringc]
	for j in range (len (ids) - 1): bk.add_f ((ci, ids[j], ids[j + 1]), 'bulk', 'bulk')
	bk.uv_planar ((0, cy, D['base']), (1, 0, 0), (0, -1, 0))
	parts.add ('Hull', both (hl.face_dir (bk, (0, 0, 1))))
	ro, ri = D['ringOuter'], D['ringInner']
	zb, zf = D['base'], dp[2]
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
	HARD.setdefault ('lights', []).append ({'name': 'Docking', 'pos': [0.0, float (dp[1] + ro + 0.14), zb + 0.05], 'dir': [0, 0, 1], 'colour': 'white'})
	parts.add ('Hull', SW (hl.orient (hl.lathe ([(0.05, zb), (0.05, zb + 0.05), (0.04, zb + 0.06)], 10, (0, dp[1] + ro + 0.14, 0), 'z')), 'white'))
	parts.add ('Hull', SW (hl.fan ([(0.04 * math.cos (i * math.pi / 5), dp[1] + ro + 0.14 + 0.04 * math.sin (i * math.pi / 5), zb + 0.06) for i in range (10)], (0, 0, 1)), 'lamp'))


# ----------------------------------------------------------------------
# openings in the skins: wells, doors, ports

def gear_wells (skins, parts):
	G = H['gear']
	# the nose well: two doors hinged along its sides (modelled open)
	w = G['nose']['well']
	poly = [(w['x'][0], w['z'][0]), (w['x'][1], w['z'][0]), (w['x'][1], w['z'][1]), (w['x'][0], w['z'][1])]
	ck = cutter (skins, 'GearWellNose', (0, 0, 0), (1, 0, 0), (0, 0, 1), poly, (0, -1, 0), 'geardoor', 3.0)
	a = next (c for c in H['anims']['gear'] if c['parts'] == ['GearDoorNoseR'])
	d = hl.rotate (slab (ck, 0.03, 'primer'), a['ref'], a['axis'], -a['angle'])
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
	sk = {'hull': skins['hull']}
	ckb = cutter (sk, 'GearWellMainBody', (0, 0, 0), (1, 0, 0), (0, 0, 1), polyB, (0, -1, 0), 'geardoor', 3.0)
	skins['hull'] = sk['hull']
	sk = {'wing': skins['wing']}
	ckw = cutter (sk, 'GearWellMainWing', (0, 0, 0), (1, 0, 0), (0, 0, 1), polyW, (0, -1, 0), 'geardoor', 3.0)
	skins['wing'] = sk['wing']
	half = 0.5 * (w['x'][0] + sp)
	dout, din = hl.clip (ckb, (half, 0, 0), (1, 0, 0))
	for nm, pc in (('GearDoorMainInR', din), ('GearDoorMainOutR', dout)):
		a = next (c for c in H['anims']['gear'] if c['parts'] == [nm])
		d = hl.rotate (slab (pc, 0.035, 'primer'), a['ref'], a['axis'], -a['angle'])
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
		ck = cutter (skins, d['name'], (0, 0, 0), (1, 0, 0), (0, 0, 1), poly, (0, -1, 0), 'hoverdoor', 3.0)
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
	pos, n, _ = hl.nearest (skins['hull'], [p])[0]
	sz, sy = R['size']
	poly = hl.rrect (sz, sy, 0.05, 3)
	ck = cutter (skins, 'RetroPort', pos, (0, 0, 1), (0, 1, 0), poly, (1, 0, 0), 'retro', 0.3)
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
		for k in ('hull', 'wing'):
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
		depth = R['depth'] if k == 'hull' else 0.07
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
	for nm, p in (('StarTrackerR', (0.62, 0.9, 8.72)),):
		pos, n, _ = hl.nearest (skins['hull'], [p])[0]
		U, V, W = hl.frame (n)
		ck = cutter (skins, nm, pos, U, V, hl.ngon (0.055, 12), n, 'port', 0.15)
		for L in hl.rim_loops (ck):
			c = L.mean (0)
			cups.extend (SW (hl.wall ([L], -n * 0.06, inward=True, taper=0.8), 'frame'))
			cups.extend (SW (hl.fan (c + (L - c) * 0.8 - n * 0.06, n), 'lens'))
		for s in (1, -1): HARD['sensors'].append ({'name': nm if s > 0 else mirror_name (nm), 'pos': [s * float (pos[0]), float (pos[1]), float (pos[2])], 'dir': [s * float (n[0]), float (n[1]), float (n[2])]})
	parts.add ('Hull', both (cups))
	ant = hl.Mesh ()
	for z in (6.55, 5.6):
		y = hl.nearest (skins['hull'], [(0.0, 3.0, z)])[0][0][1]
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
	m.extend (hl.rotate (slab (legdoor, 0.03, 'primer'), a['ref'], a['axis'], -a['angle']))
	parts.add ('GearMainR', m, crease=50); parts.add ('GearMainL', m.mirrored_x (), crease=50)
	HARD['touchdown'] = [[gn['axle'][0], gn['axle'][1] - gn['wheel'], gn['axle'][2]], [-gm['axle'][0], gm['axle'][1] - gm['wheel'], gm['axle'][2]], [gm['axle'][0], gm['axle'][1] - gm['wheel'], gm['axle'][2]]]


# ----------------------------------------------------------------------
# the cabin behind the windows (a shell with seats and a console: M4 replaces it), and the markings

def cabin (parts, hull):
	z0, z1 = 4.6, 8.9
	sh = hull.select (lambda t: isinstance (t, tuple) and t[0] == 'fus' and z0 < t[2] < z1 and t[1] <= 3)
	liner = hl.offset (sh, -0.07).flipped ()
	m = hl.Mesh ().extend (SW (both (liner), 'cabin'))
	def panel (pts, facing): 
		q = hl.Mesh (); q.add_f ([q.add_v (p) for p in pts], 'cab')
		return SW (hl.face_dir (q, facing), 'cabin')
	m.extend (panel (((-1.0, 0.22, z0), (1.0, 0.22, z0), (1.0, 0.22, z1), (-1.0, 0.22, z1)), (0, 1, 0)))
	for i, z, fz in ((5, z0 + 0.01, 1), (1, z1 - 0.01, -1)):
		# (bulkheads: the station's section, drawn in a little)
		ring = [(x, y) for x, y, _ in station_ring (i)]
		cy = 0.5 * (ring[0][1] + ring[-1][1])
		q = hl.Mesh (); ci = q.add_v ((0, cy, z))
		ids = [q.add_v ((x * 0.95, cy + (y - cy) * 0.95, z)) for x, y in ring]
		for j in range (len (ids) - 1): q.add_f ((ci, ids[j], ids[j + 1]), 'cab')
		m.extend (SW (both (hl.face_dir (q, (0, 0, fz))), 'cabin'))
	seats = hl.Mesh ()
	for x in (-0.36, 0.36):
		seats.extend (hl.box ((x, 0.62, 7.25), (0.5, 0.12, 0.5)))
		seats.extend (hl.rotate (hl.box ((x, 1.05, 6.98), (0.48, 0.85, 0.1)), (x, 0.62, 7.0), (1, 0, 0), 12))
		seats.extend (hl.box ((x, 1.52, 6.9), (0.26, 0.2, 0.1)))
	for x in (-0.95, 0.95): seats.extend (hl.box ((x, 0.62, 6.0), (0.5, 0.12, 0.5))).extend (hl.box ((x, 1.05, 5.73), (0.48, 0.85, 0.1)))
	m.extend (SW (seats, 'seat'))
	# the glareshield and the centre console
	m.extend (SW (hl.rotate (hl.box ((0, 0.98, 8.05), (1.7, 0.06, 0.7)), (0, 0.98, 8.05), (1, 0, 0), 14), 'glare'))
	m.extend (SW (hl.box ((0, 0.6, 7.75), (0.3, 0.6, 0.9)), 'seat'))
	m.extend (SW (hl.rotate (hl.box ((0, 0.86, 7.76), (1.5, 0.4, 0.04)), (0, 0.86, 7.76), (1, 0, 0), -20), 'panel'))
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


ORDER = ['Hull', 'Wing', 'Bay', 'BayDoorR', 'BayDoorL', 'RadiatorR', 'RadiatorL', 'ElevonR', 'ElevonL', 'BrakeUpR', 'BrakeUpL', 'BrakeDownR', 'BrakeDownL',
	'FinR', 'FinL', 'RudderR', 'RudderL', 'EngineBells', 'NoseUpper', 'NoseLower', 'Dock', 'Hatch', 'RetroCoverR', 'RetroCoverL',
	'HoverFwdDoorR', 'HoverFwdDoorL', 'HoverAftRDoorR', 'HoverAftRDoorL', 'HoverAftLDoorR', 'HoverAftLDoorL',
	'GearNose', 'GearMainR', 'GearMainL', 'GearDoorNoseR', 'GearDoorNoseL', 'GearDoorMainInR', 'GearDoorMainInL', 'GearDoorMainOutR', 'GearDoorMainOutL', 'Cabin', 'Glass', 'Decals']


def geometry ():
	"""(Parts, cuts, hardpoints)"""
	CUTS.clear (); HARD.clear ()
	parts = Parts ()
	hull, door, radp = fuselage ()
	skins = {'hull': hull}
	wings (parts, skins)
	windows (skins, parts)
	hatch (skins, parts)
	legdoor = gear_wells (skins, parts)
	hover (skins, parts)
	retro (skins, parts)
	rcs (skins, parts)
	trackers (skins, parts)
	access_panels (skins)
	cabin (parts, skins['hull'])
	parts.add ('Hull', both (skins['hull']))
	parts.add ('Wing', both (skins['wing']))
	bay (parts, door, radp)
	radiator (parts, radp)
	surfaces (parts)
	fins (parts)
	engines (parts)
	nose (parts)
	gear (parts, legdoor)
	decals (parts)
	HARD['camera'] = {'eye': H['windows']['eye'], 'dir': [0, 0, 1]}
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


def build (out_dir, pose=None, name=None, tex=True, png=None):
	parts = geometry ()
	A, layout, info = layout_of (parts)
	keys = list (A)
	chart_tex = {c: keys.index (k) for k in keys for c in A[k]['charts']}
	chart_tex['decal'] = len (keys); layout = dict (layout, decal=(np.eye (2), np.zeros (2)))
	G = parts.groups ()
	if pose: G = posed (G, pose)
	mesh = H['mesh'] if not name else H['mesh'].rsplit ('/', 1)[0] + '/' + name
	path = os.path.join (out_dir, 'Meshes', mesh.replace ('/', os.sep) + '.msh')
	textures = [A[k]['texture'].replace ('/', '\\') + '.dds' for k in keys] + [H['decalTexture'].replace ('/', '\\') + '.dds']
	ntri, table = hl.write (path, G, MATS, textures, layout, chart_tex, keys + [''])
	for lab, nv, nt in table: print ('  %-22s %6d vertices %6d triangles' % (lab, nv, nt))
	print ('VESSELKIT %s: %d triangles, %d groups; atlas fill %s' % (path, ntri, len (table), ', '.join ('%s %.0f%%' % (k, 100 * A[k].get ('fill', 0)) for k in keys)))
	if not pose and not name:
		hp = os.path.join (HERE, 'hardpoints.json')
		with open (hp, 'w', newline='\n') as f:
			json.dump ({'notes': 'generated by build.py from hull.json: the hardpoints as built (thrusters snapped to the skin, both sides), the mesh groups of each animated part', 'hardpoints': HARD,
				'groups': [t[0] for t in table], 'anims': {n: [dict (c, groups=parts_of (c, [t[0] for t in table])) for c in comps] for n, comps in H['anims'].items ()}}, f, indent=1, sort_keys=True)
			f.write ('\n')
	if tex:
		import compose
		compose.textures (parts, A, layout, info, os.path.join (out_dir, 'Textures'), png=png)
		compose.decal_sheet (os.path.join (out_dir, 'Textures', H['decalTexture'].replace ('/', os.sep) + '.dds'))
	return path


if __name__ == '__main__':
	ap = argparse.ArgumentParser ()
	ap.add_argument ('--out', default=hl.ROOT)
	ap.add_argument ('--pose', help='anim=state,... (pictures only: the mesh is written posed)')
	ap.add_argument ('--name', help='the mesh file\'s name (posed copies for pictures)')
	ap.add_argument ('--no-tex', action='store_true')
	ap.add_argument ('--png', help='a folder for the composited colour and normal maps as PNG (to look at)')
	a = ap.parse_args ()
	build (a.out, {k: float (v) for k, v in (x.split ('=') for x in a.pose.split (','))} if a.pose else None, a.name, not a.no_tex, a.png)
