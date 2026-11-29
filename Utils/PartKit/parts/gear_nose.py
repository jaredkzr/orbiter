# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Nose wheel gear: a retractable wheel on an oleo strut, surface-mounted
under a hull (the mount plane's +y is down, +z the host's nose). The main
wheel gear (gear_main.py) is built by the same code with stouter numbers.

No well can be cut into a generated hull, so the gear carries its own root:
a tray bolted to the hull (its skirt 3 cm below the mount plane, narrow
enough for a 2 m round) with two ears for the strut's trunnion and two hard
points for the brace. The strut is an oleo: an outer cylinder with the
trunnion lug at its head, a polished piston, a fork straddling one wheel,
torque links between cylinder and fork. A folding drag brace, one two-link
arm each side of the strut, runs forward from a collar on the cylinder to
the tray; down, each arm is straight and locked over centre. The gear
retracts forward: the strut turns about its trunnion (a rotary actuator on
one ear) until the wheel lies against the hull ahead of the tray, and the
arms fold at their knees, the knees swinging out. The wheel stays in the
open when stowed, as on aircraft without wheel doors.

The mechanism: all axes are parallel to x. The strut turns linearly with
the animation state; the upper links' angle about the hard points and the
lower links' angle against the strut follow from the geometry (two circles
meeting at the knee) and are given as rotations over consecutive ranges of
the state (PIECES of them), as the landing leg's braces are.

A baked part: one family sheet a type (gear_nose, gear_main).
"""

import math, os
import numpy as np
import partlib as pl
import kitdefs as kd
import leg as lg
from leg import _rot2, _add, _sub, _mul, _len, _ang, _dir, hull2, circle2, xprism, xcyl, xpin, ybolt

TYPE = {
	'type': 'gear_nose', 'title': 'Nose wheel gear', 'category': 'Ground', 'class': 'hero',
	'surface': 'attach',
	'makes': {
		'touchdown': {'point': 'wheel', 'when': 'anim:deploy >= 1', 'wheel': True, 'nosewheelSteering': True},
		'animation': {'id': 'deploy', 'initial': 1, 'start': 1, 'duration': 6.0, 'sound': 'gear'},
		'action': {'id': 'gear', 'label': 'Landing gear up/down', 'key': 'G', 'do': {'toggle': 'deploy'}, 'event': 'GEAR', 'once': True},
	},
}

REFS = [
	('Orbiter nose landing gear in the hangar (KSC-05pd-0749): strut, torque links, brace, wheels', 'https://images.nasa.gov/details/05pd0749'),
	('Orbiter nose landing gear in the hangar (KSC-05pd-0750): strut, torque links, brace, wheels', 'https://images.nasa.gov/details/05pd0750'),
	('Orbiter nose landing gear in the hangar (KSC-2011-1196): strut, torque links, brace, wheels', 'https://images.nasa.gov/details/KSC-2011-1196'),
	('Orbiter nose landing gear in the hangar (KSC-2011-1198): strut, torque links, brace, wheels', 'https://images.nasa.gov/details/KSC-2011-1198'),
	('Orbiter nose landing gear in the hangar (KSC-2012-4913): strut, torque links, brace, wheels', 'https://images.nasa.gov/details/KSC-2012-4913'),
	('Orbiter nose landing gear in the hangar (KSC-2012-4914): strut, torque links, brace, wheels', 'https://images.nasa.gov/details/KSC-2012-4914'),
]

PIECES = 16
PIN_TOL = 0.005
DOWN = 1.60      # the tyre's contact point below the mount plane [m] (1.40 until the look review: lengthened for the main gear's 0.75 m wheel)

# rw, tw: the wheel's radius and width; ro, rp: outer cylinder and piston; Uy: the trunnion's height off
# the plane; c: the brace collar's distance from the trunnion; H: the brace's hard point (y, z);
# tray: half width, aft and forward ends; mload: the mass the gear carries [kg]
NOSE = dict (rw=0.25, tw=0.16, ro=0.046, rp=0.032, Uy=0.115, c=0.40, H=(0.075, 0.50), xb=0.085, tray=(0.20, -0.24, 0.66), ystow=0.56,
	mload=2000.0, mass=48.0, rule='strut, brace and tray 36 kg + wheel 12 kg', light=False, brake=False, sheet='gear_nose', cw_area=0.16)

def sizes ():
	return [{'id': 'm', 'title': 'Standard', '_p': NOSE}]

ALU, STEEL, CHROME, DARK, RUBBER, PAINT, ALODINE, BRIGHT = lg.ALU, lg.STEEL, lg.CHROME, lg.DARK, lg.RUBBER, lg.PAINT, lg.ALODINE, lg.BRIGHT
TYRE = pl.zone ('base_rubber', (0.55, 0.55, 0.56), 'tyre', rough=0.1)
HUB = pl.zone ('base_metal', (0.88, 0.89, 0.91), 'hub', rough=-0.1)
LAMP = pl.zone ('base_metal', (0.96, 0.97, 1.0), 'lamp', rough=-0.6, metal=1.0, bump=0.0)

def P3 (x, q): return (x, q[0], q[1])

def knee (H, C, a, b):
	"""where two links (a from H, b from C) meet: the meeting point further from the host (larger y)"""
	d = _len (_sub (C, H))
	d = min (d, a + b - 1e-9)
	x = (a * a - b * b + d * d) / (2 * d)
	h = math.sqrt (max (a * a - x * x, 0.0))
	u = _mul (_sub (C, H), 1.0 / d)
	nrm = (-u[1], u[0])
	k1, k2 = _add (H, _add (_mul (u, x), _mul (nrm, h))), _add (H, _add (_mul (u, x), _mul (nrm, -h)))
	return k1 if k1[0] >= k2[0] else k2

def wheel (rw, tw, x0):
	"""a tyre and its hub about the x axis through the origin's (y, z), centred at x0: (tyre, hub)"""
	s = tw / 2
	rh = 0.56 * rw
	prof = [(rh, -s * 0.78), (rh + 0.02, -s * 0.92), (0.80 * rw, -s), (0.93 * rw, -s * 0.90), (0.985 * rw, -s * 0.66), (rw, -s * 0.50),
		(rw, -s * 0.36), (rw - 0.007, -s * 0.33), (rw - 0.007, -s * 0.25), (rw, -s * 0.22), (rw, s * 0.22), (rw - 0.007, s * 0.25), (rw - 0.007, s * 0.33), (rw, s * 0.36),
		(rw, s * 0.50), (0.985 * rw, s * 0.66), (0.93 * rw, s * 0.90), (0.80 * rw, s), (rh + 0.02, s * 0.92), (rh, s * 0.78)]
	tyre = pl.lathe (prof, 40, sectors=2, dens=0.8)
	hp = [(rh, s * 0.78), (rh, s * 0.60), (rh * 0.86, s * 0.50), (rh * 0.40, s * 0.50), (rh * 0.34, s * 0.72), (rh * 0.20, s * 0.72), (rh * 0.20, s * 0.95), (0.0, s * 0.95)]
	hub = pl.join (pl.lathe (hp, 28), pl.lathe ([(r, -zz) for r, zz in reversed (hp)], 28))
	bolts = pl.join (pl.bolts_on_circle (rh * 0.62, 8, s * 0.50, r=0.009, h=0.006), pl.bolts_on_circle (rh * 0.62, 8, -s * 0.50, r=0.009, h=0.006, down=True))
	out = []
	for b in (tyre, hub, bolts):
		pl.rot (b, 'y', 90)
		out.append (pl.move (b, (x0, 0, 0)))
	return out

def build_gear (part, p):
	g = lambda key: p[key]
	rw, tw, ro, rp, Uy, c = g ('rw'), g ('tw'), g ('ro'), g ('rp'), g ('Uy'), g ('c')
	f = ro / 0.046
	m = lambda v: v * f
	hw, za, zb_ = g ('tray')
	xb = g ('xb')
	U = (Uy, 0.0)
	A = (DOWN - rw, 0.0)                    # the axle, deployed
	L = A[0] - U[0]
	th1 = 0.0                               # the strut hangs straight down
	th0 = math.acos ((rw + 0.035 - U[0]) / L)   # stowed: the tyre 3.5 cm off the plane
	H = g ('H')
	zl = ro + m (0.030)                     # the collar's pins sit ahead of the cylinder's axis
	C1 = (U[0] + c, zl)
	Lb = _len (_sub (C1, H))
	a = b = Lb / 2
	def th (s): return th0 + (th1 - th0) * s
	def Cs (s): return _add (U, _rot2 (_sub (C1, U), th (s)))
	def As (s): return _add (U, _rot2 (_sub (A, U), th (s)))
	def K (s): return knee (H, Cs (s), a, b) if s < 1.0 else _add (H, _mul (_sub (C1, H), 0.5))
	def alpha (s): return _ang (_sub (K (s), H))                 # the upper link, about the hard point
	def gamma (s): return _ang (_sub (K (s), Cs (s))) - th (s)    # the lower link, against the strut
	def unwrap (fn):
		vals, out = [fn (i / 400) for i in range (401)], []
		for v in vals:
			if out:
				while v - out[-1] > math.pi: v -= 2 * math.pi
				while v - out[-1] < -math.pi: v += 2 * math.pi
			out.append (v)
		return lambda s: out[int (round (s * 400))]
	alpha_u, gamma_u = unwrap (alpha), unwrap (gamma)
	# knots: uniform in the state, quantised to the table; the last piece ends at the lock
	knots = [round (400 * (i / PIECES) ** 1.0) / 400 for i in range (PIECES + 1)]
	knots = sorted (set (knots + [0.9, 0.95, 0.975, 0.99]))
	def lin (fn, s):
		i = max (j for j in range (len (knots) - 1) if knots[j] <= s) if s < 1.0 else len (knots) - 2
		t = (s - knots[i]) / (knots[i + 1] - knots[i])
		return fn (knots[i]) + (fn (knots[i + 1]) - fn (knots[i])) * t
	worst = 0.0
	for i in range (401):
		s = i / 400
		ku = _add (H, _mul (_dir (lin (alpha_u, s)), a))
		kl = _add (Cs (s), _mul (_dir (lin (gamma_u, s) + th (s)), b))
		worst = max (worst, _len (_sub (ku, kl)))
	assert worst < PIN_TOL, 'the knee\'s two halves part by %.1f mm' % (worst * 1000)
	K1 = K (1.0)
	print ('PARTKIT %s mechanism: strut %.3f m turns %.1f deg; brace %.3f m in two links; knee within %.1f mm over %d pieces; stowed axle at y %.3f z %.3f' % (
		part.mesh, L, math.degrees (th0 - th1), Lb, worst * 1000, len (knots) - 1, As (0)[0], As (0)[1]))

	verts, fixed = {}, []
	def put (bm, mat, label, solid=False, **kw):
		if bm is None: return
		if label == 'base':
			if solid: fixed.append (lg.planes_of (bm))
		else: verts.setdefault (label, []).extend ((q.co.x, q.co.y, q.co.z) for q in bm.verts)
		part.add (bm, mat, label, **kw)
	yt = 0.020
	bolt = m (0.008)

	# ------------------------------------------------------------ the tray and its fittings (fixed)
	zc, zl_ = (za + zb_) / 2, zb_ - za
	put (pl.box (2 * hw + 0.03, 0.036, zl_ + 0.03, (0, -0.012, zc), bevel=0.012), PAINT, 'base', bevel=0.003)
	put (pl.box (2 * hw, yt - 0.004, zl_, (0, (yt + 0.004) / 2, zc), bevel=0.010), PAINT, 'base', solid=True, bevel=0.003)
	for sx in (-1, 1):
		# (a stiffening rail along each edge, lightening pockets between the fittings as bake detail)
		put (pl.box (m (0.024), m (0.022), zl_ - 0.06, (sx * (hw - m (0.03)), yt + m (0.011), zc), bevel=0.004), ALODINE, 'base', bevel=0.002)
	put (pl.join (*[ybolt (sx * (hw - m (0.012)) * 0.0 + sx * (hw - 0.03) * 0.52, za + 0.04 + (zl_ - 0.08) * i / 5, yt, bolt) for sx in (-1, 1) for i in range (6)]), STEEL, 'base', lod=False, high=False)
	# a doubler plate under the fittings (trunnion to brace hard points), its fastener rows; cross stiffeners aft
	put (pl.box (2 * (hw - m (0.055)), 0.004, H[1] + m (0.10) + m (0.19), (0, yt + 0.002, (H[1] + m (0.10) - m (0.19)) / 2), bevel=0.0015), ALODINE, 'base', bevel=0.001)
	put (pl.join (*[ybolt (sx * (hw - m (0.075)), -m (0.16) + (H[1] + m (0.22)) * i / 7, yt + 0.004, bolt * 0.6, washer=False) for sx in (-1, 1) for i in range (8)]), STEEL, 'base', lod=False, high=False)
	for zz in (za + (-m (0.19) - za) * 0.35, za + (-m (0.19) - za) * 0.8):
		put (pl.box (2 * (hw - m (0.05)), m (0.018), m (0.022), (0, yt + m (0.009), zz), bevel=0.003), ALODINE, 'base', bevel=0.002)
	# the trunnion ears, the pin, the rotary actuator and the angle sensor
	lw, ew = ro * 0.95, m (0.026)
	xe = lw + 0.004 + ew / 2
	re = m (0.060)
	ear = hull2 (circle2 (U, re, 28) + [(yt - 0.002, -m (0.15)), (yt - 0.002, m (0.15))])
	for sx in (-1, 1):
		put (xprism (ear, sx * xe - ew / 2, sx * xe + ew / 2), ALODINE, 'base', solid=True, bevel=0.003)
		put (xcyl (sx * (xe + ew / 2 - 0.001), sx * (xe + ew / 2 + m (0.007)), U, re * 0.7, 24), ALODINE, 'base', bevel=0.002)
		put (pl.box (m (0.045), m (0.012), m (0.34), (sx * (xe + ew / 2 + m (0.02)), yt + m (0.006), 0), bevel=0.003), ALODINE, 'base', bevel=0.002)
		put (pl.join (*[ybolt (sx * (xe + ew / 2 + m (0.022)), dz * m (0.14), yt + m (0.012), bolt) for dz in (-1, -0.36, 0.36, 1)]), STEEL, 'base', lod=False, high=False)
	xo = xe + ew / 2 + m (0.007)
	rpin = m (0.022)
	put (xpin (-xo - m (0.010), xo + m (0.004), U, rpin), STEEL, 'base', lod=False)
	ract = m (0.050)
	xa0, xa1 = xo + 0.002, xo + m (0.115)
	la = xa1 - xa0
	act = pl.lathe ([(ract * 0.5, 0), (ract * 1.2, 0.0), (ract * 1.2, la * 0.10), (ract, la * 0.12), (ract, la * 0.62), (ract * 1.1, la * 0.62), (ract * 1.1, la * 0.74),
		(ract * 0.86, la * 0.76), (ract * 0.86, la - 0.006), (ract * 0.78, la), (0, la)], 28)
	put (pl.move (pl.rot (act, 'y', 90), (xa0, U[0], U[1])), DARK, 'base', solid=True, bevel=0.002)
	sen = pl.lathe ([(ract * 0.62, 0), (ract * 0.62, m (0.03)), (ract * 0.45, m (0.038)), (0, m (0.038))], 18)
	put (pl.move (pl.rot (sen, 'y', -90), (-xo - m (0.010), U[0], U[1])), DARK, 'base', bevel=0.002)
	# the brace's two hard points: a lug each on a foot, its pin
	lt_ = m (0.022)
	rl = m (0.034)
	for sx in (-1, 1):
		lug = hull2 (circle2 (H, rl, 20) + [(yt - 0.002, H[1] - m (0.07)), (yt - 0.002, H[1] + m (0.07))])
		put (xprism (lug, sx * xb - lt_ / 2, sx * xb + lt_ / 2), ALODINE, 'base', solid=True, bevel=0.003)
		put (pl.box (m (0.07), m (0.012), m (0.17), (sx * xb, yt + m (0.006), H[1]), bevel=0.003), ALODINE, 'base', bevel=0.002)
		put (xpin (sx * xb - sx * (lt_ / 2 + m (0.034)), sx * xb + sx * (lt_ / 2 + m (0.034)), H, rpin * 0.7), STEEL, 'base', lod=False)
	# the harness: a connector on the tray, cables to the actuator
	cz = za + m (0.07)
	cxn = hw - m (0.07)
	con = pl.lathe ([(m (0.019), 0), (m (0.019), m (0.02)), (m (0.015), m (0.024)), (m (0.015), m (0.04)), (0.0, m (0.04))], 12)
	put (pl.move (pl.rot (con, 'x', -90), (cxn, yt + m (0.012), cz)), ALU, 'base', lod=False, bevel=0.0015)
	put (pl.box (m (0.055), m (0.012), m (0.055), (cxn, yt + m (0.006), cz), bevel=0.002), ALU, 'base', lod=False, bevel=0.0015)
	put (pl.tube ([(cxn, yt + m (0.05), cz), (cxn, yt + m (0.08), cz), (cxn, yt + m (0.08), -m (0.10)), ((xa0 + xa1) / 2, U[0] - ract * 0.5, -m (0.10)), ((xa0 + xa1) / 2, U[0] - ract * 0.5, -ract * 0.6)],
		0.0045, n=8, bend=m (0.03)), RUBBER, 'base', lod=False)
	# a hydraulic manifold block at the tray's aft end with two lines forward to the ears
	put (pl.box (m (0.10), m (0.045), m (0.07), (-hw + m (0.09), yt + m (0.022), cz), bevel=0.004), ALU, 'base', bevel=0.002)
	for dx in (-0.012, 0.012):
		put (pl.tube ([(-hw + m (0.09) + dx, yt + m (0.03), cz + m (0.035)), (-hw + m (0.09) + dx, yt + m (0.03), -m (0.19)), (-xe - m (0.03) + dx, yt + m (0.03), -m (0.17))], 0.004, n=6, bend=m (0.02)), STEEL, 'base', lod=False)

	# ------------------------------------------------------------ the strut (turns about the trunnion): built
	# hanging straight down, t the distance from the trunnion
	st = {}
	def S (bm, mat): st.setdefault (mat, []).append (bm)
	def down (bm, x=0.0, z=0.0): return pl.along (bm, (x, U[0], z), (x, U[0] + 1.0, z))      # (a shape built along +z, laid along the strut)
	tf = L - rw - m (0.035)                 # the fork's crown: above the tyre
	tg = 0.72 * tf                          # the gland
	S (xprism (hull2 (circle2 (U, m (0.052), 24) + [(U[0] + 0.13, -ro * 0.9), (U[0] + 0.13, ro * 0.9)]), -lw, lw), ALODINE)
	S (down (pl.lathe ([(ro * 1.12, 0.10), (ro * 1.12, 0.135), (ro, 0.15), (ro, tg - m (0.07))], 24, caps=(True, False), dens=0.8)), PAINT)
	# the brace's collar: a clamped ring carrying a pin each side, ahead of the axis
	S (down (pl.lathe ([(ro + 0.001, c - m (0.04)), (ro + m (0.016), c - m (0.034)), (ro + m (0.016), c + m (0.034)), (ro + 0.001, c + m (0.04))], 24)), ALU)
	for sx in (-1, 1):
		S (xprism (hull2 (circle2 (C1, m (0.030), 16) + [(C1[0] - m (0.035), ro * 0.5), (C1[0] + m (0.035), ro * 0.5)]), sx * (xb - m (0.012)) - sx * m (0.034), sx * (xb - m (0.012)) - sx * m (0.012)), ALU)
	S (xpin (-xb - m (0.030), xb + m (0.030), C1, rpin * 0.7), STEEL)
	# the gland, the piston, the fork
	S (down (pl.lathe ([(ro, tg - m (0.075)), (ro + m (0.010), tg - m (0.07)), (ro + m (0.010), tg - m (0.018)), (rp + m (0.008), tg - m (0.004)), (rp + m (0.003), tg)], 24)), ALU)
	S (down (pl.lathe ([(ro + m (0.0105), tg - m (0.06)), (ro + m (0.017), tg - m (0.056)), (ro + m (0.017), tg - m (0.03)), (ro + m (0.0105), tg - m (0.026))], 12)), STEEL)
	S (down (pl.lathe ([(rp, tg), (rp, tf - m (0.02))], 24, dens=0.5)), CHROME)
	xf = tw / 2 + m (0.030)                 # the fork's prongs, their middle
	pt_ = m (0.024)
	S (pl.box (2 * xf + pt_, m (0.075), 2 * rp + m (0.05), (0, U[0] + tf + m (0.012), 0), bevel=m (0.012)), ALU)
	S (down (pl.lathe ([(rp + m (0.012), tf - m (0.05)), (rp + m (0.018), tf - m (0.03)), (rp + m (0.018), tf - m (0.02))], 20)), ALU)
	prong = hull2 (circle2 (A, m (0.046), 20) + [(U[0] + tf - m (0.01), -rp - m (0.012)), (U[0] + tf - m (0.01), rp + m (0.012))])
	for sx in (-1, 1):
		S (xprism (prong, sx * xf - pt_ / 2, sx * xf + pt_ / 2), ALU)
	S (xpin (-xf - pt_ / 2 - m (0.012), xf + pt_ / 2 + m (0.012), A, m (0.020)), STEEL)
	# torque links behind the strut (ahead they would meet the hull when the gear is up): from a lug under the gland to the fork's crown, hinged at their apex
	q0, q1, qa = (U[0] + tg - m (0.10), -ro - m (0.012)), (U[0] + tf - m (0.005), -rp - m (0.045)), (U[0] + (tg + tf) / 2 - m (0.05), -ro - m (0.12) - 0.25 * (tf - tg))
	for (pa, pb), xw_ in (((q0, qa), m (0.034)), ((qa, q1), m (0.022))):
		S (xprism (hull2 (circle2 (pa, m (0.022), 12) + circle2 (pb, m (0.020), 12)), -xw_, xw_), BRIGHT)
	for q in (q0, q1, qa): S (xpin (-m (0.045), m (0.045), q, m (0.009)), STEEL)
	S (xprism (hull2 (circle2 (q0, m (0.026), 12) + [(q0[0] - m (0.03), -ro * 0.6), (q0[0] + m (0.03), -ro * 0.6)]), -m (0.016), m (0.016)), ALU)
	# a brake / hydraulic line down the strut's back, clipped; the charge valve
	S (pl.tube ([(ro + m (0.012), U[0] + 0.16, -m (0.01)), (ro + m (0.012), U[0] + tg - m (0.09), -m (0.01)), (rp + m (0.03), U[0] + tg + m (0.03), -m (0.01)), (rp + m (0.03), U[0] + tf - m (0.02), -m (0.01)), (xf * 0.7, U[0] + tf + m (0.03), -m (0.01))],
		0.0045, n=6, bend=m (0.03), dens=0.5), RUBBER)
	for t_ in ((0.15 + c - m (0.04)) / 2,):
		S (down (pl.lathe ([(ro + 0.001, t_ - m (0.012)), (ro + m (0.005), t_ - m (0.010)), (ro + m (0.005), t_ + m (0.010)), (ro + 0.001, t_ + m (0.012))], 24)), STEEL)
	S (pl.rod ((-ro + 0.004, U[0] + tg - m (0.11), 0), (-ro - m (0.03), U[0] + tg - m (0.11), 0), m (0.009), n=8), STEEL)
	if g ('light'):
		# a taxi light on a bracket ahead of the cylinder (not fitted: ahead of the strut it meets the hull when the gear is up)
		yl = U[0] + 0.19 * L
		S (pl.box (m (0.03), m (0.03), m (0.06), (0, yl, ro + m (0.025)), bevel=0.003), ALU)
		lamp = pl.lathe ([(m (0.030), 0.0), (m (0.044), m (0.03)), (m (0.044), m (0.05)), (m (0.040), m (0.052))], 18)
		S (pl.along (lamp, (0, yl, ro + m (0.04)), (0, yl + 0.26, ro + 1.0)), DARK)
		lens = pl.lathe ([(0.0, m (0.047)), (m (0.040), m (0.047))], 18, flip=True)
		S (pl.along (lens, (0, yl, ro + m (0.04)), (0, yl + 0.26, ro + 1.0)), LAMP)
	# the wheel
	tyre, hub, hb = wheel (rw, tw, 0.0)
	for wb in (tyre, hub, hb): pl.move (wb, (0, A[0], A[1]))
	S (tyre, TYRE); S (hub, HUB); S (hb, STEEL)
	if g ('brake'):
		# the brake: a caliper on the fork's inner prong, gripping a disc beside the hub
		S (xcyl (-tw / 2 - m (0.004), -tw / 2 + m (0.006), A, 0.50 * rw, 28), STEEL)
		S (pl.box (m (0.05), m (0.13), m (0.09), (-tw / 2 - m (0.002), A[0] - 0.40 * rw, -m (0.06)), bevel=0.006), DARK)
	for mat, bms in st.items ():
		put (pl.join (*bms), mat, 'strut', bevel=0.0025 if mat in (ALU, ALODINE, DARK, BRIGHT, HUB) else 0.0, smooth=40)

	# ------------------------------------------------------------ the brace: an arm each side, two links each
	lk = m (0.016)                           # a link's thickness
	rk = m (0.024)
	def link (pa, pb, x, w0, w1):
		return xprism (hull2 (circle2 (pa, w0, 14) + circle2 (pb, w1, 14)), x - lk / 2, x + lk / 2)
	up, lo = [], []
	for sx in (-1, 1):
		up.append (link (H, K1, sx * (xb + lt_ / 2 + lk / 2 + 0.003), rk, rk * 0.9))
		up.append (link (H, K1, sx * (xb - lt_ / 2 - lk / 2 - 0.003), rk, rk * 0.9))
		lo.append (link (K1, C1, sx * xb, rk * 0.9, rk))
		up.append (xpin (sx * xb - sx * (lt_ / 2 + lk + m (0.014)), sx * xb + sx * (lt_ / 2 + lk + m (0.014)), K1, rpin * 0.6))
		# (the downlock: a stop on the upper link that the lower one bears on, past centre)
		ux = _mul (_sub (K1, H), 1.0 / a); nx = (ux[1], -ux[0])
		up.append (pl.box (lt_ + 2 * lk + 0.006, m (0.016), m (0.03), P3 (sx * xb, _add (K1, _add (_mul (ux, -m (0.05)), _mul (nx, rk * 0.9 + m (0.008))))), bevel=0.003))
	put (pl.join (*up), BRIGHT, 'brace_upper', bevel=0.002, smooth=40)
	put (pl.join (*lo), ALU, 'brace_lower', bevel=0.002, smooth=40)

	# ------------------------------------------------------------ the poses checked on the model's points
	V_ = {lab: np.array (vs) for lab, vs in verts.items ()}
	def turn (Pts, cc, ang):
		y, z = Pts[:, 1] - cc[0], Pts[:, 2] - cc[1]
		return np.stack ([Pts[:, 0], cc[0] + y * math.cos (ang) - z * math.sin (ang), cc[1] + y * math.sin (ang) + z * math.cos (ang)], 1)
	def posed (s):
		out = {'strut': turn (V_['strut'], U, th (s) - th1)}
		out['brace_upper'] = turn (V_['brace_upper'], H, lin (alpha_u, s) - alpha_u (1.0))
		out['brace_lower'] = turn (turn (V_['brace_lower'], C1, lin (gamma_u, s) - gamma_u (1.0)), U, th (s) - th1)
		return out
	hi = max (float (vs[:, 1].max ()) for vs in posed (0.0).values ())
	print ('PARTKIT %s stowed: stands %.3f m off the plane' % (part.mesh, hi))
	assert hi < g ('ystow'), 'stowed: standing too far off the host (%.3f)' % hi
	for s in [i / 40 for i in range (41)]:
		ps = posed (s)
		for lab, vs in ps.items ():
			assert float (vs[:, 1].min ()) > 0.022, 'state %.3f: %s passes through the tray (y %.3f)' % (s, lab, float (vs[:, 1].min ()))
			for pln in fixed:
				ins = (vs @ pln[:, :3].T - pln[:, 3] < -0.002).all (axis=1)
				assert not ins.any (), 'state %.3f: %s passes through a fixed fitting' % (s, lab)
		# (the knee clear of the wheel)
		assert _len (_sub (K (s) if s < 1 else K1, As (s))) > rw + 0.02 or abs (xb) - lk > tw / 2 + 0.01, 'state %.3f: the knee meets the wheel' % s

	if not os.environ.get ('GEAR_NOBAKE'): pl.bake (part, g ('sheet'), 1024, pl._work)
	part.hull_exempt = True
	part.node ('mount', 'mount', (0, 0, 0), (0, -1, 0), 0.4, up=(0, 0, 1))
	part.touchdown ('wheel', (0, DOWN, A[1]))
	part.pivot ('deploy', 'strut', ['strut'], (0, U[0], U[1]), (1, 0, 0), angle=math.degrees (th1 - th0), range_=(0.0, 1.0))
	n = len (knots) - 1
	for i in range (n):
		part.pivot ('deploy', 'upper%02d' % i, ['brace_upper'], (0, H[0], H[1]), (1, 0, 0), angle=math.degrees (alpha_u (knots[i + 1]) - alpha_u (knots[i])), range_=(knots[i], knots[i + 1]))
		part.pivot ('deploy', 'lower%02d' % i, ['brace_lower'] if i == n - 1 else [], (0, C1[0], C1[1]), (1, 0, 0), angle=math.degrees (gamma_u (knots[i + 1]) - gamma_u (knots[i])),
			range_=(knots[i], knots[i + 1]), parent='strut' if i == 0 else 'lower%02d' % (i - 1))

	# collision shapes (deployed): tray with its fittings, strut, wheel
	part.hull ([(sx * (hw + 0.015), yy, zz) for sx in (-1, 1) for yy in (-0.03, yt) for zz in (za - 0.015, zb_ + 0.015)])
	part.hull ([(sx * ro, U[0] + t_, dz * ro) for sx in (-1, 1) for dz in (-1, 1) for t_ in (0.0, tf)])
	part.hull ([(sx * tw / 2, A[0] + rw * math.cos (2 * math.pi * i / 12), A[1] + rw * math.sin (2 * math.pi * i / 12)) for sx in (-1, 1) for i in range (12)])

	ml = g ('mload')
	stiff = ml * 9.81 / 0.05
	damp = 0.8 * 2.0 * math.sqrt (stiff * ml)
	d = {
		'mass': g ('mass'), 'massRule': g ('rule'),
		'cg': [0, pl.rnd (U[0] + 0.55 * L, 2), 0.0], 'inertia': 'auto',
		'drag': {'cw': 0.8, 'area': g ('cw_area')},
		'structure': {'loadFactor': 6},
		'touchdownSpec': {'stiffness': float ('%.3g' % stiff), 'damping': float ('%.3g' % damp), 'mu': 0.8, 'muLng': 0.03},
		'reach': {'out': 0.0, 'down': DOWN},
		'showGround': 'y',      # (pictures show it hanging under a hull, its wheel on the ground)
		'wheel': {'radius': rw, 'width': tw, 'axle': [0, pl.rnd (A[0], 4), pl.rnd (A[1], 4)]},
		'mechanism': {'strutLength': pl.rnd (L, 4), 'turnDeg': pl.rnd (math.degrees (th0 - th1), 2), 'braceLength': pl.rnd (Lb, 4), 'pieces': n, 'pinWithin': pl.rnd (worst, 4),
			'stowedHeight': pl.rnd (hi, 3), 'retracts': 'forward'},
	}
	return d

def build (part, sz, look):
	return build_gear (part, sz['_p'])
