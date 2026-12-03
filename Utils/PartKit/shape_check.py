#!/usr/bin/env python3
# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""[shapes] The kit validator's mesh checks (part_check.check_mesh) on generated shapes
(Src/Orbiter/ShapeGen.h; design 5, 2.3.8 and 3): every starter of every primitive, baked by
ShapeGenTool, is held to what an authored part is held to - the shared materials at 512 texels per
metre within a quarter, a stack node ending in the standard joint ring (every point of its section, on
the diameter's number of sides, within 1 mm), convex hulls (every point on its surface, at most 200),
the hulls covering the drawn mesh within 3 cm and standing no more than 5 cm proud of it, no degenerate
triangles, a mass with its rule, the centre of gravity inside the bounds. [r19] An end not fitted to a ring
(an open loft end, a body's plain base) is only held to the axis: the ladder and the ring are a fitted
end's. Every starter
also has its bin tile, Parts/Shapes/pictures/<shape>_<starter>.jpg, 256 x 256 (shapetiles.py renders them).

    shape_check.py <ShapeGenTool> [--keep DIR] [-v]

A fairing is checked whole: its petals (one mesh, turned copies) put together first. Needs numpy (exit 77, a skipped test, without it).
"""

import argparse, json, math, os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
try: import numpy as np
except ImportError:
	print ('shape_check: numpy is not installed: skipped')
	sys.exit (77)
import part_check as pc
import orbiter_msh as om

NOT_ASKED = () # (checks a shape is not asked: none since the kit dropped its _lod1 meshes)

def whole (root, e):
	"""a fairing's petals put together: the mesh and the entry of the whole"""
	n = e['copies']
	m = om.read_msh (os.path.join (root, 'Meshes', e['mesh'] + '.msh'))
	groups = []
	for k in range (n):
		a = 2 * math.pi * k / n
		c, s = math.cos (a), math.sin (a)
		for g in m.groups:
			h = om.Group ()
			h.label, h.mat, h.tex, h.flag = g.label + ('' if k == 0 else '_%d' % k), g.mat, g.tex, g.flag
			h.vtx = [(c * v[0] - s * v[1], s * v[0] + c * v[1], v[2], c * v[3] - s * v[4], s * v[3] + c * v[4], v[5], v[6], v[7]) for v in g.vtx]
			h.tri = list (g.tri)
			groups.append (h)
	m.groups = groups
	name = e['mesh'] + '_whole'
	om.write_msh (os.path.join (root, 'Meshes', name + '.msh'), m)
	w = dict (e)
	w['mesh'] = name
	w['tris'] = e['tris'] * n
	w['groups'] = [g.label for g in groups]
	hulls = []
	for k in range (n):
		a = 2 * math.pi * k / n
		c, s = math.cos (a), math.sin (a)
		hulls += [[[c * p[0] - s * p[1], s * p[0] + c * p[1], p[2]] for p in h] for h in e['hulls']]
	w['hulls'] = hulls
	w['cg'] = [0, 0, e['cg'][2]]
	return w

def unfitted (e):
	"""[r19] the ids of a shape's stack nodes at an end not fitted to a ring (a loft's open end - an intake, a
	nacelle's mouth -, a body of revolution's plain base or top): the generator sizes them to the end itself, so
	the ladder and the joint ring are not asked of them (only a fitted end is the kit's ring)"""
	p = e.get ('params', {})
	out = set ()
	if e['shape'] == 'loft':
		for k in ('aft', 'fwd'):
			if p.get (k, {}).get ('end') == 'open': out.add (k)
	elif e['shape'] == 'revolution':
		if not p.get ('fitBase'): out.add ('aft')
		if not p.get ('fitTop'): out.add ('fwd')
	return out

def main ():
	ap = argparse.ArgumentParser (description=__doc__.split ('\n')[0])
	ap.add_argument ('tool'); ap.add_argument ('--keep'); ap.add_argument ('-v', action='store_true')
	a = ap.parse_args ()
	work = a.keep or tempfile.mkdtemp (prefix='shape_check_')
	os.makedirs (work, exist_ok=True)
	try:
		meshes = os.path.join (work, 'Meshes')
		os.makedirs (meshes, exist_ok=True)
		tex = os.path.join (work, 'Textures')
		if not os.path.exists (tex): os.symlink (os.path.join (ROOT, 'Textures'), tex)
		subprocess.check_call ([a.tool, 'starters', meshes], stdout=subprocess.DEVNULL)
		entries = json.load (open (os.path.join (meshes, 'shapes.json')))
		R = pc.Report (a.v)
		checked = 0
		for e in entries:
			where = '%s %s (%s)' % (e['shape'], e['starter'], e['mesh'])
			if e.get ('copies', 1) > 1: e = whole (work, e)
			R0 = len (R.fails)
			free = unfitted (e)
			ce = dict (e)
			ce['nodes'] = [dict (n, kind='end') if n['kind'] == 'stack' and n['id'] in free else n for n in e.get ('nodes', [])]
			pc.check_mesh (R, where, work, {}, ce, 'hero')
			for n in e.get ('nodes', []):   # [r19] (an end not fitted to a ring: on the axis, along it, its size the end's)
				if n['kind'] != 'stack' or n['id'] not in free: continue
				p, d = n['pos'], n['dir']
				R.check ('%s node %s' % (where, n['id']), 'an unfitted end: on the part\'s axis, along it, with a size', abs (p[0]) < 1e-4 and abs (p[1]) < 1e-4 and abs (abs (d[2]) - 1) < 1e-4 and n['size'] > 0)
			# (what a shape is not asked for)
			R.fails = R.fails[:R0] + [f for f in R.fails[R0:] if not any (x in f for x in NOT_ASKED)]
			checked += 1
			# [r19] its bin tile (task 5.1: the airframe templates' tiles)
			pic = os.path.join (ROOT, 'Parts', 'Shapes', 'pictures', '%s_%s.jpg' % (e['shape'], e['starter']))
			if R.check (where, 'its bin tile ' + os.path.relpath (pic, ROOT), os.path.isfile (pic), 'Utils/PartKit/shapetiles.py renders it'):
				try:
					from PIL import Image
					with Image.open (pic) as im: R.check (where, 'its bin tile a 256 x 256 JPEG', im.size == (256, 256) and im.format == 'JPEG', '%s %dx%d' % (im.format, im.size[0], im.size[1]))
				except ImportError: pass
		print ('shape_check: %d shapes, %d checks, %d failed' % (checked, R.checks, len (R.fails)))
		for f in R.fails: print ('  ' + f)
		sys.exit (1 if R.fails else 0)
	finally:
		if not a.keep: shutil.rmtree (work, ignore_errors=True)

if __name__ == '__main__':
	main ()
