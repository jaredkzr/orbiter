# [basebuilder] M8 Vulkan.GroundMarkView: the frames of Script/Tests/GroundMarkView.lua
# (GroundMarkView-<m0..e1>.png in the directory given), straight above (70 m on the Moon, 35 m on Earth):
#  - the pad intact: of the pixels the pad changed (m0 -> m1; 6 px in from its edge), under 3 % changed
#    again when the road across it and the hangar's patch reaching onto it came (m1 -> m2;
#    m2 scaled onto m1 by the pad's yellow edge: the patch's level, shared with the pad,
#    moves it - a few pixels)
#  - the road and patch drawn: over 5 % of the frame changed outside the pad (m1 -> m2)
#  - Earth's road marked: of the pixels the road changed (e0 -> e1), over 1.5 % white
#    (its edge lines and centre dashes)
#   python3 -I GroundMarkView.py <dir>
import sys
from PIL import Image

d = sys.argv[1]
def frame(n):
    return list(Image.open("%s/GroundMarkView-%s.png" % (d, n)).convert("RGB").get_flattened_data())
def changed(p, q):
    return abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]) > 60

m0, m1, m2, e0, e1 = (frame(n) for n in ("m0", "m1", "m2", "e0", "e1"))
w, h = Image.open("%s/GroundMarkView-m0.png" % d).size
def yellow_box(f):
    xs, ys = [], []
    for i, p in enumerate(f):
        if p[0] > 150 and p[1] > 100 and p[2] < 90 and p[0] - p[2] > 80:
            xs.append(i % w); ys.append(i // w)
    return (min(xs), min(ys), max(xs), max(ys)) if len(xs) > 100 else None
b1, b2 = yellow_box(m1), yellow_box(m2)
m2r = m2
if b1 and b2 and b1[2] > b1[0] and b1[3] > b1[1]:
    sx = (b2[2] - b2[0]) / float(b1[2] - b1[0]); sy = (b2[3] - b2[1]) / float(b1[3] - b1[1])
    img = Image.open("%s/GroundMarkView-m2.png" % d).convert("RGB")
    m2r = list(img.transform((w, h), Image.AFFINE, (sx, 0, b2[0] - b1[0] * sx, 0, sy, b2[1] - b1[1] * sy), Image.BILINEAR).get_flattened_data())
# (below the top bar and above the bottom edge; inside the side panels)
inside = [0.1 * w <= i % w < 0.9 * w and 0.1 * h <= i // w < 0.95 * h for i in range(w * h)]
pad0 = [inside[i] and changed(m0[i], m1[i]) for i in range(w * h)]
# (its inside: 6 px in from its edge, where the scaled frame's stripes do not line up exactly)
E = 6
pad = [pad0[i] and E <= i % w < w - E and E <= i // w < h - E and pad0[i - E] and pad0[i + E] and pad0[i - E * w] and pad0[i + E * w]
       for i in range(w * h)]
npad = sum(pad)
padHit = sum(1 for i in range(w * h) if pad[i] and changed(m1[i], m2r[i]))
nIn = sum(inside)
drawn = sum(1 for i in range(w * h) if inside[i] and not pad[i] and changed(m1[i], m2[i]))
road = [inside[i] and changed(e0[i], e1[i]) for i in range(w * h)]
nroad = sum(road)
white = sum(1 for i in range(w * h) if road[i] and min(e1[i]) > 200)
msgs = []
ok = True
if npad < 0.02 * nIn:
    ok = False; msgs.append("the pad not seen (%d px)" % npad)
elif padHit > 0.03 * npad:
    ok = False; msgs.append("the pad drawn over: %.1f %% of it changed" % (100.0 * padHit / npad))
else:
    msgs.append("the pad intact (%.1f %% of it changed)" % (100.0 * padHit / npad))
if drawn < 0.05 * nIn:
    ok = False; msgs.append("the road and patch not drawn (%.1f %% of the frame)" % (100.0 * drawn / nIn))
else:
    msgs.append("road and patch over %.0f %% of the frame" % (100.0 * drawn / nIn))
if nroad < 0.02 * nIn:
    ok = False; msgs.append("Earth's road not seen (%d px)" % nroad)
elif white < 0.015 * nroad:
    ok = False; msgs.append("Earth's road unmarked (%.1f %% white)" % (100.0 * white / nroad))
else:
    msgs.append("Earth's road marked (%.1f %% white)" % (100.0 * white / nroad))
print("GroundMarkView: %s (%s)" % ("passed" if ok else "failed", "; ".join(msgs)))
