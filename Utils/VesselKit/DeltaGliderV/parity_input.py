#!/usr/bin/env python3
# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Writes Tests/Input/DGVParity.input from the cockpit pages' headers (Src/Vessel/DeltaGliderV/DgvPanel*.h): every control of
every page is clicked from the pilot's seat and must be the one the click reaches. Run it after the panel has been exported
anew."""

import math, os, re

ROOT = os.path.normpath (os.path.join (os.path.dirname (os.path.abspath (__file__)), '..', '..', '..')); SRC = os.path.join (ROOT, 'Src', 'Vessel', 'DeltaGliderV')
num = lambda s: [float (v) for v in re.findall (r'-?\d+\.\d+', s)]
text = lambda n: open (os.path.join (SRC, 'DgvPanel%s.h' % n)).read ()
dot = lambda a, b: sum (p * q for p, q in zip (a, b))

def controls (s):
	"""name and middle (as modelled) of each"""
	out = []
	for m in re.finditer (r'^\t\{"(\w+)", G_\w+, (.*)\},$', s[s.index ('CONTROL[] = {'):s.index ('NCONTROL =')], re.M):
		q = num (m[2])[7:19]; out.append ((m[1], [sum (q[k::3]) / 4 for k in range (3)]))
	return out

main = text (''); ORIGIN, V, W = (num (re.search (n + r' = (\{[^}]*\})', main)[1]) for n in ('ORIGIN', 'V_AXIS', 'W_AXIS'))
PLACE = {m[1]: num (m[2]) for m in re.finditer (r'^\t\{"(\w+)", (.*)\},$', text ('Seat')[text ('Seat').index ('PLACE[] ='):], re.M)}
def seen (page, p):
	"""where a point of a page is in the cockpit (DgvCockpit::InPlace)"""
	if page in ('main', 'bar'): return p
	x, y, z, yaw, pitch, k = PLACE[page]; a, b = math.radians (yaw), math.radians (pitch); d = [p[i] - ORIGIN[i] for i in range (3)]; u = d[0], dot (d, V), dot (d, W)
	ax = (math.cos (a), 0, -math.sin (a)), (math.sin (a) * math.sin (b), math.cos (b), math.cos (a) * math.sin (b)), (-math.sin (a) * math.cos (b), math.sin (b), -math.cos (a) * math.cos (b))
	return [(x, y, z)[i] + k * sum (u[j] * ax[j][i] for j in range (3)) for i in range (3)]

PAGES = (('main', '', 0), ('sys', 'Sys', 1), ('dock', 'Dock', 2), ('rx', 'Rx', 3), ('bar', 'Bar', 4))
o = ['''# Every control of the DeltaGlider V's cockpit, from the pilot's seat: a click reaches it. Written by Utils/VesselKit/DeltaGliderV/parity_input.py; run that after exporting the panel anew.

lua v = vessel.get_focusinterface ()
lua v:set_channel ("dgv:touch_only", 1)
lua missed = {}
# (a guard lies over its switch: the click on the switch is the guard's, which works both)
lua got = function (page, id, name, guard) local t = v:get_channel ("dgv:touched"); if t ~= id and t ~= guard then missed[page] = (missed[page] or "") .. " " .. name end end
lua all = function (page, n) check (page, not missed[page], string.format ("not reached, of %d:%s", n, missed[page] or "")) end
lua eye = function (a) return v:get_channel ("dgv:eye_" .. a) end
lua at = function (x, y, z) x, y, z = x - eye ("x"), y - eye ("y"), z - eye ("z"); oapi.set_cameracockpitdir (-math.atan2 (x, z), math.atan2 (y, math.sqrt (x*x + z*z))) end
wait 10
key F8
wait 20''']
for key, hd, id in PAGES:
	C = controls (text (hd)); base = 100 + 200 * id
	o += ['', '# %s: %d controls' % (key, len (C)), 'wait 70']
	for i, (n, p) in enumerate (C):
		o += ['lua at (%.4f, %.4f, %.4f)' % tuple (seen (key, p)), 'wait 2', 'click @vc.%d' % (base + i), 'wait 1']
		o += ['lua got ("%s", %d, "%s", %d)' % (key, id * 1000 + i, n, id * 1000 + next ((k for k, c in enumerate (C) if n[:3] == 'Tog' and c[0] == 'Guard' + n[3:]), i))]
	o += ['lua all ("%s", %d)' % (key, len (C))]
o += ['exit', '']
open (os.path.join (ROOT, 'Tests', 'Input', 'DGVParity.input'), 'w').write ('\n'.join (o))
