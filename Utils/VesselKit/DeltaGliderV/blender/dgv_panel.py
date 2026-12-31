# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's panel in real parts: its pages.

    blender -b --factory-startup -P dgv_panel.py -- <work dir> [<export dir>]

builds the pages from code (dgv_panel_kit.py has the parts), gives them their places on the shared atlas, and writes for each page
Meshes/DeltaGliderV/dgvp*.msh and Src/Vessel/DeltaGliderV/DgvPanel*.h, then dgv_panel.blend and <work dir>/panel.npz, from which
dgv_panel_paint.py (outside Blender) paints the textures. With an export dir meshes, headers and the .blend all go there instead."""

import hashlib, json, math, os, sys
import bpy, bmesh
import numpy as np
from mathutils import Vector, Matrix
sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))
import dgv_panel_kit as kit
from dgv_panel_kit import *
import orbiter_msh as om
import dgv_seat, dgv_lock, dgv_nose
import dgv_cabin, dgv_cabin_uv

# ---------------------------------------------------------------- the Main page

def LIP ():
	"""the glare shield's edge over the panel: a rounded roll"""
	pr = [(440.5, -6), (440.2, 3), (439.0, 8.2), (436.6, 11.6), (433.6, 12.6), (431.0, 11.4), (429.4, 8.2), (428.8, 3), (428.8, -13)]; fine = []
	for i in range (len (pr) - 1):          # (rounded by a spline through the points)
		a, b, c, d = pr[max (0, i - 1)], pr[i], pr[i + 1], pr[min (len (pr) - 1, i + 2)]
		for j in range (3): t = j / 3; fine.append (tuple (.5 * (2 * b[q] + (c[q] - a[q]) * t + (2 * a[q] - 5 * b[q] + 4 * c[q] - d[q]) * t * t + (3 * b[q] - a[q] - 3 * c[q] + d[q]) * t ** 3) for q in (0, 1)))
	return fine + [pr[-1]]

def main_page ():
	p = Page ('main', 436); C = p.C
	C.loft (rr (1, 434, 1919, 1083), [(0, -14), (0, -13.9)], 'black', 'black');
	p.plate (1, 441, 1919, 513.5, 'strip')
	for b in ((3, 517, 352, 1083), (355, 517, 781, 940), (355, 943, 781, 1083), (784, 517, 1138, 1083), (1141, 517, 1565, 940), (1141, 943, 1565, 1083), (1568, 517, 1917, 1083)): p.plate (*b)
	for i, (x, y) in enumerate (((340, 529), (12, 1066), (340, 1066), (367, 1070), (769, 1070), (795, 1072), (1127, 1072), (1153, 1070), (1155, 955), (1905, 529), (1580, 1072), (1905, 1066))): p.screw (x, y, 5.0, (25, 60, 110, 155)[i % 4])
	# the strip: alarms, head-up display, lights, clocks
	p.alarm ('BtnMasterWarning', 66, 456, 'MASTER|WARNING', 92, 44, 'lampr', 'warning', '#b98a86'); p.alarm ('BtnMasterCaution', 172, 456, 'MASTER|CAUTION', 92, 44, 'lampa', 'caution', '#b9a076')
	p.cap (238, 570, 449, 'HUD', 13); p.cap (660, 1128, 449, 'LIGHTS', 13); p.cap (1262, 1890, 449, 'CHRONOMETER', 13)
	for i, (n, l) in enumerate ((('Off', 'OFF'), ('Orbit', 'ORBIT'), ('Surf', 'SURF'), ('Dock', 'DOCK'), ('Colour', 'COLOUR'))): p.key ('KeyHud' + n, 266 + i * 67, 463, 56, 40, l, 11.5, KEYW)
	for i, (n, l) in enumerate ((('Landing', 'LANDING'), ('Nav', 'NAV'), ('Strobe', 'STROBE'), ('DockLight', 'DOCKING'), ('Flood', 'FLOOD'), ('Area', 'AREA'), ('Cabin', 'CABIN'))): p.key ('Key' + n, 690 + i * 69, 463, 58, 40, l, 10.5, KEYW)
	for n, x, l in (('KnobHudBrt', 610, 'BRT'), ('KnobPanel', 1184, 'PANEL')): p.knob (n, x, 479, 17.0, ticks=5); p.t (x, 511.5, l, 10.5)
	p.t (1266, 488, 'MET', 12, an='l'); p.window ('ClockMet', 1304, 464, 1420, 498); p.t (1462, 488, 'ELAPSED', 12, an='l'); p.window ('ClockElapsed', 1532, 464, 1636, 498)
	for n, x, w, l in (('StartStop', 1714, 72, 'START|STOP'), ('Reset', 1812, 72, 'RESET')): p.key ('Key' + n, x, 463, w, 40, l, 11, KEYW)
	# engines
	for x, s, g in ((18, 'MAIN LEFT', 19), (86, 'MAIN RIGHT', 17.5)): p.placard (x, 540, x + 34, 729.4, stack (x + 17, 635, s, 15, g)); p.placard (x, 730.6, x + 34, 806, stack (x + 17, 768, 'RET', 15, 21, c='#f0ece6'), 'red')
	p.placard (140, 540, 154, 806); p.placard (186, 540, 220, 806, stack (203, 673, 'HOVER', 16, 34)); p.slot (57, 541, 81, 805); p.slot (158, 541, 182, 805)
	p.lever ('LeverMainL', 43.5, 68.4, 730, 168, (43.5, 540, 68.4, 806), stem=(62, 67.5), ops=lines (56, 744, 'L', 9.5)); p.lever ('LeverMainR', 69.6, 94.5, 730, 168, (69.6, 540, 94.5, 806), stem=(70.5, 76), ops=lines (82, 744, 'R', 9.5)); p.lever ('LeverHover', 148, 192, 784, 222, (148, 540, 192, 806))
	p.toggle ('TogRetro', 286, 608, 'RETRO|DOORS', 'OPEN', 'CLOSE'); p.window ('WinRetro', 244, 666, 328, 690)
	for y, n, l in ((710, 'Vector', 'THRUST|VECTORING'), (764, 'Gimbal', 'GIMBAL|PANEL')): p.key ('Key' + n, 286, y, 84, 44, l, 11, KEYW)
	# hover stabilisation
	p.cap (18, 334, 836, 'HOVER STABILISATION')
	for i, (n, l) in enumerate ((('Level', 'LEVEL'), ('HoldVS', 'HOLD|V/S'), ('HoldAlt', 'HOLD|ALT'))): p.key ('Key' + n, 66 + i * 110, 858, 92, 46, l)
	p.line (176, 912, 176, 927, 122, 927, 122, 939); p.line (330, 912, 330, 1016, 208, 1016); p.t (24, 966, 'V/S', 14, an='l'); p.t (190, 967, 'm/s', 12, an='l'); p.t (268, 942, '−   SET   +', 13); p.t (24, 1020, 'ALT', 14, an='l'); p.t (190, 1021, 'm', 12, an='l')
	p.window ('ReadVS', 64, 946, 180, 978); p.window ('ReadAlt', 64, 1000, 180, 1032); p.wheel ('WheelVS', 268, 964, 104, 26)
	# displays, attitude
	p.mfd ('L', 402, 564); p.mfd ('R', 1188, 564); p.cap (374, 760, 962, 'ATTITUDE PROGRAM')
	# what is wrong, at a glance: legends over the displays, dark while all is well
	for i, n in enumerate (('Rx1', 'Rx2', 'Elec', 'Hyd', 'Cabin', 'Doors', 'Ice', 'Prop')): x = (366, 1152)[i > 3] + i % 4 * 102; p.window ('Warn' + n, x, 526, x + 96, 548)
	for i, (n, l) in enumerate ((('KillR', 'KILL-R'), ('HoldAtt', 'HOLD|ATT'), ('Hrlvl', 'HRLVL'), ('ProG', 'PRO-G'), ('RetG', 'RET-G'), ('NmlP', 'NML +'), ('NmlM', 'NML −'))): p.key ('Key' + n, 389.5 + i * 59.5, 996, 50, 46, l, 11)
	# instruments
	p.steel (788, 520, 344, 250, 812, 540, 296, 210, 'Attitude'); 
	for x, l, u in ((804, 'AOA', 'deg'), (978, 'VS', 'm/s')): p.ink += [(*o, 3.55) for o in stack (x, 845, l, 13, 22, False, INK) + lines (x + 128, 881, u, 11.5, False)]          # (just over the frames' faces)
	p.steel (788, 774, 170, 142, 819, 786, 90, 118, 'TapeAoa'); p.steel (962, 774, 170, 142, 993, 786, 90, 118, 'TapeVs')
	p.steel (788, 920, 170, 146, 800, 932, 146, 122, 'Compass'); p.window ('Engines', 968, 926, 1128, 1062)
	# control
	p.rotary ('RotRcsMode', 1206, 1036, ((-40, 'OFF'), (0, 'ROT'), (40, 'LIN')), l='RCS MODE', ty=970); p.rotary ('RotAfCtrl', 1337, 1036, ((-30, 'OFF'), (30, 'ON')), l='SURFACES', ty=970)
	p.key ('KeyExtViewer', 1433, 958, 66, 44, 'EXT|VIEWER', 11); p.key ('KeyApproach', 1433, 1020, 66, 44, 'APPROACH|CAMERA', 10.5); p.window ('Surfaces', 1480, 956, 1550, 1068)
	# gear, airbrake, trim, brakes
	gear (p, 1586, 532, 276, 'GEAR', 'UP', 'DN', 'LeverGear'); p.window (None, 1604, 544, 1660, 584); [p.jewel (n, 1632 + dx, 564 + dy) for n, dx, dy in (('GearNose', 0, -9), ('GearLeft', -15, 8), ('GearRight', 15, 8))]
	p.t (1746, 548, 'AIRBRAKE', 13); w = '#17181a'; p.placard (1712, 560, 1749.6, 732, updn (1731, 572, 720, 'IN', 'OUT')); p.placard (1776.4, 560, 1784, 732); p.slot (1752, 566, 1774, 726); p.lever ('LeverAirbrake', 1744, 1782, 588, 118, (1744, 566, 1782, 726), w2=15, way=-1)
	p.t (1858, 548, 'ELEV TRIM', 13); p.placard (1824, 560, 1856, 732, [*lines (1840, 582, 'DN', 11, c=w), *lines (1840, 722, 'UP', 11, c=w), ('r', 1832, 644, 1850, 648, w)]); p.wheel ('WheelTrim', 1874, 646, 24, 152, 62.0, 100)
	p.frame (1586, 830, 176, 232); p.placard (1594, 838, 1626, 1054, stack (1610, 946, 'WHEEL BRK', 15, 22))
	for n, x, l in (('LeverBrakeL', 1642, 'LEFT'), ('LeverBrakeR', 1702, 'RIGHT')): p.slot (x + 13, 838, x + 35, 1054); p.lever (n, x, x + 48, 888, 116, (x, 838, x + 48, 1054), w2=42, H=16, ops=stack (x + 24, 888, l, 11, 14, c=KEYW), way=-1, ribs=0)
	p.toggle ('TogParkBrk', 1846, 940, 'PARKING|BRAKE', 'SET', 'RELEASE'); p.window ('WinParkBrk', 1804, 1008, 1888, 1032)
	p.finish (2.0); surround (p); hud (); return p

def updn (x, y0, y1, a, b, c='#17181a'):
	"""two ends and an arrow between them"""
	u, d = y0 + 16, y1 - 15; return [*lines (x, y0 + 10, a, 11, c=c), *lines (x, y1 - 2, b, 11, c=c), *(('l', *q, 1.8, c) for q in ((x, u, x, d), (x - 4, u + 7, x, u), (x, u, x + 4, u + 7), (x - 4, d - 7, x, d), (x, d, x + 4, d - 7)))]
def gear (p, x, y, h, l, a, b, name, z=14):
	"""a big lever in its frame between two placards, modelled at its lower end"""
	p.frame (x, y, 92, h); y0, hh = y + 64, h - 72; p.placard (x + 6, y0, x + 31, y0 + hh, stack (x + 18.5, y0 + hh / 2, l, z)); p.placard (x + 61, y0, x + 86, y0 + hh, updn (x + 73.5, y0 + 6, y0 + hh - 6, a, b)); p.slot (x + 34, y0 + 1, x + 58, y0 + hh - 1)
	p.lever (name, x + 29, x + 63, y0 + hh - 24, hh - 48, (x + 29, y0, x + 63, y0 + hh), w2=20)

HUD = (420, 24, 1500, 404)          # the head-up display's place in the pilot's picture (1920 x 1080, 40 degrees high)
def hud ():
	e, a, b, D = np.array (EYE), math.sin (math.radians (17)), math.cos (math.radians (17)), .72; f, u = np.array ((0, -a, b)), np.array ((0, b, a)); k = D * math.tan (math.radians (20)) / 540
	g = Grp ('Hud', 'hud'); g.flag = 8; g.quad (0, 0, 1, 1, 0); g.v = [unplace (e + f * D + np.array ((1., 0, 0)) * (x - 960) * k + u * (540 - y) * k) for x, y in ((HUD[0], HUD[1]), (HUD[2], HUD[1]), (HUD[2], HUD[3]), (HUD[0], HUD[3]))]

# ---------------------------------------------------------------- frost on the windscreen

FROST = (4096, 1024)          # its texture: the three panes' parts side by side
FROST_N, FROST_D = 10, (.0050, .0068)          # sheets one over the other, and between which distances inside the glass [m]
def frost (page, R, n):
	"""thin sheets just inside a windscreen pane, their edge hidden in its seal. All show the same texture: together they close up
	far sooner where it is dense, so the material's opacity alone takes the frost from the rim to the middle"""
	g = Grp.all.get ('Frost') or Grp ('Frost', 'frost'); page.frost = getattr (page, 'frost', []); k = len (page.frost); W, H = FROST[0] // 3, FROST[1]
	u = np.array ((1., 0, 0)) - n * n[0]; u /= np.linalg.norm (u); v = np.cross (n, u); v = v if v[1] < 0 else -v; c = R.mean (0); N = len (R); M = []
	for i in range (N): t = R[(i + 1) % N] - R[i - 1]; m = np.cross (t, n); m /= np.linalg.norm (m); M.append (m if m @ (R[i] - c) > 0 else -m)
	E = R - np.array (M) * .009; E = E - ((E - c) @ n)[:, None] * n; p = np.stack ([(E - c) @ u, (E - c) @ v], -1); lo, sz = p.min (0), np.ptp (p, 0); q = (p - lo) / sz * (W - 8, H - 8) + (4, 4); page.frost.append (dict (poly=q.tolist (), size=sz.tolist ()))
	tri = tessellate_polygon ([[Vector ((*a, 0)) for a in p]])
	for d in np.linspace (*FROST_D, FROST_N):          # (the farthest from the pilot first)
		i0 = len (g.v); g.v += [unplace (a + n * d) for a in E]; g.uvq = g.uvq or {}
		for i in range (N): g.uvq[i0 + i] = ((q[i, 0] + k * W) / FROST[0], q[i, 1] / FROST[1])
		for t in tri:
			a = [E[i] for i in t]; t = t if np.cross (a[1] - a[0], a[2] - a[0]) @ n < 0 else t[::-1]; g.f.append (([i0 + i for i in t], CLS['lens'], 0, 0))

# ---------------------------------------------------------------- the cabin round the panel

LINER = .036                             # the lining's distance inside the skin [m]
TILE = .24                               # the lining cloth's texture, one repeat [m]
def surround (page):
	"""the cabin's inside as the pilot sees it: the hull's own skin (dgvb.msh) moved inwards, open where its panes are, with a
	framed and sealed reveal at each; the deck between the glare shield and the windscreen, and what closes the sides"""
	from mathutils.bvhtree import BVHTree
	h = {g.label: g for g in om.read_msh (os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'dgvb.msh')).groups}
	def weld (g):
		k = {}; ids = [k.setdefault (tuple (round (c, 3) for c in v[:3]), len (k)) for v in g.vtx]; P = np.array (list (k)); return P, [t for t in ([ids[i] for i in t] for t in g.tri) if len (set (t)) == 3]
	P, T = weld (h['Hull']); bm = bmesh.new (); vs = {}; ly = bm.verts.layers.int.new ('rim')
	for t in T:
		c = P[t]
		if c[:, 2].max () < 3.6 or c[:, 2].min () > 7.7 or c[:, 1].max () < .2: continue
		for i in t:
			if i not in vs: vs[i] = bm.verts.new (P[i])
		bm.faces.new ([vs[i] for i in t])
	Z0, Z1, Y0 = 3.90, 7.42, .36
	for co, no in (((0, 0, Z0), (0, 0, -1)), ((0, 0, Z1), (0, 0, 1)), ((0, Y0, 0), (0, -1, 0))): bmesh.ops.bisect_plane (bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=co, plane_no=no, clear_outer=True)
	# the panes, one by one: outline, middle, inward direction
	GP, GT = weld (h['Glass']); par = list (range (len (GP)))
	def root (i):
		while par[i] != i: i = par[i]
		return i
	for t in GT: par[root (t[0])] = root (t[1]); par[root (t[1])] = root (t[2])
	panes = []
	for r in sorted ({root (t[0]) for t in GT}):
		e = {(t[a], t[(a + 1) % 3]) for t in GT if root (t[0]) == r for a in range (3)}
		nx = {a: b for a, b in e if (b, a) not in e}; s = min (nx); loop = [s]
		while nx[loop[-1]] != s: loop.append (nx[loop[-1]])
		L = GP[loop]; c = L.mean (0); n = sum (np.cross (L[i] - c, L[(i + 1) % len (L)] - c) for i in range (len (L))); n /= np.linalg.norm (n)
		if n @ (np.array ((0, .8, min (5.6, c[2]))) - c) < 0: n = -n
		panes.append ((L, c, n))
	# the lining: holes that are no panes shut, every vertex moved in, the panes' edges drawn back under the frames
	def foot (L, p):          # the nearest point of the outline
		a, b = L, np.roll (L, -1, 0) - L; t = np.clip (((p - a) * b).sum (1) / (b * b).sum (1), 0, 1); q = a + b * t[:, None]; return q[np.linalg.norm (q - p, axis=1).argmin ()]
	def rounded (L, rad=.03, n=6):          # an outline without its needless points, its corners rounded, 3 cm
		N = len (L); keep = [i for i in range (N) if np.linalg.norm (np.cross (L[i] - L[i - 1], L[(i + 1) % N] - L[i])) > .03 * np.linalg.norm (L[i] - L[i - 1]) * np.linalg.norm (L[(i + 1) % N] - L[i])]
		q = L[keep]; N = len (q); R = []
		for i in range (N):
			a, b = q[i - 1] - q[i], q[(i + 1) % N] - q[i]; la, lb = np.linalg.norm (a), np.linalg.norm (b); r = min (rad, la * .4, lb * .4); p0, p1 = q[i] + a / la * r, q[i] + b / lb * r
			R += [(1 - t) ** 2 * p0 + 2 * t * (1 - t) * q[i] + t * t * p1 for t in np.linspace (0, 1, n)]
		return np.array (R)
	soft = [rounded (L) for L, c, n in panes]
	cut = lambda v: v.co.z < Z0 + 1e-3 or v.co.z > Z1 - 1e-3 or v.co.y < Y0 + 1e-3
	def rim (v):
		if not v.is_boundary or cut (v): return None
		d = [np.linalg.norm (foot (L, np.array (v.co)) - v.co) for L, c, n in panes]; k = int (np.argmin (d)); return k if d[k] < .22 else None          # (the side panes' frames are parts of their own in the hull)
	rims = {v: rim (v) for v in bm.verts}; bm.verts.index_update ()
	for _ in range (3):          # (the openings' sharp corners reach further than the panes')
		more = {v: rims[w] for e in bm.edges if e.is_boundary for v, w in ((e.verts[0], e.verts[1]), (e.verts[1], e.verts[0])) if rims[v] is None and rims[w] is not None and not cut (v)}; rims.update (more)
	hole = [e for e in bm.edges if e.is_boundary and all (rims[v] is None for v in e.verts) and not all (cut (v) for v in e.verts)]
	bmesh.ops.holes_fill (bm, edges=hole, sides=0); bmesh.ops.triangulate (bm, faces=[f for f in bm.faces if len (f.verts) > 3]); bmesh.ops.recalc_face_normals (bm, faces=bm.faces[:]); bm.normal_update ()
	# finer round the panes, so that the edges drawn back do not fold their neighbours over
	# (layer rim: which pane's edge a vertex is on, -1: none)
	for v in bm.verts: k = rims[v]; v[ly] = -1 if k is None else k
	pd = lambda v: min (np.linalg.norm (foot (L, np.array (v.co)) - v.co) for L, c, n in panes)
	for _ in range (3):
		old = {tuple (v.co) for v in bm.verts}; e = [e for e in bm.edges if e.calc_length () > .07 and min (pd (v) for v in e.verts) < .30 and not e.is_boundary]
		bmesh.ops.subdivide_edges (bm, edges=e, cuts=1); bmesh.ops.triangulate (bm, faces=[f for f in bm.faces if len (f.verts) > 3])
		for v in bm.verts:
			if tuple (v.co) not in old: v[ly] = -1
	bm.normal_update ()
	mid = Vector ((0, .8, 5.5)); sg = 1 if sum (f.normal.dot (mid - f.calc_center_median ()) * f.calc_area () for f in bm.faces) > 0 else -1
	was = {f: f.normal.copy () for f in bm.faces}; new = {}
	for v in bm.verts:
		q = v.co + v.normal * sg * LINER; k = v[ly]
		if k >= 0: L, c, pn = panes[k]; p = np.array (v.co); f = foot (soft[k], p); d = p - f; d -= pn * (d @ pn); r = p - c; r -= pn * (r @ pn); d = d if np.linalg.norm (d) > .02 else r; o = min (np.linalg.norm (foot (P2, f) - f) for j, (P2, _, _) in enumerate (panes) if j != k); q = Vector (f + pn * LINER + d / np.linalg.norm (d) * min (.05, max (.012, o * .45)))
		new[v] = q
	aft = [v for v in bm.verts if v.co.z < Z0 + 1e-3]
	for v, q in new.items (): v.co = q
	for v in aft: v.co.z = Z0 - .01
	free = [v for v in bm.verts if v[ly] < 0 and pd (v) < .30 and not cut (v) and not v.is_boundary]
	for _ in range (12):          # (and what lies next to them evened out)
		q = [sum ((e.other_vert (v).co for e in v.link_edges), Vector ()) / len (v.link_edges) for v in free]
		for v, c in zip (free, q): v.co = v.co.lerp (c, .5)
	for k in range (200):          # (what still folds over beside the panes: drawn even)
		bm.normal_update (); bad = [f for f in bm.faces if f.calc_area () > 1e-9 and f.normal.dot (was[f]) < .55]; vs = {v for f in bad for v in f.verts if v[ly] < 0 and not cut (v)}; vs |= {w for v in vs for e in v.link_edges for w in e.verts if w[ly] < 0 and not cut (w)} if k % 4 == 3 else set ()
		if not vs: break
		q = [(v, sum ((e.other_vert (v).co for e in v.link_edges), Vector ()) / len (v.link_edges)) for v in vs]
		for v, c in q: v.co = v.co.lerp (c, .5)
	aside = [v for v in bm.verts if v[ly] < 0 and Z0 + .01 < v.co.z < 6.25 and v.co.y > .5 and not v.is_boundary]          # (the cloth over the side panes without creases)
	for k in range (12):
		q = [sum ((e.other_vert (v).co for e in v.link_edges), Vector ()) / len (v.link_edges) for v in aside]
		for v, c in zip (aside, q): v.co = v.co.lerp (c, .5)
	bm.normal_update (); bad = [f for f in bm.faces if f.calc_area () > 1e-9 and f.normal.dot (was[f]) < .3]
	bmesh.ops.delete (bm, geom=[f for f in bad if abs (f.calc_center_median ().y - 1.14) < .03 and 4.5 < f.calc_center_median ().z < 4.75], context='FACES_ONLY'); bad = [f for f in bad if f.is_valid]
	print ('lining: %d faces still turned' % len (bad), [tuple (round (c, 2) for c in f.calc_center_median ()) for f in bad][:12])
	g = Grp ('Surround', 'reveal'); g.tile = TILE; m = {}
	def face (g, m, ps, cls, to):          # (seen from `to`: in the vessel's left-handed frame the cross product then points away)
		ps = [np.array (p, float) for p in ps]; n = np.cross (ps[1] - ps[0], ps[2] - ps[0]); ps = ps if n @ np.array (to) < 0 else ps[::-1]
		q = [g._i (m, unplace (p)) for p in ps]
		if len (set (q)) == len (q): g.f.append ((q, CLS[cls], 0, 0))
	bm.normal_update (); bvh = BVHTree.FromBMesh (bm)
	W_ = dgv_cabin.Wall (bvh); page.wall = W_
	def behind (v):          # (nowhere nearer than 17 mm behind the panels' surface)
		q = v.co - v.normal * sg * .012; x, y = q.x, q.y - dgv_cabin.CY
		if 3.9 < q.z < 7 and q.y > .42: t = math.degrees (math.atan2 (y, abs (x))); r = math.hypot (x, y); k = max (1, (W_.r (t, q.z) + .017) / r); q = Vector ((x * k, dgv_cabin.CY + y * k, q.z))
		return q[:]
	for _ in range (3):          # (fine enough to follow the bend towards the windscreen)
		e = [e for e in bm.edges if e.calc_length () > .10 and max (v.co.y for v in e.verts) > 1.1]; bmesh.ops.subdivide_edges (bm, edges=e, cuts=1); bmesh.ops.triangulate (bm, faces=[f for f in bm.faces if len (f.verts) > 3])
	bm.normal_update ()
	for f in bm.faces: face (g, m, [behind (v) for v in f.verts], 'lip', (f.normal * sg)[:])          # (the ground behind the panels: seen in their joints)
	def wall (p, s):          # where a line from p to the side meets the lining
		r = bvh.ray_cast (Vector ((s * min (abs (p[0]), .3), max (p[1], Y0 + .012), p[2])), Vector ((s, 0, 0))); return (r[0].x if r[0] is not None else s * 1.2) + s * .03
	at = lambda x, y, hh: np.array (ORIGIN) + (np.array ((1., 0, 0)) * (x - 960) * S * 1e-3 + np.array (V_AXIS) * (540 - y) * S * 1e-3 + np.array (W_AXIS) * hh * 1e-3) * PS
	def sheet (rows, to):          # rows: points on the right half (the inner end); mirrored, run out to the wall
		for s in (1, -1):
			for a, b in zip (rows, rows[1:]):
				q = [np.array ((s * a[0], a[1], a[2])), np.array ((s * b[0], b[1], b[2]))]; w = [np.array ((wall (p, s), p[1], p[2])) for p in q]; face (g, {}, [q[0], w[0], w[1], q[1]], 'lip', to)
	def field (rows, s, to):
		mk = {}
		for a, b in zip (rows, rows[1:]):
			for i in range (len (a) - 1): face (g, mk, [a[i], b[i], b[i + 1], a[i + 1]], 'lip', to)
	FL = dgv_seat.FLOOR; under = at (960, 1083, -1.5); sheet ([under, (0, under[1] - .004, 6.70)], (0, -1, 0)); # the footwell, under the panel: its front wall with the way into the nose, down to the lowered deck
	NX, ND = dgv_nose.DX, dgv_nose.DECK; hole = dgv_nose.circle (dgv_nose.HR + .02, 32); hx = .60; box = [(hx, FL), (hx, under[1]), (-hx, under[1]), (-hx, FL), (-NX, FL), (-NX, ND), (NX, ND), (NX, FL)]
	for s in (1, -1): face (g, {}, [np.array ((s * hx, y, 6.70)) if k else np.array ((wall ((s * hx, y, 6.70), s), y, 6.70)) for y, k in ((under[1], 0), (under[1], 1), (FL, 1), (FL, 0))], 'lip', (0, 0, -1))
	from mathutils.geometry import tessellate_polygon
	mk = {}; pts = [np.array ((x, y, 6.70)) for x, y in box + hole[::-1]]
	for t in tessellate_polygon ([[Vector ((x, y, 0)) for x, y in q] for q in (box, hole[::-1])]): face (g, mk, [pts[k] for k in t], 'lip', (0, 0, -1))
	for s in (1, -1):          # below the lining the walls go straight down to the floor
		zs = np.linspace (Z0, 6.72, 15); field ([[np.array ((wall ((0, 0, z), s) - s * .034, y, z)) for z in zs] for y in (Y0 + .03, Y0 - .16, FL)], s, (-s, 0, 0))
	sheet ([(0, FL, z) for z in np.linspace (Z0, dgv_nose.DZ, 6)], (0, 1, 0)); sheet ([(NX, FL, z) for z in np.linspace (dgv_nose.DZ, 6.72, 4)], (0, 1, 0))          # the floor, beside the lowered deck too
	mid = np.array ((0, 1.0, Z0 + .002)); ring = []          # the bulkhead behind: out to the lining all round
	for a in np.radians (np.arange (0, 360, 5)):
		d = np.array ((math.cos (a), math.sin (a), 0)); h = bvh.ray_cast (Vector (mid + (0, 0, .012)), Vector (d)); q = (h[3] if h[0] is not None else .9 if d[1] > 0 else 9) + .02
		ring.append (mid + d * min (q, (1.0 - FL) / -d[1] if d[1] < -1e-6 else 9))
	ring += [np.array ((wall ((s, Y0 + .01, Z0 + .014), s), FL, Z0 + .002)) for s in (1, -1)]; ring.sort (key=lambda p: math.atan2 (p[1] - 1.0, p[0]))
	mk = {}
	door = [np.array ((x, y, mid[2])) for x, y in dgv_lock.ring (dgv_lock.IN, .020)]          # (the airlock's inner door)
	from mathutils.geometry import tessellate_polygon
	pts = ring + door
	for t in tessellate_polygon ([[Vector ((p[0], p[1], 0)) for p in q] for q in (ring, door[::-1])]): face (g, mk, [pts[t[0]], pts[t[1]], pts[t[2]]] if max (t) < len (ring) else [(ring + door[::-1])[k] for k in t], 'lip', (0, 0, 1))
	for L, c, n in panes:
		if c[2] > 6: frost (page, rounded (L), n)
	page.lining = bvh; lin = dgv_cabin.Lining (page, bvh, panes, rounded); dgv_cabin.shield (page, lin, None); bm.free ()

# ---------------------------------------------------------------- the other pages

def full (key, *plates, deep=()):
	"""deep: what goes through the page's back (which then is a group of its own, coarse on the atlas: plain black)"""
	p = Page (key); page = rr (4, 0, 1916, 1080); g = Grp ('Back') if deep else p.C; g.dens = .1 if deep else 1.0; g.loft (page, [(0, -14), (0, -13.9)], 'black', 'black', holes=[[(x, y, -13.9) for x, y in f (0)] for f in deep])
	for b in plates: p.plate (*b)
	return p

def reactors_page ():
	p = full ('rx', (9, 9, 615, 1071, 'slate', 6), (1305, 9, 1911, 1071, 'slate', 6), (621, 9, 1299, 623), (621, 629, 1299, 845, 'slate', 6), (621, 851, 1299, 1071, 'slate', 6))
	for x, r, side in ((8, 'Rx1', 'LEFT'), (1304, 'Rx2', 'RIGHT')):
		p.cap (x + 40, x + 568, 34, 'REACTOR %s   %s ENGINE' % (r[2], side), 16)
		for i, n in enumerate (('Off', 'Starting', 'On', 'Scram')): p.window ('Win%s%s' % (r, n), x + 28 + i * 104, 60, x + 120 + i * 104, 86)
		p.t (x + 440, 71, 'T-LIMIT|T-START', 10, an='l'); p.window ('Read%sTime' % r, x + 508, 58, x + 584, 88); p.window ('Gauges' + r, x + 24, 108, x + 584, 480)
		p.rotary ('Rot%sMode' % r, x + 142, 596, ((-100, 'OFF'), (-50, 'COLD STBY'), (0, 'AUTO'), (50, 'POWER'), (100, 'HOT STBY')), 30, 'MODE', 512)
		p.t (x + 356, 522, 'SCRAM', 15); p.hazard (x + 298, 534, x + 414, 650, x + 309.6, 545.6, x + 402.4, 638.4); p.alarm ('Btn%sScram' % r, x + 356, 548, 'SCRAM', 88, 88, 'lampr', 'scram', '#d8b4b0', 13, False)
		p.t (x + 510, 520, 'EMERGENCY|CORE COOLING', 13); p.gkey ('Btn%sHold' % r, x + 510, 562, 'HOLD', 96, 48, 'hold'); p.window ('Win%sCooling' % r, x + 462, 634, x + 558, 658)
		w = width ('MANUAL REACTIVITY CONTROL', 15, False) / 2 + 12; p.line (x + 304 - w, 700, x + 40, 700, x + 40, 1052, x + 568, 1052, x + 568, 700, x + 304 + w, 700, w=2, c=YELLOW); p.t (x + 304, 705.4, 'MANUAL REACTIVITY CONTROL', 15, YELLOW)
		p.toggle ('Tog%sManual' % r, x + 94, 806, 'DRUM|CONTROL', 'MANUAL', 'AUTO', True); p.toggle ('Tog%sStart' % r, x + 94, 958, 'MANUAL|START', 'START', 'OFF', True); p.toggle ('Tog%sInhibit' % r, x + 352, 806, 'SCRAM|INHIBIT', 'INHIBIT', 'NORMAL', True)
		k = '#17181a'; p.placard (x + 176, 736, x + 212, 1032, stack (x + 194, 884, 'DRUMS', 16, 32)); p.placard (x + 244, 736, x + 280, 1032, [o for i in range (5) for o in (('l', x + 244.5, 750 + i * 67, x + 254, 750 + i * 67, 2, k), *lines (x + 276, 754 + i * 67, str (100 - i * 25), 11.5, c=k, an='r'))])
		p.slot (x + 217, 737, x + 239, 1031); p.lever ('Lever%sDrums' % r, x + 206, x + 250, 1018, 268, (x + 206, 736, x + 250, 1036), w2=20)
		p.window ('Win%sManual' % r, x + 306, 884, x + 398, 908); p.window ('Win%sInhibited' % r, x + 306, 924, x + 398, 948); p.window ('Integrity' + r, x + 424, 736, x + 552, 1032)
	p.cap (680, 1240, 34, 'MASTER SYSTEMS DISPLAY', 16); [p.screw (x, y, 9, a) for x, y, a in ((642, 30, 60), (1278, 30, 20), (642, 602, 100), (1278, 602, 40))]; p.bezel (656, 62, 1264, 580); p.display ('MasterSystems', 656, 62, 1264, 580, -1.6)
	p.cap (656, 1264, 654, 'REACTOR PLANT', 18); p.toggle ('TogXfeed', 740, 758, 'THERMAL|CROSS-FEED', 'X-FEED', 'ISOLATE', True, z=15); p.window ('WinXfeed', 672, 816, 808, 840)
	p.t (962, 706, 'RADIATOR', 15); p.window ('WinRadiator', 872, 718, 1052, 750); p.window ('WinRadRequired', 872, 768, 1052, 800); p.key ('KeyCountAudio', 1180, 720, 146, 78, 'COUNT RATE|AUDIO', 15)
	# the main engines' gimbals: AUTO or by hand (on the gimbal panel), and where they stand
	p.cap (656, 1264, 876, 'ENGINE GIMBAL', 18); p.toggle ('TogGimbalAuto', 740, 966, 'GIMBAL|CONTROL', 'AUTO', 'MANUAL', z=15); p.window ('WinGimbal', 676, 1026, 804, 1054); p.window ('Gimbals', 872, 894, 1190, 1060); p.finish (); return p

def systems_page ():
	p = full ('sys', *((*b, 'slate', 6) for b in ((9, 9, 1911, 215), (9, 221, 1149, 647), (1155, 221, 1911, 647), (9, 653, 800, 1071), (806, 653, 1240, 1071), (1246, 653, 1911, 1071))))
	p.cap (40, 1880, 34, 'CAUTION AND WARNING', 16); p.window ('Caution', 40, 56, 1880, 200, k=1.1); D = 212          # (first: nearest the look ahead)
	p.cap (40, 1118, 34 + D, 'ELECTRICAL POWER DISTRIBUTION', 16); p.line (330, 57 + D, 330, 50 + D, 905, 50 + D, 905, 110 + D); p.line (330, 88 + D, 330, 102 + D, 905, 102 + D)
	for x in (560, 790): p.line (x, 88 + D, x, 102 + D)
	for x in (445, 675): p.line (x, 102 + D, x, 107 + D)
	p.window ('Battery', 60, 60 + D, 210, 84 + D); [p.window (n, x - 55, 60 + D, x + 55, 84 + D) for n, x in (('WinBusA', 330), ('WinBusB', 560), ('WinBusEss', 790))]; p.window ('ReactorOutput', 972, 70 + D, 1128, 196 + D)
	p.toggle ('TogBattery', 135, 172 + D, 'BATTERY'); [p.toggle (n, x, 172 + D, l, 'CLOSE', 'OPEN') for n, x, l in (('TogTieAB', 445, 'TIE A - B'), ('TogTieBE', 675, 'TIE B - ESS'), ('TogTieAE', 905, 'TIE A - ESS'))]
	for i, (n, l) in enumerate ((('Avionics', 'AVIONICS'), ('Hud', 'HUD'), ('DispL', 'DISPLAY|LEFT'), ('DispR', 'DISPLAY|RIGHT'))): p.toggle ('Tog' + n, 66 + i * 92, 302 + D, l)
	p.line (400, 236 + D, 400, 344 + D); p.gkey ('BtnAutoStart', 500, 270 + D, 'AUTO|START'); p.toggle ('TogShutdown', 606, 300 + D, 'MASTER|SHUTDOWN', 'SHUT DOWN', 'NORMAL', True)
	for n, x, l in (('LampTest', 760, 'LAMP|TEST'), ('Callouts', 900, 'VOICE|CALLOUTS')): p.key ('Key' + n, x, 270 + D, 104, 52, l)
	p.cap (30, 1126, 362 + D, 'CIRCUIT BREAKERS', 13)
	for i, (n, l) in enumerate ((('Avionics', 'AVION'), ('Hud', 'HUD'), ('DispL', 'DISP L'), ('DispR', 'DISP R'), ('O2', 'O2'), ('Scrubber', 'SCRUB'), ('RcsV', 'RCS V'), ('MainV', 'MAIN V'), ('RxPump', 'RX PMP'), ('Bay', 'BAY'), ('AuxV', 'AUX V'), ('Hydraulic', 'HYDR'), ('CabinPump', 'CAB PMP'), ('Lights', 'LIGHTS'), ('Heater', 'HEATER'), ('Windshield', 'WINDSH'))): p.breaker ('Brk' + n, 60 + i * 69, 391 + D, l)
	p.cap (1186, 1880, 34 + D, 'PROPULSION AND HYDRAULICS', 16)
	for i, (n, l, u, d) in enumerate ((('MainV', 'MAIN ENGINE|VALVES', 'OPEN', 'CLOSE'), ('HoverV', 'HOVER/RETRO|VALVES', 'OPEN', 'CLOSE'), ('RcsV', 'RCS|VALVES', 'OPEN', 'CLOSE'), ('Hydraulic', 'HYDRAULIC|PUMP', 'ON', 'OFF'))): p.toggle ('Tog' + n, 1226 + i * 114, 132 + D, l, u, d)
	p.toggle ('TogDump', 1790, 132 + D, 'PROPELLANT|DUMP', 'DUMP', 'CLOSE', True); p.window ('WinDump', 1744, 196 + D, 1836, 220 + D); p.line (1662, 262 + D, 1726, 262 + D); p.line (1742, 262 + D, 1790, 262 + D, 1790, 246 + D); p.valve (1734, 262 + D); p.t (1734, 288 + D, 'DORSAL VENT', 11); p.window ('Propellant', 1186, 206 + D, 1656, 418 + D)
	p.cap (36, 776, 678, 'THERMAL CONTROL', 16); K = 790; y = 930
	for i, (n, l, u, d) in enumerate ((('Radiator', '|RADIATOR', 'EXTEND', 'RETRACT'), ('RxPump', 'REACTOR|PUMP', 'ON', 'OFF'), ('CabinPump', 'CABIN|PUMP', 'ON', 'OFF'), ('Heater', 'CABIN|HEATER', 'ON', 'OFF'), ('Windshield', 'WINDSHIELD|HEAT', 'ON', 'OFF'))): p.toggle ('Tog' + n, 62 + i * 88, K, l, u, d)
	p.rotary ('RotCabinTemp', 520, K + 4, ((-110, '12'), (-55, '16'), (0, '20'), (55, '24'), (110, '27')), l='CABIN TEMP', ty=720)
	for x, l, w in ((78, 'REACTORS', 96), (254, 'RADIATOR', 100), (412, 'CABIN', 72), (532, 'AVIONICS', 80)): p.box (x, y, l, w)
	for a, b in ((126, 157), (173, 204), (304, 332), (348, 376), (448, 492)): p.line (a, y, b, y)
	for x in (165, 340): p.valve (x, y); p.t (x, y - 14, 'PUMP', 10.5, DIM)
	p.window ('WinRadiator', 208, 964, 300, 988); p.window ('Temperatures', 600, 712, 776, 1040)
	p.cap (832, 1214, 678, 'LIFE SUPPORT', 16); p.toggle ('TogO2', 866, K, 'O2 / N2|REGULATOR', 'OPEN', 'CLOSE'); p.toggle ('TogScrubber', 866, K + 170, 'CO2|SCRUBBER'); p.window ('Atmosphere', 926, 712, 1218, 1040)
	# every way out of the cabin, and the pressure on each side of it
	p.cap (1272, 1884, 678, 'HATCHES', 16)
	for i, (n, l, g) in enumerate ((('LockInner', 'AIRLOCK|INNER', False), ('LockOuter', 'AIRLOCK|OUTER', True), ('CabVent', 'CABIN|VENT', True), ('Hatch', 'TOP|HATCH', False), ('NoseInner', 'NOSE LOCK|INNER', False), ('NoseOuter', 'NOSE LOCK|OUTER', True))):
		x = 1304 + i * 110; p.toggle ('Tog' + n, x, K, l, 'OPEN', 'CLOSE', g); p.window ('Win' + n, x - 46, 862, x + 46, 886)
	for i, (n, l) in enumerate ((('ReadCabin', 'CABIN'), ('ReadLock', 'AIRLOCK'), ('ReadNose', 'NOSE LOCK'), ('ReadExt', 'OUTSIDE'))): x = 1326 + i * 152; p.t (x, 958, l, 13); p.window (n, x - 42, 970, x + 42, 1000); p.t (x + 49, 990, 'kPa', 11.5, an='l')
	p.finish (); return p

def docking_page ():
	p = full ('dock', (9, 9, 500, 661, 'slate', 6), (506, 9, 1911, 661), (9, 667, 500, 1071, 'slate', 6), (506, 667, 1911, 1071, 'slate', 6), deep=[rr (316, 203, 394, 573, 1.2)]); p.cap (36, 474, 38, 'DOCKING', 20)
	gear (p, 84, 116, 500, 'NOSECONE', 'CL', 'OP', 'LeverNosecone', 18); p.t (130, 90, 'NOSECONE', 16); p.window ('WinNosecone', 93, 130, 167, 158); p.t (355, 90, 'DOCK SEAL', 16); p.window ('WinSeal', 290, 104, 420, 138); p.t (355, 180, 'DOCK RELEASE', 16)
	# the release: a red handle sunk in a striped surround, turning about a pin at its lower end, its top out to the pilot; room above it for the fingers
	X, Y = 355, 354; dx, dy = X - 262, Y - 290; at = lambda ps: [(a + dy, b) for a, b in ps]; HY, HH = 565, 2.6
	p.hazard (X - 50, 192, X + 50, 584, X - 38, 204, X + 38, 572, 2.6); p.plates[-4].holes[-1] = (p.plates[-4].holes[-1][0], -60, .35); g = Grp ('LeverDockRelease')
	box = rr (X - 35.5, 264, X + 35.5, 570, 2.0, 5); g.loft (box, [(3.5, -.6), (3.5, -14), (0, -14)], ['steelb', 'guard'], None, 'steelb')          # (hollow behind: the strut lies in it)
	g.ink = art (X, Y, [('v', X + 11, Y, 'PULL TO', 20, '#ffffff'), ('v', X - 13, Y, 'UNDOCK', 20, '#ffffff')]); g.loft (box, [(0, -14), (0, 1.0)] + [(.4 + a, b) for a, b in bev (0, 4.6, 1.2, 4)], 'guard', 'guard', edge=(2, 3, 4)); g.ink = 0
	g.bar (at ([(201, -9), (201, 3.0), (203, 4.6), (212, 4.6), (213, 7.0), (210, 9.0), (196, 9.4), (191, 8.0), (190, 5.6), (193, 4.4), (195, 2.5), (195, -9)]), X - 33, X + 33, 'guard', .7, 3)          # (its lip, for the fingers)
	p.control ('LeverDockRelease', O (X, HY, HH), (-1, 0, 0), math.radians (70), rect (X - 39, 202, X + 39, 574, 5))
	# its gas strut, from a bracket on the slot's floor to a pin in the handle's hollow: the cylinder turns about its foot, the rod is drawn out of it
	pin = lambda y, h, r, n=16: [(y + r / S * math.cos (2 * math.pi * i / n), h + r * math.sin (2 * math.pi * i / n)) for i in range (n)]
	fy, fh, ty, th = 281, -49.4, 465, -6.4; L = math.hypot ((ty - fy) * S, th - fh); tilt = rotx (fy, fh, -math.degrees (math.atan2 ((ty - fy) * S, th - fh))); p.strut = O (X, fy, fh), O (X, ty, th)
	rod = lambda g, r, pr, cls, **k: g.loft (ci (X, fy, r / S, 24), [(d, fh + h) for d, h in pr], cls, cls, cls, xf=tilt, **k)
	g.bar (pin (ty, th, 2.2, 12), X - 31, X + 31, 'steelb', .3, 1); p.C.bar (pin (fy, fh, 2.6, 12), X - 21, X + 21, 'collar', .5, 2)
	for x in (X - 17, X + 12): p.C.bar ([(fy - 12, -60), (fy - 9, fh + 3), (fy - 5, fh + 6), (fy + 5, fh + 6), (fy + 9, fh + 3), (fy + 12, -60)], x, x + 5, 'steelb', .4, 2)
	g = Grp ('DockStrut'); g.bar (pin (fy, fh, 5.6), X - 10, X + 10, 'steel', .6, 2); rod (g, 5, [(0, 4), (0, 10)], 'steel'); rod (g, 12, [(2, 9), (.6, 9.6), (0, 11), (0, 78), (.5, 79), (.5, 80), (0, 81), (0, 83), (1.5, 85)], 'barrel')
	g = Grp ('DockRod'); rod (g, 5, [(0, 14), (0, L - 13)], 'rod'); rod (g, 7, [(.6, L - 13.6), (0, L - 13), (0, L - 7), (2, L - 4)], 'steelb'); g.bar (pin (ty, th, 5.4), X - 9, X + 9, 'steelb', .6, 2)
	p.C.bar (pin (HY, HH, 2.8), X - 37.5, X + 37.5, 'steelb', .3, 2)
	p.cap (536, 1560, 36, 'EXTERNAL VIEWER', 20); [p.screw (*q) for q in ((518, 22, 7, 60), (1894, 28, 7, 20), (517, 651, 6, 100), (1894, 644, 7, 40))]; p.bezel (536, 64, 1560, 640); Grp ('ViewerDisplay', 'view').quad (536, 64, 1560, 640, -1.6)
	for i, l in enumerate (('OFF', 'APPROACH', 'NOSE', 'BELLY', 'BAY', 'TAIL')): y = 92 + i * 74; p.line (1573, y, 1622, y, w=2.5); p.key ('KeyCam' + l.capitalize (), 1736, y - 27, 210, 54, l, 18)
	p.cap (1640, 1832, 540, 'ZOOM', 17); p.wheel ('WheelZoom', 1736, 586, 140, 38, 54.0, 90); p.t (1644, 594, '−', 24); p.t (1828, 594, '+', 24)
	p.cap (36, 474, 696, 'CARGO BAY', 20)
	for x, n, l, u, d in ((140, 'Bay', 'BAY|DOORS', 'OPEN', 'CLOSE'), (370, 'BayPower', 'BAY|POWER', 'ON', 'OFF')): p.toggle ('Tog' + n, x, 812, l, u, d, z=17); p.window ('Win' + n, x - 62, 876, x + 62, 908)
	p.line (140, 913, 140, 936); p.t (140, 958, 'DYNAMIC PRESSURE', 15); p.window ('ReadInterlock', 80, 972, 200, 1012); p.t (212, 999, 'kPa    DOORS MAX 5', 15, an='l')
	# the payloads: a key a slot, the one chosen on the display, and beside it five keys whose legends the payload gives (its file's "panel")
	p.cap (536, 1580, 696, 'PAYLOAD', 20); p.key ('KeyPayload', 1748, 684, 230, 52, 'PAYLOAD WINDOW', 17)
	X0, Y0, X1, Y1 = 676, 742, 1384, 1046; p.window ('WinPayload', X0, Y0, X1, Y1, 5, k=2.0)
	for i in range (4): y = Y0 + (Y1 - Y0) * (i + .5) / 4; p.key ('KeySlot%d' % (i + 1), 598, y - 22, 92, 44); p.line (650, y, 667, y, w=2.5); p.t (534, y + 7, str (i + 1), 20)
	for i in range (5): y = Y0 + (Y1 - Y0) * (i + .5) / 5; p.key ('KeyFn%d' % (i + 1), 1466, y - 22, 92, 44); p.line (1393, y, 1414, y, w=2.5)
	p.cap (1552, 1884, 784, 'LATCHES', 17); p.window ('WinLatch', 1580, 806, 1856, 862)
	p.key ('KeyArm', 1640, 930, 128, 62, 'ARM', 17); p.gkey ('BtnRelease', 1796, 930, 'RELEASE', 118, 62, z=16)
	p.finish (); return p

def bar_page ():
	"""the trim under Main, over the gap before Systems: a name plate, no controls"""
	p = Page ('bar', 1084); p.foot = 1126; p.plate (-6, 1084, 1926, 1126, 'strip')
	for x in (14, 1906): p.screw (x, 1105, 5.0, (25, 60, 110, 155)[x // 7 % 4])
	p.t (960, 1109.6, 'DELTAGLIDER  V', 13, DIM); p.finish ()
	for g in p.groups.values (): g.v = [(x, y, h + BAR_H) for x, y, h in g.v]
	return p
BAR_H = 1.2          # it stands out of the pages' face [mm]

# ---------------------------------------------------------------- the pages, their groups' order, materials

PAGES = [(main_page, 'main', 'dgvp', 'DgvPanel', 'dgvpanel'), (reactors_page, 'rx', 'dgvp_rx', 'DgvPanelRx', 'dgvrx'), (systems_page, 'sys', 'dgvp_sys', 'DgvPanelSys', 'dgvsys'), (docking_page, 'dock', 'dgvp_dock', 'DgvPanelDock', 'dgvdock'),
	(bar_page, 'bar', 'dgvp_bar', 'DgvPanelBar', 'dgvbar'), (dgv_seat.seat_page, 'seat', 'dgvp_seat', 'DgvPanelSeat', 'dgvseat'), (dgv_lock.lock_page, 'lock', 'dgvp_lock', 'DgvPanelLock', 'dgvlock'),
	(dgv_nose.nose_page, 'nose', 'dgvp_nose', 'DgvPanelNose', 'dgvnose')]          # (maker, key, mesh, header, namespace)
def order ():
	k = {'Face': 0, 'Parts': 0, 'Surround': 1, 'Lit': 3, 'Lamp': 3, 'Mfd': 4, 'Displays': 5, 'Wear': 6, 'Ink': 7, 'Glass': 8, 'Hud': 9, 'Frost': 10}          # (new ones at the end: the code and its tests count on the order)
	def rank (n):
		if n.startswith ('Mfd') and not n.endswith ('Display'): return 2
		return next ((v for q, v in k.items () if n.startswith (q)), 2)
	return sorted (Grp.all, key=rank)

# name: (diffuse, alpha, specular, power, emission, texture; %s: the page)
W1 = (1, 1, 1); K0 = (0, 0, 0)
MATS = {
	'face_plate': ((.43, .44, .51), 1, .18, 25, 0, 'dgvp_plate'), 'face_slate': ((.265, .33, .40), 1, .18, 25, 0, 'dgvp_plate'), 'face_strip': ((.085, .088, .096), 1, .18, 25, 0, 'dgvp_plate'),
	'parts': (W1, 1, .18, 25, 0, 'dgvp'), 'lining': (W1, 1, .05, 10, 0, 'dgvp_lining'), 'lit': ((.02, .02, .02), 1, .1, 20, 1, 'dgvp_lit'),
	'reveal': ((.16, .165, .175), 1, .05, 10, 0, 'dgvp_lining'), 'dyn': (K0, 1, 0, 0, 1, 'dgvp_%s_dyn'), 'view': (K0, 1, 0, 0, 1, 'dgvp_%s_view'), 'mfd': (K0, 1, 0, 0, 0, None), 'wear': (W1, .998, .05, 10, 0, 'dgvp_%s_wear'), 'ink': (W1, .998, .10, 20, 0, 'dgvp_%s_ink'),
	'pads': ((.40, .42, .46), 1, .12, 12, 0, 'dgvp_seat'), 'padsdark': ((.13, .135, .15), 1, .14, 14, 0, 'dgvp_seat'), 'belt': ((.62, .57, .42), 1, .06, 10, 0, 'dgvp_lining'), 'cabinlamp': ((.02, .02, .02), 1, 0, 0, 1, 'dgvp_seat_lamp'),
	'cabhard': (W1, 1, .18, 25, 0, 'dgvp_hard'), 'cabsoft': (W1, 1, .08, 12, 0, 'dgvp_soft'),
	'frost': (W1, .5, .04, 10, 0, 'dgvp_frost'), 'hud': (K0, 1, 0, 0, 1, 'dgvp_hud'), 'glass': ((.03, .035, .04), .10, .9, 80, 0, 'dgvp_glass'),
}
def material (name, page):
	d, a, sp, pw, em, tex = MATS[name]; key = name + '_' + page if tex and '%' in tex else name; m = bpy.data.materials.get (key)
	if m: return m
	m = bpy.data.materials.new (key); m.use_nodes = True; em = (em,) * 3
	m['orb_mat_name'] = name; m['orb_mat_diffuse'] = [*map (float, d), float (a)]; m['orb_mat_ambient'] = [*map (float, d), 1.0]; m['orb_mat_specular'] = [float (sp)] * 3 + [1.0]; m['orb_mat_power'] = float (pw); m['orb_mat_emissive'] = [*map (float, em), 1.0]
	if tex: m['orb_tex'] = 'DeltaGliderV/%s.dds' % (tex % page if '%' in tex else tex)
	return m

# ---------------------------------------------------------------- faces to meshes: normals, texture places

def arrays (names):
	"""every group's triangles: positions (Orbiter), corner normals, class, edge, drawing place"""
	out = {}
	for name in names:
		g = Grp.all[name]; V = np.array ([O (*p) for p in g.v]); tri, cl, ed, ink = [], [], [], []; cab = g.mat in dgv_cabin_uv.CAB; X = getattr (g, 'x', {}); xs = []
		for fi, (q, c, e, w) in enumerate (g.f):
			for k in range (1, len (q) - 1): tri.append ((q[0], q[k], q[k + 1])); cl.append (c); ed.append (e); ink.append (w)
			if cab:
				x = X.get (fi)
				for k in range (1, len (q) - 1): xs.append ((x[0], [x[1][i] for i in (0, k, k + 1)], [x[2][i] for i in (0, k, k + 1)]) if x else (-1, [(0., 0.)] * 3, [(0., .5)] * 3))
		T = np.array (tri); P = V[T]; n = -np.cross (P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]); a = np.linalg.norm (n, axis=1); ok = a > 1e-12
		T, P, n, a = T[ok], P[ok], n[ok], a[ok]; cl = np.array (cl)[ok]; ed = np.array (ed)[ok]; ink = np.array (ink)[ok]; n /= a[:, None]
		# corner normals: by area over the faces of the vertex that turn less than 42 degrees from this one (flats stay flat)
		inc = [[] for _ in V]
		for t, (i, j, k) in enumerate (T): inc[i].append (t); inc[j].append (t); inc[k].append (t)
		N = np.zeros ((len (T), 3, 3)); cs = math.cos (math.radians (getattr (g, 'smooth', 42)))
		for t in range (len (T)):
			for c in range (3):
				f = np.array (inc[T[t, c]]); w = (n[f] @ n[t] > cs) * a[f]; s = (n[f] * w[:, None]).sum (0); N[t, c] = s / np.linalg.norm (s)
		pl = np.array (g.v)[T]
		tl = None
		if hasattr (g, 'flat'): tl = np.stack ([P[..., 0], -P[..., 1]], -1) / g.tile          # (the plates' finish)
		elif hasattr (g, 'tile'):          # (cloth: laid flat along the nearest axis of the ship, repeating)
			Q = place (P); a = np.abs (turn (n)).argmax (1); u = np.where (a[:, None] == 0, Q[..., 2], Q[..., 0]); v = np.where (a[:, None] == 1, -Q[..., 2], -Q[..., 1]); tl = np.stack ([u, v], -1) / g.tile
		out[name] = dict (V=V, T=T, k=getattr (g, 'dens', 1.0), cap=getattr (g, 'cap', 150), P=P, n=n, N=N, cls=cl, edge=ed, ink=ink, pl=pl, uv=tl if g.uvq is None else np.array ([[g.uvq[i] for i in t] for t in T]))
		if cab: ok_ = np.flatnonzero (ok); out[name].update (ch=np.array ([x[0] for x in xs])[ok_], cuv=np.array ([x[1] for x in xs], float)[ok_], ad=np.array ([x[2] for x in xs], float)[ok_], first=np.zeros (len (T), bool), uv=np.zeros ((len (T), 3, 2)))
	return out

def flat (P, d):
	"""laid flat, seen from outside, v down (metres): d 0 the pilot's side, 1 / 2 faces to +x / -x, 3 / 4 up / down"""
	x, y, z = P[..., 0], P[..., 1], P[..., 2]
	return {0: (x, -y), 1: (z, -y), 2: (-z, -y), 3: (x, z), 4: (x, -z), 5: (-x, -y)}[d]          # (z grows away from the pilot)

def put_sky (isl, put):
	"""a new layout"""
	sky = [(0, 0, ATLAS)]; waste = []          # a skyline: (x, y, width); the room shut in under it
	for w, h, ps, _ in isl:
		fit = min ((q for q in waste if q[2] >= w and q[3] >= h), key=lambda q: q[2] * q[3], default=None)
		if fit:
			waste.remove (fit); x, y, a, b = fit; waste += [q for q in (((x + w, y, a - w, h), (x, y + h, a, b - h)) if a * (b - h) > (a - w) * b else ((x + w, y, a - w, b), (x, y + h, w, b - h))) if q[2] > 7 and q[3] > 7]
			put (ps, x, y); continue
		best = None
		for i in range (len (sky)):
			x = sky[i][0]
			if x + w > ATLAS: break
			y, k, left = 0, i, w
			while left > 0: y = max (y, sky[k][1]); left -= sky[k][2]; k += 1
			if best is None or y < best[0]: best = (y, x, i)
		y, x, i = best
		if y + h > ATLAS: raise ValueError ('the atlas is full')
		waste += [(max (s[0], x), s[1], min (s[0] + s[2], x + w) - max (s[0], x), y - s[1]) for s in sky if s[0] < x + w and s[0] + s[2] > x and y - s[1] > 7]
		new = [s for s in sky if s[0] + s[2] <= x]
		for s in sky:
			if s[0] < x < s[0] + s[2]: new.append ((s[0], s[1], x - s[0]))
		new.append ((x, y + h, w))
		for s in sky:
			e = s[0] + s[2]
			if e > x + w: a = max (s[0], x + w); new.append ((a, s[1], e - a))
		sky = sorted (new); mg = [sky[0]]
		for s in sky[1:]:
			if s[1] == mg[-1][1]: mg[-1] = (mg[-1][0], s[1], mg[-1][2] + s[2])
			else: mg.append (s)
		sky = mg; put (ps, x, y)
PLACES = os.path.join (HERE, 'dgv_panel_atlas.npz')          # every kind of island's place on the atlas: what has one keeps it, new ones go into the free room
def unwrap (DS, places):
	"""the atlas all pages share: islands of joined faces that look one way; equal ones (keys, nuts, screws ...) share a place"""
	names = {v: k for k, v in CLS.items ()}; ppm = TPX / (S * 1e-3); seen = {}; n_isl = 0
	for D in DS:
		for name, g in D.items ():
			if g['uv'] is not None: continue
			n = g['n']; cand = np.stack ([-n[:, 2] * 1.9, n[:, 0], -n[:, 0], n[:, 1], -n[:, 1], n[:, 2] * .9], 1); d = cand.argmax (1)
			dens = np.array ([DENS.get (names[c], 1.0) for c in g['cls']]) * np.where (d == 0, 1.0, .5) * g['k']
			if name.startswith ('Wheel'): dens = dens * .75
			for k, q in WEAK.items (): m = g['cls'] == CLS[k]; dens[m] = q * .5
			art_ = np.array ([REFS[i][0] if i else 0 for i in g['ink']]); E = {}; par = list (range (len (n)))
			def find (i):
				while par[i] != i: par[i] = par[par[i]]; i = par[i]
				return i
			for t, q in enumerate (g['T']):
				for a in range (3):
					k = (min (q[a], q[(a + 1) % 3]), max (q[a], q[(a + 1) % 3]), d[t], dens[t], g['ink'][t])
					if k in E: par[find (t)] = find (E[k])
					else: E[k] = t
			sets = {}
			for t in range (len (n)): sets.setdefault (find (t), []).append (t)
			g['uv'] = np.zeros ((len (n), 3, 2)); g['dir'] = d
			parts = []
			for f in map (np.array, sets.values ()):          # (a thin frame round something: its four sides apart, or its middle would lie empty)
				p = np.stack (flat (g['P'][f], d[f[0]]), -1); b = p.reshape (-1, 2); lo, sz = b.min (0), np.ptp (b, 0) + 1e-9; e1, e2 = p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]
				if not g['ink'][f[0]] and sz.min () * ppm * dens[f[0]] > 60 and np.abs (e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]).sum () / 2 < .3 * sz.prod ():
					q = (p.mean (1) - lo) / sz - .5; k = np.where (np.abs (q[:, 0]) * sz[0] - sz[0] / 2 > np.abs (q[:, 1]) * sz[1] - sz[1] / 2, q[:, 0] > 0, 2 + (q[:, 1] > 0)); parts += [f[k == i] for i in range (4) if (k == i).any ()]
				else: parts.append (f)
			for f in parts:
				s = ppm * dens[f[0]]; u, v = flat (g['P'][f], d[f[0]]); s = min (s, g['cap'] / max (np.ptp (u), np.ptp (v), 1e-6)) if g['k'] < .5 else s; u0, v0 = u.min (), v.min (); r = REFS[g['ink'][f[0]]]; n_isl += 1
				if r and d[f[0]] == 0:          # (a lettered face's texels lie the same way round its middle)
					ox, oy, _ = O (r[1], r[2], 0); oy = -oy; u0 = math.floor ((u0 - ox) * s + 1e-3) / s + ox; v0 = math.floor ((v0 - oy) * s + 1e-3) / s + oy
				U, V_ = (u - u0) * s, (v - v0) * s
				if U.max () > ATLAS - 8: V_ = V_; q = (ATLAS - 8) / U.max (); U = U * q          # (a seam as long as the panel)
				if V_.max () > ATLAS - 8: V_ = V_ * ((ATLAS - 8) / V_.max ())
				key = (int (d[f[0]]), float (dens[f[0]]), int (art_[f[0]]), np.round (np.stack ([U, V_], -1) * 4 + .013).astype (np.int32).tobytes (), g['cls'][f].tobytes (), g['edge'][f].tobytes ())
				seen.setdefault (key, []).append ((g, f, U, V_))
	strokes = {i: q for q, i in ARTS.items ()}; mark = lambda k: np.frombuffer (hashlib.md5 (repr ((k[0], k[1], strokes.get (k[2], 0))).encode () + b''.join (k[3:])).digest (), np.uint64)
	isl = [(math.ceil (max (p[2].max () for p in ps)) + 6, math.ceil (max (p[3].max () for p in ps)) + 6, ps, tuple (map (int, mark (k)))) for k, ps in seen.items ()]
	def put (ps, x, y):
		boxes.append ((x, y))
		for i, (g, f, U, V_) in enumerate (ps):
			g['uv'][f] = np.stack ([(U + x + 3) / ATLAS, (V_ + y + 3) / ATLAS], -1)
			if not i: first.append ((g, f, len (boxes) - 1))
	boxes, first = [], []; isl.sort (key=lambda i: (-i[1], -i[0])); old = np.load (PLACES) if os.path.exists (PLACES) else None; top = 0
	if old is None:          # (too full: the plain metal seen from further off coarser, until it fits)
		z = 1.0
		while True:
			done = sorted ((i if z == 1 or i[2][0][0]['k'] >= .5 else (math.ceil ((i[0] - 6) * z) + 6, math.ceil ((i[1] - 6) * z) + 6, [(g, t, U * z, V_ * z) for g, t, U, V_ in i[2]], i[3]) for i in isl), key=lambda i: (-i[1], -i[0]))
			try: put_sky (done, put); break
			except ValueError:
				boxes.clear (); first.clear (); z *= .92
				if z < .4: raise
		print ('atlas: laid out anew, the metal seen from further off at %.2f' % z)
	else:
		have = {i[3]: i for i in isl}; at = {tuple (map (int, k)): b for k, b in zip (old['key'], old['box'])}; done = [have[k] for k in at if k in have]; full_ = np.zeros ((ATLAS // 4, ATLAS // 4), np.int32)
		def fit (i, w, h):          # an island in a place smaller than itself: coarser
			z = min ((w - 6) / (i[0] - 6), (h - 6) / (i[1] - 6)); return i if z >= 1 else (w, h, [(g, t, U * z, V_ * z) for g, t, U, V_ in i[2]], i[3])
		done = [fit (i, *(int (v) for v in at[i[3]][2:])) for i in done]
		for w, h, ps, k in done: x, y = (int (v) for v in at[k][:2]); put (ps, x, y); full_[y // 4:-(-(y + h) // 4), x // 4:-(-(x + w) // 4)] = 1
		new = [i for i in isl if i[3] not in at]; n = ATLAS // 4; new.sort (key=lambda i: (i[2][0][0]['k'] < .5, -i[0] * i[1])); small = 0          # (the largest first; plain metal seen from further off comes last: it takes what room is left, coarser)
		for i in new:
			w, h, ps, k = i; I = np.zeros ((n + 1, n + 1), np.int32); I[1:, 1:] = full_.cumsum (0).cumsum (1); z = 1.0
			while True:          # (a strip a few texels wide may be coarser along its length)
				a, b = -(-w // 4), -(-h // 4); q = I[b:, a:] - I[:-b, a:] - I[b:, :-a] + I[:-b, :-a]; f = int ((q == 0).argmax ())
				if not q.flat[f]: break
				if z < (.5 if ps[0][0]['k'] >= .5 and min (i[:2]) > 16 else .1): raise ValueError ('the atlas is full: %d x %d finds no room' % (w, h))
				z *= .75; w, h = [math.ceil ((m - 6) * .75) + 6 for m in (w, h)]
			if z < 1: small += 1; i = fit (i, w, h); ps = i[2]
			y, x = divmod (f, q.shape[1]); full_[y:y + b, x:x + a] = 1; put (ps, x * 4, y * 4); done.append (i)
		print ('atlas: %d kinds kept their places, %d are new (%d of them coarser), %d are gone' % (len (done) - len (new), len (new), small, len (at) - len (done) + len (new)))
	np.savez_compressed (places, key=np.array ([i[3] for i in done], np.uint64), box=np.array ([(*b, i[0], i[1]) for i, b in zip (done, boxes)], np.int32)); top = max (b[1] + i[1] for i, b in zip (done, boxes))
	use = {}
	for w, h, ps, _ in isl: k = names[ps[0][0]['cls'][ps[0][1][0]]]; use[k] = use.get (k, 0) + w * h
	print ('texels [%]:', {k: round (100 * v / ATLAS ** 2, 1) for k, v in sorted (use.items (), key=lambda q: -q[1])})
	area = sum (i[0] * i[1] for i in isl); print ('atlas: %d islands, %d kinds, %.0f %% of the height, %.0f %% of the area used' % (n_isl, len (isl), 100 * top / ATLAS, 100 * area / ATLAS ** 2))
	cat = lambda k: np.concatenate ([g[k][f] for g, f, i in first]); ink = cat ('ink'); refs = np.array ([(0, 0, 0)] + [(float (a), x, y) for a, x, y in REFS[1:]])
	return dict (uv=cat ('uv'), pl=cat ('pl'), cls=cat ('cls'), edge=cat ('edge'), dir=cat ('dir'), art=refs[ink, 0].astype (np.int32), ref=refs[ink, 1:], isl=np.concatenate ([np.full (len (f), i) for g, f, i in first]))

def scene (page, D, G_):
	Q = {n: (place (g['P']), turn (g['N'])) for n, g in D.items ()}; col = bpy.data.collections.new (page.id); bpy.context.scene.collection.children.link (col); m = om.MeshFile (); mats, texs = {}, {}
	M = Matrix (((PS, 0, 0, ORIGIN[0]), (0, -W_AXIS[2] * PS, V_AXIS[2] * PS, ORIGIN[2] + (W_AXIS[2] * FACE - V_AXIS[2] * 1.17) * PS), (0, -W_AXIS[1] * PS, V_AXIS[1] * PS, ORIGIN[1] + (W_AXIS[1] * FACE - V_AXIS[1] * 1.17) * PS), (0, 0, 0, 1)))          # (place () in Blender's axes)
	for name, g in D.items ():
		T, uv = g['T'], g['uv']; mt = material (G_[name].mat, page.id)
		# the Orbiter group: vertices split where normals or texture places differ
		G = om.Group (); G.label = name; G.flag = G_[name].flag; F = np.concatenate ([Q[name][0].round (5), Q[name][1].round (4), uv.round (6)], -1).reshape (-1, 8) + 0.0; q, ix = np.unique (F, axis=0, return_inverse=True); ix = ix.reshape (-1, 3)
		G.vtx = [tuple (map (float, v)) for v in q]; G.tri = [(int (a), int (c), int (b)) for a, b, c in ix if a != b and b != c and a != c]          # (Orbiter: clockwise seen from outside)
		k = mt['orb_mat_name']
		if k not in mats:
			a = om.Material (k); a.diffuse, a.ambient, a.specular, a.power, a.emissive = list (mt['orb_mat_diffuse']), list (mt['orb_mat_ambient']), list (mt['orb_mat_specular']), mt['orb_mat_power'], list (mt['orb_mat_emissive']); mats[k] = len (m.materials); m.materials.append (a)
		G.mat = mats[k]; tx = mt.get ('orb_tex')
		if tx and tx.endswith ('_view.dds') and 'DeltaGliderV/dgvp_lit.dds' not in texs: texs['DeltaGliderV/dgvp_lit.dds'] = len (m.textures); m.textures.append (('DeltaGliderV/dgvp_lit.dds', ''))          # (T_View stays the 4th)
		if tx and tx not in texs: texs[tx] = len (m.textures); m.textures.append ((tx, 'D' if tx.endswith (('_dyn.dds', '_hud.dds', '_view.dds')) else ''))
		G.tex = texs[tx] if tx else -1; m.groups.append (G)
		# the Blender object
		me = bpy.data.meshes.new (name); me.from_pydata ([(p[0], p[2], p[1]) for p in g['V']], [], [tuple (int (i) for i in t) for t in T]); ul = me.uv_layers.new (name='UVMap'); w = uv.reshape (-1, 2).copy (); w[:, 1] = 1 - w[:, 1]
		if len (me.polygons) == len (T): ul.data.foreach_set ('uv', w.ravel ()); me.polygons.foreach_set ('use_smooth', [True] * len (T)); me.normals_split_custom_set ([tuple (q) for q in g['N'].reshape (-1, 3)[:, [0, 2, 1]]])
		me.materials.append (mt); ob = bpy.data.objects.new (page.id + ':' + name, me); ob['orb_label'] = name; ob.matrix_world = M; col.objects.link (ob)
	return m, texs

def check (m):
	"""does the panel, in its place, cut the hull model's other parts in the cabin? (meshes: groups that cross it)"""
	from mathutils.bvhtree import BVHTree
	h = om.read_msh (os.path.join (ROOT, 'Meshes', 'DeltaGliderV', 'dgvb.msh')); tree = lambda gs: BVHTree.FromPolygons ([v[:3] for g in gs for v in g.vtx], [tuple (i + o for i in t) for g, o in zip (gs, np.cumsum ([0] + [len (g.vtx) for g in gs])) for t in g.tri])
	own = tree ([g for g in m.groups if not g.label.startswith (('Surround', 'Hud', 'Frost'))]); lo = min (v[2] for g in m.groups for v in g.vtx); hi = max (v[2] for g in m.groups for v in g.vtx); hit = {}
	for g in h.groups:
		if any (lo - .05 < v[2] < hi + .05 for v in g.vtx):
			n = own.overlap (tree ([g])) if g.tri else []
			if n: P = np.array ([[m0 for m0 in g.vtx[i][:3]] for t in {b for a, b in n} for i in g.tri[t]]); hit[g.label] = (len (n), P.min (0).round (3).tolist (), P.max (0).round (3).tolist ())
	print ('crossed by the hull model\'s groups (Console is hidden in this view):', hit or 'none')

def header (path, ns, mesh, page, D, texs):
	names = list (D); f3 = lambda v: '{%.5f, %.5f, %.5f}' % tuple (0.0 if abs (q) < 5e-6 else q for q in v); tex = lambda n: texs['DeltaGliderV/%s.dds' % n] + 1; g_ = '__%s_H' % os.path.basename (path)[:-2].upper ()
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', '// A page of the DeltaGlider V\'s modelled panel (Meshes/DeltaGliderV/%s.msh): its groups, controls and displays.' % mesh, '// Written by Utils/VesselKit/DeltaGliderV/blender/dgv_panel.py. Do not edit by hand.', '//',
		'// Vessel frame, metres. A control moves from the pose it is modelled in: toggles down, guards shut, keys out, knobs at their', '// middle (12 o\'clock: 0.5), rotaries at their first position (0), circuit breakers in, levers at 0 (LeverAirbrake and the wheel', '// brakes at their upper end, axis down).',
		'// Levers, keys, buttons and breakers slide `travel` metres along `axis`; toggles, guards, knobs, rotaries and wheels turn `travel`', '// radians about `axis` through `pivot`, by v\' = v cos a + (axis x v) sin a + axis (axis . v)(1 - cos a) with the cross product', '// written out in these components (as DgvHull.h\'s hinges).',
		'// Main levers: `travel` up to MAX, MAIN_RETRO down to full retro. Knobs: `travel` is the whole range, half of it to each side,', '// clockwise more. Rotaries: `stops` positions evenly over `travel`, clockwise. Wheels: `travel` is one turn (WheelTrim:', '// a positive turn moves its front up; WheelVS, WheelZoom: to the left); they look the same every STEP_. quad: top left, top right, bottom left, bottom right as', '// the pilot sees them.',
		*(['// Frost: over the windscreen; its material\'s opacity (diffuse a, 0 .. 0.99) is how far it has grown.'] if 'Frost' in D else []), '// DISPLAY: flat pieces of black glass, all on texture T_Dyn (DYN_W x DYN_H), each at its rectangle there [texels; x1, y1 exclusive],', '// v down, equally scaled in both directions. The Mfd..Display groups have uv 0..1. Lit.. and Lamp.. groups are shown only while lit.', '// Ink: the plates\' lettering; its material\'s emission is the light behind it (not additive).', '',
		'#ifndef ' + g_, '#define ' + g_, '', '#include "Orbitersdk.h"', '', 'namespace %s {' % ns, '', 'const UINT NGRP = %d;' % len (names)] + ['const UINT G_%s = %d;' % (n, i) for i, n in enumerate (names)]
	o += ['', '// textures (1-based, as in the mesh file)']
	if 'ViewerDisplay' in D: o += ['const UINT T_View = %d;' % tex ('dgvp_%s_view' % page.id)]
	if page.places: o += ['const UINT T_Dyn = %d;' % tex ('dgvp_%s_dyn' % page.id), 'const int DYN_W = %d, DYN_H = %d;' % page.dyn]
	else: o += ['const UINT T_Dyn = 0;     // (no displays)', 'const int DYN_W = 1, DYN_H = 1;']
	if 'Hud' in D: o += ['const UINT T_Hud = %d;' % tex ('dgvp_hud'), 'const double ASPECT_HUD = %.4f;     // width / height' % ((HUD[2] - HUD[0]) / (HUD[3] - HUD[1])), '// the quad\'s place in the pilot\'s picture of 1920 x 1080, 40 degrees high: left, top, right, bottom', 'const int HUD_X0 = %d, HUD_Y0 = %d, HUD_X1 = %d, HUD_Y1 = %d;' % HUD]
	o += ['', '// the panel\'s place: the middle of its page, the way up along the face, the way out of it to the pilot (x runs right)', 'const VECTOR3 ORIGIN = %s, V_AXIS = %s, W_AXIS = %s;' % (f3 (ORIGIN), f3 (V_AXIS), f3 (W_AXIS)), 'const double SCALE = %.3f;     // of the page: its drawing\'s pixel is 0.62 mm times this' % PS, '', 'struct Control { const char *name; UINT group; VECTOR3 pivot, axis; double travel; VECTOR3 quad[4]; int stops; };', 'const Control CONTROL[] = {']
	for n, g, p, a, t, q, st in page.controls: o.append ('\t{"%s", G_%s, %s, %s, %.5f, {%s}, %d},' % (n, g, f3 (place (p)), f3 (turn (a)), t * (1 if n.startswith (('Wheel', 'Knob', 'Tog', 'Guard', 'Rot', 'LeverDock')) else PS), ', '.join (f3 (place (c)) for c in q), st))
	if not page.controls: o.append ('\t{0},     // (none)')
	o += ['};', 'const int NCONTROL = %d;' % len (page.controls)]
	if any (c[0] == 'LeverMainL' for c in page.controls): o += ['const double MAIN_RETRO = %.5f;     // the main levers\' way down from 0 to full retro [m]' % (54 * S * PS * 1e-3)]
	o += ['const double STEP_%s = %.6f;     // one tooth of the wheel [rad]' % s for s in getattr (page, 'steps', {}).items ()]
	if page.places: o += ['', 'struct Display { const char *name; UINT group; int x0, y0, x1, y1; };', 'const Display DISPLAY[] = {'] + ['\t{"%s", G_Displays, %d, %d, %d, %d},' % q for q in page.places] + ['};', 'const int NDISPLAY = %d;' % len (page.places)]
	else: o += ['', 'struct Display { const char *name; UINT group; int x0, y0, x1, y1; };', 'const Display DISPLAY[] = {{0, 0, 0, 0, 0, 0}};     // (none)', 'const int NDISPLAY = 0;']
	lit = [n for n in names if n.startswith (('Lit', 'Lamp'))]; o += ['', '// the lit parts: shown only while lit', 'struct LitGroup { const char *name; UINT group; };', 'const LitGroup LIT[] = {'] + ['\t{"%s", G_%s},' % (n, n) for n in lit] + ([] if lit else ['\t{0, 0},     // (none)']) + ['};', 'const int NLIT = %d;' % len (lit)]
	if page.id == 'seat': o += ['', '// where the pages stand (whole meshes, about the page\'s middle on its face): middle [m], yaw, pitch [degrees], scale (to the mesh as it is); Main\'s is its own place', 'struct Place { const char *page; VECTOR3 middle; double yaw, pitch, scale; };', 'const Place PLACE[] = {'] + ['\t{"%s", %s, %.1f, %.1f, %.3f},' % (k, f3 (c), a, b, z / PS) for k, c, a, b, z in PLACE] + ['};', 'const int NPLACE = %d;' % len (PLACE)]
	if page.id == 'dock': o += ['', '// LeverDockRelease turns (as the toggles do). Its gas strut\'s ends as modelled: the foot in the slot, the head on the handle; DockStrut turns about the', '// foot, DockRod is drawn out of it', 'const VECTOR3 STRUT_FOOT = %s, STRUT_HEAD = %s;' % tuple (f3 (place (q)) for q in page.strut)]
	if page.id == 'lock': o += ['', '// how the doors open: back into the chamber, then aside [m]'] + ['const VECTOR3 %s = %s;' % (n, f3 (v)) for n, v in dgv_lock.MOVES.items ()]
	if page.id == 'nose': o += ['', '// the inner hatch turns about the x axis through HATCH_HINGE, up under the roof [rad]', 'const VECTOR3 HATCH_HINGE = %s;' % f3 (dgv_nose.HINGE), 'const double HATCH_TURN = %.5f;' % math.radians (-dgv_nose.TURN)]
	o += ['', '} // namespace ' + ns, '', '#endif // !' + g_]; open (path, 'w').write ('\n'.join (o) + '\n')

def tell (p, m): print ('%s: %d groups, %d triangles, most vertices %d, displays %s, ink %s' % (p.id, len (m.groups), sum (len (g.tri) for g in m.groups), max (len (g.vtx) for g in m.groups), p.dyn, p.inkn)); print (sorted (((len (g.tri), g.label) for g in m.groups), reverse=True)[:8])
def main (work, out=None):
	to = lambda *d: out or os.path.join (ROOT, *d)
	built = []
	for fn, key, mesh, hd, ns in PAGES: p = fn (built[0][0].lining, built[0][0].wall) if key == 'seat' else fn (); built.append ((p, arrays (order ()), p.groups, mesh, hd, ns))
	os.makedirs (work, exist_ok=True); cabin = [(b[0].id, b[1], b[2]) for b in built]; dgv_cabin_uv.unwrap (cabin, work)
	atlas = unwrap ([b[1] for b in built], os.path.join (out, os.path.basename (PLACES)) if out else PLACES); bpy.ops.wm.read_factory_settings (use_empty=True); pages = {}
	if not os.environ.get ('NOBAKE'): dgv_cabin_uv.bake (cabin, work)
	for p, D, G_, mesh, hd, ns in built:
		m, texs = scene (p, D, G_); om.write_msh (os.path.join (to ('Meshes', 'DeltaGliderV'), mesh + '.msh'), m); header (os.path.join (to ('Src', 'Vessel', 'DeltaGliderV'), hd + '.h'), ns, mesh, p, D, texs)
		if p.id == 'main': check (m)
		# what the wear is painted from: the faces the pilot sees, in the page's places
		if p.id in ('seat', 'lock', 'nose'): tell (p, m); continue
		w = [g['pl'][g['n'][:, 2] < -.3] for n, g in D.items () if n not in ('Wear', 'Ink', 'Glass', 'Hud', 'Frost') and not n.startswith (('Surround', 'Lit', 'Lamp'))]; np.save (os.path.join (work, 'relief_%s.npy' % p.id), np.concatenate (w).astype (np.float32))
		pages[p.id] = dict (dyn=p.dyn if p.places else None, ink=p.inkn, cells=p.cells, top=p.tall, foot=p.foot, frost=getattr (p, 'frost', []), hands=[[c[0], (c[5][0][0] + c[5][1][0]) / 2, (c[5][0][1] + c[5][2][1]) / 2] for c in p.controls])
		tell (p, m)
	np.savez (os.path.join (work, 'panel.npz'), **atlas); json.dump (dict (arts=[a for a, i in sorted (ARTS.items (), key=lambda q: q[1])], pages=pages), open (os.path.join (work, 'panel.json'), 'w')); bpy.ops.wm.save_as_mainfile (filepath=os.path.join (out or HERE, 'dgv_panel.blend'), compress=True)

if __name__ == '__main__': main (*sys.argv[sys.argv.index ('--') + 1:][:2])
