// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] The balance check of a ship flying on "From the parts" (PartsAero.h): pure, on the
// definition alone (Model.cpp's checks use it).

#include "PartsAero.h"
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

} // namespace partsaero
} // namespace creator
