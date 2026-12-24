# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Pictures of the cabin's inside from the mesh and texture files as the game loads them (Cycles, no game needed):

    blender -b --factory-startup -P dgv_cabin_view.py -- <out dir> <views, by comma, or all> [w=1920] [h=1080] [n=48] [tex=<dir with newer .png textures>] [mesh=<dir with newer .msh>] [sun] [clay] [only=<meshes>]

VIEWS holds the cameras: the same names every time, so that two states compare picture by picture. `clay`: the shapes alone, grey."""

import math, os, sys, time
import bpy
import numpy as np
from mathutils import Vector
HERE = os.path.dirname (os.path.abspath (__file__)); sys.path.insert (0, HERE); ROOT = os.path.normpath (os.path.join (HERE, '..', '..', '..', '..')); sys.path.insert (0, os.path.join (ROOT, 'Utils', 'BlenderMsh'))
import orbiter_msh as om
from dgv_panel_kit import PLACE, axes, ORIGIN, V_AXIS, W_AXIS, PS

# name: eye [m], yaw (right), pitch (up) [degrees], height of the picture [degrees]
VIEWS = {'front': ((0, 1.17, 5.75), 0, -4, 68), 'down': ((0, 1.17, 5.75), 0, -52, 68), 'left': ((0, 1.17, 5.75), -62, -14, 68), 'right': ((0, 1.17, 5.75), 62, -14, 68), 'up': ((0, 1.17, 5.75), 0, 42, 68),
	'pax': ((-.35, 1.25, 4.45), 12, -8, 68), 'aft': ((0, 1.25, 5.22), 180, -10, 68), 'shell': ((.42, 1.22, 4.86), -22, -20, 60), 'aftl': ((.30, 1.25, 5.30), 236, -14, 60), 'wall': ((.20, 1.10, 4.95), 90, -8, 60), 'floor': ((.05, 1.15, 5.10), 180, -58, 68),
	'feet': ((.36, .85, 6.02), -25, -50, 68), 'pillar': ((.30, 1.15, 6.10), 38, -4, 50), 'winc': ((.92, 1.08, 5.30), 62, -6, 60), 'roofc': ((.10, 1.33, 5.45), 25, 55, 60), 'headc': ((.30, 1.32, 5.28), -52, -18, 50), 'boltc': ((.42, .92, 5.95), 228, -38, 50),
	'glare': ((-.20, 1.17, 6.12), -28, -20, 50), 'swc': ((.30, 1.02, 6.10), 22, -18, 40), 'swl': ((-.36, 1.03, 6.12), -10, -14, 40), 'sysc': ((.05, .93, 5.95), 6, -52, 40), 'lock': ((0, .75, 3.80), 180, -8, 75), 'lockin': ((.55, .70, 3.25), -52, -14, 75), 'door': ((.28, .98, 4.55), 200, -12, 60),
	'nose': ((0, .10, 7.06), 0, -12, 80), 'noseaft': ((0, .0, 8.05), 180, 2, 75), 'suit': ((-.20, .10, 7.25), 100, -5, 60), 'footw': ((0, .55, 6.05), 0, -28, 75)}
MESH = ['dgvp', 'dgvp_sys', 'dgvp_dock', 'dgvp_rx', 'dgvp_bar', 'dgvp_seat', 'dgvp_lock', 'dgvp_nose', 'dgvp_lockers', 'dgvp_shades', 'dgvp_fit', 'dgvp_rack', 'dgvp_comfort', 'dgvp_safety']

a = sys.argv[sys.argv.index ('--') + 1:]; OUT, names = a[:2]; opt = lambda k, d: type (d) (next ((v[len (k) + 1:] for v in a if v.startswith (k + '=')), d)); TEX, MDIR = opt ('tex', ''), opt ('mesh', ''); CLAY = 'clay' in a; os.makedirs (OUT, exist_ok=True)
bpy.ops.wm.read_factory_settings (use_empty=True); sc = bpy.context.scene; sc.render.engine = 'CYCLES'; p = bpy.context.preferences.addons['cycles'].preferences
try:
	p.compute_device_type = 'HIP'; p.get_devices ()
	for d in p.devices: d.use = d.type == 'HIP'
	sc.cycles.device = 'GPU'
except TypeError: pass
sc.cycles.samples = opt ('n', 48); sc.cycles.use_denoising = True; sc.cycles.max_bounces = 6; sc.render.resolution_x, sc.render.resolution_y = opt ('w', 1920), opt ('h', 1080); sc.view_settings.view_transform = 'AgX'; sc.view_settings.exposure = opt ('ev', 0.0); sc.render.image_settings.file_format = 'JPEG'; sc.render.image_settings.quality = 93

def image (name, data):
	for q in ((os.path.join (TEX, name + '.png'),) if TEX else ()) + (os.path.join (ROOT, 'Textures', 'DeltaGliderV', name + '.dds'),):
		if os.path.exists (q):
			im = bpy.data.images.load (q, check_existing=True)
			if data: im.colorspace_settings.name = 'Non-Color'
			return im
mats = {}
def material (m, tex, cabin=True):
	key = (m.name, tex)
	if key in mats: return mats[key]
	mt = bpy.data.materials.new (m.name); mt.use_nodes = True; nt = mt.node_tree; b = next (n for n in nt.nodes if n.type == 'BSDF_PRINCIPLED'); L = nt.links.new; mats[key] = mt; new = nt.nodes.new; tex = os.path.splitext (tex.replace ('\\', '/').split ('/')[-1])[0] if tex else ''
	b.inputs['Base Color'].default_value = (*m.diffuse[:3], 1); b.inputs['Roughness'].default_value = .5; al = m.diffuse[3]; em = max (m.emissive[:3])
	if CLAY and al > .9: b.inputs['Base Color'].default_value = (.4, .4, .4, 1); return mt
	def tx (suffix, data=True, uvs=None):
		im = image (tex + suffix, data)
		if not im: return None
		t = new ('ShaderNodeTexImage'); t.image = im; t.extension = 'REPEAT'; t.interpolation = 'Cubic' if data else 'Linear'
		if uvs: L (uvs, t.inputs[0])
		return t
	def math_ (op, x, y): n = new ('ShaderNodeVectorMath'); n.operation = op; [L (v, n.inputs[i]) if hasattr (v, 'links') else setattr (n.inputs[i], 'default_value', v) for i, v in enumerate ((x, y))]; return n.outputs[0]
	c = tx ('', False) if tex else None
	if c:
		col = math_ ('MULTIPLY', c.outputs[0], m.diffuse[:3]); W = c.image.size[0]; det = image (tex + '_detail', True); dn = None
		if det:
			uv = new ('ShaderNodeUVMap').outputs[0]; k = lambda im: (W / im.size[0] * 8, c.image.size[1] / im.size[1] * 8, 1); col = math_ ('MULTIPLY', col, math_ ('ADD', tx ('_detail', True, math_ ('MULTIPLY', uv, k (det))).outputs[0], (.5, .5, .5)))
			di = image (tex + '_detnorm', True); dn = tx ('_detnorm', True, math_ ('MULTIPLY', uv, k (di))) if di else None
		L (col, b.inputs['Base Color']); r = tx ('_rghn'); me = tx ('_metal'); n = tx ('_norm')
		if r: v = new ('ShaderNodeInvert'); L (r.outputs[0], v.inputs['Color']); L (v.outputs[0], b.inputs['Roughness'])
		if me: L (me.outputs[0], b.inputs['Metallic'])
		if n or dn:          # (green down in Orbiter; z from x and y)
			q = [math_ ('MULTIPLY_ADD' if 0 else 'SUBTRACT', t.outputs[0], (.5, .5, .5)) for t in (n, dn) if t]; s = q[0] if len (q) == 1 else math_ ('ADD', *q); s = math_ ('MULTIPLY', s, (1, -1, 0)); s = math_ ('ADD', s, (.5, .5, 1.0)); nm = new ('ShaderNodeNormalMap'); L (s, nm.inputs['Color']); L (nm.outputs[0], b.inputs['Normal'])
		if m.diffuse[3] < 1 or (c.image.depth == 32 and m.name in ('ink', 'wear')): L (c.outputs[1], b.inputs['Alpha']); al = 1
		if em > .5 and m.name not in ('mfd', 'dyn', 'view', 'hud'): L (c.outputs[0], b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 1.6; b.inputs['Base Color'].default_value = (.02, .02, .02, 1)
	if m.name in ('mfd', 'dyn', 'view'): b.inputs['Base Color'].default_value = (.004, .005, .005, 1); b.inputs['Roughness'].default_value = .35
	if al < .9: b.inputs['Alpha'].default_value = al; b.inputs['Roughness'].default_value = .06
	return mt

B = lambda v: (v[..., 0], v[..., 2], v[..., 1]); only = opt ('only', ''); t0 = time.time ()
for mf in MESH:
	if only and mf not in only.split ('+'): continue
	q = os.path.join (MDIR, mf + '.msh'); q = q if MDIR and os.path.exists (q) else os.path.join (ROOT, 'Meshes', 'DeltaGliderV', mf + '.msh'); M = om.read_msh (q); pl = next ((P for P in PLACE if mf == 'dgvp_' + P[0]), None)
	for g in M.groups:
		if g.label.startswith (('Side', 'Hud', 'Frost', 'Wear', 'Lit', 'Lamp', 'Bad', 'Dead', 'L0_', 'L1_', 'L2_', 'M_', 'R0_', 'R1_', 'R2_')) and g.label not in ('LampCabin', 'LampLock', 'LampNose', 'LitKeyNav', 'LitKeyHudOrbit', 'LitKeyLanding') and 'all' not in a[2:]:
			if not (mf == 'dgvp_lockers' or g.label.startswith ('LampL_') or g.label.startswith ('LampR_')): continue
		if not g.tri: continue
		V = np.array ([v[:3] for v in g.vtx]); N = np.array ([v[3:6] for v in g.vtx]); uv = np.array ([v[6:8] for v in g.vtx]) if len (g.vtx[0]) > 6 else None
		if pl:          # (the pages where the 3D cockpit has them)
			X, Y, Wp = axes (pl[2], pl[3]); d = V - ORIGIN; f = pl[4] / PS; tr = lambda d: X * d[:, :1] + Y * (d @ np.array (V_AXIS))[:, None] + Wp * (d @ np.array (W_AXIS))[:, None]; V, N = tr (d) * f + pl[1], tr (N)
		T = np.array (g.tri)[:, ::-1]; me = bpy.data.meshes.new (g.label); me.from_pydata (np.stack (B (V), -1).tolist (), [], T.tolist ())
		if uv is not None and len (me.polygons) == len (T): w = uv[T.ravel ()].copy (); w[:, 1] = 1 - w[:, 1]; me.uv_layers.new (name='UVMap').data.foreach_set ('uv', w.ravel ()); me.polygons.foreach_set ('use_smooth', [True] * len (T)); me.normals_split_custom_set (np.stack (B (N), -1)[T.ravel ()].tolist ())
		me.materials.append (material (M.materials[g.mat], M.textures[g.tex][0] if g.tex is not None and g.tex >= 0 else '')); o = bpy.data.objects.new (mf + ':' + g.label, me); sc.collection.objects.link (o)
print ('read in %.0f s' % (time.time () - t0))
def lamp (p, e, r=.06, col=(1, .93, .84), size=None):
	l = bpy.data.lights.new ('l', 'AREA' if size else 'POINT'); l.energy = e; l.color = col
	if size: l.shape = 'RECTANGLE'; l.size, l.size_y = size
	else: l.shadow_soft_size = r
	o = bpy.data.objects.new ('l', l); o.location = B (np.array (p, float)); sc.collection.objects.link (o); return o
for x in (-.34, .34): lamp ((x, 1.60, 4.86), 13, size=(.10, .22))
for x in (-.15, .15): lamp ((x, 1.47, 5.80), 2.0, size=(.03, .03))
lamp ((0, 1.10, 3.40), 9); lamp ((0, .30, 7.90), 6); lamp ((0, 1.25, 5.3), 3.0, .3); [lamp ((s * .60, .28, 7.135), .5) for s in (1, -1)]
w = bpy.data.worlds.new ('w'); sc.world = w; w.use_nodes = True; bg = next (n for n in w.node_tree.nodes if n.type == 'BACKGROUND'); bg.inputs[0].default_value = (.55, .68, .9, 1); bg.inputs[1].default_value = .9 if 'sun' in a else .25
if 'sun' in a: l = bpy.data.lights.new ('s', 'SUN'); l.energy = 6; l.angle = .01; o = bpy.data.objects.new ('s', l); o.rotation_euler = Vector ((-.75, -.45, -.50)).to_track_quat ('-Z', 'Y').to_euler (); sc.collection.objects.link (o)
cam = bpy.data.objects.new ('c', bpy.data.cameras.new ('c')); sc.collection.objects.link (cam); sc.camera = cam; cam.data.sensor_fit = 'VERTICAL'; cam.data.clip_start = .02
for n in (VIEWS if names == 'all' else names.split (',')):
	e, yaw, pit, fov = VIEWS[n]; y, q = math.radians (yaw), math.radians (pit); d = Vector ((math.sin (y) * math.cos (q), math.cos (y) * math.cos (q), math.sin (q))); cam.location = B (np.array (e, float)); cam.rotation_euler = d.to_track_quat ('-Z', 'Y').to_euler (); cam.data.angle = math.radians (fov)
	sc.render.filepath = os.path.join (OUT, n + '.jpg'); t0 = time.time (); bpy.ops.render.render (write_still=True); print ('%s: %.0f s' % (n, time.time () - t0), flush=True)
