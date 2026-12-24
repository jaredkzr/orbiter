# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The cabin's fittings: window shades, sun visors, the seat's control panel, the kneeboard on its arm. Writes
Meshes/DeltaGliderV/dgvp_shades.msh, dgvp_fit.msh, dgvp_knee.msh, dgvp_knee_arm.msh and Src/Vessel/DeltaGliderV/DgvFitMesh.h.

    blender -b --factory-startup -P dgv_fittings.py

Vessel frame, metres (x right, y up, z ahead); the kneeboard in its own (x right, y up on it, z away from the reader), its arm's
links along z. Made of the payloads' tiling materials (dgv_payloads.py); the lettering: dgv_fittings_paint.py."""

import math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE)
import dgv_payloads as D
from dgv_payloads import *
from dgv_seat import Shell
D.MATS.update ({'shade': T ('fabric', '#c4c1b6', .5, .04, 6), 'tint': ((.012, .014, .012), .9, 90, 0, None, 1), 'fitlabel': ((1, 1, 1), .1, 12, 0, 'dgvl_fit', None), 'paper': ((.62, .60, .55), .05, 8, .45, 'dgvl_knee', None)})
D.ALPHA.update (tint=.86, fitlabel=.998)

# ---------------------------------------------------------------- the shades

# the panes' corners [m]: top left, top right, bottom left, bottom right, seen from inside; those of the right side (1, 2: the
# passengers', from aft; 3: the windscreen's side pane); the left side is their mirror image
SIDE = {'0': ((1.198, 1.127, 4.550), (1.262, 1.162, 3.974), (1.265, .891, 4.857), (1.346, .934, 4.284)), '1': ((1.056, 1.108, 5.347), (1.148, 1.152, 4.776), (1.091, .858, 5.650), (1.208, .915, 5.084)),
	'2': ((.476, 1.249, 6.410), (.852, 1.151, 5.953), (.501, .921, 6.904), (.861, .892, 6.359))}
MID = ((-.396, 1.263, 6.444), (.396, 1.263, 6.444), (-.421, .924, 6.953), (.421, .924, 6.953))
IN, OVER, PLEATS, DEEP = .030, .013, 20, .0045          # the cloth: so far inside the pane, past its edge, its folds and half their depth
def panes ():
	"""name, corners, way in: L0 L1 L2 M R2 R1 R0"""
	m = lambda q: [A3 (-p[0], *p[1:]) for p in (q[1], q[0], q[3], q[2])]; out = [('L' + k, m (SIDE[k])) for k in '012'] + [('M', [A3 (*p) for p in MID])] + [('R' + k, [A3 (*p) for p in SIDE[k]]) for k in '210']; r = []
	for n, (a, b, c, d) in out:
		w = unit (np.cross (b - a, c - a) + np.cross (d - c, d - b)); w = w if w @ (A3 (0, .8, min (5.6, a[2])) - a) > 0 else -w; mid = (a + b + c + d) / 4
		def grow (p, q, s): u = unit (p - q); v = unit (p - s); return p + (u + v) * OVER          # (over the pane's edge, under the frame)
		r.append ((n, [p - w * ((p - mid) @ w) for p in (grow (a, b, c), grow (b, a, d), grow (c, d, a), grow (d, c, b))], w))
	return r
def shade (M, n, q, w):
	"""drawn down, as modelled: at (u, t) of its corners' quadrangle, u across, t down, and d inside the pane"""
	a, b, c, d = q; P = lambda u, t, e=0.0: (a + (b - a) * u) * (1 - t) + (c + (d - c) * u) * t + w * e; g = M ('shade', n); k = 2 * PLEATS; U = (0, .5, 1); hi = lambda i: IN + (DEEP if i % 2 else -DEEP)
	w_ = float (np.linalg.norm (b - a)) / MATS['shade'][5]; l_ = math.hypot (float (np.linalg.norm (c + d - a - b)) / 2 / k, 2 * DEEP) / MATS['shade'][5]
	for i in range (k):          # each facet with corners of its own: sharp folds; the weave runs on over them. Both its sides
		for to in (w, -w): sheet (g, [[P (u, (i + e) / k, hi (i + e)) for u in U] for e in (0, 1)], [[(u * w_, (i + e) * l_) for u in U] for e in (0, 1)], to)
	H = float (np.linalg.norm ((c + d - a - b) / 2)); W = float (np.linalg.norm ((c - d + a - b) / 2)); y = lambda m: 1 + m / H; e0 = .0225 / min (float (np.linalg.norm (b - a)), float (np.linalg.norm (d - c))); bar_ = [(-.004, -.011), (.008, -.011), (.011, -.007), (.011, .009), (.008, .013), (-.001, .013), (-.004, .009)]
	solid (M ('anod', n + 'bar'), [[P (u, y (m), IN + e * k_) for m, e in bar_] for u, k_ in ((e0, .7), (e0 + .004, 1), (.25, 1), (.5, 1), (.75, 1), (.996 - e0, 1), (1 - e0, .7))], 'plate', (1, 1)); s = .030 / W          # its lower bar, and the tab one pulls it by
	solid (M ('strap', n + 'bar'), [[P ((.10 if n == 'M' else .5) + v * s, y (m), IN + e) for m, e in ((.003, .0125), (.003, .0145), (.009, .0195), (.018, .0225), (.030, .0235), (.0305, .0220), (.018, .0210), (.010, .0178))] for v in (-.5, -.46, 0, .46, .5)], 'plate', (1, 1))
	x = unit (b - a); up = unit (a + b - c - d); up = unit (up - x * (up @ x)); L = float (np.linalg.norm (b - a)); f = Fr ((a + b) / 2 + up * .013 + w * .040, x, up, w); slab (M ('grey'), f, L - .03, .032, -.018, .018, 'plate', .010, .007, 3, 4, low=True, caps=(1, 1)); q = Fr (f (0, 0, 0), np.cross (w, up), up, w)          # the case over it
	slab (M ('rubber'), Fr (f (0, -.0152, .004), x, w, -up), L - .05, .012, 0, .0012, 'plate', .003, .0004, 1, 2); fast (M, [f (a, .002, .018) for a in np.linspace (-L / 2 + .06, L / 2 - .06, max (2, round (L / .22)))], w, 'torx', .0070, up=up)
	for s in (-1, 1): e_ = Fr (f (s * (L / 2 - .017), 0, -.001), x, up, w); slab (M ('dark'), e_, .014, .036, -.018, .0212, 'plate', .006, .0040, 2, 3, low=True, caps=(1, 1)); fast (M, [e_ (0, 0, .0212)], w, 'torx', .0085, up=up); slab (M ('anod'), on (e_, -s * .0125, .0, .0185), .010, .024, 0, .0022, 'plate', .002, .0007, 1, 2)
	for i, (p0, p1) in enumerate (((a, c), (b, d))):          # a channel down each side of the pane that the folds' ends run in, a stop at its foot
		o = unit ((b - a) if i == 0 else (a - b)); y_ = unit (p1 - p0); o = unit (o - y_ * (o @ y_)); prof = ((-.0040, IN - .014), (-.0040, IN + .0070), (-.0030, IN + .0080), (.0195, IN + .0080), (.0205, IN + .0076), (.0205, IN + .0066), (.0195, IN + .0062), (-.0012, IN + .0062), (-.0012, IN - .014))
		solid (M ('grey'), [[p + o * u + w * e for u, e in prof] for p in (p0, p1 + y_ * .012)], 'plate', (0, 0)); slab (M ('dark'), Fr (p1 + y_ * .012 + o * .0048 + w * (IN + .001), o, w, y_), .0200, .034, -.004, .003, 'plate', .003, .0010, 1, 3, low=True, caps=(1, 1))

# ---------------------------------------------------------------- the visors

HINGE = A3 (0, 1.292, 6.302); STOW = unit (A3 (0, .56, -.83)); VX = (.006, .246); VH = .150          # their hinge; along the ceiling; across; how deep they hang
def visor (M, sx, n):
	x = STOW; o = HINGE + A3 (sx * (VX[0] + VX[1]) / 2, 0, 0) + STOW * (.012 + VH / 2); w = VX[1] - VX[0]; f = Fr (o, X, STOW, unit (np.cross (X, STOW))); r = loop (w, VH, .022, 6)
	slab (M ('tint', n), f, w - .004, VH - .004, -.0016, .0016, 'plate', .020, .0008, 2, 6, low=True, caps=(1, 1)); hoop (M ('dark', n), f, w + .005, VH + .005, .0245, [(.0070, -.0022), (.0062, -.0036), (.0012, -.0036), (0, -.0024), (0, .0024), (.0012, .0036), (.0062, .0036), (.0070, .0022)], 7)
	tube (M ('milled', n), [HINGE + A3 (sx * v, 0, 0) for v in VX], .0038, 'plate', 16)
	for v in (.040, .200):          # its clamps on the rod, two screws in each; friction rings beside them
		c = Fr (HINGE + A3 (sx * v, 0, 0) + STOW * .009, X, STOW, f.z); slab (M ('anodark', n), c, .030, .030, -.0062, .0062, 'plate', .005, .0018, 2, 5, low=True, caps=(1, 1)); [fast (M, [Fr (c (0, 0, 0), c.x, c.y, c.z * e) (a, .0085, .0062) for a in (-.0085, .0085)], c.z * e, 'torx', .0058, part=n, up=STOW) for e in (1, -1)]
		for e in (1, -1): turned (M ('milled', n), Fr (HINGE + A3 (sx * v + e * .0155, 0, 0), Y, Z, X * e), [(.0040, 0), (.0066, .0004), (.0066, .0030), (.0040, .0034)], 'plate', 20, (0, 0))
	t = Fr (f (0, VH / 2 + .0085, 0), X, STOW, f.z); slab (M ('webbing', n), t, .036, .024, -.0010, .0010, 'plate', .004, .0004, 1, 4, low=True, caps=(1, 1)); [strip (M, 'zigzag', Fr (t.o, t.x, t.y, t.z * e) (-.014, .0, .0010), Fr (t.o, t.x, t.y, t.z * e) (.014, .0, .0010), STOW, t.z * e, .008, n) for e in (1, -1)]
def brackets (M):
	up = unit (A3 (0, .86, .20))
	for x in (-.252, 0, .252): p = HINGE + A3 (x, 0, 0); slab (M ('grey'), Fr (p + up * .018, X, unit (np.cross (up, X)), up), .010, .020, -.026, .040, 'plate', .004, .0016, 2, 4, low=True, caps=(1, 1)); [fast (M, [p + X * e * .005 + up * a for a in (0, .030)], X * e, 'torx', .0062, up=up) for e in (1, -1)]

# ---------------------------------------------------------------- the seat's panel, on the plate beside Main's right side

def place ():
	"""that plate's upper one: its middle, across, up, out (dgv_seat.py fillet)"""
	got = []
	class Q (Shell):
		def __init__ (s): s.body = s.trim = s.parts = Grp ('none', 'grey')
		def plate_on (s, g, surf, w, l, h, *a, **k): got.append ((surf, w, l, h))
	keep = Grp.all; Grp.all = {}; q = Q (); fr, a, b = q.page ('rx'); q.fillet (fr, a, b, 1); Grp.all = keep; surf, w, l, h = got[0]; p, n = surf (-.02, .0); up = unit (surf (-.4, 0)[0] - surf (.4, 0)[0]); up = unit (up - n * (up @ n)); r = np.cross (n, up); print ('the plate: %.3f down, %.3f across' % (w, l)); return Fr (p + n * h, r, up, n), w, l
ROCKER = (('slide', -.034), ('height', 0.0), ('recline', .034)); RW, RH = .019, .034
def seat_panel (M):
	f, w, l = place (); slab (M ('grey'), f, .116, .088, -.012, .0034, 'plate', .006, .0012, 2, 5, low=False, caps=(0, 1)); fast (M, [f (a, b, .0034) for a in (-.0525, .0525) for b in (-.0385, .0385)], f.z, 'torx', .0056, up=f.y)
	quad (M ('fitlabel'), Fr (f (0, 0, .0034), f.x, f.y, f.z), .112, .084, (0, 0, 1, .75), .0003)
	for n, x in ROCKER:          # a rocker in its bezel: finger hollows, a ridge to feel in the middle, an index line at each end
		fr = on (f, x, .004, .0034); s = lambda o, z: [fr (a, b, z) for a, b in loop (RW + 2 * o, RH + 2 * o, .0025 + o, 5) (0)]; solid (M ('dark'), [s (.0032, -.001), s (.0032, .0010), s (.0026, .0019), s (.0012, .0020), s (.0006, .0014), s (.0006, -.002)], 'plate', (0, 0))
		H_ = ((-RH / 2, -.001), (-RH / 2, .0056), (-RH / 2 + .0012, .0068), (-RH / 2 + .0034, .0070), (-RH / 3, .0056), (-RH / 5, .0048), (-.0016, .0044), (-.0008, .0051), (.0008, .0051), (.0016, .0044), (RH / 5, .0048), (RH / 3, .0056), (RH / 2 - .0034, .0070), (RH / 2 - .0012, .0068), (RH / 2, .0056), (RH / 2, -.001))
		solid (M ('casedark', 'Rock' + n), [[fr (a, b, z - d) for b, z in H_] for a, d in ((-RW / 2, .0010), (-RW / 2 + .0010, 0), (-RW / 4, -.0) if 0 else (0, .0005), (RW / 2 - .0010, 0), (RW / 2, .0010))], 'plate', (1, 1)); [slab (M ('polyw', 'Rock' + n), on (fr, 0, e * (RH / 2 - .0056), .0060), .0075, .0011, 0, .0006, 'plate', .0004, .0002, 1, 1) for e in (1, -1)]
	c = f (0, -.0315, .0034); r_ = Fr (c, f.x, f.y, f.z); turned (M ('dark'), r_, [(.0078, 0), (.0078, .0010), (.0070, .0018), (.0060, .0018), (.0056, .0004)], 'plate', 32, (0, 0)); turned (M ('orange', 'Rest'), r_, [(.0052, -.001), (.0052, .0024), (.0046, .0032), (.0034, .0031), (.0020, .0027), (0, .0026)], 'plate', 28, (0, 0))
	return f

# ---------------------------------------------------------------- the kneeboard

KW, KH = .182, .258; SW, SH = .160, .222; SY = -.008          # the board; its page; the page's middle on it
LINK = .255          # [m] each link of its arm
def knee (M):
	f = Fr ((0, 0, 0), X, Y, -Z); slab (M ('casedark'), f, KW, KH, -.0095, .0015, 'plate', .012, .0026, 3, 7, low=True, caps=(1, 1)); hoop (M ('rubber'), f, KW + .0016, KH + .0016, .0128, [(.0010, -.0072), (0, -.0062), (0, -.0018), (.0010, -.0008)], 7); s = lambda o, z: [f (a, b + SY, z) for a, b in loop (SW + 2 * o, SH + 2 * o, .003 + max (0, o), 5) (0)]
	solid (M ('dark'), [s (.0055, .001), s (.0053, .0028), s (.0046, .0036), s (.0012, .0036), s (.0004, .0030), s (0, .001)], 'plate', (0, 0)); quad (M ('paper', 'Page'), Fr (f (0, SY, .0015), f.x, f.y, f.z), SW, SH, (0, 0, 1, 1), .0006)
	c = KH / 2 - .006; k = Fr (f (0, c, .0015), f.x, f.y, f.z); slab (M ('milled'), k, .074, .020, 0, .0026, 'plate', .003, .0008, 2, 4); fast (M, [k (a, .002, .0026) for a in (-.0325, .0325)], f.z, 'torx', .0056); tube (M ('milled'), [k (a, .0030, .0062) for a in (-.024, .024)], .0024, 'plate', 14); [slab (M ('milled'), on (k, a, .0030, .0020), .0035, .0080, 0, .0068, 'plate', .0012, .0008, 1, 2) for a in (-.0245, .0245)]          # its clip: a sprung jaw on a pin, a rubber lip
	solid (M ('anod'), [[k (a, y, z + t) for a, t in ((-w_, 0), (w_, 0), (w_, .0012), (-w_, .0012))] for y, z, w_ in ((.0085, .0088, .016), (.0045, .0086, .021), (.0010, .0070, .0225), (-.0045, .0046, .0225), (-.0080, .0040, .0225), (-.0095, .0046, .0225))], 'plate'); slab (M ('orange'), on (k, 0, -.0072, .0026), .043, .0042, 0, .0016, 'plate', .0012, .0005, 1, 2); print_ (M, 'knee', wallf (k (0, -.0030, .0066), f.z), w=.030) if 0 else None
	fast (M, [f (a * (KW / 2 - .0068), b * (KH / 2 - .0072), .0015) for a in (-1, 1) for b in (-1, 1)], f.z, 'torx', .0058); piece (M, 'smudge0', on (f, -.075, -.121, .0016), .05, .02) if 0 else None
	b_ = Fr ((0, 0, .0095), -X, Y, Z); print_ (M, 'knee', wallf (b_ (0, .080, 0), Z), w=.060); turned (M ('anod'), Fr ((0, 0, .0095), X, Y, Z), [(.0260, -.001), (.0260, .0024), (.0252, .0032), (.0205, .0040), (.0150, .0050), (.0118, .0085), (.0112, .0150), (.0100, .0160)], 'plate', 40); fast (M, [b_ (.0215 * math.cos (a), .0215 * math.sin (a), .0036) for a in np.arange (6) * math.pi / 3], Z, 'torx', .0052)
	w_ = Fr ((0, -.055, .0095), X, Y, Z); slab (M ('strap'), w_, KW - .02, .030, -.001, .0018, 'plate', .003, .0006, 1, 2); [slab (M ('dark'), on (w_, e * (KW / 2 - .016), 0), .012, .042, -.001, .0042, 'plate', .003, .0012, 2, 3) for e in (1, -1)]; [strip (M, 'zigzag', w_ (e * (KW / 2 - .030), .012, .0018), w_ (e * (KW / 2 - .030), -.012, .0018), X, Z, .009) for e in (1, -1)]
def arm (M):
	f = Fr ((0, 0, 0), X, Y, Z); ball = lambda r, z: [(r * math.sin (t) + 1e-5, z - r * math.cos (t)) for t in np.linspace (.02, math.pi - .02, 14)]
	turned (M ('anodark'), f, ball (.0125, 0), 'plate', 28, (1, 1)); turned (M ('anod'), f, [(.0062, .0090), (.0074, .0110), (.0092, .0140), (.0092, .0170), (.0084, .0175), (.0084, .0205), (.0092, .0210), (.0092, .0240), (.0070, .0285), (.0064, .0300), (.0064, LINK - .030), (.0070, LINK - .0285), (.0092, LINK - .024), (.0092, LINK - .014), (.0074, LINK - .011), (.0062, LINK - .009)], 'plate', 28, (1, 1))
	turned (M ('orange'), f, [(.0085, .0174), (.0090, .0178), (.0090, .0202), (.0085, .0206)], 'plate', 28, (0, 0)); [slab (M ('rubber'), Fr (A3 (.0091 * math.cos (a), .0091 * math.sin (a), LINK - .019), Z, unit (A3 (-math.sin (a), math.cos (a), 0)), A3 (math.cos (a), math.sin (a), 0)), .0085, .0018, -.0004, .0008, 'plate', .0008, .0003, 1, 2) for a in np.arange (10) * math.pi / 5]

def main ():
	indoors ()
	TOL[0] = .00005
	v = lambda q: '{%.4f, %.4f, %.4f}' % tuple (float (a) for a in q); grp = lambda ids, *n: [i for k, i in sorted (ids.items ()) if k.split ('_')[0] in n]; lst = lambda q: '{%s}' % ', '.join (map (str, q)); out = lambda M, n: D.export (M, os.path.join ('..', n), A3 (0, 0, 0), True)[0]
	o = ['// Copyright (c) Martin Schweiger', '// Licensed under the MIT License', '', "// The cabin's fittings (Meshes/DeltaGliderV/dgvp_shades.msh, dgvp_fit.msh, dgvp_knee.msh): shades, visors, the seat's panel, the", '// kneeboard. Written by Utils/VesselKit/DeltaGliderV/blender/dgv_fittings.py. Do not edit by hand.', '', '#pragma once', '#include "Orbitersdk.h"', '', 'namespace dgvfit {', '']
	M = D.Mesh ('shades'); Q = panes (); [shade (M, *q) for q in Q]; ids = out (M, 'dgvp_shades')
	o += ['// a shade, drawn down as modelled: its cloth, its bar (two groups); its corners in the plane of its pane (top left, top right, bottom', '// left, bottom right, seen from inside) and the way in', 'struct Shade { const char *id; UINT cloth, bar[2]; VECTOR3 at[4], in; };', 'const Shade SHADE[] = {'] + ['\t{"%s", %d, %s, {%s}, %s},' % (n, grp (ids, n)[0], lst (grp (ids, n + 'bar')), ', '.join (map (v, q)), v (w)) for n, q, w in Q] + ['};', 'const int NSHADE = %d;' % len (Q), 'const double SHADE_IN = %.4f;     // [m] the cloth inside the pane' % IN, '']
	M = D.Mesh ('fit'); [visor (M, s, n) for s, n in ((-1, 'VisorL'), (1, 'VisorR'))]; brackets (M); f = seat_panel (M); ids = out (M, 'dgvp_fit')
	for n in ('VisorL', 'VisorR', *('Rock' + r for r, _ in ROCKER), 'Rest'): q = grp (ids, n); o += ['static UINT %s[] = %s;' % (n, lst (q)), 'const UINT N%s = %d;' % (n, len (q))]
	o += ['// the visors: stowed along the ceiling as modelled; they turn down about the x axis through VISOR_HINGE', 'const VECTOR3 VISOR_HINGE = %s, VISOR_STOWED = %s;' % (v (HINGE), v (STOW)), 'const double VISOR_TURN = %.4f, VISOR_X0 = %.3f, VISOR_X1 = %.3f, VISOR_H = %.3f;     // [rad] until it hangs straight down; across (the right one), deep [m]' % (-(math.pi - math.atan2 (-STOW[2], STOW[1])), *VX, VH + .02), '']
	o += ["// the seat's panel: its middle, the ways right, up and out; the rockers' middles along the first (slide, height, recline), each a half up", '// and a half down; the button that puts the seat back', 'const VECTOR3 PANEL = %s, PANEL_X = %s, PANEL_Y = %s, PANEL_Z = %s;' % (v (f (0, .004, .0034)), v (f.x), v (f.y), v (f.z)), 'const double ROCKER_X[3] = {%s}, ROCKER_W = %.4f, ROCKER_H = %.4f, REST_Y = %.4f;' % (', '.join ('%.4f' % x for _, x in ROCKER), RW, RH, -.0355), '']
	M = D.Mesh ('knee'); knee (M); ids = out (M, 'dgvp_knee'); M = D.Mesh ('arm'); arm (M); out (M, 'dgvp_knee_arm')
	o += ['// the kneeboard: its page (a texture of its own), size and middle; the board; where its arm holds it; the length of the arm\'s two links', 'const UINT KNEE_PAGE = %d, KNEE_TEX = %d;' % (grp (ids, 'Page')[0], TEX (os.path.join (ROOT, 'Meshes/DeltaGliderV/dgvp_knee.msh'), 'dgvl_knee')), 'const double KNEE_W = %.4f, KNEE_H = %.4f, KNEE_Y = %.4f, KNEE_BW = %.4f, KNEE_BH = %.4f, KNEE_BACK = %.4f, KNEE_LINK = %.4f;' % (SW, SH, SY, KW, KH, .0245, LINK), '', '} // namespace dgvfit', '']
	open (os.path.join (ROOT, 'Src/Vessel/DeltaGliderV/DgvFitMesh.h'), 'w').write ('\n'.join (o))
def TEX (path, name):
	"""the texture's number in the mesh file (from 1)"""
	L = open (path).read ().split ('\n'); i = next (k for k, l in enumerate (L) if l.startswith ('TEXTURES')); return next (k for k in range (1, 20) if name in L[i + k])
if __name__ == '__main__': main ()
