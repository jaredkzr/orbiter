// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the editor's model of a ship - the definition being
// edited (with undo, redo and its saved state), what is selected, the
// figures and checks shown beside it, and the edits that are more than
// setting a field (a new ship from a mesh, automatic RCS groups, a mirror
// twin, touchdown points from the mesh's bounds). Works on the definition
// alone (VesselDef.h): no session needed, so it is unit tested
// (Tests/Creator.Model.cpp).
// =======================================================================

#ifndef __CREATOR_MODEL_H
#define __CREATOR_MODEL_H

#include "VesselDef.h"
#include <ctime>
#include <string>
#include <vector>

namespace creator {

	using vdef::Vec3;

	// ---- what is selected ------------------------------------------------

	enum class Kind {
		NONE, GENERAL, MASS, CAMERA,            // the ship
		TANK, THRUSTER, GROUPS,                 // propulsion
		GEAR, DOCK, ATTACH,                     // ground and docking
		AERO,                                   // flight
		LIGHT, SOUND,                           // look and sound
		ANIM, ACTION                            // behaviour
	};
	struct Selection {
		Kind kind = Kind::NONE;
		std::string id;   // the element (a touchdown set's id for GEAR)
		int point = -1;   // GEAR: the point of the set (-1: the set)
		bool operator== (const Selection &o) const { return kind == o.kind && id == o.id && point == o.point; }
		bool operator!= (const Selection &o) const { return !(*this == o); }
	};
	/// The element a finding's path names ("thrusters/main/tank" -> the thruster main)
	Selection SelectionOf (const std::string &path);
	/// Whether the element still exists
	bool Exists (const vdef::VesselDef &def, const Selection &s);

	// ---- [impl17] a frame of the editor's panels ---------------------------
	// Panels hold references into the definition (and into the checks and the
	// stages' model) while they draw, across the widgets that edit it. While
	// a frame of panels is open (BeginFrame .. EndFrame: HangarDlg::Display),
	// a definition replaced whole (a kit edit read back, an undo, a restore)
	// keeps its old content until the frame ends: what a panel still holds
	// stays readable for the rest of the frame (a stale view, never freed
	// memory). Strict (ORBITER_CREATOR_STRICT=1; debug builds): a write into a
	// definition retired this frame - an edit that would be lost - is caught
	// when the frame ends (logged, then abort ()).

	void BeginFrame ();
	/// false: a definition retired in the frame was written to after (strict: abort ())
	bool EndFrame ();
	/// A frame of panels is open
	bool InFrame ();
	bool Strict ();
	/// (tests) 0 off, 1 on, 2 on but EndFrame only reports (no abort)
	void SetStrict (int mode);
	/// def = d; its old content kept to the end of the frame (if one is open)
	void ReplaceDef (vdef::VesselDef &def, vdef::VesselDef &&d);

	/// [B1] A definition's first error (vdef::Validate, the hangar's respawn and Save gates), in plain words
	/// ("" none)
	std::string FirstError (const vdef::VesselDef &def);
	std::string FirstError (const std::vector<vdef::Finding> &f);

	struct Document;
	/// [B1] Several documents saved as one (a staged ship's definitions): every one given (name, document;
	/// the first written even when unchanged if forceFirst, the others only when changed) checked before any is written.
	/// An error in any: none written, the changed ones' work kept as their drafts, err "Not saved: <name>:
	/// <error>" ("<name>: " left out when the name is ""). False also when a write fails (err says which)
	bool SaveAll (const std::vector<std::pair<std::string, Document *>> &docs, std::string &err, bool forceFirst = true);

	// ---- the document ----------------------------------------------------

	struct Document {
		vdef::VesselDef def;     // being edited (the inspector writes into it; Commit after)
		std::string path;        // Vessels/<Class>/vessel.def
		bool readOnly = false;   // an example ship: Duplicate to edit

		/// Read a definition file; false: err says why
		bool Load (const std::string &path, std::string &err);
		/// After def was changed: an undo step if it differs from the last step
		/// (returns true then)
		bool Commit ();
		/// [accfixA] After def was changed by the editor itself as the ship opened (not the author's edit): the committed
		/// state without an undo step or a draft - an unsaved change, made again each time it opens until saved
		bool Amend ();
		/// Back to the last committed state (an edit abandoned)
		void Revert ();
		bool CanUndo () const { return !undo.empty(); }
		bool CanRedo () const { return !redo.empty(); }
		void Undo ();
		void Redo ();
		/// Unsaved changes
		bool Dirty () const { return current != saved; }
		/// Write the file (the canonical writer); false: err says why
		bool Save (std::string &err);
		/// [B1] Save, unless the committed state has an error (FirstError): then the file is left as it was,
		/// the work kept as the draft (DraftPath, written even with autosave off: Restore offers it), and err
		/// is "Not saved: <the first error>". A valid state saves as Save does, byte for byte
		bool SaveChecked (std::string &err);
		/// [B1] The committed state's first error, as SaveChecked finds it ("" none)
		std::string Problem () const;
		/// [B1] The work kept as the draft (written even with autosave off; nothing when it is the file's)
		void KeepDraft () { WriteDraft (); }
		/// The canonical text of the committed state
		const std::string &Text () const { return current; }
		/// The folder (Vessels/<Class>)
		std::string Dir () const;

		// [impl17] autosave: each change of the committed state (an edit, an undo, a redo, a
		// restore) writes its text to a draft beside the file (DraftPath: <folder>/draft.def) -
		// a temporary file, then renamed over it, so a crash leaves the old draft or the new,
		// never a part. Back at the saved text the draft is removed. The file itself is only
		// written by Save (which removes the draft). Off until the hangar turns it on; never
		// for an example ship.
		bool autosave = false;
		std::string DraftPath () const;
		/// A draft newer than the file and differing from it: its text and when it was written
		/// (false: none - an older or equal draft is not one)
		bool FindDraft (std::string &text, std::time_t &when) const;
		/// The draft's text taken as one edit (Undo goes back to the file's); false: err says why
		bool Restore (const std::string &text, std::string &err);
		/// Remove the draft (Discard; Save does it)
		void RemoveDraft () const;

	private:
		std::string current, saved;
		std::vector<std::string> undo, redo;
		void Set (const std::string &text);
		void Autosave ();
		void WriteDraft (); // [B1] (the draft written: Autosave's, whatever autosave is)
	};

	// ---- figures ---------------------------------------------------------

	struct Figures {
		double dry = 0, fuel = 0, full = 0;      // [kg]
		Vec3 cg{};                               // design frame
		double dv = 0;                           // main engines, vacuum, full tanks [m/s]
		double twrMain = 0, twrHover = 0;        // on Earth (sea-level thrust) with full tanks
		bool hasMain = false, hasHover = false;
		bool hasCot = false;                     // the main engines' centre of thrust
		Vec3 cot{}, cotDir{};
		double cotOffset = 0;                    // the thrust line's distance from the CG [m]
		bool hasCol = false;                     // the wings' centre of lift (vertical airfoils, by area)
		Vec3 col{};
		double colMargin = 0;                    // CG minus CoL along z [m] (> 0: the lift acts behind the CG: stable)
		double colChord = 0;                     // their mean chord [m]
		// [r19] (task 8.2) the speeds read-out (partsaero::AirSpeeds: sea level, from the airfoils' curves;
		// landing at the empty mass, take-off and stall at the full mass); hasSpeeds false: "n/a"
		bool hasSpeeds = false;
		double vStall = 0, vTakeoff = 0, vLanding = 0; // [m/s]
		// [r19] (accfix C, M2) VR's two halves: the wing's (vTakeoffLift: AirSpeeds) and the elevators' (vRotate: partsaero::
		// RotateSpeed - 0 nothing to raise, ROTATE_NEVER they cannot); vTakeoff, the VR shown, the higher (ROTATE_NEVER: never)
		double vTakeoffLift = 0, vRotate = 0;          // [m/s]
	};
	/// [m0] autoInertia: the solids of "inertia": "auto" parts (as the runtime's,
	/// GenericParts; none: those parts count as point masses at their origins).
	/// Elements given in a part's frame are placed first (vdef::Resolved).
	/// [r19] (task 8.2 fix 1) speeds: work out the speeds read-out too (RunChecks does not use it)
	Figures ComputeFigures (const vdef::VesselDef &def, const vdef::AutoInertia &autoInertia = nullptr, bool speeds = true);

	// ---- checks ----------------------------------------------------------

	struct Check {
		enum Level { ERROR, WARNING, TIP } level;
		std::string text, path;
		std::string fix;        // [guided] a "Fix it" the editor can do ("" none): ApplyFix
		std::string guided;     // [impl13] the Guided level's words: what the player sees ("" the text)
		bool dev = false;       // [impl13] about the file, not the ship as flown: the Full level's only
	};
	/// [impl13] How fast the ship turns, tanks full: a quarter turn from rest about pitch,
	/// yaw and roll [s] (0: nothing turns it) - by its attitude thrusters (RCS), and by its
	/// main engines' gimbals while they burn (pitch and yaw)
	struct Authority { double rcs[3] = { 0, 0, 0 }, gimbal[3] = { 0, 0, 0 }; };
	Authority ComputeAuthority (const vdef::VesselDef &def, const vdef::AutoInertia &autoInertia = nullptr);
	/// [impl13] On a launch pad the stand holds the ship until Space runs its first step: true when
	/// that step drops nothing (it releases the stand, ignites, or there is no sequence); its label
	bool PadFirstStepOk (const vdef::VesselDef &def, std::string *firstLabel = nullptr);
	/// [impl16] The step that releases the launch stand ({"release": "stand"}): until it runs the stand
	/// holds the ship (StandHold.h). -1: none (then the first step lets go; no sequence: Space)
	int PadReleaseStep (const vdef::VesselDef &def);
	/// The definition's validation and the editor's own checks, errors first
	std::vector<Check> RunChecks (const vdef::VesselDef &def, const vdef::AutoInertia &autoInertia = nullptr);

	// ---- edits -----------------------------------------------------------

	/// An id not yet used in the list of that kind: base, base2, base3 ...
	std::string NewId (const vdef::VesselDef &def, Kind kind, const std::string &base);
	/// Fill the twelve RCS groups from the thrusters' directions and places
	/// (torque about the CG; those in main, retro or hover are left out).
	/// Returns how many thrusters were given a group.
	int AutoRcs (vdef::VesselDef &def, const vdef::AutoInertia &autoInertia = nullptr);
	/// The x-mirrored twin's position and direction
	inline Vec3 MirrorX (const Vec3 &v) { return Vec3{ -v[0], v[1], v[2] }; }
	/// The id of a twin: main1 -> main2, left -> right, x -> x_m
	std::string TwinId (const vdef::VesselDef &def, Kind kind, const std::string &id);

	/// A mesh's extent and volume, for a new ship
	struct MeshInfo {
		Vec3 lo{}, hi{};    // bounding box (mesh frame) [m]
		double volume = 0;  // its hulls' volume [m^3]
		size_t triangles = 0;
	};
	/// The density a new ship's empty mass is estimated with [kg/m^3 of hull volume]
	constexpr double DENSITY = 75.0;
	double EstimateMass (const MeshInfo &m);
	/// Touchdown points under a box: a nose point and two mains (wheels), lowest y
	vdef::TouchdownSet GearFromBounds (const Vec3 &lo, const Vec3 &hi, double mass);
	/// A new ship: one part with the mesh (its CG the box's centre, its
	/// inertia a box's), touchdown points under it, a cockpit camera at the
	/// front top, nothing else
	vdef::VesselDef Starter (const std::string &cls, const std::string &title, const std::string &mesh,
		const MeshInfo &m, double mass);

	/// A class name made of letters, digits, '_' and '-' (a folder name)
	bool ValidClassName (const std::string &cls);

} // namespace creator

#endif // !__CREATOR_MODEL_H
