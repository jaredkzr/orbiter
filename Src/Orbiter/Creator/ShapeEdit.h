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
// [panes19] Design 19 (task 4.1): the shape is drawn in four flat panes (Side, Top, Front, Section;
// ShapePanes.h) instead of on the 3D view, with the handles there; the panel is the numbers column.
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
#include "ShapeOps.h" // [shapeops19] (the loft's pure edits: AddSection, MovePoint ...)
#include "Vecmat.h"
#include "imgui.h"
#include <functional>

namespace creator {
namespace shapeedit {

	using json = vdef::json;
	using vdef::Vec3;

	struct State {
		std::string part;          // the shape being edited ("" none)
		int sec = 0;               // the selected section (a fuselage) or panel (a wing)
		int tab = 0;               // the panel's tab
		bool more = false;         // Guided: every handle
		bool placing = false;      // "Place a node": the next click on the shape
		std::string nodeKind = "mount"; // [accfixB] the kind of node it places: "mount" or "engine"
		double nodeSize = 2.0;     // [accfixB] an engine node's ring [m]
		json live;                 // the parameters as edited (a drag, a number) before they are applied
		bool liveValid = false;
		// a handle being dragged ([panes19] in a pane)
		int handle = -1;           // Handle
		int pane = -1;             // [panes19] the pane it is dragged in (panes::Pane; -1 none)
		ImVec2 mouse0{}, dirA{}, dirB{};
		float ppmA = 1, ppmB = 1;  // pixels per metre along the axes
		json start;                // the parameters when the drag began
		json selPoints = json::array (); // [panes19] the selected points of the section (point indices)
		float softRadius = 5.0f;   // [panes19] soft select's reach along the spine [m] ([shapeops19] kept with the ship:
		                           // its editor key creator.softSelect.<part>)
		// [shapeops19] Shape mode's tools (the row over the panes)
		int tool = 0;              // Tool
		bool softOn = true;        // soft select on
		bool grid = true;          // grid snap (0.1 m; Shift: free)
		json clip;                 // a section's outline copied (Ctrl+C)
		bool dragging = false;     // a point, a silhouette, a station or a box being dragged in a pane (ShapePanes.cpp)
		bool asPoints = false;     // [fix1] a superellipse loft shown as points (16 a half); the first edit takes them with it
		// [refimg19] the reference images (the tool row's "Reference image..."; the numbers column's section)
		bool refOpen = false;      // its section shown
		int refPane = 0;           // the view it is for: 0 Side, 1 Top, 2 Front
		std::string refPath;       // the path typed or picked
		int refCalib = 0;          // the scale: 0 none, 1 the first point to click, 2 the second, 3 the metres to type
		ImVec2 refA{}, refB{};     // the two points clicked [image px]
		double refMetres = 10.0;
	};
	enum Tool { T_SELECT, T_BOX, T_ADD, T_SHARP, T_COUNT };
	constexpr double GRID = 0.1;   // [m]
	/// [shapeops19] The soft-select radius in use (0: off)
	double SoftRadius ();
	State &S ();
	enum Handle { H_SIDE, H_TOP, H_BOTTOM, H_CORNER, H_ALONG, H_RAISE, H_TIP_LE, H_TIP_TE, H_ROOT_TE, H_COUNT };
	extern const char *const HANDLE_NAMES[H_COUNT];

	bool Active ();
	/// Open a shape part in shape editing ([shapeops19] a superellipse loft shown as points, 16 a half: [fix1] the
	/// definition untouched until the first edit, which takes them with it as one undo step) / back to the assembly
	void Enter (const std::string &part);
	void Leave ();
	/// [shapeops19] Done shaping (Esc, Done, the Assemble switch): the soft radius kept with the ship if it changed,
	/// back to the assembly with the part selected
	void Done ();
	/// [shapeops19] Shape mode left if its part is gone (an undo past its making), each frame
	void Check ();
	/// [refimg19] A reference image's entry (view: "side", "top", "front") changed (made when missing; null: removed), one edit
	void EditRef (const std::string &view, const std::function<void (json &)> &f);
	/// The shape's kind ("loft" ...) and its parameters as they stand (live while edited)
	std::string Kind ();
	json &Params ();
	/// Apply parameters to the shape and the parts of its symmetry: one undo step. False: Status says why
	bool Apply (const json &params, bool insetByHand = false); // [fix2] (insetByHand: the "Sunk into the hull" field typed)

	/// A click in the 3D view ([panes19] Shape mode's preview corner): a node placed while "Place a node" waits
	/// (true: taken). The outlines and handles are drawn in the flat panes (ShapePanes.h)
	bool ViewClick (const ImVec2 &mp);
	/// [accfixB] A click in a flat pane at (a, b) - the pane's axes, design frame; Section: the part's x, y - while "Place a
	/// node" waits: the node placed where the pane's ray first meets the shape (Side from the left, Top from above, Front from
	/// in front; Section along the spine from the end nearer the selected section - its bulkhead). True: taken
	bool PaneClick (int pane, double a, double b);
	/// [accfixB] A node of the kind chosen (S().nodeKind, nodeSize) placed on the shape at hit, normal (design frame): one edit
	void PlaceNodeAt (const Vec3 &hit, const Vec3 &normal);
	/// [panes19] A handle shown at the level (Guided: width, height, length and the planform's corners)
	bool Shown (int handle);
	/// [panes19] A loft's section fitted to a kit ring (an end "ring": only its station and raise move)
	bool Fitted (const json &params, int sec);
	/// [panes19] A wing's panels' outlines in its frame: per panel the leading root, leading tip, trailing tip
	/// and trailing root corners (its hand's side)
	std::vector<std::vector<Vec3>> PanelLoops (const json &params);
	/// Keys (Esc: done shaping; Delete: the selected section); true if taken
	bool Keys ();
	/// The right panel (ShapeEditUI.cpp)
	void DrawPanel ();

	// ---- the parameters' edits (pure; ShapeEdit.cpp) ----
	/// A drag of a handle by (da, db) metres along its axes: the parameters from start
	void DragTo (int handle, int sec, const json &start, double da, double db, json &out);
	/// The handles' points and axes in the shape's frame (none: false)
	bool HandleAt (const std::string &kind, const json &params, int sec, int handle, Vec3 &pos, Vec3 &axisA, Vec3 &axisB);

} // namespace shapeedit
} // namespace creator

#endif // !__CREATOR_SHAPEEDIT_H
