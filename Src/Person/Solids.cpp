#include "Solids.h"
#include "Vec.h"
#include <algorithm>
#include <array>
#include <numeric>

namespace person {

namespace {
Vec Turn (const double *R, const Vec &v) { return {R[0] * v.x + R[1] * v.y + R[2] * v.z, R[3] * v.x + R[4] * v.y + R[5] * v.z, R[6] * v.x + R[7] * v.y + R[8] * v.z}; }
Vec Back (const double *R, const Vec &v) { return {R[0] * v.x + R[3] * v.y + R[6] * v.z, R[1] * v.x + R[4] * v.y + R[7] * v.z, R[2] * v.x + R[5] * v.y + R[8] * v.z}; }

// the point of a triangle nearest to p
Vec Nearest (const Vec &p, const Vec &a, const Vec &b, const Vec &c)
{
	const Vec ab = b - a, ac = c - a, ap = p - a;
	const double d1 = Dot (ab, ap), d2 = Dot (ac, ap);
	if (d1 <= 0 && d2 <= 0) return a;
	const Vec bp = p - b;
	const double d3 = Dot (ab, bp), d4 = Dot (ac, bp);
	if (d3 >= 0 && d4 <= d3) return b;
	const double vc = d1 * d4 - d3 * d2;
	if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / std::max (d1 - d3, 1e-300));
	const Vec cp = p - c;
	const double d5 = Dot (ab, cp), d6 = Dot (ac, cp);
	if (d6 >= 0 && d5 <= d6) return c;
	const double vb = d5 * d2 - d1 * d6;
	if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / std::max (d2 - d6, 1e-300));
	const double va = d3 * d6 - d5 * d4;
	if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / std::max ((d4 - d3) + (d5 - d6), 1e-300));
	const double s = va + vb + vc;
	if (!(s > 0)) return a;
	return a + ab * (vb / s) + ac * (vc / s);
}
}

Pose Turned (const Vec &pivot, const Vec &axis, double angle)
{
	const double l = Len (axis), x = axis.x / l, y = axis.y / l, z = axis.z / l, c = std::cos (angle), s = std::sin (angle), k = 1 - c;
	Pose p;
	const double R[9] = {c + k * x * x, k * x * y - s * z, k * x * z + s * y, k * x * y + s * z, c + k * y * y, k * y * z - s * x, k * x * z - s * y, k * y * z + s * x, c + k * z * z};
	std::copy (R, R + 9, p.R);
	p.t = pivot - Turn (R, pivot);
	return p;
}

Pose Then (const Pose &a, const Pose &b)
{
	Pose p;
	for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) p.R[3 * i + j] = b.R[3 * i] * a.R[j] + b.R[3 * i + 1] * a.R[3 + j] + b.R[3 * i + 2] * a.R[6 + j];
	p.t = Turn (b.R, a.t) + b.t;
	return p;
}

Vec Apply (const Pose &p, const Vec &v) { return Turn (p.R, v) + p.t; }
Vec Unapply (const Pose &p, const Vec &v) { return Back (p.R, v - p.t); }

bool Space::Crossed (const Vec &a, const Vec &b) const
{
	const Vec d = b - a;
	const double l = Len (d);
	return l > 1e-9 && Ray (a, d * (1 / l), l) >= 0;
}

// a body: its triangles in a tree of boxes, in its own frame
struct Solids::Body {
	struct Node { float lo[3], hi[3]; int first, count; };   // count 0: its halves are the next node and `first`
	std::vector<std::array<float, 9>> tri;
	std::vector<Node> node;
	Pose pose;
	bool solid = true;

	Vec Corner (int t, int k) const { const float *v = &tri[t][3 * k]; return {v[0], v[1], v[2]}; }
	int Build (std::vector<int> &ix, const std::vector<std::array<float, 9>> &src, int a, int b)
	{
		const int me = (int)node.size ();
		node.push_back ({{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}, a, b - a});
		float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
		for (int i = a; i < b; i++) for (int k = 0; k < 9; k++) {
			const float v = src[ix[i]][k];
			node[me].lo[k % 3] = std::min (node[me].lo[k % 3], v), node[me].hi[k % 3] = std::max (node[me].hi[k % 3], v);
		}
		auto mid = [&](int i, int k) { return src[i][k] + src[i][3 + k] + src[i][6 + k]; };
		for (int i = a; i < b; i++) for (int k = 0; k < 3; k++) lo[k] = std::min (lo[k], mid (ix[i], k)), hi[k] = std::max (hi[k], mid (ix[i], k));
		if (b - a <= 6) return me;
		int ax = 0;
		for (int k = 1; k < 3; k++) if (hi[k] - lo[k] > hi[ax] - lo[ax]) ax = k;
		const int m = (a + b) / 2;
		std::nth_element (ix.begin () + a, ix.begin () + m, ix.begin () + b, [&](int i, int j) { return mid (i, ax) < mid (j, ax); });
		node[me].count = 0;
		Build (ix, src, a, m);
		const int second = Build (ix, src, m, b);
		node[me].first = second;
		return me;
	}
	// every triangle whose box comes within what hit says of a node
	template <class In, class Hit> void Visit (In in, Hit hit) const
	{
		if (node.empty ()) return;
		int stack[64], n = 0;
		stack[n++] = 0;
		while (n) {
			const int i = stack[--n];
			const Node &q = node[i];
			if (!in (q)) continue;
			if (q.count) { for (int t = q.first; t < q.first + q.count; t++) hit (t); }
			else stack[n++] = q.first, stack[n++] = i + 1;
		}
	}
	Vec In (const Vec &p) const { return Back (pose.R, p - pose.t); }
};

Solids::Solids () {}
Solids::~Solids () {}

int Solids::Add (const std::vector<float> &t)
{
	auto b = std::make_unique<Body> ();
	std::vector<std::array<float, 9>> src (t.size () / 9);
	for (size_t i = 0; i < src.size (); i++) std::copy (t.begin () + 9 * i, t.begin () + 9 * i + 9, src[i].begin ());
	std::vector<int> ix (src.size ());
	std::iota (ix.begin (), ix.end (), 0);
	if (!src.empty ()) b->node.reserve (src.size () / 2), b->Build (ix, src, 0, (int)src.size ());
	b->tri.reserve (src.size ());
	for (int i : ix) b->tri.push_back (src[i]);
	bodies.push_back (std::move (b));
	return (int)bodies.size () - 1;
}

void Solids::Place (int body, const Pose &pose) { bodies[body]->pose = pose; }
void Solids::Solid (int body, bool on) { bodies[body]->solid = on; }
const Pose &Solids::At (int body) const { return bodies[body]->pose; }
size_t Solids::Triangles () const { size_t n = 0; for (auto &b : bodies) n += b->tri.size (); return n; }

double Solids::Ray (const Vec &o, const Vec &d, double reach, int *body) const
{
	double best = reach;
	bool found = false;
	for (size_t i = 0; i < bodies.size (); i++) {
		const Body &b = *bodies[i];
		if (!b.solid) continue;
		const Vec p = b.In (o), v = Back (b.pose.R, d);
		const double P[3] = {p.x, p.y, p.z}, V[3] = {v.x, v.y, v.z};
		b.Visit ([&](const Body::Node &n) {
			double a = 0, e = best;
			for (int k = 0; k < 3; k++) {
				if (std::fabs (V[k]) < 1e-12) { if (P[k] < n.lo[k] || P[k] > n.hi[k]) return false; continue; }
				double s = (n.lo[k] - 1e-6 - P[k]) / V[k], t = (n.hi[k] + 1e-6 - P[k]) / V[k];
				if (s > t) std::swap (s, t);
				a = std::max (a, s), e = std::min (e, t);
			}
			return a <= e;
		}, [&](int t) {
			const Vec A = b.Corner (t, 0), e1 = b.Corner (t, 1) - A, e2 = b.Corner (t, 2) - A, h = Cross (v, e2);
			const double det = Dot (e1, h);
			if (std::fabs (det) < 1e-14) return;
			const Vec s = p - A, q = Cross (s, e1);
			const double u = Dot (s, h) / det, w = Dot (v, q) / det, x = Dot (e2, q) / det;
			if (u < -1e-9 || w < -1e-9 || u + w > 1 + 1e-9 || x < 0 || x >= best) return;
			best = x, found = true;
			if (body) *body = (int)i;
		});
	}
	return found ? best : -1;
}

bool Solids::Touch (const Vec &c, double r, Vec &away, double &depth) const
{
	double best = r * r;
	bool found = false;
	for (auto &bp : bodies) {
		const Body &b = *bp;
		if (!b.solid) continue;
		const Vec p = b.In (c);
		const double P[3] = {p.x, p.y, p.z};
		b.Visit ([&](const Body::Node &n) {
			double s = 0;
			for (int k = 0; k < 3; k++) { const double e = std::max ({n.lo[k] - P[k], P[k] - n.hi[k], 0.0}); s += e * e; }
			return s < best;
		}, [&](int t) {
			const Vec d = p - Nearest (p, b.Corner (t, 0), b.Corner (t, 1), b.Corner (t, 2));
			const double s = Dot (d, d);
			if (s >= best) return;
			best = s, found = true;
			const double l = std::sqrt (s);
			if (l > 1e-9) away = Turn (b.pose.R, d * (1 / l));
			else { const Vec m = Cross (b.Corner (t, 1) - b.Corner (t, 0), b.Corner (t, 2) - b.Corner (t, 0)); away = Turn (b.pose.R, m * (1 / std::max (Len (m), 1e-300))); }
			depth = r - l;
		});
	}
	return found;
}

} // namespace person
