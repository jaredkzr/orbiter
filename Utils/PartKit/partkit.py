#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The stock parts kit's build driver (design 5, 2.3).

    partkit.py fetch                      download the CC0 sources (sources.json: URL, SHA-256) into the source folder
    partkit.py textures                   the shared materials and the decal sheet (mattex.py)
    partkit.py build <type|all> [--blend DIR] [--only MESH] [--lod1]
                                          run the builders in Blender: meshes, part files, family sheets;
                                          also writes Parts/Stock/rings.json and kit.json; --lod1 also writes
                                          each mesh's quarter-detail <mesh>_lod1.msh and the part files'
                                          trisLod1 (not part of the kit: off by default)
    partkit.py verify                     build everything twice into scratch folders and compare every byte
                                          (a baked sheet's normal map, *_norm.dds, may differ by one 8-bit step
                                          per texel: Cycles' normal bake is not exact from run to run)

Options: --out ROOT (default: the repository), --work DIR (default out/partkit-work), --src DIR (default
out/partkit-src), --blender PATH (default /snap/bin/blender), --threads N (Blender's threads; default PARTKIT_THREADS,
else all cores but two when the Orbiter lock is free at the start, else 8; the bakes give the same bytes at any
number). PARTKIT_LOCK names a lock file the Blender runs wait on (flock), for agents sharing a machine.

Quick looks: --device gpu (or PARTKIT_DEVICE=gpu) bakes on the GPU (HIP). A GPU bake is not the CPU's bytes, so a
GPU build never writes the tree: it goes to out/partkit-preview (its own work folder, seeded once from the CPU
work folder's bakes and materials so shared sheets come out whole). Copy what you want to look at into a build
folder, never into the source tree. What is committed is always built on the CPU, and verify always uses the CPU.
Verify (two full builds, hours) is for a lane's hand-back; while iterating, build the one type and part_check it.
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

ORBITER_LOCK = os.path.join (ROOT, 'out', 'perf-review', '.orbiter.lock')

def holds_orbiter_lock ():
	"""True when a parent process is already a flock on ORBITER_LOCK: taking it again would wait on ourselves forever."""
	pid = os.getppid ()
	while pid > 1:
		try:
			with open ('/proc/%d/cmdline' % pid, 'rb') as f: argv = f.read ().split (b'\0')
			with open ('/proc/%d/stat' % pid) as f: ppid = int (f.read ().rsplit (')', 1)[1].split ()[1])
		except (OSError, ValueError, IndexError):
			return False
		if argv and os.path.basename (argv[0]) == b'flock':
			i = 1   # flock's lock file is its first argument that is not an option
			while i < len (argv) and argv[i].startswith (b'-'):
				i += 2 if argv[i] in (b'-w', b'--timeout', b'-E', b'--conflict-exit-code') else 1
			if i < len (argv) and os.path.abspath (argv[i].decode (errors='replace')) == os.path.abspath (ORBITER_LOCK):
				return True
		pid = ppid
	return False
def default_threads ():
	"""PARTKIT_THREADS; else all cores but two when no Orbiter run holds its lock right now, else 8"""
	if os.environ.get ('PARTKIT_THREADS'): return int (os.environ['PARTKIT_THREADS'])
	n = os.cpu_count () or 8
	try:
		import fcntl
		with open (ORBITER_LOCK, 'a') as f:
			fcntl.flock (f, fcntl.LOCK_EX | fcntl.LOCK_NB); fcntl.flock (f, fcntl.LOCK_UN)
		return max (8, n - 2)
	except (OSError, BlockingIOError):
		return 8

def preview_dirs (a):
	"""a GPU build: its own output and work folders, seeded from the CPU work folder"""
	root = os.path.join (ROOT, 'out', 'partkit-preview')
	if os.path.abspath (a.out) == os.path.abspath (ROOT): a.out = root
	cpu_work = a.work
	a.work = os.path.join (root, 'work')
	for sub in ('mat', 'bake'):
		s, d = os.path.join (cpu_work, sub), os.path.join (a.work, sub)
		if os.path.isdir (s) and not os.path.isdir (d): shutil.copytree (s, d)
	for rel in (os.path.join ('Parts', kd.KIT), os.path.join ('Meshes', 'Kit'), os.path.join ('Textures', 'Kit')):
		s, d = os.path.join (ROOT, rel), os.path.join (a.out, rel)
		if os.path.isdir (s) and not os.path.isdir (d): shutil.copytree (s, d)
	os.makedirs (a.work, exist_ok=True)
	print ('PARTKIT GPU preview: writing to %s (not the tree)' % a.out)

def build (a):
	if getattr (a, 'device', 'cpu') == 'gpu': preview_dirs (a)
	types = part_types () if a.type == 'all' else [a.type]
	if not os.path.exists (os.path.join (a.work, 'mat', 'heights.json')): textures (a)
	for t in types:
		cmd = [a.blender, '-b', '--factory-startup', '-t', str (a.threads), '--python', os.path.join (HERE, 'blender_build.py'), '--', t, a.out, a.work]
		if a.blend: cmd += ['--blend', a.blend]
		if a.only: cmd += ['--only', a.only]
		if getattr (a, 'lod1', False): cmd += ['--lod1']
		log = os.path.join (a.work, 'build_%s.log' % t)
		if getattr (a, 'device', 'cpu') == 'gpu' and not holds_orbiter_lock (): cmd = ['flock', ORBITER_LOCK] + cmd   # (the GPU is shared with the Vulkan tests)
		if os.environ.get ('PARTKIT_LOCK'): cmd = ['flock', os.environ['PARTKIT_LOCK']] + cmd
		with open (log, 'w') as f: rc = subprocess.call (cmd, stdout=f, stderr=subprocess.STDOUT, env=dict (os.environ, PARTKIT_THREADS=str (a.threads), PARTKIT_DEVICE=getattr (a, 'device', 'cpu')))
		lines = open (log, errors='replace').read ().splitlines ()
		for l in lines:
			if l.startswith ('PARTKIT'): print (l)
		if rc != 0 or not any (l.startswith ('PARTKIT done') for l in lines):
			print ('\n'.join (lines[-30:]))
			raise SystemExit ('%s: the build failed (log: %s)' % (t, log))
	if a.type == 'all': compose_sheets (a)
	else:
		# (one type built: only the sheets its meshes are baked into are written again)
		built = [a.only] if a.only else []
		ppath = os.path.join (a.out, 'Parts', kd.KIT, a.type + '.part')
		if not a.only and os.path.exists (ppath):
			with open (ppath) as f: pt = json.load (f)
			for sz in pt['sizes']:
				m = sz['mesh']
				built += [x.split ('/')[-1] for x in (m.values () if isinstance (m, dict) else [m])]
		compose_sheets (a, built)
	pdir = os.path.join (a.out, 'Parts', kd.KIT)
	write_json (os.path.join (pdir, 'rings.json'), kd.rings_table ())
	write_json (os.path.join (pdir, 'kit.json'), {'kit': kd.KIT, 'title': 'Stock parts', 'author': 'Orbiter', 'version': kd.VERSION,
		'families': kd.FAMILIES, 'propellants': kd.PROPELLANTS, 'attitude': kd.ATTITUDE})

def _dds_bc5 (path):
	"""the first level of an ATI2 (BC5) file decoded: (height, width, 2) uint8, or None"""
	import numpy as np
	raw = open (path, 'rb').read ()
	if raw[:4] != b'DDS ' or raw[84:88] != b'ATI2': return None
	h, w = int.from_bytes (raw[12:16], 'little'), int.from_bytes (raw[16:20], 'little')
	nb = (h // 4) * (w // 4)
	blk = np.frombuffer (raw, np.uint8, nb * 16, 128).reshape (nb, 2, 8)
	out = np.empty ((nb, 16, 2), np.uint8)
	for c in range (2):
		a0, a1 = blk[:, c, 0].astype (np.int32), blk[:, c, 1].astype (np.int32)
		pal = np.empty ((nb, 8), np.int32)
		pal[:, 0], pal[:, 1] = a0, a1
		big = a0 > a1
		for k in range (1, 7): pal[:, k + 1] = np.where (big, ((7 - k) * a0 + k * a1) // 7, ((5 - k) * a0 + k * a1) // 5 if k < 5 else (0 if k == 5 else 255))
		bits = np.zeros (nb, np.uint64)
		for k in range (6): bits |= blk[:, c, 2 + k].astype (np.uint64) << np.uint64 (8 * k)
		for t in range (16): out[:, t, c] = pal[np.arange (nb), ((bits >> np.uint64 (3 * t)) & np.uint64 (7)).astype (np.int64)]
	return out.reshape (h // 4, w // 4, 4, 4, 2).transpose (0, 2, 1, 3, 4).reshape (h, w, 2)

def norm_map_steps (p1, p2, png1=None, png2=None):
	"""how two builds of a normal map differ: (texels that differ, the largest difference in 8-bit steps,
	what was compared). The maps the encoder was given (the builds' work/sheets/<name>_norm.png) are compared
	when both are at hand, else the files' first level, decoded."""
	import numpy as np
	if png1 and png2 and os.path.exists (png1) and os.path.exists (png2):
		from PIL import Image
		a, b = np.asarray (Image.open (png1).convert ('RGB'), np.int16), np.asarray (Image.open (png2).convert ('RGB'), np.int16)
		what = 'the maps before encoding'
	else:
		a, b = _dds_bc5 (p1), _dds_bc5 (p2)
		if a is None or b is None: return None
		a, b = a.astype (np.int16), b.astype (np.int16); what = 'the encoded files, decoded'
	if a.shape != b.shape: return None
	d = np.abs (a - b).max (axis=2)
	return int ((d > 0).sum ()), int (d.max ()), what

NORM_STEPS = 1     # a normal map may differ by this many 8-bit steps per texel between two builds

def verify (a):
	"""the same scripts give the same bytes: two full builds compared. One exception: a baked sheet's normal
	map (*_norm.dds) may differ by NORM_STEPS 8-bit steps per texel (Cycles' normal bake differs by a few
	float ulps from run to run, and now and then a value crosses a rounding step); how many texels differ
	is reported. Every other file must match byte for byte."""
	a.device = 'cpu'   # (what is committed is the CPU's bytes)
	roots = []
	for k in (1, 2):
		root = tempfile.mkdtemp (prefix='partkit_verify%d_' % k, dir=a.work)
		b = argparse.Namespace (**vars (a)); b.out = root; b.work = os.path.join (root, 'work'); b.type = 'all'; b.blend = None; b.only = None
		os.makedirs (b.work)
		textures (b); build (b)
		roots.append (root)
	def differs (p1, p2, png1, png2):
		"""None: the same bytes; else (within the tolerance, text)"""
		if os.path.exists (p2) and filecmp.cmp (p1, p2, shallow=False): return None
		if os.path.exists (p2) and p1.endswith ('_norm.dds'):
			r = norm_map_steps (p1, p2, png1, png2)
			if r is not None:
				return r[1] <= NORM_STEPS, '%d texels differ, by at most %d step%s (%s)' % (r[0], r[1], '' if r[1] == 1 else 's', r[2])
		return False, ''
	def sheet_png (work, f): return os.path.join (work, 'sheets', f[:-4] + '.png')
	bad = n = tol = 0
	for dp, dn, fn in os.walk (roots[0]):
		if os.path.relpath (dp, roots[0]).startswith ('work'): continue
		for f in sorted (fn):
			p1 = os.path.join (dp, f); p2 = os.path.join (roots[1], os.path.relpath (p1, roots[0]))
			n += 1
			r = differs (p1, p2, sheet_png (os.path.join (roots[0], 'work'), f), sheet_png (os.path.join (roots[1], 'work'), f))
			if r is None: continue
			if r[0]: tol += 1; print ('WITHIN TOLERANCE', os.path.relpath (p1, roots[0]) + ':', r[1])
			else: bad += 1; print ('DIFFERS', os.path.relpath (p1, roots[0]) + (': ' + r[1] if r[1] else ''))
	# ... and against what is committed, when --out is the repository
	stale = stol = 0
	for dp, dn, fn in os.walk (roots[0]):
		if os.path.relpath (dp, roots[0]).startswith ('work'): continue
		for f in sorted (fn):
			p1 = os.path.join (dp, f); p3 = os.path.join (a.out, os.path.relpath (p1, roots[0]))
			r = differs (p1, p3, None, None)
			if r is None: continue
			if r[0]: stol += 1; print ('AS COMMITTED WITHIN TOLERANCE', os.path.relpath (p1, roots[0]) + ':', r[1])
			else: stale += 1; print ('NOT AS COMMITTED', os.path.relpath (p1, roots[0]) + (': ' + r[1] if r[1] else ''))
	print ('verify: %d files, %d differ between two builds (%d more are normal maps within %d step), %d differ from %s (%d more within the tolerance)' % (n, bad, tol, NORM_STEPS, stale, a.out, stol))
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
	ap.add_argument ('--lod1', action='store_true')
	ap.add_argument ('--threads', type=int, default=None)
	ap.add_argument ('--device', choices=['cpu', 'gpu'], default=os.environ.get ('PARTKIT_DEVICE', 'cpu'))
	a = ap.parse_args ()
	if a.threads is None: a.threads = default_threads ()
	os.makedirs (a.work, exist_ok=True)
	{'fetch': fetch, 'textures': textures, 'build': build, 'sheets': compose_sheets, 'verify': verify}[a.command] (a)

if __name__ == '__main__':
	main ()
