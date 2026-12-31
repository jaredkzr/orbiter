# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The warp drive's ring: its shape, how it folds, and when each part moves. No drawing here: numpy only.

Folded, twelve links lie in a stack ahead of the mast (R) and twelve behind it (L), each on rigid hinges at its ends, the pins by turns on
the link's inner and outer face. The mast lifts both stacks out of the bay, the hub on it turns them a quarter turn, then the hinges open
one after the other from the hub outwards: a closed ring round the ship, in the plane z = Z0. Then two emitter leaves rise from every
link, and a boom on each side rides up its rail, tilts and reaches out to the second link.

A link's own frame: a along it from the hub on, n away from the ring's middle, c across; a x c = n (as numbers, in Orbiter's axes)."""

import math
import numpy as np

Z0 = .40                              # [m, the ship's frame] the mast; the ring's plane
S0 = .32                              # the first hinges: this far from the mast
K = 12                                # links a side
EO, EI = .080, .062                   # the pins: over the outer face, under the inner one
Y1 = 1.18                             # the first link's height in the stack
CY, A, B, E = .25, 10.19, 4.77, 2.3  # the ring's middle, its half axes along the links, its shape (2: an ellipse)
LEAF_AT = .463, .040                  # a leaf's hinge: c, n
LEAF_OPEN = 100                       # [deg]
STAGES = 5                            # the mast's, the first one fixed; they run out one after the other, the inmost first
FIRST_LIFT = 2.45                     # [m] before the hub may turn
BOOM = .66, -.38                      # a boom's foot: x, y
BOOM_RISE = 1.50
BOOM_LINK, BOOM_A, BOOM_N = 2, .17, -.062      # it holds this link, so far before its end, at its inner face
BOOM_LEN = 1.60                       # folded, from its foot's pivot to its tip

X, Y, Z = np.eye (3)

def rot (axis, ang, at=(0, 0, 0)):
	"""4 x 4: a turn by ang [rad] about an axis through a point"""
	k = np.asarray (axis, float); k = k / np.linalg.norm (k); c, s = math.cos (ang), math.sin (ang)
	R = c * np.eye (3) + (1 - c) * np.outer (k, k) + s * np.array (((0, -k[2], k[1]), (k[2], 0, -k[0]), (-k[1], k[0], 0)))
	M = np.eye (4); M[:3, :3] = R; M[:3, 3] = np.asarray (at, float) - R @ np.asarray (at, float); return M
def shift (v): M = np.eye (4); M[:3, 3] = v; return M

class Ring:
	def __init__ (s):
		t = np.linspace (0, math.pi, 40001); p = 2 / E
		x, y = A * np.sin (t).clip (0) ** p, CY + B * np.sign (np.cos (t)) * np.abs (np.cos (t)) ** p
		def walk (l):
			i = int (np.argmax (x >= S0)); q = [i]
			for _ in range (K):
				d = np.hypot (x[i:] - x[i], y[i:] - y[i]); j = np.argmax (d >= l); i = i + int (j) if d.max () >= l else len (x) - 1; q.append (i)
			return q
		lo, hi = 1.5, 2.6
		for _ in range (50):
			m = (lo + hi) / 2
			if walk (m)[-1] < len (x) - 1: lo = m
			else: hi = m
		s.L = round (lo, 4); q = walk (lo); s.top = float (y[q[0]])
		h = np.array ([math.atan2 (-(y[b] - y[a]), x[b] - x[a]) % (2 * math.pi) for a, b in zip (q, q[1:])])
		for _ in range (30):          # the least change of the headings that shuts the ring with these hinges
			e = s._end (h)[0]; J = np.array ([(s._end (h + 1e-6 * (np.arange (K) == i))[0] - e) / 1e-6 for i in range (K)]); h = h - J * e / (J @ J)
		s.head = h; s.turn = np.diff (np.r_[0, h])          # clockwise, 0 outwards; the turn at each hinge
	def _end (s, h): o, d, n = s._chain (h)[-1]; return o + d * s.L
	def _chain (s, h):
		"""where the links lie open, in the ring's plane (x outwards, y up): their beginnings, directions, outward normals"""
		q = np.array ((S0, s.top + EO)); out = []
		for i in range (K):
			d, n = np.array ((math.cos (h[i]), -math.sin (h[i]))), np.array ((math.sin (h[i]), math.cos (h[i]))); a, b = (EO, -EI) if i % 2 == 0 else (-EI, EO)
			o = q - n * a; out.append ((o, d, n)); q = o + d * s.L + n * b
		return out
	def link (s, side, i):
		"""link i's frame, folded: origin, a, c, n (side: 'R', 'L'; i from 1)"""
		f = 1 if side == 'R' else -1; odd = i % 2; y = Y1 - sum (2 * (EI if k % 2 else EO) for k in range (1, i)); u = 1 if odd else -1
		o = np.array ((0, y, Z0 + f * (S0 if odd else S0 + s.L))); return o, Z * f * u, X * f, Y * u
	def pin (s, side, i):
		"""the hinge between link i - 1 (the hub: 0) and link i: a point of it, its axis, the angle it opens by [rad]"""
		o, a, c, n = s.link (side, i); at = o + n * (EO if i % 2 else -EI); t = s.turn[i - 1]
		return at, X * (-1 if side == 'R' else 1), -t if i == 1 else math.pi - t if i % 2 == 0 else -math.pi - t
	def leaf (s, frame, e):
		"""the hinge of the leaf at c = e * .. (e: 1, -1) of a link's (or the hub's) frame"""
		o, a, c, n = frame; return o + c * e * LEAF_AT[0] + n * LEAF_AT[1], a, math.radians (-LEAF_OPEN * e)
	hub = staticmethod (lambda: (np.array ((0, Y1, Z0)), Z, X, Y))
	@property
	def lift (s): return s.top - Y1
	def boom (s, side):
		"""foot, turn about z [rad], how much longer it gets"""
		o, d, n = s._chain (s.head)[BOOM_LINK - 1]; q = o + d * (s.L - BOOM_A) + n * BOOM_N; f = np.array (BOOM) + (0, BOOM_RISE); v = q - f; w = 1 if side == 'R' else -1
		return np.array ((w * BOOM[0], BOOM[1], Z0)), -w * math.atan2 (v[0], v[1]), float (np.hypot (*v)) - BOOM_LEN

# when each thing moves, as shares of the whole way (0: folded, 1: open); each with a soft start and end
TIMES = {'lift1': (0, .19), 'turn': (.17, .28), 'lift2': (.27, .36), 'rise': (.76, .83), 'tilt': (.82, .90), 'reach': (.89, 1.0)}
TIMES.update ({'joint%d' % i: (.35 + .43 * (i - 1) / (K + 1), .35 + .43 * (i + 1) / (K + 1)) for i in range (1, K + 1)})
TIMES.update ({'leaf%d' % i: (.76 + .15 * i / (K + 1), .84 + .15 * i / (K + 1)) for i in range (0, K + 1)})
def ease (t, a, b): u = min (1, max (0, (t - a) / (b - a))); return u * u * (3 - 2 * u)

def stage (R, k, lift):
	"""how far the mast's stage k (1: the outmost that moves) has gone when the hub has gone `lift`: the inner ones run out first; it starts softly"""
	x, s = lift - (STAGES - 1 - k) * R.lift / (STAGES - 1), .10; return 0.0 if x <= -s else x if x >= s else (x + s) ** 2 / (4 * s) if k < STAGES - 1 else x

def pose (R, t):
	"""{part: 4 x 4 in the ship's frame} at t; as DgvWarpRing's animations do it"""
	e = lambda n: ease (t, *TIMES[n]); P = {}; k1 = FIRST_LIFT / R.lift; lift = R.lift * (k1 * e ('lift1') + (1 - k1) * e ('lift2'))
	for k in range (1, STAGES): P['Mast%d' % k] = shift (Y * stage (R, k, lift))
	H = shift (Y * lift) @ rot (Y, math.pi / 2 * e ('turn'), (0, 0, Z0)); P['Hub'] = H
	def leaves (name, W, frame, i):
		for sg, n in ((1, 'p'), (-1, 'm')): at, ax, an = R.leaf (frame, sg); P[name + n] = W @ rot (ax, an * e ('leaf%d' % i), at)
	leaves ('Hub', H, R.hub (), 0)
	for side in 'RL':
		W = H
		for i in range (1, K + 1): at, ax, an = R.pin (side, i); W = W @ rot (ax, an * e ('joint%d' % i), at); P['%s%d' % (side, i)] = W; leaves ('%s%d' % (side, i), W, R.link (side, i), i)
		at, an, more = R.boom (side); U = shift (Y * BOOM_RISE * e ('rise')); P['Boom%sC' % side] = U; U = U @ rot (Z, an * e ('tilt'), at)
		for k in range (4): P['Boom%s%d' % (side, k)] = U @ shift (Y * more * e ('reach') * k / 3)
	return P

if __name__ == '__main__':
	R = Ring (); print ('link %.4f  hub %.3f  lift %.3f' % (R.L, R.top, R.lift)); print ('turns', np.degrees (R.turn).round (1), 'last heading', math.degrees (R.head[-1]))
	C = R._chain (R.head); tip = np.array ([o + d * a + n * .49 for o, d, n in C for a in (.055, R.L - .055)]); print ('tips', tip.max (0), tip.min (0), 'width', 2 * tip[:, 0].max (), 'height', tip[:, 1].max () - tip[:, 1].min ())
	print ('end', R._end (R.head)); print ('stack', [round (float (R.link ('R', i)[0][1]), 3) for i in range (1, 13)]); print ('boom', R.boom ('R'), 'far pin z', Z0 + S0 + R.L, Z0 - S0 - R.L)
	P = pose (R, 1); o, a, c, n = R.link ('R', 12); print (P['R12'] @ np.r_[o + a * R.L, 1], P['L12'] @ np.r_[R.link ('L', 12)[0] + R.link ('L', 12)[1] * R.L, 1])
	o, a, c, n = R.link ('R', 2); print ('boom tip', (P['BoomR3'] @ np.r_[BOOM[0], BOOM[1] + BOOM_LEN, Z0, 1])[:3], 'cup', (P['R2'] @ np.r_[o + a * (R.L - BOOM_A) + n * BOOM_N, 1])[:3])
