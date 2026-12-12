// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [gizmo19] Creator mode: the move and rotate gizmo's maths (Gizmo.h) -
// its parts on the screen, what is under the mouse, and what a drag does.
// No Orbiter call here (the View's fields only): unit tested.
// =======================================================================

#include "Gizmo.h"
#include <algorithm>
#include <cmath>

namespace creator {
namespace gizmo {

namespace {
	constexpr double PI_ = 3.14159265358979323846;
	constexpr double CLIP_Z = 0.05; // [m] (as View::Project)
	float px = 1.0f;

	Vector ToCamera (const View &v, const Vector &p) { return tmul (v.crot, v.vpos + mul (v.vrot, p) - v.cpos); }
	double Wrap (double a) { while (a > PI_) a -= 2 * PI_; while (a < -PI_) a += 2 * PI_; return a; }
	// the squared distance from p to the segment ab on the screen
	float SegDist2 (const ImVec2 &p, const ImVec2 &a, const ImVec2 &b)
	{
		float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
		float t = l2 > 0 ? std::clamp (((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0.0f, 1.0f) : 0.0f;
		float ex = a.x + t * dx - p.x, ey = a.y + t * dy - p.y;
		return ex * ex + ey * ey;
	}
	// p inside the convex quad q (either winding)
	bool InQuad (const ImVec2 &p, const ImVec2 q[4])
	{
		int pos = 0, neg = 0;
		for (int i = 0; i < 4; i++) {
			const ImVec2 &a = q[i], &b = q[(i + 1) % 4];
			float c = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
			if (c > 0) pos++; else if (c < 0) neg++;
		}
		return pos == 0 || neg == 0;
	}
	float QuadArea (const ImVec2 q[4])
	{
		float a = 0;
		for (int i = 0; i < 4; i++) a += q[i].x * q[(i + 1) % 4].y - q[(i + 1) % 4].x * q[i].y;
		return std::fabs (a) * 0.5f;
	}
	// a plane's two axes (PXY: x, y; PYZ: y, z; PZX: z, x)
	void PlaneAxes (Part p, Vector &a, Vector &b)
	{
		Vector e[3] = { Vector (1, 0, 0), Vector (0, 1, 0), Vector (0, 0, 1) };
		int i = p == PXY ? 0 : p == PYZ ? 1 : 2;
		a = e[i], b = e[(i + 1) % 3];
	}
	double &Coord (Vector &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
}

void SetPx (float p) { px = p > 0 ? p : 1.0f; }
float Px () { return px; }

bool Project (const View &v, const Vector &local, ImVec2 &s)
{
	Vector p = ToCamera (v, local);
	if (p.z < CLIP_Z) return false;
	s = ImVec2 ((float)(v.c.x + v.f * p.x / p.z), (float)(v.c.y - v.f * p.y / p.z));
	return true;
}

Vector Ray (const View &v, const ImVec2 &s)
{
	Vector d ((s.x - v.c.x) / v.f, -(s.y - v.c.y) / v.f, 1.0);
	return tmul (v.vrot, mul (v.crot, d)).unit ();
}

Vector Eye (const View &v) { return tmul (v.vrot, v.cpos - v.vpos); }

double Length (const View &v, const Vector &origin)
{
	double z = std::max (CLIP_Z, ToCamera (v, origin).z);
	return ARROW_PX * px * z / std::max (1e-6, v.f);
}

Vector Axis (Part p)
{
	switch (p) {
	case AX: case RX: case PYZ: return Vector (1, 0, 0);
	case AY: case RY: case PZX: return Vector (0, 1, 0);
	case AZ: case RZ: case PXY: return Vector (0, 0, 1);
	default: return Vector ();
	}
}

void RingBasis (Part p, Vector &u, Vector &w)
{
	Vector e[3] = { Vector (1, 0, 0), Vector (0, 1, 0), Vector (0, 0, 1) };
	int ax = p == RX ? 0 : p == RY ? 1 : 2;
	u = e[(ax + 1) % 3], w = e[(ax + 2) % 3];
}

bool IsMove (Part p) { return p >= AX && p <= PZX; }
bool IsPlane (Part p) { return p >= PXY && p <= PZX; }
bool IsRing (Part p) { return p >= RX && p <= RZ; }
int AxisIndex (Part p)
{
	switch (p) {
	case AX: case RX: case PXY: return 0;
	case AY: case RY: case PYZ: return 1;
	case AZ: case RZ: case PZX: return 2;
	default: return -1;
	}
}

bool Shown (Part p, unsigned mask)
{
	if (mask & GROUND) return p == AX || p == AZ || p == PZX || p == RY;
	if (IsRing (p)) return (mask & ROTATE) != 0;
	return p != NONE && (mask & MOVE) != 0;
}

Part HitTest (const View &v, const Vector &o, const ImVec2 &mp, unsigned mask)
{
	ImVec2 so;
	if (!Project (v, o, so)) return NONE;
	double L = Length (v, o);
	float reach = HIT_PX * px, best = reach * reach;
	Part hit = NONE;
	// (the middle is the part's: a click there selects it, a drag there slides it - an arrow pointing near
	// the viewer or a plane seen near edge on would cover it)
	float dc2 = (mp.x - so.x) * (mp.x - so.x) + (mp.y - so.y) * (mp.y - so.y), mc = MIDDLE * ARROW_PX * px;
	if (dc2 < mc * mc) return NONE;
	if (mask & (MOVE | GROUND)) {
		// a plane's square: inside it wins (inside two, as they overlap on the screen: the nearer)
		Part plane = NONE;
		double nearest = 1e30;
		Vector eye = Eye (v), ray = Ray (v, mp);
		for (Part p : { PXY, PYZ, PZX }) {
			if (!Shown (p, mask)) continue;
			Vector a, b;
			PlaneAxes (p, a, b);
			ImVec2 q[4];
			bool ok = true;
			double r0 = PLANE_IN * L, r1 = PLANE_OUT * L;
			Vector c[4] = { o + a * r0 + b * r0, o + a * r1 + b * r0, o + a * r1 + b * r1, o + a * r0 + b * r1 };
			for (int i = 0; i < 4 && ok; i++) ok = Project (v, c[i], q[i]);
			if (!ok || QuadArea (q) <= 12.0f * px * px || !InQuad (mp, q)) continue;
			Vector n = Axis (p);
			double dn = dotp (ray, n), t = std::fabs (dn) > 1e-9 ? dotp (o - eye, n) / dn : 1e29;
			if (t < nearest) nearest = t, plane = p;
		}
		if (plane != NONE) return plane;
		// the arrows (from ARROW_FROM of their length to their tip)
		for (Part p : { AX, AY, AZ }) {
			if (!Shown (p, mask)) continue;
			ImVec2 a, b;
			Vector e = Axis (p);
			if (!Project (v, o + e * (ARROW_FROM * L), a) || !Project (v, o + e * L, b)) continue;
			float dx = b.x - a.x, dy = b.y - a.y;
			if (dx * dx + dy * dy < 36.0f * px * px) continue; // (pointing at the viewer: no length to grab)
			float d2 = SegDist2 (mp, a, b);
			if (d2 < best) best = d2, hit = p;
		}
	}
	// (a ring seen nearly edge on crosses the middle: the middle is left to the part itself, its body's drag)
	float rc = RING_CLEAR * ARROW_PX * px;
	if ((mask & (ROTATE | GROUND)) && dc2 >= rc * rc)
		for (Part p : { RX, RY, RZ }) {
			if (!Shown (p, mask)) continue;
			Vector u, w;
			RingBasis (p, u, w);
			double R = RING * L;
			ImVec2 prev;
			bool hasPrev = false;
			for (int i = 0; i <= RING_SEG; i++) {
				double t = 2 * PI_ * i / RING_SEG;
				ImVec2 q;
				bool ok = Project (v, o + (u * std::cos (t) + w * std::sin (t)) * R, q);
				if (ok && hasPrev) {
					float d2 = SegDist2 (mp, prev, q);
					if (d2 < best) best = d2, hit = p;
				}
				prev = q, hasPrev = ok;
			}
		}
	return hit;
}

Vector DragMove (Part p, const View &v, const Vector &start, const ImVec2 &m0, const ImVec2 &m, double snap)
{
	return DragMove (p, v, start, m0, m, snap, start);
}

Vector DragMove (Part p, const View &v, const Vector &start, const ImVec2 &m0, const ImVec2 &m, double snap, const Vector &anchor)
{
	if (!IsMove (p)) return start;
	Vector eye = Eye (v);
	double L = Length (v, anchor), lim = 1e4 * std::max (1.0, L);
	Vector out = start;
	if (!IsPlane (p)) {
		// the point of the axis line nearest the mouse's ray (closest points of two lines)
		Vector e = Axis (p);
		auto along = [&](const ImVec2 &s, double &t) {
			Vector d = Ray (v, s), w0 = anchor - eye;
			double b = dotp (e, d), dd = dotp (e, w0), ee = dotp (d, w0);
			double den = 1.0 - b * b;
			if (den < 1e-6) return false; // (looking along the axis)
			t = (b * ee - dd) / den;
			t = std::clamp (t, -lim, lim);
			return true;
		};
		double t0, t1;
		if (!along (m0, t0) || !along (m, t1)) return start;
		int i = AxisIndex (p);
		Coord (out, i) += t1 - t0;
		if (snap > 0) Coord (out, i) = Snap (Coord (out, i), snap);
		return out;
	}
	// a plane through anchor: the rays' hits on it
	Vector n = Axis (p);
	auto hit = [&](const ImVec2 &s, Vector &h) {
		Vector d = Ray (v, s);
		double dn = dotp (d, n);
		if (std::fabs (dn) < 1e-3) return false; // (seen edge on)
		double t = dotp (anchor - eye, n) / dn;
		if (t <= 0 || t > lim) return false;
		h = eye + d * t;
		return true;
	};
	Vector h0, h1;
	if (!hit (m0, h0) || !hit (m, h1)) return start;
	Vector a, b;
	PlaneAxes (p, a, b);
	Vector d = h1 - h0;
	int ia = AxisIndex (p), ib = (ia + 1) % 3;
	Coord (out, ia) += dotp (d, a);
	Coord (out, ib) += dotp (d, b);
	if (snap > 0) Coord (out, ia) = Snap (Coord (out, ia), snap), Coord (out, ib) = Snap (Coord (out, ib), snap);
	return out;
}

double DragAngle (Part p, const View &v, const Vector &o, const ImVec2 &m0, const ImVec2 &m, double snapRad)
{
	if (!IsRing (p)) return 0.0;
	Vector k = Axis (p), u, w;
	RingBasis (p, u, w);
	double R = RING * Length (v, o);
	ImVec2 c;
	if (!Project (v, o, c)) return 0.0;
	Vector view = (o - Eye (v)).unit ();
	double a = 0.0;
	if (std::fabs (dotp (k, view)) >= 0.25) {
		// the mouse's angle about the ring's centre on the screen; the sense: does a turn from u towards w
		// go round the screen one way or the other
		ImVec2 q0, q1;
		double e = 0.2, sense = 1;
		if (Project (v, o + u * R, q0) && Project (v, o + (u * std::cos (e) + w * std::sin (e)) * R, q1)) {
			double a0 = std::atan2 (q0.y - c.y, q0.x - c.x), a1 = std::atan2 (q1.y - c.y, q1.x - c.x);
			sense = Wrap (a1 - a0) >= 0 ? 1 : -1;
		}
		double b0 = std::atan2 (m0.y - c.y, m0.x - c.x), b1 = std::atan2 (m.y - c.y, m.x - c.x);
		a = sense * Wrap (b1 - b0);
	} else {
		// seen edge on: the mouse's way along the ring's tangent where it was grabbed (the ring's point
		// nearest m0 on the screen), over the pixels a radian moves that point
		double bt = 0, bd = 1e30;
		for (int i = 0; i < RING_SEG; i++) {
			double t = 2 * PI_ * i / RING_SEG;
			ImVec2 q;
			if (!Project (v, o + (u * std::cos (t) + w * std::sin (t)) * R, q)) continue;
			double d = (q.x - m0.x) * (q.x - m0.x) + (q.y - m0.y) * (q.y - m0.y);
			if (d < bd) bd = d, bt = t;
		}
		const double h = 0.01;
		ImVec2 q0, q1;
		if (!Project (v, o + (u * std::cos (bt - h) + w * std::sin (bt - h)) * R, q0) || !Project (v, o + (u * std::cos (bt + h) + w * std::sin (bt + h)) * R, q1)) return 0.0;
		double tx = (q1.x - q0.x) / (2 * h), ty = (q1.y - q0.y) / (2 * h); // (pixels per radian)
		double t2 = tx * tx + ty * ty;
		if (t2 < 1e-6) {
			// (the grabbed point moves straight at the viewer: the ring's radius on the screen instead)
			double rpx = R * v.f / std::max (CLIP_Z, ToCamera (v, o).z);
			ImVec2 dm (m.x - m0.x, m.y - m0.y);
			return Snap ((std::fabs (dm.x) > std::fabs (dm.y) ? dm.x : -dm.y) / std::max (1.0, rpx), snapRad);
		}
		a = ((m.x - m0.x) * tx + (m.y - m0.y) * ty) / t2;
		a = std::clamp (a, -PI_, PI_);
	}
	(void)k;
	return Snap (a, snapRad);
}

Vector NudgeDir (const View &v, int key)
{
	Vector e[3] = { Vector (1, 0, 0), Vector (0, 1, 0), Vector (0, 0, 1) };
	Vector right = tmul (v.vrot, mul (v.crot, Vector (1, 0, 0))), up = tmul (v.vrot, mul (v.crot, Vector (0, 1, 0)));
	Vector toward = tmul (v.vrot, mul (v.crot, Vector (0, 0, -1)));
	int ir = 0;
	for (int i = 1; i < 3; i++) if (std::fabs (dotp (e[i], right)) > std::fabs (dotp (e[ir], right))) ir = i;
	int iu = ir == 0 ? 1 : 0;
	for (int i = 0; i < 3; i++) if (i != ir && std::fabs (dotp (e[i], up)) > std::fabs (dotp (e[iu], up))) iu = i;
	int it = 3 - ir - iu;
	auto sgn = [](double x) { return x < 0 ? -1.0 : 1.0; };
	switch (key) {
	case 0: return e[ir] * sgn (dotp (e[ir], right));
	case 1: return e[ir] * -sgn (dotp (e[ir], right));
	case 2: return e[iu] * sgn (dotp (e[iu], up));
	case 3: return e[iu] * -sgn (dotp (e[iu], up));
	case 4: return e[it] * sgn (dotp (e[it], toward));
	case 5: return e[it] * -sgn (dotp (e[it], toward));
	default: return Vector ();
	}
}

double SnapMove (bool ctrl, bool shift) { return shift ? 1.0 : ctrl ? 0.1 : 0.0; }
double SnapAngle (bool ctrl, bool shift) { return (shift ? 15.0 : ctrl ? 5.0 : 0.0) * PI_ / 180.0; }
double Snap (double v, double step)
{
	if (step <= 0) return v;
	// (n / (1 / step): 3 / 10 is 0.3, where 3 * 0.1 is 0.30000000000000004; no -0)
	double r = std::round (v / step) / (1.0 / step);
	return r == 0 ? 0.0 : r;
}

Vector Turn (const Vector &v, const Vector &k, double a)
{
	return v * std::cos (a) + crossp (k, v) * std::sin (a) + k * (dotp (k, v) * (1.0 - std::cos (a)));
}

} // namespace gizmo
} // namespace creator
