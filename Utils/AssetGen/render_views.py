# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""Conditioning images for Direct3D-V3 (Blender, background mode):
  blender -b --python Utils/AssetGen/render_views.py -- <in.glb> <out prefix> [--size 1024] [--mode clay|normal] [--views front,left,back,right]
Orthographic, transparent background (the alpha is the model's mask), framed on the
mesh's bounds. Writes <prefix>_<view>.png. Views (glTF frame, y up): front looks from +z,
left from +x, back from -z, right from -x (the node's quarter turns); in the Blender frame
of the coarse meshes: front from -y, left from +x, back from +y, right from -x. 'clay'
is Workbench studio light with cavity; 'normal' the world normals as colours."""

import math, os, sys
import bpy
from mathutils import Vector

VIEW_DIRS = {"front": (0, -1, 0), "left": (1, 0, 0), "back": (0, 1, 0), "right": (-1, 0, 0)}


def main ():
	a = sys.argv[sys.argv.index ("--") + 1:]
	src, prefix = a[0], a[1]
	size = int (a[a.index ("--size") + 1]) if "--size" in a else 1024
	mode = a[a.index ("--mode") + 1] if "--mode" in a else "clay"
	views = a[a.index ("--views") + 1].split (",") if "--views" in a else ["front"]
	bpy.ops.wm.read_factory_settings (use_empty=True)
	bpy.ops.import_scene.gltf (filepath=src)
	obs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
	pts = [o.matrix_world @ v.co for o in obs for v in o.data.vertices]
	lo = Vector ([min (p[i] for p in pts) for i in range (3)])
	hi = Vector ([max (p[i] for p in pts) for i in range (3)])
	centre, ext = (lo + hi) / 2, max (hi - lo)
	sc = bpy.context.scene
	sc.render.engine = 'BLENDER_WORKBENCH'
	sh = sc.display.shading
	if mode == "normal":
		sh.light, sh.color_type = 'MATCAP', 'SINGLE'
		sh.studio_light = 'check_normal+y.exr'
	else:
		sh.light, sh.color_type = 'STUDIO', 'SINGLE'
		sh.single_color = (0.8, 0.8, 0.8)
		sh.show_cavity = True
		sh.cavity_type = 'BOTH'
	sc.render.film_transparent = True
	sc.render.resolution_x = sc.render.resolution_y = size
	cam = bpy.data.objects.new ("cam", bpy.data.cameras.new ("cam"))
	sc.collection.objects.link (cam)
	sc.camera = cam
	cam.data.type = 'ORTHO'
	cam.data.ortho_scale = ext * 1.1
	cam.data.clip_end = ext * 10
	for v in views:
		d = Vector (VIEW_DIRS[v])
		cam.location = centre + d * ext * 3
		cam.rotation_euler = (-d).to_track_quat ('-Z', 'Y').to_euler ()
		sc.render.filepath = "%s_%s.png" % (prefix, v)
		bpy.ops.render.render (write_still=True)
		print ("VIEW %s" % sc.render.filepath, flush=True)


if __name__ == "__main__":
	main ()
