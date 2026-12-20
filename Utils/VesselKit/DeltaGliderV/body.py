# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's blended body: one surface for nose, cabin, body, wing and engine swellings.

The body is two skins over one plan form: an upper skin y = top (x, z) and a lower skin y = bottom (x, z),
which meet on the edge x = plan (z) (the nose's chine running into the wing's leading edge, then the wing
tip) at the height chineY. Each skin is the edge height plus (minus) a thickness, built from flat panels
joined by soft radii (hulllib.smin / smax): the wing's own thickness, the body's panels (nose deck,
lens sections under the centreline's profile, the windscreen's panes, the flat aft deck; below: the keel), and the engine swellings. All
numbers are hull.json's "body"; x >= 0 (the right half), arrays broadcast.
"""

import json, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.dirname (HERE))
import hulllib as hl
from hulllib import smin, smax, sstep

H = json.load (open (os.path.join (HERE, 'hull.json')))
B = H['body']
P, C, K, WG, PD = B['plan'], B['cabin'], B['keel'], B['wing'], B['pod']
ZT, TE, YLE = B['noseTip'], B['te'], B['chineY']


def ramp (z, z0, z1, a, b):
	"""a at z0, b at z1, eased between"""
	return a + (b - a) * sstep ((np.asarray (z, float) - z0) / (z1 - z0))


# ---- the plan form

def tip_curve (c, t):
	"""the nose cap's outline at the distance t behind the tip: a power curve that reaches c where the cap
	ends (the dock's bulkhead), and behind it leaves the other curves alone"""
	L = ZT - P['chineZ']
	return c * (np.minimum (t, L) / L) ** P['capPower'] + 2.0 * np.maximum (t - L, 0.0)

def plan0 (z):
	"""the edge's half-width before the wing tip cuts it off"""
	z = np.asarray (z, float)
	t = np.maximum (ZT - z, 0.0)
	chine = P['chineW'] + P['chineSlope'] * (P['chineZ'] - z)
	wing = P['wingW'] + P['wingSlope'] * (P['wingZ'] - z)
	return smin (smax (chine, wing, P['kinkK']), tip_curve (P['chineW'], t), P['noseK'])

def plan (z):
	return smin (plan0 (z), P['tipX'], P['tipK'])

_zt = np.linspace (ZT, TE - 12.0, 4000)
_wt = np.maximum.accumulate (plan0 (_zt))

def z_le (x):
	"""the leading edge's z at the span x"""
	return np.interp (x, _wt, _zt)

def edge_r (z):
	"""the distance in from the edge over which the skins round off to it"""
	z = np.asarray (z, float)
	rc = np.where (z > P['edgeZ'][1], ramp (z, P['edgeZ'][1], P['edgeZ'][2], P['edgeR'][1], P['edgeR'][2]), ramp (z, P['edgeZ'][0], P['edgeZ'][1], P['edgeR'][0], P['edgeR'][1]))
	return np.maximum (smin (plan (z), rc, 0.1), 1e-6)

def edge_g (x, z):
	u = np.clip ((plan (z) - x) / edge_r (z), 0.0, 1.0)
	return np.sqrt (u * (2.0 - u))


# ---- thicknesses above and below the edge's height

def wing_t (x, z):
	"""the wing's half thickness (the chine's, forward)"""
	zl = z_le (np.minimum (x, P['tipX']))
	f = np.clip ((zl - z) / np.maximum (zl - TE, 1e-6), 0.0, 1.0)
	shape = smin (1.0, WG['teT'] + (1.0 - WG['teT']) * (1.0 - f) / (1.0 - WG['aft']), 0.1)
	tw = WG['rootT'] + (WG['tipT'] - WG['rootT']) * np.clip ((x - WG['rootX']) / (P['tipX'] - WG['rootX']), 0.0, 1.0)
	return 0.5 * tw * shape * ramp (z, WG['chineZ'][0], WG['chineZ'][1], 1.0, WG['chineT'])

def lens (s, p):
	"""a lens section's height (1 on the centreline, 0 at the foot s = 1, where it runs out flat into the wing):
	the higher p, the flatter the crown"""
	return (1.0 - np.clip (s, 0.0, 1.0) ** p) ** 2

def foot_max (z):
	return np.where (np.asarray (z, float) < 0, ramp (z, C['aftFlankZ'][0], C['aftFlankZ'][1], C['footMax'][0], C['footMax'][1]), C['footMax'][1])

def foot (z):
	"""the half-width at which the body's lens runs out into the edge's height"""
	sh = np.maximum (C['shelf'][0] + C['shelf'][1] * (P['chineZ'] - np.asarray (z, float)), C['shelf'][0])
	return np.maximum (smin (plan (z) - sh, foot_max (z), 0.3), 1e-6)

def lens_p (z):
	z = np.asarray (z, float)
	return np.where (z > 0, ramp (z, C['flankZ'][0], C['flankZ'][1], C['lensP'][1], C['lensP'][2]), ramp (z, C['aftFlankZ'][0], C['aftFlankZ'][1], C['lensP'][0], C['lensP'][1]))

def aft_deck (z):
	"""the radiator's flat deck between the engine swellings (a plane)"""
	return C['aftY'] - C['aftSlope'] * (C['aftZ'] - np.asarray (z, float))

def crown (z):
	"""the body's crown on the centreline: cabin roof, the slope down to the bay's crown, and behind the bay
	high enough for the lens to carry the flat deck out to its width"""
	z = np.asarray (z, float)
	step = smax (C['crownY'] + C['stepSlope'] * (z - C['stepZ']), C['crownY'], C['stepK'])
	aft = YLE + (aft_deck (z) + C['aftK'] - YLE) / lens (C['deckX'] / foot_max (z), lens_p (z))
	return smin (smin (C['roofY'], step, C['stepK']), aft, 0.3)

def roofline (z):
	"""the body's height on the centreline behind the windscreen"""
	return smin (crown (z), aft_deck (z) + C['aftRise'] * np.maximum (np.asarray (z, float) - C['aftZ'], 0.0), C['aftK'])

def pane (p, x, z):
	"""a flat pane's height: [y0, z0, slope along -z, x0, slope along x]"""
	return p[0] + p[2] * (p[1] - z) - p[4] * (x - p[3])

def body_top (x, z):
	"""the body's upper surface (absolute height): lens sections under the centreline's profile, the
	windscreen's flat panes cut into the cabin's front, the flat deck cut into the back"""
	z = np.asarray (z, float)
	t = np.maximum (ZT - z, 0.0)
	g = lens (x / foot (z), lens_p (z))
	deck = C['deck'][0] + C['deck'][2] * (C['deck'][1] - z) - C['deckDrop'][1] * np.maximum (C['deckDrop'][0] - z, 0.0)
	nose = YLE + (smin (deck, YLE + tip_curve (C['deck'][0] - YLE, t), P['noseK']) - YLE) * g
	can = YLE + (crown (z) - YLE) * g
	can = smin (can, smin (pane (C['front'], x, z), pane (C['quarter'], x, z), C['paneK']), C['paneK'])
	can = smin (can, aft_deck (z) + C['aftRise'] * np.maximum (z - C['aftZ'], 0.0), C['aftK'])
	# (beyond the foot the body falls away, so the wing's own thickness is left alone there)
	return smax (nose, can, C['baseK']) - 2.0 * np.maximum (x - foot (z), 0.0)

def pod_r (z):
	z = np.asarray (z, float)
	s = np.clip ((z - PD['z1']) / (PD['z0'] - PD['z1']), 0.0, 1.0)
	# (an egg: fullest at z1, drawn in a little toward the nozzle)
	return PD['R'] * np.maximum (1.0 - s * s, 0.0) ** PD['power'] * (1.0 - (1.0 - PD['tail']) * sstep ((PD['z1'] - z) / (PD['z1'] - TE)))

def pod_t (x, z, sign):
	"""the engine swelling's thickness above (sign +1) or below (-1) the edge's height"""
	r = pod_r (z); dx = np.abs (x - PD['x'])
	return sign * (PD['y'] - YLE) - 0.8 * (1.0 - sstep (r / 0.5)) + np.sqrt (np.maximum (r * r - dx * dx, 0.0)) - 3.0 * np.maximum (dx - r, 0.0)

def top (x, z):
	x = np.asarray (x, float); z = np.asarray (z, float)
	u = smax (wing_t (x, z), body_top (x, z) - YLE, ramp (z, B['blendZ'][0], B['blendZ'][1], B['blendK'][0], B['blendK'][1]))
	u = smax (u, pod_t (x, z, 1.0), PD['blendK'])
	return YLE + edge_g (x, z) * u

def keel_d (x, z):
	z = np.asarray (z, float)
	t = np.maximum (ZT - z, 0.0)
	kc = smin (smin (K['depth'], K['nose'][0] + K['nose'][2] * (K['nose'][1] - z), P['noseK']), tip_curve (K['nose'][0], t), P['noseK'])
	kc = smin (kc, K['aft'][0] + K['aft'][1] * (z - TE), 0.3)
	sh = np.maximum (K['shelf'][0] + K['shelf'][1] * (P['chineZ'] - z), K['shelf'][0])
	bk = np.maximum (smin (plan (z) - sh, K['footMax'], 0.3), 1e-6)
	flat = smin (kc, (bk - x) * ramp (z, K['sideZ'][0], K['sideZ'][1], K['sideTan'][0], K['sideTan'][1]), K['sideK'])
	# (under the nose the keel is a lens like the top, so the chine runs to the tip)
	w = sstep ((z - K['lensZ'][0]) / (K['lensZ'][1] - K['lensZ'][0]))
	return flat * (1.0 - w) + kc * lens (x / bk, K['lensP']) * w

def bottom (x, z):
	x = np.asarray (x, float); z = np.asarray (z, float)
	d = smax (wing_t (x, z), keel_d (x, z), ramp (z, B['blendZ'][0], B['blendZ'][1], K['blendK'][0], K['blendK'][1]))
	d = smax (d, pod_t (x, z, -1.0), PD['blendK'])
	return YLE - edge_g (x, z) * d

def top1 (x, z): return float (top (np.array ([float (x)]), np.array ([float (z)]))[0])
def bottom1 (x, z): return float (bottom (np.array ([float (x)]), np.array ([float (z)]))[0])


def stations ():
	"""the rings' z from the nose tip to the trailing edge: every break of B['rings'] is a ring"""
	zs = [ZT - t for t in B['tipRings']]
	for z1, step in B['rings']:
		z0 = zs[-1]
		n = max (1, int (round ((z0 - z1) / step)))
		zs += [z0 + (z1 - z0) * (i + 1) / n for i in range (n)]
	return [round (z, 6) for z in zs]
