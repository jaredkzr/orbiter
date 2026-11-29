#!/usr/bin/env python3
# [flights] The Flights workbench's input test's ship: the kit's pilot ship (Tests/Kit/KitPilot) as class
# <cls>, with two canned flights in its flights folder (the recorder's format, Src/Orbiter/Creator/
# FlightLog.h): flight 1 flown by an older version (its tank 400 kg lighter), turned late; flight 2 by the
# current one. Usage: FlightsFixture.py <source tree> <out dir> <class>
import gzip, json, math, os, struct, sys

src, out, cls = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs (out, exist_ok=True)
text = open (os.path.join (src, 'Tests', 'Kit', 'KitPilot', 'vessel.def')).read ().replace ('"KitPilot"', '"%s"' % cls)
open (os.path.join (out, 'vessel.def'), 'w').write (text)
plain = '\n'.join (l for l in text.split ('\n') if not l.lstrip ().startswith ('//'))
d = json.loads (plain)
old = json.loads (plain)
for p in old['parts']:
	if p['id'] == 'tank': p['mass'] = p['mass'] - 400
old_text = json.dumps (old, indent=1)
COLS = ['alt', 'airspeed', 'pitch', 'load', 'dynp', 'mass', 'thrust', 'in_main', 'in_pitch', 'in_warp', 'tank:main']

def flight (n, deftext, turn, tcut, dv, outcome):
	fd = os.path.join (out, 'flights', str (n))
	os.makedirs (os.path.join (fd, 'def'), exist_ok=True)
	open (os.path.join (fd, 'def', 'vessel.def'), 'w').write (deftext)
	ev = [{'t': 0, 'type': 'start', 'vessel': cls}, {'t': 2.0, 'type': 'liftoff', 'vessel': cls}, {'t': 40.0, 'type': 'max q', 'vessel': cls, 'q': 30000},
		{'t': 60.0, 'type': 'input', 'what': 'main', 'value': 0.7}, {'t': tcut, 'type': 'cutoff', 'vessel': cls}, {'t': tcut + 60, 'type': 'apoapsis', 'vessel': cls}]
	head = {'format': 1, 'flight': n, 'class': cls, 'title': d['meta'].get ('title', cls), 'ship': cls, 'when': '2026-11-28 1%d:00' % n,
		'starred': False, 'hash': 'v%d' % n, 'outcome': outcome, 'status': 'finished', 'ended': True, 'fromRestart': False,
		'summary': {'duration': tcut + 80, 'highest': 60000 + 1000 * n, 'topLoad': 2.4 + 0.1 * n, 'topQ': 30000, 'hottest': 400, 'dvUsed': dv,
			'fuelLeft': {'ship': 0.02 * n}},
		'dv': {'delivered': dv, 'gained': dv - 1600, 'gravity': 1200, 'drag': 200, 'steering': 200 + 100 * (n == 1)},
		'goals': [{'goal': 'Highest point at least 50 km', 'kind': 'highest', 'status': 'met', 'value': 60000}],
		'events': ev, 'restarts': [], 'stages': [{'title': 'Pilot ship', 'colour': [0.3, 0.75, 0.9]}],
		'vessels': [{'name': cls, 'member': 'ship', 'class': cls, 'columns': COLS}]}
	json.dump (head, open (os.path.join (fd, 'flight.json'), 'w'), indent=1)
	with gzip.open (os.path.join (fd, 'data.bin'), 'wb') as g:
		g.write (b'ORBFLOG2')
		for i in range (int ((tcut + 80) * 2)):
			t = i * 0.5
			tt = max (0.0, t - 2)
			h = min (0.5 * 25 * tt * tt / (1 + tt / 50), 60000 + 1000 * n)
			pitch = 90.0 if h < turn else max (5.0, 90 - (h - turn) / 1000 * 3)
			burn = 2 <= t < tcut
			x = [h, 25 * tt / (1 + tt / 100), pitch, 2.0 if burn else 0.0, 30000 * math.exp (-((t - 40) / 25) ** 2), 18000 - (120 * min (t, tcut) if burn or t >= tcut else 0),
				1.1e6 if burn else 0.0, (0.7 if t >= 60 else 1.0) if burn else 0.0, 0.3 if 20 < t < 25 else 0.0, 1.0, max (0.0, 12000 - 120 * t)]
			b = struct.pack ('<%df' % len (x), *x)
			planes = bytes (b[4 * k + j] for j in range (4) for k in range (len (x)))
			g.write (struct.pack ('<IId', 0, len (x), t) + planes)

flight (1, old_text, 4000, 110, 3200, 'in flight')
flight (2, text, 1500, 120, 3400, 'in flight')
print ('FlightsFixture: %s with 2 flights' % out)
