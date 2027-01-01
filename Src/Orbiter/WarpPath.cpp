// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The way of a warp drive (see WarpPath.h)

#include "WarpPath.h"
#include <algorithm>
#include <cmath>

namespace warppath {

	namespace {
		const double PI_ = 3.14159265358979323846;
		const double STEP = 0.1;         // [s] of a stretch: some 1% of the distance to the nearest body

		double Ease (double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

		Vector Across (const Vector &n)  // some unit vector across n
		{
			const Vector a = std::fabs (n.y) < 0.9 ? Vector (0, 1, 0) : Vector (1, 0, 0);
			return crossp (n, a).unit ();
		}

		double Clear (const Body &b, const Vector &goal)
		{
			// (a goal within the sphere, as a moon's close to its planet: a smaller one, but never into the body, its air or its rings)
			return std::max (std::min (b.clear > 0.0 ? b.clear : CLEAR * b.radius, 0.85 * goal.dist (b.pos)), b.Keep ());
		}
	}

	double Speed (const Vector &x, const std::vector<Body> &bodies)
	{
		double sum = 0.0;
		for (const Body &b : bodies) {
			const double d = std::max (x.dist (b.pos), 0.5 * b.radius);
			sum += 1.0 / (d * d * d);
		}
		return sum > 0.0 ? RATE / std::cbrt (sum) : 0.0;
	}

	Vector Course (const Vector &x, const Vector &goal, const std::vector<Body> &bodies)
	{
		Vector dir ((goal - x).unit ());
		const double far_ = goal.dist (x);
		// (the nearest in its own measure last: its word counts)
		struct Near { const Body *b; double d, rc; };
		std::vector<Near> near_;
		for (const Body &b : bodies) {
			const double d = x.dist (b.pos), rc = Clear (b, goal);
			if (d > 0.0 && rc > b.radius) near_.push_back ({ &b, d, rc });
		}
		std::sort (near_.begin (), near_.end (), [](const Near &a, const Near &b) { return a.d / a.rc > b.d / b.rc; });
		for (const Near &n : near_) {
			const Vector up ((x - n.b->pos) / n.d);
			// the largest angle from straight up: outside the sphere along its tangent; within it less and
			// less, straight up at the surface
			double most;
			if (n.d >= n.rc) {
				// (the goal this side of the sphere: nothing in the way)
				const double along = std::clamp (dotp (n.b->pos - x, dir), 0.0, far_);
				if ((x + dir * along).dist (n.b->pos) >= n.rc * (1.0 - 1e-9)) continue;
				most = PI_ - std::asin (std::min (1.0, n.rc / n.d));
			} else {
				const double f = std::clamp ((n.d - n.b->radius) / (n.rc - n.b->radius), 0.0, 1.0);
				most = 0.25 * PI_ * f * f * (3.0 - f);
			}
			const double c = std::clamp (dotp (dir, up), -1.0, 1.0);
			if (std::acos (c) <= most) continue;
			Vector side (dir - up * c);
			side = side.length () > 1e-6 ? side.unit () : Across (up);
			dir = up * std::cos (most) + side * std::sin (most);
		}
		return dir;
	}

	double Carry (State &s, const Vector &vel, const std::vector<Body> &bodies0, size_t goalBody, const Vector &goalOfs, double dt)
	{
		if (s.there || goalBody >= bodies0.size ()) return 0.0;
		std::vector<Body> bodies (bodies0);
		double used = 0.0;
		while (used < dt && !s.there) {
			const double h = std::min (STEP, dt - used);
			for (size_t i = 0; i < bodies.size (); i++) bodies[i].pos = bodies0[i].pos + bodies0[i].vel * (used + 0.5 * h);
			const Vector goal (bodies[goalBody].pos + goalOfs);
			auto rate = [&](const Vector &x, double t, Vector &dir) {
				dir = Course (x, goal, bodies);
				// (towards the goal: slower over the last of the way, some of it left to the end)
				const double v = Speed (x, bodies), d = goal.dist (x);
				return std::min (v, d / EASE_OUT + 0.02 * v) * Ease (t / EASE_IN + 0.02);
			};
			Vector d1, d2;
			const double v1 = rate (s.pos, s.t, d1);
			const double v2 = rate (s.pos + d1 * (0.5 * h * v1), s.t + 0.5 * h, d2);
			const double left = goal.dist (s.pos);
			s.speed = v2, s.dir = d2;
			// (its own velocity on top; near the goal the goal's, or it would be left behind by it)
			const double w = Ease (left / (10.0 * goalOfs.length ()));
			const Vector own (vel * w + bodies0[goalBody].vel * (1.0 - w));
			double f = 1.0;
			if (left <= v2 * h) f = left / (v2 * h), s.there = true;
			s.pos = s.there ? bodies0[goalBody].pos + bodies0[goalBody].vel * (used + f * h) + goalOfs : s.pos + d2 * (v2 * h) + own * h;
			s.t += f * h, used += f * h;
		}
		return used;
	}

	Trip Ahead (const State &s0, const Vector &vel, const std::vector<Body> &bodies0, size_t goalBody, const Vector &goalOfs, double most)
	{
		Trip r;
		State s (s0);
		std::vector<Body> bodies (bodies0);
		const double h = PATH_STEP;
		r.path.push_back (s.pos);
		while (r.time < most && !s.there) {
			const double dt = Carry (s, vel, bodies, goalBody, goalOfs, h);
			if (!(dt > 0.0)) break;
			r.time += dt, r.length += s.speed * dt, r.top = std::max (r.top, s.speed);
			for (size_t i = 0; i < bodies.size (); i++) bodies[i].pos = bodies0[i].pos + bodies0[i].vel * r.time;
			r.path.push_back (s.pos);
		}
		r.ok = s.there;
		return r;
	}

	// ===================================================================

	double PassHeight (double radius, double airTop)
	{
		return std::max ({ 0.05 * radius, 1.2 * airTop, 2e4 });
	}

	double ArrivalBurn (double vFar, double mu, double rp)
	{
		return std::sqrt (vFar * vFar + 2.0 * mu / rp) - std::sqrt (mu / rp);
	}

	namespace {
		// From distance r inwards at speed w about mu with its lowest point at rp: the time to it, < 0: none such
		double TimeDown (double r, double w, double mu, double rp, double &h)
		{
			const double e2 = w * w - 2.0 * mu / r;          // twice the energy
			const double h2 = rp * rp * (e2 + 2.0 * mu / rp);
			if (!(h2 > 0.0) || h2 > r * r * w * w) return -1.0;
			h = std::sqrt (h2);
			// dt = dq / vr; q = rp + (r - rp) sin^2 a takes the poles at both ends out (the far one: the
			// highest point of an ellipse), the midpoint rule keeps off them
			const int N = 200;
			double sum = 0.0;
			for (int i = 0; i < N; i++) {
				const double a = (i + 0.5) * 0.5 * PI_ / N, sn = std::sin (a), q = rp + (r - rp) * sn * sn;
				// vr^2 = e2 + 2 mu/q - h2/q^2 = (q - rp) (e2 (q + rp) + 2 mu) / q^2
				sum += q * std::cos (a) / std::sqrt (std::max (e2 * (q + rp) + 2.0 * mu, 1e-300));
			}
			return 2.0 * std::sqrt (r - rp) * sum * 0.5 * PI_ / N;
		}
	}

	bool DropPoint (const Vector &w, double mu, double rp, double rMin, double lead, const Vector &normal, Vector &at, double &to)
	{
		const double v = w.length ();
		if (!(v > 0.0) || !(rp > 0.0)) return false;
		double h = 0.0, r0 = std::max (rMin, 1.05 * rp), r1 = r0;
		auto good = [&](double r) { const double t = TimeDown (r, v, mu, rp, h); return t >= lead; };
		if (!good (r1)) {
			int i = 0;
			for (; i < 80 && !good (r1); i++) r0 = r1, r1 *= 1.5;
			if (i == 80) return false;
			for (i = 0; i < 60; i++) { const double m = 0.5 * (r0 + r1); (good (m) ? r1 : r0) = m; }
		}
		to = TimeDown (r1, v, mu, rp, h);
		// place x velocity = h n, n across the velocity: the part across it is (w x n) h / w^2
		const Vector u (w / v);
		Vector n (normal - u * dotp (normal, u));
		n = n.length () > 1e-3 ? n.unit () : Across (u);
		const double b = h / v;
		at = crossp (u, n) * b - u * std::sqrt (std::max (r1 * r1 - b * b, 0.0));
		return true;
	}

	Pass Coast (Vector x, Vector v, double t, const std::vector<Source> &src, size_t by, double longest)
	{
		auto acc = [&](const Vector &p, double tt, double &scale) {
			Vector a;
			scale = 1e300;
			for (const Source &s : src) {
				const Vector d (s.pos (tt) - p);
				const double r = std::max (d.length (), 1.0);
				a += d * (s.mu / (r * r * r));
				scale = std::min (scale, std::sqrt (r * r * r / s.mu));
			}
			return a;
		};
		// (the body's velocity: from its places)
		auto rel = [&](const Vector &p, const Vector &q, double tt, Vector &rr, Vector &rv) {
			rr = p - src[by].pos (tt), rv = q - (src[by].pos (tt + 1.0) - src[by].pos (tt - 1.0)) * 0.5;
		};
		const double end = t + longest;
		Vector r0, w0, r1, w1;
		rel (x, v, t, r0, w0);
		Pass best { r0, w0, t };
		while (t < end) {
			double sc, dum;
			const Vector a1 (acc (x, t, sc));
			const double h = std::min ({ 0.05 * sc, 0.1 * std::max (r0.length () / std::max (w0.length (), 1.0), 0.5), end - t });
			const Vector v2 (v + a1 * (0.5 * h)), a2 (acc (x + v * (0.5 * h), t + 0.5 * h, dum));
			const Vector v3 (v + a2 * (0.5 * h)), a3 (acc (x + v2 * (0.5 * h), t + 0.5 * h, dum));
			const Vector v4 (v + a3 * h), a4 (acc (x + v3 * h, t + h, dum));
			const Vector x1 (x + (v + v2 * 2.0 + v3 * 2.0 + v4) * (h / 6.0)), q1 (v + (a1 + a2 * 2.0 + a3 * 2.0 + a4) * (h / 6.0));
			rel (x1, q1, t + h, r1, w1);
			const double s0 = dotp (r0, w0), s1 = dotp (r1, w1);
			if (s0 < 0.0 && s1 >= 0.0) {
				// within this step: Hermite between its ends, to where the distance is least
				double lo = 0.0, hi = 1.0;
				Vector p, q;
				for (int i = 0; i < 50; i++) {
					const double f = 0.5 * (lo + hi), f2 = f * f, f3 = f2 * f;
					p = r0 * (2 * f3 - 3 * f2 + 1) + w0 * ((f3 - 2 * f2 + f) * h) + r1 * (3 * f2 - 2 * f3) + w1 * ((f3 - f2) * h);
					q = (r0 * (6 * f2 - 6 * f) + r1 * (6 * f - 6 * f2)) / h + w0 * (3 * f2 - 4 * f + 1) + w1 * (3 * f2 - 2 * f);
					(dotp (p, q) < 0.0 ? lo : hi) = f;
				}
				return { p, q, t + lo * h };
			}
			x = x1, v = q1, t += h, r0 = r1, w0 = w1;
			if (r1.length () < best.at.length ()) best = { r1, w1, t };
		}
		return best;
	}

	double BurnTime (double dv, const Engine &e)
	{
		if (!(e.accel > 0.0)) return 0.0;
		return e.exhaust > 0.0 ? e.exhaust / e.accel * (1.0 - std::exp (-dv / e.exhaust)) : dv / e.accel;
	}

	Burn Brake (Vector x, Vector v, double t, const std::vector<Source> &src, size_t by, double tMid, const Vector &dv, const Engine &e)
	{
		const double size = dv.length (), T = BurnTime (size, e), t0 = std::max (t, tMid - 0.5 * T), t1 = t0 + T;
		const Vector dir (size > 0.0 ? dv / size : Vector ());
		Burn b;
		b.low = 1e300;
		b.near_.assign (src.size (), 1e300);
		auto note = [&](const Vector &p, double tt) {
			for (size_t i = 0; i < src.size (); i++) b.near_[i] = std::min (b.near_[i], p.dist (src[i].pos (tt)));
		};
		auto acc = [&](const Vector &p, double tt, bool on) {
			Vector a;
			for (const Source &s : src) {
				const Vector d (s.pos (tt) - p);
				const double r = std::max (d.length (), 1.0);
				a += d * (s.mu / (r * r * r));
			}
			if (on) a += dir * (e.accel / (e.exhaust > 0.0 ? std::max (1.0 - e.accel * (tt - t0) / e.exhaust, 1e-3) : 1.0));
			return a;
		};
		auto fly = [&](double end, bool on) {
			while (t < end - 1e-9) {
				double h = on ? std::min (end - t, T / 60.0) : end - t;
				for (const Source &s : src) {
					const Vector d (s.pos (t) - x), w (v - (s.pos (t + 1.0) - s.pos (t - 1.0)) * 0.5);
					const double r = std::max (d.length (), 1.0);
					h = std::min ({ h, 0.05 * std::sqrt (r * r * r / s.mu), std::max (0.05 * r / std::max (w.length (), 1.0), 0.05) });
				}
				const Vector a1 (acc (x, t, on)), v2 (v + a1 * (0.5 * h)), a2 (acc (x + v * (0.5 * h), t + 0.5 * h, on));
				const Vector v3 (v + a2 * (0.5 * h)), a3 (acc (x + v2 * (0.5 * h), t + 0.5 * h, on));
				const Vector v4 (v + a3 * h), a4 (acc (x + v3 * h, t + h, on));
				x += (v + v2 * 2.0 + v3 * 2.0 + v4) * (h / 6.0), v += (a1 + a2 * 2.0 + a3 * 2.0 + a4) * (h / 6.0), t += h;
				note (x, t);
			}
		};
		note (x, t);
		fly (t0, false);
		if (T > 0.0) fly (t1, true);
		else v += dv;
		b.low = b.near_[by], b.t = t;
		b.at = x - src[by].pos (t), b.vel = v - (src[by].pos (t + 1.0) - src[by].pos (t - 1.0)) * 0.5;
		const double mu = src[by].mu, r = b.at.length (), en = 0.5 * b.vel.length2 () - mu / r, h2 = crossp (b.at, b.vel).length2 ();
		b.after = r;
		if (en < 0.0 || dotp (b.at, b.vel) < 0.0) b.after = h2 / mu / (1.0 + std::sqrt (std::max (0.0, 1.0 + 2.0 * en * h2 / (mu * mu))));
		return b;
	}

	Arrival Arrive (const Vector &x, const Vector &v, double t, const std::vector<Source> &src, size_t by, double hold, const Engine &e, double longest)
	{
		return Arrive (Coast (x, v, t, src, by, longest), x, v, t, src, by, hold, e);
	}

	Vector PassBurn (const Pass &pass, double mu, double hold, bool &match)
	{
		const double rp = pass.at.length ();
		match = hold > 0.0 && rp > hold;
		return pass.vel * ((match ? 0.0 : std::sqrt (mu / rp)) / pass.vel.length () - 1.0);
	}

	Arrival Arrive (const Pass &pass, const Vector &x, const Vector &v, double t, const std::vector<Source> &src, size_t by, double hold, const Engine &e)
	{
		Arrival a;
		a.pass = pass, a.mid = pass.t;
		const double mu = src[by].mu, rp = a.pass.at.length (), vp = a.pass.vel.length ();
		if (!(hold > 0.0)) hold = 1e300;
		a.dv = PassBurn (pass, mu, hold, a.match);
		a.burn = Brake (x, v, t, src, by, a.pass.t, a.dv, e);
		// (against the motion at the lowest point: a long burn goes on in that direction while the ship goes round, and
		// leaves an ellipse, good while it holds: kept if the aim below finds nothing better)
		const Arrival plain (a);
		const double en = 0.5 * a.burn.vel.length2 () - mu / a.burn.at.length ();
		const bool holds = !a.match && en < 0.0 && -mu / en - a.burn.after < hold && -mu / en < 6.0 * rp;
		// (aimed so that the burn ends in what is wanted, its planet's pull and its own length counted in)
		const Vector round (crossp (a.pass.at, a.pass.vel)); // (the sense of its way round: the burn may end beyond a quarter of it)
		bool aimed = false;
		for (int i = 0; i < 12; i++) {
			Vector want;
			if (!a.match) {
				const double r = a.burn.at.length ();
				want = crossp (round, a.burn.at).unit () * std::sqrt (mu / r);
			}
			const Vector off (want - a.burn.vel);
			const double past = a.match ? dotp (a.burn.at - a.pass.at, a.pass.vel) / (vp * vp) : 0.0; // [s]
			if ((aimed = off.length () < 0.2 && std::fabs (past) < 0.02)) break;
			a.dv += off, a.mid -= past;
			a.burn = Brake (x, v, t, src, by, a.mid, a.dv, e);
		}
		if (holds && !aimed) return plain;
		if (a.match) a.burn.after = a.burn.at.length ();
		return a;
	}

} // namespace warppath
