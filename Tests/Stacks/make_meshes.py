#!/usr/bin/env python3
# The plain meshes of the stack test rocket (Tests/Stacks/StackRocket): a
# second stage with a payload under a two-petal fairing, a first stage, a
# strap-on booster. Simple lathed shapes, one material each; the committed
# .msh files are this script's output (run it beside them to remake them).
import math, os

N = 24  # sides

def lathe(profile, th0=0.0, th1=2 * math.pi, n=N, inner=False):
    """profile: [(r, z)] from bottom to top; a surface of revolution between
    angles th0..th1 (radians, about z; th 0 is +x, pi/2 +y)"""
    verts, tris = [], []
    for k in range(n + 1):
        th = th0 + (th1 - th0) * k / n
        c, s = math.cos(th), math.sin(th)
        for (r, z) in profile:
            verts.append((r * c, r * s, z, c, s, 0.0))
    m = len(profile)
    for k in range(n):
        for i in range(m - 1):
            a = k * m + i; b = a + 1; c2 = a + m; d = c2 + 1
            if not inner:
                tris += [(a, c2, b), (b, c2, d)]
            else:
                tris += [(a, b, c2), (b, d, c2)]
    # normals along the profile slope
    out = []
    for idx, (x, y, z, nx, ny, nz) in enumerate(verts):
        i = idx % m
        r0, z0 = profile[max(i - 1, 0)]; r1, z1 = profile[min(i + 1, m - 1)]
        dr, dz = r1 - r0, z1 - z0
        l = math.hypot(dr, dz) or 1.0
        # outward normal: (dz, -dr) in (r, z)
        rn, zn = dz / l, -dr / l
        sgn = -1.0 if inner else 1.0
        out.append((x, y, z, sgn * rn * nx, sgn * rn * ny, sgn * zn))
    return out, tris

def disc(r, z, up, n=N):
    verts = [(0.0, 0.0, z, 0.0, 0.0, 1.0 if up else -1.0)]
    for k in range(n + 1):
        th = 2 * math.pi * k / n
        verts.append((r * math.cos(th), r * math.sin(th), z, 0.0, 0.0, 1.0 if up else -1.0))
    tris = [(0, k + 2, k + 1) if up else (0, k + 1, k + 2) for k in range(n)]
    return verts, tris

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

WHITE = ("White", (0.85, 0.85, 0.83, 0.3))
GREY = ("Engine", (0.25, 0.25, 0.27, 0.5))
GOLD = ("Foil", (0.8, 0.62, 0.25, 0.6))
ORANGE = ("Insulation", (0.78, 0.45, 0.2, 0.1))

def bell(zt, zb, rt, rb):
    return lathe([(rb, zb), (rt * 1.3, zt - (zt - zb) * 0.3), (rt, zt)], inner=False)

here = os.path.dirname(os.path.abspath(__file__))

# second stage (the ship's core): r 2, z -5 .. 4; its engine bell below
g = []
v, t = lathe([(2.0, -5.0), (2.0, 4.0)]); g.append((v, t, 1, "body"))
v, t = disc(2.0, -5.0, False); g.append((v, t, 1, "aft"))
v, t = disc(2.0, 4.0, True); g.append((v, t, 1, "top"))
v, t = bell(-5.0, -6.6, 0.45, 1.1); g.append((v, t, 2, "bell"))
write(os.path.join(here, "StackRocket", "s2core.msh"), g, [WHITE, GREY])

# payload: a squat gold cylinder on the stage, z 4 .. 7
g = []
v, t = lathe([(1.2, 4.0), (1.2, 6.8)]); g.append((v, t, 1, "payload"))
v, t = disc(1.2, 6.8, True); g.append((v, t, 1, "payload_top"))
write(os.path.join(here, "StackRocket", "payload.msh"), g, [GOLD])

# fairing petal (the -x half): a half shell z 4 .. 9, then an ogive to the tip at 12.5
prof = [(2.05, 4.0), (2.05, 9.0), (1.85, 10.4), (1.35, 11.5), (0.7, 12.2), (0.05, 12.5)]
g = []
v, t = lathe(prof, math.pi / 2, 3 * math.pi / 2, n=N // 2); g.append((v, t, 1, "petal_out"))
v, t = lathe([(r - 0.06, z) for (r, z) in prof], math.pi / 2, 3 * math.pi / 2, n=N // 2, inner=True); g.append((v, t, 1, "petal_in"))
write(os.path.join(here, "StackRocket", "petal.msh"), g, [WHITE])

# first stage: r 2, z -16 .. 16, an interstage ring to 17.8 on top, five bells
g = []
v, t = lathe([(2.0, -16.0), (2.0, 16.0)]); g.append((v, t, 1, "tank"))
v, t = lathe([(2.0, 16.0), (2.0, 17.8)]); g.append((v, t, 2, "interstage"))
v, t = lathe([(1.95, 16.0), (1.95, 17.8)], inner=True); g.append((v, t, 2, "interstage_in"))
v, t = disc(2.0, -16.0, False); g.append((v, t, 2, "thrust_plate"))
v, t = disc(2.0, 16.0, True); g.append((v, t, 1, "top"))
for k, (x, y) in enumerate([(0, 0), (1.2, 0), (-1.2, 0), (0, 1.2), (0, -1.2)]):
    v, t = bell(-16.0, -17.8, 0.35, 0.6)
    v = [(a + x, b + y, c, d, e, f) for (a, b, c, d, e, f) in v]
    g.append((v, t, 2, "bell%d" % k))
write(os.path.join(here, "StackRocket", "S1", "s1core.msh"), g, [ORANGE, GREY])

# booster: r 1, z -12 .. 9, a nose cone to 11.5, one bell
g = []
v, t = lathe([(1.0, -12.0), (1.0, 9.0), (0.75, 10.4), (0.35, 11.2), (0.03, 11.5)]); g.append((v, t, 1, "case"))
v, t = disc(1.0, -12.0, False); g.append((v, t, 2, "aft"))
v, t = bell(-12.0, -13.6, 0.45, 0.85); g.append((v, t, 2, "bell"))
write(os.path.join(here, "StackRocket", "B", "booster.msh"), g, [WHITE, GREY])
