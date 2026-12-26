#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License
"""
Fetch what a city's map file needs from OpenStreetMap (Overpass API): streets,
railways, water, coast, parks, land use. No buildings.

    osm_fetch.py <name> <lat> <lng> <km> <raw folder> [tiles a side, default 3]

One request at a time, some seconds apart; every answer is kept (gzip) and
never asked for twice. Asked for: tags and each line's points (no node
numbers, no metadata), compressed. The data are (c) OpenStreetMap contributors, Open
Database License 1.0 (https://www.openstreetmap.org/copyright). Service rules:
https://dev.overpass-api.de/overpass-doc/en/preface/commons.html (some 10000
requests and 1 GB a day at most; for many cities take a regional extract).
"""
import gzip, http.client, json, math, os, sys, time, urllib.error, urllib.parse, urllib.request

URL = 'https://overpass-api.de/api/interpreter'
WAYS = [
	'["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street|pedestrian|motorway_link|trunk_link|primary_link|secondary_link|tertiary_link)$"]',
	'["highway"="service"]["service"!~"driveway|parking_aisle|drive-through|emergency_access"]["access"!~"private|no"]',
	'["railway"~"^(rail|light_rail|subway|tram)$"]["tunnel"!="yes"]["service"!~"."]',
	'["natural"="coastline"]' ]
AREAS = [
	'["natural"~"^(water|wood|beach|wetland)$"]', '["waterway"~"^(riverbank|dock)$"]',
	'["leisure"~"^(park|garden|golf_course|pitch|stadium|nature_reserve)$"]',
	'["landuse"~"^(residential|commercial|retail|industrial|railway|forest|grass|cemetery|recreation_ground|allotments|farmland|meadow|construction|military|port|basin|reservoir|quarry)$"]',
	'["amenity"~"^(parking|university|school|hospital)$"]["parking"!~"underground|multi-storey"]',
	'["aeroway"="aerodrome"]', '["place"="square"]' ]

def main ():
	name, lat, lng, km, out = sys.argv[1], *map (float, sys.argv[2:5]), sys.argv[5]
	n = int (sys.argv[6]) if len (sys.argv) > 6 else 3
	os.makedirs (out, exist_ok=True)
	h = km / 2 / 111.195; w = h / math.cos (math.radians (lat))
	for i in range (n):
		for j in range (n):
			path = '%s/%s_%dx%d_%d_%d.json.gz' % (out, name, n, n, i, j)
			if os.path.exists (path): continue
			b = '(%.5f,%.5f,%.5f,%.5f)' % (lat - h + 2 * h * i / n, lng - w + 2 * w * j / n, lat - h + 2 * h * (i + 1) / n, lng - w + 2 * w * (j + 1) / n)
			q = '[out:json][timeout:300][maxsize:1000000000];(' + ''.join ('way%s%s;' % (f, b) for f in WAYS + AREAS) + ');out tags geom qt;(' + ''.join ('relation["type"="multipolygon"]%s%s;' % (f, b) for f in AREAS) + ');out body geom qt;'
			for attempt in range (6):
				try:
					t = time.time ()
					r = urllib.request.Request (URL, urllib.parse.urlencode ({ 'data': q }).encode (), { 'User-Agent': 'city-map-tool/1.0', 'Accept-Encoding': 'gzip' })
					with urllib.request.urlopen (r, timeout=400) as f: d = f.read (); hd = f.headers; gz = hd.get ('Content-Encoding') == 'gzip'
					raw = gzip.decompress (d) if gz else d
					e = json.loads (raw)
					if 'remark' in e and 'error' in e['remark']: raise RuntimeError (e['remark'])
					with open (path + '.part', 'wb') as f: f.write (gzip.compress (raw, 6))
					os.replace (path + '.part', path)
					print ('%s: %d elements, %.1f MB, %s (%.1f), %.0f s, data of %s' % (path, len (e['elements']), len (d) / 1e6, 'compressed' if gz else 'not compressed: ' + str (hd.get ('Content-Encoding')), len (raw) / 1e6, time.time () - t, e['osm3s']['timestamp_osm_base']), flush=True)
					break
				except (http.client.IncompleteRead, urllib.error.HTTPError, urllib.error.URLError, RuntimeError, TimeoutError, ConnectionError) as x:
					print ('%s: %s, again later' % (path, x), flush=True); time.sleep ((300 if isinstance (x, http.client.IncompleteRead) else 60) * (attempt + 1))
			else: sys.exit ('giving up: ' + path)
			time.sleep (5)
main ()
