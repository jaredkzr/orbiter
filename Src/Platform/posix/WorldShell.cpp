// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "WorldShell.h"
#include "ControlsUI.h"
#include "MissionsWindow.h"
#include "WorldStart.h"
#include "Orbiter.h"
#include "Config.h"
#include "Camera.h"
#include "Pane.h"
#include "Psys.h"
#include "Planet.h"
#include "Star.h"
#include "RelTravel.h"
#include "WorldCard.h"
#include "Base.h"
#include "Vessel.h"
#include "Element.h"
#include "elevmgr.h"
#include "BuilderView.h"
#include "LaunchSpawn.h"
#include "Cities.h"
#include "SettingsUI.h"
#include "DlgMgr.h"
#include "GraphicsAPI.h"
#include "Astro.h"
#include "Log.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;
using playerui::Wrapped;

extern Orbiter *g_pOrbiter;
extern Camera *g_camera;
extern Pane *g_pane;
extern Vessel *g_focusobj;
extern PlanetarySystem *g_psys;
extern TimeData td;

namespace {

const double GLOBE_MIN = 1.08, GLOBE_MAX = 12.0, FAR_MAX = 300.0, LY = 9.4607304725808e15, GROUND_MIN = 25.0, GROUND_MAX = 6000.0;
const double ELEV_MIN = 8.0 * RAD, ELEV_MAX = 85.0 * RAD, APERTURE = 25.0 * RAD;

Vector PlanetPos (double lng, double lat, double rad)
{
	return Vector (rad * cos (lat) * cos (lng), rad * sin (lat), rad * cos (lat) * sin (lng));
}
// the local horizon at lng, lat (columns: south, up, east), as Camera::SetGroundMode
Matrix Horizon (double lng, double lat)
{
	double clng = cos (lng), slng = sin (lng), clat = cos (lat), slat = sin (lat);
	return Matrix (clng*slat, clng*clat, -slng,
	               -clat,     slat,       0,
	               slng*slat, slng*clat,  clng);
}
double Wrap (double a) { return remainder (a, Pi2); }

double Dist (double lng1, double lat1, double lng2, double lat2, double R)
{
	return acos (std::clamp (sin (lat1) * sin (lat2) + cos (lat1) * cos (lat2) * cos (lng1 - lng2), -1.0, 1.0)) * R;
}

/// runway names from their heading: "Runway 33"
std::string RunwayName (const RwySpec *r, int end, double R)
{
	double lng, lat, hdg;
	if (end == 0) launch::RunwayStart (r->lng1, r->lat1, r->lng2, r->lat2, R, 0.0, lng, lat, hdg);
	else launch::RunwayStart (r->lng2, r->lat2, r->lng1, r->lat1, R, 0.0, lng, lat, hdg);
	int n = (int)std::lround (hdg * DEG / 10.0);
	n = ((n % 36) + 36) % 36;
	char buf[32];
	snprintf (buf, sizeof (buf), "Runway %02d", n ? n : 36);
	return buf;
}

} // namespace

namespace playerui {

std::string Coord (double lng, double lat)
{
	char buf[64];
	snprintf (buf, sizeof (buf), "%.2f\xC2\xB0 %c, %.2f\xC2\xB0 %c", fabs (lat * DEG), lat < 0 ? 'S' : 'N', fabs (lng * DEG), lng < 0 ? 'W' : 'E');
	return buf;
}

void Title (const std::string &s)
{
	ui::PushFont (ui::GetFonts ().strong, ui::SIZE_TITLE);
	ImGui::PushTextWrapPos (0.0f);
	ImGui::TextUnformatted (s.c_str ());
	ImGui::PopTextWrapPos ();
	ui::PopFont ();
}

bool Big (const char *label, bool main)
{
	const ImVec2 sz (-FLT_MIN, ImGui::GetFrameHeight () * (main ? 1.7f : 1.35f));
	ImGui::PushStyleVar (ImGuiStyleVar_FrameRounding, ui::Px (8));
	bool r = main ? ui::PrimaryButton (label, sz) : ui::SecondaryButton (label, sz);
	ImGui::PopStyleVar ();
	return r;
}

std::string Capital (std::string s)
{
	if (!s.empty ()) s[0] = (char)toupper ((unsigned char)s[0]);
	return s;
}

} // namespace playerui
using playerui::Coord; using playerui::Title; using playerui::Big; using playerui::Capital;

WorldShell::WorldShell (Orbiter *o): ImGuiDialog ("World"), orbiter (o), pics (o)
{
	active = true; // (drawn every frame: nothing while off)
	std::string cfg (orbiter->Cfg ()->CfgDirPrm.ConfigDir);
	std::replace (cfg.begin (), cfg.end (), '\\', '/');
	while (!cfg.empty () && cfg.back () == '/') cfg.pop_back ();
	ships = shiplist::Load (cfg);
	// (the picture of the save the session came from)
	picture = playerui::SavePicture (orbiter->RootScenario ());
	std::error_code ec;
	if (!fs::exists (picture, ec)) picture.clear ();
}

WorldShell::~WorldShell () {}

void WorldShell::ReleaseResources ()
{
	pics.Release ();
	if (worldsWin) worldsWin->Release ();
	if (missions) missions->Release ();
}

void WorldShell::WorldMoved ()
{
	const std::string p = playerui::SavePicture (orbiter->RootScenario ());
	std::error_code ec;
	if (!picture.empty () && !fs::exists (picture, ec)) picture = (fs::path (p).parent_path () / fs::path (picture).filename ()).string ();
	if (!picture.empty () && !fs::exists (picture, ec)) picture.clear ();
	pics.Release ();
}

void WorldShell::Tell (const std::string &text, bool bad)
{
	toast = text, toastBad = bad;
	toastUntil = 0.0; // (its time starts when it is first drawn)
}

// ---- on and off -----------------------------------------------------------

void WorldShell::Open (bool start)
{
	if (on) return;
	wantOn = true;
	atStart = start;
	coverTitle = orbiter->World ().Name ();
	coverKicker = "LOADING";
}

void WorldShell::Step ()
{
	// (the last ship gone, nothing left to see: the map, for another one. Not when it was destroyed: its
	// wreck is watched for as long as the player likes, Esc has the map)
	if (!orbiter->LastShipLost ()) lostAt = 0.0;
	else if (!on && !wantOn && lostAt >= 0.0) {
		const double now = ImGui::GetTime ();
		if (lostAt == 0.0 || g_focusobj->Destroyed ()) lostAt = now;
		else if (now - lostAt > 0.5) lostAt = -1.0, Open (); // (once a loss)
	}
	if (wantOn && !on && g_focusobj && g_camera) {
		wantOn = false;
		if (BuilderView *b = orbiter->Builder ()) b->SetOn (false);
		if (!atStart) {
			// (left from a flight: a picture of it, without the dialogs, then the save)
			auto *gc = orbiter->GetGraphicsClient ();
			std::string next = worlds::NextSavePath (orbiter->World ().Dir (), "autosave"), pic = playerui::SavePicture (next);
			if (gc && gc->clbkSaveFrameScaled (pic.c_str (), 480, 270, 0.85f, !td.FixedStep ())) {
				orbiter->Render3DEnvironment (true);
				pics.Release ();
				picture = pic;
			}
			if (orbiter->World ().Changed () && !orbiter->LastShipLost () && orbiter->SaveWorld ("autosave").empty ())
				Tell ("Couldn't save world: " + orbiter->World ().SaveError (), true);
		}
		TurnOn ();
	}
	if (++frames == 30) { // (it has opened: the note that it was being opened goes)
		const std::string root = worlds::Root ();
		worldstart::State st = worldstart::ReadState (root);
		st.opening = false;
		worldstart::WriteState (root, st);
	}
	if (!on) return;
	if (building && !(orbiter->Builder () && orbiter->Builder ()->IsOn ())) { // (the base is built: back to it)
		building = false;
		orbiter->DlgMgr ()->SetExclusive (this);
		orbiter->World ().SetChanged ();
		if (g_camera->IsInternal ()) orbiter->SetView (g_focusobj, 1);
		if (ground) if (const Base *b = TheBase ()) ShowBase (b);
	}
	if (building) return;
	if (cover > 0 && --cover == 0 && !leaving.empty ()) { // (the cover is on the screen)
		std::string to;
		to.swap (leaving);
		cover = 3;
		orbiter->RequestRelaunch (to);
		return;
	}
	if (!boarding.empty ()) {
		Vessel *v = g_psys->GetVessel (boarding.c_str (), true);
		if (!v) boarding.clear ();
		else if (v != g_focusobj) { orbiter->SetFocusObject (v, false); TakeSeat (); return; } // (a frame of its own: its panel is made)
		else if (!v->GetVishandle () && ++unseen < 40) {} // (its graphics made over some frames)
		// (not in the second frame: the cockpit's first pages would wait there for the graphics card,
		// still at the first one with the ship in it: 35 to 39 ms, one before or after it 20 to 33)
		else if (++boardFrames != 2 && v->StructureReady ()) { StepIn (v, false); return; }
	}
	StepTime ();
	if (!cover) Ahead ();
	PlaceCamera ();
}

void WorldShell::TurnOn ()
{
	std::ostringstream os;
	g_camera->Write (os);
	camText = os.str (), camShip = g_focusobj->Name (), camMode = atStart ? CAMERA_AUTO : g_camera->GetExtMode ();
	camAperture = g_camera->Aperture ();
	on = true, building = false;
	orbiter->DropGroundWait (); // (a switch of the flight not made yet)
	page = MAP, card = CONTINUE, pickSystem = false;
	site = Site (), ship.clear (), lastShip.clear (), error.clear ();
	orbiter->SetWarpFactor (1.0, true);
	running = false, warp = 1.0;
	if (atStart) cover = 6, settle = 5;
	else settle = 1;
	orbiter->DlgMgr ()->SetExclusive (this);
	if (!g_camera->IsExternal ()) orbiter->SetView (g_focusobj, 1);
	ground = false;
	const CelestialBody *ref = BodyOf (g_focusobj);
	if (ref && ref->Type () == OBJTP_PLANET) ShowBody ((const Planet*)ref, true);
	else ShowFar (g_focusobj);
	first = atStart && orbiter->RootScenario ().find ("/start.scn") != std::string::npos;
	if (first && g_focusobj->GetStatus () == FLIGHTSTATUS_LANDED && g_focusobj->GetSurfParam ()) { // (a new world: at the ship, not the globe)
		if (const Base *b = BaseOf (g_focusobj)) ShowBase (b);
		else ShowPlace (g_focusobj->GetSurfParam ()->lng, g_focusobj->GetSurfParam ()->lat);
		pivLng = g_focusobj->GetSurfParam ()->lng, pivLat = g_focusobj->GetSurfParam ()->lat;
		gdist = 140.0, tgdist = 60.0, elev = 16.0 * RAD;
		site = Site (), card = CONTINUE;
	}
	if (openSaves) {
		openSaves = false;
		if (!worldsWin) worldsWin = std::make_unique<WorldsWindow> (orbiter);
		worldsWin->Show ();
		page = WORLDS;
	}
	undo.clear (), editSaved = false, edit.ship.clear ();
	if (!openShip.empty ()) {
		const Vessel *v = g_psys->GetVessel (openShip.c_str ());
		openShip.clear ();
		if (v && !v->Destroyed () && !v->KillPending ()) {
			SeeShip (v);
			gdist = tgdist;
			phi = tphi, theta = ttheta, dist = tdist;
			BeginEdit (v);
		}
	}
	PlaceCamera ();
	LOGOUT ("World map: on");
	std::vector<std::string> cls;
	for (const shiplist::Ship &s : ships) cls.push_back (s.cls);
	orbiter->ReadShipsAhead (cls); // (the ship boarded next: made without a stop)
}

void WorldShell::TurnOff ()
{
	RunTime (false);
	on = building = first = false;
	orbiter->DlgMgr ()->SetExclusive (nullptr);
	g_camera->SetAperture (camAperture, true, true);
	LOGOUT ("World map: off");
}

/// the cockpit for a ship one gets into: the cabin, if it says where the pilot looks (the old ones show no
/// instruments from the seat), else the glass cockpit
void WorldShell::TakeSeat ()
{
	if (!g_pane || !g_focusobj || seated == g_focusobj->Name ()) return;
	seated = g_focusobj->Name ();
	g_pane->SetPanelMode (3);
	if (g_pane->GetPanelMode () == 3 && !g_camera->HasCockpitHome ()) g_pane->SetPanelMode (1);
}

void WorldShell::StepIn (Vessel *v, bool asLeft)
{
	if (!v) return;
	boarding.clear ();
	TurnOff ();
	const bool seat = !asLeft || v != g_focusobj; // (a ship one was not in: its seat; else the cockpit as it was left)
	orbiter->SetFocusObject (v, false);
	if (seat) TakeSeat ();
	seated.clear ();
	// (the outside view of the flight, not the map's: from the cockpit the
	// first one stood on the ground, the ship flying away from it)
	const bool back = asLeft && camShip == v->Name ();
	orbiter->SetView (v, 1);
	g_camera->StartExtView (back ? camMode : CAMERA_AUTO);
	if (back) g_camera->Restore (camText, v);
	else {
		orbiter->SetView (v, 0);
		g_camera->CancelBlend ();
	}
	settle = 0;
	orbiter->World ().SetChanged ();
	if (!orbiter->Cfg ()->CfgLogicPrm.bStartPaused) orbiter->Pause (false);
	else orbiter->Pause (true);
	LOGOUT ("World map: into %s", v->Name ());
}

void WorldShell::Leave (const std::string &save)
{
	RunTime (false);
	leaving = save;
	cover = 3;
	orbiter->OpenMapNext ();
	std::string wd = worlds::WorldOfSave (save);
	worlds::WorldInfo wi;
	coverTitle = !wd.empty () && worlds::Read (wd, wi) ? wi.name : save.substr (save.find_last_of ('/') == std::string::npos ? 0 : save.find_last_of ('/') + 1);
	coverKicker = "LOADING";
}

void WorldShell::Do (const std::string &f)
{
	if (cover > 0 || !boarding.empty ()) return;
	if (f == "save") {
		if (orbiter->SaveWorld ("quick").empty ()) Tell ("Couldn't save world: " + orbiter->World ().SaveError (), true);
		else Tell ("World saved");
	} else if (f == "pause") RunTime (!running);
	else if (f == "time_faster") Warp (warp * 10.0);
	else if (f == "time_slower") Warp (warp / 10.0);
	else if (f == "time_real") Warp (1.0);
	else if (f == "settings") page = page == SETTINGS ? MAP : SETTINGS;
	else if ((f == "map" || f == "quit") && page == MAP && !atStart && g_focusobj) WhenAt (g_focusobj, [this] { StepIn (g_focusobj, true); }); // (back into the flight it was opened from)
}

void WorldShell::Load (const std::string &save)
{
	if (!cover) page = MAP, Leave (save);
}

std::string WorldShell::PlayerCamera () const
{
	if (g_focusobj && camShip == g_focusobj->Name ()) return camText;
	char buf[320];
	snprintf (buf, sizeof (buf), "BEGIN_CAMERA\n  TARGET %s\n  MODE Cockpit\n  FOV %.2f\nEND_CAMERA\n\n", g_focusobj ? g_focusobj->Name () : "", 2.0 * DEG * camAperture);
	return buf;
}

void WorldShell::KeepPicture (const std::string &save) const
{
	const std::string to = playerui::SavePicture (save);
	std::error_code ec;
	if (picture.empty () || picture == to || !fs::exists (picture, ec)) return;
	fs::copy_file (picture, to, fs::copy_options::overwrite_existing, ec);
}

// ---- the camera -----------------------------------------------------------

Planet *WorldShell::Body () const
{
	return body.empty () ? nullptr : g_psys->GetPlanet (body.c_str ());
}

const Body *WorldShell::Far () const
{
	if (far.empty ()) return nullptr;
	return farShip ? (const ::Body*)g_psys->GetVessel (far.c_str ()) : g_psys->GetGravObj (far.c_str ());
}

const CelestialBody *WorldShell::System () const
{
	const CelestialBody *b = Body ();
	if (!b)
		if (const ::Body *f = Far ()) {
			b = farShip ? BodyOf ((const Vessel*)f) : (const CelestialBody*)f;
			if (!b) { // (in deep space: the nearest)
				double d = 1e300;
				for (size_t i = 0; i < g_psys->nStar (); i++)
					if (const double q = (g_psys->GetStar ((int)i)->GPos () - f->GPos ()).length (); q < d) d = q, b = g_psys->GetStar ((int)i);
			}
		}
	if (!b) b = g_psys->nStar () ? g_psys->GetStar (0) : nullptr;
	return b ? b->System () : nullptr;
}

std::string WorldShell::Remote (const CelestialBody *b) const
{
	// (a centimetre, in the numbers of a position that far from the frame's origin)
	if (!b || b->GPos ().length () * 2.2e-16 < 0.01) return "";
	return std::string ("only while flying near ") + b->Name ();
}

const Base *WorldShell::TheBase () const
{
	Planet *pl = Body ();
	return pl && !base.empty () ? pl->GetBase (base.c_str ()) : nullptr;
}

double WorldShell::Height (const Planet *pl, double lng, double lat) const
{
	if (const Base *b = TheBase ()) if (b->Floating ()) return b->Elevation ();
	const ElevationManager *em = pl->ElevMgr ();
	double e = em ? em->Elevation (lat, lng) : 0.0;
	return e <= NO_GROUND ? 0.0 : e;
}

/// the globe's direction (body to camera, global frame) as the camera's angles
static void Angles (const Vector &u, double &phi, double &theta)
{
	phi = atan2 (u.x, -u.z), theta = asin (std::clamp (-u.y, -1.0, 1.0));
}

void WorldShell::ShowBody (const Planet *pl, bool jump)
{
	body = pl->Name ();
	far.clear (), pickSystem = false;
	base.clear (), ground = false, site = Site ();
	const Star *star = g_psys->BrightestStar (pl->GPos ());
	Vector sun (star ? star->GPos () - pl->GPos () : Vector (1, 0, 0));
	sun = sun.unit ();
	Vector u (sun);
	// over the player's ship if it is by day there, else turned to the day
	const SurfParam *sp = g_focusobj ? g_focusobj->GetSurfParam () : nullptr;
	if (g_focusobj && ((sp && sp->ref == pl) || g_focusobj->ElRef () == pl)) u = (g_focusobj->GPos () - pl->GPos ()).unit ();
	else if (pl->nBase ()) { // (its base best lit)
		double best = -2.0;
		for (DWORD i = 0; i < pl->nBase (); i++) {
			Vector d ((pl->GetBase (i)->GPos () - pl->GPos ()).unit ());
			if (double c = dotp (d, sun); c > best) best = c, u = d;
		}
	}
	const double lit = dotp (u, sun);
	if (lit < 0.45) u = (u + sun * (0.45 - lit + 0.35)).unit ();
	u.y = std::clamp (u.y, -0.8, 0.8);
	Angles (u.unit (), tphi, ttheta);
	tdist = 2.75;
	if (jump) phi = tphi, theta = ttheta, dist = tdist;
}

void WorldShell::ShowFar (const ::Body *b)
{
	body.clear (), base.clear (), ground = false, site = Site (), pickSystem = false;
	far = b->Name (), farShip = b->Type () == OBJTP_VESSEL;
	// from its lit side, a little above; a hole from where its disc shows, a star the size of a city from further
	const CelestialBody *ref = farShip ? ((const Vessel*)b)->ElRef () : nullptr;
	Vector u (ref ? (ref->GPos () - b->GPos ()).unit () : Vector (0.6, 0.0, 0.8));
	Angles (Vector (u.x, u.y + 0.35, u.z).unit (), phi, theta);
	if (farShip) phi = Wrap (phi + 0.6);
	tphi = phi, ttheta = theta;
	dist = tdist = farShip ? 3.0 : b->Type () == OBJTP_BLACKHOLE ? 60.0 : b->Size () < 1e6 ? 25.0 : 4.5;
}

void WorldShell::ShowSystem (const CelestialBody *root)
{
	const Planet *home = root == g_psys->GetStar (0) ? g_psys->GetPlanet ("Earth") : nullptr;
	if (home) ShowBody (home, true);
	else ShowFar (root);
	card = SYSTEM, ship.clear (), error.clear ();
}

void WorldShell::ToGlobe ()
{
	const Planet *pl = Body ();
	if (ground && pl) { // (up from the place)
		Vector g;
		pl->EquatorialToGlobal (pivLng, pivLat, pl->Size (), g);
		Angles ((g - pl->GPos ()).unit (), phi, theta);
		tphi = phi, ttheta = theta;
		dist = 1.3, tdist = 2.75;
	}
	ground = false;
	base.clear (), site = Site (), ship.clear (), error.clear ();
	card = CONTINUE;
}

void WorldShell::ShowBase (const Base *b)
{
	const Planet *pl = b->RefPlanet ();
	body = pl->Name (), base = b->Name ();
	b->EquPos (pivLng, pivLat);
	// over its pads (a big base is kilometres across)
	if (b->nPad ()) {
		const DWORD n = std::min<DWORD> (b->nPad (), 6);
		double lng, lat, dn = 0, de = 0;
		for (DWORD i = 0; i < n; i++) {
			b->Pad_EquPos (i, lng, lat);
			dn += (lat - pivLat) / n, de += Wrap (lng - pivLng) / n;
		}
		pivLng += de, pivLat += dn;
	}
	ground = true;
	tgdist = std::clamp (0.9 * b->FootprintRadius (), 320.0, 1400.0), gdist = 2.2 * tgdist;
	elev = 38.0 * RAD;
	// (the sun behind the camera's shoulder)
	const Star *star = g_psys->BrightestStar (pl->GPos ());
	Vector s (tmul (Horizon (pivLng, pivLat), pl->GlobalToLocal (star ? star->GPos () : Vector (1e12, 0, 0)).unit ()));
	az = atan2 (s.z, -s.x) + 35.0 * RAD;
	card = BASE;
	error.clear (), ship.clear ();
}

/// f once the ground there can be asked (Orbiter::WhenGround; the map goes on)
void WorldShell::When (const Planet *pl, double lng, double lat, std::function<void ()> f)
{
	orbiter->WhenGround (pl, lng, lat, [this, f] { if (on && !building && cover <= 0) f (); });
}

void WorldShell::WhenAt (const Vessel *v, std::function<void ()> f)
{
	const SurfParam *sp = v->GetSurfParam ();
	const bool low = sp && sp->ref && sp->ref->Type () == OBJTP_PLANET && sp->alt0 < 60e3;
	When (low ? (const Planet*)sp->ref : nullptr, low ? sp->lng : 0.0, low ? sp->lat : 0.0, f);
}

/// the ground of what is chosen read ahead (and kept)
void WorldShell::Ahead () const
{
	const Planet *pl = Body ();
	const Vessel *v = card == SHIP ? g_psys->GetVessel (ship.c_str ()) : card == CONTINUE ? g_focusobj : nullptr;
	if (v) {
		const SurfParam *sp = v->GetSurfParam ();
		if (sp && sp->ref && sp->ref->Type () == OBJTP_PLANET && sp->alt0 < 60e3) ((const Planet*)sp->ref)->GroundAhead (sp->lat, sp->lng);
	} else if (pl && site.kind == Site::GROUND) pl->GroundAhead (site.lat, site.lng);
	else if (const Base *b = TheBase ()) {
		double lng, lat;
		b->EquPos (lng, lat);
		pl->GroundAhead (lat, lng);
	}
}

void WorldShell::ToBase (const Base *b)
{
	if (const std::string no = Remote (b->RefPlanet ()); !no.empty ()) { Tell (Capital (no), true); return; }
	double lng, lat;
	b->EquPos (lng, lat);
	const std::string pl = b->RefPlanet ()->Name (), n = b->Name ();
	When (b->RefPlanet (), lng, lat, [this, pl, n] {
		const Planet *p = g_psys->GetPlanet (pl.c_str ());
		if (const Base *b = p ? p->GetBase (n.c_str ()) : nullptr) ShowBase (b), ChooseFirstFree (b);
	});
}

void WorldShell::ShowPlace (double lng, double lat)
{
	pivLng = lng, pivLat = lat;
	ground = true, base.clear ();
	tgdist = 260.0, gdist = 900.0, elev = 32.0 * RAD;
	site.kind = Site::GROUND, site.lng = lng, site.lat = lat;
	card = PLACE;
	error.clear (), ship.clear ();
}

void WorldShell::PlaceCamera ()
{
	Planet *pl = Body ();
	if (!g_camera) return;
	const double k = 1.0 - exp (-std::min (0.1, (double)td.SysDT) * 7.0);
	if (!pl) { // (a star, or a ship; gone: the globe)
		::Body *b = (::Body*)Far ();
		if (!b) { if (Planet *e = g_psys->nPlanet () ? g_psys->GetPlanet (0) : nullptr) ShowBody (e, true); return; }
		phi = Wrap (phi + Wrap (tphi - phi) * k), theta += (ttheta - theta) * k, dist += (tdist - dist) * k;
		if (g_camera->Target () != b || !g_camera->IsExternal ()) orbiter->SetView (b, 1);
		if (g_camera->GetExtMode () != CAMERA_INERTIAL) g_camera->SetTrackMode (CAMERA_INERTIAL);
		g_camera->SetExtView (dist, phi, theta);
	} else if (!ground) {
		phi = Wrap (phi + Wrap (tphi - phi) * k), theta += (ttheta - theta) * k, dist += (tdist - dist) * k;
		if (g_camera->Target () != pl || !g_camera->IsExternal ()) orbiter->SetView (pl, 1);
		if (g_camera->GetExtMode () != CAMERA_INERTIAL) g_camera->SetTrackMode (CAMERA_INERTIAL);
		g_camera->SetExtView (dist, phi, theta);
	} else {
		gdist += (tgdist - gdist) * k;
		const double R = pl->Size ();
		Vector P (PlanetPos (pivLng, pivLat, R + Height (pl, pivLng, pivLat)));
		Vector off (-cos (elev) * cos (az), sin (elev), cos (elev) * sin (az)); // (from the pivot: azimuth clockwise from north)
		Vector E (P + mul (Horizon (pivLng, pivLat), off * gdist));
		double r = E.length (), lng = atan2 (E.z, E.x), lat = asin (std::clamp (E.y / r, -1.0, 1.0));
		const double floor = R + Height (pl, lng, lat) + 5.0; // (never in a hill between)
		if (r < floor) E *= floor / r, r = floor;
		Vector d (tmul (Horizon (lng, lat), (P - E).unit ()));
		if (!g_camera->IsExternal ()) orbiter->SetView (g_focusobj, 1);
		g_camera->SetGroundView (pl, lng, lat, r - R, atan2 (-d.x, d.z), asin (std::clamp (d.y, -1.0, 1.0)));
	}
	g_camera->SetAperture (APERTURE, true, true);
	g_camera->CancelBlend ();
}

bool WorldShell::Project (const Vector &gp, ImVec2 &s) const
{
	Vector l (tmul (g_camera->GRot (), gp - g_camera->GPos ()));
	if (l.z <= 0.0) return false;
	const double t = g_camera->TanAperture (), asp = H / W;
	s.x = (float)(0.5 * W * (1.0 + l.x * asp / (t * l.z)));
	s.y = (float)(0.5 * H * (1.0 - l.y / (t * l.z)));
	return true;
}

bool WorldShell::PickGround (const ImVec2 &m, double &lng, double &lat) const
{
	const Planet *pl = Body ();
	if (!pl) return false;
	Vector dir, eye (g_camera->GPos () - pl->GPos ());
	g_camera->ViewportToGlobalDir (m.x, m.y, dir);
	dir = dir.unit ();
	double R = pl->Size () + (ground ? Height (pl, pivLng, pivLat) : 0.0), rad;
	for (int i = 0; i < (ground ? 6 : 1); i++) { // (the sphere at the ground's height there, a few times)
		const double b = dotp (eye, dir), c = dotp (eye, eye) - R * R, q = b * b - c;
		if (q < 0.0 || -b - sqrt (q) < 0.0) return false;
		pl->GlobalToEquatorial (pl->GPos () + eye + dir * (-b - sqrt (q)), lng, lat, rad);
		if (ground) R = pl->Size () + Height (pl, lng, lat);
	}
	return true;
}

bool WorldShell::Covered (const ImVec2 &p) const
{
	for (const ImVec4 &r : panels) if (p.x > r.x && p.x < r.z && p.y > r.y && p.y < r.w) return true;
	return false;
}

/// a panel's place, for the marks of the next frame
void WorldShell::KeepPanel ()
{
	const ImVec2 p = ImGui::GetWindowPos (), s = ImGui::GetWindowSize ();
	panelsNext.push_back (ImVec4 (p.x, p.y, p.x + s.x, p.y + s.y));
}

void WorldShell::MouseCamera ()
{
	ImGuiIO &io = ImGui::GetIO ();
	ImGui::SetNextFrameWantCaptureMouse (true); // (the view's clicks are the map's)
	const bool overUi = ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive ();
	if (!overUi && (ImGui::IsMouseClicked (ImGuiMouseButton_Left) || ImGui::IsMouseClicked (ImGuiMouseButton_Right) || ImGui::IsMouseClicked (ImGuiMouseButton_Middle)))
		pressed = true, dragged = false, press = io.MousePos;
	const bool left = ImGui::IsMouseDown (ImGuiMouseButton_Left), right = ImGui::IsMouseDown (ImGuiMouseButton_Right), mid = ImGui::IsMouseDown (ImGuiMouseButton_Middle);
	if (pressed && !dragged && (left || right || mid) && std::hypot (io.MousePos.x - press.x, io.MousePos.y - press.y) > ui::Px (4)) dragged = true;
	if (pressed && dragged && (left || right || mid)) {
		const double dx = io.MouseDelta.x, dy = io.MouseDelta.y;
		if (!ground) {
			// (the ground under the pointer goes with it)
			const double k = 2.0 * g_camera->TanAperture () / H * std::clamp (dist - 1.0, 0.05, 2.0 + 10.0 * !body.empty ());
			tphi = phi = Wrap (phi - dx * k / std::max (0.2, cos (theta)));
			ttheta = theta = std::clamp (theta - dy * k, -85.0 * RAD, 85.0 * RAD);
		} else if (right) {
			az = Wrap (az + dx * 0.005);
			elev = std::clamp (elev + dy * 0.005, ELEV_MIN, ELEV_MAX);
		} else if (const Planet *pl = Body ()) {
			const double k = gdist * 2.0 * g_camera->TanAperture () / H, x = dx * k, y = dy * k / std::max (0.3, sin (elev));
			const double north = -y * cos (az) - x * sin (az), east = -y * sin (az) + x * cos (az); // (as the builder's)
			pivLat = std::clamp (pivLat + north / pl->Size (), -Pi05 + 1e-4, Pi05 - 1e-4);
			pivLng = Wrap (pivLng + east / (pl->Size () * cos (pivLat)));
		}
	}
	if (!left && !right && !mid) pressed = false;
	if (!overUi && io.MouseWheel != 0.0f) {
		if (!ground) tdist = std::clamp (1.0 + (tdist - 1.0) * pow (0.85, io.MouseWheel), GLOBE_MIN, body.empty () ? FAR_MAX : GLOBE_MAX);
		else {
			tgdist *= pow (0.85, io.MouseWheel);
			if (tgdist > GROUND_MAX) ToGlobe ();
			tgdist = std::clamp (tgdist, GROUND_MIN, GROUND_MAX);
		}
	}
}

// ---- what there is --------------------------------------------------------

std::vector<Vessel*> WorldShell::Ships () const
{
	std::vector<Vessel*> l;
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		Vessel *v = g_psys->GetVessel (i);
		if (v->GetEnableFocus () && !v->Destroyed () && !v->KillPending ()) l.push_back (v);
	}
	return l;
}

std::vector<Vessel*> WorldShell::Stations () const
{
	std::vector<Vessel*> l;
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		Vessel *v = g_psys->GetVessel (i);
		if (v->GetEnableFocus () || !v->nDock () || v->isAttached () || v->Destroyed () || v->KillPending () || v->GetStatus () == FLIGHTSTATUS_LANDED) continue;
		const Elements *el = v->Els (); // (not a tank or a stage falling)
		if (el && v->ElRef () && el->PeDist () > v->ElRef ()->Size ()) l.push_back (v);
	}
	return l;
}

const Base *WorldShell::BaseOf (const Vessel *v) const
{
	const SurfParam *sp = v->GetSurfParam ();
	if (!sp || !sp->ref || sp->ref->Type () != OBJTP_PLANET) return nullptr;
	const Planet *pl = (const Planet*)sp->ref;
	if (sp->alt > 2000.0) return nullptr;
	const Base *b = nullptr;
	double best = 12e3;
	for (DWORD i = 0; i < pl->nBase (); i++) {
		double lng, lat;
		pl->GetBase (i)->EquPos (lng, lat);
		double d = Dist (sp->lng, sp->lat, lng, lat, pl->Size ());
		if (d < best) best = d, b = pl->GetBase (i);
	}
	return b;
}

/// (a ship in deep space is in none)
static bool InSystem (const Vessel *v, const CelestialBody *root)
{
	return v->ElRef () && v->ElRef ()->System () == root && !Orbiter::DeepSpace (v->GPos ());
}

const CelestialBody *WorldShell::BodyOf (const Vessel *v) const
{
	// (the surface's is the nearest planet, however far)
	const SurfParam *sp = v->GetSurfParam ();
	if (v->GetStatus () == FLIGHTSTATUS_LANDED && sp && sp->ref) return sp->ref;
	return Orbiter::DeepSpace (v->GPos ()) ? nullptr : v->ElRef ();
}

std::string WorldShell::Where (const Vessel *v) const
{
	if (const Base *b = BaseOf (v)) return b->Name ();
	const SurfParam *sp = v->GetSurfParam ();
	if (v->GetStatus () == FLIGHTSTATUS_LANDED && sp && sp->ref) return sp->ref->Name ();
	const CelestialBody *ref = v->ElRef ();
	if (!ref || Orbiter::DeepSpace (v->GPos ())) return "Deep space";
	const Elements *el = v->Els ();
	const bool orbit = el && el->e < 1.0 && el->PeDist () > ref->Size ();
	return reltravel::Controller::DisplayName (ref) + (orbit ? " orbit" : ", in flight");
}

std::string WorldShell::SiteName (const Site &s) const
{
	const Base *b = TheBase ();
	const Planet *pl = Body ();
	switch (s.kind) {
	case Site::PAD: return "Pad " + std::to_string (s.index + 1);
	case Site::RUNWAY: return b && pl && s.index < (int)b->nRwy () ? RunwayName (b->RwyStatus (s.index), s.end, pl->Size ()) : "Runway";
	case Site::GROUND: return "Selected location";
	case Site::ORBIT: return body + " orbit";
	default: return "";
	}
}

std::string WorldShell::SiteRefusal (const Site &s, const std::string &cls, const Vessel *self) const
{
	Planet *pl = Body ();
	if (s.kind != Site::ORBIT && s.kind != Site::NONE)
		if (const std::string no = Remote (pl); !no.empty ()) return no;
	switch (s.kind) {
	case Site::PAD: return launch::PadRefusal (pl, base, s.index, cls, self);
	case Site::RUNWAY: return launch::RunwayRefusal (pl, base, s.index, s.end, cls, self);
	case Site::GROUND:
		if (!td.FixedStep () && pl && !pl->GroundAhead (s.lat, s.lng)) return ""; // (not known yet: Put looks again)
		return launch::GroundRefusal (pl, s.lng, s.lat, cls, self);
	default: return "";
	}
}

void WorldShell::ChooseFirstFree (const Base *b)
{
	site = Site ();
	for (DWORD i = 0; i < b->nPad () && site.kind == Site::NONE; i++) {
		Site s;
		s.kind = Site::PAD, s.index = i;
		if (SiteRefusal (s, "").empty ()) site = s;
	}
	for (DWORD i = 0; i < 2 * b->nRwy () && site.kind == Site::NONE; i++) {
		Site s;
		s.kind = Site::RUNWAY, s.index = i / 2, s.end = i % 2;
		if (SiteRefusal (s, "").empty ()) site = s;
	}
}

void WorldShell::Put (bool getIn)
{
	Planet *pl = Body ();
	if (!pl || shipSel >= (int)ships.size () || site.kind == Site::NONE || !boarding.empty ()) return;
	RunTime (false);
	const shiplist::Ship &k = ships[shipSel];
	std::vector<std::string> taken;
	for (DWORD i = 0; i < g_psys->nVessel (); i++) taken.push_back (g_psys->GetVessel (i)->Name ());
	const std::string name = worldstart::ShipName (k.prefix.empty () ? k.title : k.prefix, taken);
	Vessel *before = g_focusobj;
	launch::Result r;
	cities::RestFar (0.6); // (this frame and the next few are long)
	launch::focusNow = !getIn || td.FixedStep ();
	switch (site.kind) {
	case Site::PAD: r = launch::OnPad (pl, base, site.index, k.cls, name); break;
	case Site::RUNWAY: r = launch::OnRunway (pl, base, site.index, site.end, k.cls, name); break;
	case Site::GROUND: r = launch::OnGround (pl, site.lng, site.lat, az + Pi, k.cls, name); break;
	case Site::ORBIT: {
		launch::OrbitRequest q;
		q.altKm = altKm, q.incDeg = incDeg;
		r = launch::ToOrbit (pl, q, k.cls, name);
	} break;
	default: break;
	}
	launch::focusNow = true;
	if (!r.v) { error = Capital (r.err.empty () ? "couldn't place ship" : r.err); return; }
	error.clear ();
	orbiter->World ().SetChanged ();
	settle = 5;
	if (getIn && (td.FixedStep () || r.v->StructureReady ())) { StepIn (r.v, false); return; }
	if (getIn) { // (its parts being made on a thread: a few frames more of the map, the time standing)
		boarding = r.v->Name (), boardFrames = unseen = 0, settle = 0;
		orbiter->Pause (true);
		return;
	}
	if (before && !before->Destroyed () && !before->KillPending ()) orbiter->SetFocusObject (before, false);
	if (const Base *b = TheBase ()) ChooseFirstFree (b);
	else ship = name, card = SHIP;
	if (site.kind == Site::ORBIT && !ground) Angles ((r.v->GPos () - pl->GPos ()).unit (), tphi, ttheta); // (turned to it)
}

void WorldShell::BuildBase ()
{
	BuilderView *b = orbiter->Builder ();
	if (!b) return;
	if (const std::string no = body.empty () ? "select a planet or moon" : Remote (Body ()); !no.empty ()) { Tell (Capital (no), true); return; }
	RunTime (false);
	double lng = pivLng, lat = pivLat;
	if (!ground) PickGround (ImVec2 (W * 0.5f, H * 0.5f), lng, lat);
	When (Body (), lng, lat, [this, b, lng, lat] {
		building = true;
		orbiter->DlgMgr ()->SetExclusive (nullptr);
		b->OpenAt (body, base, lng, lat);
		if (!b->IsOn ()) building = false, orbiter->DlgMgr ()->SetExclusive (this);
	});
}

void WorldShell::Back ()
{
	if (!boarding.empty ()) return;
	if (page == WORLDS && worldsWin && worldsWin->Back ()) return;
	if (page != MAP) { page = MAP; return; }
	orbiter->DropGroundWait ();
	if (!edit.ship.empty ()) { if (edit.asked) edit.asked = false; else EndEdit (); return; }
	if (ground) { ToGlobe (); return; }
	if (card != CONTINUE) { card = CONTINUE, site = Site (), ship.clear (), error.clear (); return; }
	if (!atStart) WhenAt (g_focusobj, [this] { StepIn (g_focusobj, true); }); // (Esc from the flight's map: back into it)
}

// ---- the picture ----------------------------------------------------------

void WorldShell::Display ()
{
	if (!on || building || !g_focusobj) return;
	ImGuiIO &io = ImGui::GetIO ();
	W = io.DisplaySize.x, H = io.DisplaySize.y;
	if (W <= 0 || H <= 0) return;
	if (cover > 0) {
		playerui::Cover (coverTitle, coverKicker);
		return;
	}
	primary = page == MAP && !io.WantTextInput && (ImGui::IsKeyPressed (ImGuiKey_Enter, false) || ImGui::IsKeyPressed (ImGuiKey_KeypadEnter, false));
	primary |= page == MAP && padPrimary;
	const bool back = padBack || ImGui::IsKeyPressed (ImGuiKey_Escape, false);
	padPrimary = padBack = false;

	// (dark towards the edges, so that the bars read over a bright globe)
	ImDrawList *bg = ImGui::GetBackgroundDrawList ();
	const ImU32 dark = ui::Col32 (ui::BACKDROP, 0.75f), clear = ui::Col32 (ui::BACKDROP, 0.0f);
	bg->AddRectFilledMultiColor (ImVec2 (0, 0), ImVec2 (W, ui::Px (110)), dark, dark, clear, clear);
	bg->AddRectFilledMultiColor (ImVec2 (0, H - ui::Px (110)), ImVec2 (W, H), clear, clear, dark, dark);

	panels.swap (panelsNext), panelsNext.clear ();
	if (page == MAP) MouseCamera ();
	else ImGui::SetNextFrameWantCaptureMouse (true);
	if (ground) DrawSites ();
	DrawPins ();
	DrawHeader ();
	DrawLeft ();
	if (!on || cover) return;
	DrawRight ();
	if (!on) return; // (stepped in)
	DrawDock ();
	DrawToast ();
	controlsui::LoadBar (orbiter);

	const float m = ui::Px (42);
	if (page == WORLDS) {
		WorldsWindow::Result r = worldsWin->Draw ();
		if (r == WorldsWindow::CLOSED) page = MAP;
		else if (r == WorldsWindow::OPEN) page = MAP, Leave (worldsWin->Path ());
		else if (r == WorldsWindow::LEAVE) orbiter->RequestWorldDelete ();
	} else if (page == SETTINGS) {
		if (!settings) settings = std::make_unique<SettingsUI> (orbiter, SettingsUI::FLIGHT);
		if (ui::ModalDim ("##setdim", 0.75f)) page = MAP;
		playerui::Begin ("##shellsettings", m, ui::Px (96), W - 2 * m, H - ui::Px (96) - m, 1.0f);
		ui::BringToFront ();
		Title ("Settings");
		ImGui::SameLine (ImGui::GetContentRegionMax ().x - ImGui::GetFrameHeight ());
		if (ui::IconButton (ICON_LC_X, "Close (Esc)")) page = MAP;
		uianchor::SetItem ("shell.settings.close");
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		const float credit = ImGui::GetTextLineHeightWithSpacing ();
		settings->Draw (ImGui::GetContentRegionAvail ().x, ImGui::GetContentRegionAvail ().y - credit, false);
		ui::TextDim ("City maps \xC2\xA9"); // (Config/Cities/OpenStreetMap/LICENCE.txt: the launcher's About page says more)
		ImGui::SameLine ();
		ImGui::TextLinkOpenURL ("OpenStreetMap contributors", "https://www.openstreetmap.org/copyright");
		ImGui::End ();
	} else if (page == MISSIONS) {
		if (!missions) missions = std::make_unique<MissionsWindow> (orbiter);
		if (worldsWin && worldsWin->MissionMade ()) missions->Rescan ();
		MissionsWindow::Result r = missions->Draw ();
		if (r == MissionsWindow::CLOSED) page = MAP;
		else if (r == MissionsWindow::FLY) page = MAP, Leave (missions->Path ());
		else if (r == MissionsWindow::WORLD) page = MAP, Leave (missions->World ());
	}
	if (back && !ImGui::IsPopupOpen ("", ImGuiPopupFlags_AnyPopupId)) Back ();
}

void WorldShell::DrawHeader ()
{
	const float m = ui::Px (42), h = ui::Px (40), y = ui::Px (28);
	const ui::Fonts &f = ui::GetFonts ();
	playerui::Begin ("##shellhead", 0, 0, W, ui::Px (88), 0.0f);
	float x = m + playerui::Spaced ("ORBITER", ui::Px (4.5f), ui::Col32 (ui::TEXT), 27.0f, ImVec2 (m, y + ui::Px (4))) + ui::Px (36);
	ImGui::SetCursorScreenPos (ImVec2 (x, y));
	const std::string world = std::string (ICON_LC_GLOBE) + "   " + orbiter->World ().Name () + "   " + ICON_LC_CHEVRON_DOWN;
	ui::PushFont (f.medium, ui::SIZE_BODY + 1.0f);
	if (ui::SecondaryButton (world.c_str (), ImVec2 (0, h))) {
		if (!worldsWin) worldsWin = std::make_unique<WorldsWindow> (orbiter);
		worldsWin->Show ();
		page = WORLDS;
	}
	uianchor::SetItem ("shell.world");
	if (ground) {
		ImGui::SameLine (0, ui::Px (16));
		if (ui::SecondaryButton (ICON_LC_ARROW_LEFT "  Map", ImVec2 (0, h))) ToGlobe ();
		uianchor::SetItem ("shell.back");
	}
	ui::PopFont ();

	DrawClock (y, h);

	const float bh = ImGui::GetFrameHeight ();
	ImGui::SetCursorScreenPos (ImVec2 (W - m - bh, y + (h - bh) * 0.5f));
	if (ui::IconButton (ICON_LC_POWER, "Save and quit")) orbiter->RequestExit ();
	uianchor::SetItem ("shell.quit");
	ui::PushFont (f.medium, ui::SIZE_LARGE);
	ImGui::SetCursorScreenPos (ImVec2 (W - m - bh - ui::Px (28) - ImGui::CalcTextSize ("Settings").x, y + ui::Px (6)));
	ui::PopFont ();
	if (ui::NavTab ("Settings", page == SETTINGS)) page = page == SETTINGS ? MAP : SETTINGS;
	uianchor::SetItem ("shell.settings");
	ImGui::End ();
}

void WorldShell::DrawLeft ()
{
	const float x = ui::Px (42), y = ui::Px (99), w = ui::Px (330);
	const float maxh = H - y - ui::Px (150);
	static float used = 0.0f; // (its content's height, of the last frame)
	const Base *b = ground ? TheBase () : nullptr;
	playerui::Begin ("##shellleft", x, y, w, std::min (maxh, used > 0.0f ? used : maxh));
	const float y0 = ImGui::GetCursorPosY ();
	if (b) {
		DrawBaseList (b);
	} else {
		const CelestialBody *root = System ();
		const std::string name = reltravel::Controller::SystemName (root) + "   " + (pickSystem ? ICON_LC_CHEVRON_UP : ICON_LC_CHEVRON_DOWN);
		if (ui::SecondaryButton (name.c_str (), ImVec2 (-FLT_MIN, ImGui::GetFrameHeight () * 1.35f))) pickSystem = !pickSystem;
		uianchor::SetItem ("shell.systems");
		ImGui::Dummy (ImVec2 (0, ui::Px (6)));
		const std::vector<Vessel*> all = Ships ();
		if (pickSystem) DrawSystems ();
		else ui::SectionHeader ("Celestial bodies");
		const Planet *cur = Body ();
		const std::string curTop = cur && cur->isMoon () ? cur->Primary ()->Name () : body;
		auto row = [&](const Planet *p, bool moon) {
			int ns = 0;
			for (const Vessel *v : all) {
				if (BodyOf (v) == p) ns++;
			}
			char d[48] = "";
			if (ns) snprintf (d, sizeof (d), "%d ship%s", ns, ns == 1 ? "" : "s");
			else if (p->nBase ()) snprintf (d, sizeof (d), "%d base%s", (int)p->nBase (), p->nBase () == 1 ? "" : "s");
			if (moon) ImGui::Indent (ui::Px (20));
			if (ui::ListRow ((std::string ("##b") + p->Name ()).c_str (), body == p->Name () ? ICON_LC_CIRCLE_DOT : ICON_LC_CIRCLE, p->Name (), d, body == p->Name ())) {
				ToGlobe ();
				ShowBody (p, true);
				card = WORLD;
			}
			uianchor::SetItem (playerui::Anchor (std::string ("shell.body.") + p->Name ()).c_str ());
			if (moon) ImGui::Unindent (ui::Px (20));
		};
		for (size_t i = 0; !pickSystem && i < g_psys->nStar (); i++) {
			const Star *s = g_psys->GetStar ((int)i);
			if (s->System () != root) continue;
			const std::string n = reltravel::Controller::DisplayName (s);
			const bool sel = !farShip && far == s->Name ();
			int ns = 0;
			for (const Vessel *v : all) if (BodyOf (v) == s) ns++;
			char d[48] = "";
			if (ns) snprintf (d, sizeof (d), "%d ship%s", ns, ns == 1 ? "" : "s");
			if (ui::ListRow ((std::string ("##b") + s->Name ()).c_str (), s->Type () == OBJTP_STAR ? ICON_LC_SUN : ICON_LC_CIRCLE_DASHED, n.c_str (), d, sel, nullptr, sel ? ui::ACCENT : ui::TEXT_DIM)) {
				ToGlobe ();
				ShowFar (s);
				card = WORLD;
			}
			uianchor::SetItem (playerui::Anchor (std::string ("shell.body.") + s->Name ()).c_str ());
		}
		for (size_t i = 0; !pickSystem && i < g_psys->nPlanet (); i++) {
			const Planet *p = g_psys->GetPlanet ((int)i);
			if (p->isMoon () || p->System () != root) continue;
			row (p, false);
			if (curTop == p->Name ())
				for (size_t j = 0; j < g_psys->nPlanet (); j++) {
					const Planet *q = g_psys->GetPlanet ((int)j);
					if (q->isMoon () && q->Primary () == p) row (q, true);
				}
		}
		ImGui::Dummy (ImVec2 (0, ui::Px (10)));
		ui::SectionHeader ("Ships");
		if (all.empty ()) ui::TextDim ("None");
		auto ship1 = [&](Vessel *v, const char *icon) {
			if (ui::ListRow ((std::string ("##v") + v->Name ()).c_str (), icon, v->Name (), Where (v).c_str (), card == SHIP && ship == v->Name (), nullptr,
					v == g_focusobj ? ui::ACCENT : ui::TEXT_DIM)) {
				const CelestialBody *r = BodyOf (v);
				if (r && r->Type () == OBJTP_PLANET && (ground || body != r->Name ())) ToGlobe (), ShowBody ((const Planet*)r, true);
				else if (!r || r->Type () != OBJTP_PLANET) ToGlobe (), ShowFar (v);
				if (const Planet *pl = Body ()) Angles ((v->GPos () - pl->GPos ()).unit (), tphi, ttheta);
				card = SHIP, ship = v->Name (), error.clear ();
			}
			uianchor::SetItem (playerui::Anchor (std::string ("shell.ship.") + v->Name ()).c_str ());
		};
		for (Vessel *v : all) ship1 (v, ICON_LC_ROCKET);
		if (const std::vector<Vessel*> st = Stations (); !st.empty ()) {
			ImGui::Dummy (ImVec2 (0, ui::Px (10)));
			ui::SectionHeader ("Stations");
			for (Vessel *v : st) ship1 (v, ICON_LC_SATELLITE);
		}
	}
	used = ImGui::GetCursorPosY () - y0 + ui::Px (32);
	KeepPanel ();
	ui::ScrollFade ();
	ImGui::End ();
}

/// a label, a value beside it, and a dim note after (on the next line where there is no room)
static void CardRow (const char *label, const std::string &value, const char *note = "", ui::Colour c = ui::TEXT)
{
	const float x = ui::Px (130);
	ui::TextDim ("%s", label);
	ImGui::SameLine (x);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col32 (c));
	ImGui::PushTextWrapPos (0.0f);
	ImGui::TextUnformatted (value.c_str ());
	ImGui::PopTextWrapPos ();
	ImGui::PopStyleColor ();
	if (!*note) return;
	ImGui::SameLine ();
	if (ImGui::GetContentRegionAvail ().x < ImGui::CalcTextSize (note).x) ImGui::NewLine (), ImGui::SetCursorPosX (x);
	ui::TextDim ("%s", note);
}

void WorldShell::DrawWorldCard ()
{
	const ::Body *f = Far ();
	const CelestialBody *b = Body ();
	if (!b && !farShip) b = (const CelestialBody*)f;
	if (!b) { card = CONTINUE; ImGui::Dummy (ImVec2 (0, 1)); return; }
	Title (reltravel::Controller::DisplayName (b));
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	for (const worldcard::Row &r : worldcard::Rows (b)) CardRow (r.label.c_str (), r.value, worldcard::Name (r.source));
	const Vessel *v = lastShip.empty () ? nullptr : g_psys->GetVessel (lastShip.c_str ());
	if (!v || v->Destroyed () || v->KillPending ()) v = g_focusobj;
	if (const worldcard::Hover h = worldcard::HoverMargin (v, b); h.ok) {
		ImGui::Dummy (ImVec2 (0, ui::Px (8)));
		ui::SectionHeader (v->Name ());
		CardRow ("Hover margin", worldcard::Text (h), "", h.margin < 0.0 ? ui::WARNING : ui::TEXT);
		uianchor::SetItem ("shell.card.hover");
		uianchor::SetItem (playerui::Anchor (std::string ("shell.card.hover.") + v->Name ()).c_str ());
	}
}

/// the way from the ship flown to a star system's nearest star (0: it is in it)
static double SystemDistance (const CelestialBody *root)
{
	if (!g_focusobj || InSystem (g_focusobj, root)) return 0.0;
	double d = 1e300;
	for (size_t i = 0; i < g_psys->nStar (); i++)
		if (const Star *s = g_psys->GetStar ((int)i); s->System () == root) d = std::min (d, (s->GPos () - g_focusobj->GPos ()).length ());
	return d;
}

static std::string LightYears (double d)
{
	char b[32] = "";
	if (d > 0.0) snprintf (b, sizeof (b), d < 9.995 * LY ? "%.2f ly" : d < 99.95 * LY ? "%.1f ly" : "%.0f ly", d / LY);
	if (d > 999.5 * LY) { // (27,100 ly)
		const int n = (int)std::lround (d / (100.0 * LY)) * 100;
		snprintf (b, sizeof (b), "%d,%03d ly", n / 1000, n % 1000);
	}
	return b;
}

/// the star systems, nearest to the ship flown first
void WorldShell::DrawSystems ()
{
	struct Row { const CelestialBody *root; double d; int ships; };
	std::vector<Row> rows;
	const CelestialBody *shown = System ();
	for (size_t i = 0; i < g_psys->nStar (); i++) {
		const CelestialBody *s = g_psys->GetStar ((int)i)->System ();
		if (std::any_of (rows.begin (), rows.end (), [&](const Row &r) { return r.root == s; })) continue;
		rows.push_back ({ s, SystemDistance (s), 0 });
	}
	for (const Vessel *v : Ships ())
		for (Row &r : rows) if (InSystem (v, r.root)) r.ships++;
	std::stable_sort (rows.begin (), rows.end (), [](const Row &a, const Row &b) { return a.d < b.d; });
	ui::SectionHeader ("Star systems");
	for (const Row &r : rows) {
		const std::string n = reltravel::Controller::SystemName (r.root);
		if (ui::ListRow ((std::string ("##s") + r.root->Name ()).c_str (), r.ships ? ICON_LC_ROCKET : ICON_LC_SUN, n.c_str (), LightYears (r.d).c_str (), r.root == shown, nullptr, r.ships ? ui::ACCENT : ui::TEXT_DIM)) {
			ToGlobe ();
			ShowSystem (r.root);
		}
		uianchor::SetItem (playerui::Anchor ("shell.system." + n).c_str ());
	}
}

void WorldShell::DrawSystemCard ()
{
	const CelestialBody *root = System ();
	Title (reltravel::Controller::SystemName (root));
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	int stars = 0, holes = 0, planets = 0, moons = 0, bases = 0, n = 0;
	for (size_t i = 0; i < g_psys->nStar (); i++)
		if (const Star *s = g_psys->GetStar ((int)i); s->System () == root) (s->Type () == OBJTP_BLACKHOLE ? holes : stars)++;
	for (size_t i = 0; i < g_psys->nPlanet (); i++)
		if (const Planet *p = g_psys->GetPlanet ((int)i); p->System () == root) (p->isMoon () ? moons : planets)++, bases += (int)p->nBase ();
	for (const Vessel *v : Ships ()) n += InSystem (v, root);
	if (const double d = SystemDistance (root); d > 0.0) CardRow ("Distance", LightYears (d));
	if (holes) CardRow (holes == 1 ? "Black hole" : "Black holes", std::to_string (holes));
	if (stars) CardRow ("Stars", std::to_string (stars));
	CardRow ("Planets", std::to_string (planets));
	if (moons) CardRow ("Moons", std::to_string (moons));
	CardRow ("Bases", std::to_string (bases));
	CardRow ("Ships", std::to_string (n));
}

void WorldShell::DrawBaseList (const Base *b)
{
	const Planet *pl = b->RefPlanet ();
	Title (b->Name ());
	ui::TextDim ("%s", pl->Name ());
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	ui::SectionHeader ("Pads and runways");
	if (!b->nPad () && !b->nRwy ()) ui::TextDim ("None");
	const float bh = ImGui::GetFrameHeight () * 1.35f;
	auto row = [&](const Site &s) {
		std::string no = SiteRefusal (s, ""), state = no.empty () ? "Free" : no;
		if (size_t t = no.find ("taken by "); t != std::string::npos) state = no.substr (t + 9);
		const bool sel = site.kind == s.kind && site.index == s.index && site.end == s.end;
		const std::string n = SiteName (s);
		char id[32];
		snprintf (id, sizeof (id), "##site%d.%d.%d", (int)s.kind, s.index, s.end);
		if (ui::ListRow (id, sel ? ICON_LC_CIRCLE_DOT : ICON_LC_CIRCLE, n.c_str (), state.c_str (), sel)) {
			site = s, card = BASE, ship.clear (), error.clear ();
			if (!no.empty () && state != no) if (g_psys->GetVessel (state.c_str ())) ship = state, card = SHIP;
			double lng, lat, h;
			if (s.kind == Site::PAD) b->Pad_EquPos (s.index, lng, lat);
			else {
				const RwySpec *r = b->RwyStatus (s.index);
				if (s.end == 0) launch::RunwayStart (r->lng1, r->lat1, r->lng2, r->lat2, pl->Size (), 150.0, lng, lat, h);
				else launch::RunwayStart (r->lng2, r->lat2, r->lng1, r->lat1, pl->Size (), 150.0, lng, lat, h);
			}
			pivLng = lng, pivLat = lat;
			tgdist = std::min (tgdist, 420.0);
		}
		uianchor::SetItem (playerui::Anchor ("shell.site." + n).c_str ());
	};
	for (DWORD i = 0; i < b->nPad (); i++) { Site s; s.kind = Site::PAD, s.index = (int)i; row (s); }
	for (DWORD i = 0; i < 2 * b->nRwy (); i++) { Site s; s.kind = Site::RUNWAY, s.index = (int)i / 2, s.end = (int)i % 2; row (s); }
	ImGui::Dummy (ImVec2 (0, ui::Px (6)));
	if (ui::SecondaryButton (ICON_LC_HAMMER "  Edit base", ImVec2 (-FLT_MIN, bh))) BuildBase ();
	uianchor::SetItem ("shell.base.change");
}

void WorldShell::DrawPins ()
{
	const Planet *pl = Body ();
	if (!pl || ground) return;
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	ImGuiIO &io = ImGui::GetIO ();
	const Vector cam (g_camera->GPos ());
	const Vector c (cam - pl->GPos ());
	auto visible = [&](const Vector &gp) { // (on this side: over the horizon)
		Vector r (gp - pl->GPos ());
		const double R = pl->Size () * 0.9995;
		if (r.length () > pl->Size () * 1.002) { // (up high: hidden only behind the disc)
			Vector d (gp - cam);
			const double u = dotp (pl->GPos () - cam, d) / dotp (d, d);
			return u <= 0.0 || u >= 1.0 || (cam + d * u - pl->GPos ()).length () > R;
		}
		return dotp (r.unit (), c) > R * 1.01;
	};
	struct Pin { ImVec2 p; std::string name, sub; const Base *b; Vessel *v; double rank; };
	std::vector<Pin> pins;
	const std::vector<Vessel*> all = Ships ();
	for (DWORD i = 0; i < pl->nBase (); i++) {
		const Base *b = pl->GetBase (i);
		Pin p;
		if (!visible (b->GPos ()) || !Project (b->GPos (), p.p) || Covered (p.p)) continue;
		int n = 0;
		for (const Vessel *v : all) if (BaseOf (v) == b) n++;
		p.name = b->Name (), p.b = b, p.v = nullptr;
		if (n) p.sub = n == 1 ? "1 ship" : std::to_string (n) + " ships";
		p.rank = 1000.0 * n + (b->Stock () ? 0.0 : 500.0) + b->nPad () + 3.0 * b->nRwy ();
		pins.push_back (p);
	}
	std::vector<Vessel*> flying (all);
	for (Vessel *v : Stations ()) flying.push_back (v);
	for (Vessel *v : flying) {
		Pin p;
		if (BaseOf (v) || (v->GPos () - pl->GPos ()).length () > pl->Size () * 6.0 || !visible (v->GPos ()) || !Project (v->GPos (), p.p) || Covered (p.p)) continue;
		p.name = v->Name (), p.sub = Where (v), p.b = nullptr, p.v = v, p.rank = 5000.0;
		pins.push_back (p);
	}
	std::stable_sort (pins.begin (), pins.end (), [](const Pin &a, const Pin &b) { return a.rank > b.rank; });

	const ui::Fonts &f = ui::GetFonts ();
	const bool free = page == MAP && !ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow) && !ImGui::IsAnyItemActive ();
	int hover = -1;
	float hd = ui::Px (16);
	for (size_t i = 0; free && i < pins.size (); i++) {
		float d = std::hypot (pins[i].p.x - io.MousePos.x, pins[i].p.y - io.MousePos.y);
		if (d < hd) hd = d, hover = (int)i;
	}
	std::vector<ImVec4> placed;
	auto hits = [&](const ImVec4 &r) {
		for (const ImVec4 &q : placed) if (r.x < q.z && r.z > q.x && r.y < q.w && r.w > q.y) return true;
		return false;
	};
	for (const Pin &p : pins) { const float r = ui::Px (p.rank >= 500 ? 14 : 6); placed.push_back (ImVec4 (p.p.x - r, p.p.y - r, p.p.x + r, p.p.y + r)); }
	for (const ImVec4 &r : panels) placed.push_back (r); // (labels keep off the panels)
	int labels = 0;
	for (int pass = 0; pass < 2; pass++)
	for (size_t i = 0; i < pins.size (); i++) {
		if ((pass == 0) != ((int)i == hover)) continue; // (the one under the pointer keeps its label)
		const Pin &p = pins[i];
		const bool hot = (int)i == hover, mine = p.rank >= 500.0;
		const ImU32 ring = ui::Col32 (hot || mine ? ui::ACCENT : ui::TEXT, hot || mine ? 1.0f : 0.85f);
		if (mine || hot) {
			dl->AddCircleFilled (p.p, ui::Px (13), ui::Col32 (ui::PANEL, 0.95f), 24);
			dl->AddCircle (p.p, ui::Px (13), ring, 24, ui::Px (1.8f));
			ui::PushFont (f.body, ui::SIZE_BODY - 1.0f);
			const char *ic = p.v ? p.v->GetEnableFocus () ? ICON_LC_ROCKET : ICON_LC_SATELLITE : ICON_LC_MAP_PIN;
			ImVec2 is = ImGui::CalcTextSize (ic);
			dl->AddText (ImVec2 (p.p.x - is.x * 0.5f, p.p.y - is.y * 0.5f), ring, ic);
			ui::PopFont ();
		} else {
			dl->AddCircleFilled (p.p, ui::Px (4.5f), ui::Col32 (ui::PANEL, 0.9f), 16);
			dl->AddCircle (p.p, ui::Px (4.5f), ring, 16, ui::Px (1.6f));
		}
		uianchor::Set (playerui::Anchor ((p.v ? "shell.pin.ship." : "shell.pin.") + p.name).c_str (), p.p.x, p.p.y);
		if (!hot && !mine && labels >= 14) continue;
		ui::PushFont (f.medium, ui::SIZE_BODY - 1.0f);
		const ImVec2 ts = ImGui::CalcTextSize (p.name.c_str ());
		ui::PopFont ();
		ui::PushFont (f.body, ui::SIZE_SMALL);
		const ImVec2 ss = p.sub.empty () ? ImVec2 (0, 0) : ImGui::CalcTextSize (p.sub.c_str ());
		ui::PopFont ();
		const float pad = ui::Px (9), bw = std::max (ts.x, ss.x) + 2 * pad, bh = ts.y + ss.y + ui::Px (10), off = ui::Px (mine || hot ? 19 : 10);
		bool done = false;
		for (int side = 0; side < 2 && !done; side++) {
			const float bx = side ? p.p.x - off - bw : p.p.x + off, by = p.p.y - bh * 0.5f;
			const ImVec4 r (bx, by, bx + bw, by + bh);
			if (!hot && hits (r)) continue;
			placed.push_back (r);
			dl->AddRectFilled (ImVec2 (r.x, r.y), ImVec2 (r.z, r.w), ui::Col32 (ui::PANEL, 0.92f), ui::Px (5));
			ui::PushFont (f.medium, ui::SIZE_BODY - 1.0f);
			dl->AddText (ImVec2 (bx + pad, by + ui::Px (5)), ui::Col32 (ui::TEXT), p.name.c_str ());
			ui::PopFont ();
			ui::PushFont (f.body, ui::SIZE_SMALL);
			if (!p.sub.empty ()) dl->AddText (ImVec2 (bx + pad, by + ui::Px (5) + ts.y), ui::Col32 (ui::TEXT_DIM), p.sub.c_str ());
			ui::PopFont ();
			done = true, labels++;
		}
	}
	// the place chosen
	if (card == PLACE && site.kind == Site::GROUND) {
		Vector g;
		ImVec2 s;
		pl->EquatorialToGlobal (site.lng, site.lat, pl->Size (), g);
		if (visible (g) && Project (g, s)) {
			dl->AddCircle (s, ui::Px (9), ui::Col32 (ui::ACCENT), 24, ui::Px (2));
			dl->AddCircleFilled (s, ui::Px (3), ui::Col32 (ui::ACCENT), 12);
		}
	}
	// a click (not a drag): a pin, or the ground
	if (free && !dragged && ImGui::IsMouseReleased (ImGuiMouseButton_Left)) {
		if (hover >= 0) {
			if (pins[hover].b) ToBase (pins[hover].b);
			else card = SHIP, ship = pins[hover].v->Name (), error.clear ();
		} else {
			double lng, lat;
			if (PickGround (io.MousePos, lng, lat)) {
				site = Site ();
				site.kind = Site::GROUND, site.lng = lng, site.lat = lat;
				card = PLACE, ship.clear (), error.clear ();
			}
		}
	}
}

void WorldShell::DrawSites ()
{
	Planet *pl = Body ();
	if (!pl) return;
	const Base *b = TheBase ();
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	ImGuiIO &io = ImGui::GetIO ();
	const ui::Fonts &f = ui::GetFonts ();
	const bool free = page == MAP && !ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow) && !ImGui::IsAnyItemActive ();
	const double R = pl->Size ();
	struct Spot { ImVec2 p; std::string name, sub; Site s; Vessel *v; double d; };
	std::vector<Spot> spots;
	auto add = [&](double lng, double lat, double up, const std::string &name, const std::string &sub, const Site &s, Vessel *v) {
		Spot t;
		Vector g;
		if (v) g = v->GPos ();
		else pl->EquatorialToGlobal (lng, lat, R + Height (pl, lng, lat) + up, g);
		if (!Project (g, t.p) || t.p.x < 0 || t.p.x > W || t.p.y < 0 || t.p.y > H || Covered (t.p)) return;
		t.name = name, t.sub = sub, t.s = s, t.v = v, t.d = (g - g_camera->GPos ()).length ();
		if (t.d < 15e3) spots.push_back (t);
	};
	const std::vector<Vessel*> all = Ships ();
	for (Vessel *v : all) {
		const SurfParam *sp = v->GetSurfParam ();
		if (sp && sp->ref == pl) add (0, 0, 0, v->Name (), "Select ship", Site (), v);
	}
	if (b) {
		for (DWORD i = 0; i < b->nPad (); i++) {
			Site s;
			s.kind = Site::PAD, s.index = (int)i;
			if (!SiteRefusal (s, "").empty ()) continue; // (a ship is on it: its own mark)
			double lng, lat;
			b->Pad_EquPos (i, lng, lat);
			add (lng, lat, 0, SiteName (s), "", s, nullptr);
		}
		for (DWORD i = 0; i < 2 * b->nRwy (); i++) {
			Site s;
			s.kind = Site::RUNWAY, s.index = (int)i / 2, s.end = (int)i % 2;
			const RwySpec *r = b->RwyStatus (s.index);
			double lng, lat, h;
			if (s.end == 0) launch::RunwayStart (r->lng1, r->lat1, r->lng2, r->lat2, R, 100.0, lng, lat, h);
			else launch::RunwayStart (r->lng2, r->lat2, r->lng1, r->lat1, R, 100.0, lng, lat, h);
			if (SiteRefusal (s, "").empty ()) add (lng, lat, 0, SiteName (s), "", s, nullptr);
		}
	}
	int hover = -1;
	float hd = ui::Px (26);
	for (size_t i = 0; free && i < spots.size (); i++) {
		float d = std::hypot (spots[i].p.x - io.MousePos.x, spots[i].p.y - io.MousePos.y);
		if (d < hd) hd = d, hover = (int)i;
	}
	for (size_t i = 0; i < spots.size (); i++) {
		const Spot &t = spots[i];
		const bool sel = t.v ? card == SHIP && ship == t.v->Name () : site.kind == t.s.kind && site.index == t.s.index && site.end == t.s.end && site.kind != Site::NONE;
		const bool hot = (int)i == hover;
		const ui::Colour c = t.v ? ui::SUCCESS : sel || hot ? ui::ACCENT : ui::TEXT;
		const float r = ui::Px (sel || hot || t.v ? 13 : 9);
		dl->AddCircleFilled (t.p, r, ui::Col32 (ui::PANEL, 0.9f), 24);
		dl->AddCircle (t.p, r, ui::Col32 (c), 24, ui::Px (sel ? 2.6f : 1.7f));
		ui::PushFont (f.body, t.v || sel || hot ? ui::SIZE_BODY - 1.0f : ui::SIZE_SMALL - 1.0f);
		const char *ic = t.v ? ICON_LC_ROCKET : t.s.kind == Site::RUNWAY ? ICON_LC_PLANE_TAKEOFF : ICON_LC_PLUS;
		ImVec2 is = ImGui::CalcTextSize (ic);
		dl->AddText (ImVec2 (t.p.x - is.x * 0.5f, t.p.y - is.y * 0.5f), ui::Col32 (c), ic);
		ui::PopFont ();
		uianchor::Set (playerui::Anchor ((t.v ? "shell.spot.ship." : "shell.spot.") + t.name).c_str (), t.p.x, t.p.y);
		if (!t.v && !sel && !hot && t.d > 3.0 * gdist) continue;
		ui::PushFont (f.medium, ui::SIZE_BODY - 1.0f);
		const ImVec2 ts = ImGui::CalcTextSize (t.name.c_str ());
		ui::PopFont ();
		ui::PushFont (f.body, ui::SIZE_SMALL);
		const ImVec2 ss = t.sub.empty () || !hot ? ImVec2 (0, 0) : ImGui::CalcTextSize (t.sub.c_str ());
		ui::PopFont ();
		const float pad = ui::Px (8), bx = t.p.x + r + ui::Px (6), bw = std::max (ts.x, ss.x) + 2 * pad, bh = ts.y + ss.y + ui::Px (8), by = t.p.y - bh * 0.5f;
		dl->AddRectFilled (ImVec2 (bx, by), ImVec2 (bx + bw, by + bh), ui::Col32 (ui::PANEL, 0.9f), ui::Px (5));
		ui::PushFont (f.medium, ui::SIZE_BODY - 1.0f);
		dl->AddText (ImVec2 (bx + pad, by + ui::Px (4)), ui::Col32 (ui::TEXT), t.name.c_str ());
		ui::PopFont ();
		if (ss.y > 0) {
			ui::PushFont (f.body, ui::SIZE_SMALL);
			dl->AddText (ImVec2 (bx + pad, by + ui::Px (4) + ts.y), ui::Col32 (ui::TEXT_DIM), t.sub.c_str ());
			ui::PopFont ();
		}
	}
	if (site.kind == Site::GROUND) {
		Vector g;
		ImVec2 s;
		pl->EquatorialToGlobal (site.lng, site.lat, R + Height (pl, site.lng, site.lat), g);
		if (Project (g, s)) {
			dl->AddCircle (s, ui::Px (12), ui::Col32 (ui::ACCENT), 24, ui::Px (2.4f));
			dl->AddCircleFilled (s, ui::Px (3), ui::Col32 (ui::ACCENT), 12);
		}
	}
	if (free && !dragged && ImGui::IsMouseReleased (ImGuiMouseButton_Left)) {
		if (hover >= 0 && spots[hover].v) card = SHIP, ship = spots[hover].v->Name (), error.clear ();
		else if (hover >= 0) site = spots[hover].s, card = BASE, ship.clear (), error.clear ();
		else {
			double lng, lat;
			if (PickGround (io.MousePos, lng, lat)) site = Site (), site.kind = Site::GROUND, site.lng = lng, site.lat = lat, card = PLACE, ship.clear (), error.clear ();
		}
	}
}

void WorldShell::DrawRight ()
{
	// (a ship being changed: a place clicked is where it is to go, its card stays; another ship clicked is the one to go to, or else that one's card)
	if (!edit.ship.empty ()) {
		if (card == SHIP && ship != edit.ship && edit.tab == 0 && edit.to == edit.SHIP) edit.mate = ship, edit.port = edit.theirs = -1, ship = edit.ship, card = EDIT;
		else if (card == SHIP && ship != edit.ship) edit.ship.clear ();
		else card = EDIT;
	}
	if ((card == SHIP || card == EDIT) && !ship.empty ()) lastShip = ship; // (however it was chosen)
	const float w = ui::Px (card == CONTINUE || card == SHIP || card == EDIT ? 442 : 400), x = W - ui::Px (42) - w, y = ui::Px (99);
	const bool list = card == BASE || card == PLACE || card == ORBIT || card == WHERE;
	playerui::Begin ("##shellright", x, y, w, list ? H - y - ui::Px (150) : 0.0f);
	KeepPanel ();
	switch (card) {
	case CONTINUE: DrawContinue (); break;
	case SHIP: DrawShipCard (); break;
	case EDIT: DrawEdit (); break;
	case WHERE: DrawWhere (); break;
	case DATE: DrawDate (); break;
	case SYSTEM: DrawSystemCard (); break;
	case WORLD: DrawWorldCard (); break;
	case ORBIT: DrawOrbitForm (); DrawPut (); break;
	case BASE:
		if (site.kind == Site::NONE) { Title ("Place ship"); ui::TextDim ("All pads occupied"); break; }
		Title (SiteName (site));
		{
			const std::string no = SiteRefusal (site, "");
			ui::TextDim ("%s", no.empty () ? base.c_str () : Capital (no).c_str ());
		}
		DrawPut ();
		break;
	case PLACE: {
		Title ("Selected location");
		const std::string no = SiteRefusal (site, "");
		ui::TextDim ("%s%s%s", Coord (site.lng, site.lat).c_str (), no.empty () ? "" : ". ", Capital (no).c_str ());
		if (!ground && Remote (Body ()).empty ()) {
			ImGui::Dummy (ImVec2 (0, ui::Px (4)));
			if (ui::SecondaryButton (ICON_LC_MAP_PIN "  Zoom in", ImVec2 (-FLT_MIN, ImGui::GetFrameHeight () * 1.35f))) When (Body (), site.lng, site.lat, [this, lng = site.lng, lat = site.lat] { ShowPlace (lng, lat); });
			uianchor::SetItem ("shell.nearby");
		}
		DrawPut ();
	} break;
	}
	ImGui::End ();
}

void WorldShell::DrawContinue ()
{
	const float w = ImGui::GetContentRegionAvail ().x;
	Vessel *v = g_focusobj;
	const bool lost = v->Destroyed () || v->KillPending ();
	const shiplist::Ship *k = v->ClassName () ? shiplist::Find (ships, v->ClassName ()) : nullptr;
	pics.Draw (!picture.empty () ? picture : k ? k->picture : "", w, w * 9 / 16, ICON_LC_ROCKET, ui::Px (8));
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	ImVec2 p = ImGui::GetCursorScreenPos ();
	playerui::Spaced (first ? "STARTING SHIP" : "CONTINUE", ui::Px (2.4f), ui::Col32 (ui::ACCENT), ui::SIZE_SMALL, p);
	ImGui::Dummy (ImVec2 (0, ui::Px (18)));
	const std::string where = Where (v);
	if (lost) {
		Title (std::string (v->Name ()) + " lost");
		ImGui::Dummy (ImVec2 (0, ui::Px (8)));
		if (Big (ICON_LC_ROCKET "   Place ship") || primary) card = WHERE, primary = false;
		uianchor::SetItem ("shell.stepin");
		return;
	}
	Title (std::string (v->Name ()) + ", " + where);
	{
		std::string t = k ? k->title : "";
		const SurfParam *sp = v->GetSurfParam ();
		if (sp && v->GetStatus () != FLIGHTSTATUS_LANDED) {
			char b[64];
			snprintf (b, sizeof (b), sp->alt < 1e5 ? "%.1f km" : "%.0f km", sp->alt * 1e-3);
			t += (t.empty () ? "" : ", ") + std::string (b);
		}
		Wrapped (t, ui::TEXT_DIM);
	}
	ImGui::Dummy (ImVec2 (0, ui::Px (8)));
	if (Big (first ? ICON_LC_PLAY "   Fly" : ICON_LC_PLAY "   Resume") || primary) {
		uianchor::SetItem ("shell.stepin");
		WhenAt (v, [this] { StepIn (g_focusobj, !first); });
		return;
	}
	uianchor::SetItem ("shell.stepin");
}

void WorldShell::DrawShipCard ()
{
	Vessel *v = g_psys->GetVessel (ship.c_str ());
	if (!v || v->Destroyed () || v->KillPending ()) { card = CONTINUE, ship.clear (); ImGui::Dummy (ImVec2 (0, 1)); return; }
	const float w = ImGui::GetContentRegionAvail ().x;
	const shiplist::Ship *k = v->ClassName () ? shiplist::Find (ships, v->ClassName ()) : nullptr;
	pics.Draw (k ? k->picture : "", w, w * 9 / 16, v->GetEnableFocus () ? ICON_LC_ROCKET : ICON_LC_SATELLITE, ui::Px (8));
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	Title (v->Name ());
	Wrapped ((k ? k->title : std::string (v->ClassName () ? v->ClassName () : "")) + ", " + Where (v) + (v->GetStatus () == FLIGHTSTATUS_LANDED ? ", landed" : ""), ui::TEXT_DIM);
	ImGui::Dummy (ImVec2 (0, ui::Px (8)));
	const bool mine = v->GetEnableFocus (); // (nobody flies a station)
	if (mine && (Big (ICON_LC_PLAY "   Fly") || primary)) {
		uianchor::SetItem ("shell.getin");
		WhenAt (v, [this, n = ship] { if (Vessel *v = g_psys->GetVessel (n.c_str ()); v && !v->KillPending ()) StepIn (v, true); });
		return;
	}
	if (mine) uianchor::SetItem ("shell.getin");
	if (Big (ICON_LC_PENCIL "   Edit ship", false)) { BeginEdit (v); return; }
	uianchor::SetItem ("shell.ship.change");
	const SurfParam *sp = v->GetSurfParam ();
	if (!ground && sp && sp->ref == Body () && v->GetStatus () == FLIGHTSTATUS_LANDED && Remote (sp->ref).empty ()) {
		if (Big (ICON_LC_MAP_PIN "   Zoom in", false))
			WhenAt (v, [this, n = ship] { if (const Vessel *v = g_psys->GetVessel (n.c_str ())) SeeShip (v), ship = n, card = SHIP; });
		uianchor::SetItem ("shell.ship.nearby");
	}
}

void WorldShell::DrawWhere ()
{
	Title ("Place ship");
	if (body.empty ()) { ui::TextDim ("Select a planet or moon"); return; }
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	const float bh = ImGui::GetFrameHeight () * 1.35f;
	if (ui::SecondaryButton ((std::string (ICON_LC_ORBIT) + "  " + body + " orbit").c_str (), ImVec2 (-FLT_MIN, bh))) {
		card = ORBIT;
		site = Site ();
		site.kind = Site::ORBIT;
		const Planet *pl = Body ();
		altKm = pl && pl->HasAtmosphere () ? std::max (100.0, std::ceil (pl->AtmAltLimit () * 1.5e-4) * 10.0) : 100.0;
		if (body == "Earth") altKm = 300.0;
	}
	uianchor::SetItem ("shell.where.orbit");
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	DrawBases (0);
}

/// the body's bases, to go to one (h: the list's height, 0 all there is)
void WorldShell::DrawBases (float h)
{
	ui::SectionHeader ((body + " bases").c_str ());
	const Planet *pl = Body ();
	ImGui::BeginChild ("##wherebases", ImVec2 (0, h));
	if (pl && !pl->nBase ()) ui::TextDim ("None");
	for (DWORD i = 0; pl && i < pl->nBase (); i++) {
		const Base *b = pl->GetBase (i);
		char d[32];
		snprintf (d, sizeof (d), "%d pad%s", (int)b->nPad (), b->nPad () == 1 ? "" : "s");
		if (ui::ListRow ((std::string ("##wb") + b->Name ()).c_str (), ICON_LC_MAP_PIN, b->Name (), d, false)) {
			ToBase (b);
			break;
		}
		uianchor::SetItem (playerui::Anchor (std::string ("shell.where.") + b->Name ()).c_str ());
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
}

void WorldShell::DrawOrbitForm ()
{
	Title (body + " orbit");
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	auto field = [&](const char *label, const char *id, const char *anchor, double *v, double lo, double hi, const char *fmt) {
		ImGui::AlignTextToFramePadding ();
		ImGui::TextUnformatted (label);
		ImGui::SameLine (ui::Px (140));
		ImGui::SetNextItemWidth (-FLT_MIN);
		if (ImGui::InputDouble (id, v, 0, 0, fmt)) *v = std::clamp (*v, lo, hi), error.clear ();
		uianchor::SetItem (anchor);
	};
	field ("Altitude", "##salt", "shell.orbit.alt", &altKm, 1.0, 1e7, "%.0f km");
	field ("Inclination", "##sinc", "shell.orbit.inc", &incDeg, 0.0, 180.0, "%.1f\xC2\xB0");
}

void WorldShell::DrawPut ()
{
	ImGui::Dummy (ImVec2 (0, ui::Px (4)));
	ui::SectionHeader ("Ship");
	const int need = site.kind == Site::PAD ? shiplist::PAD : site.kind == Site::RUNWAY ? shiplist::RUNWAY : site.kind == Site::ORBIT ? shiplist::ORBIT : shiplist::GROUND;
	const float footer = ImGui::GetFrameHeight () * 3.05f + ui::Px (30) + (error.empty () ? 0.0f : ImGui::GetTextLineHeightWithSpacing () * 2);
	auto fits = [&](const shiplist::Ship &s) { return (s.where & need) != 0; };
	if (shipSel >= (int)ships.size () || !fits (ships[shipSel]))
		for (shipSel = 0; shipSel < (int)ships.size () && !fits (ships[shipSel]);) shipSel++;
	ImGui::BeginChild ("##puts", ImVec2 (0, -footer));
	const ui::Fonts &f = ui::GetFonts ();
	for (int i = 0; i < (int)ships.size (); i++) {
		const shiplist::Ship &s = ships[i];
		if (!fits (s)) continue;
		const float rh = ui::Px (68), rw = ImGui::GetContentRegionAvail ().x;
		ImGui::PushID (i);
		ImVec2 p = ImGui::GetCursorScreenPos ();
		if (ImGui::InvisibleButton ("##put", ImVec2 (rw, rh))) shipSel = i, error.clear ();
		ui::ReportItem (s.title.c_str ());
		uianchor::SetItem (playerui::Anchor ("shell.put." + s.cls).c_str ());
		const bool sel = i == shipSel, hov = ImGui::IsItemHovered ();
		ImDrawList *dl = ImGui::GetWindowDrawList ();
		if (sel || hov) dl->AddRectFilled (p, ImVec2 (p.x + rw, p.y + rh), sel ? ui::Col32 (ui::ACCENT, 0.28f) : ui::Col32 (ui::TEXT, 0.05f), ui::Px (6));
		if (sel) dl->AddRectFilled (p, ImVec2 (p.x + ui::Px (3), p.y + rh), ui::Col32 (ui::ACCENT), ui::Px (2));
		const ImVec2 next = ImGui::GetCursorScreenPos ();
		ImGui::SetCursorScreenPos (ImVec2 (p.x + ui::Px (9), p.y + ui::Px (7)));
		pics.Draw (s.picture, ui::Px (96), ui::Px (54), ICON_LC_ROCKET, ui::Px (5));
		ImGui::SetCursorScreenPos (next);
		ImGui::Dummy (ImVec2 (0, 0));
		ui::PushFont (f.medium, ui::SIZE_BODY);
		dl->AddText (ImVec2 (p.x + ui::Px (117), p.y + ui::Px (14)), ui::Col32 (ui::TEXT), s.title.c_str ());
		ui::PopFont ();
		ui::PushFont (f.body, ui::SIZE_SMALL + 0.5f);
		dl->PushClipRect (p, ImVec2 (p.x + rw, p.y + rh), true);
		dl->AddText (ImVec2 (p.x + ui::Px (117), p.y + ui::Px (36)), ui::Col32 (sel ? ui::TEXT : ui::TEXT_DIM), s.line.c_str ());
		dl->PopClipRect ();
		ui::PopFont ();
		ImGui::PopID ();
	}
	ui::ScrollFade ();
	ImGui::EndChild ();
	const bool ok = shipSel < (int)ships.size () && SiteRefusal (site, "").empty ();
	if (!error.empty ()) Wrapped (error, ui::WARNING), uianchor::SetItem ("shell.put.error");
	ImGui::Dummy (ImVec2 (0, ui::Px (2)));
	ImGui::BeginDisabled (!ok);
	bool in = Big (ICON_LC_PLAY "   Place and fly") || (primary && ok);
	uianchor::SetItem ("shell.put.go");
	bool only = Big (ICON_LC_PLUS "   Place only", false);
	uianchor::SetItem ("shell.put.only");
	ImGui::EndDisabled ();
	if (in || only) {
		const Planet *pl = Body ();
		double lng = site.lng, lat = site.lat;
		if (const Base *b = site.kind == Site::PAD || site.kind == Site::RUNWAY ? TheBase () : nullptr) b->EquPos (lng, lat);
		When (site.kind == Site::ORBIT ? nullptr : pl, lng, lat, [this, in, s = site, b = base, p = body] {
			if (s.kind == site.kind && s.index == site.index && s.end == site.end && s.lng == site.lng && s.lat == site.lat && b == base && p == body) Put (in);
		});
	}
}

void WorldShell::DrawDock ()
{
	struct Item { const char *icon, *label, *anchor; bool active; };
	const Item items[] = {
		{ ICON_LC_MAP, "Map", "shell.dock.map", page == MAP && (card == CONTINUE || card == SHIP || card == EDIT || card == DATE || card == SYSTEM || card == WORLD) },
		{ ICON_LC_ROCKET, "Place ship", "shell.dock.put", page == MAP && (card == BASE || card == PLACE || card == WHERE || card == ORBIT) },
		{ ICON_LC_HAMMER, "Build base", "shell.dock.build", false },
		{ ICON_LC_FLAG, "Missions", "shell.dock.missions", page == MISSIONS },
		{ ICON_LC_HISTORY, "Worlds", "shell.dock.saves", page == WORLDS },
	};
	const int n = 5;
	const float iw = ui::Px (138), ih = ui::Px (66), pad = ui::Px (9), w = n * iw + 2 * pad;
	const ui::Fonts &f = ui::GetFonts ();
	ImGui::PushStyleVar (ImGuiStyleVar_ItemSpacing, ImVec2 (0, 0));
	playerui::Begin ("##shelldock", (W - w) * 0.5f, H - ui::Px (45) - ih - 2 * pad, w, ih + 2 * pad);
	KeepPanel ();
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	const ImVec2 o = ImGui::GetWindowPos ();
	int hit = -1;
	for (int i = 0; i < n; i++) {
		const ImVec2 p (o.x + pad + i * iw, o.y + pad), q (p.x + iw, p.y + ih);
		ImGui::SetCursorScreenPos (p);
		ImGui::PushID (i);
		if (ImGui::InvisibleButton ("##dock", ImVec2 (iw, ih))) hit = i;
		ImGui::PopID ();
		ui::ReportItem (items[i].label);
		uianchor::SetItem (items[i].anchor);
		const bool hov = ImGui::IsItemHovered () || ImGui::IsItemFocused ();
		if (items[i].active) {
			dl->AddRectFilled (p, q, ui::Col32 (ui::ACCENT, 0.28f), ui::Px (6));
			dl->AddRectFilled (ImVec2 (p.x, q.y - ui::Px (3)), q, ui::Col32 (ui::ACCENT), ui::Px (2));
		} else if (hov) dl->AddRectFilled (p, q, ui::Col32 (ui::TEXT, 0.07f), ui::Px (6));
		ui::PushFont (f.body, ui::SIZE_LARGE + 3.0f);
		ImVec2 is = ImGui::CalcTextSize (items[i].icon);
		dl->AddText (ImVec2 ((p.x + q.x - is.x) * 0.5f, p.y + ui::Px (8)), ui::Col32 (ui::TEXT), items[i].icon);
		ui::PopFont ();
		ui::PushFont (f.medium, ui::SIZE_BODY - 1.0f);
		ImVec2 ts = ImGui::CalcTextSize (items[i].label);
		dl->AddText (ImVec2 ((p.x + q.x - ts.x) * 0.5f, p.y + ui::Px (38)), ui::Col32 (ui::TEXT), items[i].label);
		ui::PopFont ();
	}
	ImGui::End ();
	ImGui::PopStyleVar ();
	if (hit >= 0 && hit <= 2) edit.ship.clear ();
	switch (hit) {
	case 0: page = MAP; ToGlobe (); break;
	case 1: page = MAP; if (ground) { if (const Base *b = TheBase ()) { if (site.kind == Site::NONE) ChooseFirstFree (b); card = BASE; } else card = PLACE; } else card = WHERE; ship.clear (); break;
	case 2: page = MAP; BuildBase (); break;
	case 3: page = MISSIONS; break;
	case 4:
		if (!worldsWin) worldsWin = std::make_unique<WorldsWindow> (orbiter);
		worldsWin->Show ();
		page = WORLDS;
		break;
	}
}

void WorldShell::DrawToast ()
{
	if (toast.empty ()) return;
	const double now = ImGui::GetTime ();
	if (toastUntil == 0.0) toastUntil = now + (toastBad ? 15.0 : 5.0);
	if (now > toastUntil) { toast.clear (); return; }
	const ImVec2 ts = ImGui::CalcTextSize (toast.c_str ());
	const float w = ts.x + ui::Px (36), h = ts.y + ui::Px (32);
	playerui::Begin ("##shelltoast", (W - w) * 0.5f, H - ui::Px (150) - h, w, h, 1.0f);
	ImGui::PushStyleColor (ImGuiCol_Text, ui::Col (toastBad ? ui::WARNING : ui::TEXT));
	ImGui::TextUnformatted (toast.c_str ());
	ImGui::PopStyleColor ();
	uianchor::SetItem ("shell.toast");
	ImGui::End ();
}
