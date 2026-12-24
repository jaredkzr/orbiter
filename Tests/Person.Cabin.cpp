// The DeltaGlider V's rooms as they are drawn (DgvCabin.h, the shipped meshes): where a person can go in them, and where not
#include <catch2/catch_test_macros.hpp>
#include "DgvCabin.h"
#include "Mover.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

using namespace person;
namespace cab = dgvcabin;

namespace {
using Group = std::vector<float>;
std::vector<Group> Load (const std::string &name)
{
	std::ifstream f (std::string (DGV_MESHES) + "/" + name + ".msh");
	REQUIRE (f);
	std::vector<Group> out;
	std::string l;
	while (std::getline (f, l)) {
		if (l.compare (0, 5, "GEOM ")) continue;
		int nv = 0, nt = 0;
		std::sscanf (l.c_str (), "GEOM %d %d", &nv, &nt);
		std::vector<float> v (3 * nv);
		for (int i = 0; i < nv; i++) { std::getline (f, l); char *e = l.data (); for (int k = 0; k < 3; k++) v[3 * i + k] = std::strtof (e, &e); }
		Group g;
		g.reserve (9 * nt);
		for (int i = 0; i < nt; i++) { std::getline (f, l); char *e = l.data (); for (int k = 0; k < 3; k++) { const long j = std::strtol (e, &e, 10); g.insert (g.end (), &v[3 * j], &v[3 * j] + 3); } }
		out.push_back (std::move (g));
	}
	return out;
}

struct Cabin {
	Solids s;
	std::map<int, int> body;                               // part: body
	int nose = -1, bay = -1;
	Cabin ()
	{
		static std::map<int, std::vector<Group>> mesh;
		for (auto &q : cab::Pieces ()) {
			if (!mesh.count (q.mesh)) mesh[q.mesh] = Load (cab::FILES[q.mesh]);
			std::vector<float> t;
			for (unsigned g : q.groups) { REQUIRE (g < mesh[q.mesh].size ()); const Group &a = mesh[q.mesh][g]; t.insert (t.end (), a.begin (), a.end ()); }
			if (cab::PlaceOf (q.mesh) >= 0) for (size_t i = 0; i < t.size (); i += 3) { const VECTOR3 v = cab::Placed (q.mesh, _V(t[i], t[i+1], t[i+2])); t[i] = (float)v.x, t[i+1] = (float)v.y, t[i+2] = (float)v.z; }
			body[q.part] = s.Add (t);
		}
		nose = s.Add (cab::Quad (cab::OUT_NOSE)), bay = s.Add (cab::Quad (cab::OUT_BAY));
	}
	void Set (const cab::Doors &d, const cab::Furniture &f, bool module)
	{
		for (auto &b : body) {
			s.Place (b.second, cab::PoseOf ((cab::Part)b.first, d, f));
			if (b.first == cab::ROOM || b.first == cab::SAFE_MOD || (b.first >= cab::TABLE_A && b.first < cab::SAFE_DOOR) || b.first == cab::SAFE_DOOR + dgvsafety::ACCESS3) s.Solid (b.second, module);
		}
		s.Place (nose, cab::PoseOf (cab::PORT, d, f));
		s.Solid (bay, !module);
	}
};
Cabin &Ship () { static Cabin c; return c; }

// the places a head of radius r can float to from a point: a grid's cells, its neighbours joined where nothing is between
struct Reach {
	static constexpr double H = 0.08;
	const Vec lo = {-2.4, -1.6, -1.0};
	const int nx = 60, ny = 45, nz = 145;
	std::vector<char> in;
	int n = 0;
	Vec min = {9, 9, 99}, max = {-9, -9, -99};
	Vec At (int i, int j, int k) const { return {lo.x + i * H, lo.y + j * H, lo.z + k * H}; }
	Reach (const Space &s, const Vec &from, double r) : in (nx * ny * nz, 0)
	{
		std::vector<char> free (nx * ny * nz, 2);
		auto ok = [&](int i, int j, int k) { char &f = free[(k * ny + j) * nx + i]; if (f == 2) f = s.Free (At (i, j, k), r); return f != 0; };
		std::vector<int> todo;
		auto put = [&](int i, int j, int k) {
			in[(k * ny + j) * nx + i] = 1, n++, todo.push_back ((k * ny + j) * nx + i);
			const Vec p = At (i, j, k);
			min = {std::min (min.x, p.x), std::min (min.y, p.y), std::min (min.z, p.z)}, max = {std::max (max.x, p.x), std::max (max.y, p.y), std::max (max.z, p.z)};
		};
		const int i0 = (int)std::lround ((from.x - lo.x) / H), j0 = (int)std::lround ((from.y - lo.y) / H), k0 = (int)std::lround ((from.z - lo.z) / H);
		if (ok (i0, j0, k0)) put (i0, j0, k0);
		while (!todo.empty ()) {
			const int c = todo.back (); todo.pop_back ();
			const int i = c % nx, j = c / nx % ny, k = c / nx / ny;
			const int d[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
			for (auto &q : d) {
				const int a = i + q[0], b = j + q[1], e = k + q[2];
				if (a < 0 || b < 0 || e < 0 || a >= nx || b >= ny || e >= nz || in[(e * ny + b) * nx + a] || !ok (a, b, e)) continue;
				put (a, b, e);
			}
		}
	}
	bool To (const Vec &p, double near = 0.15) const
	{
		for (int k = 0; k < nz; k++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
			if (!in[(k * ny + j) * nx + i]) continue;
			const Vec q = At (i, j, k);
			if (std::hypot (q.x - p.x, std::hypot (q.y - p.y, q.z - p.z)) < near) return true;
		}
		return false;
	}
};
const Vec AISLE = {0, 1.1, 4.8}, CHAMBER = {0, 0.4, 3.4}, IN_MODULE = {0, 0.8, 1.35}, IN_NOSE = {0, -0.15, 7.4};
}

TEST_CASE ("map", "[.map]")
{
	Cabin &c = Ship ();
	const char *e = std::getenv ("SET");
	cab::Doors d; cab::Furniture f; int module = 1; double r = 0.18;
	if (e) std::sscanf (e, "%lf,%lf,%lf,%lf,%lf,%lf,%d,%lf", &d.lockIn, &d.lockOut, &d.noseIn, &d.noseOut, &d.port, &f.table, &module, &r);
	f.bedL = f.bedR = f.table;
	c.Set (d, f, module != 0);
	const Reach q (c.s, AISLE, r);
	std::printf ("%zu triangles, %d cells, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f\n", c.s.Triangles (), q.n, q.min.x, q.max.x, q.min.y, q.max.y, q.min.z, q.max.z);
	for (int k = q.nz - 1; k >= 0; k--) {                   // seen from above, and from the left
		std::string a, b;
		for (int i = 0; i < q.nx; i++) { int m = 0; for (int j = 0; j < q.ny; j++) m += q.in[(k * q.ny + j) * q.nx + i]; a += m ? (m < 10 ? char ('0' + m) : char ('a' + m - 10)) : '.'; }
		for (int j = 0; j < q.ny; j++) { int m = 0; for (int i = 0; i < q.nx; i++) m += q.in[(k * q.ny + j) * q.nx + i]; b += m ? (m < 10 ? char ('0' + m) : char ('a' + m - 10)) : '.'; }
		std::printf ("%5.2f %s  %s\n", q.lo.z + k * q.H, a.c_str (), b.c_str ());
	}
}

namespace {
// goes from place to place (x, z; floating also y) by wishes alone; how far it got
size_t Travel (Mover &m, bool walk, const std::vector<Vec> &way, bool tell = false)
{
	for (size_t i = 0; i < way.size (); i++) {
		int n = 0;
		for (; n < 900; n++) {
			const Vec e = m.Eye ();
			const double drop = walk && way[i].y < 0.3 ? -1 : 0;      // (on foot: it gets down where the way is low)
			Vec d = {way[i].x - e.x, walk ? 0 : way[i].y - e.y, way[i].z - e.z};
			const double l = std::hypot (d.x, std::hypot (d.y, d.z));
			if (l < 0.12) break;
			d = {d.x / l, d.y / l, d.z / l};
			m.Step (1 / 60.0, {{d.x, walk ? drop : d.y, d.z}, walk});
		}
		if (tell) std::printf ("%s to %.2f %.2f %.2f: at %.2f %.2f %.2f after %.1f s, height %.2f\n", walk ? "walk" : "float", way[i].x, way[i].y, way[i].z, m.Eye ().x, m.Eye ().y, m.Eye ().z, n / 60.0, m.Height ());
		if (n == 900) return i;
	}
	return way.size ();
}
const std::vector<Vec> AFT = {{0, 1.1, 4.0}, {0, 0.5, 3.4}, {0, 0.6, 2.4}, {0, 0.8, 1.6}}, FORE = {{0.36, 1.0, 4.95}, {0.38, 0.5, 5.32}, {0.40, 0.17, 5.5}, {0.40, 0.16, 6.05}, {0.42, 0.16, 6.10}, {0.27, 0.16, 6.22}, {0.02, 0.1, 6.32}, {0, 0, 6.8}, {0, -0.12, 7.2}, {0, -0.25, 7.9}};
std::vector<Vec> Back (std::vector<Vec> w) { std::reverse (w.begin (), w.end ()); return w; }
}

TEST_CASE ("Floating and on foot from the cabin to the living module and into the nose, and back")
{
	Cabin &c = Ship ();
	c.Set ({1, 1, 1, 0, 0}, {}, true);
	for (bool walk : {false, true}) for (int fore : {0, 1}) {
		std::vector<Vec> w = fore ? FORE : AFT;
		if (fore && walk) w.pop_back ();                   // (standing at the lockers)
		INFO ((walk ? "on foot, " : "floating, ") << (fore ? "to the nose" : "to the module"));
		Mover m (c.s);
		m.Put ({0, 1.25, 4.8});
		CHECK (Travel (m, walk, w) == w.size ());
		std::reverse (w.begin (), w.end ());
		CHECK (Travel (m, walk, w) == w.size ());
	}
}

TEST_CASE ("What is shut keeps it in: every hatch, and the hull")
{
	Cabin &c = Ship ();
	const double r = 0.14;                                 // (a little smaller than a head)
	SECTION ("all shut") {
		c.Set ({}, {}, true);
		const Reach q (c.s, AISLE, r);
		CHECK (q.n > 3000);
		CHECK_FALSE (q.To (CHAMBER));
		CHECK_FALSE (q.To (IN_NOSE));
	}
	SECTION ("the inner door only") { c.Set ({1, 0, 0, 0, 0}, {}, true); const Reach q (c.s, AISLE, r); CHECK (q.To (CHAMBER)); CHECK_FALSE (q.To (IN_MODULE)); }
	SECTION ("no module: the bay is not a room") { c.Set ({1, 1, 0, 0, 0}, {}, false); const Reach q (c.s, AISLE, r); CHECK (q.To (CHAMBER)); CHECK (q.min.z > 2.85); }
	SECTION ("the nose, its port shut") { c.Set ({0, 0, 1, 0, 0}, {}, true); const Reach q (c.s, AISLE, r); CHECK (q.To (IN_NOSE)); CHECK (q.max.z < 8.6); }
	SECTION ("all open, by day and by night") for (double night : {0.0, 1.0}) {
		c.Set ({1, 1, 1, 1, 1}, {night, night, night}, true);
		const Reach q (c.s, AISLE, r);
		CHECK (q.To (IN_NOSE));
		CHECK (q.To (IN_MODULE));
		CHECK ((q.min.x > -1.6 && q.max.x < 1.6 && q.min.y > -0.95 && q.max.y < 1.65));
		CHECK ((q.min.z > -0.05 && q.max.z < 8.6 + 1.15));
	}
}
