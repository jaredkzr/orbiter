// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [panes19] Creator mode: Shape mode's four flat panes (design 19, 7.1;
// task 4.1). A shaped part (a fuselage, wing, body of revolution ...)
// opened in shape editing fills the screen with orthographic line views
// instead of the 3D view:
// - Side (z, y) and Top (z, x) on the left, stacked; Section (x, y) at
//   the selected station and Front (x, y) in the middle; the numbers
//   column on the right (ShapeEditUI.cpp), and under it a small corner
//   where the live ship shows through, framed by the camera (the 3D
//   preview, rebuilt on each release).
// - In every pane +a runs to the left and +b up: the nose points left in
//   Side and Top (+x, the ship's right, up in Top); Front and Section
//   show the ship as seen from in front (its right on the left).
// - Each pane: wheel zoom at the cursor, middle-drag pan, F fit (the part
//   being shaped; Shift+F the whole ship). Side, Top and Front share one
//   scale (a metre the same in all three; Side and Top also keep their
//   stations lined up); Section has its own zoom unless joined to it
//   (the link in its header).
// - Drawn on ImGui's background list: a grid, the rest of the ship faint
//   behind, the part's outline, its stations, its points' tracks along
//   the spine, the handles (shapeedit's; a drag follows in every pane at
//   once, applied on release as one undo step).
// The projection maths below is pure (unit tested: Tests/Creator.ShapePanes.cpp).
// =======================================================================

#ifndef __CREATOR_SHAPEPANES_H
#define __CREATOR_SHAPEPANES_H

#include "imgui.h"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace creator {
namespace panes {

	enum Pane { SIDE, TOP, FRONT, SECTION, NONE };   // (NONE: not over a pane)
	constexpr int COUNT = 4;
	extern const char *const NAMES[COUNT];            // "side", "top", "front", "section"

	/// A pane's two design-frame axes (0 x, 1 y, 2 z): what runs across (a, to the left) and up (b)
	inline void Axes (Pane p, int &ia, int &ib)
	{
		switch (p) {
		case SIDE: ia = 2, ib = 1; return;
		case TOP: ia = 2, ib = 0; return;
		default: ia = 0, ib = 1; return;   // FRONT, SECTION
		}
	}

	/// A pane's orthographic projection: origin is where (a, b) = (0, 0) is on the screen, ppm its
	/// pixels per metre; +a runs to the left, +b up
	struct Ortho {
		ImVec2 origin{ 0, 0 };
		float ppm = 50;
		ImVec2 ToScreen (double a, double b) const { return ImVec2 (origin.x - (float)(a * ppm), origin.y - (float)(b * ppm)); }
		void ToWorld (const ImVec2 &s, double &a, double &b) const { a = (double)(origin.x - s.x) / ppm, b = (double)(origin.y - s.y) / ppm; }
	};

	/// The projection that shows the box (a0, b0) .. (a1, b1) centred in the rectangle p0 .. p1, as large as
	/// leaves margin (a share of the rectangle's width and height) free on every side. A box flat one way is
	/// fitted by its other side (a point: 1 m across)
	inline Ortho Fit (const ImVec2 &p0, const ImVec2 &p1, double a0, double b0, double a1, double b1, double margin = 0.1)
	{
		double w = std::max (1.0, (double)(p1.x - p0.x) * (1 - 2 * margin)), h = std::max (1.0, (double)(p1.y - p0.y) * (1 - 2 * margin));
		double da = std::fabs (a1 - a0), db = std::fabs (b1 - b0);
		if (da < 1e-9 && db < 1e-9) da = db = 1;
		double ppm = std::min (da > 1e-9 ? w / da : 1e30, db > 1e-9 ? h / db : 1e30);
		Ortho o;
		o.ppm = (float)ppm;
		double ac = 0.5 * (a0 + a1), bc = 0.5 * (b0 + b1);
		o.origin = ImVec2 ((float)(0.5 * (p0.x + p1.x) + ac * ppm), (float)(0.5 * (p0.y + p1.y) + bc * ppm));
		return o;
	}

	/// Zoom by factor about the screen point at (the world point under it stays there)
	inline void ZoomAt (Ortho &o, const ImVec2 &at, float factor)
	{
		o.origin = ImVec2 (at.x + (o.origin.x - at.x) * factor, at.y + (o.origin.y - at.y) * factor);
		o.ppm *= factor;
	}

	// ---- Shape mode's screen (ShapePanes.cpp) ----------------------------------------------------

	/// A pane's projection as drawn last
	const Ortho &Of (Pane p);
	/// The panes, the numbers column's place and the preview corner, for a screen of size ds under a bar of
	/// height top, with margin m (each frame in Shape mode, before the 3D view's rectangle is set)
	/// [r19] guide: the height of the guide's one line (guideui::DrawShapeLine), kept under the numbers column (0: none)
	void Layout (const ImVec2 &ds, float top, float m, float guide = 0);
	/// The numbers column's and the 3D preview's rectangles (x0, y0, x1, y1)
	ImVec4 NumbersRect ();
	ImVec4 PreviewRect ();
	/// [r19] The guide's one line: between the numbers column and the preview (x0, y0, x1, y1; empty: none)
	ImVec4 ShapeGuideRect ();
	/// The four panes: their frames, the drawing, the mouse (zoom, pan, a handle grabbed and dragged, a
	/// section picked), each frame in Shape mode
	void Draw ();
	/// The pane under a screen point (NONE: none)
	Pane At (const ImVec2 &mp);
	/// F over a pane: fit the part being shaped; Shift+F: the whole ship (true: taken)
	bool Keys ();
	/// The panes drawn in the last frame (0 out of Shape mode)
	int Drawn ();
	/// [shapeops19] The outline of the part the selected (end) section meets at its station (the shaped part's frame):
	/// the largest of the other parts' cuts there; who: that part. False: none
	bool NeighbourOutline (std::vector<std::array<double, 2>> &outline, std::string &who);
	/// [refimg19] A reference image's first place in a view (0 Side, 1 Top, 2 Front): its width the part's extent there,
	/// its top left at the part's (the entry's a, b, metres and at)
	void RefPlace (int view, int w, int h, nlohmann::ordered_json &entry);
	/// [shapeops19] A pane drag going on (a handle, a point, a silhouette, a station, a box)
	bool Dragging ();
	/// (Probes) the rest of the ship as a pane draws it: its outlines' width plus height there [m] (Section:
	/// the other parts cut at the selected station); Section joined to the shared scale
	double ContextExtent (Pane p);
	bool SectionShared ();
	/// Shape mode entered (the camera kept, the panes fitted on their first frame) / left (the camera back)
	void Entered ();
	void Left ();
	/// The ship framed in the preview corner again (after a respawn: the camera's KeepInView in Shape mode)
	void FramePreviewSoon ();

} // namespace panes
} // namespace creator

#endif // !__CREATOR_SHAPEPANES_H
