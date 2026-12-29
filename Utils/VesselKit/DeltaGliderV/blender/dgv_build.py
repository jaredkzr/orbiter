# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V hull, modelled in Blender (run inside Blender; see README.md).

    import dgv_build; dgv_build.build ()

The body is one subdivision surface over a low-poly control cage (HullCage, kept in the Source
collection). The functional parts are cut out of the applied surface or built to fit it. Every
moving part carries its hinge as object properties (dgv_anim, dgv_ref, dgv_axis, dgv_angle, ...).

Design numbers are in Orbiter's frame: x right, y up, z forward, metres, origin at the centre of mass."""

import json, math, os, sys
import dgv_nosevessel as NV
import bpy, bmesh
import numpy as np
from mathutils import Vector, Matrix

HERE = os.path.dirname (os.path.abspath (__file__))
if HERE not in sys.path: sys.path.insert (0, HERE)
import dgv_lib as L
import dgv_struct as ST
import dgv_tex as TX
import dgv_kit as K
import dgv_mech as M
import dgv_mech_uv as MU
from dgv_lib import B

# ---------------------------------------------------------------- the body's control cage

YLE = -0.5          # the chine and leading-edge plane
NOSE = 10.5         # nose tip
TE = -6.9           # the body's end between the engines
HINGE = -6.0        # the wing ends here: elevons and air brakes behind
TIPX = 8.0          # wing tip (the fin's root)
TIPZ = -3.9         # the leading edge reaches the tip here

# plan form: half width of the chine / leading edge
W_KEYS = [(10.5, 0.0), (10.35, 0.24), (10.0, 0.46), (9.4, 0.68), (8.7, 0.90), (8.0, 1.08), (7.0, 1.33), (6.25, 1.52),
          (5.4, 1.78), (4.5, 2.18), (3.6, 2.75), (TIPZ, TIPX), (-20, TIPX)]
def W (z): return float (np.interp (-z, [-k[0] for k in W_KEYS], [k[1] for k in W_KEYS]))

# cross sections: top points 0..5 from the crown to the wing root, bottom points 13..18 from the wing
# root to the keel, at key stations (points between are interpolated along z)
TOP_KEYS = {
	8.7:  [(0, .33), (.24, .32), (.46, .22), (.62, .03), (.72, -.14), (.78, -.30)],
	8.0:  [(0, .52), (.34, .51), (.60, .38), (.78, .16), (.88, -.06), (.95, -.30)],
	7.7:  [(0, .65), (.40, .62), (.68, .46), (.86, .22), (.97, -.03), (1.03, -.30)],
	# the faceted cabin: flat roof (0-1), chamfer (1-2), flat side wall (2-3), shoulder (3-5). The windscreen
	# lies back about 33 degrees from the nose line (between WS_BASE and WS_TOP)
	7.3:  [(0, .86), (.74, .80), (.95, .60), (1.06, .34), (1.16, .0), (1.20, -.30)],
	6.15: [(0, 1.60), (.66, 1.54), (.96, 1.30), (1.16, .68), (1.33, .12), (1.40, -.30)],
	5.4:  [(0, 1.74), (.64, 1.72), (.98, 1.44), (1.26, .74), (1.52, .18), (1.62, -.30)],
	3.6:  [(0, 1.70), (.64, 1.68), (1.18, 1.40), (1.58, .80), (1.88, .12), (2.15, -.33)],
	3.0:  [(0, 1.50), (.65, 1.48), (1.28, 1.30), (1.72, .80), (2.02, .10), (2.38, -.30)],
	-2.1: [(0, 1.50), (.65, 1.48), (1.28, 1.30), (1.72, .80), (2.02, .10), (2.38, -.30)],
	-2.8: [(0, 1.33), (.60, 1.33), (1.14, 1.31), (1.60, .78), (1.95, .10), (2.38, -.30)],
	-6.9: [(0, .35), (.60, .35), (1.12, .33), (1.30, -.10), (1.60, -.35), (2.35, -.43)],
}
# the cabin's facets: the windscreen is three flat panes, one looking ahead and one each side of it. Cage points moved
# to their places (station, point): (x, y, z), z None: placed so that the side pane's facet is flat; others moved along z: dz.
# creases along the ship (point index: [(from station, to station, crease)]) and across it (station: [(from point, to point, crease)])
# (sharp round the windscreen's facets; behind it the cabin's edges are firm but rounded, and fade into the body:
# a full crease that stops at a corner leaves a hard ridge with a kink in the skin above the side panes)
WS_BASE, WS_TOP = 7.3, 6.15
WS_AT = {(WS_BASE, 0): (0, .87, 7.07), (WS_BASE, 1): (.48, .87, 7.07), (WS_BASE, 2): (.95, .62, None),
         (WS_TOP, 0): (0, 1.555, 6.04), (WS_TOP, 1): (.43, 1.555, 6.04), (WS_TOP, 2): (.93, 1.32, 5.60)}
CABIN_DZ = {(WS_BASE, 3): -0.62, (WS_BASE, 4): -0.25, (WS_TOP, 3): -0.42, (WS_TOP, 4): -0.15, (5.4, 1): -0.10, (5.4, 2): -0.30}
CREASE_Z = {1: [(8.0, 7.7, 0.3), (7.7, WS_BASE, 0.7), (WS_TOP, 5.4, 0.6), (5.4, 4.5, 0.5), (4.5, 3.6, 0.45)],
            2: [(7.7, WS_BASE, 0.7), (WS_BASE, WS_TOP, 1.0), (WS_TOP, 5.4, 0.5), (5.4, 4.5, 0.5), (4.5, 3.6, 0.5)],
            3: [(WS_BASE, WS_TOP, 0.8), (WS_TOP, 4.5, 0.4), (4.5, 3.6, 0.3)]}
CREASE_X = {7.7: [(0, 2, 0.4)], WS_BASE: [(0, 3, 1.0)], WS_TOP: [(0, 2, 1.0), (2, 3, 0.2)]}
BOT_KEYS = {
	8.7:  [(.78, -.68), (.60, -.80), (.46, -.93), (.30, -1.0), (.15, -1.02), (0, -1.02)],
	7.0:  [(1.19, -.70), (.96, -.90), (.80, -1.10), (.60, -1.23), (.30, -1.25), (0, -1.25)],
	5.4:  [(1.62, -.72), (1.32, -.98), (1.15, -1.22), (.90, -1.35), (.45, -1.37), (0, -1.37)],
	3.6:  [(2.10, -.74), (1.85, -1.0), (1.60, -1.24), (1.20, -1.37), (.60, -1.37), (0, -1.37)],
	3.0:  [(2.40, -.74), (2.05, -1.0), (1.70, -1.24), (1.20, -1.37), (.60, -1.37), (0, -1.37)],
	-2.8: [(2.40, -.74), (2.05, -1.0), (1.70, -1.24), (1.20, -1.37), (.60, -1.37), (0, -1.37)],
	-6.9: [(2.35, -.57), (1.60, -.60), (1.30, -.62), (1.12, -.62), (.60, -.62), (0, -.62)],
}
# the nose ahead of 8.7: the 8.7 section scaled to the plan form and to these crown / keel heights
NOSE_TOP = [(10.35, -0.33), (10.0, -0.13), (9.4, 0.12), (8.7, 0.33)]
NOSE_BOT = [(10.35, -0.63), (10.0, -0.77), (9.4, -0.92), (8.7, -1.02)]

STATIONS = [10.35, 10.0, 9.4, 8.7, 8.0, 7.7, WS_BASE, WS_TOP, 5.4, 4.5, 3.6, 3.0, 2.0, 1.0, 0.0, -1.0, -2.1, -2.8, TIPZ, -4.7, -5.3, HINGE, TE]
# the edge's wedge: this far in from the edge (LE_IN) the skins are LE_H above and below the edge plane.
# The nose chine is a blunt band, the wing's leading edge a thin wedge.
LE_IN_KEYS = [(5.4, 0.13), (3.6, 0.25), (2.0, 0.42)]
LE_H_KEYS = [(6.25, 0.17), (3.6, 0.12), (2.0, 0.07)]
SHOULDER = 0.55     # crease of the shoulder line (0 soft .. 1 sharp)
LE_H = 0.07         # (at the wing)
def _key (keys, z): return float (np.interp (-z, [-k[0] for k in keys], [k[1] for k in keys]))

def _keyed (keys, z):
	zs = sorted (keys, reverse=True)
	if z >= zs[0]: return [tuple (p) for p in keys[zs[0]]]
	if z <= zs[-1]: return [tuple (p) for p in keys[zs[-1]]]
	for a, b in zip (zs, zs[1:]):
		if b <= z <= a:
			t = (a - z) / (a - b)
			return [(pa[0] + (pb[0] - pa[0]) * t, pa[1] + (pb[1] - pa[1]) * t) for pa, pb in zip (keys[a], keys[b])]

def section (z):
	"""the right half's section at station z: 19 points (x, y, z) from the crown (0) over the leading
	edge (9) to the keel (18)"""
	top = _keyed (TOP_KEYS, z); bot = _keyed (BOT_KEYS, z)
	w = W (z)
	if z > 8.7:
		sx = w / W (8.7)
		st = (float (np.interp (-z, [-k[0] for k in NOSE_TOP], [k[1] for k in NOSE_TOP])) - YLE) / (0.33 - YLE)
		sb = (float (np.interp (-z, [-k[0] for k in NOSE_BOT], [k[1] for k in NOSE_BOT])) - YLE) / (-1.02 - YLE)
		top = [(x * sx, YLE + (y - YLE) * st) for x, y in top]
		bot = [(x * sx, YLE + (y - YLE) * sb) for x, y in bot]
	x5, y5 = top[5]; x13, y13 = bot[0]
	le_in = _key (LE_IN_KEYS, z)
	e = min (le_in, 0.55 * (w - x5))
	h = _key (LE_H_KEYS, z) * min (1.0, e / le_in) * min (1.0, w / 0.9)
	pts = [(x, y, z) for x, y in top]
	zw = z
	if z <= TE + 1e-6: zw = HINGE          # (the wing stops at the hinge line; the body runs on to TE)
	elif z <= HINGE + 1e-6: zw = HINGE + 0.45
	wl = W (zw)
	for s in (0.36, 0.70):
		x = x5 + (wl - e - x5) * s
		pts.append ((x, y5 + (YLE + h - y5) * s + 0.03 * math.sin (math.pi * s) * min (1.0, (wl - x5) / 2.0), zw))
	pts.append ((wl - e, YLE + h, zw))
	pts.append ((wl, YLE, zw))
	pts.append ((wl - e, YLE - h, zw))
	for s in (0.70, 0.36):
		x = x13 + (wl - e - x13) * s
		pts.append ((x, y13 + (YLE - h - y13) * s, zw))
	pts += [(x, y, z) for x, y in bot]
	if zw != z:
		pts[5] = (pts[5][0], pts[5][1], zw); pts[13] = (pts[13][0], pts[13][1], zw)
	return pts

PANES = [(STATIONS.index (WS_BASE), 0), (STATIONS.index (WS_BASE), 1)]      # cage faces (station index, point index) that are windscreen panes

def cage (col):
	secs = [section (z) for z in STATIONS]
	# the cabin's facets
	for (zs, k), dz in CABIN_DZ.items ():
		x, y, z = secs[STATIONS.index (zs)][k]; secs[STATIONS.index (zs)][k] = (x, y, z + dz)
	at = {q: Vector (p) for q, p in WS_AT.items () if p[2] is not None}
	a, b, d = at[WS_BASE, 1], at[WS_TOP, 1], at[WS_TOP, 2]; n = (b - a).cross (d - a)
	for (zs, k), (x, y, z) in WS_AT.items ():
		if z is None: z = a.z - (n.x * (x - a.x) + n.y * (y - a.y)) / n.z
		secs[STATIONS.index (zs)][k] = (x, y, z)
	bm = bmesh.new ()
	vs = [[bm.verts.new (B (p)) for p in s] for s in secs]
	tip = bm.verts.new (B ((0, YLE, NOSE)))
	skin, tps, glass = 0, 1, 2
	def face (v, m):
		f = bm.faces.new (v); f.material_index = m; f.smooth = True
		return f
	n = len (secs)
	for j in range (n - 1):
		for k in range (18):
			m = skin
			if k >= 8 or STATIONS[j] > 9.5: m = tps          # leading edge band, underside, nose cap
			if k >= 5 and STATIONS[j + 1] >= 4.5: m = tps    # the nose chine's blunt band
			if (j, k) in PANES: m = glass
			face ((vs[j][k], vs[j + 1][k], vs[j + 1][k + 1], vs[j][k + 1]), m)
	for k in range (18): face ((tip, vs[0][k], vs[0][k + 1]), tps)
	cap = []
	for k in range (9):
		a, b, c, d = vs[n - 1][k], vs[n - 1][18 - k], vs[n - 1][17 - k], vs[n - 1][k + 1]
		cap.append (face ((a, b, c, d) if k < 8 else (a, b, d), skin if k < 5 else tps))
	bm.edges.ensure_lookup_table ()
	cr = bm.edges.layers.float.new ('crease_edge')
	for f in cap:
		for e in f.edges: e[cr] = 1.0
	for f in bm.faces:
		if f.material_index == glass:
			for e in f.edges: e[cr] = 1.0
	# a firm shoulder line along the body behind the cabin
	for j in range (STATIONS.index (3.6), STATIONS.index (-2.8)):
		e = bm.edges.get ((vs[j][2], vs[j + 1][2]))
		if e and e[cr] < 1.0: e[cr] = SHOULDER
	# the cabin's facets
	for k, runs in CREASE_Z.items ():
		for za, zb, c in runs:
			for j in range (STATIONS.index (za), STATIONS.index (zb)):
				e = bm.edges.get ((vs[j][k], vs[j + 1][k]))
				if e: e[cr] = max (e[cr], c)
	for zs, runs in CREASE_X.items ():
		j = STATIONS.index (zs)
		for ka, kb, c in runs:
			for k in range (ka, kb):
				e = bm.edges.get ((vs[j][k], vs[j][k + 1]))
				if e: e[cr] = max (e[cr], c)
	bm.normal_update ()
	ob = L.new_object ('HullCage', bm, col, None)
	for m in ('skin', 'tps', 'glass'): ob.data.materials.append (L.material (m))
	mir = ob.modifiers.new ('mirror', 'MIRROR'); mir.use_axis[0] = True; mir.use_clip = True; mir.merge_threshold = 1e-4
	sub = ob.modifiers.new ('subdiv', 'SUBSURF'); sub.levels = 2; sub.render_levels = 2
	return ob

# ---------------------------------------------------------------- build

def refs (col):
	"""the concept drawings as reference images, at the model's scale"""
	def img (name, path, size_m, loc, rot):
		im = bpy.data.images.load (os.path.join (HERE, 'refs', path), check_existing=True)
		e = bpy.data.objects.new (name, None)
		e.empty_display_type = 'IMAGE'; e.data = im
		e.empty_display_size = size_m              # (the image's longer side)
		e.location = loc; e.rotation_euler = rot
		e.use_empty_image_alpha = True; e.color[3] = 0.5
		e.empty_image_depth = 'BACK'
		col.objects.link (e)
		return e
	# plan view: 44.06 px/m, column 512 is x = 0, row 75 is the nose tip
	img ('RefTop', 'top.png', 1024 / 44.06, (0, NOSE - (512 - 75) / 44.06, -6.0), (0, 0, 0))
	# side view: 24.3 px/m, crop 490 x 160, column 15 of the crop is the nose tip, row 145 the ground (y -3.05)
	w, h, ppm = 490, 160, 24.3
	yc = NOSE - (w / 2 - 15) / ppm; zc = -3.05 + (145 - h / 2) / ppm
	img ('RefSide', 'side.png', w / ppm, (14.0, yc, zc), (math.radians (90), 0, math.radians (-90)))
	# front view: 21.1 px/m, crop 415 x 160, column 206 is x = 0 (seen from ahead: the ship's right on the left)
	w, ppm = 415, 21.1
	img ('RefFront', 'front.png', w / ppm, ((w / 2 - 206) / ppm * -1, -12.0, -3.05 + (145 - 80) / ppm), (math.radians (90), 0, math.radians (180)))

# ---------------------------------------------------------------- parts cut out of the skin

SKIN, TPS, GLASS = 0, 1, 2
EDGE = 0.0045       # the chamfer of the doors' outer edges
PARTS = {}          # name: object

def reg (ob): PARTS[ob.name] = ob; return ob

# the windscreen's panes, cut into its flat facets as one band: level edges ahead, and beside them tapering towards the
# side windows' height. A pane's corners in its facet: (across from the corner post, up the slope), 0..1; post: from
# the facet's edge to the frame [m]; frame: its width; sink: the glass below the skin
WS_PANE = dict (centre=(.08, .62), side=((.90, .34), (.90, .76)), post=0.026, frame=0.028, sink=0.02)

def windscreen_frames (bm):
	"""on each facet a pane: the facet turns skin, the pane is cut into it; its rim becomes a frame and
	the glass sits a little in"""
	w = WS_PANE; panes = []
	for f in bm.faces:
		if f.material_index == GLASS: f.material_index = SKIN
	b0, t0, t1 = (Vector (WS_AT[q]) for q in ((WS_BASE, 1), (WS_TOP, 1), (WS_TOP, 2))); b1 = Vector (WS_AT[WS_BASE, 2][:2] + (0,)); n = (t0 - b0).cross (t1 - b0)
	b1.z = b0.z - (n.x * (b1.x - b0.x) + n.y * (b1.y - b0.y)) / n.z
	mir = lambda p: Vector ((-p.x, p.y, p.z))
	on = lambda q, s, v: (q[0] * (1 - s) + q[1] * s) * (1 - v) + (q[3] * (1 - s) + q[2] * s) * v
	lo, hi = w['centre']; wb, wt = (b1 - b0).length, (t1 - t0).length; cb, ct = w['post'] / (2 * b0.x), w['post'] / (2 * t0.x)
	centre = (mir (b0), b0, t0, mir (t0)); side = (b0, b1, t1, t0)
	mid = lambda a, b, v: a + (b - a) * v
	outer = [[on (centre, s, v) for s, v in ((mid (cb, ct, lo), lo), (1 - mid (cb, ct, lo), lo), (1 - mid (cb, ct, hi), hi), (mid (cb, ct, hi), hi))]]
	p = [on (side, s, v) for s, v in ((mid (w['post'] / wb, w['post'] / wt, lo), lo), w['side'][0], w['side'][1], (mid (w['post'] / wb, w['post'] / wt, hi), hi))]
	outer += [p, [mir (q) for q in p]]
	for o in outer:
		n = (o[1] - o[0]).cross (o[3] - o[0]).normalized (); n = n if n.y > 0 else -n; inner = []
		for i in range (4):          # (the frame: as wide on all sides)
			u1, u0 = (o[(i + 1) % 4] - o[i]).normalized (), (o[i - 1] - o[i]).normalized (); inner.append (o[i] + (u0 + u1) * w['frame'] / u0.cross (u1).length)
		panes.append ((o, inner, n, B (n)))
	# the frame's outline cut first, then the glass inside it, sunk a little: the frame between them
	# slopes down to it
	for o, inner, out, nb in panes:
		STRIPS.append (dict (poly=o, n=out, kind='front'))
		L.cut_patch (bm, o, out, reach=0.1)
		g = L.cut_patch (bm, inner, out, reach=0.1)
		for f in g: f.material_index = GLASS
		for v in {v for f in g for v in f.verts}: v.co -= nb * w['sink']
		print ('PANE: %.3f m2' % sum (f.calc_area () for f in g))

STRIPS = []          # the panes' frames: outline of the opening (Orbiter), the way it faces, which windows

# the retainer round each pane: a dark anodised strip that stands 4 mm proud of the skin, and inside it the reveal down to
# the glass with its rubber seal. Section: (outward from the opening's edge, above the skin)
STRIP_PROF = {'front': [(.0165, -.003), (.0145, .0025), (.0125, .004), (.0035, .004), (.0010, .0025), (-.0005, .0002), (-.0215, -.0128), (-.0250, -.0215)],
              'side':  [(.0245, -.003), (.0225, .0025), (.0205, .004), (.0045, .004), (.0020, .0025), (.0005, -.001), (-.0050, -.0125), (-.0085, -.0215)]}

def pane_strips (col):
	"""the windows' retainer frames, over the skin's own edge"""
	for s in STRIPS:
		bm = L.ringed (s['poly'], s['n'], STRIP_PROF[s['kind']], r=.028 if s['kind'] == 'front' else .008)          # (the side panes' sharp corners: the opening's tip must stay under the frame)
		L.new_object ('PaneStrip', bm, col, 'tps2', sharp=50.0)
	INFO['strips'] = [dict (poly=[[round (c, 5) for c in p] for p in s['poly']], n=[round (c, 5) for c in s['n']], kind=s['kind']) for s in STRIPS]

NOSEP = dict (z0=8.8, open=165, dock_y=-0.385, ring_r=0.55, bore=0.40, face=-0.06, travel=1.15, stage=0.55, well=1.02)

def cut_nose (bm, col):
	"""the nose ahead of the docking ring: two petals that swing out sideways and back along the nose,
	and the docking ring on a two-stage telescoping collar: stowed behind the petals' joint, it slides
	forward until the ring is well ahead of the open petals"""
	nz = NOSEP; z0 = nz['z0']
	geom = list (bm.verts) + list (bm.edges) + list (bm.faces)
	bmesh.ops.bisect_plane (bm, geom=geom, dist=1e-5, plane_co=B ((0, 0, z0)), plane_no=B ((0, 0, 1)))
	nose = [f for f in bm.faces if f.calc_center_median ().y > z0]
	tmp = L.take (bm, nose, 'NoseTmp', col, None, keep=True)
	tb = L.bm_of (tmp)
	loop = max (L.boundary_loops (tb), key=len)
	pts = [B (v.co) for v in loop]
	tb.free ()
	bpy.data.objects.remove (tmp, do_unlink=True)
	for s, side in ((1, 'R'), (-1, 'L')):
		first = None
		for mi, suffix, mat in ((SKIN, '', 'panel'), (TPS, '_tps', 'tps')):
			fs = [f for f in nose if f.is_valid and f.material_index == mi and f.calc_center_median ().x * s > 0]
			if not fs: continue
			ob = reg (L.take (bm, fs, 'Nose' + side + suffix, col, mat))
			L.thicken (ob, 0.04)
			if first is None:
				first = ob
				L.hinge (ob, 'nose', (s * (W (z0) - 0.01), YLE, z0 + 0.02), (0, 1, 0), nz['open'], toward=(s, 0, 0), t=(0.0, 0.55))
			else: L.same_hinge (ob, first)
	# the bulkhead behind the petals, with the opening the docking ring comes out of
	dock = Vector ((0.0, nz['dock_y'], z0))
	rw = nz['ring_r'] + 0.025
	bm2 = bmesh.new ()
	vs = [bm2.verts.new (B ((p.x, p.y, z0 - 0.03))) for p in pts]          # (just behind the joint: it stays with the nose section)
	es = [bm2.edges.new ((vs[i], vs[(i + 1) % len (vs)])) for i in range (len (vs))]
	n = 96
	cs = [bm2.verts.new (B (dock + Vector ((math.cos (2 * math.pi * k / n) * rw, math.sin (2 * math.pi * k / n) * rw, -0.03)))) for k in range (n)]
	es += [bm2.edges.new ((cs[i], cs[(i + 1) % n])) for i in range (n)]
	bmesh.ops.triangle_fill (bm2, use_beauty=True, edges=es)
	for f in bm2.faces:
		if f.normal.y < 0: f.normal_flip ()
	L.new_object ('NoseBulkhead', bm2, col, 'inner', smooth=False)
	# the mouth of the airlock's chamber (dgv_nosevessel): its wall round the stowed ring, and the seal the collar slides in
	L.revolve ([(rw, -0.03), (rw, NV.Z1 - z0), (NV.MOUTH, NV.Z1 - z0)], 'DockWell', col, 'inner', dock, n=n)
	# the collar's two stages and the ring (modelled stowed: the ring's face just behind the joint)
	zf = nz['face']; r = nz['ring_r']; bo = nz['bore']
	ring = reg (L.revolve ([(bo, zf - 0.27), (r, zf - 0.27), (r, zf - 0.03), (r - 0.05, zf), (bo + 0.02, zf), (bo, zf - 0.03), (bo, zf - 0.27)], 'DockRing', col, 'metal', dock, n=n))
	c2 = reg (L.revolve ([(bo + 0.01, zf - 0.27), (bo + 0.045, zf - 0.27), (bo + 0.045, zf - 0.95), (bo + 0.01, zf - 0.95), (bo + 0.01, zf - 0.27)], 'DockCollar2', col, 'blanket', dock, n=n))
	c1 = reg (L.revolve ([(bo + 0.055, zf - 0.30), (bo + 0.09, zf - 0.30), (bo + 0.09, zf - 0.98), (bo + 0.055, zf - 0.98), (bo + 0.055, zf - 0.30)], 'DockCollar1', col, 'blanket', dock, n=n))
	for ob in (ring, c2): L.slide (ob, 'nose', (0, 0, nz['travel']), t=(0.45, 1.0))
	L.slide (c1, 'nose', (0, 0, nz['stage']), t=(0.45, 1.0))
	face = z0 + zf
	return {'pos': [0, nz['dock_y'], round (face + nz['travel'], 3)], 'dir': [0, 0, 1], 'up': [0, 1, 0], 'stowed': [0, nz['dock_y'], round (face, 3)],
	        'travel': nz['travel'], 'note': 'the ring rides a two-stage collar: the nose animation opens the petals (state 0 to 0.55) and then slides the ring out (0.45 to 1)'}

BAY = dict (z0=-2.1, z1=2.9, hinge=1.25, floor=-0.6, half=1.0)

def cut_bay (bm, col):
	b = BAY
	fs = L.cut_patch (bm, [(-b['hinge'], 1.4, b['z1']), (b['hinge'], 1.4, b['z1']), (b['hinge'], 1.4, b['z0']), (-b['hinge'], 1.4, b['z0'])], (0, 1, 0), reach=0.6)
	tmp = L.take (bm, fs, 'BayTmp', col, 'panel')
	L.well (tmp, 'BayWell', col, (0, -1, 0), floor=b['floor'])
	surf = L.Surf (L.bm_of (tmp))
	yh = surf.top (b['hinge'] - 0.01, 0.0)
	zm = (b['z0'] + b['z1']) / 2
	for side, s in zip (L.split_side (tmp, ('BayDoorR', 'BayDoorL'), col), (1, -1)):
		# (each door in two segments, as the game never cuts a mesh group under 3 m: a door breaks off whole)
		for ob in L.split_plane (side, (0, 0, zm), (0, 0, 1), (side.name + '_a', side.name + '_b'), col):
			reg (ob); L.thicken (ob, 0.05, EDGE)
			L.hinge (ob, 'bay', (s * b['hinge'], yh, 0), (0, 0, 1), 150, toward=(0, 1, 0))
	# frames inside the bay, so the open bay reads as structure
	for k in range (6):
		z = b['z0'] + (b['z1'] - b['z0']) * (k + 0.5) / 6
		for s in (1, -1):
			L.box ('BayFrame', col, 'inner', (min (s * b['half'], s * b['hinge']), b['floor'], z - 0.04), (max (s * b['half'], s * b['hinge']), min (yh - 0.08, 1.17), z + 0.04))
	L.join ([o for o in col.objects if o.name.startswith ('BayFrame')], 'BayFrames')

RAD = dict (z0=-6.75, z1=-2.75, x0=0.03, x1=1.06, t=0.04, open=42, lift=82, up=(0.0, 0.40), out=(0.30, 0.82), down=(0.80, 1.0))

def cut_radiator (bm, col):
	"""the V radiator on the aft deck: each side is a panel hinged at the centre line (the skin itself)
	with a second panel folded under it that swings out from its outer edge"""
	r = RAD
	surf = L.Surf (bm)
	ya, yb = surf.top (0.3, r['z1']), surf.top (0.3, r['z0'])
	ax = Vector ((0, ya - yb, r['z1'] - r['z0'])).normalized ()      # (along the deck, forward)
	up = Vector ((0, 1, 0)); n = (up - ax * up.dot (ax)).normalized ()
	area = 0.0
	for s, side in ((1, 'R'), (-1, 'L')):
		xa, xb = s * r['x0'], s * r['x1']
		fs = L.cut_patch (bm, [(xa, 1.0, r['z1']), (xb, 1.0, r['z1']), (xb, 1.0, r['z0']), (xa, 1.0, r['z0'])], (0, 1, 0), reach=1.2, mind=0.5)
		p1 = L.take (bm, fs, 'Radiator1' + side, col, 'rad')
		area += sum (p.area for p in p1.data.polygons)
		L.well (p1, 'RadiatorWell' + side, col, -n * 0.13)
		# the second panel: the same shape, lying under the first
		me = p1.data.copy (); p2 = bpy.data.objects.new ('Radiator2' + side, me); col.objects.link (p2)
		for v in me.vertices: v.co += B (-n * (r['t'] + 0.015))
		area += sum (p.area for p in p2.data.polygons)
		zm = (r['z0'] + r['z1']) / 2; ym = (ya + yb) / 2
		# (each panel in two segments, as the game never cuts a mesh group under 3 m: a panel breaks off whole)
		for p, first in ((p1, True), (p2, False)):
			for ob in L.split_plane (p, (0, 0, zm), (0, 0, 1), (p.name + '_a', p.name + '_b'), col):
				reg (ob); L.thicken (ob, r['t'], EDGE)
				if first: L.hinge (ob, 'radiator', (xa, ym, zm), ax, r['open'], toward=(0, 1, 0))
				else: L.hinge (ob, 'radiator', Vector ((xb, ym, zm)) - n * (r['t'] + 0.008), ax, 180, toward=(0, -1, 0), parent='Radiator1' + side + '_a')
	return area

def radiator_motion (col):
	"""the panels' way from folded to open. The outer panel is as wide as the inner one and swings round under its
	raised edge: at the open angle (42 degrees) that edge stands .69 m over the deck, and the outer panel would go .34 m
	through the well's floor whatever the timing. So the inner panel first lifts to `lift`, the outer one swings out
	below it, then both settle to `open`. The ends are the hinges' own angles; written as steps, as the jacks' are"""
	r = RAD
	obs = [o for o in col.all_objects if o.get ("dgv_anim") == 'radiator' and "dgv_chain" not in o]
	step = lambda o, t, deg: {'ref': list (o["dgv_ref"]), 'axis': list (o["dgv_axis"]), 't': [round (q, 4) for q in t], 'deg': [round (q, 3) for q in deg]}
	def lift (o):
		k = o["dgv_angle"] / r['open']
		return [step (o, r['up'], (0.0, r['lift'] * k)), step (o, r['down'], (0.0, (r['open'] - r['lift']) * k))]
	done = {}
	for o in obs: done[o.name] = lift (bpy.data.objects[o["dgv_parent"]]) + [step (o, r['out'], (0.0, o["dgv_angle"]))] if "dgv_parent" in o else lift (o)
	for o in obs: o["dgv_chain"] = json.dumps (done[o.name])

def cut_hatch (bm, col):
	surf = L.Surf (bm)
	z, w = 4.75, 0.84
	y = surf.top (0, z)
	fs = L.cut_patch (bm, L.rounded_rect ((0, y, z), (1, 0, 0), (0, 0, 1), w, w, 0.16, k=7), (0, 1, 0), reach=0.3)
	ob = reg (L.take (bm, fs, 'Hatch', col, 'panel'))
	L.well (ob, 'HatchWell', col, (0, -0.11, 0), taper=0.05)          # (shallow: the cabin's pressure shell is 0.14 m under the skin)
	L.thicken (ob, 0.05, EDGE)
	L.hinge (ob, 'hatch', (0, surf.top (0, z - w / 2), z - w / 2), (1, 0, 0), 110, toward=(0, 1, 0))

# the side panes: slim parallelograms on the cabin's flat walls, their ends leaning back with the windscreen
SIDE_WIN = dict (at=((5.22, 1.02), (4.42, 1.04)), len=0.58, h=0.24, lean=1.3)

def cut_side_windows (bm, col):
	"""two framed panes on each of the cabin's flat side walls"""
	surf = L.Surf (bm)
	glass = []
	for s in (1, -1):
		for z, y in SIDE_WIN['at']:
			p, n = surf.ray ((s * 4.0, y, z), (-s, 0, 0))
			u, v = L.frame (n, (0, 0, 1))
			if v.y < 0: v = -v
			def pane (a, b):          # a parallelogram leaning back with the windscreen
				k = SIDE_WIN['lean']
				return [p + u * (sx * a - k * sy * b) + v * (sy * b) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
			STRIPS.append (dict (poly=pane (SIDE_WIN['len'] / 2, SIDE_WIN['h'] / 2), n=n, kind='side'))
			fs = L.cut_patch (bm, pane (SIDE_WIN['len'] / 2, SIDE_WIN['h'] / 2), n, reach=0.25)
			g = L.take (bm, fs, 'SideWindow', col, 'glass')
			for vt in g.data.vertices: vt.co -= B (n) * 0.02
			glass.append (g)
	L.join (glass, 'SideWindows')

GEAR = dict (nose=dict (pivot=(0, -0.95, 7.0), axle=(0, -2.74, 7.0), r=0.33, w=0.14, track=0.135, well=(-0.33, 0.33, 4.75, 7.35), top=-0.42),
             main=dict (pivot=(3.0, -0.68, -0.6), axle=(3.0, -2.70, -0.6), r=0.37, w=0.155, track=0.145, well=(0.55, 3.15, -1.05, -0.15), split=1.75, top=-0.56))

def cut_gear_doors (bm, col):
	g = GEAR['nose']; x0, x1, z0, z1 = g['well']
	fs = L.cut_patch (bm, [(x0, -1.3, z1), (x1, -1.3, z1), (x1, -1.3, z0), (x0, -1.3, z0)], (0, -1, 0), reach=0.5)
	tmp = L.take (bm, fs, 'NoseGearTmp', col, 'tps2')
	L.well (tmp, 'GearWellNose', col, (0, 1, 0), floor=g['top'])
	surf = L.Surf (L.bm_of (tmp))
	for ob, s in zip (L.split_side (tmp, ('GearDoorNoseR', 'GearDoorNoseL'), col), (1, -1)):
		reg (ob); L.thicken (ob, 0.03, EDGE)
		L.hinge (ob, 'gear', (s * x1, surf.bottom (s * (x1 - 0.01), 6.0), 6.0), (0, 0, 1), 92, toward=(0, -1, 0), t=(0.0, 0.3))
	g = GEAR['main']; x0, x1, z0, z1 = g['well']
	for s, side in ((1, 'R'), (-1, 'L')):
		fs = L.cut_patch (bm, [(s * x0, -1.0, z1), (s * x1, -1.0, z1), (s * x1, -1.0, z0), (s * x0, -1.0, z0)], (0, -1, 0), reach=0.8)
		tmp = L.take (bm, fs, 'MainGearTmp', col, 'tps2')
		L.well (tmp, 'GearWellMain' + side, col, (0, 1, 0), floor=g['top'])
		surf = L.Surf (L.bm_of (tmp))
		zm = (z0 + z1) / 2
		b2 = L.bm_of (tmp)
		bmesh.ops.bisect_plane (b2, geom=list (b2.verts) + list (b2.edges) + list (b2.faces), dist=1e-5, plane_co=B ((s * g['split'], 0, 0)), plane_no=(1, 0, 0))
		inner = [f for f in b2.faces if abs (f.calc_center_median ().x) < g['split']]
		a = reg (L.take (b2, inner, 'GearDoorMainIn' + side, col, 'tps2'))
		L.put (b2, tmp); b2.free (); tmp.name = 'GearDoorMainOut' + side; reg (tmp); L.shade (tmp)
		L.thicken (a, 0.03, EDGE); L.thicken (tmp, 0.03, EDGE)
		L.hinge (a, 'gear', (s * x0, surf.bottom (s * (x0 + 0.01), zm), zm), (0, 0, 1), 95, toward=(0, -1, 0), t=(0.0, 0.3))
		a["dgv_close"] = [0.8, 1.0]          # (the wheel door shuts again behind the lowered leg)
		L.hinge (tmp, 'gear', (s * x1, surf.bottom (s * (x1 - 0.01), zm), zm), (0, 0, 1), 80, toward=(0, -1, 0), t=(0.0, 0.3))

HOVER = [('Fwd', 0.0, 4.2), ('AftR', 0.75, -2.9), ('AftL', -0.75, -2.9)]

def cut_hover (bm, col):
	"""three hover engines in the belly, each behind two flush doors"""
	w, l = 0.72, 0.9
	out = []
	for name, x, z in HOVER:
		surf = L.Surf (bm)
		y = surf.bottom (x, z)
		fs = L.cut_patch (bm, [(x - w / 2, y, z + l / 2), (x + w / 2, y, z + l / 2), (x + w / 2, y, z - l / 2), (x - w / 2, y, z - l / 2)], (0, -1, 0), reach=0.3)
		tmp = L.take (bm, fs, 'HoverTmp', col, 'tps2')
		L.well (tmp, 'HoverWell' + name, col, (0, 0.45, 0), taper=0.15)
		L.revolve ([(0.0, 0.33), (0.09, 0.33), (0.13, 0.27), (0.285, 0.002), (0.30, 0.0), (0.16, 0.38), (0.0, 0.38)], 'HoverNozzle' + name, col, 'dark', (x, y + 0.10, z), n=20, axis=(0, 1, 0))
		b2 = L.bm_of (tmp)
		bmesh.ops.bisect_plane (b2, geom=list (b2.verts) + list (b2.edges) + list (b2.faces), dist=1e-5, plane_co=B ((x, 0, 0)), plane_no=(1, 0, 0))
		right = [f for f in b2.faces if f.calc_center_median ().x > x]
		a = L.take (b2, right, 'HoverDoor%s_a' % name, col, 'tps2')
		L.put (b2, tmp); b2.free (); tmp.name = 'HoverDoor%s_b' % name; L.shade (tmp)
		for ob, sx in ((a, 1), (tmp, -1)):
			reg (ob); L.thicken (ob, 0.03, EDGE)
			xe = x + sx * w / 2
			L.hinge (ob, 'hover', (xe, surf.bottom (xe - sx * 0.01, z), z), (0, 0, 1), 95, toward=(0, -1, 0))
		out.append ({'name': 'Hover' + name, 'pos': [x, round (y, 3), z], 'dir': [0, -1, 0]})
	return out

def cut_retro (bm, col):
	"""retro thrusters under the nose chine, behind covers"""
	out = []
	for s, side in ((1, 'R'), (-1, 'L')):
		surf = L.Surf (bm)
		p, n = surf.nearest ((s * 0.84, -0.80, 7.9))
		u, v = L.frame (n, (0, 0, 1))
		fs = L.cut_patch (bm, L.rounded_rect (p, u, v, 0.56, 0.34, 0.07, k=2), n, reach=0.2)
		ob = reg (L.take (bm, fs, 'RetroCover' + side, col, 'tps2'))
		L.well (ob, 'RetroWell' + side, col, -n * 0.3, taper=0.2)
		d = Vector ((s * 0.25, -0.2, 0.95)).normalized ()
		L.revolve ([(0.0, 0.0), (0.06, 0.0), (0.12, 0.22), (0.10, 0.22), (0.0, 0.05)], 'RetroNozzle' + side, col, 'dark', p - n * 0.24 - d * 0.1, n=16, axis=d)
		L.thicken (ob, 0.025, EDGE)
		vv = v if v.y > 0 else -v                 # (hinged along the upper edge)
		L.hinge (ob, 'retro', p + vv * 0.17, u, 100, toward=n)
		INFO.setdefault ('retro_n', {})['Retro' + side] = n.copy ()
		out.append ({'name': 'Retro' + side, 'pos': [round (c, 3) for c in p], 'dir': [round (c, 3) for c in d]})
	return out

RCS = [  # right-hand side: name, a point near the skin, the exhaust's direction
	('NoseUp', (0.22, 0.6, 8.35), (0, 1, 0)), ('NoseDown', (0.22, -1.3, 8.35), (0, -1, 0)), ('NoseSide', (0.9, 0.0, 7.75), (1, 0.25, 0)),
	('NoseFwd', (0.45, 0.5, 8.0), (0.3, 0.45, 0.84)),
	('TipUpF', (7.2, 0.5, -4.6), (0, 1, 0)), ('TipUpA', (7.2, 0.5, -4.95), (0, 1, 0)), ('TipDownF', (7.2, -1.5, -4.6), (0, -1, 0)), ('TipDownA', (7.2, -1.5, -4.95), (0, -1, 0)),
	('TailUp', (3.9, 0.5, -5.3), (0, 1, 0)), ('TailDown', (3.9, -1.5, -5.3), (0, -1, 0)),
	('TailAft', (0.8, -0.05, -6.6), (0, 0, -1)),
]

RCS_SIDES = 20      # the ports' roundness

def cut_rcs (bm, col):
	"""recessed thruster ports"""
	out, wells = [], []
	for name, pos, d in RCS:
		for s, side in ((1, 'R'), (-1, 'L')):
			surf = L.Surf (bm)
			dv = Vector ((s * d[0], d[1], d[2])).normalized ()
			p, n = surf.ray (Vector ((s * pos[0], pos[1], pos[2])) + dv * 3.0, -dv)
			if p is None: print ('RCS: no skin for', name); continue
			u, v = L.frame (n, (0, 0, 1) if abs (n.z) < 0.9 else (1, 0, 0))
			fs = L.cut_patch (bm, L.disc (p, u, v, 0.075, k=RCS_SIDES), n, reach=0.1, mind=0.5)
			if not fs: print ('RCS: nothing cut for', name); continue
			tmp = L.take (bm, fs, 'RcsTmp', col, 'dark')
			wells.append (L.port (tmp, 'RcsWell', col, p, n))
			INFO.setdefault ('port_n', {})[name + side] = n.copy ()
			bpy.data.objects.remove (tmp, do_unlink=True)
			out.append ({'name': name + side, 'pos': [round (c, 3) for c in p], 'dir': [round (c, 3) for c in dv]})
	L.join (wells, 'RcsPorts'); L.shade (bpy.data.objects['RcsPorts'], True, 35.0)
	return out

# ---------------------------------------------------------------- parts built to fit

ENG = dict (x=1.9, y=-0.05, tip=-2.35, r=0.80, throat=-7.2, exit=-8.45, exit_r=0.75, fillet=0.22)

POD_SOL = []
POD_REF = []

def engines (col, sol=None):
	"""the two engine fairings (ogive pods set into the wing root and the body's flank) and the bells"""
	e = ENG
	prof = [(0.0, e['tip'])]
	zs = np.linspace (e['tip'], -4.9, 12)[1:]
	for z in zs:
		t = (z - e['tip']) / (-4.9 - e['tip'])
		prof.append ((e['r'] * (1 - (1 - t) ** 2) ** 0.62, float (z)))
	# (the fairing's tail is a collar round the bell's throat, open: the bell passes through it)
	prof += [(e['r'], -5.6), (e['r'], -6.3), (0.77, -6.75), (0.66, -7.1), (0.50, -7.28), (0.36, -7.30), (0.27, -7.22)]
	pod = L.revolve (prof, 'NacelleR', col, 'skin', (e['x'], e['y'], 0), n=72)
	# the bell: outside (with a rolled lip), inside, the throat and the chamber behind it (inside the fairing)
	out_p, in_p = [], []
	for i in range (17):
		t = i / 16
		z = e['throat'] + (e['exit'] - e['throat']) * t
		r = 0.22 + (e['exit_r'] - 0.22) * (1 - (1 - t) ** 2) ** 0.75
		out_p.append ((r, z)); in_p.append ((r - 0.022, z))
	rx, zx = out_p[-1]
	lip = [(rx + 0.012, zx + 0.035), (rx + 0.016, zx + 0.012), (rx + 0.010, zx - 0.006), (rx - 0.010, zx - 0.006)]
	# (the lining from THROAT_T up through the throat and the chamber to the core's face is a group of its own, ThroatR:
	# only it glows, the bell is cooled)
	split = (0.22 + (e['exit_r'] - 0.22) * (1 - (1 - THROAT_T) ** 2) ** 0.75 - 0.022, e['throat'] + (e['exit'] - e['throat']) * THROAT_T)
	bell = [(0.20, -7.02)] + out_p[:-1] + lip + in_p[:1:-1] + [split]
	b = L.revolve (bell, 'BellR', col, 'tps2', (e['x'], e['y'], 0), n=48)
	th = L.revolve ([split, in_p[1], in_p[0], (0.150, e['throat'] + 0.09), (0.168, e['throat'] + 0.15), (0.0, e['throat'] + 0.15)], 'ThroatR', col, 'dark', (e['x'], e['y'], 0), n=48)
	bm = L.bm_of (th); up = Vector ((e['x'], e['y'], e['exit']))          # (it is seen from the exit)
	if sum ((B (f.normal).dot (up - B (f.calc_center_median ())) for f in bm.faces)) < 0: bmesh.ops.reverse_faces (bm, faces=bm.faces)
	L.put (bm, th); bm.free ()
	# (for the structure inside and the fillet: the fairing closed behind, as it was before its tail was opened)
	shut = L.revolve (prof[:-2] + [(0.30, -7.32), (0.0, -7.32)], 'PodShut', col, 'skin', (e['x'], e['y'], 0), n=48)
	POD_SOL.clear (); POD_SOL.append (L.Solid (L.bm_of (shut)))
	bpy.data.objects.remove (shut, do_unlink=True)
	if sol is not None:
		pb = L.bm_of (pod)
		# (its aft end, at the wing's end beside the air brake: square, closed by a flat face)
		fl = L.fillet ('NacelleFilletR', col, pb, sol, e['fillet'], step=0.09, taper=10, cut=((0, 1, 0), HINGE + 0.004, 0.05))
		pb.free ()
		L.mirrored (fl, 'NacelleFilletL', col)
	# (the fairings before their ports are cut: the reference of their shading normals)
	POD_REF.clear ()
	src = bpy.data.collections['Source']
	POD_REF.append (L.mirrored (pod, 'PodRefL', src))
	POD_REF.append (L.mirrored (POD_REF[0], 'PodRefR', src))
	nacelle_rcs (pod, col)
	b["dgv_keep"] = 1; L.mirrored (pod, 'NacelleL', col); bl = L.mirrored (b, 'BellL', col); bl["dgv_keep"] = 1
	th["dgv_keep"] = 1; tl = L.mirrored (th, 'ThroatL', col); tl["dgv_keep"] = 1          # (groups of their own: each engine glows by itself)
	return [{'name': 'Main' + side, 'pos': [s * e['x'], e['y'], e['exit']], 'dir': [0, 0, -1], 'exitR': e['exit_r']} for s, side in ((1, 'R'), (-1, 'L'))]

THROAT_T = 0.10     # where the throat's group begins, a little below the throat (0: the throat, 1: the exit)

def throats (col):
	"""the throats' texture coordinates and materials (dgvb_throat: dgv_mech_tex.py), and one normal for both sides of
	the seam between bell and throat. u: round the axis (outboard first, the same on both sides of the ship); v: along
	the depth, from the seam (0.97: at 1 the texture's pale other end shows as a fine ring) to the chamber's end (0.3); the core's face lies in the lower left corner"""
	e = ENG; ln = e['exit'] - e['throat']
	rb = lambda t: 0.22 + (e['exit_r'] - 0.22) * (1 - (1 - t) ** 2) ** 0.75
	z0 = e['throat'] + ln * THROAT_T; z1 = e['throat'] + 0.15
	sl = (rb (THROAT_T + 0.02) - rb (THROAT_T - 0.02)) / (ln * 0.04)          # dr/dz at the seam
	for side, s in (('R', 1), ('L', -1)):
		o = bpy.data.objects['Throat' + side]; bm = L.bm_of (o); uv = bm.loops.layers.uv.verify ()
		for f in bm.faces:
			P = [B (l.vert.co) for l in f.loops]; face = all (abs (p.z - z1) < 1e-4 for p in P)
			am = math.atan2 (sum (p.y for p in P) / len (P) - e['y'], sum (p.x * s for p in P) / len (P) - e['x'])
			for l, p in zip (f.loops, P):
				dx, dy = p.x * s - e['x'], p.y - e['y']
				if face: l[uv].uv = (0.14 + 0.14 * dx / 0.17, 0.14 + 0.14 * dy / 0.17); continue
				a = math.atan2 (dy, dx); a += 2 * math.pi * round ((am - a) / (2 * math.pi))
				l[uv].uv = (a / (2 * math.pi), 0.97 - 0.67 * (p.z - z0) / (z1 - z0))
		L.put (bm, o); bm.free ()
		for f in o.data.polygons: f.use_smooth = True
		o.data.set_sharp_from_angle (angle=math.radians (50))
		m = TX.tex_material ('low', 'throat_' + side.lower ()); m["orb_tex"] = 'DeltaGliderV/dgvb_throat.dds'
		o.data.materials.clear (); o.data.materials.append (m)
		for q in (o, bpy.data.objects['Bell' + side]):
			me = q.data; out = [Vector (n.vector) for n in me.corner_normals]
			for p in me.polygons:
				c = B (p.center); d = Vector ((c.x * s - e['x'], c.y - e['y'], 0))
				if B (p.normal).dot (Vector ((d.x * s, d.y, 0))) > 0: continue          # (the lining only)
				for li in p.loop_indices:
					v = B (me.vertices[me.loops[li].vertex_index].co)
					if abs (v.z - z0) > 1e-4: continue
					r = Vector ((v.x - s * e['x'], v.y - e['y'], 0)).normalized ()
					out[li] = B ((-r + Vector ((0, 0, sl))).normalized ())
			me.normals_split_custom_set ([tuple (n) for n in out]); me.update ()

TAIL_SIDE = dict (z=-6.0, up=8.0)   # the tail's side jets: on each fairing's flank, this far up from level [deg]

def nacelle_rcs (pod, col):
	"""the tail's side jets, cut into each fairing's outboard flank (the aft body under the fairing has no
	room for them): exhaust nearly level and outward, over the wing root. After the fairing's fillet and
	solid are made, so the port changes neither."""
	e = ENG; a = math.radians (TAIL_SIDE['up'])
	n = Vector ((math.cos (a), math.sin (a), 0.0))
	p = Vector ((e['x'], e['y'], TAIL_SIDE['z'])) + n * e['r']
	bm = L.bm_of (pod)
	u, v = L.frame (n, (0, 0, 1))
	fs = L.cut_patch (bm, L.disc (p, u, v, 0.075, k=RCS_SIDES), n, reach=0.1, mind=0.5)
	if not fs: print ('RCS: nothing cut for TailSide'); bm.free (); return
	tmp = L.take (bm, fs, 'RcsTmp', col, 'dark')
	L.put (bm, pod); bm.free ()
	w = L.port (tmp, 'RcsWellTailR', col, p, n)
	bpy.data.objects.remove (tmp, do_unlink=True)
	L.mirrored (w, 'RcsWellTailL', col)
	INFO.setdefault ('rcs', [])
	for s, side in ((1, 'R'), (-1, 'L')):
		INFO.setdefault ('port_n', {})['TailSide' + side] = Vector ((s * n.x, n.y, n.z))
		INFO['rcs'].append ({'name': 'TailSide' + side, 'pos': [round (s * p.x, 3), round (p.y, 3), round (p.z, 3)],
		                     'dir': [round (s * n.x, 3), round (n.y, 3), 0.0]})

SURF = dict (te=-6.85, brake=(2.62, 4.78), elevon=(4.82, 7.50), gap=0.02)

def wedge (name, col, mat, xa, xb, ya, yb, z0=HINGE, z1=None):
	"""a control surface behind the hinge line: its front face from ya to yb, tapering to the trailing edge"""
	z1 = SURF['te'] if z1 is None else z1
	g = SURF['gap']; ym = YLE; t = 0.012
	zf = z0 - g
	v = [(xa, ya, zf), (xb, ya, zf), (xb, yb, zf), (xa, yb, zf), (xa, ym - t if ya < ym else ym, z1), (xb, ym - t if ya < ym else ym, z1), (xb, ym + t if yb > ym else ym, z1), (xa, ym + t if yb > ym else ym, z1)]
	bm = L.mesh_bm (v, [(0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)])
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
	return rounded (name, bm, col, mat, [e for e in bm.edges if not all (abs (B (w.co)[2] - z1) < 1e-6 for w in e.verts)])

def rounded (name, bm, col, mat, edges, r=0.004):
	"""an object from a flat-faced bmesh with these edges rounded (r), the flat faces kept flat: a vertex
	takes the normal of its faces by their areas, so only the rounding itself turns"""
	bmesh.ops.bevel (bm, geom=edges, offset=r, segments=2, profile=0.5, affect='EDGES', clamp_overlap=True)
	bmesh.ops.remove_doubles (bm, verts=bm.verts, dist=1e-5)
	bm.normal_update ()
	nrm = []
	for w in bm.verts:
		s = Vector ()
		for fc in w.link_faces: s += fc.normal * fc.calc_area ()
		nrm.append (s.normalized () if s.length > 1e-12 else w.normal.copy ())
	ob = L.new_object (name, bm, col, mat, smooth=True, sharp=None)
	L.give_normals (ob, nrm)
	return ob

ELEVON_ACT = (5.36, 6.96)     # the elevon's rotary actuators
RUDDER_ACT = (0.17, 0.70)     # the rudder's, along the last straight piece of its hinge

REG = dict (z0=-6.72, z1=-5.85, y0=0.43, y1=0.64)          # the registration's panel on the fins' outer faces

def fin_plates (hull):
	"""the panel under the registration cut out of its (flat) face on each fin, the surface unchanged: it gets finer texels"""
	bm = L.bm_of (hull); fine = bm.faces.layers.int.new ('fine'); n = 0
	for f in list (bm.faces):
		if len (f.verts) != 4 or abs (B (f.calc_center_median ()).x) < 7.9: continue
		nr = B (f.normal); c = B (f.calc_center_median ())
		if nr.x * c.x < 0 or abs (nr.x) < .8: continue
		P = [B (v.co) for v in f.verts]
		def on (y, z): return Vector ((c.x + (nr.y * (c.y - y) + nr.z * (c.z - z)) / nr.x, y, z))
		R = [on (y, z) for y, z in ((REG['y0'], REG['z0']), (REG['y0'], REG['z1']), (REG['y1'], REG['z1']), (REG['y1'], REG['z0']))]
		if not all (L.inside_polygon (P, r, nr) for r in R): continue
		vs = list (f.verts); rv = [bm.verts.new (B (r)) for r in R]
		q = [B (v.co) for v in vs]          # (each corner of the face with the nearest of the panel's, in order round it)
		best = min (((sum ((q[i] - R[(k + s * i) % 4]).length for i in range (4)), k, s) for k in range (4) for s in (1, -1)))
		o = [rv[(best[1] + best[2] * i) % 4] for i in range (4)]; mi, sm = f.material_index, f.smooth
		bm.faces.remove (f)
		for i in range (4): g = bm.faces.new ((vs[i], vs[(i + 1) % 4], o[(i + 1) % 4], o[i])); g.material_index, g.smooth = mi, sm
		g = bm.faces.new (o); g.material_index, g.smooth = mi, sm; g[fine] = 1; n += 1
	if n != 2: print ('FIN: %d panels for the registration' % n)
	L.put (bm, hull); bm.free ()

def pane_ring (hull):
	"""the windscreen's frames (the strip three centimetres wide that slopes down to each pane) get finer texels as
	well, for a clean line round the glass; the panes' edges go to the painter"""
	gb = L.bm_of (bpy.data.objects['Glass']); E = [(e.verts[0].co.copy (), e.verts[1].co.copy ()) for e in gb.edges if len (e.link_faces) == 1 and min (v.co.y for v in e.verts) > 5.7]; gb.free ()
	def d (p): return min ((p - a - (b - a) * max (0.0, min (1.0, (p - a).dot (b - a) / (b - a).length_squared))).length for a, b in E)
	bm = L.bm_of (hull); fine = bm.faces.layers.int.get ('fine') or bm.faces.layers.int.new ('fine'); n = 0; ar = 0.0
	for f in bm.faces:
		c = f.calc_center_median ()
		if c.y > 5.3 and d (c) < 0.034 and max (d (v.co) for v in f.verts) < 0.062: f[fine] = 1; n += 1; ar += f.calc_area ()
	# (the cut may leave a point standing at the skin's level in the middle of the frame: laid into the frame's plane)
	for v in {v for f in bm.faces if f[fine] for v in f.verts}:
		if not 0.004 < d (v.co) < 0.024: continue
		g = max ((f for f in v.link_faces if f[fine]), key=lambda f: f.calc_area ()); q = [w.co for w in g.verts if w is not v]
		nr = (q[1] - q[0]).cross (q[2] - q[0]).normalized (); h = (v.co - q[0]).dot (nr); v.co -= nr * h; print ('RING: a point laid flat, %.1f mm' % (1000 * h))
	print ('RING: %d faces, %.3f m2' % (n, ar))
	INFO['panes'] = [[list (B (a)), list (B (b))] for a, b in E]
	L.put (bm, hull); bm.free ()

# the placards on the skin, each on a small patch with finer texels of its own: name: (a point near the skin, the way it
# faces, the lettering's up, width, height, both sides of the ship (mirrored places, not mirrored lettering), what it
# says: [(line, height)] and its style, for the painter)
PLACARDS = {
	'rcs':     ((0.0, 0.6, 8.10), (0, 1, .25), (0, 0, -1), .30, .10, False, [('CAUTION', .026), ('RCS THRUSTERS - KEEP CLEAR 3 m', .0125)], 'caution'),
	'hatch':   ((0.0, 1.8, 5.30), (0, 1, 0), (0, 0, -1), .30, .075, False, [('DORSAL HATCH', .024), ('PULL T-HANDLE - TURN 90° - LIFT', .0115)], 'red'),
	'rescue':  ((1.30, .68, 4.02), (1, .25, 0), (0, 1, 0), .20, .13, True, [('RESCUE', .030), ('EXTERNAL HATCH RELEASE', .0115), ('PUSH FLAP - PULL HANDLE 2 m', .0105)], 'rescue'),
	'ground':  ((2.0, .22, 2.40), (1, .45, 0), (0, 1, 0), .24, .085, True, [('GROUND POWER 270 V DC', .015), ('CHECK SHIP POWER OFF BEFORE MATING', .010)], 'plain'),
	'lh2':     ((2.0, .22, -1.20), (1, .45, 0), (0, 1, 0), .24, .085, True, [('LH2 FILL / DRAIN', .019), ('GROUND THE SHIP BEFORE FUELLING', .0105)], 'caution'),
	'reactor': ((2.40, .60, -4.58), (.62, .78, 0), (0, 0, 1), .30, .11, True, [('CAUTION  RADIATION', .020), ('REACTOR INSIDE - NO ENTRY WITHIN', .0115), ('10 m UNTIL 24 h AFTER SHUTDOWN', .0115)], 'trefoil'),
	'static':  ((1.2, .30, 6.55), (1, .3, 0), (0, 1, 0), .17, .045, True, [('STATIC PORT', .0125), ('DO NOT PLUG OR DEFORM', .0095)], 'plain'),
}
PLACARD_FINE = 4

def fine_details (col):
	"""finer texels for the panes' frames and for the placards, whose patches are cut into the skin (its shape unchanged)"""
	hull = bpy.data.objects['Hull']; bm = L.bm_of (hull); fine = bm.faces.layers.int.get ('fine') or bm.faces.layers.int.new ('fine')
	out = []
	for name, (at, face, up, w, h, both, text, style) in PLACARDS.items ():
		for s in ((1, -1) if both else (1,)):
			f = Vector ((s * face[0], face[1], face[2])).normalized (); surf = L.Surf (bm)
			p, n = surf.ray (Vector ((s * at[0], at[1], at[2])) + f * 1.5, -f)
			if p is None: print ('PLACARD: no skin for', name); continue
			if n.dot (f) < 0: n = -n
			u0 = Vector ((s * up[0], up[1], up[2])); v = (u0 - n * u0.dot (n)).normalized (); u = n.cross (v)
			m = .006; q = [p + u * (a * (w / 2 + m)) + v * (b * (h / 2 + m)) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
			fs = L.cut_patch (bm, q, n, reach=.06, mind=.5)
			for g in fs: g[fine] = PLACARD_FINE
			if not fs: print ('PLACARD: nothing cut for', name); continue
			out.append (dict (name=name + ('' if not both else 'R' if s > 0 else 'L'), p=[round (c, 4) for c in p], n=[round (c, 5) for c in n], u=[round (c, 5) for c in u], v=[round (c, 5) for c in v], w=w, h=h, text=text, style=style))
	INFO['placards'] = out; L.put (bm, hull); bm.free ()
	# the panes' frames
	ob = next (o for o in col.objects if o.type == 'MESH' and "dgv_anim" not in o and o.data.materials and o.data.materials[0].name == 'tps2' and not o.get ('dgv_keep') and not o.get ('dgv_mech'))
	bm = L.bm_of (ob); fine = bm.faces.layers.int.get ('fine') or bm.faces.layers.int.new ('fine'); k = 0
	for s in STRIPS:
		P = [B (p) for p in s['poly']]; n = B (s['n']); c = sum (P, Vector ()) / len (P); R = max ((p - c).length for p in P) + .06
		for f in bm.faces:
			d = f.calc_center_median () - c
			if f[fine] or d.length > R or abs (d.dot (n)) > .024: continue
			f[fine] = 2; k += 1
	print ('FINE: %d placards, %d faces of the frames' % (len (out), k), ob.name); L.put (bm, ob); bm.free ()

def thin ():
	"""fewer facets on parts inside the hull that only a break-up shows: the reactors' round ones, and the pressure
	shell's flat stretches joined (its shape stays). Not the tanks: the header reckons their centre from the mesh"""
	o = bpy.data.objects['CabinShell']; bm = L.bm_of (o)
	area = lambda: sum (abs ((t[1].vert.co - t[0].vert.co).cross (t[2].vert.co - t[0].vert.co).length) / 2 for t in bm.calc_loop_triangles ())
	a = area (); bmesh.ops.dissolve_limit (bm, angle_limit=math.radians (0.3), verts=bm.verts, edges=bm.edges, delimit={'MATERIAL'}); b = area ()
	if abs (a - b) < 1e-3 * a: L.put (bm, o); L.shade (o, True, 40.0)
	else: print ('THIN: the pressure shell is left as it is: %.3f m2 would become %.3f' % (a, b))
	bm.free ()
	for name, ratio in (('Reactors', 0.6),):
		o = bpy.data.objects[name]; md = o.modifiers.new ('thin', 'DECIMATE'); md.ratio = ratio
		me = bpy.data.meshes.new_from_object (o.evaluated_get (bpy.context.evaluated_depsgraph_get ()))
		o.modifiers.clear (); old = o.data; o.data = me; bpy.data.meshes.remove (old); L.shade (o, True, 40.0)

def _slot (sg):
	"""the slots' x and section [(y from the parting plane, z from the hinge line)] in the upper (1) or lower (-1) half"""
	xa, xb = SURF['brake']; m = M.BRAKE_RAM
	return [xa + 0.50 - sg * 0.07, xb - 0.50 - sg * 0.07], [(-0.02, 0.02), (-0.02, -0.290), (m['m'] + 0.018, -0.290), (m['f'] + 0.020, 0.02)]

def brake_slots (ob, sg):
	"""slots in an air brake half's inner face, for the other half's two rams when the halves lie shut"""
	xs, sec = _slot (sg); w = M.BRAKE_RAM['w']
	for x in xs:
		n = len (sec)
		bm = L.mesh_bm ([(x + q * w, YLE + sg * y, HINGE + z) for q in (-1, 1) for y, z in sec], [tuple (range (n)), tuple (range (2 * n - 1, n - 1, -1))] + [(i, n + i, n + (i + 1) % n, (i + 1) % n) for i in range (n)])
		bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
		c = L.new_object ('SlotTmp', bm, ob.users_collection[0], 'dark')
		md = ob.modifiers.new ('slot', 'BOOLEAN'); md.operation = 'DIFFERENCE'; md.object = c; md.solver = 'EXACT'
		me = bpy.data.meshes.new_from_object (ob.evaluated_get (bpy.context.evaluated_depsgraph_get ()))
		ob.modifiers.clear (); old = ob.data; mats = list (old.materials); ob.data = me; me.materials.clear ()
		for m in mats: me.materials.append (m)
		for p in me.polygons: p.material_index = 0; p.use_smooth = True
		cm = c.data; bpy.data.objects.remove (c, do_unlink=True); bpy.data.meshes.remove (cm); bpy.data.meshes.remove (old)
	# (the flat faces' normals at the slots' corners: with the slots' own faces left out)
	nrm = [Vector () for _ in ob.data.vertices]
	for p in ob.data.polygons:
		if _in_slot (p, sg): continue
		for v in p.vertices: nrm[v] += p.normal * p.area
	for v, n in zip (ob.data.vertices, nrm): n[:] = n.normalized () if n.length > 1e-9 else v.normal
	L.give_normals (ob, nrm)

def _in_slot (p, sg):
	xs, sec = _slot (sg); c = B (p.center); w = M.BRAKE_RAM['w']; y = (c.y - YLE) * sg; z = c.z - HINGE
	if min (abs (abs (c.x) - x) for x in xs) > w + 1e-4 or z < -0.2905: return False
	(y1, z1), (y0, z0) = sec[2], sec[3]
	return -1e-4 < y < y1 + (y0 - y1) * (z - z1) / (z0 - z1) + 2e-4 and (z < -0.0205 - 1e-4)

def slot_normals ():
	"""the slots' faces flat (after custom_normals)"""
	for nm, sg in (('Up', 1), ('Down', -1)):
		for side in 'RL':
			me = bpy.data.objects['Brake%s%s' % (nm, side)].data; out = [Vector (n.vector) for n in me.corner_normals]; k = 0
			for p in me.polygons:
				if _in_slot (p, sg):
					k += 1
					for li in p.loop_indices: out[li] = p.normal.copy ()
			me.normals_split_custom_set ([tuple (n) for n in out]); me.update ()
			if k < 8: print ('SLOT: only %d faces in' % k, nm, side)

def surfaces (col):
	ya, yb = YLE - LE_H, YLE + LE_H
	xa, xb = SURF['elevon']
	e = reg (wedge ('ElevonR', col, 'panel', xa, xb, ya, yb))
	L.hinge (e, 'elevonR', (xa, YLE, HINGE), (1, 0, 0), 30, toward=(0, -1, 0), rng=(-30, 30))
	l = reg (L.mirrored (e, 'ElevonL', col)); l["dgv_anim"] = 'elevonL'
	xa, xb = SURF['brake']
	u = reg (wedge ('BrakeUpR', col, 'panel', xa, xb, YLE + 0.004, yb))
	L.hinge (u, 'brake', (xa, yb, HINGE), (1, 0, 0), 40, toward=(0, 1, 0))
	brake_slots (u, 1)
	d = reg (wedge ('BrakeDownR', col, 'tps2', xa, xb, ya, YLE - 0.004))
	L.hinge (d, 'brake', (xa, ya, HINGE), (1, 0, 0), 40, toward=(0, -1, 0))
	brake_slots (d, -1)
	reg (L.mirrored (u, 'BrakeUpL', col)); reg (L.mirrored (d, 'BrakeDownL', col))

FIN = dict (  # stations from the wing tip up: (x, y, leading edge z, chord, thickness, how far the outer face has turned from 'down' to 'out')
	# the first two lie in the wing: the fin's root is the wing's tip, a little thicker, so the wing ends inside it
	st=[(7.52, -0.50, -3.21, 3.84, 0.16, 0.0), (7.80, -0.50, -3.63, 3.42, 0.15, 0.0), (8.03, -0.44, -3.98, 3.22, 0.14, 0.45), (8.20, -0.22, -4.28, 3.05, 0.15, 1.0), (8.42, 0.35, -4.80, 2.70, 0.13, 1.0), (9.05, 2.0, -6.30, 1.62, 0.08, 1.0)],
	cant=21.8, rudder=0.70, rudder_from=3, steps=6)

FIN_DENSE = []

def fin_stations ():
	"""the fin's stations with the bend from the wing's plane up into the fin rounded: (dense list, index of each given station)"""
	st = FIN['st']; j = FIN['rudder_from']; n = FIN['steps']
	out, idx = [], []
	for i in range (len (st) - 1):
		idx.append (len (out))
		if i >= j: out.append (st[i]); continue
		p0, p1, p2, p3 = st[max (i - 1, 0)], st[i], st[i + 1], st[min (i + 2, len (st) - 1)]
		for k in range (n):
			t = k / n
			# (Catmull-Rom through the stations)
			out.append (tuple (0.5 * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t ** 3) for a, b, c, d in zip (p0, p1, p2, p3)))
	idx.append (len (out)); out.append (st[-1])
	return out, idx

def fins (col, sol=None):
	f = FIN
	c = math.radians (f['cant'])
	secs = []
	fr = [0.0, 0.05, 0.30, f['rudder']]            # chord fractions of the fixed fin's section
	def th (turn):                                 # its thickness there: a slab in the wing, a tapered section above
		u = min (1.0, max (0.0, turn))
		return [0.0, 0.75 - 0.20 * u, 1.0, 1.0 - 0.38 * u]
	dense, idx = fin_stations ()
	FIN_DENSE.clear ()
	def frame_of (stn):
		x, y, zl, ch, t, turn = stn
		a = (math.pi / 2 - c) * min (1.0, max (0.0, turn))      # the outer face's normal: from straight down to canted out
		return Vector ((math.sin (a), -math.cos (a), 0))
	# the wing's real leading edge lies behind the plan form's line (the subdivided wedge draws in), so at its
	# foot the fin's own edge starts from the wing's: back by that much in the wing's plane, running out up
	# the bend into the fin's line (without this the fin's root stands ahead of the wing: a hooked tab)
	back = 0.0
	if sol is not None:
		x0, y0, z0 = dense[0][0] - 0.04, dense[0][1], dense[0][2] + 0.04 * (dense[0][2] - dense[idx[1]][2]) / (dense[idx[1]][0] - dense[0][0])
		while back < 0.6 and sol.t.ray_cast (B ((x0, 20.0, z0 - back)), Vector ((0, 0, -1.0)))[0] is None: back += 0.005
	INFO['finRootBack'] = round (back, 3)
	for stn in dense:
		x, y, zl, ch, t, turn = stn
		n = frame_of (stn); tk = th (turn)
		FIN_DENSE.append ((stn, n.copy ()))
		u = min (1.0, max (0.0, (y - dense[0][1]) / 0.85)); sh = (back - 0.012) * (1.0 - u * u * (3 - 2 * u)) if back > 0.012 else 0.0
		P = lambda k, sgn: Vector ((x, y, zl - ch * fr[k] - sh * (1.0 - fr[k] / fr[3]))) + n * (sgn * t / 2 * tk[k])
		secs.append ([P (0, 0), P (1, 1), P (2, 1), P (3, 1), P (3, -1), P (2, -1), P (1, -1)])
	if sol is not None:
		# the root (the first station, in the wing) lies on the wing's own skin, and from there to the second
		# station the section swells evenly into the fin's own slab: a glove over the wing's tip without a
		# step, that fills the corner the wing's rounded tip leaves behind the leading edge's line
		j0 = idx[1]
		for j in range (j0):
			stn = dense[j]
			u = j / j0; u = u * u * (3 - 2 * u)
			for k in (1, 2, 3, 4, 5, 6):
				p = secs[j][k]; up = k <= 3
				h = sol.t.ray_cast (B ((p.x, 20.0 if up else -20.0, p.z)), Vector ((0, 0, -1.0 if up else 1.0)))
				lift = (-.012, .003, .007, .009)[min (j, 3)]          # (clear of the wing's skin between the stations; the glove's own edge runs out into it)
				q = Vector ((p.x, (h[0].z if h[0] is not None else stn[1]) + (lift if up else -lift), p.z))
				secs[j][k] = q.lerp (p, u)
	verts = [p for s in secs for p in s]
	faces, mats = [], []
	for j in range (len (secs) - 1):
		for k in range (7):
			k2 = (k + 1) % 7
			faces.append ((j * 7 + k, j * 7 + k2, (j + 1) * 7 + k2, (j + 1) * 7 + k))
			mats.append (1 if k in (0, 6) else 0)
	faces.append (tuple (range (7))); mats.append (0)
	n = len (secs) - 1
	faces.append (tuple (n * 7 + k for k in range (6, -1, -1))); mats.append (0)
	bm = L.mesh_bm (verts, faces)
	for fc, m in zip (bm.faces, mats): fc.material_index = m
	bmesh.ops.recalc_face_normals (bm, faces=bm.faces)
	ob = L.new_object ('FinTmp', bm, col, None, sharp=35.0)
	ob.data.materials.append (L.material ('skin')); ob.data.materials.append (L.material ('tps'))
	parts = L.split_materials (ob, {0: 'FinR', 1: 'FinR_le'}, col)
	# the rudder, and the fixed piece below it
	def tail (name, j0, j1, mat, round_it=False):
		vs = []
		for j in range (j0, j1 + 1):
			x, y, zl, ch, t, turn = dense[j]
			n = frame_of (dense[j])
			zh = zl - ch * f['rudder'] - 0.02
			h = t / 2 * th (turn)[3]
			vs += [Vector ((x, y, zh)) + n * h, Vector ((x, y, zh)) - n * h, Vector ((x, y, zl - ch)) - n * 0.01, Vector ((x, y, zl - ch)) + n * 0.01]
		fs = []
		m = j1 - j0
		for j in range (m):
			for k in range (4):
				k2 = (k + 1) % 4
				fs.append ((j * 4 + k, j * 4 + k2, (j + 1) * 4 + k2, (j + 1) * 4 + k))
		fs.append ((0, 1, 2, 3)); fs.append ((m * 4 + 3, m * 4 + 2, m * 4 + 1, m * 4))
		b2 = L.mesh_bm (vs, fs)
		bmesh.ops.recalc_face_normals (b2, faces=b2.faces)
		if not round_it: return L.new_object (name, b2, col, mat, sharp=35.0)
		# (the rudder: its leading and end edges rounded; the thin trailing edge stays)
		b2.verts.ensure_lookup_table ()
		te = {b2.verts[i * 4 + k].index for i in range (m + 1) for k in (2, 3)}
		return rounded (name, b2, col, mat, [e for e in b2.edges if not all (w.index in te for w in e.verts) and e.calc_face_angle (0.0) > 0.5])
	j = idx[f['rudder_from']]
	stub = tail ('FinStubR', 0, j, 'skin')          # (from the root: behind the wing's end it is the tip's trailing piece)
	fin = L.join ([parts[0], stub], 'FinR')
	L.shade (fin, True, 35.0)
	a, b = dense[j], dense[-1]
	pa = Vector ((a[0], a[1], a[2] - a[3] * f['rudder'])); pb = Vector ((b[0], b[1], b[2] - b[3] * f['rudder']))
	rud = reg (tail ('RudderR', j, len (dense) - 1, 'panel', round_it=True))
	# (where its two actuators sit, and the radius of its nose there)
	s0, s1 = dense[-2], dense[-1]
	hl = lambda s: Vector ((s[0], s[1], s[2] - s[3] * f['rudder']))
	dr = (pb - pa).normalized (); INFO['rudder'] = dict (ref=pa, axis=dr, at=[], R=[])
	for u in RUDDER_ACT:
		q = tuple (p + (r - p) * u for p, r in zip (s0, s1))
		INFO['rudder']['at'].append ((hl (q) - pa).dot (dr)); INFO['rudder']['R'].append (q[4] / 2 * th (q[5])[3])
	# the hinge cove: a dark web in the gap between the fin and the rudder (from inside the fin's end to inside
	# the rudder's nose), so no daylight shows through the hinge line
	cv = []
	for jj in range (j, len (dense)):
		x, y, zl, ch, t, turn = dense[jj]
		n = frame_of (dense[jj]); zh = zl - ch * f['rudder']; h = t / 2 * th (turn)[3] * 0.62
		cv += [Vector ((x, y, zh + 0.012)) + n * h, Vector ((x, y, zh + 0.012)) - n * h, Vector ((x, y, zh - 0.034)) - n * h, Vector ((x, y, zh - 0.034)) + n * h]
	mc = len (dense) - 1 - j
	cf = [(i * 4 + k, i * 4 + (k + 1) % 4, (i + 1) * 4 + (k + 1) % 4, (i + 1) * 4 + k) for i in range (mc) for k in range (4)] + [(0, 1, 2, 3), (mc * 4 + 3, mc * 4 + 2, mc * 4 + 1, mc * 4)]
	b3 = L.mesh_bm (cv, cf)
	bmesh.ops.recalc_face_normals (b3, faces=b3.faces)
	cove = L.new_object ('FinCoveR', b3, col, 'dark', smooth=False)
	L.mirrored (cove, 'FinCoveL', col)
	L.hinge (rud, 'rudderR', pa, pb - pa, 25, toward=(1, 0, 0), rng=(-25, 25))
	L.mirrored (fin, 'FinL', col); L.mirrored (parts[1], 'FinL_le', col)
	l = reg (L.mirrored (rud, 'RudderL', col)); l["dgv_anim"] = 'rudderL'

# ---------------------------------------------------------------- views

def cameras ():
	scn = bpy.context.scene
	def cam (name, eye_dir, dist, fov, target=(0, 0.2, 0.6)):
		c = bpy.data.cameras.new (name); c.angle = math.radians (fov); c.clip_end = 500
		o = bpy.data.objects.new (name, c); scn.collection.objects.link (o)
		t = B (target); d = Vector (eye_dir).normalized ()
		o.location = t + d * dist
		o.rotation_euler = (t - o.location).to_track_quat ('-Z', 'Y').to_euler ()
		return o
	# the concept picture's camera: ahead and to port, about 27 degrees up
	scn.camera = cam ('ConceptCam', B ((-0.5376, 0.349, 0.768)), 25.56, 49.5, target=(-0.41, -1.07, -0.98))
	scn.render.resolution_x = scn.render.resolution_y = 1024
	sun = bpy.data.lights.new ('Sun', 'SUN'); sun.energy = 3.0
	so = bpy.data.objects.new ('Sun', sun); scn.collection.objects.link (so)
	so.rotation_euler = (math.radians (50), math.radians (10), math.radians (-150))

STATIC = {'skin': 'Hull', 'tps': 'HullTps', 'glass': 'Glass', 'inner': 'Inner', 'dark': 'Dark', 'metal': 'Metal'}
STATIC.update (ST.MATS)

def merge_static (col):
	"""the parts that never move become one mesh group per material"""
	sets = {}
	for o in col.objects:
		if o.type != 'MESH' or "dgv_anim" in o or o.get ('dgv_keep') or o.get ('dgv_mech'): continue
		sets.setdefault (o.data.materials[0].name, []).append (o)
	for mat, obs in sets.items ():
		name = STATIC.get (mat, mat.capitalize ())
		obs.sort (key=lambda o: (o.name != name, o.name))
		L.join (obs, name)

# ---------------------------------------------------------------- build

INFO = {}

EYE = (0.0, 1.17, 5.75)       # the pilot's eye
# the seats, where the back meets the cushion: the pilot's in the middle, four for passengers behind
PILOT_SEAT = (0.0, 0.33, 5.58); PASSENGER_SEATS = [(s * 0.62, 0.28, z) for z in (4.95, 4.22) for s in (-1, 1)]

def cabin (col):
	"""what shows through the windows: the pressure shell is opened behind the panes, and inside it stands a
	plain cabin (a lining, the pilot's seat and four for passengers, the glare shield). Not for the virtual cockpit: for the look from outside."""
	shell = bpy.data.objects['CabinShell']; glass = bpy.data.objects['Glass']
	gb = L.bm_of (glass)
	gt = L.BVHTree.FromBMesh (gb)
	bm = L.bm_of (shell)
	zf = ST.CABIN_Z[0] + 1e-3
	# the lining: the cabin's own shell (not the tunnel), a little inside it and facing inwards
	nb = bmesh.new (); vm = {}
	for f in bm.faces:
		if any (B (v.co).z > zf for v in f.verts): continue
		vs = []
		for v in f.verts:
			if v not in vm: vm[v] = nb.verts.new (v.co - v.normal * 0.03)
			vs.append (vm[v])
		nb.faces.new (vs[::-1])
	# the window reveals: a wall from each pane's edge in to the lining (without them one looks past the lining
	# and out through the back of the hull, which has no inner face)
	nb.normal_update (); lt = L.BVHTree.FromBMesh (nb); rim = {}; todo = set (gb.faces); cuts = 0
	def rv (v):
		if v not in rim: rim[v] = (nb.verts.new (v.co), nb.verts.new (lt.find_nearest (v.co)[0]))
		return rim[v]
	while todo:
		pane = {todo.pop ()}; grow = list (pane)
		while grow:
			for e in grow.pop ().edges:
				for f in e.link_faces:
					if f in todo: todo.discard (f); pane.add (f); grow.append (f)
		mid = sum ((f.calc_center_median () for f in pane), Vector ()) / len (pane)
		for e in {e for f in pane for e in f.edges if len (e.link_faces) == 1}:
			(a, a2), (b, b2) = rv (e.verts[0]), rv (e.verts[1])
			f = nb.faces.new ((a, b, b2, a2)); f.normal_update (); cuts += 1
			if f.normal.dot (mid - f.calc_center_median ()) < 0: f.normal_flip ()
	INFO['reveals'] = cuts
	lin = L.new_object ('CabinLining', nb, col, 'cabin', sharp=35.0)
	# the shell opened behind the panes
	near = [f for f in bm.faces if gt.find_nearest (f.calc_center_median ())[3] < 1.3]
	edges = list ({e for f in near for e in f.edges})
	bmesh.ops.subdivide_edges (bm, edges=edges, cuts=2, use_grid_fill=True)
	gone = [f for f in bm.faces if gt.find_nearest (f.calc_center_median ())[3] < 0.36]
	bmesh.ops.delete (bm, geom=gone, context='FACES')
	bmesh.ops.triangulate (bm, faces=[f for f in bm.faces if len (f.verts) > 4])
	L.put (bm, shell); bm.free (); gb.free ()
	# seats and the glare shield
	parts = []
	for x, y, z in [PILOT_SEAT] + PASSENGER_SEATS:
		for w, y0, y1, z0, z1 in ((.25, -.12, 0, -.02, .46), (.25, 0, .62, -.12, -.01), (.13, .62, .84, -.13, -.05)):
			parts.append (L.box ('seat', col, 'seat', (x - w, y + y0, z + z0), (x + w, y + y1, z + z1)))
	parts.append (L.box ('seat', col, 'seat', (-0.52, 1.00, 6.56), (0.52, 1.03, 6.78)))          # the glare shield
	seats = L.join (parts, 'CabinSeats')
	for o in (lin, seats):
		o["orb_flag"] = 0x100; o["dgv_inside"] = 1
	return lin

def machinery (col, sol):
	"""the workshop for dgv_mech, with what the builders need to know of the hull"""
	S = M.Shop (col, reg, sol, L.Surf (sol.bm), W)
	S.port_n, S.retro_n = INFO['port_n'], INFO['retro_n']
	S.eng = ENG; S.elevon_at = ELEVON_ACT
	r = INFO['rudder']; S.rud_ref, S.rud_axis, S.rudder_at = r['ref'], r['axis'], r['at']
	S.rudder_R = lambda h: r['R'][r['at'].index (h)]
	return S

def down_view ():
	"""how far below the horizon the pilot sees over the nose: the steepest straight-ahead line from the eye
	that leaves through the windscreen and meets nothing else of the ship [deg]"""
	import bmesh as _b
	dg = bpy.context.evaluated_depsgraph_get ()
	solid = _b.new (); gl = _b.new ()
	for o in bpy.data.collections['DGV'].all_objects:
		if o.type != 'MESH' or o.get ('dgv_inside'): continue
		me = o.evaluated_get (dg).to_mesh (); me.transform (o.matrix_world)
		(gl if o.name == 'Glass' else solid).from_mesh (me); o.evaluated_get (dg).to_mesh_clear ()
	ts, tg = L.BVHTree.FromBMesh (solid), L.BVHTree.FromBMesh (gl)
	best = None
	for i in range (0, 400):
		a = math.radians (i * 0.1)
		d = B ((0, -math.sin (a), math.cos (a)))
		if tg.ray_cast (B (EYE), d, 30.0)[0] is not None and ts.ray_cast (B (EYE), d, 30.0)[0] is None: best = i * 0.1
	solid.free (); gl.free ()
	return best

def build (stage=99, save=True, merge=True):
	PARTS.clear (); INFO.clear (); STRIPS.clear (); L.GIVEN.clear (); M.LAMPS.clear (); K.LINKS.clear ()
	L.reset_scene ()
	src = L.collection ('Source'); ref = L.collection ('Refs'); col = L.collection ('DGV')
	refs (ref); ref.hide_viewport = True; ref.hide_render = True
	c = cage (src)
	hull = L.applied (c, 'HullAll', col)
	# the same body two levels finer: the shading normals' reference (custom_normals, at the end)
	sub = c.modifiers['subdiv']; sub.levels = 4
	refob = L.applied (c, 'HullRef', src)
	sub.levels = 2
	src.hide_viewport = True; src.hide_render = True
	bm = L.bm_of (hull)
	sol = L.Solid (bm.copy ())          # (the body before anything is cut out of it: fillets, the structure inside)
	TX.body (sol)
	if stage >= 1:
		windscreen_frames (bm)
		INFO['dock'] = cut_nose (bm, col)
		cut_bay (bm, col)
		INFO['radiatorArea'] = cut_radiator (bm, col)
		cut_hatch (bm, col)
		cut_side_windows (bm, col); pane_strips (col)
	if stage >= 2:
		cut_gear_doors (bm, col)
		INFO['hover'] = cut_hover (bm, col)
		INFO['retro'] = cut_retro (bm, col)
		INFO['rcs'] = cut_rcs (bm, col)
	L.put (bm, hull); bm.free ()
	L.split_materials (hull, {SKIN: 'Hull', TPS: 'HullTps', GLASS: 'Windscreen'}, col)
	if stage >= 1:
		INFO['engines'] = engines (col, sol)
		surfaces (col)
		fins (col, sol)
	shop = None
	if stage >= 2:
		shop = machinery (col, sol); M.build (shop, sys.modules[__name__])
	if stage >= 3:
		obs, INFO['structure'] = ST.build (col, sol, section, W, FIN_DENSE, POD_SOL)
	if merge: merge_static (col)
	if stage >= 3 and merge: fin_plates (bpy.data.objects['Hull']); pane_ring (bpy.data.objects['Hull']); fine_details (col)
	if stage >= 3 and merge:
		cabin (col); M.cabin (col, shop, EYE); shop.finish (col)
		INFO['lamps'] = [dict (l) for l in M.LAMPS]; INFO['links'] = list (K.LINKS); INFO['tally'] = {k: v for k, v in shop.tally.items () if k != '_'}
		INFO['texelsPerMetre'] = TX.unwrap (col)
		rs = L.RefSkin (refob)
		INFO['seams'] = TX.seams (col, rs, src)
		INFO['normalsSet'] = L.custom_normals (col, [rs] + [L.RefSkin (o, soft=30.0, hard=50.0) for o in POD_REF])
		slot_normals (); throats (col)
		INFO['mechAtlas'] = MU.unwrap (col)
		thin (); M.split_bells (col); print ('struts:', M.split_gear (col, GEAR)); print ('bay tub, rest:', M.split_bay (col)); print ('airlock opening:', M.airlock_opening ()); print ('nose chamber:', M.nose_chamber ())
		import dgv_export; print ('tucked in:', M.tuck (col, lambda: L.pose (dgv_export.POSES['flight']))); L.pose ({'gear': 1})
	for o in [refob] + POD_REF:
		me = o.data; bpy.data.objects.remove (o, do_unlink=True); bpy.data.meshes.remove (me)
	POD_REF.clear ()
	radiator_motion (col)
	cameras ()
	if save: bpy.ops.wm.save_as_mainfile (filepath=os.path.join (HERE, 'dgv.blend'))
	return INFO

def paint_info ():
	"""the numbers the painter (dgv_paint.py) draws by (after build ())"""
	return {'yle': YLE, 'plan': W_KEYS, 'bay': BAY, 'radiator': RAD, 'hatch': {'z': 4.75, 'w': 0.84}, 'surf': SURF, 'hinge': HINGE,
	        'fin': [list (s) for s in FIN['st']], 'finBack': INFO.get ('finRootBack', 0), 'rcs': INFO.get ('rcs'), 'sideWindows': SIDE_WIN, 'registration': 'DGV-501', 'regAt': REG, 'panes': INFO.get ('panes'), 'strips': INFO.get ('strips'), 'placards': INFO.get ('placards'), 'sections': {str (k): [list (p) for p in v] for k, v in TOP_KEYS.items ()}, 'tipz': TIPZ,
	        'eng': ENG, 'hover': INFO.get ('hover'), 'retro': INFO.get ('retro'), 'gear': {k: list (v['well']) for k, v in GEAR.items ()},
	        'joints': {'z': [8.8, ST.Z_CAB, ST.Z_FWD, ST.Z_AFT, -6.0], 'x': [1.2, 2.8, 4.8, 7.6]}}

def hardpoints ():
	"""what the vessel code needs to know besides the hinges (after build ())"""
	g = GEAR
	ground = g['main']['axle'][1] - g['main']['r']
	return {
		'dock': INFO.get ('dock'), 'engines': INFO.get ('engines'), 'hover': INFO.get ('hover'), 'retro': INFO.get ('retro'), 'rcs': INFO.get ('rcs'),
		'gear': {'nose': {'pivot': list (g['nose']['pivot']), 'axle': list (g['nose']['axle']), 'wheelRadius': g['nose']['r']},
		         'main': {'pivot': list (g['main']['pivot']), 'axle': list (g['main']['axle']), 'wheelRadius': g['main']['r'], 'note': 'right-hand leg; the left is mirrored'},
		         'strut': {k: dict (v) for k, v in M.STRUT.items ()},
		         'touchdown': [[0, round (ground, 3), g['nose']['axle'][2]], [-g['main']['axle'][0], round (ground, 3), g['main']['axle'][2]], [g['main']['axle'][0], round (ground, 3), g['main']['axle'][2]]]},
		'bay': {'z': [BAY['z0'], BAY['z1']], 'halfWidth': BAY['half'], 'hingeX': BAY['hinge'], 'floor': BAY['floor']},
		'eye': list (EYE), 'lamps': INFO.get ('lamps'),
		'radiator': {'panels': 4, 'areaOneFace': round (INFO.get ('radiatorArea', 0.0), 2), 'note': 'two arms of two panels each; one face of all four panels'},
	}
