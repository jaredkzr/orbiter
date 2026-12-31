// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "MfdRelTravel.h"
#include "RelTravel.h"
#include "BlackHole.h"
#include "MFDUI.h"
#include "Orbiter.h"
#include "Pane.h"
#include "Celbody.h"
#include "Psys.h"
#include "Astro.h"
#include "Util.h"
#include "StarTargets.h"
#include "Star.h"
#include "Select.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

using namespace std;
using mfdui::Rect;
using namespace relativity;

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern TimeData td;
extern InputBox *g_input;

struct RLayout {
	Rect area;   // the page
	float u;     // layout unit
};

Instrument_RelTravel::SavePrm Instrument_RelTravel::saveprm;

namespace {
	const float UI_SCALE = 0.82f;            // text and widgets: smaller than standard, room between them
	const double REST_FROM = 1e5;            // [m/s] fast enough to be brought to rest by the drive
	const double WORLD_ENERGY_YEAR = 6.2e20; // [J] world primary energy use a year (~620 EJ, 2023)

	void FmtDate (char *buf, size_t n, double mjd)
	{
		struct tm t = *mjddate (mjd);
		snprintf (buf, n, "%04d-%02d-%02d %02d:%02d:%02d", t.tm_year + 1900, std::clamp (t.tm_mon, 1, 12), t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
	}

	void FmtSpan (char *buf, size_t n, double sec)
	{
		const char *sg = sec < 0.0 ? "-" : "";
		sec = fabs (sec);
		if (sec < 60.0) { snprintf (buf, n, "%s%.2f s", sg, sec); return; }
		long long d = (long long)(sec / 86400.0);
		sec -= d * 86400.0;
		int h = (int)(sec / 3600.0), m = (int)((sec - h * 3600.0) / 60.0), s = (int)(sec - h * 3600.0 - m * 60.0);
		if (d >= 365) snprintf (buf, n, "%s%.2f years", sg, (d * 86400.0 + sec) / (365.25 * 86400.0));
		else if (d) snprintf (buf, n, "%s%lldd %02d:%02d:%02d", sg, d, h, m, s);
		else snprintf (buf, n, "%s%02d:%02d:%02d", sg, h, m, s);
	}

	/// (gamma: near c the speed rounds to it: how much less than c)
	void FmtSpeed (char *buf, size_t n, double v, double gamma)
	{
		if (gamma > 70.0) { // (above 0.9999 c)
			double d = C / (2.0 * gamma * gamma);
			if (d >= 1000.0) snprintf (buf, n, "c - %.3g km/s", d * 1e-3);
			else if (d >= 0.01) snprintf (buf, n, "c - %.3g m/s", d);
			else snprintf (buf, n, "c - %.2e m/s", d);
		} else if (v >= 0.001 * C) snprintf (buf, n, "%.5f c", v / C);
		else if (v >= 1000.0) snprintf (buf, n, "%.1f km/s", v * 1e-3);
		else snprintf (buf, n, "%.1f m/s", v);
	}

	void FmtDist (char *buf, size_t n, double d)
	{
		if (d >= 0.01 * LY) snprintf (buf, n, "%.5g ly", d / LY);
		else if (d >= 0.01 * AU) snprintf (buf, n, "%.4f AU", d / AU);
		else snprintf (buf, n, "%.0f km", d * 1e-3);
	}

	void FmtMass (char *buf, size_t n, double kg)
	{
		if (!std::isfinite (kg) || kg > 1e300) snprintf (buf, n, "beyond any number");
		else if (kg >= 1e12) snprintf (buf, n, "%.3g Mt", kg * 1e-9);
		else if (kg >= 1e3) snprintf (buf, n, "%.3g t", kg * 1e-3);
		else snprintf (buf, n, "%.3g kg", kg);
	}

	// two text columns: label (dim) and value
	void Row (mfdui::Context &ui, const Rect &r, const char *label, const char *value, DWORD col, float split = 0.38f)
	{
		ui.TextIn (r.Left (r.W() * split), label, ui.Colour (mfdui::DIM), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		ui.TextIn (r.CutLeft (r.W() * split), value, col, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	}

	/// the size of a body's orbit [m] (the order of bodies about their primary)
	double OrbitSize (const CelestialBody *b)
	{
		const CelestialBody *p = b->ElRef ();
		if (!p || p == b) return 0.0;
		Vector r (b->GPos () - p->GPos ()), v (b->GVel () - p->GVel ());
		double q = 2.0 / r.length () - v.length2 () / (Ggrav * (p->Mass () + b->Mass ()));
		return q > 0.0 ? 1.0 / q : r.length ();
	}

	/// what goes about a body, from the inside out
	std::vector<const CelestialBody*> Satellites (const CelestialBody *p)
	{
		std::vector<std::pair<double, const CelestialBody*>> s;
		for (size_t i = 0; i < g_psys->nGrav (); i++) {
			const CelestialBody *c = g_psys->GetGravObj ((int)i);
			if (c != p && c->ElRef () == p) s.emplace_back (OrbitSize (c), c);
		}
		std::sort (s.begin (), s.end ());
		std::vector<const CelestialBody*> l;
		for (auto &e : s) l.push_back (e.second);
		return l;
	}

	bool Contains (const std::string &s, const std::string &part) // (case ignored)
	{
		return std::search (s.begin (), s.end (), part.begin (), part.end (),
			[](char a, char b) { return tolower ((unsigned char)a) == tolower ((unsigned char)b); }) != s.end ();
	}

	/// what a star or black hole is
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

	/// a star's symbol in the list: its colour, its size by its kind
	mfdui::ListMark MarkOf (const starclass::Class &c, double teff)
	{
		using namespace starclass;
		static const float size[] = { 0.75f, 0.2f, 0.25f, 0.6f, 0.95f, 0.8f, 0.8f, 0.6f, 0.45f, 0.35f, 0.3f, 0.25f, 0.45f };
		mfdui::ListMark m;
		int t[3] = { 255, 150, 50 }; // (a black hole: a ring of light)
		if (c.kind != BLACK_HOLE) Tint (c.kind == NEUTRON_STAR ? 30000.0 : teff, t);
		m.shape = c.kind == BLACK_HOLE ? mfdui::ListMark::RING : c.kind == NEUTRON_STAR ? mfdui::ListMark::BEAMS : mfdui::ListMark::DISC;
		m.col = t[0] | (t[1] << 8) | (t[2] << 16), m.size = size[c.kind];
		return m;
	}

	mfdui::ListMark MarkOf (const CelestialBody *b, DWORD dim)
	{
		if (const Star *st = dynamic_cast<const Star*> (b)) return MarkOf (ClassOf (st), st->Teff () > 0.0 ? st->Teff () : 5772.0);
		mfdui::ListMark m;
		m.shape = mfdui::ListMark::DISC, m.col = dim, m.size = 0.2f; // (a planet, a moon)
		return m;
	}

	/// the vessel's own star system: its root
	const CelestialBody *HomeSystem (const Vessel *v)
	{
		return v->ElRef () ? v->ElRef ()->System () : nullptr;
	}
}

// =======================================================================

Instrument_RelTravel::Instrument_RelTravel (Pane *_pane, INT_PTR _id, const Spec &spec, Vessel *_vessel)
: Instrument (_pane, _id, spec, _vessel)
{
	page = (saveprm.usr == _vessel) ? saveprm.page : PG_TARGET;
}

Instrument_RelTravel::~Instrument_RelTravel ()
{
	saveprm.usr = vessel;
	saveprm.page = page;
}

reltravel::Controller *Instrument_RelTravel::Trip () const
{
	return vessel->RelTrip ();
}

bool Instrument_RelTravel::Update (double upDTscale)
{
	// live while the drive works
	if (vessel->GetRelDrive().on || Trip()->Engaged ()) RedrawLive (0.25);
	return Instrument::Update (upDTscale);
}

void Instrument_RelTravel::UpdateDraw (oapi::Sketchpad *skp)
{
	reltravel::Controller *c = Trip ();
	c->Resolve (); // (a target read by name)
	mfdui::Context &ui = UI ();
	ui.SetScale (UI_SCALE);
	ui.Begin (skp, (float)IW, (float)IH);
	float u = ui.Unit ();

	// title and the autopilot's state
	char buf[160];
	snprintf (buf, sizeof (buf), "Relativistic travel > %s", c->HasTarget () ? c->DisplayName ().c_str() : "?");
	ui.TextIn (Rect (0.0f, 0.0f, IW * 0.68f, u), buf, col_grey1, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE);
	int ph = c->GetPhase ();
	ui.TextIn (Rect (IW * 0.68f, 0.0f, IW - u * 0.3f, u), c->Resting () ? "Stopping" : reltravel::PhaseName (ph),
		ui.Colour (c->Engaged () ? mfdui::ACCENT : ph == reltravel::PH_FAILED ? mfdui::ALERT : mfdui::DIM), mfdui::ALIGN_RIGHT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);

	static const char *tabs[NPAGE] = { "Target", "Trip", "Flight", "Cost" };
	ui.Tabs ("page", Rect (u * 0.15f, u * 1.05f, IW - u * 0.15f, u * 2.05f), tabs, NPAGE, &page);

	RLayout L{ Rect (u * 0.3f, u * 2.3f, IW - u * 0.3f, IH - u * 1.05f), u };
	switch (page) {
	case PG_TARGET: DrawTarget (L); break;
	case PG_TRIP:   DrawTrip (L); break;
	case PG_FLIGHT: DrawFlight (L); break;
	case PG_COST:   DrawCost (L); break;
	}
	DWORD col;
	std::string st = Status (col);
	ui.TextIn (Rect (u * 0.2f, IH - u * 1.0f, IW - u * 0.2f, IH - u * 0.05f), st.c_str(), col, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	ui.End ();
}

// The line at the bottom: what is wrong, else what comes next
std::string Instrument_RelTravel::Status (DWORD &col)
{
	reltravel::Controller *c = Trip ();
	mfdui::Context &ui = UI ();
	char buf[200], b2[64];
	col = ui.Colour (mfdui::TEXT);
	if (c->Engaged ()) {
		const char *what;
		double t, ship;
		bool next = c->Next (what, t, ship);
		if (next) FmtSpan (b2, sizeof (b2), t);
		if (c->GetPhase () == reltravel::PH_ALIGN && next) snprintf (buf, sizeof (buf), "%s: %s", c->Message ().c_str (), b2);
		else if (next && !c->Alert ()) snprintf (buf, sizeof (buf), "%s %s", what, b2);
		else snprintf (buf, sizeof (buf), "%s", c->Message ().c_str ());
		if (c->Alert ()) col = ui.Colour (mfdui::ACCENT);
		return buf;
	}
	if (!c->HasTarget ()) { col = ui.Colour (mfdui::DIM); return "No target: pick one on the Target page"; }
	if (!c->Message ().empty () && (c->Alert () || page != PG_TRIP)) {
		if (c->Alert ()) col = ui.Colour (mfdui::ALERT);
		return c->Message ();
	}
	c->RecentPreview (2.0);
	std::string p = Trouble ();
	if (!p.empty ()) { col = ui.Colour (mfdui::ALERT); return p; }
	return c->Message ();
}

std::string Instrument_RelTravel::Trouble () const
{
	reltravel::Controller *c = Trip ();
	char buf[128], b2[64];
	switch (c->GetProblem ()) {
	case reltravel::PROB_TARGET: return "No target";
	case reltravel::PROB_DOCKED: return "Docked or attached: undock first";
	case reltravel::PROB_TIME:
		FmtSpan (b2, sizeof (b2), c->Soonest ());
		snprintf (buf, sizeof (buf), "Trip time too short: soonest %s", b2);
		return buf;
	case reltravel::PROB_TRIP: return "No trip found: try another acceleration";
	}
	return "";
}

// -----------------------------------------------------------------------
// Target: the body, vessel or star, the arrival

void Instrument_RelTravel::ListTargets (int kind)
{
	entries.clear ();
	const CelestialBody *home = HomeSystem (vessel);
	auto fits = [&](const std::string &s) { return find.empty () || Contains (s, find); };
	char b2[64];
	Vector here (vessel->GPos ());
	const DWORD dim = UI ().Colour (mfdui::DIM);
	if (kind == 0) {
		// the bodies of the vessel's star system (moons under their planets,
		// from the inside out), then the other vessels
		std::function<void (const CelestialBody*, int)> add = [&](const CelestialBody *p, int depth) {
			std::string n = reltravel::Controller::DisplayName (p);
			if (fits (n)) {
				FmtDist (b2, sizeof (b2), (p->GPos () - here).length ());
				entries.push_back ({ std::string (find.empty () ? depth * 2 : 0, ' ') + n + '\t' + b2, p, -1, MarkOf (p, dim) });
			}
			for (const CelestialBody *c : Satellites (p)) add (c, depth + 1);
		};
		for (size_t i = 0; i < g_psys->nGrav (); i++) {
			const CelestialBody *c = g_psys->GetGravObj ((int)i);
			if ((!c->ElRef () || c->ElRef () == c) && (!home || c->System () == home)) add (c, 0);
		}
		for (size_t i = 0; i < g_psys->nVessel (); i++) {
			const Vessel *v = g_psys->GetVessel ((int)i);
			if (v == vessel || !fits (v->Name ())) continue;
			FmtDist (b2, sizeof (b2), (v->GPos () - here).length ());
			entries.push_back ({ std::string ("[vessel] ") + v->Name () + '\t' + b2, v, -1, {} });
		}
		return;
	}
	// the named stars; under one of the world, its planets
	const startargets::Catalogue &cat = startargets::Get ();
	std::vector<std::pair<double, int>> d;
	for (int i = 0; i < (int)cat.Stars ().size (); i++) {
		Vector x, v;
		cat.State (i, td.SimT0, x, v);
		d.emplace_back ((x - here).length (), i);
	}
	auto classOf = [&](int i) { const Star *b = reltravel::Controller::StarBody (i); return b ? ClassOf (b) : cat.ClassOf (i); };
	std::vector<starclass::Class> cls;
	for (int i = 0; i < (int)cat.Stars ().size (); i++) cls.push_back (classOf (i));
	if (order == 2) std::sort (d.begin (), d.end (), [&](auto &a, auto &b) { return cls[a.second].kind != cls[b.second].kind ? cls[a.second].kind < cls[b.second].kind : a < b; });
	else if (order == 1) std::sort (d.begin (), d.end (), [&](auto &a, auto &b) { return _stricmp (cat.Stars ()[a.second].name.c_str (), cat.Stars ()[b.second].name.c_str ()) < 0; });
	else std::sort (d.begin (), d.end ());
	for (auto &e : d) {
		const startargets::Star &st = cat.Stars ()[e.second];
		const Star *body = reltravel::Controller::StarBody (e.second);
		std::string type = cls[e.second].Label ();
		bool own = fits (st.name) || fits (st.designation) || fits (type);
		if (own) {
			snprintf (b2, sizeof (b2), e.first < 1000.0 * LY ? "%.4g ly" : "%.0f ly", e.first / LY);
			entries.push_back ({ st.name + '\t' + b2 + '\t' + type, body, e.second, MarkOf (cls[e.second], st.teff) });
		}
		if (!body || body->System () == home) continue; // (the own system's: on the other tab)
		std::function<void (const CelestialBody*, int)> add = [&](const CelestialBody *p, int depth) {
			for (const CelestialBody *c : Satellites (p)) {
				if (dynamic_cast<const Star*> (c)) continue; // (listed as a star)
				if (own || fits (c->Name ())) entries.push_back ({ std::string (depth * 2, ' ') + c->Name () + "\t\tplanet", c, -1, MarkOf (c, dim) });
				add (c, depth + 1);
			}
		};
		add (body, 1);
	}
}

void Instrument_RelTravel::Pick (const Entry &e)
{
	reltravel::Controller *c = Trip ();
	if (e.star >= 0) c->SetStar (e.star);
	else if (e.body) c->SetTarget (e.body);
	shownTarget = c->settings.target, shownStar = c->settings.star; // (picked here: the tab stays)
}

bool Instrument_RelTravel::ClbkFind (InputBox*, char *str, void *data)
{
	Instrument_RelTravel *m = (Instrument_RelTravel*)data;
	m->find = trim_string (str);
	m->listT = -1e10;
	m->Refresh ();
	return true;
}

void Instrument_RelTravel::DrawTarget (const RLayout &L)
{
	reltravel::Controller *c = Trip ();
	reltravel::Settings &s = c->settings;
	mfdui::Context &ui = UI ();
	float u = L.u, rh = u * 1.25f, gap = u * 0.2f;
	Rect a = L.area;
	char buf[200], b2[64];
	static const char *arr[3] = { "At rest", "In orbit", "Passing (flyby)" };

	// the target's distance and nature
	std::string info;
	double dist = 0.0;
	if (c->HasTarget ()) {
		Vector x, v;
		c->TargetState (td.SimT0, x, v);
		dist = (x - vessel->GPos ()).length ();
		FmtDist (b2, sizeof (b2), dist);
		info = b2; // (its name: in the title)
		// (a star: what it is, its designation; a black hole: its mass)
		const startargets::Catalogue &cat = startargets::Get ();
		const Star *sb = dynamic_cast<const Star*> (s.target);
		int si = s.star >= 0 ? s.star : sb ? sb->CatalogueIndex () : -1;
		if (sb || si >= 0) {
			info += "   " + (sb ? ClassOf (sb) : cat.ClassOf (si)).Label ();
			if (sb && sb->Type () == OBJTP_BLACKHOLE) snprintf (buf, sizeof (buf), ", %.3g M_sun", sb->Mass () / 1.98847e30), info += buf;
			else if (si >= 0 && cat.Stars ()[si].IsStar ()) {
				snprintf (buf, sizeof (buf), cat.Luminosity (si) < 100.0 ? ", %.0f K, %.3g L_sun" : ", %.0f K, %.0f L_sun", cat.Stars ()[si].teff, cat.Luminosity (si));
				info += buf;
			}
		}
	}
	// (a star: from its centre if a point, else above its surface)
	bool star = s.star >= 0 || (s.target && s.target->Type () == OBJTP_STAR);
	double unit = s.altitude >= 0.1 * LY ? LY : star || s.altitude >= 0.01 * AU ? AU : 1e3;
	const char *uname = unit == LY ? "ly" : unit == AU ? "AU" : "km";

	if (c->Engaged ()) { // (nothing to change under way)
		auto R = [&](int i) { return Rect (a.x0, a.y0 + i * rh, a.x1, a.y0 + i * rh + rh - gap); };
		Row (ui, R(0), "Target", c->DisplayName ().c_str (), ui.Colour (mfdui::ACCENT));
		Row (ui, R(1), "Arrival", arr[std::clamp (s.arrival, 0, 2)], ui.Colour (mfdui::TEXT));
		snprintf (buf, sizeof (buf), unit == 1e3 ? "%.0f %s" : "%.4g %s", s.altitude / unit, uname);
		Row (ui, R(2), s.star >= 0 ? "Distance" : "Altitude", buf, ui.Colour (mfdui::TEXT));
		ui.TextIn (R(3), info.c_str (), ui.Colour (mfdui::INFO), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		ui.TextIn (R(5), "Disengage to change the trip", ui.Colour (mfdui::DIM), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		return;
	}

	// the vessel's star system, or the stars; the tab of a target set elsewhere
	const CelestialBody *home = HomeSystem (vessel);
	if (s.target != shownTarget || s.star != shownStar) {
		shownTarget = s.target, shownStar = s.star;
		const CelestialBody *cb = dynamic_cast<const CelestialBody*> (s.target);
		targetKind = s.star >= 0 || (cb && home && cb->System () != home) ? 1 : 0;
	}
	std::string sysName = !home || home == g_psys->GetStar (0) ? std::string ("Solar System") :
		dynamic_cast<const Star*> (home) && !((const Star*)home)->SystemName ().empty () ? ((const Star*)home)->SystemName () : std::string (home->Name ()) + " system";
	const char *kinds[2] = { sysName.c_str (), "Stars" };
	ui.Tabs ("kind", Rect (a.x0, a.y0, a.x1, a.y0 + rh - gap), kinds, 2, &targetKind);

	Rect fr (a.x0, a.y0 + rh, a.x1, a.y0 + 2.0f * rh - gap);
	snprintf (buf, sizeof (buf), find.empty () ? "Find" : "Find: %s", find.c_str ());
	if (ui.Button ("find", fr.Left (a.W() * 0.42f), buf, !find.empty ()))
		g_input->Open ("Find a target by name or type (empty: list all):", (char*)find.c_str (), 24, ClbkFind, (void*)this);
	if (!find.empty () && ui.Button ("findall", Rect (a.x0 + a.W() * 0.44f, fr.y0, a.x0 + a.W() * 0.58f, fr.y1), "All")) find.clear (), listT = -1e10;
	if (targetKind == 1) {
		static const char *orders[3] = { "Nearest", "By name", "By type" };
		if (ui.Choice ("order", fr.CutLeft (a.W() * 0.6f), orders, 3, &order)) listT = -1e10;
	}
	// (made again every few seconds: the distances)
	if (listKind != targetKind || td.UiT0 - listT > 2.0 || td.UiT0 < listT) ListTargets (targetKind), listKind = targetKind, listT = td.UiT0;
	std::vector<const char*> items;
	std::vector<mfdui::ListMark> marks;
	int sel = -1;
	for (size_t i = 0; i < entries.size (); i++) {
		items.push_back (entries[i].label.c_str ());
		marks.push_back (entries[i].mark);
		if (entries[i].star >= 0 && entries[i].star == s.star) sel = (int)i;
		else if (entries[i].body && entries[i].body == s.target) sel = (int)i;
	}
	Rect lr (a.x0, fr.y1 + gap, a.x1, a.y1 - 2.0f * rh);
	static const float col2[2] = { 0.0f, -0.98f }, col3[3] = { 0.0f, -0.58f, 0.61f };
	if (ui.ListColumns (targetKind ? "stars" : "targets", lr, items.data(), (int)items.size(), &sel, targetKind ? col3 : col2, targetKind ? 3 : 2, marks.data ()) && sel >= 0)
		Pick (entries[sel]);
	if (entries.empty ()) ui.TextIn (lr.Inset (u * 0.3f).Top (u), "none found", ui.Colour (mfdui::DIM), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);

	// the arrival: how, and at what altitude
	Rect ra (a.x0, a.y1 - 2.0f * rh, a.x1, a.y1 - rh - gap);
	bool noOrbit = dynamic_cast<const Vessel*> (s.target) != nullptr || s.star >= 0; // (vessels, star points)
	int ar = s.arrival;
	if (ui.Choice ("arrival", ra.Left (a.W() * 0.5f), arr, 3, &ar))
		s.arrival = (noOrbit && ar == reltravel::ARRIVE_ORBIT) ? reltravel::ARRIVE_REST : ar;
	ui.Tooltip ("Arrival: at rest relative to the target, in a circular orbit about it, or passing it at speed");
	double alt = s.altitude;
	if (ui.Number (star ? "distance" : "altitude", ra.CutLeft (a.W() * 0.53f), &alt,
		mfdui::NumberSpec (0.1, star ? 0.001 * AU : 0.0, 1e7 * AU, unit == 1e3 ? "%.0f" : "%.4g", uname, 1.0 / unit, true)))
		s.altitude = std::max (alt, 0.0);
	ui.Tooltip (star ? "Distance from the star; at first where its light is as bright as the Sun's at Earth" : "Altitude above the target's surface");
	ui.TextIn (Rect (a.x0, a.y1 - rh, a.x1, a.y1 - gap), info.c_str (), ui.Colour (mfdui::INFO), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
}

// -----------------------------------------------------------------------
// Trip: acceleration, timing; the trip on both clocks, and how far along it is

void Instrument_RelTravel::DrawTrip (const RLayout &L)
{
	reltravel::Controller *c = Trip ();
	reltravel::Settings &s = c->settings;
	mfdui::Context &ui = UI ();
	float u = L.u, rh = u * 1.25f, gap = u * 0.2f;
	Rect a = L.area;
	float lw = a.W() * 0.3f;
	bool engaged = c->Engaged ();
	auto R = [&](int i) { return Rect (a.x0, a.y0 + i * rh, a.x1, a.y0 + i * rh + rh - gap); };
	DWORD txt = ui.Colour (mfdui::TEXT), dim = ui.Colour (mfdui::DIM), acc = ui.Colour (mfdui::ACCENT);
	auto Small = [&](const Rect &r, const char *t, DWORD col) {
		ui.TextIn (r, t, col, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	};
	// (a value on each clock)
	auto Two = [&](int i, const char *label, const char *solar, const char *ship, DWORD col) {
		Rect r (R(i)), v (r.CutLeft (lw));
		Small (r.Left (lw), label, dim);
		Small (v.Left (v.W() * 0.52f), solar, col);
		Small (v.CutLeft (v.W() * 0.52f), ship, col);
	};
	char buf[160], b2[64], b3[64];

	if (!engaged) c->Preview ();
	bool arrived = c->GetPhase () == reltravel::PH_ARRIVED || c->GetPhase () == reltravel::PH_HOLD;
	Small (R(0).Left (lw), "Acceleration", dim);
	Small (R(1).Left (lw), "Timing", dim);
	if (engaged) {
		snprintf (buf, sizeof (buf), "%.7g g", s.accel / G0);
		Small (R(0).CutLeft (lw), buf, dim);
		FmtSpan (b2, sizeof (b2), s.tripTime);
		snprintf (buf, sizeof (buf), "Trip time %s", b2);
		Small (R(1).CutLeft (lw), s.fastest ? "As soon as possible" : buf, dim);
	} else {
		double g = s.accel / G0;
		Rect ar (R(0).CutLeft (lw));
		if (ui.Number ("accel", ar.Left (ar.W() * 0.4f), &g, mfdui::NumberSpec (0.1, 0.01, reltravel::MAX_ACCEL / G0, "%.7g", "g", 1.0, true)))
			s.accel = std::clamp (g, 0.01, reltravel::MAX_ACCEL / G0) * G0;
		ui.Tooltip ("Proper acceleration, felt on board (the drive pushes either way: no turn at the midpoint)");
		static const struct { const char *id, *label; double g; } pre[3] = { { "g1", "1", 1.0 }, { "g10", "10", 10.0 }, { "g1000", "1000", 1000.0 } };
		for (int i = 0; i < 3; i++) {
			if (ui.Button (pre[i].id, ar.CutLeft (ar.W() * 0.42f).Col (i, 3, gap), pre[i].label, fabs (s.accel / G0 / pre[i].g - 1.0) < 1e-6)) s.accel = pre[i].g * G0;
			ui.Tooltip (i == 0 ? "1 g: as on Earth's surface" : i == 1 ? "10 g: seconds only, for a crew" : "1000 g: no crew could survive it");
		}
		static const char *timing[2] = { "As soon as possible", "Trip time" };
		int tm = s.fastest ? 0 : 1;
		Rect tr = R(1).CutLeft (lw);
		if (ui.Choice ("timing", s.fastest ? tr : tr.Left (tr.W() * 0.5f), timing, 2, &tm)) s.fastest = tm == 0;
		if (!s.fastest) {
			// (its unit by the distance, at the speed of light)
			double D = 0.0;
			if (c->HasTarget ()) {
				Vector x, v;
				c->TargetState (td.SimT0, x, v);
				D = (x - vessel->GPos ()).length ();
			}
			bool yr = D > 0.05 * LY, day = !yr && D > 2.0 * 86400.0 * C;
			double unit = yr ? 365.25 * 86400.0 : day ? 86400.0 : 3600.0, h = s.tripTime / unit;
			if (ui.Number ("triptime", tr.CutLeft (tr.W() * 0.52f), &h, mfdui::NumberSpec (0.05, 36.0 / unit, 1e9, "%.4g", yr ? "yr" : day ? "d" : "h", 1.0, true)))
				s.tripTime = std::max (h * unit, 36.0);
			ui.Tooltip ("Solar System time to the arrival: the burns are shorter, with a coast between");
		}
	}

	reltravel::Profile p = c->GetProfile ();
	if (c->Resting ()) Small (R(3), "Stopping: no trip", dim);
	else if (!p.ok) Small (R(3), c->HasTarget () ? "No trip" : "No target", dim);
	else {
		Two (2, "", "Solar System", "Ship", dim);
		FmtSpan (b2, sizeof (b2), p.time), FmtSpan (b3, sizeof (b3), p.ship);
		Two (3, arrived ? "Trip took" : "Trip", b2, b3, engaged && !arrived ? txt : acc);
		double ts, tt;
		int k = 4;
		if (engaged && !arrived && c->Remaining (ts, tt)) {
			FmtSpan (b2, sizeof (b2), ts), FmtSpan (b3, sizeof (b3), tt);
			Two (k++, "Remaining", b2, b3, acc);
		} else ts = p.time - (td.SimT0 - p.t0);
		if (arrived) ts = p.t0 + p.time - td.SimT0;
		FmtDate (b2, sizeof (b2), td.MJD0 + ts / 86400.0);
		Row (ui, R(k++), arrived ? "Arrived" : "Arrival", b2, txt, 0.3f);
		FmtSpeed (b2, sizeof (b2), p.vmax, p.gammaMax);
		snprintf (buf, sizeof (buf), p.vmax >= 0.001 * C ? "%s   gamma %.4g" : "%s", b2, p.gammaMax);
		Row (ui, R(k++), "Top speed", buf, txt, 0.3f);

		// the trip on the ship's clock: accelerating, coasting, braking; where it is
		double total, at = c->Progress (p, total);
		Rect st (a.x0, R(k).y0 + gap, a.x1, R(k).y0 + gap + u * 0.85f);
		if (total > 0.0) {
			double e[4] = { 0.0, std::min (p.burnEnd / total, 1.0), std::clamp (p.brake / total, 0.0, 1.0), 1.0 };
			static const char *nm[3] = { "accelerate", "coast", "brake" };
			for (int i = 0; i < 3; i++) {
				Rect r (st.x0 + st.W() * (float)e[i], st.y0, st.x0 + st.W() * (float)e[i+1], st.y1);
				if (r.W() < 1.0f) continue;
				ui.FillRect (r, ui.Colour (i == 1 ? mfdui::FILL : mfdui::ACTIVE));
				ui.FrameRect (r, ui.Colour (mfdui::FRAME));
				if (ui.TextWidth (nm[i], mfdui::FONT_SMALL) < r.W() - u * 0.3f)
					ui.TextIn (r, nm[i], txt, mfdui::ALIGN_CENTRE | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
			}
			float x = st.x0 + st.W() * (float)std::clamp (at / total, 0.0, 1.0);
			ui.FillRect (Rect (x - u * 0.06f, st.y0 - u * 0.12f, x + u * 0.06f, st.y1 + u * 0.12f), acc);
			Rect tk (a.x0, st.y1 + u * 0.05f, a.x1, st.y1 + u * 0.8f);
			FmtSpan (b2, sizeof (b2), at), FmtSpan (b3, sizeof (b3), total);
			Small (tk, engaged || arrived ? b2 : "0", dim);
			ui.TextIn (tk, "ship time", dim, mfdui::ALIGN_CENTRE | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
			ui.TextIn (tk, b3, dim, mfdui::ALIGN_RIGHT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		}
	}

	Rect br (a.x0, a.y1 - rh + gap, a.x0 + a.W() * 0.48f, a.y1);
	bool done = c->GetPhase () == reltravel::PH_ARRIVED;
	if (ui.Button ("engage", br, engaged ? "Disengage" : done ? "New trip" : "Engage", engaged, engaged || done || c->GetProblem () == reltravel::PROB_NONE)) Action (2);
	ui.Tooltip (engaged ? "The drive off; the vessel flies on as it is" : done ? "Plan another trip" : "The autopilot flies the trip: it turns the vessel, drives, and stops at the arrival");
	if (!engaged && c->GetProblem () == reltravel::PROB_TIME) {
		if (ui.Button ("soonest", Rect (a.x0 + a.W() * 0.52f, br.y0, a.x1, br.y1), "Use soonest")) s.fastest = true, Refresh ();
		ui.Tooltip ("Arrive as soon as the acceleration allows");
	}
}

// -----------------------------------------------------------------------
// Flight: the vessel's motion, what comes next, clocks, time warp, the drive

void Instrument_RelTravel::DrawFlight (const RLayout &L)
{
	reltravel::Controller *c = Trip ();
	mfdui::Context &ui = UI ();
	float u = L.u, rh = u * 1.2f, gap = u * 0.15f;
	Rect a = L.area;
	int row = 0;
	auto R = [&](int i) { return Rect (a.x0, a.y0 + i * rh, a.x1, a.y0 + i * rh + rh - gap); };
	char buf[200], b2[64], b3[64];
	DWORD txt = ui.Colour (mfdui::TEXT), acc = ui.Colour (mfdui::ACCENT);

	// speed (relative to the target, if any; else the global frame)
	Vector vrel (vessel->GVel()), urel (vessel->ProperVel ());
	Vector r;
	if (c->HasTarget ()) {
		Vector tx, tv;
		c->TargetState (td.SimT0, tx, tv);
		vrel = AddVelocity (-tv, vessel->GVel()), urel = RelativeU (tv, urel), r = tx - vessel->GPos();
	}
	double v = vrel.length(), gam = GammaOfU (urel);
	FmtSpeed (b2, sizeof (b2), v, gam);
	snprintf (buf, sizeof (buf), v >= 0.001 * C ? "%s   gamma %.6g" : "%s", b2, gam);
	std::string label = c->HasTarget () ? "Speed (" + c->DisplayName () + ")" : "Speed";
	Row (ui, R(row++), label.c_str (), buf, acc);

	// the drive, and what it is felt as
	const Vessel::RelDrive &d = vessel->GetRelDrive ();
	double g = d.on ? fabs (d.accel) / G0 : 0.0;
	if (!d.on) Row (ui, R(row++), "Drive", "off", txt);
	else if (c->Engaged () && c->GetPhase () == reltravel::PH_COAST && g < 0.01 * c->settings.accel / G0)
		Row (ui, R(row++), "Drive", "coasting (gravity cancelled)", txt);
	else {
		snprintf (buf, sizeof (buf), "%.4g g%s%s", g, d.accel < 0.0 ? " reversed" : "", g > 10.0 ? ": not survivable" : g > 3.0 ? ": hard on a crew" : "");
		Row (ui, R(row++), "Drive", buf, g > 10.0 ? ui.Colour (mfdui::ALERT) : acc);
	}

	// in a black hole's strong field: where in it, its clock, tides, the
	// drive it takes to stay put
	const BlackHole *bh = vessel->StrongFieldHole ();
	BlackHole::Local loc;
	if (bh && bh->LocalState (vessel->GPos () - bh->GPos (), vessel->GVel () - bh->GVel (), loc)) {
		const kerr::Hole &K = bh->Kerr ();
		if (loc.inside) snprintf (buf, sizeof (buf), "INSIDE: r %.3f M (lost at %.3f M)", loc.r / K.M, K.InnerHorizon () / K.M);
		else snprintf (buf, sizeof (buf), "r %.4g M   horizon %.3f M   ISCO %.3f M", loc.r / K.M, K.Horizon () / K.M, K.ISCO () / K.M);
		Row (ui, R(row++), c->DisplayName (bh).c_str (), buf, loc.inside ? ui.Colour (mfdui::ALERT) : acc);
		double tg = loc.tidalMax * vessel->Size () / G0;
		char bh2[32];
		if (loc.canHover) snprintf (bh2, sizeof (bh2), "%.3g g", loc.hover.length () / G0);
		else snprintf (bh2, sizeof (bh2), "impossible");
		snprintf (buf, sizeof (buf), "clock x%.6f   tides %.3g g   hover %s", loc.clockRate, tg, bh2);
		Row (ui, R(row++), "Spacetime", buf, tg > 10.0 ? ui.Colour (mfdui::ALERT) : tg > 1.0 ? acc : txt);
	}

	// what comes next, the arrival: Solar System time and the ship's
	const char *what;
	double ts, tt;
	if (c->Next (what, ts, tt)) {
		FmtSpan (b2, sizeof (b2), ts), FmtSpan (b3, sizeof (b3), tt);
		snprintf (buf, sizeof (buf), "%s   ship %s", b2, b3);
		Row (ui, R(row++), what, buf, acc);
	}
	if (c->Engaged () && !c->Resting () && c->GetPhase () != reltravel::PH_HOLD && c->Remaining (ts, tt) &&
		(c->GetPhase () == reltravel::PH_ALIGN || c->GetPhase () == reltravel::PH_BURN1 || (c->GetPhase () == reltravel::PH_COAST && c->settings.arrival != reltravel::ARRIVE_FLYBY))) {
		FmtSpan (b2, sizeof (b2), ts), FmtSpan (b3, sizeof (b3), tt);
		snprintf (buf, sizeof (buf), "%s   ship %s", b2, b3);
		Row (ui, R(row++), "Arrival in", buf, txt);
	}

	// distance: in the Solar System's frame, and in the ship's (contracted
	// along the motion); from a body's surface, as the arrival's altitude is
	if (c->HasTarget ()) {
		double D = r.length();
		Vector n (v > 0.0 ? vrel / v : Vector ());
		double par = dotp (r, n);
		double Dship = std::sqrt (std::max (0.0, D * D - par * par) + (par / gam) * (par / gam));
		double R0 = c->settings.target && c->settings.star < 0 ? c->settings.target->Size () : 0.0;
		bool near = R0 > 0.0 && D < 100.0 * R0 && gam < 1.01;
		FmtDist (b2, sizeof (b2), near ? D - R0 : D), FmtDist (b3, sizeof (b3), Dship);
		if (near) snprintf (buf, sizeof (buf), "%s", b2);
		else snprintf (buf, sizeof (buf), "%s   ship %s", b2, b3);
		Row (ui, R(row++), near ? "Altitude" : "Distance", buf, txt);
	}

	// the clock carried along
	double ofs = vessel->ClockOffset ();
	FmtDate (b2, sizeof (b2), td.MJD0 + ofs / 86400.0);
	Row (ui, R(row++), "Ship clock", b2, txt);
	if (!bh) {
		FmtSpan (b3, sizeof (b3), ofs);
		Row (ui, R(row++), "against Sol.Sys.", b3, txt);
	}

	// time warp on the ship's clock (Orbiter's follows: beyond 1e5 in deep space only)
	{
		Rect wr (R(row++));
		ui.TextIn (wr.Left (wr.W() * 0.24f), "Warp", ui.Colour (mfdui::DIM), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		Rect wv (wr.CutLeft (wr.W() * 0.24f));
		bool ship = g_pOrbiter->ShipWarp () > 0.0;
		if (ui.Toggle ("shipwarp", wv.Left (wv.W() * 0.28f), "Ship", &ship)) Action (8);
		ui.Tooltip ("Time warp on the ship's clock: Solar System time runs faster by the time dilation (beyond 1e5 only in deep space, where vessels about the planets follow their orbits)");
		if (ship) {
			double w = g_pOrbiter->ShipWarp ();
			if (ui.Number ("shipwarpv", wv.CutLeft (wv.W() * 0.28f).Left (wv.W() * 0.26f), &w, mfdui::NumberSpec (9.0, Orbiter::MinWarpLimit, Orbiter::ShipWarpLimit, "%.3g", "x", 1.0, true)))
				g_pOrbiter->SetShipWarp (w);
			snprintf (buf, sizeof (buf), "Sol.Sys. %.2gx", td.Warp());
			ui.TextIn (wv.CutLeft (wv.W() * 0.55f), buf, txt, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		} else {
			snprintf (buf, sizeof (buf), "%.3gx", td.Warp());
			ui.TextIn (wv.CutLeft (wv.W() * 0.3f), buf, txt, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
		}
		// (what holds it down)
		const char *why = c->WarpLimited () ? "limited: arrival near" :
			ship && td.Warp () > 1.0 && td.Warp () >= g_pOrbiter->ShipClockLimit () * 0.999 ? "limited until deep space" : nullptr;
		if (why) ui.TextIn (R(row).CutLeft (a.W() * 0.24f), why, acc, mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	}

	// engage, stop, or the drive by hand
	bool eng = c->Engaged (), done = c->GetPhase () == reltravel::PH_ARRIVED;
	bool manual = !eng && (showManual || d.on);
	Rect br (a.x0, a.y1 - 2.0f * rh, a.x1, a.y1 - rh - gap);
	if (!eng && c->HasTarget ()) c->RecentPreview (2.0);
	if (ui.Button ("engage2", br.Col (0, 3, gap), eng ? "Disengage" : done ? "New trip" : "Engage", eng, eng || done || (c->HasTarget () && c->GetProblem () == reltravel::PROB_NONE))) Action (2);
	if (ui.Button ("stop", br.Col (1, 3, gap), "Bring to rest", c->Resting (), !c->Resting () && !bh && v > REST_FROM)) c->BringToRest (), Refresh ();
	ui.Tooltip (c->HasTarget () ? "Brake at the set acceleration to rest relative to the target; a trip under way ends" : "Brake at the set acceleration to rest relative to the body the vessel is by");
	if (!eng) {
		if (ui.Button ("manualrow", br.Col (2, 3, gap), "Manual", manual)) showManual = !showManual;
		ui.Tooltip ("The drive by hand");
	}
	if (manual) {
		Rect mr (a.x0, a.y1 - rh, a.x1, a.y1);
		bool on = d.on;
		if (ui.Toggle ("manual", mr.Left (a.W() * 0.3f), "Drive", &on)) Action (on ? 6 : 7);
		ui.Tooltip ("The drive by hand: along the vessel's +z axis (reversed: -z)");
		if (ui.Number ("manualg", mr.CutLeft (a.W() * 0.32f).Left (a.W() * 0.36f), &manualG, mfdui::NumberSpec (0.1, 0.001, Vessel::RELDRIVE_MAX_ACCEL / G0, "%.4g", "g", 1.0, true)) && d.on)
			vessel->SetRelDrive ((manualRev ? -1.0 : 1.0) * manualG * G0, true);
		if (ui.Toggle ("reverse", mr.CutLeft (a.W() * 0.7f), "Reverse", &manualRev) && d.on)
			vessel->SetRelDrive ((manualRev ? -1.0 : 1.0) * manualG * G0, true);
	}
}

// -----------------------------------------------------------------------
// Cost: the rocket a real trip would need

void Instrument_RelTravel::DrawCost (const RLayout &L)
{
	reltravel::Controller *c = Trip ();
	mfdui::Context &ui = UI ();
	float u = L.u, rh = u * 1.2f, gap = u * 0.15f;
	Rect a = L.area;
	auto R = [&](int i) { return Rect (a.x0, a.y0 + i * rh, a.x1, a.y0 + i * rh + rh - gap); };
	char buf[160], b2[64];
	DWORD txt = ui.Colour (mfdui::TEXT), acc = ui.Colour (mfdui::ACCENT);

	ui.TextIn (R(0), "A real rocket for this trip (the drive needs none):", ui.Colour (mfdui::INFO), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	if (!c->Engaged ()) c->Preview ();
	reltravel::Profile p = c->GetProfile ();
	if (!p.ok || c->Resting ()) { Row (ui, R(1), "Trip", "no trip planned", ui.Colour (mfdui::DIM)); return; }
	double m = vessel->Mass ();
	double dv = p.properDv; // (acceleration x burn time: the rapidity change times c)
	int n = snprintf (buf, sizeof (buf), "%.4g c", dv / C);
	if (p.used > 0.0) snprintf (buf + n, sizeof (buf) - n, "   so far %.4g c", p.used / C);
	Row (ui, R(1), "Velocity change", buf, txt);
	FmtMass (b2, sizeof (b2), m);
	Row (ui, R(2), "Vessel (payload)", b2, txt);

	// photon rocket: matter and antimatter annihilated into a collimated beam
	RocketCost pr = Rocket (dv, C, m);
	ui.TextIn (R(3), "Photon rocket (matter and antimatter, ideal)", ui.Colour (mfdui::DIM), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	snprintf (buf, sizeof (buf), "%.4g", pr.massRatio);
	Row (ui, R(4), "Mass ratio", buf, acc);
	FmtMass (b2, sizeof (b2), pr.propellant);
	snprintf (buf, sizeof (buf), "%s, half antimatter", b2);
	Row (ui, R(5), "Propellant", buf, txt);
	snprintf (buf, sizeof (buf), "%.3g J", pr.energy);
	Row (ui, R(6), "Energy", buf, txt);
	double wy = pr.energy / WORLD_ENERGY_YEAR;
	if (wy < 1.0 / 365.25) snprintf (buf, sizeof (buf), "%.3g hours", wy * 365.25 * 24.0);
	else if (wy < 1.0) snprintf (buf, sizeof (buf), "%.3g days", wy * 365.25);
	else snprintf (buf, sizeof (buf), "%.3g years", wy);
	Row (ui, R(7), "World's use for", buf, txt);

	// another exhaust speed
	ui.TextIn (R(8).Left (a.W() * 0.38f), "Exhaust speed", ui.Colour (mfdui::DIM), mfdui::ALIGN_LEFT | mfdui::ALIGN_MIDDLE, mfdui::FONT_SMALL);
	ui.Number ("exhaust", R(8).CutLeft (a.W() * 0.38f).Left (a.W() * 0.35f), &exhaust, mfdui::NumberSpec (0.1, 1e-5, 1.0, "%.3g", "c", 1.0, true));
	ui.Tooltip ("Fusion exhaust: about 0.03-0.1 c; chemical: 1.5e-5 c");
	RocketCost ec = Rocket (dv, exhaust * C, m);
	snprintf (buf, sizeof (buf), "%.4g", ec.massRatio);
	Row (ui, R(9), "Mass ratio", buf, std::isfinite (ec.massRatio) && ec.massRatio < 1e3 ? txt : ui.Colour (mfdui::ALERT));
	FmtMass (b2, sizeof (b2), ec.propellant);
	Row (ui, R(10), "Propellant", b2, txt);
}

// -----------------------------------------------------------------------

void Instrument_RelTravel::CycleTarget (int dir)
{
	reltravel::Controller *c = Trip ();
	if (c->Engaged ()) return;
	// (of the list as shown: the tab, what is looked for)
	ListTargets (targetKind), listKind = targetKind, listT = td.UiT0;
	int n = (int)entries.size (), i = dir > 0 ? -1 : 0;
	if (!n) return;
	for (int k = 0; k < n; k++)
		if ((entries[k].star >= 0 && entries[k].star == c->settings.star) || (entries[k].body && entries[k].body == c->settings.target)) i = k;
	Pick (entries[(i + dir + n) % n]);
	Refresh ();
}

void Instrument_RelTravel::Action (int what)
{
	reltravel::Controller *c = Trip ();
	switch (what) {
	case 0: page = (page + 1) % NPAGE; break;
	case 1: CycleTarget (1); break;
	case 2: // (after an arrival: on to a new trip)
		if (c->GetPhase () == reltravel::PH_ARRIVED) c->Reset ();
		else c->Engage (!c->Engaged ());
		break;
	case 3: if (!c->Engaged ()) c->settings.arrival = (c->settings.arrival + 1) % 3; break;
	case 4: if (!c->Engaged ()) c->settings.accel = std::min (c->settings.accel * 10.0, reltravel::MAX_ACCEL); break;
	case 5: if (!c->Engaged ()) c->settings.accel = std::max (c->settings.accel * 0.1, 0.01 * G0); break;
	case 6: if (!c->Engaged ()) vessel->SetRelDrive ((manualRev ? -1.0 : 1.0) * manualG * G0, true); break;
	case 7: if (!c->Engaged ()) vessel->SetRelDrive (vessel->GetRelDrive ().accel, false); break;
	case 8: // ship-time warp on (at Orbiter's current warp) / off
		if (g_pOrbiter->ShipWarp () > 0.0) g_pOrbiter->SetShipWarp (0.0);
		else g_pOrbiter->SetShipWarp (std::max (1.0, td.Warp ()));
		break;
	}
	Refresh ();
}

bool Instrument_RelTravel::KeyBuffered (DWORD key)
{
	switch (key) {
	case OAPI_KEY_P: Action (0); return true;
	case OAPI_KEY_T: Action (1); return true;
	case OAPI_KEY_E: Action (2); return true;
	case OAPI_KEY_A: Action (3); return true;
	case OAPI_KEY_U: Action (4); return true;
	case OAPI_KEY_D: Action (5); return true;
	case OAPI_KEY_M: Action (vessel->GetRelDrive ().on ? 7 : 6); return true;
	case OAPI_KEY_W: Action (8); return true;
	}
	return false;
}

bool Instrument_RelTravel::ProcessButton (int bt, int event)
{
	static const DWORD btkey[8] = { OAPI_KEY_P, OAPI_KEY_T, OAPI_KEY_E, OAPI_KEY_A, OAPI_KEY_U, OAPI_KEY_D, OAPI_KEY_M, OAPI_KEY_W };
	if (event & PANEL_MOUSE_LBDOWN && bt >= 0 && bt < 8) return KeyBuffered (btkey[bt]);
	return false;
}

const char *Instrument_RelTravel::BtnLabel (int bt) const
{
	static const char *label[8] = { "PG", "TGT", "ENG", "ARR", "AC+", "AC-", "DRV", "SWP" };
	return (bt >= 0 && bt < 8) ? label[bt] : 0;
}

int Instrument_RelTravel::BtnMenu (const MFDBUTTONMENU **menu) const
{
	static const MFDBUTTONMENU mnu[8] = {
		{ "Next page", 0, 'P' },
		{ "Next target", 0, 'T' },
		{ "Engage/disengage", "the autopilot", 'E' },
		{ "Arrival: rest,", "orbit, flyby", 'A' },
		{ "Acceleration x10", 0, 'U' },
		{ "Acceleration /10", 0, 'D' },
		{ "Drive by hand", "on/off", 'M' },
		{ "Ship-time warp", "on/off", 'W' }
	};
	if (menu) *menu = mnu;
	return 8;
}

bool Instrument_RelTravel::ReadParams (std::ifstream &ifs)
{
	char cbuf[256], *pc;
	if (!FindScnHeader (ifs)) return false;
	for (;;) {
		if (!ifs.getline (cbuf, 256)) return false;
		pc = trim_string (cbuf);
		if (!_strnicmp (pc, "END_MFD", 7)) break;
		if (!_strnicmp (pc, "PAGE", 4)) page = std::clamp (atoi (pc + 4), 0, NPAGE - 1);
		else if (!_strnicmp (pc, "EXHAUST", 7)) exhaust = std::clamp (atof (pc + 7), 1e-5, 1.0);
	}
	return true;
}

void Instrument_RelTravel::WriteParams (std::ostream &ofs) const
{
	// (the trip itself is the vessel's: RELTRIP)
	ofs << "  TYPE RelTravel" << endl;
	ofs << "  PAGE " << page << endl;
	ofs << "  EXHAUST " << exhaust << endl;
}
