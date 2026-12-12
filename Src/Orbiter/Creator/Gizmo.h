// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [gizmo19] Creator mode: the move and rotate gizmo on the hangar's
// selection (design 19, 6.3) - three move arrows, three move planes and
// three rotate rings about one point, drawn a fixed size on the screen:
// which of them is under the mouse, and what a drag of one does.
//
// Pure maths on the view's camera (View's fields: no Orbiter call, no
// drawing; unit tested: Tests/Creator.Gizmo.cpp). The axes are the frame
// the View maps (the hangar's design frame when the caller shifts
// View::vpos by the CG). Snaps: none by default; Ctrl 0.1 m and 5 deg;
// Shift 1 m and 15 deg (SnapMove, SnapAngle). HangarView.cpp draws it
// (DrawGizmo) and wires it to the selection.
// =======================================================================

#ifndef __CREATOR_GIZMO_H
#define __CREATOR_GIZMO_H

#include "Viewport.h"

namespace creator {
namespace gizmo {

	enum Part { NONE, AX, AY, AZ, PXY, PYZ, PZX, RX, RY, RZ };

	/// The parts shown (HitTest's mask): the move arrows and planes, the rotate rings
	/// ([basebuilder] GROUND: only what moves a thing on the ground - the x and z arrows,
	/// the zx plane, the ring about y; with or without the others)
	enum Mask : unsigned { MOVE = 1, ROTATE = 2, ALL = 3, GROUND = 4 };
	/// a part is drawn and grabbed under mask
	bool Shown (Part p, unsigned mask);

	// sizes on the screen [design pixels: 1080 lines; times Px ()]
	constexpr float ARROW_PX = 96.0f;   // an arrow's length
	constexpr float ARROW_FROM = 0.18f; // where an arrow starts (of its length: the middle is the origin's)
	constexpr float PLANE_IN = 0.28f, PLANE_OUT = 0.50f; // a plane's square (of the arrows' length)
	constexpr float RING = 1.35f;       // the rings' radius (of the arrows' length: outside the arrows)
	constexpr float MIDDLE = 0.2f;      // nothing of it is grabbed nearer the origin than this (of the arrows' length)
	constexpr float RING_CLEAR = 0.5f;  // no ring is grabbed nearer the origin than this (of the arrows' length)
	constexpr float HIT_PX = 9.0f;      // how near the mouse must be to an arrow or a ring
	constexpr int RING_SEG = 64;

	/// One design pixel on this screen (the hangar sets ui::Px (1) each frame; 1 by default)
	void SetPx (float px);
	float Px ();

	/// The arrows' length [m] at the origin (a fixed size on the screen)
	double Length (const View &v, const Vector &origin);
	/// An arrow's (or a ring's) axis, a plane's normal (unit)
	Vector Axis (Part p);
	/// A ring's basis: u turns towards w for a positive angle about Axis (p)
	void RingBasis (Part p, Vector &u, Vector &w);
	bool IsMove (Part p);
	bool IsPlane (Part p);
	bool IsRing (Part p);
	/// The design's axis of an arrow or ring (0 x, 1 y, 2 z); a plane's first axis
	int AxisIndex (Part p);

	/// The part under the mouse at mp (NONE: none): a plane's square it is inside, else the nearest
	/// arrow or ring within HIT_PX
	Part HitTest (const View &v, const Vector &origin, const ImVec2 &mp, unsigned mask = ALL);
	/// Where a move drag from m0 to m puts start: along an arrow's axis (the point on the axis line
	/// under the mouse) or in a plane (the ray's hit on it); the line or plane goes through anchor
	/// (the gizmo's origin; default start). snap > 0: the moved coordinates rounded to it
	Vector DragMove (Part p, const View &v, const Vector &start, const ImVec2 &m0, const ImVec2 &m, double snap);
	Vector DragMove (Part p, const View &v, const Vector &start, const ImVec2 &m0, const ImVec2 &m, double snap, const Vector &anchor);
	/// The angle [rad] a rotate drag from m0 to m turns about a ring's axis through origin (positive:
	/// RingBasis' u towards w), within half a turn; snapRad > 0: rounded to it. Seen edge on, the
	/// mouse's way along the ring's tangent at m0
	double DragAngle (Part p, const View &v, const Vector &origin, const ImVec2 &m0, const ImVec2 &m, double snapRad);

	/// The snaps a drag takes from the keys held (Ctrl 0.1 m, 5 deg; Shift 1 m, 15 deg; none)
	double SnapMove (bool ctrl, bool shift);
	double SnapAngle (bool ctrl, bool shift);
	/// v rounded to a multiple of step (step <= 0: v)
	double Snap (double v, double step);

	/// The design axis a nudge key moves along (unit, signed): 0 Right, 1 Left, 2 Up, 3 Down (the axes nearest
	/// the screen's right and up), 4 PgUp, 5 PgDn (the third axis: PgUp towards the viewer)
	Vector NudgeDir (const View &v, int key);

	/// v turned by a [rad] about the unit axis k (u towards w for RingBasis' k = u x w)
	Vector Turn (const Vector &v, const Vector &k, double a);

	// ---- the screen (as View's methods, from its fields alone) -----------------
	bool Project (const View &v, const Vector &local, ImVec2 &s);
	Vector Ray (const View &v, const ImVec2 &s);
	Vector Eye (const View &v);

	/// Draw the gizmo (GizmoDraw.cpp): hot is under the mouse, active being dragged (NONE: none);
	/// its parts' uianchors <anchors>.handle.x, .plane.zx, .rotate.y ...
	void Draw (const View &v, ImDrawList *dl, const Vector &origin, unsigned mask, Part hot, Part active, const char *anchors = "hangar");

} // namespace gizmo

	/// The view with the hangar's design frame as its frame (View::vpos shifted by the CG; HangarView.cpp:
	/// it also sets the gizmo's Px for this screen)
	View DesignView (const View &v, const Vector &cg);

} // namespace creator

#endif // !__CREATOR_GIZMO_H
