#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The International Space Station (ProjectAlpha_ISS), built from dimensions: writes the mesh, its
surface configuration (Config/GC) and the break-up parts (Config/Damage).

    python3 Utils/VesselKit/ISS/build.py [--out <root>] [--npz <file for render.py>]

Orbiter's frame: x starboard, y zenith, z forward [m]; the origin is in the truss (S0). Fixed by the
vessel's configuration, scenarios and flights: the five docking ports (PORTS), the solar wings' boxes
(Config/Damage: x = +-34 and +-50, along z)."""

import argparse, math, os, sys
import numpy as np
HERE = os.path.dirname (os.path.abspath (__file__)); ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..'))
sys.path[:0] = [HERE, os.path.join (ROOT, 'Utils', 'BlenderMsh')]
from geo import Station, Frame, V, X, Y, Z, unit, W0
from cells import uv as cell

PI = math.pi
PORTS = [(0.08, -5.8, 15.7), (0.09, -17.9, -3.8), (0.05, -4.3, -36.3), (0.05, -7.7, 10.3), (0.05, -18.3, -23.7)]
YU, YR, YT = -5.2, -4.3, -0.9      # axes of the US modules, of the Russian ones, of the truss
RU = 2.2                           # radius of the US modules
st = Station ()
rng = np.random.default_rng (7)
U = rng.uniform
pick = lambda a: a[rng.integers (len (a))]

# material: texture, colour factor, smoothness, metalness (Config/GC; the maps win where a texture has them)
MATS = {
	'lab': ('st_lab', 1.0, 0.52, 0.2), 'node': ('st_node', 1.0, 0.45, 0.1), 'kibo': ('st_kibo', 1.0, 0.6, 0.3), 'smooth': ('st_smooth', 1.0, 0.72, 0.5),
	'rus': ('st_rus', 1.0, 0.18, 0.0), 'cloth': ('st_cloth', 1.0, 0.2, 0.0), 'trim': ('st_trim', 1.0, 0.3, 0.0),
	'sawf': ('st_saw_f', 1.0, 0.8, 0.0), 'sawb': ('st_saw_b', 1.0, 0.28, 0.0), 'rsol': ('st_rsol', 1.0, 0.7, 0.0), 'rad': ('st_rad', 1.0, 0.27, 0.0),
}
ORU = ['oru%d' % i for i in range (8)]
WHITE_ORU = ['oru0', 'oru1', 'oru4', 'oru7']

# ---- small things ---------------------------------------------------------------

def sign (f, R, a, z, w, h, tex, lift=0.012):
	"""a sign bent round a cylinder, reading along its axis, its top towards the zenith"""
	t = f.d (V (-math.sin (a), math.cos (a), 0)); s = 1 if (t[1] if abs (t[1]) > 0.05 else t[2]) >= 0 else -1
	n0 = f.d (V (math.cos (a), math.sin (a), 0)); r = np.cross (n0, t * s); q = cell (tex); k = 5; P, N, T = [], [], []
	for i in range (k):
		v = i / (k - 1); b = a + s * h * (0.5 - v) / R; n = f.d (V (math.cos (b), math.sin (b), 0)); c = f.p (0, 0, z) + n * (R + lift)
		P += [c - r * w / 2, c + r * w / 2]; N += [n, n]; T += [(q[0], q[1] + v * (q[3] - q[1])), (q[2], q[1] + v * (q[3] - q[1]))]
	st.add ('trim', np.array (P), np.array (N), np.array (T), [t for i in range (k - 1) for t in ((2 * i, 2 * i + 1, 2 * i + 3), (2 * i, 2 * i + 3, 2 * i + 2))])

def blanket (P00, P10, P11, P01, nu=4, nv=3, amp=0.03, mat='cloth', scale=3.472, bulge=0.05):
	"""a loose blanket over four corners (seen from outside: P00 top left, clockwise)"""
	P00, P10, P11, P01 = (np.asarray (p, float) for p in (P00, P10, P11, P01)); u, v = np.meshgrid (np.linspace (0, 1, nu + 1), np.linspace (0, 1, nv + 1)); u, v = u.ravel ()[:, None], v.ravel ()[:, None]
	P = P00 * (1 - u) * (1 - v) + P10 * u * (1 - v) + P11 * u * v + P01 * (1 - u) * v; n = unit (np.cross (P10 - P00, P11 - P00))
	e = (np.sin (PI * u) * np.sin (PI * v)); d = bulge * e ** 0.5 + amp * rng.standard_normal ((len (P), 1)) * (e > 0.01); Q = P + n * d
	K = nu + 1; G = Q.reshape (nv + 1, K, 3); gu = np.gradient (G, axis=1); gv = np.gradient (G, axis=0); N = np.cross (gu, gv).reshape (-1, 3); N /= np.linalg.norm (N, axis=1)[:, None]
	o = U (0, 1, 2); w, h = np.linalg.norm (P10 - P00), np.linalg.norm (P01 - P00)
	T = np.hstack ([u * w / scale + o[0], v * h / scale + o[1]]); tri = []
	for j in range (nv):
		for i in range (nu): a = j * K + i; tri += [(a, a + 1, a + K + 1), (a, a + K + 1, a + K)]
	st.add (mat, Q, N, T, tri)

def cable (p0, p1, sag=0.1, r=0.012, k=6, tex='white', wob=0.04):
	p0, p1 = np.asarray (p0, float), np.asarray (p1, float); t = np.linspace (0, 1, k)[:, None]; d = np.asarray (sag, float) if np.ndim (sag) else V (0, -sag, 0)
	st.tube ('trim', p0 + (p1 - p0) * t + d * np.sin (PI * t) + wob * rng.standard_normal ((k, 3)) * np.sin (PI * t), r, 4, tex)

def cables_cyl (f, R, z0, z1, a, count=3, tex=('white', 'white', 'tan', 'lgrey')):
	"""harnesses along a module, clamped now and then"""
	for i in range (count):
		k = max (4, int ((z1 - z0) / 0.6)); zz = np.linspace (z0, z1, k); aa = a + i * 0.022 + 0.012 * rng.standard_normal (k); rr = R + 0.03 + 0.012 * rng.random (k)
		st.tube ('trim', f.p (np.stack ([rr * np.cos (aa), rr * np.sin (aa), zz], 1)), U (0.009, 0.016), 4, pick (tex))
	for z in np.arange (z0 + 0.3, z1, 0.9): st.box ('trim', f.cyl (R + 0.03, a + 0.022 * (count - 1) / 2, z), (0.022 * R * count + 0.04, 0.05, 0.05), 'lgrey', ends=True)

def camera (f):
	"""an outside camera on a stalk, along f's z"""
	st.tube ('trim', [f.p (0, 0, 0), f.p (0, 0, 0.55)], 0.035, 6, 'white'); g = f.at ((0, 0, 0.62)); st.box ('trim', g, (0.2, 0.34, 0.16), 'white', bevel=0.02)
	st.quad ('trim', g.p (0, -0.172, 0), g.d (0, -1, 0), g.z, 0.15, 0.15, 'lens'); st.box ('trim', g.at ((0.17, -0.06, 0)), (0.1, 0.16, 0.1), 'alu')
	st.quad ('trim', g.p (0.17, -0.142, 0), g.d (0, -1, 0), g.z, 0.09, 0.09, 'lamp')

def grapple (f):
	st.lathe ('trim', f, [(0, 0.28), (0.1, 0.28), (0.12, 0.24)], 16, tex='lgrey'); st.disc ('trim', f, 0.24, 16, 'grapple', 0.12); st.tube ('trim', [f.p (0, 0, 0.12), f.p (0, 0, 0.42)], 0.018, 6, 'steel'); st.disc ('trim', f, 0.03, 8, 'steel', 0.42)
	st.quad ('trim', f.p (0.0, 0.33, 0.08), f.z, f.y, 0.2, 0.2, 'target')

def dish (f, r, depth=0.28, tex='dish'):
	"""an antenna dish opening along f's z"""
	k = np.linspace (0, 1, 7); st.lathe ('trim', f, [(depth * t * t, r * t) for t in k], 32, tex=tex, disc=True); st.lathe ('trim', f, [(depth * t * t + 0.02, r * t) for t in k[::-1]], 32, tex=tex, disc=True)
	for i in range (3): a = i * 2 * PI / 3; st.tube ('trim', [f.p (r * 0.7 * math.cos (a), r * 0.7 * math.sin (a), depth * 0.5), f.p (0, 0, depth + 0.45 * r)], 0.012, 4, 'lgrey')
	st.lathe ('trim', f, [(depth + 0.35 * r, 0), (depth + 0.35 * r, 0.09), (depth + 0.6 * r, 0.06), (depth + 0.6 * r, 0)], 10, tex='white')

def pole (p0, p1, r=0.03, tex='white', n=6): st.tube ('trim', [p0, p1], r, n, tex)

def lattice (p0, p1, w, bays, up=Y, r=0.03, tex='lgrey', n=4, diag=True, h=None):
	"""a square lattice boom between two points"""
	f = Frame (p0, np.asarray (p1, float) - np.asarray (p0, float), up); L = np.linalg.norm (np.asarray (p1, float) - np.asarray (p0, float)); h = h or w; c = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
	for x, y in c: pole (f.p (x, y, 0), f.p (x, y, L), r, tex, n)
	for i in range (bays + 1):
		z = L * i / bays
		for k in range (4): pole (f.p (*c[k], z), f.p (*c[(k + 1) % 4], z), r * 0.8, tex, n)
		if diag and i < bays:
			for k in range (4): a, b = (k, (k + 1) % 4) if (i + k) % 2 else ((k + 1) % 4, k); pole (f.p (*c[a], z), f.p (*c[b], z + L / bays), r * 0.7, tex, n)

def aps_ring (f, r=0.82, length=0.45, tex='dock'):
	"""a docking ring with its guide petals; its face is f's xy plane, facing +z"""
	st.lathe ('trim', f, [(-length, r + 0.10), (-0.10, r + 0.10), (-0.10, r + 0.05), (0, r + 0.05), (0, r - 0.09)], 40, tex='alu', reps=8); st.lathe ('trim', f, [(0, r - 0.09), (-0.40, r - 0.09)], 40, tex='dark', reps=8); st.disc ('trim', f, r - 0.09, 40, tex, -0.38)
	for k in range (3): c = f.cyl (r - 0.13, k * 2 * PI / 3 + 0.5, -0.12); st.box ('trim', c, (0.42, 0.34, 0.03), 'alu', bevel=0.01)
	st.lathe ('trim', f, [(-0.2, r + 0.13), (-0.14, r + 0.13)], 40, tex='dark')
	for k in range (12): c = f.cyl (r + 0.10, k * PI / 6 + 0.1, -0.28); st.box ('trim', c, (0.12, 0.2, 0.09), pick (['dark', 'alu', 'gold']), bevel=0.01)

def berth (f, h=0.22, face='cbm', r=1.02):
	"""a berthing port on a module's side (f's z outward), its cover or its open ring"""
	st.lathe ('trim', f, [(-0.35, r + 0.22), (0.02, r + 0.22), (0.05, r + 0.12), (h, r + 0.12), (h, r - 0.02)], 36, tex='alu', reps=6)
	if face == 'cover': st.lathe ('trim', f, [(h, r + 0.02), (h + 0.05, r * 0.8), (h + 0.09, 0)], 36, tex='cover', disc=True)
	elif face: st.disc ('trim', f, r - 0.02, 36, face, h - 0.05)
	for k in range (16): c = f.cyl (r + 0.2, k * PI / 8 + 0.1, 0.07); st.box ('trim', c, (0.07, 0.07, 0.1), 'dark' if k % 4 else 'gold')

def us_module (f, z0, z1, mat='node', R=RU, cone=0.62, r0=1.25, r1=1.25, free=(), seed=1, rails=1.0, reps=2, targets=0, boxes=8, v0=0.0, lines=(0.9, 2.4), n=64):
	"""a pressurised module about f's z: skin, end cones, ring frames, handrails, boxes, harnesses.
	free: (angle, z, radius) of places kept clear"""
	g = np.random.default_rng (seed); a0, a1 = z0 + (cone if r0 < R else 0), z1 - (cone if r1 < R else 0); sc = 6.944 * (2 * PI * R / reps) / 6.944
	st.lathe (mat, f, [(z0, r0), (a0, R), (a1, R), (z1, r1)], n, reps, sc, v0=v0)
	st.lathe ('trim', f, [(z0, max (0.3, r0 - 0.35)), (z0, r0 + 0.01)], n, tex='dark', reps=8); st.lathe ('trim', f, [(z1, r1 + 0.01), (z1, max (0.3, r1 - 0.35))], n, tex='dark', reps=8)   # (no gap to look through beside an adapter)
	for z in (a0, a1): st.lathe ('trim', f, [(z - 0.05, R - 0.01), (z - 0.05, R + 0.035), (z + 0.05, R + 0.035), (z + 0.05, R - 0.01)], n, tex='lgrey', reps=8)
	ok = lambda a, z, m: all (math.hypot ((((a - b) + PI) % (2 * PI) - PI) * R, z - c) > r + m for b, c, r in free)
	for k in range (12):   # handrails: rows along, some across
		a = (k + 0.5) * PI / 6
		z = a0 + 0.3
		while z < a1 - 0.9:
			L = pick ([0.6, 0.9, 1.2])
			if g.random () < 0.55 * rails and ok (a, z + L / 2, 0.55): st.rail_cyl (f, R, a, z + L / 2, L)
			if g.random () < 0.18 * rails and ok (a + 0.2, z, 0.6): st.rail_cyl (f, R, a + 0.2, z, 0.6, False)
			z += L + g.uniform (0.25, 0.8)
	for e, z in ((0, a0), (1, a1)):   # on the end cones
		r = (r0, r1)[e]
		if r >= R: continue
		for k in range (12):
			a = k * PI / 6 + 0.26; zz = (z0 + a0) / 2 if e == 0 else (z1 + a1) / 2; rr = (R + r) / 2; c = f.cyl (rr, a, zz); nrm = unit (c.z * cone + c.y * (-1 if e == 0 else 1) * (R - r))
			if g.random () < 0.6 * rails: st.rail (c.o, nrm, c.x, 0.6)
			elif g.random () < 0.6: st.box ('trim', Frame (c.o + nrm * 0.05, nrm, c.x), (0.34, 0.22, 0.12), pick (['white', 'lgrey', 'oru6', 'oru4']), bevel=0.015)
	for _ in range (boxes):
		a, z = g.uniform (0, 2 * PI), g.uniform (a0 + 0.3, a1 - 0.3); w, h, d = g.uniform (0.2, 0.6), g.uniform (0.2, 0.7), g.uniform (0.05, 0.16)
		if ok (a, z, 0.6): st.crate (f.cyl (R - 0.01, a, z), (w, h, d), pick (['white', 'lgrey', 'white']), pick (WHITE_ORU + ['oru6', 'louvre', 'vent']), 0.012)
	for i in range (targets):   # the black dots the arm's cameras measure by
		a, z = g.uniform (0, 2 * PI), g.uniform (a0 + 0.3, a1 - 0.3)
		if ok (a, z, 0.5): st.slab ('trim', f, R, a - 0.085, a + 0.085, z - 0.19, z + 0.19, 0.02, 'target', n=2)
	for a in lines:
		if all (abs ((a - b + PI) % (2 * PI) - PI) * R > r + 0.15 for b, c, r in free): cables_cyl (f, R, a0 + 0.1, a1 - 0.1, a, int (g.integers (2, 5)))
	for k in range (4):   # trunnion pins
		a = k * PI / 2 + 0.55
		if ok (a, a1 - 0.35, 0.3): c = f.cyl (R, a, a1 - 0.35); st.lathe ('trim', c, [(0, 0.09), (0.05, 0.09), (0.05, 0.04), (0.24, 0.04), (0.24, 0)], 10, tex='steel')
	st.hull_cyl (f, [(z0, r0), (a0, R + 0.05), (a1, R + 0.05), (z1, r1)])

def cloth_boxes (f, R, a0, a1, z0, z1, n=1, h=0.3):
	"""blanket-covered equipment on a module's side (a slab with soft edges)"""
	for i in range (n):
		b0, b1 = a0 + (a1 - a0) * i / n + 0.015, a0 + (a1 - a0) * (i + 1) / n - 0.015; c = f.cyl (R, (b0 + b1) / 2, (z0 + z1) / 2); w = (b1 - b0) * R
		st.box ('cloth', c.at ((0, 0, h / 2 - 0.05)), (w, z1 - z0, h + 0.1), bevel=0.07, scale=3.472)
		for s in (-1, 1): st.rail (c.p (s * w * 0.3, 0, h), c.z, c.y, min (1.0, (z1 - z0) * 0.6))

# ---- US and partner modules -------------------------------------------------------

def modules ():
	fu = Frame ((0.05, YU, 0), Z, Y)          # along the station, angle 0 to starboard, 90 deg to the zenith
	UPA, SB, PT, DN = PI / 2, 0.0, PI, -PI / 2
	# Unity, with its four side ports, and the adapter to the Russian segment
	st.begin ('unity'); us_module (fu, -7.0, -1.75, 'lab', free=[(k * PI / 2, -3.8, 1.35) for k in range (4)], seed=3, targets=9, boxes=10, v0=0.15)
	st.lathe ('trim', fu, [(-1.75, 1.2), (-1.35, 1.2)], 32, tex='lgrey', reps=8)
	for k, face in ((0, None), (1, None), (2, None), (3, None)): berth (fu.cyl (RU, k * PI / 2, -3.8), 0.24, face)
	f = Frame ((0.05, YU, -7.0)); ring = lambda y, z, r, k=40: np.stack ([0.05 + r * np.cos (np.linspace (0, 2 * PI, k + 1)), y + r * np.sin (np.linspace (0, 2 * PI, k + 1)), np.full (k + 1, z)], 1)
	oblique ([(YU, -7.0, 1.15), (YU, -7.35, 1.15), (YR, -8.55, 0.98), (YR, -9.0, 0.98)], -1, 'dcloth'); st.hull (np.vstack ([ring (YU, -7.0, 1.2, 12), ring (YR, -9.0, 1.05, 12)]))
	for k in range (7): a = k * 0.9; cable (V (0.05 + 1.25 * math.cos (a), YU + 1.25 * math.sin (a), -7.0), V (0.05 + 1.1 * math.cos (a + 0.3), YR + 1.1 * math.sin (a + 0.3), -9.1), V (0.12 * math.cos (a), 0.12 * math.sin (a), 0), 0.011, 7)
	# Destiny
	st.begin ('destiny'); us_module (fu, -1.35, 7.0, 'lab', seed=5, targets=16, boxes=8, free=[(DN, 4.4, 0.45), (-0.1, 3.4, 0.6), (PI + 0.1, 3.4, 0.6)], lines=(0.95, 2.2, 3.7, -0.75), v0=0.4)
	c = fu.cyl (RU, DN, 4.4); st.lathe ('trim', c, [(0, 0.42), (0.1, 0.42), (0.1, 0.27), (0.04, 0.27)], 24, tex='lgrey'); st.disc ('trim', c, 0.27, 24, 'glass', 0.04)
	for s, a in ((1, 0.05), (-1, PI - 0.05)): sign (fu, RU, a, 3.4, 1.1, 0.58, 'us', 0.02); sign (fu, RU, a - s * 0.32, 3.4, 0.9, 0.42, 't_usa', 0.02)
	g = fu.cyl (RU, 0.75, 1.6); grapple (g)
	for s in (-1, 1):   # the struts that carry the truss
		for z in (0.35, 2.4):
			a = PI / 2 - s * 0.62; p = fu.cyl (RU, a, z).o; st.box ('trim', fu.cyl (RU + 0.03, a, z), (0.4, 0.4, 0.12), 'lgrey', bevel=0.02)
			st.tube ('trim', [p, V (s * 2.0, YT - 1.85, 0.5 + (z - 1.3) * 0.7)], 0.075, 8, 'white'); st.tube ('trim', [p, V (s * 3.6, YT - 1.85, 0.2 + (z - 1.3) * 0.7)], 0.06, 8, 'white')
	# Harmony and the forward docking adapter
	st.begin ('harmony'); us_module (fu, 7.35, 13.75, 'node', free=[(k * PI / 2, 10.3, 1.35) for k in range (4)], seed=8, targets=4, boxes=16, lines=(0.75, 2.45, 3.95, -0.8))
	st.lathe ('trim', fu, [(7.0, 1.2), (7.35, 1.2)], 32, tex='lgrey', reps=8)
	berth (fu.cyl (RU, UPA, 10.3), 0.24, 'cover'); berth (fu.cyl (RU, SB, 10.3), 0.24, None); berth (fu.cyl (RU, PT, 10.3), 0.24, None)
	p = PORTS[3]; berth (Frame ((p[0], YU - RU, p[2]), -Y, Z), YU - RU - p[1], 'cbm')
	x, y, z = PORTS[0]; oblique ([(YU, 13.75, 1.12), (YU, 14.0, 1.12), (y, 15.05, 0.92), (y, 15.3, 0.92)], 1, 'dcloth', x); aps_ring (Frame ((x, y, z)))
	st.hull (np.vstack ([ring (YU, 13.75, 1.2, 12), ring (y, 15.66, 0.95, 12)]))
	for k in range (9):   # adapter: handrails, boxes, harnesses over the black insulation
		a = k * 2 * PI / 9 + 0.2; c, s = math.cos (a), math.sin (a); m = V (x + 1.06 * c, (YU + y) / 2 + 1.06 * s, 14.5); n = unit (V (c, s, 0.15))
		if k % 3: st.rail (m, n, unit (V (0.0, y - YU, 1.3)), 0.6)
		else: st.box ('trim', Frame (m + n * 0.06, n, Z), (0.3, 0.36, 0.16), pick (['white', 'oru4', 'oru2']), bevel=0.015)
		cable (V (0.05 + 1.3 * c, YU + 1.3 * s, 13.75), V (x + 1.0 * c, y + 1.0 * s, 15.2), V (0.1 * c, 0.1 * s, 0), 0.013, 7, pick (['white', 'tan', 'white']))
	camera (fu.cyl (RU, 1.2, 12.6)); camera (fu.cyl (RU, 2.6, 8.3))
	# Columbus, starboard
	st.begin ('columbus'); fc = Frame ((0, YU, 10.3), X, Y); us_module (fc, 2.55, 9.45, 'smooth', 2.24, 0.55, 1.2, 1.5, seed=11, rails=0.55, boxes=7, targets=2, lines=(0.9, 2.5), free=[(PI, 6.2, 1.0)]); st.disc ('trim', fc, 1.5, 40, 'cover', 9.45)
	sign (fc, 2.24, PI, 6.2, 1.6, 0.32, 't_columbus', 0.02)
	for s in (-1, 1):   # the outside platforms on its far end
		o = V (9.5, YU + s * 1.35, 10.3); lattice (o + V (0, 0, -0.9), o + V (0, 0, 0.9), 0.5, 3, Y, 0.035, 'lgrey', 5); lattice (o, o + V (1.5, 0, 0), 0.9, 2, Y, 0.035, 'lgrey', 5)
		for z in (-0.65, 0.65): st.crate (Frame (o + V (1.5, 0, z), X, Y), (0.95, 1.0, 0.85), pick (['white', 'tan']), pick (ORU), 0.03, rails=1)
		st.crate (Frame (o + V (0.8, s * 0.45, 0), Y * s, X), (1.0, 1.0, 0.7), 'white', pick (ORU), 0.03)
	st.hull_box ((9.4, YU - 2.4, 9.1), (11.9, YU + 2.4, 11.5))
	# Kibo, port: laboratory, storage module on top, outside platform, arm
	st.begin ('kibo'); fk = Frame ((0, YU, 10.3), -X, Y); us_module (fk, 2.55, 13.75, 'kibo', 2.2, 0.5, 1.2, 1.7, seed=13, rails=0.6, boxes=9, free=[(PI / 2, 10.6, 1.4), (-0.27, 8.9, 0.6), (PI + 0.1, 8.9, 0.5)], lines=(0.7, 2.5)); st.disc ('trim', fk, 1.7, 40, 'plate', 13.75)
	sign (fk, 2.2, -0.12, 8.9, 1.15, 0.6, 'jp', 0.02); sign (fk, 2.2, -0.42, 8.9, 1.0, 0.45, 't_japan', 0.02); sign (fk, 2.2, PI + 0.1, 8.9, 1.15, 0.6, 'jp', 0.02)
	for a in (0.4, 0.62): c = Frame (fk.p (0, 0, 13.75), -X, Y).at ((math.cos (a * 5) * 0.8, 0.95, 0)); st.disc ('trim', c, 0.27, 20, 'glass', 0.05); st.lathe ('trim', c, [(0, 0.34), (0.08, 0.34), (0.08, 0.27), (0.04, 0.27)], 20, tex='alu')
	berth (fk.cyl (2.2, PI / 2, 10.6), 0.2, None)
	st.begin ('kibo_storage'); fe = Frame ((-10.6, YU + 2.42, 10.3), Y, Z); us_module (fe, 0.0, 4.25, 'kibo', 2.2, 0.35, 1.3, 1.95, seed=14, rails=0.7, boxes=5, lines=(2.2,)); st.disc ('trim', fe, 1.95, 48, 'cover', 4.25)
	for a in (0.5, 2.4, 4.4): st.crate (fe.at ((1.25 * math.cos (a), 1.25 * math.sin (a), 4.24)), (0.5, 0.7, 0.35), 'dark', pick (ORU), 0.02)
	grapple (fe.at ((0.3, -0.4, 4.27)))
	st.begin ('kibo_platform'); o = V (-17.1, YU - 0.75, 10.3); st.lathe ('trim', Frame ((-13.75, YU - 0.75, 10.3), -X, Y), [(0, 0.75), (0.35, 0.75), (0.45, 0.6), (0.8, 0.6)], 20, tex='lgrey', reps=4)
	st.box ('trim', Frame (o, Y, Z), (5.1, 4.0, 1.5), 'dcloth', 'dcloth', 0.12); st.hull_box (o - V (2.7, 1.0, 3.7), o + V (2.7, 2.1, 3.7))
	for i in range (4):
		for k in range (3):
			for s in (-1, 1): st.quad ('trim', o + V (-1.9 + 1.25 * i, s * 0.755, -1.3 + 1.3 * k), Y * s, Z, 0.95, 0.95, pick (['oru0', 'oru7', 'cbm', 'oru4', 'plate']), rng.integers (4))
	for i in range (4):   # experiments plugged into its sides
		for s in (-1, 1):
			L, w = U (1.3, 1.9), U (0.75, 0.95); q = Frame (o + V (-1.85 + 1.25 * i, U (-0.2, 0.2), s * 2.0), Z * s, Y); st.lathe ('trim', q, [(0, 0.3), (0.2, 0.3)], 12, tex='steel')
			if U () < 0.85: st.box ('cloth' if i % 2 else 'trim', q.at ((0, 0, 0.2 + L / 2)), (w, U (0.8, 1.05), L), pick (['white', 'lgrey', 'tan']), pick (ORU), 0.04, scale=3.472 if i % 2 else None); st.quad ('trim', q.p (0, 0, 0.206 + L), q.z, q.y, w * 0.8, w * 0.8, pick (ORU)); st.rail (q.p (0, 0.5, 0.2 + L / 2), q.y, q.z, 0.8, 'yellow')
	for i in range (3): st.crate (Frame (o + V (-2.0 + 1.7 * i, 0.75, 0.6 - 0.9 * (i % 2)), Y, Z), (0.9, 1.1, U (0.6, 1.2)), pick (['white', 'tan', 'lgrey']), pick (ORU), 0.03, rails=1)
	for _ in range (26):   # clutter between the experiments
		x, z = U (-2.4, 2.4), U (-1.8, 1.8); c = Frame (o + V (x, 0.75, z), Y, Z if U () < 0.5 else X); st.crate (c, (U (0.15, 0.6), U (0.15, 0.6), U (0.1, 0.5)), pick (['white', 'dark', 'gold', 'lgrey', 'tan', 'dark']), pick (ORU + ['foil', 'dcloth', 'vent']), 0.015)
	for _ in range (14): a = V (U (-2.4, 2.4), 0.8, U (-1.8, 1.8)); cable (o + a, o + a + V (U (-1.2, 1.2), 0.05, U (-1.0, 1.0)), -0.12, 0.014, 6, pick (['white', 'tan', 'dark']))
	for s in (-1, 1): st.tube ('trim', o + V (2.3, 0.75, s * 1.7) + np.array ([[0, 0, 0], [0, 0.5, 0], [0.1, 0.8, 0], [0.4, 0.95, 0]]), 0.05, 6, 'yellow'); camera (Frame (o + V (-2.3, 0.7, s * 1.7), Y, -X))
	st.begin ('kibo'); b = V (-13.95, YU + 1.5, 9.4); st.box ('trim', Frame (b + V (0.15, 0, 0), Y, Z), (0.7, 0.7, 0.8), 'white', bevel=0.04); arm ([b + V (0, 0.4, 0), b + V (-0.3, 4.6, 0.2), b + V (-3.4, 1.7, 0.9), b + V (-3.6, 0.6, 0.9)], 0.16, None)
	# Quest, starboard of Unity
	st.begin ('quest'); fq = Frame ((0, YU, -3.8), X, Y); us_module (fq, 2.55, 6.0, 'lab', 1.98, 0.45, 1.25, 1.05, seed=17, reps=2, rails=0.5, boxes=3, targets=4, lines=()); us_module (fq, 6.0, 8.7, 'lab', 1.02, 0.02, 1.02, 0.98, seed=18, reps=1, rails=0.8, boxes=2, lines=(1.0,), free=[(-PI / 2, 7.6, 0.55)], n=40)
	cloth_boxes (fq, 1.98, 0.35, 2.8, 3.25, 5.4, 3); cloth_boxes (fq, 1.98, 3.4, 4.3, 3.25, 5.4, 1); st.disc ('trim', fq, 0.98, 32, 'plate', 8.7)
	c = fq.cyl (1.02, -PI / 2, 7.6); st.lathe ('trim', c, [(-0.1, 0.56), (0.1, 0.56), (0.1, 0.5)], 28, tex='alu'); st.disc ('trim', c, 0.5, 28, 'cover', 0.08); hoop (c.at ((0, 0, 0.14)), 0.62, 0.02, 'gold')
	for k in range (4): a = 0.5 + 0.75 * k; c = fq.cyl (2.45, a, 6.05); st.lathe ('trim', c.at ((0, 0, 0), Z, Y), [(0.45 * math.cos (t), 0.45 * math.sin (t)) for t in np.linspace (PI, 0, 9)][::1], 16, tex='white')
	# Leonardo, port of Unity
	st.begin ('leonardo'); fl = Frame ((0, YU, -3.8), -X, Y); us_module (fl, 2.55, 9.0, 'smooth', 2.22, 0.75, 1.2, 0.95, seed=19, rails=0.45, boxes=5, lines=(2.3,), v0=0.5, free=[(0.1, 5.6, 0.95), (PI, 5.6, 0.95)]); st.disc ('trim', fl, 0.95, 32, 'cbm', 9.0); grapple (fl.at ((0, 0, 9.0)))
	for s, a in ((1, 0.05), (-1, PI - 0.05)): sign (fl, 2.22, a, 5.6, 1.6, 0.336, 't_leonardo', 0.02); sign (fl, 2.22, a + s * 0.3, 5.6, 0.8, 0.42, 'it', 0.02)
	# Tranquility under Unity, with the cupola, the inflatable module and the second docking adapter
	st.begin ('tranquility'); x, y, z = PORTS[1]; ft = Frame ((x, 0, z), -Y, Z)   # 90 deg: forward
	us_module (ft, 7.85, 14.55, 'node', free=[(k * PI / 2, 11.2, 1.35) for k in range (4)], seed=23, targets=5, boxes=16, lines=(0.8, 2.3, -0.8), v0=0.3)
	st.lathe ('trim', ft, [(7.6, 1.2), (7.85, 1.2)], 32, tex='lgrey', reps=8); berth (ft.cyl (RU, 0, 11.2), 0.22, 'cover'); berth (ft.cyl (RU, PI, 11.2), 0.22, 'cover'); berth (ft.cyl (RU, PI / 2, 11.2), 0.2, None); berth (ft.cyl (RU, -PI / 2, 11.2), 0.2, None)
	st.lathe ('trim', ft, [(14.55, 1.15), (14.9, 1.15), (16.35, 0.93), (17.5, 0.93)], 40, tex='dcloth', reps=2, crease=60); aps_ring (Frame ((x, y, z), -Y, Z)); st.hull_cyl (ft, [(14.5, 1.2), (17.86, 0.95)])
	for k in range (8):
		a = k * PI / 4; st.rail_cyl (ft, 1.03, a, 15.7, 0.7)
		if k % 2: st.crate (ft.cyl (0.93, a + 0.3, 16.9), (0.32, 0.42, 0.16), 'white', pick (ORU), 0.012)
	cupola (ft.cyl (RU + 0.2, PI / 2, 11.2)); beam_module (ft.cyl (RU + 0.2, -PI / 2, 11.2))
	# Z1 above Unity: the box truss, gyroscopes, dish antennas
	st.begin ('z1'); fz = Frame ((0.05, YU + RU + 0.2, -3.8), Y, Z); st.lathe ('trim', fz, [(-0.1, 1.2), (0.35, 1.2), (0.5, 1.45)], 32, tex='lgrey', reps=8)
	w, h = 1.45, 3.0
	for sx in (-1, 1):
		for sz in (-1, 1): st.beam ('trim', fz.p (sx * w, sz * w, 0.4), fz.p (sx * w, sz * w, h), 0.14, tex='white')
	for zz in (0.45, 1.7, h):
		for k in range (4): c = [(-w, -w), (w, -w), (w, w), (-w, w)]; st.beam ('trim', fz.p (*c[k], zz), fz.p (*c[(k + 1) % 4], zz), 0.12, tex='white')
	for k in range (4):
		q = fz.at ((0, 0, 1.7)).cyl (1.42, k * PI / 2, 0); blanket (q.p (1.35, 1.2, 0), q.p (-1.35, 1.2, 0), q.p (-1.35, -1.2, 0), q.p (1.35, -1.2, 0), 4, 4); st.crate (q.at ((0.5, -0.4, 0.05)), (1.0, 0.9, 0.35), 'white', pick (ORU), 0.03); st.crate (q.at ((-0.6, 0.6, 0.05)), (0.7, 0.7, 0.25), 'lgrey', pick (ORU), 0.03)
	blanket (*[fz.p (a, b, h) for a, b in ((w, w), (-w, w), (-w, -w), (w, -w))], 4, 4); st.hull_box ((-1.7, YU + RU, -5.5), (1.7, YU + RU + 3.3, -2.3))
	for s, hh in ((-1, 3.0), (1, 2.3)):
		p = fz.p (-s * 1.1, -0.9, h); q = p + V (s * 0.5, hh, -0.8); st.tube ('trim', [p, q], 0.07, 8, 'gold'); st.box ('trim', Frame (q), (0.35, 0.4, 0.4), 'white', bevel=0.03); dish (Frame (q + V (0, 0.3, 0.05), V (s * 0.2, 0.9, -0.35), Z), 0.92)
	# loops of harness between the modules
	st.begin ('unity')
	for a in (0.7, 1.0, 2.2, 2.45, -0.9, -2.2): cable (fu.cyl (2.3, a, -2.6).o, fu.cyl (2.3, a + U (-0.1, 0.1), -0.5).o, fu.d (V (math.cos (a), math.sin (a), 0)) * -0.25, 0.02, 8); cable (fu.cyl (2.28, a + 0.05, -2.5).o, fu.cyl (2.3, a + U (-0.15, 0.15), -0.4).o, fu.d (V (math.cos (a), math.sin (a), 0)) * -0.1, 0.012, 8, 'tan')
	st.begin ('harmony')
	for a in (0.7, 1.05, 2.2, 2.5, -0.9, -2.3): cable (fu.cyl (2.3, a, 6.2).o, fu.cyl (2.3, a + U (-0.1, 0.1), 8.2).o, fu.d (V (math.cos (a), math.sin (a), 0)) * -0.25, 0.02, 8)

def hoop (f, r, t, tex, n=28): a = np.linspace (0, 2 * PI, n + 1); st.tube ('trim', f.p (np.stack ([r * np.cos (a), r * np.sin (a), 0 * a], 1)), t, 6, tex)

def oblique (secs, sg, tex, x=0.05, n=40, mat='trim'):
	"""a tapered tube whose axis steps sideways: sections (y, z, r), sg: the way z runs"""
	a = np.linspace (0, 2 * PI, n + 1); q = cell (tex); P, N, T, tri = [], [], [], []; L = np.concatenate ([[0], np.cumsum ([math.hypot (b[0] - c[0], b[1] - c[1]) for b, c in zip (secs, secs[1:])])]); L /= L[-1]
	for i, (y, z, r) in enumerate (secs):
		P.append (np.stack ([x + r * np.cos (a), y + r * np.sin (a), np.full (n + 1, z)], 1)); N.append (np.stack ([np.cos (a), np.sin (a), 0 * a + 0.12 * sg], 1) / 1.0072)
		T.append (np.stack ([q[0] + (q[2] - q[0]) * np.abs ((a / PI * 2) % 2 - 1), np.full (n + 1, q[1] + (q[3] - q[1]) * L[i])], 1))
	k = np.arange (n); K = n + 1
	for i in range (len (secs) - 1): A, B, C, D = i * K + k, i * K + k + 1, (i + 1) * K + k + 1, (i + 1) * K + k; t = [np.stack ([A, B, C], 1), np.stack ([A, C, D], 1)]; tri += t if sg > 0 else [x[:, ::-1] for x in t]
	st.add (mat, np.vstack (P), np.vstack (N), np.vstack (T), np.vstack (tri))

def arm (pts, r, flag):
	"""a jointed robot arm along points: booms, joint boxes, cameras"""
	pts = [np.asarray (p, float) for p in pts]
	for i, (a, b) in enumerate (zip (pts, pts[1:])):
		d = unit (b - a); L = np.linalg.norm (b - a); f = Frame (a, d, Z if abs (d[1]) > 0.5 else Y); e = min (0.4, L * 0.2)
		st.lathe ('trim', f, [(e, r * 0.9), (e, r), (L - e, r), (L - e, r * 0.9)], 16, tex='white', reps=2)
		for z in (e, L * 0.5, L - e): st.lathe ('trim', f, [(z - 0.06, r), (z - 0.06, r * 1.15), (z + 0.06, r * 1.15), (z + 0.06, r)], 16, tex='lgrey')
		if L > 4: st.rail (f.p (0, r, L * 0.3), f.y, f.z, 0.9); st.rail (f.p (0, r, L * 0.7), f.y, f.z, 0.9); cables_cyl (f, r, e, L - e, 2.6, 2)
		if L > 4 and i == 1: camera (Frame (f.p (0, r, 0.8), f.y, f.z))
		if flag and L > 4 and i == 0: sign (f, r, 0.0, L * 0.6, 0.62, 0.3, flag, 0.006); sign (f, r, PI, L * 0.6, 0.62, 0.3, flag, 0.006)
	for i, p in enumerate (pts):
		d = unit (pts[min (i + 1, len (pts) - 1)] - pts[max (i - 1, 0)]); f = Frame (p, X if abs (d[0]) < 0.8 else Z, d); s = r * 2.5
		st.lathe ('trim', f, [(-s * 0.75, 0), (-s * 0.75, s * 0.55), (s * 0.75, s * 0.55), (s * 0.75, 0)], 16, tex='white', reps=2); st.box ('trim', f.at ((0, s * 0.3, 0)), (s * 1.0, s * 0.9, s), 'white', bevel=0.03); st.box ('trim', f.at ((0, -s * 0.3, s * 0.3)), (s * 0.8, s * 0.8, s * 0.6), 'lgrey', bevel=0.03)

def cupola (f):
	"""seven windows, shutters open; f: on the side port, z outward"""
	st.lathe ('trim', f, [(0, 1.3), (0.35, 1.48), (0.5, 1.48)], 36, tex='white', reps=6); k6 = [2 * PI * (k + 0.5) / 6 for k in range (6)]; r0, r1, z0, z1 = 1.42, 0.82, 0.5, 1.35
	for k in range (6):
		a, b = k6[k], k6[k] + PI / 3; P = [f.p (r1 * math.cos (a), r1 * math.sin (a), z1), f.p (r1 * math.cos (b), r1 * math.sin (b), z1), f.p (r0 * math.cos (b), r0 * math.sin (b), z0), f.p (r0 * math.cos (a), r0 * math.sin (a), z0)]
		n = unit (np.cross (P[1] - P[0], P[2] - P[0])); m = sum (P) / 4
		if n @ (m - f.p (0, 0, 0.5)) < 0: P = [P[1], P[0], P[3], P[2]]; n = -n
		def pane (s, lift, tex):
			Q = np.array ([m + (p - m) * s + n * lift for p in P]); t = cell (tex); st.add ('trim', Q, np.tile (n, (4, 1)), [(t[0], t[1]), (t[2], t[1]), (t[2], t[3]), (t[0], t[3])], [(0, 1, 2), (0, 2, 3)]); return Q
		pane (1.0, 0, 'lgrey'); O, I = pane (0.0001, 0, 'white'), None
		Q0 = np.array ([m + (p - m) * 0.80 + n * 0.05 for p in P]); Q1 = np.array ([m + (p - m) * 0.70 + n * 0.05 for p in P]); pane (0.70, 0.012, 'glass')
		for i in range (4):   # its frame
			j = (i + 1) % 4; st.add ('trim', np.array ([Q0[i], Q0[j], Q1[j], Q1[i]]), np.tile (n, (4, 1)), np.tile ([(cell ('white')[0] + 0.02, cell ('white')[1] + 0.02)], (4, 1)), [(0, 1, 2), (0, 2, 3)]); st.beam ('trim', Q0[i], Q0[j], 0.05, 0.07, n, 'lgrey')
		# the shutter, folded out from the outer edge
		e0, e1 = (P[2], P[3]); mid = (e0 + e1) / 2; out = unit (mid - f.p (0, 0, z0)); w = np.linalg.norm (e1 - e0); g = Frame (mid + out * 0.42 + f.z * 0.10, unit (f.z - out * 0.25), out)
		st.box ('trim', g, (w * 0.92, 0.78, 0.07), 'white', 'oru7', 0.02); st.beam ('trim', mid, g.p (0, -0.3, -0.03), 0.06, tex='alu')
	st.lathe ('trim', f, [(z1 - 0.05, 0.84), (z1 + 0.05, 0.80), (z1 + 0.05, 0.42), (z1, 0.42)], 6 * 6, tex='lgrey', reps=6); st.disc ('trim', f, 0.42, 36, 'glass', z1); hoop (f.at ((0, 0, z1 + 0.06)), 0.45, 0.03, 'alu')
	g = Frame (f.p (0, 1.25, z1 + 0.25), unit (f.z - f.y * 0.3), f.y); st.lathe ('trim', g, [(-0.03, 0), (-0.03, 0.46), (0.04, 0.46), (0.04, 0)], 28, tex='white'); st.hull_cyl (f, [(0, 1.5), (0.5, 1.7), (1.5, 0.9)])

def beam_module (f):
	"""the inflatable module: ribbed, soft, bound with straps"""
	st.lathe ('trim', f, [(0, 1.2), (0.3, 1.2)], 32, tex='alu', reps=6); prof = [(0.3, 1.0)] + [(0.45 + 3.3 * t, 1.62 * math.sin (PI * (0.13 + 0.74 * t)) ** 0.55 + 0.035 * (i % 2)) for i, t in enumerate (np.linspace (0, 1, 17))] + [(3.95, 0.8), (3.95, 0)]
	st.lathe ('cloth', f, prof, 40, 3, 3.472, crease=50)
	for k in range (10):
		a = k * PI / 5; q = [f.p ((r + 0.02) * math.cos (a), (r + 0.02) * math.sin (a), z) for z, r in prof[1:-1]]; st.tube ('trim', q, 0.03, 4, 'tan')
	st.disc ('trim', f, 0.7, 28, 'cbm', 3.97); grapple (f.at ((0, 0, 3.97))); st.hull_cyl (f, [(0, 1.2), (1.0, 1.7), (3.2, 1.7), (4.0, 0.8)])

# ---- the truss ----------------------------------------------------------------------

HEX = [(1.05, 1.9), (2.2, 0.62), (2.2, -0.62), (1.05, -1.9), (-1.05, -1.9), (-2.2, -0.62), (-2.2, 0.62), (-1.05, 1.9)]   # (z, y) about the axis, clockwise from the top front
HP = lambda k, x, s=1.0: V (x, YT + HEX[k % 8][1] * s, HEX[k % 8][0] * s)

def frame_truss (x0, x1, bays, skins, seed):
	"""a segment of the eight-sided truss: longerons, frames, and on each face a skin: 'cloth', 'plate', 'bay' (open, equipment inside), None"""
	g = np.random.default_rng (seed); xs = np.linspace (x0, x1, bays + 1); d = 1 if x1 > x0 else -1
	for k in range (8): n = unit (HP (k, 0) - V (0, YT, 0)); st.beam ('trim', HP (k, x0), HP (k, x1), 0.11, 0.11, n, 'alu' if k in (1, 2) else 'lgrey')
	for x in xs:
		for k in range (8): st.beam ('trim', HP (k, x), HP (k + 1, x), 0.12, 0.10, X, 'lgrey', False)
	for i in range (bays):
		a, b = sorted ((xs[i], xs[i + 1])); a += 0.06; b -= 0.06
		for k in range (8):
			t = skins[k] if not isinstance (skins[k], (list, tuple)) else skins[k][i % len (skins[k])]; p, q = HP (k, 0), HP (k + 1, 0); n = unit (np.cross (X, q - p)); n = n if n @ (p + q - 2 * V (0, YT, 0)) > 0 else -n
			at = lambda x, v, l=0.0: V (x, 0, 0) + p * (1 - v) + q * v + n * l
			right = np.cross (n, unit (p - q)); xl, xr = (a, b) if right[0] > 0 else (b, a); w = np.linalg.norm (q - p)
			if t == 'cloth': blanket (at (xl, 0.04, 0.02), at (xr, 0.04, 0.02), at (xr, 0.96, 0.02), at (xl, 0.96, 0.02), 5, 4, 0.022)
			elif t == 'plate':
				c = at ((a + b) / 2, 0.5); st.quad ('trim', c, n, p - q, b - a, w * 0.92, 'plate')
				if g.random () < 0.7: st.crate (Frame (at (g.uniform (a + 0.5, b - 0.5), 0.5), n, p - q), (g.uniform (0.5, 0.9), w * g.uniform (0.4, 0.7), g.uniform (0.1, 0.35)), 'white', pick (ORU), 0.02)
			elif t == 'bay':
				st.quad ('trim', at ((a + b) / 2, 0.5, -0.62), n, p - q, b - a, w * 0.98, 'bay%d' % g.integers (3))
				for _ in range (int (g.integers (1, 4))): st.crate (Frame (at (g.uniform (a + 0.35, b - 0.35), 0.5, -0.6), n, p - q), (g.uniform (0.3, 0.8), w * g.uniform (0.35, 0.8), g.uniform (0.25, 0.6)), pick (['white', 'lgrey', 'white', 'dark']), pick (ORU), 0.02)
				if g.random () < 0.5: st.beam ('trim', at (a, 0.05, -0.05), at (b, 0.95, -0.05), 0.06, tex='lgrey')
			elif t == 'x': pole (at (a, 0.02), at (b, 0.98), 0.045, 'tan'); pole (at (a, 0.98), at (b, 0.02), 0.045, 'tan')
			if t in ('cloth', 'plate') and g.random () < 0.55: L = 0.9; st.rail (at (g.uniform (a + 0.5, b - 0.5), 0.12, 0.05), n, X, L)
			if t == 'cloth' and k != 0:   # what is strapped to the blankets
				for _ in range (int (g.integers (0, 4))):
					c = Frame (at (g.uniform (a + 0.35, b - 0.35), g.uniform (0.25, 0.75)), n, p - q); m = g.random (); w0, h0, d0 = g.uniform (0.2, 0.75), g.uniform (0.2, 0.55), g.uniform (0.1, 0.35)
					if m < 0.45: st.box ('cloth', c.at ((0, 0, d0 / 2)), (w0, h0, d0 + 0.05), bevel=0.05, scale=3.472)
					elif m < 0.85: st.crate (c, (w0, h0, d0), pick (['white', 'lgrey', 'tan', 'dark']), pick (ORU + ['louvre', 'plate']), 0.02)
					else: st.lathe ('trim', c, [(0, 0.09), (0.1, 0.09), (0.1, 0.06), (d0 + 0.1, 0.06), (d0 + 0.1, 0)], 10, tex=pick (['alu', 'gold', 'dark']))
			if t in ('cloth', 'plate') and g.random () < 0.8:   # harnesses along the edge, crossing over now and then
				v = g.choice ([0.06, 0.94]); xs_ = np.linspace (xl, xr, 7)
				for e in range (int (g.integers (1, 4))): st.tube ('trim', [at (x, v + (0.02 * e + 0.012 * g.standard_normal ()) * (1 if v < 0.5 else -1), 0.055 + 0.012 * e) for x in xs_], g.uniform (0.010, 0.02), 4, pick (['white', 'tan', 'white', 'dark']))
				if g.random () < 0.4: x = g.uniform (a + 0.3, b - 0.3); st.tube ('trim', [at (x + 0.04 * g.standard_normal (), u, 0.07 + 0.05 * math.sin (PI * u)) for u in np.linspace (0.03, 0.97, 6)], 0.013, 4, pick (['white', 'tan']))
			if t == 'cloth' and g.random () < 0.3: st.quad ('trim', at (g.uniform (a + 0.4, b - 0.4), 0.82, 0.09), n, p - q, 0.28, 0.28, 'target')

def open_truss (x0, x1, bays, w=1.55, h=1.55, r=0.05, y=YT):
	"""an open box truss (S3, S6): longerons, frames, crossed struts, harnesses"""
	c = [(-h, -w), (-h, w), (h, w), (h, -w)]; xs = np.linspace (x0, x1, bays + 1)
	for i, x in enumerate (xs):
		for k in range (4):
			a, b = c[k], c[(k + 1) % 4]; st.beam ('trim', V (x, y + a[0], a[1]), V (x, y + b[0], b[1]), 0.10, tex='lgrey')
			if i < bays:
				m = c[k] if i % 2 else c[(k + 1) % 4]; e = c[(k + 1) % 4] if i % 2 else c[k]; pole (V (x, y + m[0], m[1]), V (xs[i + 1], y + e[0], e[1]), r, 'tan'); st.beam ('trim', V (x, y + a[0], a[1]), V (xs[i + 1], y + a[0], a[1]), 0.10, tex='lgrey')
	for _ in range (6): q = rng.uniform (-1, 1, (2, 2)); cable (V (x0, y + q[0, 0] * h, q[0, 1] * w), V (x1, y + q[1, 0] * h, q[1, 1] * w), 0.1, 0.02, 7, pick (['white', 'tan', 'white']), 0.08)

def pallet (c, up, name, seed):
	"""an outside stowage pallet standing on the truss: spare parts on both sides"""
	g = np.random.default_rng (seed); c = V (*c); f = Frame (c, up, Z); H, W = 3.6, 4.2; g0 = f.at ((0, 0, 0))   # x across the pallet (the station's x), y fore and aft, z away from the truss
	st.begin (name); lattice (f.p (0, 0, -0.35), f.p (0, 0, 0.5), 0.8, 1, Z, 0.06, 'lgrey', 6)
	for y in np.linspace (-W / 2, W / 2, 6): st.beam ('trim', f.p (0, y, 0.5), f.p (0, y, 0.5 + H), 0.10, 0.12, f.y, 'lgrey')
	for z in np.linspace (0.55, 0.45 + H, 5): st.beam ('trim', f.p (0, -W / 2, z), f.p (0, W / 2, z), 0.10, 0.12, f.z, 'alu')
	st.quad ('trim', f.p (0.045, 0, 0.5 + H / 2), f.x, f.z, W, H, 'grid'); st.quad ('trim', f.p (-0.045, 0, 0.5 + H / 2), -f.x, f.z, W, H, 'grid')
	for s in (-1, 1):
		cells = [(-1.35, 1.35), (0.0, 1.35), (1.35, 1.35), (-1.35, 3.2), (0.1, 3.2), (1.35, 3.2)]
		for y, z in cells:
			if g.random () < 0.16: continue
			q = Frame (f.p (s * 0.07, y, z), f.x * s, f.z); w, h, d = g.uniform (0.8, 1.25), g.uniform (0.9, 1.6), g.uniform (0.45, 1.05); k = g.random ()
			if k < 0.45: st.box ('cloth', q.at ((0, 0, 0.08 + d / 2)), (w, h, d), bevel=0.09, scale=3.472); st.rail (q.p (w * 0.3, 0, d + 0.08), q.z, q.y, h * 0.6); st.quad ('trim', q.p (-w * 0.12, h * 0.1, d + 0.085), q.z, q.y, 0.4, 0.4, pick (['target', 'oru0', 'oru7', 'hatch']))
			elif k < 0.6: st.lathe ('trim', q, [(0, 0.5), (0.1, 0.5), (0.1, 0.42), (d + 0.25, 0.42), (d + 0.4, 0.25), (d + 0.4, 0)], 20, tex='white', reps=3)
			else: st.crate (q, (w, h, d), pick (['white', 'lgrey', 'tan', 'white']), pick (ORU), 0.03, rails=1)
	grapple (Frame (f.p (0, 0.6, 0.5 + H), f.z, f.y)); camera (Frame (f.p (0, -1.9, 0.5 + H), f.z, f.y)); st.hull_box ((-1.2, -W / 2, 0.0), (1.2, W / 2, H + 0.6), f)

def iea (x0, x1, seed):
	"""the electronics block of a solar module: batteries aft and forward, their radiator fins, cloth"""
	g = np.random.default_rng (seed); a, b = min (x0, x1), max (x0, x1); m = (a + b) / 2; L = b - a; hy, hz = 1.55, 1.75
	st.box ('cloth', Frame ((m, YT, 0), Y, Z), (L, 2 * hz - 0.3, 2 * hy - 0.3), bevel=0.05, scale=3.472)
	for s in (-1, 1):
		for sy in (-1, 1): st.beam ('trim', V (a, YT + sy * hy, s * hz), V (b, YT + sy * hy, s * hz), 0.14, tex='lgrey')
		for x in np.linspace (a, b, 5): st.beam ('trim', V (x, YT - hy, s * hz), V (x, YT + hy, s * hz), 0.12, tex='lgrey')
		for x in np.linspace (a, b, 5): st.beam ('trim', V (x, YT + s * hy, -hz), V (x, YT + s * hy, hz), 0.12, tex='lgrey')
		for i in range (4):   # fore and aft: boxes with their handles
			for k in range (2): st.crate (Frame ((a + (i + 0.5) * L / 4, YT - 0.72 + 1.44 * k, s * (hz - 0.18)), Z * s, Y), (L / 4 - 0.18, 1.3, g.uniform (0.2, 0.42)), pick (['white', 'lgrey', 'white']), pick (ORU), 0.03, rails=int (g.random () < 0.6))
		for i in range (4):
			for k in range (2):
				if g.random () < 0.8: st.crate (Frame ((a + (i + 0.5) * L / 4, YT + s * (hy - 0.18), -0.85 + 1.7 * k), Y * s, Z), (L / 4 - 0.2, 1.5, g.uniform (0.2, 0.4)), 'white', pick (ORU + ['fins', 'louvre', 'louvre']), 0.03)
	st.hull_box ((a, YT - 1.9, -2.1), (b, YT + 1.9, 2.1))

def wing (x, s, name):
	"""a solar wing from the truss at x, out along z (s: forward or aft): gimbal, mast, two blankets"""
	st.begin (name); y = -1.5 + 0.6; f = Frame ((x, y, 0), Z * s, Y); z0, z1 = 4.15, 38.0
	st.lathe ('trim', f, [(1.7, 0.62), (2.3, 0.62), (2.35, 0.5), (4.35, 0.5), (4.35, 0.55), (4.6, 0.55), (4.6, 0.0)], 28, tex='white', reps=4); st.lathe ('trim', f, [(2.3, 0.70), (2.5, 0.70), (2.5, 0.52)], 28, tex='alu', reps=4)
	for z in (3.0, 3.7): st.lathe ('trim', f, [(z - 0.05, 0.5), (z - 0.05, 0.54), (z + 0.05, 0.54), (z + 0.05, 0.5)], 28, tex='lgrey')
	for e in (-1, 1): st.crate (Frame (f.p (0, e * 0.48, 2.9), f.y * e, f.z), (0.5, 0.8, 0.3), 'white', pick (ORU), 0.02)
	w, gap, L = 4.6, 1.05, z1 - z0; n = 84
	for e in (-1, 1):
		c = e * (gap + w / 2); st.box ('trim', f.at ((c, 0, z0 - 0.02)), (w + 0.12, 0.34, 0.30), 'white', bevel=0.03); st.box ('trim', f.at ((c, 0, z1 + 0.08)), (w + 0.12, 0.24, 0.16), 'tan', bevel=0.02)
		for i in range (6): st.box ('trim', f.at ((c - w / 2 + 0.4 + i * (w - 0.8) / 5, 0.19, z0 - 0.02)), (0.25, 0.08, 0.24), pick (['lgrey', 'dark', 'gold']))
		zz = np.linspace (z0 + 0.15, z1, n + 1); yy = 0.035 * (np.arange (n + 1) % 2) - 0.0175 + 0.012 * np.sin (zz * 0.7 + e + x)   # (the folds never pull out flat)
		for face, mat in ((1, 'sawf'), (-1, 'sawb')):
			P, N, T, tri = [], [], [], []
			for i in range (n):
				A, B = f.p (c - w / 2, yy[i], zz[i]), f.p (c + w / 2, yy[i], zz[i]); C, D = f.p (c + w / 2, yy[i + 1], zz[i + 1]), f.p (c - w / 2, yy[i + 1], zz[i + 1]); nn = unit (np.cross (B - A, C - A)); nn = nn if nn[1] > 0 else -nn
				k = len (P); q = [a + Y * 0.006 * face for a in (A, B, C, D)]; P += q; N += [unit (nn + Y * 1.0) * face] * 4; v0, v1 = (i % 4) / 4, (i % 4 + 1) / 4; T += [(0, v0), (1, v0), (1, v1), (0, v1)]; o = np.cross (B - A, C - A)[1] * face > 0; tri += [(k, k + 1, k + 2), (k, k + 2, k + 3)] if o else [(k, k + 2, k + 1), (k, k + 3, k + 2)]
			st.add (mat, np.array (P), np.array (N), np.array (T), tri)
		for xx in (c - w * 0.27, c + w * 0.27): pole (f.p (xx, -0.03, z0), f.p (xx, -0.03, z1), 0.008, 'steel', 3)
	h, b = 0.36, 28   # the mast: square, latticed
	q = [(-h, -h), (h, -h), (h, h), (-h, h)]
	for a in q: st.tube ('trim', [f.p (*a, 4.6), f.p (*a, z1)], 0.022, 3, 'steel')
	for i in range (b + 1):
		z = 4.6 + (z1 - 4.6) * i / b
		for k in range (4):
			st.tube ('trim', [f.p (*q[k], z), f.p (*q[(k + 1) % 4], z)], 0.016, 3, 'steel')
			if i < b: m, o = (k, (k + 1) % 4) if i % 2 else ((k + 1) % 4, k); st.tube ('trim', [f.p (*q[m], z), f.p (*q[o], z + (z1 - 4.6) / b)], 0.007, 3, 'steel')
	st.lathe ('trim', f, [(z1, 0), (z1, 0.55), (z1 + 0.22, 0.55), (z1 + 0.22, 0)], 24, tex='alu', reps=3)
	for e in (-1, 1): st.beam ('trim', f.p (e * 0.4, 0, z0), f.p (e * 1.15, 0, z0), 0.14, tex='lgrey'); st.beam ('trim', f.p (e * 0.4, 0, z1 + 0.1), f.p (e * 1.15, 0, z1 + 0.1), 0.12, tex='lgrey')
	st.hull_box ((-5.8, -0.05, 3.9), (5.8, 0.05, z1 + 0.2), f); st.hull_cyl (f, [(1.7, 0.6), (4.6, 0.6)])

def radiator (root, along, across, panels, length, width, fold, name, tilt_arms=True):
	"""a folding radiator deployed from root: a chain of panels, slightly zigzag, with its scissor arms"""
	st.begin (name); d, w = unit (along), unit (across); n = unit (np.cross (w, d)); root = V (*root); P = [root + d * (i * length) + n * ((i % 2) * 2 - 1) * fold for i in range (panels + 1)]
	for i in range (panels):
		a, b = P[i], P[i + 1]; dd = unit (b - a); m = (a + b) / 2; nn = unit (np.cross (w, dd)); L = np.linalg.norm (b - a) - 0.07
		for s in (-1, 1): st.quad ('rad', m + nn * s * 0.018, nn * s, dd, width, L, uvs=(0, 0, 1, 1))
		for e in (-1, 1): st.beam ('trim', m + w * e * width / 2 - dd * L / 2, m + w * e * width / 2 + dd * L / 2, 0.045, 0.045, nn, 'lgrey')
		for e in (-0.38, 0, 0.38): st.box ('trim', Frame (b + w * e * width, w, dd), (0.07, 0.14, 0.16), 'dark')
	for e in (-1, 1):   # arms
		q = [P[i] + w * e * (width / 2 + 0.07) for i in range (panels + 1)]; r = [root + d * (i * length) - n * ((i % 2) * 2 - 1) * fold + w * e * (width / 2 + 0.11) for i in range (panels + 1)]
		for a, b in zip (r, r[1:]): st.beam ('trim', a, b, 0.035, 0.06, n, 'alu')
	a, b = P[0], P[-1]; h = [p + w * e * width / 2 + n * s * (fold + 0.05) for p in (root, root + d * panels * length) for e in (-1, 1) for s in (-1, 1)]; st.hull (np.array (h))

def truss ():
	C, B, PL = 'cloth', 'bay', 'plate'
	st.begin ('s0'); frame_truss (-6.7, 6.7, 6, [C, B, C, [PL, C], C, [PL, C, PL], C, [C, PL]], 31); st.hull_box ((-6.7, YT - 1.9, -1.1), (6.7, YT + 1.9, 1.1)); st.hull_box ((-6.7, YT - 0.7, -2.25), (6.7, YT + 0.7, 2.25))
	for x in (-2.3, 2.3): st.crate (Frame ((x, YT + 1.9, 0.0), Y, Z), (1.7, 1.6, 0.5), 'white', 'louvre', 0.04)
	for x in (-4.6, 4.6): p = V (x, YT + 1.9, 0.5); st.tube ('trim', [p, p + V (0, 1.6, 0)], 0.04, 6, 'white'); st.lathe ('trim', Frame (p + V (0, 1.6, 0), Y, Z), [(0, 0), (0, 0.2), (0.05, 0.22), (0.12, 0)], 16, tex='white')
	quad_flag = lambda x, k: (st.quad ('trim', (HP (0, x) + HP (1, x)) / 2 + unit (V (0, 1.15, 1.28)) * 0.13, V (0, 1.15, 1.28), Y, 1.5, 0.75, k))
	quad_flag (-3.35, 'us')
	for s, nm in ((1, 's1'), (-1, 'p1')):
		st.begin (nm); frame_truss (s * 6.9, s * 20.4, 6, [C, B, C, C, [PL, C], [B, PL], [PL, C], C], 33 + s); st.hull_box ((min (s * 6.9, s * 20.4), YT - 1.9, -1.1), (max (s * 6.9, s * 20.4), YT + 1.9, 1.1)); st.hull_box ((min (s * 6.9, s * 20.4), YT - 0.7, -2.25), (max (s * 6.9, s * 20.4), YT + 0.7, 2.25))
		for k in (1, 2): st.beam ('trim', HP (k, s * 0.2) + V (0, 0, 0.13), HP (k, s * 27.0) + V (0, 0, 0.13), 0.10, 0.12, Y, 'rail')   # the transporter's rails
		quad_flag (s * 14.0, 'us')
		b = V (s * 13.7, YT + 0.3, -2.9); st.box ('trim', Frame (b, X, Y), (0.5, 0.6, 11.4), 'lgrey', bevel=0.03); lattice (b + V (-5.6, 0.75, -0.5), b + V (5.6, 0.75, -0.5), 0.9, 9, Y, 0.04, 'tan', 5)
		for x in (-3.9, 0.0, 3.9): st.crate (Frame (b + V (x, 0.0, -0.2), -Z, Y), (1.4, 0.7, 0.5), 'white', pick (ORU), 0.03); st.beam ('trim', b + V (x, 0, 0.2), V (b[0] + x, YT + 0.2, -2.2), 0.3, tex='white')
		for i in range (3): radiator (b + V ((i - 1) * 3.75, 0.05, -0.75), V (0, 0.20, -1), X, 8, 2.72, 3.25, 0.16, 'radiators_%s' % nm)
		for x, k, o in ((9, 0, 0.0), (18.4, 0, 0.1)): camera (Frame (HP (7, s * x), Y, -Z))
		st.begin (nm); p = V (s * 11.0, YT + 1.9, 0.2); st.tube ('trim', [p, p + V (0, 2.4, 0)], 0.05, 6, 'white'); st.lathe ('trim', Frame (p + V (0, 2.4, 0), Y, Z), [(0, 0.05), (0.1, 0.12), (0.7, 0.12), (0.75, 0)], 12, tex='white'); st.box ('trim', Frame (p + V (0, 1.6, 0), Y, Z), (0.7, 0.12, 0.12), 'gold')
		nm = 's3' if s > 0 else 'p3'; st.begin (nm); open_truss (s * 20.6, s * 26.6, 4, 1.75, 1.6)
		for x in (21.2, 23.6): st.crate (Frame ((s * x, YT, -1.2), Z, Y), (1.4, 1.8, 1.4), 'white', pick (ORU), 0.04); st.box ('cloth', Frame ((s * (x + 0.9), YT + 0.3, 0.9), Y, Z), (0.9, 1.0, 1.3), bevel=0.08, scale=3.472)
		f = Frame ((s * 26.4, YT, 0), X * s, Y); st.lathe ('trim', f, [(-0.1, 0), (-0.1, 1.62), (0.25, 1.62), (0.25, 1.5), (0.45, 1.5), (0.45, 1.62), (0.75, 1.62), (0.75, 0)], 48, tex='alu', reps=16)
		st.lathe ('trim', f, [(0.29, 1.5), (0.41, 1.5)], 48, tex='gold', reps=8)
		for k in range (12): st.box ('trim', f.cyl (1.62, k * PI / 6, 0.6), (0.3, 0.26, 0.2), pick (['white', 'gold', 'lgrey']), bevel=0.02)
		st.hull_box ((min (s * 20.6, s * 27.2), YT - 1.75, -1.85), (max (s * 20.6, s * 27.2), YT + 1.75, 1.85))
		nm = 's4' if s > 0 else 'p4'; st.begin (nm); iea (s * 27.4, s * 32.8, 41 + s); gimbal (s * 34.0); open_truss (s * 32.8, s * 35.2, 1, 1.0, 1.35)
		nm = 's6' if s > 0 else 'p6'; st.begin (nm); open_truss (s * 35.2, s * 42.9, 5, 1.35, 1.35)
		blanket (V (s * 38.6 - 1.4, YT + 1.42, -1.3), V (s * 38.6 + 1.4, YT + 1.42, -1.3), V (s * 38.6 + 1.4, YT + 1.42, 1.3), V (s * 38.6 - 1.4, YT + 1.42, 1.3), 5, 5, 0.05); st.crate (Frame ((s * 41.2, YT, 0), Y, Z), (1.7, 1.8, 1.3), 'white', pick (ORU), 0.05)
		st.hull_box ((min (s * 35.0, s * 43.0), YT - 1.45, -1.45), (max (s * 35.0, s * 43.0), YT + 1.45, 1.45)); iea (s * 43.0, s * 48.8, 47 + s); gimbal (s * 50.0); open_truss (s * 48.8, s * 51.2, 1, 1.0, 1.35)
		for x, q in ((30.1, 's4' if s > 0 else 'p4'), (45.9, 's6' if s > 0 else 'p6')):
			st.begin (q); st.box ('trim', Frame ((s * x, YT - 2.0, 0), Y, Z), (3.5, 0.9, 0.5), 'white', bevel=0.04); radiator ((s * x, YT - 2.35, 0), -Y, X, 7, 1.88, 3.25, 0.13, 'radiator_' + q)
		for i, xw in enumerate ((34.0, 50.0)):
			for e, d in ((1, 'forward'), (-1, 'aft')): wing (s * xw, e, '%s_solar_array_%d_%s' % ('right' if s > 0 else 'left', i + 1, d))
	# spare parts, the particle detector
	pallet ((23.4, YT - 1.75, 0), -Y, 'stowage_s_low', 61); pallet ((25.2, YT + 1.75, 0), Y, 'stowage_s_top', 62); pallet ((-23.4, YT + 1.75, 0), Y, 'stowage_p_top', 63); pallet ((-24.6, YT - 1.75, 0), -Y, 'stowage_p_low', 64)
	st.begin ('ams'); f = Frame ((21.4, YT + 1.75, -0.2), Y, Z); st.lathe ('cloth', f, [(0.5, 0.9), (0.9, 1.3), (2.9, 1.35), (3.3, 0.9), (3.45, 0)], 24, 3, 3.472); lattice (f.p (0, 0, -0.2), f.p (0, 0, 0.6), 1.6, 1, Z, 0.06, 'lgrey', 6)
	for k in range (4): a = k * PI / 2 + 0.4; st.box ('rad', f.at ((0, 0, 1.9)).cyl (1.5, a, 0), (1.9, 2.4, 0.08), scale=3.2); [st.beam ('trim', f.p (1.3 * math.cos (a + e), 1.3 * math.sin (a + e), 0.6), f.p (1.6 * math.cos (a + e), 1.6 * math.sin (a + e), 3.2), 0.08, tex='white') for e in (0.62,)]
	st.lathe ('trim', f, [(3.3, 1.0), (3.75, 0.95), (3.8, 0)], 24, tex='cover', disc=True); st.hull_cyl (f, [(0, 1.6), (3.8, 1.4)])
	# the transporter, the robot hand on it, the arm
	st.begin ('mobile_base'); o = V (6.6, YT, 3.05); st.box ('trim', Frame (o + V (0, -0.05, -0.35), X, Y), (0.45, 1.9, 2.7), 'lgrey', bevel=0.05); st.box ('trim', Frame (o + V (0, -0.05, 0.15), X, Y), (0.6, 1.5, 3.6), 'white', bevel=0.05)
	for dx in (-1.6, 1.6): st.beam ('trim', o + V (dx, 0, 0.1), o + V (dx * 1.35, 1.5, 0.3), 0.28, tex='white'); st.beam ('trim', o + V (dx, 0, 0.1), o + V (dx * 1.3, -1.6, 0.3), 0.28, tex='white'); grapple (Frame (o + V (dx * 1.35, 1.6, 0.3), V (0, 0.4, 1), X)); st.crate (Frame (o + V (dx * 0.6, -0.1, 0.45), Z, Y), (0.9, 1.1, 0.5), 'white', pick (ORU), 0.04, rails=1)
	for k in range (7): st.crate (Frame (o + V (U (-1.9, 1.9), U (-0.9, 0.9), 0.4), Z, Y), (U (0.25, 0.6), U (0.25, 0.6), U (0.2, 0.5)), pick (['white', 'gold', 'lgrey', 'dark']), pick (ORU), 0.02)
	dx = o + V (2.4, 0.2, 0.9); st.box ('trim', Frame (dx, Y, Z), (0.7, 0.6, 2.4), 'white', 'oru1', 0.06)
	for s in (-1, 1): arm ([dx + V (0, 0.95, 0), dx + V (s * 0.9, 1.3, 0.5), dx + V (s * 1.5, 0.3, 0.9), dx + V (s * 1.1, -0.6, 1.3), dx + V (s * 1.0, -1.1, 1.3)], 0.10, None)
	st.box ('trim', Frame (dx + V (0, -1.4, 0.5), Y, Z), (0.5, 1.1, 0.5), 'gold', bevel=0.04); camera (Frame (dx + V (0, 1.2, 0), Y, -Z)); st.hull_box (o - V (2.4, 1.8, 0.85), o + V (4.0, 1.9, 2.4))
	st.begin ('robot_arm'); b = o + V (-2.15, 1.6, 0.45); arm ([b, b + V (-0.05, 0.55, 0.45), b + V (-1.2, 6.9, 0.9), b + V (-3.9, 1.0, 1.6), b + V (-4.0, 0.3, 1.2)], 0.19, 'ca')

def gimbal (x):
	f = Frame ((x, -0.9, 0), Z, Y); st.lathe ('trim', f, [(-1.7, 0.7), (1.7, 0.7)], 28, tex='white', reps=6)
	for s in (-1, 1): st.lathe ('trim', f, [(s * 1.45 - 0.12, 0.7), (s * 1.45 - 0.12, 0.86), (s * 1.45 + 0.12, 0.86), (s * 1.45 + 0.12, 0.7)], 28, tex='alu', reps=6); st.crate (Frame (f.p (0, 0.65, s * 0.7), Y, Z), (0.9, 0.7, 0.45), 'white', pick (ORU), 0.03)

# ---- the Russian segment ----------------------------------------------------------------

def rus_body (f, prof, reps=2, n=56, seed=1, v0=0.0, rails=14, boxes=14, lo=0.0, hi=1e9):
	"""a blanketed body: fine folds, straps, handrails, sensors, antennas"""
	g = np.random.default_rng (seed); st.lathe ('rus', f, prof, n, reps, 6.944, v0=v0); P = np.array (prof)
	r = lambda z: float (np.interp (z, P[:, 0], P[:, 1])); z0, z1 = max (P[0, 0], lo), min (P[-1, 0], hi)
	for z in P[1:-1, 0]: st.lathe ('trim', f, [(z - 0.03, r (z) - 0.01), (z - 0.03, r (z) + 0.03), (z + 0.03, r (z) + 0.03), (z + 0.03, r (z) - 0.01)], n, tex='tan', reps=8)
	for _ in range (rails): z, a = g.uniform (z0 + 0.4, z1 - 0.4), g.uniform (0, 2 * PI); st.rail_cyl (f, r (z), a, z, g.uniform (0.5, 1.1), g.random () < 0.6, pick (['white', 'white', 'tan']))
	for _ in range (boxes):
		z, a = g.uniform (z0 + 0.3, z1 - 0.3), g.uniform (0, 2 * PI); k = g.random (); c = f.cyl (r (z), a, z)
		if k < 0.6: st.crate (c, (g.uniform (0.15, 0.5), g.uniform (0.15, 0.6), g.uniform (0.06, 0.25)), pick (['white', 'tan', 'lgrey', 'dark']), pick (ORU + ['foil']), 0.015)
		elif k < 0.8: L = g.uniform (0.15, 0.35); q = g.uniform (0.08, 0.2); st.lathe ('trim', c, [(0, q), (L, q), (L, q * 0.8), (L - 0.05, 0)], 14, tex=pick (['white', 'dark', 'copper', 'tan']))
		else: st.tube ('trim', [c.o, c.p (0, 0, 0.5), c.p (0.1, 0.2, 0.9)], 0.015, 4, 'white')
	for _ in range (5): a = g.uniform (0, 2 * PI); zz = np.linspace (z0 + 0.1, z1 - 0.1, 12); aa = a + 0.05 * np.cumsum (g.standard_normal (12)); st.tube ('trim', f.p (np.array ([[(r (z) + 0.025) * math.cos (b), (r (z) + 0.025) * math.sin (b), z] for z, b in zip (zz, aa)])), 0.012, 4, pick (['white', 'tan', 'dark']))

def drogue_port (f, r=0.62, length=0.35):
	"""a Russian docking port; its face is f's xy plane"""
	st.lathe ('trim', f, [(-length, r + 0.12), (-0.12, r + 0.12), (-0.12, r + 0.08), (0, r + 0.08), (0, r - 0.02), (-0.08, r - 0.02)], 36, tex='alu', reps=6)
	st.lathe ('trim', f, [(-0.08, r - 0.02), (-0.5, 0.06), (-0.5, 0)], 36, tex='drogue', disc=True)
	for k in range (8): st.box ('trim', f.cyl (r + 0.12, k * PI / 4 + 0.2, -0.2), (0.12, 0.12, 0.1), pick (['dark', 'alu', 'tan']), bevel=0.01)

def white_panels (f, R, spans, z0, z1, lift=0.12):
	"""the white radiator shells on a Russian module's sides"""
	for a, b in spans:
		k = max (1, int (round ((z1 - z0) / 2.2)))
		for i in range (k): st.slab ('rad', f, R, a, b, z0 + (z1 - z0) * i / k + 0.03, z0 + (z1 - z0) * (i + 1) / k - 0.03, lift, side='white', uvs=(0, 0, 1, 1), n=8)

def rus_wing (root, d, up, L, w, cells, name, spine='white', first=1.2):
	"""a Russian solar wing: a spine with framed panels on both sides"""
	st.begin (name); d, n = unit (d), unit (up); s = np.cross (n, d); root = V (*root); st.tube ('trim', [root, root + d * L], 0.06, 8, spine)
	for i in range (cells):
		z = first + (L - first) * (i + 0.5) / cells; h = (L - first) / cells - 0.08; ww = w * (0.72 if i in (0,) else 1.0)
		for e in (-1, 1):
			c = root + d * z + s * e * (ww / 4 + 0.07)
			for sg, u in ((1, 0.0), (-1, 0.5)): st.quad ('rsol', c + n * sg * 0.018, n * sg, d, ww / 2 - 0.08, h, uvs=(u + 0.002, 0.0, u + 0.498, 0.5))
			for q in (-1, 1): st.beam ('trim', c + s * q * (ww / 4 - 0.04) - d * h / 2, c + s * q * (ww / 4 - 0.04) + d * h / 2, 0.035, 0.05, n, 'white'); st.beam ('trim', c + d * q * h / 2 - s * (ww / 4 - 0.04), c + d * q * h / 2 + s * (ww / 4 - 0.04), 0.035, 0.05, n, 'white')
	f = Frame (root, d, n); st.hull_box ((-w / 2, -0.05, 0), (w / 2, 0.05, L), f); st.lathe ('trim', Frame (root, d, n), [(-0.3, 0.2), (0.4, 0.2), (0.45, 0.1)], 14, tex='white')

def russian ():
	fr = Frame ((0.05, YR, 0), -Z, Y)   # z runs aft; angle 0: x = y x z -> port (-x); 90 deg zenith
	st.begin ('zarya'); rus_body (fr, [(9.0, 1.02), (9.25, 1.02), (9.6, 1.16), (10.9, 1.16), (11.7, 1.45), (12.3, 1.62), (18.7, 1.62), (19.1, 2.0), (20.6, 2.0), (21.3, 1.3), (22.0, 1.08)], seed=71, rails=22, boxes=30)
	white_panels (fr, 1.62, [(-0.45, 0.55), (PI - 0.55, PI + 0.45), (1.0, 1.35), (PI - 1.35, PI - 1.0), (-2.2, -1.75), (-1.35, -0.95)], 12.5, 18.4, 0.16); st.hull_cyl (fr, [(9.0, 1.1), (12.3, 1.8), (19, 2.05), (20.6, 2.05), (22.0, 1.1)])
	for s in (-1, 1):   # the first arrays, folded away long ago
		for i in range (5): folded (V (0.05 + s * (2.5 + 0.62 * i), YR + 0.35, -15.2), s, i)
		st.tube ('trim', [V (0.05 + s * 1.6, YR + 0.35, -15.2), V (0.05 + s * 5.4, YR + 0.35, -15.2)], 0.05, 6, 'white')
	pole (fr.p (0.9, 1.3, 10.2), fr.p (2.6, 2.7, 11.4), 0.035, 'white'); st.crate (fr.at ((0, 1.1, 10.2), Y, Z), (0.9, 0.9, 0.6), 'orange', 'foil', 0.03)
	for s in (-1, 1): st.crate (fr.cyl (1.6, 0.8 if s > 0 else PI - 0.8, 20.0), (0.5, 0.9, 0.5), 'tan', 'foil', 0.03)
	st.begin ('zvezda'); rus_body (fr, [(22.0, 1.08), (22.35, 1.12), (22.9, 1.28), (24.3, 1.28), (24.9, 1.12), (25.2, 1.46), (28.9, 1.46), (30.2, 2.08), (34.9, 2.08), (35.15, 1.95)], seed=73, rails=26, boxes=36, v0=0.4)
	for z in np.arange (25.4, 28.8, 0.24): st.lathe ('trim', fr, [(z, 1.45), (z + 0.02, 1.50), (z + 0.12, 1.50), (z + 0.14, 1.45)], 48, tex='white', reps=6)
	white_panels (fr, 2.08, [(-0.5, 0.5), (PI - 0.5, PI + 0.5), (1.1, 2.04)], 30.6, 34.5, 0.07); st.hull_cyl (fr, [(22.0, 1.1), (22.9, 1.35), (29, 1.55), (30.2, 2.15), (35.0, 2.15)])
	st.lathe ('trim', fr, [(35.15, 1.95), (35.15, 0.95)], 56, tex='plate', disc=True); st.lathe ('trim', fr, [(35.1, 1.0), (35.6, 0.95), (35.95, 0.80)], 36, tex='tan', reps=4); x, y, z = PORTS[2]; drogue_port (Frame ((x, y, z), -Z, Y)); st.hull_cyl (fr, [(35.0, 1.1), (36.25, 0.75)])
	for s in (-1, 1): bell (fr.at ((s * 1.45, 0.25, 35.15)), 0.26, 0.6)   # main engines, attitude jets, aerials
	for k in range (4):
		a = PI / 4 + k * PI / 2; c = fr.cyl (2.08, a, 34.6); st.crate (c, (0.7, 0.6, 0.35), 'tan', 'oru5', 0.03)
		for e in (-0.2, 0, 0.2): bell (Frame (c.p (e, 0, 0.35), c.z, c.y), 0.06, 0.12)
	for a, z in ((0.35, 34.9), (PI - 0.35, 34.9)): c = fr.cyl (2.1, a, z); st.tube ('trim', [c.o, c.p (0, 0, 1.2)], 0.05, 6, 'white'); dish (Frame (c.p (0, 0, 1.25), c.z * 0.5 + fr.z, Y), 0.45, 0.14)
	for z in (26.2, 27.2, 28.1): c = fr.cyl (1.5, -PI / 2, z); st.lathe ('trim', c, [(0, 0.24), (0.08, 0.24), (0.08, 0.17), (0.02, 0.17)], 20, tex='lgrey'); st.disc ('trim', c, 0.17, 20, 'glass', 0.02)
	sign (fr, 2.17, 0.0, 32.55, 1.3, 0.65, 'ru', 0.0); sign (fr, 2.17, PI, 32.55, 1.3, 0.65, 'ru', 0.0)
	for s in (-1, 1): p = fr.p (s * 1.1, 1.0, 24.9); lattice (p, p + fr.d (V (s * 1.2, 1.4, -3.0)), 0.22, 9, Y, 0.018, 'white', 4)   # cargo booms
	st.crate (fr.cyl (2.1, 1.9, 31.2), (1.3, 1.6, 0.35), 'white', 'oru4', 0.05); lattice (fr.p (1.9, 0.9, 31.6), fr.p (3.2, 1.7, 31.6), 0.35, 3, Y, 0.02, 'white', 4); st.box ('trim', Frame (fr.p (3.5, 1.9, 31.6), Y, Z), (1.0, 1.7, 0.45), 'white', bevel=0.05)
	for s in (-1, 1): rus_wing ((0.05 + s * 1.5, YR, -27.9), X * s, Y, 12.9, 3.2, 8, 'zvezda_array_%s' % ('right' if s > 0 else 'left'), first=1.0)
	# Poisk on Zvezda's zenith port
	st.begin ('poisk'); fp = Frame ((0.05, YR + 1.2, -23.6), Y, Z); rus_body (fp, [(0.0, 0.85), (0.25, 0.85), (0.75, 1.25), (3.3, 1.25), (3.8, 0.8), (4.0, 0.72)], 1, 40, 75, 0.2, 10, 9); drogue_port (fp.at ((0, 0, 4.25)))
	c = fp.cyl (1.25, 0.0, 2.0); st.lathe ('trim', c, [(0, 0.55), (0.1, 0.55), (0.1, 0.48)], 24, tex='alu'); st.disc ('trim', c, 0.48, 24, 'cover', 0.09); hoop (c.at ((0, 0, 0.12)), 0.6, 0.018, 'white'); st.hull_cyl (fp, [(0, 0.9), (0.75, 1.3), (3.3, 1.3), (4.2, 0.75)])
	# Nauka below, its port the fifth
	st.begin ('nauka'); x, y, z = PORTS[4]; fn = Frame ((x, 0, z), -Y, Z); rus_body (fn, [(5.5, 0.95), (5.8, 1.0), (6.5, 2.0), (12.2, 2.0), (13.0, 1.46), (15.9, 1.46), (16.3, 1.12), (17.4, 1.12), (17.95, 0.78)], seed=77, rails=22, boxes=30, v0=0.7)
	white_panels (fn, 2.0, [(-0.4, 0.4), (PI - 0.4, PI + 0.4), (1.2, 1.95), (-1.95, -1.2)], 6.9, 11.9, 0.08); drogue_port (Frame ((x, y, z), -Y, Z)); st.hull_cyl (fn, [(5.5, 1.0), (6.5, 2.1), (12.2, 2.1), (15.9, 1.55), (17.4, 1.1), (18.25, 0.75)])
	for s in (-1, 1): rus_wing ((x + s * 1.45, -14.4, z), X * s, Z, 11.0, 3.4, 6, 'nauka_array_%s' % ('right' if s > 0 else 'left'), first=1.3)
	arm ([fn.cyl (2.05, 0.75, 7.6).o, fn.cyl (2.5, 0.75, 8.0).o, fn.cyl (2.6, 0.78, 12.4).o, fn.cyl (2.35, 0.9, 8.6).o], 0.1, None)
	for a, z0 in ((0.9, 14.6), (2.3, 14.0), (-1.2, 15.0)): dish (fn.cyl (1.5, a, z0).at ((0, 0, 0.3)), 0.28, 0.08); st.tube ('trim', [fn.cyl (1.45, a, z0).o, fn.cyl (1.85, a, z0).o], 0.03, 6, 'white')

def folded (c, s, i):
	"""one leaf of a folded array"""
	e = 1 if i % 2 else -1; n = unit (V (0.75 * s * 1.0, 0, e * 0.66)); d = np.cross (Y, n)
	for sg, u in ((1, 0.0), (-1, 0.5)): st.quad ('rsol', c + n * sg * 0.015, n * sg, Y, 1.55, 3.0, uvs=(u + 0.002, 0, u + 0.498, 0.75))
	for q in (-1, 1): st.beam ('trim', c + d * q * 0.78 - Y * 1.5, c + d * q * 0.78 + Y * 1.5, 0.04, 0.05, n, 'white'); st.beam ('trim', c + Y * q * 1.5 - d * 0.78, c + Y * q * 1.5 + d * 0.78, 0.04, 0.05, n, 'white')

def bell (f, r, L):
	k = np.linspace (0, 1, 6); p = [(L * t, r * (0.35 + 0.65 * t ** 0.6)) for t in k]; st.lathe ('trim', f, p, 18, tex='copper'); st.lathe ('trim', f, [(z, q - 0.01) for z, q in p[::-1]] + [(0, 0)], 18, tex='dark')

# ---- output -----------------------------------------------------------------------------

PART_MASS = dict (s0=20e3, s1=15e3, p1=15e3, s3=9e3, p3=9e3, s4=9e3, p4=9e3, s6=12e3, p6=12e3, unity=16e3, destiny=32e3, harmony=20e3, columbus=20e3, kibo=32e3, kibo_storage=9e3, kibo_platform=9e3, quest=10e3,
	leonardo=16e3, tranquility=24e3, z1=9e3, zarya=25e3, zvezda=24e3, poisk=4e3, nauka=28e3, ams=7e3, mobile_base=4e3, robot_arm=1.8e3, stowage_s_low=6e3, stowage_s_top=6e3, stowage_p_top=6e3, stowage_p_low=6e3, radiators_s1=3e3, radiators_p1=3e3)
LEAF = ('radiator', 'zvezda_array', 'nauka_array', 'stowage', 'ams', 'robot_arm', 'mobile_base', 'kibo_platform', 'kibo_storage', 'poisk')

def main ():
	ap = argparse.ArgumentParser (); ap.add_argument ('--out', default=ROOT); ap.add_argument ('--npz'); a = ap.parse_args ()
	truss (); modules (); russian ()
	import orbiter_msh as om
	names = list (MATS); G = st.groups (); lines = ['MSHX1', 'STATICMESH']; body = []; parts = {}; tot = {}; fm = lambda v, d: ('%.*f' % (d, v)).rstrip ('0').rstrip ('.').replace ('-0', '-0') or '0'
	def geom (v, t): return ['GEOM %d %d' % (len (v), len (t))] + [' '.join ([fm (x, 4) for x in r[:3]] + [fm (x, 3) for x in r[3:6]] + [fm (x, 5) for x in r[6:8]]) for r in v] + ['%d %d %d' % tuple (r) for r in t]
	seen = {}
	for i, (part, mat, v, t) in enumerate (G):
		m = names.index (mat) + 1; k = '%s_%s' % (part, mat); seen[k] = seen.get (k, 0) + 1; body += ['LABEL ' + k + ('_%d' % seen[k] if seen[k] > 1 else ''), 'MATERIAL %d' % m, 'TEXTURE %d' % m] + geom (v, t); parts.setdefault (part, []).append (i); tot[part] = tot.get (part, 0) + len (t)
	from scipy.spatial import ConvexHull
	for i, (part, P) in enumerate (st.proxies):   # (they belong to their parts: the break-up model counts their surface)
		parts[part].append (len (G) + i); h = ConvexHull (P); u = h.vertices; ix = {q: j for j, q in enumerate (u)}; c = P[u].mean (0); t = []
		for q in h.simplices: n = np.cross (P[q[1]] - P[q[0]], P[q[2]] - P[q[0]]); t.append ([ix[k] for k in (q if n @ (P[q[0]] - c) > 0 else q[::-1])])
		v = np.hstack ([P[u], [unit (p - c) for p in P[u]], np.zeros ((len (u), 2))]); body += ['LABEL hull_%d' % i, 'MATERIAL 0', 'TEXTURE 0', 'FLAG 202'] + geom (v, t)
	lines += ['GROUPS %d' % (len (G) + len (st.proxies))] + body + ['MATERIALS %d' % len (names)] + names
	for n in names: c = MATS[n][1]; lines += ['MATERIAL ' + n, '%g %g %g 1' % (c, c, c), '%g %g %g 1' % (c, c, c), '0.2 0.2 0.2 1 20', '0 0 0 1']
	lines += ['TEXTURES %d' % len (names)] + ['ISS\\%s.dds' % MATS[n][0] for n in names]; p = lambda *q: os.path.join (a.out, *q)
	for d in (('Src', 'Vessel', 'ISS', 'Meshes'), ('Config', 'GC'), ('Config', 'Damage')): os.makedirs (p (*d), exist_ok=True)
	open (p ('Src', 'Vessel', 'ISS', 'Meshes', 'ProjectAlpha_ISS.msh'), 'w', newline='\n').write ('\n'.join (lines) + '\n')
	o = ['; Surface parameters of the International Space Station (written by Utils/VesselKit/ISS/build.py).', '; SMOOTHNESS: where a texture has no _rghn map; METALNESS: where it has no _metal map.', 'MESH ISS\\ProjectAlpha_ISS']
	for i, n in enumerate (names): o += ['MATERIAL %d' % i, 'SMOOTHNESS %g' % MATS[n][2], 'METALNESS %g' % MATS[n][3]]
	open (p ('Config', 'GC', 'ProjectAlpha_ISS.cfg'), 'w').write ('\n'.join (o) + '\n'); damage (p ('Config', 'Damage', 'ProjectAlpha_ISS.cfg'), parts)
	T = sum (len (t) for _, _, _, t in G); print ('%d groups + %d hulls, %d triangles, %d vertices' % (len (G), len (st.proxies), T, sum (len (v) for _, _, v, _ in G)))
	print (', '.join ('%s %d' % x for x in sorted (tot.items (), key=lambda x: -x[1])))
	bm = {}
	for _, m, _, t in G: bm[m] = bm.get (m, 0) + len (t)
	print (bm); v = np.vstack ([g[2][:, :3] for g in G]); print (v.min (0).round (2), v.max (0).round (2))
	if a.npz: np.savez (a.npz, n=len (G), tex=np.array ([MATS[g[1]][0] for g in G]), mat=np.array ([MATS[g[1]][2:] for g in G]), **{'v%d' % i: g[2] for i, g in enumerate (G)}, **{'t%d' % i: g[3] for i, g in enumerate (G)})

def damage (path, parts):
	head = open (os.path.join (ROOT, 'Config', 'Damage', 'ProjectAlpha_ISS.cfg')).read ().split ('; the modules and segments')[0].rstrip ()
	o = [head, '', '; the modules and segments, by mesh groups (0: the mesh, then the group; written', '; by Utils/VesselKit/ISS/build.py with the mesh)']
	for n, g in parts.items ():
		if 'solar_array' in n: continue
		m = PART_MASS.get (n, 900 if 'array' in n else 1000); r = []
		o.append ('PART %s GROUPS %s MASS %g%s' % (n, ' '.join ('0:%d' % i for i in g), m, ' LEAF' if n.startswith (LEAF) else ''))
	open (path, 'w').write ('\n'.join (o) + '\n')

if __name__ == '__main__': main ()
