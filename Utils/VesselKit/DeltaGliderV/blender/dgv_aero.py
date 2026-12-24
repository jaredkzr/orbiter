# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DG-V's aerodynamics, measured from its hull (the game's mesh, every animation at 0): plain numpy,
used by dgv_hull_h.py to write the AERO section of DgvHull.h.

- planform: the skin's shadow from above (area, span, mean aerodynamic chord, centroid);
- subsonic: a vortex lattice on the planform (flat, horseshoe vortices, cosine spacing to the tips; Mach
  by the Goethert rule): the lift slope and the aerodynamic centre at Mach 0 to 0.9, and what the elevons
  do (both down: lift and its centre; one down: the rolling moment);
- hypersonic: Newtonian impact on the skin (Cp = 1.84 sin^2 of the angle between the flow and the face,
  on the faces the flow reaches first: a depth buffer along the flow), over angle of attack and sideslip:
  normal, axial and side forces and where they act;
- the fins (lift slope with the wing as an end plate) and the body's side area and its Munk moment.

Orbiter frame: x right, y up, z forward; origin at the centre of mass. Coefficients are per the planform
area S; moments per S times the mean chord C (pitch) or the span B (roll, yaw)."""

import math
import numpy as np

CPMAX = 1.84             # stagnation pressure coefficient behind a strong normal shock (gamma 1.4)
PIX = 0.06               # [m] the depth buffer's pixel
SAMPLE = 0.03            # [m] the spacing of the points spread over the skin for it
PLAN = 0.05              # [m] the planform raster
HINGE = -6.0             # the elevons' hinge line (dgv_build.HINGE)
ELEVON = (4.82, 7.50)    # their span (dgv_build.SURF['elevon'])
ELEVON_MAX = 30.0        # [deg] their travel
ALPHAS = list (range (-180, 181, 10))
BETAS = list (range (0, 91, 10))
MACHS = [0.0, 0.3, 0.6, 0.8, 0.9]

# ---------------------------------------------------------------- the planform

def raster (T, a, b, cell):
	"""which cells of a grid in axes (a, b) the triangles cover (cell centres): cov, lo"""
	P = T[:, :, [a, b]]
	lo = P.min (axis=(0, 1)); hi = P.max (axis=(0, 1))
	n = np.ceil ((hi - lo) / cell).astype (int) + 1
	cov = np.zeros (n, bool)
	for tri in P:
		mn = np.floor ((tri.min (0) - lo) / cell).astype (int); mx = np.ceil ((tri.max (0) - lo) / cell).astype (int)
		ii, jj = np.meshgrid (np.arange (mn[0], mx[0] + 1), np.arange (mn[1], mx[1] + 1), indexing='ij')
		c = lo + (np.stack ([ii, jj], -1) + 0.5) * cell
		v0, v1, v2 = tri
		d = (v1[0] - v0[0]) * (v2[1] - v0[1]) - (v2[0] - v0[0]) * (v1[1] - v0[1])
		if abs (d) < 1e-12: continue
		l1 = ((c[..., 0] - v0[0]) * (v2[1] - v0[1]) - (v2[0] - v0[0]) * (c[..., 1] - v0[1])) / d
		l2 = ((v1[0] - v0[0]) * (c[..., 1] - v0[1]) - (c[..., 0] - v0[0]) * (v1[1] - v0[1])) / d
		ok = (l1 >= 0) & (l2 >= 0) & (l1 + l2 <= 1) & (ii < n[0]) & (jj < n[1])
		cov[ii[ok], jj[ok]] = True
	return cov, lo

def planform (T):
	cov, lo = raster (T, 0, 2, PLAN)
	xs = lo[0] + (np.arange (cov.shape[0]) + 0.5) * PLAN; zs = lo[1] + (np.arange (cov.shape[1]) + 0.5) * PLAN
	S = cov.sum () * PLAN * PLAN
	chord = cov.sum (1) * PLAN
	on = cov.any (1)
	span = xs[on].max () - xs[on].min () + PLAN
	mac = (chord ** 2).sum () * PLAN / S
	Z = np.broadcast_to (zs, cov.shape)
	zc = (Z * cov).sum () / cov.sum ()
	def le_te (x):
		r = cov[np.argmin (abs (xs - x))]
		return (zs[r].max () + PLAN / 2, zs[r].min () - PLAN / 2) if r.any () else None
	X = np.broadcast_to (xs[:, None], cov.shape)
	elev = cov & (X > ELEVON[0]) & (X < ELEVON[1]) & (Z < HINGE)
	return {'S': S, 'B': span, 'C': mac, 'zc': zc, 'semi': xs[on].max () + PLAN / 2, 'le_te': le_te, 'elevon': elev.sum () * PLAN * PLAN}

# ---------------------------------------------------------------- vortex lattice

def _seg (P, A, B):
	r1 = P - A; r2 = P - B; r0 = B - A
	c = np.cross (r1, r2); cn = (c ** 2).sum (-1) + 1e-12
	k = (r0 * (r1 / np.linalg.norm (r1, axis=-1, keepdims=True) - r2 / np.linalg.norm (r2, axis=-1, keepdims=True))).sum (-1) / (4 * math.pi * cn)
	return c * k[..., None]

def vlm (pf, ns=30, nc=14):
	"""flat planform at a unit angle: the lift slope, the aerodynamic centre and the elevons, per Mach"""
	semi = pf['semi']
	yb = semi * (1 - np.cos (np.linspace (0, math.pi / 2, ns + 1)))
	pan = []
	for k in range (ns):
		xa, xb = yb[k], yb[k + 1]
		ea, eb = pf['le_te'] (min (xa + 1e-3, semi - 0.03)), pf['le_te'] (min (xb - 1e-3, semi - 0.03))
		if ea is None or eb is None: continue
		for j in range (nc):
			f0, f1 = j / nc, (j + 1) / nc
			pan.append ((xa, xb, ea[0] + (ea[1] - ea[0]) * f0, ea[0] + (ea[1] - ea[0]) * f1, eb[0] + (eb[1] - eb[0]) * f0, eb[0] + (eb[1] - eb[0]) * f1))
	xa, xb, za0, za1, zb0, zb1 = np.array (pan).T
	xm = (xa + xb) / 2; zm = (za0 + za1 + zb0 + zb1) / 4
	zq = (za0 + 0.25 * (za1 - za0) + zb0 + 0.25 * (zb1 - zb0)) / 2      # the bound vortex (a quarter panel back)
	elev = (xm > ELEVON[0]) & (xm < ELEVON[1]) & (zm < HINGE)
	S, C, B = pf['S'], pf['C'], pf['B']
	out = []
	for M in MACHS:
		beta = math.sqrt (1 - M * M)
		def geom (sgn):
			A = np.stack ([sgn * xa, 0 * xa, (za0 + 0.25 * (za1 - za0)) / beta], -1)
			Bv = np.stack ([sgn * xb, 0 * xb, (zb0 + 0.25 * (zb1 - zb0)) / beta], -1)
			if sgn < 0: A, Bv = Bv, A
			Pc = np.stack ([sgn * xm, 0 * xa, (za0 + 0.75 * (za1 - za0) + zb0 + 0.75 * (zb1 - zb0)) / 2 / beta], -1)
			return A, Bv, Pc
		AR_, BR_, PR = geom (1); AL, BL, PL = geom (-1)
		A = np.concatenate ([AR_, AL]); Bv = np.concatenate ([BR_, BL]); Pc = np.concatenate ([PR, PL])
		far = 1e4
		Ai = A.copy (); Ai[:, 2] -= far; Bi = Bv.copy (); Bi[:, 2] -= far
		AIC = np.zeros ((len (A), len (A)))
		for i in range (len (A)):
			AIC[:, i] = (_seg (Pc, Ai[i], A[i]) + _seg (Pc, A[i], Bv[i]) + _seg (Pc, Bv[i], Bi[i]))[:, 1]
		dy = np.abs (Bv[:, 0] - A[:, 0]); zc = np.concatenate ([zq, zq]); xc = np.concatenate ([xm, -xm])
		def load (rhs):
			# (Goethert: the incompressible circulation on the planform stretched along the flow is the compressible one)
			L = -np.linalg.solve (AIC, -rhs) * dy
			return 2 * L.sum () / S, 2 * (L * zc).sum () / (S * C), 2 * (L * xc).sum () / (S * B)
		cla, cma, _ = load (np.ones (len (A)))
		e = np.concatenate ([elev, elev]).astype (float)
		cle, cme, _ = load (e)
		_, _, cre = load (np.concatenate ([elev, 0 * elev]).astype (float))
		out.append ({'M': M, 'CLa': cla, 'zac': cma * C / cla, 'CLe': cle, 'zce': cme * C / cle, 'Cre': cre})
	return out

# ---------------------------------------------------------------- Newtonian impact

def surface_points (T):
	"""points spread over the skin, each with its share of the area and its face's normal"""
	e1 = T[:, 1] - T[:, 0]; e2 = T[:, 2] - T[:, 0]
	nrm = np.cross (e1, e2); area = 0.5 * np.linalg.norm (nrm, axis=1)
	ok = area > 1e-10
	T, e1, e2, nrm, area = T[ok], e1[ok], e2[ok], nrm[ok], area[ok]
	nrm = nrm / (2 * area[:, None])
	k = np.maximum (1, np.ceil (area / (SAMPLE * SAMPLE))).astype (int)
	idx = np.repeat (np.arange (len (T)), k)
	rng = np.random.default_rng (1)                  # (fixed seed: the same hull gives the same numbers)
	u = rng.random (len (idx)); v = rng.random (len (idx))
	f = u + v > 1; u[f] = 1 - u[f]; v[f] = 1 - v[f]
	P = T[idx, 0] + e1[idx] * u[:, None] + e2[idx] * v[:, None]
	return P, nrm[idx], (area / k)[idx]

def newton (pts, flow):
	"""force and moment (r x F, about the origin) per unit dynamic pressure, air moving along `flow`"""
	P, N, A = pts
	u = flow / np.linalg.norm (flow)
	e1 = np.cross (u, [0, 1, 0] if abs (u[1]) < 0.9 else [1, 0, 0]); e1 /= np.linalg.norm (e1); e2 = np.cross (u, e1)
	q = np.stack ([P @ e1, P @ e2], -1); d = P @ u
	ij = np.floor ((q - q.min (0)) / PIX).astype (int)
	key = ij[:, 0] * (ij[:, 1].max () + 1) + ij[:, 1]
	order = np.lexsort ((d, key))                    # by pixel, then upstream first
	first = order[np.r_[True, key[order][1:] != key[order][:-1]]]
	# each pixel's front point stands for the pixel's projected area
	s = -(N[first] @ u)
	n = np.where (s[:, None] < 0, -N[first], N[first]); s = np.abs (s)
	f = -(CPMAX * s)[:, None] * n * (PIX * PIX)       # Cp * (pixel area / s) * (-n), Cp = CPMAX s^2
	return f.sum (0), np.cross (P[first], f).sum (0)

def airvel (alpha, beta):
	"""the ship's velocity through the air (ship frame) at these angles (Orbiter's definitions)"""
	a, b = math.radians (alpha), math.radians (beta)
	v = np.array ([-math.sin (b) * math.cos (a), -math.sin (a), math.cos (a) * math.cos (b)])
	return v / np.linalg.norm (v)

def hypersonic (T, pf):
	pts = surface_points (T)
	S, C, B = pf['S'], pf['C'], pf['B']
	pitch = []
	for al in ALPHAS:
		F, Mo = newton (pts, -airvel (al, 0.0))
		# Orbiter's moments are F x r: the negative of r x F
		pitch.append ((al, F[1] / S, -F[2] / S, -Mo[0] / (S * C)))
	side = []
	for be in BETAS:
		F, Mo = newton (pts, -airvel (0.0, be))
		side.append ((be, F[0] / S, -F[2] / S, -Mo[1] / (S * B), -Mo[2] / (S * B)))
	return pitch, side

# ---------------------------------------------------------------- fins and body (sideslip, subsonic)

def lateral (T, fin_tris, pf):
	S, B = pf['S'], pf['B']
	# a fin: its own area (one face) and span; the wing is an end plate at its root (effective aspect x 1.5)
	e1 = fin_tris[:, 1] - fin_tris[:, 0]; e2 = fin_tris[:, 2] - fin_tris[:, 0]
	a = 0.5 * np.linalg.norm (np.cross (e1, e2), axis=1)
	area = a.sum () / 2
	V = fin_tris.reshape (-1, 3)
	h = V[:, 1].max () - V[:, 1].min ()
	cant = math.atan2 (V[np.argmax (V[:, 1]), 0] - V[np.argmin (V[:, 1]), 0], h)
	span = h / math.cos (cant)
	ar = 1.5 * span * span / area
	slope = 2 * math.pi * ar / (2 + math.sqrt (ar * ar + 4))
	c = (fin_tris.mean (1) * a[:, None]).sum (0) / a.sum ()
	# (the fin's quarter chord: a quarter of the mean chord behind its leading edge)
	chord = area / span
	zq = c[2] + chord / 4
	# the body's side view: its height along z (inboard of the fins), and the apparent mass for a sideways flow
	body = T[np.abs (T[:, :, 0]).max (1) < 3.0]
	cov, lo = raster (body, 1, 2, PLAN)
	hz = cov.sum (0) * PLAN
	zs = lo[1] + (np.arange (cov.shape[1]) + 0.5) * PLAN
	vlat = (math.pi * (hz / 2) ** 2).sum () * PLAN
	zlat = (math.pi * (hz / 2) ** 2 * zs).sum () * PLAN / vlat
	side_area = cov.sum () * PLAN * PLAN
	zside = (cov.sum (0) * zs).sum () / cov.sum ()
	return {'finArea': area, 'finSpan': span, 'finCant': math.degrees (cant), 'finSlope': slope, 'finZ': zq, 'finY': c[1],
	        'bodyVlat': vlat, 'bodyZ': zlat, 'bodySide': side_area, 'bodySideZ': zside}

# ---------------------------------------------------------------- all of it

def measure (T, fin_tris):
	pf = planform (T)
	sub = vlm (pf)
	pitch, side = hypersonic (T, pf)
	lat = lateral (T, fin_tris, pf)
	return {'S': pf['S'], 'B': pf['B'], 'C': pf['C'], 'zc': pf['zc'], 'sub': sub, 'pitch': pitch, 'side': side, 'lat': lat,
	        'elevonMax': ELEVON_MAX, 'elevonArea': pf['elevon']}

if __name__ == '__main__':
	import json, sys, os, time
	sys.path.insert (0, os.path.dirname (os.path.abspath (__file__)))
	import dgv_hull_h as H
	t0 = time.time ()
	m = H.om.read_msh (H.MESH)
	T = H.outer_triangles (m)
	r = measure (T, H.fin_triangles (m))
	print (json.dumps (r, indent=1, default=float))
	print ('%.1f s' % (time.time () - t0))
