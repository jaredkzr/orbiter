#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The look survey: one repeatable set of pictures of the whole game, for
before/after comparisons by the art lanes (2560x1440, default settings, no
user interface, fixed steps, fixed dates).

  look.py list [GROUP...]                 the views
  look.py shoot RUN [GROUP...] [--only TEXT] [--env K=V ...]
                                          -> out/look/RUN/<view>.png (+ times.csv)
  look.py sheet RUN [GROUP...] [--out DIR] [--cols N]
                                          labelled contact sheets (JPEG)
  look.py compare RUN_A RUN_B [GROUP...] [--out DIR]
                                          pairs side by side

A group is one Orbiter session (some: one per scenario) of a few minutes; a
lane reruns its own. Views: Tests/Look/views.py. The helpers that run in the
game: Tests/Look/look.lua. times.csv: the GPU and CPU time of the frames
before each picture (after the view settled; from ORBITER_VK_FRAMETIMES).
"""

import shutil, csv, importlib.util, os, statistics, sys, time

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
OUT = os.path.join (ROOT, 'out', 'look')
SIZE = '2560x1440'
STEP = 1 / 30.0


def load (name, path):
	spec = importlib.util.spec_from_file_location (name, path)
	m = importlib.util.module_from_spec (spec)
	spec.loader.exec_module (m)
	return m


orbctl = load ('orbctl', os.path.join (ROOT, 'Utils', 'Playtest', 'orbctl.py'))
sys.path.insert (0, HERE)
import views as V


class Game:
	"""An Orbiter session under remote control"""
	def __init__ (self, name, scenario, env):
		self.name, self.times = name, os.path.join (OUT, name + '.ft')
		os.makedirs (OUT, exist_ok=True)
		e = {'ORBITER_VK_HIDE_UI': '1', 'ORBITER_VK_FRAMETIMES': self.times, 'ORBITER_VK_PROFILE': '1'}
		e.update (env)
		os.environ.update (e)
		orbctl.cmd_start (name, [scenario, '--size', SIZE, '--step', repr (STEP), '--damage', 'on'])
		self.sess = orbctl.load_session (name)
		self.lua ('dofile ("%s")' % os.path.join (HERE, 'look.lua'))
		self.wait (30)

	def cmd (self, line):
		r = orbctl.request (self.sess, line)
		if not r.get ('ok'): raise RuntimeError ('%s: %s' % (line[:120], r.get ('error')))
		return r.get ('result')

	def lua (self, code): return self.cmd ('lua ' + code)
	def ev (self, expr): return self.cmd ('eval ' + expr)
	def wait (self, frames): self.cmd ('wait %d' % frames)

	def fly (self, frames):
		"""frames with LOOK.step before each (ships held on course)"""
		for _ in range (frames): self.lua ('LOOK.step ()'); self.wait (1)

	def settle (self, seconds=6.0, frames=150):
		"""frames for the tiles to stream in (wall-clock threads) and the exposure to adapt"""
		t0, n = time.time (), 0
		while n < frames or time.time () - t0 < seconds:
			self.wait (30); n += 30

	def sun (self, body, lng, lat, elev, side='pm'):
		"""move the date so that the Sun stands elev degrees over the horizon (am: rising)"""
		import math
		def sub (): return [float (x) for x in self.ev ('LOOK.subsolar ("%s")' % body).split ()]
		def want (dec):
			c = (math.sin (math.radians (elev)) - math.sin (math.radians (lat)) * math.sin (math.radians (dec))) / (math.cos (math.radians (lat)) * math.cos (math.radians (dec)))
			h = math.degrees (math.acos (max (-1.0, min (1.0, c))))
			return lng + h if side == 'am' else lng - h
		wrap = lambda a: (a + 180) % 360 - 180
		if not hasattr (self, 'rate'): self.rate = {}
		if body not in self.rate:  # [deg/day] of the point under the Sun (its sense too)
			a = sub (); dt = 0.02
			self.lua ('LOOK.jump (%g)' % dt); self.wait (2)
			b = sub (); r = wrap (b[0] - a[0]) / dt
			dt2 = min (2.0, 30 / max (abs (r), 1e-3))  # (a slow body: over a longer time)
			self.lua ('LOOK.jump (%g)' % dt2); self.wait (2)
			self.rate[body] = wrap (sub ()[0] - b[0]) / dt2
		for k in range (3):
			a = sub (); d = wrap (want (a[1]) - a[0]) / self.rate[body]
			if abs (d) < 1e-4: break
			self.lua ('LOOK.jump (%.8f)' % d); self.wait (2)

	def shot (self, path): self.cmd ('screenshot ' + path)

	def last_times (self, n=60):
		"""the frame log's last n lines"""
		try:
			rows = open (self.times).read ().split ('\n')[-n - 2:-2]
		except OSError: return ''
		return rows

	def stop (self):
		orbctl.cmd_stop (self.name)
		for _ in range (60):  # (our own child: collected, or the next session's start takes it for running)
			try:
				if os.waitpid (self.sess['pid'], os.WNOHANG)[0]: break
			except ChildProcessError: break
			time.sleep (0.25)


def ms (rows):
	"""(cpu frame, gpu) medians of frame log lines"""
	a, b = [], []
	for l in rows:
		f = l.split ()
		try: a.append (float (f[2])); b.append (float (f[3]))  # (wall time, GPU total: VulkanClient.cpp clbkDisplayFrame)
		except (IndexError, ValueError): pass
	return (statistics.median (a), statistics.median (b)) if a else (0, 0)


def pick (args):
	groups = [a for a in args if a in V.GROUPS]
	bad = [a for a in args if a not in V.GROUPS]
	if bad: sys.exit ('no group %s; groups: %s' % (bad, ' '.join (V.GROUPS)))
	return groups or list (V.GROUPS)


def shoot (run, groups, only, env):
	d = os.path.join (OUT, run); os.makedirs (d, exist_ok=True)
	kit = os.path.join (ROOT, 'Tests', 'Kit')  # (the test ships made of kit parts: the parked views use them)
	for k in os.listdir (kit):
		to = os.path.join (ROOT, 'out', 'build', 'linux-x64-headless-release', 'Vessels', k)
		if os.path.isdir (os.path.join (kit, k)) and not os.path.exists (to): shutil.copytree (os.path.join (kit, k), to)
	for g in groups:
		grp = V.GROUPS[g]
		views = [v for v in grp['views'] if not only or only in v[0]]
		if not views: continue
		game, scn, t0 = None, None, time.time ()
		for v in views:
			name, fn, note = v[0], v[1], v[2]
			opt = v[3] if len (v) > 3 else {}
			s = opt.get ('scn') or grp['scn']
			s = s if os.path.isabs (s) else os.path.join (ROOT, s)
			try:
				if game is None or s != scn or opt.get ('fresh'):
					if game: game.stop ()
					e = dict (grp.get ('env', {})); e.update (env)
					game, scn = Game ('look-' + g, s, e), s
				t = time.time ()
				fn (game, lambda suffix='': game.shot (os.path.join (d, name + suffix + '.png')))
				f, gpu = ms (game.last_times ())
				with open (os.path.join (d, 'times.csv'), 'a') as o: csv.writer (o).writerow ([name, '%.2f' % f, '%.2f' % gpu])
				print ('%-28s %5.1f s  frame %.1f ms  gpu %.1f ms' % (name, time.time () - t, f, gpu), flush=True)
			except (RuntimeError, SystemExit) as x:
				print ('%-28s FAILED: %s' % (name, x), flush=True)
				if game and not orbctl.alive (game.sess['pid']): game = None
		if game: game.stop ()
		print ('%s: %.0f s' % (g, time.time () - t0), flush=True)


def shots (run, groups):
	d = os.path.join (OUT, run)
	for g in groups:
		for v in V.GROUPS[g]['views']:
			for f in sorted (os.listdir (d)):
				if f == v[0] + '.png' or (f.startswith (v[0] + '@') and f.endswith ('.png')): yield g, f[:-4], os.path.join (d, f), v[2]


def tile (im, w, h, label):
	from PIL import Image, ImageDraw, ImageFont
	im = im.convert ('RGB').resize ((w, h), Image.LANCZOS)
	c = Image.new ('RGB', (w, h + 34), (18, 18, 18)); c.paste (im, (0, 34))
	try: font = ImageFont.truetype ('DejaVuSans.ttf', 22)
	except OSError: font = ImageFont.load_default ()
	ImageDraw.Draw (c).text ((8, 4), label, fill=(255, 220, 90), font=font)
	return c


def sheet (run, groups, out, cols):
	from PIL import Image
	os.makedirs (out, exist_ok=True)
	w, h = 960, 540
	for g in groups:
		s = list (shots (run, [g]))
		for p in range (0, len (s), cols * 4):
			part = s[p:p + cols * 4]
			rows = (len (part) + cols - 1) // cols
			img = Image.new ('RGB', (w * cols, (h + 34) * rows))
			for i, (_, n, f, note) in enumerate (part):
				img.paste (tile (Image.open (f), w, h, '%s: %s' % (n, note)), (w * (i % cols), (h + 34) * (i // cols)))
			o = os.path.join (out, '%s_%d.jpg' % (g, p // (cols * 4) + 1)); img.save (o, quality=88); print (o)


def compare (a, b, groups, out):
	from PIL import Image
	os.makedirs (out, exist_ok=True)
	B = {n: f for _, n, f, _ in shots (b, groups)}
	for g, n, f, note in shots (a, groups):
		if n not in B: continue
		img = Image.new ('RGB', (2560, 754))
		img.paste (tile (Image.open (f), 1280, 720, '%s  %s' % (a, n)), (0, 0)); img.paste (tile (Image.open (B[n]), 1280, 720, '%s  %s' % (b, n)), (1280, 0))
		o = os.path.join (out, n + '.jpg'); img.save (o, quality=90); print (o)


def main ():
	a = sys.argv[1:]
	if not a or a[0] in ('-h', '--help', 'help'): return print (__doc__)
	opt, env, pos, i = {}, {}, [], 1
	while i < len (a):
		if a[i] == '--env':
			i += 1
			while i < len (a) and '=' in a[i]: k, x = a[i].split ('=', 1); env[k] = x; i += 1
			continue
		if a[i].startswith ('--'): opt[a[i][2:]] = a[i + 1]; i += 2; continue
		pos.append (a[i]); i += 1
	if a[0] == 'list':
		for g in pick (pos):
			print ('%s (%s)' % (g, V.GROUPS[g]['about']))
			for v in V.GROUPS[g]['views']: print ('   %-28s %s' % (v[0], v[2]))
	elif a[0] == 'shoot': shoot (pos[0], pick (pos[1:]), opt.get ('only'), env)
	elif a[0] == 'sheet': sheet (pos[0], pick (pos[1:]), opt.get ('out', os.path.join (OUT, pos[0], 'sheets')), int (opt.get ('cols', 3)))
	elif a[0] == 'compare': compare (pos[0], pos[1], pick (pos[2:]), opt.get ('out', os.path.join (OUT, '%s_vs_%s' % (pos[0], pos[1]))))
	else: sys.exit (__doc__)


if __name__ == '__main__': main ()
