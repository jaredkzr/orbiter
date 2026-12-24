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
D.MATS.update ({'shade': ((.80, .79, .74), .05, 8, 0, 'dgvp_lining', .12), 'tint': ((.012, .014, .012), .9, 90, 0, None, 1), 'fitlabel': ((1, 1, 1), .1, 12, 0, 'dgvl_fit', None), 'paper': ((.62, .60, .55), .05, 8, .45, 'dgvl_knee', None)})
D.ALPHA.update (tint=.86, fitlabel=.998)

# ---------------------------------------------------------------- the shades

# the panes' corners [m]: top left, top right, bottom left, bottom right, seen from inside; those of the right side (1, 2: the
# passengers', from aft; 3: the windscreen's side pane); the left side is their mirror image
SIDE = {'0': ((1.198, 1.127, 4.550), (1.262, 1.162, 3.974), (1.265, .891, 4.857), (1.346, .934, 4.284)), '1': ((1.056, 1.108, 5.347), (1.148, 1.152, 4.776), (1.091, .858, 5.650), (1.208, .915, 5.084)),
	'2': ((.476, 1.249, 6.410), (.852, 1.151, 5.953), (.501, .921, 6.904), (.861, .892, 6.359))}
MID = ((-.396, 1.263, 6.444), (.396, 1.263, 6.444), (-.421, .924, 6.953), (.421, .924, 6.953))
IN, OVER, PLEATS, DEEP = .030, .013, 13, .0085          # the cloth: so far inside the pane, past its edge, its folds and half their depth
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
	a, b, c, d = q; P = lambda u, t, e=0.0: (a + (b - a) * u) * (1 - t) + (c + (d - c) * u) * t + w * e; g = M ('shade', n); k = 2 * PLEATS; U = np.linspace (0, 1, 7); hi = lambda i: IN + (DEEP if i % 2 else -DEEP)
	for i in range (k):          # each facet with corners of its own: sharp folds. Both its sides
		for to in (w, -w): grid (g, [[P (u, i / k, hi (i)) for u in U], [P (u, (i + 1) / k, hi (i + 1)) for u in U]], 'plate', to)
	H = float (np.linalg.norm ((c + d - a - b) / 2)); W = float (np.linalg.norm ((c - d + a - b) / 2)); y = lambda m: 1 + m / H; bar_ = [(-.004, -.011), (.008, -.011), (.011, -.007), (.011, .009), (.008, .013), (-.001, .013), (-.004, .009)]
	solid (M ('alu', n + 'bar'), [[P (u, y (m), IN + e) for m, e in bar_] for u in (.012, .25, .5, .75, .988)], 'plate', (1, 1)); s = .030 / W          # its lower bar, and the tab one pulls it by
	solid (M ('strap', n + 'bar'), [[P ((.10 if n == 'M' else .5) + v * s, y (m), IN + e) for m, e in ((.004, .012), (.004, .015), (.012, .022), (.026, .024), (.026, .021), (.013, .019))] for v in (-.5, .5)], 'plate', (1, 1))
	x = unit (b - a); up = unit (a + b - c - d); up = unit (up - x * (up @ x)); L = float (np.linalg.norm (b - a)); f = Fr ((a + b) / 2 + up * .013 + w * .040, x, up, w); slab (M ('grey'), f, L - .03, .032, -.018, .018, 'plate', .010, .008, 5, 5, low=True, caps=(1, 1))          # the case over it
	for s in (-1, 1): slab (M ('dark'), Fr (f (s * (L / 2 - .017), 0, -.001), x, up, w), .012, .036, -.018, .021, 'plate', .008, .006, 3, 5, low=True, caps=(1, 1)); screw (M ('alu'), f (s * (L / 2 - .017), 0, .020), w, .0036)

# ---------------------------------------------------------------- the visors

HINGE = A3 (0, 1.292, 6.302); STOW = unit (A3 (0, .56, -.83)); VX = (.006, .246); VH = .150          # their hinge; along the ceiling; across; how deep they hang
def visor (M, sx, n):
	x = STOW; o = HINGE + A3 (sx * (VX[0] + VX[1]) / 2, 0, 0) + STOW * (.012 + VH / 2); w = VX[1] - VX[0]; f = Fr (o, X, STOW, unit (np.cross (X, STOW))); r = loop (w, VH, .022, 6)
	slab (M ('tint', n), f, w - .004, VH - .004, -.0016, .0016, 'plate', .020, .0008, 2, 6, low=True, caps=(1, 1)); tube (M ('dark', n), [f (a, b, 0) for a, b in r (0)], .0036, 'plate', 10, closed=True)
	tube (M ('alu', n), [HINGE + A3 (sx * v, 0, 0) for v in VX], .0038, 'plate', 14)
	for v in (.040, .200): slab (M ('dark', n), Fr (HINGE + A3 (sx * v, 0, 0) + STOW * .009, X, STOW, f.z), .030, .030, -.0062, .0062, 'plate', .005, .0025, 3, 4, low=True, caps=(1, 1))
	slab (M ('strap', n), Fr (f (0, VH / 2 + .008, 0), X, STOW, f.z), .034, .022, -.0010, .0010, 'plate', .005, .0005, 1, 4, low=True, caps=(1, 1))
def brackets (M):
	up = unit (A3 (0, .86, .20))
	for x in (-.252, 0, .252): p = HINGE + A3 (x, 0, 0); slab (M ('grey'), Fr (p + up * .018, X, unit (np.cross (up, X)), up), .010, .020, -.026, .040, 'plate', .004, .002, 2, 4, low=True, caps=(1, 1))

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
	f, w, l = place (); slab (M ('dark'), f, .116, .088, -.012, .0034, 'plate', .006, .0014, 3, 5, low=False, caps=(0, 1)); bolts (M ('alu'), [f (a, b, .0034) for a in (-.053, .053) for b in (-.039, .039)], f.z, .0026)
	quad (M ('fitlabel'), Fr (f (0, 0, .0034), f.x, f.y, f.z), .112, .084, (0, 0, 1, .75), .0003)
	for n, x in ROCKER:
		c = f (x, .004, .0034); fr = Fr (c, f.x, f.y, f.z); s = lambda o, z: [fr (a, b, z) for a, b in loop (RW + 2 * o, RH + 2 * o, .0025 + o, 4) (0)]
		solid (M ('grey'), [s (.0028, -.001), s (.0028, .0012), s (.0022, .0018), s (.0010, .0018), s (.0008, -.002)], 'plate', (0, 0))
		solid (M ('casedark', 'Rock' + n), [[fr (a, b, z) for b, z in ((-RH / 2, -.001), (-RH / 2, .0062), (-RH / 2 + .003, .0070), (-RH / 4, .0050), (0, .0040), (RH / 4, .0050), (RH / 2 - .003, .0070), (RH / 2, .0062), (RH / 2, -.001))] for a in (-RW / 2, RW / 2)], 'plate', (1, 1))
	c = f (0, -.0315, .0034); turned (M ('orange', 'Rest'), Fr (c, f.x, f.y, f.z), [(.0052, -.001), (.0052, .0026), (.0042, .0034)], 'plate', 24)
	return f

# ---------------------------------------------------------------- the kneeboard

KW, KH = .182, .258; SW, SH = .160, .222; SY = -.008          # the board; its page; the page's middle on it
LINK = .255          # [m] each link of its arm
def knee (M):
	f = Fr ((0, 0, 0), X, Y, -Z); slab (M ('casedark'), f, KW, KH, -.0095, .0015, 'plate', .012, .003, 3, 6, low=True, caps=(1, 1)); s = lambda o, z: [f (a, b + SY, z) for a, b in loop (SW + 2 * o, SH + 2 * o, .003 + max (0, o), 5) (0)]
	solid (M ('dark'), [s (.0055, .001), s (.0052, .0030), s (.0042, .0036), s (.0012, .0036), s (0, .0026), s (0, .001)], 'plate', (0, 0)); quad (M ('paper', 'Page'), Fr (f (0, SY, .0015), f.x, f.y, f.z), SW, SH, (0, 0, 1, 1), .0006)
	c = KH / 2 - .006; slab (M ('alu'), Fr (f (0, c, .0015), f.x, f.y, f.z), .070, .018, 0, .0040, 'plate', .004, .0012, 3, 5); tube (M ('alu'), [f (a, c + .002, .0072) for a in (-.026, .026)], .0030, 'plate', 12); slab (M ('orange'), Fr (f (0, c - .0065, .0050), f.x, f.y, f.z), .052, .006, 0, .0016, 'plate', .002, .0006)          # its clip
	for a in (-1, 1): [screw (M ('alu'), f (a * (KW / 2 - .006), b * (KH / 2 - .0075), .0015), f.z, .0024) for b in (-1, 1)]
	turned (M ('alu'), Fr ((0, 0, .0095), X, Y, Z), [(.024, -.001), (.024, .003), (.021, .005), (.010, .005), (.008, .016)], 'plate', 28); slab (M ('strap'), Fr ((0, -.055, .0095), X, Y, Z), KW - .02, .030, -.001, .0018, 'plate', .003, .0008)
def arm (M):
	f = Fr ((0, 0, 0), X, Y, Z); ball = lambda r, z: [(r * math.sin (t) + 1e-5, z - r * math.cos (t)) for t in np.linspace (.02, math.pi - .02, 14)]
	turned (M ('dark'), f, ball (.0125, 0), 'plate', 24, (1, 1)); turned (M ('alu'), f, [(.0062, .008), (.0085, .014), (.0085, .024), (.0062, .028), (.0062, LINK - .028), (.0085, LINK - .024), (.0085, LINK - .014), (.0062, LINK - .008)], 'plate', 20, (1, 1))
	turned (M ('orange'), f, [(.0088, .017), (.0088, .021)], 'plate', 20, (0, 0))

def main ():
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
