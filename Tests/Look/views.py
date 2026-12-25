# Copyright (c) Martin Schweiger
# Licensed under the MIT License

"""The views of the look survey (look.py): name, function, note [, options].
The function gets the game and shoot (suffix); it leaves the game fit for the
next view. Angles in degrees, lengths in metres; headings from north to east."""

import math, os

BASE = 'Tests/Look/base.scn'


# ---- views of the ground ----------------------------------------------------

def ground (body, lng, lat, alt, az, pitch, fov=60, sun=35, side='pm', settle=7, msl=False):
	def f (g, shoot):
		g.sun (body, lng, lat, sun, side)
		g.lua ('LOOK.ground ("%s", %.6f, %.6f, %.2f, %g, %g, %g, %s)' % (body, lng, lat, alt, az, pitch, fov, 'true' if msl else 'false'))
		g.settle (settle); shoot ()
	return f


RADIUS = {'Earth': 6.37101e6, 'Moon': 1.738e6, 'Mars': 3.39e6, 'Venus': 6.0518e6, 'Titan': 2.575e6, 'Europa': 1.5608e6, 'Callisto': 2.41e6, 'Mercury': 2.44e6}
BASES = {  # (as Utils/BaseKit/shots.py)
	'Canaveral': ('Earth', -80.65165, 28.58438), 'Habana': ('Earth', -82.40, 23.00), 'Edwards': ('Earth', -117.889999, 34.919998),
	'Baikonur': ('Earth', 63.330002, 45.919998), 'Jiuquan': ('Earth', 100.2915, 40.9581), 'Kourou': ('Earth', -52.73, 5.2),
	'Vandenberg': ('Earth', -120.6106, 34.6321), 'Brighton': ('Moon', -33.4375, 41.125), 'Shackleton': ('Moon', -137.31, -89.45),
	'Olympus': ('Mars', -135.43, 12.74), 'Jezero': ('Mars', 77.4393, 18.4392), 'Aphrodite': ('Venus', 105.0, -5.0),
	'Selk': ('Titan', 161.0, 6.5), 'Conamara': ('Europa', 86.7, 9.7),
}


def base (name, cam, look, fov=60, sun=35, side='pm', settle=7):
	"""cam, look: east, north, up from the base's origin"""
	body, lng, lat = BASES[name]
	R = RADIUS[body]
	e, n, u = (look[i] - cam[i] for i in range (3))
	return ground (body, lng + math.degrees (cam[0] / (R * math.cos (math.radians (lat)))), lat + math.degrees (cam[1] / R), cam[2],
		math.degrees (math.atan2 (e, n)), math.degrees (math.atan2 (u, math.hypot (e, n))), fov, sun, side, settle)


# ---- ships --------------------------------------------------------------------

def orbit (cls, d=(0.8, 0.35, 0.75), dist=2.0, fov=40, body='Earth', alt=400e3, sun=50, light=(0.6, 0.45, 0.65), pre='', settle=4):
	"""a ship in orbit, the camera at d (in its frame) dist sizes off, the Sun in the direction light"""
	def f (g, shoot):
		g.lua ('LOOK.orbit ("S", "%s", "%s", %g, %g)' % (cls, body, alt, sun)); g.wait (3)
		g.lua ('LOOK.turn ("S", "%s", %g, %g, %g)' % ((body,) + light))
		if pre: g.lua (pre)
		if cls == 'DeltaGliderV': g.lua ('LOOK.focus ("S")'); g.wait (2); g.cmd ('key G'); g.wait (240); g.lua ('LOOK.focus ("OBS")'); g.wait (2); g.lua ('LOOK.turn ("S", "%s", %g, %g, %g)' % ((body,) + light))  # (gear up)
		g.lua ('LOOK.about ("S", %g, %g, %g, %g, %g)' % (d + (dist, fov)))
		g.settle (settle, 90); shoot (); g.lua ('LOOK.away ()'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


SLF = (-80.6829961, 28.5974944)  # the Shuttle Landing Facility, on the runway

def landed (cls, d=(0.8, 0.25, 0.75), dist=1.6, fov=45, at=('Earth',) + SLF, hdg=150, sun=35, side='pm', pre='', settle=6, up=0):
	def f (g, shoot):
		g.sun (at[0], at[1], at[2], sun, side)
		g.lua ('LOOK.land ("S", "%s", "%s", %.6f, %.6f, %g)' % (cls, at[0], at[1], at[2], hdg)); g.wait (10)
		if pre: g.lua (pre)
		if up:  # (standing on its tail: a ground camera, dist metres off to the south-east)
			k = 1 / (RADIUS[at[0]] * math.cos (math.radians (at[2])))
			g.lua ('LOOK.ground ("%s", %.7f, %.7f, 2, 315, %g, %g)' % (at[0], at[1] + math.degrees (0.707 * dist * k), at[2] - math.degrees (0.707 * dist / RADIUS[at[0]]), math.degrees (math.atan2 (up, dist)), fov))
		else: g.lua ('LOOK.about ("S", %g, %g, %g, %g, %g)' % (d + (dist, fov)))
		g.settle (settle); shoot (); g.lua ('LOOK.away ()'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


def cockpit (cls, mode='vc', dirs=((0, 0),), fov=70, sun=35, pos=0, at=('Earth',) + SLF, orbit=None):
	"""the view from its seat: mode vc, generic (glass) or panel2d; dirs: (yaw to the right, pitch up)"""
	def f (g, shoot):
		g.sun (at[0], at[1], at[2], sun)
		if orbit:
			g.lua ('LOOK.orbit ("S", "%s", "%s", 400e3, %g)' % (cls, orbit, sun)); g.wait (3)
			g.lua ('LOOK.turn ("S", "%s", 0.6, 0.45, 0.65)' % orbit)
		else: g.lua ('LOOK.land ("S", "%s", "%s", %.6f, %.6f, 150)' % (cls, at[0], at[1], at[2]))
		g.wait (5); g.lua ('LOOK.focus ("S")'); g.wait (3)
		g.lua ('LOOK.seat ("%s", %d, %g)' % (mode, pos, fov)); g.settle (4, 90)
		for i, (y, p) in enumerate (dirs):
			g.lua ('oapi.set_cameracockpitdir (%g, %g)' % (math.radians (-y), math.radians (p))); g.wait (45)
			shoot ('@%d' % i if len (dirs) > 1 else '')
		g.lua ('LOOK.focus ("OBS")'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


# ---- effects ------------------------------------------------------------------

def plume (cls, group, d, dist, at=None, sun=40, fov=45, frames=45, level=1.0, night=False):
	"""engines at full thrust: in orbit (at None), else flying at: (lng, lat, alt, heading, climb, aoa, speed)"""
	def f (g, shoot):
		if at:
			g.sun ('Earth', at[0], at[1], sun)
			g.lua ('LOOK.fly ("S", "%s", "Earth", %g, %g, %g, %g, %g, %g, 0, %g)' % ((cls,) + at)); g.wait (1); g.lua ('LOOK.setatt ()')
		else:
			g.lua ('LOOK.orbit ("S", "%s", "Earth", 400e3, %g)' % (cls, sun)); g.wait (3); g.lua ('LOOK.turn ("S", "Earth", 0.6, 0.45, 0.65)')
		g.lua ('LOOK.fuel ("S", 0.5)')
		if cls == 'DeltaGliderV': g.lua ('vessel.get_interface ("S"):do_action ("quickstart")')
		g.lua ('LOOK.about ("S", %g, %g, %g, %g, %g)' % (d + (dist, fov))); g.settle (4, 60) if not at else g.wait (2)
		for gr in group.split (','): g.lua ('LOOK.hold ("S", "%s", %g)' % (gr, level))
		if at: g.lua ('LOOK.keep ()')
		g.fly (frames); shoot (); g.lua ('LOOK.free ()'); g.lua ('LOOK.away ()'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


def reentry (cls, d, dist, sun=30, fov=45):
	def f (g, shoot):
		g.sun ('Earth', -100, 30, sun)
		g.lua ('LOOK.fly ("S", "%s", "Earth", -100, 30, 70000, 90, -2, 40, 0, 6800)' % cls); g.wait (1); g.lua ('LOOK.setatt ()'); g.lua ('LOOK.keep ()')
		if cls == 'DeltaGliderV': g.lua ('LOOK.focus ("S")'); g.fly (2); g.cmd ('key G'); g.fly (240); g.lua ('LOOK.focus ("OBS")'); g.fly (2)  # (gear up)
		g.lua ('LOOK.about ("S", %g, %g, %g, %g, %g)' % (d + (dist, fov)))
		g.fly (150); shoot (); g.lua ('LOOK.free ()'); g.lua ('LOOK.away ()'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


def hover (cls, body, lng, lat, h, d, dist, sun=30, fov=50, frames=150):
	"""hovering h metres up: dust, splash"""
	def f (g, shoot):
		g.sun (body, lng, lat, sun)
		g.lua ('LOOK.fly ("S", "%s", "%s", %g, %g, 0, 90, 0, 0, 0, 0)' % (cls, body, lng, lat)); g.wait (1)
		g.lua ('LOOK.hover ("S", "%s", %g, %g, %g)' % (body, lng, lat, h)); g.lua ('LOOK.about ("S", %g, %g, %g, %g, %g)' % (d + (dist, fov)))
		g.fly (frames); shoot (); g.lua ('LOOK.free ()'); g.lua ('LOOK.away ()'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


def crash (body, lng, lat, times, sun=35, dive=20, speed=90, alt=30, cam=(150, 60, 6), fov=50, cls='DeltaGlider'):
	"""a ship flown into the ground; pictures times [s] after it breaks up"""
	def f (g, shoot):
		g.sun (body, lng, lat, sun)
		R = RADIUS[body]
		k = 1 / (R * math.cos (math.radians (lat)))
		g.lua ('LOOK.ground ("%s", %.7f, %.7f, %g, %g, 3, %g)' % (body, lng + math.degrees (cam[0] * k), lat - math.degrees (cam[1] / R), cam[2], math.degrees (math.atan2 (-cam[0], cam[1])), fov))
		g.settle (6)
		g.lua ('LOOK.crash ("S", "%s", "%s", %.7f, %.7f, %g, %g, %g)' % (cls, body, lng, lat, alt, dive, speed))
		for k in range (400):
			g.fly (1)
			if g.ev ('LOOK.broken ()'): break
		done = 0
		for t in times:
			n = max (1, round (t * 30)); g.wait (n - done); done = n; shoot ('@%gs' % t)
		g.lua ('LOOK.free ()'); g.lua ('LOOK.away ()'); g.lua ('LOOK.del ("S")'); g.wait (3)
	return f


BOOM = (0.05, 0.15, 0.4, 0.8, 1.5, 3, 6, 12)


def boom (body, lng, lat, sun=35, dive=30, speed=100, alt=40, cam=(125, -25, 4), pitch=9, fov=58, cls='DeltaGliderV', how='crash', times=BOOM, follow=0, hold=False, aoa=4):
	"""a crash for its explosion (the DG-V first): seen from cam (east, north, up [m] of where it strikes), looking at it"""
	def f (g, shoot):
		g.sun (body, lng, lat, sun)
		if how == 'collide':
			for n in ('S', 'SB'): g.lua ('LOOK.orbit ("%s", "%s", "%s", %g, %g, 0.3, 0.8, 0.4)' % (n, cls, body, alt, sun)); g.wait (3)
			# (the focus on it: the camera stays with its wreck)
			g.lua ('LOOK.focus ("S")'); g.lua ('LOOK.about ("S", 0.8, 0.3, -0.7, %g, %g)' % (cam[0], fov)); g.settle (6)
			g.lua ('LOOK.collide ("%s", "%s", %g, %g, %g, 1.5)' % (cls, body, alt, sun, speed))
		else:
			R = RADIUS[body]; k = 1 / (R * math.cos (math.radians (lat)))
			g.lua ('LOOK.ground ("%s", %.7f, %.7f, %g, %g, %g, %g%s)' % (body, lng + math.degrees (cam[0] * k), lat + math.degrees (cam[1] / R), cam[2], math.degrees (math.atan2 (-cam[0], -cam[1])), pitch, fov, ', true' if how == 'tear' else ''))
			g.settle (6)
			if how == 'tear': g.lua ('LOOK.tear ("S", "%s", "%s", %.7f, %.7f, %g, %g)' % (cls, body, lng, lat - math.degrees (speed * 0.6 / R), alt, speed))
			else: g.lua ('LOOK.crash ("S", "%s", "%s", %.7f, %.7f, %g, %g, %g, %s, %g)' % (cls, body, lng, lat, alt, dive, speed, 'true' if hold else 'false', aoa))
			if follow: g.wait (1); g.lua ('LOOK.focus ("S")'); g.lua ('LOOK.about ("S", 0.75, -0.1, -0.65, %g, %g)' % (follow, fov))
		for k in range (400):
			g.fly (1)
			if g.ev ('LOOK.broken ()'): break
		done = 0
		for t in times:
			n = max (1, round (t * 30)); g.wait (n - done); done = n; shoot ('@%gs' % t)
	return f


HIT = (0.1, 0.3, 0.7, 1.5, 3, 6)


def hit (at, hdg, sink, speed, cam, look=(0, 30, 1), h=4.5, pitch=4, bank=0, gear=False, sun=35, fov=55, cls='DeltaGliderV', times=HIT):
	"""a ship touching the ground at a place: cam, look: metres to the right of its path, ahead of the place, up"""
	body, lng, lat = at
	def f (g, shoot):
		g.sun (body, lng, lat, sun)
		R = RADIUS[body]; k = 1 / (R * math.cos (math.radians (lat))); s, c = math.sin (math.radians (hdg)), math.cos (math.radians (hdg))
		en = lambda p: (p[0] * c + p[1] * s, p[1] * c - p[0] * s)
		(ce, cn), (le, ln) = en (cam), en (look)
		g.lua ('LOOK.fly ("S", "%s", "%s", %.7f, %.7f, 6000, %g, 0, 0, 0, 200)' % (cls, body, lng, lat, hdg)); g.wait (2)
		if not gear and cls == 'DeltaGliderV': g.lua ('LOOK.focus ("S")'); g.wait (2); g.cmd ('key G'); g.wait (240); g.lua ('LOOK.focus ("OBS")'); g.wait (2)
		g.lua ('LOOK.ground ("%s", %.7f, %.7f, %g, %g, %g, %g)' % (body, lng + math.degrees (ce * k), lat + math.degrees (cn / R), cam[2],
			math.degrees (math.atan2 (le - ce, ln - cn)), math.degrees (math.atan2 (look[2] - cam[2], math.hypot (le - ce, ln - cn))), fov))
		g.settle (6)
		g.lua ('LOOK.touch ("S", "%s", %.7f, %.7f, %g, %g, %g, %g, %g, %g)' % (body, lng, lat, hdg, h, sink, speed, pitch, bank))
		for k in range (400):
			g.fly (1)
			t = g.ev ('LOOK.touched () or ""')
			if t: print ('   touched', t); break
		done = 0
		for t in times:
			n = max (1, round (t * 30)); g.wait (n - done); done = n; shoot ('@%gs' % t)
		print ('   pieces', g.ev ('oapi.get_debriscount ()'))
	return f


def scene (settle=8, shots=None):
	"""a scenario as it is; shots: (simulation time [s], suffix)"""
	def f (g, shoot):
		g.lua ('oapi.set_pause (true)'); g.settle (settle, 200); g.lua ('oapi.set_pause (false)')
		if not shots: g.wait (90); return shoot ()
		for t, s in shots: g.wait (max (1, int ((t - g.ev ('oapi.get_simtime ()')) * 30))); shoot (s)
	return f


def body (name, r, phase, fov=40, settle=8):
	"""a planet or moon from r radii, phase degrees from its day side, always at the same date (which side of it is lit)"""
	def f (g, shoot):
		g.lua ('oapi.set_simmjd (51985.85, 1)'); g.wait (3)
		g.lua ('LOOK.space ("%s", %g, %g, %g)' % (name, r, phase, fov)); g.settle (settle, 150); shoot ()
		print ('   phase', g.ev ('LOOK.phase ("%s")' % name))
	return f


S = 'Scenarios/'
ALPS, GC, BSUR = (7.75, 46.02), (-112.11, 36.06), (-121.90, 36.37)
IOWA, BLACKF, ERG = (-93.60, 42.05), (8.22, 48.60), (7.20, 30.60)
DESERT = (-110.11, 36.96)
PARIS, NYC, HOU, TOK = (2.335, 48.862), (-73.984, 40.752), (-95.366, 29.750), (139.70, 35.69)

GROUPS = {
	'earth': {'about': "Earth's terrain", 'scn': BASE, 'views': [
		('earth_alps_ground', ground ('Earth', *ALPS, 2, 245, 6), 'Zermatt valley, eye height'),
		('earth_alps_low', ground ('Earth', *ALPS, 300, 235, -3), 'the Alps, 300 m up'),
		('earth_alps_3km', ground ('Earth', *ALPS, 3000, 235, -12), 'the Alps, 3 km up'),
		('earth_alps_10km', ground ('Earth', *ALPS, 10000, 235, -18), 'the Alps, 10 km up'),
		('earth_alps_50km', ground ('Earth', *ALPS, 50000, 235, -30), 'the Alps, 50 km up'),
		('earth_coast_ground', ground ('Earth', *BSUR, 2, 200, 0), 'Big Sur, eye height'),
		('earth_coast_low', ground ('Earth', -121.915, 36.38, 250, 150, -8), 'Big Sur, 250 m up'),
		('earth_erg_ground', ground ('Earth', *ERG, 2, 60, 0, sun=25), 'Sahara sand sea, eye height'),
		('earth_erg_10km', ground ('Earth', *ERG, 10000, 60, -20, sun=25), 'Sahara sand sea, 10 km up'),
		('earth_canyon_rim', ground ('Earth', *GC, 3, 10, -10), 'Grand Canyon from the rim'),
		('earth_canyon_3km', ground ('Earth', *GC, 3000, 20, -20), 'Grand Canyon, 3 km up'),
		('earth_forest_ground', ground ('Earth', *BLACKF, 2, 180, 2), 'Black Forest, eye height'),
		('earth_forest_low', ground ('Earth', *BLACKF, 150, 180, -8), 'Black Forest, 150 m up'),
		('earth_forest_3km', ground ('Earth', *BLACKF, 3000, 180, -20), 'Black Forest, 3 km up'),
		('earth_farm_ground', ground ('Earth', *IOWA, 2, 90, 0), 'Iowa fields, eye height'),
		('earth_farm_low', ground ('Earth', *IOWA, 200, 90, -10), 'Iowa fields, 200 m up'),
		('earth_farm_3km', ground ('Earth', *IOWA, 3000, 90, -20), 'Iowa fields, 3 km up'),
		('earth_amazon_low', ground ('Earth', -63.0, -4.0, 200, 45, -10), 'Amazon, 200 m up'),
		('earth_ice_ground', ground ('Earth', 0.0, -72.0, 2, 180, 1, sun=20), 'Antarctica, eye height'),
		('earth_ice_low', ground ('Earth', 16.0, 78.2, 1500, 60, -10, sun=8), 'Svalbard, 1.5 km up'),
		('earth_himalaya', ground ('Earth', 86.85, 27.80, 2500, 20, -5), 'the Himalaya, 2.5 km up'),
		('earth_lowsun', ground ('Earth', *ALPS, 1200, 250, -3, sun=4), 'the Alps, low sun'),
		('earth_lod_4km', ground ('Earth', 7.9, 47.3, 4000, 0, -90), 'straight down from 4 km'),
		('earth_lod_16km', ground ('Earth', 7.9, 47.3, 16000, 0, -90), 'straight down from 16 km'),
	]},
	'orbit': {'about': 'Earth from high up, sky and light', 'scn': BASE, 'views': [
		('orbit_day', ground ('Earth', -5, 36, 400e3, 60, -35, sun=50), 'Earth by day from 400 km'),
		('orbit_limb', ground ('Earth', -60, 15, 400e3, 90, -18, sun=40), 'the limb from 400 km'),
		('orbit_sunset', ground ('Earth', 30, 5, 400e3, 270, -17, sun=-12), 'sunset from 400 km'),
		('orbit_night', ground ('Earth', 8, 42, 400e3, 0, -35, sun=-45), 'Europe at night from 400 km'),
		('orbit_glint', ground ('Earth', -150, 5, 400e3, 265, -40, sun=40), 'sun glint on the Pacific'),
		('orbit_full', body ('Earth', 4.0, 40), 'Earth from 4 radii'),
	]},
	'water': {'about': 'the sea near and far', 'scn': BASE, 'views': [
		('water_near', ground ('Earth', -79.9, 28.3, 2, 250, -4, sun=30), 'open sea, eye height, toward the Sun'),
		('water_down', ground ('Earth', -79.9, 28.3, 15, 60, -25, sun=50), 'open sea from 15 m'),
		('water_10km', ground ('Earth', -79.9, 28.3, 10000, 250, -20, sun=35), 'open sea from 10 km'),
		('water_beach', ground ('Earth', -80.5615, 28.4500, 3, 20, -3, sun=35), 'the beach at the Cape'),
		('water_shallows', ground ('Earth', -76.6, 24.2, 3000, 40, -25, sun=55), 'Bahama banks, 3 km up'),
		('water_sunset', ground ('Earth', -79.9, 28.3, 5, 268, 0, sun=2), 'the sea at sunset'),
	]},
	'clouds': {'about': 'clouds and weather', 'scn': BASE, 'views': [
		('clouds_below', ground ('Earth', 10.0, 0.0, 2, 90, 25, sun=45), 'the sky from the ground, equatorial Africa'),
		('clouds_level', ground ('Earth', 28.0, -2.0, 2500, 90, 0, sun=35), 'level with the clouds'),
		('clouds_above', ground ('Earth', 28.0, -2.0, 9000, 90, -12, sun=35), 'above the clouds, 9 km'),
		('clouds_100km', ground ('Earth', 28.0, -2.0, 100000, 90, -35, sun=35), 'the clouds from 100 km'),
		('clouds_lowsun', ground ('Earth', 28.0, -2.0, 6000, 270, -4, sun=4), 'clouds at sunset'),
		('clouds_aurora', ground ('Earth', -100.0, 62.0, 2, 0, 25, 75, sun=-35), 'aurora from the ground'),
		('clouds_aurora_s', ground ('Earth', -100.0, 62.0, 2, 200, 25, 75, sun=-35), 'the same to the south'),
		('clouds_aurora_w', ground ('Earth', -100.0, 62.0, 2, 290, 25, 75, sun=-35), 'the same to the west'),
		('clouds_nightsky', ground ('Earth', -115.0, 37.5, 2, 180, 30, 75, sun=-40), 'the night sky from Nevada'),
	]},
	'sky': {'about': 'the clouds on the way up, sheltered water', 'scn': BASE, 'views': [
		('sky_sea_300m', ground ('Earth', -79.9, 28.3, 300, 60, 12, sun=40), 'broken clouds over the sea, from 300 m'),
		('sky_sea_2km', ground ('Earth', -79.9, 28.3, 2000, 60, 4, sun=40), 'the same from 2 km'),
		('sky_sea_5km', ground ('Earth', -79.9, 28.3, 5000, 60, 0, sun=40), 'the same from 5 km'),
		('sky_sea_7km', ground ('Earth', -79.9, 28.3, 7000, 150, -3, sun=40), 'the same from 7 km'),
		('sky_sea_12km', ground ('Earth', -79.9, 28.3, 12000, 60, -15, sun=40), 'the same from 12 km'),
		('sky_sea_30km', ground ('Earth', -79.9, 28.3, 30000, 60, -25, sun=40), 'the same from 30 km'),
		('sky_overcast_1km', ground ('Earth', 10.0, 0.0, 1000, 90, 8, sun=45), 'under an overcast, from 1 km'),
		('sky_overcast_10km', ground ('Earth', 10.0, 0.0, 10000, 90, -10, sun=45), 'over an overcast, from 10 km'),
		('sky_lagoon', ground ('Earth', -80.606, 28.498, 40, 330, -8, sun=40), 'the Banana River at the Cape, from 40 m'),
		('sky_pond', ground ('Earth', -80.6286, 28.6045, 3, 80, -2, sun=40), 'the pond at pad 39A, from 3 m'),
		('sky_surf', ground ('Earth', -80.600, 28.330, 60, 350, -10, sun=40), 'the ocean beach at the Cape, from 120 m'),
		('sky_shore_air', ground ('Earth', -80.60, 28.38, 2500, 0, -20, sun=40), 'lagoons and ocean at the Cape, from 2.5 km'),
	]},
	'moon': {'about': 'the Moon', 'scn': BASE, 'views': [
		('moon_ground', ground ('Moon', -33.30, 41.20, 1.8, 60, -3, sun=25), 'eye height near Brighton Beach'),
		('moon_ground_lowsun', ground ('Moon', 3.65, 26.10, 1.8, 180, 2, sun=6, side='am'), 'Hadley, low sun'),
		('moon_3km', ground ('Moon', -20.10, 8.2, 3000, 0, -12, sun=25, side='am'), 'Copernicus, 3 km up'),
		('moon_10km', ground ('Moon', -20.10, 7.2, 10000, 0, -15, sun=20, side='am'), 'Copernicus, 10 km up'),
		('moon_50km', ground ('Moon', -11.2, -46.0, 50000, 180, -30, sun=20, side='am'), 'toward Tycho... southern highlands, 50 km up'),
		('moon_full', body ('Moon', 3.5, 60), 'the Moon from 3.5 radii'),
	]},
	'mars': {'about': 'Mars', 'scn': BASE, 'views': [
		('mars_ground', ground ('Mars', 77.45, 18.45, 1.8, 300, 0, sun=30), 'Jezero, eye height'),
		('mars_ground_dusk', ground ('Mars', 77.45, 18.45, 1.8, 268, 3, sun=2), 'Jezero, sunset'),
		('mars_200m', ground ('Mars', 137.4, -4.75, 200, 170, -5, sun=30), 'Gale, 200 m up'),
		('mars_20km', ground ('Mars', -70.0, -11.0, 20000, 180, -22, sun=30), 'Valles Marineris, 20 km up'),
		('mars_olympus', ground ('Mars', -129.0, 17.0, 60000, 285, -20, sun=25), 'Olympus Mons, 60 km up'),
		('mars_full', body ('Mars', 3.5, 40), 'Mars from 3.5 radii'),
	]},
	'worlds': {'about': 'the other planets and moons', 'scn': BASE, 'views': [
		('worlds_venus_ground', ground ('Venus', 105.0, -5.3, 2, 40, 0, sun=45), 'Venus, eye height'),
		('worlds_venus_deck', ground ('Venus', 105.0, -5.3, 65000, 40, -8, sun=35), 'Venus, over the clouds'),
		('worlds_venus', body ('Venus', 3.5, 60), 'Venus from 3.5 radii'),
		('worlds_mercury_10km', ground ('Mercury', 30.0, 20.0, 10000, 30, -15, sun=20), 'Mercury, 10 km up'),
		('worlds_titan_ground', ground ('Titan', 160.9, 6.4, 2, 40, 0, sun=45), 'Titan, eye height'),
		('worlds_titan_10km', ground ('Titan', 160.9, 6.4, 10000, 40, -15, sun=45), 'Titan, 10 km up'),
		('worlds_titan', body ('Titan', 3.5, 70), 'Titan from 3.5 radii'),
		('worlds_europa_ground', ground ('Europa', 86.6, 9.6, 2, 40, 0, sun=30), 'Europa, eye height'),
		('worlds_europa_5km', ground ('Europa', 86.6, 9.6, 5000, 40, -15, sun=30), 'Europa, 5 km up'),
		('worlds_europa', body ('Europa', 3.5, 40), 'Europa from 3.5 radii'),
		('worlds_enceladus', body ('Enceladus', 3.5, 50), 'Enceladus from 3.5 radii'),
		('worlds_jupiter', body ('Jupiter', 3.0, 40), 'Jupiter from 3 radii'),
		('worlds_saturn', body ('Saturn', 5.0, 50), 'Saturn from 5 radii'),
	]},
	# (20 s: the streets and houses of a city come 7 to 13 s after the camera arrives)
	'cities': {'about': 'cities by day', 'scn': BASE, 'views': [
		('city_paris_street', ground ('Earth', *PARIS, 1.8, 90, 3, settle=20), 'Paris, eye height'),
		('city_paris_low', ground ('Earth', 2.33, 48.845, 250, 10, -12, settle=20), 'Paris, 250 m up'),
		('city_paris_3km', ground ('Earth', 2.30, 48.83, 3000, 30, -25, settle=20), 'Paris, 3 km up'),
		('city_nyc_street', ground ('Earth', *NYC, 1.8, 29, 10, settle=20), 'Midtown, eye height'),
		('city_nyc_low', ground ('Earth', -74.020, 40.700, 250, 35, -4, settle=20), 'Manhattan from the harbour'),
		('city_nyc_10km', ground ('Earth', -74.05, 40.65, 10000, 30, -30, settle=20), 'New York, 10 km up'),
		('city_houston_1km', ground ('Earth', -95.40, 29.73, 1000, 60, -15, settle=20), 'Houston, 1 km up'),
		('city_suburb_low', ground ('Earth', -95.55, 29.78, 60, 90, -10, settle=20), 'a Houston suburb from 60 m'),
		('city_tokyo_low', ground ('Earth', *TOK, 300, 90, -12, settle=20), 'Tokyo, 300 m up'),
		('city_edge', ground ('Earth', 2.10, 48.70, 800, 45, -10, settle=20), "Paris' edge, 800 m up: city to fields"),
	]},
	'citynight': {'about': 'cities at dusk and by night', 'scn': BASE, 'views': [
		('night_paris_street', ground ('Earth', *PARIS, 1.8, 90, 3, sun=-20, settle=20), 'Paris, eye height, night'),
		('night_paris_low', ground ('Earth', 2.33, 48.845, 250, 10, -12, sun=-20, settle=20), 'Paris, 250 m up, night'),
		('night_nyc_dusk', ground ('Earth', -74.020, 40.700, 250, 35, -4, sun=-3, settle=20), 'Manhattan, dusk'),
		('night_nyc_low', ground ('Earth', -74.020, 40.700, 250, 35, -4, sun=-20, settle=20), 'Manhattan, night'),
		('night_nyc_10km', ground ('Earth', -74.05, 40.65, 10000, 30, -30, sun=-20, settle=20), 'New York, 10 km up, night'),
		('night_houston_2km', ground ('Earth', -95.40, 29.73, 2000, 60, -20, sun=-20, settle=20), 'Houston, 2 km up, night'),
		('night_tokyo_dusk', ground ('Earth', *TOK, 300, 260, -6, sun=-1, settle=20), 'Tokyo at sundown'),
	]},
	'bases': {'about': "Earth's bases", 'scn': BASE, 'views': [
		('base_cape_over', base ('Canaveral', (900, -900, 300), (0, 0, 40), 55), 'the Cape from the south-east'),
		('base_cape_vab', base ('Canaveral', (380, -330, 25), (0, 0, 70)), 'the VAB'),
		('base_cape_39a', base ('Canaveral', (4635 + 330, 2659 - 300, 45), (4635, 2659, 45)), 'pad 39A'),
		('base_cape_pad', base ('Canaveral', (4635 + 95, 2659 - 40, 30), (4615, 2659, 40)), 'pad 39A, close'),
		('base_cape_runway', ground ('Earth', -80.6829961, 28.5974944, 2, 330, -1), 'the SLF, on the runway'),
		('base_cape_runway_air', ground ('Earth', -80.6860, 28.5850, 250, 330, -10), 'the SLF on approach'),
		('base_cape_night', base ('Canaveral', (900, -900, 300), (0, 0, 40), 55, sun=-25), 'the Cape by night'),
		('base_cape_39a_night', base ('Canaveral', (4635 + 330, 2659 - 300, 45), (4635, 2659, 45), sun=-25), 'pad 39A by night'),
		('base_habana', base ('Habana', (700, 250, 45), (380, 0, 5)), 'Habana'),
		('base_baikonur', base ('Baikonur', (-1300, 4300, 250), (-2000, 5000, 0), 55), 'Baikonur'),
		('base_kourou', base ('Kourou', (700, -700, 250), (0, 0, 0), 55), 'Kourou'),
	]},
	'offworld': {'about': 'bases off Earth', 'scn': BASE, 'views': [
		('off_brighton_over', base ('Brighton', (520, -560, 230), (-120, 120, 0), 55), 'Brighton Beach'),
		('off_brighton_hab', base ('Brighton', (-330, 190, 18), (-400, 300, 4)), 'Brighton Beach, habitats'),
		('off_brighton_night', base ('Brighton', (75, -95, 22), (0, 0, 6), sun=-30), 'Brighton Beach by night'),
		('off_shackleton', base ('Shackleton', (450, -450, 200), (0, 0, 0), 55, sun=1), 'Shackleton'),
		('off_olympus', base ('Olympus', (450, -450, 200), (0, 0, 0), 55), 'Olympus, Mars'),
		('off_olympus_close', base ('Olympus', (120, -120, 12), (0, 0, 5), 60), 'Olympus, close'),
		('off_jezero', base ('Jezero', (450, -450, 200), (0, 0, 0), 55), 'Jezero, Mars'),
		('off_selk', base ('Selk', (300, -300, 120), (0, 0, 0), 55), 'Selk, Titan'),
		('off_conamara', base ('Conamara', (300, -300, 120), (0, 0, 0), 55), 'Conamara, Europa'),
		('off_aphrodite', base ('Aphrodite', (220, -220, 55090), (0, 0, 55000), 55), 'Aphrodite, Venus: the aerostat'),
		('off_aphrodite_deck', base ('Aphrodite', (60, -45, 6), (-20, 30, 4)), 'Aphrodite, on deck'),
	]},
	'ships': {'about': 'ships and stations in orbit', 'scn': BASE, 'views': [
		('ship_dgv', orbit ('DeltaGliderV'), 'DeltaGlider V (the reference)'),
		('ship_dgv_near', orbit ('DeltaGliderV', (0.6, 0.3, 0.75), 0.9), 'DeltaGlider V, near'),
		('ship_dg', orbit ('DeltaGlider'), 'stock DeltaGlider'),
		('ship_dg_near', orbit ('DeltaGlider', (0.6, 0.3, 0.75), 0.9), 'stock DeltaGlider, near'),
		('ship_atlantis', orbit ('Atlantis'), 'Atlantis'),
		('ship_atlantis_near', orbit ('Atlantis', (0.6, 0.5, 0.75), 0.8), 'Atlantis, near'),
		('ship_shuttlea', orbit ('ShuttleA'), 'Shuttle-A'),
		('ship_shuttlea_near', orbit ('ShuttleA', (0.6, 0.3, 0.75), 0.9), 'Shuttle-A, near'),
		('ship_pb', orbit ('ShuttlePB'), 'ShuttlePB'),
		('ship_iss', orbit ('ProjectAlpha_ISS', dist=1.4), 'ISS'),
		('ship_iss_near', orbit ('ProjectAlpha_ISS', (0.5, 0.3, 0.6), 0.5), 'ISS, near'),
		('ship_iss_front', orbit ('ProjectAlpha_ISS', (0.1, 0.12, 1), 0.85), 'ISS from ahead'),
		('ship_iss_dock', orbit ('ProjectAlpha_ISS', (0.12, -0.14, 1), 0.55, fov=50), 'ISS, on the approach to port 1'),
		('ship_iss_rear', orbit ('ProjectAlpha_ISS', (0.12, 0.62, -1), 1.35, light=(0.35, 0.75, -0.55)), 'ISS from behind and above'),
		('ship_iss_below', orbit ('ProjectAlpha_ISS', (0.3, -1, 0.35), 0.8, light=(0.45, -0.7, 0.5)), 'ISS from below'),
		('ship_iss_russian', orbit ('ProjectAlpha_ISS', (-0.55, 0.3, -0.9), 0.72, light=(-0.6, 0.6, -0.5)), 'ISS, Russian segment'),
		('ship_mir', orbit ('Mir', dist=1.6), 'Mir'),
		('ship_mir_near', orbit ('Mir', (0.5, 0.3, 0.6), 0.6), 'Mir, near'),
		('ship_wheel', orbit ('Wheel', dist=1.6), 'Luna-OB1'),
		('ship_hst', orbit ('HST'), 'Hubble'),
		('ship_ldef', orbit ('LDEF'), 'LDEF'),
		('ship_carina', orbit ('Carina'), 'Carina'),
		('ship_mmu', orbit ('nasa_mmu'), 'MMU'),
		('ship_sail', orbit ('SolarSail', dist=1.4), 'solar sail'),
		('ship_mplm', orbit ('Leonardo_mplm'), 'Leonardo module'),
		('ship_dgv_shade', orbit ('DeltaGliderV', (-1, 0.25, 0.3)), 'DeltaGlider V, the shaded side'),
	]},
	'parked': {'about': 'ships on the ground, kit ships', 'scn': BASE, 'views': [
		('park_dgv', landed ('DeltaGliderV'), 'DeltaGlider V on the SLF'),
		('park_dg', landed ('DeltaGlider'), 'stock DeltaGlider on the SLF'),
		('park_dg_low', landed ('DeltaGlider', (0.9, 0.06, 0.6), 0.9), 'stock DeltaGlider, low and close'),
		('park_atlantis', landed ('Atlantis'), 'Atlantis on the SLF'),
		('park_quad', landed ('Quadcopter'), 'quadcopter'),
		('park_dg_grass', landed ('DeltaGlider', at=('Earth', -80.6948, 28.6010)), 'stock DeltaGlider on the grass beside the SLF'),
		('park_kitrocket', landed ('KitRocket', dist=45, up=14), 'kit rocket'),
		('park_kitlander', landed ('KitLander', at=('Moon', -33.30, 41.20), sun=25, dist=20, up=4), 'kit lander on the Moon'),
		('park_kitkestrel', landed ('KitKestrel', dist=70, up=24), 'kit launcher'),
		('park_kithall', landed ('KitHall', dist=50, up=14), 'kit rocket, new engines'),
		('park_kitsixty', landed ('KitSixty', dist=90, up=34), 'kit ship of 60 parts'),
		('park_dgv_dusk', landed ('DeltaGliderV', sun=1), 'DeltaGlider V at sundown'),
		('park_dg_night', landed ('DeltaGlider', sun=-25), 'stock DeltaGlider at night'),
		('park_dgv_mars', landed ('DeltaGliderV', at=('Mars', 77.45, 18.45)), 'DeltaGlider V on Mars'),
	]},
	'cockpits': {'about': 'the cockpits', 'scn': BASE, 'views': [
		('cockpit_dgv', cockpit ('DeltaGliderV', dirs=((0, 0), (0, -35), (70, -10), (180, 0))), 'DeltaGlider V'),
		('cockpit_dg', cockpit ('DeltaGlider', dirs=((0, 0), (0, -35), (70, -10))), 'stock DeltaGlider'),
		('cockpit_dg_2d', cockpit ('DeltaGlider', 'panel2d'), 'stock DeltaGlider, 2D panel'),
		('cockpit_atlantis', cockpit ('Atlantis', dirs=((0, 0), (0, -35), (70, -10))), 'Atlantis'),
		('cockpit_shuttlea', cockpit ('ShuttleA', dirs=((0, 0), (0, -30), (70, -10))), 'Shuttle-A'),
		('cockpit_pb', cockpit ('ShuttlePB', dirs=((0, 0), (0, -30))), 'ShuttlePB'),
		('cockpit_dgv_orbit', cockpit ('DeltaGliderV', dirs=((0, 0), (0, 40)), orbit='Earth'), 'DeltaGlider V in orbit'),
		('cockpit_dg_orbit', cockpit ('DeltaGlider', dirs=((0, 0),), orbit='Earth'), 'stock DeltaGlider in orbit'),
		('cockpit_dgv_night', cockpit ('DeltaGliderV', dirs=((0, -20),), sun=-25), 'DeltaGlider V at night'),
	]},
	'plumes': {'about': 'engines', 'scn': BASE, 'views': [
		('plume_dg_vac', plume ('DeltaGlider', 'MAIN', (0.75, 0.3, -0.8), 2.2), 'DG main engines, vacuum'),
		('plume_dgv_vac', plume ('DeltaGliderV', 'MAIN', (0.75, 0.3, -0.8), 2.2, frames=240), 'DG-V main engines, vacuum'),
		('plume_dg_air', plume ('DeltaGlider', 'MAIN', (0.75, 0.2, -0.8), 2.2, at=(-80.3, 28.5, 1500, 60, 10, 3, 220)), 'DG main engines, 1.5 km'),
		('plume_dg_night', plume ('DeltaGlider', 'MAIN', (0.75, 0.2, -0.8), 2.2, at=(-80.3, 28.5, 1500, 60, 10, 3, 220), sun=-25), 'DG main engines at night'),
		('plume_dg_hover', plume ('DeltaGlider', 'HOVER', (0.8, -0.2, 0.6), 2.0), 'DG hover engines, vacuum'),
		('plume_dg_rcs', plume ('DeltaGlider', 'ATT_PITCHUP,ATT_YAWLEFT', (0.6, 0.4, 0.75), 1.4, frames=4), 'DG attitude jets'),
		('plume_shuttlea', plume ('ShuttleA', 'MAIN', (0.75, 0.3, -0.8), 2.0), 'Shuttle-A main engines'),
		('plume_contrail', plume ('DeltaGlider', 'MAIN', (0.6, 0.15, -0.9), 14, at=(-80.0, 28.5, 10500, 60, 2, 2, 240), frames=300), 'contrail, 10.5 km'),
	]},
	'jets': {'about': 'attitude jets, hover dust on the runway', 'scn': BASE, 'views': [
		('jet_dg_aft', plume ('DeltaGlider', 'ATT_PITCHUP,ATT_YAWLEFT', (0.7, 0.35, -0.8), 1.3, frames=6), 'DG attitude jets from behind'),
		('jet_dg_roll', plume ('DeltaGlider', 'ATT_BANKLEFT', (0.3, 0.3, 1.0), 1.6, frames=6), 'DG, rolling'),
		('jet_dg_retro', plume ('DeltaGlider', 'ATT_BACK', (0.8, 0.2, 0.7), 1.5, frames=6), 'DG, translating back'),
		('jet_dgv', plume ('DeltaGliderV', 'ATT_PITCHUP,ATT_YAWLEFT', (0.6, 0.4, 0.75), 1.4, frames=6), 'DG-V attitude jets'),
		('jet_dgv_aft', plume ('DeltaGliderV', 'ATT_PITCHUP,ATT_YAWLEFT', (0.7, 0.35, -0.8), 1.3, frames=6), 'DG-V attitude jets from behind'),
		('jet_shuttlea', plume ('ShuttleA', 'ATT_PITCHUP,ATT_YAWLEFT', (0.75, 0.3, -0.8), 1.8, frames=6), 'Shuttle-A attitude jets'),
		('jet_atlantis', plume ('Atlantis', 'ATT_PITCHUP,ATT_YAWLEFT', (0.7, 0.35, -0.8), 1.4, frames=6), 'Atlantis attitude jets'),
		('jet_dg_air', plume ('DeltaGlider', 'ATT_PITCHUP,ATT_YAWLEFT', (0.7, 0.35, -0.8), 1.3, at=(-80.3, 28.5, 1500, 60, 10, 3, 120), frames=6), 'DG attitude jets in air'),
		('jet_dg_night', plume ('DeltaGlider', 'ATT_PITCHUP,ATT_YAWLEFT', (0.7, 0.35, -0.8), 1.3, sun=-40, frames=6), 'DG attitude jets, night side'),
		('dust_dgv_slf', hover ('DeltaGliderV', 'Earth', -80.6829961, 28.5974944, 4, (0.8, 0.25, 0.7), 2.2), 'DG-V, hover dust on the runway'),
	]},
	'fx': {'about': 'dust, crashes, splashes', 'scn': BASE, 'views': [
		('fx_dust_earth', hover ('DeltaGlider', 'Earth', -115.80, 37.24, 5, (0.8, 0.25, 0.7), 2.2), 'hover dust, Nevada'),
		('fx_dust_moon', hover ('DeltaGlider', 'Moon', -33.30, 41.20, 5, (0.8, 0.25, 0.7), 2.2, sun=20), 'hover dust, the Moon'),
		('fx_dust_mars', hover ('DeltaGlider', 'Mars', 77.45, 18.45, 5, (0.8, 0.25, 0.7), 2.2), 'hover dust, Mars'),
		('fx_spray', hover ('DeltaGlider', 'Earth', -79.9, 28.3, 6, (0.8, 0.25, 0.7), 2.2), 'hover over the sea'),
		('fx_crash_land', crash ('Earth', -115.80, 37.24, (0.1, 0.5, 1.5, 4, 15)), 'crash on land', {'fresh': True}),
		('fx_crash_sea', crash ('Earth', -79.9, 28.3, (0.1, 0.6, 2, 6)), 'crash into the sea', {'fresh': True}),
		('fx_crash_dgv', crash ('Earth', -115.80, 37.24, (0.1, 0.5, 1.5, 6), cls='DeltaGliderV', dive=50, speed=170, alt=60), 'DG-V crash on land', {'fresh': True}),
		('fx_crash_moon', crash ('Moon', -33.30, 41.20, (0.1, 0.5, 2, 8), sun=25), 'crash on the Moon', {'fresh': True}),
		('fx_crash_night', crash ('Earth', -115.80, 37.24, (0.3, 1.5, 8), sun=-25), 'crash at night', {'fresh': True}),
	]},
	'hit': {'about': 'hits on the ground and slides, hard and light', 'scn': BASE, 'views': [
		('hit_strike', hit (('Earth', -80.6812, 28.5974), 150, 25, 130, (55, 60, 4), (0, 45, 3), h=20, pitch=-6), 'DG-V flown into the grass at the Cape', {'fresh': True}),
		('hit_slide', hit (('Earth',) + SLF, 150, 2.5, 70, (34, 62, 2.5), (0, 56, 1.5), fov=65), 'belly landing on the runway', {'fresh': True}),
		('hit_slide_night', hit (('Earth',) + SLF, 150, 2.5, 70, (34, 62, 2.5), (0, 56, 1.5), sun=-25, fov=65), 'belly landing on the runway at night', {'fresh': True}),
		('hit_soil', hit (('Earth', -115.80, 37.24), 0, 2.5, 70, (34, 62, 2.5), (0, 56, 1.5), fov=65), 'belly landing on the desert', {'fresh': True}),
		('hit_gear', hit (('Earth',) + SLF, 150, 2.5, 85, (24, -78, 2), (0, -84, 1.5), gear=True, fov=65), 'a firm landing on the wheels', {'fresh': True}),
		('hit_wing', hit (('Earth',) + SLF, 150, 1.5, 85, (24, -190, 2), (0, -196, 1.5), gear=True, bank=14, fov=65), 'a wing tip first', {'fresh': True}),
		('hit_moon', hit (('Moon', -33.30, 41.20), 0, 0.6, 28, (26, 24, 2.5), (0, 20, 1.5), h=3.6, sun=25, fov=65), 'belly landing on the Moon', {'fresh': True}),
	]},
	'boom': {'about': 'explosions: every kind of crash', 'scn': BASE, 'views': [
		('boom_land', boom ('Earth', -115.80, 37.24), 'DG-V, hard, by day', {'fresh': True}),
		('boom_night', boom ('Earth', -115.80, 37.24, sun=-25), 'DG-V, hard, at night', {'fresh': True}),
		('boom_dusk', boom ('Earth', -115.80, 37.24, sun=3, cam=(-125, -25, 4)), 'DG-V, hard, the Sun low behind the camera', {'fresh': True}),
		('boom_glance', boom ('Earth', -115.80, 37.24, dive=10, speed=120, alt=12, cam=(120, 60, 4), aoa=-2), 'DG-V, glancing', {'fresh': True}),
		('boom_sea', boom ('Earth', -70.0, 28.0), 'DG-V into the sea', {'fresh': True}),
		('boom_air', boom ('Earth', -115.80, 37.24, how='tear', alt=2600, speed=420, cam=(170, 0, 2540), pitch=18), 'DG-V torn apart in the air', {'fresh': True}),
		('boom_thin', boom ('Earth', -115.80, 37.24, how='tear', alt=30000, speed=3200, cam=(260, 0, 29940), pitch=12, follow=60), 'DG-V torn apart at 30 km', {'fresh': True}),
		('boom_moon', boom ('Moon', -33.30, 41.20, sun=25), 'DG-V on the Moon', {'fresh': True}),
		('boom_vac', boom ('Earth', 0, 0, how='collide', alt=300e3, sun=50, speed=450, cam=(7, 0, 0)), 'DG-V struck in orbit', {'fresh': True}),
		('boom_dg', boom ('Earth', -115.80, 37.24, cls='DeltaGlider'), 'DG, hard, by day', {'fresh': True}),
		('boom_stack', boom ('Earth', -115.80, 37.24, cls='Atlantis', speed=120, cam=(330, -60, 6), pitch=12, hold=True), 'the Shuttle orbiter, hard', {'fresh': True}),
	]},
	'launch': {'about': 'the Shuttle launch (lift-off at 3 s: Script/Bench/launch.lua)', 'scn': BASE, 'env': {'BENCH_END': '600'}, 'views': [
		('launch_day', scene (8, ((9, '@T9'), (14, '@T14'), (30, '@T30'), (75, '@T75'))), 'the launch from 850 m', {'scn': 'Tests/Bench/Launch.scn'}),
		('launch_far', scene (8, ((45, '@T45'), (110, '@T110'))), 'the launch from 42 km', {'scn': 'Tests/Bench/LaunchFar.scn'}),
		('launch_night', scene (8, ((10, '@T10'), (25, '@T25'))), 'the launch at night', {'scn': 'Tests/Bench/LaunchNight.scn'}),
	]},
	'reentry': {'about': 'reentry', 'scn': BASE, 'views': [
		('reentry_dg', reentry ('DeltaGlider', (0.8, 0.3, -0.6), 3.0), 'DG, 70 km, 6.8 km/s, by day'),
		('reentry_dg_night', reentry ('DeltaGlider', (0.8, 0.3, 0.6), 3.0, sun=-30), 'DG, by night'),
		('reentry_dgv', reentry ('DeltaGliderV', (0.6, -0.3, 0.8), 3.0), 'DG-V, by day'),
		('reentry_atlantis', reentry ('Atlantis', (0.8, 0.3, 0.6), 2.5, sun=-30), 'Atlantis, by night'),
	]},
	'light': {'about': 'space, sky and special light (scenarios)', 'scn': BASE, 'views': [
		('light_milkyway', scene (), 'Milky Way over Earth', {'scn': S + 'Sky/Milky Way over Earth.scn'}),
		('light_lunar_night', scene (), 'lunar night', {'scn': S + 'Sky/Lunar night.scn'}),
		('light_saturn_shadow', scene (), "in Saturn's shadow", {'scn': S + "Sky/In Saturn's shadow.scn"}),
		('light_eclipse', scene (), 'solar eclipse from Panama', {'scn': S + 'The Solar System/Eclipses/April 8 2005 Panama.scn'}),
		('light_exoshore', scene (), 'TRAPPIST-1 e, on the shore', {'scn': S + 'Exoplanets/TRAPPIST-1 e - On the shore.scn'}),
		('light_jupiter_storm', scene (), "Jupiter's Great Red Spot", {'scn': S + 'VkTest/jupiter_storm.scn'}),
		('light_saturn_rings', scene (), 'Saturn, close to the rings', {'scn': S + 'VkTest/saturn_a.scn'}),
		('light_iss_docked', scene (), 'DG docked at the ISS', {'scn': S + 'Delta-glider/Docked at ISS.scn'}),
	]},
}
