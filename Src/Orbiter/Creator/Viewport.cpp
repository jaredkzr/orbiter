// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "Viewport.h"
#include "Camera.h"
#include "Vessel.h"
#include "UiTheme.h"
#include <algorithm>
#include <cmath>

extern Camera *g_camera;

namespace creator {

namespace {
	constexpr double CLIP_Z = 0.05; // [m] marks are clipped this far in front of the camera
}

bool View::Begin (const Vessel *v)
{
	if (!g_camera || !v) return false;
	cpos = g_camera->GPos ();
	crot = g_camera->GRot ();
	vpos = v->GPos ();
	vrot = v->GRot ();
	ImVec2 ds = ImGui::GetIO().DisplaySize;
	c = ImVec2(ds.x * 0.5f, ds.y * 0.5f);
	f = ds.y * 0.5 / g_camera->TanAperture ();
	return true;
}

Vector View::ToCamera (const Vector &local) const
{
	return tmul (crot, vpos + mul (vrot, local) - cpos);
}

bool View::Project (const Vector &local, ImVec2 &s) const
{
	Vector p = ToCamera (local);
	if (p.z < CLIP_Z) return false;
	s = ImVec2((float)(c.x + f * p.x / p.z), (float)(c.y - f * p.y / p.z));
	return true;
}

float View::Scale (const Vector &local) const
{
	Vector p = ToCamera (local);
	return p.z > CLIP_Z ? (float)(f / p.z) : 0.0f;
}

Vector View::Ray (const ImVec2 &s) const
{
	Vector d ((s.x - c.x) / f, -(s.y - c.y) / f, 1.0);
	return tmul (vrot, mul (crot, d)).unit ();
}

Vector View::Eye () const
{
	return tmul (vrot, cpos - vpos);
}

void Line (const View &v, ImDrawList *dl, const Vector &a, const Vector &b, ImU32 col, float th)
{
	Vector pa = v.ToCamera (a), pb = v.ToCamera (b);
	if (pa.z < CLIP_Z && pb.z < CLIP_Z) return;
	if (pa.z < CLIP_Z) pa = pb + (pa - pb) * ((pb.z - CLIP_Z) / (pb.z - pa.z));
	else if (pb.z < CLIP_Z) pb = pa + (pb - pa) * ((pa.z - CLIP_Z) / (pa.z - pb.z));
	ImVec2 sa ((float)(v.c.x + v.f * pa.x / pa.z), (float)(v.c.y - v.f * pa.y / pa.z));
	ImVec2 sb ((float)(v.c.x + v.f * pb.x / pb.z), (float)(v.c.y - v.f * pb.y / pb.z));
	dl->AddLine (sa, sb, col, th);
}

void Arrow (const View &v, ImDrawList *dl, const Vector &a, const Vector &b, ImU32 col, float th, float head)
{
	ImVec2 sa, sb;
	if (!v.Project (a, sa) || !v.Project (b, sb)) { Line (v, dl, a, b, col, th); return; }
	float dx = sb.x - sa.x, dy = sb.y - sa.y, l = std::sqrt (dx * dx + dy * dy);
	if (l < 1.0f) return;
	dx /= l, dy /= l;
	float h = std::min (head, l * 0.6f);
	ImVec2 base (sb.x - dx * h, sb.y - dy * h);
	dl->AddLine (sa, base, col, th);
	dl->AddTriangleFilled (sb, ImVec2(base.x - dy * h * 0.45f, base.y + dx * h * 0.45f),
		ImVec2(base.x + dy * h * 0.45f, base.y - dx * h * 0.45f), col);
}

void Ring (const View &v, ImDrawList *dl, const Vector &c, const Vector &n, double r, ImU32 col, float th, int seg)
{
	Vector nn = n.unit ();
	Vector u = std::fabs (nn.x) < 0.9 ? crossp (nn, Vector (1, 0, 0)).unit () : crossp (nn, Vector (0, 1, 0)).unit ();
	Vector w = crossp (nn, u);
	Vector prev = c + u * r;
	for (int i = 1; i <= seg; i++) {
		double a = 2.0 * PI * i / seg;
		Vector p = c + (u * std::cos (a) + w * std::sin (a)) * r;
		Line (v, dl, prev, p, col, th);
		prev = p;
	}
}

void CgSymbol (ImDrawList *dl, const ImVec2 &p, float r)
{
	ImU32 dark = IM_COL32 (10, 14, 22, 255), light = IM_COL32 (240, 244, 250, 255);
	dl->AddCircleFilled (p, r + 1.5f, dark, 24);
	dl->AddCircleFilled (p, r, light, 24);
	for (int q = 0; q < 4; q += 2) { // (two opposite quarters dark)
		dl->PathLineTo (p);
		dl->PathArcTo (p, r, (float)(q * PI / 2), (float)((q + 1) * PI / 2), 10);
		dl->PathFillConvex (dark);
	}
}

void Label (ImDrawList *dl, const ImVec2 &p, ImU32 col, const char *text)
{
	ImVec2 ts = ImGui::CalcTextSize (text);
	ImVec2 q (p.x, p.y - ts.y * 0.5f);
	ImVec2 pad (ui::Px (5), ui::Px (2));
	dl->AddRectFilled (ImVec2(q.x - pad.x, q.y - pad.y), ImVec2(q.x + ts.x + pad.x, q.y + ts.y + pad.y),
		ui::Col32 (ui::BACKDROP, 0.78f), ui::Px (4));
	dl->AddText (q, col, text);
}

void Diamond (ImDrawList *dl, const ImVec2 &p, float r, ImU32 fill, ImU32 edge)
{
	ImVec2 a (p.x, p.y - r), b (p.x + r, p.y), c (p.x, p.y + r), d (p.x - r, p.y);
	dl->AddQuadFilled (a, b, c, d, fill);
	dl->AddQuad (a, b, c, d, edge, 1.5f);
}

ImU32 AxisColour (int axis, float alpha)
{
	static const unsigned rgb[3] = { 0xE5534B, 0x57C27A, 0x4C8DF6 }; // (muted red, green, blue)
	return ImGui::ColorConvertFloat4ToU32 (ui::Srgb (rgb[axis], alpha));
}

} // namespace creator
