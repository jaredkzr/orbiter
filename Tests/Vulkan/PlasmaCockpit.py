#!/usr/bin/env python3
"""Vulkan.PlasmaCockpit: the glowing gas of a reentry seen through a ship's own
windows: drawn from the cockpit at 75 km and 7.4 km/s, by the frame's GPU marks
("plasma") and as red light in the picture; none at 200 km, neither the pass
nor the light. The DeltaGlider and the DeltaGlider V, by night, nose 40 degrees up.
And only through the windows: with the nose into the flow and the pilot looking
down, none of it before the DeltaGlider's panel.
    python3 PlasmaCockpit.py <dir for the pictures and the frames' log>
"""
import os
import sys

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SHIPS = (("DeltaGlider", 0), ("DeltaGliderV", 5))  # its class, its pilot's 3D seat
RED = 6.0  # the picture's mean red over its mean green: with the gas past the windows more than without (of 255)
PANEL = (0.12, 0.24, 0.40, 0.42)  # where the DeltaGlider's panel is in the picture (left, top, right, bottom)
LIGHT = 12.0  # and there at most this (the gas's light falls into the cabin)


def main():
    d = os.path.abspath(sys.argv[1])
    os.makedirs(d, exist_ok=True)
    if os.environ.get("ORBITER_BUILD"):
        os.environ["ORBITER_BUILD"] = os.path.abspath(os.environ["ORBITER_BUILD"])
    sys.path.insert(0, os.path.join(ROOT, "Tests", "Look"))
    os.chdir(ROOT)
    import look
    import views
    g = look.Game("plasmacockpit", os.path.join(ROOT, views.BASE), {})

    def seen(cls, seat, km, aoa=40, down=0.0):
        """(share of the last frames with the gas's pass, the picture's red over its green; looking down: its panel's)"""
        g.lua(f'LOOK.fly ("S", "{cls}", "Earth", -100, 30, {km}000, 90, 0, {aoa}, 0, 7400)')
        g.wait(1)
        g.lua('LOOK.setatt () LOOK.keep () LOOK.fuel ("S", 0) LOOK.focus ("S")')
        g.fly(2)
        g.lua(f'LOOK.seat ("vc", {seat}, 70)')
        g.lua(f"oapi.set_cameracockpitdir (0, {-down})")
        g.fly(150)
        shot = os.path.join(d, f"{cls}_{km}km{'_down' if down else ''}.png")
        if os.path.exists(shot):
            os.remove(shot)
        g.shot(shot)
        g.fly(1)
        rows = g.last_times(20)
        a = np.asarray(Image.open(shot).convert("RGB"), dtype=float)
        if down:
            h, w = a.shape[:2]
            a = a[int(PANEL[1] * h):int(PANEL[3] * h), int(PANEL[0] * w):int(PANEL[2] * w)]
        g.lua('LOOK.focus ("OBS") LOOK.free () LOOK.away () LOOK.del ()')
        g.wait(3)
        return sum(" plasma=" in r for r in rows) / max(len(rows), 1), a[..., 0].mean() - a[..., 1].mean()

    bad, said = False, []
    try:
        g.sun("Earth", -100, 30, -30)
        for cls, seat in SHIPS:
            on, red = seen(cls, seat, 75)
            off, none = seen(cls, seat, 200)
            bad = bad or on < 1 or off > 0 or red - none < RED
            said.append(f"{cls}: the pass in {on:.0%} of the frames at 75 km, {off:.0%} at 200 km; red {red:.1f}, {none:.1f}")
        _, panel = seen(*SHIPS[0], 75, 3, 0.7)
        _, dark = seen(*SHIPS[0], 200, 3, 0.7)
        bad = bad or panel - dark > LIGHT
        said.append(f"on the DeltaGlider's panel {panel:.1f}, {dark:.1f}")
    finally:
        g.stop()
    print(f"PlasmaCockpit: {'failed' if bad else 'passed'} ({'. '.join(said)})")
    sys.exit(bad)


if __name__ == "__main__":
    main()
