#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The pilot ship: a definition assembled from the five pilot parts of the
stock kit (design 5, M1), as the editor's catalogue will assemble ships:
each part names its kit mesh and carries a copy of the part file's mass,
nodes and hulls, so nothing is decomposed at load.

    pilotdef.py            write Tests/Kit/KitPilot/vessel.def
    pilotdef.py --check    fail when the committed file is not what the part files give

The ship (its z axis the stack's, standing on its tail): a 3.0 m tank, the
large kerosene engine under it, four large legs on the tank's aft skirt, a
2.0 m stack decoupler and the crew pod on top. The engine's thruster, the
pod's twelve attitude jets and the cockpit camera are given in their
parts' frames (design 5, 7.1).
"""

import json, math, os, sys

HERE = os.path.dirname (os.path.abspath (__file__))
ROOT = os.path.normpath (os.path.join (HERE, '..', '..'))
sys.path.insert (0, HERE)
import kitdefs as kd
import kitread as kr

OUT = os.path.join (ROOT, 'Tests', 'Kit', 'KitPilot', 'vessel.def')
LEG_Z = 0.75                              # the legs' mount height on the tank [m]
LEG_AZ = [112.5, 22.5, 292.5, 202.5]      # clockwise seen from the nose: the first three give the ground plane

def node (e, nid):
	return next (n for n in e['nodes'] if n['id'] == nid)

def build ():
	tt, tank = kr.entry ('tank', '30x06', 'painted')
	et, eng = kr.entry ('engine_kero_l', '30')
	dt, dec = kr.entry ('decoupler', '20')
	pt, pod = kr.entry ('pod', '20')
	lt, leg = kr.entry ('leg', 'l')
	L = tank['length']
	R = tank['diameter'] / 2
	parts = [kr.def_part ('tank', tt, tank)]
	parts.append (kr.def_part ('engine', et, eng, pos=(0, 0, 0), attach={'to': 'tank', 'node': 'aft', 'at': 'fwd'}))
	parts.append (kr.def_part ('decoupler', dt, dec, pos=(0, 0, L), attach={'to': 'tank', 'node': 'fwd', 'at': 'aft'}))
	zp = L + dec['length']
	parts.append (kr.def_part ('pod', pt, pod, pos=(0, 0, zp), attach={'to': 'decoupler', 'node': 'fwd', 'at': 'aft'}))
	legs = []
	for i, az in enumerate (LEG_AZ):
		a = math.radians (az)
		pos = (R * math.cos (a), R * math.sin (a), LEG_Z)
		rot = (0, 0, az - 90.0)            # the leg's +y (out of its mount plane) to the radial direction
		lid = 'leg%d' % (i + 1)
		legs.append ((lid, pos, rot))
		parts.append (kr.def_part (lid, lt, leg, pos=pos, rot=rot, extra={'parent': 'tank',
			'kit': {'type': 'Stock/leg', 'size': 'l', 'version': lt['version'], 'sym': 'legs'}}))
		p = parts[-1]; p['attach'] = {'to': 'tank', 'surface': {'pos': [round (c, 5) for c in pos], 'normal': [round (math.cos (a), 6), round (math.sin (a), 6), 0]}}
		del p['parent']
	fam = kd.FAMILIES[eng.get ('family', et.get ('family'))]
	th = eng['thrusters'][0]
	capacity = round (tank['volumes']['tank'] * tt['makes']['tank']['fill'] * kd.PROPELLANTS[fam['propellant']])
	td = leg['touchdown'][0]['pos']
	spec = leg.get ('touchdownSpec', {'stiffness': 2e6, 'damping': 2e5, 'mu': 1.0})
	feet = [{'part': lid, 'pos': td, 'stiffness': spec['stiffness'], 'damping': spec['damping'], 'mu': spec.get ('mu', 1.0), 'muLng': spec.get ('mu', 1.0)} for lid, _, _ in legs]
	# with the legs up the ship sits on its nozzle's rim
	rim = 0.6
	zb = th['pos'][2]
	belly = [{'pos': [round (rim * math.cos (math.radians (az)), 4), round (rim * math.sin (math.radians (az)), 4), zb], 'stiffness': 5e6, 'damping': 5e5, 'mu': 1.0, 'muLng': 1.0}
		for az in (90.0, 330.0, 210.0)]
	comps = []
	for lid, _, _ in legs:
		a = kr.def_animation ('gear', lid, leg['animations'][0])
		for c in a['components']:
			c['id'] = '%s_%s' % (lid, c['id'])
			if 'parent' in c: c['parent'] = '%s_%s' % (lid, c['parent'])
			comps.append (c)
	view = pod['views'][0]
	# the thrusters, each in its part's frame (design 5, 7.1): the engine's, and the pod's attitude jets
	thrusters = [{'id': 'main', 'part': 'engine', 'pos': th['pos'], 'dir': th['dir'], 'thrust': eng['thrust'], 'isp': round (fam['ispVac'] * kd.G0, 1),
		'ispRef': round (fam['ispSl'] * kd.G0, 1), 'tank': 'main',
		'exhausts': [{'length': 14, 'width': 1.5}], 'plume': {'type': fam['plume']}, 'gimbal': eng.get ('gimbal', {'range': 6, 'rate': 20}), 'from': 'engine'}]
	jets = [t for t in pod.get ('thrusters', []) if t.get ('group') == 'rcs']
	for t in jets:
		thrusters.append ({'id': t['id'], 'part': 'pod', 'pos': t['pos'], 'dir': t['dir'], 'thrust': RCS_THRUST, 'isp': round (RCS_ISP * kd.G0, 1), 'tank': 'rcs',
			'plume': {'type': 'rcs'}, 'from': 'pod'})
	groups = {'main': ['main']}
	if jets: groups['rcs'] = rcs_groups ([(t['id'], kr.place ((0, 0, zp), (0, 0, 0), t['pos']), t['dir']) for t in jets], cg_of (parts))
	d = {
		'format': 1, 'class': 'KitPilot',
		'meta': {'title': 'Kit pilot ship', 'description': 'The five pilot parts of the stock kit: crew pod, stack decoupler, 3.0 m tank, large kerosene engine, four landing legs',
			'author': 'Utils/PartKit/pilotdef.py'},
		'size': 7,
		'parts': parts,
		'tanks': [{'id': 'main', 'capacity': capacity, 'from': ['tank']}, {'id': 'rcs', 'capacity': RCS_PROPELLANT, 'from': ['pod']}],
		'thrusters': thrusters,
		'groups': groups,
		'gear': {'sets': [{'id': 'legs', 'when': 'anim:gear >= 1', 'points': feet}, {'id': 'nozzle', 'points': belly}]},
		'animations': [{'id': 'gear', 'initial': 1, 'start': 1, 'duration': 4.0, 'sound': 'gear', 'components': comps}],
		'actions': [{'id': 'gear', 'label': 'Landing legs up/down', 'key': 'G', 'do': {'toggle': 'gear'}, 'enabledWhen': '!contact'}],
		'cockpit': {'camera': {'part': 'pod', 'pos': view['pos'], 'dir': view['dir']}},
	}
	return d

RCS_THRUST, RCS_ISP, RCS_PROPELLANT = 400.0, 220.0, 120.0     # an attitude jet [N], [s]; the pod's attitude propellant [kg]

def cg_of (parts):
	m = sum (p['mass'] for p in parts)
	c = [0.0, 0.0, 0.0]
	for p in parts:
		q = kr.place (p.get ('pos', (0, 0, 0)), p.get ('rot', (0, 0, 0)), p.get ('cg', (0, 0, 0)))
		for i in range (3): c[i] += p['mass'] * q[i] / m
	return c

def rcs_groups (jets, cg):
	"""Orbiter's twelve attitude groups from where the jets are and push (id, position, thrust direction;
	design frame: +x right, +y up, +z forward). A jet is in a group when it gives at least 35 % of the
	most any jet gives to that motion."""
	eff = {}
	for jid, p, f in jets:
		x, y, z = [p[i] - cg[i] for i in range (3)]
		pitch = z * f[1] - y * f[2]          # nose towards +y
		yaw = z * f[0] - x * f[2]            # nose towards +x (right)
		bank = x * f[1] - y * f[0]           # right side up (a roll to the left)
		eff[jid] = {'pitchup': pitch, 'pitchdown': -pitch, 'yawright': yaw, 'yawleft': -yaw, 'bankleft': bank, 'bankright': -bank,
			'right': f[0], 'left': -f[0], 'up': f[1], 'down': -f[1], 'forward': f[2], 'back': -f[2]}
	out = {}
	for g in ('pitchup', 'pitchdown', 'yawleft', 'yawright', 'bankleft', 'bankright', 'right', 'left', 'up', 'down', 'forward', 'back'):
		top = max (e[g] for e in eff.values ())
		out[g] = [jid for jid, _, _ in jets if top > 1e-6 and eff[jid][g] >= 0.35 * top]
	return out

def _thr_line (d, parts, i, cg):
	t = d['thrusters'][i]
	part = next (p for p in parts if p['id'] == t['part'])
	pos = kr.place (part.get ('pos', (0, 0, 0)), part.get ('rot', (0, 0, 0)), t['pos'])
	dr = kr.turn (part.get ('rot', (0, 0, 0)), t['dir'])
	n = math.sqrt (sum (c * c for c in dr))
	return '\t\t{ id = "%s", index = %d, pos = {x = %.5f, y = %.5f, z = %.5f}, dir = {x = %.6f, y = %.6f, z = %.6f} },' % (
		t['id'], i, pos[0] - cg[0], pos[1] - cg[1], pos[2] - cg[2], dr[0] / n, dr[1] / n, dr[2] / n)

def expect (d):
	"""what the scenario test holds the loaded ship to (Script/Tests/KitPilot_expect.lua)"""
	parts = d['parts']
	m = sum (p['mass'] for p in parts)
	# the centre of gravity along the axis: the parts' stated ones (all on or about the axis)
	def cgz (p):
		return kr.place (p.get ('pos', (0, 0, 0)), p.get ('rot', (0, 0, 0)), p.get ('cg', (0, 0, 0)))[2]
	cg = sum (p['mass'] * cgz (p) for p in parts) / m
	foot = d['gear']['sets'][0]['points'][0]
	leg = next (p for p in parts if p['id'] == foot['part'])
	fz = kr.place (leg['pos'], leg['rot'], foot['pos'])[2]
	lines = ['-- written by Utils/PartKit/pilotdef.py with Tests/Kit/KitPilot/vessel.def: do not edit', 'return {',
		'\tnparts = %d,' % len (parts), '\templtymass = 0,'.replace ('empltymass = 0', 'emptymass = %s' % json.dumps (m)),
		'\tthrust = %s, nthrusters = %d,' % (json.dumps (d['thrusters'][0]['thrust']), len (d['thrusters'])),
		'\tfootz = %s, nozzlez = %s,   -- from the centre of gravity (the empty ship\'s: the origin)' % (json.dumps (round (fz - cg, 4)), json.dumps (round (d['gear']['sets'][1]['points'][0]['pos'][2] - cg, 4))),
		'\tthrusterpos = {   -- in the vessel\'s frame (from its centre of gravity)',
		] + [_thr_line (d, parts, i, cg_of (parts)) for i in (0, 1, len (d['thrusters']) - 1)] + ['\t},',
		'\tparts = {']
	for p in parts: lines.append ('\t\t%s = { nhull = %d, mass = %s },' % (p['id'], len (p['collision']['hulls']), json.dumps (p['mass'])))
	lines += ['\t},', '}', '']
	return '\n'.join (lines)

EXPECT = os.path.join (ROOT, 'Script', 'Tests', 'KitPilot_expect.lua')

def dumps (o, ind=0):
	"""as partlib.dumps: arrays of numbers on one line"""
	sp = '  ' * ind
	flat = lambda x: isinstance (x, (int, float, str, bool)) or x is None
	if isinstance (o, dict):
		if not o: return '{}'
		if all (flat (v) or (isinstance (v, list) and all (flat (c) for c in v)) for v in o.values ()) and len (json.dumps (o)) < 150:
			return '{ ' + ', '.join ('%s: %s' % (json.dumps (k), dumps (v)) for k, v in o.items ()) + ' }'
		return '{\n' + ',\n'.join ('%s  %s: %s' % (sp, json.dumps (k), dumps (v, ind + 1)) for k, v in o.items ()) + '\n' + sp + '}'
	if isinstance (o, list):
		if all (flat (c) for c in o) or all (isinstance (c, list) and all (flat (x) for x in c) for c in o): return json.dumps (o)
		return '[\n' + ',\n'.join (sp + '  ' + dumps (c, ind + 1) for c in o) + '\n' + sp + ']'
	return json.dumps (o)

HEAD = '''// The kit pilot ship (design 5, M1): written by Utils/PartKit/pilotdef.py from the stock kit's part
// files (Parts/Stock/*.part); do not edit by hand. Used by Scenario.KitPilotTest; Kit.PilotDef checks it
// against the part files.
'''

def main ():
	d = build ()
	text = HEAD + dumps (d) + '\n'
	ex = expect (d)
	if '--check' in sys.argv:
		ok = os.path.exists (OUT) and open (OUT).read () == text and os.path.exists (EXPECT) and open (EXPECT).read () == ex
		print ('pilotdef: %s %s' % (OUT, 'is what the part files give' if ok else 'DIFFERS from what the part files give (run pilotdef.py)'))
		sys.exit (0 if ok else 1)
	os.makedirs (os.path.dirname (OUT), exist_ok=True)
	with open (OUT, 'w', newline='\n') as f: f.write (text)
	with open (EXPECT, 'w', newline='\n') as f: f.write (ex)
	print ('wrote', OUT, 'and', EXPECT)

if __name__ == '__main__':
	main ()
