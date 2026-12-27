#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
"""
Make a city's map file (Config/Cities/OpenStreetMap/<name>.ocm) from what
osm_pbf.py took out of a regional extract.

    python3 -I osm_build.py <name> <lat> <lng> <km> <raw folder> <out folder>

<km>: the map's side, or <east-west>x<north-south>.

The result is a derivative database of OpenStreetMap: (c) OpenStreetMap
contributors, Open Database License 1.0. It is no part of the MIT licensed
code and data; the files' own LICENCE.txt goes with them. This program is not
affected.

File (little endian): "OCM1", centre lat, lng [deg], half extent in lat, lng
[deg] (4 doubles), date of the data (12 characters), numbers of ways and
areas (2 int32), then six streams, each with its size unpacked and packed
(2 int32) and packed by zlib: ways' heads (class, flags, layer, lanes, width
[0.1 m, 0: unknown] as uint8, layer signed; number of points as varint),
ways' points, areas' heads (kind uint8, number of rings varint, points a ring
varint), areas' points, where the map reaches, and one spare. Points: lat, lng in 2e-6 deg from the
centre, zigzag varints, each the change from the one before it in its stream.
Ways that meet share a point exactly.
Where the map reaches: empty (all of the box), or columns, rows (2 uint16) and a
byte a cell from the south west corner on: 128 and more within, between the
cells' centres in proportion. An extract ends at a border, not at the box.
"""
import glob, gzip, json, math, os, struct, sys, zlib
import numpy as np

U = 2e-6            # unit of the points [deg]
K = 111195. * U     # ... [m of latitude]

CLASS = { 'motorway': 0, 'trunk': 1, 'primary': 2, 'secondary': 3, 'tertiary': 4, 'unclassified': 5, 'residential': 5, 'living_street': 6, 'pedestrian': 7, 'service': 8,
	'motorway_link': 9, 'trunk_link': 9, 'primary_link': 10, 'secondary_link': 10, 'tertiary_link': 10 }
RAIL = { 'rail': 12, 'light_rail': 13, 'tram': 14, 'subway': 12 }
ONEWAY, BRIDGE, ROUND, RESIDENTIAL, PASSAGE = 1, 2, 4, 8, 16
WATER, PARK, WOOD, GRASS, RESID, COMMERCE, RETAIL, INDUSTRY, RAILWAY, PARKING, FARM, SCHOOL, SQUARE, SAND, WORKS, AIRPORT, PITCH, CEMETERY, SEA, RIVER = range (1, 21)

def area_kind (t):
	n, l, u, a = t.get ('natural'), t.get ('leisure'), t.get ('landuse'), t.get ('amenity')
	if n == 'water' or t.get ('waterway') in ('riverbank', 'dock') or u in ('basin', 'reservoir'):
		if t.get ('water') == 'wastewater' or t.get ('intermittent') == 'yes': return None
		return RIVER if t.get ('water') in ('river', 'canal', 'oxbow', 'lock', 'harbour') or t.get ('waterway') in ('riverbank', 'dock') else WATER
	if l == 'pitch': return PITCH
	if l in ('park', 'garden', 'golf_course', 'nature_reserve'): return PARK
	if n == 'wood' or u == 'forest': return WOOD
	if n == 'wetland': return GRASS
	if n == 'beach': return SAND
	if a == 'parking': return PARKING if t.get ('parking', 'surface') in ('surface', 'street_side', 'lane') else None
	if t.get ('highway') == 'pedestrian' or t.get ('place') == 'square': return SQUARE
	if t.get ('aeroway') == 'aerodrome': return AIRPORT
	if u == 'cemetery': return CEMETERY
	if u in ('grass', 'recreation_ground', 'meadow'): return GRASS
	if u in ('allotments',): return PARK
	if u == 'farmland': return FARM
	if a in ('university', 'school', 'hospital') or l == 'stadium': return SCHOOL
	return { 'residential': RESID, 'commercial': COMMERCE, 'retail': RETAIL, 'industrial': INDUSTRY, 'port': INDUSTRY, 'military': INDUSTRY, 'railway': RAILWAY, 'construction': WORKS, 'quarry': WORKS }.get (u)

def number (s, lo, hi):
	try: v = float (str (s).replace ('m', '').strip ())
	except ValueError: return 0
	return v if lo <= v <= hi else 0

def simplify (p, keep, tol, kx):
	"""Douglas-Peucker; p: points [U], keep: indices that stay"""
	n = len (p); on = [False] * n
	ks = sorted (set (keep) | { 0, n - 1 })
	for i in ks: on[i] = True
	stack = list (zip (ks, ks[1:]))
	while stack:
		a, b = stack.pop ()
		if b - a < 2: continue
		ax, ay = p[a][1] * kx, p[a][0] * K; dx, dy = p[b][1] * kx - ax, p[b][0] * K - ay; l = math.hypot (dx, dy)
		best, at = tol, -1
		for i in range (a + 1, b):
			x, y = p[i][1] * kx - ax, p[i][0] * K - ay
			d = abs (x * dy - y * dx) / l if l > .01 else math.hypot (x, y)
			if l > .01:
				t = (x * dx + y * dy) / (l * l)
				if t < 0: d = math.hypot (x, y)
				elif t > 1: d = math.hypot (x - dx, y - dy)
			if d > best: best, at = d, i
		if at >= 0: on[at] = True; stack += [(a, at), (at, b)]
	return [q for q, o in zip (p, on) if o]

def clip_ring (r, box):
	for ax, lim, sg in ((0, box[0], 1), (0, box[1], -1), (1, box[2], 1), (1, box[3], -1)):
		out = []
		for i in range (len (r)):
			a, b = r[i - 1], r[i]; fa, fb = (a[ax] - lim) * sg, (b[ax] - lim) * sg
			if (fa >= 0) != (fb >= 0):
				f = fa / (fa - fb); q = [round (a[k] + (b[k] - a[k]) * f) for k in (0, 1)]; q[ax] = lim; out.append (tuple (q))
			if fb >= 0: out.append (b)
		r = out
		if len (r) < 3: return []
	return r

def join (ways):
	"""rings of ways of node ids that meet at their ends"""
	ends = {}; ways = [list (w) for w in ways if len (w) > 1]; rings = []; used = [False] * len (ways)
	for i, w in enumerate (ways):
		for e in (w[0], w[-1]): ends.setdefault (e, []).append (i)
	for i, w in enumerate (ways):
		if used[i]: continue
		used[i] = True; r = list (w)
		while r[0] != r[-1]:
			nx = [k for k in ends.get (r[-1], ()) if not used[k]]
			if not nx: break
			k = nx[0]; used[k] = True; v = ways[k]
			r += v[1:] if v[0] == r[-1] else v[-2::-1]
		rings.append (r)
	return rings

def dissolve (areas):
	"""water areas that share a part of their border made one (a river comes in pieces): the shared parts out.
	One drawn over another (both lie on the same side of a line: a dock that is also a part of its harbour) stays by itself"""
	edges, size = [], []
	for _, rs in areas:
		e = set ()
		for r in rs:
			for a, b in zip (r, r[1:]):
				if a != b: e ^= { (a, b) if a < b else (b, a) } # (twice in one area: between two of its parts)
		edges.append (e); size.append (abs (sum (r[i][0] * r[i + 1][1] - r[i + 1][0] * r[i][1] for r in rs[:1] for i in range (len (r) - 1))))
	seen, up, alone, grid = {}, list (range (len (areas))), set (), {}
	for i, e in enumerate (edges):
		for k in e: seen.setdefault (k, []).append (i)
	def left (i, k): # (whether an area lies to the left of one of its edges)
		if i not in grid: grid[i] = np.array ([[*a, *b] for a, b in edges[i]])
		(ay, ax), (by, bx) = k; l = math.hypot (bx - ax, by - ay); y, x = (ay + by) / 2 + (bx - ax) / l * 1e-8, (ax + bx) / 2 - (by - ay) / l * 1e-8
		g = grid[i]; m = (g[:, 0] > y) != (g[:, 2] > y); g = g[m]
		return bool (np.count_nonzero (g[:, 1] + (g[:, 3] - g[:, 1]) * (y - g[:, 0]) / (g[:, 2] - g[:, 0]) < x) & 1)
	for k, v in seen.items ():
		if len (v) < 2: continue
		side = {}
		for i in sorted (v, key=lambda i: -size[i]): # (the largest stays)
			if i not in alone and side.setdefault (left (i, k), i) != i: alone.add (i)
	def root (i):
		while up[i] != i: up[i] = up[up[i]]; i = up[i]
		return i
	for v in seen.values ():
		v = [i for i in v if i not in alone]
		for i in v[1:]: up[root (i)] = root (v[0])
	group = {}
	for i in range (len (areas)): group.setdefault (root (i), []).append (i)
	for g in group.values ():
		if len (g) == 1: yield areas[g[0]]; continue
		kind = RIVER if any (areas[i][0] == RIVER for i in g) else WATER
		e = set ()
		for i in g: e ^= edges[i]
		yield kind, join (sorted (e))

def coast (lines, box):
	"""sea areas (land to the left of a coast line): the lines cut at the box and closed along it, the sea to the right"""
	def inside (p): return box[0] <= p[0] <= box[1] and box[2] <= p[1] <= box[3]
	def where (p): # (a place on the box's border, clockwise: lat up on the west side, east along the north, down the east, west along the south)
		la, ln = p; H, W = box[1] - box[0], box[3] - box[2]
		d = [abs (ln - box[2]), abs (la - box[1]), abs (ln - box[3]), abs (la - box[0])]; k = d.index (min (d))
		return [la - box[0], H + ln - box[2], H + W + box[1] - la, 2 * H + W + box[3] - ln][k]
	def cut (a, b): # (the part of a segment in the box)
		t0, t1 = 0., 1.
		for ax, lo, hi in ((0, box[0], box[1]), (1, box[2], box[3])):
			d = b[ax] - a[ax]
			if d == 0:
				if not lo <= a[ax] <= hi: return None
				continue
			u, v = (lo - a[ax]) / d, (hi - a[ax]) / d
			if u > v: u, v = v, u
			t0, t1 = max (t0, u), min (t1, v)
		if t0 >= t1: return None
		f = lambda t: tuple (round (a[k] + (b[k] - a[k]) * t) for k in (0, 1))
		return f (t0), f (t1), t0 > 0, t1 < 1
	rings, parts = [], []
	for l in lines:
		if l[0] == l[-1] and all (inside (p) for p in l): rings.append (('land' if sum (a[1] * b[0] - b[1] * a[0] for a, b in zip (l, l[1:])) < 0 else 'sea', l[:-1])); continue
		cur = []
		for a, b in zip (l, l[1:]):
			c = cut (a, b)
			if not c: 
				if len (cur) > 1: parts.append (cur)
				cur = []; continue
			if c[2] or not cur:
				if len (cur) > 1: parts.append (cur)
				cur = [c[0]]
			cur.append (c[1])
			if c[3]: parts.append (cur); cur = []
		if len (cur) > 1: parts.append (cur)
	P = 2 * (box[1] - box[0] + box[3] - box[2]); H, W = box[1] - box[0], box[3] - box[2]
	corners = [(H, (box[1], box[2])), (H + W, (box[1], box[3])), (2 * H + W, (box[0], box[3])), (P, (box[0], box[2]))]
	# (the sea is right of the line: from its end the border is followed clockwise ... to the next line's start)
	left = parts[:]; sea = []
	while left:
		r = list (left.pop ()); s0 = where (r[0])
		for _ in range (len (parts) + 1):
			e = where (r[-1])
			cand = [((where (q[0]) - e) % P, i) for i, q in enumerate (left)] + [((s0 - e) % P, -1)]
			d, i = min (cand)
			for c, p in sorted (((c - e) % P, p) for c, p in corners):
				if 0 < c < d: r.append (p)
			if i < 0: break
			r += left.pop (i)
		sea.append (r)
	land = [r for k, r in rings if k == 'land']; sea += [r for k, r in rings if k == 'sea']
	return sea, land

def cover (n, box, seas):
	"""where the extract has anything (n: its nodes by cells): gaps of up to 2 km closed, roads that stick out left off, half a cell in from the border; the sea counts"""
	ny, nx, c = n; m = np.array (c).reshape (ny, nx) >= 25
	for r in seas: # (even-odd at the cells' centres)
		la = box[0] + (np.arange (ny) + .5) * (box[1] - box[0]) / ny; ln = box[2] + (np.arange (nx) + .5) * (box[3] - box[2]) / nx; o = np.zeros ((ny, nx), bool)
		for a, b in zip (r, r[1:] + r[:1]):
			if a[0] == b[0]: continue
			j = np.flatnonzero ((la > min (a[0], b[0])) & (la <= max (a[0], b[0])))
			o[j] ^= ln[None] < (a[1] + (b[1] - a[1]) * (la[j] - a[0]) / (b[0] - a[0]))[:, None]
		m |= o
	def reach (m, r, edge): # (what lies within r cells of it)
		p = np.pad (m, r, constant_values=edge); o = np.zeros_like (m)
		for y in range (-r, r + 1):
			for x in range (-r, r + 1):
				if x * x + y * y <= r * r + 1: o |= p[r + y:r + y + ny, r + x:r + x + nx]
		return o
	def fill (m): # (holes: what is not joined to the box's border)
		out = np.zeros ((ny + 2, nx + 2), bool); out[0] = True; free = np.pad (~m, 1, constant_values=True)
		while True:
			g = out.copy (); g[1:] |= out[:-1]; g[:-1] |= out[1:]; g[:, 1:] |= out[:, :-1]; g[:, :-1] |= out[:, 1:]; g &= free
			if (g == out).all (): return ~out[1:-1, 1:-1]
			out = g
	m = ~reach (~reach (m, 4, False), 4, False)  # (closed; the box's border as if it went on)
	m = fill (m); m = reach (~reach (~m, 3, False), 3, False) # (opened)
	if m.mean () > .995: return b'', 1.
	v = np.pad (m.astype (float), 2, 'edge'); k = (1, 4, 6, 4, 1)
	v = sum (w * v[i:i + ny] for i, w in enumerate (k)) / 16; v = sum (w * v[:, i:i + nx] for i, w in enumerate (k)) / 16
	v = np.clip ((v - .72) * 4 + .5, 0, 1) # (its middle half a cell further in; steep: whole soon)
	return struct.pack ('<2H', nx, ny) + np.rint (v * 255).astype (np.uint8).tobytes (), float (m.mean ())

def varint (out, v):
	v = v << 1 if v >= 0 else (-v << 1) - 1
	while v > 127: out.append (v & 127 | 128); v >>= 7
	out.append (v)

def main ():
	name, lat0, lng0, raw, out = sys.argv[1], *map (float, sys.argv[2:4]), sys.argv[5], sys.argv[6]
	ew, ns = [float (v) for v in (sys.argv[4].split ('x') * 2)[:2]]
	hla = ns / 2 / 111.195; hln = ew / 2 / 111.195 / math.cos (math.radians (lat0)); kx = K * math.cos (math.radians (lat0))
	box = tuple (round (v / U) for v in (-hla, hla, -hln, hln))
	node, way, rel, date, nodes = {}, {}, {}, '', None
	for f in sorted (glob.glob ('%s/%s_*.json.gz' % (raw, name))):
		d = json.loads (gzip.open (f).read ()); date = max (date, d['osm3s']['timestamp_osm_base'][:10]); nodes = d.get ('nodes', nodes)
		def pid (g): # (points without numbers: ways that meet share the place exactly)
			k = (g['lat'], g['lon']); node[k] = (round ((k[0] - lat0) / U), round ((k[1] - lng0) / U)); return k
		nr = { e['id']: pid (e) for e in d['elements'] if e['type'] == 'node' } # (older answers: numbered nodes)
		for e in d['elements']:
			if e['type'] == 'way' and 'nodes' in e: e['nodes'] = [nr[k] for k in e['nodes'] if k in nr]
			if e['type'] == 'way' and 'geometry' in e: e['nodes'] = [pid (g) for g in e['geometry'] if g]
			for m in e.get ('members', ()):
				if m.get ('geometry') and m['ref'] not in way: way[m['ref']] = ([pid (g) for g in m['geometry'] if g], {})
			if e['type'] == 'node': continue
			if e['type'] == 'way':
				if e['id'] not in way or 'tags' in e: way[e['id']] = (e.get ('nodes', []), e.get ('tags', {}))
			else: rel[e['id']] = e
	# the ways
	ws, use = [], {}
	for i, (n, t) in way.items ():
		h, r = t.get ('highway'), t.get ('railway')
		c = CLASS.get (h) if h else RAIL.get (r)
		if c is None or len (n) < 2 or t.get ('area') == 'yes' or t.get ('indoor') == 'yes': continue
		if t.get ('tunnel', 'no') not in ('no', 'building_passage') or t.get ('location') == 'underground' or (t.get ('covered') == 'yes' and c != 5): continue
		if r and t.get ('railway') == 'subway' and number (t.get ('layer', 0), -9, -1): continue
		fl = 0; ow = t.get ('oneway'); jn = t.get ('junction')
		if ow in ('yes', '1', '-1', 'true') or jn in ('roundabout', 'circular') or (c == 0 and ow != 'no') or (h == 'motorway_link' and ow != 'no'): fl |= ONEWAY
		if t.get ('bridge', 'no') not in ('no', 'footbridge'): fl |= BRIDGE
		if jn in ('roundabout', 'circular'): fl |= ROUND
		if h == 'residential': fl |= RESIDENTIAL
		if t.get ('tunnel') == 'building_passage': fl |= PASSAGE
		n = [k for k in n if k in node]
		if ow == '-1': n.reverse ()
		ws.append ((c, fl, int (number (t.get ('layer', 0), -5, 5)), int (number (t.get ('lanes', 0), 1, 12)), int (10 * number (t.get ('width', 0), 2.5, 25)), n))
		for k in set (n): use[k] = use.get (k, 0) + 1
	WH, WP, AH, AP = (bytearray () for _ in range (4))
	pla = pln = 0; nw = np = 0
	inb = lambda p: box[0] <= p[0] <= box[1] and box[2] <= p[1] <= box[3]
	for c, fl, layer, lanes, width, n in sorted (ws, key=lambda w: (node[w[5][0]][0] // 4500, node[w[5][0]][1]) if w[5] else (0, 0)):
		runs, cur = [], []
		for k in n:
			if inb (node[k]): cur.append (k)
			else: runs.append (cur); cur = []
		runs.append (cur)
		for r in runs:
			if len (r) < 2: continue
			p = [node[k] for k in r]
			p = simplify (p, [i for i, k in enumerate (r) if use[k] > 1], .3, kx)
			p = [q for i, q in enumerate (p) if not i or q != p[i - 1]]
			if len (p) < 2: continue
			WH += struct.pack ('<BBbBB', c, fl, layer, lanes, width); varint (WH, len (p))
			for la, ln in p: varint (WP, la - pla); varint (WP, ln - pln); pla, pln = la, ln
			nw += 1; np += len (p)
	# the areas
	ar, water = [], []
	for i, (n, t) in way.items ():
		if len (n) < 4 or n[0] != n[-1] or (t.get ('highway') and not (t.get ('highway') == 'pedestrian' and t.get ('area') == 'yes')): continue
		k = area_kind (t)
		if k in (WATER, RIVER): water.append ((k, [n]))
		elif k: ar.append ((k, [[node[q] for q in n[:-1] if q in node]]))
	for e in rel.values ():
		k = area_kind (e.get ('tags', {}))
		if not k: continue
		rs = join ([way[m['ref']][0] for m in e.get ('members', ()) if m['type'] == 'way' and m['ref'] in way])
		rs = [r for r in rs if r[0] == r[-1] and len (r) > 3]
		if k in (WATER, RIVER):
			if rs: water.append ((k, rs))
			continue
		rs = [[node[q] for q in r[:-1] if q in node] for r in rs]
		if rs: ar.append ((k, rs))
	for k, rs in dissolve (water):
		rs = [[node[q] for q in r[:-1] if q in node] for r in rs if r[0] == r[-1] and len (r) > 3]
		if rs: ar.append ((k, rs))
	cl = [[node[q] for q in r if q in node] for r in join ([n for n, t in way.values () if t.get ('natural') == 'coastline'])]
	if cl:
		sea, land = coast ([l for l in cl if len (l) > 1], box)
		if sea or land:
			if not sea: sea = [[(box[0], box[2]), (box[1], box[2]), (box[1], box[3]), (box[0], box[3])]] # (islands only)
			ar.append ((SEA, sea + land))
	seen, shared = {}, set () # (places where two waters meet: both keep them, so that no strip of land comes between)
	for i, (k, rs) in enumerate (ar):
		if k in (WATER, SEA, RIVER):
			for q in { p for r in rs for p in r }:
				if seen.setdefault (q, i) != i: shared.add (q)
	area = lambda r: abs (sum (a[1] * b[0] - b[1] * a[0] for a, b in zip (r, r[1:] + r[:1]))) * .5 * kx * K
	small = { WATER: 120, RIVER: 120, GRASS: 500, PARKING: 300, PARK: 250, WOOD: 400, SQUARE: 150, PITCH: 250 }
	pla = pln = 0; na = nap = 0; tot = {}
	big = []
	for k, rs in ar:
		o = []
		for r in rs:
			r = clip_ring (r, box)
			if len (r) < 3: continue
			r = simplify (r + r[:1], [len (r) // 2] + ([i for i, q in enumerate (r) if q in shared] if k in (WATER, SEA, RIVER) else []), .5 if k in (WATER, SEA, RIVER) else 1., kx)[:-1]
			if len (r) >= 3 and area (r) >= small.get (k, 800) * (.5 if o else 1.): o.append (r)
		if o: big.append ((max (map (area, o)), k, o))
	for A, k, o in sorted (big, key=lambda x: -x[0]): # (the largest first: smaller ones lie on them)
		AH.append (k); varint (AH, len (o))
		for r in o:
			varint (AH, len (r)); nap += len (r)
			for la, ln in r: varint (AP, la - pla); varint (AP, ln - pln); pla, pln = la, ln
		na += 1; tot[k] = tot.get (k, 0) + 1
	CV, share = cover (nodes, box, [r for k, rs in ar if k == SEA for r in rs]) if nodes else (b'', 1.)
	os.makedirs (out, exist_ok=True); path = '%s/%s.ocm' % (out, name)
	with open (path + '.part', 'wb') as f:
		f.write (b'OCM1' + struct.pack ('<4d', lat0, lng0, hla, hln) + date.encode ().ljust (12, b'\0') + struct.pack ('<2i', nw, na))
		for s in (WH, WP, AH, AP, CV, b''):
			z = zlib.compress (bytes (s), 9); f.write (struct.pack ('<2i', len (s), len (z)) + z)
	os.replace (path + '.part', path)
	print ('%s: %d ways of %d points, %d areas of %d points %s, data of %s, %.0f %% of the box covered, %.2f MB (%s)' % (path, nw, np, na, nap, tot, date, share * 100, os.path.getsize (path) / 1e6, ' '.join ('%d' % len (zlib.compress (bytes (s), 9)) for s in (WH, WP, AH, AP))))
main ()
