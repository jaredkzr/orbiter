// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "DlgLaunch.h"
#include "LaunchSpawn.h"
#include "DlgMgr.h"
#include "ShipList.h"
#include "Orbiter.h"
#include "Config.h"
#include "Psys.h"
#include "Planet.h"
#include "Base.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cmath>

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;

namespace {

	bool Contains (const std::string &s, const std::string &lowerNeedle)
	{
		if (lowerNeedle.empty ()) return true;
		std::string h (s);
		for (auto &c : h) c = (char)tolower ((unsigned char)c);
		return h.find (lowerNeedle) != std::string::npos;
	}

	/// the focus vessel's place on body pl ([rad]); false: elsewhere
	bool FocusOn (const Planet *pl, double &lng, double &lat)
	{
		if (!g_focusobj) return false;
		const SurfParam *sp = g_focusobj->GetSurfParam ();
		if (!sp || sp->ref != pl) return false;
		lng = sp->lng, lat = sp->lat;
		return true;
	}

	/// a site's state as its row shows it ("free", "taken by X", "too small", "no ...")
	std::string SiteState (const std::string &refusal)
	{
		if (refusal.empty ()) return "free";
		size_t t = refusal.find ("taken by ");
		if (t != std::string::npos) return refusal.substr (t);
		if (refusal.find ("too big") != std::string::npos) return "too small";
		return refusal;
	}

}

DlgLaunch::DlgLaunch (): ImGuiDialog (ICON_LC_ROCKET "  Launch a ship", {820, 760})
{
}

Planet *DlgLaunch::BodyOf (const std::string &n) const
{
	return n.empty () ? nullptr : g_psys->GetPlanet (n.c_str ());
}

void DlgLaunch::Preset (const Base *b)
{
	if (!b) return;
	mode = 0;
	body = b->RefPlanet ()->Name ();
	base = b->Name ();
	site = -1;
	presetShow = true;
	err.clear ();
}

void DlgLaunch::Display ()
{
	if (!active) return;
	ImGui::SetNextWindowSizeConstraints (ImVec2 (ui::Px (640), ui::Px (640)), ImVec2 (FLT_MAX, FLT_MAX));
	ImGuiDialog::Display ();
}

void DlgLaunch::OnDraw ()
{
	ImVec2 wp = ImGui::GetWindowPos ();
	uianchor::Set ("launch.window", wp.x + ui::Px (40), wp.y + ui::Px (10));
	if (!classesRead) {
		std::string cfg (g_pOrbiter->Cfg ()->CfgDirPrm.ConfigDir);
		std::replace (cfg.begin (), cfg.end (), '\\', '/');
		if (!cfg.empty () && cfg.back () == '/') cfg.pop_back ();
		classes = vesselclasses::List (cfg);
		if (!g_pOrbiter->Developer ()) { // [start] (players: the prebuilt ships and add-ons', by their names)
			std::vector<vesselclasses::Class> l;
			for (const shiplist::Ship &s : shiplist::Load (cfg)) {
				vesselclasses::Class c;
				c.name = s.cls, c.label = s.title, c.description = s.line;
				l.push_back (c);
			}
			classes.swap (l);
		}
		classesRead = true;
		// (the focus vessel's class first chosen, else the delta-glider's)
		std::string want = g_focusobj && g_focusobj->ClassName () ? g_focusobj->ClassName () : "DeltaGlider";
		for (const auto &c : classes) if (vesselclasses::Same (c.name, want)) cls = c.name;
		if (cls.empty () && !classes.empty ()) cls = classes[0].name;
	}

	// the choices scroll; the launch button and its refusal stay at the bottom
	float footer = ImGui::GetFrameHeight () * 1.25f + ImGui::GetStyle ().ItemSpacing.y * 3 + ui::Px (4)
		+ ImGui::GetTextLineHeightWithSpacing () * 2; // (room for a refusal kept: the button does not jump)
	ImGui::BeginChild ("##lbody", ImVec2 (0, -footer));
	// the mode: on a base, into orbit
	if (ui::NavTab ("On a base", mode == 0)) mode = 0, err.clear ();
	uianchor::SetItem ("launch.mode.base");
	ImGui::SameLine (0, ui::Px (16));
	if (ui::NavTab ("Into orbit", mode == 1)) mode = 1, err.clear ();
	uianchor::SetItem ("launch.mode.orbit");
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));

	// where (left), the ship (right)
	float gap = ui::Px (16), colw = (ImGui::GetContentRegionAvail ().x - gap) * 0.5f;
	ImGui::BeginChild ("##lwhere", ImVec2 (colw, 0));
	if (mode == 0) DrawBase ();
	else DrawOrbit ();
	ImGui::EndChild ();
	ImGui::SameLine (0, gap);
	ImGui::BeginChild ("##lship", ImVec2 (0, 0));
	DrawShip ();
	ImGui::EndChild ();
	ImGui::EndChild ();

	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	bool ready = !cls.empty () && (mode == 1 || (!base.empty () && site >= 0));
	ImGui::BeginDisabled (!ready);
	if (ui::PrimaryButton (ICON_LC_ROCKET "  Launch", ImVec2 (-FLT_MIN, ImGui::GetFrameHeight () * 1.25f))) {
		const Planet *pl = mode == 0 ? BodyOf (body) : nullptr;
		const Base *b = pl && !base.empty () ? pl->GetBase (base.c_str ()) : nullptr;
		double lng = 0, lat = 0;
		if (b) b->EquPos (lng, lat);
		g_pOrbiter->WhenGround (b ? pl : nullptr, lng, lat, [] { if (DlgLaunch *d = g_pOrbiter->DlgMgr ()->EntryExists<DlgLaunch> (); d && d->IsActive ()) d->Launch (); }); // (its city's map read first)
	}
	ImGui::EndDisabled ();
	if (ImGui::IsItemVisible ()) uianchor::SetItem ("launch.go"); // (scrolled away: none)
	if (!ready && ImGui::IsItemHovered (ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip (cls.empty () ? "Choose a vessel class" : "Choose a base and a pad or runway");
	if (!err.empty ()) {
		ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (ui::WARNING));
		ImGui::PushTextWrapPos (0.0f);
		std::string e = err;
		e[0] = (char)toupper ((unsigned char)e[0]);
		ImGui::TextUnformatted (e.c_str ());
		ImGui::PopTextWrapPos ();
		ImGui::PopStyleColor ();
	}
}

void DlgLaunch::DrawBase ()
{
	// the body: those with a surface and bases, the focus's first
	Planet *pl = BodyOf (body);
	if (!pl || !pl->nBase ()) {
		pl = nullptr;
		if (g_focusobj) {
			const SurfParam *sp = g_focusobj->GetSurfParam ();
			if (sp && sp->ref && sp->ref->Type () == OBJTP_PLANET && ((Planet*)sp->ref)->nBase ()) pl = (Planet*)sp->ref;
		}
		for (size_t i = 0; !pl && i < g_psys->nPlanet (); i++) {
			Planet *p = g_psys->GetPlanet ((int)i);
			if (p->HasGround () && p->nBase ()) pl = p;
		}
		body = pl ? pl->Name () : "";
		base.clear (), site = -1;
	}
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (ImGui::BeginCombo ("##lbody", pl ? pl->Name () : "(no bases)")) {
		for (size_t i = 0; i < g_psys->nPlanet (); i++) {
			Planet *p = g_psys->GetPlanet ((int)i);
			if (!p->HasGround () || !p->nBase ()) continue;
			if (ImGui::Selectable (p->Name (), p == pl) && p != pl) body = p->Name (), base.clear (), site = -1, err.clear ();
		}
		ImGui::EndCombo ();
	}
	uianchor::SetItem ("launch.body");
	if (!pl) return;

	// its bases, nearest the focus vessel first
	std::vector<std::pair<double, const Base*>> near;
	double flng = 0, flat = 0;
	bool here = FocusOn (pl, flng, flat);
	for (DWORD i = 0; i < pl->nBase (); i++) {
		const Base *b = pl->GetBase (i);
		double lng, lat, d = 0;
		b->EquPos (lng, lat);
		if (here) d = acos (std::clamp (sin (lat) * sin (flat) + cos (lat) * cos (flat) * cos (lng - flng), -1.0, 1.0)) * pl->Size ();
		near.push_back ({ d, b });
	}
	if (here) std::stable_sort (near.begin (), near.end (), [](const auto &a, const auto &b) { return a.first < b.first; });
	float hdr = ImGui::GetTextLineHeightWithSpacing () + ui::Px (14); // (a section header)
	float lists = std::max (ui::Px (160), ImGui::GetContentRegionAvail ().y - 2 * hdr - ImGui::GetStyle ().ItemSpacing.y * 2);
	ui::SectionHeader ("Base");
	if (ui::BeginPanel ("##lbases", ImVec2 (0, std::max (lists * 0.5f, ui::Px (200))), 0.6f, 0, true)) {
		for (size_t i = 0; i < near.size (); i++) {
			const Base *b = near[i].second;
			char id[32], detail[32] = "";
			snprintf (id, sizeof (id), "##lbase%d", (int)i);
			if (here) snprintf (detail, sizeof (detail), "%.0f km", near[i].first * 1e-3);
			bool chosen = base == b->Name ();
			if (ui::ListRow (id, ICON_LC_MAP_PIN, b->Name (), detail, chosen) && !chosen)
				base = b->Name (), site = -1, presetShow = false, err.clear ();
			if (chosen && presetShow) ImGui::SetScrollHereY (0.5f); // (a base chosen from the map: in sight)
			if (ImGui::IsItemVisible ()) {
				uianchor::SetItem (("launch.base" + std::to_string (i)).c_str ());
				if (chosen) uianchor::SetItem ("launch.base.selected");
			}
		}
	}
	ui::EndPanel ();
	const Base *b = base.empty () ? nullptr : pl->GetBase (base.c_str ());
	if (!b) { base.clear (), site = -1; return; }

	// its pads and runway starts, as they are for the class
	ui::SectionHeader ("Pad or runway");
	int n = (int)b->nPad () + 2 * (int)b->nRwy ();
	if (site >= n) site = -1;
	if (ui::BeginPanel ("##lsites", ImVec2 (0, std::max (ui::Px (90), ImGui::GetContentRegionAvail ().y)), 0.6f, 0, true)) {
		if (!n) ui::TextDim ("%s has no pads or runways", b->Name ());
		for (int i = 0; i < n; i++) {
			char id[32], label[48];
			std::string state;
			const char *icon;
			snprintf (id, sizeof (id), "##lsite%d", i);
			if (i < (int)b->nPad ()) {
				snprintf (label, sizeof (label), "Pad %d", i + 1);
				state = SiteState (launch::PadRefusal (pl, base, i, cls));
				icon = ICON_LC_CIRCLE_DOT;
			} else {
				int r = (i - (int)b->nPad ()) / 2, e = (i - (int)b->nPad ()) % 2;
				snprintf (label, sizeof (label), "Runway %d, end %c", r + 1, e ? 'B' : 'A');
				state = SiteState (launch::RunwayRefusal (pl, base, r, e, cls));
				icon = ICON_LC_PLANE_TAKEOFF;
			}
			bool free = state == "free";
			if (presetShow && site < 0 && free) site = i; // (the preset base's first free pad or runway end)
			if (ui::ListRow (id, icon, label, state.c_str (), site == i, nullptr, free ? ui::ACCENT : ui::TEXT_FAINT)) site = i, err.clear ();
			if (ImGui::IsItemVisible ()) uianchor::SetItem (("launch.site" + std::to_string (i)).c_str ());
		}
		presetShow = false;
	}
	ui::EndPanel ();
}

void DlgLaunch::DrawOrbit ()
{
	// the body: any planet or moon, the focus's first chosen
	Planet *pl = BodyOf (orbitBody);
	if (!pl) {
		if (g_focusobj && g_focusobj->ElRef () && g_focusobj->ElRef ()->Type () == OBJTP_PLANET) pl = (Planet*)g_focusobj->ElRef ();
		if (!pl && g_psys->nPlanet ()) pl = g_psys->GetPlanet (0);
		orbitBody = pl ? pl->Name () : "";
	}
	ImGui::SetNextItemWidth (-FLT_MIN);
	if (ImGui::BeginCombo ("##lobody", pl ? pl->Name () : "")) {
		for (size_t i = 0; i < g_psys->nPlanet (); i++) {
			Planet *p = g_psys->GetPlanet ((int)i);
			if (ImGui::Selectable (p->Name (), p == pl)) orbitBody = p->Name (), err.clear ();
		}
		ImGui::EndCombo ();
	}
	uianchor::SetItem ("launch.obody");

	ui::SectionHeader ("Orbit");
	static const char *by[] = { "Altitude", "Apoapsis / periapsis" };
	ui::Segmented ("##lby", by, 2, &orbitBy);
	float lw = ui::Px (130);
	auto field = [&](const char *label, const char *id, const char *anchor, double *v, const char *fmt) {
		ImGui::AlignTextToFramePadding ();
		ImGui::TextUnformatted (label);
		ImGui::SameLine (lw);
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ImGui::InputDouble (id, v, 0, 0, fmt)) err.clear ();
		uianchor::SetItem (anchor);
	};
	if (orbitBy == 0) field ("Altitude", "##lalt", "launch.alt", &alt, "%.1f km");
	else {
		field ("Apoapsis", "##lap", "launch.ap", &ap, "%.1f km");
		field ("Periapsis", "##lpe", "launch.pe", &pe, "%.1f km");
	}
	field ("Inclination", "##linc", "launch.inc", &inc, "%.2f\xC2\xB0");
	field ("Ascending node", "##llan", "launch.lan", &lan, "%.2f\xC2\xB0");
}

void DlgLaunch::DrawShip ()
{
	ui::SectionHeader ("Ship");
	ui::SearchField ("##lfilter", "Search classes", filter, sizeof (filter));
	uianchor::SetItem ("launch.filter");
	std::string flt (filter);
	for (auto &c : flt) c = (char)tolower ((unsigned char)c);
	while (!flt.empty () && flt.back () == ' ') flt.pop_back ();
	float nameRow = ImGui::GetFrameHeightWithSpacing () + ImGui::GetStyle ().ItemSpacing.y;
	if (ui::BeginPanel ("##lclasses", ImVec2 (0, std::max (ui::Px (90), ImGui::GetContentRegionAvail ().y - nameRow)), 0.6f, 0, true)) {
		int k = 0;
		for (size_t i = 0; i < classes.size (); i++) {
			const vesselclasses::Class &c = classes[i];
			if (!Contains (c.name, flt) && !Contains (c.label, flt)) continue;
			char id[32];
			snprintf (id, sizeof (id), "##lclass%d", (int)i);
			if (ui::ListRow (id, c.def ? ICON_LC_ROCKET : ICON_LC_BOX, c.label.c_str (), c.staged ? "staged" : "", cls == c.name)) cls = c.name, err.clear ();
			if (!c.description.empty () && ImGui::IsItemHovered (ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip ("%s", c.description.c_str ());
			if (ImGui::IsItemVisible ()) uianchor::SetItem (("launch.class" + std::to_string (k)).c_str ());
			k++;
		}
		if (!k) ui::TextDim (classes.empty () ? "No vessel classes were found" : "No classes match the search");
	}
	ui::EndPanel ();
	ImGui::AlignTextToFramePadding ();
	ImGui::TextUnformatted ("Name");
	ImGui::SameLine (0, ui::Px (10));
	ImGui::SetNextItemWidth (-FLT_MIN);
	ImGui::InputTextWithHint ("##lname", "automatic", name, sizeof (name));
	uianchor::SetItem ("launch.name");
}

void DlgLaunch::Launch ()
{
	launch::Result r;
	if (mode == 0) {
		Planet *pl = BodyOf (body);
		const Base *b = pl && !base.empty () ? pl->GetBase (base.c_str ()) : nullptr;
		if (!b || site < 0) { err = "choose a base and a pad or runway"; return; }
		if (site < (int)b->nPad ()) r = launch::OnPad (pl, base, site, cls, name);
		else r = launch::OnRunway (pl, base, (site - (int)b->nPad ()) / 2, (site - (int)b->nPad ()) % 2, cls, name);
	} else {
		launch::OrbitRequest q;
		q.apPe = true;
		q.apKm = orbitBy == 0 ? alt : ap, q.peKm = orbitBy == 0 ? alt : pe;
		q.incDeg = inc, q.lanDeg = lan;
		r = launch::ToOrbit (BodyOf (orbitBody), q, cls, name);
	}
	if (!r.v) {
		err = r.err.empty () ? "the ship could not be made" : r.err;
		LOGOUT ("Launch: refused: %s", err.c_str ());
		return;
	}
	err.clear ();
	name[0] = '\0';
	site = -1;
	active = false; // (launched: out of the way)
}
