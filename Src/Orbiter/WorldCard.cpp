// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldCard.h"
#include "Planet.h"
#include "Star.h"
#include "Psys.h"
#include "Vessel.h"
#include "Element.h"
#include "RelTravel.h"
#include "StarTargets.h"
#include "Astro.h"
#include <algorithm>
#include <cmath>

extern PlanetarySystem *g_psys;

namespace worldcard {

	namespace {
		const double G0 = 9.80665, R_EARTH = 6.371e6, R_SUN = 6.957e8, M_SUN = 1.98847e30;

		std::string Fmt (const char *f, double v) { char b[64]; snprintf (b, sizeof (b), f, v); return b; }

		std::string Pressure (double p)
		{
			return p >= 999.5e3 ? Fmt ("%.3g MPa", p * 1e-6) : p >= 999.5 ? Fmt ("%.3g kPa", p * 1e-3) : Fmt ("%.3g Pa", p);
		}

		std::string Thousands (double v) // 69,911
		{
			std::string s = Fmt ("%.0f", v);
			for (int i = (int)s.size () - 3; i > 0; i -= 3) s.insert (i, ",");
			return s;
		}

		// what most of the air is, then what else there is a tenth of
		std::string Gases (const ATMCONST &a)
		{
			const double o2 = a.O2pp / a.p0, co2 = a.CO2pp / a.p0, rest = 1.0 - o2 - co2;
			std::vector<std::pair<double, const char*>> g = { { rest, a.R > 2000.0 ? "hydrogen and helium" : "nitrogen" }, { o2, "oxygen" }, { co2, "carbon dioxide" } };
			std::stable_sort (g.begin (), g.end (), [](auto &x, auto &y) { return x.first > y.first; });
			std::string s = g[0].second;
			for (int i = 1; i < 3; i++) if (g[i].first >= 0.1) s += std::string (" and ") + g[i].second;
			s[0] = (char)toupper (s[0]);
			return s;
		}

		double Gravity (const CelestialBody *b) { return Ggrav * b->Mass () / (b->Size () * b->Size ()); }

		// at the surface (a gas giant: at its 1 bar level)
		double Temperature (const Planet *p, Source &src)
		{
			ATMPARAM prm;
			src = p->SourceOf ("temperature");
			if (p->AtmTempKnown () && p->AtmParams () && p->AtmParams ()->p0 >= 0.1 && p->GetAtmParam (0.0, 0.0, 0.0, &prm) && prm.T > 0.0) return prm.T;
			if (p->SurfaceTemp () > 0.0) return p->SurfaceTemp ();
			// (of dark bare rock in this light, all round)
			double light = 0.0;
			g_psys->BrightestStar (p->GPos (), &light);
			src = std::max (src, ESTIMATED);
			return 278.6 * std::pow (light * 0.9, 0.25);
		}

		bool Locked (const Planet *p)
		{
			if (p->TidallyLocked ()) return true;
			const Elements *el = p->Els ();
			return el && el->e < 1.0 && std::fabs (std::fabs (p->RotT ()) / el->OrbitT () - 1.0) < 0.03;
		}
	}

	const char *Name (Source s) { return s == ASSUMED ? "Assumed" : s == ESTIMATED ? "Estimated" : ""; }

	starclass::Class ClassOf (const Star *b)
	{
		starclass::Class c;
		if (b->Type () == OBJTP_BLACKHOLE) { c.kind = starclass::BLACK_HOLE; return c; }
		if (b->CatalogueIndex () >= 0) c = startargets::Get ().ClassOf (b->CatalogueIndex ());
		else if (b == g_psys->GetStar (0)) c = starclass::Classify ("G2V", 5772.0, 1.0); // (the Sun)
		else c = starclass::Classify ("", b->Teff (), b->Luminosity ());
		starclass::Kind k = starclass::Compact (b->Mass (), b->Size ());
		if (k != starclass::UNKNOWN && k != c.kind) c.kind = k, c.type.clear ();
		return c;
	}

	std::string Air (const Planet *p)
	{
		const ATMCONST *a = p->AtmParams ();
		std::string s = !a || a->p0 <= 0.0 ? "None" : a->p0 < 0.1 ? "Trace" : Gases (*a) + ", " + Pressure (a->p0);
		if (const Source src = p->SourceOf ("air"); src != MEASURED) s += src == ASSUMED ? " (assumed)" : " (estimated)";
		return s;
	}

	std::vector<Row> Rows (const CelestialBody *b)
	{
		std::vector<Row> r;
		if (!b) return r;
		if (const Star *s = dynamic_cast<const Star*> (b)) {
			std::string type = ClassOf (s).Label ();
			if (!type.empty ()) type[0] = (char)toupper (type[0]);
			r.push_back ({ "Type", type });
			const bool sun = s == g_psys->GetStar (0);
			if (!sun) r.push_back ({ "Mass", s->Mass () >= 0.995e6 * M_SUN ? Fmt ("%.3g million Suns", s->Mass () / M_SUN * 1e-6) : s->Mass () > 999.0 * M_SUN ? Thousands (s->Mass () / M_SUN) + " Suns" : Fmt ("%.3g Suns", s->Mass () / M_SUN) });
			const double rad = s->Size () / R_SUN;
			r.push_back ({ "Radius", sun ? Thousands (s->Size () * 1e-3) + " km" : rad >= 0.005 && s->Type () == OBJTP_STAR ? Fmt ("%.3g Suns", rad) : s->Size () < 1e6 ? Fmt ("%.1f km", s->Size () * 1e-3) : Thousands (std::round (s->Size () * 1e-6) * 1e3) + " km" });
			if (s->Type () == OBJTP_STAR) {
				if (s->Teff () > 0.0 || sun) r.push_back ({ "Temperature", Fmt ("%.0f K", s->Teff () > 0.0 ? s->Teff () : 5772.0) });
				if (s->Luminosity () > 0.0) r.push_back ({ "Luminosity", s->Luminosity () >= 999.5 ? Thousands (s->Luminosity ()) + " Suns" : Fmt ("%.3g Suns", s->Luminosity ()) });
			}
			return r;
		}
		const Planet *p = b->Type () == OBJTP_PLANET ? (const Planet*)b : nullptr;
		if (!p) return r;
		if (const Star *s = dynamic_cast<const Star*> (b->Root ())) {
			const std::string type = s == g_psys->GetStar (0) ? "" : ClassOf (s).Label ();
			r.push_back ({ "Star", reltravel::Controller::DisplayName (s) + (type.empty () ? "" : ", " + type) });
		}
		const Source size = p->SourceOf ("size"), grav = std::max (size, p->SourceOf ("mass"));
		const double re = p->Size () / R_EARTH;
		r.push_back ({ "Radius", (p->Size () < 99.5e3 ? Fmt ("%.1f", p->Size () * 1e-3) : Thousands (p->Size () * 1e-3)) + " km" + (re >= 0.095 && std::fabs (re - 1.0) > 1e-3 ? Fmt (", %.3g Earths", re) : ""), size });
		const double g = Gravity (p) / G0;
		r.push_back ({ "Gravity", Fmt (g < 0.01 ? "%.2g g" : g < 0.1 ? "%.3f g" : "%.2f g", g), grav });
		Source st;
		const double T = Temperature (p, st);
		r.push_back ({ "Temperature", Fmt ("%.0f K", T) + Fmt (T < 272.65 ? " (\xE2\x88\x92%.0f \xC2\xB0" "C)" : " (%.0f \xC2\xB0" "C)", std::fabs (T - 273.15)), st });
		std::string air = Air (p);
		if (const size_t k = air.find (" ("); k != std::string::npos) air.resize (k);
		r.push_back ({ "Air", air, p->SourceOf ("air") });
		if (!p->HasSurface ()) r.push_back ({ "Surface", "None" });
		else if (!p->SurfaceText ().empty ()) r.push_back ({ "Surface", p->SurfaceText (), p->SourceOf ("surface") });
		const double h = std::fabs (p->RotT ()) / 3600.0;
		if (Locked (p)) r.push_back ({ "Rotation", "Tidally locked", p->SourceOf ("rotation") });
		else if (h > 0.0 && h < 1e6) r.push_back ({ "Rotation", h < 72.0 ? Fmt ("%.1f h", h) : Fmt ("%.0f days", h / 24.0), p->SourceOf ("rotation") });
		return r;
	}

	std::string Short (const CelestialBody *b)
	{
		const Planet *p = b && b->Type () == OBJTP_PLANET ? (const Planet*)b : nullptr;
		if (!p) return "";
		const double g = Gravity (p) / G0;
		Source st;
		const double T = Temperature (p, st);
		return std::string (std::max (p->SourceOf ("size"), p->SourceOf ("mass")) != MEASURED ? "~" : "") + Fmt (g < 0.01 ? "%.2g g" : "%.2f g", g)
			+ (st != MEASURED ? ", ~" : ", ") + Fmt ("%.0f K", T);
	}

	Hover HoverMargin (const Vessel *v, const CelestialBody *b)
	{
		Hover h;
		const Planet *p = b && b->Type () == OBJTP_PLANET ? (const Planet*)b : nullptr;
		if (!v || !p || !p->HasSurface ()) return h;
		const double lift = v->RatedHoverThrust (p->AtmParams () ? p->AtmParams ()->p0 : 0.0), g = Gravity (p);
		if (v->RatedHoverThrust (0.0) <= 0.0 || v->Mass () <= 0.0) return h; // (no hover engines; in air too thick for them: they lift nothing)
		h.ok = true;
		h.margin = lift / (v->Mass () * g) - 1.0;
		h.over = std::max (0.0, v->Mass () - lift / g);
		return h;
	}

	std::string Text (const Hover &h)
	{
		const double m = h.margin * 100.0;
		if (m >= 999.5) return Fmt ("%.0f times the weight", h.margin + 1.0);
		// (rounded down: none left is not a margin)
		const double r = std::floor (m);
		if (r <= -100.0) return "\xE2\x88\x92" "100%";
		return r >= 0.0 ? Fmt ("+%.0f%%", r) : Fmt ("\xE2\x88\x92%.0f%%", -r) + (h.over >= 50.0 ? Fmt (", %.1f t too heavy", h.over * 1e-3) : "");
	}
}
