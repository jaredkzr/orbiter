#!/usr/bin/env python3
# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""[shapes] The kit validator's mesh checks (part_check.check_mesh) on generated shapes
(Src/Orbiter/ShapeGen.h; design 5, 2.3.8 and 3): every starter of every primitive, baked by
ShapeGenTool, is held to what an authored part is held to - the shared materials at 512 texels per
metre within a quarter, a stack node ending in the standard joint ring (every point of its section, on
the diameter's number of sides, within 1 mm), convex hulls (every point on its surface, at most 200),
the hulls covering the drawn mesh within 3 cm and standing no more than 5 cm proud of it, no
degenerate triangles, a mass with its rule, the centre of gravity inside the bounds.

    shape_check.py <ShapeGenTool> [--keep DIR] [-v]

A fairing is checked whole: its petals (one mesh, turned copies) put together first. Not asked of a
shape: a _lod1 mesh (shapes have none). Needs numpy (exit 77, a skipped test, without it).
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

NOT_ASKED = ('its _lod1 mesh exists',)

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
			pc.check_mesh (R, where, work, {}, e, 'hero')
			# (what a shape is not asked for)
			R.fails = R.fails[:R0] + [f for f in R.fails[R0:] if not any (x in f for x in NOT_ASKED)]
			checked += 1
		print ('shape_check: %d shapes, %d checks, %d failed' % (checked, R.checks, len (R.fails)))
		for f in R.fails: print ('  ' + f)
		sys.exit (1 if R.fails else 0)
	finally:
		if not a.keep: shutil.rmtree (work, ignore_errors=True)

if __name__ == '__main__':
	main ()
