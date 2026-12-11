// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [build] Creator mode: the Build workbench (design 5, sections 1, 2.5,
// 2.6; milestone M3) - a ship's body from the parts kit:
// - the bin (left): the installed kits' part types with their pictures,
//   by category, searchable; its second tab, the assembly tree;
// - a part in hand: a click on a tile places it where it goes by itself
//   (the first part is the root; a stack part goes under the free node
//   that points most nearly down) - or, for a part that mounts on a
//   surface (or with Shift), it is held: it follows the mouse, snaps to a
//   free node within 40 px, else sits on the hull under the mouse, with
//   symmetry (single, mirror, x2, x3, x4, x6); a click places it;
// - the part inspector (right) at both levels: size and look (the parts
//   of its symmetry with it), propellant, what it adds; Full: every
//   value with where it comes from (kit / edited / computed) and the way
//   back to the kit's value;
// - keys: [ and ] step the size, R turns the part in hand, X its
//   symmetry, Delete removes, Esc puts the part back.
// Every change is one undo step of the document, through the kit model
// (Kit.h). Build.cpp: the state, the actions, the view; BuildUI.cpp: the
// panels. The hangar calls in through small hooks marked [build].
// =======================================================================

#ifndef __CREATOR_BUILD_H
#define __CREATOR_BUILD_H

#include "Stages.h"
#include "Kit.h"
#include "Viewport.h" // [gizmo19]

namespace creator {
namespace build {

	/// The panels and the view's marks (the Build workbench)
	void Draw (const stages::Layout &l);
	/// A left click in the view (no panel under it): true if Build took it
	bool ViewClick (const ImVec2 &mouse);
	/// Build's keys; true if it took Esc (the part in hand put back)
	bool Keys ();
	/// A ship was opened: one from parts (or with none yet) opens in Build
	void Opened ();
	/// Before an edit is committed: a kit ship's edited fields tagged (Kit.h TrackEdits)
	void BeforeCommit ();
	/// The hangar's session ends (the bin's pictures released)
	void Close ();

	/// The ship has no part yet (a new ship from parts)
	bool Empty ();
	/// What the hangar holds then: the definition with an invisible stand-in part
	vdef::VesselDef StandIn ();

	// ---- the state the panels share (Build.cpp) --------------------------------

	struct State {
		int tab = 0;                  // the bin: 0 parts, 1 the assembly tree
		bool binOpen = true;          // [layout19] the bin's card open (else its icon strip only)
		bool inspOpen = false;        // [layout19] the inspector's card open: opens with a part selected or in hand,
		bool inspPinned = false;      //   folds when there is none again, unless pinned open (its header's pin)
		bool inspWanted = false;      //   (last frame: a part selected or in hand)
		char search[64] = "";
		std::string category;         // "" all
		bool catAuto = true;          // Guided: the category follows the guide (until a chip is clicked)
		int frame = 0;                // frames until the view frames the ship again (after the first part)
		double framedSize = 0;        // the ship's size when it was last framed
		bool inHand = false;
		bool dragging = false;        // [r19] the part in hand comes from a drag on a tile: placed on release
		bool dragCancelled = false;   // [r19] Esc put a dragged part back: no drag starts again until the button is up
		kit::NewPart hand;            // the part in hand
		int sym = 0;                  // 0 single, 1 mirror, 2 x2, 3 x3, 4 x4, 5 x6
		bool symAuto = false;         // [r19] Mirror set by itself (a wing or tail shape taken in hand with Single): Single on the centre plane
		double roll = 0;              // [deg] (R)
		bool candValid = false;       // where it would go (this frame)
		kit::Attach cand;
		std::string candText;         // "Snaps to tank: aft" ...
		std::string sel;              // the selected part
		std::vector<std::string> more; // [gizmo19] the parts Shift-click added to the selection (sel is its first)
		std::string hint;             // the last thing done
		// [impl16] a removal that takes more than three other parts: asked first
		std::string askDel;           // the part ("" nothing asked)
		int askCount = 0;             // how many parts would go
		std::string askRoot;          // the part that could become the first one instead ("" none)
		int askKeep = 0;              // how many would go with the re-root
		int askOnly = 0;              // [impl18] "Only this part": how many go (the part and what is fixed to it; 0: not offered)
		int askMulti = 0;             // [gizmo19] a removal of several selected parts: how many were selected (0: one)
		int askInferred = 0;          // [r19] the part is one of an inferred set of this many: "Only this part" or "Remove all N" (0: not)
	};
	State &S ();
	/// The symmetry modes' labels and what they make
	extern const char *const SYM_LABELS[6];
	void SymOf (int mode, int &n, bool &mirror);

	// ---- [layout19] the panels fold to icon strips; their cards float over the view (design 19, 6.1;
	// the user's U11: the ship never moves when a card opens or folds) -----------------------------
	/// Both cards folded (the strips alone)
	bool Folded ();
	/// Fold both cards, or open both (Tab, or a strip's fold button)
	void SetFolded (bool folded);
	/// An icon strip's width [pixels]
	float StripWidth ();
	/// The part of the view between the open cards (x0, x1 [pixels]) for a layout
	void ViewSpan (const stages::Layout &l, float &x0, float &x1);

	/// [r19] What the view shows while placing (for the input tests' probes): the node markers drawn last
	/// frame, the free nodes the part in hand fits (counted on their own), the candidate's mode (0 none,
	/// 1 root, 2 node, 3 surface, 4 free), whether it is the "goes under" fallback (no node snapped), and
	/// whether its ghost was drawn, and how many parts the ghost shows (a node of a symmetric set: one on each)
	struct PlaceInfo { int markers = 0, fitting = 0, candMode = 0, ghostParts = 0; bool fallback = false, ghost = false; };
	PlaceInfo Placing ();

	/// Take a part type in hand (shift: hold it even where it would go by itself)
	void Pick (const std::string &type, bool hold);
	/// Place the part in hand where at says (with its symmetry); false: H().status says why
	bool Place (const kit::Attach &at);
	/// Apply an edit to a part and the parts of its symmetry (each kit call), one commit
	bool ForGroup (const std::string &part, const std::function<bool (const std::string &, std::string &)> &f);
	/// Remove the selected part (its symmetry too) and what hangs from it; [impl16] more than three
	/// other parts: asked first (confirm: removed now; reroot: the first part removed alone, the
	/// next part the ship's first)
	void RemoveSelected (bool confirm = false, bool reroot = false, bool only = false, bool everyCopy = false); // ([impl18] only: kit::RemoveOnly)
	// ([r19] a set inferred by where its copies hang: the part alone, unless everyCopy - asked first)

	// ---- [gizmo19] moving placed parts (design 19, 6.3; BuildGizmo.cpp): the selected part's gizmo
	// (move arrows and planes, rotate rings; Ctrl and Shift snap), a surface part dragged by its body slides
	// over its host (kit::MoveOnSurface), the nudge keys, Ctrl+D, H and Alt+H, X-ray ---------------------
	/// Draw the selected part's gizmo (and, while dragging, where the part goes)
	void DrawGizmo (const View &v, const Vector &cg, ImDrawList *dl, bool overView, const ImVec2 &mp);
	/// A left click in the view: the gizmo grabbed, or a part picked (selected; a part on a surface may be
	/// dragged by its body). False: nothing there (the selection cleared; the drag orbits)
	bool GizmoClick (const ImVec2 &mp);
	/// Each frame: a drag of the gizmo or a part's body going on (true: the view's mouse is taken)
	bool GizmoDrag ();
	/// The arrows and PgUp/PgDn (nudge), Ctrl+D (duplicate, with its symmetry), H (hide), Alt+H (show all)
	bool GizmoKeys ();
	/// A rigid move of a part and the parts of its symmetry (each its own image of it), one edit of def:
	/// a point x of the part goes to R (x - c) + c + t (design frame; R row-major); what hangs from them
	/// moves with them; a part on a surface keeps its place on it. False and err: not done
	bool MovePart (vdef::VesselDef &def, const std::string &part, const vdef::Mat3 &R, const Vec3 &c, const Vec3 &t, std::string *err = nullptr, bool rebury = true);
	/// Hidden parts (H): not drawn, not picked
	bool Hidden (const std::string &part);
	int HiddenCount ();
	/// X-ray: the parts' meshes drawn see-through, their outlines over them
	bool XRay ();
	void SetXRay (bool on);
	/// Hidden parts and X-ray put on the live ship (each frame: after a respawn, again) - on the Build bench
	/// only, never in the ship's picture; another ship opened: none ([fix1])
	void ApplyLook ();
	/// [fix1] No part hidden, X-ray off, one part selected at most (a ship opened, the session ended)
	void ResetLook ();
	/// [fix1] The selection: the first part and the ones Shift-click added (existing, not hidden)
	std::vector<std::string> Selected ();
	/// [fix1] Remove the selected parts (several: asked first; confirm: now), one edit
	void RemoveSelection (bool confirm);
	/// [fix1] Several parts selected: the inspector says how many, with no part's fields (Inspector.cpp); true: shown
	bool MultiPanel ();
	/// [r19] The part inspector's symmetry row: how many copies an edit reaches, "Make independent" (Inspector.cpp);
	/// true: edited
	bool SymmetryRow ();
	/// The part inspector's exact position and rotation fields (Inspector.cpp); true: edited (one move)
	bool PlacementFields ();
	/// A part's outline (its hulls) drawn (Build.cpp)
	void DrawPartWire (const View &v, ImDrawList *dl, const vdef::VesselDef &d, const std::string &part, const Vector &cg, ImU32 col, float th);

} // namespace build
} // namespace creator

#endif // !__CREATOR_BUILD_H
