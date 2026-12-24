#include "Mover.h"
#include "Vec.h"
#include <algorithm>
#include <initializer_list>

namespace person {

bool Mover::Clear (Vec &c, double r) const
{
	Vec away;
	double depth;
	for (int i = 0; i < 12; i++) {
		if (!space->Touch (c, r, away, depth)) return true;
		c = c + away * (depth + 1e-4);
	}
	return space->Free (c, r - 0.004);
}

bool Mover::Move (Vec &p, const Vec &d) const
{
	const int n = std::max (1, (int)std::ceil (Len (d) / (0.4 * B.head)));
	for (int i = 0; i < n; i++) {
		Vec q = p + d * (1.0 / n);
		if (!Clear (q, B.head) || space->Crossed (p, q)) return false;   // (squeezed, or it would come out on the other side: it stays)
		p = q;
	}
	return true;
}

double Mover::Floor (const Vec &p, double above, double below) const
{
	double best = -1e9;
	for (int i = 0; i < 5; i++) {
		const Vec o = {p.x + (i == 1 ? 0.07 : i == 2 ? -0.07 : 0), p.y + above, p.z + (i == 3 ? 0.07 : i == 4 ? -0.07 : 0)};
		const double t = space->Ray (o, {0, -1, 0}, above + below);
		if (t >= 0) best = std::max (best, o.y - t);
	}
	return best;
}

double Mover::Headroom (double x, double y, double z) const
{
	const double t = space->Ray ({x, y + 0.15, z}, {0, 1, 0}, 2.5);
	return t < 0 ? 2.8 : t + 0.15;
}

bool Mover::Stand (Vec &feet, double h, double step) const
{
	// the head, and balls down the body to where a step may be
	for (int i = 0; i < 12; i++) {
		Vec push;
		double worst = 1e-3;
		auto ball = [&](double y, double r) {
			Vec away;
			double depth;
			if (!space->Touch ({feet.x, feet.y + y, feet.z}, r, away, depth)) return;
			Vec lev = {away.x, 0, away.z};
			const double l = Len (lev);
			if (l < 0.2) { if (depth > worst && y < h - 1e-9) return; if (depth > 0.02) worst = std::max (worst, depth); return; }   // (over or under it: not in the way)
			const double k = std::min (depth / l, r);
			if (k > worst) worst = k, push = lev * (k / l);
		};
		ball (h, B.head);
		for (double y = step + B.trunk + 0.02; y < h - 0.05; y += 0.14) ball (y, B.trunk);
		if (worst <= 1e-3) return true;
		if (Len (push) < 1e-6) return false;
		feet = feet + push;
	}
	return false;
}

double Mover::Tallest (const Vec &feet) const
{
	double h = std::min (B.tall, Headroom (feet.x, feet.y, feet.z) - B.head - 0.01);
	for (int i = 0; i < 4; i++) {
		const Vec a = {feet.x, feet.y + high, feet.z}, b = {feet.x + (i == 0 ? 0.1 : i == 1 ? -0.1 : 0), a.y, feet.z + (i == 2 ? 0.1 : i == 3 ? -0.1 : 0)};
		const double t = space->Crossed (a, b) ? -1 : space->Ray (b, {0, 1, 0}, 2.5);
		if (t >= 0) h = std::min (h, high + t - B.head - 0.01);
	}
	return h;
}

void Mover::Walk (double dt, const Vec &want)
{
	Vec feet = {eye.x, eye.y - high, eye.z};
	Vec v = {want.x, 0, want.z};
	speed = speed + (v * (B.walkSpeed * std::clamp (0.35 + high / 1.8, 0.4, 1.0)) - Vec {speed.x, 0, speed.z}) * std::min (1.0, dt / 0.12);
	speed.y = 0;
	const Vec d = {speed.x * dt, 0, speed.z * dt};
	const double way = Len (d);
	const bool pushing = Len (v) > 0.2;
	// a step at this height; true: most of the way was open
	auto go = [&](Vec f, double h, double step, Vec &to) {
		Vec q = f + d;
		if (!Stand (q, h, step)) return false;
		const Vec a = {f.x, f.y + h, f.z}, b = {q.x, f.y + h, q.z};
		if (space->Crossed (a, b)) return false;
		if (h > step + 0.2 && space->Crossed ({f.x, f.y + step + 0.1, f.z}, {q.x, f.y + step + 0.1, q.z})) return false;
		if (Len (Vec {q.x - f.x, 0, q.z - f.z}) > 3 * way + 0.06) return false;
		to = q;
		return true;
	};
	auto along = [&](const Vec &a, const Vec &b) { return way > 0 ? Dot (b - a, d) / (way * way) : 1; };
	const bool down = want.y < -0.3, reach = want.y > 0.3;
	Vec to = feet, q;
	double step = std::min (std::max (B.step, up), std::max (high - 0.15, 0.05));   // (still on its way up: the step it takes stays allowed)
	const bool open0 = go (feet, high, step, to) && along (feet, to) >= 0.35, blocked = pushing && way > 1e-6 && !open0;
	held = blocked ? held + dt : std::max (0.0, held - 2 * dt);
	if (!pushing) wayFor = 0;
	if (wayFor > 0) {                                      // getting over or under something: at the height and with the step found for it
		wayFor = blocked || high < wayHigh - 0.01 ? 0.4 : wayFor - dt;
		if (Tallest (feet) < wayHigh - 0.01 && wayHigh > high) wayFor = 0;
		else if (high < wayHigh - 0.01) to = feet;         // (the head up first)
		else if (high < wayHigh + 0.02 && go (feet, high, wayStep, q)) {
			if (along (feet, q) > 0.35) to = q, step = wayStep, wayStuck = 0;
			else if ((wayStuck += dt) > 0.3) wayFor = 0;
		} else if (blocked && high < wayHigh + 0.02 && (wayStuck += dt) > 0.3) wayFor = 0;
	} else if (held > (reach ? 0.05 : 0.25)) {             // against something for a while: over it, or down and under it
		// (the room over what it would stand on, a little ahead)
		const auto room = [&](const Vec &p, double s) { const Vec a = {p.x + d.x / way * 0.1, p.y, p.z + d.z / way * 0.1}; const double f = Floor (a, s, 0.1); return f > -1e8 ? Headroom (a.x, f, a.z) : 0; };
		const Vec far = d * (0.12 / way);                  // (open not only at the edge but for a hand's breadth)
		const auto take = [&](double h, double s, double over) {
			if (!go (feet, h, s, q) || along (feet, q) < 0.6 || (over > 0 && room (q, s) < over)) return false;
			Vec f = feet + far;
			if (!Stand (f, h, s) || Dot (f - feet, far) < 0.6 * Dot (far, far)) return false;
			wayHigh = h, wayStep = s, wayFor = 0.4, wayStuck = held = 0;
			return true;
		};
		const double tall = Tallest (feet);
		bool found = !down && take (high, std::min (B.climb, std::max (high - 0.15, 0.05)), 1.05);
		for (double h : {1.25, 1.0, 0.8, 0.6, 0.45, 0.32, B.low}) if (!found && h < high - 0.01) found = take (h, std::max (0.05, std::min (B.step, h - 0.2)), 0);
		for (double h : {1.0, 0.8, 0.65, 0.55, 0.45}) if (!found && (h <= high || h <= tall)) found = take (h, std::min (B.climb, h - 0.2), B.low + B.head);   // up into a low passage
	}
	const double low = wayFor > 0 ? wayHigh : down ? B.low : B.tall;
	feet = to;
	// the floor under it
	const double floor = Floor (feet, std::min (step, high - 0.02) + 0.01, 2.5);
	if (floor > -1e8) feet.y += std::clamp (floor - feet.y, -2.0 * dt, 1.6 * dt);
	up = floor > feet.y + 1e-3 ? step : 0;
	// as tall as there is room, here and a little ahead
	double h = std::min (low, Tallest (feet));
	h = std::max (h, B.low);
	double next = high + std::clamp (h - high, -1.5 * dt, 1.1 * dt);
	if (next > high && !space->Free ({feet.x, feet.y + next, feet.z}, B.head)) {   // up past an edge: a little aside for it, or not at all
		q = feet;
		if (Stand (q, next, std::min (step, next - 0.1)) && Len (q - feet) < 0.05 && !space->Crossed ({feet.x, feet.y + next, feet.z}, {q.x, q.y + next, q.z})) feet = q;
		else next = high;
	}
	high = next;
	Vec e = {feet.x, feet.y + high, feet.z};
	if (space->Crossed (eye, e)) { speed = {}; return; }
	eye = e;
}

void Mover::Put (const Vec &e) { eye = e, speed = {}, walking = false, held = 0; }

void Mover::Step (double dt, const Wish &wish)
{
	dt = std::clamp (dt, 0.0, 0.1);
	if (!(dt > 0)) return;
	Vec want = wish.way;
	const double l = wish.walk ? std::sqrt (want.x * want.x + want.z * want.z) : Len (want);
	if (l > 1) want = {want.x / l, wish.walk ? want.y : want.y / l, want.z / l};
	if (wish.walk) {
		if (!walking) {                                    // the feet to the floor
			const double f = Floor (eye, 0, 3);
			high = f > -1e8 ? std::clamp (eye.y - f, B.low, B.tall) : B.tall;
			walking = true, held = up = wayFor = 0;
		}
		for (double t = dt; t > 1e-9; t -= 0.02) Walk (std::min (t, 0.02), want);
		return;
	}
	walking = false;
	speed = speed + (want * B.floatSpeed - speed) * std::min (1.0, dt / (l > 0.01 ? 0.30 : 0.28));   // (a push, and a slow stop)
	Vec p = eye;
	{ Vec q = p; if (Clear (q, B.head) && !space->Crossed (p, q)) p = q; }   // (a door came against it)
	const Vec from = p;
	Move (p, speed * dt);
	const Vec was = speed;
	speed = (p - from) * (1 / dt);                         // (what a wall takes from it is gone)
	if (Len (speed) > Len (was)) speed = speed * (Len (was) / Len (speed));
	eye = p;
}

} // namespace person
