#!/usr/bin/env python3
"""Stand-in meshes for the DG-V's payloads: each drawing's body as a plain box (Meshes/DeltaGliderV/Payloads).
Replaced by modelled ones (M5 task 10). Usage: payload_standin.py [id ...] (repo root; all without ids)"""
import json, glob, os, sys
COLOUR = {'living_module': (.72, .72, .70), 'satellite': (.62, .50, .22), 'crate_medium': (.55, .42, .20), 'crate_small': (.55, .42, .20), 'supply_pack': (.35, .45, .55), 'hydrogen_tank': (.75, .75, .78)}
def body (d):
    r = [s[2:] for s in d if s[1] == 'body' and s[0] == 'rect']
    return min (min (s[0], s[2]) for s in r), max (max (s[0], s[2]) for s in r), min (min (s[1], s[3]) for s in r), max (max (s[1], s[3]) for s in r)
for f in sorted (glob.glob ('Src/Vessel/DeltaGliderV/Config/DeltaGliderV/Payloads/*.json')):
    j = json.load (open (f)); i = j['id']
    if sys.argv[1:] and i not in sys.argv[1:]: continue
    u0, u1, x0, x1 = body (j['top']); _, _, y0, y1 = body (j['side']); h = (y1 - y0) / 2; cg = j.get ('cg', j['length'] / 2)
    lo, hi = (x0, -h, cg - u1), (x1, h, cg - u0); V, T = [], []
    for a in range (3):
        for s in (0, 1):
            b, c = (a + 1) % 3, (a + 2) % 3; n = [0, 0, 0]; n[a] = 2 * s - 1; k = len (V)
            for p, q in ((0, 0), (1, 0), (1, 1), (0, 1)):
                v = [0, 0, 0]; v[a] = (lo, hi)[s][a]; v[b] = (lo, hi)[p][b]; v[c] = (lo, hi)[q][c]; V.append ((*v, *n))
            # outward faces wind clockwise seen from outside, in Orbiter's left-handed frame: (v1-v0)x(v2-v0) along the normal
            T += [(k, k + 1, k + 2), (k, k + 2, k + 3)] if s else [(k, k + 2, k + 1), (k, k + 3, k + 2)]
    c = COLOUR.get (i, (.6, .6, .6)); os.makedirs ('Meshes/DeltaGliderV/Payloads', exist_ok=True)
    open (f'Meshes/DeltaGliderV/Payloads/{i}.msh', 'w').write ('MSHX1\nGROUPS 1\nLABEL Body\nMATERIAL 1\nTEXTURE 0\nGEOM %d %d\n' % (len (V), len (T))
        + ''.join (' '.join ('%g' % round (x, 5) for x in v) + '\n' for v in V) + ''.join ('%d %d %d\n' % t for t in T)
        + 'MATERIALS 1\nbody\nMATERIAL body\n%g %g %g 1\n%g %g %g 1\n0.2 0.2 0.2 1 20\n0 0 0 1\nTEXTURES 0\n' % (*c, *c))
