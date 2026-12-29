#!/usr/bin/env python3
"""Vulkan.Shocks: the shock waves about a fast ship (ShockWaves.cpp). A DG-S
flown past the camera at Mach 1.65 and at Mach 0.7, with the waves strong and
off: at Mach 1.65 their pass is in every frame and the picture has their
lines; at Mach 0.7, and switched off, there is neither.
    python3 Shocks.py <Orbiter> <dir for the pictures and logs>
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

LINES = 0.4   # [%] of the picture changed by over CHANGE (of 255) by the waves, at least
STILL = 0.05  # ... at most where there are none
CHANGE = 12
VIEWS = (("fast", 560), ("slow", 235))  # [m/s] at 3 km


def run(exe, d, level):
    out = os.path.join(d, f"level{level}")
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        os.remove(os.path.join(out, f))
    s = """timeout 8
wait 40
lua v = vessel.get_focusinterface (); base = v:get_status (2); nose = v:globalrot ({x=0,y=0,z=1})
lua function put (spd) local st = v:get_status (2); st.status = 0; st.arot = base.arot; st.rpos = vec.add (base.rpos, vec.mul (vec.unit (base.rpos), 3000)); st.rvel = vec.add (base.rvel, vec.mul (nose, spd)); st.vrot = {x=0,y=0,z=0}; v:defset_status (st) end
"""
    for name, speed in VIEWS:
        s += f"""lua put ({speed}); oapi.set_cameramode ({{mode = "track", trackmode = "auto", reldist = 5, phi = 1.4, tht = 0.1}})
wait 45
lua check ("{name}", true, string.format ("Mach %.2f frame", v:get_machnumber ()))
screenshot {out}/{name}.png
wait 3
"""
    with open(os.path.join(out, "run.input"), "w") as f:
        f.write(s + "exit\n")
    env = dict(os.environ, ORBITER_VK_OFFSCREEN="1", ORBITER_VK_SKY="0", ORBITER_MFD_WINDOWS="0", ORBITER_NO_SAVE="1",
               ORBITER_NO_SCATTER="1", ORBITER_DAMAGE="0", ORBITER_VK_SHOCKS=str(level), ORBITER_VK_VAPOUR="0",
               ORBITER_VK_FRAMETIMES=f"{out}/times.txt", ORBITER_LOG=f"{out}/run.log", ORBITER_VK_TEST_INPUT=f"{out}/run.input")
    with open(os.path.join(out, "run.out"), "w") as f:
        subprocess.run([exe, "-p", "VulkanClient", "--fixedstep=0.02", "--scenario=Delta-glider/DG-S ready for takeoff"],
                       env=env, stdout=f, stderr=f, timeout=120)
    rows = [" shocks=" in r for r in open(f"{out}/times.txt") if not r.startswith("#")]
    pics = [np.asarray(Image.open(f"{out}/{n}.png").convert("RGB"), dtype=float) for n, _ in VIEWS]
    # (48 frames a view, the last ends the run; without the first ones, where the ship is put there)
    n = len(rows)
    return pics, [sum(rows[n - 85:n - 55]) / 30, sum(rows[n - 35:n - 5]) / 30]


def main():
    exe, d = (os.path.abspath(a) for a in sys.argv[1:3])
    (on, onPass), (off, offPass) = run(exe, d, 2), run(exe, d, 0)
    fast, slow = ((np.abs(a - b).max(-1) > CHANGE).mean() * 100 for a, b in zip(on, off))
    ok = onPass == [1, 0] and offPass == [0, 0] and fast > LINES and slow < STILL
    print(f"Shocks: {'passed' if ok else 'failed'} (the pass in {onPass[0]:.0%} of the frames at Mach 1.65, {onPass[1]:.0%} at Mach 0.7; "
          f"off {offPass[0]:.0%}, {offPass[1]:.0%}; the picture changed {fast:.2f} %, {slow:.3f} %)")
    sys.exit(not ok)


if __name__ == "__main__":
    main()
