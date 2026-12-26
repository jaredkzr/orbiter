// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "CrashBlast.h"
#include "CrashFire.h"
#include "GroundStrike.h"
#include "Fireball.h"
#include "Scene.h"
#include "SurfaceQuery.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {
	const double TWOPI = 6.283185307179586;
	typedef ParticleSystem::Class PClass;
	bool Log ()
	{
		static const bool on = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
		return on;
	}
	/// (ORBITER_VK_FIREBALL_BLAST=0: none of it - testing)
	bool On ()
	{
		static const bool on = !getenv ("ORBITER_VK_FIREBALL_BLAST") || atoi (getenv ("ORBITER_VK_FIREBALL_BLAST"));
		return on;
	}
	struct Rnd {
		std::mt19937 g;
		Rnd (uint32_t s) : g (s) {}
		double operator() (double a = 0.0, double b = 1.0) { return a + (b - a) * (g () / 4294967296.0); }
	};
}

void CrashBlasts::Warm (Scene *scene)
{
	scene->SparkTexture (), scene->FragmentTexture (), scene->FireballTexture (4), scene->FireballTexture (5);
}

void CrashBlasts::Axes (Blast &b, double dt)
{
	VECTOR3 pp, pv;
	oapiGetGlobalPos (b.s.hp, &pp);
	if (b.ground) {
		oapiEquToGlobal (b.s.hp, b.lng, b.lat, b.rad, &b.c);
		b.ez = unit (b.c - pp);
		VECTOR3 e;
		oapiEquToGlobal (b.s.hp, b.lng + 1e-6, b.lat, b.rad, &e);
		e = e - b.c;
		b.ex = unit (e - b.ez * dotp (e, b.ez));
		b.ey = crossp (b.ez, b.ex); // (one handedness or the other: it does not matter here)
		b.cv = oapiGetGroundVector (b.s.hp, b.lng, b.lat, 3);
		return;
	}
	// (in free fall: its pieces fall with it)
	oapiGetGlobalVel (b.s.hp, &pv);
	double r = length (b.rp), mu = GGRAV * oapiGetMass (b.s.hp);
	b.rv -= b.rp * (mu / (r * r * r) * dt);
	b.rp += b.rv * dt;
	b.c = pp + b.rp, b.cv = pv + b.rv;
}

void CrashBlasts::Add (Scene *scene, const Source &s)
{
	if (!On () || !s.hp || s.fuel < 1.0) return;
	if (blasts.size () >= 4) return; // (a chain of them: the first four)
	blasts.emplace_back ();
	Blast &b = blasts.back ();
	b.s = s, b.t0 = oapiGetSimTime ();
	Rnd U (s.seed * 747796405u + 17u);
	VECTOR3 pp, pv;
	oapiGetGlobalPos (s.hp, &pp), oapiGetGlobalVel (s.hp, &pv);
	b.ground = s.air > 1e-3 || s.height < 6.0 * s.R;
	if (b.ground) oapiGlobalToEqu (s.hp, s.pos, &b.lng, &b.lat, &b.rad);
	else {
		b.rp = s.pos - pp, b.rv = s.vel - pv;
		b.ez = unit (b.rp), b.ex = unit (crossp (b.ez, fabs (b.ez.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0))), b.ey = crossp (b.ez, b.ex);
	}
	Axes (b, 0.0);
	b.floor = b.ground && s.height < 1e5 ? -s.height : -1e9;
	bool low = s.height < 0.8 * s.R + 5.0;
	if (low && !s.onWater) vksurf::DustColourGlobal (scene, s.hp, b.c, b.dust);
	// the wreck's motion over the ground: its bits carry some of it on
	VECTOR3 rel = s.vel - b.cv, v0 = _V(dotp (rel, b.ex), dotp (rel, b.ey), dotp (rel, b.ez));
	double sc = cbrt (s.fuel) / 19.0;            // (1: a DG's 7 t)
	double big = std::clamp (sc, 0.25, 2.5);
	bool vac = s.air <= 1e-3;
	double V = std::clamp (30.0 * std::sqrt (big), 12.0, 48.0) * (vac ? 1.3 : 1.0); // [m/s] thrown so fast, about
	int nb = (int)std::clamp (26.0 * std::sqrt (big), 8.0, 40.0);
	for (int i = 0; i < nb; i++) {
		Frag f;
		// (most of them up and out, a third low and far; a few large)
		double a = TWOPI * (i + U ()) / nb * 5.0, el = low ? (U () < 0.35 ? U (0.1, 0.4) : U (0.5, 1.25)) : std::asin (U (-1.0, 1.0));
		double v = V * (0.55 + 1.0 * std::pow (U (), 1.6));
		VECTOR3 d = _V(cos (a) * cos (el), sin (a) * cos (el), sin (el));
		f.v = d * v + v0 * U (0.3, 0.9);
		if (low && f.v.z < 3.0) f.v.z = U (3.0, 8.0);
		f.p = d * (0.3 * s.R * U (0.3, 1.0));
		if (low) f.p.z = std::max (f.p.z, b.floor + 1.0);
		f.s = (0.35 + 0.75 * std::pow (U (), 3.0)) * std::pow (big, 0.4);
		f.k = U (0.004, 0.014) * std::min (s.air, 1.0) / std::max (f.s, 0.3) * 0.4;
		f.burn = vac ? U (1.0, 2.6) : U (1.3, 3.6) * (0.4 + 0.6 * s.burn);
		b.frags.push_back (f);
	}
	if (low) {
		int nc = (int)std::clamp ((s.onWater ? 28.0 : 18.0) * std::sqrt (big), 6.0, 32.0);
		for (int i = 0; i < nc; i++) {
			Frag f;
			f.kind = s.onWater ? JET : CLOD;
			double a = TWOPI * (i + U ()) / nc, el = U (0.45, 1.3);
			double v = V * U (0.5, 1.05) * (s.onWater ? 1.05 : 0.8);
			VECTOR3 d = _V(cos (a) * cos (el), sin (a) * cos (el), sin (el));
			f.v = d * v + v0 * 0.25;
			f.p = _V(d.x, d.y, 0.0) * (0.35 * s.R * U (0.5, 1.2));
			f.p.z = b.floor + 0.5;
			f.s = U (0.5, 1.1) * std::pow (big, 0.5) * (s.onWater ? 1.6 : 1.0);
			f.k = 0.006 * std::min (s.air, 1.0);
			f.burn = 3.0;
			b.frags.push_back (f);
		}
	}
	// tanks going up after it (what burns on needs air; in a vacuum the burst is all)
	if (s.burn > 0.05 && s.fuel > 300.0) {
		int np = s.fuel > 20e3 ? 5 : s.fuel > 2e3 ? 3 : 1;
		double t = 0.0;
		for (int i = 0; i < np; i++) {
			Pop p;
			t += U (0.35, 0.8) * (1.0 + 0.4 * i); // (two at once at most: each lasts about a second)
			p.t = 0.25 + t;
			p.R = s.R * U (0.2, 0.34), p.tf = std::max (s.tf * 0.42, 0.4);
			if (low && !(i & 1)) {
				double a = TWOPI * U (), r = s.R * U (0.7, 1.25);
				p.p = _V(r * cos (a), r * sin (a), b.floor + 0.3 * p.R);
			} else p.frag = (int)(U () * (nb - 0.01));
			p.id = 0x40000000u | ((s.seed + (uint32_t)i * 7919u) & 0x3fffffffu);
			b.pops.push_back (p);
		}
	}
	if (Log ()) oapiWriteLogV ("VulkanClient: blast: %.0f kg, R %.0f m, %.0f m up, air %.2f: %d fragments, %d thrown up, %d tanks (%s)", s.fuel, s.R, s.height, s.air,
		nb, (int)b.frags.size () - nb, (int)b.pops.size (), b.ground ? "over the ground" : "free fall");
}

void CrashBlasts::Sparks (Scene *scene, Blast &b, const VECTOR3 &p, const VECTOR3 &v, double R, double k, double dt)
{
	// thrown from a shell about the burst, outward, in directions evenly
	// spread (their own colours cooling: white, orange, red), bouncing off
	// what they strike (particle_update.glsl)
	ParticleSystem *sys = scene->Particles ();
	if (!b.sparks.tex) b.sparks.tex = scene->SparkTexture (), b.sparks.emissive = true;
	double air = std::min (b.s.air, 1.0);
	static const struct { double v, n, life, size, drag; } T[3] = {
		{ 2.3, 44.0, 0.9, 0.13, 1.4 }, { 1.2, 40.0, 1.9, 0.16, 0.5 }, { 0.8, 12.0, 2.8, 0.3, 0.18 } };
	const int K = 24;
	double tot = 0.0;
	for (auto &q : T) tot += q.n * K * k;
	if (!sys->Reserve (b.sparks, 0.0, 2.6, PClass::Spark, 1.3 * tot, b.sparks.tex, true)) return;
	bool low = b.floor > -1e8 && p.z - b.floor < R;
	double spd = std::clamp (2.0 * R, 14.0, 90.0);
	for (int i = 0; i < K; i++) {
		double z = 1.0 - (i + 0.5) * 2.0 / K, a = i * 2.39996323;
		if (low) z = 0.05 + 0.93 * fabs (z);
		double q = std::sqrt (std::max (1.0 - z * z, 0.0));
		VECTOR3 d = b.Dir (_V(q * cos (a), q * sin (a), z));
		for (int j = 0; j < 3; j++) {
			ParticleSystem::Emission e{};
			e.vel = b.cv + b.Dir (v), e.dt = dt, e.dir = -d;
			e.p1 = b.At (p) + d * (0.3 * R), e.p0 = e.p1 - e.vel * dt;
			e.v0 = T[j].v * spd * 0.65, e.spread = 0.9 * e.v0;
			e.lifetime = T[j].life * (air > 0.0 ? 1.0 : 1.3);
			e.size = T[j].size * std::clamp (R / 25.0, 0.5, 1.6), e.growth = 0.0;
			e.alpha = 1.0, e.slowdown = T[j].drag * air;
			e.emissive = e.ramp = e.speck = e.spherical = e.bright = true;
			e.cls = PClass::Spark;
			sys->Emit (b.sparks, e, (uint32_t)std::max (1.0, T[j].n * k));
		}
	}
}

void CrashBlasts::Burst (Scene *scene, Blast &b, double dt)
{
	ParticleSystem *sys = scene->Particles ();
	double big = std::clamp (cbrt (b.s.fuel) / 19.0, 0.25, 2.5);
	Sparks (scene, b, _V(0, 0, 0), _V(0, 0, 0), b.s.R, std::clamp (big, 0.3, 1.6), dt);
	if (b.floor < -1e8 || b.s.height > 0.8 * b.s.R + 5.0 || b.s.onWater) return;
	// bits of the ground thrown up with it
	if (!b.clods.tex) b.clods.tex = scene->FragmentTexture ();
	const int K = 12;
	if (b.s.air <= 1e-3) {
		// no air: the dust it blows off the ground, in sheets of grains on
		// their arcs, a curtain round it that comes down all at once
		const uint32_t ng = (uint32_t)(3000.0 * std::min (big, 1.5));
		if (!b.earth.tex) b.earth.tex = sys->SmokeTexture ();
		if (sys->Reserve (b.earth, 0.0, 20.0, PClass::Dust, 1.1 * ng * K, b.earth.tex, false))
			for (int i = 0; i < K; i++) {
				double a = TWOPI * (i + 0.5) / K, el = 0.78 + 0.08 * std::sin (2.4 * i + b.s.seed % 7);
				VECTOR3 h = b.Dir (_V(cos (a), sin (a), 0.0));
				ParticleSystem::Emission e{};
				e.vel = b.cv, e.dt = dt, e.dir = -b.ez;
				e.p1 = b.At (_V(0, 0, b.floor + 0.1)) + h * (0.2 * b.s.R * (0.7 + 0.6 * ((i * 5) % 3) / 2.0)), e.p0 = e.p1 - e.vel * dt;
				e.fan = h * cos (el), e.fanHalf = 0.34;
				e.v0 = 10.5 * std::sqrt (big) * (0.85 + 0.3 * ((i * 5) % 7) / 6.0), e.spread = 0.04 * e.v0;
				GroundStrikes::Grains (e, e.v0 * sin (el), b.s.g);
				for (int k = 0; k < 3; k++) e.albedo[k] = b.dust[k];
				e.soft = true, e.cls = PClass::Dust;
				sys->Emit (b.earth, e, ng);
			}
	}
	uint32_t n = (uint32_t)(28.0 * std::min (big, 1.5));
	if (!sys->Reserve (b.clods, 0.0, 3.5, PClass::Fragment, 1.3 * n * K, b.clods.tex, false)) return;
	for (int i = 0; i < K; i++) {
		double a = TWOPI * (i + 0.5) / K, el = 0.7 + 0.45 * ((i * 5) % 3) / 2.0;
		VECTOR3 h = b.Dir (_V(cos (a), sin (a), 0.0)), d = h * cos (el) + b.ez * sin (el);
		ParticleSystem::Emission e{};
		e.vel = b.cv, e.dt = dt, e.dir = -d;
		e.p1 = b.At (_V(0, 0, b.floor + 0.6)) + h * (0.4 * b.s.R), e.p0 = e.p1 - e.vel * dt;
		e.v0 = 24.0 * std::sqrt (big), e.spread = 26.0 * std::sqrt (big);
		e.lifetime = 3.5;
		e.size = 0.22 + 0.14 * (i % 3), e.growth = 0.0;
		e.alpha = 1.0, e.slowdown = 0.12 * std::min (b.s.air, 1.0);
		e.speck = e.spherical = e.tinted = e.cold = true;
		for (int k = 0; k < 3; k++) e.albedo[k] = 0.45f * b.dust[k];
		e.cls = PClass::Fragment;
		sys->Emit (b.clods, e, n);
	}
}

void CrashBlasts::Move (Scene *scene, Blast &b, Frag &f, double dt)
{
	if (f.rest) return;
	// (small steps: a slow frame, the flight still an arc)
	int n = std::clamp ((int)std::ceil (dt / 0.02), 1, 10);
	double h = dt / n, g = b.ground ? b.s.g : 0.0;
	for (int i = 0; i < n; i++) {
		double v = length (f.v);
		f.v = f.v / (1.0 + f.k * v * h);
		f.v.z -= g * h;
		f.p += f.v * h;
	}
	if (b.floor < -1e8 || f.p.z > b.floor + 25.0 || f.v.z > 0.0) return;
	// the ground where it is
	double lng, lat, rad;
	oapiGlobalToEqu (b.s.hp, b.At (f.p), &lng, &lat, &rad);
	vksurf::Point pt = vksurf::Query (scene, b.s.hp, lng, lat);
	double z = rad - oapiGetSize (b.s.hp) - (pt.IsWater () ? 0.0 : pt.elev);
	if (z > 0.1) return;
	f.p.z -= z - 0.1;
	if (pt.IsWater () || f.kind != BURNING) { f.rest = true, f.burn = 0.0; return; } // (into the sea: out)
	ParticleSystem *sys = scene->Particles ();
	double hit = -f.v.z;
	if (hit > 6.0) {
		// a burst of sparks where it strikes
		if (!b.sparks.tex) b.sparks.tex = scene->SparkTexture (), b.sparks.emissive = true;
		uint32_t ns = (uint32_t)std::min (1.2 * hit, 26.0);
		if (sys->Reserve (b.sparks, 0.0, 1.0, PClass::Spark, 0.0, b.sparks.tex, true)) {
			ParticleSystem::Emission e{};
			e.vel = b.cv + b.Dir (_V(f.v.x, f.v.y, 0.0) * 0.5), e.dt = dt, e.dir = -b.ez;
			e.p1 = b.At (f.p) + b.ez * 0.2, e.p0 = e.p1 - e.vel * dt;
			e.v0 = 0.3 * hit, e.spread = 1.1 * hit, e.lifetime = 0.8;
			e.size = 0.08, e.alpha = 1.0, e.slowdown = 0.8 * std::min (b.s.air, 1.0);
			e.emissive = e.ramp = e.speck = e.spherical = e.bright = true;
			e.cls = PClass::Spark;
			sys->Emit (b.sparks, e, ns);
		}
	}
	f.v.x *= 0.55, f.v.y *= 0.55, f.v.z = 0.32 * hit;
	if (f.v.z < 1.2) f.rest = true, f.v = _V(0, 0, 0);
}

void CrashBlasts::Trail (Scene *scene, Blast &b, Frag &f, double dt)
{
	ParticleSystem *sys = scene->Particles ();
	double left = std::min (1.0, (f.burn - b.t) / 0.7), v = length (f.v);
	f.heat = 0.0f;
	if (left <= 0.0) return;
	ParticleSystem::Emission e{};
	e.vel = b.cv + b.Dir (f.v), e.dt = dt;
	e.p1 = b.At (f.p), e.p0 = e.p1 - e.vel * dt;
	bool vac = b.s.air <= 1e-3;
	double air = std::min (b.s.air, 1.0);
	if (f.kind == BURNING) {
		f.heat = (float)left;
		// its flame: tongues streaming off behind it
		if (!b.flames.tex) b.flames.tex = scene->FireballTexture (4), b.flames.emissive = true;
		f.accF += (vac ? 60.0 : 50.0 + 2.2 * v / f.s) * left * dt;
		uint32_t n = (uint32_t)std::min (f.accF, 60.0);
		f.accF -= (uint32_t)f.accF;
		if (n && sys->Reserve (b.flames, 26.0 * 140.0, 0.45, PClass::Fire, 0.0, b.flames.tex, true)) {
			ParticleSystem::Emission q (e);
			q.dir = v > 1.0 ? b.Dir (f.v / v) : -b.ez;
			q.v0 = vac ? 0.0 : 1.0, q.spread = vac ? 0.6 : 2.0;
			q.lifetime = vac ? 0.16 : std::clamp (5.0 * f.s / std::max (v, 1.0), 0.16, 0.42);
			q.size = 1.0 * f.s * (0.5 + 0.5 * left), q.growth = vac ? 0.0 : 0.9 * f.s;
			q.alpha = 0.75 * left, q.slowdown = 3.0 * air;
			q.emissive = q.ramp = q.erode = true;
			q.streak = vac ? -1.0f : (float)std::clamp (1.2 * f.s / std::max (v, 2.0), 0.02, 0.3);
			q.cls = PClass::Fire;
			sys->Emit (b.flames, q, n);
		}
		if (vac || f.rest) return; // (lying: the wreck's fires smoke for it)
		// its smoke: puffs close behind each other, thin, spreading
		if (!b.smoke.tex) b.smoke.tex = sys->SmokeTexture ();
		double ds = 0.4 * f.s;
		f.accS += v * dt / ds;
		n = (uint32_t)std::min (f.accS, 40.0);
		f.accS -= (uint32_t)f.accS;
		if (n && sys->Reserve (b.smoke, 26.0 * 70.0, 2.6, PClass::WreckSmoke, 0.0, b.smoke.tex, false)) {
			ParticleSystem::Emission q (e);
			q.dir = -b.ez, q.v0 = 0.3, q.spread = 1.0;
			q.lifetime = 2.6;
			q.size = 1.5 * f.s, q.growth = 1.1 * f.s;
			q.alpha = 0.42 * (0.4 + 0.6 * left), q.slowdown = 4.0 * air;
			q.tinted = true;
			q.albedo[0] = 0.1f, q.albedo[1] = 0.095f, q.albedo[2] = 0.09f;
			q.cls = PClass::WreckSmoke;
			sys->Emit (b.smoke, q, n);
		}
		return;
	}
	// a clod trailing dust, a jet of water its spray: thick at first, less as it goes
	bool jet = f.kind == JET;
	if (vac && !jet) return; // (no air to draw its dust off it)
	Ring &r = jet ? b.spray : b.earth;
	if (!r.tex) r.tex = sys->SmokeTexture ();
	double fade = std::exp (-b.t / (jet ? 0.75 : 0.55));
	if (fade < (jet ? 0.22 : 0.06) || f.rest) return;
	f.accS += v * dt / (0.14 * f.s);
	uint32_t n = (uint32_t)std::min (f.accS, 90.0);
	f.accS -= (uint32_t)f.accS;
	if (!n || !sys->Reserve (r, 20.0 * 130.0, jet ? 1.6 : 2.4, jet ? PClass::Spray : PClass::Dust, 0.0, r.tex, false)) return;
	e.dir = -b.ez, e.v0 = 0.0, e.spread = jet ? 3.5 : 2.0;
	e.lifetime = jet ? 1.6 : 2.4;
	e.size = (jet ? 2.0 : 1.7) * f.s * (jet ? 1.0 : 1.0 + 0.4 * std::sin (37.0 * b.t + 5.1 * f.s + 911.0 * f.s * f.s)), e.growth = (jet ? 2.6 : 2.6) * f.s;
	e.alpha = (jet ? 0.6 : 0.075) * std::min (1.0, 0.25 + fade), e.slowdown = (jet ? 0.6 : 1.8) * air;
	e.tinted = e.cold = true, e.ballistic = jet;
	if (jet) e.albedo[0] = 0.9f, e.albedo[1] = 0.93f, e.albedo[2] = 0.96f, e.cls = PClass::Spray;
	else {
		for (int k = 0; k < 3; k++) e.albedo[k] = 0.8f * b.dust[k];
		e.cls = PClass::Dust;
		e.soft = true;
	}
	sys->Emit (r, e, n);
}

void CrashBlasts::Update (Scene *scene)
{
	ParticleSystem *sys = scene->Particles ();
	double simt = oapiGetSimTime (), dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
	for (auto it = blasts.begin (); it != blasts.end (); ) {
		Blast &b = *it;
		b.t = simt - b.t0;
		if (b.t < -0.5 || b.t > 14.0) { // (over; or the replay went back before it)
			if (sys) for (Ring *r : { &b.sparks, &b.flames, &b.smoke, &b.earth, &b.clods, &b.spray, &b.embers }) if (r->sys == sys) sys->Release (*r);
			it = blasts.erase (it);
			continue;
		}
		++it;
		if (dt <= 0.0) { Axes (b, 0.0); continue; }
		Axes (b, b.burst ? dt : 0.0);
		if (!sys || !sys->enabled || length (b.c - scene->CameraPos ()) > 50e3) { b.burst = true; continue; }
		if (!b.burst) b.burst = true, Burst (scene, b, dt);
		for (Frag &f : b.frags) Move (scene, b, f, dt), Trail (scene, b, f, dt);
		// the tanks
		FireballRenderer *fr = scene->Fireballs ();
		for (Pop &p : b.pops) {
			double tp = b.t - p.t;
			if (tp < 0.0) continue;
			if (!p.done) {
				p.done = true;
				VECTOR3 v = _V(0, 0, 0);
				if (p.frag >= 0) p.p = b.frags[p.frag].p, v = b.frags[p.frag].v * 0.4;
				Sparks (scene, b, p.p, v, p.R, 0.35, dt);
				if (Log ()) oapiWriteLogV ("VulkanClient: stage blast at +%.2f s: a tank goes up (R %.1f m, %.0f m up)", b.t, p.R, b.floor > -1e8 ? p.p.z - b.floor : 0.0);
			}
			double u = tp / p.tf;
			if (u > p.End ()) { p.volume = false; continue; }
			// (its soot stays in the air: left behind by what falls on, carried off by the wind)
			if (u > 0.5) {
				VECTOR3 g = b.At (p.p), up = b.ez;
				double lng, lat, rad;
				oapiGlobalToEqu (b.s.hp, g, &lng, &lat, &rad);
				VECTOR3 air = oapiGetGroundVector (b.s.hp, lng, lat, 3) + CrashFires::Wind (b.s.hp, g) - b.cv;
				p.p += _V(dotp (air, b.ex), dotp (air, b.ey), dotp (air, up)) * ((1.0 - std::exp (-(u - 0.5) * p.tf / 1.5)) * dt);
			}
			p.rise += FireballRenderer::Rise (u, p.R, b.s.g) * dt;
			p.volume = fr && fr->WantsVolume (p.id, p.R, length (b.At (p.p) - scene->CameraPos ()));
		}
		// embers carried up by its hot air, going out one by one
		double k = b.s.burn * std::clamp ((b.t - 0.25 * b.s.tf) / b.s.tf, 0.0, 1.0) * std::clamp ((9.0 - b.t) / 5.0, 0.0, 1.0);
		if (k > 0.01 && b.s.height < 3.0 * b.s.R) {
			if (!b.embers.tex) b.embers.tex = scene->SparkTexture (), b.embers.emissive = true;
			double rate = std::clamp (9.0 * b.s.R, 40.0, 600.0);
			b.embers.accum += rate * k * dt;
			uint32_t n = (uint32_t)b.embers.accum;
			b.embers.accum -= n;
			if (n && sys->Reserve (b.embers, rate, 3.6, PClass::Spark, 0.0, b.embers.tex, true)) {
				Rnd U (b.s.seed ^ (uint32_t)(simt * 1000.0));
				for (uint32_t i = 0; i < std::min (n, 6u); i++) {
					double a = TWOPI * U (), r = 0.9 * b.s.R * std::sqrt (U ());
					ParticleSystem::Emission e{};
					e.vel = b.cv, e.dt = dt, e.dir = -b.ez;
					e.p1 = b.At (_V(r * cos (a), r * sin (a), std::max (b.floor, -0.5 * b.s.R) + U (0.05, 0.8) * b.s.R)), e.p0 = e.p1 - e.vel * dt;
					e.v0 = 7.0, e.spread = 9.0;
					e.lifetime = 3.6;
					e.size = 0.1, e.growth = 0.0;
					e.alpha = 1.0, e.slowdown = 0.7;
					e.emissive = e.ramp = e.speck = e.spherical = e.bright = e.floats = true;
					e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.7f, e.albedo[2] = 0.4f;
					e.cls = PClass::Spark;
					uint32_t m = n / 6 + (i < n % 6 ? 1 : 0);
					sys->Emit (b.embers, e, m);
				}
			}
		}
	}
}

void CrashBlasts::CollectLights (Scene *scene, std::vector<LightSource> &lights)
{
	double simt = oapiGetSimTime (), G = FireballRenderer::NightGain (scene->displayExposure);
	auto add = [&](const VECTOR3 &pos, double I, double g, double bl, double range, double radius) {
		LightSource l{};
		l.pos = pos, l.dir = _V(0, 0, 1);
		l.col[0] = (float)(I * G), l.col[1] = (float)(I * G * g), l.col[2] = (float)(I * G * bl);
		l.range = range;
		l.att[0] = 1.0, l.att[1] = 0.0, l.att[2] = 1.0 / std::max (range * range * 0.01, 1.0);
		l.radius = radius;
		lights.push_back (l);
	};
	for (const Blast &b : blasts) {
		for (const Pop &p : b.pops) {
			double u = (b.t - p.t) / p.tf;
			if (u < 0.0 || u > 1.3) continue;
			double k = 9.0 * std::exp (-12.0 * u) + 6.0 * std::pow (1.0 - u / 1.3, 1.5);
			add (b.At (p.p) + b.ez * (p.rise + 0.5 * p.R), k, 0.55, 0.2, 12.0 * p.R, 0.4 * p.R);
		}
		// the largest of the fragments still burning
		int left = 6;
		for (const Frag &f : b.frags) {
			if (f.kind != BURNING || f.heat <= 0.05f || f.s < 0.45) continue;
			double fl = 0.8 + 0.2 * std::sin (simt * 31.0 + f.k * 9e3);
			add (b.At (f.p) + b.ez * 0.3, 1.6 * f.heat * fl, 0.5, 0.17, 16.0 * f.s + 4.0, 0.0);
			if (!--left) break;
		}
	}
}

void CrashBlasts::CollectFireballs (Scene *scene, FireballRenderer &fr)
{
	if (fr.frame == ballsFrame) return;
	ballsFrame = fr.frame;
	double simt = oapiGetSimTime ();
	for (Blast &b : blasts)
		for (Pop &p : b.pops) {
			double t = simt - b.t0 - p.t, u = t / p.tf;
			if (!p.volume || t < 0.0 || u > p.End ()) continue;
			FireballRenderer::Ball q;
			q.owner = p.id;
			double r = FireballRenderer::Radius (u, p.R, p.rise);
			q.centre = scene->ViewPos (b.At (p.p) + b.ez * p.rise);
			q.up = scene->ViewDir (b.ez), q.axis = scene->ViewDir (b.ex);
			q.r = r, q.R = p.R, q.t = t, q.tf = p.tf, q.g = b.s.g;
			q.lift = FireballRenderer::Lift (u), q.roll = FireballRenderer::RingTurn (u, p.tf, p.R, b.s.g);
			q.end = p.End (), q.loose = b.s.height > 5.0 * b.s.R;
			double h = b.floor - p.p.z - p.rise;
			q.ground = b.floor > -1e8 && h > -4.0 * r ? h : -1e9;
			q.seed = p.id * 2654435761u;
			if (scene->Fires ()) { // (its soot lit by the spill's fire beside it)
				VECTOR3 at;
				q.below = scene->Fires ()->Below (b.At (p.p), 4.0 * b.s.R, at, q.belowR);
				if (q.below > 0.0) q.belowPos = scene->ViewPos (at);
			}
			fr.Add (q);
		}
}

void CrashBlasts::DrawParticles (Scene *scene)
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys) return;
	double simt = oapiGetSimTime ();
	for (const Blast &b : blasts)
		for (const Ring *r : { &b.earth, &b.spray, &b.smoke, &b.clods, &b.flames, &b.sparks, &b.embers })
			if (r->sys == sys && simt - r->lastEmit < 1.5 * r->life + 0.1)
				sys->Draw (*r, r->tex, r->emissive, scene->FrameSet ());
}

void CrashBlasts::Release (ParticleSystem *sys)
{
	for (Blast &b : blasts)
		for (Ring *r : { &b.sparks, &b.flames, &b.smoke, &b.earth, &b.clods, &b.spray, &b.embers })
			if (sys && r->sys == sys) sys->Release (*r);
	blasts.clear ();
}
