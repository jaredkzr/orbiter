#!/usr/bin/env python3
"""Vulkan.ReentryTrail: the glowing trail a reentry leaves in the air, seen from
the ground at night: as long as the way flown while it was laid (by the
performance log), at rest in the air - its lumps stay where they are in the
picture while the ship flies on - and gone, with no line across the sky, when
the ship is put elsewhere.
    python3 ReentryTrail.py <dir for the pictures and the frames' log>
"""
import glob
import os
import re
import sys
import time

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FLOWN = 45.0  # [s]
SPEED = 7.4   # [km/s]
STILL = 0.8   # the lumps' likeness from a picture to the one a second later
SLIP = 6      # [pixels] their way in it, at most (the ship's: about 170)


def main():
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    if os.environ.get("ORBITER_BUILD"):
        os.environ["ORBITER_BUILD"] = os.path.abspath(os.environ["ORBITER_BUILD"])
    sys.path.insert(0, os.path.join(ROOT, "Tests", "Look"))
    os.chdir(ROOT)
    import look
    import views
    g = look.Game("reentrytrail", os.path.join(ROOT, views.BASE), {"ORBITER_VK_PERFLOG": "1", "ORBITER_VK_PERFLOG_S": "0.5"})

    def length():
        """[km] by the performance log, after its next line"""
        t = time.time()
        while time.time() - t < 1.6:
            g.fly(5)
        logs = sorted(glob.glob(os.path.join(g.sess["dir"], "**", "test_*"), recursive=True), key=os.path.getmtime)
        m = re.findall(r"reentrytrailkm[ =:]+(\d+)", open(logs[-1]).read()) if logs else []
        return float(m[-1]) if m else -1.0

    def fly(lng):
        g.lua(f'LOOK.fly ("S", "DeltaGlider", "Earth", {lng}, 30, 85000, 90, 0, 40, 0, {SPEED * 1000})')
        g.wait(1)
        g.lua('LOOK.setatt () LOOK.keep () LOOK.fuel ("S", 0) LOOK.focus ("S")')
        return float(g.ev("oapi.get_simtime ()"))

    def light(name):
        """the trail's light in the picture's columns: its red over its green"""
        f = os.path.join(d, name + ".png")
        if os.path.exists(f):
            os.remove(f)
        g.shot(f)
        a = np.asarray(Image.open(f).convert("RGB"), dtype=float)
        return np.clip(a[..., 0] - a[..., 1] - 4, 0, None).sum(0)

    def lumps(x):
        k = np.ones(161) / 161
        y = np.log(np.convolve(x, np.ones(7) / 7, "same") + 30)
        return (y - np.convolve(y, k, "same"))[100:-100]

    try:
        g.sun("Earth", -96, 30, -30)
        t0 = fly(-100)
        while float(g.ev("oapi.get_simtime ()")) - t0 < FLOWN:
            g.fly(20)
        long = length()
        flown = SPEED * (float(g.ev("oapi.get_simtime ()")) - t0)
        # from the ground some 90 km beside its path, a camera that stays
        g.lua('local e = vessel.get_interface ("S"):get_equpos () oapi.set_cameramode ({mode="ground", ref="Earth", '
              'lng=math.deg (e.lng) - 1.8, lat=math.deg (e.lat) - 0.8, alt=3, phi=1.5708, tht=0.75}) oapi.set_cameraaperture (math.rad (50) / 2)')
        g.fly(90)
        a = light("then")
        g.fly(30)
        b = light("now")
        u, v = lumps(a), lumps(b)
        like = [(float(np.corrcoef(u[200:-200], np.roll(v, k)[200:-200])[0, 1]), k) for k in range(-190, 191)]
        best, slip = max(like)
        fly(-60)
        g.fly(60)
        after = length()
        gone = light("after").sum() / max(a.sum(), 1.0)
    finally:
        g.stop()
    bad = abs(long / flown - 1) > 0.15 or best < STILL or abs(slip) > SLIP or after > 80 or gone > 0.1
    print(f"ReentryTrail: {'failed' if bad else 'passed'} ({long:.0f} km long, {flown:.0f} flown; its lumps {best:.2f} alike a second later, "
          f"{slip} pixels on; the ship elsewhere: {after:.0f} km, {gone:.0%} of its light)")
    sys.exit(bad)


if __name__ == "__main__":
    main()
