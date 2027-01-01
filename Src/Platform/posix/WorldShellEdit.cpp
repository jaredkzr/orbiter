// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [edit] The map's card for changing a ship (WorldShell.h, ShipEdit.h)

#include "WorldShell.h"
#include "Orbiter.h"
#include "Camera.h"
#include "Psys.h"
#include "Planet.h"
#include "Base.h"
#include "Vessel.h"
#include "Cities.h"
#include "Log.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

using playerui::Big;
using playerui::Capital;
using playerui::Title;
using playerui::Wrapped;

extern Vessel *g_focusobj;
extern PlanetarySystem *g_psys;

namespace {
const float LABEL = 162; // (where the fields begin [px])
double Tidy (double x) { return std::fabs (x) < 5e-7 ? 0.0 : x; } // (no "-0.0")
}

// ---- in and out -----------------------------------------------------------

void WorldShell::SeeShip (const Vessel *v)
{
	const SurfParam *sp = v->GetSurfParam ();
	if (v->GetStatus () == FLIGHTSTATUS_LANDED && sp && sp->ref && sp->ref->Type () == OBJTP_PLANET && Remote (sp->ref).empty ()) {
		far.clear ();
		body = sp->ref->Name ();
		if (const Base *b = BaseOf (v)) ShowBase (b);
		else ShowPlace (sp->lng, sp->lat);
		site = Site ();
		pivLng = sp->lng, pivLat = sp->lat, tgdist = 200.0;
		return;
	}
	const CelestialBody *r = BodyOf (v);
	if (!r || r->Type () != OBJTP_PLANET) { ShowFar (v); return; }
	if (ground || body != r->Name ()) ShowBody ((const Planet*)r, true);
	TurnTo (v);
}

/// the globe turned to a ship
void WorldShell::TurnTo (const Vessel *v)
{
	const Planet *pl = Body ();
	if (!pl || ground) return;
	const Vector u ((v->GPos () - pl->GPos ()).unit ());
	tphi = atan2 (u.x, -u.z), ttheta = asin (std::clamp (-u.y, -1.0, 1.0));
}

void WorldShell::BeginEdit (const Vessel *v)
{
	RunTime (false);
	edit.ship = ship = v->Name ();
	edit.tab = 0, edit.to = v->GetStatus () == FLIGHTSTATUS_LANDED ? edit.PLACE : edit.ORBIT;
	edit.mate.clear (), edit.port = edit.theirs = -1;
	edit.asked = false, edit.fresh = true, edit.sliding = -1;
	site = Site ();
	error.clear ();
	card = EDIT;
}

void WorldShell::EndEdit ()
{
	ship = edit.ship;
	edit.ship.clear ();
	site = Site ();
	error.clear ();
	card = SHIP;
}

// ---- the changes ----------------------------------------------------------

bool WorldShell::BeforeEdit (const Vessel *v, shipedit::Before::What what, const Vessel *mate)
{
	if (!editSaved && orbiter->SaveWorld ("change").empty ()) {
		error = "Couldn't save world: " + orbiter->World ().SaveError ();
		return false;
	}
	editSaved = true;
	undo.push_back (shipedit::Keep (v, what, mate));
	return true;
}

void WorldShell::Edited (const std::string &err)
{
	if (!err.empty ()) {
		error = Capital (err);
		if (!undo.empty ()) undo.pop_back ();
		return;
	}
	error.clear ();
	edit.fresh = true;
	orbiter->World ().SetChanged ();
	if (!undo.empty () && undo.back ().what != shipedit::Before::FUEL) settle = std::max (settle, 5);
}

void WorldShell::MoveHere ()
{
	Vessel *v = g_psys->GetVessel (edit.ship.c_str ());
	Planet *pl = Body ();
	Vessel *mate = edit.to == edit.SHIP ? g_psys->GetVessel (edit.mate.c_str ()) : nullptr;
	if (!v || (!pl && edit.to != edit.SHIP) || !BeforeEdit (v, shipedit::Before::MOVE, edit.how ? mate : nullptr)) return;
	cities::RestFar (0.6); // (as when one is put: this frame and the next few are long)
	std::string err;
	if (edit.to == edit.SHIP) {
		static const shipedit::Side air[] = { shipedit::AHEAD, shipedit::BEHIND, shipedit::ABOVE, shipedit::BELOW }, land[] = { shipedit::AHEAD, shipedit::BEHIND, shipedit::LEFT, shipedit::RIGHT };
		if (!mate) err = "no ship selected";
		else if (edit.how) err = shipedit::ToDock (v, mate, edit.port, edit.theirs);
		else err = shipedit::Beside (v, mate, (mate->GetStatus () == FLIGHTSTATUS_LANDED ? land : air)[edit.side], edit.gap);
	} else if (edit.to == edit.ORBIT) err = shipedit::ToOrbit (v, pl, edit.orbit);
	else if (edit.to == edit.EXACT) err = shipedit::ToState (v, pl, (shipedit::Frame)edit.frame, edit.pos * 1e3, edit.vel);
	else switch (site.kind) {
	case Site::PAD: err = shipedit::ToPad (v, pl, base, site.index); break;
	case Site::RUNWAY: err = shipedit::ToRunway (v, pl, base, site.index, site.end); break;
	case Site::GROUND: err = shipedit::ToGround (v, pl, site.lng, site.lat, az + Pi); break;
	default: err = "no location selected"; break;
	}
	Edited (err);
	if (!err.empty ()) return;
	if (camShip == edit.ship) camShip.clear (); // (the view it was left with was of the old place)
	if (edit.to == edit.SHIP) SeeShip (v);
	else if (edit.to) {
		if (ground) ToGlobe (), card = EDIT;
		TurnTo (v);
	}
	site = Site ();
}

void WorldShell::Undo ()
{
	if (undo.empty ()) return;
	const shipedit::Before b = undo.back ();
	const std::string err = shipedit::Restore (b);
	if (!err.empty ()) { error = Capital (err); return; }
	undo.pop_back ();
	error.clear ();
	edit.fresh = true;
	orbiter->World ().SetChanged ();
	if (b.what != shipedit::Before::FUEL) settle = std::max (settle, 5);
	const Vessel *v = g_psys->GetVessel (b.ship.c_str ());
	if (b.what == shipedit::Before::MOVE) {
		if (camShip == b.ship) camShip.clear ();
		SeeShip (v);
	}
	edit.ship = ship = b.ship, card = EDIT;
	site = Site ();
}

void WorldShell::Remove ()
{
	Vessel *v = g_psys->GetVessel (edit.ship.c_str ());
	if (!v) return;
	if (const std::string no = shipedit::Held (v); !no.empty ()) { error = Capital (no); return; }
	// what it carries goes with it
	std::vector<Vessel*> gone { v };
	for (size_t i = 0; i < gone.size (); i++)
		for (DWORD j = 0; j < gone[i]->nAttachChild (); j++)
			if (const Vessel *c = gone[i]->AttachChild (j)) gone.push_back (const_cast<Vessel*> (c));
	Vessel *next = nullptr; // (the ship the player has then: theirs, or the nearest left)
	double best = 1e300;
	for (Vessel *o : Ships ()) {
		if (std::find (gone.begin (), gone.end (), o) != gone.end ()) continue;
		const double d = o == g_focusobj ? -1.0 : o->GPos ().dist (v->GPos ());
		if (d < best) best = d, next = o;
	}
	if (!next) { error = "The last ship can't be removed"; return; }
	if (!BeforeEdit (v, shipedit::Before::MOVE)) return;
	v->Undock (ALLDOCKS, nullptr, 0.0);
	if (next != g_focusobj) orbiter->SetFocusObject (next, false), camShip.clear ();
	for (Vessel *o : gone) {
		LOGOUT ("Edit: %s removed", o->Name ());
		undo.erase (std::remove_if (undo.begin (), undo.end (), [&](const shipedit::Before &b) { return b.ship == o->Name (); }), undo.end ());
		o->RequestDestruct ();
	}
	orbiter->World ().SetChanged ();
	settle = std::max (settle, 5);
	Tell (edit.ship + " removed");
	edit.ship.clear (), ship.clear (), error.clear ();
	card = CONTINUE;
}

// ---- the card -------------------------------------------------------------

bool WorldShell::EditField (const char *label, const char *id, const char *anchor, double *v, const char *fmt, double lo, double hi)
{
	if (label) {
		ImGui::AlignTextToFramePadding ();
		ImGui::TextUnformatted (label);
		ImGui::SameLine (ui::Px (LABEL));
		ImGui::SetNextItemWidth (-FLT_MIN);
	}
	if (ImGui::InputDouble (id, v, 0, 0, fmt)) error.clear ();
	const bool done = ImGui::IsItemDeactivatedAfterEdit ();
	uianchor::SetItem (anchor);
	if (done) *v = std::isfinite (*v) ? std::clamp (*v, lo, hi) : 0.0; // (once typed: not while)
	return done;
}

void WorldShell::DrawEdit ()
{
	Vessel *v = g_psys->GetVessel (edit.ship.c_str ());
	if (!v || v->Destroyed () || v->KillPending ()) { edit.ship.clear (), ship.clear (), card = CONTINUE; ImGui::Dummy (ImVec2 (0, 1)); return; }
	Title (v->Name ());
	ui::TextDim ("%s", Where (v).c_str ());
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	const Planet *pl = Body ();
	if (edit.fresh || edit.body != body) {
		edit.fresh = false, edit.body = body;
		if (const CelestialBody *b = TurnBody (v)) {
			const shipedit::Attitude a = shipedit::AttitudeOf (v, b);
			edit.att.heading = Tidy (a.heading * DEG), edit.att.pitch = Tidy (a.pitch * DEG), edit.att.bank = Tidy (a.bank * DEG);
		}
		edit.spin = shipedit::SpinOf (v) * DEG;
		for (double &x : edit.spin.data) x = Tidy (x);
		if (pl) {
			if (!shipedit::OrbitOf (v, pl, edit.orbit)) {
				edit.orbit = launch::OrbitRequest ();
				edit.orbit.apPe = true;
				edit.orbit.apKm = edit.orbit.peKm = body == "Earth" ? 300.0 : pl->HasAtmosphere () ? std::max (100.0, std::ceil (pl->AtmAltLimit () * 1.5e-4) * 10.0) : 100.0;
			}
			ReadState (v, pl);
		}
	}
	static const char *const tabs[] = { "Position", "Attitude", "Fuel" }, *const anchors[] = { "shell.edit.move", "shell.edit.turn", "shell.edit.fuel" };
	ImVec2 p = ImGui::GetCursorScreenPos ();
	const float w = ImGui::GetContentRegionAvail ().x, h = ImGui::GetFrameHeight ();
	if (ui::Segmented ("##edittab", tabs, 3, &edit.tab)) error.clear (), edit.fresh = true;
	for (int i = 0; i < 3; i++) uianchor::Set (anchors[i], p.x + w * (i + 0.5f) / 3, p.y + h * 0.5f);
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	if (edit.tab == 0) DrawMove (v);
	else if (edit.tab == 1) DrawTurn (v);
	else DrawFuel (v);
	if (!error.empty ()) Wrapped (error, ui::WARNING), uianchor::SetItem ("shell.edit.error");

	ImGui::Dummy (ImVec2 (0, ui::Px (10)));
	const float gap = ui::Px (8), bw = (w - 2 * gap) / 3, bh = ImGui::GetFrameHeight () * 1.35f;
	if (edit.asked) {
		Wrapped ("Remove " + edit.ship + (v->nAttachChild () && [&] { for (DWORD j = 0; j < v->nAttachChild (); j++) if (v->AttachChild (j)) return true; return false; } () ? " and its payload?" : "?"), ui::TEXT);
		if (ui::PrimaryButton ("Cancel", ImVec2 ((w - gap) / 2, bh))) edit.asked = false;
		uianchor::SetItem ("shell.edit.keep");
		ImGui::SameLine (0, gap);
		if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove", ImVec2 ((w - gap) / 2, bh))) edit.asked = false, Remove ();
		uianchor::SetItem ("shell.edit.remove.yes");
		return;
	}
	ImGui::BeginDisabled (undo.empty ());
	if (ui::SecondaryButton (ICON_LC_UNDO_2 "  Undo", ImVec2 (bw, bh))) Undo ();
	ImGui::EndDisabled ();
	uianchor::SetItem ("shell.edit.undo");
	ImGui::SameLine (0, gap);
	if (ui::SecondaryButton (ICON_LC_TRASH_2 "  Remove", ImVec2 (bw, bh))) edit.asked = true, error.clear ();
	uianchor::SetItem ("shell.edit.remove");
	ImGui::SameLine (0, gap);
	if (ui::SecondaryButton (ICON_LC_CHECK "  Done", ImVec2 (bw, bh)) && !edit.ship.empty ()) EndEdit ();
	uianchor::SetItem ("shell.edit.done");
}

void WorldShell::ReadState (const Vessel *v, const Planet *pl)
{
	shipedit::StateOf (v, pl, (shipedit::Frame)edit.frame, edit.pos, edit.vel);
	edit.pos /= 1e3;
	for (double &x : edit.pos.data) x = Tidy (x);
	for (double &x : edit.vel.data) x = Tidy (x);
}

void WorldShell::DrawMove (Vessel *v)
{
	static const char *const to[] = { "Surface", "Orbit", "Ship", "State vector" }, *const anchors[] = { "shell.edit.place", "shell.edit.orbit", "shell.edit.ship", "shell.edit.exact" };
	const ImVec2 p = ImGui::GetCursorScreenPos ();
	const float w = ImGui::GetContentRegionAvail ().x, h = ImGui::GetFrameHeight ();
	if (ui::Segmented ("##editto", to, 4, &edit.to)) error.clear (), edit.fresh = true;
	for (int i = 0; i < 4; i++) uianchor::Set (anchors[i], p.x + w * (i + 0.5f) / 4, p.y + h * 0.5f);
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	const Planet *pl = Body ();
	bool ok = pl != nullptr;
	if (edit.to == 0) {
		ok = false;
		if (site.kind == Site::NONE) {
			ui::TextDim (pl ? "Select a location on the map" : "Select a planet or moon");
			if (pl && !ground) ImGui::Dummy (ImVec2 (0, ui::Px (4))), DrawBases (ui::Px (230));
		} else {
			const shiplist::Ship *k = v->ClassName () ? shiplist::Find (ships, v->ClassName ()) : nullptr;
			const int need = site.kind == Site::PAD ? shiplist::PAD : site.kind == Site::RUNWAY ? shiplist::RUNWAY : shiplist::GROUND;
			const std::string no = !k || !(k->where & need) ? "not suitable for this ship" : SiteRefusal (site, v->ClassName (), v);
			ImGui::TextUnformatted (SiteName (site).c_str ());
			ui::TextDim ("%s", site.kind == Site::GROUND ? playerui::Coord (site.lng, site.lat).c_str () : base.c_str ());
			if (!no.empty ()) Wrapped (Capital (no), ui::WARNING);
			ok = no.empty ();
		}
	} else if (edit.to == edit.SHIP) {
		ok = DrawByShip (v); // (also where no planet is: by a star, in deep space)
	} else if (!pl) {
		ui::TextDim ("Select a planet or moon");
	} else if (edit.to == edit.ORBIT) {
		launch::OrbitRequest &q = edit.orbit;
		ui::SectionHeader ((body + " orbit").c_str ());
		EditField ("Apoapsis", "##eap", "shell.edit.ap", &q.apKm, "%.3f km", 0.0, 1e12);
		EditField ("Periapsis", "##epe", "shell.edit.pe", &q.peKm, "%.3f km", 0.0, 1e12);
		EditField ("Inclination", "##einc", "shell.edit.inc", &q.incDeg, "%.3f\xC2\xB0", 0.0, 180.0);
		if (edit.more) {
			EditField ("Ascending node", "##elan", "shell.edit.lan", &q.lanDeg, "%.3f\xC2\xB0", -360.0, 360.0);
			EditField ("Argument of periapsis", "##earg", "shell.edit.argp", &q.argpDeg, "%.3f\xC2\xB0", -360.0, 360.0);
			EditField ("True anomaly", "##eta", "shell.edit.anom", &q.anomDeg, "%.3f\xC2\xB0", -360.0, 360.0);
		} else {
			if (ui::SecondaryButton ("More", ImVec2 (ui::Px (90), 0))) edit.more = true;
			uianchor::SetItem ("shell.edit.more");
		}
	} else {
		static const char *const frames[] = { "Ecliptic", "Equatorial", "Surface" }, *const fa[] = { "shell.edit.ecliptic", "shell.edit.equator", "shell.edit.ground" };
		ui::SectionHeader (("Relative to " + body).c_str ());
		const ImVec2 o = ImGui::GetCursorScreenPos ();
		if (ui::Segmented ("##editframe", frames, 3, &edit.frame) && pl) ReadState (v, pl), error.clear ();
		for (int i = 0; i < 3; i++) uianchor::Set (fa[i], o.x + w * (i + 0.5f) / 3, o.y + h * 0.5f);
		ImGui::Dummy (ImVec2 (0, ui::Px (2)));
		EditField ("Position x", "##epx", "shell.edit.px", &edit.pos.x, "%.6f km");
		EditField ("y", "##epy", "shell.edit.py", &edit.pos.y, "%.6f km");
		EditField ("z", "##epz", "shell.edit.pz", &edit.pos.z, "%.6f km");
		EditField ("Velocity x", "##evx", "shell.edit.vx", &edit.vel.x, "%.4f m/s");
		EditField ("y", "##evy", "shell.edit.vy", &edit.vel.y, "%.4f m/s");
		EditField ("z", "##evz", "shell.edit.vz", &edit.vel.z, "%.4f m/s");
	}
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	ImGui::BeginDisabled (!ok);
	const bool go = Big (edit.to == edit.SHIP && edit.how ? ICON_LC_LINK "   Dock" : ICON_LC_MOVE "   Move ship") || (primary && ok);
	ImGui::EndDisabled ();
	uianchor::SetItem ("shell.edit.go");
	if (!go) return;
	double lng = site.lng, lat = site.lat;
	if (const Base *b = edit.to == 0 && site.kind != Site::GROUND ? TheBase () : nullptr) b->EquPos (lng, lat);
	const Vessel *mate = edit.to == edit.SHIP ? g_psys->GetVessel (edit.mate.c_str ()) : nullptr;
	const SurfParam *sp = mate && mate->GetStatus () == FLIGHTSTATUS_LANDED ? mate->GetSurfParam () : nullptr;
	if (sp && sp->ref && sp->ref->Type () == OBJTP_PLANET) lng = sp->lng, lat = sp->lat, pl = (const Planet*)sp->ref;
	When (edit.to == 0 || sp ? pl : nullptr, lng, lat, [this, n = edit.ship, t = edit.to, s = site, b = base, bd = body] {
		if (n == edit.ship && t == edit.to && bd == body && b == base && s.kind == site.kind && s.index == site.index && s.end == site.end && s.lng == site.lng && s.lat == site.lat) MoveHere ();
	});
}

bool WorldShell::DrawByShip (Vessel *v)
{
	// the other ship: from the list, or clicked on the map (DrawRight)
	// (also those nobody flies but that can be docked to: the stations)
	std::vector<Vessel*> all;
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		Vessel *s = g_psys->GetVessel (i);
		if (s != v && !s->Destroyed () && !s->KillPending () && !s->isAttached () && (s->GetEnableFocus () || s->nDock ())) all.push_back (s);
	}
	if (all.empty ()) { ui::TextDim ("No other ships"); return false; }
	Vessel *o = g_psys->GetVessel (edit.mate.c_str ());
	if (std::find (all.begin (), all.end (), o) == all.end ()) o = nullptr, edit.mate.clear ();
	if (!o && all.size () == 1) o = all[0], edit.mate = o->Name ();
	const float row = ImGui::GetFrameHeightWithSpacing () * 1.15f;
	ImGui::BeginChild ("##editmates", ImVec2 (0, row * std::min<float> (all.size (), 5.5f)));
	for (Vessel *s : all) {
		if (ui::ListRow ((std::string ("##m") + s->Name ()).c_str (), ICON_LC_ROCKET, s->Name (), Where (s).c_str (), s == o)) o = s, edit.mate = s->Name (), edit.port = edit.theirs = -1, error.clear ();
		uianchor::SetItem (playerui::Anchor (std::string ("shell.edit.mate.") + s->Name ()).c_str ());
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
	if (!o) return false;
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	auto choice = [this] (const char *id, const char *const *labels, const char *const *anchors, int n, int *sel) {
		const ImVec2 p = ImGui::GetCursorScreenPos ();
		const float w = ImGui::GetContentRegionAvail ().x, h = ImGui::GetFrameHeight ();
		if (ui::Segmented (id, labels, n, sel)) error.clear ();
		for (int i = 0; i < n; i++) uianchor::Set (anchors[i], p.x + w * (i + 0.5f) / n, p.y + h * 0.5f);
		ImGui::Dummy (ImVec2 (0, ui::Px (2)));
	};
	static const char *const how[] = { "Beside", "Docked" }, *const ha[] = { "shell.edit.beside", "shell.edit.docked" };
	choice ("##edithow", how, ha, 2, &edit.how);
	const bool landed = o->GetStatus () == FLIGHTSTATUS_LANDED;
	if (!edit.how) {
		static const char *const air[] = { "Ahead", "Behind", "Above", "Below" }, *const land[] = { "Ahead", "Behind", "Left", "Right" };
		static const char *const sa[] = { "shell.edit.side.1", "shell.edit.side.2", "shell.edit.side.3", "shell.edit.side.4" };
		choice ("##editside", landed ? land : air, sa, 4, &edit.side);
		EditField ("Distance", "##egap", "shell.edit.gap", &edit.gap, "%.0f m", 1.0, 1e6);
		return true;
	}
	const std::vector<int> mine (shipedit::Ports (v, v)), theirs (shipedit::Ports (o, v));
	const std::string no = landed ? std::string (o->Name ()) + " is landed" : mine.empty () ? std::string (v->Name ()) + " has no docking port"
		: theirs.empty () ? std::string (o->Name ()) + " has no free docking port" : "";
	if (!no.empty ()) { Wrapped (no, ui::WARNING); uianchor::SetItem ("shell.edit.nodock"); return false; }
	auto port = [&](const char *label, const char *id, const char *anchor, const std::vector<int> &free, int &p) {
		if (std::find (free.begin (), free.end (), p) == free.end ()) p = free[0];
		if (free.size () < 2) return;
		ImGui::AlignTextToFramePadding ();
		ImGui::TextUnformatted (label);
		ImGui::SameLine (ui::Px (LABEL));
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ui::BeginCombo (id, ("Port " + std::to_string (p + 1)).c_str ())) {
			for (int f : free) {
				if (ImGui::Selectable (("Port " + std::to_string (f + 1)).c_str (), f == p)) p = f, error.clear ();
				uianchor::SetItem ((std::string (anchor) + "." + std::to_string (f + 1)).c_str ());
			}
			ImGui::EndCombo ();
		}
		uianchor::SetItem (anchor);
	};
	port (v->Name (), "##eport", "shell.edit.port", mine, edit.port);
	port (o->Name (), "##etheirs", "shell.edit.theirs", theirs, edit.theirs);
	return true;
}

/// what a ship's attitude is over: the planet shown, or the star it is by (none: in deep space)
const CelestialBody *WorldShell::TurnBody (const Vessel *v) const
{
	if (const Planet *pl = Body ()) return pl;
	return BodyOf (v);
}

void WorldShell::DrawTurn (Vessel *v)
{
	const CelestialBody *pl = TurnBody (v);
	if (!pl) { DrawSpin (v); return; }
	const bool landed = v->GetStatus () == FLIGHTSTATUS_LANDED;
	bool turn = EditField ("Heading", "##ehdg", "shell.edit.heading", &edit.att.heading, "%.1f\xC2\xB0", -360.0, 360.0);
	if (!landed) {
		turn |= EditField ("Pitch", "##epit", "shell.edit.pitch", &edit.att.pitch, "%.1f\xC2\xB0", -90.0, 90.0);
		turn |= EditField ("Bank", "##eban", "shell.edit.bank", &edit.att.bank, "%.1f\xC2\xB0", -180.0, 180.0);
	}
	if (turn && BeforeEdit (v, shipedit::Before::TURN)) {
		shipedit::Attitude a;
		a.heading = edit.att.heading * RAD, a.pitch = edit.att.pitch * RAD, a.bank = edit.att.bank * RAD;
		Edited (shipedit::Turn (v, pl, a));
	}
	if (landed) return;
	static const struct { const char *label, *anchor; shipedit::Way way; } ways[] = {
		{ "Prograde", "shell.edit.prograde", shipedit::PROGRADE }, { "Retrograde", "shell.edit.retrograde", shipedit::RETROGRADE },
		{ "Normal", "shell.edit.normal", shipedit::NORMAL }, { "Antinormal", "shell.edit.antinormal", shipedit::ANTINORMAL },
		{ "Outward", "shell.edit.outward", shipedit::OUTWARD }, { "Inward", "shell.edit.inward", shipedit::INWARD } };
	const float gap = ui::Px (8), bw = (ImGui::GetContentRegionAvail ().x - gap) / 2;
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	for (int i = 0; i < 6; i++) {
		if (i % 2) ImGui::SameLine (0, gap);
		if (ui::SecondaryButton (ways[i].label, ImVec2 (bw, 0)) && BeforeEdit (v, shipedit::Before::TURN)) Edited (shipedit::Face (v, pl, ways[i].way));
		uianchor::SetItem (ways[i].anchor);
	}
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	DrawSpin (v);
}

void WorldShell::DrawSpin (Vessel *v)
{
	const float bw = (ImGui::GetContentRegionAvail ().x - ui::Px (8)) / 2;
	ui::SectionHeader ("Rotation rate");
	bool spin = EditField ("Pitch up", "##esx", "shell.edit.spin.x", &edit.spin.x, "%.3f\xC2\xB0/s", -720.0, 720.0);
	spin |= EditField ("Yaw right", "##esy", "shell.edit.spin.y", &edit.spin.y, "%.3f\xC2\xB0/s", -720.0, 720.0);
	spin |= EditField ("Roll right", "##esz", "shell.edit.spin.z", &edit.spin.z, "%.3f\xC2\xB0/s", -720.0, 720.0);
	if (ui::SecondaryButton ("Stop rotation", ImVec2 (bw, 0))) spin = true, edit.spin = Vector (0, 0, 0);
	uianchor::SetItem ("shell.edit.spin.stop");
	if (spin && BeforeEdit (v, shipedit::Before::TURN)) Edited (shipedit::Spin (v, edit.spin * RAD));
}

void WorldShell::DrawFuel (Vessel *v)
{
	VESSEL *i = oapiGetVesselInterface ((OBJHANDLE)v);
	const DWORD n = i->GetPropellantCount ();
	if (!n) { ui::TextDim ("No fuel tanks"); return; }
	if (!ImGui::IsMouseDown (ImGuiMouseButton_Left)) edit.sliding = -1;
	double mass = 0, most = 0;
	auto slider = [&](const char *label, int id, double level) { // (the level asked for, < 0: none)
		ImGui::AlignTextToFramePadding ();
		ImGui::TextUnformatted (label);
		ImGui::SameLine (ui::Px (LABEL));
		int pc = (int)std::lround (100.0 * level);
		const std::string s = id == 1000 ? "all" : std::to_string (id + 1);
		const ImVec2 p = ImGui::GetCursorScreenPos ();
		const bool moved = ui::Slider (("##tank" + s).c_str (), &pc, 0, 100, "%d%%");
		uianchor::Set (("shell.edit.tank." + s).c_str (), p.x, p.y + ImGui::GetFrameHeight () * 0.5f);
		if (!moved) return -1.0;
		if (edit.sliding != id) { // (one Undo for all of a slider's way)
			if (!BeforeEdit (v, shipedit::Before::FUEL)) return -1.0;
			edit.sliding = id;
		}
		return pc * 0.01;
	};
	for (DWORD t = 0; t < n; t++) {
		PROPELLANT_HANDLE ph = i->GetPropellantHandleByIndex (t);
		mass += i->GetPropellantMass (ph), most += i->GetPropellantMaxMass (ph);
	}
	if (n > 1) {
		const double l = slider ("All tanks", 1000, most > 0 ? mass / most : 0.0);
		if (l >= 0.0) {
			for (DWORD t = 0; t < n; t++) { PROPELLANT_HANDLE ph = i->GetPropellantHandleByIndex (t); i->SetPropellantMass (ph, l * i->GetPropellantMaxMass (ph)); }
			Edited ("");
		}
	}
	for (DWORD t = 0; t < n; t++) {
		PROPELLANT_HANDLE ph = i->GetPropellantHandleByIndex (t);
		const double max = i->GetPropellantMaxMass (ph);
		if (max <= 0) continue;
		const double l = slider (ph == i->GetDefaultPropellantResource () ? "Main tank" : ("Tank " + std::to_string (t + 1)).c_str (), (int)t, i->GetPropellantMass (ph) / max);
		if (l >= 0.0) i->SetPropellantMass (ph, l * max), Edited ("");
	}
}
