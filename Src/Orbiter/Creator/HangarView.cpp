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
#include "Viewport.h"
#include "Vessel.h"
#include "UiTheme.h"
#include "IconsLucide.h"
#include "UiAnchor.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>

namespace creator {

namespace {
	Vector V (const Vec3 &a) { return Vector (a[0], a[1], a[2]); }
	Vec3 W (const Vector &a) { return Vec3{ a.x, a.y, a.z }; }
	const char *AXIS[3] = { "X", "Y", "Z" };
	ImU32 Rgb (unsigned rgb, float a = 1.0f) { return ImGui::ColorConvertFloat4ToU32 (ui::Srgb (rgb, a)); }
	// the marks' colours: thrust amber, lift green, water blue, hulls pale blue
	constexpr unsigned THRUST = 0xF2A33A, LIFT = 0x6FE3B4, WATER = 0x3FA9F5, HULL = 0x8FD3FF;
}

bool HangarDlg::SelPos (Vector &p) const
{
	const Hangar &h = H();
	const vdef::VesselDef &d = h.doc.def;
	const Selection &s = h.sel;
	switch (s.kind) {
	case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) { p = V(t.pos); return true; } break;
	case Kind::DOCK: for (auto &t : d.docks) if (t.id == s.id) { p = V(t.pos); return true; } break;
	case Kind::ATTACH: for (auto &t : d.attachments) if (t.id == s.id) { p = V(t.pos); return true; } break;
	case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id) { p = V(t.pos); return true; } break;
	case Kind::CAMERA: if (d.cockpit.cameraPos) { p = V(*d.cockpit.cameraPos); return true; } break;
	case Kind::MASS: // (the first part's CG: in the part's frame)
		if (!d.parts.empty()) { p = V(vdef::PlacementOf (d, d.parts[0]).Apply (d.parts[0].cg.value_or (Vec3{ 0, 0, 0 }))); return true; }
		break;
	case Kind::GEAR:
		for (auto &g : d.gear.sets)
			if (g.id == s.id && s.point >= 0 && s.point < (int)g.points.size()) { p = V(g.points[s.point].pos); return true; }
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
	switch (s.kind) {
	case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) t.pos = W(p); break;
	case Kind::DOCK: for (auto &t : d.docks) if (t.id == s.id) t.pos = W(p); break;
	case Kind::ATTACH: for (auto &t : d.attachments) if (t.id == s.id) t.pos = W(p); break;
	case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id) t.pos = W(p); break;
	case Kind::CAMERA: d.cockpit.cameraPos = W(p); break;
	case Kind::MASS: if (!d.parts.empty()) d.parts[0].cg = vdef::PlacementOf (d, d.parts[0]).Unapply (W(p)); break;
	case Kind::GEAR:
		for (auto &g : d.gear.sets)
			if (g.id == s.id && s.point >= 0 && s.point < (int)g.points.size()) g.points[s.point].pos = W(p);
		break;
	default: break;
	}
}

// =======================================================================

void HangarDlg::DrawView ()
{
	Hangar &h = H();
	picks.clear ();
	Vessel *ship = Ship ();
	View v;
	if (!ship || !v.Begin (ship)) return;
	const vdef::VesselDef &def = h.doc.def;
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

	// ---- the move handles on the selected element
	Vector sp;
	if (SelPos (sp) && h.tool != 2) {
		Vector p = sp - cg;
		double len = std::max (0.6, 0.18 * (def.size ? *def.size : 10.0));
		for (int ax = 0; ax < 3; ax++) {
			Vector d (ax == 0, ax == 1, ax == 2);
			bool hot = dragAxis == ax;
			Arrow (v, dl, p, p + d * len, AxisColour (ax, hot || dragAxis < 0 ? 1.0f : 0.4f), hot ? 4.0f : 3.0f, ui::Px (14));
			ImVec2 s;
			if (v.Project (p + d * (len * 1.15), s)) dl->AddText (ImVec2(s.x - ui::Px (4), s.y - ui::Px (8)), AxisColour (ax), AXIS[ax]);
			ImVec2 a, b; // (tests: the handle's middle, hangar.handle.x|y|z)
			if (v.Project (p, a) && v.Project (p + d * (len * 0.7), b)) uianchor::Set ((std::string ("hangar.handle.") + (char)('x' + ax)).c_str(), b.x, b.y);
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

	// the camera: drag (left on empty space, or right) orbits, the wheel zooms
	if (dragCam) {
		if (io.MouseDown[0] || io.MouseDown[1]) {
			if (io.MouseDelta.x != 0) oapiCameraRotAzimuth (-io.MouseDelta.x * 0.006);
			if (io.MouseDelta.y != 0) oapiCameraRotPolar (io.MouseDelta.y * 0.006);
		} else dragCam = false;
	}
	if (overView && io.MouseWheel != 0) oapiCameraScaleDist (std::pow (0.88, io.MouseWheel));
	if (overView && ImGui::IsMouseClicked (ImGuiMouseButton_Right)) dragCam = true;

	// a handle being dragged: along its axis on the screen
	if (dragAxis >= 0) {
		if (io.MouseDown[0]) {
			float px = (mp.x - dragMouse.x) * dragDir.x + (mp.y - dragMouse.y) * dragDir.y;
			double m = px / std::max (1e-3f, dragPpm);
			double step = io.KeyShift ? 1.0 : io.KeyCtrl ? 0.1 : 0.0;
			Vector d (dragAxis == 0, dragAxis == 1, dragAxis == 2);
			Vector p = dragStart + d * m;
			if (step > 0) { double *c = dragAxis == 0 ? &p.x : dragAxis == 1 ? &p.y : &p.z; *c = std::round (*c / step) * step; }
			SetSelPos (p);
		} else {
			dragAxis = -1;
			Edited ();
		}
		return;
	}
	if (!overView || !ImGui::IsMouseClicked (ImGuiMouseButton_Left)) return;

	// a handle under the mouse?
	Vector sp;
	if (SelPos (sp) && h.tool != 2) {
		Vector p = sp - cg;
		double len = std::max (0.6, 0.18 * (h.doc.def.size ? *h.doc.def.size : 10.0));
		ImVec2 a;
		if (v.Project (p, a))
			for (int ax = 0; ax < 3; ax++) {
				ImVec2 b;
				Vector d (ax == 0, ax == 1, ax == 2);
				if (!v.Project (p + d * len, b)) continue;
				float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
				if (l2 < 4) continue;
				float t = std::clamp (((mp.x - a.x) * dx + (mp.y - a.y) * dy) / l2, 0.0f, 1.0f);
				float ex = a.x + t * dx - mp.x, ey = a.y + t * dy - mp.y;
				if (t > 0.15f && ex * ex + ey * ey < ui::Px (9) * ui::Px (9)) {
					if (h.doc.readOnly) { h.status = "An example ship: duplicate it to change it", h.statusError = true, h.statusT = 0; return; }
					dragAxis = ax;
					dragStart = sp;
					dragMouse = mp;
					float l = std::sqrt (l2);
					dragDir = ImVec2(dx / l, dy / l);
					dragPpm = (float)(l / len);
					return;
				}
			}
	}
	// place on the mesh
	if (h.tool == 2) {
		Vector org = v.Eye () + cg, dir = v.Ray (mp), hit, n;
		if (!SelPos (sp)) { h.status = "Place on mesh: select a thruster, dock, light, touchdown point or the camera first"; h.statusError = false; h.statusT = 0; return; }
		if (h.doc.readOnly) { h.status = "An example ship: duplicate it to change it", h.statusError = true, h.statusT = 0; return; }
		if (!PickMesh (org, dir, hit, n)) return;
		vdef::VesselDef &d = h.doc.def;
		const Selection &s = h.sel;
		Vec3 nn = W(n);
		switch (s.kind) {
		case Kind::THRUSTER: for (auto &t : d.thrusters) if (t.id == s.id) { t.pos = W(hit); t.dir = W(-n); } break; // (it pushes into the surface)
		case Kind::DOCK:
			for (auto &t : d.docks) if (t.id == s.id) {
				t.pos = W(hit); t.dir = nn;
				Vector up = std::fabs (n.y) < 0.9 ? Vector (0, 1, 0) : Vector (0, 0, 1);
				t.rot = W((up - n * dotp (up, n)).unit ());
			}
			break;
		case Kind::ATTACH:
			for (auto &t : d.attachments) if (t.id == s.id) {
				t.pos = W(hit); t.dir = nn;
				Vector up = std::fabs (n.z) < 0.9 ? Vector (0, 0, 1) : Vector (0, 1, 0);
				t.rot = W((up - n * dotp (up, n)).unit ());
			}
			break;
		case Kind::LIGHT: for (auto &t : d.lights) if (t.id == s.id) { t.pos = W(hit + n * 0.05); if (t.type == "spot") t.dir = nn; } break;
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
	else dragCam = true;
}

} // namespace creator
