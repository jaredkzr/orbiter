// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stages] Creator mode: the rail of workbenches (Build / Systems / Stages
// / Cockpit / Flights, Guided / Full at its foot) and the Stages
// workbench (design 5, sections 1 and 4; M6):
// - StagesSession.cpp: a staged ship's documents (the ship's and each
//   member class's definition, all edited and saved together), what the
//   hangar holds (the merged preview while building, a member alone while
//   it is edited, the real docked stack for the tests), the hangar on the
//   pad with its launch stand, the tests of a step and of the sequence in
//   the orbit hangar;
// - StagesUI.cpp: the rail, the workbenches still to come, the stage
//   cards, the brackets in the view, the sequence strip and the step
//   inspector.
// The model itself (pure): StageModel.h. The v1 hangar calls in through
// small hooks marked [stages].
// =======================================================================

#ifndef __CREATOR_STAGES_H
#define __CREATOR_STAGES_H

#include "Hangar.h"
#include "StageModel.h"
#include <ostream>

namespace creator {
namespace stages {

	// ---- the rail ------------------------------------------------------------

	enum Bench { BUILD, SYSTEMS, STAGES, COCKPIT, FLIGHTS };
	Bench GetBench ();
	void SetBench (Bench b);
	/// The level (Config/Creator/Creator.cfg: "Level Guided|Full"): how much is shown
	bool Full ();
	void SetFull (bool full);

	/// The hangar's layout, from HangarDlg::Display (lw: the rail and the left panel)
	struct Layout { float top, m, lw, rw, chkH; ImVec2 ds; float slim = 0; }; // ([layout19] slim: the second bar's height under top)
	float RailWidth ();
	void DrawRail (const Layout &l);
	/// The workbench's panels other than Systems' (v1's outliner and inspector)
	void DrawBench (const Layout &l);
	/// Systems, a member's definition being edited: which, and back to the ship
	void DrawOutlinerBanner ();
	/// The 3D view's element marks (Systems only)
	bool ShowMarks ();

	// ---- the documents -------------------------------------------------------

	/// After the ship's document was read (RunCreator): its members' definitions
	void Open ();
	/// The open ship has a stack
	bool Staged ();
	/// The model of the open ship (as last changed)
	const Model &M ();
	/// After a document changed: the model again; its checks added to H().checks
	void Changed ();
	/// Edit a member's definition in Systems (its class; "" the ship). [impl17] In the panels'
	/// frame it waits for the frame's end (AfterPanels) unless now (Fly: the ship's, at once)
	void Activate (const std::string &cls, bool now = false);
	void ActivateShip (bool now = false);
	/// The class whose definition is in H().doc ("" the ship)
	const std::string &Active ();
	/// Any of the documents has unsaved changes
	bool Dirty ();
	/// Save the documents other than H().doc (false: H().status says why)
	bool SaveOthers ();
	/// [B1] The ship's definitions saved as one (SaveAll): the one in the hangar (written even unchanged if
	/// forceActive), then every other changed member; any of them with an error: none written, their work in
	/// their drafts, the status "Not saved: <member>: <error>" (a ship with no members: no name), false
	bool SaveStack (bool forceActive);
	/// The member classes' documents (the ship's is H().doc or the stored one)
	Document *DocOf (const std::string &cls);
	/// [impl17] Every document open: the ship's first, then its members' (loaded ones)
	std::vector<Document*> Docs ();
	/// [impl17] After the panels' frame: the bench and the definition in hand they asked for
	void AfterPanels ();

	// ---- what the hangar holds ----------------------------------------------

	/// Before a spawn: every document's unsaved text, and the preview / the stand's attachment
	void SetOverrides ();
	void ClearOverrides ();
	/// Before a flight: the definitions as written (or their unsaved text), never the preview
	void FlightOverrides ();
	/// The class spawned (the ship's, or the member's being edited)
	std::string SpawnClass ();
	/// The definition the spawned vessel is made from (the preview ...)
	const vdef::VesselDef &SpawnDef ();
	/// The figures card: the whole stack while its ship is in hand (mass, delta-v, TWR at
	/// lift-off: the burn on paper), else the document's own
	const Figures &CardFigures (const Figures &own);
	bool CardIsStack ();
	/// The spawned vessel's design-frame CG differs from H().doc's (the preview): it
	bool SpawnCg (Vec3 &cg);
	/// The box of everything held (design frame of the ship), for framing
	bool ViewBox (Vector &lo, Vector &hi);
	/// Before a respawn (old: the vessel now): the old stack's members deleted;
	/// vs: a test's "back where it stood" (true if it was set)
	bool BeforeSpawn (OBJHANDLE old, VESSELSTATUS2 &vs);
	/// After it: held by the stand (on the pad)
	void AfterSpawn (OBJHANDLE nv);
	/// The hangar's scenario: the ships' block (the stand on the pad, the
	/// ship with its tanks)
	void ScenarioShips (std::ostream &o, const std::string &name, const char *orbitState, double lng, double lat, double hdg);
	/// A session started (the stand takes the ship)
	void SessionStarted ();
	/// After each frame (the tests)
	void AfterFrame ();
	/// The ship hangs from the stand (the hold leaves it alone)
	bool OnStand ();

	// ---- where the hangar stands ---------------------------------------------

	/// Close the hangar and open it again there (Hangar::MOVE)
	void MoveTo (Env env);

	// ---- tests in the hangar -------------------------------------------------

	/// Tests need the orbit hangar (why not: false)
	bool CanTest (std::string &why);
	/// Swap in the real stack and run one step (-1: the whole sequence, step by step)
	void StartTest (int step);
	/// Back to the held preview, where it stood
	void EndTest ();
	bool Testing ();
	/// The tests' throttle (0..1): an ignition step burns at it for BURN_TIME, then all is shut down
	float &TestThrottle ();
	constexpr double BURN_TIME = 2.0;
	const std::string &TestStatus ();
	/// For the input tests: the tree's description is logged ("Creator: stages tree <hash>")
	void LogTree (const char *when);

} // namespace stages
} // namespace creator

#endif // !__CREATOR_STAGES_H
