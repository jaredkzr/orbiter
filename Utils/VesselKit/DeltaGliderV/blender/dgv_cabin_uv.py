# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The cabin's two atlases (materials cabhard and cabsoft): charts, their places, the baked contact shadow. Called by dgv_panel.py;
writes <work>/cabin.npz and cabin.json, from which dgv_cabin_paint.py paints dgvp_hard and dgvp_soft."""

import json, math, os
import numpy as np
import bpy
from numpy.lib.stride_tricks import sliding_window_view
from dgv_panel_kit import CLS, place, turn
import dgv_cabin_kit as K

SIZE = 4096; PAD = 4
CAB = ('cabhard', 'cabsoft')
# texels a metre, relative: what the camera gets near to is sharper
def weight (page, name, mat):
	if page == 'main': return 1.0
	if page == 'seat': return .55 if name.startswith ('Pax') else .60 if name in ('SeatBody', 'SeatTrim') else .8 if mat == 'cabhard' else 1.0
	return .42
COARSE = {CLS[k]: v for k, v in dict (black=.5, rubber=.6, dark=.4, seal=.6, chrome=.6, steel=.7, frame=.7).items ()}

def auto (g, w):
	"""faces that have no chart of their own: islands of joined triangles that look one way, laid flat along the nearest axis of the ship"""
	T, n = g['T'], turn (g['n']); Q = place (g['P']); free = np.flatnonzero (g['ch'] < 0)
	if not len (free): return
	c = np.stack ([n[:, 0], -n[:, 0], n[:, 1], -n[:, 1], n[:, 2], -n[:, 2]], 1); d = c.argmax (1); E = {}; par = {int (t): int (t) for t in free}
	def find (i):
		while par[i] != i: par[i] = par[par[i]]; i = par[i]
		return i
	for t in free:
		t = int (t); q = T[t]
		for a in range (3):
			i, j = int (q[a]), int (q[(a + 1) % 3]); k = (min (i, j), max (i, j), int (d[t]), int (g['cls'][t]))
			if k in E: par[find (t)] = find (E[k])
			else: E[k] = t
	flat = {0: (2, 1), 1: (2, 1), 2: (0, 2), 3: (0, 2), 4: (0, 1), 5: (0, 1)}; sets = {}
	for t in free: sets.setdefault (find (int (t)), []).append (int (t))
	for f in sets.values ():
		f = np.array (f); ch = K.chart (); a, b = flat[int (d[f[0]])]; s = (1, -1, -1, 1, -1, 1)[int (d[f[0]])]; g['ch'][f] = ch; g['cuv'][f] = np.stack ([Q[f][..., a] * s, Q[f][..., b]], -1); g['ad'][f] = (0., .5)

def pack (isl, k, size=SIZE):
	"""places for the islands [w, h in metres x weight] at k texels a metre: (x, y) of each, None: they do not fit"""
	G = 4; n = size // G; sky = np.zeros (n, np.int32); out = {}
	for i in sorted (range (len (isl)), key=lambda i: (-isl[i][1], -isl[i][0])):
		w, h = (min (n, math.ceil ((v * k + 2 * PAD) / G)) for v in isl[i]); m = sliding_window_view (sky, w).max (1); x = int (m.argmin ()); y = int (m[x])
		if y + h > n: return None
		sky[x:x + w] = y + h; out[i] = (x * G + PAD, y * G + PAD)
	return out

def unwrap (built, work):
	"""built: (page id, {group: arrays}, {group: Grp}); sets the groups' uv, writes what the painter needs"""
	res = {}; info = {}
	for mat in CAB:
		seen = {}
		for page, D, G_ in built:
			for name, g in D.items ():
				if G_[name].mat != mat: continue
				w = weight (page, name, mat); auto (g, w); g['uv'] = np.zeros ((len (g['T']), 3, 2)); o = np.argsort (g['ch'], kind='stable'); c = g['ch'][o]; st = np.flatnonzero (np.r_[True, c[1:] != c[:-1]])
				for a, b in zip (st, np.r_[st[1:], len (c)]):
					f = o[a:b]; ch = int (c[a]); key_ = K.NAMES.get (ch); uv = g['cuv'][f]; lo = uv.reshape (-1, 2).min (0); hi = uv.reshape (-1, 2).max (0); ww = (1.0 if key_.startswith ('decal') else 1.4) if key_ else w * COARSE.get (int (g['cls'][f[0]]), 1.0)
					if key_: key = key_
					else: key = (round (ww, 3), np.round ((uv - lo) * 1e4 + .013).astype (np.int32).tobytes (), g['cls'][f].tobytes ())
					seen.setdefault (key, []).append ((g, f, ch, uv, lo, hi, ww))
		keys = list (seen); isl = []
		for k in keys: q = seen[k]; ww = max (p[6] for p in q); lo = np.min ([p[4] for p in q], 0) if isinstance (k, str) else 0; isl.append ((*((np.max ([p[5] for p in q], 0) - lo if isinstance (k, str) else q[0][5] - q[0][4]) * ww), ww))
		lo_, hi_ = 100., 4000.
		for _ in range (12):
			m = (lo_ + hi_) / 2; at = pack ([i[:2] for i in isl], m)
			if at is None: hi_ = m
			else: lo_, best = m, at
		k = lo_; tri = dict (uv=[], pos=[], nrm=[], cls=[], edge=[], ad=[], ch=[], group=[]); box = {}
		for i, key in enumerate (keys):
			q = seen[key]; s = min (k * isl[i][2], (SIZE - 2 * PAD) / max (isl[i][0] / isl[i][2], isl[i][1] / isl[i][2], 1e-9)); base = np.min ([p[4] for p in q], 0) if isinstance (key, str) else None; done = False
			for g, f, ch, uv, lo, hi, _ in q:
				o = lo if base is None else base; g['uv'][f] = ((uv - o) * s + best[i]) / SIZE
				if ch not in box: box[ch] = (float (best[i][0] - o[0] * s), float (best[i][1] - o[1] * s), float (s))
				if not done or isinstance (key, str) and key.startswith ('fast'):
					g['first'][f] = not done; tri['uv'].append (g['uv'][f]); tri['pos'].append (place (g['P'][f])); tri['nrm'].append (turn (g['N'][f])); tri['cls'].append (g['cls'][f]); tri['edge'].append (g['edge'][f]); tri['ad'].append (g['ad'][f]); tri['ch'].append (np.full (len (f), ch)); done = True
				if isinstance (key, str) and done and key.startswith ('fast'): break
		names = {K.NAMES[c]: b for c, b in box.items () if c in K.NAMES}; tri.pop ('group')
		res.update ({mat + '_' + n: np.concatenate (v) for n, v in tri.items ()}); info[mat] = dict (k=k, named=names, seams=[[[x * box[c][2] + box[c][0], y * box[c][2] + box[c][1]] for x, y in l] + [[box[c][2], 0]] for c, l in K.SEAMS if c in box])
		print ('%s: %d charts, %d places, %.0f texels a metre, %.0f %% used' % (mat, sum (map (len, seen.values ())), len (keys), k, 100 * sum (a * b for a, b, _ in isl) * k * k / SIZE ** 2))
	info['decals'] = K.DECALS; np.savez (os.path.join (work, 'cabin.npz'), **res); json.dump (info, open (os.path.join (work, 'cabin.json'), 'w'))

def bake (built, work, reach=.11, size=2048, samples=96):
	"""how much of its near surroundings (reach [m]) each texel sees"""
	P, uv, mi, nr = [], [], [], []
	for page, D, G_ in built:
		if page not in ('main', 'seat', 'lock', 'nose'): continue
		for name, g in D.items ():
			mat = G_[name].mat
			if name.startswith (('Wear', 'Ink', 'Glass', 'Hud', 'Frost', 'Side')): continue
			k = CAB.index (mat) if mat in CAB else 2; u = g['uv'].copy () if k < 2 else np.zeros ((len (g['T']), 3, 2)); u[~g['first'] if k < 2 else slice (None)] -= 9; P.append (place (g['P'])[..., [0, 2, 1]]); nr.append (turn (g['N'])[..., [0, 2, 1]]); uv.append (u); mi.append (np.full (len (g['T']), k))
	P, uv, mi, nr = map (np.concatenate, (P, uv, mi, nr)); n = len (P); sc = bpy.data.scenes.new ('bake'); bpy.context.window.scene = sc if bpy.context.window else None
	me = bpy.data.meshes.new ('bake'); me.from_pydata (P.reshape (-1, 3).tolist (), [], np.arange (3 * n).reshape (-1, 3).tolist ()); ul = me.uv_layers.new (name='UVMap'); w = uv.reshape (-1, 2).copy (); w[:, 1] = 1 - w[:, 1]; ul.data.foreach_set ('uv', w.ravel ()); ims = []
	for k in range (3):
		im = bpy.data.images.new ('ao%d' % k, size if k < 2 else 16, size if k < 2 else 16, float_buffer=False, is_data=True); m = bpy.data.materials.new ('ao%d' % k); m.use_nodes = True; t = m.node_tree.nodes.new ('ShaderNodeTexImage'); t.image = im; m.node_tree.nodes.active = t; me.materials.append (m); ims.append (im)
	me.polygons.foreach_set ('material_index', mi); me.polygons.foreach_set ('use_smooth', [True] * n); me.normals_split_custom_set (nr.reshape (-1, 3).tolist ()); ob = bpy.data.objects.new ('bake', me); sc.collection.objects.link (ob)
	wd = bpy.data.worlds.new ('bake'); sc.world = wd; wd.light_settings.distance = reach; sc.render.engine = 'CYCLES'; sc.cycles.samples = samples; sc.render.bake.margin = 6
	pr = bpy.context.preferences.addons['cycles'].preferences
	try:
		pr.compute_device_type = 'HIP'; pr.get_devices (); on = [setattr (d, 'use', d.type == 'HIP') or d for d in pr.devices if d.type == 'HIP']; sc.cycles.device = 'GPU' if on else 'CPU'
	except Exception as e: print ('bake: on the processor:', e)
	with bpy.context.temp_override (scene=sc, view_layer=sc.view_layers[0], active_object=ob, object=ob, selected_objects=[ob], selected_editable_objects=[ob]):
		sc.view_layers[0].objects.active = ob; ob.select_set (True, view_layer=sc.view_layers[0]); bpy.ops.object.bake (type='AO')
	for k, c in enumerate (CAB): a = np.empty (size * size * 4, np.float32); ims[k].pixels.foreach_get (a); a = a.reshape (size, size, 4)[::-1, :, 0]; np.save (os.path.join (work, 'ao_%s.npy' % c), (a * 255 + .5).clip (0, 255).astype (np.uint8)); print ('contact shadow, %s: mean %.2f' % (c, a[a > 0].mean ()))
	bpy.data.objects.remove (ob); bpy.data.scenes.remove (sc)
