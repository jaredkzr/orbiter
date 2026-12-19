# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The DeltaGlider V's hull (DG-V M3): geometry from hull.json, every moving part its own group.

    python3 Utils/VesselKit/DeltaGliderV/build.py [--out DIR]     -> DIR/DeltaGliderV/dgv.msh (default: Meshes/)

Each part is built in its MODELLED state: doors, petals, hatch and radiator closed, gear down
(the module's animations start from these states).
"""

import argparse, json, math, os, sys
import numpy as np

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.dirname (HERE))
import hulllib as hl

H = json.load (open (os.path.join (HERE, 'hull.json')))

# the block-out's materials: (diffuse, specular, power, emissive)
MATS = {
	'hull':    ((0.82, 0.83, 0.84, 1), (0.25, 0.25, 0.25, 1), 20, (0, 0, 0, 1)),
	'edge':    ((0.52, 0.53, 0.55, 1), (0.2, 0.2, 0.2, 1), 15, (0, 0, 0, 1)),
	'foil':    ((0.80, 0.62, 0.25, 1), (0.6, 0.5, 0.3, 1), 40, (0, 0, 0, 1)),
	'radiator':((0.93, 0.93, 0.92, 1), (0.1, 0.1, 0.1, 1), 10, (0, 0, 0, 1)),
	'nozzle':  ((0.22, 0.21, 0.20, 1), (0.4, 0.4, 0.4, 1), 30, (0, 0, 0, 1)),
	'glass':   ((0.06, 0.08, 0.10, 1), (0.8, 0.8, 0.8, 1), 80, (0, 0, 0, 1)),
	'tyre':    ((0.08, 0.08, 0.08, 1), (0.05, 0.05, 0.05, 1), 5, (0, 0, 0, 1)),
	'metal':   ((0.55, 0.56, 0.58, 1), (0.5, 0.5, 0.5, 1), 40, (0, 0, 0, 1)),
}


def both (m):
	"""a right-side piece and its mirror"""
	return hl.Mesh ().extend (m).extend (m.mirrored_x ())


def fuselage ():
	F = H['fuselage']
	m, zr = hl.loft (F['stations'])
	# the end caps (the nose's collar is covered by the cone; the tail closes behind the engines)
	bay, rad = H['bay']['z'], H['radiator']['z']
	w0, w1 = F['windows']['z']
	parts = {'hull': hl.Mesh (), 'glass': hl.Mesh (), 'bayDoorL': hl.Mesh (), 'bayDoorR': hl.Mesh (), 'radL': hl.Mesh (), 'radR': hl.Mesh ()}
	V = np.array (m.v)
	for f, t in zip (m.f, m.tag):
		_, seg, z, side = t
		c = V[list (f)].mean (0)
		if seg == 0 and bay[0] < z < bay[1]: key = 'bayDoorR' if side > 0 else 'bayDoorL'
		elif seg == 0 and rad[0] < z < rad[1]: key = 'radR' if side > 0 else 'radL'
		elif seg in F['windows']['segs'] and w0 < z < w1: key = 'glass'
		else: key = 'hull'
		tgt = parts[key]
		idx = [tgt.add_v (m.v[i], m.uv[i]) for i in f]
		tgt.add_f (idx, t)
	# the tail's end cap
	last = F['stations'][-1]
	ring = hl.half_section (last['pts'])
	cap = hl.Mesh ()
	ci = cap.add_v ((0, sum (p[1] for p in last['pts']) / len (last['pts']), last['z']))
	ids = [cap.add_v ((x, y, last['z'])) for x, y, _ in ring]
	for j in range (len (ids)): cap.add_f ((ci, ids[j], ids[(j + 1) % len (ids)]), 'cap')
	parts['hull'].extend (cap)
	return parts


def bay_box ():
	B = H['bay']
	z0, z1 = B['z']; w = B['halfWidth']; fl = B['floor']; sl = B['sill']
	m = hl.Mesh ()
	def quad (a, b, c, d, tag):
		m.add_f ([m.add_v (p) for p in (a, b, c, d)], tag)
	# (seen from inside the bay: the normals point into the bay)
	quad ((-w, fl, z0), (w, fl, z0), (w, fl, z1), (-w, fl, z1), 'floor')
	quad ((w, fl, z0), (w, sl, z0), (w, sl, z1), (w, fl, z1), 'wall')
	quad ((-w, fl, z1), (-w, sl, z1), (-w, sl, z0), (-w, fl, z0), 'wall')
	quad ((-w, sl, z1), (w, sl, z1), (w, fl, z1), (-w, fl, z1), 'front')
	quad ((-w, fl, z0), (w, fl, z0), (w, sl, z0), (-w, sl, z0), 'back')
	m = m.flipped ()
	# the sills from the walls out to the door hinges
	S = hl.Mesh ()
	hx = H['fuselage']['stations'][5]['pts'][1][0]
	for s in (1, -1):
		a = [S.add_v (p) for p in ((s * w, sl, z0), (s * hx, sl, z0), (s * hx, sl, z1), (s * w, sl, z1))]
		S.add_f (a if s < 0 else a[::-1], 'sill')
	# the radiator's bed under the stowed panels
	R = H['radiator']
	r0, r1 = R['z']; ry = R['hingeY'] - R['thickness'] - 0.01; rw = R['width']
	a = [S.add_v (p) for p in ((-rw, ry, r0), (rw, ry, r0), (rw, ry, r1), (-rw, ry, r1))]
	S.add_f (a[::-1], 'bed')
	return m, S


def doors (parts):
	t = H['bay']['doorThickness']
	out = {}
	for k in ('bayDoorL', 'bayDoorR'): out[k] = hl.thicken (parts[k], t)
	for k in ('radL', 'radR'): out[k] = hl.thicken (parts[k], H['radiator']['thickness'])
	return out


def wings ():
	W = H['wing']
	r, t = W['root'], W['tip']
	hz, te = W['hingeZ'], W['te']
	def le_at (x):
		f = (x - r['le'][0]) / (t['le'][0] - r['le'][0])
		return np.array (r['le']) + f * (np.array (t['le']) - np.array (r['le'])), r['t'] + f * (t['t'] - r['t'])
	def sec (x, z0, z1, le=0.12, tef=1.0, scale=1.0):
		p, th = le_at (x)
		return {'pos': (x, p[1], z0), 'chord': z0 - z1, 't': th * scale, 'le': le, 'te': tef}
	# the fixed wing ends at the hinge line (a blunt trailing edge the surfaces close)
	main = hl.wing ([sec (r['le'][0], r['le'][2], hz, 0.10, 0.92), sec (t['le'][0], t['le'][2], hz, 0.12, 0.92)], 'wing')
	e0, e1 = W['elevon']; b0, b1 = W['brake']
	def surface (x0, x1, tag):
		p0, t0 = le_at (x0); p1, t1 = le_at (x1)
		return hl.wing ([{'pos': (x0, p0[1], hz - 0.02), 'chord': hz - 0.02 - te, 't': t0 * 0.55, 'le': 0.15, 'te': 0.6},
			{'pos': (x1, p1[1], hz - 0.02), 'chord': hz - 0.02 - te, 't': t1 * 0.55, 'le': 0.15, 'te': 0.6}], tag)
	elevon = surface (e0, e1, 'elevon')
	brake = surface (b0, b1, 'brake')
	tipfix = surface (e1 + 0.02, t['le'][0], 'wing')
	F = H['fin']
	fr, ft = F['root'], F['tip']
	cant = (ft['le'][0] - fr['le'][0], ft['le'][1] - fr['le'][1])
	nrm = np.array ((cant[1], -cant[0], 0.0)); nrm /= np.linalg.norm (nrm)   # (the fin's thickness direction: outward)
	rc = F['rudderChord']
	fin = hl.wing ([{'pos': fr['le'], 'chord': fr['chord'] - rc - 0.03, 't': fr['t'], 'up': tuple (nrm), 'le': 0.15, 'te': 0.95},
		{'pos': ft['le'], 'chord': ft['chord'] - rc - 0.03, 't': ft['t'], 'up': tuple (nrm), 'le': 0.15, 'te': 0.95}], 'fin')
	rud = hl.wing ([{'pos': (fr['le'][0], fr['le'][1], fr['le'][2] - fr['chord'] + rc), 'chord': rc, 't': fr['t'] * 0.8, 'up': tuple (nrm), 'le': 0.2, 'te': 0.5},
		{'pos': (ft['le'][0], ft['le'][1], ft['le'][2] - ft['chord'] + rc), 'chord': rc, 't': ft['t'] * 0.8, 'up': tuple (nrm), 'le': 0.2, 'te': 0.5}], 'rudder')
	# (a wing swept root -> tip along +x with the chord along -z and up +y faces inward: turn it)
	out = {}
	for k, m in (('wing', hl.Mesh ().extend (hl.orient (main)).extend (hl.orient (tipfix))), ('elevonR', elevon), ('brakeR', brake), ('finR', fin), ('rudderR', rud)):
		out[k] = hl.orient (m)
	for k in ('elevon', 'brake', 'fin', 'rudder'):
		out[k + 'L'] = out[k + 'R'].mirrored_x ()
	out['wing'] = both (out['wing'])
	return out


def engines ():
	E = H['engines']
	fair = hl.Mesh (); bell = hl.Mesh ()
	for s in (1, -1):
		c = (s * E['x'], E['y'], 0)
		fair.extend (hl.orient (hl.lathe ([(r, z) for r, z in E['fairing']], 32, c, 'z', 'fairing'), c + np.array ((0, 0, -4.5))))
		b = hl.lathe ([(r, z) for r, z in E['bell']], 32, c, 'z', 'bell')
		bell.extend (hl.thicken (hl.orient (b, c + np.array ((0, 0, -7.3))), 0.03))
	return fair, bell


def nose ():
	N = H['nose']
	cy = N['centre'][1]
	collar = H['fuselage']['stations'][0]
	sts = []
	for z, sc in N['cone']:
		sts.append ({'z': z, 'smooth': True, 'div': 2, 'pts': [[x * sc, cy + (y - cy) * sc, r * sc] for x, y, r in collar['pts']]})
	m, _ = hl.loft (sts)
	tip = sts[-1]
	ring = hl.half_section (tip['pts'])
	ci = m.add_v ((0, cy, tip['z'] + 0.02))
	n0 = len (m.v)
	ids = [m.add_v ((x, y, tip['z'])) for x, y, _ in ring]
	for j in range (len (ids)): m.add_f ((ci, ids[j], ids[(j + 1) % len (ids)]), 'tip')
	m = hl.orient (m, (0, cy, 9.9))
	up, lo = m.split (lambda c, t: c[1] >= cy)
	up, lo = hl.thicken (up, 0.04), hl.thicken (lo, 0.04)
	d = N['dock']
	dock = hl.lathe ([(N['dockRadius'] + 0.08, d[2] - 0.35), (N['dockRadius'] + 0.08, d[2])], 32, (d[0], d[1], 0), 'z', 'dock')
	dock = hl.thicken (hl.orient (dock, (d[0], d[1], d[2] - 0.17)), 0.13)
	return up, lo, dock


def hatch ():
	h = H['hatch']
	p = h['pos']
	lid = hl.lathe ([(0.0, 0.10), (h['radius'] - 0.05, 0.10), (h['radius'], 0.05), (h['radius'] + 0.04, -0.15)], 24, (p[0], p[1], p[2]), 'y', 'hatch', cap0=False)
	return hl.orient (lid, (p[0], p[1] - 0.3, p[2]))


def gear ():
	G = H['gear']
	out = {}
	for key, g in (('gearNose', G['nose']), ('gearMain', G['main'])):
		x, y, z = g['pos']
		m = hl.Mesh ()
		m.extend (hl.orient (hl.lathe ([(0.09, y), (0.09, g['top'])], 12, (x, 0, z), 'y', 'strut'), (x, 0.5 * (y + g['top']), z)))
		for s in (1, -1):
			wx = x + s * (g['track'] + 0.06)
			tyre = hl.lathe ([(g['wheel'] * 0.55, -0.11), (g['wheel'] * 0.95, -0.12), (g['wheel'], -0.06), (g['wheel'], 0.06), (g['wheel'] * 0.95, 0.12), (g['wheel'] * 0.55, 0.11)],
				24, (0, y, z), 'x', 'tyre')
			m.extend (hl.orient (hl.translate (tyre, (wx, 0, 0)), (wx, y, z)))
		m.extend (hl.orient (hl.lathe ([(0.05, x - g['track'] - 0.1), (0.05, x + g['track'] + 0.1)], 8, (0, y, z), 'x', 'axle'), (x, y, z)))
		out[key] = m
	out['gearMainR'] = out.pop ('gearMain')
	out['gearMainL'] = out['gearMainR'].mirrored_x ()
	return out


def posed (G, pose):
	"""the groups with the animations of pose {anim: state 0..1} applied"""
	out = []
	for label, m, mat, tex, crease, flag in G:
		for name, st in pose.items ():
			for c in H['anims'][name]:
				if label in c['groups']: m = hl.rotate (m, c['ref'], c['axis'], c['angle'] * st)
		out.append ((label, m, mat, tex, crease, flag))
	return out


def build (out_dir, pose=None):
	fp = fuselage ()
	bayin, sills = bay_box ()
	dr = doors (fp)
	wg = wings ()
	fair, bell = engines ()
	nup, nlo, dock = nose ()
	gr = gear ()
	G = []   # (label, mesh, material, crease)
	def add (label, m, mat, crease=40.0): G.append ((label, m, mat, -1, crease, 0))
	add ('Hull', hl.Mesh ().extend (fp['hull']).extend (sills).extend (fair), 'hull')
	add ('Glass', fp['glass'], 'glass')
	add ('Bay', bayin, 'foil', 10.0)
	add ('BayDoorL', dr['bayDoorL'], 'hull'); add ('BayDoorR', dr['bayDoorR'], 'hull')
	add ('RadiatorL', dr['radL'], 'radiator'); add ('RadiatorR', dr['radR'], 'radiator')
	add ('Wing', wg['wing'], 'hull')
	for s in 'LR':
		add ('Elevon' + s, wg['elevon' + s], 'edge'); add ('Brake' + s, wg['brake' + s], 'edge')
		add ('Fin' + s, wg['fin' + s], 'hull'); add ('Rudder' + s, wg['rudder' + s], 'edge')
	add ('Bells', bell, 'nozzle', 60.0)
	add ('NoseUpper', nup, 'hull'); add ('NoseLower', nlo, 'hull'); add ('Dock', dock, 'metal')
	add ('Hatch', hatch (), 'hull')
	add ('GearNose', gr['gearNose'], 'metal'); add ('GearMainL', gr['gearMainL'], 'metal'); add ('GearMainR', gr['gearMainR'], 'metal')
	path = os.path.join (out_dir, H['mesh'].replace ('/', os.sep) + '.msh')
	if pose: G = posed (G, pose)
	ntri, labels = hl.write (path, G, MATS)
	print ('VESSELKIT %s: %d triangles, %d groups' % (path, ntri, len (labels)))
	return path


if __name__ == '__main__':
	ap = argparse.ArgumentParser ()
	ap.add_argument ('--out', default=os.path.join (hl.ROOT, 'Meshes'))
	ap.add_argument ('--pose', help='anim=state,... (pictures only: the mesh is written posed)')
	a = ap.parse_args ()
	build (a.out, {k: float (v) for k, v in (x.split ('=') for x in a.pose.split (','))} if a.pose else None)
