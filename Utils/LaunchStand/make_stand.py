#!/usr/bin/env python3
# [stages] The launch stand (Vessels/LaunchStand: a stock definition, canonical,
# not focusable; design 5, 4.6) and its plain mesh (stand.msh): a
# concrete table on four legs with a square flame hole in the middle and four
# steel hold-down posts round it. A rocket stands on the table's top over the
# hole, held at the stand's attachment "hold" (6 m up) by its own toParent
# attachment "stand" (the hangar adds it under its lowest touchdown points). Frame: y up, the origin on the ground
# under the hole's middle. The committed .msh is this script's output:
#   python3 -I Utils/LaunchStand/make_stand.py
import os

H = 6.0        # the table's top [m]
T = 0.8        # its thickness
OUT = 7.0      # half its width
HOLE = 3.2     # half the flame hole's width
LEG = 0.8      # half a leg's width
POST = 0.3     # half a hold-down post's width; its height above the table
POST_H = 1.2


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def box(lo, hi, verts, tris):
    """an axis-aligned box: 6 faces of 4 vertices with their normals"""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    faces = [
        ((1, 0, 0), [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]),
        ((-1, 0, 0), [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)]),
        ((0, 1, 0), [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)]),
        ((0, -1, 0), [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]),
        ((0, 0, 1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]),
        ((0, 0, -1), [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)]),
    ]
    for n, q in faces:
        b = len(verts)
        for p in q:
            verts.append(p + n)
        for t in ((b, b + 1, b + 2), (b, b + 2, b + 3)):
            a, c, d = (verts[i][:3] for i in t)
            # (Orbiter's front faces: (v1 - v0) x (v2 - v0) outwards, as the other test meshes)
            tris.append(t if dot(cross(sub(c, a), sub(d, a)), n) > 0 else (t[0], t[2], t[1]))


def write(path, groups, materials):
    with open(path, "w") as f:
        f.write("MSHX1\nGROUPS %d\n" % len(groups))
        for (verts, tris, mat, label) in groups:
            f.write("LABEL %s\nMATERIAL %d\nTEXTURE 0\nGEOM %d %d\n" % (label, mat, len(verts), len(tris)))
            for v in verts:
                f.write("%.4f %.4f %.4f %.4f %.4f %.4f\n" % v)
            for t in tris:
                f.write("%d %d %d\n" % t)
        f.write("MATERIALS %d\n" % len(materials))
        for (name, _) in materials:
            f.write(name + "\n")
        for (name, col) in materials:
            r, g, b, spec = col
            f.write("MATERIAL %s\n%g %g %g 1\n%g %g %g 1\n%g %g %g 1 20\n0 0 0 1\n" % (name, r, g, b, r, g, b, spec, spec, spec))
        f.write("TEXTURES 0\n")


CONCRETE = ("Concrete", (0.62, 0.61, 0.58, 0.08))
STEEL = ("Steel", (0.22, 0.23, 0.25, 0.45))
STRIPE = ("Amber", (0.85, 0.55, 0.12, 0.25))

table, legs, posts, caps = ([], []), ([], []), ([], []), ([], [])
y0 = H - T
# the table: a square ring round the flame hole
box((-OUT, y0, HOLE), (OUT, H, OUT), *table)
box((-OUT, y0, -OUT), (OUT, H, -HOLE), *table)
box((-OUT, y0, -HOLE), (-HOLE, H, HOLE), *table)
box((HOLE, y0, -HOLE), (OUT, H, HOLE), *table)
# its legs
for sx in (-1, 1):
    for sz in (-1, 1):
        cx, cz = sx * (OUT - LEG - 0.2), sz * (OUT - LEG - 0.2)
        box((cx - LEG, 0.0, cz - LEG), (cx + LEG, y0, cz + LEG), *legs)
# the hold-down posts on the hole's corners, amber tops
d = HOLE + POST + 0.1
for sx in (-1, 1):
    for sz in (-1, 1):
        box((sx * d - POST, H, sz * d - POST), (sx * d + POST, H + POST_H - 0.25, sz * d + POST), *posts)
        box((sx * d - POST, H + POST_H - 0.25, sz * d - POST), (sx * d + POST, H + POST_H, sz * d + POST), *caps)

here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, "..", "..", "Vessels", "LaunchStand", "stand.msh")
write(out, [(table[0], table[1], 1, "table"), (legs[0], legs[1], 1, "legs"), (posts[0], posts[1], 2, "posts"), (caps[0], caps[1], 3, "caps")],
      [CONCRETE, STEEL, STRIPE])
print("wrote", os.path.normpath(out))
