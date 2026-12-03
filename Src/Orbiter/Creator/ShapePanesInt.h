// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [panes19] Shape mode's panes: what their files share (ShapePanes.cpp the panes, ShapePanesLoft.cpp a points loft's
// editing, ShapePanesKinds.cpp the other kinds'). Internal to the panes; not for the rest of the hangar.

#ifndef __CREATOR_SHAPEPANESINT_H
#define __CREATOR_SHAPEPANESINT_H

#include "ShapePanes.h"
#include "ShapeEdit.h"
#include "Hangar.h"
#include "VesselDef.h"
#include <array>
#include <string>
#include <vector>

namespace creator {
namespace panes {
namespace in {

	using json = vdef::json;
	using Vec3 = vdef::Vec3;
	using P2 = std::array<double, 2>;
	constexpr double PI = 3.14159265358979323846;

	struct State {
		ImVec4 rect[COUNT]{};          // the panes' frames (x0, y0, x1, y1), headers included
		ImVec4 numbers{}, preview{};
		ImVec4 guide{};                // [r19] the guide's one line, under the numbers column (empty: none)
		Ortho o[COUNT];
		bool sectionShared = false;    // Section joined to the shared scale
		bool fitted = false;           // fitted since Shape mode was entered
		int drawn = 0, drawnFrame = -10;
		Pane panning = NONE;
		int previewFrames = 0;         // frames left of framing the ship in the preview corner
		ImVec4 tools{};                // [shapeops19] the tool row over the panes
		// [shapeops19] a drag in a pane: a point (or the selected points), a silhouette, a station, a box, a corner
		int drag = 0;                  // Drag
		Pane dragPane = NONE;
		int dragSec = 0, dragIdx = 0, dragView = 0;
		bool dragMirror = false;       // (a point's mirrored copy, on the left)
		bool dragUp = true;            // (a silhouette: the top or the widest; else the bottom)
		Vec3 grip{};                   // the grip's point when the drag began (design frame; Section: the part's)
		ImVec2 mouse0{};
		std::vector<int> moved;        // the points a point drag moves
		ImVec2 box0{}, box1{};         // a box being drawn (screen)
		double scx = 0, scy = 0, shx = 1, shy = 1; // a scale: the selection's box centre and half sizes (the part's frame)
		std::string said;              // the ruler: what the drag reads
		bool armed = false;            // [4.3] pressed, not yet moved past the drag threshold (a click moves nothing)
		int kindGrip = 0;              // [4.3] the other kinds' grip being dragged (GripKind) and its index
		int kindIdx = 0;
	};
	enum Drag { D_NONE, D_POINT, D_SIL, D_STATION, D_BOX, D_SCALE, D_KIND };
	State &T ();


	// ---- helpers (ShapePanes.cpp) ----------------------------------------------------------------

	float Head ();
	void Area (Pane p, ImVec2 &p0, ImVec2 &p1);
	ImVec2 Mid (Pane p);
	bool In (const ImVec4 &r, const ImVec2 &m);
	bool Shared (Pane p);
	double Num (const json &j, const char *k, double d = 0);
	std::string Fmt (const char *f, double v);
	const vdef::Part *Shaped ();
	P2 InPane (Pane p, const vdef::Placement &pl, const Vec3 &q);
	ImVec2 Scr (Pane p, const P2 &q);
	std::vector<P2> Hull2 (std::vector<P2> p);
	float SegDist (const ImVec2 &m, const ImVec2 &a, const ImVec2 &b);
	void Poly (ImDrawList *dl, Pane p, const std::vector<P2> &q, ImU32 col, float th, bool closed);
	void Filled (ImDrawList *dl, Pane p, const std::vector<P2> &hull, ImU32 col);
	void Dashed (ImDrawList *dl, ImVec2 a, ImVec2 b, ImU32 col, float th, float dash);

	struct Sample {
		double z = 0;
		std::vector<P2> outline;   // closed, the raise added
		std::vector<P2> pts;       // the points whose tracks run along the spine
	};
	struct Loft {
		std::string key;
		bool ok = false;
		std::vector<Sample> sec;    // each section (canonical)
		std::vector<Sample> along;  // aft to forward, the ends' noses included
	};

	const Loft &LoftLines (const json &params);

	struct Grip {
		Pane pane;
		int h;
		ImVec2 at, dirA, dirB;
		float ppmA, ppmB;
	};
	std::vector<Grip> &Grips ();
	enum GripKind { G_POINT, G_SIL, G_STATION, G_CORNER,
		// [4.3] the other kinds' (ShapePanesKinds.cpp)
		G_DIHEDRAL, G_THICK, G_CTRL_FROM, G_CTRL_TO, G_CTRL_DEPTH, G_PROFILE, G_FAIR_CYL, G_FAIR_NOSE, G_PLATE, G_CTRL_NEW };
	struct PGrip {
		Pane pane;
		int kind, sec, idx;
		bool mirror, up;
		ImVec2 at;
		Vec3 pt;     // its point (design frame; Section: the part's)
	};
	std::vector<PGrip> &PGrips ();
	bool PointsLoft ();
	void Grab (ImDrawList *dl, const ImVec2 &at, bool on, bool sharp, float alpha = 1.0f);
	double Snap (double v);
	bool Mirrored (const json &P);
	void Begin (int kind, Pane p, const ImVec2 &mp);
	/// [4.3] A press becomes a drag once the mouse has moved this far from it [px] (a click moves nothing)
	bool Moved ();
	/// [4.3] The mouse's move since the drag began, in a pane's (a, b) [m]
	void Delta (Pane p, double &da, double &db);

	// ---- a points loft's editing (ShapePanesLoft.cpp) ----------------------------------------------

	std::vector<int> Selection ();
	bool Selected (int k);
	double SharpOf (const json &a);
	void PointGrips (ImDrawList *dl, const vdef::Placement &pl);
	void SilGrips (ImDrawList *dl, Pane p, const vdef::Placement &pl);
	bool AddPointAt (const ImVec2 &mp);
	bool PointClick (Pane p, const ImVec2 &mp);
	void PDrag ();
	void PReadout (ImDrawList *dl, const ImVec2 &mp);

	// ---- [4.3] the other kinds: a wing or tail, a body of revolution, a fairing, a plate (ShapePanesKinds.cpp) ---

	/// The part in a pane (its live shape) and its grips
	void DrawKind (ImDrawList *dl, Pane p, const vdef::Placement &pl, const vdef::Part &sp);
	/// A click on one of its grips (true: a drag begun)
	bool KindClick (Pane p, const ImVec2 &mp);
	/// Its drag, each frame
	void KDrag ();
	/// The part's box in a pane (its live shape; a wing's Section: its airfoil). False: none
	bool KindBox (Pane p, double b[4]);
	/// Section's title for a kind ("" the default)
	std::string KindTitle ();
	/// [fix1] The pane a wing or tail is face-on in (its planform's and control surfaces' grips): Top, or Side for a fin
	Pane FacePane ();

} // namespace in
} // namespace panes
} // namespace creator

#endif // !__CREATOR_SHAPEPANESINT_H
