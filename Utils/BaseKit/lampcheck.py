#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Every light of every stock base, against what should hold it.

  lampcheck.py run FILE [--only NAME,NAME] [K=V ...]
        one offscreen session past all bases; the Vulkan client writes each
        light and the surfaces about it into FILE (ORBITER_VK_LAMP_LOG, BaseLamps.cpp)
        (ORBITER_VK_BASE_LAMPS=0: the lights without their models, as they were)
  lampcheck.py report FILE [--list]
        the lights that hang free (nothing within ARM of them and no model
        given), that are inside something, and the posts and masts that stand
        on a runway, a pad, a road or a track; --list: each of them.
        Exit code 1 if there is any
"""

import glob, json, math, os, re, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
import ground

CFG_GLOBS = ['Src/Celbody/*/Config/*/Base/*.cfg', 'Src/Celbody/*/*/Config/*/Base/*.cfg']
ARM = 0.6       # [m] a lamp this near a surface, or this low over the ground, may be fixed to it
GLASS = 0.3     # [m] within a mesh, but this near its surface: in its own lamp's glass
MODELS = ('stake', 'post', 'mast', 'tower', 'bracket', 'inset', 'bulkhead')


def bases ():
	"""name -> (body, longitude, latitude, file, text)"""
	out = {}
	for spice in (False, True):  # (the SPICE copies only of bases found nowhere else)
		for g in CFG_GLOBS:
			for p in sorted (glob.glob (os.path.join (ROOT, g))):
				if (os.sep + 'SPICE' + os.sep in p) != spice: continue
				t = open (p, encoding='latin-1').read ().replace ('\r', '')
				n, l = re.search (r'^\s*Name\s*=\s*(.+?)\s*$', t, re.M | re.I), re.search (r'^\s*Location\s*=\s*(\S+)\s+(\S+)', t, re.M | re.I)
				if n and l and n.group (1) not in out: out[n.group (1)] = (os.path.basename (os.path.dirname (os.path.dirname (p))), float (l.group (1)), float (l.group (2)), p, t)
	return out


def run (path, only, env):
	sys.path.insert (0, os.path.join (ROOT, 'Tests', 'Look'))
	import look
	if os.path.exists (path): os.remove (path)
	env = dict (env, ORBITER_VK_LAMP_LOG=os.path.abspath (path))
	g = look.Game ('lampcheck', os.path.join (ROOT, look.V.BASE), env)
	try:
		for name, (body, lng, lat, p, t) in sorted (bases ().items (), key=lambda b: b[1][0]):
			if only and name not in only: continue
			alt = re.search (r'^\s*Altitude\s*=\s*(\S+)', t, re.M | re.I)
			g.lua ('LOOK.ground ("%s", %.6f, %.6f, %g, 0, -10, 60, %s)' % (body, lng, lat, float (alt.group (1)) + 60 if alt else 60, 'true' if alt else 'false'))
			g.settle (4, 60)
			seen = os.path.exists (path) and any (l.startswith (name.encode ('latin-1') + b'\t') for l in open (path, 'rb'))
			print ('%-28s %s' % (name, 'read' if seen else 'no lights'), flush=True)
	finally: g.stop ()


def shapes (path, text):
	"""the ground no post may stand on: (what, kind of shape, its data), base frame"""
	out = []
	num = r'\s+(\S+)\s+(\S+)\s+(\S+)'
	for b in re.finditer (r'^\s*RUNWAY\s*\n(.*?)^\s*END\s*$', text, re.M | re.S | re.I):
		e1, e2, w = re.search (r'END1' + num, b.group (1), re.I), re.search (r'END2' + num, b.group (1), re.I), re.search (r'WIDTH\s+(\S+)', b.group (1), re.I)
		if e1 and e2 and w: out.append (('runway', 'strip', ([(float (e1.group (1)), float (e1.group (3))), (float (e2.group (1)), float (e2.group (3)))], float (w.group (1)))))
	out += [('pad', 'poly', o) for o, _, _ in ground.pads (path)]
	d = os.path.join (HERE, 'ground', os.path.splitext (os.path.basename (path))[0] + '.json')
	if os.path.exists (d):  # (the roads as they are laid)
		desc = json.load (open (d))
		for pts, s in ground.planned (path, desc): out.append (('track' if s['mat'].startswith ('track') else 'road', 'strip', (pts, s['w'])))
	return out


def seg_dist (p, a, b):
	dx, dz = b[0] - a[0], b[1] - a[1]
	L = dx * dx + dz * dz
	t = max (0.0, min (1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dz) / L)) if L else 0.0
	return math.hypot (p[0] - a[0] - t * dx, p[1] - a[1] - t * dz)


def on (p, shape):
	_, k, d = shape
	if k == 'strip': return any (seg_dist (p, a, b) < d[1] / 2 - 0.05 for a, b in zip (d[0], d[0][1:]))
	c = False
	for (x0, z0), (x1, z1) in zip (d, d[1:] + d[:1]):
		if (z0 > p[1]) != (z1 > p[1]) and p[0] < (x1 - x0) * (p[1] - z0) / (z1 - z0) + x0: c = not c
	return c


def read (path):
	"""the lights: dicts"""
	rows = []
	for l in dict.fromkeys (open (path, encoding='latin-1')):  # (a base may be made more than once on the way)
		f = l.rstrip ('\n').split ('\t')
		rows.append (dict (base=f[0], kind=f[1], x=float (f[2]), y=float (f[3]), z=float (f[4]), h=float (f[5]), over=float (f[6]),
			roof=f[7] == '1', near=float (f[8]), inside=f[9] == '1', held=f[10], col=f[11]))
	return rows


def judge (rows):
	"""each light's fault, or none, into r['bad']"""
	B, S = bases (), {}
	for r in rows:
		if r['base'] not in S:
			b = B.get (r['base'])
			S[r['base']] = shapes (b[3], b[4]) if b else []
		r['bad'], r['on'] = '', ''
		if r['held'] == 'dropped': pass  # (no light there any more)
		elif r['inside'] and r['near'] > GLASS: r['bad'] = 'inside'
		elif r['held'] not in MODELS and not (0 <= r['near'] <= ARM or r['over'] <= ARM): r['bad'] = 'free'
		elif r['held'] in ('stake', 'post', 'mast', 'tower') and not (r['roof'] and r['h'] - r['over'] > 2.0):
			w = [s[0] for s in S[r['base']] if on ((r['x'], r['z']), s)]
			if w and not (r['kind'] in ('runway', 'beacon') and w[0] == 'runway'): r['bad'], r['on'] = 'on a ' + w[0], w[0]
	return rows


def report (path, full):
	rows = judge (read (path))
	bad = [r for r in rows if r['bad']]
	kinds = sorted ({r['kind'] for r in rows})
	print ('%-24s %6s  ' % ('base', 'lights') + ' '.join ('%9s' % k for k in kinds) + '   (at fault / all)')
	for n in sorted ({r['base'] for r in rows}) + [None]:
		R = [r for r in rows if n is None or r['base'] == n]
		print ('%-24s %6d  ' % (n or 'all', len (R)) + ' '.join ('%9s' % ('%d/%d' % (sum (1 for r in R if r['kind'] == k and r['bad']), sum (1 for r in R if r['kind'] == k))) for k in kinds))
	for f in sorted ({r['bad'] for r in bad}):
		print ('%-14s %5d  ' % (f, sum (1 for r in bad if r['bad'] == f)) + ', '.join ('%s %d' % (k, sum (1 for r in bad if r['bad'] == f and r['kind'] == k)) for k in kinds if any (r['bad'] == f and r['kind'] == k for r in bad)))
	print ('held by: ' + ', '.join ('%s %d' % (h, sum (1 for r in rows if r['held'] == h)) for h in sorted ({r['held'] for r in rows})))
	if full:
		for r in bad: print ('%-24s %-9s %9.1f %7.1f %9.1f  %6.1f over the ground, %6.1f over what is below, nearest %5.2f  %s: %s' % (r['base'], r['kind'], r['x'], r['y'], r['z'], r['h'], r['over'], r['near'], r['held'], r['bad']))
	return not bad


if __name__ == '__main__':
	a = sys.argv[1:]
	if len (a) < 2 or a[0] not in ('run', 'report'): print (__doc__); sys.exit (2)
	if a[0] == 'report': sys.exit (0 if report (a[1], '--list' in a) else 1)
	only = a[a.index ('--only') + 1].split (',') if '--only' in a else None
	run (a[1], only, dict (x.split ('=', 1) for x in a[2:] if '=' in x))
