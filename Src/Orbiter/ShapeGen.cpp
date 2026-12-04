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
	/// [shapeops19] a point's "sharp": true 1, false or none 0, or part-way (a number, 0 .. 1: a section split between
	/// a sharp point and a smooth one keeps its part)
	double SharpW (const json &a)
	{
		if (!a.is_object () || !a.contains ("sharp")) return 0.0;
		const json &v = a["sharp"];
		if (v.is_boolean ()) return v.get<bool> () ? 1.0 : 0.0;
		if (v.is_number ()) { double w = v.get<double> (); return std::isfinite (w) ? Clamp (w, 0.0, 1.0) : 0.0; }
		return 0.0;
	}
	/// [shapeops19] how a point's sharpness is written: true, a part (rounded), or nothing
	void PutSharp (json &a, double w)
	{
		w = Rn (w, 1e6);
		if (w >= 1.0) a["sharp"] = true;
		else if (w > 0.0) a["sharp"] = w;
	}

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

	// [v2] freeform (points) sections: below, after the panel's convex hull
	bool HasPoints (const json &in);
	bool CanonSections2 (const json &in, const json ends[2], json &secs, bool &mirror, int &np, std::string *err);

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
		// [v2] points sections (every section, the same number of points)
		const bool pts = HasPoints (in);
		bool mirror = true;
		int np = 0;
		if (pts && !CanonSections2 (in, ends, secs, mirror, np, err)) return false;
		for (size_t i = 0; i < (pts ? 0 : S.size ()); i++) {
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
		if (pts) {
			// [v2] around the outline: each span the same share of the samples, at least a fitted end's sides
			const int spans = mirror ? 2 * (np - 1) : np;
			int base = around;
			for (const json &E : ends) if (E["end"] == "ring") base = std::max (base, Sides (E["fit"].get<double> ()));
			out["around"] = (base + spans - 1) / spans * spans;
			out["mirror"] = mirror;
		}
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
	struct RevOutline { std::vector<double> r, z, nr, nz; bool tipPole = false; };

	RevOutline MakeOutline (const json &c, bool fairing)
	{
		RevOutline o;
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
	void Turned (Maker &mk, const RevOutline &o, int n, double a0, double a1, bool inner, const std::function<int (double)> &zone, Soup *shell, Soup *env)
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

	RevOutline Offset (const RevOutline &o, double wall)
	{
		RevOutline in;
		for (size_t k = 0; k < o.z.size (); k++) {
			double r = o.r[k] - wall * o.nr[k], z = o.z[k] - wall * o.nz[k];
			if (r < 0.01) break;
			if (!in.z.empty () && z <= in.z.back () + 1e-6) continue;
			in.r.push_back (r), in.z.push_back (z), in.nr.push_back (o.nr[k]), in.nz.push_back (o.nz[k]);
		}
		return in;
	}

	/// Hulls of a turned outline between angles a0 and a1 (solid, or a wall to the inner outline)
	void TurnedHulls (std::vector<std::vector<Vec3>> &hulls, const RevOutline &o, const RevOutline *inner, int n, double a0, double a1)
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
		// [r19] (task 5.1) a body wider than the kit's widest ring (a drawn profile out past 2.5 m: the Shuttle's
		// external tank, a booster's skirt): its hulls' points close enough round that the skin is within 1 cm of
		// them (at most every vertex). Bodies within the ladder keep their hulls as they were
		double rmax = 0;
		for (double rr : o.r) rmax = std::max (rmax, rr);
		if (!inner && full && rmax > 2.5 + 1e-6)
			while (step > 1 && rmax * (1 - std::cos (PI * step / n)) > 0.01) {
				int s = step - 1;
				while (s > 1 && n % s) s--;
				step = s;
			}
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
		RevOutline o = MakeOutline (c, false);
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
		RevOutline in;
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
		RevOutline o = MakeOutline (c, true);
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
		RevOutline in = Offset (o, wall);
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

	// ======================================================================================
	// [v2] freeform loft sections (design 19, section 11; generator version 2)
	//
	// A section {at, raise, points: [{x, y, sharp?}]}: the right half from top centre to bottom centre
	// (mirror) or the whole outline clockwise from top centre. The outline between the points is a
	// centripetal Catmull-Rom curve (no cusps, no loops on a span), a sharp point a corner (the
	// neighbour beyond it moved to continue the span straight); each span gets the same share of the
	// samples, so every ring of the skin has its points in the same places and the loft skins point to
	// point. Along the spine each point's x and y (and the raise) follow the monotone spline.

	using P2 = std::array<double, 2>;

	bool HasPoints (const json &in)
	{
		if (!in.is_object () || !in.contains ("sections") || !in["sections"].is_array ()) return false;
		for (const json &s : in["sections"]) if (s.is_object () && s.contains ("points")) return true;
		return false;
	}

	/// The samples on each span of an outline of n points (mirror: n - 1 spans down the half, the samples
	/// in all halved), at least one each
	std::vector<int> SpanCounts (int n, bool mirror, int samples)
	{
		const int spans = mirror ? n - 1 : n;
		const int total = std::max (spans, mirror ? (samples + 1) / 2 : samples);
		std::vector<int> c (spans, total / spans);
		for (int s = 0; s < total % spans; s++) c[s]++;
		return c;
	}

	/// The point at t (0 .. 1) along span s (point s to the next) of an outline; w: how sharp each point is
	/// (0 smooth .. 1 a corner)
	P2 SpanPoint (const std::vector<P2> &p, const std::vector<double> &w, bool mirror, int s, double t)
	{
		const int n = (int)p.size ();
		auto at = [&](int i) -> P2 {
			if (!mirror) return p[(size_t)(((i % n) + n) % n)];
			if (i < 0) return P2{ -p[(size_t)-i][0], p[(size_t)-i][1] };              // (the left side: the right one mirrored)
			if (i >= n) { int j = 2 * (n - 1) - i; return P2{ -p[(size_t)j][0], p[(size_t)j][1] }; }
			return p[(size_t)i];
		};
		auto wt = [&](int i) { return mirror ? w[(size_t)std::max (0, std::min (n - 1, i))] : w[(size_t)(((i % n) + n) % n)]; };
		P2 A = at (s), B = at (s + 1), P0 = at (s - 1), P3 = at (s + 2);
		const double wa = wt (s), wb = wt (s + 1);
		if (wa > 0) P0 = P2{ P0[0] + (2 * A[0] - B[0] - P0[0]) * wa, P0[1] + (2 * A[1] - B[1] - P0[1]) * wa };
		if (wb > 0) P3 = P2{ P3[0] + (2 * B[0] - A[0] - P3[0]) * wb, P3[1] + (2 * B[1] - A[1] - P3[1]) * wb };
		auto dist = [](const P2 &a, const P2 &b) { return std::hypot (a[0] - b[0], a[1] - b[1]); };
		if (t <= 0 || dist (A, B) < 1e-12) return A;
		if (t >= 1) return B;
		// Barry and Goldman's pyramid on centripetal knots
		const double t0 = 0, t1 = t0 + std::max (std::sqrt (dist (P0, A)), 1e-6), t2 = t1 + std::sqrt (dist (A, B)), t3 = t2 + std::max (std::sqrt (dist (B, P3)), 1e-6);
		const double u = t1 + (t2 - t1) * t;
		auto L = [u](const P2 &a, const P2 &b, double ta, double tb) { double f = (u - ta) / (tb - ta); return P2{ a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f }; };
		P2 A1 = L (P0, A, t0, t1), A2 = L (A, B, t1, t2), A3 = L (B, P3, t2, t3);
		P2 B1 = L (A1, A2, t0, t2), B2 = L (A2, A3, t1, t3);
		return L (B1, B2, t1, t2);
	}

	/// The resampled closed outline, clockwise from point 0 (mirror: the half's samples, the bottom centre,
	/// the half mirrored back up; a mirrored half held to x >= 0)
	std::vector<P2> OutlineOf (const std::vector<P2> &p, const std::vector<double> &w, bool mirror, int samples)
	{
		const int n = (int)p.size ();
		std::vector<P2> out;
		if (n < 2 || (!mirror && n < 3)) return out;
		std::vector<int> cnt = SpanCounts (n, mirror, samples);
		for (int s = 0; s < (int)cnt.size (); s++)
			for (int q = 0; q < cnt[s]; q++) {
				P2 v = SpanPoint (p, w, mirror, s, (double)q / cnt[s]);
				if (mirror) v[0] = std::max (0.0, v[0]);
				out.push_back (v);
			}
		if (mirror) {
			const size_t h = out.size ();
			out.push_back (P2{ 0.0, p[(size_t)n - 1][1] });
			for (size_t i = h - 1; i >= 1; i--) out.push_back (P2{ out[i][0] == 0 ? 0.0 : -out[i][0], out[i][1] });
		}
		return out;
	}

	/// A section's points and how sharp each is (mirror: x >= 0, the first and last on the centre line).
	/// False: no list of at least 2 (mirror) or 3 points of numbers
	bool SectionPoints (const json &s, bool mirror, std::vector<P2> &p, std::vector<double> &w)
	{
		p.clear (), w.clear ();
		if (!s.is_object () || !s.contains ("points") || !s["points"].is_array ()) return false;
		for (const json &q : s["points"]) {
			if (!q.is_object () || !q.contains ("x") || !q.contains ("y") || !q["x"].is_number () || !q["y"].is_number ()) return false;
			double x = q["x"].get<double> (), y = q["y"].get<double> ();
			if (!std::isfinite (x) || !std::isfinite (y)) return false;
			p.push_back (P2{ mirror ? std::max (0.0, x) : x, y });
			w.push_back (SharpW (q)); // [shapeops19] (part-way: a number)
		}
		if (p.size () < (mirror ? 2u : 3u)) return false;
		if (mirror) p.front ()[0] = p.back ()[0] = 0;
		return true;
	}

	/// Whether a closed polyline crosses itself (two edges, not neighbours, properly crossing; touching is not crossing)
	bool Crosses (const std::vector<P2> &L)
	{
		const size_t n = L.size ();
		if (n < 4) return false;
		double ext = 0;
		for (const P2 &q : L) ext = std::max ({ ext, std::fabs (q[0]), std::fabs (q[1]) });
		const double eps = 1e-12 * std::max (ext * ext, 1e-20);
		auto orient = [&](const P2 &a, const P2 &b, const P2 &c) { double v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); return v > eps ? 1 : v < -eps ? -1 : 0; };
		for (size_t i = 0; i < n; i++) {
			const P2 &a = L[i], &b = L[(i + 1) % n];
			double ax0 = std::min (a[0], b[0]), ax1 = std::max (a[0], b[0]), ay0 = std::min (a[1], b[1]), ay1 = std::max (a[1], b[1]);
			for (size_t j = i + 2; j < n; j++) {
				if (i == 0 && j == n - 1) continue;   // (neighbours round the seam)
				const P2 &c = L[j], &d = L[(j + 1) % n];
				if (std::max (c[0], d[0]) < ax0 || std::min (c[0], d[0]) > ax1 || std::max (c[1], d[1]) < ay0 || std::min (c[1], d[1]) > ay1) continue;
				if (orient (a, b, c) * orient (a, b, d) < 0 && orient (c, d, a) * orient (c, d, b) < 0) return true;
			}
		}
		return false;
	}

	/// The sections of a points loft, canonical: {at, raise, points: [{x, y (, sharp)}] (, sharp)}
	bool CanonSections2 (const json &in, const json ends[2], json &secs, bool &mirror, int &np, std::string *err)
	{
		auto fail = [&](const std::string &m) { if (err) *err = m; return false; };
		P pp{ in, err };
		mirror = pp.Bool ("mirror", true);
		const json &S = in["sections"];
		np = 0;
		double lastZ = -1e30;
		secs = json::array ();
		for (size_t i = 0; i < S.size (); i++) {
			const std::string N = std::to_string (i + 1);
			if (!S[i].is_object () || !S[i].contains ("points")) return fail ("a loft's sections are all superellipses or all points: section " + N + " has no points");
			P q{ S[i], err };
			double z = q.Num ("at", 0, -1e3, 1e3);
			double rs = q.Num ("raise", 0.0, -50, 50);
			bool sharp = q.Bool ("sharp", false);
			if (!q.ok) return false;
			const json &pa = S[i]["points"];
			if (!pa.is_array ()) return fail ("section " + N + "'s points are not a list");
			if (pa.size () < 3) return fail ("section " + N + " needs at least 3 points");
			if (pa.size () > 128) return fail ("section " + N + " has more than 128 points");
			if (np && (int)pa.size () != np) return fail ("every section of a loft needs the same number of points: section " + N + " has " + std::to_string (pa.size ()) + ", section 1 " + std::to_string (np));
			np = (int)pa.size ();
			std::vector<P2> p;
			std::vector<double> sh; // [shapeops19] (how sharp: 0 .. 1)
			for (size_t k = 0; k < pa.size (); k++) {
				P r{ pa[k], err };
				if (!pa[k].is_object ()) return fail ("section " + N + ": point " + std::to_string (k + 1) + " is not {x, y}");
				double x = r.Num ("x", 0, -50, 50), y = r.Num ("y", 0, -50, 50);
				if (!r.ok) { if (err) *err = "section " + N + ", point " + std::to_string (k + 1) + ": " + *err; return false; }
				if (mirror) { x = std::max (0.0, x); if (k == 0 || k + 1 == pa.size ()) x = 0; }   // (a mirrored half: on the right, its ends on the centre line)
				p.push_back (P2{ Rn (x, QL), Rn (y, QL) });
				sh.push_back (SharpW (pa[k]));
			}
			const bool endSec = i == 0 || i + 1 == S.size ();
			const json &E = ends[i == 0 ? 0 : 1];
			if (endSec && E["end"] == "ring") {
				// a fitted end: the kit's circle, the points spaced evenly round it
				const double R = E["fit"].get<double> () / 2;
				for (int k = 0; k < np; k++) {
					double a = PI / 2 - (mirror ? PI * k / (np - 1) : 2 * PI * k / np);
					p[(size_t)k] = P2{ Rn (mirror && (k == 0 || k == np - 1) ? 0.0 : R * std::cos (a), QL), Rn (R * std::sin (a), QL) };
					sh[(size_t)k] = 0;
				}
			}
			const bool point = endSec && E["end"] == "point";
			double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
			for (const P2 &a : p) x0 = std::min (x0, mirror ? -a[0] : a[0]), x1 = std::max (x1, a[0]), y0 = std::min (y0, a[1]), y1 = std::max (y1, a[1]);
			if (!point && (x1 - x0 < 0.01 || y1 - y0 < 0.01)) return fail ("section " + N + " is too small (width and height at least 1 cm)");
			double gap = (i > 0 && ((i == 1 && ends[0]["end"] == "ring") || (i + 1 == S.size () && ends[1]["end"] == "ring"))) ? 0.15 : 0.02;
			if (i > 0 && z < lastZ + gap) return fail ("the sections must go forward along the spine, at least " + Fmt (gap * 100, 0) + " cm apart (section " + N + ")");
			lastZ = z;
			std::vector<double> w (sh.begin (), sh.end ());
			if (!point && Crosses (OutlineOf (p, w, mirror, 8 * (mirror ? 2 * (np - 1) : np)))) return fail ("section " + N + "'s outline crosses itself");
			json s = json::object ();
			s["at"] = Rn (z, QL), s["raise"] = Rn (rs, QL);
			json pts = json::array ();
			for (size_t k = 0; k < p.size (); k++) {
				json a = json::object ();
				a["x"] = p[k][0], a["y"] = p[k][1];
				PutSharp (a, sh[k]);
				pts.push_back (a);
			}
			s["points"] = pts;
			if (sharp && !endSec) s["sharp"] = true;
			if (q.Bool ("onSkin", false) && !endSec && !sharp) s["onSkin"] = true; // [shapeops19]
			secs.push_back (s);
		}
		return true;
	}

	/// A points loft's section values at a station
	struct SecV { double ra = 0; std::vector<P2> p; std::vector<double> w; };

	/// A points loft's sections and the splines along its spine (MakeLoft2 and LoftSectionAt share them)
	struct Loft2 {
		bool mirror = true;
		size_t ns = 0, np = 0;
		LoftEnd ends[2];
		bool tip[2] = { false, false };
		std::vector<double> zs, ra;              // the skin's stations (a fitted end's at its ring's lip), raises
		std::vector<std::vector<P2>> p;
		std::vector<std::vector<double>> w;
		std::vector<char> sharp;
		std::vector<char> onSkin;                // [shapeops19] a section put on the skin (a split): not a knot of its run
		struct Run { size_t k0 = 0, k1 = 0; std::vector<Pchip> x, y; Pchip ra; };
		std::vector<Run> runs;                   // runs of smooth sections (as the v1 loft's)

		void Init (const json &c)
		{
			mirror = c.value ("mirror", true);
			const json &S = c["sections"];
			ns = S.size ();
			for (int e = 0; e < 2; e++) {
				const json &E = c[e ? "fwd" : "aft"];
				ends[e].end = E["end"].get<std::string> ();
				if (E.contains ("fit")) ends[e].fit = E["fit"].get<double> ();
				if (E.contains ("blunt")) ends[e].blunt = E["blunt"].get<double> ();
				tip[e] = ends[e].end == "point";
			}
			for (const json &s : S) {
				zs.push_back (s["at"].get<double> ());
				ra.push_back (s["raise"].get<double> ());
				sharp.push_back (s.value ("sharp", false));
				onSkin.push_back (s.contains ("onSkin") && s["onSkin"].is_boolean () && s["onSkin"].get<bool> ());
				std::vector<P2> q;
				std::vector<double> qw;
				for (const json &a : s["points"]) { q.push_back (P2{ a["x"].get<double> (), a["y"].get<double> () }); qw.push_back (SharpW (a)); }
				p.push_back (q), w.push_back (qw);
			}
			np = p[0].size ();
			if (ends[0].end == "ring") zs[0] += RING_LIP;
			if (ends[1].end == "ring") zs[ns - 1] -= RING_LIP;
			size_t k0 = tip[0] ? 1 : 0, kEnd = tip[1] ? ns - 2 : ns - 1;
			for (size_t k = k0; k < kEnd;) {
				size_t k1 = k + 1;
				while (k1 < kEnd && !sharp[k1]) k1++;
				Run q;
				q.k0 = k, q.k1 = k1;
				runs.push_back (q);
				k = k1;
			}
			if (runs.empty ()) { Run q; q.k0 = q.k1 = k0; runs.push_back (q); } // (one section between two tips)
			for (Run &R : runs) {
				// the run's knots: [shapeops19] a section on the skin inside it is not one (it lies on the spline of the others)
				std::vector<size_t> knots;
				for (size_t q = R.k0; q <= R.k1; q++) if (q == R.k0 || q == R.k1 || !onSkin[q]) knots.push_back (q);
				std::vector<double> x, yr;
				for (size_t q : knots) x.push_back (zs[q]), yr.push_back (ra[q]);
				const bool one = x.size () == 1;
				if (one) x.push_back (x[0] + 1), yr.push_back (yr[0]);
				// level ends: at a fitted ring and where a nose curve begins
				bool flatL = (R.k0 == 0 && ends[0].end == "ring") || (R.k0 == 1 && tip[0]);
				bool flatR = (R.k1 == ns - 1 && ends[1].end == "ring") || (R.k1 == ns - 2 && tip[1]);
				double dl = flatL ? 0.0 : NAN, dr = flatR ? 0.0 : NAN;
				R.ra.Fit (x, yr, dl, dr);
				R.x.resize (np), R.y.resize (np);
				for (size_t i = 0; i < np; i++) {
					std::vector<double> yx, yy;
					for (size_t q : knots) yx.push_back (p[q][i][0]), yy.push_back (p[q][i][1]);
					if (one) yx.push_back (yx[0]), yy.push_back (yy[0]);
					R.x[i].Fit (x, yx, dl, dr);
					R.y[i].Fit (x, yy, dl, dr);
				}
			}
		}
		const Run &RunAt (double z) const
		{
			for (const Run &R : runs) if (z <= zs[R.k1] + 1e-12) return R;
			return runs.back ();
		}
		SecV InRun (const Run &R, double z) const
		{
			SecV v;
			v.ra = R.ra.Eval (z);
			for (size_t i = 0; i < np; i++) v.p.push_back (P2{ mirror ? std::max (0.0, R.x[i].Eval (z)) : R.x[i].Eval (z), R.y[i].Eval (z) });
			// how sharp: straight between the two sections round z
			size_t q = R.k0;
			while (q + 1 < R.k1 && z > zs[q + 1]) q++;
			size_t q1 = R.k1 > R.k0 ? q + 1 : q;
			double t = q1 > q ? Clamp ((z - zs[q]) / (zs[q1] - zs[q]), 0.0, 1.0) : 0.0;
			for (size_t i = 0; i < np; i++) v.w.push_back (w[q][i] + (w[q1][i] - w[q][i]) * t);
			return v;
		}
		/// in a pointed end's nose (e = 0 aft, 1 fwd): its base section shrunk towards the tip, as the v1 loft's
		SecV Nose (int e, double z) const
		{
			size_t kb = e ? ns - 2 : 1, kt = e ? ns - 1 : 0;
			double s = Clamp ((z - zs[kb]) / (zs[kt] - zs[kb]), 0.0, 1.0);
			double q = 1.0 + ends[e].blunt;
			double f = std::pow (std::max (0.0, 1.0 - std::pow (s, q)), 1.0 / q);
			SecV v;
			v.ra = ra[kb] + (ra[kt] - ra[kb]) * s;
			for (const P2 &a : p[kb]) v.p.push_back (P2{ a[0] * f, a[1] * f });
			v.w = w[kb];
			return v;
		}
	};

	/// A simple polygon (either winding; it may touch itself) in triangles, by ear clipping; indices into p
	std::vector<std::array<int, 3>> EarClip (const std::vector<P2> &p)
	{
		std::vector<std::array<int, 3>> out;
		std::vector<int> V;
		auto same = [&](int a, int b) { return std::fabs (p[(size_t)a][0] - p[(size_t)b][0]) < 1e-12 && std::fabs (p[(size_t)a][1] - p[(size_t)b][1]) < 1e-12; };
		for (int i = 0; i < (int)p.size (); i++) if (V.empty () || !same (i, V.back ())) V.push_back (i);
		while (V.size () > 1 && same (V.front (), V.back ())) V.pop_back ();
		if (V.size () < 3) return out;
		double A = 0, ext = 0;
		for (size_t i = 0; i < V.size (); i++) {
			const P2 &a = p[(size_t)V[i]], &b = p[(size_t)V[(i + 1) % V.size ()]];
			A += a[0] * b[1] - b[0] * a[1];
			ext = std::max ({ ext, std::fabs (a[0]), std::fabs (a[1]) });
		}
		const double sg = A >= 0 ? 1.0 : -1.0, eps = 1e-14 * std::max (ext * ext, 1e-20);
		auto cross = [&](int a, int b, int c) {
			const P2 &A_ = p[(size_t)a], &B = p[(size_t)b], &C = p[(size_t)c];
			return sg * ((B[0] - A_[0]) * (C[1] - A_[1]) - (B[1] - A_[1]) * (C[0] - A_[0]));
		};
		while (V.size () > 3) {
			const int n = (int)V.size ();
			int pick = -1;
			bool tri = true;
			for (int i = 0; i < n && pick < 0; i++) {
				int a = V[(size_t)((i + n - 1) % n)], b = V[(size_t)i], c = V[(size_t)((i + 1) % n)];
				if (cross (a, b, c) <= eps) continue;   // (reflex or flat)
				bool ear = true;
				for (int j = 0; j < n && ear; j++) {
					int q = V[(size_t)j];
					if (q == a || q == b || q == c || same (q, a) || same (q, b) || same (q, c)) continue;
					if (cross (a, b, q) >= -eps && cross (b, c, q) >= -eps && cross (c, a, q) >= -eps) ear = false;
				}
				if (ear) pick = i;
			}
			if (pick < 0) {
				// (no ear: a flat corner goes without a triangle; else, a polygon that crosses itself, the first)
				for (int i = 0; i < n && pick < 0; i++) if (std::fabs (cross (V[(size_t)((i + n - 1) % n)], V[(size_t)i], V[(size_t)((i + 1) % n)])) <= eps) pick = i, tri = false;
				if (pick < 0) pick = 0;
			}
			if (tri) out.push_back ({ V[(size_t)((pick + n - 1) % n)], V[(size_t)pick], V[(size_t)((pick + 1) % n)] });
			V.erase (V.begin () + pick);
		}
		out.push_back ({ V[0], V[1], V[2] });
		return out;
	}

	/// A loft's flat end (a ring of points at one z) closed by ear clipping: as Fan, for any simple outline
	void Cap (Maker &mk, int gi, const std::vector<Vec3> &ring, const Vec3 &normal, bool uvPlanar, Soup *shell, Soup *env)
	{
		std::vector<P2> q;
		for (const Vec3 &v : ring) q.push_back (P2{ v[0], v[1] });
		std::vector<int> vid (ring.size (), -1);
		auto V = [&](int i) {
			if (vid[(size_t)i] < 0) {
				Vertex v;
				v.p = ring[(size_t)i], v.n = normal;
				v.u = uvPlanar ? v.p[0] / TILE : 0, v.v = uvPlanar ? -v.p[1] / TILE : 0;
				vid[(size_t)i] = mk.V (gi, v);
			}
			return vid[(size_t)i];
		};
		for (const auto &t : EarClip (q)) {
			const Vec3 &a = ring[(size_t)t[0]], &b = ring[(size_t)t[1]], &c = ring[(size_t)t[2]];
			Vec3 n = Cross (Sub (b, a), Sub (c, a));
			if (Len (n) <= 1e-12) continue;
			Tri tr{ a, b, c };
			if (Dot (n, normal) < 0) std::swap (tr.b, tr.c);
			if (shell) shell->push_back (tr);
			if (env) env->push_back (tr);
			if (gi >= 0) mk.T (gi, V (t[0]), V (t[1]), V (t[2]));
		}
	}

	/// The hulls of a run of rings: pieces whose rings are within 0.5 mm of straight lines between their
	/// end rings, each the convex hull of its end rings (each ring's own convex hull, at most 99 points:
	/// those that sag least from their neighbours' line left out). A concave section is padded out.
	void PieceHulls2 (std::vector<std::vector<Vec3>> &hulls, const std::vector<std::vector<Vec3>> &rings, const std::vector<double> &zs)
	{
		if (rings.size () < 2) return;
		auto hull = [](const std::vector<Vec3> &ring) {
			// (the points as a part file keeps them, to 0.1 mm, first: a point all but on the line of its
			// neighbours is then left out too, so that every point kept is clearly a corner of the hull)
			std::vector<Vec3> rr;
			std::vector<P2> q;
			for (const Vec3 &v : ring) rr.push_back (Rn3 (v, QL)), q.push_back (P2{ rr.back ()[0], rr.back ()[1] });
			std::vector<int> h = Hull2 (q);
			while (h.size () > 3) {
				size_t best = 0;
				double bd = 1e30;
				for (size_t i = 0; i < h.size (); i++) {
					const P2 &a = q[(size_t)h[(i + h.size () - 1) % h.size ()]], &b = q[(size_t)h[i]], &c = q[(size_t)h[(i + 1) % h.size ()]];
					double l = std::hypot (c[0] - a[0], c[1] - a[1]);
					double d = l > 0 ? std::fabs ((c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0])) / l : std::hypot (b[0] - a[0], b[1] - a[1]);
					if (d < bd) bd = d, best = i;
				}
				if (bd >= 2e-5 && h.size () <= 99) break;
				h.erase (h.begin () + (long)best);
			}
			std::vector<Vec3> out;
			for (int i : h) out.push_back (rr[(size_t)i]);
			return out;
		};
		std::vector<int> cuts = Pieces (rings, zs, 0.0005);
		for (size_t q = 0; q + 1 < cuts.size (); q++) {
			std::vector<Vec3> pts = hull (rings[(size_t)cuts[q]]), b = hull (rings[(size_t)cuts[q + 1]]);
			pts.insert (pts.end (), b.begin (), b.end ());
			AddHull (hulls, pts);
		}
	}

	bool MakeLoft2 (const json &c, Result &r, std::string *err)
	{
		Maker mk;
		Loft2 L;
		L.Init (c);
		const json &S = c["sections"];
		const size_t ns = L.ns, np = L.np;
		const bool mirror = L.mirror;
		const std::vector<double> &zs = L.zs;
		const int M = c["around"].get<int> ();
		const int h = M / 2;

		// where the points are round a ring (rings run as the v1 loft's: from the bottom centre (the outline's
		// sample h), counter-clockwise, i.e. backwards through the outline)
		std::vector<int> cnt = SpanCounts ((int)np, mirror, M);
		auto ringIndex = [&](int o) { return ((h - o) % M + M) % M; };
		std::vector<int> ctrlAt ((size_t)M, -1);
		{
			int o = 0;
			for (size_t k = 0; k < np; k++) {
				ctrlAt[(size_t)ringIndex (o)] = (int)k;
				if (mirror && k > 0 && k + 1 < np) ctrlAt[(size_t)ringIndex (M - o)] = (int)k;
				if (k < cnt.size ()) o += cnt[k];
			}
		}
		std::vector<char> crease (np, 0);   // a point sharp on any section: its column twice (one-sided normals where sharp)
		for (size_t q = 0; q < ns; q++) for (size_t k = 0; k < np; k++) if (L.w[q][k] > 0) crease[k] = 1;
		auto ringOf = [&](const SecV &v, double z) {
			std::vector<P2> o = OutlineOf (v.p, v.w, mirror, M);
			std::vector<Vec3> ring ((size_t)M);
			for (int i = 0; i < M; i++) { const P2 &q = o[(size_t)ringIndex (i) % o.size ()]; ring[(size_t)i] = Vec3{ q[0], v.ra + q[1], z }; }
			// at a fitted end's lip the skin is the kit's circle (the curve through a few points on it falls
			// inside it between them): each sample put on the circle, out from the spine
			for (int e = 0; e < 2; e++) {
				if (L.ends[e].end != "ring" || std::fabs (z - zs[e ? ns - 1 : 0]) > 1e-3) continue;
				const double R = L.ends[e].fit / 2;
				for (Vec3 &a : ring) {
					double dx = a[0], dy = a[1] - v.ra, d = std::hypot (dx, dy);
					if (d > 1e-12) a[0] = dx / d * R, a[1] = v.ra + dy / d * R;
				}
			}
			return ring;
		};

		// the spans: (z0, z1, evaluator, nose?) in order aft to forward
		struct Span { double z0, z1; std::function<SecV (double)> f; int nose; bool runEnd; };
		std::vector<Span> spans;
		if (L.tip[0]) spans.push_back (Span{ zs[0], zs[1], [&L](double z) { return L.Nose (0, z); }, 0, true });
		for (const Loft2::Run &R : L.runs) {
			const Loft2::Run *rp = &R;
			for (size_t q = R.k0; q < R.k1; q++) spans.push_back (Span{ zs[q], zs[q + 1], [rp, &L](double z) { return L.InRun (*rp, z); }, -1, q + 1 == R.k1 });
		}
		if (L.tip[1]) spans.push_back (Span{ zs[ns - 2], zs[ns - 1], [&L](double z) { return L.Nose (1, z); }, 1, true });
		// rings along each span: by its length and how much its outline changes, at least 2 (a nose 8)
		std::vector<double> wgt;
		double wsum = 0;
		for (const Span &sp : spans) {
			double w = 0;
			SecV prev = sp.f (sp.z0);
			for (int i = 1; i <= 16; i++) {
				double z = sp.z0 + (sp.z1 - sp.z0) * i / 16;
				SecV v = sp.f (z);
				double d = 0;
				for (size_t k = 0; k < np; k++) d += std::pow (v.p[k][0] - prev.p[k][0], 2) + std::pow (v.p[k][1] - prev.p[k][1], 2);
				w += std::sqrt (std::pow ((sp.z1 - sp.z0) / 16, 2) + d / np + std::pow (v.ra - prev.ra, 2));
				prev = v;
			}
			wgt.push_back (w), wsum += w;
		}
		const int along = c["along"].get<int> ();

		// the skin's columns: each ring point once, a crease's twice (its two sides), the seam again at the end
		std::vector<int> colIdx, colSide;
		auto creaseAt = [&](int i) { return ctrlAt[(size_t)i] >= 0 && crease[(size_t)ctrlAt[(size_t)i]]; };
		for (int i = 0; i < M; i++) {
			if (creaseAt (i) && i > 0) colIdx.push_back (i), colSide.push_back (-1);
			colIdx.push_back (i), colSide.push_back (creaseAt (i) ? 1 : 0);
		}
		colIdx.push_back (0), colSide.push_back (creaseAt (0) ? -1 : 0);
		const int C = (int)colIdx.size ();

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

		std::vector<std::vector<Vec3>> allRings;
		std::vector<SecV> allVals;
		std::vector<double> allZ;
		std::vector<std::vector<Vec3>> pieceRings;
		std::vector<double> pieceZ;
		size_t si = 0;
		while (si < spans.size ()) {
			// a grid of the spans up to the next crease (a sharp section, a nose's start)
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
					if (sp.nose == 1) t = std::sin (PI / 2 * t);
					else if (sp.nose == 0) t = 1.0 - std::sin (PI / 2 * (1.0 - t));
					rz.push_back (sp.z0 + (sp.z1 - sp.z0) * t);
					rspan.push_back ((int)q);
				}
			}
			Grid g;
			g.Init ((int)rz.size (), C);
			for (int row = 0; row < g.rows; row++) {
				const Span &sp = spans[(size_t)rspan[(size_t)row]];
				double z = rz[(size_t)row];
				const Span &spv = (row + 1 < g.rows && rspan[(size_t)row + 1] != rspan[(size_t)row] && rz[(size_t)row] >= spans[(size_t)rspan[(size_t)row + 1]].z0 - 1e-12) ? spans[(size_t)rspan[(size_t)row + 1]] : sp;
				SecV v = spv.f (z);
				double zlo = spans[si].z0, zhi = spans[sj].z1;
				double hz = std::min (1e-4, (zhi - zlo) * 1e-3);
				double za = std::max (zlo, z - hz), zb = std::min (zhi, z + hz);
				auto valAt = [&](double zz) {
					for (size_t q = si; q <= sj; q++) if (zz <= spans[q].z1 + 1e-12) return spans[q].f (zz);
					return spans[sj].f (zz);
				};
				SecV va = valAt (za), vb = valAt (zb);
				std::vector<Vec3> P = ringOf (v, z), A = ringOf (va, za), B = ringOf (vb, zb);
				double ext = 0, area = 0, per = 0;
				for (int i = 0; i < M; i++) {
					const Vec3 &a = P[(size_t)i], &b = P[(size_t)((i + 1) % M)];
					ext = std::max ({ ext, std::fabs (a[0]), std::fabs (a[1] - v.ra) });
					area += a[0] * b[1] - b[0] * a[1];
					per += Len (Sub (b, a));
				}
				const bool pole = ext < 1e-7;
				if (!pole) {
					std::vector<P2> q2;
					for (const Vec3 &a : P) q2.push_back (P2{ a[0], a[1] });
					if (Crosses (q2)) {
						size_t k = 0;
						while (k + 2 < ns && z > zs[k + 1]) k++;
						if (err) *err = "the outline crosses itself between sections " + std::to_string (k + 1) + " and " + std::to_string (k + 2) + " (at " + Fmt (z, 2) + " m)";
						return false;
					}
				}
				double arc = 0;
				for (int col = 0; col < C; col++) {
					const int i = colIdx[(size_t)col];
					Vertex &vx = g.at (row, col);
					vx.p = P[(size_t)i];
					if (col > 0 && colIdx[(size_t)col - 1] != i) arc += Len (Sub (P[(size_t)i], P[(size_t)colIdx[(size_t)col - 1]]));
					vx.u = (arc - per / 2) / TILE;
					vx.v = -z / TILE;
					if (pole) {
						Vec3 dir = Unit (Sub (Vec3{ 0, vb.ra, zb }, Vec3{ 0, va.ra, za }));
						vx.n = sp.nose == 0 ? Mul (dir, -1) : dir;
						if (Len (vx.n) < 0.5) vx.n = Vec3{ 0, 0, sp.nose == 0 ? -1.0 : 1.0 };
						continue;
					}
					const int im = (i + M - 1) % M, ip = (i + 1) % M, k = ctrlAt[(size_t)i];
					const int side = (k >= 0 && v.w[(size_t)k] >= 0.5) ? colSide[(size_t)col] : 0;
					Vec3 t = side < 0 ? Sub (P[(size_t)i], P[(size_t)im]) : side > 0 ? Sub (P[(size_t)ip], P[(size_t)i]) : Sub (P[(size_t)ip], P[(size_t)im]);
					Vec3 n = Unit (Cross (t, Sub (B[(size_t)i], A[(size_t)i])));
					Vec3 out = Unit (area >= 0 ? Vec3{ t[1], -t[0], 0 } : Vec3{ -t[1], t[0], 0 });   // (outwards in the ring's plane, either winding)
					if (Dot (n, out) < 0) n = Mul (n, -1);
					if (Len (n) < 0.5) n = out;
					if (Len (n) < 0.5) n = Unit (Sub (P[(size_t)i], Vec3{ 0, v.ra, z }));
					vx.n = n;
				}
				allRings.push_back (P); allVals.push_back (v); allZ.push_back (z);
				pieceRings.push_back (P); pieceZ.push_back (z);
			}
			auto zone = [&](int row, int col) {
				double zc = 0.5 * (rz[(size_t)row] + rz[(size_t)row + 1]);
				if (gNose >= 0 && zc >= noseFrom) return gNose;
				for (size_t b = 0; b < gBand.size (); b++) {
					const json &Bd = sk["bands"][b];
					if (zc >= Bd["from"].get<double> () && zc <= Bd["to"].get<double> ()) return gBand[b];
				}
				const int i = colIdx[(size_t)col];
				if (gBelly >= 0 && (i < bellyK || i >= M - bellyK)) return gBelly;
				return gSkin;
			};
			Emit (mk, g, zone, &mk.shell, &mk.envelope);
			PieceHulls2 (r.hulls, pieceRings, pieceZ);
			pieceRings.clear (), pieceZ.clear ();
			si = sj + 1;
		}

		// the ends
		for (int e = 0; e < 2; e++) {
			const std::vector<Vec3> &ring = e ? allRings.back () : allRings.front ();
			const SecV &v = e ? allVals.back () : allVals.front ();
			const double z = e ? allZ.back () : allZ.front ();
			const double dz = e ? 1.0 : -1.0;
			const Vec3 ctr{ 0, v.ra, z };
			Node nd;
			nd.id = e ? "fwd" : "aft";
			nd.dir = Vec3{ 0, 0, dz };
			nd.up = Vec3{ 0, 1, 0 };
			const std::string &end = L.ends[e].end;
			double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
			for (const Vec3 &a : ring) x0 = std::min (x0, a[0]), x1 = std::max (x1, a[0]), y0 = std::min (y0, a[1]), y1 = std::max (y1, a[1]);
			const double wd = x1 - x0, ht = y1 - y0;
			if (end == "point") continue;
			if (end == "flat") {
				Cap (mk, mk.G ("caps", skin), ring, Vec3{ 0, 0, dz }, true, &mk.shell, &mk.envelope);
				nd.kind = "mount", nd.pos = ctr, nd.size = Rn (std::min (wd, ht), 1e3);
			} else if (end == "open") {
				// an intake: the wall turned in (towards the outline's centroid), to a dark bulkhead a little way inside
				auto centroid = [](const std::vector<Vec3> &R) {
					double A = 0, cx = 0, cy = 0, ax = 0, ay = 0;
					for (size_t i = 0; i < R.size (); i++) {
						const Vec3 &a = R[i], &b = R[(i + 1) % R.size ()];
						double cr = a[0] * b[1] - b[0] * a[1];
						A += cr, cx += (a[0] + b[0]) * cr, cy += (a[1] + b[1]) * cr, ax += a[0], ay += a[1];
					}
					if (std::fabs (A) < 1e-12) return Vec3{ ax / R.size (), ay / R.size (), 0 };
					return Vec3{ cx / (3 * A), cy / (3 * A), 0 };
				};
				const Vec3 c0 = centroid (ring);
				double rmin = 1e30;
				for (const Vec3 &a : ring) rmin = std::min (rmin, std::hypot (a[0] - c0[0], a[1] - c0[1]));
				const double wall = std::min (0.03, 0.3 * rmin);
				const double depth = std::min ({ 0.6, 0.4 * (S[ns - 1]["at"].get<double> () - S[0]["at"].get<double> ()), 0.5 * std::fabs (e ? S[ns - 1]["at"].get<double> () - S[ns - 2]["at"].get<double> () : S[1]["at"].get<double> () - S[0]["at"].get<double> ()) });
				// (the deep end of the wall follows the skin's own outline there: it stays inside it)
				std::vector<Vec3> vd = ring;
				{
					const double zt = z - dz * depth;
					for (const Span &sp : spans) if (zt >= sp.z0 - 1e-12 && zt <= sp.z1 + 1e-12) { vd = ringOf (sp.f (zt), zt); break; }
				}
				const Vec3 cd = centroid (vd);
				int gi = mk.G ("inside", Finish{ "metal", "grey" });
				int gd = mk.G ("bulkhead", Finish{ "composite", "natural" });
				Grid lip, wallg;
				lip.Init (2, M + 1), wallg.Init (2, M + 1);
				double per = 0;
				for (int i = 0; i < M; i++) per += Len (Sub (ring[(size_t)((i + 1) % M)], ring[(size_t)i]));
				std::vector<Vec3> deep;
				for (int i = 0; i <= M; i++) {
					const Vec3 &po = ring[(size_t)(i % M)];
					Vec3 in{ c0[0] - po[0], c0[1] - po[1], 0 };
					double d = Len (in);
					Vec3 pi = d > 1e-12 ? Add (po, Mul (in, std::min (wall, 0.5 * d) / d)) : po;
					const Vec3 &pd = vd[(size_t)(i % M)];
					Vec3 od{ pd[0] - cd[0], pd[1] - cd[1], 0 };
					double ld = Len (od), rd = std::max (0.005, std::min (ld - wall, Len (Sub (pi, Vec3{ c0[0], c0[1], z })))) ;
					Vec3 pdi = ld > 1e-12 ? Vec3{ cd[0] + od[0] / ld * rd, cd[1] + od[1] / ld * rd, z - dz * depth } : Vec3{ cd[0], cd[1], z - dz * depth };
					Vertex a, b, cc;
					a.p = po, b.p = pi, cc.p = pdi;
					a.n = b.n = Vec3{ 0, 0, dz };
					cc.n = d > 1e-12 ? Mul (in, 1.0 / d) : Vec3{ 0, 0, -dz };
					a.u = b.u = cc.u = (double)i / M * per / TILE;
					a.v = 0, b.v = -wall / TILE, cc.v = -(wall + depth) / TILE;
					lip.at (0, i) = a, lip.at (1, i) = b;
					Vertex w0 = b, w1 = cc;
					w0.n = w1.n = cc.n;
					wallg.at (0, i) = w0, wallg.at (1, i) = w1;
					if (i < M) deep.push_back (pdi);
				}
				Emit (mk, lip, [&](int, int) { return gi; }, &mk.shell, nullptr);
				Emit (mk, wallg, [&](int, int) { return gi; }, &mk.shell, nullptr);
				Cap (mk, gd, deep, Vec3{ 0, 0, dz }, true, &mk.shell, nullptr);
				Cap (mk, -1, ring, Vec3{ 0, 0, dz }, false, nullptr, &mk.envelope);
				nd.kind = "stack", nd.pos = ctr, nd.size = Rn (std::sqrt (wd * ht), 1e3);
			} else { // ring: the kit's joint ring, as the v1 loft's (its band on the ring's own sides)
				const double zj = S[e ? ns - 1 : 0]["at"].get<double> ();
				const double fit = L.ends[e].fit;
				JointRing (mk, fit, zj, e == 0, v.ra, Sides (fit));
				RingBulkhead (mk, fit, zj, e == 0, v.ra, Sides (fit));
				RingBand (mk, r.hulls, fit, zj, e == 0, v.ra, Sides (fit));
				nd.kind = "stack", nd.pos = Vec3{ 0, v.ra, zj }, nd.size = fit;
			}
			nd.pos = Rn3 (nd.pos, 1e5);
			r.nodes.push_back (nd);
		}

		for (size_t k = 0; k < allRings.size (); k++) {
			const std::vector<Vec3> &R = allRings[k];
			double A = 0;
			for (size_t i = 0; i < R.size (); i++) { const Vec3 &a = R[i], &b = R[(i + 1) % R.size ()]; A += a[0] * b[1] - b[0] * a[1]; }
			r.areaAlong.push_back ({ allZ[k], std::fabs (A) / 2 });
		}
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

	/// [v2] LoftSectionAt for a points loft
	bool LoftSectionAt2 (const json &c, double z, json &out)
	{
		Loft2 L;
		L.Init (c);
		size_t k0 = L.tip[0] ? 1 : 0, k1 = L.tip[1] ? L.ns - 2 : L.ns - 1;
		if (k1 <= k0 || z < L.zs[k0] - 1e-9 || z > L.zs[k1] + 1e-9) return false;
		z = Clamp (z, L.zs[k0], L.zs[k1]);
		SecV v = L.InRun (L.RunAt (z), z);
		out = json::object ();
		out["at"] = Rn (z, QL);
		out["raise"] = Rn (v.ra, QL);
		json pts = json::array ();
		for (size_t k = 0; k < v.p.size (); k++) {
			json a = json::object ();
			a["x"] = Rn (v.p[k][0], QL), a["y"] = Rn (v.p[k][1], QL);
			PutSharp (a, v.w[k]); // [shapeops19] (was: sharp when more than half: a split changed the shape)
			pts.push_back (a);
		}
		out["points"] = pts;
		return true;
	}

	// ======================================================================================
	// [regions] (design 19) a cabin and a solid motor inside a loft or a body of revolution; a lifting
	// body's planform

	/// "cabin": {from, to}, "solid": {from, to, burn} (loft, revolution), "liftingBody" (loft): canonical,
	/// written only when given (a shape without them keeps its bytes and its name)
	bool CanonRegions (const std::string &kind, const json &in, json &out, std::string *err)
	{
		auto fail = [&](const std::string &m) { if (err) *err = m; return false; };
		const char *names[2] = { "cabin", "solid motor" };
		for (int k = 0; k < 2; k++) {
			const char *key = k ? "solid" : "cabin";
			if (!in.contains (key) || in[key].is_null ()) continue;
			const json &j = in[key];
			if (!j.is_object () || !j.contains ("from") || !j.contains ("to")) return fail (std::string ("\"") + key + "\" needs {from, to}" + (k ? " (and burn)" : ""));
			P q{ j, err };
			double a = q.Num ("from", 0, -1e3, 1e3), b = q.Num ("to", 0, -1e3, 1e3);
			double burn = k ? q.Num ("burn", 60.0, 0.5, 1000) : 0;   // [s] (60 s unless given)
			const bool gimbal = k && j.contains ("gimbal");          // [r19] (task 6.3 fix 1) its nozzle's gimbal [deg] (written only when given)
			double gim = gimbal ? q.Num ("gimbal", 0.0, 0.0, 30.0) : 0;
			if (!q.ok) return false;
			if (b < a + 0.01) return fail (std::string ("the ") + names[k] + " must end at least 1 cm forward of where it starts");
			json o = json::object ();
			o["from"] = Rn (a, QL), o["to"] = Rn (b, QL);
			if (k) o["burn"] = Rn (burn, 1e2);
			if (gimbal) o["gimbal"] = Rn (gim, 1e2);
			out[key] = o;
		}
		if (out.contains ("cabin") && out.contains ("solid")) {
			const json &c = out["cabin"], &s = out["solid"];
			if (std::max (c["from"].get<double> (), s["from"].get<double> ()) < std::min (c["to"].get<double> (), s["to"].get<double> ())) return fail ("the cabin and the solid motor overlap");
		}
		if (kind == "revolution" && out.contains ("solid") && out.value ("hollow", false)) return fail ("a hollow shape cannot hold a solid motor");
		if (kind == "loft" && in.contains ("liftingBody") && !in["liftingBody"].is_null ()) {
			if (!in["liftingBody"].is_boolean ()) return fail ("\"liftingBody\" is not true or false");
			if (in["liftingBody"].get<bool> ()) out["liftingBody"] = true;
		}
		return true;
	}

	/// The top-view planform of a loft's skin (its rings' widths along z, the skin's zones): area; span the
	/// widest; the mean chord (1/S) int c(x)^2 dx; aspect span^2 / area; the quarter chord, at the mean
	/// chord's station (one side's area centroid, as a wing's), placed on the whole planform's centroid line
	std::optional<Planform> BodyPlanform (const Mesh &m)
	{
		std::map<double, std::array<double, 4>> rows;   // z -> xmin, xmax, ymin, ymax
		for (const Group &g : m.groups) {
			if (!(g.label == "skin" || g.label == "belly" || g.label == "nose" || g.label.rfind ("band", 0) == 0)) continue;
			for (const Vertex &v : g.vtx) {
				auto it = rows.find (v.p[2]);
				if (it == rows.end ()) rows[v.p[2]] = { v.p[0], v.p[0], v.p[1], v.p[1] };
				else {
					auto &e = it->second;
					e[0] = std::min (e[0], v.p[0]), e[1] = std::max (e[1], v.p[0]), e[2] = std::min (e[2], v.p[1]), e[3] = std::max (e[3], v.p[1]);
				}
			}
		}
		if (rows.size () < 2) return std::nullopt;
		std::vector<double> z, x0, x1, ym;
		for (const auto &kv : rows) z.push_back (kv.first), x0.push_back (kv.second[0]), x1.push_back (kv.second[1]), ym.push_back (0.5 * (kv.second[2] + kv.second[3]));
		const size_t n = z.size ();
		double area = 0, lo = 1e30, hi = -1e30;
		for (size_t k = 0; k < n; k++) {
			lo = std::min (lo, x0[k]), hi = std::max (hi, x1[k]);
			if (k + 1 < n) area += 0.5 * ((x1[k] - x0[k]) + (x1[k + 1] - x0[k + 1])) * (z[k + 1] - z[k]);
		}
		if (area <= 1e-9 || hi - lo <= 1e-9) return std::nullopt;
		// the chord at x (the skin between rings straight): its length, its leading (forward) and trailing ends
		auto chord = [&](double x, double &le, double &te) {
			double len = 0;
			le = -1e30, te = 1e30;
			for (size_t k = 0; k + 1 < n; k++) {
				double t0 = 0, t1 = 1;
				// x0 (t) <= x and x1 (t) >= x, both straight in t
				auto clip = [&](double p, double q, bool below) {   // below: p + q t <= x, else p + q t >= x
					double f = below ? x - p : p - x, s = below ? q : -q;   // s t <= f
					if (std::fabs (s) < 1e-15) { if (f < 0) t1 = -1; return; }
					if (s > 0) t1 = std::min (t1, f / s); else t0 = std::max (t0, f / s);
				};
				clip (x0[k], x0[k + 1] - x0[k], true);
				clip (x1[k], x1[k + 1] - x1[k], false);
				if (t1 <= t0) continue;
				double dz = z[k + 1] - z[k];
				len += (t1 - t0) * dz;
				le = std::max (le, z[k] + t1 * dz), te = std::min (te, z[k] + t0 * dz);
			}
			return len;
		};
		const int N = 400;
		const double dx = (hi - lo) / N;
		double S = 0, Sx = 0, Sc2 = 0;
		std::vector<double> cs (N);
		for (int i = 0; i < N; i++) {
			double x = lo + (i + 0.5) * dx, le, te;
			cs[(size_t)i] = chord (x, le, te);
			S += cs[(size_t)i] * dx, Sx += x * cs[(size_t)i] * dx, Sc2 += cs[(size_t)i] * cs[(size_t)i] * dx;
		}
		if (S <= 1e-9) return std::nullopt;
		const double xc = Sx / S;
		double Sh = 0, Shx = 0;   // (the side out from the centroid line)
		for (int i = 0; i < N; i++) { double x = lo + (i + 0.5) * dx; if (x >= xc) Sh += cs[(size_t)i] * dx, Shx += x * cs[(size_t)i] * dx; }
		const double xm = Sh > 0 ? Shx / Sh : xc;
		double le, te;
		if (chord (xm, le, te) <= 0) chord (xc, le, te);
		const double cz = le - 0.25 * (le - te);
		double cy = ym.front ();
		for (size_t k = 0; k + 1 < n; k++) if (cz >= z[k] && cz <= z[k + 1]) { cy = ym[k] + (ym[k + 1] - ym[k]) * (cz - z[k]) / std::max (1e-12, z[k + 1] - z[k]); break; }
		if (cz > z.back ()) cy = ym.back ();
		Planform pf;
		pf.area = Rn (area, 1e4);
		pf.span = Rn (hi - lo, 1e4);
		pf.mac = Rn (Sc2 / S, 1e4);
		pf.aspect = Rn ((hi - lo) * (hi - lo) / area, 1e4);
		pf.sweep = 0;
		pf.cp = Rn3 (Vec3{ xc, cy, cz }, 1e4);
		{ // [r19] (accfix C) the area's centroid along z (the width straight between rings): where a stalled body's normal force acts
			double Az = 0, A = 0;
			for (size_t k = 0; k + 1 < n; k++) {
				const double w0 = x1[k] - x0[k], w1 = x1[k + 1] - x0[k + 1], dz = z[k + 1] - z[k];
				A += 0.5 * (w0 + w1) * dz;
				Az += dz * (w0 * (z[k] / 2 + z[k + 1] / 6 - z[k] / 6) + w1 * (z[k] / 6 + z[k + 1] / 3));
			}
			pf.centroid = Rn3 (Vec3{ xc, cy, A > 0 ? Az / A : cz }, 1e4);
		}
		pf.normal = Vec3{ 0, 1, 0 };
		return pf;
	}

	/// The regions of a made shape: in its stations (a loft's first to last section, a body's base to top),
	/// a solid motor's volume the envelope's between its stations; a lifting body's planform
	bool MakeRegions (const json &c, Result &r, std::string *err)
	{
		if (!c.contains ("cabin") && !c.contains ("solid") && !c.contains ("liftingBody")) return true;
		double zlo = 1e30, zhi = -1e30;
		if (r.kind == "loft") zlo = c["sections"].front ()["at"].get<double> (), zhi = c["sections"].back ()["at"].get<double> ();
		for (const auto &a : r.areaAlong) zlo = std::min (zlo, a[0]), zhi = std::max (zhi, a[0]);
		const char *names[2] = { "cabin", "solid motor" };
		for (int k = 0; k < 2; k++) {
			const char *key = k ? "solid" : "cabin";
			if (!c.contains (key)) continue;
			double a = c[key]["from"].get<double> (), b = c[key]["to"].get<double> ();
			if (a < zlo - 1e-6 || b > zhi + 1e-6) {
				if (err) *err = std::string ("the ") + names[k] + " (" + Fmt (a, 3) + " to " + Fmt (b, 3) + " m) runs outside the shape (" + Fmt (zlo, 3) + " to " + Fmt (zhi, 3) + " m)";
				return false;
			}
			if (k) r.solid = Result::Solid{ a, b, Rn (VolumeBetween (r, a, b), 1e4) };
			else r.cabin = std::array<double, 2>{ a, b };
		}
		if (c.value ("liftingBody", false)) {
			r.body = BodyPlanform (r.mesh);
			if (!r.body) { if (err) *err = "the lifting body has no planform"; return false; }
		}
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
	if (kind == "loft") return CanonLoft (in, out, err) && CanonRegions (kind, in, out, err);           // [regions]
	if (kind == "panel") return CanonPanel (in, out, err);
	if (kind == "revolution") return CanonRevolution (in, out, err, false) && CanonRegions (kind, in, out, err);
	if (kind == "fairing") return CanonRevolution (in, out, err, true);
	if (kind == "plate") return CanonPlate (in, out, err);
	if (err) *err = "no shape \"" + kind + "\" (loft, panel, revolution, fairing, plate)";
	return false;
}

int VersionOf (const std::string &kind, const json &params) { return kind == "loft" && HasPoints (params) ? 2 : 1; } // [v2]

std::string Hash (const std::string &kind, const json &canonical)
{
	std::string s = kind + ":" + std::to_string (VersionOf (kind, canonical)) + ":" + canonical.dump ();
	uint64_t h = 1469598103934665603ULL;
	for (unsigned char ch : s) { h ^= ch; h *= 1099511628211ULL; }
	char buf[17];
	snprintf (buf, sizeof (buf), "%08x", (unsigned)((h >> 32) ^ (h & 0xffffffffULL)));
	return buf;
}

bool Generate (const std::string &kind, const json &params, Result &r, std::string *err, int version)
{
	r = Result ();
	json c;
	if (!Canonical (kind, params, c, err)) return false;
	// [v2] made as the version its parameters need (v1 parameters: version 1, to the byte)
	r.version = VersionOf (kind, c);
	if (version < 1 || version > VERSION) { if (err) *err = "no shape generator version " + std::to_string (version) + " (1 to " + std::to_string (VERSION) + ")"; return false; }
	if (r.version > version) {
		if (err) *err = "these parameters need shape generator version " + std::to_string (r.version) + " (freeform sections); version " + std::to_string (version) + " was asked for";
		return false;
	}
	r.kind = kind;
	r.params = c;
	r.hash = Hash (kind, c);
	bool ok = false;
	if (kind == "loft") ok = r.version >= 2 ? MakeLoft2 (c, r, err) : MakeLoft (c, r, err);
	else if (kind == "panel") ok = MakePanel (c, r, err);
	else if (kind == "revolution") ok = MakeRevolution (c, r, err);
	else if (kind == "fairing") ok = MakeFairing (c, r, err);
	else if (kind == "plate") ok = MakePlate (c, r, err);
	if (!ok) return false;
	if (!MakeRegions (c, r, err)) return false;   // [regions]
	// the figures, rounded as a part file's
	r.volume = Rn (r.volume, 1e4), r.area = Rn (r.area, 1e4), r.mass = Rn (r.mass, 10);
	r.cg = Rn3 (r.cg, 1e4), r.inertia = Rn3 (r.inertia, 1e4);
	for (const Group &g : r.mesh.groups)
		if (g.vtx.size () > 65000) { if (err) *err = "the mesh is too fine (a group of " + std::to_string (g.vtx.size ()) + " vertices)"; return false; }
	return true;
}

// =======================================================================
// [r19] design 19's airframe templates (task 5.1): parameter sets for the primitives, offered by the bin's
// "Airframe" group by part (Creator/KitShapes.cpp). Traced from the stock meshes' dimensions
// (Src/Vessel/DeltaGlider/Meshes/deltaglider.msh; Src/Vessel/Atlantis/Atlantis*/Meshes/Atlantis*.msh):
// sections cut from them, then simplified to 8 points a half (sharp and part-way sharp points for chines
// and corners, not more points). The sources of each main dimension: impl19-model/LOG.md, Task 5.1.

namespace {
	/// a freeform section: its station, raise and points {x, y, sharpness 0 .. 1} (the right half, top centre
	/// to bottom centre; with "mirror": false the whole outline clockwise from top centre)
	json PSec (double at, double raise, std::initializer_list<std::array<double, 3>> pts)
	{
		json a = json::array ();
		for (const auto &q : pts) {
			json p{ { "x", q[0] }, { "y", q[1] } };
			if (q[2] >= 1) p["sharp"] = true;
			else if (q[2] > 0) p["sharp"] = q[2];
			a.push_back (p);
		}
		return json{ { "at", at }, { "raise", raise }, { "points", a } };
	}
	/// an ellipse's right half (half width rx, half height ry) as 8 points, top centre to bottom centre
	json ESec (double at, double rx, double ry, double raise = 0)
	{
		json a = json::array ();
		for (int k = 0; k < 8; k++) {
			double t = PI / 2 - PI * k / 7;
			a.push_back (json{ { "x", k == 0 || k == 7 ? 0.0 : Rn (rx * std::cos (t), 1e4) }, { "y", Rn (ry * std::sin (t), 1e4) } });
		}
		return json{ { "at", at }, { "raise", raise }, { "points", a } };
	}
	/// a whole outline (mirror false) scaled about its centre
	json WSec (double at, double scale, const std::vector<std::array<double, 3>> &pts, double raise = 0)
	{
		json a = json::array ();
		for (const auto &q : pts) {
			json p{ { "x", Rn (q[0] * scale, 1e4) }, { "y", Rn (q[1] * scale, 1e4) } };
			if (q[2] >= 1) p["sharp"] = true;
			else if (q[2] > 0) p["sharp"] = q[2];
			a.push_back (p);
		}
		return json{ { "at", at }, { "raise", raise }, { "points", a } };
	}
	json Ends (const json &aft, const json &fwd) { return json{ { "aft", aft }, { "fwd", fwd } }; }
	json Flat () { return json{ { "end", "flat" } }; }
	json Open () { return json{ { "end", "open" } }; }
	json Ring (double fit) { return json{ { "end", "ring" }, { "fit", fit } }; }
	json Point (double blunt) { return json{ { "end", "point" }, { "blunt", blunt } }; }
	json Loft (json sections, const json &ends, json skin = json::object ())
	{
		json p{ { "sections", std::move (sections) }, { "aft", ends["aft"] }, { "fwd", ends["fwd"] } };
		if (!skin.empty ()) p["skin"] = std::move (skin);
		return p;
	}
	json Panel (double root, json panels, double thick, json controls, const char *family = "symmetric", json skin = json::object ())
	{
		json p{ { "rootChord", root }, { "panels", std::move (panels) }, { "thickness", thick }, { "family", family } };
		if (!controls.empty ()) p["controls"] = std::move (controls);
		if (!skin.empty ()) p["skin"] = std::move (skin);
		return p;
	}
	json Pn (double span, double tip, double sweep, double dihedral = 0)
	{
		json p{ { "span", span }, { "tipChord", tip }, { "sweep", sweep } };
		if (dihedral != 0) p["dihedral"] = dihedral;
		return p;
	}
	json Ctl (double from, double to, double chord) { return json::array ({ json{ { "from", from }, { "to", to }, { "chord", chord } } }); }

	// the OMS pod's outline (a whole one: its inboard side, -x, flatter, as the stock pod meets the fuselage), unit scale
	const std::vector<std::array<double, 3>> OMS = {
		{ 0, 1.1, 0 }, { 0.55, 1.0, 0 }, { 0.9, 0.7, 0 }, { 1.0, 0.2, 0 }, { 0.95, -0.3, 0 }, { 0.75, -0.75, 0 }, { 0.4, -1.0, 0 },
		{ 0, -1.08, 0 }, { -0.45, -1.0, 0 }, { -0.75, -0.8, 0.4 }, { -0.85, -0.3, 0 }, { -0.85, 0.2, 0 }, { -0.75, 0.65, 0 }, { -0.45, 0.98, 0 } };

	json Airframe (const std::string &kind, const std::string &id)
	{
		if (kind == "loft") {
			// --- fuselages
			if (id == "dg_body") {
				// the DG's fuselage from its aft face (DG z -7.0) to the nose's joint (z 7.0): the cabin hump down to the
				// wing's upper surface (a crisp edge), the lower body out to the strake's chine (part-way sharp), the belly
				// deepest under the hover engine (deltaglider.msh cut every 1 m; the wings, fins and inside groups left out)
				json s = json::array ({
					PSec (0.0, 0, { { { 0, 0.65, 0 } }, { { 1.0, 0.65, 0 } }, { { 1.55, 0.55, 0 } }, { { 1.8, 0.3, 0 } }, { { 1.85, 0.0, 1 } }, { { 1.85, -0.45, 0.5 } }, { { 1.55, -0.72, 0 } }, { { 0, -0.75, 0 } } }),
					PSec (2.0, 0, { { { 0, 1.2, 0 } }, { { 1.2, 1.2, 0 } }, { { 1.75, 0.95, 0 } }, { { 2.0, 0.5, 0 } }, { { 2.05, 0.0, 1 } }, { { 2.15, -0.55, 0.5 } }, { { 1.85, -1.0, 0 } }, { { 0, -1.05, 0 } } }),
					PSec (5.0, 0, { { { 0, 1.8, 0 } }, { { 1.1, 1.78, 0 } }, { { 1.7, 1.45, 0 } }, { { 2.05, 0.8, 0 } }, { { 2.15, 0.05, 1 } }, { { 2.3, -0.55, 0.5 } }, { { 1.75, -1.2, 0 } }, { { 0, -1.38, 0 } } }),
					PSec (8.0, 0, { { { 0, 2.02, 0 } }, { { 1.0, 2.0, 0 } }, { { 1.6, 1.62, 0 } }, { { 2.05, 1.0, 0 } }, { { 2.15, 0.1, 1 } }, { { 2.3, -0.55, 0.5 } }, { { 1.65, -1.3, 0 } }, { { 0, -1.46, 0 } } }),
					PSec (11.0, 0, { { { 0, 2.05, 0 } }, { { 0.9, 1.98, 0 } }, { { 1.5, 1.55, 0 } }, { { 1.85, 0.9, 0 } }, { { 2.0, 0.1, 1 } }, { { 2.3, -0.5, 0.5 } }, { { 1.9, -1.0, 0 } }, { { 0, -1.12, 0 } } }),
					PSec (12.5, 0, { { { 0, 1.9, 0 } }, { { 0.6, 1.82, 0 } }, { { 1.15, 1.4, 0 } }, { { 1.55, 0.8, 0 } }, { { 1.75, 0.05, 1 } }, { { 2.2, -0.45, 0.5 } }, { { 1.65, -0.95, 0 } }, { { 0, -1.12, 0 } } }),
					PSec (14.0, 0, { { { 0, 1.55, 0 } }, { { 0.45, 1.47, 0 } }, { { 0.92, 1.12, 0 } }, { { 1.28, 0.6, 0 } }, { { 1.42, 0.0, 1 } }, { { 2.0, -0.4, 0.5 } }, { { 1.3, -0.95, 0 } }, { { 0, -1.18, 0 } } }) });
				json p = Loft (s, Ends (Flat (), Flat ()), json{ { "finish", "skin" }, { "tint", "white" }, { "belly", { { "finish", "tiles" }, { "tint", "grey" }, { "up", 0.6 } } } });
				p["liftingBody"] = true;
				p["cabin"] = json{ { "from", 10.6 }, { "to", 14.0 } }; // (DG z 3.6 .. 7.0: the passenger seats to the pilot's)
				return p;
			}
			if (id == "orbiter_body") {
				// Atlantis's fuselage from its aft bulkhead (Atlantis z -12.0) to behind the nose cap (z 16.0): the payload
				// bay doors' crown, the door sill (part-way sharp), straight sides, the lower chine and the flat belly; the crew
				// module's top lower (the windscreen hump is the canopy template) (Atlantis.msh cut every 1 to 2 m)
				json mid = PSec (4.0, 0, { { { 0, 3.47, 0 } }, { { 1.25, 3.25, 0 } }, { { 2.3, 2.45, 0 } }, { { 2.84, 1.28, 0.6 } }, { { 2.88, -0.6, 0 } }, { { 2.84, -1.9, 0.5 } }, { { 2.0, -2.75, 0 } }, { { 0, -2.85, 0 } } });
				json mid2 = mid;
				mid2["at"] = 18.0;
				mid2["points"][6]["y"] = -2.65, mid2["points"][7]["y"] = -2.75;
				json s = json::array ({
					PSec (0.0, 0, { { { 0, 3.5, 0 } }, { { 1.2, 3.35, 0 } }, { { 2.2, 2.7, 0 } }, { { 2.75, 1.5, 0.6 } }, { { 2.8, -0.5, 0 } }, { { 2.75, -1.8, 0.5 } }, { { 1.9, -2.45, 0 } }, { { 0, -2.55, 0 } } }),
					mid, mid2,
					PSec (22.0, 0, { { { 0, 3.47, 0 } }, { { 1.25, 3.25, 0 } }, { { 2.3, 2.45, 0 } }, { { 2.84, 1.28, 0.6 } }, { { 2.9, -0.6, 0 } }, { { 2.84, -1.85, 0.5 } }, { { 2.0, -2.55, 0 } }, { { 0, -2.62, 0 } } }),
					PSec (24.0, 0, { { { 0, 2.6, 0 } }, { { 1.3, 2.5, 0 } }, { { 2.3, 2.1, 0 } }, { { 2.85, 1.3, 0.6 } }, { { 2.9, -0.5, 0 } }, { { 2.8, -1.7, 0.5 } }, { { 1.9, -2.4, 0 } }, { { 0, -2.53, 0 } } }),
					PSec (28.0, 0, { { { 0, 1.87, 0 } }, { { 1.0, 1.8, 0 } }, { { 1.75, 1.35, 0 } }, { { 2.1, 0.6, 0.3 } }, { { 2.13, -0.6, 0 } }, { { 2.0, -1.7, 0.3 } }, { { 1.3, -2.25, 0 } }, { { 0, -2.34, 0 } } }) });
				json p = Loft (s, Ends (Flat (), Flat ()), json{ { "finish", "skin" }, { "tint", "white" }, { "belly", { { "finish", "tiles" }, { "tint", "black" }, { "up", 0.5 } } } });
				p["build"] = "tiles";
				p["liftingBody"] = true;
				p["cabin"] = json{ { "from", 24.0 }, { "to", 28.0 } }; // (Atlantis z 12 .. 16: the crew module, under its windows)
				return p;
			}
			if (id == "slim_tube") // a plain round fuselage, 2.0 m, rings at both ends (8 m)
				return Loft (json::array ({ ESec (0, 1.0, 1.0), ESec (4.0, 1.0, 1.0), ESec (8.0, 1.0, 1.0) }), Ends (Ring (2.0), Ring (2.0)));
			if (id == "cargo_body") {
				// a box 4.0 m wide and 3.6 m high, its corners part-way sharp, a little smaller at the front
				auto box = [](double at, double k) {
					return PSec (at, 0, { { { 0, 1.8 * k, 0 } }, { { 1.1 * k, 1.8 * k, 0 } }, { { 1.75 * k, 1.72 * k, 0.45 } }, { { 2.0 * k, 1.0 * k, 0 } },
						{ { 2.0 * k, -0.9 * k, 0 } }, { { 1.75 * k, -1.72 * k, 0.45 } }, { { 1.1 * k, -1.8 * k, 0 } }, { { 0, -1.8 * k, 0 } } });
				};
				return Loft (json::array ({ box (0, 1), box (9.0, 1), box (10.5, 0.9) }), Ends (Flat (), Flat ()));
			}
			// --- noses
			if (id == "dg_nose") {
				// the DG's nose from the fuselage's joint (DG z 7.0, the dg_body's front section) to the dock's ring
				// (z 10.08, 1.3 m, its centre 0.49 m down: the stock dock's), the strake running out. The ring is on the
				// part's axis (the kit's rings are), the rest raised 0.49 m: its aft node sits 0.49 m up, so on the
				// fuselage's node the ring is where the DG's dock is
				json s = json::array ({
					PSec (0.0, 0.49, { { { 0, 1.55, 0 } }, { { 0.45, 1.47, 0 } }, { { 0.92, 1.12, 0 } }, { { 1.28, 0.6, 0 } }, { { 1.42, 0.0, 1 } }, { { 2.0, -0.4, 0.5 } }, { { 1.3, -0.95, 0 } }, { { 0, -1.18, 0 } } }),
					PSec (1.0, 0.49, { { { 0, 0.95, 0 } }, { { 0.45, 0.88, 0 } }, { { 0.85, 0.6, 0 } }, { { 1.1, 0.2, 0 } }, { { 1.12, -0.2, 1 } }, { { 1.5, -0.55, 0.5 } }, { { 0.9, -1.0, 0 } }, { { 0, -1.18, 0 } } }),
					PSec (2.0, 0.49, { { { 0, 0.5, 0 } }, { { 0.38, 0.45, 0 } }, { { 0.68, 0.27, 0 } }, { { 0.85, 0.0, 0 } }, { { 0.9, -0.3, 0.6 } }, { { 1.0, -0.6, 0.4 } }, { { 0.6, -1.02, 0 } }, { { 0, -1.13, 0 } } }),
					ESec (3.08, 0.65, 0.65) });
				return Loft (s, Ends (Flat (), Ring (1.3)));
			}
			if (id == "blunt_nose") {
				// Atlantis's nose from behind its cap (Atlantis z 16.0: the orbiter body's front section) to its tip
				// (z 20.6, 0.9 m down), blunt
				json s = json::array ({
					PSec (0.0, 0, { { { 0, 1.87, 0 } }, { { 1.0, 1.8, 0 } }, { { 1.75, 1.35, 0 } }, { { 2.1, 0.6, 0.3 } }, { { 2.13, -0.6, 0 } }, { { 2.0, -1.7, 0.3 } }, { { 1.3, -2.25, 0 } }, { { 0, -2.34, 0 } } }),
					PSec (1.5, -0.42, { { { 0, 1.72, 0 } }, { { 0.85, 1.64, 0 } }, { { 1.45, 1.27, 0 } }, { { 1.75, 0.62, 0 } }, { { 1.78, -0.18, 0 } }, { { 1.65, -1.08, 0 } }, { { 1.05, -1.58, 0 } }, { { 0, -1.73, 0 } } }),
					PSec (3.0, -0.63, { { { 0, 1.22, 0 } }, { { 0.6, 1.15, 0 } }, { { 1.05, 0.88, 0 } }, { { 1.3, 0.38, 0 } }, { { 1.32, -0.07, 0 } }, { { 1.22, -0.67, 0 } }, { { 0.75, -1.09, 0 } }, { { 0, -1.22, 0 } } }),
					ESec (4.6, 0.1, 0.1, -0.9) });
				return Loft (s, Ends (Flat (), Point (0.7)), json{ { "finish", "skin" }, { "tint", "white" }, { "belly", { { "finish", "tiles" }, { "tint", "black" }, { "up", 0.5 } } },
					{ "nose", { { "from", 3.7 }, { "finish", "composite" }, { "tint", "grey" } } } });
			}
			if (id == "pointed_nose") // an ogive-like point on a 2.0 m ring
				return Loft (json::array ({ ESec (0, 1.0, 1.0), ESec (1.6, 0.93, 0.93), ESec (3.0, 0.62, 0.62), ESec (4.2, 0.25, 0.25), ESec (4.8, 0.05, 0.05) }), Ends (Ring (2.0), Point (0.2)));
			// --- canopies (surface parts: they sit on a fuselage; flat underneath)
			if (id == "dg_canopy") {
				// the DG's glazing over its cockpit (DG z 4.2 .. 7.6, 1.6 m wide, 0.6 m proud), a bubble tapering both ways
				json s = json::array ({
					PSec (0.0, 0, { { { 0, 0.5, 0 } }, { { 0.3, 0.48, 0 } }, { { 0.55, 0.38, 0 } }, { { 0.7, 0.22, 0 } }, { { 0.77, 0.1, 0 } }, { { 0.78, 0.0, 1 } }, { { 0.4, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (0.7, 0, { { { 0, 0.5, 0 } }, { { 0.3, 0.48, 0 } }, { { 0.55, 0.38, 0 } }, { { 0.7, 0.22, 0 } }, { { 0.77, 0.1, 0 } }, { { 0.78, 0.0, 1 } }, { { 0.4, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (1.9, 0, { { { 0, 0.62, 0 } }, { { 0.38, 0.6, 0 } }, { { 0.65, 0.48, 0 } }, { { 0.78, 0.28, 0 } }, { { 0.8, 0.1, 0 } }, { { 0.8, 0.0, 1 } }, { { 0.4, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (2.9, 0, { { { 0, 0.45, 0 } }, { { 0.3, 0.43, 0 } }, { { 0.5, 0.34, 0 } }, { { 0.62, 0.2, 0 } }, { { 0.65, 0.07, 0 } }, { { 0.65, 0.0, 1 } }, { { 0.33, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (3.5, 0, { { { 0, 0.45, 0 } }, { { 0.3, 0.43, 0 } }, { { 0.5, 0.34, 0 } }, { { 0.62, 0.2, 0 } }, { { 0.65, 0.07, 0 } }, { { 0.65, 0.0, 1 } }, { { 0.33, 0.0, 0 } }, { { 0, 0.0, 0 } } }) });
				return Loft (s, Ends (Point (0.6), Point (0.5)), json{ { "finish", "composite" }, { "tint", "black" } });
			}
			if (id == "orbiter_canopy") {
				// Atlantis's windscreen hump over the crew module (Atlantis z 11.6 .. 15.8, 3.7 m wide, its top 1.05 m
				// over the body's), the windows forward
				json s = json::array ({
					PSec (0.0, 0, { { { 0, 1.0, 0 } }, { { 0.8, 0.97, 0 } }, { { 1.4, 0.8, 0 } }, { { 1.75, 0.5, 0 } }, { { 1.85, 0.2, 0 } }, { { 1.85, 0.0, 1 } }, { { 1.0, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (1.6, 0, { { { 0, 1.05, 0 } }, { { 0.8, 1.02, 0 } }, { { 1.4, 0.85, 0 } }, { { 1.75, 0.55, 0 } }, { { 1.85, 0.22, 0 } }, { { 1.85, 0.0, 1 } }, { { 1.0, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (3.0, 0, { { { 0, 0.6, 0 } }, { { 0.75, 0.58, 0 } }, { { 1.3, 0.48, 0 } }, { { 1.65, 0.32, 0 } }, { { 1.75, 0.12, 0 } }, { { 1.75, 0.0, 1 } }, { { 0.9, 0.0, 0 } }, { { 0, 0.0, 0 } } }),
					PSec (4.2, 0, { { { 0, 0.15, 0 } }, { { 0.7, 0.14, 0 } }, { { 1.2, 0.12, 0 } }, { { 1.5, 0.08, 0 } }, { { 1.6, 0.03, 0 } }, { { 1.6, 0.0, 1 } }, { { 0.8, 0.0, 0 } }, { { 0, 0.0, 0 } } }) });
				return Loft (s, Ends (Flat (), Flat ()), json{ { "finish", "skin" }, { "tint", "white" }, { "nose", { { "from", 2.2 }, { "finish", "composite" }, { "tint", "black" } } } });
			}
			// --- nacelles (surface parts: an open aft end sized to an engine node)
			if (id == "dg_nacelle") // the DG's main engine housing (outer radius 0.73 m at DG z -8.0 .. -7.4), 5.4 m long, open aft for a 1.3 m engine
				return Loft (json::array ({ ESec (0, 0.65, 0.65), ESec (0.5, 0.73, 0.73), ESec (2.8, 0.75, 0.7), ESec (4.6, 0.55, 0.5), ESec (5.4, 0.1, 0.1) }), Ends (Open (), Point (0.7)));
			if (id == "oms_pod") {
				// Atlantis's OMS pod (Atlantis z -6.6 .. -13.0, 2.1 m wide, 2.3 m high), its inboard side flatter: a whole
				// outline (not its own mirror image), open aft for a 1.3 m engine
				json p = Loft (json::array ({ WSec (0, 0.65, OMS), WSec (0.6, 0.95, OMS), WSec (2.8, 1.05, OMS), WSec (4.8, 0.8, OMS), WSec (6.0, 0.1, OMS) }), Ends (Open (), Point (0.6)));
				p["mirror"] = false;
				return p;
			}
			if (id == "slim_pod") // a 1.0 m pod 3.8 m long, open aft for a 0.9 m engine
				return Loft (json::array ({ ESec (0, 0.45, 0.45), ESec (0.4, 0.5, 0.5), ESec (2.4, 0.5, 0.5), ESec (3.3, 0.32, 0.32), ESec (3.8, 0.05, 0.05) }), Ends (Open (), Point (0.5)));
		}
		if (kind == "panel") {
			// --- wings (root on the hull's side; span along +x, chord along z)
			if (id == "dg_delta") // the DG's wing from the strake's chine (DG x 2.3: root chord 14.0 m, DG z 7.0 .. -7.0) to its tip (x 8.9), the
				// leading edge 58 degrees, ailerons DG x 4.2 .. 8.3
				return Panel (14.0, json::array ({ Pn (6.6, 3.2, 58.3) }), 0.075, Ctl (0.25, 0.92, 0.2), "symmetric",
					json{ { "finish", "skin" }, { "tint", "white" }, { "lower", { { "finish", "tiles" }, { "tint", "grey" } } } });
			if (id == "double_delta") { // Atlantis's wing from the fuselage's side (x 2.84: Atlantis z 12.4 .. -11.6): the glove at 80 degrees to
				// x 4.92, the wing at 45.6 degrees to the tip (x 11.88), 3.5 degrees dihedral, the elevons outboard of the glove
				json p = Panel (24.0, json::array ({ Pn (2.08, 12.0, 80.0), Pn (6.96, 4.0, 45.6, 3.5) }), 0.06, Ctl (0.24, 0.98, 0.3), "symmetric",
					json{ { "finish", "skin" }, { "tint", "white" }, { "lower", { { "finish", "tiles" }, { "tint", "black" } } }, { "edge", { { "finish", "composite" }, { "tint", "grey" }, { "chord", 0.06 } } } });
				p["build"] = "tiles";
				return p;
			}
			if (id == "straight") return Panel (2.2, json::array ({ Pn (5.5, 1.5, 3.0, 4.0) }), 0.12, Ctl (0.55, 0.95, 0.25), "cambered");
			if (id == "swept") return Panel (4.0, json::array ({ Pn (6.0, 1.4, 38.0, 3.0) }), 0.09, Ctl (0.5, 0.95, 0.25), "cambered");
			// --- tails (a fin's root on the hull's top: its span up)
			if (id == "fin") { // Atlantis's fin (root chord Atlantis z -6.7 .. -12.3 at y 3.5, 7.9 m high, the leading edge 45.5 degrees), the rudder
				json p = Panel (5.6, json::array ({ Pn (7.9, 1.6, 45.5) }), 0.1, Ctl (0.22, 0.92, 0.35));
				p["build"] = "tiles";
				return p;
			}
			if (id == "dg_tipfins") // a DG wingtip fin (DG z -3.5 .. -7.1 at the tip, 2.6 m over the wing, the leading edge 37 degrees), the rudder:
				// placed off the centre plane it is a mirrored pair
				return Panel (3.6, json::array ({ Pn (2.6, 1.8, 37.0) }), 0.08, Ctl (0.05, 0.95, 0.35));
			if (id == "vtail") // (placed on the hull's side: up at the generator's most dihedral, 30 degrees; a mirrored pair makes the V)
				return Panel (2.4, json::array ({ Pn (2.6, 1.0, 40.0, 30.0) }), 0.09, Ctl (0.1, 0.9, 0.35));
			// --- canards
			if (id == "canard_delta") return Panel (2.2, json::array ({ Pn (1.5, 0.35, 55.0) }), 0.06, Ctl (0.1, 0.95, 0.3));
			if (id == "canard_straight") return Panel (1.1, json::array ({ Pn (1.8, 0.7, 12.0) }), 0.09, Ctl (0.1, 0.9, 0.3));
		}
		if (kind == "plate" && id == "body_flap") // Atlantis's body flap (6.6 m wide, 2.3 m long: Atlantis z -12.1 .. -14.4)
			return json{ { "size", json::array ({ 6.6, 0.4, 2.3 }) }, { "bevel", 0.05 }, { "build", "tiles" }, { "skin", { { "finish", "tiles" }, { "tint", "black" } } } };
		if (kind == "revolution") {
			if (id == "ext_tank") // the Shuttle's external tank (Atlantis_tank.msh: 8.4 m, 46.9 m long; its aft dome 2.6 m deep, its ogive from 37.6 m;
				// the dome's flat 3.2 m across, so that the body has the generator's 96 sides)
				return json{ { "profile", "curve" }, { "points", json::array ({ { 1.6, 0 }, { 2.4, 0.2 }, { 3.0, 0.5 }, { 3.5, 0.92 }, { 3.85, 1.37 }, { 4.05, 1.81 },
					{ 4.15, 2.2 }, { 4.2, 2.6 }, { 4.2, 37.1 }, { 4.12, 37.6 }, { 3.58, 40.6 }, { 2.76, 42.6 }, { 1.83, 44.6 }, { 0.58, 46.6 }, { 0.25, 46.85 }, { 0, 46.95 } }) },
					{ "along", 64 }, { "skin", { { "finish", "foam" }, { "tint", "orange" } } } };
			if (id == "srb") // the Shuttle's solid booster (Atlantis_SRB.msh: 3.74 m, 45.25 m long): the nozzle's bell from its 3.7 m exit (the aft
				// node: the nozzle's) narrowing to 2.6 m, the skirt flaring to 5.1 m, the case, the nose; a solid motor in the case, burning 124 s
				// (the Shuttle booster's), its nozzle gimballing 8 deg (the booster's TVC). [r19] (task 6.3 fix 1) at Real its grain holds
				// Atlantis's 501.7 t (the level's load fraction), burnt at a constant 10.7 MN (vacuum): the same impulse as Atlantis's, whose
				// 14.1 MN SRB_THRUST is the peak of a thrust profile
				return json{ { "profile", "curve" }, { "points", json::array ({ { 1.85, 0 }, { 1.62, 0.6 }, { 1.42, 1.2 }, { 1.32, 1.7 }, { 2.55, 1.8 }, { 2.15, 2.8 }, { 1.87, 3.7 },
					{ 1.87, 40.2 }, { 1.62, 41.8 }, { 1.0, 43.8 }, { 0.55, 44.75 }, { 0.3, 45.1 }, { 0, 45.25 } }) },
					{ "along", 64 }, { "build", "heavy" }, { "solid", { { "from", 3.75 }, { "to", 40.2 }, { "burn", 124 }, { "gimbal", 8 } } },
					{ "skin", { { "finish", "skin" }, { "tint", "white" }, { "bands", json::array ({ { { "from", 0 }, { "to", 1.75 }, { "finish", "nozzle" }, { "tint", "natural" } } }) } } } };
		}
		return json ();
	}
}

std::vector<std::pair<std::string, std::string>> Starters (const std::string &kind)
{
	// (the M4a starters first, then [r19] design 19's airframe templates (task 5.1): the bin's "Airframe" group,
	// Creator/KitShapes.cpp, groups them by part)
	if (kind == "loft") return { { "tube", "Tube, 3.0 m" }, { "tapered", "Tapered tube, 3.0 to 2.0 m" }, { "body", "Flat-bottomed body" }, { "capsule", "Capsule nose, 2.0 m" },
		{ "dg_body", "Fuselage: DG lifting body" }, { "orbiter_body", "Fuselage: Shuttle orbiter body" }, { "slim_tube", "Fuselage: slim tube" }, { "cargo_body", "Fuselage: cargo body" },
		{ "dg_nose", "Nose: DG" }, { "blunt_nose", "Nose: blunt" }, { "pointed_nose", "Nose: pointed" },
		{ "dg_canopy", "Canopy: DG bubble" }, { "orbiter_canopy", "Canopy: Shuttle windscreen" },
		{ "dg_nacelle", "Nacelle: DG engine pod" }, { "oms_pod", "Nacelle: OMS pod" }, { "slim_pod", "Nacelle: slim" } };
	if (kind == "panel") return { { "wing", "Wing" }, { "delta", "Double delta wing" }, { "tail", "Tail fin" }, { "canard", "Canard" },
		{ "dg_delta", "Wing: DG delta" }, { "double_delta", "Wing: Shuttle double delta" }, { "straight", "Wing: straight" }, { "swept", "Wing: swept" },
		{ "fin", "Tail: single fin" }, { "dg_tipfins", "Tail: DG wingtip fins" }, { "vtail", "Tail: V-tail" },
		{ "canard_delta", "Canard: small delta" }, { "canard_straight", "Canard: straight" } };
	if (kind == "revolution") return { { "ogive", "Nose cone, 3.0 m" }, { "cone", "Cone, 2.0 m" }, { "adapter", "Adapter, 3.0 to 2.0 m" }, { "dome", "Dome, 2.0 m" },
		{ "ext_tank", "External tank" }, { "srb", "Solid booster" } };
	if (kind == "fairing") return { { "f30", "Fairing, 3.0 m" }, { "f20", "Fairing, 2.0 m" } };
	if (kind == "plate") return { { "deck", "Deck" }, { "beam", "Beam" }, { "pylon", "Pylon" }, { "body_flap", "Flap: body flap" } };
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
	if (json a = Airframe (kind, id); !a.is_null ()) return a; // [r19]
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
	if (HasPoints (c)) return LoftSectionAt2 (c, z, out);   // [v2]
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

void AirfoilAt (const std::string &family, const std::string &edge, double thickness, double x, double &yt, double &yc)
{
	Section (family, edge, thickness, Clamp (x, 0.0, 1.0), yt, yc); // [shapeops19]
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
		RevOutline o = MakeOutline (t, true);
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

// =======================================================================
// [v2] freeform loft sections

bool SectionToPoints (const json &s, int perHalf, json &out)
{
	if (!s.is_object () || s.contains ("points") || perHalf < 3 || perHalf > 128) return false;
	std::string e;
	P q{ s, &e };
	double z = q.Num ("at", 0, -1e3, 1e3);
	double w = q.Num ("width", 1.0, 0.0, 100);
	double h = q.Num ("height", w, 0.0, 100);
	double up = q.Num ("upper", h / 2, 0.0, 50), lo = q.Num ("lower", h / 2, 0.0, 50);
	double ex = q.Num ("exponent", 2.0, 2.0, 8.0, true);
	double rs = q.Num ("raise", 0.0, -50, 50);
	bool flat = q.Bool ("flatBottom", false), sharp = q.Bool ("sharp", false);
	if (!q.ok) return false;
	const double nu = ex, nl = flat ? 12.0 : ex;
	// the unit curve (a = upper = lower = 1: the spacing does not depend on the section's size, so two
	// sections of the same exponents give points whose tracks are the v1 loft's) from the top down the right
	// side, densely; the points spaced evenly by length and turning together (more at a tight corner)
	auto unit = [&](double th) {
		double c = std::cos (th), sn = std::sin (th);
		return P2{ std::pow (std::fabs (c), 2.0 / (sn >= 0 ? nu : nl)), sn >= 0 ? std::pow (std::fabs (sn), 2.0 / nu) : -std::pow (std::fabs (sn), 2.0 / nl) };
	};
	const int N = 4096;
	std::vector<double> th (N + 1), len (N + 1, 0.0), turn (N + 1, 0.0);
	std::vector<P2> u (N + 1);
	for (int j = 0; j <= N; j++) th[j] = PI / 2 - PI * j / N, u[j] = unit (th[j]);
	for (int j = 1; j <= N; j++) {
		len[j] = len[j - 1] + std::hypot (u[j][0] - u[j - 1][0], u[j][1] - u[j - 1][1]);
		double a = 0;
		if (j >= 2) {
			double ax = u[j - 1][0] - u[j - 2][0], ay = u[j - 1][1] - u[j - 2][1], bx = u[j][0] - u[j - 1][0], by = u[j][1] - u[j - 1][1];
			a = std::fabs (std::atan2 (ax * by - ay * bx, ax * bx + ay * by));
		}
		turn[j] = turn[j - 1] + a;
	}
	auto W = [&](int j) { return len[j] / len[N] + (turn[N] > 1e-9 ? turn[j] / turn[N] : len[j] / len[N]); };
	json pts = json::array ();
	int j = 1;
	for (int k = 0; k < perHalf; k++) {
		double target = 2.0 * k / (perHalf - 1), t = PI / 2;
		if (k == perHalf - 1) t = -PI / 2;
		else if (k > 0) {
			while (j < N && W (j) < target) j++;
			double w0 = W (j - 1), w1 = W (j);
			t = th[j - 1] + (th[j] - th[j - 1]) * (w1 > w0 ? (target - w0) / (w1 - w0) : 0.0);
		}
		P2 c = unit (t);
		double x = (k == 0 || k == perHalf - 1) ? 0.0 : w / 2 * c[0];
		double y = c[1] >= 0 ? up * c[1] : lo * c[1];
		if (k == 0) y = up;
		if (k == perHalf - 1) y = -lo;
		pts.push_back (json{ { "x", Rn (x, QL) }, { "y", Rn (y, QL) } });
	}
	out = json::object ();
	out["at"] = Rn (z, QL);
	out["raise"] = Rn (rs, QL);
	out["points"] = pts;
	if (sharp) out["sharp"] = true;
	return true;
}

std::vector<std::array<double, 2>> Outline (const json &section, bool mirror, int samples)
{
	std::vector<P2> p;
	std::vector<double> w;
	if (!SectionPoints (section, mirror, p, w)) return {};
	double ra = section.contains ("raise") && section["raise"].is_number () ? section["raise"].get<double> () : 0.0;
	std::vector<P2> o = OutlineOf (p, w, mirror, samples);
	for (P2 &q : o) q[1] += ra;
	return o;
}

namespace {
	/// a points loft's sections, all with the same number of points (n), and whether it is mirrored
	bool PointsLoft (json &lp, bool &mirror, int &n)
	{
		if (!HasPoints (lp)) return false;
		mirror = lp.contains ("mirror") && lp["mirror"].is_boolean () ? lp["mirror"].get<bool> () : true;
		n = -1;
		for (const json &s : lp["sections"]) {
			if (!s.is_object () || !s.contains ("points") || !s["points"].is_array ()) return false;
			if (n >= 0 && (int)s["points"].size () != n) return false;
			n = (int)s["points"].size ();
		}
		return n >= 0;
	}
}

bool InsertPoint (json &lp, int after, double t)
{
	bool mirror;
	int n;
	if (!PointsLoft (lp, mirror, n) || !(t > 0 && t < 1)) return false;
	if (after < 0 || after >= (mirror ? n - 1 : n)) return false;
	json out = lp;
	for (json &s : out["sections"]) {
		std::vector<P2> p;
		std::vector<double> w;
		if (!SectionPoints (s, mirror, p, w)) return false;
		P2 v = SpanPoint (p, w, mirror, after, t);
		if (mirror) v[0] = std::max (0.0, v[0]);
		json &pa = s["points"];
		pa.insert (pa.begin () + (after + 1), json{ { "x", Rn (v[0], QL) }, { "y", Rn (v[1], QL) } });
	}
	lp = out;
	return true;
}

bool DeletePoint (json &lp, int index)
{
	bool mirror;
	int n;
	if (!PointsLoft (lp, mirror, n) || n - 1 < 3) return false;
	if (index < (mirror ? 1 : 0) || index > (mirror ? n - 2 : n - 1)) return false;
	for (json &s : lp["sections"]) s["points"].erase ((size_t)index);
	return true;
}

} // namespace shapegen
