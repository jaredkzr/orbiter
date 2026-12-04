// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [shape-edit] "From the parts" aerodynamics, the balance check and Balance it for me (PartsAero.h).

#include "PartsAero.h"
#include "ShapeGen.h"
#include "Tech.h" // [r19]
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

	// [r19] A lifting body's airfoil (design 19, 11: a loft flagged "liftingBody" on a Real or Future ship),
	// from its top-view planform (shapegen::Result::body). Its numbers in one place: Task 5.3 tunes them
	// against the stock DG and Atlantis.
	namespace bodylift {
		constexpr double SLOPE_SCALE = BODY_LIFT_SLOPE_SCALE; // (PartsAero.h)
		constexpr double STALL_MIN = 14.0, STALL_MAX = 32.0; // [deg] its stall (12 + 24 / aspect, as a wing's, within these)
		// (its drag at low angles is the body's: the ship's cross sections. Past its stall the flat plate's normal force: a
		// body at a high angle of attack pushes a large normal force as a wing does - CD90 0 dropped all of it past the
		// stall, so between the panels' stall and the body's the pitching moment turned unstable and CalibDG fell through
		// its 35 deg trim [r19] accfix C; the panels' 1.2. Below the stall it is the attached-flow slope alone)
		constexpr double CD0 = 0.0, CD90 = 1.2;
	}
	bool LiftingBody (const VesselDef &def, const Part &p);

	// [r19] (task 5.3) Where a panel's lift acts on a Real or Future ship (CpShare): a share of its mean chord aft of the
	// leading edge, a quarter for an ordinary wing, half for a slender one, a smooth (smoothstep) blend in the pair's
	// aspect ratio between. The trend: slender-wing theory (R. T. Jones, "Properties of low-aspect-ratio pointed wings at
	// speeds below and above the speed of sound", NACA Report 835, 1946: a slender pointed delta's lift acts at 2/3 of its
	// root chord from the apex, which is half its mean chord) and the USAF Stability and Control DATCOM (section 4.1.4.2,
	// the wing's subsonic aerodynamic centre: x_ac / c_MAC rises from about 0.25 toward 0.5 as a swept or delta
	// planform's aspect ratio falls below about 3). Legacy ships keep the quarter chord.
	namespace lowaspect {
		constexpr double A_SLENDER = 1.0, A_PLAIN = 3.0;       // the pair's aspect ratio at the blend's ends
		constexpr double SHARE_SLENDER = 0.5, SHARE_PLAIN = 0.25;
	}

	json KitOf (const Part &p) { return p.extra.contains ("kit") && p.extra["kit"].is_object () ? p.extra["kit"] : json::object (); } // [flights] (an object: a part with no kit key reads as one with nothing in it)
	std::string ShapeOf (const VesselDef &def, const Part &p) { return KitOf (vdef::DataOf (def, p)).value ("shape", std::string ()); }
	bool Made (const vdef::Airfoil &a) { return a.extra.value ("generated", std::string ()) == "parts"; }
	bool MadeS (const vdef::Surface &s) { return s.extra.value ("generated", std::string ()) == "parts"; }
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return Vec3{ a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	double R4 (double x) { double r = std::round (x * 1e4) / 1e4; return r == 0 ? 0.0 : r; }
	Vec3 R4 (const Vec3 &v) { return Vec3{ R4 (v[0]), R4 (v[1]), R4 (v[2]) }; }

	struct Panel {
		const Part *p;
		shapegen::Result r;
		Vec3 n;            // the lift normal (design frame)
		bool lifting;      // vertical (lift in y-z) or side force
		double zcp;        // the centre of pressure's z (design frame)
	};
	std::vector<Panel> Panels (const VesselDef &def)
	{
		std::vector<Panel> out;
		for (const Part &p : def.parts) {
			if (ShapeOf (def, p) != "panel") continue;
			Panel pn{ &p, {}, {}, true, 0 };
			json k = KitOf (vdef::DataOf (def, p));
			if (!shapegen::Generate ("panel", k.value ("params", json::object ()), pn.r) || !pn.r.planform) continue;
			vdef::Placement pl = vdef::PlacementOf (def, p);
			pn.n = pl.ApplyDir (pn.r.planform->normal);
			pn.lifting = std::fabs (pn.n[1]) >= std::fabs (pn.n[0]);
			pn.zcp = pl.Apply (pn.r.planform->cp)[2];
			out.push_back (pn);
		}
		return out;
	}
	json Plate (double slope, double aspect, double stallDeg, double cd0, double cd90, double cpAft = 0)
	{
		return json{ { "type", "flatplate" }, { "liftSlope", R4 (slope) }, { "aspect", R4 (aspect) }, { "aoa0Deg", 0 }, { "stallDeg", R4 (stallDeg) },
			{ "stallWidthDeg", 6 }, { "cd0", cd0 }, { "cd90", R4 (cd90) }, { "oswald", 0.8 }, { "cm0", 0 }, { "cmSlope", 0 }, { "cpAft", cpAft > 0 ? json (R4 (cpAft)) : json (0) }, { "wave", false } };
	}
}

namespace {
	// [flights] a kit part's type and entry (null: not a kit part, or not installed)
	const kit::Type *KitEntry (const VesselDef &def, const Part &p, const kit::Catalogue *cat, json &e)
	{
		if (!cat) return nullptr;
		json k = KitOf (vdef::DataOf (def, p));
		if (!k.contains ("type")) return nullptr;
		const kit::Type *t = cat->Find (k.value ("type", std::string ()));
		if (t) e = cat->Entry (*t, k.value ("size", std::string ()), k.value ("look", std::string ()));
		return t;
	}
	bool KitFin (const VesselDef &def, const Part &p, const kit::Catalogue *cat, json &e, json &mk)
	{
		const kit::Type *t = KitEntry (def, p, cat, e);
		if (!t || !e.contains ("airfoil")) return false;
		mk = t->data.value ("makes", json::object ());
		return mk.contains ("airfoil");
	}
	std::string AnimOf (const VesselDef &def, const std::string &part, const std::string &aid)
	{
		for (const auto &a : def.animations) {
			json f = a.extra.value ("from", json ());
			bool has = (f.is_string () && f.get<std::string> () == part) || (f.is_array () && std::find (f.begin (), f.end (), json (part)) != f.end ());
			if (has && (a.id == aid || (a.id.size () > aid.size () && a.id.compare (a.id.size () - aid.size () - 1, std::string::npos, "_" + aid) == 0))) return a.id;
		}
		return std::string ();
	}
}

namespace {
	// [r19] a loft flagged a lifting body on a Real or Future ship (Legacy: today's rules, no such lift)
	bool LiftingBody (const VesselDef &def, const Part &p)
	{
		if (ShapeOf (def, p) != "loft" || tech::Of (def) == tech::LEGACY) return false;
		json k = KitOf (vdef::DataOf (def, p));
		return k.value ("params", json::object ()).value ("liftingBody", false);
	}
}

bool Uses (const VesselDef &def, const kit::Catalogue *cat)
{
	bool any = false;
	for (const Part &p : def.parts) if (ShapeOf (def, p) == "panel" || LiftingBody (def, p)) { any = true; break; } // [r19] (a lifting body)
	for (const Part &p : def.parts) { json e, mk; if (!any && KitFin (def, p, cat, e, mk)) any = true; } // [flights]
	if (!any) return false;
	for (const vdef::Airfoil &a : def.aero.airfoils) if (!Made (a)) return false;
	return true;
}

bool Make (VesselDef &def, const kit::Catalogue *cat)
{
	vdef::Aero &ae = def.aero;
	ae.airfoils.erase (std::remove_if (ae.airfoils.begin (), ae.airfoils.end (), Made), ae.airfoils.end ());
	ae.surfaces.erase (std::remove_if (ae.surfaces.begin (), ae.surfaces.end (), MadeS), ae.surfaces.end ());
	bool any = false;
	// the wings and fins
	for (const Panel &pn : Panels (def)) {
		const shapegen::Planform &pf = *pn.r.planform;
		double A = 2 * pf.aspect;   // (as a pair: the hull is a mirror plane)
		double slope = LiftSlope (A);
		vdef::Airfoil a;
		a.id = pn.p->id;
		a.part = pn.p->id;
		a.orientation = pn.lifting ? "vertical" : "horizontal";
		Vec3 cp = pf.cp;
		if (tech::Of (def) != tech::LEGACY) cp[2] -= (CpShare (A) - 0.25) * pf.mac; // [r19] (task 5.3: a low-aspect panel's lift further aft; +z its leading edge)
		a.ref = R4 (cp);
		a.chord = R4 (pf.mac), a.area = R4 (pf.area), a.aspect = R4 (A);
		a.model = Plate (slope, A, std::clamp (12.0 + 24.0 / std::max (A, 1.0), 14.0, 32.0), 0.012, 1.2);
		a.extra["generated"] = "parts";
		ae.airfoils.push_back (a);
		any = true;
		// its control surfaces
		vdef::Placement pl = vdef::PlacementOf (def, *pn.p);
		for (const shapegen::Control &c : pn.r.controls) {
			Vec3 mid{ (c.hinge0[0] + c.hinge1[0]) / 2, (c.hinge0[1] + c.hinge1[1]) / 2, (c.hinge0[2] + c.hinge1[2]) / 2 };
			auto add = [&](const char *type, const std::string &axis, double share) {
				vdef::Surface s;
				s.id = pn.p->id + "_" + c.id + (std::string (type) == "aileron" ? "_ail" : std::string (type) == "elevatortrim" ? "_trim" : "");
				s.part = pn.p->id;
				s.type = type;
				s.area = R4 (c.area * share), s.dcl = 1.4, s.ref = R4 (mid), s.axis = axis, s.delay = 1.0;
				s.extra["generated"] = "parts";
				ae.surfaces.push_back (s);
			};
			if (!pn.lifting) { add ("rudder", "auto", 1.0); continue; }
			// a lifting panel's cut: half elevator, half aileron (elevons), the aileron's sense by its side
			double x = pl.Apply (mid)[0];
			add ("elevator", "auto", 0.5);
			add ("aileron", x >= 0 ? "+x" : "-x", 0.5);
			add ("elevatortrim", "auto", TrimShare (tech::Of (def)));   // (the pilot's trim: a ship balanced by its lift alone trims only at no lift)
		}
	}
	// [flights] the kit's fins: an airfoil each where its part file says, at its own place; a steerable
	// fin's control surface driven by its steer animation (neutral at 0.5)
	for (const Part &p : def.parts) {
		json e, mk;
		if (!KitFin (def, p, cat, e, mk)) continue;
		const json &af = e["airfoil"];
		vdef::Placement pl = vdef::PlacementOf (def, p);
		Vec3 n = pl.ApplyDir (Vec3{ 1, 0, 0 });   // (the fin's plane: span +y, chord +z; its lift along x)
		bool lifting = std::fabs (n[1]) >= std::fabs (n[0]);
		double A = 2 * af.value ("aspect", 1.0);   // (as a pair: the hull is a mirror plane)
		vdef::Airfoil a;
		a.id = p.id, a.part = p.id;
		a.orientation = lifting ? "vertical" : "horizontal";
		json cp = af.value ("cp", json::array ({ 0, 0, 0 }));
		a.ref = R4 (Vec3{ cp[0].get<double> (), cp[1].get<double> (), cp[2].get<double> () });
		a.chord = R4 (af.value ("chord", 1.0)), a.area = R4 (af.value ("area", 0.0)), a.aspect = R4 (A);
		a.model = Plate (LiftSlope (A), A, std::clamp (12.0 + 24.0 / std::max (A, 1.0), 14.0, 32.0), 0.012, 1.2);
		a.extra["generated"] = "parts";
		ae.airfoils.push_back (a);
		any = true;
		if (mk.contains ("surface") && e.contains ("control")) {
			const json &c = e["control"], &ms = mk["surface"];
			vdef::Surface sf;
			sf.id = p.id + "_steer", sf.part = p.id;
			std::string type = ms.value ("type", std::string ("auto"));
			sf.type = type == "auto" ? (lifting ? "elevator" : "rudder") : type;
			sf.area = R4 (c.value ("area", 0.0)), sf.dcl = R4 (c.value ("dcl", 0.0));
			json r = c.value ("ref", cp);
			sf.ref = R4 (Vec3{ r[0].get<double> (), r[1].get<double> (), r[2].get<double> () });
			sf.axis = "auto";
			sf.delay = ms.value ("delay", 1.0);
			sf.anim = AnimOf (def, vdef::DataOf (def, p).id, ms.value ("anim", std::string ("steer")));
			sf.extra["generated"] = "parts";
			ae.surfaces.push_back (sf);
		}
	}
	// the bodies: slender-body lift where the cross-section grows from the nose, in pitch and yaw
	double frontal = 0, side = 0, top = 0;
	for (const Part &p : def.parts) {
		std::string kind = ShapeOf (def, p);
		if (kind != "loft" && kind != "revolution" && kind != "fairing") continue;
		json k = KitOf (vdef::DataOf (def, p));
		shapegen::Result r;
		if (!shapegen::Generate (kind, k.value ("params", json::object ()), r)) continue;
		vdef::Placement pl = vdef::PlacementOf (def, p);
		// (along the body's own axis, from its forward end aft)
		const auto &A = r.areaAlong;
		double amax = 0, lift = 0, zl = 0, zlo = 1e30, zhi = -1e30;
		for (const auto &x : A) amax = std::max (amax, x[1]), zlo = std::min (zlo, x[0]), zhi = std::max (zhi, x[0]);
		for (size_t i = A.size (); i-- > 1; ) {
			double dA = A[i][1] - A[i - 1][1];   // (going aft the area grows: dA < 0 here means it grows aft)
			if (dA >= 0) continue;
			double w = -dA;
			lift += w, zl += w * 0.5 * (A[i][0] + A[i - 1][0]);
		}
		// [r19] a lifting body: its planform's lift, lifting along its placed normal (as a wing's); it takes the
		// place of the slender body's airfoil on that axis (the pitch one, "_body", for a loft set level)
		std::string bodyAxis;
		if (r.body && LiftingBody (def, p)) {
			const shapegen::Planform &b = *r.body;
			Vec3 n = pl.ApplyDir (b.normal);
			bodyAxis = std::fabs (n[1]) >= std::fabs (n[0]) ? "vertical" : "horizontal";
			vdef::Airfoil a;
			a.id = p.id + "_lift", a.part = p.id;
			a.orientation = bodyAxis;
			a.ref = R4 (b.cp);
			a.chord = R4 (b.mac), a.area = R4 (b.area), a.aspect = R4 (b.aspect);
			// (past the stall its normal force acts at the planform's area centroid, not the attached flow's quarter chord: the
			// flat plate's cpAft, in mean chords - [r19] accfix C; at the quarter chord, ahead of the centre of gravity, the
			// stalled body's force pitched CalibDG up past 35 deg)
			const double cpAft = b.mac > 0 ? std::max (0.0, (b.cp[2] - b.centroid[2]) / b.mac) : 0.0;
			a.model = Plate (bodylift::SLOPE_SCALE * LiftSlope (b.aspect), b.aspect,
				std::clamp (12.0 + 24.0 / std::max (b.aspect, 1e-3), bodylift::STALL_MIN, bodylift::STALL_MAX), bodylift::CD0, bodylift::CD90, cpAft);
			a.extra["generated"] = "parts";
			ae.airfoils.push_back (a);
			any = true;
		}
		if (kind == "fairing") amax *= r.copies, lift *= r.copies;
		frontal += amax;
		double len = zhi > zlo ? zhi - zlo : 0;
		side += 0.8 * len * std::sqrt (amax * 4 / PI), top += 0.8 * len * std::sqrt (amax * 4 / PI);
		if (lift <= 1e-6 || ShapeOf (def, p) == "fairing") {
			if (kind != "fairing" || lift <= 1e-6) continue;
		}
		Vec3 cp{ 0, 0, zl / lift };
		for (const char *o : { "vertical", "horizontal" }) {
			if (bodyAxis == o) continue; // [r19] (the lifting body's own airfoil lifts on this axis)
			vdef::Airfoil a;
			a.id = p.id + (std::string (o) == "vertical" ? "_body" : "_bodyy");
			a.part = p.id;
			a.orientation = o;
			a.ref = R4 (cp);
			a.chord = R4 (std::max (len, 0.1)), a.area = R4 (lift), a.aspect = 1.0;
			a.model = Plate (2.0, 1.0, 40.0, 0.15, std::min (20.0, 1.2 * len * std::sqrt (amax * 4 / PI) / std::max (lift, 1e-6)));
			a.extra["generated"] = "parts";
			ae.airfoils.push_back (a);
			any = true;
		}
	}
	if (frontal > 0) ae.body.crossSections = Vec3{ R4 (side), R4 (top), R4 (frontal) };
	return any;
}

namespace {
	// a shape panel's spans and chords scaled
	json Scaled (const json &params, double s)
	{
		json p = params;
		p["rootChord"] = R4 (p["rootChord"].get<double> () * s);
		for (json &q : p["panels"]) { q["span"] = R4 (q["span"].get<double> () * s); q["tipChord"] = R4 (q["tipChord"].get<double> () * s); }
		return p;
	}
	std::vector<std::string> Primaries (const VesselDef &def, const std::vector<Panel> &pans, bool lifting)
	{
		std::vector<std::string> ids;
		for (const Panel &pn : pans) if (pn.lifting == lifting && pn.p->mirrorOf.empty ()) ids.push_back (pn.p->id);
		return ids;
	}
	double Area (const std::vector<Panel> &pans, const std::string &id)
	{
		for (const Panel &pn : pans) if (pn.p->id == id) return pn.r.planform->area;
		return 0;
	}
}

bool BalanceForMe (VesselDef &def, const kit::Catalogue &cat, std::string &said, const vdef::AutoInertia &autoInertia)
{
	Balance b0 = Check (def, autoInertia);
	if (!b0.valid) { said = "Nothing to balance: the ship has no wings or fins made from shapes."; return false; }
	if (b0.share >= BALANCED + 1e-4 && (!b0.yaw.valid || b0.yaw.share >= BALANCED)) { said = "Already balanced: " + b0.text; return true; }
	VesselDef start = def;
	std::vector<Panel> pans = Panels (def);
	std::vector<std::string> wings = Primaries (def, pans, true), fins = Primaries (def, pans, false);
	std::string did;
	auto ok = [&](const VesselDef &d) { Balance b = Check (d, autoInertia); return b.valid && b.pitch.share >= BALANCED && (!b.yaw.valid || b.yaw.share >= BALANCED); };
	auto pitchOk = [&](const VesselDef &d) { Balance b = Check (d, autoInertia); return !b.pitch.valid || b.pitch.share >= BALANCED; };
	// the main wing: the largest lifting panel on a surface (its symmetry with it)
	std::string wing;
	for (const std::string &id : wings) {
		const Part *p = def.FindPart (id);
		if (!p || !p->attachExtra.contains ("surface")) continue;
		if (wing.empty () || Area (pans, id) > Area (pans, wing)) wing = id;
	}
	bool rocket = wing.empty ();
	// the parts of a symmetry group move together
	auto group = [&](const VesselDef &d, const std::string &id) { std::vector<std::string> g = kit::SymGroup (d, id); return g; };
	auto moveTo = [&](VesselDef &d, const std::string &id, double z) {
		for (const std::string &m : group (d, id)) {
			const Part *p = d.FindPart (m);
			if (!p || !p->mirrorOf.empty () || !p->attachExtra.contains ("surface")) continue;
			const json &sp = p->attachExtra["surface"]["pos"];
			Vec3 pos{ sp[0].get<double> (), sp[1].get<double> (), z };
			if (!kit::MoveOnSurface (d, cat, m, pos)) return false;
		}
		return true;
	};
	// a host's z range in its own frame (the hull points), less a margin
	auto range = [&](const VesselDef &d, const std::string &id, double half, double &lo, double &hi) {
		const Part *p = d.FindPart (id);
		const Part *h = p ? d.FindPart (p->parent) : nullptr;
		if (!h) return false;
		const Part &hd = vdef::DataOf (d, *h);
		lo = 1e30, hi = -1e30;
		for (const auto &hh : hd.hulls) for (const Vec3 &q : hh) lo = std::min (lo, q[2]), hi = std::max (hi, q[2]);
		lo += half, hi -= half;
		return hi > lo;
	};
	auto zOf = [&](const VesselDef &d, const std::string &id) { return d.FindPart (id)->attachExtra["surface"]["pos"][2].get<double> (); };
	char buf[300];
	if (!rocket && !pitchOk (def)) {
		// slide the wing aft (on its host: towards lower z) until the pitch margin is 5 %
		double half = 0;
		for (const Panel &pn : pans) if (pn.p->id == wing) half = 0.5 * pn.r.params["rootChord"].get<double> ();
		double lo, hi;
		double z0 = zOf (def, wing);
		if (range (def, wing, half, lo, hi)) {
			VesselDef t = def;
			moveTo (t, wing, lo);
			if (pitchOk (t)) {
				double a = lo, bz = z0;   // (a: balanced, bz: not)
				for (int i = 0; i < 40; i++) {
					double m = 0.5 * (a + bz);
					VesselDef u = def;
					moveTo (u, wing, m);
					(pitchOk (u) ? a : bz) = m;
				}
				double z = std::floor (a * 100) / 100;   // (a little further aft than just enough)
				moveTo (def, wing, z);
				snprintf (buf, sizeof (buf), "Moved the wing %.2f m aft. ", z0 - z);
			} else {
				def = t;
				snprintf (buf, sizeof (buf), "Moved the wing to the aft end of its hull (%.2f m aft). ", z0 - lo);
			}
			did += buf;
		}
		// then a bigger tail (the aft lifting panel that is not the wing)
		if (!pitchOk (def)) {
			std::string tail;
			for (const std::string &id : wings) if (id != wing && (tail.empty () || def.FindPart (id)->pos[2] < def.FindPart (tail)->pos[2])) tail = id;
			if (!tail.empty ()) {
				json k = KitOf (*def.FindPart (tail));
				double s = 1.0;
				while (!pitchOk (def) && s < 1.6 - 1e-9) {
					s += 0.1;
					kit::SetShape (def, cat, tail, Scaled (k["params"], s));
				}
				snprintf (buf, sizeof (buf), "Made the tail %.0f %% larger. ", (s - 1) * 100);
				did += buf;
			}
		}
	}
	if (rocket) {
		// a finned rocket: the fins (every panel) to the aft end of their hull, then larger
		std::vector<std::string> all = wings;
		all.insert (all.end (), fins.begin (), fins.end ());
		bool moved = false;
		for (const std::string &id : all) {
			const Part *p = def.FindPart (id);
			if (!p || !p->attachExtra.contains ("surface")) continue;
			double half = 0, lo, hi;
			for (const Panel &pn : pans) if (pn.p->id == id) half = 0.5 * pn.r.params["rootChord"].get<double> ();
			if (range (def, id, half, lo, hi) && zOf (def, id) > lo + 1e-3) { moveTo (def, id, lo); moved = true; }
		}
		if (moved) did += "Moved the fins to the aft end. ";
		double s = 1.0;
		while (!ok (def) && s < 1.6 - 1e-9) {
			s += 0.1;
			for (const std::string &id : all) {
				json k = KitOf (*start.FindPart (id));
				kit::SetShape (def, cat, id, Scaled (k["params"], s));
			}
		}
		if (s > 1.0) { snprintf (buf, sizeof (buf), "Made the fins %.0f %% larger. ", (s - 1) * 100); did += buf; }
	}
	// yaw: a larger fin
	Balance bm = Check (def, autoInertia);
	if (!rocket && bm.yaw.valid && bm.yaw.share < BALANCED && !fins.empty ()) {
		std::string fin = fins[0];
		json k = KitOf (*def.FindPart (fin));
		double s = 1.0;
		while (s < 1.6 - 1e-9) {
			Balance b = Check (def, autoInertia);
			if (b.yaw.share >= BALANCED) break;
			s += 0.1;
			kit::SetShape (def, cat, fin, Scaled (k["params"], s));
		}
		snprintf (buf, sizeof (buf), "Made the fin %.0f %% larger. ", (s - 1) * 100);
		did += buf;
	}
	Balance b1 = Check (def, autoInertia);
	bool done = b1.valid && b1.pitch.share >= BALANCED - 1e-6 && (!b1.yaw.valid || b1.yaw.share >= BALANCED - 1e-6);
	if (done) said = did + b1.text;
	else {
		snprintf (buf, sizeof (buf), "Still %.1f %% short of a 5 %% margin in %s: ", 100 * (BALANCED - b1.share), b1.worst.c_str ());
		said = did + buf + (rocket ? "the fins cannot go further aft or grow more; add a pair, or move weight forward." :
			wings.empty () ? "there is no wing to move." : "the wing is at the aft end of its hull and the tail at 1.6 times; move weight forward or add a tail.");
	}
	if (did.empty () && !done) def = start;
	return done;
}

double CpShare (double aspect)
{
	using namespace lowaspect;
	if (aspect <= A_SLENDER) return SHARE_SLENDER;
	if (aspect >= A_PLAIN) return SHARE_PLAIN;
	const double t = (A_PLAIN - aspect) / (A_PLAIN - A_SLENDER);   // 1 slender .. 0 plain
	return SHARE_PLAIN + (SHARE_SLENDER - SHARE_PLAIN) * t * t * (3 - 2 * t);
}

} // namespace partsaero
} // namespace creator
