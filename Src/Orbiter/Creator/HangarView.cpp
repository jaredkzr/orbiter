// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the hangar's 3D view - the ship's elements marked where
// they are (thrusters, touchdown points, docks, attachments, lights, the
// camera), the overlays (CG, centre of thrust, centre of lift, the hulls'
// creases, the waterline), the move handles on the selected element, and
// the mouse: orbiting and zooming the camera, picking marks, dragging
// handles, placing on the mesh.
// =======================================================================

#include "Hangar.h"
#include "Stages.h" // [stages]
#include "Build.h" // [build]
#include "Viewport.h"
#include "Camera.h" // [camera19]
#include "ConvexGeometry.h" // [camera19]
#include "ViewCube.h" // [layout19]
#include "Gizmo.h" // [gizmo19]
#include "GuideUI.h" // [layout19]
#include "Vessel.h"
#include "Body.h" // [gizmo19] (ship_axis)
#include "GenericVessel.h" // [B1] (ship_def)
#include "ShapeEdit.h" // [panes19]
#include "ShapePanes.h" // [panes19]
#include "RefImages.h" // [refimg19]
#include "TechLevel.h" // [accfixB] (thrust_miss)
#include "Mfd.h" // [accfixE] (mfd_saved_gone)
#include "hud.h"
#include "Psys.h"
#include <filesystem>
#include "UiTheme.h"
#include "IconsLucide.h"
#include "UiAnchor.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstring>

extern Camera *g_camera; // [camera19]
extern PlanetarySystem *g_psys; // [accfixE]

namespace creator {

namespace {
	Vector V (const Vec3 &a) { return Vector (a[0], a[1], a[2]); }
	Vec3 W (const Vector &a) { return Vec3{ a.x, a.y, a.z }; }
	const char *AXIS[3] = { "X", "Y", "Z" };
	ImU32 Rgb (unsigned rgb, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32 (ui::Srgb (rgb, a)); }
	// the marks' colours: thrust amber, lift green, water blue, hulls pale blue
	constexpr unsigned THRUST = 0xF2A33A, LIFT = 0x6FE3B4, WATER = 0x3FA9F5, HULL = 0x8FD3FF;
}

// [m0] an element given in a part's frame: that part's placement (none: the design frame)
vdef::Placement FrameOf (const vdef::VesselDef &d, const std::string &part)
{
	if (!part.empty ())
		if (const vdef::Part *p = d.FindPart (part)) return vdef::PlacementOf (d, *p);
	return vdef::Placement ();
}

bool HasPartFrames (const vdef::VesselDef &d)
{
	for (auto &t : d.thrusters) if (!t.part.empty ()) return true;
	for (auto &t : d.docks) if (!t.part.empty ()) return true;
	for (auto &t : d.attachments) if (!t.part.empty ()) return true;
	for (auto &t : d.lights) if (!t.part.empty ()) return true;
	for (auto &t : d.aero.airfoils) if (!t.part.empty ()) return true;
	for (auto &g : d.gear.sets) for (auto &q : g.points) if (!q.part.empty ()) return true;
	return !d.cockpit.cameraPart.empty ();
}

bool HangarDlg::SelPos (Vector &p) const
{
	const Hangar &h = H();
	const vdef::VesselDef &d = h.doc.def;
	const Selection &s = h.sel;
	auto at = [&](const std::string &part, const Vec3 &q) { p = V(FrameOf (d, part).Apply (q)); return true; }; // ([m0] in its part's frame)
	switch (s.kind) {
	case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) return at (t.part, t.pos); break;
	case Kind::DOCK: for (auto &t : d.docks) if (t.id == s.id) return at (t.part, t.pos); break;
	case Kind::ATTACH: for (auto &t : d.attachments) if (t.id == s.id) return at (t.part, t.pos); break;
	case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id) return at (t.part, t.pos); break;
	case Kind::CAMERA: if (d.cockpit.cameraPos) return at (d.cockpit.cameraPart, *d.cockpit.cameraPos); break;
	case Kind::MASS: // (the first part's CG: in the part's frame)
		if (!d.parts.empty()) { p = V(vdef::PlacementOf (d, d.parts[0]).Apply (d.parts[0].cg.value_or (Vec3{ 0, 0, 0 }))); return true; }
		break;
	case Kind::GEAR:
		for (auto &g : d.gear.sets)
			if (g.id == s.id && s.point >= 0 && s.point < (int)g.points.size()) return at (g.points[s.point].part, g.points[s.point].pos);
		break;
	default: break;
	}
	return false;
}

void HangarDlg::SetSelPos (const Vector &p)
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	const Selection &s = h.sel;
	auto in = [&](const std::string &part) { return FrameOf (d, part).Unapply (W(p)); }; // ([m0] into its part's frame)
	switch (s.kind) {
	case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) t.pos = in (t.part); break;
	case Kind::DOCK: for (auto &t : d.docks) if (t.id == s.id) t.pos = in (t.part); break;
	case Kind::ATTACH: for (auto &t : d.attachments) if (t.id == s.id) t.pos = in (t.part); break;
	case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id) t.pos = in (t.part); break;
	case Kind::CAMERA: d.cockpit.cameraPos = in (d.cockpit.cameraPart); break;
	case Kind::MASS: if (!d.parts.empty()) d.parts[0].cg = vdef::PlacementOf (d, d.parts[0]).Unapply (W(p)); break;
	case Kind::GEAR:
		for (auto &g : d.gear.sets)
			if (g.id == s.id && s.point >= 0 && s.point < (int)g.points.size()) g.points[s.point].pos = in (g.points[s.point].part);
		break;
	default: break;
	}
}

bool HangarDlg::SelDir (Vector &dir, Vector *up) const
{
	const Hangar &h = H();
	const vdef::VesselDef &d = h.doc.def;
	const Selection &s = h.sel;
	auto get = [&](const std::string &part, const Vec3 &a, const Vec3 *b) {
		vdef::Placement pl = FrameOf (d, part);
		dir = V(pl.ApplyDir (a));
		if (up) *up = b ? V(pl.ApplyDir (*b)) : Vector ();
		return dir.length () > 1e-9;
	};
	switch (s.kind) {
	case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) return get (t.part, t.dir, nullptr); break;
	case Kind::DOCK: for (auto &t : d.docks) if (t.id == s.id) return get (t.part, t.dir, &t.rot); break;
	case Kind::ATTACH: for (auto &t : d.attachments) if (t.id == s.id) return get (t.part, t.dir, &t.rot); break;
	case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id && t.type == "spot") return get (t.part, t.dir, nullptr); break;
	case Kind::CAMERA:
		if (d.cockpit.cameraPos) return get (d.cockpit.cameraPart, d.cockpit.cameraDir.value_or (Vec3{ 0, 0, 1 }), nullptr);
		break;
	default: break;
	}
	return false;
}

void HangarDlg::SetSelDir (const Vector &dir, const Vector &up)
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	const Selection &s = h.sel;
	auto in = [&](const std::string &part, const Vector &v) { // (a unit vector, rounded: 1e-6)
		Vec3 r = FrameOf (d, part).UnapplyDir (W(v.unit ()));
		for (double &c : r) c = std::round (c * 1e6) / 1e6;
		return r;
	};
	switch (s.kind) {
	case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) t.dir = in (t.part, dir); break;
	case Kind::DOCK: for (auto &t : d.docks) if (t.id == s.id) { t.dir = in (t.part, dir); t.rot = in (t.part, up); } break;
	case Kind::ATTACH: for (auto &t : d.attachments) if (t.id == s.id) { t.dir = in (t.part, dir); t.rot = in (t.part, up); } break;
	case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id) t.dir = in (t.part, dir); break;
	case Kind::CAMERA: d.cockpit.cameraDir = in (d.cockpit.cameraPart, dir); break;
	default: break;
	}
}

// [gizmo19] the view with the design frame as its frame (the vessel's frame is the design's less the CG)
View DesignView (const View &v, const Vector &cg)
{
	View d = v;
	d.vpos = v.vpos - mul (v.vrot, cg);
	gizmo::SetPx (ui::Px (1)); // (the gizmo's size on this screen)
	return d;
}

// [gizmo19] the gizmo drawn (Gizmo.h): rings, planes' squares, arrows; anchors for the input tests:
// hangar.handle.x|y|z (an arrow's middle), hangar.plane.xy|yz|zx, hangar.rotate.x|y|z (a point on a ring)
void gizmo::Draw (const View &v, ImDrawList *dl, const Vector &o, unsigned mask, Part hot, Part active)
{
	double L = Length (v, o);
	auto alpha = [&](Part p) { return active == NONE ? (p == hot ? 1.0f : 0.85f) : (p == active ? 1.0f : 0.22f); };
	auto thick = [&](Part p) { return p == hot || p == active ? 4.0f : 2.5f; };
	static const char *AXN[3] = { "x", "y", "z" }, *PL[3] = { "xy", "yz", "zx" };
	if (mask & ROTATE)
		for (Part p : { RX, RY, RZ }) {
			int ax = AxisIndex (p);
			Ring (v, dl, o, Axis (p), RING * L, AxisColour (ax, alpha (p)), thick (p) - 0.5f, RING_SEG);
			Vector u, w;
			RingBasis (p, u, w);
			ImVec2 s;
			if (Project (v, o + (u + w) * (RING * L * 0.70710678), s)) uianchor::Set ((std::string ("hangar.rotate.") + AXN[ax]).c_str (), s.x, s.y);
		}
	if (mask & MOVE) {
		for (Part p : { PXY, PYZ, PZX }) {
			int ia = AxisIndex (p), ib = (ia + 1) % 3;
			Vector a (ia == 0, ia == 1, ia == 2), b (ib == 0, ib == 1, ib == 2);
			double r0 = PLANE_IN * L, r1 = PLANE_OUT * L;
			Vector c[4] = { o + a * r0 + b * r0, o + a * r1 + b * r0, o + a * r1 + b * r1, o + a * r0 + b * r1 };
			ImVec2 q[4];
			bool ok = true;
			for (int i = 0; i < 4 && ok; i++) ok = Project (v, c[i], q[i]);
			if (!ok) continue;
			int nx = 3 - ia - ib; // (coloured as the axis it moves across: its normal's)
			dl->AddQuadFilled (q[0], q[1], q[2], q[3], AxisColour (nx, alpha (p) * (p == hot || p == active ? 0.55f : 0.28f)));
			dl->AddQuad (q[0], q[1], q[2], q[3], AxisColour (nx, alpha (p)), 1.5f);
			ImVec2 m ((q[0].x + q[2].x) * 0.5f, (q[0].y + q[2].y) * 0.5f);
			uianchor::Set ((std::string ("hangar.plane.") + PL[ia]).c_str (), m.x, m.y);
		}
		for (Part p : { AX, AY, AZ }) {
			int ax = AxisIndex (p);
			Vector e = Axis (p);
			Arrow (v, dl, o + e * (ARROW_FROM * L), o + e * L, AxisColour (ax, alpha (p)), thick (p), ui::Px (13));
			ImVec2 s;
			if (Project (v, o + e * (L * 1.14), s)) dl->AddText (ImVec2(s.x - ui::Px (4), s.y - ui::Px (8)), AxisColour (ax, alpha (p)), AXIS[ax]);
			if (Project (v, o + e * (L * 0.7), s)) uianchor::Set ((std::string ("hangar.handle.") + AXN[ax]).c_str (), s.x, s.y);
		}
		ImVec2 c;
		if (Project (v, o, c)) {
			dl->AddCircleFilled (c, ui::Px (4.5f), ui::Col32 (ui::WINDOW, 0.9f));
			dl->AddCircle (c, ui::Px (4.5f), ui::Col32 (ui::TEXT, 0.9f), 0, 1.5f);
		}
	}
}

// =======================================================================

void HangarDlg::DrawView ()
{
	Hangar &h = H();
	picks.clear ();
	if (!stages::ShowMarks ()) return; // [stages] (Systems' marks; Stages draws its brackets)
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return;
	// ([m0] the marks of elements given in a part's frame: placed)
	vdef::VesselDef placed;
	const bool framed = HasPartFrames (h.doc.def);
	if (framed) placed = vdef::Resolved (h.doc.def);
	const vdef::VesselDef &def = framed ? placed : h.doc.def;
	Vec3 cg3 = Cg ();
	Vector cg = V(cg3);
	auto L = [&](const Vec3 &p) { return V(p) - cg; }; // design frame -> vessel frame
	ImDrawList *dl = ImGui::GetBackgroundDrawList ();
	ImU32 accent = ui::Col32 (ui::ACCENT), dim = ui::Col32 (ui::TEXT, 0.6f), faint = ui::Col32 (ui::TEXT, 0.32f);
	ui::PushFont (ui::GetFonts().medium, ui::SIZE_SMALL);
	auto pick = [&](const Vector &local, const Selection &s) {
		ImVec2 sp;
		if (v.Project (local, sp)) {
			picks.push_back ({ sp, s });
			// (tests aim at the marks: hangar.mark.<id>)
			if (!s.id.empty ()) uianchor::Set (("hangar.mark." + s.id).c_str(), sp.x, sp.y);
		}
	};
	{
		ImVec2 c;
		if (v.Project (Vector (0, 0, 0), c)) uianchor::Set ("hangar.ship", c.x, c.y); // (the CG: a click there hits the hull)
	}
	const Selection &sel = h.sel;

	// ---- overlays under the marks
	if (h.overlay[3]) {
		ImU32 hc = Rgb (HULL, 0.30f);
		for (const auto &e : HullCreases ()) Line (v, dl, e.first - cg, e.second - cg, hc, 1.0f);
	}
	if (h.overlay[4]) {
		Vector n; double d;
		ImU32 wc = Rgb (WATER, 0.95f);
		if (Waterline (n, d)) {
			std::vector<std::pair<Vector, Vector>> segs;
			HullSection (n, d, segs);
			Vector far (-1e30, 0, 0);
			for (const auto &sg : segs) {
				Line (v, dl, sg.first - cg, sg.second - cg, wc, 2.0f);
				if (sg.first.x > far.x) far = sg.first;
			}
			ImVec2 s;
			char t[96];
			snprintf (t, sizeof(t), ICON_LC_WAVES "  Waterline (floats, CG %.2f m above the water)", h.floatDepth);
			if (!segs.empty() && v.Project (far - cg, s)) Label (dl, ImVec2(s.x + ui::Px (10), s.y), wc, t);
		} else if (h.floatKnown) {
			ImVec2 s;
			if (v.Project (Vector (0, 0, 0), s)) Label (dl, ImVec2(s.x + ui::Px (16), s.y + ui::Px (22)), Rgb (WATER), ICON_LC_WAVES "  Sinks: heavier than the water it displaces");
		}
	}

	// ---- touchdown points: the sets (the selected one in the accent), their ground triangle
	for (const auto &ts : def.gear.sets) {
		bool on = sel.kind == Kind::GEAR && sel.id == ts.id;
		bool first = &ts == &def.gear.sets[0];
		if (!on && !first && sel.kind == Kind::GEAR) continue; // (one set at a time when editing gear)
		ImU32 col = on ? accent : first ? dim : faint;
		if (ts.points.size() >= 3) {
			ImU32 tc = on ? ui::Col32 (ui::ACCENT, 0.7f) : faint;
			for (int i = 0; i < 3; i++) Line (v, dl, L(ts.points[i].pos), L(ts.points[(i + 1) % 3].pos), tc, 1.5f);
		}
		for (size_t i = 0; i < ts.points.size(); i++) {
			ImVec2 s;
			if (!v.Project (L(ts.points[i].pos), s)) continue;
			bool ps = on && sel.point == (int)i;
			float r = ps ? ui::Px (8) : on ? ui::Px (6.5f) : ui::Px (5);
			Diamond (dl, s, r, ps ? ui::Col32 (ui::ACCENT) : on ? ui::Col32 (ui::ACCENT, 0.45f) : ui::Col32 (ui::BACKDROP, 0.7f), col);
			if (on) {
				char t[16]; snprintf (t, sizeof(t), "%d", (int)i + 1);
				Label (dl, ImVec2(s.x + ui::Px (12), s.y), ui::Col32 (ui::TEXT), t);
			}
			Selection ss; ss.kind = Kind::GEAR; ss.id = ts.id; ss.point = (int)i;
			picks.push_back ({ s, ss });
			uianchor::Set (("hangar.mark." + ts.id + "." + std::to_string (i + 1)).c_str(), s.x, s.y);
		}
	}

	// ---- thrusters: a nozzle ring and the exhaust's way
	for (const auto &t : def.thrusters) {
		bool on = sel.kind == Kind::THRUSTER && sel.id == t.id;
		Vector p = L(t.pos), d = V(t.dir);
		if (d.length () < 1e-9) d = Vector (0, 0, 1);
		d = d.unit ();
		bool small = t.thrust < 0.02 * std::max (1.0, h.fig.full * 9.81);
		double sz = std::max (0.5, def.size ? *def.size : 10.0);
		double len = small ? 0.06 * sz : 0.12 * sz + 0.04 * sz * std::cbrt (t.thrust / std::max (1.0, h.fig.full * 9.81));
		double r = small ? 0.012 * sz : 0.03 * sz;
		ImU32 col = on ? accent : small ? faint : dim;
		Ring (v, dl, p, d, r, col, on ? 2.5f : 1.5f, 20);
		if (!small || on) Arrow (v, dl, p, p - d * len, col, on ? 2.5f : 1.5f, on ? ui::Px (12) : ui::Px (8));
		Selection s; s.kind = Kind::THRUSTER; s.id = t.id;
		pick (p, s);
		if (on) {
			ImVec2 sp;
			char lbl[96]; snprintf (lbl, sizeof(lbl), "%s  ·  %.0f kN", t.id.c_str(), t.thrust / 1000);
			if (v.Project (p, sp)) Label (dl, ImVec2(sp.x + ui::Px (18), sp.y + ui::Px (24)), ui::Col32 (ui::TEXT), lbl);
		}
	}
	// [m0] (tests: where the live ship has its thrusters, hangar.live.<id>: the
	// marks above should be there)
	if (uianchor::Enabled ()) {
		VESSEL *vi = ship->GetModuleInterface ();
		if (vi->GetThrusterCount () == def.thrusters.size ())
			for (size_t i = 0; i < def.thrusters.size (); i++) {
				VECTOR3 r;
				vi->GetThrusterRef (vi->GetThrusterHandleByIndex ((DWORD)i), r);
				ImVec2 sp;
				if (v.Project (Vector (r.x, r.y, r.z), sp)) uianchor::Set (("hangar.live." + def.thrusters[i].id).c_str(), sp.x, sp.y);
			}
	}
	// ---- docks and attachments: a ring and the way out
	for (const auto &dk : def.docks) {
		bool on = sel.kind == Kind::DOCK && sel.id == dk.id;
		Vector p = L(dk.pos), n = V(dk.dir).unit ();
		ImU32 col = on ? accent : dim;
		Ring (v, dl, p, n, 0.6, col, on ? 2.5f : 1.5f);
		Arrow (v, dl, p, p + n * 1.4, col, on ? 2.5f : 1.5f, ui::Px (9));
		Line (v, dl, p, p + V(dk.rot).unit () * 0.6, col, 1.5f);
		ImVec2 s;
		if (v.Project (p + n * 1.55, s)) Label (dl, ImVec2(s.x + ui::Px (6), s.y), col, (std::string (ICON_LC_LINK "  ") + dk.id).c_str());
		Selection ss; ss.kind = Kind::DOCK; ss.id = dk.id;
		pick (p, ss);
	}
	for (const auto &a : def.attachments) {
		bool on = sel.kind == Kind::ATTACH && sel.id == a.id;
		Vector p = L(a.pos), n = V(a.dir).unit ();
		ImU32 col = on ? accent : dim;
		Ring (v, dl, p, n, 0.35, col, on ? 2.5f : 1.5f, 4);
		Arrow (v, dl, p, p + n * 1.0, col, on ? 2.5f : 1.5f, ui::Px (8));
		ImVec2 s;
		if (v.Project (p + n * 1.1, s)) Label (dl, ImVec2(s.x + ui::Px (6), s.y), col, (std::string (ICON_LC_ANCHOR "  ") + a.id).c_str());
		Selection ss; ss.kind = Kind::ATTACH; ss.id = a.id;
		pick (p, ss);
	}
	// ---- lights: their colour
	for (const auto &l : def.lights) {
		bool on = sel.kind == Kind::LIGHT && sel.id == l.id;
		ImVec2 s;
		Vector p = L(l.pos);
		if (!v.Project (p, s)) continue;
		Vec3 c = l.type == "beacon" ? l.colour : Vec3{ l.diffuse[0], l.diffuse[1], l.diffuse[2] };
		ImVec4 c4 ((float)std::min (1.0, c[0]), (float)std::min (1.0, c[1]), (float)std::min (1.0, c[2]), 1.0f);
		dl->AddCircleFilled (s, ui::Px (9), ImGui::ColorConvertFloat4ToU32 (ImVec4(c4.x, c4.y, c4.z, 0.2f)));
		dl->AddCircleFilled (s, ui::Px (4), ImGui::ColorConvertFloat4ToU32 (c4));
		dl->AddCircle (s, ui::Px (4), on ? accent : ui::Col32 (ui::BACKDROP, 0.8f), 0, on ? 2.5f : 1.0f);
		if (l.type == "spot") Arrow (v, dl, p, p + V(l.dir).unit () * 1.2, on ? accent : faint, 1.5f, ui::Px (7));
		if (on) Label (dl, ImVec2(s.x + ui::Px (14), s.y), ui::Col32 (ui::TEXT), l.id.c_str());
		Selection ss; ss.kind = Kind::LIGHT; ss.id = l.id;
		picks.push_back ({ s, ss });
		uianchor::Set (("hangar.mark." + l.id).c_str(), s.x, s.y);
	}
	// ---- the cockpit camera: a small view frustum
	if (def.cockpit.cameraPos) {
		bool on = sel.kind == Kind::CAMERA;
		Vector p = L(*def.cockpit.cameraPos);
		Vector d = def.cockpit.cameraDir ? V(*def.cockpit.cameraDir).unit () : Vector (0, 0, 1);
		Vector u (0, 1, 0);
		if (std::fabs (dotp (u, d)) > 0.95) u = Vector (0, 0, 1);
		Vector rgt = crossp (u, d).unit ();
		u = crossp (d, rgt);
		Vector q[4];
		for (int i = 0; i < 4; i++) q[i] = p + d * 0.9 + rgt * ((i & 1) ? 0.45 : -0.45) + u * ((i & 2) ? 0.3 : -0.3);
		ImU32 col = on ? accent : dim;
		for (int i = 0; i < 4; i++) Line (v, dl, p, q[i], col, 1.2f);
		Line (v, dl, q[0], q[1], col, 1.2f); Line (v, dl, q[1], q[3], col, 1.2f);
		Line (v, dl, q[3], q[2], col, 1.2f); Line (v, dl, q[2], q[0], col, 1.2f);
		Selection ss; ss.kind = Kind::CAMERA;
		pick (p, ss);
	}

	// ---- centre of thrust (the main engines)
	if (h.overlay[1] && h.fig.hasCot) {
		Vector ct = L(h.fig.cot);
		double sz = std::max (0.5, def.size ? *def.size : 10.0);
		Arrow (v, dl, ct, ct + V(h.fig.cotDir) * (0.3 * sz), Rgb (THRUST), 3.0f, ui::Px (14));
		ImVec2 s;
		if (v.Project (ct, s)) {
			dl->AddCircleFilled (s, ui::Px (6), Rgb (THRUST));
			char t[96]; snprintf (t, sizeof(t), ICON_LC_FLAME "  Thrust  %.2f m off the CG", h.fig.cotOffset);
			float tw = ImGui::CalcTextSize (t).x;
			Label (dl, ImVec2(s.x - tw - ui::Px (16), s.y - ui::Px (22)), Rgb (THRUST), t); // (left and above: the selected thruster's label is right and below)
		}
	}
	// ---- centre of lift (the wings)
	if (h.overlay[2] && h.fig.hasCol) {
		ImVec2 s;
		if (v.Project (L(h.fig.col), s)) {
			ImU32 lc = Rgb (LIFT);
			dl->AddCircle (s, ui::Px (9), lc, 0, 2.5f);
			dl->AddLine (ImVec2(s.x, s.y - ui::Px (9)), ImVec2(s.x, s.y - ui::Px (34)), lc, 2.5f);
			char t[128];
			double pc = h.fig.colChord > 0 ? 100 * h.fig.colMargin / h.fig.colChord : 0;
			snprintf (t, sizeof(t), ICON_LC_WIND "  Lift  %.2f m %s the CG (%.1f %%)", std::fabs (h.fig.colMargin), h.fig.colMargin >= 0 ? "aft of" : "AHEAD of", pc);
			Label (dl, ImVec2(s.x + ui::Px (14), s.y - ui::Px (26)), h.fig.colMargin >= 0 ? lc : ui::Col32 (ui::WARNING), t);
		}
	}
	// ---- centre of gravity
	if (h.overlay[0]) {
		ImVec2 s;
		if (v.Project (Vector (0, 0, 0), s)) {
			CgSymbol (dl, s, ui::Px (9));
			Label (dl, ImVec2(s.x + ui::Px (16), s.y - ui::Px (2)), ui::Col32 (ui::TEXT), "CG");
		}
		Selection ss; ss.kind = Kind::MASS;
		pick (Vector (0, 0, 0), ss);
	}

	// ---- [gizmo19] the gizmo on the selected element (design 19, 6.3): move arrows and planes, and rotate
	// rings when it has a direction (one Select tool: no separate Move and Rotate)
	Vector sp, sd, su;
	if (h.tool != 2 && SelPos (sp)) {
		unsigned mask = gizmo::MOVE | (SelDir (sd, &su) ? gizmo::ROTATE : 0u);
		View vd = DesignView (v, cg);
		ImVec2 mp = ImGui::GetIO ().MousePos;
		gizmo::Part hot = gzActive == gizmo::NONE && overView ? gizmo::HitTest (vd, sp, mp, mask) : gizmo::NONE;
		gizmo::Draw (vd, dl, sp, mask, hot, (gizmo::Part)gzActive);
		if (gizmo::IsRing ((gizmo::Part)gzActive)) {
			char t[32]; snprintf (t, sizeof(t), "%+.1f°", rotShown * DEG);
			Label (dl, ImVec2(mp.x + ui::Px (18), mp.y + ui::Px (14)), AxisColour (gizmo::AxisIndex ((gizmo::Part)gzActive)), t);
		}
	}
	ui::PopFont ();
}

// =======================================================================

void HangarDlg::ViewInput ()
{
	Hangar &h = H();
	ImGuiIO &io = ImGui::GetIO ();
	ImGuiContext &g = *GImGui;
	overView = g.HoveredWindow == nullptr && !g.ActiveId;
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return;
	Vector cg = V(Cg ());
	ImVec2 mp = io.MousePos;

	// [camera19] an orbit begins: the pivot glides to what it orbits (the selection, else the ship's
	// box centre); a pan or a zoom toward the mouse moves it off until the next orbit
	if (dragCam && !wasOrbit) pivotGoal = h.OrbitCentre (), pivotGlide = 12;
	wasOrbit = dragCam;
	if (pivotGlide > 0 && g_camera) {
		pivotGlide--;
		Vector p = g_camera->Pivot ();
		g_camera->SetPivot (pivotGlide ? p + (pivotGoal - p) * 0.3 : pivotGoal);
	}
	KeepEyeOut (); // [fix1] (after a glide, an orbit step or an edit, the eye is backed out of any hull)

	// the camera: drag (left on empty space, or right) orbits, the wheel zooms;
	// [m0] a middle drag, or a drag with Shift, pans (F frames the ship again)
	if (dragCam) {
		if (io.MouseDown[0] || io.MouseDown[1]) {
			if (io.KeyShift) dragPan = true, dragCam = false; // (Shift during an orbit: pans from here)
			else {
				if (io.MouseDelta.x != 0) oapiCameraRotAzimuth (-io.MouseDelta.x * 0.006);
				if (io.MouseDelta.y != 0) oapiCameraRotPolar (io.MouseDelta.y * 0.006);
			}
		} else dragCam = false;
	}
	if (dragPan) {
		if (io.MouseDown[0] || io.MouseDown[1] || io.MouseDown[2]) {
			if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) {
				// (the point orbited moves with the mouse: metres per pixel at its distance)
				double dist = std::max (0.5, oapiCameraTargetDist ());
				double mpp = dist / std::max (1.0, v.f);
				Vector dc (-io.MouseDelta.x * mpp, io.MouseDelta.y * mpp, 0.0);
				PanView (tmul (v.vrot, mul (v.crot, dc)));
			}
		} else dragPan = false;
		return;
	}
	if (overView && io.MouseWheel != 0) CameraZoom (mp, io.MouseWheel); // [camera19] (toward the mouse, within the limits)
	if (overView && ImGui::IsMouseClicked (ImGuiMouseButton_Right)) { dragCam = true; dragPan = io.KeyShift; }
	if (overView && ImGui::IsMouseClicked (ImGuiMouseButton_Middle)) dragPan = true;

	// [gizmo19] the gizmo being dragged: a move arrow or plane (the element's position), a ring (its direction)
	if (gzActive != gizmo::NONE) {
		gizmo::Part gp = (gizmo::Part)gzActive;
		View vd = DesignView (v, cg);
		if (io.MouseDown[0]) {
			if (gizmo::IsMove (gp)) SetSelPos (gizmo::DragMove (gp, vd, dragStart, dragMouse, mp, gizmo::SnapMove (io.KeyCtrl, io.KeyShift)));
			else {
				Vector sp;
				if (SelPos (sp)) rotA += gizmo::DragAngle (gp, vd, sp, dragMouse, mp, 0.0);
				dragMouse = mp;
				rotShown = gizmo::Snap (rotA, gizmo::SnapAngle (io.KeyCtrl, io.KeyShift));
				Vector k = gizmo::Axis (gp);
				SetSelDir (gizmo::Turn (rotDir0, k, rotShown), rotUp0.length () > 1e-9 ? gizmo::Turn (rotUp0, k, rotShown) : Vector ());
			}
		} else {
			gzActive = gizmo::NONE;
			Edited ();
		}
		return;
	}
	if (stages::GetBench () == stages::BUILD && build::GizmoDrag ()) return; // [gizmo19] (a part's gizmo or body being dragged)

	if (!overView || !ImGui::IsMouseClicked (ImGuiMouseButton_Left)) return;
	if (stages::GetBench () != stages::COCKPIT && stages::GetBench () != stages::FLIGHTS && viewcube::Click (mp)) return; // [layout19]
	if (stages::GetBench () == stages::BUILD) { // [build] (a part placed or picked; else the drag orbits)
		if (!build::ViewClick (mp)) { if (io.KeyShift) dragPan = true; else dragCam = true; }
		return;
	}

	// [gizmo19] the gizmo under the mouse?
	Vector sp, sd, su;
	if (h.tool != 2 && SelPos (sp)) {
		unsigned mask = gizmo::MOVE | (SelDir (sd, &su) ? gizmo::ROTATE : 0u);
		View vd = DesignView (v, cg);
		gizmo::Part gp = gizmo::HitTest (vd, sp, mp, mask);
		if (gp != gizmo::NONE) {
			if (h.doc.readOnly) { h.status = "An example ship: duplicate it to change it", h.statusError = true, h.statusT = 0; return; }
			gzActive = gp;
			dragStart = sp;
			dragMouse = mp;
			rotDir0 = sd, rotUp0 = su;
			rotA = 0, rotShown = 0;
			return;
		}
	}
	// place on the mesh
	if (h.tool == 2) {
		Vector org = v.Eye () + cg, dir = v.Ray (mp), hit, n;
		if (!SelPos (sp)) { h.status = "Place on mesh: select a thruster, dock, light, touchdown point or the camera first"; h.statusError = false; h.statusT = 0; return; }
		if (h.doc.readOnly) { h.status = "An example ship: duplicate it to change it", h.statusError = true, h.statusT = 0; return; }
		if (!PickMesh (org, dir, hit, n)) return;
		const Selection &s = h.sel;
		// (positions and directions through SetSelPos, SetSelDir: [m0] in the element's part's frame)
		switch (s.kind) {
		case Kind::THRUSTER: SetSelPos (hit); SetSelDir (-n, Vector ()); break; // (it pushes into the surface)
		case Kind::DOCK: {
			Vector up = std::fabs (n.y) < 0.9 ? Vector (0, 1, 0) : Vector (0, 0, 1);
			SetSelPos (hit); SetSelDir (n, (up - n * dotp (up, n)).unit ());
			} break;
		case Kind::ATTACH: {
			Vector up = std::fabs (n.z) < 0.9 ? Vector (0, 0, 1) : Vector (0, 1, 0);
			SetSelPos (hit); SetSelDir (n, (up - n * dotp (up, n)).unit ());
			} break;
		case Kind::LIGHT: {
			SetSelPos (hit + n * 0.05);
			Vector dd;
			if (SelDir (dd, nullptr)) SetSelDir (n, Vector ()); // (a spot light faces out)
			} break;
		default: SetSelPos (hit); break;
		}
		Edited ();
		return;
	}
	// a mark under the mouse: select it; else the drag orbits the camera
	float best = ui::Px (12) * ui::Px (12);
	const Pick *hitPick = nullptr;
	for (const Pick &p : picks) {
		float dx = p.s.x - mp.x, dy = p.s.y - mp.y, d2 = dx * dx + dy * dy;
		if (d2 < best) best = d2, hitPick = &p;
	}
	if (hitPick) h.sel = hitPick->sel;
	else if (io.KeyShift) dragPan = true; // [m0] (Shift+drag on empty space: pan)
	else dragCam = true;
}

// [gizmo19] the nudge keys (design 19, 6.3) and Systems' duplicate
bool NudgeStep (Vector &step)
{
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput || ImGui::IsAnyItemActive () || io.KeyCtrl || io.KeyAlt) return false;
	static const ImGuiKey keys[6] = { ImGuiKey_RightArrow, ImGuiKey_LeftArrow, ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_PageUp, ImGuiKey_PageDown };
	int k = -1;
	for (int i = 0; i < 6 && k < 0; i++) if (ImGui::IsKeyPressed (keys[i], true)) k = i;
	if (k < 0) return false;
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return false;
	step = gizmo::NudgeDir (v, k) * (io.KeyShift ? 1.0 : 0.1);
	return true;
}

void HangarDlg::SystemsKeys ()
{
	Hangar &h = H();
	ImGuiIO &io = ImGui::GetIO ();
	if (io.WantTextInput || ImGui::IsAnyItemActive () || h.doc.readOnly) return;
	if (io.KeyCtrl && ImGui::IsKeyPressed (ImGuiKey_D, false)) { if (!h.sel.id.empty ()) DuplicateSelected (false); return; }
	Vector step, p;
	if (h.tool == 2 || !SelPos (p) || !NudgeStep (step)) return;
	SetSelPos (p + step);
	Edited ();
}

// =======================================================================
// [camera19] The camera that never loses the ship (design 19, 6.2): it orbits the
// selection (else the ship's box centre), the wheel zooms toward the cursor and stops
// outside the hull and before the ship is smaller than 5 % of the view, and after a
// respawn (undo, redo, delete, a size change) or an axes switch it frames the ship
// again if the ship has left the view or fills less than 15 % of it.
// =======================================================================

namespace {
	// the collision hulls' points (design frame) of a part's symmetry group, or of every part ("")
	void HullPoints (const std::string &part, std::vector<std::vector<Vector>> &out)
	{
		out.clear ();
		const vdef::VesselDef &d = H().doc.def;
		std::vector<std::string> ids;
		if (!part.empty ()) ids = kit::SymGroup (d, part);
		for (const vdef::Part &p : d.parts) {
			if (!ids.empty () && std::find (ids.begin (), ids.end (), p.id) == ids.end ()) continue;
			const vdef::Part &src = vdef::DataOf (d, p);
			vdef::Placement pl = vdef::PlacementOf (d, p);
			for (const auto &hl : src.hulls) {
				std::vector<Vector> pts;
				for (const Vec3 &q : hl) pts.push_back (V(pl.Apply (q)));
				if (!pts.empty ()) out.push_back (pts);
			}
			if (src.hulls.empty () && !ids.empty ()) { // (no hulls: a metre about its origin)
				Vector o = V(pl.Apply (src.cg.value_or (Vec3{ 0, 0, 0 })));
				out.push_back ({ o - Vector (0.5, 0.5, 0.5), o + Vector (0.5, 0.5, 0.5) });
			}
		}
	}
	// a box of points (design frame); false if none
	bool PointsBox (const std::vector<std::vector<Vector>> &h, Vector &lo, Vector &hi)
	{
		lo = Vector (1e30, 1e30, 1e30), hi = Vector (-1e30, -1e30, -1e30);
		for (const auto &pts : h) for (const Vector &q : pts) {
			lo.x = std::min (lo.x, q.x), lo.y = std::min (lo.y, q.y), lo.z = std::min (lo.z, q.z);
			hi.x = std::max (hi.x, q.x), hi.y = std::max (hi.y, q.y), hi.z = std::max (hi.z, q.z);
		}
		return lo.x <= hi.x;
	}
	// the ship's box (design frame): a staged ship's whole stack, else its parts' hulls, else its mesh
	bool ShipHullBox (Vector &lo, Vector &hi)
	{
		if (stages::ViewBox (lo, hi)) return true;
		std::vector<std::vector<Vector>> h;
		HullPoints ("", h);
		if (PointsBox (h, lo, hi)) return true;
		return ShipBox (lo, hi);
	}
	// what the camera orbits and frames (design frame): the selection's hulls, else the ship's;
	// its box centre and the radius of the points about it
	bool Orbited (Vector &c, double &r, bool shipOnly = false)
	{
		std::string sel = shipOnly || stages::GetBench () != stages::BUILD ? std::string () : build::S().sel;
		if (!sel.empty () && !H().doc.def.FindPart (sel)) sel.clear ();
		std::vector<std::vector<Vector>> h;
		Vector lo, hi;
		if (!sel.empty ()) {
			HullPoints (sel, h);
			if (!PointsBox (h, lo, hi)) return Orbited (c, r, true);
		} else {
			if (!ShipHullBox (lo, hi)) return false;
			HullPoints ("", h);
		}
		c = (lo + hi) * 0.5;
		r = 0;
		for (const auto &pts : h) for (const Vector &q : pts) r = std::max (r, (q - c).length ());
		if (r <= 0) r = (hi - lo).length () * 0.5;
		r = std::max (r, 0.25);
		return true;
	}
	// the view's rectangle (the whole screen until the panels set it)
	ImVec4 ViewRect ()
	{
		ImVec4 r = H().viewRect;
		if (r.z - r.x < 10 || r.w - r.y < 10) { ImVec2 ds = ImGui::GetIO ().DisplaySize; r = ImVec4(0, 0, ds.x, ds.y); }
		return r;
	}
	// a box (design frame) on the screen; eyeIn: the eye inside the box; behind: some corner behind
	// the camera (the box's edges are cut at the camera's near plane, so a box reaching past the
	// camera is measured by its part in front); false if nothing of it is in front
	bool BoxScreen (const View &v, Vector lo, Vector hi, float &x0, float &y0, float &x1, float &y1, bool &eyeIn, bool &behind)
	{
		eyeIn = behind = false;
		Vector cg = V(Cg ());
		lo = lo - cg, hi = hi - cg;
		Vector e = v.Eye ();
		eyeIn = e.x >= lo.x && e.x <= hi.x && e.y >= lo.y && e.y <= hi.y && e.z >= lo.z && e.z <= hi.z;
		const double ZNEAR = 0.05;
		Vector c[8];
		for (int i = 0; i < 8; i++) {
			c[i] = v.ToCamera (Vector (i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z));
			if (c[i].z < ZNEAR) behind = true;
		}
		x0 = y0 = 1e9f, x1 = y1 = -1e9f;
		bool any = false;
		auto add = [&](const Vector &p) {
			float sx = (float)(v.c.x + v.f * p.x / p.z), sy = (float)(v.c.y - v.f * p.y / p.z);
			x0 = std::min (x0, sx), y0 = std::min (y0, sy), x1 = std::max (x1, sx), y1 = std::max (y1, sy);
			any = true;
		};
		for (int i = 0; i < 8; i++) {
			if (c[i].z >= ZNEAR) add (c[i]);
			for (int b = 0; b < 3; b++) { // (the edges from this corner: where they cross the near plane)
				int j = i ^ (1 << b);
				if (j < i) continue;
				if ((c[i].z < ZNEAR) != (c[j].z < ZNEAR)) {
					double t = (ZNEAR - c[i].z) / (c[j].z - c[i].z);
					add (c[i] + (c[j] - c[i]) * t);
				}
			}
		}
		return any;
	}
	bool ShipScreenBox (const View &v, float &x0, float &y0, float &x1, float &y1, bool &eyeIn, bool &behind)
	{
		Vector lo, hi;
		eyeIn = behind = false;
		return ShipHullBox (lo, hi) && BoxScreen (v, lo, hi, x0, y0, x1, y1, eyeIn, behind);
	}
	// [fix1] every part's collision hull as a polytope (design frame), made again after each respawn
	const std::vector<convex::Polytope> &Polys ()
	{
		static std::vector<convex::Polytope> polys;
		static int serial = -1;
		static size_t nparts = (size_t)-1;
		const Hangar &h = H();
		if (serial == h.serial && nparts == h.doc.def.parts.size ()) return polys;
		serial = h.serial, nparts = h.doc.def.parts.size ();
		polys.clear ();
		std::vector<std::vector<Vector>> pts;
		HullPoints ("", pts);
		for (const auto &q : pts) {
			convex::Polytope P;
			if (q.size () >= 4 && convex::Build (q, P)) polys.push_back (P);
		}
		return polys;
	}
	// [fix1] the eye's distance d from the pivot p (design frame) along back (from the pivot towards the
	// eye, unit) at which the eye is outside every hull, with a margin (5 % and 5 cm): d itself if it
	// is; zooming in from dFrom (> d), the first hull's surface met on the way stops it
	double ClearDist (double d, double dFrom, const Vector &p, const Vector &back)
	{
		std::vector<std::pair<double, double>> iv;
		for (const convex::Polytope &P : Polys ()) {
			double lo = 0, hi = 1e30;
			bool empty = false;
			for (const convex::Face &f : P.f) {
				double a = dotp (f.n, back), c = f.d - dotp (f.n, p);
				if (std::fabs (a) < 1e-12) { if (c < 0) { empty = true; break; } continue; }
				if (a > 0) hi = std::min (hi, c / a); else lo = std::max (lo, c / a);
			}
			if (empty || lo >= hi || hi >= 1e29) continue;
			iv.push_back ({ lo - 0.05, hi * 1.05 + 0.05 });
		}
		if (d < dFrom) for (const auto &x : iv) if (x.second <= dFrom + 1e-6 && x.second > d) d = x.second;
		for (int k = 0; k < 16; k++) {
			bool moved = false;
			for (const auto &x : iv) if (d > x.first && d < x.second) d = x.second, moved = true;
			if (!moved) break;
		}
		return d;
	}
	// [fix1] the pivot (design frame) and the direction from it to the eye
	bool ViewLine (const View &v, Vector &p, Vector &back)
	{
		if (!g_camera) return false;
		p = g_camera->Pivot () + V(Cg ());
		back = tmul (v.vrot, mul (v.crot, Vector (0, 0, -1))); // (the camera looks at the pivot along its +z)
		return back.length () > 1e-9;
	}
	// the eye's distance from the pivot (along the view) [m]: no nearer than the orbited hulls'
	// bounding sphere x 1.05 (and Orbiter's floor, one ship size), no further than where the ship's
	// box is 5 % of the view (its width or height, as ShipInView measures it)
	void ZoomLimits (const View &v, double &dmin, double &dmax)
	{
		Vessel *ship = Ship ();
		Vector cg = V(Cg ());
		dmin = ship ? ship->Size () : 1.0, dmax = 1e9;
		Vector c, sc;
		double r, sr = 0;
		Vector pivot = g_camera ? g_camera->Pivot () : Vector ();
		Vector eye = v.Eye ();
		Vector dir = pivot - eye;
		if (dir.length () < 1e-6) return;
		dir = dir.unit ();
		auto outside = [&](const Vector &centre, double rad) { // (the least d: pivot - dir d out of the sphere)
			Vector p = pivot - (centre - cg);
			double b = dotp (p, dir), disc = b * b - dotp (p, p) + rad * rad;
			return disc < 0 ? 0.0 : std::max (0.0, b + std::sqrt (disc));
		};
		if (Orbited (c, r)) dmin = std::max (dmin, outside (c, 1.05 * r));
		float x0, y0, x1, y1;
		bool eyeIn, behind;
		if (ShipScreenBox (v, x0, y0, x1, y1, eyeIn, behind) && !eyeIn && !behind) {
			ImVec4 vr = ViewRect ();
			double fill = std::max ((x1 - x0) / std::max (10.0f, vr.z - vr.x), (y1 - y0) / std::max (10.0f, vr.w - vr.y));
			double dist = std::max (1e-3, oapiCameraTargetDist ());
			if (fill > 0) dmax = std::max (dmin, dist * fill / 0.05); // (the box's size on the screen goes as 1 / distance)
		}
		(void)sc, (void)sr;
	}
}

Vector Hangar::OrbitCentre () const
{
	Vector c;
	double r;
	if (!Orbited (c, r)) return Vector ();
	Vec3 cg = Cg ();
	return c - V(cg);
}

void Hangar::FrameSelection ()
{
	Vessel *ship = Ship ();
	View v;
	Vector c;
	double r;
	if (!ship || !g_camera || !v.Begin (ship) || !Orbited (c, r)) return;
	g_camera->SetPivot (c - V(Cg ()));
	View v2;
	if (!v2.Begin (ship)) return;
	ImVec4 vr = ViewRect ();
	double span = std::max (10.0f, std::min (vr.z - vr.x, vr.w - vr.y));
	double d = 2.0 * r * v2.f / (0.8 * span); // (its bounding sphere 80 % of the view's smaller side; [layout19] was 70 %)
	double dmin, dmax;
	ZoomLimits (v2, dmin, dmax);
	d = std::max (dmin, std::min (dmax, d));
	Vector p, back; // [fix1]
	if (ViewLine (v2, p, back)) d = ClearDist (d, d, c, back);
	g_camera->SetDistance (d / std::max (1e-3, ship->Size ()));
}

bool Hangar::ShipInView (double minFraction) const
{
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return true; // (nothing to judge)
	float x0, y0, x1, y1;
	bool eyeIn, behind;
	if (!ShipScreenBox (v, x0, y0, x1, y1, eyeIn, behind)) return eyeIn;
	if (eyeIn) return true; // (inside its box: it fills the view)
	ImVec4 r = ViewRect ();
	float cx0 = std::max (x0, r.x), cy0 = std::max (y0, r.y), cx1 = std::min (x1, r.z), cy1 = std::min (y1, r.w);
	if (cx1 <= cx0 || cy1 <= cy0) return false;
	double fill = std::max ((cx1 - cx0) / (r.z - r.x), (cy1 - cy0) / (r.w - r.y));
	return fill >= minFraction;
}

bool PivotOnShip ()
{
	// (what the camera looks at, its pivot, within half the view's half-height of a hull at the
	// pivot's distance: else the middle of the view is empty space - e.g. where a part was deleted)
	Vessel *ship = Ship ();
	View v;
	if (!g_camera || !ship || !v.Begin (ship)) return true;
	std::vector<std::vector<Vector>> h;
	HullPoints ("", h);
	if (h.empty ()) return true;
	Vector p = g_camera->Pivot () + V(Cg ());
	double gap = 1e30;
	for (const auto &pts : h) {
		convex::Polytope P;
		if (pts.size () < 4 || !convex::Build (pts, P)) continue;
		double out = -1e30; // (the largest face distance: 0 or less inside; outside a lower bound of the distance)
		for (const convex::Face &f : P.f) out = std::max (out, dotp (f.n, p) - f.d);
		gap = std::min (gap, std::max (0.0, out));
	}
	if (gap >= 1e29) return true;
	ImVec4 vr = ViewRect ();
	double half = std::max (0.5, oapiCameraTargetDist ()) * 0.5 * (vr.w - vr.y) / std::max (1.0, v.f); // [m] at the pivot
	return gap <= 0.5 * half;
}

void Hangar::NoteRemoval (const std::vector<std::string> &parts)
{
	// [fix1] (the camera close on what goes: its pivot inside their box, a quarter larger): after the
	// respawn it frames the selection, or the ship (the user's complaint: a lost view after a delete)
	if (!g_camera) return;
	std::vector<std::vector<Vector>> h, all;
	for (const std::string &id : parts) { HullPoints (id, h); all.insert (all.end (), h.begin (), h.end ()); }
	Vector lo, hi;
	if (!PointsBox (all, lo, hi)) return;
	Vector m = (hi - lo) * 0.25 + Vector (0.3, 0.3, 0.3);
	Vector p = g_camera->Pivot () + V(Cg ());
	if (p.x >= lo.x - m.x && p.x <= hi.x + m.x && p.y >= lo.y - m.y && p.y <= hi.y + m.y && p.z >= lo.z - m.z && p.z <= hi.z + m.z)
		frameNext = true;
}

void Hangar::KeepInView ()
{
	if (stages::GetBench () == stages::BUILD && shapeedit::Active ()) { panes::FramePreviewSoon (); return; } // [panes19] (the preview corner)
	if (frameNext) {
		frameNext = false;
		FrameSelection ();
		printf ("Creator: camera: what it was close on was removed, framed again\n");
		return;
	}
	if (KeepEyeOut ()) printf ("Creator: camera: the eye was inside the hull, backed out\n"); // [fix1]
	if (!ShipInView () || !PivotOnShip ()) {
		FrameSelection ();
		printf ("Creator: camera: the ship was out of view, framed again\n");
	}
}

void Hangar::FramePreview ()
{
	Vessel *ship = Ship ();
	View v;
	Vector c;
	double r;
	if (!ship || !g_camera || !v.Begin (ship) || !Orbited (c, r, true)) return;
	g_camera->SetPivot (c - V(Cg ()));
	ImVec4 vr = ViewRect ();
	double span = std::max (10.0f, std::min (vr.z - vr.x, vr.w - vr.y));
	double d = 2.0 * r * v.f / (0.85 * span);
	g_camera->SetDistance (d / std::max (1e-3, ship->Size ()));
	// (the pivot moved so the ship's centre, at the pivot's depth, is seen at the rectangle's centre)
	View v2;
	if (!v2.Begin (ship)) return;
	double mpp = d / std::max (1.0, v2.f);
	Vector dc (((vr.x + vr.z) * 0.5 - v2.c.x) * mpp, -((vr.y + vr.w) * 0.5 - v2.c.y) * mpp, 0.0);
	PanView (tmul (v2.vrot, mul (v2.crot, dc)) * -1.0);
}

void Hangar::KeepCamera ()
{
	keptCam.on = false;
	if (!g_camera || !Ship ()) return;
	keptCam.pivot = g_camera->Pivot (), keptCam.dist = oapiCameraTargetDist (), keptCam.cls = cls;
	keptCam.on = true;
}

void Hangar::RestoreCamera ()
{
	Vessel *ship = Ship ();
	if (keptCam.on && g_camera && ship && keptCam.cls == cls) {
		g_camera->SetPivot (keptCam.pivot);
		g_camera->SetDistance (keptCam.dist / std::max (1e-3, ship->Size ()));
		keepInView = 3; // (the ship may have changed: in the view again)
	}
	keptCam.on = false;
}

void CameraZoom (const ImVec2 &mp, double notches)
{
	Vessel *ship = Ship ();
	View v;
	if (!ship || !g_camera || !v.Begin (ship)) return;
	double dist = std::max (1e-3, oapiCameraTargetDist ());
	double dmin, dmax;
	ZoomLimits (v, dmin, dmax);
	double nd = dist * std::pow (0.88, notches);
	nd = std::max (std::min (dmin, dist), std::min (std::max (dmax, dist), nd)); // (never pushed: only stopped)
	double k = nd / dist;
	// the point under the mouse at the pivot's depth stays under it: the pivot moves toward it by (1 - k)
	// (the mouse kept inside the view: zoomed out about a point off it, the ship would leave the view)
	ImVec4 vr = ViewRect ();
	double mx = std::clamp ((double)mp.x, (double)vr.x, (double)vr.z), my = std::clamp ((double)mp.y, (double)vr.y, (double)vr.w);
	double mpp = dist / std::max (1.0, v.f);
	Vector dc ((mx - v.c.x) * mpp, -(my - v.c.y) * mpp, 0.0);
	PanView (tmul (v.vrot, mul (v.crot, dc)) * (1.0 - k));
	Vector p, back; // [fix1] (every hull, not only the orbited ones: the eye stops outside all)
	if (ViewLine (v, p, back)) {
		p = g_camera->Pivot () + V(Cg ());
		nd = ClearDist (nd, dist, p, back);
	}
	g_camera->SetDistance (nd / std::max (1e-3, ship->Size ()));
}

bool KeepEyeOut ()
{
	Vessel *ship = Ship ();
	View v;
	Vector p, back;
	if (!ship || !g_camera || !v.Begin (ship) || !ViewLine (v, p, back)) return false;
	double d = std::max (1e-3, oapiCameraTargetDist ());
	double nd = ClearDist (d, d, p, back);
	if (nd <= d + 1e-6) return false;
	g_camera->SetDistance (nd / std::max (1e-3, ship->Size ()));
	return true;
}

bool EyeOutsideHull ()
{
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return true;
	Vector eye = v.Eye () + V(Cg ());
	for (const convex::Polytope &P : Polys ()) {
		bool inside = true;
		for (const convex::Face &f : P.f) if (dotp (f.n, eye) > f.d + 1e-6) { inside = false; break; }
		if (inside) return false;
	}
	return true;
}

} // namespace creator

// [camera19] the hangar's probes for input tests (Lua: creator.ship_in_view (), creator.eye_outside_hull ())
DLLEXPORT bool oapiCreatorProbe (const char *name, double *value)
{
	using namespace creator;
	if (name && value && !strcmp (name, "mfd_saved_gone")) { // [accfixE] (any session) the MFDs' and HUDs' saved states naming
		std::vector<const Vessel*> v;                         // a ship not in this session (a session gone: its ship and bodies)
		Instrument::SavedShips (v);
		HUD::SavedShips (v);
		int n = 0;
		for (const Vessel *s : v) {
			bool here = !s;
			for (DWORD i = 0; !here && g_psys && i < g_psys->nVessel (); i++) here = g_psys->GetVessel (i) == s;
			if (!here) n++;
		}
		*value = n;
		return true;
	}
	if (!name || !value || !Ship ()) return false;
	if (!strcmp (name, "ship_in_view")) { *value = (*value > 0 ? H().ShipInView (*value) : H().ShipInView ()) ? 1 : 0; return true; } // (in: the fraction, 0 the default)
	if (!strcmp (name, "pivot_at_selection")) { // [fix1] the pivot at OrbitCentre (within 5 % of what it orbits)
		Vector c;
		double r;
		*value = g_camera && Orbited (c, r) && (g_camera->Pivot () + V(Cg ()) - c).length () <= 0.05 * std::max (1.0, r) ? 1 : 0;
		return true;
	}
	if (!strcmp (name, "ship_framed") || !strcmp (name, "selection_framed")) { // [fix1] all of it in the view, 30 % of it
		Vessel *ship = Ship ();
		View v;
		Vector lo, hi;
		bool ok = false;
		if (ship && v.Begin (ship)) {
			bool sel = !strcmp (name, "selection_framed");
			std::vector<std::vector<Vector>> h;
			if (sel) HullPoints (build::S().sel, h);
			bool box = sel ? !build::S().sel.empty () && PointsBox (h, lo, hi) : ShipHullBox (lo, hi);
			float x0, y0, x1, y1;
			bool eyeIn, behind;
			if (box && BoxScreen (v, lo, hi, x0, y0, x1, y1, eyeIn, behind) && !eyeIn && !behind) {
				ImVec4 r = ViewRect ();
				double fill = std::max ((x1 - x0) / (r.z - r.x), (y1 - y0) / (r.w - r.y));
				ok = x0 >= r.x - 1 && x1 <= r.z + 1 && y0 >= r.y - 1 && y1 <= r.w + 1 && fill >= 0.3;
			}
		}
		*value = ok ? 1 : 0;
		return true;
	}
	if (!strcmp (name, "view_fraction")) { // [layout19] the screen's width across its middle not under a window
		ImGuiContext *g = ImGui::GetCurrentContext ();
		if (!g) return false;
		float W = ImGui::GetIO ().DisplaySize.x, y = ImGui::GetIO ().DisplaySize.y * 0.5f;
		std::vector<std::pair<float, float>> iv;
		for (ImGuiWindow *w : g->Windows) {
			if (!w->WasActive || w->Hidden || w->ParentWindow || (w->Flags & ImGuiWindowFlags_Tooltip)) continue;
			if (y < w->Pos.y || y > w->Pos.y + w->Size.y) continue;
			iv.push_back ({ std::max (0.0f, w->Pos.x), std::min (W, w->Pos.x + w->Size.x) });
		}
		std::sort (iv.begin (), iv.end ());
		float covered = 0, end = 0;
		for (const auto &x : iv) {
			float a = std::max (x.first, end);
			if (x.second > a) covered += x.second - a, end = x.second;
		}
		*value = W > 0 ? 1.0 - covered / W : 0;
		return true;
	}
	if (!strcmp (name, "camera_polar_deg")) { *value = viewcube::AngleFrom (viewcube::TOP); return true; } // [layout19]
	if (!strncmp (name, "camera_angle_deg:", 17) || !strncmp (name, "cube_axis:", 10)) { // [layout19] a face: by its label
		const char *lab = strchr (name, ':') + 1;
		int fi = -1;
		for (int i = 0; i < viewcube::NFACE; i++) if (!strcmp (lab, viewcube::Label ((viewcube::Face)i))) fi = i;
		if (fi < 0) return false;
		if (name[1] == 'a') { *value = viewcube::AngleFrom ((viewcube::Face)fi); return true; }
		Vector a = viewcube::Axis ((viewcube::Face)fi); // (1 x, 2 y, 3 z; negative: the minus side)
		*value = std::fabs (a.x) > 0.5 ? (a.x > 0 ? 1 : -1) : std::fabs (a.y) > 0.5 ? (a.y > 0 ? 2 : -2) : (a.z > 0 ? 3 : -3);
		return true;
	}
	if (!strcmp (name, "camera_phi_deg")) { *value = oapiCameraAzimuth () * DEG; return true; } // [layout19]
	if (!strcmp (name, "camera_tht_deg")) { *value = oapiCameraPolar () * DEG; return true; }
	if (!strcmp (name, "view_width_fraction")) { // [layout19] viewRect's width over the screen's
		ImVec2 ds = ImGui::GetIO ().DisplaySize;
		*value = ds.x > 0 ? (H().viewRect.z - H().viewRect.x) / ds.x : 0;
		return true;
	}
	if (!strncmp (name, "placing:", 8)) { // [r19] the Build view while placing (build::Placing)
		build::PlaceInfo pi = build::Placing ();
		const char *w = name + 8;
		if (!strcmp (w, "markers")) *value = pi.markers;
		else if (!strcmp (w, "fitting")) *value = pi.fitting;
		else if (!strcmp (w, "mode")) *value = pi.candMode;
		else if (!strcmp (w, "fallback")) *value = pi.fallback ? 1 : 0;
		else if (!strcmp (w, "ghost")) *value = pi.ghost ? 1 : 0;
		else if (!strcmp (w, "ghostparts")) *value = pi.ghostParts;
		else return false;
		return true;
	}
	if (!strcmp (name, "display_w")) { *value = ImGui::GetIO ().DisplaySize.x; return true; } // [layout19]
	if (!strcmp (name, "display_h")) { *value = ImGui::GetIO ().DisplaySize.y; return true; }
	if (!strcmp (name, "slim_overlap")) { *value = SlimBarOverlap (); return true; } // [layout19]
	if (!strcmp (name, "guide_height")) { *value = guideui::StripHeight (); return true; } // [layout19]
	if (!strcmp (name, "fly_start")) { *value = FlyStart (); return true; } // [r19] (task 8.1: the Fly card's start)
	if (!strcmp (name, "base_upright")) { // [r19] (task 6.4 fix 1) the ship's first touchdown set is its base, a ring across the axis (one z)
		const auto &sets = H().doc.def.gear.sets;
		bool up = !sets.empty () && sets[0].id == "base" && sets[0].points.size () >= 3;
		if (up) for (const auto &q : sets[0].points) up = up && std::fabs (q.pos[2] - sets[0].points[0].pos[2]) < 1e-6;
		*value = up ? 1 : 0;
		return true;
	}
	if (!strcmp (name, "thrust_miss")) { // [accfixB] the lift-off thrust line's distance from the CG [m] (-1: no engine lifts it off)
		vdef::Vec3 m, d;
		*value = tech::LiftThrustMiss (H().doc.def, m, d, AutoInertia ()) ? std::sqrt (m[0] * m[0] + m[1] * m[1] + m[2] * m[2]) : -1;
		return true;
	}
	if (!strncmp (name, "engine_nodes:", 13)) { // [accfixB] a shape part's engine nodes on its surface (kit.nodes of kind "engine")
		const vdef::Part *p = H().doc.def.FindPart (name + 13);
		int n = 0;
		if (p && p->extra.contains ("kit") && p->extra["kit"].contains ("nodes") && p->extra["kit"]["nodes"].is_array ())
			for (const auto &x : p->extra["kit"]["nodes"]) if (x.is_object () && x.value ("kind", std::string ()) == "engine") n++;
		*value = n;
		return true;
	}
	if (!strcmp (name, "pivot_on_ship")) { *value = PivotOnShip () ? 1 : 0; return true; }
	if (!strcmp (name, "part_count")) { *value = (double)H().doc.def.parts.size (); return true; }
	if (!strncmp (name, "part_pos:", 9)) { // [gizmo19] a part's position (its frame's origin, design frame): part_pos:<id>:x|y|z
		std::string rest = name + 9;
		size_t k = rest.rfind (':');
		if (k == std::string::npos || k + 2 != rest.size ()) return false;
		const vdef::Part *p = H().doc.def.FindPart (rest.substr (0, k));
		if (!p) return false;
		*value = vdef::PlacementOf (H().doc.def, *p).pos[rest[k + 1] - 'x'];
		return true;
	}
	if (!strncmp (name, "part_axis:", 10)) { // [accfixD] a part's own axis x|y|z (n: the surface's normal where it is attached), in the
		// design frame, component x|y|z: part_axis:<id>:<a>:<c>
		std::string rest = name + 10;
		size_t k = rest.rfind (':');
		if (k == std::string::npos || k < 2 || k + 2 != rest.size () || rest[k - 2] != ':') return false;
		const char a = rest[k - 1], c = rest[k + 1];
		const vdef::VesselDef &d = H().doc.def;
		const vdef::Part *p = d.FindPart (rest.substr (0, k - 2));
		if (!p || c < 'x' || c > 'z') return false;
		vdef::Vec3 w{ 0, 0, 0 };
		if (a == 'n') { // (not a mirror twin's)
			const vdef::Part *par = d.FindPart (p->parent);
			if (!par || !p->mirrorOf.empty () || !p->attachExtra.contains ("surface")) return false;
			const vdef::json &n = p->attachExtra["surface"]["normal"];
			w = vdef::PlacementOf (d, *par).ApplyDir (vdef::Vec3{ n[0].get<double> (), n[1].get<double> (), n[2].get<double> () });
		} else if (a >= 'x' && a <= 'z') {
			vdef::Vec3 e{ 0, 0, 0 };
			e[a - 'x'] = 1;
			w = vdef::PlacementOf (d, *p).ApplyDir (e);
		} else return false;
		const double l = std::sqrt (w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
		*value = l > 0 ? w[c - 'x'] / l : 0;
		return true;
	}
	if (!strcmp (name, "hidden_count")) { *value = build::HiddenCount (); return true; } // [gizmo19]
	if (!strncmp (name, "anchor_x:", 9) || !strncmp (name, "anchor_y:", 9)) { float x, y; if (!uianchor::Get (name + 9, x, y)) return false; *value = name[7] == 'x' ? x : y; return true; } // [accfixD]
	if (!strncmp (name, "anchor:", 7)) { float x, y; *value = uianchor::Get (name + 7, x, y) ? 1 : 0; return true; } // [merge] (published this frame or the last)
	if (!strncmp (name, "test:", 5) && uianchor::Enabled ()) { // [B1] (tests only) test:<what>[:<member class>], one edit
		std::string w = name + 5, cls;
		size_t k = w.find (':');
		if (k != std::string::npos) cls = w.substr (k + 1), w = w.substr (0, k);
		Document *d = cls.empty () ? &H().doc : stages::DocOf (cls);
		if (!d) return false;
		auto &af = d->def.aero.airfoils;
		if (w == "orphan_airfoil") { // (an airfoil naming no part)
			vdef::Airfoil a = af.empty () ? vdef::Airfoil () : af[0];
			a.id = "ghost", a.part = "ghost";
			af.push_back (a);
		} else if (w == "drop_orphans") af.erase (std::remove_if (af.begin (), af.end (), [](const vdef::Airfoil &x) { return x.part == "ghost"; }), af.end ());
		else if (w == "touch") { if (d->def.parts.empty ()) return false; d->def.parts[0].mass += 1; } // (a valid change)
		else if (w == "seq_off" || w == "seq_on") { // [r19] (task 6.4 fix 1) the sequence taken out (kept aside) or put back, one commit
			static vdef::json kept;
			if (w == "seq_off") { if (!d->def.extra.contains ("sequence")) return false; kept = d->def.extra["sequence"]; d->def.extra.erase ("sequence"); }
			else { if (kept.is_null ()) return false; d->def.extra["sequence"] = kept; }
		}
		else if (w == "refimg") { // [refimg19] fix1 the test drawing (TestData/ref_dg_side.png) under Side, by its absolute path
			std::error_code ec;
			d->def.extra["creator"]["refImages"]["side"] = vdef::json{ { "file", std::filesystem::absolute ("TestData/ref_dg_side.png", ec).string () },
				{ "a", vdef::json::array ({ 0.0, 0.0 }) }, { "b", vdef::json::array ({ 1600.0, 0.0 }) }, { "metres", 16.0 }, { "at", vdef::json::array ({ 8.0, 2.0 }) }, { "opacity", 0.5 } };
		}
		else return false;
		if (d == &H().doc) Edited (); else d->Commit ();
		*value = 1;
		return true;
	}
	if (!strcmp (name, "ship_def")) { *value = generic_vessel::DefOf ((OBJHANDLE)Ship ()) ? 1 : 0; return true; } // [B1] made from its definition
	if (!strcmp (name, "mark_offset")) { // [r19] (task 6.6) how far the marks are drawn from the parts drawn: the most, over the
		// ship's parts with a mesh, between where the marks put a part (design frame less the hangar's CG, the vessel frame
		// the marks and gizmos are drawn in) and its mesh's offset in the vessel as made [m] (-1: no part to compare)
		Vessel *ship = Ship ();
		VESSEL *vi = ship->GetModuleInterface ();
		const Vector cg = V(Cg ());
		double most = -1;
		for (const vdef::Part &p : H().doc.def.parts) {
			int k = generic_vessel::PartMeshIndex ((OBJHANDLE)ship, p.id);
			VECTOR3 ofs;
			if (k < 0 || !vi->GetMeshOffset ((UINT)k, ofs)) continue;
			most = std::max (most, (V(vdef::PlacementOf (H().doc.def, p).pos) - cg - Vector (ofs.x, ofs.y, ofs.z)).length ());
		}
		*value = most;
		return true;
	}
	if (!strcmp (name, "ship_mesh_count")) { *value = Ship ()->GetModuleInterface ()->GetMeshCount (); return true; } // [B1]
	if (!strcmp (name, "selected_count")) { *value = (double)build::Selected ().size (); return true; } // [gizmo19] fix1
	if (!strncmp (name, "ship_axis:", 10) && strlen (name) == 13) { // [gizmo19] the ship's axis x|y|z, component x|y|z, in its surface body's frame
		Vessel *ship = Ship ();
		if (!ship) return false;
		OBJHANDLE b = ship->GetModuleInterface ()->GetSurfaceRef ();
		if (!b) return false;
		int a = name[10] - 'x', c = name[12] - 'x';
		if (a < 0 || a > 2 || c < 0 || c > 2) return false;
		Vector e (a == 0, a == 1, a == 2);
		Vector w = tmul (((Body*)b)->GRot (), mul (ship->GRot (), e));
		*value = c == 0 ? w.x : c == 1 ? w.y : w.z;
		return true;
	}
	if (!strcmp (name, "xray")) { *value = build::XRay () ? 1 : 0; return true; }
	if (!strcmp (name, "shape_panes")) { *value = panes::Drawn (); return true; } // [panes19] (the panes drawn in the last frame)
	if (!strcmp (name, "camera_kept")) { *value = H().keptCam.on ? 1 : 0; return true; } // [shapeops19] (Shape mode's Assemble camera kept)
	if (!strcmp (name, "shape_points")) { // [shapeops19] the shaped part's points a section (0: superellipses, or none shaped)
		const vdef::Part *p = shapeedit::Active () ? H().doc.def.FindPart (shapeedit::S().part) : nullptr;
		vdef::json pr = p ? vdef::DataOf (H().doc.def, *p).extra.value ("kit", vdef::json::object ()).value ("params", vdef::json::object ()) : vdef::json ();
		*value = p && shapeedit::IsPoints (pr) ? (double)pr["sections"][0]["points"].size () : 0;
		return true;
	}
	if (!strncmp (name, "part_volume:", 12)) { // [shapeops19] a shaped part's volume [m3] (loft, revolution)
		const vdef::Part *p = H().doc.def.FindPart (name + 12);
		if (!p) return false;
		vdef::json k = vdef::DataOf (H().doc.def, *p).extra.value ("kit", vdef::json::object ());
		*value = kit::ShapeVolumeBetween (k.value ("shape", std::string ()), k.value ("params", vdef::json::object ()), -1e6, 1e6);
		return true;
	}
	if (!strcmp (name, "shape_points_shown")) { // [shapeops19] fix1 the points a section Shape mode shows (0 none)
		const vdef::json &pr = shapeedit::Params ();
		*value = shapeedit::Active () && shapeedit::IsPoints (pr) ? (double)pr["sections"][0]["points"].size () : 0;
		return true;
	}
	if (!strcmp (name, "shape_selected")) { *value = shapeedit::Active () ? (double)shapeedit::S().selPoints.size () : 0; return true; } // [shapeops19] fix1
	if (!strcmp (name, "def_hash")) { // [shapeops19] fix1 the definition as written, hashed (to see it unchanged)
		*value = (double)(std::hash<std::string> () (vdef::Write (H().doc.def)) % (1ull << 52));
		return true;
	}
	if (!strncmp (name, "sym_group_size:", 15)) { // [r19] (task 5.2) the parts an edit of this one reaches (kit::SymGroup)
		if (!H().doc.def.FindPart (name + 15)) return false;
		*value = (double)kit::SymGroup (H().doc.def, name + 15).size ();
		return true;
	}
	if (!strncmp (name, "part_param:", 11)) { // [4.3] a shaped part's parameter: part_param:<id>:<json pointer> (a number)
		std::string rest = name + 11;
		size_t k = rest.find (':');
		if (k == std::string::npos) return false;
		const vdef::Part *p = H().doc.def.FindPart (rest.substr (0, k));
		if (!p) return false;
		vdef::json pr = vdef::DataOf (H().doc.def, *p).extra.value ("kit", vdef::json::object ()).value ("params", vdef::json::object ());
		try {
			const vdef::json &v = pr.at (vdef::json::json_pointer (rest.substr (k + 1)));
			if (!v.is_number ()) return false;
			*value = v.get<double> ();
		} catch (...) { return false; }
		return true;
	}
	if (!strncmp (name, "ref_mpp:", 8)) { // [refimg19] a view's reference image's scale [m a px] (0: none)
		const vdef::json *e = refimg::Entries (H().doc.def.extra);
		*value = e && e->contains (name + 8) ? refimg::MetresPerPixel ((*e)[name + 8]) : 0;
		return true;
	}
	if (!strncmp (name, "ship_file:", 10)) { // [refimg19] a file in the ship's folder exists
		std::error_code ec;
		*value = std::filesystem::exists (std::filesystem::path (H().doc.Dir ()) / (name + 10), ec) ? 1 : 0;
		return true;
	}
	if (!strcmp (name, "pane_dragging")) { *value = panes::Dragging () ? 1 : 0; return true; }
	if (!strcmp (name, "section_shared")) { *value = panes::SectionShared () ? 1 : 0; return true; } // [panes19] fix1
	if (!strncmp (name, "pane_context:", 13)) { // [panes19] fix1 the rest of the ship as a pane draws it (width + height [m])
		for (int i = 0; i < panes::COUNT; i++) if (!strcmp (name + 13, panes::NAMES[i])) { *value = panes::ContextExtent ((panes::Pane)i); return true; }
		return false;
	}
	if (!strncmp (name, "pane_ppm:", 9)) { // [panes19] a pane's pixels per metre (side, top, front, section)
		for (int i = 0; i < panes::COUNT; i++) if (!strcmp (name + 9, panes::NAMES[i])) { *value = panes::Of ((panes::Pane)i).ppm; return true; }
		return false;
	}
	if (!strcmp (name, "eye_outside_hull")) { *value = EyeOutsideHull () ? 1 : 0; return true; }
	return false;
}

// [r19] the hangar's text probes (Lua: creator.cand_text ())
DLLEXPORT bool oapiCreatorProbeText (const char *name, char *buf, int len)
{
	using namespace creator;
	if (!name || !buf || len <= 0) return false;
	std::string t;
	if (!strcmp (name, "placing:text")) t = build::S().inHand ? build::S().candText : std::string ();
	else if (!strcmp (name, "selected")) t = stages::GetBench () == stages::BUILD ? build::S().sel : H().sel.id; // [gizmo19]
	else if (!strcmp (name, "status")) t = H().status; // [B1] the last thing said
	else if (!strncmp (name, "stat:", 5)) t = StatShown (name + 5); // [accfixA] a figure of the top bar as shown
	else if (!strcmp (name, "bin_search")) t = build::S().search; // [accfixD] (the bin's search field as typed)
	else if (!strcmp (name, "bin_group")) t = build::S().binOpen && build::S().tab == 0 ? build::S().category : std::string (); // [r19] (task 8.1: the bin's group shown; "" all, or not open)
	else if (!strncmp (name, "ref_file:", 9)) { // [refimg19] a view's reference image's file, as the definition has it
		const vdef::json *e = refimg::Entries (H().doc.def.extra);
		t = e && e->contains (name + 9) ? (*e)[name + 9].value ("file", std::string ()) : std::string ();
	}
	else return false;
	snprintf (buf, (size_t)len, "%s", t.c_str ());
	return true;
}
