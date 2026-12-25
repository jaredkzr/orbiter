# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Geometry for the station (numpy, no Blender): shapes with normals and texture coordinates
collected by part and material, written as an Orbiter mesh. Orbiter's frame is left-handed;
the cross product of a triangle's sides, taken component by component, points outward."""

import math
import numpy as np
from cells import uv as cell

V = lambda *a: np.array (a, float)
X, Y, Z = V (1, 0, 0), V (0, 1, 0), V (0, 0, 1)
def unit (v): return np.asarray (v, float) / max (np.linalg.norm (v), 1e-12)

class Frame:
	"""an origin and axes: z along a part, y its up"""
	def __init__ (s, o=(0, 0, 0), z=Z, y=Y):
		s.o = V (*o); s.z = unit (z); y = np.asarray (y, float); s.y = unit (y - s.z * (y @ s.z)); s.x = np.cross (s.y, s.z)
		s.R = np.stack ([s.x, s.y, s.z])
	def p (s, *a): return s.o + np.asarray (a if len (a) == 3 else a[0], float) @ s.R
	def d (s, *a): return np.asarray (a if len (a) == 3 else a[0], float) @ s.R
	def at (s, o, z=Z, y=Y): return Frame (s.p (o), s.d (z), s.d (y))
	def cyl (s, r, a, z):
		"""a frame on a cylinder about z: its z outward, its y along the cylinder"""
		c, n = math.cos (a), math.sin (a)
		return Frame (s.p (V (r * c, r * n, z)), s.d (V (c, n, 0)), s.d (Z))

W0 = Frame ()

class Station:
	def __init__ (s): s.parts, s.order, s.part, s.proxies = {}, [], 'core', []
	def begin (s, name): s.part = name
	def add (s, mat, pos, nrm, uv, tri):
		k = (s.part, mat)
		if k not in s.parts: s.parts[k] = [[], [], 0]; s.order.append (k)
		b = s.parts[k]
		b[0].append (np.hstack ([pos, nrm, uv])); b[1].append (np.asarray (tri) + b[2]); b[2] += len (pos)
	def groups (s, limit=65000):
		"""(part, material, vertices, triangles), split below the 16-bit limit"""
		out = []
		for k in s.order:
			v, t = np.vstack (s.parts[k][0]), np.vstack (s.parts[k][1])
			c = np.cross (v[t[:, 1], :3] - v[t[:, 0], :3], v[t[:, 2], :3] - v[t[:, 0], :3])
			t = t[np.linalg.norm (c, axis=1) > 2e-8]
			while len (t):
				n = len (t)
				while True:
					u = np.unique (t[:n])
					if len (u) <= limit: break
					n = int (n * 0.8)
				m = np.zeros (len (v), int); m[u] = np.arange (len (u))
				out.append ((k[0], k[1], v[u], m[t[:n]])); t = t[n:]
		return out

	# ---- shapes ------------------------------------------------------------
	def quad (s, mat, c, n, up, w, h, tex='white', rot=0, uvs=None):
		"""a rectangle facing n; tex: a cell of the trim sheet, or uvs (u0, v0, u1, v1)"""
		n, up = unit (n), np.asarray (up, float); up = unit (up - n * (up @ n)); r = np.cross (n, up); c = np.asarray (c, float)
		P = np.stack ([c - r * w / 2 + up * h / 2, c + r * w / 2 + up * h / 2, c + r * w / 2 - up * h / 2, c - r * w / 2 - up * h / 2])
		a = uvs or cell (tex); T = np.array ([[a[0], a[1]], [a[2], a[1]], [a[2], a[3]], [a[0], a[3]]])
		s.add (mat, P, np.tile (n, (4, 1)), np.roll (T, rot, 0), [[0, 1, 2], [0, 2, 3]])

	def box (s, mat, f, size, tex='white', top=None, bevel=0.0, ends=True, scale=None, rot=0):
		"""a box about f's origin; tex: its sides' cell, top: the +z face's; bevel: rounded edges;
		scale: metres of a repeat, for tiling materials instead of cells"""
		h = np.asarray (size, float) / 2; b = min (bevel, h.min () * 0.9)
		faces = [(X, Y), (-X, Y), (Y, Z), (-Y, Z), (Z, Y), (-Z, Y)]
		P, Nn, T = [], [], []
		for i, (n, up) in enumerate (faces):
			r = np.cross (n, up)
			hw, hh, hd = abs (r) @ h, abs (up) @ h, abs (n) @ h
			if scale:
				o = (f.o @ V (0.37, 0.61, 0.83)) % 1; a = (o, o, o + 2 * hw / scale, o + 2 * hh / scale)
			else: a = cell (top if (i == 4 and top) else tex)
			q = np.array ([[a[0], a[1]], [a[2], a[1]], [a[2], a[3]], [a[0], a[3]]])
			if i == 4 and rot: q = np.roll (q, rot, 0)
			for (x, y), t in zip (((-1, 1), (1, 1), (1, -1), (-1, -1)), q):
				P.append (n * hd + r * x * (hw - b) + up * y * (hh - b)); Nn.append (n); T.append (t)
		P, Nn, T = np.array (P), np.array (Nn), np.array (T)
		tri = [[4 * i + k for k in t] for i in range (6) if ends or i < 4 for t in ((0, 1, 2), (0, 2, 3))]
		if b > 0:
			idx = lambda i, sg: next (4 * i + k for k in range (4) if np.all (np.sign (P[4 * i + k]) == sg))
			ax = lambda i: faces[i][0]
			def put (*q):
				pq = P[list (q)]; m = Nn[list (q)].mean (0)
				if np.cross (pq[1] - pq[0], pq[2] - pq[0]) @ m < 0: q = q[::-1]
				tri.extend ([[q[0], q[k], q[k + 1]] for k in range (1, len (q) - 1)])
			for i in range (6):
				for j in range (i + 1, 6):
					if abs (ax (i) @ ax (j)) > 0.5: continue
					e = np.cross (ax (i), ax (j)); sg = [ax (i) + ax (j) + e, ax (i) + ax (j) - e]
					sg = [np.sign (g) for g in sg]
					put (idx (i, sg[0]), idx (i, sg[1]), idx (j, sg[1]), idx (j, sg[0]))
			for sx in (0, 1):
				for sy in (2, 3):
					for sz in (4, 5):
						g = np.sign (ax (sx) + ax (sy) + ax (sz)); put (idx (sx, g), idx (sy, g), idx (sz, g))
		s.add (mat, f.p (P), f.d (Nn), T, tri)

	def lathe (s, mat, f, prof, n=48, reps=2, scale=6.944, a0=0.0, a1=2 * math.pi, v0=0.0, u0=0.0, tex=None, crease=35, disc=False):
		"""a surface of revolution about f's z through the profile (z, r), walked with +z on the outside;
		reps: repeats of the texture around, scale: metres of a repeat along; tex: a cell of the trim
		sheet instead (disc: seen from the end, as a picture in the cell)"""
		pr = np.asarray (prof, float); m = len (pr); d = np.diff (pr, axis=0); L = np.hypot (d[:, 0], d[:, 1])
		sn = np.stack ([-d[:, 1], d[:, 0]], 1) / np.maximum (L, 1e-9)[:, None]   # (z, r) normal of each piece
		arc = np.concatenate ([[0], np.cumsum (L)])
		rings = []   # (z, r, nz, nr, v)
		seg = []
		for i in range (m - 1):
			if L[i] < 1e-9: continue
			def nn (j, k):
				if 0 <= k < m - 1 and L[k] > 1e-9 and sn[j] @ sn[k] > math.cos (math.radians (crease)): return unit (sn[j] + sn[k])
				return sn[j]
			na, nb = nn (i, i - 1), nn (i, i + 1)
			seg.append ((len (rings), len (rings) + 1))
			rings += [(pr[i, 0], pr[i, 1], na[0], na[1], arc[i]), (pr[i + 1, 0], pr[i + 1, 1], nb[0], nb[1], arc[i + 1])]
		R = np.array (rings); a = np.linspace (a0, a1, n + 1); c, q = np.cos (a), np.sin (a); K = n + 1
		P = np.stack ([np.outer (R[:, 1], c), np.outer (R[:, 1], q), np.repeat (R[:, 0:1], K, 1)], -1).reshape (-1, 3)
		Nn = np.stack ([np.outer (R[:, 3], c), np.outer (R[:, 3], q), np.repeat (R[:, 2:3], K, 1)], -1).reshape (-1, 3)
		if tex:
			t = cell (tex, 3)
			if disc:
				rm = R[:, 1].max (); uu = 0.5 + 0.5 * np.outer (R[:, 1] / rm, c); vv = 0.5 - 0.5 * np.outer (R[:, 1] / rm, q)
			else: uu = np.tile (np.abs (((a - a0) / (a1 - a0) * reps) % 2 - 1), (len (R), 1)); vv = np.repeat ((R[:, 4:5] / max (arc[-1], 1e-9)), K, 1)
			T = np.stack ([t[0] + uu * (t[2] - t[0]), t[1] + vv * (t[3] - t[1])], -1).reshape (-1, 2)
		else:
			T = np.stack ([np.tile (u0 + a / (2 * math.pi) * reps, (len (R), 1)), np.repeat (v0 + R[:, 4:5] / scale, K, 1)], -1).reshape (-1, 2)
		tri = []
		k = np.arange (n)
		for i, j in seg:
			A, B, C, D = i * K + k, i * K + k + 1, j * K + k + 1, j * K + k
			tri += [np.stack ([A, B, C], 1), np.stack ([A, C, D], 1)]
		s.add (mat, f.p (P), f.d (Nn), T, np.vstack (tri))

	def disc (s, mat, f, r, n=32, tex='cover', z=0.0): s.lathe (mat, f, [(z, r), (z, 0)], n, tex=tex, disc=True)

	def tube (s, mat, pts, r, n=6, tex='white', caps=False, scale=None, smooth=True):
		"""a tube along points (a cable, a strut)"""
		p = np.asarray (pts, float); m = len (p); d = np.gradient (p, axis=0) if m > 2 else np.tile (p[1] - p[0], (2, 1))
		d /= np.maximum (np.linalg.norm (d, axis=1), 1e-9)[:, None]
		up = Y if abs (d[0][1]) < 0.9 else X
		a = np.linspace (0, 2 * math.pi, n + 1); P, Nn, T = [], [], []
		t = None if scale else cell (tex); arc = np.concatenate ([[0], np.cumsum (np.linalg.norm (np.diff (p, axis=0), axis=1))])
		for i in range (m):
			x = unit (np.cross (up, d[i])); y = np.cross (d[i], x); up = y
			q = np.outer (np.cos (a), x) + np.outer (np.sin (a), y)
			P.append (p[i] + q * r); Nn.append (q)
			if scale: T.append (np.stack ([a / (2 * math.pi) * max (1, round (2 * math.pi * r / scale)), np.full (n + 1, arc[i] / scale)], 1))
			else: T.append (np.stack ([t[0] + (t[2] - t[0]) * a / (2 * math.pi), np.full (n + 1, t[1] + (t[3] - t[1]) * arc[i] / max (arc[-1], 1e-9))], 1))
		K = n + 1; k = np.arange (n); tri = []
		for i in range (m - 1):
			A, B, C, D = i * K + k, i * K + k + 1, (i + 1) * K + k + 1, (i + 1) * K + k
			tri += [np.stack ([A, B, C], 1), np.stack ([A, C, D], 1)]
		s.add (mat, np.vstack (P), np.vstack (Nn), np.vstack (T), np.vstack (tri))
		if caps:
			for e, q in ((0, -d[0]), (-1, d[-1])): s.lathe (mat, Frame (p[e], q, Y if abs (q[1]) < 0.9 else X), [(0, r), (0, 0)], n, tex=tex)

	def beam (s, mat, a, b, w, h=None, up=Y, tex='white', ends=False):
		"""a bar of rectangular section between two points"""
		a, b = np.asarray (a, float), np.asarray (b, float); d = b - a; L = np.linalg.norm (d)
		if L < 1e-6: return
		if abs (unit (d) @ unit (up)) > 0.98: up = X if abs (unit (d)[0]) < 0.9 else Z
		s.box (mat, Frame ((a + b) / 2, d, up), (w, h or w, L), tex, ends=ends)

	def slab (s, mat, f, R, a0, a1, z0, z1, lift=0.02, tex=None, reps=None, n=None, scale=6.944, side='lgrey', edge=True, uvs=None):
		"""a curved plate lifted off a cylinder of radius R about f's z, with its edges"""
		n = n or max (2, int (round (abs (a1 - a0) * 8))); a = np.linspace (a0, a1, n + 1); c, q = np.cos (a), np.sin (a); r = R + lift; K = n + 1
		P = np.vstack ([np.stack ([r * c, r * q, np.full (K, z)], 1) for z in (z0, z1)]); Nn = np.tile (np.stack ([c, q, 0 * c], 1), (2, 1))
		if uvs or tex:
			t = uvs or cell (tex); g = (a - a0) / (a1 - a0)
			T = np.vstack ([np.stack ([t[0] + (t[2] - t[0]) * (1 - g), np.full (K, v)], 1) for v in (t[3], t[1])])
		else: T = np.vstack ([np.stack ([a / (2 * math.pi) * (reps or 2), np.full (K, z / scale)], 1) for z in (z0, z1)])
		k = np.arange (n); tri = np.vstack ([np.stack ([k, k + 1, K + k + 1], 1), np.stack ([k, K + k + 1, K + k], 1)])
		s.add (mat, f.p (P), f.d (Nn), T, tri)
		if edge and lift > 0.004:
			e = cell (side); em = (e[0] + e[2]) / 2; en = (e[1] + e[3]) / 2
			for z, nz in ((z0, -1), (z1, 1)):
				Q = np.vstack ([np.stack ([rr * c, rr * q, np.full (K, z)], 1) for rr in (R - 0.01, r)])
				t = np.vstack ([np.stack ([k, k + 1, K + k + 1], 1), np.stack ([k, K + k + 1, K + k], 1)])
				s.add ('trim', f.p (Q), f.d (np.tile (Z * nz, (2 * K, 1))), np.tile ([em, en], (2 * K, 1)), t if nz < 0 else t[:, ::-1])
			for i, sg in ((0, -1), (-1, 1)):
				t0 = V (-q[i], c[i], 0) * sg; rr = V (c[i], q[i], 0)
				Q = np.stack ([rr * (R - 0.01) + Z * z0, rr * r + Z * z0, rr * r + Z * z1, rr * (R - 0.01) + Z * z1])
				s.add ('trim', f.p (Q), f.d (np.tile (t0, (4, 1))), np.tile ([em, en], (4, 1)), [[0, 1, 2], [0, 2, 3]] if sg < 0 else [[0, 2, 1], [0, 3, 2]])

	# ---- fittings ------------------------------------------------------------
	def rail (s, p, n, d, L, tex='gold'):
		"""an EVA handrail: a bar on posts; n: off the surface, d: along"""
		p, n, d = np.asarray (p, float), unit (n), unit (d)
		s.box ('trim', Frame (p + n * 0.075, d, n), (0.036, 0.018, L), tex)
		for e in ((-1, 1) if L < 1.3 else (-1, 0, 1)): s.box ('trim', Frame (p + n * 0.034 + d * e * (L / 2 - 0.05), n, d), (0.05, 0.06, 0.07), tex, ends=False)

	def rail_cyl (s, f, R, a, z, L, along=True, tex='gold'):
		c = f.cyl (R, a, z); s.rail (c.o, c.z, c.y if along else c.x, L, tex)

	def crate (s, f, size, tex='white', top='oru0', bevel=0.02, mat='trim', scale=None, rot=0, rails=0):
		"""an equipment box standing on f's xy plane"""
		g = f.at ((0, 0, size[2] / 2)); s.box (mat, g, size, tex, None if mat != 'trim' else top, bevel, scale=scale, rot=rot)
		if mat != 'trim' and top: s.quad ('trim', f.p (0, 0, size[2] + 0.004), f.z, f.y, size[0] * 0.5, size[1] * 0.5, top, rot)
		if rails: s.rail (f.p (size[0] * 0.36, 0, size[2]), f.z, f.y, size[1] * 0.7)

	def hull (s, pts):
		"""a collision shape: a convex set of points"""
		s.proxies.append ((s.part, np.asarray (pts, float)))
	def hull_cyl (s, f, prof, n=12):
		a = np.arange (n) * 2 * math.pi / n
		s.hull (np.vstack ([f.p (np.stack ([r * np.cos (a), r * np.sin (a), np.full (n, z)], 1)) for z, r in prof]))
	def hull_box (s, lo, hi, f=W0):
		s.hull (f.p (np.array ([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])], float)))
