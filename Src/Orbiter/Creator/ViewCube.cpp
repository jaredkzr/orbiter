// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [layout19] Creator mode: the view cube (ViewCube.h)

#include "ViewCube.h"
#include "Hangar.h"
#include "Camera.h"
#include "Vessel.h"
#include "CamRig.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include <algorithm>
#include <string>
#include <cctype>
#include <cmath>

extern Camera *g_camera;

namespace creator {
namespace viewcube {

const char *Label (Face f)
{
	static const char *n[NFACE] = { "FRONT", "BACK", "LEFT", "RIGHT", "TOP", "BOTTOM" };
	return f >= 0 && f < NFACE ? n[f] : "";
}

Vector Axis (Face f)
{
	bool up = CameraUpright ();
	switch (f) {
	case FRONT:  return up ? Vector (0, 1, 0) : Vector (0, 0, 1);
	case BACK:   return up ? Vector (0, -1, 0) : Vector (0, 0, -1);
	case RIGHT:  return Vector (1, 0, 0);
	case LEFT:   return Vector (-1, 0, 0);
	case TOP:    return up ? Vector (0, 0, 1) : Vector (0, 1, 0);
	case BOTTOM: return up ? Vector (0, 0, -1) : Vector (0, -1, 0);
	default:     return Vector (0, 0, 1);
	}
}

double AngleFrom (Face f)
{
	Vessel *ship = Ship ();
	View v;
	if (!ship || !g_camera || !v.Begin (ship)) return 180.0;
	Vector d = v.Eye () - g_camera->Pivot ();
	if (d.length () < 1e-9) return 180.0;
	double c = dotp (d.unit (), Axis (f));
	return std::acos (std::max (-1.0, std::min (1.0, c))) * DEG;
}

namespace {
	// where the cube is drawn this frame (Click hit-tests what Draw drew)
	struct Drawn {
		bool valid = false;
		ImVec2 q[NFACE][4];   // the faces' corners on the screen
		bool shown[NFACE] = {};
		float depth[NFACE] = {};
		ImVec2 b0[5], b1[5];  // the buttons under it: Front, Side, Top, Bottom, 3/4
	};
	Drawn &D () { static Drawn d; return d; }

	// the cube's place: top right of the hangar's view rectangle
	ImVec2 Centre ()
	{
		ImVec4 r = H().viewRect;
		if (r.z - r.x < 10) { ImVec2 ds = ImGui::GetIO ().DisplaySize; r = ImVec4(0, 0, ds.x, ds.y); }
		return ImVec2(r.z - ui::Px (64), r.y + ui::Px (64));
	}
	// two unit axes across a face (the ship's axes other than its own)
	void Across (const Vector &n, Vector &u, Vector &w)
	{
		if (std::fabs (n.x) > 0.5) u = Vector (0, 1, 0), w = Vector (0, 0, 1);
		else if (std::fabs (n.y) > 0.5) u = Vector (1, 0, 0), w = Vector (0, 0, 1);
		else u = Vector (1, 0, 0), w = Vector (0, 1, 0);
	}
	bool Inside (const ImVec2 *q, const ImVec2 &p)
	{
		int sg = 0;
		for (int j = 0; j < 4; j++) {
			ImVec2 a = q[j], b = q[(j + 1) % 4];
			float cr = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
			sg += cr > 0 ? 1 : cr < 0 ? -1 : 0;
		}
		return std::abs (sg) == 4;
	}
	// turn the camera to look at a face of the ship (its axis in the ship's frame), about what it orbits
	void LookAt (const Vector &axis)
	{
		Vessel *ship = Ship ();
		View v;
		if (!ship || !g_camera || !v.Begin (ship)) return;
		// (the camera's own frame: its rotation without the yaw and pitch it was given; the new
		// direction's yaw and pitch in it - in either mode, Upright's frame or the ship's)
		Matrix rel = camrig::YawPitch (g_camera->Phi (), g_camera->Theta ());
		Matrix F = g_camera->GRot () * transp (rel);
		Vector fwd = mul (v.vrot, axis) * -1.0; // (looking at the face: along it, inwards)
		double yaw, pitch;
		camrig::YawPitchOf (tmul (F, fwd).unit (), yaw, pitch);
		g_camera->SetPivot (H().OrbitCentre ());
		g_camera->SetExtView (g_camera->Distance () / std::max (1e-3, ship->Size ()), yaw, pitch);
	}
}

void Draw (const View &v, ImDrawList *dl)
{
	Drawn &d = D();
	d.valid = false;
	const ui::Fonts &f = ui::GetFonts ();
	float R = ui::Px (28);
	ImVec2 cc = Centre ();
	ImVec2 mp = ImGui::GetIO ().MousePos;
	dl->AddCircleFilled (cc, ui::Px (56), ui::Col32 (ui::WINDOW, 0.55f), 48);
	dl->AddCircle (cc, ui::Px (56), ui::Col32 (ui::LINE, 0.8f), 48, 1.0f);
	Vector o = v.ToCamera (Vector (0, 0, 0));
	auto dir = [&](const Vector &e) { return v.ToCamera (e) - o; };
	auto scr = [&](const Vector &c) { return ImVec2(cc.x + R * (float)c.x, cc.y - R * (float)c.y); };
	// the edges first, faintly (the faces toward the viewer go over them)
	for (int e = 0; e < 12; e++) {
		int a = e % 4, ax = e / 4;
		Vector n = ax == 0 ? Vector (1, 0, 0) : ax == 1 ? Vector (0, 1, 0) : Vector (0, 0, 1);
		Vector u, w;
		Across (n, u, w);
		Vector c0 = u * (a & 1 ? 1.0 : -1.0) + w * (a & 2 ? 1.0 : -1.0);
		dl->AddLine (scr (dir (c0 - n)), scr (dir (c0 + n)), ui::Col32 (ui::TEXT_DIM, 0.4f), 1.0f);
	}
	int order[NFACE] = { 0, 1, 2, 3, 4, 5 };
	for (int i = 0; i < NFACE; i++) d.depth[i] = (float)dir (Axis ((Face)i)).z;
	std::sort (order, order + NFACE, [&](int a, int b) { return d.depth[a] > d.depth[b]; });
	for (int oi = 0; oi < NFACE; oi++) {
		int fi = order[oi];
		Vector n = Axis ((Face)fi), u, w;
		Across (n, u, w);
		Vector dn = dir (n), du = dir (u), dw = dir (w);
		ImVec2 *q = d.q[fi];
		q[0] = scr (dn + du + dw), q[1] = scr (dn - du + dw), q[2] = scr (dn - du - dw), q[3] = scr (dn + du - dw);
		float facing = (float)-dn.z;
		d.shown[fi] = facing > 0.02f;
		if (!d.shown[fi]) continue;
		bool hov = Inside (q, mp);
		dl->AddQuadFilled (q[0], q[1], q[2], q[3], hov ? ui::Col32 (ui::ACCENT, 0.45f) : ui::Col32 (ui::RAISED, 0.55f + 0.4f * facing));
		dl->AddQuad (q[0], q[1], q[2], q[3], ui::Col32 (ui::ACCENT, 0.75f), 1.2f);
		ImVec2 fc = scr (dn);
		if (facing > 0.3f) {
			ui::PushFont (f.strong, ui::SIZE_SMALL - 3);
			const char *lab = Label ((Face)fi);
			ImVec2 ls = ImGui::CalcTextSize (lab);
			dl->AddText (ImVec2(fc.x - ls.x * 0.5f, fc.y - ls.y * 0.5f), ui::Col32 (ui::TEXT, 0.4f + 0.6f * facing), lab);
			ui::PopFont ();
		}
		std::string an = std::string ("viewcube.face.") + Label ((Face)fi);
		for (char &c : an) c = (char)tolower ((unsigned char)c);
		uianchor::Set (an.c_str (), fc.x, fc.y);
	}
	// the ship's axes from the cube's corner (x red, y green, z blue)
	Vector base (-1, -1, -1);
	for (int i = 0; i < 3; i++) {
		Vector e = i == 0 ? Vector (1, 0, 0) : i == 1 ? Vector (0, 1, 0) : Vector (0, 0, 1);
		dl->AddLine (scr (dir (base)), scr (dir (base + e * 0.9)), AxisColour (i), 2.0f);
	}
	// the buttons under it, one click each (a face may be turned away: Bottom from above): Front, Side,
	// Top, Bottom, 3/4
	ui::PushFont (f.medium, ui::SIZE_SMALL - 1);
	static const char *bl[5] = { "Front", "Side", "Top", "Bottom", "3/4" };
	static const char *ba[5] = { "viewcube.front", "viewcube.side", "viewcube.top", "viewcube.bottom", "viewcube.34" };
	float bw[5], total = 0, gap = ui::Px (3), padx = ui::Px (7);
	for (int i = 0; i < 5; i++) bw[i] = ImGui::CalcTextSize (bl[i]).x + 2 * padx, total += bw[i] + (i ? gap : 0);
	float bx = cc.x + ui::Px (56) - total, by = cc.y + ui::Px (62), bh = ImGui::GetFontSize () + ui::Px (8);
	for (int i = 0; i < 5; i++) {
		d.b0[i] = ImVec2(bx, by), d.b1[i] = ImVec2(bx + bw[i], by + bh);
		bool hov = mp.x >= d.b0[i].x && mp.x <= d.b1[i].x && mp.y >= d.b0[i].y && mp.y <= d.b1[i].y;
		dl->AddRectFilled (d.b0[i], d.b1[i], ui::Col32 (hov ? ui::RAISED_HOVER : ui::RAISED, 0.9f), ui::Px (6));
		dl->AddText (ImVec2(bx + padx, by + ui::Px (4)), ui::Col32 (ui::TEXT), bl[i]);
		uianchor::Set (ba[i], bx + bw[i] * 0.5f, by + bh * 0.5f);
		bx += bw[i] + gap;
	}
	ui::PopFont ();
	d.valid = true;
}

bool Click (const ImVec2 &mp)
{
	Drawn &d = D();
	if (!d.valid) return false;
	for (int i = 0; i < 5; i++)
		if (mp.x >= d.b0[i].x && mp.x <= d.b1[i].x && mp.y >= d.b0[i].y && mp.y <= d.b1[i].y) {
			static const Face bf[4] = { FRONT, RIGHT, TOP, BOTTOM };
			if (i == 4) FrameShip ();
			else LookAt (Axis (bf[i]));
			return true;
		}
	int best = -1;
	for (int i = 0; i < NFACE; i++)
		if (d.shown[i] && Inside (d.q[i], mp) && (best < 0 || d.depth[i] < d.depth[best])) best = i; // (the face nearest the viewer)
	if (best < 0) {
		ImVec2 cc = Centre ();
		float dx = mp.x - cc.x, dy = mp.y - cc.y;
		return dx * dx + dy * dy < ui::Px (56) * ui::Px (56); // (the cube's disc takes the click: no pick or orbit under it)
	}
	LookAt (Axis ((Face)best));
	return true;
}

} // namespace viewcube
} // namespace creator
