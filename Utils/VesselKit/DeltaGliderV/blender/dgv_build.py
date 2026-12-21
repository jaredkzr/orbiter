# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V hull, modelled in Blender (run inside Blender; see README.md).

    import dgv_build; dgv_build.build ()

The body is one subdivision surface over a low-poly control cage (HullCage, kept in the Source
collection). The functional parts are cut out of the applied surface or built to fit it. Every
moving part carries its hinge as object properties (dgv_anim, dgv_ref, dgv_axis, dgv_angle, ...).

Design numbers are in Orbiter's frame: x right, y up, z forward, metres, origin at the centre of mass."""

import math, os, sys
import bpy, bmesh
import numpy as np
from mathutils import Vector, Matrix

HERE = os.path.dirname (os.path.abspath (__file__))
if HERE not in sys.path: sys.path.insert (0, HERE)
import dgv_lib as L
import dgv_struct as ST
import dgv_tex as TX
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
# the cabin's facets: the windscreen is two flat panes in a V (centre post foremost). Cage points moved
# along z (station, point): dz, and creased cage edges
WS_BASE, WS_TOP = 7.3, 6.15
CABIN_DZ = {(WS_BASE, 1): -0.50, (WS_BASE, 2): -0.72, (WS_BASE, 3): -0.62, (WS_BASE, 4): -0.25,
            (WS_TOP, 1): None, (WS_TOP, 2): -0.62, (WS_TOP, 3): -0.42, (WS_TOP, 4): -0.15}   # None: placed so the pane is flat
# creases along the ship (point index: [(from station, to station, crease)]) and across it (station: [(from point, to point, crease)])
# (sharp round the windscreen's facets; behind it the cabin's edges are firm but rounded, and fade into the body:
# a full crease that stops at a corner leaves a hard ridge with a kink in the skin above the side panes)
CREASE_Z = {1: [(8.7, 8.0, 0.3), (8.0, 7.7, 0.8), (7.7, WS_BASE, 1.0), (WS_TOP, 5.4, 0.7), (5.4, 4.5, 0.6), (4.5, 3.6, 0.45)],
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

PANES = [(STATIONS.index (WS_BASE), 0)]      # cage faces (station index, point index) that are windscreen panes

def cage (col):
	secs = [section (z) for z in STATIONS]
	# the cabin's facets
	for (zs, k), dz in CABIN_DZ.items ():
		j = STATIONS.index (zs)
		x, y, z = secs[j][k]
		if dz is None:          # in the plane of the pane's other three corners
			a, b, d = Vector (secs[j - 1][k - 1]), Vector (secs[j][k - 1]), Vector (secs[j - 1][k])
			n = (b - a).cross (d - a)
			z = a.z - (n.x * (x - a.x) + n.y * (y - a.y)) / n.z
		else: z += dz
		secs[j][k] = (x, y, z)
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
PARTS = {}          # name: object

def reg (ob): PARTS[ob.name] = ob; return ob

# the windscreen's panes, cut into the flat facets of the V: of the scale of the Shuttle's forward panes
# (0.89 m on the diagonal inside), not the whole facet. Each a rhombus beside the centre post; its lower
# edge near the facet's (the view over the nose). margin: off the post [m]; below: above the facet's
# lower edge; area: the glass [m2]; frame: its width; sink: the glass below the skin
WS_PANE = dict (margin=0.06, below=0.06, area=0.31, frame=0.05, sink=0.02)

def windscreen_frames (bm):
	"""on each facet a pane: the facet turns skin, the pane is cut into it; its rim becomes a frame and
	the glass sits a little in"""
	groups = {}
	for f in bm.faces:
		if f.material_index != GLASS: continue
		c = f.calc_center_median ()
		groups.setdefault ((c.x > 0, abs (f.normal.x) > 0.2), []).append (f)
	panes = []
	for fs in groups.values ():
		n = sum ((f.normal * f.calc_area () for f in fs), Vector ()).normalized ()
		c = sum ((f.calc_center_median () * f.calc_area () for f in fs), Vector ()) / sum (f.calc_area () for f in fs)
		t = (Vector ((0, 0, 1)) - n * n.z).normalized ()          # up the slope
		a = t.cross (n).normalized ()                             # across it
		fset = set (fs)
		bound = [e for f in fs for e in f.edges if sum (1 for g in e.link_faces if g in fset) == 1]
		seg = [((e.verts[0].co - c).dot (a), (e.verts[0].co - c).dot (t), (e.verts[1].co - c).dot (a), (e.verts[1].co - c).dot (t)) for e in bound]
		hmin = min (min (s[1], s[3]) for s in seg)
		def across (h):       # the facet's extent across the slope at height h
			xs = [s0 + (s2 - s0) * (h - h0) / (h2 - h0) for s0, h0, s2, h2 in seg if (h0 - h) * (h2 - h) <= 0 and h0 != h2]
			return min (xs), max (xs)
		# a rhombus: its inner side parallel to the centre post (the post between the panes keeps its
		# width), its lower and upper sides level, all four sides alike
		vin = sorted ({v for e in bound for v in e.verts if abs (v.co.x) < 0.01}, key=lambda v: (v.co - c).dot (t))
		pin = Vector (((vin[0].co - c).dot (a), (vin[0].co - c).dot (t)))
		d2 = Vector (((vin[-1].co - c).dot (a), (vin[-1].co - c).dot (t))) - pin; d2.normalize ()
		u2 = Vector ((-1.0 if pin.x > 0 else 1.0, 0.0))                      # level, away from the post
		n2 = Vector ((d2.y, -d2.x))
		if n2.dot (u2) < 0: n2 = -n2                                            # off the post, into the facet
		sn = abs (u2.x * d2.y - u2.y * d2.x)                                     # (sine of the rhombus' angle)
		k = WS_PANE['frame']
		side = math.sqrt (WS_PANE['area'] / sn) + 2 * k / sn
		hb = pin.y + WS_PANE['below'] - n2.y * WS_PANE['margin']               # (the post's line at this height ...)
		p0 = pin + d2 * ((hb - pin.y) / d2.y) + n2 * WS_PANE['margin']          # (... and off it by the margin)
		def quad (k):         # the pane's outline, k [m] in from the frame's
			q0 = p0 + (u2 + d2) * (k / sn); L2 = side - 2 * k / sn
			return [B (c + a * q.x + t * q.y) for q in (q0, q0 + u2 * L2, q0 + u2 * L2 + d2 * L2, q0 + d2 * L2)]
		for q in (p0 + u2 * side, p0 + u2 * side + d2 * side, p0 + d2 * side):          # (inside the facet?)
			lo, hi = across (q.y)
			if not (lo + 0.03 < q.x < hi - 0.03): print ('windscreen: a pane corner is off its facet', q)
		for f in fs: f.material_index = SKIN
		panes.append ((quad (0.0), quad (WS_PANE['frame']), B (n), n))
	# the frame's outline cut first, then the glass inside it, sunk a little: the frame between them
	# slopes down to it
	for outer, inner, out, nb in panes:
		L.cut_patch (bm, outer, out, reach=0.2)
		g = L.cut_patch (bm, inner, out, reach=0.2)
		for f in g: f.material_index = GLASS
		for v in {v for f in g for v in f.verts}: v.co -= nb * WS_PANE['sink']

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
	# the well the collar is stowed in (seen from ahead: its wall and floor)
	L.revolve ([(rw, -0.03), (rw, -nz['well']), (0.0, -nz['well'])], 'DockWell', col, 'inner', dock, n=n)
	# the collar's two stages and the ring (modelled stowed: the ring's face just behind the joint)
	zf = nz['face']; r = nz['ring_r']; bo = nz['bore']
	ring = reg (L.revolve ([(bo, zf - 0.27), (r, zf - 0.27), (r, zf - 0.03), (r - 0.05, zf), (bo + 0.02, zf), (bo, zf - 0.03), (bo, zf - 0.27)], 'DockRing', col, 'metal', dock, n=n))
	hatch = reg (L.revolve ([(0.0, zf - 0.22), (bo, zf - 0.22), (bo, zf - 0.26), (0.0, zf - 0.26)], 'DockHatch', col, 'dark', dock, n=n))
	c2 = reg (L.revolve ([(bo + 0.01, zf - 0.27), (bo + 0.045, zf - 0.27), (bo + 0.045, zf - 0.95), (bo + 0.01, zf - 0.95), (bo + 0.01, zf - 0.27)], 'DockCollar2', col, 'blanket', dock, n=n))
	c1 = reg (L.revolve ([(bo + 0.055, zf - 0.30), (bo + 0.09, zf - 0.30), (bo + 0.09, zf - 0.98), (bo + 0.055, zf - 0.98), (bo + 0.055, zf - 0.30)], 'DockCollar1', col, 'metal', dock, n=n))
	for ob in (ring, hatch, c2): L.slide (ob, 'nose', (0, 0, nz['travel']), t=(0.45, 1.0))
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
			reg (ob); L.thicken (ob, 0.05)
			L.hinge (ob, 'bay', (s * b['hinge'], yh, 0), (0, 0, 1), 150, toward=(0, 1, 0))
	# frames inside the bay, so the open bay reads as structure
	for k in range (6):
		z = b['z0'] + (b['z1'] - b['z0']) * (k + 0.5) / 6
		for s in (1, -1):
			L.box ('BayFrame', col, 'inner', (min (s * b['half'], s * b['hinge']), b['floor'], z - 0.04), (max (s * b['half'], s * b['hinge']), min (yh - 0.08, 1.17), z + 0.04))
	L.join ([o for o in col.objects if o.name.startswith ('BayFrame')], 'BayFrames')

RAD = dict (z0=-6.75, z1=-2.75, x0=0.03, x1=1.06, t=0.04, open=42)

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
				reg (ob); L.thicken (ob, r['t'])
				if first: L.hinge (ob, 'radiator', (xa, ym, zm), ax, r['open'], toward=(0, 1, 0))
				else: L.hinge (ob, 'radiator', Vector ((xb, ym, zm)) - n * (r['t'] + 0.008), ax, 180, toward=(0, -1, 0), parent='Radiator1' + side + '_a')
	return area

def cut_hatch (bm, col):
	surf = L.Surf (bm)
	z, w = 4.75, 0.84
	y = surf.top (0, z)
	fs = L.cut_patch (bm, L.rounded_rect ((0, y, z), (1, 0, 0), (0, 0, 1), w, w, 0.16), (0, 1, 0), reach=0.3)
	ob = reg (L.take (bm, fs, 'Hatch', col, 'panel'))
	L.well (ob, 'HatchWell', col, (0, -0.11, 0), taper=0.05)          # (shallow: the cabin's pressure shell is 0.14 m under the skin)
	L.thicken (ob, 0.05)
	L.hinge (ob, 'hatch', (0, surf.top (0, z - w / 2), z - w / 2), (1, 0, 0), 110, toward=(0, 1, 0))

# the side panes: slim parallelograms on the cabin's flat walls, their ends leaning back with the windscreen
SIDE_WIN = dict (at=((5.22, 1.02), (4.42, 1.04)), len=0.58, h=0.24, lean=1.3)

def cut_side_windows (bm, col):
	"""two framed panes on each of the cabin's flat side walls"""
	surf = L.Surf (bm)
	glass, frames = [], []
	for s in (1, -1):
		for z, y in SIDE_WIN['at']:
			p, n = surf.ray ((s * 4.0, y, z), (-s, 0, 0))
			u, v = L.frame (n, (0, 0, 1))
			if v.y < 0: v = -v
			def pane (a, b):          # a parallelogram leaning back with the windscreen
				k = SIDE_WIN['lean']
				return [p + u * (sx * a - k * sy * b) + v * (sy * b) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
			fs = L.cut_patch (bm, pane (SIDE_WIN['len'] / 2, SIDE_WIN['h'] / 2), n, reach=0.25)
			g = L.take (bm, fs, 'SideWindow', col, 'glass')
			for vt in g.data.vertices: vt.co -= B (n) * 0.02
			glass.append (g)
			fs = L.cut_patch (bm, pane (SIDE_WIN['len'] / 2 + 0.06, SIDE_WIN['h'] / 2 + 0.05), n, reach=0.25)
			f = L.take (bm, fs, 'SideFrame', col, 'tps2')
			L.thicken (f, 0.03)
			frames.append (f)
	L.join (glass, 'SideWindows')
	L.join (frames, 'SideWindowFrames')

GEAR = dict (nose=dict (pivot=(0, -0.95, 7.0), axle=(0, -2.74, 7.0), r=0.33, w=0.18, track=0.14, well=(-0.33, 0.33, 4.75, 7.35), top=-0.42),
             main=dict (pivot=(3.0, -0.68, -0.6), axle=(3.0, -2.70, -0.6), r=0.37, w=0.20, track=0.13, well=(0.55, 3.15, -1.05, -0.15), split=1.75, top=-0.56))

def cut_gear_doors (bm, col):
	g = GEAR['nose']; x0, x1, z0, z1 = g['well']
	fs = L.cut_patch (bm, [(x0, -1.3, z1), (x1, -1.3, z1), (x1, -1.3, z0), (x0, -1.3, z0)], (0, -1, 0), reach=0.5)
	tmp = L.take (bm, fs, 'NoseGearTmp', col, 'tps2')
	L.well (tmp, 'GearWellNose', col, (0, 1, 0), floor=g['top'])
	surf = L.Surf (L.bm_of (tmp))
	for ob, s in zip (L.split_side (tmp, ('GearDoorNoseR', 'GearDoorNoseL'), col), (1, -1)):
		reg (ob); L.thicken (ob, 0.03)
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
		L.thicken (a, 0.03); L.thicken (tmp, 0.03)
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
		L.revolve ([(0.0, 0.0), (0.30, 0.0), (0.16, 0.38), (0.0, 0.38)], 'HoverNozzle' + name, col, 'dark', (x, y + 0.04, z), n=20, axis=(0, 1, 0))
		b2 = L.bm_of (tmp)
		bmesh.ops.bisect_plane (b2, geom=list (b2.verts) + list (b2.edges) + list (b2.faces), dist=1e-5, plane_co=B ((x, 0, 0)), plane_no=(1, 0, 0))
		right = [f for f in b2.faces if f.calc_center_median ().x > x]
		a = L.take (b2, right, 'HoverDoor%s_a' % name, col, 'tps2')
		L.put (b2, tmp); b2.free (); tmp.name = 'HoverDoor%s_b' % name; L.shade (tmp)
		for ob, sx in ((a, 1), (tmp, -1)):
			reg (ob); L.thicken (ob, 0.03)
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
		L.thicken (ob, 0.025)
		vv = v if v.y > 0 else -v                 # (hinged along the upper edge)
		L.hinge (ob, 'retro', p + vv * 0.17, u, 100, toward=n)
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
	pod = L.revolve (prof, 'NacelleR', col, 'skin', (e['x'], e['y'], 0), n=48)
	# the bell: outside (with a rolled lip), inside, the throat and the chamber behind it (inside the fairing)
	out_p, in_p = [], []
	for i in range (17):
		t = i / 16
		z = e['throat'] + (e['exit'] - e['throat']) * t
		r = 0.22 + (e['exit_r'] - 0.22) * (1 - (1 - t) ** 2) ** 0.75
		out_p.append ((r, z)); in_p.append ((r - 0.022, z))
	rx, zx = out_p[-1]
	lip = [(rx + 0.012, zx + 0.035), (rx + 0.016, zx + 0.012), (rx + 0.010, zx - 0.006), (rx - 0.010, zx - 0.006)]
	bell = [(0.20, -7.02)] + out_p[:-1] + lip + in_p[::-1] + [(0.150, e['throat'] + 0.09), (0.19, e['throat'] + 0.22), (0.0, e['throat'] + 0.25)]
	b = L.revolve (bell, 'BellR', col, 'tps2', (e['x'], e['y'], 0), n=48)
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
	L.mirrored (pod, 'NacelleL', col); L.mirrored (b, 'BellL', col)
	return [{'name': 'Main' + side, 'pos': [s * e['x'], e['y'], e['exit']], 'dir': [0, 0, -1], 'exitR': e['exit_r']} for s, side in ((1, 'R'), (-1, 'L'))]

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

def surfaces (col):
	ya, yb = YLE - LE_H, YLE + LE_H
	xa, xb = SURF['elevon']
	e = reg (wedge ('ElevonR', col, 'panel', xa, xb, ya, yb))
	L.hinge (e, 'elevonR', (xa, YLE, HINGE), (1, 0, 0), 30, toward=(0, -1, 0), rng=(-30, 30))
	l = reg (L.mirrored (e, 'ElevonL', col)); l["dgv_anim"] = 'elevonL'
	xa, xb = SURF['brake']
	u = reg (wedge ('BrakeUpR', col, 'panel', xa, xb, YLE + 0.004, yb))
	L.hinge (u, 'brake', (xa, yb, HINGE), (1, 0, 0), 40, toward=(0, 1, 0))
	d = reg (wedge ('BrakeDownR', col, 'tps2', xa, xb, ya, YLE - 0.004))
	L.hinge (d, 'brake', (xa, ya, HINGE), (1, 0, 0), 40, toward=(0, -1, 0))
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
				q = Vector ((p.x, (h[0].z if h[0] is not None else stn[1]) + (0.009 if up else -0.009), p.z))          # (clear of the wing's skin between the stations)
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
	rud = reg (tail ('RudderR', j, len (dense) - 1, 'panel', round_it=True))
	a, b = dense[j], dense[-1]
	pa = Vector ((a[0], a[1], a[2] - a[3] * f['rudder'])); pb = Vector ((b[0], b[1], b[2] - b[3] * f['rudder']))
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

def wheel (name, col, c, r, w):
	"""a tyre: bead, bulged side wall, shoulder, and a tread with three grooves"""
	g = 0.007
	half = [(r * 0.60, 0.40), (r * 0.70, 0.47), (r * 0.82, 0.50), (r * 0.92, 0.46), (r * 0.975, 0.36), (r, 0.26),
	        (r, 0.19), (r - g, 0.175), (r - g, 0.135), (r, 0.12), (r, 0.03), (r - g, 0.02)]
	p = [(rr, -w * t) for rr, t in half] + [(rr, w * t) for rr, t in half[::-1]]
	return L.revolve (p, name, col, 'tyre', c, n=32, axis=(1, 0, 0))

def hub (col, c, r, w):
	"""a wheel: rim flanges, a dished disc each side, the hub cap"""
	half = [(0.0, 0.5 + 0.03 / w), (r * 0.15, 0.5 + 0.03 / w), (r * 0.19, 0.5 + 0.012 / w), (r * 0.20, 0.30), (r * 0.48, 0.22), (r * 0.54, 0.40), (r * 0.56, 0.5 + 0.006 / w),
	        (r * 0.62, 0.5 + 0.006 / w), (r * 0.62, 0.38)]
	p = [(rr, -w * t) for rr, t in half] + [(rr, w * t) for rr, t in half[::-1]]
	return L.revolve (p, 'm', col, 'metal', c, n=24, axis=(1, 0, 0))

def strut (col, a, b, prof, n=16):
	"""a turned part between two Orbiter points: prof = [(radius, fraction of the way)]"""
	a = Vector (a); b = Vector (b); ax = b - a; ln = ax.length
	return L.revolve ([(0.0, prof[0][1] * ln)] + [(r, t * ln) for r, t in prof] + [(0.0, prof[-1][1] * ln)], 'm', col, 'metal', a, n=n, axis=ax)

def leg (name, col, g, drag):
	"""a landing gear leg with twin wheels, modelled down"""
	P = Vector (g['pivot']); A = Vector (g['axle'])
	mid = P + (A - P) * 0.55
	R = 0.075
	# the shock strut: trunnion collar, the cylinder with its gland, the piston, the axle's fork
	metal = [strut (col, P, mid, [(R + 0.022, 0.0), (R + 0.022, 0.07), (R + 0.004, 0.09), (R, 0.10), (R, 0.86), (R + 0.012, 0.88), (R + 0.012, 0.955), (R + 0.004, 0.97), (R - 0.012, 1.0)]),
	         strut (col, mid, A, [(0.050, 0.0), (0.050, 0.72), (0.066, 0.76), (0.072, 0.90), (0.072, 1.06)]),
	         strut (col, A - Vector ((g['track'] + g['w'] / 2, 0, 0)), A + Vector ((g['track'] + g['w'] / 2, 0, 0)), [(0.036, 0.0), (0.045, 0.02), (0.045, 0.98), (0.036, 1.0)], n=12),
	         # the drag brace, with its end lugs
	         strut (col, P + Vector (drag), P + (A - P) * 0.5, [(0.045, 0.0), (0.045, 0.06), (0.030, 0.09), (0.030, 0.91), (0.045, 0.94), (0.045, 1.0)], n=12)]
	# the torque links: two flat arms from the cylinder's gland and the fork to their knee
	knee = mid + (A - mid) * 0.42 + Vector ((0, 0.0, -0.27))
	for a0, a1 in ((mid + (P - mid) * 0.06 + Vector ((0, 0, -R)), knee), (A + (mid - A) * 0.16 + Vector ((0, 0, -0.07)), knee)):
		for sx in (0.045, -0.045):
			metal.append (L.tube ('m', col, 'metal', a0 + Vector ((sx, 0, 0)), a1 + Vector ((sx, 0, 0)), 0.016, n=8))
	metal.append (L.tube ('m', col, 'metal', knee - Vector ((0.07, 0, 0)), knee + Vector ((0.07, 0, 0)), 0.022, n=10))
	# the brake line down the piston's back and a steering/retract actuator beside the cylinder
	metal.append (L.tube ('m', col, 'metal', mid + (P - mid) * 0.5 + Vector ((0.0, 0, 0.085)), A + (mid - A) * 0.15 + Vector ((0, 0, 0.078)), 0.008, n=6))
	side = Vector ((0, 1, 0)).cross (Vector (drag).normalized ()) * 0.11          # (beside the leg, along the hinge: it folds into the well with it)
	metal.append (strut (col, P + side + Vector ((0, -0.05, 0)), mid + (P - mid) * 0.25 + side * 0.95, [(0.030, 0.0), (0.030, 0.55), (0.018, 0.57), (0.018, 1.0)], n=10))
	tyres = []
	for s in (1, -1):
		c = A + Vector ((s * g['track'], 0, 0))
		tyres.append (wheel ('t', col, c, g['r'], g['w']))
		metal.append (hub (col, c, g['r'], g['w']))
	m = reg (L.join (metal, name)); t = reg (L.join (tyres, name + '_tyre'))
	return m, t

def gear (col):
	g = GEAR['nose']
	m, t = leg ('GearNose', col, g, (0, 0.0, -0.75))
	P = Vector (g['pivot'])
	a = math.degrees (math.atan2 (1, 0))
	L.hinge (m, 'gear', P, (1, 0, 0), 95, toward=(0, 0, -1), rest=1.0, t=(0.2, 1.0))
	m["dgv_angle"] = -m["dgv_angle"]; L.same_hinge (t, m)
	g = GEAR['main']
	m, t = leg ('GearMainR', col, g, (-0.75, 0.0, 0))
	L.hinge (m, 'gear', g['pivot'], (0, 0, 1), 84, toward=(-1, 0, 0), rest=1.0, t=(0.2, 1.0))
	m["dgv_angle"] = -m["dgv_angle"]; L.same_hinge (t, m)
	reg (L.mirrored (m, 'GearMainL', col)); reg (L.mirrored (t, 'GearMainL_tyre', col))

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
		if o.type != 'MESH' or "dgv_anim" in o: continue
		sets.setdefault (o.data.materials[0].name, []).append (o)
	for mat, obs in sets.items ():
		name = STATIC.get (mat, mat.capitalize ())
		obs.sort (key=lambda o: (o.name != name, o.name))
		L.join (obs, name)

# ---------------------------------------------------------------- build

INFO = {}

EYE = (0.45, 1.17, 6.00)      # the pilot's eye (right seat's mirror image on the left)

def cabin (col):
	"""what shows through the windows: the pressure shell is opened behind the panes, and inside it stands a
	plain cabin (a lining, four seats, the glare shield). Not for the virtual cockpit: for the look from outside."""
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
	for s in (1, -1):
		for z in (EYE[2] - 0.12, EYE[2] - 1.22):
			for lo, hi in (((0.22, 0.12, z - 0.02), (0.68, 0.24, z + 0.42)), ((0.22, 0.24, z - 0.12), (0.68, 0.92, z - 0.02)), ((0.33, 0.92, z - 0.13), (0.57, 1.16, z - 0.05))):
				dy = EYE[1] - 1.10
				lo2 = (min (s * lo[0], s * hi[0]), lo[1] + dy, lo[2]); hi2 = (max (s * lo[0], s * hi[0]), hi[1] + dy, hi[2])
				parts.append (L.box ('seat', col, 'seat', lo2, hi2))
	parts.append (L.box ('seat', col, 'seat', (-0.52, 0.66, 6.30), (0.52, 0.72, 6.62)))          # the glare shield
	parts.append (L.box ('seat', col, 'seat', (-0.50, 0.20, 6.42), (0.50, 0.66, 6.48)))          # the panel under it
	seats = L.join (parts, 'CabinSeats')
	for o in (lin, seats):
		o["orb_flag"] = 0x100; o["dgv_inside"] = 1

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
	PARTS.clear (); INFO.clear (); L.GIVEN.clear ()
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
	if stage >= 1:
		windscreen_frames (bm)
		INFO['dock'] = cut_nose (bm, col)
		cut_bay (bm, col)
		INFO['radiatorArea'] = cut_radiator (bm, col)
		cut_hatch (bm, col)
		cut_side_windows (bm, col)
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
	if stage >= 2:
		gear (col)
	if stage >= 3:
		obs, INFO['structure'] = ST.build (col, sol, section, W, FIN_DENSE, POD_SOL)
	if merge: merge_static (col)
	if stage >= 3 and merge:
		cabin (col)
		INFO['texelsPerMetre'] = TX.unwrap (col)
		rs = L.RefSkin (refob)
		INFO['seams'] = TX.seams (col, rs, src)
		INFO['normalsSet'] = L.custom_normals (col, [rs] + [L.RefSkin (o, soft=30.0, hard=50.0) for o in POD_REF])
	for o in [refob] + POD_REF:
		me = o.data; bpy.data.objects.remove (o, do_unlink=True); bpy.data.meshes.remove (me)
	POD_REF.clear ()
	cameras ()
	if save: bpy.ops.wm.save_as_mainfile (filepath=os.path.join (HERE, 'dgv.blend'))
	return INFO

def paint_info ():
	"""the numbers the painter (dgv_paint.py) draws by (after build ())"""
	return {'yle': YLE, 'plan': W_KEYS, 'bay': BAY, 'radiator': RAD, 'hatch': {'z': 4.75, 'w': 0.84}, 'surf': SURF, 'hinge': HINGE,
	        'fin': [list (s) for s in FIN['st']], 'rcs': INFO.get ('rcs'), 'sideWindows': SIDE_WIN, 'registration': 'DGV-501', 'tipz': TIPZ,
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
		         'touchdown': [[0, round (ground, 3), g['nose']['axle'][2]], [-g['main']['axle'][0], round (ground, 3), g['main']['axle'][2]], [g['main']['axle'][0], round (ground, 3), g['main']['axle'][2]]]},
		'bay': {'z': [BAY['z0'], BAY['z1']], 'halfWidth': BAY['half'], 'hingeX': BAY['hinge'], 'floor': BAY['floor']},
		'eye': list (EYE),
		'radiator': {'panels': 4, 'areaOneFace': round (INFO.get ('radiatorArea', 0.0), 2), 'note': 'two arms of two panels each; one face of all four panels'},
	}
