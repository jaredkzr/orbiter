// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] The balance check of a ship flying on "From the parts" (PartsAero.h): pure, on the
// definition alone (Model.cpp's checks use it).

#include "PartsAero.h"
#include <algorithm>
#include <cmath>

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
	// a lifting airfoil's cl at aoa [rad] (0 with no model it knows): the flat plate as the runtime's
	// FlatPlateModel::Eval (the attached-flow slope blended into a plate's normal force past the stall), a table
	// linearly between its knots (its first Mach row)
	double ClOf (const vdef::Airfoil &a, double aoa)
	{
		const json &m = a.model;
		std::string type = m.value ("type", std::string ());
		if (type == "flatplate") {
			const double D = PI / 180.0;
			double A = m.value ("aspect", 0.0) > 0 ? m.value ("aspect", 0.0) : a.aspect;
			double slope = m.value ("liftSlope", 0.0);
			if (slope <= 0) slope = A > 0 ? 2 * PI * A / (2 + std::sqrt (A * A + 4)) : 2 * PI;
			double aoa0 = m.value ("aoa0Deg", 0.0) * D, stall = m.value ("stallDeg", 15.0) * D, width = m.value ("stallWidthDeg", 4.0) * D;
			double cd90 = m.value ("cd90", 1.2);
			double x = aoa - aoa0;
			if (x > PI) x -= 2 * PI; else if (x < -PI) x += 2 * PI;
			double k = 4.0 / width, s = stall + 0.5 * width;
			auto logistic = [](double z) { return z >= 0 ? 1.0 / (1.0 + std::exp (-z)) : std::exp (z) / (1.0 + std::exp (z)); };
			double w = logistic (k * (s - x)) * logistic (k * (s + x));
			double CN = cd90 * std::sin (aoa);
			return w * slope * x + (1.0 - w) * CN * std::cos (aoa);
		}
		if (type == "table") {
			auto di = m.find ("aoaDeg"), ci = m.find ("cl");
			if (di == m.end () || ci == m.end () || !di->is_array () || !ci->is_array () || di->size () < 2 || ci->empty ()) return 0;
			const json &deg = *di, &cl = (*ci)[0].is_array () ? (*ci)[0] : *ci;
			if (cl.size () != deg.size ()) return 0;
			double d = aoa * 180.0 / PI;
			if (d <= deg[0].get<double> ()) return cl[0].get<double> ();
			for (size_t i = 1; i < deg.size (); i++) {
				double d0 = deg[i - 1].get<double> (), d1 = deg[i].get<double> ();
				if (d <= d1) return cl[i - 1].get<double> () + (cl[i].get<double> () - cl[i - 1].get<double> ()) * (d - d0) / (d1 - d0);
			}
			return cl.back ().get<double> ();
		}
		return 0;
	}
}

double LiftArea (const VesselDef &def, double aoaDeg)
{
	double sum = 0;
	for (const auto &a : def.aero.airfoils)
		if (a.orientation == "vertical" && a.area > 0) sum += a.area * ClOf (a, aoaDeg * PI / 180.0);
	return sum;
}

Speeds AirSpeeds (const VesselDef &def, double takeoffMass, double landingMass)
{
	Speeds s;
	const double G0 = 9.80665;
	s.liftArea = LiftArea (def, SPEED_AOA_DEG);
	for (int i = 0; i <= 1800; i++) { // (0 .. 90 deg by 0.05 deg)
		double d = 0.05 * i, la = LiftArea (def, d);
		if (la > s.liftAreaMax) s.liftAreaMax = la, s.aoaMax = d;
	}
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
