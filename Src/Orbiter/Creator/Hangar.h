// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the hangar - a session of its own (Orbiter::RunHangar,
// HangarSession.cpp) with the ship being edited held in it, and the
// editor's user interface over it (HangarDlg: HangarUI.cpp, the panels;
// Inspector.cpp, the selected element's settings; HangarView.cpp, the
// marks, handles and camera in the 3D view).
//
// Each committed edit is checked and the ship respawned from the edited
// definition (in memory: generic_vessel::SetDefOverride) where it stood;
// Save writes Vessels/<Class>/vessel.def and its picture.
// =======================================================================

#ifndef __CREATOR_HANGAR_H
#define __CREATOR_HANGAR_H

#include "Creator.h"
#include "Model.h"
#include "OrbiterAPI.h"
#include "Vecmat.h"
#include "imgui.h"
#include <ctime>
#include <map>
#include <string>
#include <vector>

class Vessel;

namespace creator {

	// ---- the state of the creator (across the hangar's sessions and the
	// flights started from it) ---------------------------------------------

	struct Hangar {
		// what was asked for
		std::string cls;
		Env env = GROUND;
		bool requested = false;
		bool envRemembered = false; // [impl13] (env: the ship's own last one, read once its folder is known)

		// the ship being edited
		Document doc;
		Selection sel;
		std::vector<Check> checks;
		Figures fig;
		int balanced = -1;          // [r19] a spaceplane's: partsaero::Check's margin at 5 % or more, as the checks have it (1, 0; -1 not worked out)
		bool floats = false, floatKnown = false; // (the live ship's: FloatTrim)
		double floatDepth = 0, floatPitch = 0, floatRoll = 0; // the CG's height above the water [m], its trim [rad]

		// the session
		bool inSession = false;
		OBJHANDLE ship = nullptr;  // the ship as it is now
		int serial = 0;            // (its name: one per respawn)
		bool respawn = false;      // respawn after this frame
		bool changedPending = false; // [impl17] an edit in the panels' frame: Changed () at its end
		int undoPending = 0;         // [impl17] undo (> 0) or redo (< 0) steps asked for in it
		std::string status;        // the last thing done ("Saved", an error)
		bool statusError = false;
		double statusT = 0;
		bool openChecks = false;   // [B1] (the checks list opened: a Save or Fly refused for an error)

		// how the session ends
		enum Outcome { STAY, LEAVE, FLY, QUIT, MOVE } outcome = STAY; // [stages] MOVE: opened again where env says
		std::string flight;        // FLY: the scenario (absolute path)
		bool backToHangar = true;
		bool confirmLeave = false; // (leaving with unsaved changes: asked)
		// [impl17] autosave: a draft newer than the saved file, found when the ship was opened
		// (a crash, the game closed): offered back - until answered, nothing is autosaved
		bool draftOffer = false;
		std::time_t draftTime = 0;
		int draftAnswer = 0;       // 1 restore, -1 discard (clicked in the panels: done after them)

		// held, dropped, fired
		enum Hold { HELD, DROPPING, SETTLED } hold = HELD;
		double dropT = 0, settleT = 0;
		std::string dropResult;
		Vector dropUp;             // [r19] (task 6.6) the local vertical in the ship's frame as it stood, when dropped
		bool heldValid = false;
		VESSELSTATUS2 held;        // where it stands (landed) or flies (orbit)
		VESSELSTATUS2 fireState;   // in orbit: where a test fire started (it is put back there each step)
		double fireT = 0;          // a test fire's time left [s] (0: none)
		int fireGroup = 0;         // 0 main, 1 hover, 2 retro

		// the picture (thumbnail): a few frames' work
		int shot = 0;              // 0 none; 1.. its stages
		bool shotFixed = true;     // the fixed 3/4 view (else the current one)
		bool hideUi = false;       // (this frame: no user interface, for the picture)
		bool shotFailed = false;   // (the client cannot take one)
		double camDist = 0, camPhi = 0, camTht = 0; // (the view before the picture)

		// the 3D view's tools
		int tool = 0;              // 0 select (with the gizmo: [gizmo19] Move and Rotate were folded into it), 2 place on mesh
		int camUpright = -1;       // [m0] the view: 1 upright (up the local vertical), 0 the ship's axes, -1 by itself
		bool overlay[5] = { true, true, false, false, false }; // CG, thrust, lift, hulls, water

		// [camera19] the camera that never loses the ship (design 19, 6.2; HangarView.cpp)
		ImVec4 viewRect{ 0, 0, 0, 0 }; // the 3D view between the panels [pixels]: x0, y0, x1, y1 (set each frame)
		int keepInView = 0;        // frames until KeepInView () (after a respawn, an axes switch, a size change)
		/// What the camera orbits (the vessel frame: from the CG, as Camera::SetPivot takes it): the
		/// selected part's box centre (its symmetry group's), else the ship's box centre
		Vector OrbitCentre () const;
		/// Point the camera at OrbitCentre () from where it looks now, at a distance that frames it
		void FrameSelection ();
		/// The ship's box on the screen, clipped to viewRect, is at least minFraction of its width or height
		bool ShipInView (double minFraction = 0.15) const;
		/// Frame the selection (or the ship) if the ship is not in view (or the camera looks at empty
		/// space, or frameNext); [fix1] back the eye out of any hull
		void KeepInView ();
		/// [fix1] Parts about to be removed: if the camera is close on them, the next KeepInView frames
		/// the selection (or the ship)
		void NoteRemoval (const std::vector<std::string> &parts);
		bool frameNext = false;    // [fix1] (NoteRemoval: frame at the next KeepInView)
		/// [panes19] Shape mode's 3D preview: the whole ship framed in viewRect from where the camera looks
		/// now (its pivot moved off the ship so the ship's centre is seen at the rectangle's centre)
		void FramePreview ();
		/// [panes19] The Assemble camera (pivot, distance) kept on entering Shape mode, back on leaving it
		void KeepCamera ();
		void RestoreCamera ();
		struct { bool on = false; Vector pivot; double dist = 0; std::string cls; } keptCam;
	};
	Hangar &H ();
	/// [camera19] The camera's eye is not inside any part's collision hull
	bool EyeOutsideHull ();
	/// [layout19] How far the slim bar's figures ran into its controls last frame [px] (0: they did not)
	float SlimBarOverlap ();
	/// [fix1] Move the eye out of every hull along its view line (true if it moved)
	bool KeepEyeOut ();
	/// [camera19] What the camera looks at (its pivot) is on the ship: within half the view's
	/// half-height of a hull (else the middle of the view is empty space)
	bool PivotOnShip ();
	/// [camera19] The wheel's zoom, toward the mouse at mp (the point under it stays under it), by
	/// notches (> 0 in); it stops outside the orbited hulls and while the ship is 5 % of the view
	void CameraZoom (const ImVec2 &mp, double notches);
	/// [gizmo19] A nudge key pressed this frame (the arrows: the axes nearest the screen's right and up;
	/// PgUp/PgDn: the third, PgUp towards the viewer): its step in the design frame, 0.1 m (Shift: 1 m)
	bool NudgeStep (Vector &step);

	/// The ship's picture: beside its definition, 960 x 540, JPEG
	constexpr const char *PICTURE = "thumbnail.jpg";
	constexpr unsigned PICTURE_W = 960, PICTURE_H = 540;

	/// After the document changed (committed, undone): checks, figures, a respawn.
	/// [impl17] In a frame of panels (BeginFrame, Model.h) only noted: done when it ends
	/// (AfterPanels) - the panels hold the checks and the stages' model while they draw
	void Changed ();
	/// Commit the inspector's edit of the document (if it differs)
	void Edited ();
	/// [impl17] Undo, redo: in a frame of panels, done when it ends
	void Undo ();
	void Redo ();
	/// [impl17] After the panels' frame (HangarDlg::Display): what they asked for (undo, redo,
	/// another definition in hand, Changed)
	void AfterPanels ();
	/// [impl17] Autosave. The ship opened: its documents' drafts newer than their files offered
	/// back (H().draftOffer), else autosave on. The changes given up (Leave unsaved): drafts removed
	void OpenDrafts ();
	void DiscardDrafts ();
	/// The live ship (nullptr if none)
	Vessel *Ship ();
	/// Point the camera at the ship from a 3/4 view, rd ship sizes away
	void FrameShip (double rd = 2.6);
	/// Save the definition (and take its picture); false: H().status says why
	bool Save ();
	/// Take the ship's picture (fixed: from the 3/4 view)
	void TakePicture (bool fixed);
	/// Start a flight: where (0 here, 1 runway, 2 pad, 3 orbit, 4 Moon, 5 water), fuel 0..1
	bool Fly (int where, double fuel);
	/// [r19] The Fly card's start as it is chosen now (as Fly's where; -1 no hangar open): a spaceplane's is the
	/// runway (1) when the hangar opens (design 19, 7.6)
	int FlyStart ();
	/// [accfixA] A figure of the top bar as last drawn, by its label ("Stall/VR/land"; "" not shown)
	std::string StatShown (const std::string &label);
	std::map<std::string, std::string> &StatsShown ();
	/// [r19] (task 6.4 fix 1) The Fly card's default start for the ship as it is now: a stack launch's the launch pad (2,
	/// tech::StackLaunch), a spaceplane's the runway (1), else here (0). The card takes it each time it opens, until the
	/// user picks a start
	int DefaultFlyStart (const vdef::VesselDef &def);
	/// Release the ship to settle on its gear (ground); back where it stood
	void DropTest ();
	void ResetHold ();
	/// Fire a group for a few seconds, held in place (0 main, 1 hover, 2 retro)
	void TestFire (int group);
	/// Aerodynamics from the ship's shape, into the document: forced stable,
	/// the lift a fixed margin of a mean chord behind the CG (no re-entry trim)
	constexpr double SHAPE_MARGIN = 0.03;
	bool AeroFromShape (double margin = SHAPE_MARGIN);
	/// Touchdown points from the ship's collision hulls (the lowest points)
	bool GearFromHulls (vdef::TouchdownSet &s);
	/// [guided] A check's "Fix it" (Check::fix): done as one edit, H().status says what was done;
	/// false: it could not be done. FixWords: what the button does, in a few words
	bool ApplyFix (const std::string &fix);
	const char *FixWords (const std::string &fix);
	/// [r19] The ship's tech level row (Inspector.cpp; [merge] Systems' General and Build's part inspector): a
	/// combo, another level asked first, then every calculated number recalculated. True: recalculated
	bool TechLevelRow (vdef::VesselDef &d, const char *anchor);
	/// The ship's design-frame CG (the vessel frame's origin; [m0] with the
	/// "inertia": "auto" parts' solids, as the runtime's)
	Vec3 Cg ();
	/// [m0] The solids of "inertia": "auto" parts, as the runtime finds them
	vdef::AutoInertia AutoInertia ();
	/// [m0] The view: upright (Free: up the local vertical; a rocket on its
	/// tail) or in the ship's axes (Locked)
	bool CameraUpright ();
	void SetCameraUpright (bool upright);
	/// [m0] Move the point the camera orbits by d (the ship's frame) [m]; F resets it
	void PanView (const Vector &d);

	/// A ray against the ship's mesh (design frame): the nearest hit, its
	/// surface normal (towards the ray's origin); false if it misses
	bool PickMesh (const Vector &org, const Vector &dir, Vector &hit, Vector &normal);
	/// [accfixB] The same against one part's mesh only (the others passed through: Shape mode's flat views)
	bool PickMesh (const Vector &org, const Vector &dir, const std::string &part, Vector &hit, Vector &normal);
	/// The mesh's box and hull volume (design frame), for a new ship
	bool MeshBox (const std::string &meshName, MeshInfo &info);
	/// The ship's box (design frame), from its mesh; false if it has none
	bool ShipBox (Vector &lo, Vector &hi);
	/// The labels of the ship's mesh's groups (its first part's mesh; "" where a group has none)
	std::vector<std::string> MeshGroups ();
	/// The ship's collision hulls' creases (design frame), made when the ship changes
	const std::vector<std::pair<Vector, Vector>> &HullCreases ();
	/// The hulls cut by a plane (design frame: the points p with n.p = d)
	void HullSection (const Vector &n, double d, std::vector<std::pair<Vector, Vector>> &segs);
	/// The water's plane while it floats (design frame): false if it sinks or is not known
	bool Waterline (Vector &n, double &d);
	/// A flight's scenario (Scenarios/Creator/<cls>.scn): where (as Fly), fuel 0..1; rel: its name for the launchpad
	/// [impl13] the hangar's stance kept with the ship (its folder's hangar.cfg: "Stance ground|pad|orbit")
	void SaveStance ();
	bool WriteFlight (const std::string &cls, const vdef::VesselDef &def, Env env, int where, double fuel, std::string &rel, std::string &err);

	/// Element edits (Inspector.cpp): a new element of a kind (selected), the
	/// selected one deleted, duplicated or mirrored (x) - each one commit
	void AddElement (Kind kind);
	void DeleteSelected ();
	void DuplicateSelected (bool mirror);
	/// The kind's name in the outliner ("Thrusters")
	const char *KindName (Kind kind);

	// ---- the editor's user interface ----------------------------------------

	class HangarDlg : public ImGuiDialog {
	public:
		HangarDlg ();
		void OnDraw () override {}
		void Display () override;
		int FlyStart () const { return flyWhere; }      // [r19] (the Fly card's start)
		void SetFlyStart (int where) { flyWhere = where; }
		bool FlyPicked () const { return flyPicked; }   // [r19] (task 6.4 fix 1: the user picked a start)

	private:
		// HangarUI.cpp
		void DrawTopBar ();
		void DrawOutliner ();
		void DrawChecks ();
		void DrawSlimBar ();       // [layout19] (was DrawFigures, DrawHoldBar, DrawViewBar)
		void DrawFly ();
		void DrawLeave ();
		void DrawDraftOffer ();    // [impl17]
		void DrawAddMenu ();
		void Shortcuts ();
		// Inspector.cpp
		void DrawInspector ();
		void InspectGeneral ();
		void InspectMass ();
		void InspectCamera ();
		void InspectTank ();
		void InspectThruster ();
		void InspectGroups ();
		void InspectGear ();
		void InspectDock ();
		void InspectAttach ();
		void InspectAero ();
		void InspectLight ();
		void InspectSound ();
		void InspectAnim ();
		void InspectAction ();
		// HangarView.cpp
		void DrawView ();
		void ViewInput ();
		/// The selected element's position (design frame); false if it has none
		bool SelPos (Vector &p) const;
		void SetSelPos (const Vector &p);
		/// [m0] The selected element's direction (and its "up": docks,
		/// attachments) in the design frame; false if it has none
		bool SelDir (Vector &dir, Vector *up) const;
		void SetSelDir (const Vector &dir, const Vector &up);
		/// [gizmo19] Systems' keys on the selected element: arrows and PgUp/PgDn nudge it, Ctrl+D duplicates it
		void SystemsKeys ();

		// layout [pixels] (each frame)
		float top = 0, lw = 0, rw = 0, m = 0, chkH = 0;
		float slimH = 0;           // [layout19] the second bar's height
		ImVec2 ds;
		ImVec2 flyBtn;
		bool flyOpen = false, checksOpen = false, addOpen = false;
		int flyWhere = 0;
		bool flyPicked = false;    // [r19] (task 6.4 fix 1) the user picked the start: kept; else the default as the card opens
		float flyFuel = 100;
		// the view's drag: [gizmo19] of the gizmo (a gizmo::Part; 0 none), of the camera, none
		int gzActive = 0;
		bool dragCam = false;
		Vector dragStart;          // the element's position when the drag began
		ImVec2 dragMouse;          // the mouse then ([gizmo19] a ring: last frame)
		Vector rotDir0, rotUp0;    // the element's direction and up when the drag began
		double rotA = 0, rotShown = 0; // a ring's angle so far, the angle applied (snapped)
		bool dragPan = false;
		bool wasOrbit = false;     // [camera19] an orbit drag last frame (its start moves the pivot to OrbitCentre)
		int pivotGlide = 0;        // [camera19] frames left of the pivot's glide to pivotGoal
		Vector pivotGoal;
		// the view's marks for picking: screen position -> selection
		struct Pick { ImVec2 s; Selection sel; };
		std::vector<Pick> picks;
		bool overView = false;     // the mouse is over the 3D view (no panel)
	};

} // namespace creator

#endif // !__CREATOR_HANGAR_H
