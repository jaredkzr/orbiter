#!/usr/bin/env python3
"""Camera exposure reference scenes (docs/superpowers/plans/2026-12-16-vk-camera-exposure.md, M0).

  python3 Tests/Exposure/run.py make            # (re)write Tests/Exposure/scenes from their sources
  python3 Tests/Exposure/run.py render RUN [ENV=VAL ...] [--only 03,08]
                                                # render every scene offscreen into out/exposure/RUN:
                                                # <scene>.png (frame 900) + <scene>.csv (ORBITER_VK_EXPOSURE_LOG)
  python3 Tests/Exposure/run.py table RUN       # the last frame of each log as a markdown table
  python3 Tests/Exposure/run.py sheet RUN [RUN2] # contact sheet (two runs: side by side)
  python3 Tests/Exposure/run.py check [--build DIR] [--out DIR]
                                                # Vulkan.ExposureCheck: render every scene (TAA) and compare
                                                # its metered EV100 at frame 900 with expected.csv (+-0.5 EV);
                                                # the still scenes' EV steady over the last 60 frames (0.05 EV);
                                                # rows <scene>@<s>: at that simulation time (+-0.3 EV)

  python3 Tests/Exposure/run.py motion [--build DIR] [--out DIR]
                                                # Vulkan.ExposureMotion: the camera turned and zoomed, dusk, a
                                                # take-off by night; the exposure's course against MOTION's limits

Three Orbiter sessions at a time; waits for 6 GB of free memory before each."""
import os, re, shutil, subprocess, sys, time, csv, glob

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = os.path.join(ROOT, "out/build/linux-x64-headless-release")
SCN = os.path.join(ROOT, "Tests/Exposure/scenes")
OUT = os.path.join(ROOT, "out/exposure")
VK = os.path.join(BUILD, "Scenarios/VkTest")
COCKPIT = "BEGIN_CAMERA\n  TARGET {t}\n  MODE Cockpit\n  FOV 60.00\nEND_CAMERA"

# name, source scenario, script (Script/Tests/Exposure/<s>.lua) or None, extra env, cockpit target or None
SCENES = [
	("01_leo_sunlit",       "out/zodiacal/extern.scn", None, {}, None),
	("02_shadow_milkyway",  "Scenarios/Sky/Milky Way over Earth.scn", None, {}, None),
	("03_sun30",            "out/zodiacal/zsky.scn", "aim_sun", {"EXP_SUN_DEG": "30"}, "GL-01"),
	("04_galactic_centre",  "Scenarios/Sky/Toward the galactic centre.scn", None, {}, None),
	("05_lunar_day",        VK + "/base_Brighton_pad3_day.scn", None, {}, None),
	("06_lunar_night",      "Scenarios/Sky/Lunar night.scn", None, {}, None),
	("07_ksc_night",        VK + "/base_Canaveral_night.scn", None, {}, None),
	("08_night_launch",     VK + "/fx_pad_night.scn", "launch", {}, None),
	("09_reentry",          VK + "/fx_reentry_dg.scn", "fx_dg", {"FX_ALT": "70000", "FX_SPD": "7200", "FX_PITCH": "40"}, None),
	("10_saturn_shadow",    "Scenarios/Sky/In Saturn's shadow.scn", None, {}, None),
	("11_jupiter_deck",     VK + "/jupiter_deep.scn", "KEEP", {}, None),
	("12_blackhole_disc",   VK + "/nyx_view.scn", "bhview", {"BH_HOLE": "Nyx", "BH_R": "30"}, None),
	("13_star_disc",        "Scenarios/Exoplanets/TRAPPIST-1 e - On the shore.scn", None, {}, None),
	("14_earth_day",        VK + "/base_Canaveral_39apad_day.scn", None, {}, None),
	# (08's launch from before ignition to T+60; a glider's take-off: both lit by their own flames)
	("15_night_launch_all", "Tests/Exposure/scenes/08_night_launch.scn", "KEEP", {"ORBITER_VK_SCREENSHOT_FRAME": "3150"}, None),
	("16_night_takeoff",    "Tests/Exposure/scenes/16_night_takeoff.scn", "KEEP", {"ORBITER_VK_SCREENSHOT_FRAME": "900"}, None),
]

EXPECTED = os.path.join(ROOT, "Tests/Exposure/expected.csv")
EV_TOL, STILL_TOL, STILL_FRAMES, MOMENT_TOL = 0.5, 0.05, 60, 0.3

def check(run):
	"""The metered EV100 of each scene against expected.csv (the camera as
	approved at gates G2 and G3, 2026-12-17/18; from 2026-12-31 worked out from
	the light at the place, Exposure.h). Prints 'ExposureCheck: passed' or
	'ExposureCheck: failed'."""
	render(run, {"ORBITER_VK_UPSCALER": "taa"}, None)
	fails = 0
	for row in csv.DictReader(open(EXPECTED)):
		want, still = float(row["ev100"]), row["still"] == "1"
		name, _, at = row["scene"].partition("@") # (@<s>: at that simulation time)
		f = os.path.join(OUT, run, name + ".csv")
		rows = list(csv.DictReader(open(f))) if os.path.exists(f) else []
		if len(rows) < STILL_FRAMES:
			print("%-22s FAILED: no exposure log (%d frames)" % (name, len(rows))); fails += 1; continue
		if at:
			r = min((r for r in rows if r["simt"]), key=lambda r: abs(float(r["simt"]) - float(at)))
			ev = float(r["ev100"])
			ok = abs(ev - want) <= MOMENT_TOL and abs(float(r["simt"]) - float(at)) < 0.1
			print("%-22s EV100 %6.2f (expected %6.2f)%s" % (row["scene"], ev, want, "  ok" if ok else "  FAILED: at %s s, +- %.1f" % (r["simt"], MOMENT_TOL)))
			fails += not ok
			continue
		ev = [float(r["ev100"]) for r in rows[-STILL_FRAMES:]]
		bad = []
		if abs(ev[-1] - want) > EV_TOL: bad.append("EV100 %.2f, expected %.2f +- %.1f" % (ev[-1], want, EV_TOL))
		if still and max(ev) - min(ev) > STILL_TOL: bad.append("not steady: %.3f EV over %d frames" % (max(ev) - min(ev), STILL_FRAMES))
		print("%-22s EV100 %6.2f (expected %6.2f)%s" % (name, ev[-1], want, "  FAILED: " + "; ".join(bad) if bad else "  ok"))
		fails += bool(bad)
	print("ExposureCheck: %s" % ("passed" if not fails else "failed (%d scenes)" % fails))
	return fails == 0

# name, scene, frames, env of Script/Tests/Exposure/turn.lua (None: the scene's own script), limits:
# range: the exposure's range from 2 s on [stops]; step: its largest change in a frame; back: how far it goes
# back on its way; closed: from the first flame, so many seconds until it is within 1.5 stops of its last value
TURN = {"TURN_DEG": "360", "TURN_DUR": "14", "TURN_THT": "8", "TURN_R": "3"}
MOTION = [
	("turn_orbit",   "01_leo_sunlit",    1200, dict(TURN, TURN_THT="5", TURN_R="400"), {"range": 1.0, "step": 0.05}),
	("turn_moon",    "05_lunar_day",     1200, TURN, {"range": 1.0, "step": 0.05}),
	("turn_night",   "07_ksc_night",     1200, TURN, {"range": 1.0, "step": 0.05}),
	("zoom",         "01_leo_sunlit",    900,  {"TURN_DEG": "0", "TURN_DUR": "8", "TURN_ZOOM": "100"}, {"range": 0.1, "step": 0.05}),
	("dusk",         "17_sunset",        1300, {"TURN_DEG": "0"}, {"step": 0.5, "back": 0.3}),
	("takeoff",      "16_night_takeoff", 500,  None, {"closed": 0.2}),
]

def motion():
	import concurrent.futures as cf
	os.makedirs(OUT, exist_ok=True)
	dst = os.path.join(BUILD, "Script/Tests/Exposure"); os.makedirs(dst, exist_ok=True)
	for f in glob.glob(os.path.join(ROOT, "Script/Tests/Exposure/*.lua")): shutil.copy(f, dst)
	def run(m):
		name, scene, frames, env, lim = m
		time.sleep(2 * (MOTION.index(m) % 3)) # (not all loading at once)
		while memfree() < 6: time.sleep(5)
		s = open(os.path.join(SCN, scene + ".scn")).read()
		if env is not None:
			s = re.sub(r"^\s*Script .*\n", "", s, flags=re.M).replace("BEGIN_ENVIRONMENT\n", "BEGIN_ENVIRONMENT\n  Script Tests/Exposure/turn\n", 1)
		scn, log = os.path.join(OUT, name + ".scn"), os.path.join(OUT, name + ".csv")
		open(scn, "w").write(s)
		if os.path.exists(log): os.remove(log)
		e = dict(os.environ, ORBITER_VK_OFFSCREEN="1", ORBITER_VK_HIDE_UI="1", ORBITER_VK_FRAMETIME="0.016666667", ORBITER_VK_UPSCALER="taa",
			ORBITER_LOG=os.path.join(OUT, name + ".log"), ORBITER_VK_SCREENSHOT=os.path.join(OUT, name + ".png"), ORBITER_VK_SCREENSHOT_FRAME=str(frames),
			ORBITER_VK_SCREENSHOT_EXIT="1", ORBITER_VK_EXPOSURE_LOG=log, **(env or {}))
		subprocess.run(["./Orbiter", "-p", "VulkanClient", "--scenariox=" + scn, "--fixedstep=0.016666666666666666"],
			cwd=BUILD, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
		rows = list(csv.DictReader(open(log))) if os.path.exists(log) else []
		if len(rows) < frames - 5: return name, "", ["%d of %d frames" % (len(rows), frames)]
		ev = [-float(r["log2_exposure"]) for r in rows]
		bad, said, late = [], [], ev[120:]
		def limit(what, v, most):
			said.append("%s %.2f" % (what, v))
			if v > most: bad.append("%s %.2f, at most %.2f" % (what, v, most))
		if "range" in lim: limit("range", max(late) - min(late), lim["range"])
		if "step" in lim: limit("step", max(abs(b - a) for a, b in zip(late, late[1:])), lim["step"])
		if "back" in lim:
			sign, top, back = (1 if late[-1] > late[0] else -1), -1e9, 0.0
			for v in late: top = max(top, v * sign); back = max(back, top - v * sign)
			limit("back", back, lim["back"])
		if "closed" in lim:
			i = next((i for i, r in enumerate(rows) if float(r["flames_seen"]) > 1e-4), None)
			if i is None: bad.append("no flame")
			else:
				j = next(j for j in range(i, len(ev)) if ev[j] > ev[-1] - 1.5)
				limit("closed after", (j - i) / 60.0, lim["closed"])
		return name, ", ".join(said), bad
	with cf.ThreadPoolExecutor(3) as ex: res = list(ex.map(run, MOTION))
	for name, said, bad in res: print("%-12s %s%s" % (name, said, "  FAILED: " + "; ".join(bad) if bad else "  ok"))
	fails = sum(bool(b) for _, _, b in res)
	print("ExposureMotion: %s" % ("passed" if not fails else "failed (%d shots)" % fails))
	return fails == 0

# changes to a source scenario: 01's DG moved along its orbit from the
# terminator (the Earth under it in night: no earthshine to see) to a Sun 47
# degrees up (G3)
EDITS = {"01_leo_sunlit": [(r"(ELEMENTS 6771000\.0 0\.00000 51\.6 30\.0 0\.0) 100\.0", r"\1 40.0")]}

def make():
	os.makedirs(SCN, exist_ok=True)
	for name, src, script, env, cockpit in SCENES:
		s = open(os.path.join(ROOT, src)).read()
		if script != "KEEP":
			s = re.sub(r"^\s*Script .*\n", "", s, flags=re.M)
			if script:
				s = s.replace("BEGIN_ENVIRONMENT\n", "BEGIN_ENVIRONMENT\n  Script Tests/Exposure/%s\n" % script, 1)
		if cockpit:
			s = re.sub(r"BEGIN_CAMERA.*?END_CAMERA", COCKPIT.format(t=cockpit), s, flags=re.S)
		head = "BEGIN_DESC\nCamera exposure reference scene %s (Tests/Exposure/run.py; from %s)\nEND_DESC\n" % (name, os.path.relpath(os.path.join(ROOT, src), ROOT) if not src.startswith(VK) else "build tree Scenarios/VkTest/" + os.path.basename(src))
		s = re.sub(r"BEGIN_(HYPER)?DESC.*?END_(HYPER)?DESC\n", "", s, flags=re.S)
		for a, b in EDITS.get(name, []): s = re.sub(a, b, s)
		open(os.path.join(SCN, name + ".scn"), "w").write(head + s)
	print("wrote", len(SCENES), "scenes to", SCN)

def memfree():
	for l in open("/proc/meminfo"):
		if l.startswith("MemAvailable"): return int(l.split()[1]) / 1e6
	return 99

def render(run, extra, only):
	d = os.path.join(OUT, run); os.makedirs(d, exist_ok=True)
	dst = os.path.join(BUILD, "Script/Tests/Exposure"); os.makedirs(dst, exist_ok=True)
	for f in glob.glob(os.path.join(ROOT, "Script/Tests/Exposure/*.lua")): shutil.copy(f, dst)
	import concurrent.futures as cf
	def one(sc):
		name, src, script, env, cockpit = sc
		while memfree() < 6: time.sleep(5)
		e = dict(os.environ, ORBITER_VK_OFFSCREEN="1", ORBITER_VK_HIDE_UI="1", ORBITER_VK_FRAMETIME="0.016", ORBITER_LOG=os.path.join(d, name + ".log"),
			ORBITER_VK_SCREENSHOT=os.path.join(d, name + ".png"), ORBITER_VK_SCREENSHOT_FRAME="900", ORBITER_VK_SCREENSHOT_EXIT="1",
			ORBITER_VK_EXPOSURE_LOG=os.path.join(d, name + ".csv"))
		e.update(env); e.update(extra)
		if os.path.exists(e["ORBITER_VK_EXPOSURE_LOG"]): os.remove(e["ORBITER_VK_EXPOSURE_LOG"])
		t0 = time.time()
		r = subprocess.run(["./Orbiter", "-p", "VulkanClient", "--scenariox=" + os.path.join(SCN, name + ".scn"), "--fixedstep=0.02"],
			cwd=BUILD, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)
		print("%-22s exit %d  %.0f s" % (name, r.returncode, time.time() - t0), flush=True)
	# (the long one first)
	todo = sorted((s for s in SCENES if not only or s[0][:2] in only), key=lambda s: s[0][:2] != "15")
	with cf.ThreadPoolExecutor(3) as ex:
		fs = []
		for s in todo: fs.append(ex.submit(one, s)); time.sleep(1.5 if len(fs) < 3 else 0)
		for f in fs: f.result()

def last(run, name):
	f = os.path.join(OUT, run, name + ".csv")
	if not os.path.exists(f): return None
	rows = list(csv.DictReader(open(f)))
	return rows[-1] if rows else None

def table(run):
	print("| Scene | Metered [cd/m²] | Exposure (log2) | Display white [cd/m²] | EV100 | The place alone (log2) | Day | Asked by the meter (log2) |")
	print("|---|---|---|---|---|---|---|---|")
	for name, *_ in SCENES:
		r = last(run, name)
		if not r: print("| %s | (no log) |" % name); continue
		print("| %s | %.3g | %s | %.3g | %s | %s | %s | %s |" % (name, float(r["metered_cdm2"]), r["log2_exposure"], float(r["white_cdm2"]), r["ev100"],
			r["place_log2"], r["day"], r["asked_log2"]))

def sheet(runs):
	from PIL import Image, ImageDraw
	W, H = 640, 360
	cols = len(runs)
	img = Image.new("RGB", (W * cols, H * len(SCENES)), (0, 0, 0))
	dr = ImageDraw.Draw(img)
	for i, (name, *_) in enumerate(SCENES):
		for j, run in enumerate(runs):
			f = os.path.join(OUT, run, name + ".png")
			if os.path.exists(f):
				im = Image.open(f).convert("RGB"); im.thumbnail((W, H)); img.paste(im, (W * j, H * i))
			r = last(run, name)
			label = "%s  %s" % (run, name) + ("  EV100 %s" % r["ev100"] if r else "")
			dr.rectangle((W * j, H * i, W * j + 8 * len(label) + 8, H * i + 18), fill=(0, 0, 0)); dr.text((W * j + 4, H * i + 3), label, fill=(255, 255, 0))
	out = os.path.join(OUT, "sheet_" + "_vs_".join(runs) + ".jpg")
	img.save(out, quality=85); print(out)

if __name__ == "__main__":
	a = sys.argv[1:]
	if not a: print(__doc__); sys.exit(1)
	if a[0] == "make": make()
	elif a[0] == "render":
		only = None
		if "--only" in a: i = a.index("--only"); only = a[i + 1].split(","); a = a[:i] + a[i + 2:]
		render(a[1], dict(x.split("=", 1) for x in a[2:]), only)
	elif a[0] == "table": table(a[1])
	elif a[0] == "sheet": sheet(a[1:])
	elif a[0] in ("check", "motion"):
		if "--build" in a: BUILD = os.path.abspath(a[a.index("--build") + 1])
		if "--out" in a: OUT = os.path.abspath(a[a.index("--out") + 1])
		sys.exit(0 if (motion() if a[0] == "motion" else check("check")) else 1)
