#include "Loose.h"
#include "Vec.h"
#include <algorithm>

namespace person {

namespace {
Vec Dir (const Pose &p, const Vec &v) { return Apply (p, v) - p.t; }

// a push at a point (r from the centre), mass 1
void Push (Loose &q, const Vec &r, const Vec &j) { q.speed = q.speed + j; q.spin = q.spin + Cross (r, j) * (1 / (q.gyr * q.gyr)); }
double Ease (const Loose &q, const Vec &r, const Vec &n) { const Vec c = Cross (r, n); return 1 + Dot (c, c) / (q.gyr * q.gyr); }

void TurnBy (Pose &p, const Vec &w)
{
	const double a = Len (w);
	if (a < 1e-12) return;
	Pose d = Turned ({}, w, a), at = p;
	at.t = {};
	const Vec t = p.t;
	p = Then (at, d), p.t = t;
	// (kept square: rows made of length 1 and at right angles again)
	double *R = p.R;
	Vec x = {R[0], R[1], R[2]}, y = {R[3], R[4], R[5]};
	x = x * (1 / Len (x)), y = y - x * Dot (x, y), y = y * (1 / Len (y));
	const Vec z = Cross (x, y);
	R[0] = x.x, R[1] = x.y, R[2] = x.z, R[3] = y.x, R[4] = y.y, R[5] = y.z, R[6] = z.x, R[7] = z.y, R[8] = z.z;
}
}

Vec FieldAt (const Field &f, const Vec &at, const Vec &v)
{
	const Vec r = at - f.pivot;
	return f.weight - Cross (f.turnRate, r) - Cross (f.turn, Cross (f.turn, r)) - Cross (f.turn, v) * 2;
}

void StepLoose (Loose &q, const Space &around, const Field &f, double dt)
{
	q.hit = 0;
	if (!q.out || q.shape.empty () || !(dt > 0)) return;
	dt = std::min (dt, 0.1);
	const Vec felt = FieldAt (f, q.pose.t, {});
	if (q.rests) {                                       // until it is taken, the weight changes, or what it lies on goes
		bool lies = Len (felt) < 0.02 || q.corded;         // (what hangs on a cord feels the least push)
		for (auto &b : q.shape) lies = lies || !around.Free (Apply (q.pose, b.at), b.r * 1.15 + 0.002);
		if (!q.held && lies && Len (felt - q.restField) < (q.corded ? 0.005 : 0.15)) return;
		q.rests = false, q.calm = 0;
	}
	if (q.corded) {                                       // a cord let go of draws back a little
		const Vec d = Apply (q.pose, q.eye) - q.hook;
		const double l = Len (d), t = l > q.cord - 0.002 && l > 0 ? std::max (Dot (felt, d) / l, 0.0) : 0;
		if (t < 0.5 * q.taut && l > 0) q.speed = q.speed - d * (0.0035 * (q.taut - t) / l);
		q.taut = t;
	}
	double small = 1e9, wide = 0;
	for (auto &b : q.shape) small = std::min (small, b.r), wide = std::max (wide, Len (b.at));
	const double fast = Len (q.speed) + wide * Len (q.spin) + Len (felt) * dt;
	const int n = std::clamp ((int)std::ceil (std::max (dt * 240, fast * dt / (0.6 * small))), 1, 60);
	const double h = dt / n;
	for (int i = 0; i < n; i++) {
		const Pose was = q.pose;
		if (q.held) {
			Vec to = (q.hand - q.pose.t) * 12;
			const double l = Len (to);
			if (l > 4) to = to * (4 / l);
			const double k = 1 - std::exp (-30 * h);
			q.speed = q.speed + (to - q.speed) * k, q.spin = q.spin * std::exp (-6 * h);
		} else {
			q.speed = q.speed + FieldAt (f, q.pose.t, q.speed) * h;
			q.speed = q.speed * std::exp (-q.drag * f.air * h), q.spin = q.spin * std::exp (-0.6 * q.drag * f.air * h);
			q.spin = q.spin - (f.turnRate + Cross (f.turn, q.spin)) * h;
		}
		const double w = Len (q.spin);
		if (w > 60) q.spin = q.spin * (60 / w);
		q.pose.t = q.pose.t + q.speed * h;
		TurnBy (q.pose, q.spin * h);
		if (q.corded) {
			const Vec r = Dir (q.pose, q.eye), d = q.pose.t + r - q.hook;
			const double l = Len (d);
			if (l > q.cord) {
				const Vec o = d * (1 / l);
				const double e = Ease (q, r, o), v = Dot (q.speed + Cross (q.spin, r), o);
				if (v > 0) Push (q, r, o * (-v / e));
				const Vec back = o * ((q.cord - l) / e);     // (as a push would share it between moving and turning)
				q.pose.t = q.pose.t + back;
				TurnBy (q.pose, Cross (r, back) * (1 / (q.gyr * q.gyr)));
				q.spin = q.spin * std::exp (-0.8 * h), q.speed = q.speed * std::exp (-0.12 * h);
			}
		}
		if (q.passes) continue;
		// a ball's centre never passes through a wall, whatever its speed
		double back = 0;
		Vec shift;
		for (auto &b : q.shape) {
			const Vec a = Apply (was, b.at), c = Apply (q.pose, b.at), d = c - a;
			const double l = Len (d);
			if (l < 1e-9) continue;
			const double hit = around.Ray (a, d * (1 / l), l);
			if (hit >= 0 && l - hit + 0.2 * b.r > back) back = l - hit + 0.2 * b.r, shift = d * (-back / l);
		}
		if (back > 0) {
			q.pose.t = q.pose.t + shift;
			for (auto &b : q.shape) if (around.Crossed (Apply (was, b.at), Apply (q.pose, b.at))) { q.pose = was; break; }
		}
		bool lies = false;
		for (int pass = 0; pass < 3; pass++) {
			bool any = false;
			for (auto &b : q.shape) {
				Vec away;
				double depth;
				const Vec c = Apply (q.pose, b.at);
				if (!around.Touch (c, b.r, away, depth)) continue;
				any = lies = true;
				const Pose before = q.pose;
				q.pose.t = q.pose.t + away * depth;
				for (auto &o : q.shape) if (around.Crossed (Apply (before, o.at), Apply (q.pose, o.at))) { q.pose = before; break; }
				const Vec r = c - away * b.r - before.t, v = q.speed + Cross (q.spin, r);
				const double in = -Dot (v, away);
				if (in <= 0) continue;
				q.hit = std::max (q.hit, in);
				const double j = in * (in > 0.12 ? 1 + q.bounce : 1) / Ease (q, r, away);
				const Vec slip = v + away * in;
				const double s = Len (slip);
				Push (q, r, away * j);
				if (s > 1e-6) { const Vec t = slip * (1 / s); Push (q, r, t * -std::min (q.rub * j, s / Ease (q, r, t))); }
			}
			if (!any) break;
		}
		if (lies && !q.held && !q.corded) q.spin = q.spin * std::exp (-2.5 * h), q.speed = q.speed * std::exp (-1.0 * h);   // (rolling costs something)
	}
	// still: for a while no part of it has gone further than a few millimetres (it may tremble or creep on what it lies on)
	double gone = q.held ? 1 : Len (q.spin) > 3 ? 1 : 0;
	for (auto &b : q.shape) gone = std::max (gone, Len (Apply (q.pose, b.at) - Apply (q.calmAt, b.at)));
	if (gone > 0.004) q.calm = 0, q.calmAt = q.pose;
	else q.calm += dt;
	if (q.calm > 0.6 && Len (felt) > (q.corded ? 2.0 : 0.02)) q.rests = true, q.speed = {}, q.spin = {}, q.restField = felt;   // (weightless it drifts on)
}

} // namespace person
