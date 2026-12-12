# [basebuilder] M9 Vulkan.KitArtView: the frames of Script/Tests/KitArtView.lua
# (KitArtView-<m0..v1>.png in the directory given): for each kit (m: the Moon's
# corridor chain, e: Earth's launch mount and the ship on it, v: Venus's walkway)
# the pieces drew over a share of the frame's middle (pixels changed from the
# frame before them), and no frame is mostly black.
#   python3 -I KitArtView.py <dir>
import sys
from PIL import Image

d = sys.argv[1]
MIN = { "m": 0.03, "e": 0.03, "v": 0.01 } # (the share of the middle each kit changed at least)
fails, notes = [], []
for k in ("m", "e", "v"):
    a = Image.open("%s/KitArtView-%s0.png" % (d, k)).convert("RGB")
    b = Image.open("%s/KitArtView-%s1.png" % (d, k)).convert("RGB")
    w, h = a.size
    box = (int(0.1 * w), int(0.1 * h), int(0.9 * w), int(0.95 * h))
    pa, pb = list(a.crop(box).getdata()), list(b.crop(box).getdata())
    n = sum(1 for p, q in zip(pa, pb) if abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]) > 45)
    share = n / len(pa)
    mean = sum(sum(q) for q in pb) / (3.0 * len(pb))
    notes.append("%s %.1f %% changed, mean %.0f" % (k, 100 * share, mean))
    if share < MIN[k]: fails.append("%s: the kit drew over %.1f %% (< %.0f %%)" % (k, 100 * share, 100 * MIN[k]))
    if mean < 20: fails.append("%s: the frame is black (mean %.0f)" % (k, mean))
if fails:
    print("KitArtView: failed (%s; %s)" % ("; ".join(fails), ", ".join(notes)))
else:
    print("KitArtView: passed (%s)" % ", ".join(notes))
