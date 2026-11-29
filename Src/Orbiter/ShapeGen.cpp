// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shapes] The shape generators (ShapeGen.h; design 5, section 3, M4a).

#include "ShapeGen.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <numeric>
#include <sstream>

namespace shapegen {

namespace fs = std::filesystem;

const double LADDER[7] = { 0.6, 0.9, 1.3, 2.0, 3.0, 4.0, 5.0 };
const RingPoint RING_PROFILE[6] = { { -0.060, 0.025 }, { -0.060, 0.0 }, { 0.014, 0.0 }, { 0.014, 0.044 }, { 0.0, 0.052 }, { 0.0, 0.070 } };
const char *const FINISHES[8] = { "skin", "foam", "stiffened", "nozzle", "metal", "tiles", "blanket", "composite" };
const Tint PALETTE[10] = {
	{ "white", { 0.93, 0.93, 0.92 } },    // the tanks' paint
	{ "black", { 0.05, 0.05, 0.055 } },   // the roll pattern's quarters
	{ "grey", { 0.36, 0.37, 0.38 } },     // the decoupler's frame
	{ "silver", { 0.92, 0.92, 0.95 } },   // a tank's bare domes
	{ "metal", { 1.0, 1.0, 1.0 } },
	{ "band", { 0.80, 0.78, 0.72 } },     // the separation band
	{ "primer", { 0.50, 0.56, 0.30 } },
	{ "yellow", { 0.80, 0.56, 0.05 } },
	{ "orange", { 0.80, 0.42, 0.16 } },   // smooth foam
	{ "natural", { 1.0, 1.0, 1.0 } },     // the material's own colour (tiles, foam, blanket, composite)
};
const Build BUILDS[3] = { { "light", 12.0 }, { "tiles", 21.0 }, { "heavy", 35.0 } };
const char *const KINDS[5] = { "loft", "panel", "revolution", "fairing", "plate" };

bool OnLadder (double d)
{
	for (double L : LADDER) if (std::fabs (d - L) < 1e-6) return true;
	return false;
}
int Sides (double d) { return d <= 1.3 + 1e-6 ? 48 : d <= 3.0 + 1e-6 ? 64 : 96; }
bool IsKind (const std::string &k) { for (const char *x : KINDS) if (k == x) return true; return false; }

namespace {

	constexpr double PI = 3.14159265358979323846;
	constexpr double RAD = PI / 180.0;
	constexpr unsigned NOCOLLIDE = 0x100;

	// ---- small vector maths --------------------------------------------------------------------

	Vec3 Add (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	Vec3 Mul (const Vec3 &a, double s) { return Vec3{ a[0] * s, a[1] * s, a[2] * s }; }
	double Dot (const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
	Vec3 Cross (const Vec3 &a, const Vec3 &b) { return Vec3{ a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
	double Len (const Vec3 &a) { return std::sqrt (Dot (a, a)); }
	Vec3 Unit (const Vec3 &a) { double l = Len (a); return l > 1e-300 ? Mul (a, 1.0 / l) : Vec3{ 0, 0, 0 }; }
	Vec3 Lerp (const Vec3 &a, const Vec3 &b, double t) { return Add (a, Mul (Sub (b, a), t)); }
	double Rn (double x, double q) { double r = std::round (x * q) / q; return r == 0 ? 0.0 : r; }
	Vec3 Rn3 (const Vec3 &v, double q) { return Vec3{ Rn (v[0], q), Rn (v[1], q), Rn (v[2], q) }; }
	double Clamp (double x, double a, double b) { return std::max (a, std::min (b, x)); }
	double Sgn (double x) { return x < 0 ? -1.0 : 1.0; }

	// ---- the mesh being made -----------------------------------------------------------------------

	struct Tri { Vec3 a, b, c; };
	using Soup = std::vector<Tri>;

	/// A zone's finish and tint
	struct Finish { std::string finish = "skin", tint = "white"; };

	struct Maker {
		Mesh m;
		Soup shell;      // the skin that has mass (area, CG, inertia)
		Soup envelope;   // the closed outer surface (volume)

		int Mat (const Finish &f)
		{
			std::string name = f.tint + "_" + f.finish;
			for (size_t i = 0; i < m.materials.size (); i++) if (m.materials[i].name == name) return (int)i;
			Material mt;
			mt.name = name;
			mt.texture = "Kit\\Stock\\kit_" + f.finish + ".dds";
			mt.rgb = Vec3{ 1, 1, 1 };
			for (const Tint &t : PALETTE) if (f.tint == t.name) mt.rgb = Vec3{ t.rgb[0], t.rgb[1], t.rgb[2] };
			m.materials.push_back (mt);
			return (int)m.materials.size () - 1;
		}
		/// The group of that label and material (made on first use: the groups keep the order they were made in)
		int G (const std::string &label, const Finish &f, unsigned flag = 0)
		{
			int mi = Mat (f);
			for (size_t i = 0; i < m.groups.size (); i++) if (m.groups[i].label == label && m.groups[i].material == mi) return (int)i;
			Group g;
			g.label = label, g.material = mi, g.flag = flag;
			m.groups.push_back (g);
			return (int)m.groups.size () - 1;
		}
		int V (int gi, const Vertex &v) { Group &g = m.groups[gi]; g.vtx.push_back (v); return (int)g.vtx.size () - 1; }
		/// A triangle, turned so that it faces the way its vertices' normals do; dropped if degenerate
		void T (int gi, int a, int b, int c)
		{
			Group &g = m.groups[gi];
			const Vertex &A = g.vtx[a], &B = g.vtx[b], &C = g.vtx[c];
			Vec3 n = Cross (Sub (B.p, A.p), Sub (C.p, A.p));
			if (Len (n) < 1e-10) return;
			Vec3 vn = Add (Add (A.n, B.n), C.n);
			if (Dot (n, vn) < 0) std::swap (b, c);
			g.tri.push_back ({ a, b, c });
		}
	};

	/// A grid of vertices (rows x cols), quads emitted into groups by a chooser; a vertex is copied
	/// into each group that uses it (once)
	struct Grid {
		int rows = 0, cols = 0;
		std::vector<Vertex> v;
		Vertex &at (int r, int c) { return v[(size_t)r * cols + c]; }
		const Vertex &at (int r, int c) const { return v[(size_t)r * cols + c]; }
		void Init (int r, int c) { rows = r, cols = c; v.assign ((size_t)r * c, Vertex{}); }
	};
	/// Emit the quads of a grid; zone (r, c) -> group index (or -1: none); soups: where its triangles also go
	void Emit (Maker &mk, const Grid &g, const std::function<int (int, int)> &zone, Soup *shell, Soup *env)
	{
		std::map<std::pair<int, int>, int> index; // (group, grid vertex) -> the group's vertex
		auto vid = [&](int gi, int r, int c) {
			int k = r * g.cols + c;
			auto it = index.find ({ gi, k });
			if (it != index.end ()) return it->second;
			int i = mk.V (gi, g.at (r, c));
			index[{ gi, k }] = i;
			return i;
		};
		for (int r = 0; r + 1 < g.rows; r++)
			for (int c = 0; c + 1 < g.cols; c++) {
				int gi = zone (r, c);
				const Vertex &a = g.at (r, c), &b = g.at (r, c + 1), &cc = g.at (r + 1, c + 1), &d = g.at (r + 1, c);
				// the soups (oriented by the normals, as the drawn triangles)
				auto soup = [&](const Vertex &x, const Vertex &y, const Vertex &z) {
					Vec3 n = Cross (Sub (y.p, x.p), Sub (z.p, x.p));
					if (Len (n) < 1e-10) return;
					Tri t{ x.p, y.p, z.p };
					if (Dot (n, Add (Add (x.n, y.n), z.n)) < 0) std::swap (t.b, t.c);
					if (shell) shell->push_back (t);
					if (env) env->push_back (t);
				};
				soup (a, b, cc), soup (a, cc, d);
				if (gi < 0) continue;
				int ia = vid (gi, r, c), ib = vid (gi, r, c + 1), ic = vid (gi, r + 1, c + 1), id = vid (gi, r + 1, c);
				mk.T (gi, ia, ib, ic);
				mk.T (gi, ia, ic, id);
			}
	}

	/// A flat polygon (convex or star-shaped about its first point's fan centre) as a fan about centre
	void Fan (Maker &mk, int gi, const Vec3 &centre, const std::vector<Vec3> &ring, const Vec3 &normal, bool uvPlanar, Soup *shell, Soup *env)
	{
		// planar UVs in world units on the plane's two main axes
		int ax = 0;
		for (int i = 1; i < 3; i++) if (std::fabs (normal[i]) > std::fabs (normal[ax])) ax = i;
		int u0 = ax == 0 ? 1 : 0, v0 = ax == 2 ? 1 : 2;
		auto vert = [&](const Vec3 &p) { Vertex v; v.p = p; v.n = normal; v.u = uvPlanar ? p[u0] / TILE : 0; v.v = uvPlanar ? -p[v0] / TILE : 0; return v; };
		int c = gi >= 0 ? mk.V (gi, vert (centre)) : -1;
		int first = -1, prev = -1;
		for (size_t i = 0; i <= ring.size (); i++) {
			const Vec3 &p = ring[i % ring.size ()];
			int cur = gi >= 0 ? (i < ring.size () ? mk.V (gi, vert (p)) : first) : -1;
			if (i == 0) first = cur;
			if (i > 0) {
				const Vec3 &q = ring[i - 1];
				Vec3 n = Cross (Sub (q, centre), Sub (p, centre));
				if (Len (n) > 1e-12) {
					Tri t{ centre, q, p };
					if (Dot (n, normal) < 0) std::swap (t.b, t.c);
					if (shell) shell->push_back (t);
					if (env) env->push_back (t);
				}
				if (gi >= 0) mk.T (gi, c, prev, cur);
			}
			prev = cur;
		}
	}

	// ---- the figures of a closed surface and a shell ------------------------------------------------

	double Volume (const Soup &s)
	{
		double v = 0;
		for (const Tri &t : s) v += Dot (t.a, Cross (t.b, t.c));
		return std::fabs (v) / 6.0;
	}
	double Area (const Soup &s)
	{
		double a = 0;
		for (const Tri &t : s) a += 0.5 * Len (Cross (Sub (t.b, t.a), Sub (t.c, t.a)));
		return a;
	}
	/// A uniform shell's centroid and its principal-axis... (the part's axes) moments per unit mass
	void ShellInertia (const Soup &s, Vec3 &cg, Vec3 &inertia)
	{
		double A = 0;
		Vec3 c{};
		double C[3][3] = {};
		for (const Tri &t : s) {
			double a = 0.5 * Len (Cross (Sub (t.b, t.a), Sub (t.c, t.a)));
			if (a <= 0) continue;
			A += a;
			Vec3 sum = Add (Add (t.a, t.b), t.c);
			c = Add (c, Mul (sum, a / 3.0));
			for (int i = 0; i < 3; i++)
				for (int j = 0; j < 3; j++)
					C[i][j] += a / 12.0 * (t.a[i] * t.a[j] + t.b[i] * t.b[j] + t.c[i] * t.c[j] + sum[i] * sum[j]);
		}
		if (A <= 0) { cg = Vec3{}; inertia = Vec3{}; return; }
		cg = Mul (c, 1.0 / A);
		double Cc[3][3];
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Cc[i][j] = C[i][j] / A - cg[i] * cg[j];
		inertia = Vec3{ Cc[1][1] + Cc[2][2], Cc[0][0] + Cc[2][2], Cc[0][0] + Cc[1][1] };
	}

	// ---- monotone cubic interpolation (Fritsch-Carlson; no overshoot between the points) -----------

	struct Pchip {
		std::vector<double> x, y, d;
		/// dl, dr: the end slopes (NaN: the shape-preserving three-point estimate)
		void Fit (const std::vector<double> &xs, const std::vector<double> &ys, double dl = NAN, double dr = NAN)
		{
			x = xs, y = ys;
			size_t n = x.size ();
			d.assign (n, 0.0);
			if (n < 2) return;
			std::vector<double> h (n - 1), del (n - 1);
			for (size_t k = 0; k + 1 < n; k++) { h[k] = x[k + 1] - x[k]; del[k] = (y[k + 1] - y[k]) / h[k]; }
			if (n == 2) d[0] = d[1] = del[0];
			else {
				for (size_t k = 1; k + 1 < n; k++) {
					if (del[k - 1] * del[k] <= 0) d[k] = 0;
					else {
						double w1 = 2 * h[k] + h[k - 1], w2 = h[k] + 2 * h[k - 1];
						d[k] = (w1 + w2) / (w1 / del[k - 1] + w2 / del[k]);
					}
				}
				auto end = [](double h0, double h1, double d0, double d1) {
					double e = ((2 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
					if (Sgn (e) != Sgn (d0) || d0 == 0) return 0.0;
					if (Sgn (d0) != Sgn (d1) && std::fabs (e) > 3 * std::fabs (d0)) return 3 * d0;
					return e;
				};
				d[0] = end (h[0], h[1], del[0], del[1]);
				d[n - 1] = end (h[n - 2], h[n - 3], del[n - 2], del[n - 3]);
			}
			if (!std::isnan (dl)) d[0] = dl;
			if (!std::isnan (dr)) d[n - 1] = dr;
		}
		double Eval (double t) const
		{
			size_t n = x.size ();
			if (n == 0) return 0;
			if (n == 1) return y[0];
			t = Clamp (t, x.front (), x.back ());
			size_t k = std::upper_bound (x.begin (), x.end (), t) - x.begin ();
			k = k == 0 ? 0 : std::min (k - 1, n - 2);
			double h = x[k + 1] - x[k], s = (t - x[k]) / h;
			double h00 = (1 + 2 * s) * (1 - s) * (1 - s), h10 = s * (1 - s) * (1 - s), h01 = s * s * (3 - 2 * s), h11 = s * s * (s - 1);
			return h00 * y[k] + h10 * h * d[k] + h01 * y[k + 1] + h11 * h * d[k + 1];
		}
	};

	// ---- formatting --------------------------------------------------------------------------------

	std::string Fmt (double x, int digits)
	{
		char buf[64];
		snprintf (buf, sizeof (buf), "%.*f", digits, x);
		std::string s = buf;
		if (s.find ('.') != std::string::npos) {
			while (!s.empty () && s.back () == '0') s.pop_back ();
			if (!s.empty () && s.back () == '.') s.pop_back ();
		}
		if (s == "-0" || s.empty () || s == "-") s = "0";
		return s;
	}

	// ---- parameters ------------------------------------------------------------------------------

	struct P {
		const json &j;
		std::string *err;
		bool ok = true;
		bool Fail (const std::string &s) { if (ok && err) *err = s; ok = false; return false; }
		double Num (const char *k, double def, double lo, double hi, bool clamp = false)
		{
			if (!j.is_object () || !j.contains (k) || j[k].is_null ()) return def;
			if (!j[k].is_number ()) { Fail (std::string ("\"") + k + "\" is not a number"); return def; }
			double x = j[k].get<double> ();
			if (!std::isfinite (x)) { Fail (std::string ("\"") + k + "\" is not a number"); return def; }
			if (x < lo || x > hi) {
				if (clamp) return Clamp (x, lo, hi);
				char buf[160];
				snprintf (buf, sizeof (buf), "\"%s\" is %g: it must be from %g to %g", k, x, lo, hi);
				Fail (buf);
				return def;
			}
			return x;
		}
		bool Bool (const char *k, bool def) { return j.is_object () && j.contains (k) && j[k].is_boolean () ? j[k].get<bool> () : def; }
		std::string Str (const char *k, const std::string &def, std::initializer_list<const char *> allowed)
		{
			if (!j.is_object () || !j.contains (k) || j[k].is_null ()) return def;
			if (!j[k].is_string ()) { Fail (std::string ("\"") + k + "\" is not a word"); return def; }
			std::string s = j[k].get<std::string> ();
			if (allowed.size ()) {
				for (const char *a : allowed) if (s == a) return s;
				std::string l;
				for (const char *a : allowed) l += (l.empty () ? "" : ", ") + std::string (a);
				Fail (std::string ("\"") + k + "\" is \"" + s + "\": one of " + l);
				return def;
			}
			return s;
		}
	};
	constexpr double QL = 1e4;   // lengths kept to 0.1 mm
	constexpr double QA = 1e2;   // angles to 0.01 deg

	bool IsFinish (const std::string &f) { for (const char *x : FINISHES) if (f == x) return true; return false; }
	bool IsTint (const std::string &t) { for (const Tint &x : PALETTE) if (t == x.name) return true; return false; }
	double Areal (const std::string &b) { for (const Build &x : BUILDS) if (b == x.name) return x.areal; return BUILDS[0].areal; }

	/// a zone's finish (canonical: {finish, tint} plus the zone's own numbers)
	bool CanonFinish (const json &in, json &out, const std::string &defFinish, const std::string &defTint, std::string *err)
	{
		std::string f = in.is_object () && in.contains ("finish") && in["finish"].is_string () ? in["finish"].get<std::string> () : defFinish;
		std::string t = in.is_object () && in.contains ("tint") && in["tint"].is_string () ? in["tint"].get<std::string> () : defTint;
		if (!IsFinish (f)) { if (err) *err = "no finish \"" + f + "\" (skin, foam, stiffened, nozzle, metal, tiles, blanket, composite)"; return false; }
		if (!IsTint (t)) { if (err) *err = "no tint \"" + t + "\" in the kit's palette"; return false; }
		out["finish"] = f, out["tint"] = t;
		return true;
	}
	Finish FinishOf (const json &j, const char *defFinish = "skin", const char *defTint = "white")
	{
		Finish f;
		f.finish = j.is_object () && j.contains ("finish") ? j["finish"].get<std::string> () : defFinish;
		f.tint = j.is_object () && j.contains ("tint") ? j["tint"].get<std::string> () : defTint;
		return f;
	}
	/// the natural tint for a finish that carries its own colour
	std::string DefTint (const std::string &finish) { return finish == "skin" || finish == "stiffened" ? "white" : finish == "metal" || finish == "nozzle" ? "metal" : "natural"; }

	// ---- the standard joint ring -------------------------------------------------------------------

	/// The ring at a joint plane z0 of a part on the +z (up) or -z side of it, centred at (0, cy):
	/// as partlib.joint_ring draws it (each profile segment flat across, smooth around)
	void JointRing (Maker &mk, double diameter, double z0, bool up, double cy, int sides, double a0deg = 0, double a1deg = 360)
	{
		const double R = diameter / 2;
		const int n = sides;
		const bool full = std::fabs (a1deg - a0deg - 360) < 1e-9;
		const int cols = (int)std::lround ((a1deg - a0deg) / 360.0 * n);
		const double dz = up ? 1.0 : -1.0;
		const int k = std::max (1, (int)std::lround (2 * PI * R / TILE));
		int gi = mk.G ("rings", Finish{ "metal", "metal" });
		// the profile, from the flange's inner edge to the lip, as (r, z)
		std::vector<std::pair<double, double>> prof;
		for (const RingPoint &p : RING_PROFILE) prof.push_back ({ R + p.dr, z0 + dz * p.dz });
		if (!up) std::reverse (prof.begin (), prof.end ());
		double arc = 0;
		for (size_t s = 0; s + 1 < prof.size (); s++) {
			double r0 = prof[s].first, z0s = prof[s].second, r1 = prof[s + 1].first, z1s = prof[s + 1].second;
			double seg = std::hypot (r1 - r0, z1s - z0s);
			// the segment's outward normal in the (r, z) plane: the profile runs with the part on its left
			double nr = (z1s - z0s) / seg, nz = -(r1 - r0) / seg;
			Grid g;
			g.Init (2, cols + 1);
			for (int row = 0; row < 2; row++)
				for (int c = 0; c <= cols; c++) {
					double a = (a0deg + (a1deg - a0deg) * c / cols) * RAD;
					double r = row ? r1 : r0, z = row ? z1s : z0s;
					Vertex &v = g.at (row, c);
					v.p = Vec3{ r * std::cos (a), cy + r * std::sin (a), z };
					v.n = Unit (Vec3{ nr * std::cos (a), nr * std::sin (a), nz });
					v.u = (a / (2 * PI)) * k;
					v.v = -(arc + (row ? seg : 0)) / TILE;
				}
			arc += seg;
			Emit (mk, g, [&](int, int) { return gi; }, nullptr, nullptr);
		}
		(void)full;
		// the bolt row on the lip: hexagonal heads, one every other side, on the facets' middles
		int bi = mk.G ("ring_bolts", Finish{ "metal", "metal" }, NOCOLLIDE);
		const int nb = n / 2;
		const double rb = (R + RING_PROFILE[2].dr) * std::cos (PI / n), zb = z0 + dz * RING_BOLT_DZ;
		const double br = 0.0075, bh = 0.006;
		for (int b = 0; b < nb; b++) {
			double a = 180.0 / n + 360.0 * b / nb;
			if (!full) {
				double lo = a0deg, hi = a1deg, aa = a;
				while (aa < lo) aa += 360;
				while (aa >= lo + 360) aa -= 360;
				if (aa > hi) continue;
				a = aa;
			}
			double ar = a * RAD;
			Vec3 radial{ std::cos (ar), std::sin (ar), 0 }, tang{ -std::sin (ar), std::cos (ar), 0 }, ax{ 0, 0, 1 };
			Vec3 base = Add (Vec3{ 0, cy, zb }, Mul (radial, rb));
			// six sides and a top: partlib.bolt (a lathe of (r, 0), (r, h), (0, h) on 6 sides) turned outwards
			std::vector<Vec3> lo, hi;
			for (int i = 0; i < 6; i++) {
				double t = 2 * PI * i / 6;
				// (the head's own frame: its axis along radial; its first vertex along -z after partlib's turn)
				Vec3 off = Add (Mul (tang, br * std::sin (t)), Mul (ax, -br * std::cos (t)));
				lo.push_back (Add (base, off));
				hi.push_back (Add (Add (base, off), Mul (radial, bh)));
			}
			for (int i = 0; i < 6; i++) {
				int j = (i + 1) % 6;
				Vec3 fn = Unit (Cross (Sub (hi[i], lo[i]), Sub (lo[j], lo[i])));
				Vec3 mid = Mul (Add (lo[i], lo[j]), 0.5);
				if (Dot (fn, Sub (mid, base)) < 0) fn = Mul (fn, -1);
				auto vx = [&](const Vec3 &p) { Vertex v; v.p = p; v.n = fn; v.u = (p[0] + p[1]) / TILE; v.v = -p[2] / TILE; return mk.V (bi, v); };
				int A = vx (lo[i]), B = vx (lo[j]), C = vx (hi[j]), D = vx (hi[i]);
				mk.T (bi, A, B, C), mk.T (bi, A, C, D);
			}
			Vertex tv;
			tv.n = radial;
			tv.p = Add (base, Mul (radial, bh));
			tv.u = tv.v = 0;
			int c = mk.V (bi, tv);
			std::vector<int> top;
			for (int i = 0; i < 6; i++) { Vertex v = tv; v.p = hi[i]; v.u = (hi[i][0] + hi[i][1]) / TILE; v.v = -hi[i][2] / TILE; top.push_back (mk.V (bi, v)); }
			for (int i = 0; i < 6; i++) mk.T (bi, c, top[i], top[(i + 1) % 6]);
		}
	}

	void AddHull (std::vector<std::vector<Vec3>> &hulls, const std::vector<Vec3> &pts);

	/// The ring's hulls: the flange's outer face at the joint plane and the skin line at the lip; solid
	/// (one hull), or for a hollow part sectors of the annulus out from the flange's inner edge
	void RingHulls (std::vector<std::vector<Vec3>> &hulls, double diameter, double z0, bool up, double cy, int n, double a0, double a1, bool hollow)
	{
		const double R = diameter / 2, dz = up ? 1.0 : -1.0, Rf = R + RING_PROFILE[2].dr, Ri = R + RING_PROFILE[0].dr;
		const int cols = (int)std::lround ((a1 - a0) / 360.0 * n);
		const bool full = cols == n;
		if (!hollow && full) {
			int H = n;
			while (H > 36 && H % 2 == 0) H /= 2;
			std::vector<Vec3> h;
			for (int i = 0; i < H; i++) {
				double a = 2 * PI * i / H;
				h.push_back (Rn3 (Vec3{ Rf * std::cos (a), cy + Rf * std::sin (a), z0 }, QL));
				h.push_back (Rn3 (Vec3{ R * std::cos (a), cy + R * std::sin (a), z0 + dz * RING_LIP }, QL));
			}
			hulls.push_back (h);
			return;
		}
		// sectors: the inner edge's chord within 3 cm of its arc, at most 45 degrees
		int sectors = cols;
		for (int s = 1; s <= cols; s++) {
			if (cols % s) continue;
			double half = (a1 - a0) / s / 2 * RAD;
			if (Ri * (1 - std::cos (half)) <= 0.03 && half <= PI / 4 + 1e-9) { sectors = s; break; }
		}
		int per = cols / sectors;
		for (int s = 0; s < sectors; s++) {
			std::vector<Vec3> h;
			for (int c = s * per; c <= (s + 1) * per; c++) {
				double a = (a0 + (a1 - a0) * c / cols) * RAD;
				h.push_back (Vec3{ Rf * std::cos (a), cy + Rf * std::sin (a), z0 });
				h.push_back (Vec3{ R * std::cos (a), cy + R * std::sin (a), z0 + dz * RING_LIP });
			}
			for (int c : { s * per, (s + 1) * per }) {
				double a = (a0 + (a1 - a0) * c / cols) * RAD;
				h.push_back (Vec3{ Ri * std::cos (a), cy + Ri * std::sin (a), z0 });
				h.push_back (Vec3{ Ri * std::cos (a), cy + Ri * std::sin (a), z0 + dz * RING_LIP });
			}
			AddHull (hulls, h);
		}
	}

	/// The ring band's envelope (a cylinder from the lip to the joint plane, closed there) and hull
	void RingBand (Maker &mk, std::vector<std::vector<Vec3>> &hulls, double diameter, double z0, bool up, double cy, int around, bool hollow = false)
	{
		const double R = diameter / 2, dz = up ? 1.0 : -1.0;
		std::vector<Vec3> lip, joint;
		for (int i = 0; i < around; i++) {
			double a = 2 * PI * i / around;
			lip.push_back (Vec3{ R * std::cos (a), cy + R * std::sin (a), z0 + dz * RING_LIP });
			joint.push_back (Vec3{ R * std::cos (a), cy + R * std::sin (a), z0 });
		}
		for (int i = 0; i < around; i++) {
			int j = (i + 1) % around;
			Vec3 c = Vec3{ 0, cy, z0 + dz * RING_LIP * 0.5 };
			Tri t1{ lip[i], lip[j], joint[j] }, t2{ lip[i], joint[j], joint[i] };
			for (Tri *t : { &t1, &t2 }) {
				Vec3 n = Cross (Sub (t->b, t->a), Sub (t->c, t->a));
				if (Dot (n, Sub (t->a, c)) < 0) std::swap (t->b, t->c);
				mk.envelope.push_back (*t);
			}
		}
		Fan (mk, -1, Vec3{ 0, cy, z0 }, joint, Vec3{ 0, 0, -dz }, false, nullptr, &mk.envelope);
		RingHulls (hulls, diameter, z0, up, cy, around, 0, 360, hollow);
	}

	/// The inside of a fitted end closed by a bulkhead at the flange's inner face
	void RingBulkhead (Maker &mk, double diameter, double z0, bool up, double cy, int sides)
	{
		const double r = diameter / 2 + RING_PROFILE[0].dr, dz = up ? 1.0 : -1.0;
		std::vector<Vec3> ring;
		for (int i = 0; i < sides; i++) {
			double a = 2 * PI * i / sides;
			ring.push_back (Vec3{ r * std::cos (a), cy + r * std::sin (a), z0 + dz * RING_FLANGE });
		}
		int gi = mk.G ("bulkhead", Finish{ "metal", "grey" });
		Fan (mk, gi, Vec3{ 0, cy, z0 + dz * RING_FLANGE }, ring, Vec3{ 0, 0, -dz }, true, nullptr, nullptr);
	}

	/// The hull indices to keep of a ring of n points (at most about 36, the four extremes kept: n is
	/// a multiple of 4)
	int HullStep (int n)
	{
		int step = 1;
		while (n / step > 36 && (n / (step * 2)) % 4 == 0 && n % (step * 2) == 0) step *= 2;
		if (n / step > 36) for (int s = step + 1; s <= n / 4; s++) if (n % s == 0 && (n / s) % 4 == 0 && n / s <= 36) { step = s; break; }
		return step;
	}
	void AddHull (std::vector<std::vector<Vec3>> &hulls, const std::vector<Vec3> &pts)
	{
		std::vector<Vec3> h;
		for (const Vec3 &p : pts) {
			Vec3 q = Rn3 (p, QL);
			bool dup = false;
			for (const Vec3 &o : h) if (std::fabs (o[0] - q[0]) < 1e-9 && std::fabs (o[1] - q[1]) < 1e-9 && std::fabs (o[2] - q[2]) < 1e-9) { dup = true; break; }
			if (!dup) h.push_back (q);
		}
		if (h.size () >= 4) hulls.push_back (h);
	}

	/// Greedy pieces of a run of rings: a piece grows while every ring inside it is within tol of the
	/// straight line between the piece's end rings (vertex by vertex); returns the rings where pieces start
	std::vector<int> Pieces (const std::vector<std::vector<Vec3>> &rings, const std::vector<double> &zs, double tol = 0.02)
	{
		std::vector<int> cuts{ 0 };
		int a = 0;
		int n = (int)rings.size ();
		while (a < n - 1) {
			int b = a + 1;
			while (b + 1 < n) {
				int c = b + 1;
				bool ok = true;
				for (int k = a + 1; k < c && ok; k++) {
					double t = (zs[k] - zs[a]) / (zs[c] - zs[a]);
					for (size_t i = 0; i < rings[k].size () && ok; i++)
						if (Len (Sub (rings[k][i], Lerp (rings[a][i], rings[c][i], t))) > tol) ok = false;
				}
				if (!ok) break;
				b = c;
			}
			cuts.push_back (b);
			a = b;
		}
		return cuts;
	}

	// ======================================================================================
	// loft

	struct LoftSec { double z, a, bu, bl, raise, nu, nl; bool sharp; };

	struct LoftEnd { std::string end; double fit = 0, blunt = 1; };

	bool CanonLoft (const json &in, json &out, std::string *err)
	{
		P p{ in, err };
		if (!in.is_object () || !in.contains ("sections") || !in["sections"].is_array () || in["sections"].size () < 2) {
			if (err) *err = "a loft needs at least two sections";
			return false;
		}
		json ends[2];
		for (int e = 0; e < 2; e++) {
			const char *k = e ? "fwd" : "aft";
			json ej = in.contains (k) && in[k].is_object () ? in[k] : json::object ();
			P q{ ej, err };
			std::string end = q.Str ("end", e ? "point" : "ring", { "point", "flat", "open", "ring" });
			json o = json::object ();
			o["end"] = end;
			if (end == "ring") {
				double fit = q.Num ("fit", 3.0, 0, 100);
				if (q.ok && !OnLadder (fit)) { q.Fail ("a fitted end's diameter must be on the kit's ladder (0.6, 0.9, 1.3, 2.0, 3.0, 4.0, 5.0)"); }
				o["fit"] = Rn (fit, QL);
			}
			if (end == "point") o["blunt"] = Rn (q.Num ("blunt", 1.0, 0, 1, true), 1e3);
			if (!q.ok) return false;
			ends[e] = o;
		}
		if (ends[0]["end"] == "point" && ends[1]["end"] == "point" && in["sections"].size () < 3) { if (err) *err = "a loft pointed at both ends needs a section between them"; return false; }
		json secs = json::array ();
		double lastZ = -1e30;
		const json &S = in["sections"];
		for (size_t i = 0; i < S.size (); i++) {
			P q{ S[i], err };
			json s = json::object ();
			double z = q.Num ("at", 0, -1e3, 1e3);
			double w = q.Num ("width", 1.0, 0.0, 100);
			double h = q.Num ("height", w, 0.0, 100);
			double up = q.Num ("upper", h / 2, 0.0, 50), lo = q.Num ("lower", h / 2, 0.0, 50);
			double ex = q.Num ("exponent", 2.0, 2.0, 8.0, true);
			double rs = q.Num ("raise", 0.0, -50, 50);
			bool flat = q.Bool ("flatBottom", false), sharp = q.Bool ("sharp", false);
			if (!q.ok) return false;
			bool endSec = i == 0 || i + 1 == S.size ();
			const json &E = ends[i == 0 ? 0 : 1];
			if (endSec && E["end"] == "ring") { w = E["fit"].get<double> (); up = lo = w / 2; ex = 2; flat = false; }
			bool point = endSec && E["end"] == "point";
			if (!point && (w < 0.01 || up < 0.005 || lo < 0.005)) { if (err) *err = "section " + std::to_string (i + 1) + " is too small (width and height at least 1 cm)"; return false; }
			double gap = (i > 0 && ((i == 1 && ends[0]["end"] == "ring") || (i + 1 == S.size () && ends[1]["end"] == "ring"))) ? 0.15 : 0.02;
			if (i > 0 && z < lastZ + gap) { if (err) *err = "the sections must go forward along the spine, at least " + Fmt (gap * 100, 0) + " cm apart (section " + std::to_string (i + 1) + ")"; return false; }
			lastZ = z;
			s["at"] = Rn (z, QL), s["width"] = Rn (w, QL), s["upper"] = Rn (up, QL), s["lower"] = Rn (lo, QL);
			s["exponent"] = Rn (ex, 1e3), s["raise"] = Rn (rs, QL);
			if (flat) s["flatBottom"] = true;
			if (sharp && !endSec) s["sharp"] = true;
			secs.push_back (s);
		}
		out = json::object ();
		out["sections"] = secs;
		out["aft"] = ends[0], out["fwd"] = ends[1];
		// the skin's zones
		json sk = in.contains ("skin") && in["skin"].is_object () ? in["skin"] : json::object ();
		json so = json::object ();
		if (!CanonFinish (sk, so, "skin", "white", err)) return false;
		if (sk.contains ("belly") && sk["belly"].is_object ()) {
			json b = json::object ();
			std::string f = sk["belly"].value ("finish", std::string ("tiles"));
			if (!CanonFinish (sk["belly"], b, "tiles", DefTint (f), err)) return false;
			P q{ sk["belly"], err };
			b["up"] = Rn (q.Num ("up", 1.0, 0.0, 2.0, true), 1e3);
			so["belly"] = b;
		}
		if (sk.contains ("nose") && sk["nose"].is_object ()) {
			json b = json::object ();
			std::string f = sk["nose"].value ("finish", std::string ("composite"));
			if (!CanonFinish (sk["nose"], b, "composite", DefTint (f), err)) return false;
			P q{ sk["nose"], err };
			b["from"] = Rn (q.Num ("from", secs.back ()["at"].get<double> () - 1.0, -1e3, 1e3), QL);
			so["nose"] = b;
		}
		if (sk.contains ("bands") && sk["bands"].is_array () && !sk["bands"].empty ()) {
			json bl = json::array ();
			for (const json &bj : sk["bands"]) {
				json b = json::object ();
				if (!CanonFinish (bj, b, "skin", "black", err)) return false;
				P q{ bj, err };
				double f = q.Num ("from", 0, -1e3, 1e3), t = q.Num ("to", 0, -1e3, 1e3);
				if (!q.ok) return false;
				if (t <= f) { if (err) *err = "a band must end forward of where it starts"; return false; }
				b["from"] = Rn (f, QL), b["to"] = Rn (t, QL);
				bl.push_back (b);
			}
			so["bands"] = bl;
		}
		out["skin"] = so;
		std::string build = p.Str ("build", "light", { "light", "tiles", "heavy" });
		int around = (int)p.Num ("around", 72, 16, 192, true);
		int along = (int)p.Num ("along", 56, 8, 200, true);
		if (!p.ok) return false;
		around = std::max (16, around / 4 * 4);
		out["build"] = build;
		out["around"] = around, out["along"] = along;
		return true;
	}

	int Gcd (int a, int b) { while (b) { int t = a % b; a = b; b = t; } return a; }

	bool MakeLoft (const json &c, Result &r, std::string *err)
	{
		(void)err;
		Maker mk;
		const json &S = c["sections"];
		const size_t ns = S.size ();
		LoftEnd ends[2];
		for (int e = 0; e < 2; e++) {
			const json &E = c[e ? "fwd" : "aft"];
			ends[e].end = E["end"].get<std::string> ();
			if (E.contains ("fit")) ends[e].fit = E["fit"].get<double> ();
			if (E.contains ("blunt")) ends[e].blunt = E["blunt"].get<double> ();
		}
		std::vector<LoftSec> sec;
		for (const json &s : S) {
			LoftSec x;
			x.z = s["at"].get<double> ();
			x.a = s["width"].get<double> () / 2;
			x.bu = s["upper"].get<double> (), x.bl = s["lower"].get<double> ();
			x.raise = s["raise"].get<double> ();
			x.nu = s["exponent"].get<double> ();
			x.nl = s.value ("flatBottom", false) ? 12.0 : x.nu;
			x.sharp = s.value ("sharp", false);
			sec.push_back (x);
		}
		// the skin's stations (a fitted end's skin stops at the ring's lip)
		std::vector<double> zs (ns);
		for (size_t k = 0; k < ns; k++) zs[k] = sec[k].z;
		if (ends[0].end == "ring") zs[0] += RING_LIP;
		if (ends[1].end == "ring") zs[ns - 1] -= RING_LIP;
		const bool tip[2] = { ends[0].end == "point", ends[1].end == "point" };

		// around: the fitted ends' sides (all of them: their least common multiple), else the parameter
		int M = c["around"].get<int> ();
		{
			int l = 0;
			for (const LoftEnd &e : ends)
				if (e.end == "ring") { int s = Sides (e.fit); l = l ? l / Gcd (l, s) * s : s; }
			if (l) M = l <= 192 ? l : std::max (Sides (ends[0].fit), Sides (ends[1].fit));
		}

		// the channels, per run between sharp sections (a point end's last span is the nose curve)
		struct Run { size_t k0, k1; Pchip a, bu, bl, ra, nu, nl; };
		std::vector<Run> runs;
		{
			size_t k0 = tip[0] ? 1 : 0, kEnd = tip[1] ? ns - 2 : ns - 1;
			size_t k = k0;
			while (k < kEnd) {
				size_t k1 = k + 1;
				while (k1 < kEnd && !sec[k1].sharp) k1++;
				{ Run q; q.k0 = k, q.k1 = k1; runs.push_back (q); }
				k = k1;
			}
			if (runs.empty ()) { Run q; q.k0 = q.k1 = k0; runs.push_back (q); } // (one section between two tips)
			for (Run &R : runs) {
				std::vector<double> x, ya, ybu, ybl, yra, ynu, ynl;
				for (size_t q = R.k0; q <= R.k1; q++) {
					x.push_back (zs[q]); ya.push_back (sec[q].a); ybu.push_back (sec[q].bu); ybl.push_back (sec[q].bl);
					yra.push_back (sec[q].raise); ynu.push_back (sec[q].nu); ynl.push_back (sec[q].nl);
				}
				// level ends: at a fitted ring (the skin meets the ring's lip along the axis) and where a nose curve begins
				bool flatL = (R.k0 == 0 && ends[0].end == "ring") || (R.k0 == 1 && tip[0]);
				bool flatR = (R.k1 == ns - 1 && ends[1].end == "ring") || (R.k1 == ns - 2 && tip[1]);
				double dl = flatL ? 0.0 : NAN, dr = flatR ? 0.0 : NAN;
				if (x.size () == 1) { x.push_back (x[0] + 1); ya.push_back (ya[0]); ybu.push_back (ybu[0]); ybl.push_back (ybl[0]); yra.push_back (yra[0]); ynu.push_back (ynu[0]); ynl.push_back (ynl[0]); }
				R.a.Fit (x, ya, dl, dr); R.bu.Fit (x, ybu, dl, dr); R.bl.Fit (x, ybl, dl, dr);
				R.ra.Fit (x, yra, dl, dr); R.nu.Fit (x, ynu); R.nl.Fit (x, ynl);
			}
		}
		// a section's values at z in a run (or in a nose span: e = 0 aft, 1 fwd)
		struct SecVal { double a, bu, bl, ra, nu, nl; };
		auto inRun = [&](const Run &R, double z) {
			return SecVal{ R.a.Eval (z), R.bu.Eval (z), R.bl.Eval (z), R.ra.Eval (z), R.nu.Eval (z), R.nl.Eval (z) };
		};
		auto inNose = [&](int e, double z) {
			size_t kb = e ? ns - 2 : 1, kt = e ? ns - 1 : 0;   // the base of the nose curve, and the tip
			double L = zs[kt] - zs[kb];
			double s = Clamp ((z - zs[kb]) / L, 0.0, 1.0);
			double q = 1.0 + ends[e].blunt;
			double f = std::pow (std::max (0.0, 1.0 - std::pow (s, q)), 1.0 / q);
			const LoftSec &B = sec[kb], &T = sec[kt];
			return SecVal{ B.a * f, B.bu * f, B.bl * f, B.raise + (T.raise - B.raise) * s, B.nu, B.nl };
		};
		auto point = [](const SecVal &v, double th, double z) {
			double cth = std::cos (th), sth = std::sin (th);
			double n = sth >= 0 ? v.nu : v.nl;
			double x = v.a * Sgn (cth) * std::pow (std::fabs (cth), 2.0 / n);
			double y = v.ra + (sth >= 0 ? v.bu * std::pow (std::fabs (sth), 2.0 / v.nu) : -v.bl * std::pow (std::fabs (sth), 2.0 / v.nl));
			return Vec3{ x, y, z };
		};

		// the spans: (z0, z1, evaluator, nose?) in order aft to forward; rings per span
		struct Span { double z0, z1; std::function<SecVal (double)> f; int nose; bool runEnd; };
		std::vector<Span> spans;
		if (tip[0]) spans.push_back (Span{ zs[0], zs[1], [&](double z) { return inNose (0, z); }, 0, true });
		for (const Run &R : runs) {
			const Run *rp = &R;
			for (size_t q = R.k0; q < R.k1; q++) spans.push_back (Span{ zs[q], zs[q + 1], [rp, &inRun](double z) { return inRun (*rp, z); }, -1, q + 1 == R.k1 });
		}
		if (tip[1]) spans.push_back (Span{ zs[ns - 2], zs[ns - 1], [&](double z) { return inNose (1, z); }, 1, true });
		// quads along each span: by its length and how much its outline changes, at least 2 (a nose 8)
		std::vector<double> wgt;
		double wsum = 0;
		for (const Span &sp : spans) {
			double w = 0;
			SecVal prev = sp.f (sp.z0);
			for (int i = 1; i <= 16; i++) {
				double z = sp.z0 + (sp.z1 - sp.z0) * i / 16;
				SecVal v = sp.f (z);
				w += std::sqrt (std::pow (z - (sp.z0 + (sp.z1 - sp.z0) * (i - 1) / 16), 2) + std::pow (v.a - prev.a, 2) + std::pow (v.bu - prev.bu, 2) + std::pow (v.bl - prev.bl, 2) + std::pow (v.ra - prev.ra, 2));
				prev = v;
			}
			wgt.push_back (w), wsum += w;
		}
		const int along = c["along"].get<int> ();

		// the skin: one grid per run of smooth spans (a sharp section, a nose's start: a crease)
		std::vector<std::vector<Vec3>> hullRings; std::vector<double> hullZs;
		std::vector<std::vector<int>> hullCuts;   // per run of the grid: rings where pieces may start
		const json &sk = c["skin"];
		Finish skin = FinishOf (sk);
		int gSkin = mk.G ("skin", skin);
		int gBelly = -1, gNose = -1;
		std::vector<int> gBand;
		int bellyK = 0;
		if (sk.contains ("belly")) { gBelly = mk.G ("belly", FinishOf (sk["belly"])); bellyK = (int)std::lround (sk["belly"]["up"].get<double> () * M / 4); }
		double noseFrom = 1e30;
		if (sk.contains ("nose")) { gNose = mk.G ("nose", FinishOf (sk["nose"])); noseFrom = sk["nose"]["from"].get<double> (); }
		if (sk.contains ("bands")) for (size_t b = 0; b < sk["bands"].size (); b++) gBand.push_back (mk.G ("band" + std::to_string (b + 1), FinishOf (sk["bands"][b])));

		std::vector<std::vector<Vec3>> allRings;   // every ring of the skin, aft to forward (for the end closures)
		std::vector<SecVal> allVals;
		std::vector<double> allZ;
		size_t si = 0;
		std::vector<std::vector<Vec3>> pieceRings; std::vector<double> pieceZ;
		auto flushPieces = [&]() {
			if (pieceRings.size () < 2) { pieceRings.clear (); pieceZ.clear (); return; }
			std::vector<int> cuts = Pieces (pieceRings, pieceZ);
			int step = HullStep (M);
			for (size_t q = 0; q + 1 < cuts.size (); q++) {
				std::vector<Vec3> pts;
				for (int rr : { cuts[q], cuts[q + 1] }) {
					const std::vector<Vec3> &ring = pieceRings[rr];
					for (int i = 0; i < M; i += step) pts.push_back (ring[i]);
				}
				AddHull (r.hulls, pts);
			}
			pieceRings.clear (); pieceZ.clear ();
		};
		while (si < spans.size ()) {
			// a grid of the spans up to the next crease
			size_t sj = si;
			while (sj < spans.size () && !spans[sj].runEnd) sj++;
			if (sj == spans.size ()) sj--;
			std::vector<double> rz;
			std::vector<int> rspan;
			for (size_t q = si; q <= sj; q++) {
				const Span &sp = spans[q];
				int n = std::max (sp.nose >= 0 ? 8 : 2, (int)std::lround (along * wgt[q] / std::max (wsum, 1e-9)));
				for (int i = (q == si ? 0 : 1); i <= n; i++) {
					double t = (double)i / n;
					if (sp.nose == 1) t = std::sin (PI / 2 * t);          // (denser towards the tip)
					else if (sp.nose == 0) t = 1.0 - std::sin (PI / 2 * (1.0 - t));
					rz.push_back (sp.z0 + (sp.z1 - sp.z0) * t);
					rspan.push_back ((int)q);
				}
			}
			Grid g;
			g.Init ((int)rz.size (), M + 1);
			for (int row = 0; row < g.rows; row++) {
				const Span &sp = spans[rspan[row]];
				double z = rz[row];
				// (a ring's values from its own span; a span's first ring from the span itself)
				const Span &spv = (row + 1 < g.rows && rspan[row + 1] != rspan[row] && rz[row] >= spans[rspan[row + 1]].z0 - 1e-12) ? spans[rspan[row + 1]] : sp;
				SecVal v = spv.f (z);
				double zlo = spans[si].z0, zhi = spans[sj].z1;
				double hz = std::min (1e-4, (zhi - zlo) * 1e-3);
				double za = std::max (zlo, z - hz), zb = std::min (zhi, z + hz);
				auto valAt = [&](double zz) {
					for (size_t q = si; q <= sj; q++) if (zz <= spans[q].z1 + 1e-12) return spans[q].f (zz);
					return spans[sj].f (zz);
				};
				SecVal va = valAt (za), vb = valAt (zb);
				bool pole = v.a < 1e-7 && v.bu < 1e-7 && v.bl < 1e-7;
				std::vector<Vec3> ring;
				double arc = 0;
				Vec3 prevP{};
				// the ring's perimeter (for u: arc length, its top at u = 0)
				std::vector<Vec3> P (M + 1);
				for (int i = 0; i <= M; i++) P[i] = point (v, -PI / 2 + 2 * PI * i / M, z);
				double per = 0;
				for (int i = 0; i < M; i++) per += Len (Sub (P[i + 1], P[i]));
				for (int i = 0; i <= M; i++) {
					double th = -PI / 2 + 2 * PI * i / M;
					Vertex &vx = g.at (row, i);
					vx.p = P[i];
					if (i) arc += Len (Sub (P[i], prevP));
					prevP = P[i];
					vx.u = (arc - per / 2) / TILE;
					vx.v = -z / TILE;
					if (pole) {
						// (the tip: along the spine's direction, out of the nose)
						Vec3 c0 = point (va, th, za), c1 = point (vb, th, zb);
						Vec3 dir = Unit (Sub (Vec3{ 0, vb.ra, zb }, Vec3{ 0, va.ra, za }));
						(void)c0; (void)c1;
						vx.n = sp.nose == 0 ? Mul (dir, -1) : dir;
						if (Len (vx.n) < 0.5) vx.n = Vec3{ 0, 0, sp.nose == 0 ? -1.0 : 1.0 };
						continue;
					}
					double h = 1e-5;
					Vec3 dth = Sub (point (v, th + h, z), point (v, th - h, z));
					Vec3 dz = Sub (point (vb, th, zb), point (va, th, za));
					Vec3 n = Unit (Cross (dth, dz));
					Vec3 out = Sub (P[i], Vec3{ 0, v.ra, z });
					if (Dot (n, out) < 0) n = Mul (n, -1);
					if (Len (n) < 0.5) n = Unit (out);
					vx.n = n;
				}
				for (int i = 0; i < M; i++) ring.push_back (P[i]);
				allRings.push_back (ring); allVals.push_back (v); allZ.push_back (z);
				pieceRings.push_back (ring); pieceZ.push_back (z);
			}
			auto zone = [&](int row, int col) {
				double zc = 0.5 * (rz[row] + rz[row + 1]);
				if (gNose >= 0 && zc >= noseFrom) return gNose;
				for (size_t b = 0; b < gBand.size (); b++) {
					const json &B = sk["bands"][b];
					if (zc >= B["from"].get<double> () && zc <= B["to"].get<double> ()) return gBand[b];
				}
				if (gBelly >= 0 && (col < bellyK || col >= M - bellyK)) return gBelly;
				return gSkin;
			};
			Emit (mk, g, zone, &mk.shell, &mk.envelope);
			flushPieces ();
			si = sj + 1;
		}

		// the ends
		for (int e = 0; e < 2; e++) {
			const std::vector<Vec3> &ring = e ? allRings.back () : allRings.front ();
			const SecVal &v = e ? allVals.back () : allVals.front ();
			double z = e ? allZ.back () : allZ.front ();
			double dz = e ? 1.0 : -1.0;
			const LoftSec &es = e ? sec.back () : sec.front ();
			Vec3 ctr{ 0, v.ra, z };
			Node nd;
			nd.id = e ? "fwd" : "aft";
			nd.dir = Vec3{ 0, 0, dz };
			nd.up = Vec3{ 0, 1, 0 };
			const std::string &end = ends[e].end;
			double eq = 2 * std::sqrt (v.a * (v.bu + v.bl) / 2);
			if (end == "point") continue;
			if (end == "flat") {
				int gi = mk.G ("caps", skin);
				Fan (mk, gi, ctr, ring, Vec3{ 0, 0, dz }, true, &mk.shell, &mk.envelope);
				nd.kind = "mount", nd.pos = ctr, nd.size = Rn (std::min (2 * v.a, v.bu + v.bl), 1e3);
			} else if (end == "open") {
				// an intake: the wall turned in, to a dark bulkhead a little way inside
				const double wall = std::min (0.03, 0.3 * std::min (v.a, std::min (v.bu, v.bl)));
				const double depth = std::min ({ 0.6, 0.4 * (sec.back ().z - sec.front ().z), 0.5 * std::fabs (e ? sec[ns - 1].z - sec[ns - 2].z : sec[1].z - sec[0].z) });
				// [shape-edit] (the deep end of the wall follows the skin's own section there: it stays inside it)
				SecVal vd = v;
				{
					double zt = z - dz * depth, bestd = 1e30;
					for (size_t q = 0; q < allZ.size (); q++) if (std::fabs (allZ[q] - zt) < bestd) bestd = std::fabs (allZ[q] - zt), vd = allVals[q];
				}
				int gi = mk.G ("inside", Finish{ "metal", "grey" });
				int gd = mk.G ("bulkhead", Finish{ "composite", "natural" });
				SecVal vi = v;
				vi.a -= wall, vi.bu -= wall, vi.bl -= wall;
				Grid g;
				g.Init (3, M + 1);
				for (int i = 0; i <= M; i++) {
					double th = -PI / 2 + 2 * PI * i / M;
					SecVal vdi = vd;
					vdi.a = std::max (0.005, std::min (vi.a, vd.a - wall)), vdi.bu = std::max (0.005, std::min (vi.bu, vd.bu - wall)), vdi.bl = std::max (0.005, std::min (vi.bl, vd.bl - wall));
					vdi.ra = vd.ra, vdi.nu = vd.nu, vdi.nl = vd.nl;
					Vec3 po = point (v, th, z), pi = point (vi, th, z), pd = point (vdi, th, z - dz * depth);
					Vec3 inward = Unit (Sub (Vec3{ 0, v.ra, z }, po));
					Vertex a, b, cc;
					a.p = po, b.p = pi, cc.p = pd;
					a.n = b.n = Vec3{ 0, 0, dz };   // (the lip faces out of the end)
					cc.n = inward;
					a.u = b.u = cc.u = (double)i / M * (2 * PI * std::max (v.a, v.bu) / TILE);
					a.v = 0, b.v = -wall / TILE, cc.v = -(wall + depth) / TILE;
					g.at (0, i) = a, g.at (1, i) = b, g.at (2, i) = cc;
				}
				// (the lip row and the inner wall need their own normals: two grids)
				Grid lip; lip.Init (2, M + 1);
				Grid wallg; wallg.Init (2, M + 1);
				for (int i = 0; i <= M; i++) {
					lip.at (0, i) = g.at (0, i), lip.at (1, i) = g.at (1, i);
					Vertex w0 = g.at (1, i), w1 = g.at (2, i);
					w0.n = w1.n = g.at (2, i).n;
					wallg.at (0, i) = w0, wallg.at (1, i) = w1;
				}
				Emit (mk, lip, [&](int, int) { return gi; }, &mk.shell, nullptr);
				Emit (mk, wallg, [&](int, int) { return gi; }, &mk.shell, nullptr);
				std::vector<Vec3> in;
				for (int i = 0; i < M; i++) in.push_back (wallg.at (1, i).p);
				Fan (mk, gd, Vec3{ 0, vd.ra, z - dz * depth }, in, Vec3{ 0, 0, dz }, true, &mk.shell, nullptr);
				Fan (mk, -1, ctr, ring, Vec3{ 0, 0, dz }, false, nullptr, &mk.envelope);
				nd.kind = "stack", nd.pos = ctr, nd.size = Rn (eq, 1e3);
			} else { // ring
				double zj = es.z;   // the joint plane
				JointRing (mk, ends[e].fit, zj, e == 0, v.ra, Sides (ends[e].fit));
				RingBulkhead (mk, ends[e].fit, zj, e == 0, v.ra, Sides (ends[e].fit));
				RingBand (mk, r.hulls, ends[e].fit, zj, e == 0, v.ra, M);
				nd.kind = "stack", nd.pos = Vec3{ 0, v.ra, zj }, nd.size = ends[e].fit;
			}
			nd.pos = Rn3 (nd.pos, 1e5);
			r.nodes.push_back (nd);
		}
		(void)hullRings; (void)hullZs; (void)hullCuts;

		// [shape-edit] the cross-section areas along the spine
		for (size_t k = 0; k < allRings.size (); k++) {
			const std::vector<Vec3> &R = allRings[k];
			double A = 0;
			for (size_t i = 0; i < R.size (); i++) { const Vec3 &a = R[i], &b = R[(i + 1) % R.size ()]; A += a[0] * b[1] - b[0] * a[1]; }
			r.areaAlong.push_back ({ allZ[k], std::fabs (A) / 2 });
		}
		// figures
		r.volume = Volume (mk.envelope);
		r.area = Area (mk.shell);
		double areal = Areal (c["build"].get<std::string> ());
		r.mass = r.area * areal * 1.25 * 1.05;
		char buf[200];
		snprintf (buf, sizeof (buf), "skin %.2f m2 x %.0f kg/m2 (%s), frames +25 %%, fittings +5 %%", r.area, areal, c["build"].get<std::string> ().c_str ());
		r.massRule = buf;
		ShellInertia (mk.shell, r.cg, r.inertia);
		r.mesh = std::move (mk.m);
		return true;
	}

	// ======================================================================================
	// panel (wing, tail, fin)

	bool CanonPanel (const json &in, json &out, std::string *err)
	{
		P p{ in, err };
		out = json::object ();
		out["rootChord"] = Rn (p.Num ("rootChord", 4.0, 0.05, 100), QL);
		if (!p.ok) return false;
		json pl = json::array ();
		if (!in.contains ("panels") || !in["panels"].is_array () || in["panels"].empty ()) { if (err) *err = "a panel shape needs at least one panel (span, tip chord, sweep)"; return false; }
		for (const json &pj : in["panels"]) {
			P q{ pj, err };
			json o = json::object ();
			o["span"] = Rn (q.Num ("span", 3.0, 0.05, 100), QL);
			o["tipChord"] = Rn (q.Num ("tipChord", 1.0, 0.0, 100), QL);
			o["sweep"] = Rn (q.Num ("sweep", 0.0, -60, 80), QA);
			o["dihedral"] = Rn (q.Num ("dihedral", 0.0, -30, 30), QA);
			o["twist"] = Rn (q.Num ("twist", 0.0, -15, 15), QA);
			if (!q.ok) return false;
			pl.push_back (o);
		}
		if (pl.back ()["tipChord"].get<double> () < 0.02) pl.back ()["tipChord"] = 0.02;
		for (const json &o : pl) if (o["tipChord"].get<double> () < 0.02) { if (err) *err = "only the last panel's tip may be pointed (a tip chord of at least 2 cm)"; return false; }
		out["panels"] = pl;
		out["thickness"] = Rn (p.Num ("thickness", 0.10, 0.01, 0.4), 1e4);
		out["family"] = p.Str ("family", "symmetric", { "symmetric", "cambered", "wedge", "flat" });
		out["edge"] = p.Str ("edge", "blunt", { "blunt", "sharp" });
		json cl = json::array ();
		if (in.contains ("controls") && in["controls"].is_array ())
			for (const json &cj : in["controls"]) {
				P q{ cj, err };
				double f = q.Num ("from", 0.1, 0, 1), t = q.Num ("to", 0.9, 0, 1), ch = q.Num ("chord", 0.25, 0.05, 0.6);
				if (!q.ok) return false;
				if (t <= f + 0.01) { if (err) *err = "a control surface must span at least 1 % of the wing"; return false; }
				cl.push_back (json{ { "from", Rn (f, 1e4) }, { "to", Rn (t, 1e4) }, { "chord", Rn (ch, 1e4) } });
			}
		for (size_t i = 0; i < cl.size (); i++)
			for (size_t k = i + 1; k < cl.size (); k++)
				if (cl[i]["from"].get<double> () < cl[k]["to"].get<double> () && cl[k]["from"].get<double> () < cl[i]["to"].get<double> ()) { if (err) *err = "control surfaces must not overlap along the span"; return false; }
		out["controls"] = cl;
		out["inset"] = Rn (p.Num ("inset", 0.15, 0.0, 2.0), QL);
		json sk = in.contains ("skin") && in["skin"].is_object () ? in["skin"] : json::object ();
		json so = json::object ();
		if (!CanonFinish (sk, so, "skin", "white", err)) return false;
		if (sk.contains ("lower") && sk["lower"].is_object ()) {
			json b = json::object ();
			std::string f = sk["lower"].value ("finish", std::string ("tiles"));
			if (!CanonFinish (sk["lower"], b, "tiles", DefTint (f), err)) return false;
			so["lower"] = b;
		}
		if (sk.contains ("edge") && sk["edge"].is_object ()) {
			json b = json::object ();
			std::string f = sk["edge"].value ("finish", std::string ("composite"));
			if (!CanonFinish (sk["edge"], b, "composite", DefTint (f), err)) return false;
			P q{ sk["edge"], err };
			b["chord"] = Rn (q.Num ("chord", 0.06, 0.01, 0.3), 1e4);
			so["edge"] = b;
		}
		out["skin"] = so;
		out["build"] = p.Str ("build", "light", { "light", "tiles", "heavy" });
		out["chordPoints"] = (int)p.Num ("chordPoints", 24, 8, 80, true);
		if (p.Str ("hand", "right", { "right", "left" }) == "left") out["hand"] = "left"; // [shape-edit] (a left wing: built upside down in its frame, so that seated on a left side it is the right one's mirror image)
		return p.ok;
	}

	/// The section's half thickness and camber at x (0 leading edge .. 1 trailing edge), per unit chord
	void Section (const std::string &family, const std::string &edge, double t, double x, double &yt, double &yc)
	{
		yc = 0;
		if (family == "wedge") yt = t * std::min (x, 1 - x);
		else if (family == "flat") {
			const double e = 0.08;
			double lead = edge == "blunt" ? std::sqrt (std::min (1.0, x / e)) : std::min (1.0, x / e);
			yt = t / 2 * std::min (lead, std::min (1.0, (1 - x) / e));
		} else {
			if (edge == "blunt") yt = 5 * t * (0.2969 * std::sqrt (x) - 0.1260 * x - 0.3516 * x * x + 0.2843 * x * x * x - 0.1036 * x * x * x * x);
			else yt = 2 * t * x * (1 - x);
			if (family == "cambered") {
				const double m = 0.03, p = 0.4;
				yc = x < p ? m / (p * p) * (2 * p * x - x * x) : m / ((1 - p) * (1 - p)) * ((1 - 2 * p) + 2 * p * x - x * x);
			}
		}
		yt = std::max (0.0, yt);
	}

	/// The strict 2D convex hull (monotone chain) of points, by index
	std::vector<int> Hull2 (const std::vector<std::array<double, 2>> &p)
	{
		std::vector<int> idx (p.size ());
		std::iota (idx.begin (), idx.end (), 0);
		std::sort (idx.begin (), idx.end (), [&](int a, int b) { return p[a][0] < p[b][0] || (p[a][0] == p[b][0] && p[a][1] < p[b][1]); });
		auto cross = [&](int o, int a, int b) { return (p[a][0] - p[o][0]) * (p[b][1] - p[o][1]) - (p[a][1] - p[o][1]) * (p[b][0] - p[o][0]); };
		std::vector<int> h (2 * idx.size ());
		int k = 0;
		for (int i : idx) { while (k >= 2 && cross (h[k - 2], h[k - 1], i) <= 1e-12) k--; h[k++] = i; }
		for (int j = (int)idx.size () - 2, t = k + 1; j >= 0; j--) { int i = idx[j]; while (k >= t && cross (h[k - 2], h[k - 1], i) <= 1e-12) k--; h[k++] = i; }
		h.resize (std::max (0, k - 1));
		return h;
	}

	bool MakePanel (const json &c, Result &r, std::string *err)
	{
		(void)err;
		Maker mk;
		const double cr = c["rootChord"].get<double> (), t = c["thickness"].get<double> (), inset = c["inset"].get<double> ();
		const std::string family = c["family"].get<std::string> (), edge = c["edge"].get<std::string> ();
		const bool sharpLE = edge == "sharp" || family == "wedge";
		// the panel stations: x (span), leading edge z, chord, y offset, twist
		struct St { double x, zle, c, y, tw; int panel; };
		std::vector<St> key{ St{ 0, cr / 2, cr, 0, 0, 0 } };
		for (size_t k = 0; k < c["panels"].size (); k++) {
			const json &pj = c["panels"][k];
			const St &a = key.back ();
			double b = pj["span"].get<double> ();
			key.push_back (St{ a.x + b, a.zle - b * std::tan (pj["sweep"].get<double> () * RAD), pj["tipChord"].get<double> (), a.y + b * std::tan (pj["dihedral"].get<double> () * RAD), pj["twist"].get<double> (), (int)k });
		}
		const double span = key.back ().x;
		auto at = [&](double x) {
			size_t k = 1;
			while (k + 1 < key.size () && x > key[k].x + 1e-12) k++;
			const St &a = key[k - 1], &b = key[k];
			double s = Clamp ((x - a.x) / (b.x - a.x), 0, 1);
			return St{ x, a.zle + (b.zle - a.zle) * s, a.c + (b.c - a.c) * s, a.y + (b.y - a.y) * s, a.tw + (b.tw - a.tw) * s, (int)k - 1 };
		};
		// the span stations: the panels' ends, the control surfaces' ends, at most 1 m apart
		std::vector<double> xs{ -inset, 0.0 };
		if (inset < 1e-6) xs = { 0.0 };
		std::vector<double> marks;
		for (size_t k = 1; k < key.size (); k++) marks.push_back (key[k].x);
		for (const json &cj : c["controls"]) { marks.push_back (cj["from"].get<double> () * span); marks.push_back (cj["to"].get<double> () * span); }
		std::sort (marks.begin (), marks.end ());
		for (double m : marks) {
			double last = xs.back ();
			if (m <= last + 1e-4) continue;
			int n = std::max (1, (int)std::ceil ((m - last) / 1.0 - 1e-9));
			for (int i = 1; i <= n; i++) xs.push_back (last + (m - last) * i / n);
		}
		// the chord stations (cosine spacing, the control surfaces' hinge lines and the edge zone's line exact)
		const int nc = c["chordPoints"].get<int> ();
		std::vector<double> cx;
		for (int i = 0; i <= nc; i++) cx.push_back (0.5 * (1 - std::cos (PI * i / nc)));
		for (const json &cj : c["controls"]) cx.push_back (1.0 - cj["chord"].get<double> ());
		if (c["skin"].contains ("edge")) cx.push_back (c["skin"]["edge"]["chord"].get<double> ());
		if (family == "wedge") cx.push_back (0.5);
		std::sort (cx.begin (), cx.end ());
		cx.erase (std::unique (cx.begin (), cx.end (), [](double a, double b) { return std::fabs (a - b) < 1e-6; }), cx.end ());
		const int NC = (int)cx.size ();
		// a section's 3D points: the wrap from the trailing edge over the top to the leading edge and back
		// under it (2 NC - 1 points; the leading edge once)
		auto sectionPts = [&](const St &s, std::vector<Vec3> &pts, std::vector<std::array<double, 2>> &p2) {
			pts.clear (); p2.clear ();
			double ca = std::cos (s.tw * RAD), sa = std::sin (s.tw * RAD);
			for (int w = 0; w < 2 * NC - 1; w++) {
				int i = w < NC ? NC - 1 - w : w - NC + 1;   // chord index
				bool upper = w < NC;
				double yt, yc;
				Section (family, edge, t, cx[i], yt, yc);
				double y2 = (upper ? yc + yt : yc - yt) * s.c;
				double dz = (0.25 - cx[i]) * s.c;            // from the quarter chord, forward positive
				double dy = y2;
				double dy2 = dy * ca + dz * sa, dz2 = dz * ca - dy * sa;
				Vec3 q{ s.x, s.y + dy2, s.zle - 0.25 * s.c + dz2 };
				pts.push_back (q);
				p2.push_back ({ q[2], q[1] });
			}
		};
		// the skin grid: rows = span stations, cols = the wrap
		const int W = 2 * NC - 1;
		std::vector<St> sts;
		for (double x : xs) { St s = at (std::max (0.0, x)); s.x = x; sts.push_back (s); }
		std::vector<std::vector<Vec3>> P (sts.size ());
		std::vector<std::array<double, 2>> p2;
		for (size_t j = 0; j < sts.size (); j++) sectionPts (sts[j], P[j], p2);
		// normals: across the wrap (one-sided at the trailing edge and at a sharp leading edge) and along the
		// span, turned away from the camber line
		auto chordIdx = [&](int w) { return w < NC ? NC - 1 - w : w - NC + 1; };
		auto normalAt = [&](size_t j, int w, int side, bool upperSheet) {
			int wa = w - 1, wb = w + 1;
			if (side < 0) wb = w; else if (side > 0) wa = w;
			wa = std::max (wa, 0), wb = std::min (wb, W - 1);
			Vec3 tw = Sub (P[j][wb], P[j][wa]);
			size_t ja = j > 0 ? j - 1 : j, jb = j + 1 < P.size () ? j + 1 : j;
			Vec3 ts = Sub (P[jb][w], P[ja][w]);
			Vec3 n = Unit (Cross (ts, tw));
			int i = chordIdx (w);
			Vec3 mid = Mul (Add (P[j][NC - 1 - i], P[j][NC - 1 + i]), 0.5);
			Vec3 ref = Sub (P[j][w], mid);
			if (Len (ref) < 1e-9) {
				if (i == 0) ref = Sub (P[j][w], Mul (Add (P[j][NC - 2], P[j][NC]), 0.5));   // (the leading edge: forward)
				else ref = Vec3{ 0, upperSheet ? 1.0 : -1.0, 0 };                          // (a closed trailing edge)
			}
			if (Dot (n, ref) < 0) n = Mul (n, -1);
			return n;
		};
		const json &sk = c["skin"];
		int gUp = mk.G ("wing", FinishOf (sk));
		int gLo = sk.contains ("lower") ? mk.G ("lower", FinishOf (sk["lower"])) : gUp;
		int gEdge = sk.contains ("edge") ? mk.G ("edge", FinishOf (sk["edge"])) : -1;
		double edgeChord = sk.contains ("edge") ? sk["edge"]["chord"].get<double> () : 0;
		std::vector<int> gCtl;
		for (size_t k = 0; k < c["controls"].size (); k++) gCtl.push_back (mk.G ("ctrl" + std::to_string (k + 1), FinishOf (sk)));
		// (two grids, so the trailing edge and a sharp leading edge are creases: top and bottom)
		for (int side = 0; side < 2; side++) {
			int w0 = side ? NC - 1 : 0, w1 = side ? W - 1 : NC - 1;
			Grid g;
			g.Init ((int)sts.size (), w1 - w0 + 1);
			for (size_t j = 0; j < sts.size (); j++) {
				// u: the distance around the section from the leading edge (negative over the top)
				double total = 0;
				for (int w = w0; w < w1; w++) total += Len (Sub (P[j][w + 1], P[j][w]));
				double arc = 0;
				for (int w = w0; w <= w1; w++) {
					Vertex &v = g.at ((int)j, w - w0);
					v.p = P[j][w];
					int sd = 0;
					if (w == 0) sd = 1; else if (w == W - 1) sd = -1;
					else if (w == NC - 1) sd = sharpLE ? (side ? 1 : -1) : 0;
					v.n = normalAt (j, w, sd, side == 0);
					if (w > w0) arc += Len (Sub (P[j][w], P[j][w - 1]));
					v.u = (side ? arc : -(total - arc)) / TILE;
					v.v = -sts[j].x / TILE;
				}
			}
			auto zone = [&](int row, int col) {
				int w = col + w0;
				int i0 = w < NC ? NC - 1 - w : w - NC + 1, i1 = (w + 1) < NC ? NC - 1 - (w + 1) : (w + 1) - NC + 1;
				double xc = 0.5 * (cx[i0] + cx[i1]);
				double xm = 0.5 * (sts[row].x + sts[row + 1].x) / std::max (span, 1e-9);
				for (size_t k = 0; k < c["controls"].size (); k++) {
					const json &cj = c["controls"][k];
					if (xm > cj["from"].get<double> () && xm < cj["to"].get<double> () && xc > 1.0 - cj["chord"].get<double> ()) return gCtl[k];
				}
				if (gEdge >= 0 && xc < edgeChord) return gEdge;
				return side ? gLo : gUp;
			};
			Emit (mk, g, zone, &mk.shell, &mk.envelope);
		}
		// the root and tip caps (the wrap's outline: pairs of top and bottom points at one chord station)
		for (int e = 0; e < 2; e++) {
			size_t j = e ? sts.size () - 1 : 0;
			int gi = mk.G (e ? "tip" : "root", FinishOf (sk));
			Vec3 n{ e ? 1.0 : -1.0, 0, 0 };
			std::vector<int> top, bot;
			auto vx = [&](const Vec3 &p) { Vertex v; v.p = p; v.n = n; v.u = p[2] / TILE; v.v = -p[1] / TILE; return mk.V (gi, v); };
			for (int i = 0; i < NC; i++) { top.push_back (vx (P[j][NC - 1 - i])); bot.push_back (vx (P[j][NC - 1 + i])); }
			for (int i = 0; i + 1 < NC; i++) {
				Group &g = mk.m.groups[gi];
				Vertex A = g.vtx[top[i]], B = g.vtx[top[i + 1]], C = g.vtx[bot[i + 1]], D = g.vtx[bot[i]];
				mk.T (gi, top[i], top[i + 1], bot[i + 1]);
				mk.T (gi, top[i], bot[i + 1], bot[i]);
				for (const std::array<Vec3, 3> &tr : { std::array<Vec3, 3>{ A.p, B.p, C.p }, std::array<Vec3, 3>{ A.p, C.p, D.p } }) {
					Vec3 nn = Cross (Sub (tr[1], tr[0]), Sub (tr[2], tr[0]));
					if (Len (nn) < 1e-12) continue;
					Tri tt{ tr[0], tr[1], tr[2] };
					if (Dot (nn, n) < 0) std::swap (tt.b, tt.c);
					mk.shell.push_back (tt), mk.envelope.push_back (tt);
				}
			}
		}
		// hulls: the inset, then one per panel (its two end sections' outlines, each convex)
		{
			std::vector<double> hx;
			if (inset > 1e-6) hx.push_back (-inset);
			for (const St &k : key) hx.push_back (k.x);
			for (size_t q = 0; q + 1 < hx.size (); q++) {
				std::vector<Vec3> pts;
				for (double x : { hx[q], hx[q + 1] }) {
					St s = at (std::max (0.0, x)); s.x = x;
					std::vector<Vec3> sp;
					std::vector<std::array<double, 2>> s2;
					sectionPts (s, sp, s2);
					for (int i : Hull2 (s2)) pts.push_back (sp[i]);
				}
				AddHull (r.hulls, pts);
			}
		}
		// the planform (exposed: x from 0 to the tip)
		{
			Planform pf;
			const int N = 2000;
			double S = 0, Sc2 = 0, Sx = 0, Ssw = 0;
			for (int i = 0; i < N; i++) {
				double x0 = span * i / N, x1 = span * (i + 1) / N, xm = 0.5 * (x0 + x1), dx = x1 - x0;
				St s = at (xm), a = at (x0), b = at (x1);
				S += s.c * dx, Sc2 += s.c * s.c * dx, Sx += s.c * xm * dx;
				double zq0 = a.zle - 0.25 * a.c, zq1 = b.zle - 0.25 * b.c;
				Ssw += std::atan2 (zq0 - zq1, dx) * s.c * dx;
			}
			pf.area = S, pf.span = span, pf.mac = Sc2 / S, pf.aspect = span * span / S, pf.sweep = Ssw / S / RAD;
			St m = at (Sx / S);
			pf.cp = Rn3 (Vec3{ Sx / S, m.y, m.zle - 0.25 * pf.mac }, 1e5);
			// its lift direction: the panels' up, tilted by the area-weighted dihedral
			double dih = 0;
			for (size_t k = 0; k + 1 < key.size (); k++) dih += std::atan2 (key[k + 1].y - key[k].y, key[k + 1].x - key[k].x) * 0.5 * (key[k].c + key[k + 1].c) * (key[k + 1].x - key[k].x);
			dih /= S;
			pf.normal = Rn3 (Vec3{ -std::sin (dih), std::cos (dih), 0 }, 1e6);
			pf.area = Rn (pf.area, 1e4), pf.span = Rn (pf.span, 1e4), pf.mac = Rn (pf.mac, 1e4), pf.aspect = Rn (pf.aspect, 1e4), pf.sweep = Rn (pf.sweep, 1e2);
			r.planform = pf;
		}
		// the control surfaces: their hinge lines (on the camber line at the hinge's chord) and areas
		for (size_t k = 0; k < c["controls"].size (); k++) {
			const json &cj = c["controls"][k];
			double f = cj["from"].get<double> () * span, to = cj["to"].get<double> () * span, ch = cj["chord"].get<double> ();
			Control ct;
			ct.id = "ctrl" + std::to_string (k + 1), ct.group = ct.id;
			auto hinge = [&](double x) {
				St s = at (x);
				double yt, yc;
				Section (family, edge, t, 1.0 - ch, yt, yc);
				double dz = (0.25 - (1.0 - ch)) * s.c, dy = yc * s.c;
				double ca = std::cos (s.tw * RAD), sa = std::sin (s.tw * RAD);
				return Rn3 (Vec3{ x, s.y + dy * ca + dz * sa, s.zle - 0.25 * s.c + dz * ca - dy * sa }, 1e5);
			};
			ct.hinge0 = hinge (f), ct.hinge1 = hinge (to);
			double A = 0;
			for (int i = 0; i < 200; i++) { double xm = f + (to - f) * (i + 0.5) / 200; A += at (xm).c * ch * (to - f) / 200; }
			ct.area = Rn (A, 1e4);
			r.controls.push_back (ct);
		}
		// the root: a mount node (into the host along -x; the chord's forward direction is "up")
		Node nd;
		nd.id = "root", nd.kind = "mount", nd.pos = Vec3{ 0, 0, 0 }, nd.dir = Vec3{ -1, 0, 0 }, nd.up = Vec3{ 0, 0, 1 };
		nd.size = Rn (cr, 1e3);
		r.nodes.push_back (nd);

		if (c.value ("hand", std::string ()) == "left") { // [shape-edit] mirrored in y (its thickness)
			auto fy = [](Vec3 &v) { v[1] = v[1] == 0 ? 0.0 : -v[1]; };
			for (Group &g : mk.m.groups) {
				for (Vertex &v : g.vtx) fy (v.p), fy (v.n);
				for (auto &t : g.tri) std::swap (t[1], t[2]);
			}
			for (auto &h : r.hulls) for (Vec3 &q : h) fy (q);
			for (Tri &t : mk.shell) { fy (t.a), fy (t.b), fy (t.c); std::swap (t.b, t.c); }
			for (Tri &t : mk.envelope) { fy (t.a), fy (t.b), fy (t.c); std::swap (t.b, t.c); }
			for (Control &ct : r.controls) fy (ct.hinge0), fy (ct.hinge1);
			if (r.planform) fy (r.planform->cp), fy (r.planform->normal);
		}
		r.volume = Volume (mk.envelope);
		r.area = Area (mk.shell);
		double areal = Areal (c["build"].get<std::string> ());
		r.mass = r.area * areal * 1.6 * 1.05;
		char buf[200];
		snprintf (buf, sizeof (buf), "skin %.2f m2 x %.0f kg/m2 (%s), spars and ribs +60 %%, fittings +5 %%", r.area, areal, c["build"].get<std::string> ().c_str ());
		r.massRule = buf;
		ShellInertia (mk.shell, r.cg, r.inertia);
		r.mesh = std::move (mk.m);
		return true;
	}

	// ======================================================================================
	// bodies of revolution and fairings

	/// A profile: radius at z over [0, L]; its samples
	struct Profile {
		std::vector<double> r, z;   // samples, base to top
	};

	/// The outline r(s) of a profile preset over s in [0, 1] from the base (1) to the top (r1 / r0 ...)
	double Preset (const std::string &kind, double r0, double r1, double L, double z, const json &c)
	{
		double s = Clamp (z / L, 0, 1);
		if (kind == "cone") return r0 + (r1 - r0) * s;
		if (kind == "parabola") return r1 + (r0 - r1) * (1 - s * s);
		if (kind == "ogive") {
			// a tangent ogive of base (r0 - r1) and length L, set on r1
			double R = r0 - r1;
			if (std::fabs (R) < 1e-9) return r0;
			double sgn = R < 0 ? -1 : 1;
			R = std::fabs (R);
			double rho = (R * R + L * L) / (2 * R);
			double v = std::sqrt (std::max (0.0, rho * rho - z * z)) + R - rho;
			return r1 + sgn * std::max (0.0, v);
		}
		if (kind == "spherecap") {
			// a dome of base r0 and height L (L <= r0)
			double h = std::min (L, r0);
			double Rs = (r0 * r0 + h * h) / (2 * h);
			double zc = h - Rs;
			return std::sqrt (std::max (0.0, Rs * Rs - (z - zc) * (z - zc)));
		}
		if (kind == "twocone") {
			double br = c["break"][0].get<double> (), bz = c["break"][1].get<double> ();
			double rb = r1 + (r0 - r1) * br;
			if (s <= bz) return r0 + (rb - r0) * (bz > 0 ? s / bz : 1);
			return rb + (r1 - rb) * (bz < 1 ? (s - bz) / (1 - bz) : 1);
		}
		return r0;
	}

	bool CanonRevolution (const json &in, json &out, std::string *err, bool fairing)
	{
		P p{ in, err };
		out = json::object ();
		if (fairing) {
			double d = p.Num ("diameter", 3.0, 0, 100);
			if (p.ok && !OnLadder (d)) p.Fail ("a fairing's diameter must be on the kit's ladder (it sits on a ring)");
			out["diameter"] = Rn (d, QL);
			out["cylinder"] = Rn (p.Num ("cylinder", 4.0, 0.1, 100, true), QL);
			out["nose"] = Rn (p.Num ("nose", 4.0, 0.2, 100), QL);
			out["profile"] = p.Str ("profile", "ogive", { "ogive", "cone", "parabola" });
			out["tip"] = Rn (p.Num ("tip", 0.25 * d / 3.0 * 1.2, 0.0, 10), QL);
			int pet = (int)p.Num ("petals", 2, 2, 3);
			out["petals"] = pet;
			out["wall"] = Rn (p.Num ("wall", 0.03, 0.005, 0.2), QL);
			if (!p.ok) return false;
			if (out["tip"].get<double> () > 0.45 * d) { if (err) *err = "the fairing's tip radius is more than its nose can hold"; return false; }
		} else {
			std::string prof = p.Str ("profile", "cone", { "cone", "ogive", "parabola", "spherecap", "twocone", "curve" });
			out["profile"] = prof;
			double d = p.Num ("diameter", 2.0, 0.02, 100);
			double top = p.Num ("top", 0.0, 0.0, 100);
			double L = p.Num ("length", 2.0, 0.02, 200);
			if (!p.ok) return false;
			if (prof == "spherecap") { top = 0; L = std::min (L, d / 2); }
			out["diameter"] = Rn (d, QL), out["top"] = Rn (top, QL), out["length"] = Rn (L, QL);
			if (top < 1e-6) out["tip"] = Rn (p.Num ("tip", 0.0, 0.0, d / 2 * 0.9), QL);
			if (prof == "twocone") {
				json b = in.contains ("break") && in["break"].is_array () && in["break"].size () == 2 && in["break"][0].is_number () && in["break"][1].is_number () ? in["break"] : json::array ({ 0.6, 0.4 });
				out["break"] = json::array ({ Rn (Clamp (b[0].get<double> (), 0, 1.5), 1e4), Rn (Clamp (b[1].get<double> (), 0.05, 0.95), 1e4) });
			}
			if (prof == "curve") {
				if (!in.contains ("points") || !in["points"].is_array () || in["points"].size () < 2) { if (err) *err = "a drawn profile needs at least two points [r, z]"; return false; }
				json pts = json::array ();
				double lastZ = -1;
				for (const json &q : in["points"]) {
					if (!q.is_array () || q.size () != 2 || !q[0].is_number () || !q[1].is_number ()) { if (err) *err = "a profile point is [r, z]"; return false; }
					double rr = q[0].get<double> (), zz = q[1].get<double> ();
					if (rr < 0 || zz <= lastZ + 1e-3) { if (err) *err = "a drawn profile's points go up the axis (z rising), with r >= 0"; return false; }
					lastZ = zz;
					pts.push_back (json::array ({ Rn (rr, QL), Rn (zz, QL) }));
				}
				if (std::fabs (pts[0][1].get<double> ()) > 1e-9) { if (err) *err = "a drawn profile starts at z = 0"; return false; }
				out["points"] = pts;
				out["diameter"] = Rn (2 * pts[0][0].get<double> (), QL);
				out["top"] = Rn (2 * pts.back ()[0].get<double> (), QL);
				out["length"] = pts.back ()[1];
				if (out["diameter"].get<double> () < 0.02) { if (err) *err = "a drawn profile's base needs a radius"; return false; }
				if (out["top"].get<double> () > 1e-6) out.erase ("tip");
				else out["tip"] = 0.0;
			}
			bool hollow = p.Bool ("hollow", false);
			if (hollow && out["top"].get<double> () < 1e-6) { if (err) *err = "a hollow body needs an open top (a top diameter)"; return false; }
			if (hollow) out["hollow"] = true, out["wall"] = Rn (p.Num ("wall", 0.03, 0.005, 0.5), QL);
			bool fb = p.Bool ("fitBase", OnLadder (out["diameter"].get<double> ()));
			bool ft = p.Bool ("fitTop", out["top"].get<double> () > 0 && OnLadder (out["top"].get<double> ()));
			if (fb && !OnLadder (out["diameter"].get<double> ())) { if (err) *err = "a fitted base must have a ladder diameter"; return false; }
			if (ft && !OnLadder (out["top"].get<double> ())) { if (err) *err = "a fitted top must have a ladder diameter"; return false; }
			if ((fb ? RING_LIP : 0) + (ft ? RING_LIP : 0) + 0.05 > out["length"].get<double> ()) { if (err) *err = "too short for its rings"; return false; }
			out["fitBase"] = fb, out["fitTop"] = ft;
			if (!p.ok) return false;
		}
		json sk = in.contains ("skin") && in["skin"].is_object () ? in["skin"] : json::object ();
		json so = json::object ();
		if (!CanonFinish (sk, so, "skin", "white", err)) return false;
		if (sk.contains ("bands") && sk["bands"].is_array () && !sk["bands"].empty ()) {
			json bl = json::array ();
			for (const json &bj : sk["bands"]) {
				json b = json::object ();
				if (!CanonFinish (bj, b, "skin", "black", err)) return false;
				P q{ bj, err };
				double f = q.Num ("from", 0, -1e3, 1e3), t = q.Num ("to", 0, -1e3, 1e3);
				if (!q.ok) return false;
				if (t <= f) { if (err) *err = "a band must end above where it starts"; return false; }
				b["from"] = Rn (f, QL), b["to"] = Rn (t, QL);
				bl.push_back (b);
			}
			so["bands"] = bl;
		}
		out["skin"] = so;
		out["build"] = p.Str ("build", "light", { "light", "tiles", "heavy" });
		out["along"] = (int)p.Num ("along", 32, 6, 200, true);
		return p.ok;
	}

	/// The outer profile of a body of revolution or a fairing: samples (r, z) base to top, their
	/// outward normals; the skin's own range (a fitted end's skin stops at the ring's lip)
	struct Outline { std::vector<double> r, z, nr, nz; bool tipPole = false; };

	Outline MakeOutline (const json &c, bool fairing)
	{
		Outline o;
		std::function<double (double)> rf;
		double z0, z1;
		double r0, r1;
		int along = c["along"].get<int> ();
		double tip = c.value ("tip", 0.0);
		if (fairing) {
			r0 = c["diameter"].get<double> () / 2, r1 = 0;
			double cyl = c["cylinder"].get<double> (), nose = c["nose"].get<double> ();
			std::string prof = c["profile"].get<std::string> ();
			z0 = RING_LIP, z1 = cyl + nose;
			rf = [=, &c](double z) { return z <= cyl ? r0 : Preset (prof, r0, 0.0, nose, z - cyl, c); };
		} else {
			std::string prof = c["profile"].get<std::string> ();
			r0 = c["diameter"].get<double> () / 2, r1 = c["top"].get<double> () / 2;
			double L = c["length"].get<double> ();
			z0 = c["fitBase"].get<bool> () ? RING_LIP : 0.0;
			z1 = c["fitTop"].get<bool> () ? L - RING_LIP : L;
			if (prof == "curve") {
				std::vector<double> xs, ys;
				for (const json &q : c["points"]) { ys.push_back (q[0].get<double> ()); xs.push_back (q[1].get<double> ()); }
				auto sp = std::make_shared<Pchip> ();
				sp->Fit (xs, ys);
				rf = [sp](double z) { return std::max (0.0, sp->Eval (z)); };
			} else {
				// (a fitted end: the profile spans the skin's own range)
				double a = z0, b = z1;
				rf = [=, &c](double z) { return Preset (prof, r0, r1, b - a, z - a, c); };
			}
		}
		// the tip's sphere (a pointed top blunted with radius tip): where the profile's normal reaches the axis at tip
		double zt = z1;
		double zcap = z1, zc = z1;
		bool pole = rf (z1) < 1e-6;
		if (pole && tip > 1e-6) {
			auto g = [&](double z) {
				double h = 1e-5, d = (rf (std::min (z1, z + h)) - rf (std::max (z0, z - h))) / (std::min (z1, z + h) - std::max (z0, z - h));
				return rf (z) * std::sqrt (1 + d * d) - tip;
			};
			double lo = z0, hi = z1;
			if (g (lo) > 0) {
				for (int i = 0; i < 80; i++) { double m = 0.5 * (lo + hi); (g (m) > 0 ? lo : hi) = m; }
				zt = lo;
				double h = 1e-5, d = (rf (zt + h) - rf (zt - h)) / (2 * h);
				double nrm = std::sqrt (1 + d * d);
				zc = zt + tip * d / nrm;      // the sphere's centre on the axis (d < 0)
				zcap = zc + tip;
			}
		}
		// samples: by arc length, denser where it turns
		const int N = 2000;
		std::vector<double> zz, rr, ss{ 0 };
		for (int i = 0; i <= N; i++) { double z = z0 + (zt - z0) * i / N; zz.push_back (z); rr.push_back (rf (z)); }
		std::vector<double> cum{ 0 };
		for (int i = 1; i <= N; i++) {
			double ds = std::hypot (zz[i] - zz[i - 1], rr[i] - rr[i - 1]);
			double turn = 0;
			if (i >= 2) {
				double a1 = std::atan2 (rr[i - 1] - rr[i - 2], zz[i - 1] - zz[i - 2]), a2 = std::atan2 (rr[i] - rr[i - 1], zz[i] - zz[i - 1]);
				turn = std::fabs (a2 - a1);
			}
			double Lp = std::max (zt - z0, 1e-6);
			cum.push_back (cum.back () + ds / Lp + 6.0 * turn / PI);
		}
		int n = std::max (2, along);
		bool capped = pole && tip > 1e-6 && zcap > zt + 1e-9;
		int ncap = capped ? 10 : 0;
		for (int k = 0; k <= n; k++) {
			double target = cum.back () * k / n;
			size_t i = std::lower_bound (cum.begin (), cum.end (), target) - cum.begin ();
			i = std::min (i, (size_t)N);
			double z = zz[i];
			if (k == 0) z = z0;
			if (k == n) z = zt;
			if (!o.z.empty () && z <= o.z.back () + 1e-9) continue;
			o.z.push_back (z), o.r.push_back (rf (z));
		}
		if (capped) {
			// the sphere from the tangent point to the pole
			double a0 = std::atan2 (o.r.back (), o.z.back () - zc);
			for (int k = 1; k <= ncap; k++) {
				double a = a0 * (1.0 - (double)k / ncap);
				o.z.push_back (zc + tip * std::cos (a)), o.r.push_back (tip * std::sin (a));
			}
			o.r.back () = 0;
		}
		if (o.r.back () < 1e-7) { o.r.back () = 0; o.tipPole = true; }
		// normals in the (r, z) plane
		size_t m = o.z.size ();
		o.nr.resize (m), o.nz.resize (m);
		for (size_t k = 0; k < m; k++) {
			size_t a = k ? k - 1 : 0, b = k + 1 < m ? k + 1 : k;
			double dz = o.z[b] - o.z[a], dr = o.r[b] - o.r[a];
			double l = std::hypot (dz, dr);
			o.nr[k] = dz / l, o.nz[k] = -dr / l;
		}
		if (o.tipPole) o.nr[m - 1] = 0, o.nz[m - 1] = 1;
		return o;
	}

	/// The skin of an outline turned about z from a0 to a1 [deg] (n sides over the whole turn): outer, or inner (reversed)
	void Turned (Maker &mk, const Outline &o, int n, double a0, double a1, bool inner, const std::function<int (double)> &zone, Soup *shell, Soup *env)
	{
		const int cols = (int)std::lround ((a1 - a0) / 360.0 * n);
		Grid g;
		g.Init ((int)o.z.size (), cols + 1);
		double arc = 0;
		for (size_t k = 0; k < o.z.size (); k++) {
			if (k) arc += std::hypot (o.z[k] - o.z[k - 1], o.r[k] - o.r[k - 1]);
			double rmean = std::max (o.r[k], 0.05);
			for (int c = 0; c <= cols; c++) {
				double a = (a0 + (a1 - a0) * c / cols) * RAD;
				Vertex &v = g.at ((int)k, c);
				v.p = Vec3{ o.r[k] * std::cos (a), o.r[k] * std::sin (a), o.z[k] };
				double s = inner ? -1 : 1;
				v.n = Unit (Vec3{ s * o.nr[k] * std::cos (a), s * o.nr[k] * std::sin (a), s * o.nz[k] });
				v.u = a * rmean / TILE;       // (world units around at this ring: the texel density holds)
				v.v = -arc / TILE;
			}
		}
		Emit (mk, g, [&](int row, int) { return zone (0.5 * (o.z[row] + o.z[row + 1])); }, shell, env);
	}

	Outline Offset (const Outline &o, double wall)
	{
		Outline in;
		for (size_t k = 0; k < o.z.size (); k++) {
			double r = o.r[k] - wall * o.nr[k], z = o.z[k] - wall * o.nz[k];
			if (r < 0.01) break;
			if (!in.z.empty () && z <= in.z.back () + 1e-6) continue;
			in.r.push_back (r), in.z.push_back (z), in.nr.push_back (o.nr[k]), in.nz.push_back (o.nz[k]);
		}
		return in;
	}

	/// Hulls of a turned outline between angles a0 and a1 (solid, or a wall to the inner outline)
	void TurnedHulls (std::vector<std::vector<Vec3>> &hulls, const Outline &o, const Outline *inner, int n, double a0, double a1)
	{
		// pieces along z: the outline close to straight between their ends
		std::vector<std::vector<Vec3>> rings;
		std::vector<double> zs;
		for (size_t k = 0; k < o.z.size (); k++) { rings.push_back ({ Vec3{ o.r[k], 0, o.z[k] } }); zs.push_back (o.z[k]); }
		std::vector<int> cuts = Pieces (rings, zs, 0.02);
		const int cols = (int)std::lround ((a1 - a0) / 360.0 * n);
		bool full = cols == n;
		int step = 1;
		if (!inner && full) step = HullStep (n);
		auto innerR = [&](double z) {
			if (!inner || inner->z.empty ()) return -1.0;
			if (z < inner->z.front () - 1e-9 || z > inner->z.back () + 1e-9) return -1.0;
			size_t k = std::upper_bound (inner->z.begin (), inner->z.end (), z) - inner->z.begin ();
			if (k == 0) return inner->r.front ();
			if (k >= inner->z.size ()) return inner->r.back ();
			double t = (z - inner->z[k - 1]) / (inner->z[k] - inner->z[k - 1]);
			return inner->r[k - 1] + (inner->r[k] - inner->r[k - 1]) * t;
		};
		// sectors (per piece): the inner wall's chord within 3 cm of its arc, at most 45 degrees, dividing the columns
		auto sectorsFor = [&](double rin) {
			if (!inner && full) return 1;
			for (int s = 1; s <= cols; s++) {
				if (cols % s) continue;
				double half = (a1 - a0) / s / 2 * RAD;
				if ((rin <= 0 || rin * (1 - std::cos (half)) <= 0.03) && half <= PI / 4 + 1e-9) return s;
			}
			return cols;
		};
		for (size_t q = 0; q + 1 < cuts.size (); q++) {
			int ka = cuts[q], kb = cuts[q + 1];
			const int sectors = sectorsFor (std::max (innerR (o.z[ka]), innerR (o.z[kb])));
			const int per = cols / sectors;
			for (int s = 0; s < sectors; s++) {
				std::vector<Vec3> pts;
				for (int k : { ka, kb }) {
					double r = o.r[k], z = o.z[k];
					if (r < 1e-7) { pts.push_back (Vec3{ 0, 0, z }); continue; }
					for (int c = s * per; c <= (s + 1) * per; c += step) {
						if (full && sectors == 1 && c == cols) break;
						double a = (a0 + (a1 - a0) * c / cols) * RAD;
						pts.push_back (Vec3{ r * std::cos (a), r * std::sin (a), z });
					}
					double ri = innerR (z);
					if (!full || sectors > 1) {
						// the inside: the inner wall's chord, or the axis
						for (int c : { s * per, (s + 1) * per }) {
							double a = (a0 + (a1 - a0) * c / cols) * RAD;
							if (ri > 0) pts.push_back (Vec3{ ri * std::cos (a), ri * std::sin (a), z });
						}
						if (ri <= 0) pts.push_back (Vec3{ 0, 0, z });
					}
				}
				AddHull (hulls, pts);
			}
		}
	}

	bool MakeRevolution (const json &c, Result &r, std::string *err)
	{
		(void)err;
		Maker mk;
		Outline o = MakeOutline (c, false);
		const double r0 = c["diameter"].get<double> () / 2, r1 = c["top"].get<double> () / 2, L = c["length"].get<double> ();
		const bool fb = c["fitBase"].get<bool> (), ft = c["fitTop"].get<bool> (), hollow = c.value ("hollow", false);
		int n = 0;
		for (double d : { c["diameter"].get<double> (), c["top"].get<double> () })
			if (d > 0) { int s = Sides (d); n = n ? n / Gcd (n, s) * s : s; }
		if (n > 192) n = std::max (Sides (c["diameter"].get<double> ()), Sides (c["top"].get<double> ()));
		const json &sk = c["skin"];
		Finish skin = FinishOf (sk);
		int gSkin = mk.G ("skin", skin);
		std::vector<int> gBand;
		if (sk.contains ("bands")) for (size_t b = 0; b < sk["bands"].size (); b++) gBand.push_back (mk.G ("band" + std::to_string (b + 1), FinishOf (sk["bands"][b])));
		auto zone = [&](double z) {
			for (size_t b = 0; b < gBand.size (); b++) if (z >= sk["bands"][b]["from"].get<double> () && z <= sk["bands"][b]["to"].get<double> ()) return gBand[b];
			return gSkin;
		};
		Turned (mk, o, n, 0, 360, false, zone, &mk.shell, &mk.envelope);
		for (size_t k = 0; k < o.z.size (); k++) r.areaAlong.push_back ({ o.z[k], n / 2.0 * o.r[k] * o.r[k] * std::sin (2 * PI / n) }); // [shape-edit]
		Outline in;
		const double wall = hollow ? c["wall"].get<double> () : 0;
		if (hollow) {
			in = Offset (o, wall);
			// (to the flange's inner face at a fitted end; to the end plane otherwise)
			double zlo = fb ? RING_FLANGE : 0.0, zhi = ft ? L - RING_FLANGE : L;
			if (!in.z.empty ()) {
				in.z.front () = zlo, in.z.back () = zhi;
				in.nr.front () = in.nr[std::min<size_t> (1, in.nr.size () - 1)], in.nz.front () = 0;
				in.nr.back () = in.nr[in.nr.size () >= 2 ? in.nr.size () - 2 : 0], in.nz.back () = 0;
			}
			int gi = mk.G ("inside", Finish{ "stiffened", "primer" });
			Turned (mk, in, n, 0, 360, true, [&](double) { return gi; }, &mk.shell, nullptr);
		}
		// the ends
		for (int e = 0; e < 2; e++) {
			bool fit = e ? ft : fb;
			double rr = e ? r1 : r0, zj = e ? L : 0.0, dz = e ? 1.0 : -1.0;
			if (rr < 1e-7) continue;                       // (a point)
			Node nd;
			nd.id = e ? "fwd" : "aft", nd.kind = "stack", nd.dir = Vec3{ 0, 0, dz }, nd.up = Vec3{ 0, 1, 0 }, nd.pos = Vec3{ 0, 0, zj };
			nd.size = Rn (2 * rr, 1e3);
			if (fit) {
				JointRing (mk, 2 * rr, zj, e == 0, 0, Sides (2 * rr));
				RingBand (mk, r.hulls, 2 * rr, zj, e == 0, 0, n, hollow);
				if (!hollow) RingBulkhead (mk, 2 * rr, zj, e == 0, 0, Sides (2 * rr));
				else {
					// the flange's face inside: from the inner wall to the flange's inner edge
					double ri = e ? in.r.back () : in.r.front ();
					double rf = rr + RING_PROFILE[0].dr;
					double zf = zj - dz * RING_FLANGE;
					// (a flat annulus as a grid: two rings at one z)
					Grid g;
					g.Init (2, n + 1);
					for (int row = 0; row < 2; row++)
						for (int cc = 0; cc <= n; cc++) {
							double ang = 2 * PI * cc / n, rad = row ? rf : ri;
							Vertex &v = g.at (row, cc);
							v.p = Vec3{ rad * std::cos (ang), rad * std::sin (ang), zf };
							v.n = Vec3{ 0, 0, -dz };
							v.u = v.p[0] / TILE, v.v = -v.p[1] / TILE;
						}
					int gi = mk.G ("inside", Finish{ "stiffened", "primer" });
					Emit (mk, g, [&](int, int) { return gi; }, &mk.shell, nullptr);
				}
			} else {
				double ze = e ? o.z.back () : o.z.front ();
				std::vector<Vec3> ring;
				for (int i = 0; i < n; i++) { double a = 2 * PI * i / n; ring.push_back (Vec3{ rr * std::cos (a), rr * std::sin (a), ze }); }
				if (!hollow) Fan (mk, mk.G ("caps", skin), Vec3{ 0, 0, ze }, ring, Vec3{ 0, 0, dz }, true, &mk.shell, &mk.envelope);
				else {
					double ri = e ? in.r.back () : in.r.front ();
					Grid g;
					g.Init (2, n + 1);
					for (int row = 0; row < 2; row++)
						for (int cc = 0; cc <= n; cc++) {
							double ang = 2 * PI * cc / n, rad = row ? ri : rr;
							Vertex &v = g.at (row, cc);
							v.p = Vec3{ rad * std::cos (ang), rad * std::sin (ang), ze };
							v.n = Vec3{ 0, 0, dz };
							v.u = v.p[0] / TILE, v.v = -v.p[1] / TILE;
						}
					Emit (mk, g, [&](int, int) { return mk.G ("caps", skin); }, &mk.shell, nullptr);
					Fan (mk, -1, Vec3{ 0, 0, ze }, ring, Vec3{ 0, 0, dz }, false, nullptr, &mk.envelope);
				}
			}
			nd.pos = Rn3 (nd.pos, 1e5);
			r.nodes.push_back (nd);
		}
		TurnedHulls (r.hulls, o, hollow ? &in : nullptr, n, 0, 360);

		r.volume = Volume (mk.envelope);
		r.area = Area (mk.shell);
		double areal = Areal (c["build"].get<std::string> ());
		r.mass = r.area * areal * 1.25 * 1.05;
		char buf[200];
		snprintf (buf, sizeof (buf), "skin %.2f m2 x %.0f kg/m2 (%s), frames +25 %%, fittings +5 %%", r.area, areal, c["build"].get<std::string> ().c_str ());
		r.massRule = buf;
		ShellInertia (mk.shell, r.cg, r.inertia);
		r.mesh = std::move (mk.m);
		return true;
	}

	bool MakeFairing (const json &c, Result &r, std::string *err)
	{
		(void)err;
		Maker mk;
		const double d = c["diameter"].get<double> (), R = d / 2, wall = c["wall"].get<double> ();
		const int N = c["petals"].get<int> ();
		Outline o = MakeOutline (c, true);
		// sides: the ring's, so that the petals' split lines fall on its vertices
		int n = Sides (d);
		if ((n / 4) % N) n = n / Gcd (n, 4 * N) * 4 * N;   // (64 sides and 3 petals: 192)
		const double a0 = -90.0, a1 = -90.0 + 360.0 / N;
		const json &sk = c["skin"];
		Finish skin = FinishOf (sk);
		int gSkin = mk.G ("skin", skin);
		std::vector<int> gBand;
		if (sk.contains ("bands")) for (size_t b = 0; b < sk["bands"].size (); b++) gBand.push_back (mk.G ("band" + std::to_string (b + 1), FinishOf (sk["bands"][b])));
		auto zone = [&](double z) {
			for (size_t b = 0; b < gBand.size (); b++) if (z >= sk["bands"][b]["from"].get<double> () && z <= sk["bands"][b]["to"].get<double> ()) return gBand[b];
			return gSkin;
		};
		Turned (mk, o, n, a0, a1, false, zone, &mk.shell, nullptr);
		// the whole fairing's envelope (its volume)
		{
			Maker env;
			Turned (env, o, n, 0, 360, false, [&](double) { return -1; }, nullptr, &env.envelope);
			std::vector<Vec3> ring;
			for (int i = 0; i < n; i++) { double a = 2 * PI * i / n; ring.push_back (Vec3{ R * std::cos (a), R * std::sin (a), o.z.front () }); }
			Fan (env, -1, Vec3{ 0, 0, o.z.front () }, ring, Vec3{ 0, 0, -1 }, false, nullptr, &env.envelope);
			std::vector<std::vector<Vec3>> dummy;
			RingBand (env, dummy, d, 0.0, true, 0, n);
			// (skin, the band from the lip to the joint and the joint's disc: the fan at the lip is inside, dropped)
			Soup clean;
			for (const Tri &t : env.envelope) {
				bool lipFan = std::fabs (t.a[2] - o.z.front ()) < 1e-9 && std::fabs (t.b[2] - o.z.front ()) < 1e-9 && std::fabs (t.c[2] - o.z.front ()) < 1e-9;
				if (!lipFan) clean.push_back (t);
			}
			r.volume = Volume (clean) / N;
		}
		// the inside
		Outline in = Offset (o, wall);
		if (!in.z.empty ()) { in.z.front () = RING_FLANGE; in.nz.front () = 0; }
		int gi = mk.G ("inside", Finish{ "stiffened", "primer" });
		Turned (mk, in, n, a0, a1, true, [&](double) { return gi; }, &mk.shell, nullptr);
		// the inner wall's top: closed to a point on the axis
		if (!in.z.empty ()) {
			std::vector<Vec3> arc;
			int cols = (int)std::lround ((a1 - a0) / 360.0 * n);
			for (int k = 0; k <= cols; k++) { double a = (a0 + (a1 - a0) * k / cols) * RAD; arc.push_back (Vec3{ in.r.back () * std::cos (a), in.r.back () * std::sin (a), in.z.back () }); }
			Vec3 top{ 0, 0, in.z.back () };
			for (size_t k = 0; k + 1 < arc.size (); k++) {
				Vertex A, B, C;
				A.p = top, B.p = arc[k], C.p = arc[k + 1];
				A.n = B.n = C.n = Vec3{ 0, 0, -1 };
				A.u = B.u = C.u = 0; A.v = B.v = C.v = 0;
				int ia = mk.V (gi, A), ib = mk.V (gi, B), ic = mk.V (gi, C);
				mk.T (gi, ia, ib, ic);
				mk.shell.push_back (Tri{ A.p, C.p, B.p });
			}
		}
		// the flange's face inside: from the inner wall to the flange's inner edge
		{
			double ri = in.z.empty () ? R - wall : in.r.front (), rf = R + RING_PROFILE[0].dr;
			int cols = (int)std::lround ((a1 - a0) / 360.0 * n);
			Grid g;
			g.Init (2, cols + 1);
			for (int row = 0; row < 2; row++)
				for (int cc = 0; cc <= cols; cc++) {
					double ang = (a0 + (a1 - a0) * cc / cols) * RAD, rad = row ? rf : ri;
					Vertex &v = g.at (row, cc);
					v.p = Vec3{ rad * std::cos (ang), rad * std::sin (ang), RING_FLANGE };
					v.n = Vec3{ 0, 0, 1 };
					v.u = v.p[0] / TILE, v.v = -v.p[1] / TILE;
				}
			Emit (mk, g, [&](int, int) { return gi; }, &mk.shell, nullptr);
		}
		// the split faces: between the outer and inner outlines, in the planes at a0 and a1
		{
			int ge = mk.G ("edges", Finish{ "composite", "natural" });
			for (double ad : { a0, a1 }) {
				double a = ad * RAD;
				Vec3 rad{ std::cos (a), std::sin (a), 0 };
				// (the face looks away from the petal: at a0 towards decreasing angle)
				Vec3 tang{ -std::sin (a), std::cos (a), 0 };
				Vec3 n = ad == a0 ? Mul (tang, -1) : tang;
				auto P3 = [&](double r, double z) { return Add (Mul (rad, r), Vec3{ 0, 0, z }); };
				std::vector<Vec3> outer, inner;
				for (size_t k = 0; k < o.z.size (); k++) outer.push_back (P3 (o.r[k], o.z[k]));
				// (the outer outline starts at the ring's lip: carry it down the lip to the flange face)
				outer.insert (outer.begin (), P3 (R, RING_FLANGE));
				for (size_t k = 0; k < in.z.size (); k++) inner.push_back (P3 (in.r[k], in.z[k]));
				inner.insert (inner.begin (), P3 (R + RING_PROFILE[0].dr, RING_FLANGE));
				inner.push_back (P3 (0, in.z.empty () ? RING_FLANGE : in.z.back ()));
				// zip the two by z
				auto vx = [&](const Vec3 &p) { Vertex v; v.p = p; v.n = n; v.u = Dot (p, rad) / TILE; v.v = -p[2] / TILE; return mk.V (ge, v); };
				size_t i = 0, j = 0;
				int vi = vx (outer[0]), vj = vx (inner[0]);
				while (i + 1 < outer.size () || j + 1 < inner.size ()) {
					bool adv = j + 1 >= inner.size () || (i + 1 < outer.size () && outer[i + 1][2] <= inner[j + 1][2]);
					int nv;
					Vec3 pa = mk.m.groups[ge].vtx[vi].p, pb = mk.m.groups[ge].vtx[vj].p, pc;
					if (adv) { i++; nv = vx (outer[i]); pc = outer[i]; mk.T (ge, vi, vj, nv); vi = nv; }
					else { j++; nv = vx (inner[j]); pc = inner[j]; mk.T (ge, vi, vj, nv); vj = nv; }
					Vec3 nn = Cross (Sub (pb, pa), Sub (pc, pa));
					if (Len (nn) > 1e-12) { Tri t{ pa, pb, pc }; if (Dot (nn, n) < 0) std::swap (t.b, t.c); mk.shell.push_back (t); }
				}
			}
		}
		// the ring (the petal's part of it) and its hulls
		JointRing (mk, d, 0.0, true, 0, n, a0, a1);
		RingHulls (r.hulls, d, 0.0, true, 0, n, a0, a1, true);
		TurnedHulls (r.hulls, o, &in, n, a0, a1);
		// the base node (the part's joint)
		Node nd;
		nd.id = "aft", nd.kind = "stack", nd.pos = Vec3{ 0, 0, 0 }, nd.dir = Vec3{ 0, 0, -1 }, nd.up = Vec3{ 0, 1, 0 }, nd.size = d;
		r.nodes.push_back (nd);
		r.copies = N;
		r.area = Area (mk.shell);
		double areal = Areal (c["build"].get<std::string> ());
		r.mass = r.area * areal * 1.25 * 1.05;
		char buf[200];
		snprintf (buf, sizeof (buf), "a petal: skin %.2f m2 x %.0f kg/m2 (%s), frames +25 %%, fittings +5 %%", r.area, areal, c["build"].get<std::string> ().c_str ());
		r.massRule = buf;
		ShellInertia (mk.shell, r.cg, r.inertia);
		r.mesh = std::move (mk.m);
		return true;
	}

	// ======================================================================================
	// plate, box, beam

	bool CanonPlate (const json &in, json &out, std::string *err)
	{
		P p{ in, err };
		out = json::object ();
		Vec3 s{ 1.0, 0.05, 1.0 };
		if (in.contains ("size")) {
			if (!in["size"].is_array () || in["size"].size () != 3) { if (err) *err = "a plate's size is [width, thickness, length]"; return false; }
			for (int i = 0; i < 3; i++) {
				if (!in["size"][i].is_number ()) { if (err) *err = "a plate's size is three numbers"; return false; }
				s[i] = in["size"][i].get<double> ();
				if (s[i] < 0.005 || s[i] > 100) { if (err) *err = "a plate's sides are from 5 mm to 100 m"; return false; }
			}
		}
		out["size"] = json::array ({ Rn (s[0], QL), Rn (s[1], QL), Rn (s[2], QL) });
		double mn = std::min ({ s[0], s[1], s[2] });
		out["bevel"] = Rn (p.Num ("bevel", std::min (0.01, mn / 4), 0.0, mn / 2 - 1e-4, true), QL);
		json sk = in.contains ("skin") && in["skin"].is_object () ? in["skin"] : json::object ();
		json so = json::object ();
		if (!CanonFinish (sk, so, "skin", "white", err)) return false;
		out["skin"] = so;
		out["build"] = p.Str ("build", "light", { "light", "tiles", "heavy" });
		return p.ok;
	}

	bool MakePlate (const json &c, Result &r, std::string *err)
	{
		(void)err;
		Maker mk;
		const double W = c["size"][0].get<double> (), H = c["size"][1].get<double> (), L = c["size"][2].get<double> (), e = c["bevel"].get<double> ();
		const double hs[3] = { W / 2, H / 2, L / 2 };
		const Vec3 ctr{ 0, H / 2, 0 };
		int gi = mk.G ("plate", FinishOf (c["skin"]));
		// the three points of each corner (on its x, y and z faces)
		auto cp = [&](int sx, int sy, int sz, int face) {
			int sg[3] = { sx, sy, sz };
			Vec3 p;
			for (int i = 0; i < 3; i++) p[i] = sg[i] * (i == face ? hs[i] : hs[i] - e);
			return Add (p, ctr);
		};
		std::vector<std::vector<Vec3>> faces;
		// the six faces
		for (int ax = 0; ax < 3; ax++)
			for (int s : { -1, 1 }) {
				std::vector<Vec3> f;
				int a1 = (ax + 1) % 3, a2 = (ax + 2) % 3;
				for (auto uv : { std::pair<int, int>{ -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } }) {
					int sg[3];
					sg[ax] = s, sg[a1] = uv.first, sg[a2] = uv.second;
					f.push_back (cp (sg[0], sg[1], sg[2], ax));
				}
				faces.push_back (f);
			}
		if (e > 1e-9) {
			// the twelve edge chamfers: along axis ax, between the faces a1 and a2
			for (int ax = 0; ax < 3; ax++) {
				int a1 = (ax + 1) % 3, a2 = (ax + 2) % 3;
				for (int s1 : { -1, 1 })
					for (int s2 : { -1, 1 }) {
						std::vector<Vec3> f;
						for (int sa : { -1, 1 }) { int sg[3]; sg[ax] = sa, sg[a1] = s1, sg[a2] = s2; f.push_back (cp (sg[0], sg[1], sg[2], a1)); }
						for (int sa : { 1, -1 }) { int sg[3]; sg[ax] = sa, sg[a1] = s1, sg[a2] = s2; f.push_back (cp (sg[0], sg[1], sg[2], a2)); }
						faces.push_back (f);
					}
			}
			// the eight corners
			for (int sx : { -1, 1 })
				for (int sy : { -1, 1 })
					for (int sz : { -1, 1 }) faces.push_back ({ cp (sx, sy, sz, 0), cp (sx, sy, sz, 1), cp (sx, sy, sz, 2) });
		}
		std::vector<Vec3> hull;
		for (const std::vector<Vec3> &f : faces) {
			Vec3 m{};
			for (const Vec3 &p : f) m = Add (m, p);
			m = Mul (m, 1.0 / f.size ());
			Vec3 n = Unit (Cross (Sub (f[1], f[0]), Sub (f[2], f[0])));
			if (Dot (n, Sub (m, ctr)) < 0) n = Mul (n, -1);
			std::vector<Vec3> ring = f;
			Fan (mk, gi, m, ring, n, true, &mk.shell, &mk.envelope);
			for (const Vec3 &p : f) hull.push_back (p);
		}
		AddHull (r.hulls, hull);
		// mount nodes on its two broad faces
		Node b;
		b.id = "base", b.kind = "mount", b.pos = Vec3{ 0, 0, 0 }, b.dir = Vec3{ 0, -1, 0 }, b.up = Vec3{ 0, 0, 1 }, b.size = Rn (std::min (W, L), 1e3);
		Node t = b;
		t.id = "top", t.pos = Vec3{ 0, H, 0 }, t.dir = Vec3{ 0, 1, 0 };
		r.nodes.push_back (b), r.nodes.push_back (Node{ t.id, t.kind, Rn3 (t.pos, 1e5), t.dir, t.up, t.size });
		r.volume = Volume (mk.envelope);
		r.area = Area (mk.shell);
		double areal = Areal (c["build"].get<std::string> ());
		r.mass = r.area * areal * 1.05;
		char buf[200];
		snprintf (buf, sizeof (buf), "skin %.2f m2 x %.0f kg/m2 (%s), fittings +5 %%", r.area, areal, c["build"].get<std::string> ().c_str ());
		r.massRule = buf;
		ShellInertia (mk.shell, r.cg, r.inertia);
		r.mesh = std::move (mk.m);
		return true;
	}

} // namespace

// =======================================================================

std::string Mesh::Text () const
{
	std::vector<std::string> tex;
	std::vector<int> texOf (materials.size ());
	for (size_t i = 0; i < materials.size (); i++) {
		auto it = std::find (tex.begin (), tex.end (), materials[i].texture);
		if (it == tex.end ()) { tex.push_back (materials[i].texture); texOf[i] = (int)tex.size (); }
		else texOf[i] = (int)(it - tex.begin ()) + 1;
	}
	std::string o;
	o.reserve (1 << 20);
	o += "MSHX1\n";
	size_t ng = 0;
	for (const Group &g : groups) if (!g.tri.empty ()) ng++;
	o += "GROUPS " + std::to_string (ng) + "\n";
	char buf[64];
	for (const Group &g : groups) {
		if (g.tri.empty ()) continue;
		o += "LABEL " + g.label + "\n";
		o += "MATERIAL " + std::to_string (g.material + 1) + "\n";
		o += "TEXTURE " + std::to_string (texOf[g.material]) + "\n";
		if (g.flag) { snprintf (buf, sizeof (buf), "FLAG %x\n", g.flag); o += buf; }
		o += "GEOM " + std::to_string (g.vtx.size ()) + " " + std::to_string (g.tri.size ()) + "\n";
		for (const Vertex &v : g.vtx) {
			o += Fmt (v.p[0], 5) + " " + Fmt (v.p[1], 5) + " " + Fmt (v.p[2], 5) + " " + Fmt (v.n[0], 5) + " " + Fmt (v.n[1], 5) + " " + Fmt (v.n[2], 5)
				+ " " + Fmt (v.u, 6) + " " + Fmt (v.v, 6) + "\n";
		}
		for (const auto &t : g.tri) o += std::to_string (t[0]) + " " + std::to_string (t[1]) + " " + std::to_string (t[2]) + "\n";
	}
	o += "MATERIALS " + std::to_string (materials.size ()) + "\n";
	for (const Material &m : materials) o += m.name + "\n";
	for (const Material &m : materials) {
		std::string c = Fmt (m.rgb[0], 4) + " " + Fmt (m.rgb[1], 4) + " " + Fmt (m.rgb[2], 4) + " 1";
		o += "MATERIAL " + m.name + "\n" + c + "\n" + c + "\n0.2 0.2 0.2 1 20\n0 0 0 1\n";
	}
	o += "TEXTURES " + std::to_string (tex.size ()) + "\n";
	for (const std::string &t : tex) o += t + "\n";
	return o;
}

size_t Mesh::Triangles () const
{
	size_t n = 0;
	for (const Group &g : groups) n += g.tri.size ();
	return n;
}

const Group *Mesh::Find (const std::string &label) const
{
	for (const Group &g : groups) if (g.label == label) return &g;
	return nullptr;
}

bool Canonical (const std::string &kind, const json &params, json &out, std::string *err)
{
	json in = params.is_object () ? params : json::object ();
	if (kind == "loft") return CanonLoft (in, out, err);
	if (kind == "panel") return CanonPanel (in, out, err);
	if (kind == "revolution") return CanonRevolution (in, out, err, false);
	if (kind == "fairing") return CanonRevolution (in, out, err, true);
	if (kind == "plate") return CanonPlate (in, out, err);
	if (err) *err = "no shape \"" + kind + "\" (loft, panel, revolution, fairing, plate)";
	return false;
}

std::string Hash (const std::string &kind, const json &canonical)
{
	std::string s = kind + ":" + std::to_string (VERSION) + ":" + canonical.dump ();
	uint64_t h = 1469598103934665603ULL;
	for (unsigned char ch : s) { h ^= ch; h *= 1099511628211ULL; }
	char buf[17];
	snprintf (buf, sizeof (buf), "%08x", (unsigned)((h >> 32) ^ (h & 0xffffffffULL)));
	return buf;
}

bool Generate (const std::string &kind, const json &params, Result &r, std::string *err)
{
	r = Result ();
	json c;
	if (!Canonical (kind, params, c, err)) return false;
	r.kind = kind;
	r.params = c;
	r.hash = Hash (kind, c);
	bool ok = false;
	if (kind == "loft") ok = MakeLoft (c, r, err);
	else if (kind == "panel") ok = MakePanel (c, r, err);
	else if (kind == "revolution") ok = MakeRevolution (c, r, err);
	else if (kind == "fairing") ok = MakeFairing (c, r, err);
	else if (kind == "plate") ok = MakePlate (c, r, err);
	if (!ok) return false;
	// the figures, rounded as a part file's
	r.volume = Rn (r.volume, 1e4), r.area = Rn (r.area, 1e4), r.mass = Rn (r.mass, 10);
	r.cg = Rn3 (r.cg, 1e4), r.inertia = Rn3 (r.inertia, 1e4);
	for (const Group &g : r.mesh.groups)
		if (g.vtx.size () > 65000) { if (err) *err = "the mesh is too fine (a group of " + std::to_string (g.vtx.size ()) + " vertices)"; return false; }
	return true;
}

std::vector<std::pair<std::string, std::string>> Starters (const std::string &kind)
{
	if (kind == "loft") return { { "tube", "Tube, 3.0 m" }, { "tapered", "Tapered tube, 3.0 to 2.0 m" }, { "body", "Flat-bottomed body" }, { "capsule", "Capsule nose, 2.0 m" } };
	if (kind == "panel") return { { "wing", "Wing" }, { "delta", "Double delta wing" }, { "tail", "Tail fin" }, { "canard", "Canard" } };
	if (kind == "revolution") return { { "ogive", "Nose cone, 3.0 m" }, { "cone", "Cone, 2.0 m" }, { "adapter", "Adapter, 3.0 to 2.0 m" }, { "dome", "Dome, 2.0 m" } };
	if (kind == "fairing") return { { "f30", "Fairing, 3.0 m" }, { "f20", "Fairing, 2.0 m" } };
	if (kind == "plate") return { { "deck", "Deck" }, { "beam", "Beam" }, { "pylon", "Pylon" } };
	return {};
}

json Starter (const std::string &kind, const std::string &id)
{
	auto sec = [](double at, double w, double h, double ex = 2, double raise = 0) {
		return json{ { "at", at }, { "width", w }, { "height", h }, { "exponent", ex }, { "raise", raise } };
	};
	if (kind == "loft") {
		if (id == "tube") return json{ { "sections", json::array ({ sec (0, 3, 3), sec (6, 3, 3) }) }, { "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 3.0 } } } };
		if (id == "tapered") return json{ { "sections", json::array ({ sec (0, 3, 3), sec (2.5, 2.7, 2.7), sec (5, 2, 2) }) }, { "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "ring" }, { "fit", 2.0 } } } };
		if (id == "body") {
			json s = json::array ({ sec (0, 3, 3), sec (3, 3.6, 2.8, 3, 0.1), sec (8, 3.4, 2.6, 3, 0.1), sec (11, 2.6, 2.0, 2.6, 0.0), sec (13, 0.6, 0.5, 2, -0.2) });
			for (size_t i = 1; i < s.size (); i++) s[i]["flatBottom"] = true;
			return json{ { "sections", s }, { "aft", { { "end", "ring" }, { "fit", 3.0 } } }, { "fwd", { { "end", "point" }, { "blunt", 1.0 } } },
				{ "skin", { { "finish", "skin" }, { "tint", "white" }, { "belly", { { "finish", "tiles" }, { "tint", "natural" }, { "up", 1.0 } } } } } };
		}
		if (id == "capsule") return json{ { "sections", json::array ({ sec (0, 2, 2), sec (1.2, 2, 2), sec (2.4, 0.2, 0.2) }) }, { "aft", { { "end", "ring" }, { "fit", 2.0 } } }, { "fwd", { { "end", "point" }, { "blunt", 1.0 } } } };
	}
	if (kind == "panel") {
		if (id == "wing") return json{ { "rootChord", 5.0 }, { "panels", json::array ({ { { "span", 4.5 }, { "tipChord", 1.6 }, { "sweep", 35 }, { "dihedral", 3 } } }) }, { "thickness", 0.10 },
			{ "controls", json::array ({ { { "from", 0.2 }, { "to", 0.85 }, { "chord", 0.25 } } }) } };
		if (id == "delta") return json{ { "rootChord", 9.0 }, { "panels", json::array ({ { { "span", 1.4 }, { "tipChord", 6.2 }, { "sweep", 72 } }, { { "span", 4.2 }, { "tipChord", 1.0 }, { "sweep", 45 }, { "dihedral", 3 } } }) },
			{ "thickness", 0.08 }, { "controls", json::array ({ { { "from", 0.3 }, { "to", 0.95 }, { "chord", 0.2 } } }) },
			{ "skin", { { "finish", "skin" }, { "tint", "white" }, { "lower", { { "finish", "tiles" }, { "tint", "natural" } } }, { "edge", { { "finish", "composite" }, { "tint", "natural" }, { "chord", 0.06 } } } } } };
		if (id == "tail") return json{ { "rootChord", 4.0 }, { "panels", json::array ({ { { "span", 3.5 }, { "tipChord", 1.5 }, { "sweep", 45 } } }) }, { "thickness", 0.09 },
			{ "controls", json::array ({ { { "from", 0.1 }, { "to", 0.9 }, { "chord", 0.3 } } }) } };
		if (id == "canard") return json{ { "rootChord", 1.6 }, { "panels", json::array ({ { { "span", 1.5 }, { "tipChord", 0.7 }, { "sweep", 30 } } }) }, { "thickness", 0.08 } };
	}
	if (kind == "revolution") {
		if (id == "ogive") return json{ { "profile", "ogive" }, { "diameter", 3.0 }, { "top", 0 }, { "length", 4.5 }, { "tip", 0.12 } };
		if (id == "cone") return json{ { "profile", "cone" }, { "diameter", 2.0 }, { "top", 0 }, { "length", 2.0 }, { "tip", 0.1 } };
		// (smooth painted skin, as every shape's default: the M4a review; "stiffened" stays a choice)
		if (id == "adapter") return json{ { "profile", "cone" }, { "diameter", 3.0 }, { "top", 2.0 }, { "length", 1.5 }, { "hollow", true }, { "wall", 0.03 } };
		if (id == "dome") return json{ { "profile", "spherecap" }, { "diameter", 2.0 }, { "length", 0.7 } };
	}
	if (kind == "fairing") {
		if (id == "f30") return json{ { "diameter", 3.0 }, { "cylinder", 4.0 }, { "nose", 4.0 }, { "profile", "ogive" }, { "tip", 0.3 }, { "petals", 2 } };
		if (id == "f20") return json{ { "diameter", 2.0 }, { "cylinder", 2.5 }, { "nose", 2.8 }, { "profile", "ogive" }, { "tip", 0.2 }, { "petals", 2 } };
	}
	if (kind == "plate") {
		if (id == "deck") return json{ { "size", json::array ({ 2.0, 0.1, 2.0 }) }, { "bevel", 0.01 }, { "skin", { { "finish", "metal" }, { "tint", "grey" } } } };
		if (id == "beam") return json{ { "size", json::array ({ 0.3, 0.3, 3.0 }) }, { "bevel", 0.02 }, { "skin", { { "finish", "metal" }, { "tint", "metal" } } } };
		if (id == "pylon") return json{ { "size", json::array ({ 0.3, 0.8, 2.0 }) }, { "bevel", 0.04 } };
	}
	return json ();
}

double VolumeBetween (const Result &r, double z0, double z1)
{
	if (z1 < z0) std::swap (z0, z1);
	double v = 0;
	const auto &A = r.areaAlong;
	for (size_t k = 0; k + 1 < A.size (); k++) {
		double a = std::max (z0, A[k][0]), b = std::min (z1, A[k + 1][0]);
		if (b <= a || A[k + 1][0] <= A[k][0]) continue;
		auto at = [&](double z) { return A[k][1] + (A[k + 1][1] - A[k][1]) * (z - A[k][0]) / (A[k + 1][0] - A[k][0]); };
		v += 0.5 * (at (a) + at (b)) * (b - a);
	}
	return v;
}

bool LoftSectionAt (const json &c, double z, json &out)
{
	if (!c.contains ("sections") || c["sections"].size () < 2) return false;
	const json &S = c["sections"];
	size_t ns = S.size ();
	bool tip0 = c["aft"]["end"] == "point", tip1 = c["fwd"]["end"] == "point";
	size_t k0 = tip0 ? 1 : 0, k1 = tip1 ? ns - 2 : ns - 1;
	if (z < S[k0]["at"].get<double> () - 1e-9 || z > S[k1]["at"].get<double> () + 1e-9 || k1 <= k0) return false;
	// the run of smooth sections round z
	size_t a = k0, b = k1;
	for (size_t k = k0 + 1; k < k1; k++) if (S[k].value ("sharp", false)) { if (S[k]["at"].get<double> () <= z) a = k; else { b = k; break; } }
	std::vector<double> x;
	std::vector<std::vector<double>> y (6);
	const char *keys[5] = { "width", "upper", "lower", "raise", "exponent" };
	for (size_t k = a; k <= b; k++) {
		x.push_back (S[k]["at"].get<double> ());
		for (int i = 0; i < 5; i++) y[i].push_back (S[k][keys[i]].get<double> ());
		y[5].push_back (S[k].value ("flatBottom", false) ? 12.0 : S[k]["exponent"].get<double> ());
	}
	bool flatL = (a == 0 && c["aft"]["end"] == "ring") || (a == 1 && tip0), flatR = (b == ns - 1 && c["fwd"]["end"] == "ring") || (b == ns - 2 && tip1);
	out = json::object ();
	out["at"] = Rn (z, QL);
	for (int i = 0; i < 6; i++) {
		Pchip p;
		p.Fit (x, y[i], (flatL && i < 4) ? 0.0 : NAN, (flatR && i < 4) ? 0.0 : NAN);
		double v = p.Eval (z);
		if (i < 5) out[keys[i]] = Rn (v, i == 4 ? 1e3 : QL);
		else if (v > out["exponent"].get<double> () + 0.5) out["flatBottom"] = true;
	}
	return true;
}

bool Bake (const Result &r, const std::string &dir, bool *written, std::string *err)
{
	if (written) *written = false;
	std::string text = r.mesh.Text ();
	fs::path p = fs::path (dir) / (r.MeshName () + ".msh");
	std::error_code ec;
	if (fs::exists (p, ec)) {
		std::ifstream f (p, std::ios::binary);
		std::stringstream ss;
		ss << f.rdbuf ();
		if (ss.str () == text) return true;
	}
	fs::create_directories (p.parent_path (), ec);
	fs::path tmp = p;
	tmp += ".tmp";
	{
		std::ofstream f (tmp, std::ios::binary | std::ios::trunc);
		if (!f) { if (err) *err = "cannot write " + tmp.string (); return false; }
		f << text;
		if (!f) { if (err) *err = "cannot write " + tmp.string (); return false; }
	}
	fs::rename (tmp, p, ec);
	if (ec) { if (err) *err = "cannot write " + p.string () + ": " + ec.message (); fs::remove (tmp, ec); return false; }
	if (written) *written = true;
	return true;
}

bool FitFairing (json &params, const std::vector<Vec3> &points, double clearance, std::string *err)
{
	json c;
	if (!Canonical ("fairing", params, c, err)) return false;
	const double R = c["diameter"].get<double> () / 2 - c["wall"].get<double> () - clearance;
	for (const Vec3 &p : points)
		if (std::hypot (p[0], p[1]) > R) { if (err) *err = "something inside is wider than the fairing"; return false; }
	auto fits = [&](double cyl) {
		json t = c;
		t["cylinder"] = cyl;
		Outline o = MakeOutline (t, true);
		for (const Vec3 &p : points) {
			double rp = std::hypot (p[0], p[1]) + clearance, zp = p[2] + clearance;
			if (zp > o.z.back ()) return false;
			size_t k = std::upper_bound (o.z.begin (), o.z.end (), zp) - o.z.begin ();
			double ro = k == 0 ? o.r.front () : k >= o.z.size () ? o.r.back () : o.r[k - 1] + (o.r[k] - o.r[k - 1]) * (zp - o.z[k - 1]) / (o.z[k] - o.z[k - 1]);
			if (rp > ro - c["wall"].get<double> ()) return false;
		}
		return true;
	};
	double lo = 0, hi = 1;
	while (!fits (hi)) { hi *= 2; if (hi > 400) { if (err) *err = "cannot fit"; return false; } }
	if (fits (0)) hi = 0;
	else for (int i = 0; i < 40; i++) { double m = 0.5 * (lo + hi); (fits (m) ? hi : lo) = m; }
	json out = params.is_object () ? params : json::object ();
	out["cylinder"] = std::ceil (hi * 100 - 1e-9) / 100;
	params = out;
	return true;
}

} // namespace shapegen
