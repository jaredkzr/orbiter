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

} // namespace partsaero
} // namespace creator
