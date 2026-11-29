# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""Check a classic panel atlas against the art contract (ART-SPEC.md, section 6):
every sprite present at its size for the atlas's pxPerMm (within a pixel),
rotating sprites with the pivot at their centre and nothing outside the cell's
inscribed circle, 9-slice margins and content rectangles inside the sprite,
the gutters between sprites. Exit status 1 on any error.

    python3 -I Utils/PanelKit/check_atlas.py [Textures/Panels/Classic]
"""

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sprites import sprites  # noqa: E402

GUTTER = 16


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Textures", "Panels", "Classic")
    errs = []
    with open(os.path.join(d, "atlas.json")) as f:
        at = json.load(f)
    ppm = float(at.get("pxPerMm", 8))
    spec = sprites()
    have = at.get("sprites", {})
    for n in sorted(set(spec) - set(have)):
        errs.append("missing sprite " + n)
    for n in sorted(set(have) - set(spec)):
        errs.append("sprite %s is not in the contract" % n)
    pages = at.get("pages", [])
    try:
        import numpy as np
    except ImportError:
        np = None
    try:
        from PIL import Image
        imgs = [Image.open(os.path.join(d, p)).convert("RGBA") if p.lower().endswith(".png") else None for p in pages]
    except Exception as e:  # (no PIL, or a DDS page: the pixel checks are skipped)
        print("pixel checks skipped:", e)
        imgs = [None] * len(pages)
    rects = {}
    for n, e in sorted(have.items()):
        if n not in spec:
            continue
        s = spec[n]
        pg = e.get("page", -1)
        if not (0 <= pg < len(pages)):
            errs.append("%s: no page %s" % (n, pg))
            continue
        x, y, w, h = e["rect"]
        ew, eh = s["mm"][0] * ppm, s["mm"][1] * ppm
        if abs(w - ew) > 1 or abs(h - eh) > 1:
            errs.append("%s: %dx%d px, the contract says %gx%g at %g px/mm" % (n, w, h, ew, eh, ppm))
        if s["rotates"]:
            pv = e.get("pivot")
            if not pv or abs(pv[0] - w / 2) > 0.5 or abs(pv[1] - h / 2) > 0.5:
                errs.append("%s: a rotating sprite's pivot is its centre (%g, %g)" % (n, w / 2, h / 2))
        if s["slice"]:
            sl = e.get("slice")
            if not sl or len(sl) != 4 or sl[0] + sl[2] >= w or sl[1] + sl[3] >= h:
                errs.append("%s: needs 9-slice margins [l, t, r, b] smaller than the sprite" % n)
        if s["content"]:
            c = e.get("content")
            if not c or c[0] < 0 or c[1] < 0 or c[0] + c[2] > w or c[1] + c[3] > h:
                errs.append("%s: needs a content rectangle inside the sprite" % n)
        rects.setdefault(pg, []).append((n, x, y, w, h))
        img = imgs[pg] if pg < len(imgs) else None
        if img is not None:
            if x < 0 or y < 0 or x + w > img.size[0] or y + h > img.size[1]:
                errs.append("%s: off its page" % n)
            elif s["rotates"] and np is not None:
                a = np.array(img.crop((x, y, x + w, y + h)))[..., 3]
                yy, xx = np.mgrid[0:h, 0:w]
                out = np.hypot(xx + 0.5 - w / 2, yy + 0.5 - h / 2) > min(w, h) / 2
                if (a[out] > 8).any():
                    errs.append("%s: alpha outside the inscribed circle (it would be cut when turned)" % n)
    for pg, rs in rects.items():
        for i in range(len(rs)):
            for j in range(i + 1, len(rs)):
                a, b = rs[i], rs[j]
                if a[1] < b[1] + b[3] + GUTTER and b[1] < a[1] + a[3] + GUTTER and a[2] < b[2] + b[4] + GUTTER and b[2] < a[2] + a[4] + GUTTER:
                    errs.append("%s and %s: closer than the %d px gutter on page %d" % (a[0], b[0], GUTTER, pg))
    for e in errs:
        print("error:", e)
    print("%d sprites, %d pages: %s" % (len(have), len(pages), "ok" if not errs else "%d errors" % len(errs)))
    sys.exit(1 if errs else 0)


if __name__ == "__main__":
    main()
