// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "GroundStrike.h"
#include "Fireball.h"
#include "GroundTracks.h"
#include "Scene.h"
#include "SurfaceQuery.h"
#include <algorithm>
#include <cmath>

namespace {
	const double TWOPI = 6.283185307179586;
	typedef ParticleSystem::Class PClass;
	/// what a kind of ground gives (SURFACE_xxx): dust, clods, chips (hard bits), sparks, gouges
	struct Gives { double dust, clods, chips, sparks, gouge; };
	const Gives GIVES[6] = {
		{ 0.22, 0.0, 0.5, 1.0, 0.0 },   // paved
		{ 0.55, 1.0, 0.0, 0.04, 1.0 },  // soil, grass
		{ 1.0, 0.7, 0.2, 0.02, 1.0 },   // regolith
		{ 1.0, 0.55, 0.45, 0.25, 0.7 }, // bare ground, rock
		{ 1.1, 0.8, 0.0, 0.0, 1.2 },    // snow
		{ 0.0, 0.0, 0.0, 0.0, 0.0 } };  // (water)
	uint32_t seed = 1;
	double U (double a = 0.0, double b = 1.0)
	{
		seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
		return a + (b - a) * (seed / 4294967296.0);
	}
	bool Log ()
	{
		static const bool on = getenv ("ORBITER_VK_STRIKE_LOG") != nullptr;
		return on;
	}
	VECTOR3 Across (const VECTOR3 &up) { return unit (crossp (up, std::fabs (up.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0))); }
	/// the drag of the air on its dust, as VObjects.cpp Air::Drag (1 at sea level)
	double AirDrag (OBJHANDLE hp, const VECTOR3 &gpos)
	{
		if (!oapiGetPlanetAtmConstants (hp)) return 0.0;
		VECTOR3 pp;
		oapiGetGlobalPos (hp, &pp);
		ATMPARAM a{};
		oapiGetPlanetAtmParams (hp, length (gpos - pp), &a);
		return std::min (std::sqrt (std::max (a.rho, 0.0) / 1.225), 1.5);
	}
}

void GroundStrikes::Grains (ParticleSystem::Emission &e, double vz, double g)
{
	// fine grains, near one another as they leave, further apart as they
	// go: in flight until the ground stops them (particle_update.glsl)
	double T = 2.0 * vz / std::max (g, 0.1);
	e.lifetime = std::clamp (1.8 * T, 1.5, 20.0);
	e.size = 0.08 + 0.005 * e.v0, e.growth = 0.0045 * e.v0, e.alpha = 0.38;
	e.slowdown = 0.001; // (over 0: not faded near the camera)
	e.ballistic = e.tinted = e.cold = true;
}

bool GroundStrikes::Emit (Scene *scene, int r, ParticleSystem::Emission &e, double n, double rate, int parts)
{
	static const PClass CLS[NRING] = { PClass::Dust, PClass::Dust, PClass::Fragment, PClass::Fragment, PClass::Spark, PClass::Dust };
	static const double LIFE[NRING] = { 9.0, 8.0, 3.0, 2.5, 1.3, 4.5 };
	ParticleSystem *sys = scene->Particles ();
	uint32_t k = (uint32_t)n;
	if (!k) return false;
	Ring &q = ring[r];
	if (!q.tex) {
		q.tex = r == SPARKS ? scene->SparkTexture () : r == CLODS || r == CHIPS ? scene->FragmentTexture () : sys->SmokeTexture ();
		q.emissive = r == SPARKS;
	}
	e.cls = CLS[r];
	e.soft = r == DUST || r == FINE || r == SMOKE;
	if (!sys->Reserve (q, rate, std::max (LIFE[r], e.fanHalf > 0.0 ? e.lifetime : 0.0), e.cls, rate > 0.0 ? 0.0 : 1.3 * k * parts, q.tex, q.emissive)) return false;
	sys->Emit (q, e, k);
	return true;
}

void GroundStrikes::Strike (Scene *scene, State &st, OBJHANDLE hp, const VECTOR3 &at, const VECTOR3 &up, const VECTOR3 &gv, const VECTOR3 &slip, double E, bool gear, double air, double g, double size)
{
	// its scale by its energy: 1 for a tonne at 14 m/s (a DG set down at 1
	// m/s about 0.3, a heavy landing 0.8, one flown into the ground 5)
	const double s = std::clamp (std::cbrt (E / 1e5), 0.12, 6.0), rs = std::sqrt (s);
	const Gives &G = GIVES[st.g.kind];
	const double dt = oapiGetSimStep (), v = length (slip);
	const VECTOR3 fwd = v > 0.5 ? slip / v : Across (up);
	const bool vac = air < 0.01;
	double D = scene->Particles ()->density;
	ParticleSystem::Emission b{};
	b.dt = dt, b.dir = -up, b.tinted = true, b.cold = true;
	auto place = [&](ParticleSystem::Emission &e, const VECTOR3 &p, const VECTOR3 &vel) { e.vel = vel, e.p1 = p, e.p0 = p - vel * dt; };
	auto albedo = [&](ParticleSystem::Emission &e, double k) { for (int i = 0; i < 3; i++) e.albedo[i] = (float)std::min (1.0, k * st.g.dust[i]); };
	// dust: rolled out along the ground, more of it ahead, hanging and
	// drifting off with the wind; without air thrown in clean arcs
	double dust = G.dust * (gear ? 0.5 : 1.0);
	if (vac) {
		// (sheets of grains, each on its arc: a curtain round it, further
		// ahead along its path, that comes down all at once)
		ParticleSystem::Emission e (b);
		const int K = 14;
		for (int i = 0; i < K; i++) {
			double a = TWOPI * (i + 0.6 * U ()) / K, el = U (0.5, 0.95);
			VECTOR3 h = fwd * cos (a) + crossp (up, fwd) * sin (a);
			double ahead = std::max (cos (a), 0.0) * std::min (0.12 * v, 7.0);
			place (e, at + h * (0.25 * size) + up * 0.05, gv + slip * 0.1);
			e.dir = -up, e.fan = h * cos (el), e.fanHalf = 0.55;
			e.v0 = 3.6 * rs * U (0.5, 1.25) + ahead, e.spread = 0.14 * e.v0;
			Grains (e, e.v0 * sin (el), g);
			e.growth *= 1.7, e.alpha = 0.32; // (a veil, not single grains)
			albedo (e, 1.0);
			Emit (scene, FINE, e, std::min (1400.0 * s * dust + 60.0, 2400.0), 0.0, K);
		}
	} else {
		ParticleSystem::Emission e (b);
		double vol = std::min (dust * s, 5.0);
		// (large clouds in the smoke volume, small puffs as sprites)
		bool big = vol > 0.7 && length (at - scene->CameraPos ()) > 500.0, large = vol > 0.7;
		int K = large ? 8 : 3;
		for (int i = 0; i < K; i++) {
			double a = TWOPI * (i + U ()) / K;
			VECTOR3 h = fwd * cos (a) + crossp (up, fwd) * sin (a);
			place (e, at + h * (0.3 * size * U ()) + up * (0.2 + 0.2 * s), gv + slip * U (0.08, 0.3));
			e.dir = -unit (h + up * U (0.1, 0.6));
			e.v0 = 4.5 * rs * U (0.5, 1.2), e.spread = 4.0 * rs;
			e.lifetime = (large ? 3.0 + 0.6 * std::min (s, 4.0) : 1.5 + 1.8 * s) * U (0.7, 1.2);
			e.size = large ? 0.8 + 0.9 * s : 0.35 + 0.8 * s, e.growth = e.size * (large ? 0.6 : 1.5);
			e.alpha = big ? 0.5 : large ? 0.36 : 0.22, e.slowdown = 1.3 * std::min (air, 1.0);
			e.volumetric = big;
			albedo (e, 0.9);
			Emit (scene, big ? DUST : FINE, e, (big ? 5.0 + 5.0 * vol : 4.0 + 11.0 * vol) * std::min (D, 6.0) * 0.5, 0.0, K);
		}
	}
	if (Log ()) oapiWriteLogV ("VulkanClient: strike %.3g J (scale %.2f) on kind %d, slip %.1f m/s%s, air %.2f", E, s, st.g.kind, v, gear ? ", gear" : "", air);
	if (gear && s < 0.7) return;
	// clods (soft ground), chips (hard): thrown ahead and up, bouncing
	for (int pass = 0; pass < 2; pass++) {
		double k = pass ? G.chips : G.clods;
		if (k * s < 0.1) continue;
		ParticleSystem::Emission e (b);
		const int K = 4;
		for (int i = 0; i < K; i++) {
			double a = TWOPI * (i + U ()) / K;
			VECTOR3 h = fwd * cos (a) + crossp (up, fwd) * sin (a);
			place (e, at + up * 0.1, gv + slip * U (0.15, 0.5));
			e.dir = -unit (h * 0.6 + up);
			e.v0 = (pass ? 5.0 : 3.8) * rs, e.spread = 9.0 * rs, e.spherical = true;
			e.lifetime = 3.0, e.speck = true;
			e.size = (pass ? 0.05 : 0.09) * (1.0 + 0.7 * s) * U (0.6, 1.6);
			e.alpha = 1.0, e.slowdown = 0.15 * std::min (air, 1.0);
			albedo (e, pass ? 0.8 : st.g.kind == SURFACE_SNOW ? 1.0 : 0.42);
			Emit (scene, pass ? CHIPS : CLODS, e, 9.0 * k * std::min (s, 4.0) + U (), 0.0, K);
		}
	}
	// hull on hard ground: a spray of sparks along its path
	if (!gear && G.sparks * s > 0.05 && v > 4.0) {
		ParticleSystem::Emission e (b);
		place (e, at + up * 0.08, gv + slip * 0.55);
		e.tinted = e.cold = false;
		e.v0 = 0.08 * v + 1.5, e.spread = 0.35 * v + 3.0, e.lifetime = 0.8, e.size = 0.05, e.alpha = 1.0, e.slowdown = 0.8 * std::min (air, 1.0);
		e.emissive = e.ramp = e.speck = e.spherical = e.bright = true;
		Emit (scene, SPARKS, e, 70.0 * G.sparks * std::min (s, 4.0), 0.0);
	}
	// a hard one: jets of earth ahead along its path, trailing dust
	if (s > 1.0 && dust > 0.3 && !gear && !vac) {
		int n = std::min ((int)(1.0 + 2.6 * s * std::min (dust, 1.0)), 12);
		VECTOR3 r = at;
		double lng, lat, rad;
		oapiGlobalToEqu (hp, r, &lng, &lat, &rad);
		for (int i = 0; i < n && jets.size () < 60; i++) {
			Jet j{};
			j.hp = hp, j.lng = lng, j.lat = lat, j.rad = rad;
			double a = U (-1.3, 1.3) * (v > 8.0 ? 1.0 : 2.4);
			VECTOR3 h = fwd * cos (a) + crossp (up, fwd) * sin (a);
			// (kept as global directions now: the planet turns by nothing in its second or two)
			j.p = _V(0, 0, 0), j.v = slip * U (0.15, 0.5) + h * (5.0 * rs * U (0.4, 1.2)) + up * (8.0 * rs * U (0.5, 1.25));
			j.s = U (0.3, 0.75) * std::sqrt (s), j.life = U (0.8, 1.6) * rs;
			for (int k = 0; k < 3; k++) j.col[k] = 0.8f * st.g.dust[k];
			jets.push_back (j);
		}
	}
	// the earth opened where it struck
	if (s > 1.2 && G.gouge > 0.0 && !gear && scene->Tracks ()) scene->Tracks ()->Scorch (hp, at, up, 0.55 * s + 0.3 * size, 0.03 * s * G.gouge);
}

bool GroundStrikes::Touch (Scene *scene, OBJHANDLE hObj, OBJHANDLE hp, double size)
{
	SURFACETOUCH t[12];
	DWORD n = hp ? oapiGetSurfaceTouches (hObj, t, 12) : 0;
	auto it = objs.find (hObj);
	GroundTracks *gt = scene->Tracks ();
	if (!n) {
		if (it != objs.end () && it->second.tracks) {
			for (int i = 0; i < 4; i++) if (gt && (it->second.tracks >> i & 1)) gt->NoContact (hObj, 16 + i);
			it->second.tracks = 0;
		}
		return false;
	}
	double simt = oapiGetSimTime (), dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
	ParticleSystem *sys = scene->Particles ();
	if (dt <= 0.0 || !sys || !sys->enabled) return true;
	State &st = objs[hObj];
	st.seenT = simt;
	double cam = length (t[0].pos - scene->CameraPos ());
	if (cam > 8e3) return true;
	// the blow (all its points), the hull's slide
	double E = 0.0, P = 0.0, J = 0.0, Egear = 0.0, Pw = 0.0;
	VECTOR3 at{}, slip{}, sat{}, sslip{}, up = t[0].n;
	int hull = 0;
	for (DWORD i = 0; i < n; i++) {
		double e = t[i].vn > 0.4 ? 0.5 * t[i].m * t[i].vn * t[i].vn : 0.0, w = t[i].J + 1e-6;
		E += e;
		if (t[i].gear) Egear += e;
		at += (t[i].pos - t[0].pos) * w, slip += t[i].slip * w, J += w;
		if (!t[i].gear) {
			double p = t[i].Jt / dt * length (t[i].slip);
			P += p, hull++, Pw += p + 1e-6;
			sat += (t[i].pos - t[0].pos) * (p + 1e-6), sslip += t[i].slip * (p + 1e-6);
		}
	}
	at = t[0].pos + at / J, slip = slip / J;
	if (hull) sat = t[0].pos + sat / Pw, sslip = sslip / Pw;
	double v = length (sslip);
	bool blow = E > 250.0 && (simt - st.strikeT > 0.3 || E > 3.0 * st.strikeE), slide = hull && v > 1.5 && P > 200.0;
	if (!blow && !slide && !(st.g.kind == SURFACE_PAVED && simt - st.skidT < 0.35)) return true;
	double lng, lat, rad;
	oapiGlobalToEqu (hp, at, &lng, &lat, &rad);
	double R = oapiGetSize (hp);
	if (std::hypot (lat - st.g.lat, (lng - st.g.lng) * cos (lat)) * R > 3.0) {
		st.g.lng = lng, st.g.lat = lat;
		st.g.kind = std::clamp (oapiGetSurfaceKind (hp, lng, lat), 0, 5);
		vksurf::Point pt = vksurf::Query (scene, hp, lng, lat);
		if (pt.IsWater () && st.g.kind != SURFACE_PAVED) st.g.kind = SURFACE_WATER;
		vksurf::DustColourGlobal (scene, hp, at, st.g.dust, &pt, &st.g.veg);
		if (st.g.kind == SURFACE_PAVED) st.g.dust[0] = 0.5f, st.g.dust[1] = 0.49f, st.g.dust[2] = 0.47f;
	}
	if (st.g.kind == SURFACE_WATER) return true;
	const Gives &G = GIVES[st.g.kind];
	double air = AirDrag (hp, at), g = GGRAV * oapiGetMass (hp) / (R * R);
	VECTOR3 gv = oapiGetGroundVector (hp, lng, lat, 3);
	if (blow) {
		st.strikeT = simt, st.strikeE = E;
		Strike (scene, st, hp, at, up, gv, slip, E, Egear > 0.5 * E, air, g, size);
	}
	if (slide) {
		VECTOR3 fwd = sslip / v;
		ParticleSystem::Emission b{};
		b.dt = dt;
		// (from each point that scrapes, by its share of the work)
		double w = std::clamp (0.25 * std::cbrt (P / 1e4), 0.2, 2.2);
		double rs = std::min (3.5e-3 * P, 9000.0) * G.sparks * std::clamp ((v - 3.0) / 10.0, 0.0, 1.0);
		const bool vac = air < 0.01, paved = st.g.kind == SURFACE_PAVED, big = w > 0.8 && !vac && cam > 500.0; // (in the smoke volume from afar; near by it dilutes puffs of a few metres)
		st.accSpark += rs * dt;
		if (rs > 60.0) st.glowT = simt, st.glow = std::min (std::sqrt (rs / 4000.0), 1.0), st.glowAt = sat + up * 0.5 - fwd * 1.5;
		// (without air: off all of the way since it last touched, or it skips and leaves a row of clots)
		const double since = vac && simt - st.slideT < 0.25 ? std::max (simt - st.slideT, dt) : dt;
		st.slideT = simt;
		st.accDust += (paved ? 0.0 : G.dust) * since * v / (0.11 * w);
		st.accClod += (G.clods + (paved ? 0.0 : G.chips)) * dt * std::min (P / 1.5e4, 120.0);
		st.accSmoke += (paved && !vac ? 1.0 : 0.0) * dt * std::min (v / (0.3 * w), 140.0);
		double nSpark = std::floor (st.accSpark), nDust = std::floor (st.accDust), nClod = std::floor (st.accClod), nSmoke = std::floor (st.accSmoke);
		st.accSpark -= nSpark, st.accDust -= nDust, st.accClod -= nClod, st.accSmoke -= nSmoke;
		// (shares rounded at random, so that few of them still go out)
		auto share = [&](double n, double f) { return std::floor (n * f + U ()); };
		for (DWORD i = 0; i < n; i++) {
			if (t[i].gear) continue;
			double f = (t[i].Jt / dt * length (t[i].slip) + 1e-6) / Pw;
			if (f < 0.04) continue;
			const VECTOR3 q = t[i].pos, sv = t[i].slip;
			auto from = [&](ParticleSystem::Emission &e, double k, double h) { e.vel = gv + sv * k, e.p1 = q + up * h, e.p0 = e.p1 - (gv + sv) * dt; };
			// sparks: ground off and left behind it, in a fan up and back -
			// a rooster tail behind what slides
			if (nSpark > 0.0) for (int m = 0; m < 2; m++) {
				ParticleSystem::Emission e (b);
				from (e, m ? 0.75 : 0.4, 0.06);
				e.dir = -unit (up * (m ? 0.5 : 1.3) - fwd * 0.5);
				e.v0 = (m ? 0.1 : 0.16) * v + 1.5, e.spread = 0.2 * v + 2.5;
				e.lifetime = m ? 0.8 : 1.3, e.size = 0.07, e.alpha = 1.0, e.slowdown = 0.7 * std::min (air, 1.0);
				e.emissive = e.ramp = e.speck = e.spherical = e.bright = true;
				Emit (scene, SPARKS, e, share (nSpark, 0.5 * f), std::max (rs, 500.0));
			}
			// its wake of dust, wider the more it works
			if (nDust > 0.0 && vac) {
				// (no air: a sheet of grains to each side, as off a bow)
				st.fan += dt;
				for (int m = -1; m < 2; m += 2) {
					ParticleSystem::Emission e (b);
					from (e, 0.12, 0.05);
					e.p0 = e.p1 - gv * dt - sv * since;
					VECTOR3 h = unit (fwd * 0.75 + crossp (up, fwd) * (double)m);
					double el = 0.6 + 0.14 * std::sin (9.0 * st.fan + 2.0 * m);
					e.dir = -up, e.fan = h * cos (el), e.fanHalf = 0.7;
					e.v0 = (0.18 * v + 1.5) * (0.8 + 0.25 * std::sin (23.0 * st.fan + m) * std::sin (7.0 * st.fan)), e.spread = 0.16 * e.v0;
					Grains (e, e.v0 * sin (el), g);
					e.growth *= 1.7, e.alpha = 0.32;
					e.lifetime = std::min (e.lifetime, 7.0);
					for (int k = 0; k < 3; k++) e.albedo[k] = st.g.dust[k];
					Emit (scene, FINE, e, share (nDust * 40.0, f), 14000.0);
				}
			}
			if (nDust > 0.0 && !vac) {
				ParticleSystem::Emission e (b);
				from (e, 0.25, 0.3 * w);
				e.dir = -up;
				e.v0 = (0.6 + 1.7 * w) * U (0.3, 1.4), e.spread = 0.09 * v + 1.5 * w;
				e.tinted = e.cold = true, e.volumetric = big;
				e.lifetime = (3.0 + 2.5 * w) * U (0.7, 1.2);
				e.size = (0.4 + 1.2 * w) * U (0.7, 1.3), e.growth = 0.4 + 1.4 * w;
				e.alpha = big ? 0.5 : 0.55, e.slowdown = 1.6 * std::min (air, 1.0);
				for (int k = 0; k < 3; k++) e.albedo[k] = 0.9f * st.g.dust[k];
				Emit (scene, big ? DUST : FINE, e, share (nDust, f), 600.0);
			}
			// on pavement: smoke of what is ground off the hull, grey, drifting up behind it
			if (nSmoke > 0.0) {
				ParticleSystem::Emission e (b);
				from (e, 0.3, 0.25);
				e.dir = -up, e.v0 = 2.2, e.spread = 1.0 + 0.05 * v;
				e.lifetime = 4.5, e.size = 0.6 + 0.45 * w, e.growth = 1.1 + 0.6 * w, e.alpha = 0.5, e.slowdown = 1.4;
				e.tinted = e.cold = true;
				e.albedo[0] = 0.24f, e.albedo[1] = 0.235f, e.albedo[2] = 0.23f;
				Emit (scene, SMOKE, e, share (nSmoke, f), 150.0);
			}
			// clods torn out of soft ground
			if (nClod > 0.0) {
				ParticleSystem::Emission e (b);
				from (e, 0.4, 0.1);
				e.dir = -up, e.v0 = 1.8 + 0.09 * v, e.spread = 3.0 + 0.25 * v, e.spherical = true;
				e.lifetime = 2.2, e.speck = true, e.tinted = e.cold = true;
				e.size = 0.12 * U (0.6, 1.7), e.alpha = 1.0, e.slowdown = 0.2 * std::min (air, 1.0);
				for (int k = 0; k < 3; k++) e.albedo[k] = 0.45f * st.g.dust[k];
				Emit (scene, G.clods > G.chips ? CLODS : CHIPS, e, share (nClod, f), 120.0);
			}
		}
	}
	// gouges under the hull's points that slide, on pavement dark skid marks
	// (the gear's on bare ground: VVessel::UpdateTracks)
	unsigned now = 0;
	const bool onPaved = st.g.kind == SURFACE_PAVED;
	bool tyres = onPaved && !hull && blow && length (slip) > 15.0;
	if (tyres) st.skidT = simt; // (a wheel's: while it spins up)
	if (onPaved && !hull && simt - st.skidT < 0.35 && length (slip) > 15.0 && air > 0.01) {
		// their smoke, laid along their path
		double sl = length (slip), left = 1.0 - (simt - st.skidT) / 0.35;
		for (DWORD i = 0; i < n; i++) {
			if (!t[i].gear || t[i].J <= 0.0) continue;
			ParticleSystem::Emission e{};
			e.dt = dt, e.vel = gv + slip * 0.12, e.p1 = t[i].pos + up * 0.2, e.p0 = e.p1 - (gv + slip) * dt;
			e.dir = -up, e.v0 = 0.7, e.spread = 0.8;
			e.lifetime = 2.0 * U (0.7, 1.2), e.size = 0.45 * U (0.7, 1.3), e.growth = 1.8, e.alpha = 0.1 + 0.3 * left, e.slowdown = 1.5;
			e.tinted = e.cold = true, e.albedo[0] = e.albedo[1] = e.albedo[2] = 0.7f;
			Emit (scene, SMOKE, e, std::floor (sl * dt / 0.18 + U ()), 3.0 * sl / 0.18);
		}
	}
	if (gt && cam < 3000.0 && ((slide && (onPaved || G.gouge > 0.0)) || (onPaved && !hull && simt - st.skidT < 0.35 && length (slip) > 15.0))) {
		// (each drawn on from where it was: a point is given to the gouge
		// that would have come to it - taken by their order, the points
		// changed places and the gouges went to and fro between them)
		VECTOR3 pp;
		MATRIX3 pr;
		oapiGetGlobalPos (hp, &pp);
		oapiGetRotationMatrix (hp, &pr);
		VECTOR3 step = tmul (pr, hull ? sslip : slip) * dt;
		double reach = 0.6 + 0.35 * length (step);
		int k = 0;
		for (DWORD i = 0; i < n && k < 4; i++) {
			if ((t[i].gear && hull) || t[i].J <= 0.0) continue;
			VECTOR3 lp = tmul (pr, t[i].pos - pp);
			int slot = -1, open = -1;
			double best = reach;
			bool near = false;
			for (int q = 0; q < 4; q++) {
				if (!(st.tracks >> q & 1)) { if (!(now >> q & 1) && open < 0) open = q; }
				else if (!(now >> q & 1)) { double d = length (lp - st.gougeAt[q] - step); if (d < best) best = d, slot = q; }
				if (now >> q & 1 && length (lp - st.gougeAt[q]) < 0.8) near = true; // (one gouge for points side by side)
			}
			if (near) continue;
			if (slot < 0) slot = open;
			if (slot < 0) continue;
			double load = t[i].J / dt / 9.81; // [kg]
			if (onPaved) gt->Skid (hObj, 16 + slot, hp, t[i].pos, t[i].n, t[i].gear ? 0.16 : std::clamp (0.05 * std::cbrt (load), 0.1, 1.0), t[i].gear ? 0.55 : std::clamp (0.045 * std::cbrt (load), 0.4, 0.95));
			else gt->Contact (hObj, 16 + slot, hp, t[i].pos, t[i].n, std::clamp (0.04 * std::cbrt (load), 0.08, 1.2), std::clamp (0.012 * std::cbrt (load) * G.gouge, 0.02, 0.35));
			st.gougeAt[slot] = lp;
			now |= 1u << slot, k++;
		}
	}
	for (int i = 0; i < 4; i++) if (gt && (st.tracks >> i & 1) && !(now >> i & 1)) gt->NoContact (hObj, 16 + i);
	st.tracks = now;
	return true;
}

void GroundStrikes::Update (Scene *scene)
{
	double simt = oapiGetSimTime (), dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
	for (auto it = objs.begin (); it != objs.end (); ) if (std::fabs (simt - it->second.seenT) > 20.0) it = objs.erase (it); else ++it;
	if (dt <= 0.0) return;
	ParticleSystem *sys = scene->Particles ();
	if (!sys || !sys->enabled) { jets.clear (); return; }
	for (size_t i = 0; i < jets.size (); ) {
		Jet &j = jets[i];
		VECTOR3 c, pp;
		oapiEquToGlobal (j.hp, j.lng, j.lat, j.rad, &c);
		oapiGetGlobalPos (j.hp, &pp);
		VECTOR3 up = unit (c - pp);
		double R = oapiGetSize (j.hp), g = GGRAV * oapiGetMass (j.hp) / (R * R), v = length (j.v);
		j.t += dt;
		if (j.t > j.life || (dotp (j.p, up) < 0.0 && dotp (j.v, up) < 0.0)) { jets[i] = jets.back (), jets.pop_back (); continue; }
		j.v = j.v / (1.0 + 0.012 * v * dt) - up * (g * dt);
		j.p += j.v * dt;
		j.acc += v * dt / (0.09 * j.s);
		double left = 1.0 - j.t / j.life;
		if (j.acc >= 1.0) {
			ParticleSystem::Emission e{};
			e.dt = dt, e.vel = oapiGetGroundVector (j.hp, j.lng, j.lat, 3) + j.v * 0.6;
			e.p1 = c + j.p, e.p0 = e.p1 - e.vel * dt;
			e.dir = -up, e.spread = 1.6;
			e.lifetime = 2.8 * U (0.6, 1.2), e.size = 1.3 * j.s * U (0.7, 1.3), e.growth = 2.4 * j.s;
			e.alpha = 0.09 * (0.3 + 0.7 * left), e.slowdown = 2.0;
			e.tinted = e.cold = true;
			for (int k = 0; k < 3; k++) e.albedo[k] = j.col[k];
			Emit (scene, FINE, e, std::min (j.acc, 60.0), 900.0);
			j.acc -= std::floor (j.acc);
		}
		i++;
	}
}

void GroundStrikes::CollectLights (Scene *scene, std::vector<LightSource> &lights)
{
	double simt = oapiGetSimTime (), G = FireballRenderer::NightGain (scene->displayExposure);
	int left = 4;
	for (const auto &o : objs) {
		const State &st = o.second;
		if (st.glowT != simt || st.glow < 0.1) continue;
		LightSource l{};
		double I = 4.0 * st.glow * G * U (0.7, 1.2);
		l.pos = st.glowAt, l.dir = _V(0, 0, 1);
		l.col[0] = (float)I, l.col[1] = (float)(0.55 * I), l.col[2] = (float)(0.2 * I);
		l.range = 6.0 + 16.0 * st.glow;
		l.att[0] = 1.0, l.att[1] = 0.0, l.att[2] = 0.25;
		l.radius = 0.5;
		lights.push_back (l);
		if (!--left) break;
	}
}

void GroundStrikes::DrawParticles (Scene *scene)
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys) return;
	double simt = oapiGetSimTime ();
	for (const Ring &r : ring)
		if (r.sys == sys && simt - r.lastEmit < 1.5 * r.life + 0.1)
			sys->Draw (r, r.tex, r.emissive, scene->FrameSet ());
}

void GroundStrikes::Release (ParticleSystem *sys)
{
	for (Ring &r : ring) if (sys && r.sys == sys) sys->Release (r);
	objs.clear (), jets.clear ();
}
