#!/usr/bin/env python3
# [flightlog] Creator.FlightLog's checks of the flight log (Src/Orbiter/Creator/FlightLog.h),
# run by Tests/Creator/FlightLogTest.cmake after each Orbiter run:
#
#   FlightLogCheck.py ascent <flights dir> <keys.json>
#     flight 1 was started over, flight 2 flew to orbit:
#     - flight 2 began in the same state as flight 1 (Start over);
#     - every column of flight 2's data is in range, ten rows a second;
#     - the recorded inputs match the keys the pilot pressed, and when;
#     - the four delta-v sums make up what the engines delivered within 2 %;
#     - the events, the stages followed, the restart points, the definitions, the goals.
#   FlightLogCheck.py resume <flights dir> <restart name>
#     flight 3 flew on from flight 2's restart point: the same masses and speeds.
#
# Prints "FlightLogCheck: PASS|FAIL <what>" lines; exit code 1 on any failure.

import json
import math
import os
import struct
import sys

fails = 0


def check(name, cond, msg):
    global fails
    print("FlightLogCheck: %s %s %s" % ("PASS" if cond else "FAIL", name, msg))
    if not cond:
        fails += 1


def load(fdir, n):
    with open(os.path.join(fdir, str(n), "flight.json")) as f:
        return json.load(f)


def read_data(path):
    recs = []
    with open(path, "rb") as f:
        if f.read(8) != b"ORBFLOG1":
            raise ValueError("not a flight's data")
        while True:
            h = f.read(16)
            if len(h) < 16:
                break
            v, n, t = struct.unpack("<IId", h)
            vals = struct.unpack("<%df" % n, f.read(4 * n))
            recs.append((v, t, vals))
    return recs


# each column's range (inclusive); tank:* are fills 0..1
RANGES = {
    "lat": (-90, 90), "lng": (-180, 180), "alt": (-50, 2e6), "downrange": (0, 2e7),
    "airspeed": (0, 12000), "groundspeed": (0, 12000), "orbspeed": (0, 12000), "vspeed": (-3000, 3000),
    "pitch": (-90, 90), "bank": (-180, 180), "heading": (0, 360), "aoa": (-180, 180), "slip": (-180, 180),
    "mass": (1, 2e6), "thrust": (0, 2e7), "drag": (0, 5e6), "lift": (0, 5e6), "dynp": (0, 2e5), "mach": (0, 40),
    "load": (-15, 15), "loadz": (-15, 15), "skintemp": (0, 4000), "apoapsis": (-1, 1e9), "periapsis": (-7e6, 1e9),
    "main": (0, 1), "retro": (0, 1), "hover": (0, 1),
    "dv_delivered": (0, 20000), "dv_gained": (-1000, 20000), "dv_gravity": (-500, 10000), "dv_drag": (-100, 5000),
    "dv_steering": (0, 10000),
    "in_main": (0, 1), "in_retro": (0, 1), "in_hover": (0, 1), "in_pitch": (-1, 1), "in_yaw": (-1, 1), "in_bank": (-1, 1),
    "in_trim": (-1, 1), "in_rcsmode": (0, 2), "in_nav": (0, 255), "in_warp": (0.01, 100000),
}


def ascent(fdir, keys_path):
    f1, f2 = load(fdir, 1), load(fdir, 2)
    # ---- Start over: flight 1 ended so, flight 2 began where flight 1 began
    check("startover", f1["outcome"] == "started over", "flight 1 ended \"%s\"" % f1["outcome"])
    s1, s2 = f1["start"]["vessels"], f2["start"]["vessels"]
    worst = 0.0
    same = len(s1) == len(s2) and f1["start"]["step"] == f2["start"]["step"]
    for a, b in zip(s1, s2):
        same = same and a["name"] == b["name"] and a["tanks"].keys() == b["tanks"].keys()
        for k in ("mass", "alt", "speed"):
            worst = max(worst, abs(a[k] - b[k]))
        worst = max(worst, abs(a["lat"] - b["lat"]) * 1.1e5, abs(a["lng"] - b["lng"]) * 1.1e5)
        for t in a["tanks"]:
            worst = max(worst, abs(a["tanks"][t] - b["tanks"].get(t, -1e9)))
    check("startover", same and worst < 0.01, "flight 2 began in flight 1's state: %d vessels, worst difference %.3g" % (len(s2), worst))
    check("startover", f2["scenario"] == f1["scenario"], "from the same scenario")

    # ---- the data: every column in range, ten rows a second
    recs = read_data(os.path.join(fdir, "2", "data.bin"))
    vessels = f2["vessels"]
    check("data", len(vessels) == 4 and vessels[0]["member"] == "ship", "4 vessels followed: %s" % ", ".join(v["name"] for v in vessels))
    rows = [[] for _ in vessels]
    for v, t, vals in recs:
        rows[v].append((t, vals))
    bad = []
    for i, v in enumerate(vessels):
        cols = v["columns"]
        for t, vals in rows[i]:
            if len(vals) != len(cols):
                bad.append("%s: %d values for %d columns" % (v["name"], len(vals), len(cols)))
                break
            for c, x in zip(cols, vals):
                lo, hi = (0, 1) if c.startswith("tank:") else RANGES.get(c, (-1e30, 1e30))
                if c not in RANGES and not c.startswith("tank:"):
                    bad.append("%s: unknown column %s" % (v["name"], c))
                if not math.isfinite(x) or x < lo or x > hi:
                    bad.append("%s %s = %g at %.1f s (range %g..%g)" % (v["name"], c, x, t, lo, hi))
        if len(bad) > 20:
            break
    check("columns", not bad, "every column of every row in range" + ("" if not bad else ": " + "; ".join(bad[:8])))
    ship = rows[0]
    dur = f2["summary"]["duration"]
    cols = vessels[0]["columns"]
    col = {c: i for i, c in enumerate(cols)}
    # (ten a second at time acceleration 1; one a step when a step is longer)
    gaps = [b[0] - a[0] for a, b in zip(ship, ship[1:]) if a[1][col["in_warp"]] == 1 and b[1][col["in_warp"]] == 1]
    warped = sum(b[0] - a[0] for a, b in zip(ship, ship[1:]) if b[1][col["in_warp"]] != 1)
    expect = (dur - warped) * 10
    check("rate", gaps and min(gaps) > 0.079 and max(gaps) < 0.121 and abs(len(ship) - expect) < 0.03 * expect + 200,
          "the ship: %d rows over %.0f s, %.0f s of it at time acceleration (steps %.3f..%.3f s at 1x)" % (len(ship), dur, warped, min(gaps), max(gaps)))
    alt = [vals[col["alt"]] for _, vals in ship]
    mass = [vals[col["mass"]] for _, vals in ship]
    check("columns", max(alt) > 120e3 and mass[-1] < 0.25 * mass[0], "the ship climbed to %.0f km and the stack went from %.0f t to %.0f t" % (max(alt) / 1000, mass[0] / 1000, mass[-1] / 1000))
    for i, v in enumerate(vessels[1:], 1):
        check("followed", not v["docked"] and len(rows[i]) > 0 and rows[i][-1][0] > (f2["summary"]["duration"] * 0.15),
              "%s left the ship and was followed for %.0f s (%s)" % (v["name"], rows[i][-1][0] if rows[i] else -1, "still followed" if v["followed"] else "no longer"))

    # ---- the inputs against the keys pressed, and when
    with open(keys_path) as f:
        keys = json.load(f)
    t0 = f2["simt0"]
    ev = f2["events"]
    inputs = [e for e in ev if e["type"] == "input"]
    steps = [e for e in ev if e["type"] == "step"]

    def near(lst, t, pred, tol=0.1):
        return [e for e in lst if abs(e["t"] - t) <= tol and pred(e)]

    misses = []
    for k in keys:
        t = k["t"] - t0
        if "key" in k:
            name = k["key"]
            if name == "Space":
                hit = near(steps, t, lambda e: e.get("by") == "key" and e.get("keyName") == "Space")
            elif name == "Numpad5":
                hit = near(inputs, t, lambda e: e.get("what") == "nav" and e.get("mode") == "killrot" and e.get("on"))
            elif name == "Divide":
                hit = near(inputs, t, lambda e: e.get("what") == "rcs")
            elif name == "T":  # (time acceleration changes 0.2 s after its key: Orbiter's)
                hit = near(inputs, t, lambda e: e.get("what") == "warp" and e.get("value", 0) > 1.5, tol=0.3)
            elif name == "R":
                hit = near(inputs, t, lambda e: e.get("what") == "warp" and abs(e.get("value", 0) - 1) < 1e-6, tol=0.3)
            else:
                hit = []
            if not hit:
                misses.append("%s at %.2f s" % (name, t))
        else:
            x = k["throttle"]
            hit = near(inputs, t, lambda e: e.get("what") == "main" and abs(e.get("value", -1) - x) < 0.01, tol=0.1)
            # and the rows: the main command at the next sample
            after = [vals[col["in_main"]] for tt, vals in ship if t + 0.02 < tt <= t + 0.15]
            if not hit or not after or abs(after[0] - x) > 0.01:
                misses.append("throttle %.2f at %.2f s (rows %s)" % (x, t, after[:1]))
    check("inputs", not misses and len(keys) >= 10,
          "%d keys and throttle settings, each in the log at its time%s" % (len(keys), "" if not misses else ": missing " + ", ".join(misses)))

    # ---- the delta-v book: the four make up what the engines delivered
    dv = f2["dv"]
    four = dv["gained"] + dv["gravity"] + dv["drag"] + dv["steering"]
    err = abs(four - dv["delivered"]) / max(dv["delivered"], 1)
    check("deltav", err < 0.02 and dv["delivered"] > 5000,
          "delivered %.1f m/s; gained %.1f + gravity %.1f + drag %.1f + steering %.1f = %.1f (%.2f %% off)" %
          (dv["delivered"], dv["gained"], dv["gravity"], dv["drag"], dv["steering"], four, err * 100))
    check("deltav", dv["gravity"] > 500 and dv["drag"] > 1 and dv["steering"] > 1, "losses to gravity, drag and steering are all there")
    last = ship[-1][1]
    check("deltav", abs(last[col["dv_delivered"]] - dv["delivered"]) < 0.02 * dv["delivered"], "the rows' running sum agrees (%.1f m/s)" % last[col["dv_delivered"]])

    # ---- the events
    types = [e["type"] for e in ev]
    need = ["start", "liftoff", "step", "separate", "jettison", "engine out", "max q", "max load", "orbit", "end"]
    check("events", all(t in types for t in need), "has " + ", ".join(t for t in need if t in types) +
          ("" if all(t in types for t in need) else "; missing " + ", ".join(t for t in need if t not in types)))
    ids = [e["id"] for e in steps]
    check("events", ids == ["liftoff", "boosters", "stage1", "fairing"], "the steps in order: %s" % ids)
    by = [e["by"] for e in steps]
    check("events", by == ["key", "itself", "key", "itself"], "run by the key or by themselves: %s" % by)
    seps = [e["id"] for e in ev if e["type"] == "separate"]
    jets = [e["id"] for e in ev if e["type"] == "jettison"]
    check("events", sorted(seps) == ["sep1", "sepbl", "sepbr"] and sorted(jets) == ["petal_l", "petal_r"], "separations %s, jettisons %s" % (seps, jets))
    check("events", all(a <= b for a, b in zip([e["t"] for e in ev], [e["t"] for e in ev][1:])), "in time order")
    check("outcome", f2["outcome"] == "in orbit" and f2["status"] == "finished", "flight 2: %s, %s" % (f2["outcome"], f2["status"]))

    # ---- restart points: a file each, the state then
    rs = {r["name"]: r for r in f2["restarts"]}
    needr = ["liftoff", "step-liftoff", "step-boosters", "step-stage1", "step-fairing"]
    ok = all(n in rs and os.path.isfile(os.path.join(fdir, "2", rs[n]["file"])) and len(rs[n]["vessels"]) >= 1 for n in needr)
    check("restarts", ok, "restart points: %s" % ", ".join(sorted(rs)))

    # ---- the definitions as flown, the start scenario
    d = os.path.join(fdir, "2", "def")
    files = f2["defs"]["files"]
    check("defs", sorted(files) == ["B/vessel.def", "S1/vessel.def", "vessel.def"] and all(os.path.isfile(os.path.join(d, x)) for x in files)
          and len(f2["hash"]) == 16 and f2["hash"] == f1["hash"], "def/: %s, hash %s (the same as flight 1's)" % (files, f2["hash"]))
    check("defs", os.path.isfile(os.path.join(fdir, "2", "start.scn")), "start.scn")

    # ---- the goals
    g = {x["kind"]: x["status"] for x in f2["goals"]}
    want = {"orbit": "met", "highest": "met", "maxLoad": "met", "maxQ": "failed", "stageLeft": "met", "attached": "met", "duration": "met"}
    check("goals", g == want, "goals: %s" % g)


def resume(fdir, name):
    f3 = load(fdir, 3)
    fr = f3.get("from", {})
    check("resume", f3.get("fromRestart") and fr.get("flight") == 2 and fr.get("restart") == name, "flight 3 flew on from flight 2's %s (%s)" % (name, fr))
    res = f3.get("resumed", [])
    worst_m = max((abs(r["mass"] - r["massThen"]) for r in res if "mass" in r), default=1e9)
    worst_v = max((abs(r["speed"] - r["speedThen"]) for r in res if "speed" in r), default=1e9)
    check("resume", len(res) >= 2 and all("mass" in r for r in res) and worst_m < 0.5 and worst_v < 0.05,
          "%d vessels resumed with the same masses (worst %.3g kg) and speeds (worst %.3g m/s)" % (len(res), worst_m, worst_v))
    types = [e["type"] for e in f3["events"]]
    check("resume", "start" in types and f3["status"] == "finished", "its own log: %s" % ", ".join(types))


def main():
    try:
        if sys.argv[1] == "ascent":
            ascent(sys.argv[2], sys.argv[3])
        else:
            resume(sys.argv[2], sys.argv[3])
    except Exception as e:  # (a missing file, a bad log: a failure, said plainly)
        import traceback
        traceback.print_exc()
        check("log", False, "cannot check: %s" % e)
    print("FlightLogCheck: %s" % ("failed" if fails else "passed"))
    sys.exit(1 if fails else 0)


main()
