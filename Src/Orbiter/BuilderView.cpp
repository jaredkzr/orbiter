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
#include "Creator/Gizmo.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include "IconsLucide.h"
#include "imgui.h"
#include "imgui_extras.h" // (ImGui::ImageButton of a surface)
#include <algorithm>
#include <cmath>
#include <cstring>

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
	double e = em ? em->Elevation (lat, lng) : 0.0;
	return e <= NO_GROUND ? 0.0 : e; // (a gas giant off its decks: its mean radius)
}
double Wrap (double lng) { while (lng > Pi) lng -= Pi2; while (lng <= -Pi) lng += Pi2; return lng; }
} // namespace

BuilderView::BuilderView (): ImGuiDialog ("Builder")
{
	active = true; // (drawn every frame: nothing while off)
}

BuilderView::~BuilderView () {}

namespace {
// the ground about a base for the rules: water and slopes from the planet
struct PlanetGround: builder::Ground {
	const Planet *pl;
	Vector bpos;
	Matrix brot;
	void Equ (double x, double z, double &lng, double &lat) const
	{
		double rad;
		pl->GlobalToEquatorial (bpos + mul (brot, Vector (x, 0, z)), lng, lat, rad);
	}
	bool Water (double x, double z) const override
	{
		double lng, lat;
		Equ (x, z, lng, lat);
		return oapiIsWater ((OBJHANDLE)pl, lng, lat);
	}
	double SlopeDeg (const basekit::Rect &r) const override
	{
		double a = r.rotDeg * RAD, c = cos (a), s = sin (a), e[5], px[5], pz[5];
		const double sx[5] = { -1, 1, 1, -1, 0 }, sz[5] = { -1, -1, 1, 1, 0 };
		for (int i = 0; i < 5; i++) {
			double lx = sx[i] * r.hx, lz = sz[i] * r.hz, lng, lat;
			px[i] = r.x + c * lx - s * lz, pz[i] = r.z + s * lx + c * lz;
			Equ (px[i], pz[i], lng, lat);
			e[i] = Elevation (pl, lng, lat);
		}
		double worst = 0.0;
		for (int i = 0; i < 4; i++) { // (each corner against the middle)
			double d = std::hypot (px[i] - px[4], pz[i] - pz[4]);
			if (d > 0.5) worst = std::max (worst, atan (fabs (e[i] - e[4]) / d) * DEG);
		}
		return worst;
	}
};

const ImU32 COL_OK = IM_COL32 (90, 230, 140, 255), COL_WARN = IM_COL32 (255, 190, 60, 255), COL_BAD = IM_COL32 (255, 80, 70, 255);
ImU32 VerdictCol (builder::Verdict v) { return v == builder::BAD ? COL_BAD : v == builder::WARN ? COL_WARN : COL_OK; }
} // namespace

Planet *BuilderView::Body () const
{
	return body.empty () ? nullptr : g_psys->GetPlanet (body.c_str ());
}

void BuilderView::SetOn (bool o)
{
	if (o == on || !g_focusobj || !g_camera) return;
	if (o) {
		const ::Body *tgt = g_camera->Target ();
		saved.target = tgt ? tgt->Name () : "";
		saved.planet = (tgt && tgt->Type () == OBJTP_SURFBASE) ? ((const Base*)tgt)->RefPlanet ()->Name () : "";
		saved.external = g_camera->IsExternal ();
		saved.extmode = g_camera->GetExtMode ();
		saved.dist = g_camera->Distance () / std::max (1.0, tgt ? tgt->Size () : 1.0);
		saved.phi = g_camera->Phi (), saved.theta = g_camera->Theta ();
		// the focus's body (or the body it is nearest), the pivot under the focus
		const SurfParam *sp = g_focusobj->GetSurfParam ();
		const CelestialBody *ref = sp ? sp->ref : g_focusobj->ElRef ();
		if (!ref || ref->Type () != OBJTP_PLANET) return; // (gas giants too: floating bases)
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
		// the camera found again by name (a vessel deleted meanwhile, a base
		// edited: the focus); the external mode always put back (the builder's
		// ground view is not one to keep: the ground camera's place is lost, Auto)
		::Body *tgt = nullptr;
		if (!saved.planet.empty ()) {
			if (Planet *pl = g_psys->GetPlanet (saved.planet.c_str ())) tgt = pl->GetBase (saved.target.c_str ());
		} else if (!saved.target.empty ()) tgt = g_psys->GetObj (saved.target.c_str ());
		bool lost = !tgt;
		if (lost) tgt = g_focusobj;
		ExtCamMode mode = saved.extmode == CAMERA_GROUNDOBSERVER ? CAMERA_AUTO : saved.extmode;
		g_pOrbiter->SetView (tgt, 1);
		g_camera->SetTrackMode (mode);
		if (!lost && saved.extmode != CAMERA_GROUNDOBSERVER) g_camera->SetExtView (saved.dist, saved.phi, saved.theta);
		if (!saved.external) g_pOrbiter->SetView (tgt, 0);
		g_camera->CancelBlend ();
	}
}

void BuilderView::OpenAt (const std::string &bodyName, const std::string &baseName, double lng, double lat)
{
	SetOn (true);
	Planet *pl = on ? g_psys->GetPlanet (bodyName.c_str ()) : nullptr;
	if (!pl) return;
	ChooseBody (pl);
	if (!baseName.empty () && pl->GetBase (baseName.c_str ())) GoToBase (baseName);
	else pivLng = Wrap (lng), pivLat = lat, mapDirty = true;
	PlaceCamera ();
	g_camera->CancelBlend ();
}

void BuilderView::Do (const std::string &f)
{
	if (!on) return;
	if (f == "build_leave") { // (one step back at a time: a drag, a ghost, a selection, the mode)
		if (dragPart) dragPart = 0, check = builder::Check ();
		else if (wantReset) wantReset = false;
		else if (arm != Arm::NONE) Disarm ();
		else if (selected >= 0) selected = -1;
		else SetOn (false);
		return;
	}
	if (step != 1) return;
	if (f == "build_undo") { Undo (false); return; }
	if (f == "build_redo") { Undo (true); return; }
	const double d = f == "build_right" ? 90.0 : f == "build_left" ? 270.0 : f == "build_right_fine" ? 15.0 : f == "build_left_fine" ? 345.0 : 0.0;
	if (d) { // (the ghost turns; a selected piece turns with one edit)
		if (arm != Arm::NONE) { armRot = fmod (armRot + d, 360.0); return; }
		Ctx c;
		if (selected < 0 || dragPart || !MakeCtx (c) || selected >= (int)c.d.objects.size ()) return;
		double x, z, r;
		if (!basetext::WalkwayTag (c.d.objects[selected]).empty ()) { message = "a walkway follows its aerostats"; return; } // [basebuilder] M9
		if (!basetext::Place (c.d.objects[selected], x, z, r)) return;
		basetext::Doc before (c.d);
		int li = builder::RunwayLights (c.d, selected);
		basetext::SetPlace (c.d.objects[selected], x, z, fmod (r + d, 360.0));
		if (li >= 0) basetext::SetPlace (c.d.objects[li], x, z, fmod (r + d, 360.0));
		PlanetGround ground;
		ground.pl = c.pl, ground.bpos = c.b->GPos (), ground.brot = c.b->GRot ();
		builder::Check k = builder::Rules (c.d, selected, g_pOrbiter->Kit (), ground, c.ships, &before);
		if (k.v == builder::BAD) { message = k.why; return; }
		Send (c.d.objects);
		return;
	}
	if (f == "build_delete" && selected >= 0 && !dragPart) {
		Ctx c;
		if (!MakeCtx (c) || selected >= (int)c.d.objects.size ()) return;
		basetext::Doc before (c.d);
		const std::string tag = basetext::WalkwayTag (c.d.objects[selected]);
		if (!tag.empty ()) // [basebuilder] M9 (a walkway goes whole)
			c.d.objects.erase (std::remove_if (c.d.objects.begin (), c.d.objects.end (), [&](const basetext::Object &o) { return basetext::WalkwayTag (o) == tag; }), c.d.objects.end ());
		else {
			int li = builder::RunwayLights (c.d, selected);
			if (li > selected) c.d.objects.erase (c.d.objects.begin () + li);
			c.d.objects.erase (c.d.objects.begin () + selected);
			if (li >= 0 && li < selected) c.d.objects.erase (c.d.objects.begin () + li);
		}
		builder::Check k = builder::ShipCheck (before, c.d, g_pOrbiter->Kit (), c.ships);
		if (k.v == builder::BAD) { message = k.why; return; }
		if (Send (c.d.objects)) selected = -1;
	}
}

BuilderState BuilderView::State () const
{
	BuilderState s;
	s.on = on;
	if (!on) return s;
	s.step = step;
	s.body = body;
	s.base = base;
	s.selected = selected;
	s.undo = stack.Undos ();
	s.redo = stack.Redos ();
	s.verdict = (int)check.v;
	s.why = check.why;
	if (step == 1)
		if (const Planet *pl = g_psys->GetPlanet (body.c_str ()))
			if (const Base *b = pl->GetBase (base.c_str ())) s.floating = b->Floating ();
	return s;
}

void BuilderView::PlaceCamera ()
{
	Planet *pl = Body ();
	if (!pl) return;
	double R = pl->Size ();
	double rp = R + PivotHeight (pl, pivLng, pivLat);
	Vector P (PlanetPos (pivLng, pivLat, rp));
	// the eye: distance from the pivot, at the azimuth (clockwise from north) and elevation (horizon frame: x south, y up, z east)
	Vector off (-cos (elev) * cos (az), sin (elev), cos (elev) * sin (az));
	Vector E (P + mul (Horizon (pivLng, pivLat), off * dist));
	double r = E.length ();
	double lng = atan2 (E.z, E.x), lat = asin (std::clamp (E.y / r, -1.0, 1.0));
	double floor = R + PivotHeight (pl, lng, lat) + 5.0; // (never in a hill between; over a floating base, its decks)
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
	std::vector<basetext::Object> objs; // (big bases spread km from their origin: their pieces' middle)
	if (g_pOrbiter->BaseEditor ().Objects (pl, name, objs)) {
		basetext::Doc d;
		d.objects = objs;
		std::vector<basekit::Rect> r = basekit::Footprints (d, g_pOrbiter->Kit ());
		double mx, mz;
		builder::Middle (r, mx, mz);
		Vector g (b->GPos () + mul (b->GRot (), Vector (mx, 0, mz)));
		double rad;
		pl->GlobalToEquatorial (g, pivLng, pivLat, rad);
	}
	dist = std::clamp (1.5 * b->FootprintRadius () + 200.0, DIST0, 0.8 * DIST_MAX);
	// (looking at it with the ship beyond it, if the ship is near)
	if (const SurfParam *sp = g_focusobj ? g_focusobj->GetSurfParam () : nullptr)
		if (sp->ref == pl) {
			double dn = (sp->lat - pivLat) * pl->Size (), de = Wrap (sp->lng - pivLng) * pl->Size () * cos (pivLat);
			if (std::hypot (dn, de) < 5000.0 && std::hypot (dn, de) > 1.0) az = atan2 (-de, -dn); // (the eye opposite the ship)
		}
	base = name;
	step = 1;
	message.clear ();
	Disarm ();
	selected = -1, dragPart = 0, wantReset = false;
	stack.Clear ();
	sent.clear ();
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
			Planet *p = g_psys->GetPlanet ((int)i); // (gas giants too: floating bases)
			if (ImGui::Selectable (p->Name (), p == pl)) ChooseBody (p);
		}
		ImGui::EndCombo ();
	}
	pl = Body ();
	if (!pl) return;

	int n = 1;
	while (pl->GetBase (("Base " + std::to_string (n)).c_str ())) n++;
	std::string name = "Base " + std::to_string (n);
	if (pl->HasSurface ()) { // (a gas giant: floating bases only)
		if (ImGui::Button (ICON_LC_PLUS " New base here")) {
			baseedit::Result r = g_pOrbiter->BaseEditor ().CreateBase (pl, name, pivLng, pivLat);
			if (r.ok) Opened (name);
			else message = r.err;
		}
		uianchor::SetItem ("builder.site.new");
	}
	// [basebuilder] M7: a floating base at an altitude (the body's 1-bar level at first)
	if (floatBody != pl->Name ()) floatBody = pl->Name (), floatKm = std::round (DefaultAltitude (pl) * 1e-2) * 0.1;
	if (ImGui::Button (ICON_LC_CLOUD " New floating base")) {
		baseedit::Result r = g_pOrbiter->BaseEditor ().CreateBase (pl, name, pivLng, pivLat, floatKm * 1e3);
		if (r.ok) Opened (name);
		else message = r.err;
	}
	uianchor::SetItem ("builder.site.float");
	ImGui::SameLine ();
	ImGui::SetNextItemWidth (ui::Px (150));
	if (ImGui::InputDouble ("##floatalt", &floatKm, 1.0, 10.0, "%.1f km")) floatKm = std::max (0.0, floatKm);
	uianchor::SetItem ("builder.site.alt");
	if (ImGui::IsItemHovered ()) ImGui::SetTooltip ("The decks' altitude over the mean radius");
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

void BuilderView::Opened (const std::string &name)
{
	base = name, step = 1, message.clear (); dist = DIST0;
	Disarm ();
	selected = -1, dragPart = 0, wantReset = false;
	stack.Clear ();
	sent.clear ();
}

double BuilderView::DefaultAltitude (const Planet *pl) const
{
	auto pressure = [&](double alt) {
		ATMPARAM prm;
		return pl->GetAtmParam (alt, pivLng, pivLat, &prm) ? prm.p : 0.0;
	};
	double a = builder::OneBarAltitude (pressure, 300e3);
	double ground = pl->HasSurface () ? Elevation (pl, pivLng, pivLat) + 1000.0 : 0.0;
	return std::max (a, ground); // (no 1-bar level, or one under the hills: 1 km over the ground)
}

double BuilderView::PivotHeight (const Planet *pl, double lng, double lat) const
{
	if (step == 1)
		if (const Base *b = pl->GetBase (base.c_str ()))
			if (b->Floating ()) return b->Elevation ();
	return Elevation (pl, lng, lat);
}

// ---- the place step -------------------------------------------------------


bool BuilderView::MakeCtx (Ctx &c) const
{
	c.pl = Body ();
	c.b = c.pl ? c.pl->GetBase (base.c_str ()) : nullptr;
	if (!c.b || !g_camera) return false;
	std::vector<basetext::Object> objs;
	if (!g_pOrbiter->BaseEditor ().Objects (c.pl, base, objs)) return false;
	c.d = basetext::Doc ();
	c.d.objects = objs;
	if (c.b->Floating ()) basetext::SetHeader (c.d, "Altitude", std::to_string (c.b->Elevation ())); // (the rules: a floating base's)
	if (c.b->GroundPatchMargin () > 0.0) basetext::SetHeader (c.d, "GroundPatch", std::to_string (c.b->GroundPatchMargin ())); // ([basebuilder] M8: its patches' outlines)
	c.v.cpos = g_camera->GPos ();
	c.v.crot = g_camera->GRot ();
	c.v.vpos = c.b->GPos ();
	c.v.vrot = c.b->GRot ();
	ImVec2 ds = ImGui::GetIO ().DisplaySize;
	c.v.c = ImVec2 (ds.x * 0.5f, ds.y * 0.5f);
	c.v.f = ds.y * 0.5 / g_camera->TanAperture ();
	// landed ships out to the base's farthest piece and 1 km more: a square
	// of their size, turned with them
	c.ships.clear ();
	double range = builder::ShipRange (basekit::Footprints (c.d, g_pOrbiter->Kit ()));
	for (DWORD i = 0; i < g_psys->nVessel (); i++) {
		const Vessel *v = g_psys->GetVessel (i);
		const SurfParam *sp = v->GetSurfParam ();
		if (!sp || sp->ref != c.pl || v->Destroyed () || v->GetStatus () != FLIGHTSTATUS_LANDED) continue;
		Vector p (tmul (c.b->GRot (), v->GPos () - c.b->GPos ()));
		if (std::hypot (p.x, p.z) > range) continue;
		if (c.b->Floating () && std::fabs (p.y) > v->Size () + 50.0) continue; // (not on its decks: the ground below, another deck)
		Vector f (tmul (c.b->GRot (), mul (v->GRot (), Vector (0, 0, 1))));
		c.ships.push_back ({ { p.x, p.z, v->Size (), v->Size (), atan2 (f.z, f.x) * DEG }, v->Name () });
	}
	return true;
}

double BuilderView::GroundY (const Ctx &c, double x, double z) const
{
	Vector g (c.b->GPos () + mul (c.b->GRot (), Vector (x, 0, z)));
	double lng, lat, rad;
	c.pl->GlobalToEquatorial (g, lng, lat, rad);
	return c.pl->Size () + (c.b->Floating () ? c.b->Elevation () : Elevation (c.pl, lng, lat)) - rad; // (a floating base: its deck plane)
}

bool BuilderView::Pick (const Ctx &c, const ImVec2 &m, double &x, double &z) const
{
	Vector eye (creator::gizmo::Eye (c.v)), dir (creator::gizmo::Ray (c.v, m));
	auto height = [&](const Vector &p) {
		Vector g (c.b->GPos () + mul (c.b->GRot (), p));
		double lng, lat, rad;
		c.pl->GlobalToEquatorial (g, lng, lat, rad);
		return rad - c.pl->Size () - (c.b->Floating () ? c.b->Elevation () : Elevation (c.pl, lng, lat));
	};
	Vector hit;
	if (!builder::PickGround (eye, dir, height, 6.0 * DIST_MAX, hit)) return false;
	x = hit.x, z = hit.z;
	return true;
}

bool BuilderView::Send (const std::vector<basetext::Object> &objs)
{
	baseedit::Result r = g_pOrbiter->BaseEditor ().SetObjects (Body (), base, objs);
	if (!r.ok) { message = r.err; return false; }
	basetext::Doc made; // (the list as the commit makes it: what the base will hold - M9)
	made.objects = objs;
	builder::Normalise (made, g_pOrbiter->Kit ());
	sent = basetext::ObjectsText (made.objects);
	message.clear ();
	return true;
}

void BuilderView::Undo (bool redo)
{
	Ctx c;
	if (!MakeCtx (c) || dragPart) return;
	std::string cur = basetext::ObjectsText (c.d.objects);
	builder::Stack keep (stack); // (put back if the step is refused: the stack follows the base)
	std::string to = redo ? stack.Redo (cur) : stack.Undo (cur);
	if (to == cur) return;
	basetext::Doc after;
	if (!basetext::ParseObjects (to, after.objects)) { stack = keep; return; }
	builder::Check k = builder::ShipCheck (c.d, after, g_pOrbiter->Kit (), c.ships);
	if (k.v == builder::BAD) { message = k.why; stack = keep; return; }
	if (!Send (after.objects)) { stack = keep; return; }
	if (selected >= (int)after.objects.size ()) selected = -1;
}

bool BuilderView::Ghost (double x, double z, std::vector<basetext::Object> &out) const
{
	out.clear ();
	switch (arm) {
	case Arm::MESH: out.push_back (basetext::MakeMesh (armMesh, x, z, armRot)); break;
	case Arm::PAD: out.push_back (basetext::MakePad ((basetext::PadSize)armPad, x, z, armRot)); break;
	case Arm::RUNWAY:
		out.push_back (basetext::MakeRunway (x, z, armRot, armLength, 60.0));
		out.push_back (basetext::MakeRunwayLights (x, z, armRot, armLength, 60.0));
		break;
	case Arm::ROAD: out.push_back (basetext::MakeRoad (x, z, armRot, roadLength, roadWidth)); break;
	default: return false;
	}
	return true;
}

void BuilderView::DrawRect (const Ctx &c, ImDrawList *dl, const basekit::Rect &r, double height, ImU32 col, float th) const
{
	double a = r.rotDeg * RAD, cs = cos (a), sn = sin (a);
	const double sx[4] = { -1, 1, 1, -1 }, sz[4] = { -1, -1, 1, 1 };
	Vector lo[4], hi[4];
	for (int i = 0; i < 4; i++) {
		double lx = sx[i] * r.hx, lz = sz[i] * r.hz, x = r.x + cs * lx - sn * lz, z = r.z + sn * lx + cs * lz;
		double y = GroundY (c, x, z) + 0.3;
		lo[i] = Vector (x, y, z), hi[i] = Vector (x, y + height, z);
	}
	for (int i = 0; i < 4; i++) {
		creator::Line (c.v, dl, lo[i], lo[(i + 1) % 4], col, th);
		if (height > 0.0) {
			creator::Line (c.v, dl, hi[i], hi[(i + 1) % 4], col, th * 0.7f);
			creator::Line (c.v, dl, lo[i], hi[i], col, th * 0.7f);
		}
	}
}

void BuilderView::DrawPatch (const Ctx &c, ImDrawList *dl, const basetext::Doc &d, int idx) const
{
	double margin = basetext::GroundPatch (d);
	if (margin <= 0.0 || idx < 0 || idx >= (int)d.objects.size ()) return;
	basetext::Doc one;
	one.head = d.head, one.tail = d.tail;
	one.objects.push_back (d.objects[idx]);
	std::vector<basekit::Rect> pa = basekit::PatchAreas (one, g_pOrbiter->Kit (), margin);
	for (const basekit::Rect &r : pa) {
		DrawRect (c, dl, r, 0.0, IM_COL32 (190, 190, 190, 170), 1.5f);
		ImVec2 s;
		if (creator::gizmo::Project (c.v, Vector (r.x, GroundY (c, r.x, r.z), r.z), s)) uianchor::Set ("builder.patch", s.x, s.y);
	}
}

void BuilderView::DrawCatalogue (const Ctx &c)
{
	ImGui::SeparatorText ("Pieces");
	float h = std::max (ui::Px (230), ImGui::GetContentRegionAvail ().y - ui::Px (130));
	if (ImGui::BeginChild ("##catalogue", ImVec2 (0, h), ImGuiChildFlags_Borders)) {
		if (ImGui::CollapsingHeader ("Pads and runways", ImGuiTreeNodeFlags_DefaultOpen)) {
			static const char *PADS[3] = { "small", "medium", "large" }, *PADN[3] = { "Small pad", "Medium pad", "Large pad" };
			for (int i = 0; i < 3; i++) {
				bool on = arm == Arm::PAD && armPad == i;
				if (ImGui::Selectable (PADN[i], on)) {
					if (on) Disarm ();
					else arm = Arm::PAD, armPad = i, selected = -1;
				}
				if (ImGui::IsItemVisible ()) uianchor::SetItem ((std::string ("builder.cat.pad.") + PADS[i]).c_str ());
			}
			bool on = arm == Arm::RUNWAY;
			if (ImGui::Selectable ("Runway", on)) {
				if (on) Disarm ();
				else arm = Arm::RUNWAY, selected = -1;
			}
			if (ImGui::IsItemVisible ()) uianchor::SetItem ("builder.cat.runway");
			if (on) {
				float len = (float)armLength;
				ImGui::SetNextItemWidth (ui::Px (160));
				if (ImGui::SliderFloat ("Length", &len, 1000.0f, 4000.0f, "%.0f m"))
					armLength = std::round (len / 100.0f) * 100.0;
			}
			// [basebuilder] M8: a road (taxiways, tracks between the pieces)
			bool onRoad = arm == Arm::ROAD;
			if (ImGui::Selectable ("Road", onRoad)) {
				if (onRoad) Disarm ();
				else arm = Arm::ROAD, selected = -1;
			}
			if (ImGui::IsItemVisible ()) uianchor::SetItem ("builder.cat.road");
			if (onRoad) {
				float len = (float)roadLength, wid = (float)roadWidth;
				ImGui::SetNextItemWidth (ui::Px (160));
				if (ImGui::SliderFloat ("Length##road", &len, 20.0f, 500.0f, "%.0f m")) roadLength = std::round (len / 10.0f) * 10.0;
				ImGui::SetNextItemWidth (ui::Px (160));
				if (ImGui::SliderFloat ("Width##road", &wid, 4.0f, 20.0f, "%.0f m")) roadWidth = std::round (wid);
			}
		}
		const basekit::Catalogue &kit = g_pOrbiter->Kit ();
		struct Cat { const char *cat, *title; };
		static const Cat OFF[] = { { "offworld", "Off-world" }, { "earth", "Earth" }, { "launch", "Launch" } },
			EARTH[] = { { "earth", "Earth" }, { "launch", "Launch" }, { "offworld", "Off-world" } },
			FLOAT[] = { { "floating", "Floating" }, { "offworld", "Off-world" }, { "earth", "Earth" }, { "launch", "Launch" } };
		// (the body's own pieces first; a floating base: its aerostats, and only there)
		const bool fl = c.b->Floating ();
		const Cat *cats = fl ? FLOAT : !strcmp (c.pl->Name (), "Earth") ? EARTH : OFF;
		for (int ci = 0; ci < (fl ? 4 : 3); ci++) {
			const Cat &ct = cats[ci];
			if (!ImGui::CollapsingHeader (ct.title, ImGuiTreeNodeFlags_DefaultOpen)) continue;
			std::vector<std::string> groups;
			// [basebuilder] M9: the corridor kit after the category's other pieces, under its own title
			bool corrTitle = false;
			for (int pass = 0; pass < 2; pass++)
			for (const basekit::Piece &p : kit.Pieces ()) {
				if (p.category != ct.cat) continue;
				const bool corridor = p.group.compare (0, 9, "corridor_") == 0;
				if (corridor != (pass == 1)) continue;
				if (corridor && !corrTitle) ImGui::SeparatorText ("Corridors"), corrTitle = true;
				std::string mesh = p.mesh;
				if (!p.group.empty ()) { // (a piece made in body versions: once, the body's)
					if (std::find (groups.begin (), groups.end (), p.group) != groups.end ()) continue;
					groups.push_back (p.group);
					mesh = oapiBaseKitResolve ((OBJHANDLE)c.pl, p.group.c_str ());
					if (mesh.empty ()) continue;
				}
				const basekit::Piece *q = kit.Find (mesh);
				std::string file = "BaseKit\\" + mesh;
				bool on = arm == Arm::MESH && armMesh == file;
				if (ImGui::Selectable ((q ? q->name : mesh).c_str (), on)) {
					if (on) Disarm ();
					else arm = Arm::MESH, armMesh = file, selected = -1;
				}
				if (ImGui::IsItemVisible ()) uianchor::SetItem (("builder.cat." + mesh).c_str ()); // (scrolled away: none)
			}
			if (!strcmp (ct.cat, "floating")) { // [basebuilder] M9: a walkway between two aerostats
				bool onW = arm == Arm::WALKWAY;
				if (ImGui::Selectable ("Walkway", onW)) {
					if (onW) Disarm ();
					else Disarm (), arm = Arm::WALKWAY, selected = -1;
				}
				if (ImGui::IsItemVisible ()) uianchor::SetItem ("builder.cat.walkway");
			}
		}
	}
	ImGui::EndChild ();
}

void BuilderView::DrawScene (Ctx &c)
{
	using namespace creator;
	ImGuiIO &io = ImGui::GetIO ();
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	gizmo::SetPx (ui::Px (1));
	bool overUi = ImGui::IsWindowHovered (ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive ();
	ImVec2 m = io.MousePos;

	ImVec2 s;
	if (gizmo::Project (c.v, Vector (0, GroundY (c, 0, 0), 0), s)) uianchor::Set ("builder.origin", s.x, s.y);
	// the ships' keep-out squares
	for (size_t i = 0; i < c.ships.size (); i++) {
		basekit::Rect r = c.ships[i].rect;
		r.hx += builder::SHIP_MARGIN, r.hz += builder::SHIP_MARGIN;
		DrawRect (c, dl, r, 0.0, IM_COL32 (200, 200, 200, 110), 1.0f);
		if (gizmo::Project (c.v, Vector (r.x, GroundY (c, r.x, r.z), r.z), s))
			uianchor::Set (("builder.ship" + std::to_string (i)).c_str (), s.x, s.y);
	}
	std::vector<int> owner;
	std::vector<basekit::Rect> rects = basekit::Footprints (c.d, g_pOrbiter->Kit (), &owner);
	PlanetGround ground;
	ground.pl = c.pl, ground.bpos = c.b->GPos (), ground.brot = c.b->GRot ();
	auto height = [&](const basetext::Object &o) {
		std::vector<std::string> f;
		for (const std::string &l : o.lines) {
			size_t p = l.find_first_not_of (" \t");
			if (p != std::string::npos && l.compare (p, 4, "FILE") == 0) {
				std::string file = l.substr (p + 4);
				file.erase (0, file.find_first_not_of (" \t"));
				file.erase (file.find_last_not_of (" \t\r") + 1);
				size_t sl = file.find_last_of ("\\/");
				const basekit::Piece *pc = g_pOrbiter->Kit ().Find (sl == std::string::npos ? file : file.substr (sl + 1));
				return pc && pc->hasBox ? pc->hi[1] - pc->lo[1] : 0.0;
			}
		}
		return 0.0;
	};
	if (selected >= (int)c.d.objects.size ()) selected = -1;
	for (size_t i = 0; i < rects.size (); i++) { // (anchors at the pieces on screen: builder.piece<N>, N the object's index)
		if (i && owner[i] == owner[i - 1]) continue;
		ImVec2 ps;
		if (gizmo::Project (c.v, Vector (rects[i].x, GroundY (c, rects[i].x, rects[i].z), rects[i].z), ps)
			&& ps.x >= 0 && ps.y >= 0 && ps.x < io.DisplaySize.x && ps.y < io.DisplaySize.y)
			uianchor::Set (("builder.piece" + std::to_string (owner[i])).c_str (), ps.x, ps.y);
	}

	// ---- [basebuilder] M9: a walkway, two aerostats clicked ------------------
	if (arm == Arm::WALKWAY) { DrawWalkway (c, dl, m, overUi); return; }

	// ---- a ghost to place --------------------------------------------------
	if (arm != Arm::NONE) {
		double x, z;
		std::vector<basetext::Object> g;
		if (arm == Arm::MESH) DrawPorts (c, dl, c.d, -1);
		if (!overUi && Pick (c, m, x, z) && Ghost (x, z, g)) {
			basetext::Doc d2 (c.d);
			int idx = (int)d2.objects.size ();
			d2.objects.insert (d2.objects.end (), g.begin (), g.end ());
			if (arm == Arm::MESH) { // [basebuilder] M9: a corridor snaps onto a free door near it
				double sx2 = x, sz2 = z, sr2 = armRot;
				if (builder::Snap (d2, idx, g_pOrbiter->Kit (), sx2, sz2, sr2, 180.0)) basetext::SetPlace (d2.objects[idx], sx2, sz2, sr2); // (any door, turned to it)
				if (const basekit::Piece *pc = basekit::PieceOf (d2.objects[idx], g_pOrbiter->Kit ())) // (a mount: its pad's circle)
					if (pc->hasPad) {
						double px, pz, pr;
						basetext::Place (d2.objects[idx], px, pz, pr);
						const double R = pc->padR, Y = GroundY (c, px, pz) + pc->padH;
						ImVec2 a, b;
						bool ok = false;
						for (int k = 0; k <= 32; k++) {
							double t = k * 2.0 * PI / 32.0;
							if (!gizmo::Project (c.v, Vector (px + R * cos (t), Y, pz + R * sin (t)), b)) { ok = false; continue; }
							if (ok) dl->AddLine (a, b, IM_COL32 (255, 220, 90, 230), ui::Px (2));
							a = b, ok = true;
						}
						if (gizmo::Project (c.v, Vector (px, Y, pz), a)) uianchor::Set ("builder.mountpad", a.x, a.y);
					}
			}
			check = builder::Rules (d2, idx, g_pOrbiter->Kit (), ground, c.ships);
			std::vector<int> ow2;
			std::vector<basekit::Rect> r2 = basekit::Footprints (d2, g_pOrbiter->Kit (), &ow2);
			for (size_t i = 0; i < r2.size (); i++)
				if (ow2[i] == idx) DrawRect (c, dl, r2[i], height (d2.objects[idx]), VerdictCol (check.v), 2.5f);
			DrawPatch (c, dl, d2, idx);
			if (gizmo::Project (c.v, Vector (x, GroundY (c, x, z), z), s)) {
				uianchor::Set ("builder.ghost", s.x, s.y);
				if (!check.why.empty ()) dl->AddText (ImVec2 (s.x + ui::Px (14), s.y + ui::Px (10)), VerdictCol (check.v), check.why.c_str ());
			}
			ImGui::SetNextFrameWantCaptureMouse (true);
			if (ImGui::IsMouseClicked (ImGuiMouseButton_Left)) {
				if (check.v == builder::BAD) message = check.why;
				else Send (d2.objects);
			}
		}
		return;
	}

	// ---- the placed pieces: the selection, its gizmo -----------------------
	// (a walkway selected: all of it outlined, no gizmo - it follows its aerostats; M9)
	const std::string selTag = selected >= 0 ? basetext::WalkwayTag (c.d.objects[selected]) : std::string ();
	for (size_t i = 0; i < rects.size (); i++)
		if (owner[i] == selected || (!selTag.empty () && basetext::WalkwayTag (c.d.objects[owner[i]]) == selTag))
			DrawRect (c, dl, rects[i], height (c.d.objects[owner[i]]), IM_COL32 (255, 255, 255, 230), 2.0f);
	if (!dragPart) DrawPatch (c, dl, c.d, selected);
	if (selected < 0) { check = builder::Check (); }
	double sx = 0, sz = 0, srot = 0;
	bool placed = selected >= 0 && selTag.empty () && basetext::Place (c.d.objects[selected], sx, sz, srot);
	gizmo::Part hot = gizmo::NONE;
	Vector origin (sx, placed ? GroundY (c, sx, sz) : 0.0, sz);
	if (placed && !dragPart && !overUi) hot = gizmo::HitTest (c.v, origin, m, gizmo::GROUND);
	if (dragPart && !placed) dragPart = 0, check = builder::Check (); // (the piece gone meanwhile: a Lua edit)
	if (dragPart) {
		gizmo::Part p = (gizmo::Part)dragPart;
		bool ctrl = io.KeyCtrl, shift = io.KeyShift;
		double nx = sx, nz = sz, nrot = srot;
		if (gizmo::IsMove (p)) {
			Vector q (gizmo::DragMove (p, c.v, dragStart, dragM0, m, gizmo::SnapMove (ctrl, shift)));
			nx = q.x, nz = q.z;
		} else {
			double a = gizmo::DragAngle (p, c.v, dragStart, dragM0, m, gizmo::SnapAngle (ctrl, shift));
			nrot = fmod (dragRot0 - a * DEG + 360.0, 360.0); // (RY turns z towards x; a piece's ROT x towards z)
			nx = dragStart.x, nz = dragStart.z;
		}
		if (gizmo::IsMove (p)) nrot = dragRot0;
		basetext::Doc d2 (c.d);
		int li = builder::RunwayLights (d2, selected);
		basetext::SetPlace (d2.objects[selected], nx, nz, nrot);
		if (gizmo::IsMove (p) && builder::Snap (d2, selected, g_pOrbiter->Kit (), nx, nz, nrot)) // [basebuilder] M9 (a corridor dragged to a door)
			basetext::SetPlace (d2.objects[selected], nx, nz, nrot);
		if (li >= 0) basetext::SetPlace (d2.objects[li], nx, nz, nrot);
		check = builder::Rules (d2, selected, g_pOrbiter->Kit (), ground, c.ships, &c.d);
		std::vector<int> ow2;
		std::vector<basekit::Rect> r2 = basekit::Footprints (d2, g_pOrbiter->Kit (), &ow2);
		for (size_t i = 0; i < r2.size (); i++)
			if (ow2[i] == selected) DrawRect (c, dl, r2[i], height (d2.objects[selected]), VerdictCol (check.v), 2.5f);
		DrawPatch (c, dl, d2, selected);
		dragObjs = d2.objects;
		origin = Vector (nx, GroundY (c, nx, nz), nz);
		ImGui::SetNextFrameWantCaptureMouse (true);
		if (!ImGui::IsMouseDown (ImGuiMouseButton_Left)) { // (released: one edit, or back if refused)
			if (check.v == builder::BAD) message = check.why;
			else Send (dragObjs);
			dragPart = 0;
			check = builder::Check ();
		}
	}
	if (placed) {
		gizmo::Draw (c.v, dl, origin, gizmo::GROUND, hot, (gizmo::Part)dragPart, "builder.gizmo");
		if (gizmo::Project (c.v, origin, s)) uianchor::Set ("builder.gizmo", s.x, s.y);
	}
	if (overUi || dragPart) return;
	if (hot != gizmo::NONE) {
		ImGui::SetNextFrameWantCaptureMouse (true);
		if (ImGui::IsMouseClicked (ImGuiMouseButton_Left)) {
			dragPart = (int)hot, dragM0 = m, dragStart = origin, dragRot0 = srot;
			message.clear ();
		}
		return;
	}
	if (ImGui::IsMouseClicked (ImGuiMouseButton_Left)) { // a piece under the mouse: selected (the smallest)
		double x, z;
		int best = -1;
		double area = 1e30;
		if (Pick (c, m, x, z))
			for (size_t i = 0; i < rects.size (); i++) {
				const basekit::Rect &r = rects[i];
				double a = r.rotDeg * RAD, dx = x - r.x, dz = z - r.z;
				double lx = cos (a) * dx + sin (a) * dz, lz = -sin (a) * dx + cos (a) * dz;
				if (fabs (lx) <= r.hx && fabs (lz) <= r.hz && r.hx * r.hz < area) area = r.hx * r.hz, best = owner[i];
			}
		selected = best;
	}
}

void BuilderView::DrawPorts (const Ctx &c, ImDrawList *dl, const basetext::Doc &d, int skip)
{
	using namespace creator;
	struct P { double x, y, z; int obj, k; };
	std::vector<P> all;
	for (size_t i = 0; i < d.objects.size (); i++) {
		if ((int)i == skip) continue;
		const basekit::Piece *pc = basekit::PieceOf (d.objects[i], g_pOrbiter->Kit ());
		double x, z, rot;
		if (!pc || pc->ports.empty () || !basetext::Place (d.objects[i], x, z, rot)) continue;
		const double a = rot * RAD, ca = cos (a), sa = sin (a);
		for (size_t k = 0; k < pc->ports.size (); k++) {
			const basekit::Port &q = pc->ports[k];
			all.push_back ({ x + ca * q.x - sa * q.z, q.y, z + sa * q.x + ca * q.z, (int)i, (int)k });
		}
	}
	for (const P &p : all) {
		ImVec2 s;
		if (!gizmo::Project (c.v, Vector (p.x, GroundY (c, p.x, p.z) + p.y, p.z), s)) continue;
		uianchor::Set (("builder.port" + std::to_string (p.obj) + "." + std::to_string (p.k)).c_str (), s.x, s.y);
		bool taken = false; // (another piece's port on it: a mated door)
		for (const P &o : all) taken = taken || (o.obj != p.obj && std::hypot (o.x - p.x, o.z - p.z) < 0.01);
		if (!taken) dl->AddCircle (s, ui::Px (6), IM_COL32 (120, 220, 255, 220), 12, ui::Px (2));
	}
}

void BuilderView::DrawWalkway (const Ctx &c, ImDrawList *dl, const ImVec2 &m, bool overUi)
{
	using namespace creator;
	struct A { int obj; double x, z; };
	std::vector<A> aero;
	for (size_t i = 0; i < c.d.objects.size (); i++) {
		double x, z, r;
		if (basetext::IsAerostat (c.d.objects[i]) && basetext::Place (c.d.objects[i], x, z, r)) aero.push_back ({ (int)i, x, z });
	}
	auto ScreenAt = [&](const A &a, ImVec2 &s) { return gizmo::Project (c.v, Vector (a.x, GroundY (c, a.x, a.z), a.z), s); };
	const A *first = nullptr;
	for (const A &a : aero) {
		ImVec2 s;
		const ImVec2 ds = ImGui::GetIO ().DisplaySize;
		if (ScreenAt (a, s) && s.x >= 0 && s.y >= 0 && s.x < ds.x && s.y < ds.y) uianchor::Set (("builder.aerostat" + std::to_string (a.obj)).c_str (), s.x, s.y);
		if (a.obj == walkFirst) first = &a;
	}
	if (walkFirst >= 0 && !first) walkFirst = -1; // (gone meanwhile)
	ImVec2 fs;
	if (first && ScreenAt (*first, fs)) {
		uianchor::Set ("builder.walkway.first", fs.x, fs.y);
		dl->AddCircle (fs, ui::Px (12), IM_COL32 (120, 220, 255, 230), 24, ui::Px (3));
	}
	double x, z;
	if (overUi || !Pick (c, m, x, z)) return;
	const A *hover = nullptr; // (the deck under the mouse)
	for (const A &a : aero) if (std::hypot (x - a.x, z - a.z) <= basetext::DECK_RADIUS) hover = &a;
	check = builder::Check ();
	std::vector<basetext::Object> w;
	if (first && hover && hover != first) {
		std::string err;
		if (!basetext::MakeWalkway (c.d, { first->x, first->z, basetext::DECK_RADIUS, 0.0 }, { hover->x, hover->z, basetext::DECK_RADIUS, 0.0 }, w, &err))
			check.v = builder::BAD, check.why = err;
		else { // (its pieces as any other: nothing on its rims, no ship on its line)
			basetext::Doc t (c.d);
			t.objects.insert (t.objects.end (), w.begin (), w.end ());
			PlanetGround ground;
			ground.pl = c.pl, ground.bpos = c.b->GPos (), ground.brot = c.b->GRot ();
			check = builder::RulesFrom (t, (int)c.d.objects.size (), g_pOrbiter->Kit (), ground, c.ships);
		}
		ImVec2 hs;
		if (ScreenAt (*hover, hs)) {
			dl->AddLine (fs, hs, VerdictCol (check.v), ui::Px (3));
			if (!check.why.empty ()) dl->AddText (ImVec2 (hs.x + ui::Px (14), hs.y + ui::Px (10)), VerdictCol (check.v), check.why.c_str ());
		}
	}
	ImGui::SetNextFrameWantCaptureMouse (true);
	if (!ImGui::IsMouseClicked (ImGuiMouseButton_Left) || !hover) return;
	if (!first || hover == first) { walkFirst = hover->obj; return; }
	if (check.v == builder::BAD) { message = check.why; return; }
	std::vector<basetext::Object> objs = c.d.objects;
	objs.insert (objs.end (), w.begin (), w.end ());
	if (Send (objs)) Disarm ();
}

void BuilderView::DrawPlace ()
{
	Ctx c;
	bool ok = MakeCtx (c);
	// an edit sent: on the undo stack once made (refused when it is made: not)
	if (ok && g_pOrbiter->BaseEditor ().Pending () == 0) {
		std::string cur = basetext::ObjectsText (c.d.objects);
		if (!sent.empty ()) {
			if (cur == sent) stack.Push (sent);
			else message = "the edit was refused";
			sent.clear ();
		}
		if (!stack.Undos () && !stack.Redos ()) stack.Push (cur); // (the list before any edit)
	}
	ImGui::Text ("%s", base.c_str ());
	if (c.b) {
		ImGui::SameLine ();
		ImGui::TextDisabled ("%s%d objects", c.b->Stock () ? "stock, " : "", (int)c.d.objects.size ());
	}
	if (ImGui::Button (ICON_LC_ARROW_LEFT " Sites")) { step = 0, base.clear (); mapDirty = true; Disarm (); selected = -1; return; }
	uianchor::SetItem ("builder.sites");
	ImGui::SameLine ();
	ImGui::BeginDisabled (!stack.CanUndo ());
	if (ImGui::Button (ICON_LC_UNDO_2)) Undo (false);
	ImGui::EndDisabled ();
	uianchor::SetItem ("builder.undo");
	ImGui::SameLine ();
	ImGui::BeginDisabled (!stack.CanRedo ());
	if (ImGui::Button (ICON_LC_REDO_2)) Undo (true);
	ImGui::EndDisabled ();
	uianchor::SetItem ("builder.redo");
	if (c.b && c.b->Stock () && c.b->FromText ()) { // (an edited stock base)
		ImGui::SameLine ();
		if (ImGui::Button (ICON_LC_ROTATE_CCW " Reset to stock")) wantReset = true;
		uianchor::SetItem ("builder.reset");
	}
	if (wantReset) {
		ImGui::TextWrapped ("Put %s back as it ships? Your changes to it are lost.", base.c_str ());
		if (ImGui::Button ("Reset")) {
			baseedit::Result r = g_pOrbiter->BaseEditor ().ResetBase (c.pl, base);
			if (r.ok) { selected = -1; Disarm (); stack.Clear (); sent.clear (); message.clear (); }
			else message = r.err;
			wantReset = false;
		}
		uianchor::SetItem ("builder.reset.yes");
		ImGui::SameLine ();
		if (ImGui::Button ("Keep it")) wantReset = false;
	}
	if (!message.empty ()) ImGui::TextColored (ImVec4 (1, 0.45f, 0.35f, 1), "%s", message.c_str ());
	if (!ok) { ImGui::TextDisabled ("(being made)"); return; }
	DrawCatalogue (c);
	if (arm != Arm::NONE) ImGui::TextDisabled ("%s", ("Turn: " + g_pOrbiter->Controls ().Key ("build_left") + (g_pOrbiter->Controls ().Key ("build_left").empty () ? "" : ", ") + g_pOrbiter->Controls ().Key ("build_right") + "    15 deg: " + g_pOrbiter->Controls ().Key ("build_left_fine") + (g_pOrbiter->Controls ().Key ("build_left_fine").empty () ? "" : ", ") + g_pOrbiter->Controls ().Key ("build_right_fine")).c_str ());
	else if (selected >= 0) ImGui::TextDisabled ("Drag the arrows or the ring; R turns it, Delete removes it.");
	else ImGui::TextDisabled ("Choose a piece, or click one to select it.");
	DrawScene (c);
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
