# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The warp drive's ring: its shape, how it folds, and when each part moves. No drawing here: numpy only.

Folded, twelve links lie in a stack ahead of the mast (R) and twelve behind it (L), all the same way up, each stack in a magazine of four
posts that hangs from the hub. The mast lifts both out of the bay and the hub on it turns them a quarter turn; then they stay where they are.
The top link lies in the feeder between two rails out from the hub. A carriage on each rail takes it by the pins at its tail and runs it out, the
ring's end first; it holds it there while the stack goes up by one and the next link's far pin comes up into the open hooks of the one before.
Then the carriages go back for the next. So the ring grows out of the feeder, each link following the one before
it along the ring's own line; a hinge never turns by more than from one place's angle to the next. When the last link is in, the empty posts fold
up under the rails, two emitter leaves rise from every link, and a boom on each side rides up its rail, tilts and reaches out to the second link.

A link's own frame: a along it from the hub on, n away from the ring's middle, c across; a x c = n (as numbers, in Orbiter's axes)."""

import math
import numpy as np

Z0 = .40                              # [m, the ship's frame] the mast; the ring's plane
S0 = .32                              # the first hinges: this far from the mast
K = 12                                # links a side
EI = .062                             # the pins: under the inner face
PITCH = .140                          # from link to link in the stack
Y1 = 1.18                             # the top link's height in the stack: the feeder's
CY, A, B, E = .25, 10.19, 4.77, 2.3  # the ring's middle, its half axes along the links, its shape (2: an ellipse)
LEAF_AT = .463, .040                  # a leaf's hinge: c, n
LEAF_OPEN = 100                       # [deg]
STAGES = 5                            # the mast's, the first one fixed; they run out one after the other, the inmost first
FIRST_LIFT = 2.45                     # [m] before the hub may turn
BOOM = .66, -.38                      # a boom's foot: x, y
BOOM_RISE = 1.50
BOOM_LINK, BOOM_A, BOOM_N = 2, .17, -.062      # it holds this link, so far before its end, at its inner face
BOOM_LEN = 1.60                       # folded, from its foot's pivot to its tip
SLIDE, RISE, BACK = (0, .56), (.55, .79), (.79, 1)      # of one link's turn: the carriages run the ring out by a link, the stack goes up by one, they go back
BEND = .30                            # so much of its way a link runs straight, in the rails, before it turns
POSTS = (.50, .4655), (1.76, .4820)   # a magazine's posts, a pair each: a, +-c of their pivots; they fold towards each other
POST_N, POST_LEN = -.112, 1.535       # their pivots' height by the feeder's link; how far down they reach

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
			h[0] = 0; e = s._end (h)[0]; J = np.array ([(s._end (h + 1e-6 * (np.arange (K) == i))[0] - e) / 1e-6 if i else 0 for i in range (K)]); h = h - J * e / (J @ J)          # (the first lies in the feeder: level)
		s.head = h; s.turn = np.diff (np.r_[0, h])          # clockwise, 0 outwards; the turn at each hinge
	def _end (s, h): o, d, n = s._chain (h)[-1]; return o + d * s.L
	def _chain (s, h):
		"""where the links lie open, in the ring's plane (x outwards, y up): their beginnings, directions, outward normals"""
		q = np.array ((S0, s.top - EI)); out = []
		for i in range (K): d, n = np.array ((math.cos (h[i]), -math.sin (h[i]))), np.array ((math.sin (h[i]), math.cos (h[i]))); out.append ((q + n * EI, d, n)); q = q + d * s.L
		return out
	def link (s, side, i):
		"""link i's frame, folded: origin, a, c, n (side: 'R', 'L'; i from 1, at the bottom)"""
		f = 1 if side == 'R' else -1; return np.array ((0, Y1 - (K - i) * PITCH, Z0 + f * S0)), Z * f, X * f, Y
	def pin (s, side, i):
		"""the hinge at link i's beginning: a point of it, folded, and its axis: a turn about it heads the link down"""
		o, a, c, n = s.link (side, i); return o - n * EI, X * (1 if side == 'R' else -1)
	def heading (s, p):
		"""a link's, p places on from the feeder"""
		k = min (K - 1, int (p)); q = p - k if k else ease (p, BEND, 1); return s.head[k] if k == K - 1 else s.head[k] + q * (s.head[k + 1] - s.head[k])
	def feed (s, u):
		"""u: 0..1, the feeding. [(along, up, heading)] of links 1..K: how far each one's first pin has gone from its place in the stack"""
		c = min (u, 1) * (K - 1); j = min (K - 2, int (c)); run, up = j + ease (c - j, *SLIDE), j + ease (c - j, *RISE); out = [None] * K; q = None
		for i in range (1, K + 1):          # from the feeder outwards
			w = K - i          # (so many go before it)
			if run <= w: out[i - 1] = (0.0, PITCH * min (up, w), 0.0); q = np.array ((s.L, 0.0)) if run == w else None; continue          # in its stack, or waiting in the feeder
			h = s.heading (run - w)
			if q is None: q = np.array ((s.L * (run - w), 0.0))
			out[i - 1] = (float (q[0]), PITCH * w + float (q[1]), h); q = q + s.L * np.array ((math.cos (h), -math.sin (h)))
		return out
	def truck (s, u):
		"""how far out along the rails the carriages stand"""
		c = min (u, 1) * (K - 1); j = min (K - 2, int (c)); return s.L * (ease (c - j, *SLIDE) - ease (c - j, *BACK))
	def leaf (s, frame, e):
		"""the hinge of the leaf at c = e * .. (e: 1, -1) of a link's (or the hub's) frame"""
		o, a, c, n = frame; return o + c * e * LEAF_AT[0] + n * LEAF_AT[1], a, math.radians (-LEAF_OPEN * e)
	def post (s, side, k):
		"""the hinge of a magazine's pair of posts (k: 0 near the hub, 1 the far one): folded up they point at each other"""
		o, a, c, n = s.link (side, K); return o + a * POSTS[k][0] + n * POST_N, X * (1 if side == 'R' else -1), -math.pi / 2 if k == 0 else math.pi / 2
	hub = staticmethod (lambda: (np.array ((0, Y1, Z0)), Z, X, Y))
	@property
	def lift (s): return s.top - Y1
	def boom (s, side):
		"""foot, turn about z [rad], how much longer it gets"""
		o, d, n = s._chain (s.head)[BOOM_LINK - 1]; q = o + d * (s.L - BOOM_A) + n * BOOM_N; f = np.array (BOOM) + (0, BOOM_RISE); v = q - f; w = 1 if side == 'R' else -1
		return np.array ((w * BOOM[0], BOOM[1], Z0)), -w * math.atan2 (v[0], v[1]), float (np.hypot (*v)) - BOOM_LEN

# when each thing moves, as shares of the whole way (0: folded, 1: open); each with a soft start and end
TRAVEL = 134                          # [s] the whole way (DgvWarpDrive.h)
TIMES = {k: (a / TRAVEL, b / TRAVEL) for k, (a, b) in {'lift1': (0, 14), 'turn': (12, 21), 'lift2': (20, 27), 'posts': (109, 116), 'rise': (111, 117), 'tilt': (116, 122), 'reach': (121, 130)}.items ()}
FEED = 27 / TRAVEL, 109 / TRAVEL       # (not softened: each link's step is)
TIMES.update ({'leaf%d' % i: ((116 + i * .9) / TRAVEL, (123 + i * .9) / TRAVEL) for i in range (0, K + 1)}); TIMES['leaf%d' % K] = ((116 + K * .9) / TRAVEL, 1.0)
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
	u = (t - FEED[0]) / (FEED[1] - FEED[0]) if t > FEED[0] else 0; F = R.feed (u)
	for side in 'RL':
		f = 1 if side == 'R' else -1
		for i in range (1, K + 1): at, ax = R.pin (side, i); x, y, h = F[i - 1]; W = H @ shift (Z * f * x + Y * y) @ rot (ax, h, at); P['%s%d' % (side, i)] = W; leaves ('%s%d' % (side, i), W, R.link (side, i), i)
		P['Tray' + side] = H @ shift (Y * F[0][1]); P['Truck' + side] = H @ shift (Z * f * R.truck (u))
		for k in range (2): at, ax, an = R.post (side, k); P['Post%s%d' % (side, k)] = H @ rot (ax, an * e ('posts'), at)
		at, an, more = R.boom (side); U = shift (Y * BOOM_RISE * e ('rise')); P['Boom%sC' % side] = U; U = U @ rot (Z, an * e ('tilt'), at)
		for k in range (4): P['Boom%s%d' % (side, k)] = U @ shift (Y * more * e ('reach') * k / 3)
	return P

if __name__ == '__main__':
	R = Ring (); print ('link %.4f  hub %.3f  lift %.3f' % (R.L, R.top, R.lift)); print ('turns', np.degrees (R.turn).round (1), 'last heading', math.degrees (R.head[-1]))
	C = R._chain (R.head); tip = np.array ([o + d * a + n * .49 for o, d, n in C for a in (.055, R.L - .055)]); print ('tips', tip.max (0), tip.min (0), 'width', 2 * tip[:, 0].max (), 'height', tip[:, 1].max () - tip[:, 1].min ())
	print ('end', R._end (R.head)); print ('stack', [round (float (R.link ('R', i)[0][1]), 3) for i in range (1, 13)]); print ('boom', R.boom ('R'), 'far pin z', Z0 + S0 + R.L, Z0 - S0 - R.L)
	P = pose (R, 1)
	for sd in 'RL': o, a, c, n = R.link (sd, K); print (sd, 'end', (P['%s%d' % (sd, K)] @ np.r_[o + a * R.L, 1])[:3])
	for i in range (K): o, a, c, n = R.link ('R', i + 1); w = (P['R%d' % (i + 1)] @ np.r_[o, 1])[:2]; assert np.abs (w - C[i][0]).max () < 1e-6, (i, w, C[i][0])
	ts = np.linspace (*FEED, 6801); A_ = np.array ([[q for q in R.feed ((t - FEED[0]) / (FEED[1] - FEED[0]))] for t in ts]); dt = (ts[1] - ts[0]) * TRAVEL; v = np.hypot (*np.moveaxis (np.diff (A_[..., :2], axis=0), -1, 0)) / dt; hd = A_[..., 2]
	out = A_[:, :, 0] > 0; j = np.degrees (np.abs (np.diff (hd, axis=1))); print ('fastest pin %.2f m/s, a hinge turns at most %.1f deg/s, stands at most at %.1f deg' % (v.max (), np.abs (np.diff (j, axis=0)).max () / dt, j.max ()))
	o, a, c, n = R.link ('R', 2); print ('boom tip', (P['BoomR3'] @ np.r_[BOOM[0], BOOM[1] + BOOM_LEN, Z0, 1])[:3], 'cup', (P['R2'] @ np.r_[o + a * (R.L - BOOM_A) + n * BOOM_N, 1])[:3])
