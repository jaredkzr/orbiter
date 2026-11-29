#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Review pictures of kit parts in the game (design 5, 2.3.7): a part stood
on the Cape's pad in daylight, rendered offscreen by the Vulkan client.

    partshow.py part <mesh> [--views NAME,...] [--out DIR] [--anim id=state ...]
    partshow.py ship <Class> [--views ...] [--out DIR] [--line "THRUST main 0.3" ...]
    partshow.py tiles                       the bin's tile pictures (Parts/Stock/pictures/*.jpg, 256 x 256)

Views (comma separated): hangar (the whole part, three quarters), far (at 200 m), close (a detail at native
pixels), low (from the ground), top, back, side; or numbers dist/phi/tht[/fov], the distance in the subject's
heights. All views of a call are taken in one Orbiter run, which takes the Orbiter lock (flock), offscreen. --build names the build tree (default out/build/rel); the kit's meshes, textures
and part files are copied into it first.
"""

import argparse, json, math, os, shutil, subprocess, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
import kitread as kr

LOCK = '/home/jared/projects/orbiter/out/perf-review/.orbiter.lock'
SCN = '''BEGIN_ENVIRONMENT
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
  TRACKMODE Free
  FOV %(fov).2f
END_CAMERA

BEGIN_SHIPS
Kit:%(cls)s
  STATUS Landed Earth
  POS -80.6756450 28.5225700
  HEADING %(heading).2f
%(lines)sEND
END_SHIPS
'''
VIEWS = {  # distance in the subject's heights, phi, tht [deg], fov
	'hangar': (2.6, 35.0, 12.0, 40.0), 'far': (None, 35.0, 4.0, 40.0), 'close': (0.9, 28.0, 8.0, 30.0),
	'low': (2.0, 60.0, 1.5, 45.0), 'top': (2.4, 20.0, 50.0, 40.0), 'back': (2.6, 215.0, 12.0, 40.0), 'side': (2.6, 125.0, 10.0, 40.0),
}

TILE_VIEW = (1.75, 35.0, 14.0, 40.0)

def sync (build):
	for sub in (('Meshes', 'Kit'), ('Textures', 'Kit'), ('Parts',)):
		src = os.path.join (ROOT, *sub)
		if os.path.isdir (src): subprocess.check_call (['rsync', '-a', '--delete', src + '/', os.path.join (build, *sub) + '/'])

def show_def (mesh, anim_states):
	"""a one-part definition standing the part upright on the ground: (class, def, height, lines)"""
	ptype, size, look = kr.mesh_by_name (mesh)
	t, e = kr.entry (ptype, size, look)
	lo, hi = kr.read_msh_bounds (os.path.join (ROOT, 'Meshes', e['mesh'] + '.msh'))
	if 'showBounds' in e: lo, hi = e['showBounds']     # [kit-structure] what the pictures frame (a parachute: its pack, not the canopy)
	# the part keeps its frame: its z (its axis, or "up" for a surface part) is the vertical, the touchdown
	# points in the plane of its lowest point (their order decides which way is up: as the design mockups')
	h = hi[2] - lo[2]
	w = max (hi[0] - lo[0], hi[1] - lo[1])
	mid = [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2]
	part = kr.def_part ('part', t, e, extra={'parent': 'base'})
	r = max (3.0, w)
	d = {'format': 1, 'class': 'KitShow_' + mesh, 'meta': {'title': 'Kit part ' + mesh}, 'size': round (max (h, w) / 2, 2),
		'parts': [{'id': 'base', 'mass': 5e5, 'cg': mid, 'inertia': [10, 10, 10]}, part],
		'gear': {'sets': [{'id': 'floor', 'points': [{'pos': [r * x, r * y, lo[2] - 5e5 * 9.81 / (3 * 4e7)], 'stiffness': 4e7,   # [fix by leg] the floor springs sink 4 cm under the base's 500 t: the points start that much lower, so the part's lowest point rests on the ground
			 'damping': 4e6, 'mu': 3, 'muLng': 3}
			for x, y in ((0, 1), (0.866, -0.5), (-0.866, -0.5))]}]},
		'cockpit': {'camera': {'pos': [0, 0, 0]}}}
	if e.get ('showGround') == 'y':
		# [kit-structure] a part that hangs under a hull (wheel gear): its +y is down, the ground under its lowest y
		r = 3.0
		for q, pt in zip (d['gear']['sets'][0]['points'], ((0, r), (0.866 * r, -0.5 * r), (-0.866 * r, -0.5 * r))):
			q['pos'] = [mid[0] + pt[0], hi[1] + 5e5 * 9.81 / (3 * 4e7), mid[2] + pt[1]]
		h = max (hi[1] - lo[1], hi[2] - lo[2]); w = hi[0] - lo[0]
	lines = []
	if e.get ('animations'):
		ast = e.get ('animationStates', {})    # [kit-structure] per animation: 'modelled' (the state the mesh is modelled in, default 1), 'show' (the pictures' state, default 1)
		d['animations'] = [kr.def_animation (a['id'], 'part', a, duration=4.0, initial=ast.get (a['id'], {}).get ('modelled', 1)) for a in e['animations']]
		for a in e['animations']:
			st = float (anim_states.get (a['id'], ast.get (a['id'], {}).get ('show', 1.0)))
			lines.append ('ANIM %s %.4f %s' % (a['id'], st, 'OPEN' if st >= 1 else 'CLOSED' if st <= 0 else 'STOPPED'))
	return d['class'], d, max (h, w), lines

def run (build, cls, shots, extent, lines, out, mjd, heading, frame=200, size=None, lua=()):
	"""one Orbiter run (under the lock, offscreen): shots [(name, (dist, phi, tht, fov))], each a picture
	out/<name>.png; lua: statements run before the first picture (the vessel is 'Kit')"""
	def cam (v):
		dist, phi, tht, fov = v
		if dist is None: dist = 200.0 / extent
		return dist * 2.0, phi, tht, fov     # (the camera's distance is in the vessel's sizes: half its extent)
	d0, p0, t0, f0 = cam (shots[0][1])
	tag = shots[0][0]
	scn = os.path.join (out, '_%s.scn' % tag)
	with open (scn, 'w') as f:
		f.write (SCN % dict (mjd=mjd, dist=d0, phi=p0, tht=t0, fov=f0, cls=cls, heading=heading, lines=''.join ('  %s\n' % l for l in lines)))
	inp = os.path.join (out, '_%s.input' % tag)
	pngs = []
	with open (inp, 'w') as f:
		f.write ('wait %d\n' % frame)
		for l in lua: f.write ('lua %s\n' % l)
		if lua: f.write ('wait 60\n')
		for k, (name, v) in enumerate (shots):
			png = os.path.join (out, name + '.png')
			if os.path.exists (png): os.remove (png)
			pngs.append (png)
			if k:
				dd, pp, tt, ff = cam (v)
				f.write ("lua oapi.set_cameramode({mode='track', trackmode='Free', reldist=%.4f, phi=%.5f, tht=%.5f}); oapi.set_cameraaperture(%.5f)\n" % (dd, math.radians (pp), -math.radians (tt), math.radians (ff / 2)))   # (the Lua call's elevation is down-positive)
				f.write ('wait 50\n')
			f.write ('screenshot %s\nwait 3\n' % png)
		f.write ('exit\n')
	cfg = os.path.join (build, 'Orbiter.cfg')
	keep = open (cfg, 'rb').read ()
	env = dict (os.environ, ORBITER_NO_SAVE='1', ORBITER_VK_OFFSCREEN='1', ORBITER_MFD_WINDOWS='0', ORBITER_VESSEL_PATH='TestVessels',
		ORBITER_VK_HIDE_UI='1', ORBITER_VK_TEST_INPUT=inp, ORBITER_LOG=os.path.join (out, '_%s.orbiter.log' % tag))
	if size:
		# (a square picture: the window's size, restored below)
		import re
		txt = keep.decode ()
		txt = re.sub (r'WindowWidth = \d+', 'WindowWidth = %d' % size[0], txt); txt = re.sub (r'WindowHeight = \d+', 'WindowHeight = %d' % size[1], txt)
		open (cfg, 'w').write (txt)
	try:
		with open (os.path.join (out, '_%s.log' % tag), 'w') as log:
			rc = subprocess.call (['flock', LOCK, 'timeout', '400', './Orbiter', '-p', 'VulkanClient', '--fixedstep=0.02', '--scenariox=' + scn],
				cwd=build, env=env, stdout=log, stderr=subprocess.STDOUT)
	finally:
		if open (cfg, 'rb').read () != keep: open (cfg, 'wb').write (keep)
	for png in pngs: print ('%s%s' % (png, '' if os.path.exists (png) else ': NO PICTURE (exit %d)' % rc))
	return [p if os.path.exists (p) else None for p in pngs]

def mem_ok ():
	for l in open ('/proc/meminfo'):
		if l.startswith ('MemAvailable'): return int (l.split ()[1]) >= 6 * 1024 * 1024
	return True

def main ():
	ap = argparse.ArgumentParser (description=__doc__.split ('\n')[0])
	ap.add_argument ('what', choices=['part', 'ship', 'tiles'])
	ap.add_argument ('name', nargs='?')
	ap.add_argument ('--views', default='hangar,close')
	ap.add_argument ('--out', default=os.path.join (ROOT, 'out', 'partkit-work', 'show'))
	ap.add_argument ('--build', default=os.path.join (ROOT, 'out', 'build', 'rel'))
	ap.add_argument ('--anim', action='append', default=[]); ap.add_argument ('--line', action='append', default=[])
	ap.add_argument ('--mjd', default='51981.6008401528'); ap.add_argument ('--heading', type=float, default=153.89)
	ap.add_argument ('--lit', action='store_true', help='turn the subject so that the first view sees its sunlit side (sets the heading)')
	ap.add_argument ('--extent', type=float, help='ship: its height [m] (for the camera distance)')
	ap.add_argument ('--frame', type=int, default=200)
	ap.add_argument ('--tag', default=''); ap.add_argument ('--lua', action='append', default=[], help='a Lua statement run before the pictures')
	a = ap.parse_args ()
	if not mem_ok (): raise SystemExit ('less than 6 GB of memory available: not starting Orbiter')
	os.makedirs (a.out, exist_ok=True)
	sync (a.build)
	tv = os.path.join (a.build, 'TestVessels')
	def views ():
		return list (_views ())
	def _views ():
		for v in a.views.replace (';', ',').split (','):
			if v in VIEWS: yield v, VIEWS[v]
			else:
				n = [float (x) for x in v.split ('/')]
				yield 'v%s' % v.replace ('/', '_'), (n[0], n[1], n[2], n[3] if len (n) > 3 else 40.0)
	if a.lit and a.what != 'tiles':
		# (at heading 153.89 the sun lights the side seen from phi 180: here 40 degrees off the camera's line)
		a.heading = (153.89 + 180.0 + views ()[0][1][1] + 40.0) % 360.0
	if a.what == 'part':
		cls, d, extent, lines = show_def (a.name, dict (s.split ('=') for s in a.anim))
		os.makedirs (os.path.join (tv, cls), exist_ok=True)
		with open (os.path.join (tv, cls, 'vessel.def'), 'w') as f: json.dump (d, f, indent=1)
		run (a.build, cls, [('%s%s_%s' % (a.name, a.tag, vn), v) for vn, v in views ()], extent, lines + a.line, a.out, a.mjd, a.heading, a.frame, lua=a.lua)
		shutil.rmtree (os.path.join (tv, cls))
	elif a.what == 'ship':
		run (a.build, a.name, [('%s%s_%s' % (a.name, a.tag, vn), v) for vn, v in views ()], a.extent or 20.0, a.line, a.out, a.mjd, a.heading, a.frame, lua=a.lua)
	else:
		from PIL import Image
		pdir = os.path.join (ROOT, 'Parts', 'Stock', 'pictures'); os.makedirs (pdir, exist_ok=True)
		for f in sorted (os.listdir (os.path.join (ROOT, 'Parts', 'Stock'))):
			if not f.endswith ('.part'): continue
			t = kr.load (f[:-5])
			for s in t['sizes']:
				for look, mn in (s['mesh'].items () if isinstance (s['mesh'], dict) else [(None, s['mesh'])]):
					mesh = mn.split ('/')[-1]
					if a.name and a.name != mesh: continue
					pic = s['picture'][look] if look else s['picture']
					cls, d, extent, lines = show_def (mesh, {})
					os.makedirs (os.path.join (tv, cls), exist_ok=True)
					with open (os.path.join (tv, cls, 'vessel.def'), 'w') as fo: json.dump (d, fo, indent=1)
					png = run (a.build, cls, [('tile_' + mesh, TILE_VIEW)], extent, lines, a.out, a.mjd, (153.89 + 180.0 + TILE_VIEW[1] + 40.0) % 360.0, 120, size=(768, 768))[0]
					shutil.rmtree (os.path.join (tv, cls))
					if png: Image.open (png).convert ('RGB').resize ((256, 256), Image.LANCZOS).save (os.path.join (pdir, pic), quality=88)

if __name__ == '__main__':
	main ()
