#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
"""
A city's map file from a regional extract in one go: osm_pbf.py, osm_build.py,
then a check of the result and a plot of it.

    python3 -I osm_city.py <name> <file.osm.pbf> [<lat> <lng> <km>] [--out <folder>] [--places <file>]
    python3 -I osm_city.py --plot <file.ocm> <out.png> [<lat> <lng> <km> <pixels>]

<km>: the map's side, or <east-west>x<north-south>. Without a place: the box in
the extract's own head (for an extract of one city; at most 62 km a side).
--out: where <name>.ocm goes (Config/Cities/OpenStreetMap).
--places: lines "<lat> <lng> water|land|green|bridge <name>", known places to
find in the map. A plot <name>.png is left in the current folder.

It downloads nothing. It reads the extract as untrusted data (osm_pbf.py). The
.ocm file and its plots are derived from OpenStreetMap, (c) OpenStreetMap
contributors, Open Database License 1.0.

What a new city needs besides (Config/Cities, all written by hand):
  OpenStreetMap/LICENCE.txt   its line in the contents and the date
  Earth.cfg          MAPSTYLE <name> <style>; a REGION if the made-up country about it needs one
  Earth_quarters.txt    its quarters, where the style alone does not tell them
  Earth_downtowns.txt   its towers
The game finds the .ocm file by itself.
"""
import collections, math, os, struct, subprocess, sys, tempfile, zlib
import numpy as np

K, U, MOST = 111195., 2e-6, 62.
WET, GREEN = (1, 19, 20), (2, 3, 4, 17, 18)
WAYS = 'motorway trunk primary secondary tertiary street living pedestrian service ramp link - rail lightrail tram'.split ()
AREAS = '- water park wood grass homes offices shops industry rail parking farm school square sand works airport pitch cemetery sea river'.split ()

def numbers (b):
	a = np.frombuffer (b, np.uint8); end = np.flatnonzero (a < 128); st = np.concatenate (([0], end[:-1] + 1)) if len (end) else end; v = np.zeros (len (end), np.int64)
	for k in range (10):
		m = end - st >= k
		if not m.any (): break
		v[m] |= (a[st[m] + k].astype (np.int64) & 127) << (7 * k)
	return (v >> 1) ^ -(v & 1)

def varint (s, i):
	v = k = 0
	while True:
		c = s[i]; i += 1; v |= (c & 127) << k; k += 7
		if c < 128: return (v >> 1) ^ -(v & 1), i

class Map:
	"""an .ocm file, read as the game reads it"""
	def __init__ (s, path):
		b = open (path, 'rb').read ()
		if b[:4] != b'OCM1': sys.exit ('not a map file')
		s.lat, s.lng, s.hla, s.hln = struct.unpack ('<4d', b[4:36]); s.date = b[36:48].rstrip (b'\0').decode (); nw, na = struct.unpack ('<2i', b[48:56]); o = 56; S = []
		for _ in range (6):
			n, z = struct.unpack ('<2i', b[o:o+8]); S.append (zlib.decompress (b[o+8:o+8+z]) if n else b''); o += 8 + z
		P, A = (numbers (S[k]).reshape (-1, 2).cumsum (0) * U + [s.lat, s.lng] for k in (1, 3)); s.size, s.points = len (b), (len (P), len (A))
		s.ways, s.areas = [], []; i = k = 0
		for _ in range (nw): c, f = S[0][i], S[0][i+1]; n, i = varint (S[0], i + 5); s.ways.append ((c, f, P[k:k+n])); k += n
		assert k == len (P) and i == len (S[0]); i = k = 0
		for _ in range (na):
			t = S[2][i]; nr, i = varint (S[2], i + 1); rs = []
			for _ in range (nr): n, i = varint (S[2], i); rs.append (A[k:k+n]); k += n
			s.areas.append ((t, rs))
		assert k == len (A) and i == len (S[2])
		s.cover = np.frombuffer (S[4][4:], np.uint8).reshape (struct.unpack ('<2H', S[4][:4])[::-1]) if S[4] else None
		s.kx = K * math.cos (math.radians (s.lat))
	def inside (s, kinds, la, ln):
		for t, rs in s.areas:
			if t not in kinds: continue
			o = False
			for a in rs:
				b = np.roll (a, 1, 0); m = (a[:, 0] > la) != (b[:, 0] > la)
				if m.any (): o ^= bool (np.count_nonzero (a[m, 1] + (b[m, 1] - a[m, 1]) * (la - a[m, 0]) / (b[m, 0] - a[m, 0]) < ln) & 1)
			if o: return True
		return False
	def bridge (s, la, ln): # (how far the nearest one is [m])
		best = 1e9
		for c, f, p in s.ways:
			if not f & 2: continue
			x, y = (p[:, 1] - ln) * s.kx, (p[:, 0] - la) * K
			if min (abs (x).min (), abs (y).min ()) > 2000: continue
			dx, dy = np.diff (x), np.diff (y); t = np.clip (-(x[:-1] * dx + y[:-1] * dy) / np.maximum (dx * dx + dy * dy, 1e-9), 0, 1)
			best = min (best, np.hypot (x[:-1] + t * dx, y[:-1] + t * dy).min ())
		return best
	def report (s):
		n, l, a = collections.Counter (w[0] for w in s.ways), collections.Counter (), collections.Counter ()
		for c, _, p in s.ways: l[c] += np.hypot (np.diff (p[:, 1]) * s.kx, np.diff (p[:, 0]) * K).sum () / 1e3
		for t, rs in s.areas: a[t] += max (.5 * abs (np.dot (p[:, 1], np.roll (p[:, 0], 1)) - np.dot (p[:, 0], np.roll (p[:, 1], 1))) for p in rs) * s.kx * K / 1e6
		print ('%.2f MB, %.1f x %.1f km, data of %s; %d ways (%d points), %d areas (%d), %d bridges' % (s.size / 1e6, 2 * s.hln * s.kx / 1e3, 2 * s.hla * K / 1e3, s.date, len (s.ways), s.points[0], len (s.areas), s.points[1], sum (1 for w in s.ways if w[1] & 2)))
		print ('  ways [km]: ' + ', '.join ('%s %d' % (WAYS[c], l[c]) for c in sorted (n)))
		c = collections.Counter (t for t, _ in s.areas); print ('  areas [km2, outer rings]: ' + ', '.join ('%s %.0f (%d)' % (AREAS[t], a[t], c[t]) for t in sorted (a)))
	def places (s, path):
		bad = 0
		for l in open (path, encoding='utf-8'):
			f = l.split (None, 3)
			if len (f) < 4 or l[0] in ';#': continue
			la, ln, want, name = float (f[0]), float (f[1]), f[2], f[3].strip ()
			if want == 'bridge': d = s.bridge (la, ln); ok = d < 60.; got = '%.0f m off' % d
			else: ok = s.inside (GREEN if want == 'green' else WET, la, ln) == (want != 'land'); got = want if ok else 'not ' + want
			bad += not ok; print ('  %-5s %s: %s' % ('ok' if ok else 'WRONG', name, got))
		return bad
	def plot (s, out, la=None, ln=None, km=None, px=1900):
		from PIL import Image, ImageDraw
		if la is None: la, ln, km = s.lat, s.lng, 2 * s.hln * s.kx / 1e3
		high = min (km * 9 / 16 if km < 30 else 2 * s.hla * K / 1e3, 2 * s.hla * K / 1e3); kx = K * math.cos (math.radians (la)); q = px / (km * 1e3); H = int (high * 1e3 * q)
		im = Image.new ('RGB', (px, H), (246, 244, 240)); d = ImageDraw.Draw (im)
		at = lambda p: [((o - ln) * kx * q + px / 2, H / 2 - (a - la) * K * q) for a, o in p.tolist ()]
		off = lambda p: (p[:, 0].min () - la) * K * q > H / 2 or (p[:, 0].max () - la) * K * q < -H / 2 or (p[:, 1].min () - ln) * kx * q > px / 2 or (p[:, 1].max () - ln) * kx * q < -px / 2
		col = { 1: (90, 140, 220), 20: (70, 120, 210), 19: (60, 110, 200), 2: (180, 215, 160), 3: (140, 190, 120), 4: (195, 220, 165), 18: (170, 200, 170), 17: (150, 210, 170), 11: (225, 220, 180), 9: (200, 190, 205), 8: (220, 205, 215), 7: (240, 205, 195), 6: (240, 220, 205), 5: (236, 234, 230), 12: (238, 232, 205), 16: (205, 205, 220), 14: (240, 235, 220), 15: (214, 208, 190), 10: (228, 228, 232), 13: (240, 235, 225) }
		for t, rs in sorted (s.areas, key=lambda a: a[0] in WET):
			if all (off (r) for r in rs): continue
			if len (rs) == 1: d.polygon (at (rs[0]), fill=col[t]); continue
			m = np.zeros ((H, px), bool)
			for r in rs:
				if not off (r): i = Image.new ('L', (px, H), 0); ImageDraw.Draw (i).polygon (at (r), fill=255); m ^= np.asarray (i) > 0
			im.paste (col[t], (0, 0), Image.fromarray ((m * 255).astype (np.uint8)))
		wide = [28, 18, 14, 11, 9, 7, 6, 5, 4, 8, 8, 0, 3, 3, 2]; main_ = [(200, 80, 90), (220, 130, 80), (235, 180, 90), (240, 215, 120)]
		for c, f, p in sorted (s.ways, key=lambda w: -w[0]):
			if not off (p): d.line (at (p), fill=(120, 120, 130) if c >= 12 else main_[c] if c < 4 else (255, 255, 255) if q > .03 and c < 9 else (170, 170, 170), width=max (1, round (wide[c] * q)))
		if s.cover is not None: # (red: where the extract ends)
			ny, nx = s.cover.shape; g = s.cover >= 128
			for j in range (ny - 1):
				for i in range (nx - 1):
					e = g[j:j+2, i:i+2]
					if e.any () and not e.all (): x, y = at (np.array ([[s.lat - s.hla + (j + 1) * 2 * s.hla / ny, s.lng - s.hln + (i + 1) * 2 * s.hln / nx]]))[0]; d.ellipse ([x - 2, y - 2, x + 2, y + 2], fill=(255, 0, 0))
		t = '© OpenStreetMap contributors'; w = d.textlength (t); d.rectangle ([px - w - 12, H - 18, px, H], fill=(255, 255, 255)); d.text ((px - w - 6, H - 15), t, fill=(60, 60, 60))
		im.save (out)

def box_of (path):
	"""the box in the extract's head: lat, lng, km"""
	with open (path, 'rb') as f: b = f.read (1 << 16)
	def fields (b):
		i = 0
		def v ():
			nonlocal i; r = s = 0
			while True:
				c = b[i]; i += 1; r |= (c & 127) << s; s += 7
				if c < 128 or s > 63: return r
		while i < len (b):
			t = v ()
			if t & 7 == 0: yield t >> 3, v ()
			elif t & 7 == 2: n = v (); yield t >> 3, b[i:i+n]; i += n
			else: raise ValueError ('a head this tool does not know')
	n = struct.unpack ('>I', b[:4])[0]; h = dict (fields (b[4:4+n])); m = dict (fields (b[4+n:4+n+h[3]]))
	if h.get (1) != b'OSMHeader' or 3 not in m: sys.exit ('no head at the start of the file')
	h = dict (fields (zlib.decompressobj ().decompress (m[3], 1 << 20)))
	if 1 not in h: sys.exit ('the extract does not say its box: give <lat> <lng> <km>')
	w, e, n, s = ((x >> 1 ^ -(x & 1)) / 1e9 for x in (dict (fields (h[1]))[k] for k in (1, 2, 3, 4)))
	la, ln = (n + s) / 2, (e + w) / 2; ew, ns = (e - w) * K * math.cos (math.radians (la)) / 1e3 + .5, (n - s) * K / 1e3 + .5
	if max (ew, ns) > MOST: sys.exit ('the extract is %.0f x %.0f km large: give <lat> <lng> <km>' % (ew, ns))
	return '%.3f' % la, '%.3f' % ln, '%.1fx%.1f' % (ew, ns)

def main ():
	a = sys.argv[1:]
	if a and a[0] == '--plot': v = [float (x) for x in a[3:]]; Map (a[1]).plot (a[2], *v[:3], *map (int, v[3:])); return
	opt = {}
	for k in ('--out', '--places'):
		if k in a: i = a.index (k); opt[k] = a[i + 1]; del a[i:i+2]
	if len (a) not in (2, 5): sys.exit (__doc__)
	here = os.path.dirname (os.path.abspath (__file__)); out = opt.get ('--out', os.path.join (here, '../../Config/Cities/OpenStreetMap'))
	name, path = a[:2]; box = a[2:] or box_of (path); print (name, *box, flush=True)
	with tempfile.TemporaryDirectory (prefix='osm_') as raw:
		for tool, x in (('osm_pbf.py', [path, raw]), ('osm_build.py', [raw, out])): subprocess.run ([sys.executable, '-I', os.path.join (here, tool), name, *box, *x], check=True)
	m = Map ('%s/%s.ocm' % (out, name)); m.report (); m.plot (name + '.png')
	if '--places' in opt and m.places (opt['--places']): sys.exit ('some places are not where they should be')
main ()
