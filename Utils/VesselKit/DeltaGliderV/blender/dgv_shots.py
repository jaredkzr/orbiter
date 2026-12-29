#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Review pictures of the DG-V in the game (the Vulkan client, offscreen): the same cameras every time, so
two states of the hull can be laid side by side.

    out/assetvenv/bin/python dgv_shots.py <out dir> [set,...] [--build <build tree>] [--only name,...]

Sets (default: all by day): `night` (the pad, lamps on), `dark` (in the Earth's shadow, just after a burn), `pad` (on the Cape's pad, gear down: the whole ship from named sides), `close` (the
same scene, close-ups from a free camera: eye and target in the ship's own metres), `open` (every door
open, whole ship and close-ups), `orbit` and `below` (in low orbit, gear up: the sun on the upper side, and on the heat shield). One Orbiter run per
set, under the Orbiter lock (Utils/PartKit/partshow.py); never start two at once.

`sheet (out, pairs)` lays before/after pictures side by side."""

import math, os, subprocess, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..'))
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'PartKit'))
import partshow as ps

CLS = 'DeltaGliderV'
LNG, LAT, HEADING = -80.6756450, 28.5225700, 153.89          # where partshow stands the ship
GROUND = -2.84                                               # the ground in the ship's frame, gear down, full tanks on the struts [m]
R_EARTH = 6371010.0
OPEN = ['GEAR 1 1', 'NOSECONE 1 1', 'HATCH 1 1', 'RCOVER 1 1', 'RADIATOR 1 1', 'AIRBRAKE 1 1', 'BAY 1 1', 'HOVERDOOR 1 1']

# the whole ship: name: (distance in ship sizes, phi (0: from behind, 180: from ahead), elevation, field of view)
WHOLE = {
	'front34': (0.92, 215, 14, 40), 'side': (0.92, 270, 4, 40), 'rear34': (0.95, 35, 18, 40), 'above': (1.05, 200, 62, 40),
	'front': (0.85, 180, 6, 40), 'rear': (0.85, 0, 10, 40), 'front34s': (0.92, 150, 9, 40), 'rear34s': (0.95, 325, 24, 40),
}
# close-ups: name: (eye, target, field of view), ship frame (x right, y up, z forward), metres
CLOSE = {
	'nose':        ((-3.2, 0.9, 12.6), (0.0, -0.3, 8.6), 32),
	'windscreen':  ((-2.6, 2.6, 9.6), (0.0, 1.0, 6.4), 30),
	'cabin_side':  ((-5.0, 1.6, 6.2), (-1.0, 0.9, 5.0), 26),
	'wing_root':   ((-6.5, 2.2, 4.5), (-3.0, -0.2, 0.5), 34),
	'leading_edge': ((-8.5, 0.2, 2.5), (-5.0, -0.5, -1.5), 30),
	'nacelle':     ((-5.2, 2.4, -2.0), (-1.9, 0.3, -5.6), 34),
	'bells':       ((-3.4, 1.3, -11.6), (0.0, -0.1, -7.6), 34),
	'tail_rcs':    ((-5.6, 0.9, -7.3), (-2.7, 0.05, -6.0), 22),
	'fin':         ((-12.5, 1.5, -8.5), (-8.6, 0.6, -5.5), 30),
	'trailing':    ((-6.2, 0.9, -9.6), (-4.6, -0.5, -6.4), 30),
	'gear_main':   ((-6.4, -2.1, 2.6), (-3.0, -1.8, -0.6), 30),
	'gear_nose':   ((-3.0, -2.1, 9.8), (0.0, -1.8, 7.0), 30),
	'belly':       ((-5.5, -2.1, 6.5), (0.0, -1.2, 2.0), 40),
	'deck':        ((-3.6, 4.2, 1.5), (0.0, 1.3, -1.5), 36),
	# the machinery, from 1 to 2 m (gear down, the doors shut)
	'd_gear_main':  ((-4.1, -1.75, 0.45), (-3.0, -2.0, -0.6), 44),
	'd_gear_main_in': ((-1.9, -2.0, 0.5), (-3.0, -1.9, -0.6), 46),
	'd_wheel':      ((-4.3, -2.45, 0.0), (-3.15, -2.68, -0.6), 30),
	'd_gear_nose':  ((-1.05, -1.75, 8.1), (0.0, -1.95, 7.0), 46),
	'd_gear_nose_aft': ((-1.0, -1.9, 5.7), (0.0, -1.7, 6.9), 48),
	'd_well_main':  ((-1.6, -2.35, 0.2), (-2.5, -0.7, -0.62), 52),
	'd_well_nose':  ((-0.45, -2.4, 4.6), (0.0, -0.6, 6.2), 54),
	'd_bell_rim':   ((-2.9, 0.55, -9.7), (-2.0, 0.15, -8.0), 42),
	'd_throat':     ((-1.9, -0.05, -10.2), (-1.9, -0.05, -7.2), 30), 'd_throat2': ((-2.05, 0.10, -8.75), (-1.9, -0.05, -7.2), 36),
	'd_elevon_under': ((-6.3, -1.7, -7.7), (-6.0, -0.55, -6.1), 40),
	'd_bell_side':  ((-3.6, 0.7, -8.5), (-2.2, 0.1, -7.5), 42),
	'd_rcs':        ((-3.6, 0.9, -6.7), (-2.69, 0.06, -6.0), 22),
	'd_rcs_nose':   ((-1.0, 1.5, 9.2), (-0.35, 0.35, 8.1), 32),
	'd_elevon':     ((-6.6, 0.45, -7.1), (-6.0, -0.5, -6.05), 40),
	'd_rudder':     ((-10.0, 1.5, -7.6), (-8.75, 1.1, -6.9), 40),
	'd_cabin':      ((-1.5, 2.5, 8.0), (-0.1, 1.0, 6.3), 32),
	'd_flood':      ((-3.9, 1.2, 1.0), (-1.7, 0.75, 0.0), 30),
	# the finish, close by
	't_reg':        ((-10.5, 0.75, -6.55), (-8.55, 0.54, -6.28), 32),
	't_panel':      ((-1.55, 2.15, 0.9), (-1.0, 1.2, 0.35), 40),
	't_wing':       ((-4.6, 0.55, -2.2), (-4.3, -0.42, -2.6), 42),
	't_tile':       ((-3.0, -1.9, 1.7), (-2.6, -0.75, 1.3), 48),
	't_tile_side':  ((-2.7, 0.1, 7.6), (-1.35, -0.25, 7.0), 40),
	't_console':    ((0.0, 1.05, 5.15), (0.0, 0.42, 6.35), 62),
	't_cabin':      ((-0.75, 1.75, 7.9), (0.05, 0.95, 6.0), 30),
}
CLOSE_OPEN = {
	'open_nose':   ((-3.4, 1.0, 13.4), (0.0, -0.4, 9.2), 32),
	'open_bay':    ((-4.2, 4.4, 2.6), (0.0, 0.6, 0.2), 36),
	'open_rad':    ((-3.6, 3.4, -9.4), (0.0, 1.0, -4.8), 34),
	'open_brakes': ((-6.6, 1.3, -9.6), (-3.8, -0.5, -6.4), 30),
	'open_hover':  ((-4.6, -2.3, 6.6), (0.0, -1.3, 4.2), 30),
	'open_retro':  ((-2.6, -1.6, 10.4), (-0.84, -0.8, 7.9), 24),
	# the machinery, from 1 to 2 m
	'd_bay_hinge':  ((-0.1, 2.6, 2.2), (-1.25, 1.1, 1.2), 44),
	'd_bay_inside': ((0.7, 2.3, 2.7), (-0.6, 0.2, 0.4), 52),
	'd_rad_hinge':  ((-0.9, 2.3, -2.4), (-0.05, 1.05, -3.6), 40),
	'd_rad_under':  ((-2.6, 1.0, -4.2), (-0.5, 1.0, -4.9), 44),
	'd_dock_face':  ((-0.55, 0.05, 11.7), (0.0, -0.4, 9.9), 42),
	'd_dock_collar': ((-1.9, 0.2, 9.9), (-0.3, -0.4, 9.0), 46),
	'd_nose_hinge': ((-1.6, 0.35, 10.0), (-0.8, -0.4, 8.8), 36), 'd_nose_hinge2': ((-1.5, 1.2, 9.9), (-0.85, -0.45, 8.8), 36),
	'd_brake':      ((-4.4, 0.15, -7.4), (-3.7, -0.45, -6.1), 40),
	'd_hover':      ((-0.75, -2.4, 5.2), (0.0, -1.1, 4.2), 50), 'd_hover2': ((0.0, -2.6, 3.1), (0.0, -1.1, 4.2), 50),
	'd_rad_low': ((-3.0, 0.9, -2.2), (-1.0, 1.5, -4.2), 40),
	'd_retro':      ((-1.35, -1.25, 9.0), (-0.75, -0.75, 7.95), 32),
	'd_hatch':      ((-0.9, 2.9, 5.9), (0.0, 1.7, 4.7), 40),
}
# at night on the pad, the lamps on; and in the shadow in orbit, the engines just shut down (their throats still hot)
NIGHT = {'n_front': (1.0, 215, 12, 40), 'n_rear': (1.0, 35, 22, 40), 'n_nose': (0.45, 205, 2, 40)}
NIGHT_CLOSE = {'n_gear': ((-4.1, -1.75, 0.45), (-3.0, -2.0, -0.6), 44), 'n_cabin': ((-0.75, 1.75, 7.9), (0.05, 0.95, 6.0), 30), 'n_console': ((0.0, 1.05, 5.15), (0.0, 0.42, 6.35), 62), 'n_well': ((-1.6, -2.35, 0.2), (-2.5, -0.7, -0.62), 52)}
LAMPS_ON = "local v=vessel.get_focusinterface(); for _,l in ipairs({'lt_land','lt_dock','lt_flood','lt_bay','lt_well','lt_cabin'}) do pcall(function() v:set_channel('sys:ctrl:'..l,1) end) end; "
BURN = "local v=vessel.get_focusinterface(); oapi.set_tacc(%d); v:set_thrustergrouplevel(THGROUP.MAIN,%d); "
# in orbit (camera locked to the ship): distance, phi, elevation, fov. Two attitudes: the sun on the upper
# side (the Earth behind), and the sun on the heat shield
CLOSED = ['NOSECONE 0 0', 'HATCH 0 0', 'RCOVER 0 0', 'RADIATOR 0 0', 'AIRBRAKE 0 0', 'BAY 0 0', 'HOVERDOOR 0 0']
ORBIT = {
	'orbit_front34': (0.92, 215, 18, 40), 'orbit_rear34': (0.95, 35, 20, 40), 'orbit_above': (1.05, 200, 62, 40), 'orbit_side': (0.92, 262, 6, 40),
	'orbit_nose': (0.42, 200, 12, 40),
}
ORBIT_BELOW = {'orbit_below': (0.95, 205, -40, 40), 'orbit_below_aft': (0.95, 30, -35, 40), 'orbit_below_side': (0.8, 250, -18, 40)}
GEAR_HALF = {'gear_half': (0.42, 215, -28, 34), 'gear_half_well': (0.34, 200, -62, 30), 'gear_half_aft': (0.42, 330, -30, 34)}          # (in orbit, the legs on their way: they go on moving while the scene loads)
# (every door open, seen from below: the hover engines, just lit, hold their doors open for 5 s more)
OPEN_BELOW = {'under_all': (0.9, 205, -45, 40), 'under_hover': (0.40, 200, -70, 34), 'under_aft': (0.40, 330, -35, 40), 'under_side': (0.40, 262, -20, 40)}
HOVER_KICK = 'vessel.get_focusinterface():set_thrustergrouplevel(THGROUP.HOVER,%s); '
ORBIT_AT = {'orbit': ('280', '180 0 0'), 'below': ('280', '0 90 0')}

SCN_ORBIT = '''BEGIN_ENVIRONMENT
  System Sol
  Date MJD %(mjd)s
END_ENVIRONMENT

BEGIN_FOCUS
  Ship Kit
END_FOCUS

BEGIN_CAMERA
  TARGET Kit
  MODE Extern
  POS %(dist).4f %(phi).2f %(tht).2f
  TRACKMODE Locked
  FOV %(fov).2f
END_CAMERA

BEGIN_SHIPS
Kit:%(cls)s
  STATUS Orbiting Earth
  ELEMENTS 6771000.0 0.00000 51.6 30.0 0.0 %(anom)s 51982.6685767396
  AROT %(arot)s
  PRPLEVEL 0:1.000 1:1.000
  GEAR 0.0000 0
%(lines)sEND
END_SHIPS
'''

def ground_cam (eye, target, fov):
	"""the Lua statement that puts the free ground camera at `eye` looking at `target` (ship frame, on the pad)"""
	h = math.radians (HEADING)
	def enu (p): return (p[2] * math.sin (h) + p[0] * math.cos (h), p[2] * math.cos (h) - p[0] * math.sin (h), p[1] - GROUND)
	e, n, u = enu (eye)
	lat = round (LAT + math.degrees (n / R_EARTH), 6)                     # (the call passes six decimals: about 0.1 m)
	lng = round (LNG + math.degrees (e / (R_EARTH * math.cos (math.radians (LAT)))), 6)
	alt = max (0.3, round (u, 3))
	# (aim from where the camera really stands)
	e = math.radians (lng - LNG) * R_EARTH * math.cos (math.radians (LAT)); n = math.radians (lat - LAT) * R_EARTH
	te, tn, tu = enu (target)
	d = (te - e, tn - n, tu - alt); L = math.sqrt (sum (c * c for c in d))
	phi = math.atan2 (d[1], d[0]); tht = math.asin (d[2] / L)
	return ("oapi.set_cameramode({mode='ground', ref='Earth', lng=%.6f, lat=%.6f, alt=%.3f, phi=%.6f, tht=%.6f}); oapi.set_cameraaperture(%.5f)"
	        % (lng, lat, alt, phi, tht, math.radians (fov / 2)))

def run (build, out, tag, scn, steps, frame=200):
	"""one Orbiter run: steps = [(picture name, Lua statement or None)]"""
	os.makedirs (out, exist_ok=True)
	sp = os.path.join (out, '_%s.scn' % tag)
	open (sp, 'w').write (scn)
	inp = os.path.join (out, '_%s.input' % tag)
	pngs = []
	with open (inp, 'w') as f:
		f.write ('wait %d\n' % frame)
		for name, lua in steps:
			png = os.path.join (out, name + '.png')
			if os.path.exists (png): os.remove (png)
			pngs.append (png)
			if lua: f.write ('lua %s\nwait 50\n' % lua)
			f.write ('screenshot %s\nwait 3\n' % png)
		f.write ('exit\n')
	env = dict (os.environ, ORBITER_NO_SAVE='1', ORBITER_VK_OFFSCREEN='1', ORBITER_MFD_WINDOWS='0', ORBITER_VK_HIDE_UI='1',
		ORBITER_VK_TEST_INPUT=inp, ORBITER_LOG=os.path.join (out, '_%s.orbiter.log' % tag))
	with open (os.path.join (out, '_%s.log' % tag), 'w') as log:
		# (one Orbiter at a time on this machine: wait for any other, tests' included)
		import time
		while subprocess.call (['pgrep', '-f', '/Orbiter |partshow.py'], stdout=subprocess.DEVNULL) == 0: time.sleep (3)
		rc = subprocess.call (['flock', ps.LOCK, 'timeout', '600', './Orbiter', '-p', 'VulkanClient', '--fixedstep=0.02', '--scenariox=' + sp],
			cwd=build, env=env, stdout=log, stderr=subprocess.STDOUT)
	for p in pngs:
		if not os.path.exists (p): print ('%s: NO PICTURE (exit %d)' % (p, rc))
	return rc

def track (v, mode='Free'):
	d, phi, tht, fov = v
	return ("oapi.set_cameramode({mode='track', trackmode='%s', reldist=%.4f, phi=%.5f, tht=%.5f}); oapi.set_cameraaperture(%.5f)"
	        % (mode, d * 2.0, math.radians (phi), -math.radians (tht), math.radians (fov / 2)))

def pad_scn (lines=()):
	return ps.SCN % dict (mjd='51981.6008401528', dist=2.0, phi=215, tht=14, fov=40, cls=CLS, heading=HEADING, lines=''.join ('  %s\n' % l for l in lines))

def orbit_scn (lines=(), mjd='51982.6685767396', anom='100.0', arot='0 0 0'):
	return SCN_ORBIT % dict (mjd=mjd, dist=2.0, phi=215, tht=14, fov=40, cls=CLS, anom=anom, arot=arot, lines=''.join ('  %s\n' % l for l in lines))

def shoot (out, sets, build, only=None):
	if not ps.mem_ok (): raise SystemExit ('less than 6 GB of memory available: not starting Orbiter')
	pick = lambda d: [(k, v) for k, v in d.items () if not only or k in only]
	for s in sets:
		if s == 'pad': steps = [(k, track (v)) for k, v in pick (WHOLE)]; scn = pad_scn ()
		elif s == 'close': steps = [(k, ground_cam (*v)) for k, v in pick (CLOSE)]; scn = pad_scn ()
		elif s == 'open':
			steps = [('open_' + k, track (v)) for k, v in pick ({k: WHOLE[k] for k in ('front34', 'rear34', 'above')})]
			steps += [(k, ground_cam (*v)) for k, v in pick (CLOSE_OPEN)]; scn = pad_scn (OPEN)
		elif s in ('orbit', 'below'):
			steps = [(k, track (v, 'Locked')) for k, v in pick (ORBIT if s == 'orbit' else ORBIT_BELOW)]
			scn = orbit_scn (CLOSED, anom=ORBIT_AT[s][0], arot=ORBIT_AT[s][1])
		elif s == 'under':
			steps = [('_kick', HOVER_KICK % 0.01), ('_kick2', None), ('_kick3', None)]
			for k, v in pick (OPEN_BELOW): steps += [('_k_' + k, HOVER_KICK % 0.01), (k, HOVER_KICK % 0 + track (v, 'Locked'))]
			scn = orbit_scn (OPEN[1:], anom=ORBIT_AT['below'][0], arot=ORBIT_AT['below'][1]).replace ('GEAR 0.0000 0', 'GEAR 1 1')
		elif s == 'half':
			steps = [('_slow', 'oapi.set_tacc(0.1)')] + [(k, track (v, 'Locked')) for k, v in pick (GEAR_HALF)]
			scn = orbit_scn (CLOSED, anom=ORBIT_AT['below'][0], arot=ORBIT_AT['below'][1]).replace ('GEAR 0.0000 0', 'GEAR 0.0000 1')
		elif s == 'night':
			steps = [(k, LAMPS_ON + track (v)) for k, v in pick (NIGHT)] + [(k, LAMPS_ON + ground_cam (*v)) for k, v in pick (NIGHT_CLOSE)]
			scn = pad_scn ().replace ('51981.6008401528', '51981.1008401528')
		elif s == 'dark':
			cam = lambda v: track (v, 'Locked'); up = (0.45, 5, 3, 34)
			steps = [('_burn1', BURN % (10, 1) + cam (up)), ('_burn2', None), ('_off', BURN % (1, 0))] + [('_w%d' % i, 'local x=0') for i in range (1)]          # (the throat cools in seconds)
			steps += [('h_up', cam (up)), ('h_side', cam ((0.9, 28, 10, 34)))]; scn = orbit_scn (CLOSED, anom='150.0')
		else: raise SystemExit ('unknown set ' + s)
		if steps: run (build, out, s, scn, steps)

def sheet (path, pictures, width=1280, cols=2, crop=None, quality=88):
	"""pictures side by side (cols a row), each scaled to `width`; crop: (x0, y0, x1, y1) as fractions"""
	from PIL import Image
	tiles = []
	for p in pictures:
		im = Image.open (p).convert ('RGB')
		if crop: im = im.crop ((int (crop[0] * im.width), int (crop[1] * im.height), int (crop[2] * im.width), int (crop[3] * im.height)))
		tiles.append (im.resize ((width, int (im.height * width / im.width)), Image.LANCZOS))
	h = max (t.height for t in tiles); rows = (len (tiles) + cols - 1) // cols
	sh = Image.new ('RGB', (width * cols + 4 * (cols - 1), h * rows + 4 * (rows - 1)), (24, 24, 24))
	for i, t in enumerate (tiles): sh.paste (t, ((i % cols) * (width + 4), (i // cols) * (h + 4)))
	sh.save (path, quality=quality)
	return path

if __name__ == '__main__':
	a = sys.argv[1:]
	build = os.path.join (ROOT, 'out', 'build', 'linux-x64-headless-release')
	only = None
	if '--build' in a: i = a.index ('--build'); build = a[i + 1]; del a[i:i + 2]
	if '--only' in a: i = a.index ('--only'); only = a[i + 1].split (','); del a[i:i + 2]
	shoot (os.path.abspath (a[0]), a[1].split (',') if len (a) > 1 else ['pad', 'close', 'open', 'orbit', 'below'], build, only)
