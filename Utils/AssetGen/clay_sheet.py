# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Clay renders of meshes side by side, same scale and view (Blender, background):
  blender -b --python Utils/AssetGen/clay_sheet.py -- <out.png> <file>[=label] ... [--az 35] [--el 20] [--size 640]
Files: .glb (Blender frame of the coarse meshes) or .msh (see load ()). Each object is
turned by az about its centre; the camera looks at the row from -y, el up. Each is placed in its own column at the same scale
(the largest extent of the first file), lit by Workbench studio light with cavity."""

import math, os, sys
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname (os.path.abspath (__file__))
sys.path.insert (0, os.path.join (HERE, "..", "BlenderMsh"))


def load (path):
	"""path[@orb]: @orb for a .msh in Orbiter's own frame (kit pieces: front +z), turned to face -y;
	the scatter rocks and AssetGen meshes are written from Blender's frame (no turn)"""
	before = set (bpy.data.objects)
	orb = path.endswith ("@orb")
	path = path[:-4] if orb else path
	if path.endswith (".msh"):
		import orbiter_msh as om
		om.import_msh (path)
		obs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
		obs = [o for o in obs if not (o.get ("orb_flag", 0) & 0x3)]  # (hidden or collision-only groups left out)
		if orb:
			for o in obs: o.matrix_world = Matrix.Rotation (math.pi, 4, 'Z') @ o.matrix_world
	else:
		bpy.ops.import_scene.gltf (filepath=path)
		obs = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
	for o in bpy.data.objects:
		if o not in before and o not in obs: o.hide_render = True
	return obs


def bounds (obs):
	pts = [o.matrix_world @ v.co for o in obs for v in o.data.vertices]
	return Vector ([min (p[i] for p in pts) for i in range (3)]), Vector ([max (p[i] for p in pts) for i in range (3)])


def main ():
	a = sys.argv[sys.argv.index ("--") + 1:]
	opt = lambda k, d: float (a[a.index (k) + 1]) if k in a else d
	az, el, size = math.radians (opt ("--az", 35)), math.radians (opt ("--el", 20)), int (opt ("--size", 640))
	for k in ("--az", "--el", "--size"):
		if k in a: i = a.index (k); del a[i:i + 2]
	out, items = a[0], [(s.split ("=", 1) + [None])[:2] for s in a[1:]]
	bpy.ops.wm.read_factory_settings (use_empty=True)
	sc = bpy.context.scene
	groups = [load (p) for p, _ in items]
	lo, hi = bounds (groups[0])
	ext = max (hi - lo)
	gap = ext * 1.5
	for i, g in enumerate (groups):
		l, h = bounds (g)
		c = Vector (((l.x + h.x) / 2, (l.y + h.y) / 2, l.z))
		for o in g: o.matrix_world = Matrix.Translation ((i * gap, 0, 0)) @ Matrix.Rotation (az, 4, 'Z') @ Matrix.Translation (-c) @ o.matrix_world
	sc.render.engine = 'BLENDER_WORKBENCH'
	sh = sc.display.shading
	sh.light, sh.color_type, sh.single_color = 'STUDIO', 'SINGLE', (0.75, 0.75, 0.75)
	sh.show_cavity, sh.cavity_type = True, 'BOTH'
	sc.render.resolution_x, sc.render.resolution_y = size * len (groups), size
	sc.render.film_transparent = False
	sc.world = bpy.data.worlds.new ("w")
	sc.world.color = (0.12, 0.12, 0.13)
	cam = bpy.data.objects.new ("cam", bpy.data.cameras.new ("cam"))
	sc.collection.objects.link (cam)
	sc.camera = cam
	cam.data.type = 'ORTHO'
	cam.data.ortho_scale = gap * len (groups)
	cam.data.clip_end = ext * 100
	d = Vector ((0.0, -math.cos (el), math.sin (el)))  # (the objects are turned by az instead)
	centre = Vector (((len (groups) - 1) * gap / 2, 0, ext * 0.4))
	cam.location = centre + d * ext * 10
	cam.rotation_euler = (-d).to_track_quat ('-Z', 'Y').to_euler ()
	sc.render.filepath = out
	bpy.ops.render.render (write_still=True)
	labels = [lab or os.path.basename (p) for p, lab in items]
	print ("SHEET %s: %s" % (out, " | ".join (labels)), flush=True)


if __name__ == "__main__":
	main ()
