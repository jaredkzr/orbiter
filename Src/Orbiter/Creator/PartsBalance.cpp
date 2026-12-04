// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] The balance check of a ship flying on "From the parts" (PartsAero.h): pure, on the
// definition alone (Model.cpp's checks use it).

#include "PartsAero.h"
#include "VesselDefExpr.h" // [r19] (accfix C fix 1: the gear set the ship stands on)
#include <algorithm>
#include <cmath>
#include <vector>

namespace creator {
namespace partsaero {

using vdef::VesselDef;
using vdef::Part;
using vdef::Vec3;
using json = vdef::json;

namespace {
	constexpr double PI = 3.14159265358979323846;
	bool Made (const vdef::Airfoil &a) { return a.extra.value ("generated", std::string ()) == "parts"; }
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	double SlopeOf (const vdef::Airfoil &a)
	{
		double s = a.model.value ("liftSlope", 0.0);
		return s > 0 ? s : LiftSlope (a.aspect > 0 ? a.aspect : 2.0);
	}
}

double LiftSlope (double A)
{
	A = std::max (0.1, A);
	return 2 * PI * A / (2 + std::sqrt (A * A + 4));
}

Balance Check (const VesselDef &def0, const vdef::AutoInertia &autoInertia)
{
	Balance b;
	const VesselDef def = vdef::Resolved (def0);
	vdef::MassProps mp = vdef::ComputeMassProps (def, autoInertia);
	b.cg = mp.cg[2];
	double sp = 0, zp = 0, sy = 0, zy = 0, chord = 0, carea = 0;
	for (const vdef::Airfoil &a : def.aero.airfoils) {
		if (!Made (a)) continue;
		double w = SlopeOf (a) * std::max (a.area, 0.0);
		if (a.orientation == "vertical") { sp += w, zp += w * a.ref[2]; if (!a.id.empty () && a.id.find ("_body") == std::string::npos) chord += a.chord * a.area, carea += a.area; }
		else sy += w, zy += w * a.ref[2];
	}
	if (sp <= 0 && sy <= 0) return b;
	b.valid = true;
	// the length shares are of: the wings' mean chord (lifting panels), else the ship's length
	double zlo = 1e30, zhi = -1e30;
	for (const Part &p : def.parts) {
		const Part &d = vdef::DataOf (def, p);
		vdef::Placement pl = vdef::PlacementOf (def, p);
		for (const auto &h : d.hulls) for (const Vec3 &q : h) { double z = pl.Apply (q)[2]; zlo = std::min (zlo, z), zhi = std::max (zhi, z); }
	}
	double ref = carea > 0 ? chord / carea : (zhi > zlo ? zhi - zlo : 1.0);
	auto axis = [&](double s, double z, Axis &ax) {
		if (s <= 0) return;
		ax.valid = true, ax.np = z / s, ax.margin = b.cg - ax.np, ax.ref = ref, ax.share = ax.margin / ref;
	};
	axis (sp, zp, b.pitch);
	axis (sy, zy, b.yaw);
	const Axis *w = !b.yaw.valid || (b.pitch.valid && b.pitch.share <= b.yaw.share) ? &b.pitch : &b.yaw;
	b.worst = w == &b.pitch ? "pitch" : "yaw";
	b.share = w->share;
	b.state = w->share >= BALANCED ? "balanced" : w->share >= 0 ? "marginal" : "unstable";
	char buf[320];
	const char *motion = w == &b.pitch ? "pitch" : "yaw";
	if (b.state == "unstable")
		snprintf (buf, sizeof (buf), "The lift is %.2f m ahead of the centre of gravity (%.0f %% of %s) in %s: it will %s round and tumble.",
			-w->margin, -100 * w->share, carea > 0 ? "the mean chord" : "its length", motion, w == &b.pitch ? "pitch" : "swing");
	else if (b.state == "marginal")
		snprintf (buf, sizeof (buf), "Marginal in %s: the lift is only %.2f m (%.1f %%) behind the centre of gravity; 5 %% is wanted.", motion, w->margin, 100 * w->share);
	else
		snprintf (buf, sizeof (buf), "Balanced: the lift is %.2f m (%.0f %%) behind the centre of gravity in pitch%s.", b.pitch.valid ? b.pitch.margin : 0.0,
			b.pitch.valid ? 100 * b.pitch.share : 0.0, b.yaw.valid ? (std::string (", ") + std::to_string ((int)std::lround (100 * b.yaw.share)) + " % in yaw").c_str () : "");
	b.text = buf;
	return b;
}

// [r19] (task 8.2) the speed read-outs
namespace {
	// a lifting airfoil's curve, read from its model once (fix 1: not per angle): the flat plate as the runtime's
	// FlatPlateModel::Eval (the attached-flow slope blended into a plate's normal force past the stall), a table linearly
	// between its knots (its first Mach row; a "pchip" table is read linearly too). none: a model it does not know (cl 0)
	struct Curve {
		enum { NONE, PLATE, TABLE } type = NONE;
		double area = 0;
		double slope = 0, aoa0 = 0, k = 0, s = 0, cd90 = 0; // (the plate)
		std::vector<double> deg, cl;                         // (the table)
		double Cl (double aoa) const
		{
			if (type == PLATE) {
				double x = aoa - aoa0;
				if (x > PI) x -= 2 * PI; else if (x < -PI) x += 2 * PI;
				auto logistic = [](double z) { return z >= 0 ? 1.0 / (1.0 + std::exp (-z)) : std::exp (z) / (1.0 + std::exp (z)); };
				double w = logistic (k * (s - x)) * logistic (k * (s + x));
				double CN = cd90 * std::sin (aoa);
				return w * slope * x + (1.0 - w) * CN * std::cos (aoa);
			}
			if (type == TABLE) {
				double d = aoa * 180.0 / PI;
				if (d <= deg[0]) return cl[0];
				for (size_t i = 1; i < deg.size (); i++)
					if (d <= deg[i]) return cl[i - 1] + (cl[i] - cl[i - 1]) * (d - deg[i - 1]) / (deg[i] - deg[i - 1]);
				return cl.back ();
			}
			return 0;
		}
	};
	Curve CurveOf (const vdef::Airfoil &a)
	{
		Curve c;
		c.area = a.area;
		const json &m = a.model;
		std::string type = m.value ("type", std::string ());
		if (type == "flatplate") {
			const double D = PI / 180.0;
			double A = m.value ("aspect", 0.0) > 0 ? m.value ("aspect", 0.0) : a.aspect;
			c.slope = m.value ("liftSlope", 0.0);
			if (c.slope <= 0) c.slope = A > 0 ? 2 * PI * A / (2 + std::sqrt (A * A + 4)) : 2 * PI;
			double stall = m.value ("stallDeg", 15.0) * D, width = m.value ("stallWidthDeg", 4.0) * D;
			c.aoa0 = m.value ("aoa0Deg", 0.0) * D, c.cd90 = m.value ("cd90", 1.2);
			c.k = 4.0 / width, c.s = stall + 0.5 * width;
			c.type = Curve::PLATE;
		} else if (type == "table") {
			auto di = m.find ("aoaDeg"), ci = m.find ("cl");
			if (di == m.end () || ci == m.end () || !di->is_array () || !ci->is_array () || di->size () < 2 || ci->empty ()) return c;
			const json &cl = (*ci)[0].is_array () ? (*ci)[0] : *ci;
			if (cl.size () != di->size ()) return c;
			for (size_t i = 0; i < di->size (); i++) {
				if (!(*di)[i].is_number () || !cl[i].is_number ()) return c;
				c.deg.push_back ((*di)[i].get<double> ()), c.cl.push_back (cl[i].get<double> ());
			}
			c.type = Curve::TABLE;
		}
		return c;
	}
	std::vector<Curve> Lifting (const VesselDef &def)
	{
		std::vector<Curve> out;
		for (const auto &a : def.aero.airfoils)
			if (a.orientation == "vertical" && a.area > 0) out.push_back (CurveOf (a));
		return out;
	}
	double Sum (const std::vector<Curve> &cs, double aoaDeg)
	{
		double sum = 0, a = aoaDeg * PI / 180.0;
		for (const Curve &c : cs) sum += c.area * c.Cl (a);
		return sum;
	}
}

double LiftArea (const VesselDef &def, double aoaDeg)
{
	return Sum (Lifting (def), aoaDeg);
}

Speeds AirSpeeds (const VesselDef &def, double takeoffMass, double landingMass)
{
	Speeds s;
	const double G0 = 9.80665;
	const std::vector<Curve> cs = Lifting (def);
	if (cs.empty ()) return s;
	s.liftArea = Sum (cs, SPEED_AOA_DEG);
	// the peak over 0 .. 90 deg: by 0.5 deg, then by 0.05 deg within 0.5 deg of the best (fix 1: 199 sums, not 1 801)
	auto look = [&](double d) { double la = Sum (cs, d); if (la > s.liftAreaMax) s.liftAreaMax = la, s.aoaMax = d; };
	for (int i = 0; i <= 180; i++) look (0.5 * i);
	const double c = s.aoaMax;
	for (int i = -10; i <= 10; i++) if (i != 0) { double d = c + 0.05 * i; if (d >= 0 && d <= 90) look (d); }
	if (!(s.liftArea > 0) || !(s.liftAreaMax > 0) || !(takeoffMass > 0) || !(landingMass > 0)) return s;
	auto speed = [&](double m, double la) { return std::sqrt (2 * m * G0 / (SEA_LEVEL_DENSITY * la)); };
	s.valid = true;
	s.landing = speed (landingMass, s.liftArea);
	s.takeoff = speed (takeoffMass, s.liftArea);
	s.stall = speed (takeoffMass, s.liftAreaMax);
	return s;
}

double RotateSpeed (const VesselDef &def, double mass, const Vec3 &cg)
{
	const double G0 = 9.80665;
	if (def.gear.sets.empty () || !(mass > 0)) return 0;
	// the set it stands on, as the runtime picks it (GenericBehaviour::SelectTouchdownSet): the first whose `when` holds -
	// here the ship as it starts, its animations at their start states (the gear down on the runway), landed - else the
	// fallback set (no `when`, or "default"), else the first
	const vdef::TouchdownSet *set = nullptr, *fallback = nullptr;
	for (const auto &gs : def.gear.sets) {
		if (gs.when.empty () || gs.when == "default") { if (!fallback) fallback = &gs; continue; }
		vdef::Expr e;
		std::string err;
		if (!e.Parse (gs.when, err)) continue;
		auto value = [&](int i) {
			const std::string &ch = e.Channels ()[(size_t)i];
			if (ch.rfind ("anim:", 0) == 0)
				for (const auto &a : def.animations) if ("anim:" + a.id == ch) return a.start.value_or (a.initial);
			return ch == "landed" || ch == "contact" ? 1.0 : 0.0;
		};
		if (e.True (value)) { set = &gs; break; }
	}
	if (!set) set = fallback ? fallback : &def.gear.sets[0];
	if (set->points.size () < 2) return 0;
	// what it stands on, seen from the side: the lower hull of the touchdown points (z, y); the edge under the centre of
	// gravity holds it - its forward end the nose wheel, its aft end the main wheels (other points of the set, a wing
	// tip's or the tail's, stand clear of the ground). (A taildragger: its main wheels are that edge's forward end and the
	// tail wheel its aft end, so this is the speed at which the elevator lifts the main wheels about the tail wheel - the
	// three-point lift-off, not a rotation; the read-out keeps the name VR)
	std::vector<std::pair<double, double>> zy;
	for (const auto &p : set->points) zy.push_back ({ p.pos[2], p.pos[1] });
	std::sort (zy.begin (), zy.end ());
	std::vector<std::pair<double, double>> lo;   // (the lower hull, by z: Andrew's monotone chain)
	for (const auto &q : zy) {
		while (lo.size () >= 2) {
			const auto &a = lo[lo.size () - 2], &b = lo.back ();
			if ((b.first - a.first) * (q.second - a.second) - (b.second - a.second) * (q.first - a.first) <= 0) lo.pop_back ();
			else break;
		}
		lo.push_back (q);
	}
	double zn = 0, yn = 0, zm = 0, ym = 0;
	bool held = false;
	for (size_t i = 1; i < lo.size () && !held; i++)
		if (lo[i - 1].first <= cg[2] && cg[2] <= lo[i].first && lo[i].first > lo[i - 1].first + 0.1)
			zm = lo[i - 1].first, ym = lo[i - 1].second, zn = lo[i].first, yn = lo[i].second, held = true;
	if (!held) return 0;   // (nothing ahead of and behind the centre of gravity to stand on: no nose wheel to raise)
	double mu = 0, k = 0, nm = 0;   // the main wheels' rolling friction (TOUCHDOWNVTX::mu_lng) and their struts' stiffness
	for (const auto &p : set->points)
		if (std::fabs (p.pos[2] - zm) < 1e-6 && std::fabs (p.pos[1] - ym) < 1e-6) mu += p.muLng, k += p.stiffness, nm++;
	if (nm > 0) mu /= nm;
	const double W = mass * G0;
	auto dot = [](const Vec3 &a, const Vec3 &b) { return a[1] * b[1] + a[2] * b[2]; };
	// the nose-up moment at the stand's pitch th (the air along the runway: the angle of attack th), as perQ q + still
	// [m^3, N m], and the air's upward force per dynamic pressure liftQ [m^2]
	auto moments = [&](double th, double ymain, double &perQ, double &still, double &liftQ) {
		const double ca = std::cos (th), sa = std::sin (th);
		const Vec3 ldir{ 0, ca, sa }, ddir{ 0, sa, -ca };   // (the runtime's lift and drag directions)
		const Vec3 up{ 0, ca, sa }, fwd{ 0, -sa, ca };      // (the world's up and the runway's forward, in the ship's frame)
		const Vec3 P{ 0, ymain, zm };
		// a force f at r: its upward part about the main wheels' contact (the ground holds them down), its part along
		// the runway about the centre of gravity's height (the wheels roll: nothing on the ground holds the ship back,
		// the whole ship speeds up or slows down - the engines' thrust through the centre of gravity raises no nose)
		auto nose = [&](const Vec3 &r, const Vec3 &f) {
			return dot (Sub (r, P), fwd) * dot (f, up) - (dot (Sub (r, P), up) - dot (Sub (cg, P), up)) * dot (f, fwd);
		};
		perQ = still = liftQ = 0;
		auto add = [&](const Vec3 &r, const Vec3 &f) { perQ += nose (r, f), liftQ += dot (f, up); };
		for (const auto &a : def.aero.airfoils) {
			if (a.orientation != "vertical" || !(a.area > 0)) continue;
			const double cl = CurveOf (a).Cl (th);
			add (a.ref, Vec3{ 0, ldir[1] * cl * a.area, ldir[2] * cl * a.area });
		}
		for (const auto &s : def.aero.surfaces) {
			if (s.type != "elevator" || !(s.area > 0)) continue;
			const double sense = s.axis == "-x" ? -1.0 : 1.0;   // (+x and auto: the runtime's AIRCTRL_AXIS_XPOS)
			const double lift = -sense * s.dcl * s.area;        // (the stick fully back: level +1)
			add (s.ref, Vec3{ 0, ldir[1] * lift + ddir[1] * s.area, ldir[2] * lift + ddir[2] * s.area });
		}
		still += nose (cg, Vec3{ 0, -up[1] * W, -up[2] * W });
		// the main wheels' rolling friction, on the ground behind them (their load the weight less the air's lift; the
		// nose wheel's none as it rises): nose down about the centre of gravity's height
		const double h = dot (Sub (cg, P), up);
		still -= mu * h * W, perQ += mu * h * liftQ;
		for (const std::string &id : def.groups.main) {
			const vdef::Thruster *t = def.FindThruster (id);
			if (!t || !(t->thrust > 0)) continue;
			const double f = t->thrust * (t->ispRef && t->isp > 0 ? *t->ispRef / t->isp : 1.0);   // (at sea level)
			const double l = std::sqrt (t->dir[0] * t->dir[0] + t->dir[1] * t->dir[1] + t->dir[2] * t->dir[2]);
			if (l > 0) still += nose (t->pos, Vec3{ 0, f * t->dir[1] / l, f * t->dir[2] / l });
		}
	};
	// the stand as the nose wheel lifts: its strut unloaded (at its length), the main wheels' struts pressed by the
	// weight the air does not hold (so the nose sits higher than standing still: a few tenths of a degree up to two)
	// (a fixed point: the speed sets the struts' load, the load the stand; it settles in two or three rounds - stops when
	// the speed moves less than 0.01 m/s, at most 20 rounds)
	double v = 0, ymain = ym;
	for (int it = 0; it < 20; it++) {
		const double th = std::atan2 (ymain - yn, zn - zm);
		double perQ, still, liftQ;
		moments (th, ymain, perQ, still, liftQ);
		if (still >= 0) return 0;              // (the nose rises standing still)
		if (!(perQ > 0)) return ROTATE_NEVER;  // (the elevators cannot raise it)
		const double vn = std::sqrt (2 * -still / (SEA_LEVEL_DENSITY * perQ));
		const bool settled = std::fabs (vn - v) < 0.01;
		v = vn;
		if (settled) break;
		const double load = std::max (0.0, W - 0.5 * SEA_LEVEL_DENSITY * v * v * liftQ);
		ymain = ym + (k > 0 ? load / k : 0.0);
	}
	return v;
}

} // namespace partsaero
} // namespace creator
