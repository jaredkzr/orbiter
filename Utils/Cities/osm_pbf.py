#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
"""
Take what a city's map file needs out of a regional extract of OpenStreetMap
(*.osm.pbf): streets, railways, water, coast, parks, land use. No buildings.

    python3 -I osm_pbf.py <name> <lat> <lng> <km> <file.osm.pbf> <raw folder>

<km>: the map's side, or <east-west>x<north-south>.

Writes <raw folder>/<name>_pbf.json.gz, which osm_build.py reads: also how many
nodes the file has in every 250 m of the box, which shows where the extract ends. It downloads
nothing. The data are (c) OpenStreetMap contributors, Open Database License 1.0
(https://www.openstreetmap.org/copyright). The format:
https://wiki.openstreetmap.org/wiki/PBF_Format

The file is read three times (relations, then their ways and the tagged ones,
then the nodes of these), so that only what is wanted is held in memory. Its
contents are not trusted: sizes are held to the format's limits, every length
is checked, and nothing in it is run or used as a name.
"""
import datetime, gzip, json, math, re, struct, sys, zlib
import numpy as np

HEAD_MAX, BLOB_MAX = 64 * 1024, 32 * 1024 * 1024 # (the format's limits [bytes])

# what is wanted: (tag, its values, other tags' values that rule it out ('.': any))
def rule (key, vals, **no): return key.encode (), frozenset (v.encode () for v in vals.split ('|')), [(k.encode (), re.compile (v.encode ())) for k, v in no.items ()]
WAYS = [
	rule ('highway', 'motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street|pedestrian|motorway_link|trunk_link|primary_link|secondary_link|tertiary_link'),
	rule ('highway', 'service', service='driveway|parking_aisle|drive-through|emergency_access', access='private|no'),
	rule ('railway', 'rail|light_rail|subway|tram', tunnel='^yes$', service='.'),
	rule ('natural', 'coastline') ]
AREAS = [
	rule ('natural', 'water|wood|beach|wetland'), rule ('waterway', 'riverbank|dock'),
	rule ('leisure', 'park|garden|golf_course|pitch|stadium|nature_reserve'),
	rule ('landuse', 'residential|commercial|retail|industrial|railway|forest|grass|cemetery|recreation_ground|allotments|farmland|meadow|construction|military|port|basin|reservoir|quarry'),
	rule ('amenity', 'parking|university|school|hospital', parking='underground|multi-storey'),
	rule ('aeroway', 'aerodrome'), rule ('place', 'square') ]

def wanted (tags, rules): return any (tags.get (k) in v and not any (n in tags and r.search (tags[n]) for n, r in no) for k, v, no in rules)

def varint (b, i):
	v = s = 0
	while True:
		c = b[i]; i += 1 # (past the end: IndexError)
		v |= (c & 127) << s
		if c < 128: return v, i
		s += 7
		if s > 63: raise ValueError ('a number of more than 64 bits')

def fields (b):
	"""a message's fields: (number, value: int, or bytes)"""
	i, n = 0, len (b)
	while i < n:
		t, i = varint (b, i); w = t & 7
		if w == 0: v, i = varint (b, i)
		else:
			if w == 2: l, i = varint (b, i)
			elif w in (1, 5): l = 8 if w == 1 else 4
			else: raise ValueError ('unknown wire type %d' % w)
			if i + l > n: raise ValueError ('a field reaches past its message')
			v = b[i:i+l]; i += l
		yield t >> 3, v

def packed (b, signed=False):
	"""a packed field's numbers"""
	a = np.frombuffer (b, np.uint8)
	if not len (a): return np.zeros (0, np.int64)
	end = np.flatnonzero (a < 128)
	if not len (end) or end[-1] != len (a) - 1: raise ValueError ('a packed field is cut off')
	start = np.concatenate (([0], end[:-1] + 1)); size = end - start + 1
	if size.max () > 10: raise ValueError ('a number of more than 64 bits')
	v = np.zeros (len (end), np.uint64)
	for k in range (int (size.max ())):
		m = size > k
		v[m] |= (a[start[m] + k] & 127).astype (np.uint64) << np.uint64 (7 * k)
	if signed: return (v >> np.uint64 (1)).astype (np.int64) ^ -(v & np.uint64 (1)).astype (np.int64)
	return v.astype (np.int64)

def one (m, k, default=None):
	r = default
	for n, v in m:
		if n == k: r = v
	return r

def sint (v): return v - (1 << 64) if v >= 1 << 63 else v # (int64)

def blobs (path):
	"""the file's blocks: (type, content)"""
	with open (path, 'rb') as f:
		while True:
			h = f.read (4)
			if not h: return
			if len (h) < 4: raise ValueError ('the file is cut off')
			n = struct.unpack ('>I', h)[0]
			if n > HEAD_MAX: raise ValueError ('a head of %d bytes' % n)
			h = f.read (n); m = list (fields (h)); kind, size = one (m, 1), one (m, 3)
			if len (h) < n or not isinstance (size, int) or size > BLOB_MAX: raise ValueError ('a bad block')
			b = f.read (size)
			if len (b) < size: raise ValueError ('the file is cut off')
			m = list (fields (b)); raw, z, full = one (m, 1), one (m, 3), one (m, 2, 0)
			if raw is None:
				if z is None: raise ValueError ('a block packed in a way this tool does not read (only zlib)')
				if full > BLOB_MAX: raise ValueError ('a block of %d bytes' % full)
				d = zlib.decompressobj (); raw = d.decompress (z, BLOB_MAX)
				if len (raw) != full: raise ValueError ('a block is not as long as it says')
			yield bytes (kind), raw

class Block:
	def __init__ (s, raw):
		s.groups, st = [], b''
		s.gran, s.la0, s.ln0 = 100, 0, 0
		for n, v in fields (raw):
			if n == 1: st = v
			elif n == 2: s.groups.append (v)
			elif n == 17: s.gran = v
			elif n == 19: s.la0 = sint (v)
			elif n == 20: s.ln0 = sint (v)
		s.str = [v for n, v in fields (st) if n == 1]
	def tags (s, keys, vals): return { s.str[a]: s.str[b] for a, b in zip (packed (keys).tolist (), packed (vals).tolist ()) }

def text (t): return { k.decode ('utf-8', 'replace'): v.decode ('utf-8', 'replace') for k, v in t.items () }

def main ():
	name, lat, lng, path, out = sys.argv[1], *map (float, sys.argv[2:4]), sys.argv[5], sys.argv[6]
	ew, ns = [float (v) for v in (sys.argv[4].split ('x') * 2)[:2]]
	if not re.fullmatch (r'[a-z0-9]+', name): sys.exit ('a name of small letters and digits')
	h = ns / 2 / 111.195; w = ew / 2 / 111.195 / math.cos (math.radians (lat))
	box = [round (v * 1e7) for v in (lat - h, lat + h, lng - w, lng + w)]
	cny, cnx = int (ns * 4), int (ew * 4); count = np.zeros (cny * cnx, np.int64)
	date, rels, member = '', [], set ()
	# the relations
	for kind, raw in blobs (path):
		if kind == b'OSMHeader':
			m = list (fields (raw))
			for n, v in m:
				if n == 4 and v not in (b'OsmSchema-V0.6', b'DenseNodes'): sys.exit ('the file needs a feature this tool does not know: %r' % v[:40])
			if one (m, 32): date = datetime.datetime.fromtimestamp (one (m, 32), datetime.timezone.utc).strftime ('%Y-%m-%dT%H:%M:%SZ')
			continue
		if kind != b'OSMData': continue
		B = Block (raw)
		for g in B.groups:
			for n, v in fields (g):
				if n != 4: continue
				r = dict (fields (v)); t = B.tags (r.get (2, b''), r.get (3, b''))
				if t.get (b'type') != b'multipolygon' or not wanted (t, AREAS): continue
				ids, types, roles = np.cumsum (packed (r.get (9, b''), True)).tolist (), packed (r.get (10, b'')).tolist (), packed (r.get (8, b'')).tolist ()
				ms = [(i, B.str[o].decode ('utf-8', 'replace')) for i, y, o in zip (ids, types, roles) if y == 1]
				rels.append ((r[1], text (t), ms)); member.update (i for i, _ in ms)
	# the ways
	ways, need = {}, []
	ALL = WAYS + AREAS; KEYS = { k for k, _, _ in ALL }
	for kind, raw in blobs (path):
		if kind != b'OSMData': continue
		B = Block (raw); keys = { i for i, s in enumerate (B.str) if s in KEYS }
		for g in B.groups:
			for n, v in fields (g):
				if n != 3: continue
				r = dict (fields (v)); k = r.get (2, b''); inrel = r[1] in member
				if not inrel and (not k or keys.isdisjoint (k if max (k) < 128 else packed (k).tolist ())): continue
				t = B.tags (k, r.get (3, b'')); tagged = wanted (t, ALL)
				if not tagged and not inrel: continue
				refs = np.cumsum (packed (r.get (8, b''), True))
				ways[r[1]] = (text (t) if tagged else None, refs); need.append (refs)
	# their nodes
	need = np.unique (np.concatenate (need)) if need else np.zeros (0, np.int64)
	pla, pln = np.full (len (need), 1 << 62, np.int64), np.zeros (len (need), np.int64)
	for kind, raw in blobs (path):
		if kind != b'OSMData' or not len (need): continue
		B = Block (raw)
		def put (ids, la, ln):
			la, ln = (np.rint ((o + B.gran * v) / 100).astype (np.int64) for o, v in ((B.la0, la), (B.ln0, ln)))
			j, i = (la - box[0]) * cny // (box[1] - box[0]), (ln - box[2]) * cnx // (box[3] - box[2]); m = (j >= 0) & (j < cny) & (i >= 0) & (i < cnx)
			np.add.at (count, j[m] * cnx + i[m], 1)
			at = np.minimum (np.searchsorted (need, ids), len (need) - 1); m = need[at] == ids; at = at[m]
			pla[at] = la[m]; pln[at] = ln[m]
		for g in B.groups:
			for n, v in fields (g):
				if n == 2:
					d = dict (fields (v)); ids, la, ln = (np.cumsum (packed (d.get (k, b''), True)) for k in (1, 8, 9))
					if not len (ids) == len (la) == len (ln): raise ValueError ('nodes without places')
					put (ids, la, ln)
				elif n == 1:
					d = dict (fields (v)); z = lambda x: (x >> 1) ^ -(x & 1)
					put (np.array ([z (d[1])]), np.array ([z (d[8])]), np.array ([z (d[9])]))
	def line (refs):
		at = np.searchsorted (need, refs); la, ln = pla[at], pln[at]; ok = la < 1 << 62
		return la[ok], ln[ok]
	def near (la, ln): return len (la) and la.max () >= box[0] and la.min () <= box[1] and ln.max () >= box[2] and ln.min () <= box[3]
	geom = lambda p: [{ 'lat': a / 1e7, 'lon': o / 1e7 } for a, o in zip (p[0].tolist (), p[1].tolist ())]
	n = [0, 0]
	with gzip.open ('%s/%s_pbf.json.gz' % (out, name), 'wt', compresslevel=6) as f:
		f.write ('{"osm3s":{"timestamp_osm_base":%s},"nodes":%s,"elements":[' % (json.dumps (date), json.dumps ([cny, cnx, count.tolist ()], separators=(',', ':')))); sep = ''
		for i, (t, refs) in ways.items ():
			if t is None: continue
			p = line (refs)
			if not near (*p): continue
			f.write (sep + json.dumps ({ 'type': 'way', 'id': i, 'tags': t, 'geometry': geom (p) }, separators=(',', ':'))); sep = ',\n'; n[0] += 1
		for i, t, ms in rels:
			g = [(j, o, line (ways[j][1])) for j, o in ms if j in ways]
			if not any (near (*p) for _, _, p in g): # (or all around the city)
				if not g or not near (np.concatenate ([p[0] for _, _, p in g]), np.concatenate ([p[1] for _, _, p in g])): continue
			f.write (sep + json.dumps ({ 'type': 'relation', 'id': i, 'tags': t, 'members': [{ 'type': 'way', 'ref': j, 'role': o, 'geometry': geom (p) } for j, o, p in g] }, separators=(',', ':'))); sep = ',\n'; n[1] += 1
		f.write (']}\n')
	print ('%s: %d ways and %d relations of the city, of %d and %d in the file, data of %s' % (name, *n, len (ways), len (rels), date))
main ()
