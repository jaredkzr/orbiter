// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [basebuilder] M5: the builder mode overlay (BuilderView.h).

#include "BuilderView.h"
#include "Orbiter.h"
#include "Psys.h"
#include "Planet.h"
#include "Base.h"
#include "Vessel.h"
#include "elevmgr.h"
#include "VectorMap.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include "imgui_extras.h" // (ImGui::ImageButton of a surface)
#include <algorithm>
#include <cmath>

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;
extern Camera *g_camera;

const double BuilderView::DIST_MIN = 30.0, BuilderView::DIST_MAX = 3000.0, BuilderView::DIST0 = 400.0;
const double BuilderView::ELEV_MIN = 10.0 * RAD, BuilderView::ELEV_MAX = 85.0 * RAD, BuilderView::ELEV0 = 45.0 * RAD;

namespace {
// a point's position in its planet's frame (Orbiter's: x towards lng 0, y north, z towards lng 90 deg... left-handed)
Vector PlanetPos (double lng, double lat, double rad)
{
	return Vector (rad * cos (lat) * cos (lng), rad * sin (lat), rad * cos (lat) * sin (lng));
}
// the local horizon frame at lng, lat (columns: south, up, east), as Camera::SetGroundMode
Matrix Horizon (double lng, double lat)
{
	double clng = cos (lng), slng = sin (lng), clat = cos (lat), slat = sin (lat);
	return Matrix (clng*slat, clng*clat, -slng,
	               -clat,     slat,       0,
	               slng*slat, slng*clat,  clng);
}
double Elevation (const Planet *pl, double lng, double lat)
{
	const ElevationManager *em = pl ? pl->ElevMgr () : nullptr;
	return em ? em->Elevation (lat, lng) : 0.0;
}
double Wrap (double lng) { while (lng > Pi) lng -= Pi2; while (lng <= -Pi) lng += Pi2; return lng; }
} // namespace

BuilderView::BuilderView (): ImGuiDialog ("Builder")
{
	active = true; // (drawn every frame: nothing while off)
}

BuilderView::~BuilderView () {}

Planet *BuilderView::Body () const
{
	return body.empty () ? nullptr : g_psys->GetPlanet (body.c_str ());
}

void BuilderView::SetOn (bool o)
{
	if (o == on || !g_focusobj || !g_camera) return;
	if (o) {
		saved.target = g_camera->Target ();
		saved.external = g_camera->IsExternal ();
		saved.extmode = g_camera->GetExtMode ();
		saved.dist = g_camera->Distance () / std::max (1.0, saved.target->Size ());
		saved.phi = g_camera->Phi (), saved.theta = g_camera->Theta ();
		// the focus's body (or the body it is nearest), the pivot under the focus
		const SurfParam *sp = g_focusobj->GetSurfParam ();
		const CelestialBody *ref = sp ? sp->ref : g_focusobj->ElRef ();
		if (!ref || ref->Type () != OBJTP_PLANET || !((const Planet*)ref)->HasSurface ()) return;
		body = ref->Name ();
		if (sp) pivLng = sp->lng, pivLat = sp->lat;
		else { double rad; ref->GlobalToEquatorial (g_focusobj->GPos (), pivLng, pivLat, rad); }
		dist = DIST0, az = 0.0, elev = ELEV0;
		step = 0;
		base.clear ();
		message.clear ();
		mapDirty = true;
		if (!g_camera->IsExternal ()) g_pOrbiter->SetView (g_focusobj, 1);
		on = true;
		PlaceCamera ();
		g_camera->CancelBlend (); // (a tool: at once)
	} else {
		on = false;
		if (saved.target) {
			g_pOrbiter->SetView (saved.target, saved.external ? 1 : 0);
			if (saved.external) {
				g_camera->SetTrackMode (saved.extmode);
				g_camera->SetExtView (saved.dist, saved.phi, saved.theta);
			}
			g_camera->CancelBlend ();
		}
	}
}

void BuilderView::Key (int key, bool ctrl, bool shift)
{
	(void)shift;
	if (key == OAPI_KEY_ESCAPE) { SetOn (false); return; }
	(void)ctrl; // (the place step's keys: BuilderView placing, M5 Task 4)
}

BuilderState BuilderView::State () const
{
	BuilderState s;
	s.on = on;
	if (!on) return s;
	s.step = step;
	s.body = body;
	s.base = base;
	return s;
}

void BuilderView::PlaceCamera ()
{
	Planet *pl = Body ();
	if (!pl) return;
	double R = pl->Size ();
	double rp = R + Elevation (pl, pivLng, pivLat);
	Vector P (PlanetPos (pivLng, pivLat, rp));
	// the eye: distance from the pivot, at the azimuth (clockwise from north) and elevation (horizon frame: x south, y up, z east)
	Vector off (-cos (elev) * cos (az), sin (elev), cos (elev) * sin (az));
	Vector E (P + mul (Horizon (pivLng, pivLat), off * dist));
	double r = E.length ();
	double lng = atan2 (E.z, E.x), lat = asin (std::clamp (E.y / r, -1.0, 1.0));
	double floor = R + Elevation (pl, lng, lat) + 5.0; // (never in a hill between)
	if (r < floor) E *= floor / r, r = floor;
	Vector d (tmul (Horizon (lng, lat), (P - E).unit ()));
	double tht = asin (std::clamp (d.y, -1.0, 1.0)), phi = atan2 (-d.x, d.z);
	g_camera->SetGroundView (pl, lng, lat, r - R, phi, tht);
}

void BuilderView::MouseCamera ()
{
	ImGuiIO &io = ImGui::GetIO ();
	ImGui::SetNextFrameWantCaptureMouse (true); // (the view's clicks are the builder's)
	if (ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive ()) return;
	bool pan = ImGui::IsMouseDown (ImGuiMouseButton_Middle) || (ImGui::IsMouseDown (ImGuiMouseButton_Right) && io.KeyShift);
	if (pan) {
		Planet *pl = Body ();
		if (!pl) return;
		// the ground follows the mouse: the view looks along heading az + 180 deg
		// (the eye is north of the pivot at az 0); down pulls the pivot forward
		double k = dist * 0.0025, dx = io.MouseDelta.x * k, dy = io.MouseDelta.y * k;
		double north = -dy * cos (az) - dx * sin (az), east = -dy * sin (az) + dx * cos (az);
		double R = pl->Size ();
		pivLat = std::clamp (pivLat + north / R, -Pi05 + 1e-4, Pi05 - 1e-4);
		pivLng = Wrap (pivLng + east / (R * cos (pivLat)));
	} else if (ImGui::IsMouseDown (ImGuiMouseButton_Right)) {
		az = fmod (az + io.MouseDelta.x * 0.005, Pi2);
		elev = std::clamp (elev + io.MouseDelta.y * 0.005, ELEV_MIN, ELEV_MAX);
	}
	if (io.MouseWheel != 0.0f)
		dist = std::clamp (dist * pow (0.85, io.MouseWheel), DIST_MIN, DIST_MAX);
}

void BuilderView::ChooseBody (Planet *pl)
{
	if (!pl || body == pl->Name ()) return;
	body = pl->Name ();
	pivLng = pivLat = 0.0;
	// the pivot at its nearest... first base, if it has any
	if (pl->nBase ()) pl->GetBase (0)->EquPos (pivLng, pivLat);
	mapDirty = true;
}

void BuilderView::GoToBase (const std::string &name)
{
	Planet *pl = Body ();
	const Base *b = pl ? pl->GetBase (name.c_str ()) : nullptr;
	if (!b) return;
	b->EquPos (pivLng, pivLat);
	dist = std::clamp (1.5 * b->FootprintRadius () + 200.0, DIST_MIN, 0.8 * DIST_MAX);
	base = name;
	step = 1;
	message.clear ();
}

void BuilderView::DrawMap (float w, float h)
{
	Planet *pl = Body ();
	if (!pl || w < 8 || h < 8) return;
	if (!map) map = std::make_unique<VectorMap> (pl);
	if (mapBody != pl || mapW != (int)w || mapH != (int)h) {
		map->SetCanvas (nullptr, (int)w, (int)h);
		map->SetCBody (pl);
		mapBody = pl, mapW = (int)w, mapH = (int)h;
		mapDirty = true;
	}
	if (mapDirty) {
		map->SetZoom (mapZoom);
		map->SetCenter (pivLng, pivLat);
		map->Update ();
		map->DrawMap ();
		mapDirty = false;
	}
	ImGui::PushStyleVar (ImGuiStyleVar_FramePadding, ImVec2 (0, 0));
	ImGui::ImageButton ("##buildermap", map->GetMap (), ImVec2 (w, h), ImVec2 (0, 0), ImVec2 (1, 1), ImVec4 (0, 0, 0, 0), ImVec4 (1, 1, 1, 1)); // (Orbiter's: a surface)
	ImGui::PopStyleVar ();
	ImVec2 o = ImGui::GetItemRectMin ();
	ImDrawList *dl = ImGui::GetWindowDrawList ();
	dl->AddRect (o, ImGui::GetItemRectMax (), ui::Col32 (ui::LINE));
	int px, py;
	if (map->GetMapPos (pivLng, pivLat, px, py)) { // the camera's point
		ImVec2 c (o.x + px, o.y + py);
		dl->AddCircle (c, ui::Px (6), IM_COL32 (255, 200, 60, 255), 16, 2.0f);
		dl->AddLine (ImVec2 (c.x - ui::Px (10), c.y), ImVec2 (c.x + ui::Px (10), c.y), IM_COL32 (255, 200, 60, 255));
		dl->AddLine (ImVec2 (c.x, c.y - ui::Px (10)), ImVec2 (c.x, c.y + ui::Px (10)), IM_COL32 (255, 200, 60, 255));
	}
	ImGuiIO &io = ImGui::GetIO ();
	if (ImGui::IsItemHovered () && io.MouseWheel != 0.0f) {
		mapZoom = std::clamp (mapZoom * pow (1.25, io.MouseWheel), 1.0, 4096.0);
		mapDirty = true;
	}
	if (ImGui::IsItemClicked (ImGuiMouseButton_Left)) { // the pivot there
		double lng, lat;
		if (map->GetMapCrd ((int)(io.MousePos.x - o.x), (int)(io.MousePos.y - o.y), lng, lat))
			pivLng = Wrap (lng), pivLat = lat, mapDirty = true;
	}
}

void BuilderView::DrawSite ()
{
	// the body: the solid bodies of the system
	Planet *pl = Body ();
	if (ImGui::BeginCombo ("Body", body.c_str ())) {
		for (size_t i = 0; i < g_psys->nPlanet (); i++) {
			Planet *p = g_psys->GetPlanet ((int)i);
			if (!p->HasSurface ()) continue;
			if (ImGui::Selectable (p->Name (), p == pl)) ChooseBody (p);
		}
		ImGui::EndCombo ();
	}
	pl = Body ();
	if (!pl) return;

	if (ImGui::Button (ICON_LC_PLUS " New base here")) {
		int n = 1;
		while (pl->GetBase (("Base " + std::to_string (n)).c_str ())) n++;
		std::string name = "Base " + std::to_string (n);
		baseedit::Result r = g_pOrbiter->BaseEditor ().CreateBase (pl, name, pivLng, pivLat);
		if (r.ok) { base = name, step = 1, message.clear (); dist = DIST0; }
		else message = r.err;
	}
	uianchor::SetItem ("builder.site.new");
	if (!message.empty ()) ImGui::TextColored (ImVec4 (1, 0.45f, 0.35f, 1), "%s", message.c_str ());

	// its bases, nearest the camera's point first
	ImGui::SeparatorText ("Bases");
	std::vector<std::pair<double, const Base*>> near;
	for (DWORD i = 0; i < pl->nBase (); i++) {
		const Base *b = pl->GetBase (i);
		double lng, lat;
		b->EquPos (lng, lat);
		double d = acos (std::clamp (sin (lat) * sin (pivLat) + cos (lat) * cos (pivLat) * cos (lng - pivLng), -1.0, 1.0)) * pl->Size ();
		near.push_back ({ d, b });
	}
	std::sort (near.begin (), near.end (), [](const auto &a, const auto &b) { return a.first < b.first; });
	std::string pick;
	if (ImGui::BeginChild ("##bases", ImVec2 (0, ui::Px (150)), ImGuiChildFlags_Borders)) {
		for (size_t i = 0; i < near.size (); i++) {
			const Base *b = near[i].second;
			ImGui::PushID ((int)i);
			if (ImGui::Selectable (b->Name ())) pick = b->Name ();
			char anchor[48];
			snprintf (anchor, sizeof (anchor), "builder.site.base%d", (int)i);
			uianchor::SetItem (anchor);
			ImGui::SameLine ();
			ImGui::TextDisabled ("%s%.0f km", b->Stock () ? "stock, " : "", near[i].first * 1e-3);
			ImGui::PopID ();
		}
	}
	ImGui::EndChild ();
	if (!pick.empty ()) GoToBase (pick);

	ImGui::SeparatorText ("Map");
	ImVec2 avail = ImGui::GetContentRegionAvail ();
	DrawMap (avail.x, std::max (ui::Px (160), std::min (avail.y, avail.x * 0.6f)));
}

void BuilderView::DrawPlace ()
{
	Planet *pl = Body ();
	const Base *b = pl ? pl->GetBase (base.c_str ()) : nullptr;
	ImGui::Text ("%s", base.c_str ());
	if (b) {
		ImGui::SameLine ();
		ImGui::TextDisabled ("%s%d objects", b->Stock () ? "stock, " : "", (int)b->nObj ());
	}
	if (ImGui::Button (ICON_LC_ARROW_LEFT " Sites")) { step = 0, base.clear (); mapDirty = true; }
	if (!message.empty ()) ImGui::TextColored (ImVec4 (1, 0.45f, 0.35f, 1), "%s", message.c_str ());
}

void BuilderView::Display ()
{
	if (!on) return;
	if (!g_focusobj || !Body ()) { SetOn (false); return; }
	MouseCamera ();
	PlaceCamera ();

	ImGuiViewport *vp = ImGui::GetMainViewport ();
	ImGui::SetNextWindowPos (ImVec2 (vp->WorkPos.x + ui::Px (12), vp->WorkPos.y + ui::Px (72)), ImGuiCond_Appearing); // (below the camera's info)
	ImGui::SetNextWindowSize (ImVec2 (ui::Px (340), ui::Px (560)), ImGuiCond_Appearing);
	bool open = true;
	if (ImGui::Begin (ICON_LC_HAMMER " Build###builder", &open, ImGuiWindowFlags_NoCollapse)) {
		ImVec2 p = ImGui::GetWindowPos ();
		uianchor::Set ("builder.window", p.x + ui::Px (40), p.y + ui::Px (10));
		if (step == 0) DrawSite ();
		else DrawPlace ();
		ImGui::Separator ();
		if (ImGui::Button (ICON_LC_CHECK " Done")) open = false;
		uianchor::SetItem ("builder.done");
		ImGui::PushTextWrapPos (0.0f);
		ImGui::TextDisabled ("Right-drag turns the view, middle-drag (or Shift+right) moves it, the wheel zooms.");
		ImGui::PopTextWrapPos ();
	}
	ImGui::End ();
	if (!open) SetOn (false);
}
