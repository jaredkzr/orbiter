#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The stock parts kit's build driver (design 5, 2.3).

    partkit.py fetch                      download the CC0 sources (sources.json: URL, SHA-256) into the source folder
    partkit.py textures                   the shared materials and the decal sheet (mattex.py)
    partkit.py build <type|all> [--blend DIR] [--only MESH]
                                          run the builders in Blender: meshes, part files, family sheets;
                                          also writes Parts/Stock/rings.json and kit.json
    partkit.py verify                     build everything twice into scratch folders and compare every byte

Options: --out ROOT (default: the repository), --work DIR (default out/partkit-work), --src DIR (default
out/partkit-src), --blender PATH (default /snap/bin/blender).
Run with the asset environment (numpy, pillow, scipy, quicktex): out/assetvenv/bin/python Utils/PartKit/partkit.py ...
"""

import argparse, filecmp, glob, hashlib, json, os, shutil, subprocess, sys, tempfile, urllib.request

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import kitdefs as kd

def part_types ():
	return sorted (os.path.basename (p)[:-3] for p in glob.glob (os.path.join (HERE, 'parts', '*.py')))

def fetch (a):
	with open (os.path.join (HERE, 'sources.json')) as f: src = json.load (f)
	os.makedirs (a.src, exist_ok=True)
	for s in src['files']:
		path = os.path.join (a.src, s['file'])
		if not os.path.exists (path):
			print ('fetching', s['url'])
			req = urllib.request.Request (s['url'], headers={'User-Agent': 'partkit'})
			with urllib.request.urlopen (req) as r, open (path, 'wb') as o: shutil.copyfileobj (r, o)
		h = hashlib.sha256 (open (path, 'rb').read ()).hexdigest ()
		if h != s['sha256']: raise SystemExit ('%s: SHA-256 %s, expected %s' % (s['file'], h, s['sha256']))
	print ('%d sources verified in %s' % (len (src['files']), a.src))

def textures (a):
	subprocess.check_call ([sys.executable, os.path.join (HERE, 'mattex.py'), '--src', a.src, '--work', a.work, '--out', os.path.join (a.out, 'Textures', 'Kit', kd.KIT)])

def compose_sheets (a, meshes=None):
	"""the family sheets' maps from the bakes (work/bake/<mesh>_<pass>.npy, <mesh>.json naming the sheet)"""
	import numpy as np
	from PIL import Image
	import ddsenc
	bdir = os.path.join (a.work, 'bake')
	sheets = {}
	for j in sorted (glob.glob (os.path.join (bdir, '*.json'))):
		with open (j) as f: info = json.load (f)
		sheets.setdefault (info['sheet'], []).append (info)
	out = os.path.join (a.out, 'Textures', 'Kit', kd.KIT)
	os.makedirs (out, exist_ok=True)
	sdir = os.path.join (a.work, 'sheets'); os.makedirs (sdir, exist_ok=True)
	lin_to_srgb = lambda c: np.where (c <= 0.0031308, c * 12.92, 1.055 * np.power (np.clip (c, 0, None), 1 / 2.4) - 0.055)
	for name, infos in sorted (sheets.items ()):
		if meshes is not None and not any (i['mesh'] in meshes for i in infos): continue
		N = infos[0]['size']
		col = np.full ((N, N, 3), 0.2, np.float32); nrm = np.zeros ((N, N, 3), np.float32); nrm[..., :] = (0.5, 0.5, 1.0)
		rgh = np.full ((N, N), 0.6, np.float32); mtl = np.zeros ((N, N), np.float32)
		for i in infos:
			ld = lambda p: np.load (os.path.join (bdir, '%s_%s.npy' % (i['mesh'], p)))
			c, n, r, m, ao = ld ('colour'), ld ('normal'), ld ('rough'), ld ('metal'), ld ('ao')
			mask = c[..., 3] > 0.5
			occ = 1.0 - i.get ('ao', 0.8) * (1.0 - np.clip (ao[..., 0], 0, 1))
			col[mask] = (c[..., :3] * occ[..., None])[mask]
			nrm[mask] = n[mask]
			rgh[mask] = r[..., 0][mask]; mtl[mask] = m[..., 0][mask]
		def save (suffix, arr, kind):
			p = os.path.join (sdir, name + suffix + '.png')
			if kind == 'gray' and arr.shape[0] > kd.SHEET_MAP_SIZE:
				f = arr.shape[0] // kd.SHEET_MAP_SIZE      # (smoothness and metalness need less: a quarter of the texels)
				arr = arr.reshape (arr.shape[0] // f, f, arr.shape[1] // f, f, -1).mean (axis=(1, 3))
			Image.fromarray ((np.clip (arr, 0, 1) * 255.0 + 0.5).astype (np.uint8)).save (p, compress_level=6)
			ddsenc.convert (p, os.path.join (out, name + suffix + '.dds'), kind, flip_y=(kind == 'normal'))
		save ('', lin_to_srgb (col), 'color')
		save ('_norm', nrm, 'normal')
		save ('_rghn', np.stack ([1.0 - rgh] * 3, -1), 'gray')
		save ('_metal', np.stack ([mtl] * 3, -1), 'gray')
		print ('sheet %s: %d px, from %s' % (name, N, ', '.join (i['mesh'] for i in infos)))

def write_json (path, o):
	os.makedirs (os.path.dirname (path), exist_ok=True)
	with open (path, 'w', newline='\n') as f: f.write (json.dumps (o, indent=1) + '\n')

def build (a):
	types = part_types () if a.type == 'all' else [a.type]
	if not os.path.exists (os.path.join (a.work, 'mat', 'heights.json')): textures (a)
	for t in types:
		cmd = [a.blender, '-b', '--factory-startup', '-t', os.environ.get ('PARTKIT_THREADS', '8'), '--python', os.path.join (HERE, 'blender_build.py'), '--', t, a.out, a.work]
		if a.blend: cmd += ['--blend', a.blend]
		if a.only: cmd += ['--only', a.only]
		log = os.path.join (a.work, 'build_%s.log' % t)
		with open (log, 'w') as f: rc = subprocess.call (cmd, stdout=f, stderr=subprocess.STDOUT)
		lines = open (log, errors='replace').read ().splitlines ()
		for l in lines:
			if l.startswith ('PARTKIT'): print (l)
		if rc != 0 or not any (l.startswith ('PARTKIT done') for l in lines):
			print ('\n'.join (lines[-30:]))
			raise SystemExit ('%s: the build failed (log: %s)' % (t, log))
	compose_sheets (a)
	pdir = os.path.join (a.out, 'Parts', kd.KIT)
	write_json (os.path.join (pdir, 'rings.json'), kd.rings_table ())
	write_json (os.path.join (pdir, 'kit.json'), {'kit': kd.KIT, 'title': 'Stock parts', 'author': 'Orbiter', 'version': kd.VERSION,
		'families': kd.FAMILIES, 'propellants': kd.PROPELLANTS})

def verify (a):
	"""the same scripts give the same bytes: two full builds compared"""
	roots = []
	for k in (1, 2):
		root = tempfile.mkdtemp (prefix='partkit_verify%d_' % k, dir=a.work)
		b = argparse.Namespace (**vars (a)); b.out = root; b.work = os.path.join (root, 'work'); b.type = 'all'; b.blend = None; b.only = None
		os.makedirs (b.work)
		textures (b); build (b)
		roots.append (root)
	bad = n = 0
	for dp, dn, fn in os.walk (roots[0]):
		if os.path.relpath (dp, roots[0]).startswith ('work'): continue
		for f in fn:
			p1 = os.path.join (dp, f); p2 = os.path.join (roots[1], os.path.relpath (p1, roots[0]))
			n += 1
			if not os.path.exists (p2) or not filecmp.cmp (p1, p2, shallow=False): bad += 1; print ('DIFFERS', os.path.relpath (p1, roots[0]))
	# ... and against what is committed, when --out is the repository
	stale = 0
	for dp, dn, fn in os.walk (roots[0]):
		if os.path.relpath (dp, roots[0]).startswith ('work'): continue
		for f in fn:
			p1 = os.path.join (dp, f); p3 = os.path.join (a.out, os.path.relpath (p1, roots[0]))
			if not os.path.exists (p3) or not filecmp.cmp (p1, p3, shallow=False): stale += 1; print ('NOT AS COMMITTED', os.path.relpath (p1, roots[0]))
	print ('verify: %d files, %d differ between two builds, %d differ from %s' % (n, bad, stale, a.out))
	if not bad and not a.keep:
		for r in roots: shutil.rmtree (r)
	sys.exit (1 if bad else 0)

def main ():
	ap = argparse.ArgumentParser (description=__doc__.split ('\n')[0])
	ap.add_argument ('command', choices=['fetch', 'textures', 'build', 'sheets', 'verify'])
	ap.add_argument ('type', nargs='?', default='all')
	ap.add_argument ('--out', default=ROOT); ap.add_argument ('--work', default=os.path.join (ROOT, 'out', 'partkit-work'))
	ap.add_argument ('--src', default=os.path.join (ROOT, 'out', 'partkit-src'))
	ap.add_argument ('--blender', default='/snap/bin/blender')
	ap.add_argument ('--blend'); ap.add_argument ('--only'); ap.add_argument ('--keep', action='store_true')
	a = ap.parse_args ()
	os.makedirs (a.work, exist_ok=True)
	{'fetch': fetch, 'textures': textures, 'build': build, 'sheets': compose_sheets, 'verify': verify}[a.command] (a)

if __name__ == '__main__':
	main ()
