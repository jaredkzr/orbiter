// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [shape-edit] Creator mode: shape editing in the Build workbench (design 5,
// 3.3; milestone M4b). A generated shape part (a fuselage, wing, body of
// revolution, fairing or plate) opens in shape editing from its inspector
// ("Edit shape", or E): a breadcrumb shows where you are, Done shaping (or
// Esc) goes back to the assembly.
// - A fuselage: every section drawn on the ship as its outline; the
//   selected one in the accent colour with handles: its sides (width), top
//   and bottom (height above and below), a corner (round to square), along
//   the spine (its station) and its centre (raise). The panel lists the
//   sections (+ Section, Split here, Delete), draws the selected one to
//   scale with the same handles, gives exact numbers and helpers (same as
//   the one before, make it symmetric, smooth, fit a tank inside), the
//   ends (point, flat, open, fitted to a kit diameter), the skin's zones,
//   an inside tank and nodes placed on the surface.
// - A wing or fin: its planform drawn on the ship with handles at the
//   selected panel's tip (span and sweep, tip chord) and the root's
//   trailing edge (root chord); the panel draws the planform with the same
//   handles, gives the panels' numbers, the section and the control
//   surfaces.
// - Others: their numbers.
// While a handle or a number is dragged only the outlines follow; on
// release the shape is made again (mesh, hulls, mass, figures, checks,
// aerodynamics) and the ship respawned: one undo step. Edits apply to the
// parts in the shape's symmetry. Guided level: only width, height and
// length until "More handles".
// ShapeEdit.cpp: state, view, actions; ShapeEditUI.cpp: the panel.
// =======================================================================

#ifndef __CREATOR_SHAPEEDIT_H
#define __CREATOR_SHAPEEDIT_H

#include "Kit.h"
#include "Vecmat.h"
#include "imgui.h"

namespace creator {
	struct View;
namespace shapeedit {

	using json = vdef::json;
	using vdef::Vec3;

	struct State {
		std::string part;          // the shape being edited ("" none)
		int sec = 0;               // the selected section (a fuselage) or panel (a wing)
		int tab = 0;               // the panel's tab
		bool more = false;         // Guided: every handle
		bool placing = false;      // "Place a node": the next click on the shape
		json live;                 // the parameters as edited (a drag, a number) before they are applied
		bool liveValid = false;
		// a handle being dragged (view or panel)
		int handle = -1;           // Handle
		bool inPanel = false;
		ImVec2 mouse0{}, dirA{}, dirB{};
		float ppmA = 1, ppmB = 1;  // pixels per metre along the axes
		json start;                // the parameters when the drag began
	};
	State &S ();
	enum Handle { H_SIDE, H_TOP, H_BOTTOM, H_CORNER, H_ALONG, H_RAISE, H_TIP_LE, H_TIP_TE, H_ROOT_TE, H_COUNT };
	extern const char *const HANDLE_NAMES[H_COUNT];

	bool Active ();
	/// Open a shape part in shape editing / back to the assembly
	void Enter (const std::string &part);
	void Leave ();
	/// The shape's kind ("loft" ...) and its parameters as they stand (live while edited)
	std::string Kind ();
	json &Params ();
	/// Apply parameters to the shape and the parts of its symmetry: one undo step. False: Status says why
	bool Apply (const json &params);

	/// The view: outlines, handles, a handle's drag (each frame, from Build's view marks)
	void DrawView (const View &v, const Vector &cg, ImDrawList *dl, bool overView, const ImVec2 &mp);
	/// A click in the view: a handle grabbed, or a node placed (true: taken)
	bool ViewClick (const ImVec2 &mp);
	/// Keys (Esc: done shaping; Delete: the selected section); true if taken
	bool Keys ();
	/// The right panel (ShapeEditUI.cpp)
	void DrawPanel ();

	// ---- the parameters' edits (pure; ShapeEdit.cpp) ----
	/// A drag of a handle by (da, db) metres along its axes: the parameters from start
	void DragTo (int handle, int sec, const json &start, double da, double db, json &out);
	/// The handles' points and axes in the shape's frame (none: false)
	bool HandleAt (const std::string &kind, const json &params, int sec, int handle, Vec3 &pos, Vec3 &axisA, Vec3 &axisB);
	/// A section added after sec (midway to the next, or before the last) / split midway (the shape kept) / deleted
	bool AddSection (json &params, int sec, bool split);
	bool DeleteSection (json &params, int sec);

} // namespace shapeedit
} // namespace creator

#endif // !__CREATOR_SHAPEEDIT_H
