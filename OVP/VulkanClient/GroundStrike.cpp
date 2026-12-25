// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "GroundStrike.h"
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

bool GroundStrikes::Emit (Scene *scene, int r, ParticleSystem::Emission &e, double n, double rate)
{
	static const PClass CLS[NRING] = { PClass::Dust, PClass::Dust, PClass::Fragment, PClass::Fragment, PClass::Spark, PClass::Puff };
	static const double LIFE[NRING] = { 9.0, 3.0, 3.0, 2.5, 1.2, 2.0 };
	ParticleSystem *sys = scene->Particles ();
	uint32_t k = (uint32_t)n;
	if (!k) return false;
	Ring &q = ring[r];
	if (!q.tex) {
		q.tex = r == SPARKS ? scene->SparkTexture () : r == CLODS || r == CHIPS ? scene->FragmentTexture () : sys->SmokeTexture ();
		q.emissive = r == SPARKS;
	}
	e.cls = CLS[r];
	if (!sys->Reserve (q, rate, LIFE[r], e.cls, rate > 0.0 ? 0.0 : 2.0 * k, q.tex, q.emissive)) return false;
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
		ParticleSystem::Emission e (b);
		const int K = 8;
		for (int i = 0; i < K; i++) {
			double a = TWOPI * (i + U ()) / K;
			VECTOR3 ex = fwd, ey = crossp (up, fwd), d = unit (ex * cos (a) + ey * sin (a) + up * U (0.35, 0.9));
			place (e, at + up * 0.1, gv + slip * 0.3);
			e.dir = -d;
			e.v0 = 5.0 * rs, e.spread = 5.0 * rs, e.lifetime = 7.0;
			e.size = 0.12 + 0.12 * s, e.alpha = 0.6, e.slowdown = 0.0, e.ballistic = true;
			albedo (e, 1.0);
			Emit (scene, FINE, e, 14.0 * s * dust + 1.0, 0.0);
		}
	} else {
		ParticleSystem::Emission e (b);
		double vol = std::min (dust * s, 5.0);
		// (large clouds in the smoke volume, small puffs as sprites)
		bool big = vol > 0.7;
		int K = big ? 6 : 3;
		for (int i = 0; i < K; i++) {
			double a = TWOPI * (i + U ()) / K;
			VECTOR3 h = fwd * cos (a) + crossp (up, fwd) * sin (a);
			place (e, at + h * (0.3 * size * U ()) + up * (0.2 + 0.2 * s), gv + slip * U (0.08, 0.3));
			e.dir = -unit (h + up * U (0.1, 0.6));
			e.v0 = 4.5 * rs * U (0.5, 1.2), e.spread = 4.0 * rs;
			e.lifetime = big ? 5.0 + 1.5 * std::min (s, 4.0) : 1.5 + 1.8 * s;
			e.size = big ? 0.8 + 0.9 * s : 0.3 + 0.8 * s, e.growth = e.size * (big ? 0.45 : 0.9);
			e.alpha = big ? 0.32 : 0.22, e.slowdown = 1.3 * std::min (air, 1.0);
			e.volumetric = big;
			albedo (e, 0.9);
			Emit (scene, big ? DUST : FINE, e, (big ? 5.0 + 5.0 * vol : 2.0 + 5.0 * vol) * std::min (D, 6.0) * 0.5, 0.0);
		}
	}
	// tyre smoke: wheels spun up on a runway
	if (gear && st.g.kind == SURFACE_PAVED && v > 15.0 && !vac) {
		ParticleSystem::Emission e (b);
		place (e, at + up * 0.15, gv + slip * 0.25);
		e.v0 = 0.8, e.spread = 2.0, e.lifetime = 1.6, e.size = 0.5, e.growth = 1.4, e.alpha = 0.3, e.slowdown = 1.5;
		e.albedo[0] = e.albedo[1] = e.albedo[2] = 0.75f;
		Emit (scene, SMOKE, e, 6.0 + std::min (v / 4.0, 20.0), 0.0);
	}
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
			Emit (scene, pass ? CHIPS : CLODS, e, 9.0 * k * std::min (s, 4.0) + U (), 0.0);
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
	if (s > 1.0 && dust > 0.3 && !gear) {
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
			j.s = U (0.3, 0.75) * std::sqrt (s), j.life = U (0.8, 1.6) * rs, j.air = !vac;
			for (int k = 0; k < 3; k++) j.col[k] = 0.8f * st.g.dust[k];
			jets.push_back (j);
		}
	}
	// the earth opened where it struck
	if (s > 1.2 && G.gouge > 0.0 && !gear && scene->Tracks ()) scene->Tracks ()->Scorch (hp, at, up, 0.55 * s + 0.3 * size, 0.03 * s * G.gouge);
	if (Log ()) oapiWriteLogV ("VulkanClient: strike %.3g J (scale %.2f) on kind %d, slip %.1f m/s%s, air %.2f", E, s, st.g.kind, v, gear ? ", gear" : "", air);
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
	if (!blow && !slide) return true;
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
		// sparks: thrown along with the metal, slower than it, in a low fan
		double rs = std::min (1.6e-3 * P, 4500.0) * G.sparks * std::clamp ((v - 3.0) / 10.0, 0.0, 1.0);
		st.accSpark += rs * dt;
		if (st.accSpark >= 1.0) {
			ParticleSystem::Emission e (b);
			e.vel = gv + sslip * 0.6, e.p1 = sat + up * 0.06, e.p0 = e.p1 - (gv + sslip) * dt;
			e.dir = -up, e.v0 = 0.05 * v + 0.8, e.spread = 0.4 * v + 2.0;
			e.lifetime = 0.75, e.size = 0.05, e.alpha = 1.0, e.slowdown = 0.8 * std::min (air, 1.0);
			e.emissive = e.ramp = e.speck = e.spherical = e.bright = true;
			Emit (scene, SPARKS, e, st.accSpark, std::max (rs, 500.0));
			st.accSpark -= std::floor (st.accSpark);
		}
		// its wake of dust: by the way it slides, wider the more it works
		double w = std::clamp (0.25 * std::cbrt (P / 1e4), 0.2, 2.2);
		st.accDust += G.dust * dt * v / (0.35 * w);
		if (st.accDust >= 1.0) {
			ParticleSystem::Emission e (b);
			e.vel = gv + sslip * 0.2, e.p1 = sat + up * (0.3 * w), e.p0 = e.p1 - (gv + sslip) * dt;
			e.dir = air < 0.01 ? -unit (up + fwd * 0.4) : -up;
			e.v0 = air < 0.01 ? 0.12 * v + 1.0 : 1.2 * w, e.spread = 0.12 * v + 1.5;
			e.tinted = e.cold = true, e.ballistic = air < 0.01;
			bool big = w > 0.8 && air > 0.01;
			e.volumetric = big;
			e.lifetime = air < 0.01 ? 4.0 : big ? 6.5 : 2.6;
			e.size = air < 0.01 ? 0.2 : 1.1 * w, e.growth = air < 0.01 ? 0.0 : 0.6 * w;
			e.alpha = big ? 0.3 : 0.2, e.slowdown = 1.6 * std::min (air, 1.0);
			for (int k = 0; k < 3; k++) e.albedo[k] = 0.9f * st.g.dust[k];
			Emit (scene, big ? DUST : FINE, e, st.accDust, 250.0);
			st.accDust -= std::floor (st.accDust);
		}
		// clods torn out of soft ground
		st.accClod += (G.clods + G.chips) * dt * std::min (P / 1.5e4, 90.0);
		if (st.accClod >= 1.0) {
			ParticleSystem::Emission e (b);
			e.vel = gv + sslip * 0.45, e.p1 = sat + up * 0.1, e.p0 = e.p1 - (gv + sslip) * dt;
			e.dir = -up, e.v0 = 1.5 + 0.08 * v, e.spread = 3.0 + 0.3 * v, e.spherical = true;
			e.lifetime = 2.2, e.speck = true, e.tinted = e.cold = true;
			e.size = 0.12 * U (0.6, 1.6), e.alpha = 1.0, e.slowdown = 0.2 * std::min (air, 1.0);
			for (int k = 0; k < 3; k++) e.albedo[k] = 0.45f * st.g.dust[k];
			Emit (scene, G.clods > G.chips ? CLODS : CHIPS, e, st.accClod, 90.0);
			st.accClod -= std::floor (st.accClod);
		}
	}
	// gouges under the hull's points that slide (the gear's: VVessel::UpdateTracks)
	unsigned now = 0;
	if (gt && G.gouge > 0.0 && slide && cam < 3000.0) {
		int k = 0;
		for (DWORD i = 0; i < n && k < 4; i++) {
			if (t[i].gear || t[i].J <= 0.0) continue;
			int slot = (t[i].id >= 0 ? t[i].id : (int)i) & 3;
			if (now >> slot & 1) continue;
			double load = t[i].J / dt / 9.81; // [kg]
			gt->Contact (hObj, 16 + slot, hp, t[i].pos, t[i].n, std::clamp (0.04 * std::cbrt (load), 0.08, 1.2), std::clamp (0.012 * std::cbrt (load) * G.gouge, 0.02, 0.35));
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
		j.v = j.v / (1.0 + (j.air ? 0.012 : 0.0) * v * dt) - up * (g * dt);
		j.p += j.v * dt;
		j.acc += v * dt / (0.16 * j.s);
		double left = 1.0 - j.t / j.life;
		if (j.acc >= 1.0) {
			ParticleSystem::Emission e{};
			e.dt = dt, e.vel = oapiGetGroundVector (j.hp, j.lng, j.lat, 3) + j.v * (j.air ? 0.6 : 1.0);
			e.p1 = c + j.p, e.p0 = e.p1 - e.vel * dt;
			e.dir = -up, e.spread = 1.6;
			e.lifetime = j.air ? 2.6 : 3.0, e.size = 1.5 * j.s, e.growth = j.air ? 1.5 * j.s : 0.0;
			e.alpha = 0.3 * (0.3 + 0.7 * left), e.slowdown = j.air ? 2.0 : 0.0;
			e.tinted = e.cold = true, e.ballistic = !j.air;
			for (int k = 0; k < 3; k++) e.albedo[k] = j.col[k];
			Emit (scene, FINE, e, std::min (j.acc, 60.0), 900.0);
			j.acc -= std::floor (j.acc);
		}
		i++;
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
