// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [gizmo19] Drawing the move and rotate gizmo (Gizmo.h) with ImGui: the hangar's
// (HangarView.cpp) and, with the GROUND mask, the base builder's (BuilderView.cpp).
// (Moved from HangarView.cpp unchanged but for the mask and the anchors' prefix.)

#include "Gizmo.h"
#include "Viewport.h"
#include "UiTheme.h"
#include "UiAnchor.h"
#include <string>

namespace creator {

namespace {
	const char *AXIS[3] = { "X", "Y", "Z" };
}

void gizmo::Draw (const View &v, ImDrawList *dl, const Vector &o, unsigned mask, Part hot, Part active, const char *anchors)
{
	double L = Length (v, o);
	auto alpha = [&](Part p) { return active == NONE ? (p == hot ? 1.0f : 0.85f) : (p == active ? 1.0f : 0.22f); };
	auto thick = [&](Part p) { return p == hot || p == active ? 4.0f : 2.5f; };
	static const char *AXN[3] = { "x", "y", "z" }, *PL[3] = { "xy", "yz", "zx" };
	if (mask & (ROTATE | GROUND))
		for (Part p : { RX, RY, RZ }) {
			if (!Shown (p, mask)) continue;
			int ax = AxisIndex (p);
			Ring (v, dl, o, Axis (p), RING * L, AxisColour (ax, alpha (p)), thick (p) - 0.5f, RING_SEG);
			Vector u, w;
			RingBasis (p, u, w);
			ImVec2 s;
			if (Project (v, o + (u + w) * (RING * L * 0.70710678), s)) uianchor::Set ((std::string (anchors) + ".rotate." + AXN[ax]).c_str (), s.x, s.y);
		}
	if (mask & (MOVE | GROUND)) {
		for (Part p : { PXY, PYZ, PZX }) {
			if (!Shown (p, mask)) continue;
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
			uianchor::Set ((std::string (anchors) + ".plane." + PL[ia]).c_str (), m.x, m.y);
		}
		for (Part p : { AX, AY, AZ }) {
			if (!Shown (p, mask)) continue;
			int ax = AxisIndex (p);
			Vector e = Axis (p);
			Arrow (v, dl, o + e * (ARROW_FROM * L), o + e * L, AxisColour (ax, alpha (p)), thick (p), ui::Px (13));
			ImVec2 s;
			if (Project (v, o + e * (L * 1.14), s)) dl->AddText (ImVec2(s.x - ui::Px (4), s.y - ui::Px (8)), AxisColour (ax, alpha (p)), AXIS[ax]);
			if (Project (v, o + e * (L * 0.7), s)) uianchor::Set ((std::string (anchors) + ".handle." + AXN[ax]).c_str (), s.x, s.y);
		}
		ImVec2 c;
		if (Project (v, o, c)) {
			dl->AddCircleFilled (c, ui::Px (4.5f), ui::Col32 (ui::WINDOW, 0.9f));
			dl->AddCircle (c, ui::Px (4.5f), ui::Col32 (ui::TEXT, 0.9f), 0, 1.5f);
		}
	}
}

} // namespace creator
