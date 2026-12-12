# [basebuilder] M7 Vulkan.FloatingDeckView: how much of the frame a floating base
# over Jupiter drew (FloatingDeckView-0.png without it, -1.png with it, in the
# directory given): the pixels it changed that are its lit, grey deck and hull, not
# the tan clouds. Drawn: about 6 %; its clouds marched through the deck (a black
# silhouette, the clouds seen inside it): under 1 %.
#   python3 -I FloatingDeckView.py <dir>
import sys
from PIL import Image

d = sys.argv[1]
a = Image.open(d + "/FloatingDeckView-0.png").convert("RGB")
b = Image.open(d + "/FloatingDeckView-1.png").convert("RGB")
w, h = a.size
box = (int(0.1 * w), int(0.1 * h), int(0.9 * w), int(0.95 * h)) # (below the toolbar, inside the side panels)
pa, pb = list(a.crop(box).getdata()), list(b.crop(box).getdata())
n = 0
for p, q in zip(pa, pb):
    if abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]) > 60 and sum(q) > 210 and max(q) - min(q) < 20:
        n += 1
share = n / len(pa)
if share > 0.03:
    print("FloatingDeckView: passed (the base drawn over %.1f %% of the frame)" % (100 * share))
else:
    print("FloatingDeckView: failed (the base drawn over %.1f %% of the frame: its deck not drawn)" % (100 * share))
