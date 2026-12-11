// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stages] Creator mode, the Stages workbench's model (design 5, section 4;
// M6): a staged ship - the ship's definition and its stack members'
// (Doc/VesselDef.md "Stacks and staging") - seen as one assembly:
// - the pieces (the ship and each member) placed in the ship's design
//   frame by the joints' docks, as Orbiter docks them;
// - the stage groups (the cards and brackets): the ship, each stage along
//   the ship's axis, and the members at the side of a stage, those of one
//   class together ("Boosters x2");
// - the staged burn on paper: the sequence run with every ignited engine
//   at full throttle, each stage's mass flowing from its own tanks, each
//   step taken when its condition comes true (a Stage-key step, or one
//   whose condition cannot be known on paper: when nothing burns any
//   more); delta-v and TWR per group, boosters burning beside a core
//   included;
// - the preview: every piece's parts, tanks and engines merged into one
//   definition, held in the hangar while building (respawned as fast as
//   one vessel);
// - the sequence written from the stack (the build's default);
// - a description of the tree (the same after Save and reopening).
//
// Pure: definitions in, data out (no session; unit tested,
// Tests/Creator.Stages.cpp).
// =======================================================================

#ifndef __CREATOR_STAGEMODEL_H
#define __CREATOR_STAGEMODEL_H

#include "VesselDef.h"
#include "VesselDefStack.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace creator {
namespace stages {

	using vdef::Vec3;
	using vdef::Mat3;

	/// A rigid placement: a point p of a piece's design frame is at t + R p in the ship's
	struct Xform {
		Mat3 R{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
		Vec3 t{};
		Vec3 Apply (const Vec3 &p) const;
		Vec3 Dir (const Vec3 &d) const;
		Xform operator* (const Xform &o) const; // (this after o)
	};
	/// b's design frame in a's, docked at a's dock da and b's dock db (Orbiter's
	/// rule: b's dir against a's, the rot vectors alike)
	Xform DockedFrame (const vdef::Dock &da, const vdef::Dock &db);

	/// The ship or one member
	struct Piece {
		std::string id;                    // "ship" or the member's id
		std::string cls;
		const vdef::VesselDef *def = nullptr; // (nullptr: its definition is missing)
		Xform T;                           // its design frame in the ship's
		bool placed = false;               // (joined to the ship by joints)
		int parent = -1;                   // the piece it is joined to, towards the ship (-1: the ship)
		std::string joint;                 // that joint
		bool axial = true;                 // joined along the ship's axis (a stage), else at the side (a booster)
		int group = -1;
		// as built
		double dry = 0, fuel = 0;          // [kg] (full: dry + fuel)
	};

	/// A stage group: one card, one bracket
	struct Group {
		std::string title;                 // "The ship", "Stage 1", "Boosters"
		std::vector<int> pieces;
		bool ship = false, axial = true;
		int colour = 0;                    // the palette's (0 the ship's)
		int level = 0;                     // the ship 0, then along the axis (stage numbers count from the bottom)
		// the burn on paper
		bool burns = false;                // its engines burn at some time
		bool seaLevel = false;             // it burns at lift-off (sea-level figures)
		double dvVac = 0, dvSl = 0;        // [m/s] the delta-v of the phases it is credited with
		double twr = 0;                    // when it lights (the thrust then burning / the mass then, g)
		double burnTime = 0;               // [s] while its engines burn
		std::vector<int> with;             // other groups burning in its phases
		int leaves = -1;                   // the step that separates it (-1 never)
	};

	/// The sequence run as a burn on paper
	struct Burn {
		struct Phase {
			double t0 = 0, t1 = 0, m0 = 0, m1 = 0;
			double F = 0, Fsl = 0, mdot = 0;     // [N], [N] (sea-level for the lift-off groups), [kg/s]
			std::vector<int> groups;             // burning
			double dvVac = 0, dvSl = 0;
			int credit = -1;                     // the group credited
		};
		std::vector<Phase> phases;
		std::vector<double> stepT;           // when each step runs [s] (-1: never)
		std::vector<std::string> notes;      // what the paper run found (a step that never runs)
		double padMass = 0, twrLiftoff = 0;
		double dvVac = 0, dvSl = 0;          // all together: vacuum; the lift-off groups at sea level
		std::vector<double> dvBySegment;     // [impl13] vacuum delta-v burnt before step k runs ([k]), and after the last ([steps])
	};

	/// [impl16] A step of a ship of one vessel that drops parts (its jettisons): a card on the
	/// Stages page, as a stage's ("Step 2: Drop the boosters")
	struct Drop {
		int step = -1;
		std::string title;                   // the step's name
		std::string what;                    // the parts in words ("4 boosters and 4 side decouplers")
		std::vector<std::string> parts;
		double dry = 0, fuel = 0;            // [kg] what leaves (the propellant its tanks hold when full)
		int colour = 1;
	};

	/// The whole model
	struct Model {
		std::vector<Piece> pieces;           // [0] the ship
		std::vector<Group> groups;           // [0] the ship's
		vdef::stack::Stack stack;
		std::vector<vdef::stack::Step> steps;
		Burn burn;
		std::vector<std::string> problems;   // a member without a definition, a joint's dock missing ...
		std::vector<Drop> drops;             // [impl16] (no stack: the steps that drop parts)
		double g = 9.80665;                  // [m/s^2] for TWR
		bool Staged () const { return !stack.members.empty(); }
		int PieceOf (const std::string &id) const; // (-1 none)
		int GroupOfMember (const std::string &id) const;
	};

	/// Build the model: the ship's definition and its members' (by member id;
	/// a missing one is a problem). g: the TWR's gravity
	Model Build (const vdef::VesselDef &ship, const std::map<std::string, const vdef::VesselDef*> &members, double g = 9.80665);

	/// The preview: one definition with every piece's parts, tanks and main
	/// engines placed in the ship's frame (ids <member>_<id>), standing on the
	/// stack's lowest touchdown set; the stack and the sequence left out (no
	/// members are made). The main group: the engines lit at lift-off.
	/// [r19] (task 6.5) An engine fed from a member's tank ("et/lh2", a crossfeed) burns that tank as
	/// placed ("et_lh2"); a member not placed: let go.
	/// mesh(member, name): the name a member's mesh has from the ship's folder.
	/// stand: a toParent attachment "stand" under the lowest touchdown set
	/// (the launch stand holds it there).
	using MeshNamer = std::function<std::string (const std::string &member, const std::string &mesh)>;
	vdef::VesselDef Preview (const Model &m, const MeshNamer &mesh, bool stand = false);
	/// [r19] (task 6.5) The ship alone, as the hangar holds it when its stack's preview cannot be made: the
	/// stack and the sequence left out (no members are made), an engine fed from a member's tank (a crossfeed,
	/// "et/lh2") let go of it (its feed's next tank, if any), so Orbiter makes it
	vdef::VesselDef ShipAlone (const vdef::VesselDef &ship);
	/// The stand's attachment point of a single definition (no stack): its
	/// lowest touchdown set's middle, pointing out of it
	void AddStandAttachment (vdef::VesselDef &def, const vdef::TouchdownSet *lowest = nullptr);
	/// The touchdown set the assembly stands on (in the ship's frame), from
	/// the pieces' first sets: the lowest along the ship's own "down"
	bool LowestGear (const Model &m, vdef::TouchdownSet &set, int &piece);

	/// The sequence the build suggests (the design's default): the bottom
	/// stage and its boosters ignite; boosters drop when their tank is empty;
	/// each stage separates by the Stage key, the next lights 2 s later
	vdef::json WriteSequence (const Model &m);

	/// The tree as text: groups, pieces (class, joint, push, spin), steps and
	/// their effects - the same after Save and reopening
	std::string Describe (const Model &m);

	/// The model's own checks (TWR at ignition, a step that never runs on
	/// paper, a member never separated ...): level 0 error, 1 warning, 2 tip; path
	struct StageCheck { int level; std::string text, path, fix; }; // ([impl16] fix: a "Fix it" the hangar does)
	std::vector<StageCheck> Checks (const Model &m);

	// ---- the sequence's JSON, as the editor changes it (the ship's extra bag) ----

	/// An effect as written ({"ignite": ["s1", "bl"]}, {"wait": 2}, ...)
	vdef::json EffectJson (const vdef::stack::Effect &e);
	/// A step as written (its effects as a list)
	vdef::json StepJson (const vdef::stack::Step &s, const vdef::json &extra = vdef::json::object());
	/// A one-line summary of a step's effects ("then fire stage 2 (2.0 s)")
	std::string StepSummary (const Model &m, const vdef::stack::Step &s);
	/// A step's effect in words ("Separate sep1 (stage 1 leaves)")
	std::string EffectText (const Model &m, const vdef::stack::Effect &e);
	/// A group's colour (Group::colour) as sRGB 0xRRGGBB: the ship cyan, then amber,
	/// green, violet, rose, yellow (repeating) - the cards', brackets' and strip's
	unsigned ColourRgb (int colour);
	/// A group's name for a member id ("Stage 1", "Boosters"; "the ship")
	std::string NameOf (const Model &m, const std::string &member);

	// ---- [impl13] parts in words, for the jettison picker and the steps' names ----

	/// A part's kind in words, by its kit type ("Booster" for Stock/solid, "Side decoupler",
	/// "Tank" ...; its id for a part not from the kit)
	std::string PartKind (const vdef::VesselDef &d, const std::string &part);
	/// A part by kind and position among the parts of its kind, top to bottom then round the
	/// axis ("Booster 1 of 4", "Tank 2 of 3"; "Engine" when it is the only one)
	std::string PartName (const vdef::VesselDef &d, const std::string &part);
	/// The part and every part hanging from it (away from the root part): what leaves with it
	std::vector<std::string> PartsBelow (const vdef::VesselDef &d, const std::string &part);
	/// The decouplers' quick picks: each decoupler, or a symmetric set of them, with every part
	/// below - (words, the parts): "The 4 side decouplers and their boosters", "Everything below
	/// the decoupler"
	std::vector<std::pair<std::string, std::vector<std::string>>> DropPicks (const vdef::VesselDef &d);
	/// A step's name by what it does ("Drop the boosters", "Separate stage 1", "Fire stage 2",
	/// "Release from the stand"; "New step" when it does nothing yet)
	std::string StepName (const Model &m, const vdef::stack::Step &s);

	// ---- [impl16] the steps written from the decouplers (a ship of kit parts, one vessel) ----

	/// A command part's kind (a pod, a probe core, a cabin): where the ship is flown from
	bool IsCommandKind (const std::string &kind);
	/// The decouplers' quick picks (DropPicks) in the order they leave: the side ones first, then the
	/// stack ones from the bottom up; only those that split the ship (something below them, no
	/// command part among it)
	std::vector<std::pair<std::string, std::vector<std::string>>> DropOrder (const vdef::VesselDef &d);
	/// The sequence the editor writes from the decouplers: "Release from the stand" (Space lets go
	/// of the launch stand on a pad), then a step for each pick of DropOrder, which drops the
	/// decoupler and all below it ([impl18] and, a stack decoupler, 1 s later fires the engines of
	/// the stage above it: UpperEngines). Empty: no decoupler splits the ship
	vdef::json DecouplerSequence (const vdef::VesselDef &d);
	/// After an edit of the parts: the sequence, while it is still the editor's own (none, only a
	/// release step, or what DecouplerSequence wrote for the ship before the edit) and the edit
	/// did not touch it, is written again for the ship as it is now ([impl18] compared by what the
	/// steps do: the editor's own list form of a step is still the editor's). An author's own
	/// sequence: a decoupler that splits the ship only since this edit gets its step, put where
	/// DropOrder has it. True: written
	bool UpdateDecouplerSequence (const vdef::VesselDef &before, vdef::VesselDef &after);
	/// The decouplers that leave in no step, written as steps ([impl18] each put before the first
	/// step dropping a decoupler that leaves after it in DropOrder; a release step first when there
	/// is none). Returns how many steps were added
	int AddMissingDropSteps (vdef::VesselDef &d);
	/// Whether a step releases the launch stand ({"release": "stand"}); its index (-1 none)
	int ReleaseStep (const vdef::VesselDef &d);
	/// Why a decoupler (or a set of them) does not split the ship, in the player's words: nothing
	/// is fixed to it, the command part is on the side that would leave, it is the ship's first
	/// part, no step drops it; a booster fixed to a tank instead of a decoupler. fix: the hangar's
	/// "Fix it" ("reroot": make the command part the ship's first part; "write-steps")
	struct Split { std::string part, text, fix; };
	std::vector<Split> DecouplerProblems (const vdef::VesselDef &d);

	/// [impl16] The parachute's opening on paper: the ship as it comes down (the parts no step
	/// drops; its propellant spent but the attitude store's) slowed from the chute's arming speed
	/// at its arming height by its drag elements as they deploy (their channel: reefed or not).
	/// weak: the parts rated (loadFactor x safety) below twice the peak - a swing under the canopy
	/// loads parts far from the centre more than the ship as a whole
	struct Chute {
		bool has = false;
		double peakG = 0, speed = 0, alt = 0, mass = 0;
		std::vector<std::string> weak;
		double weakRated = 0;                // [g] the lowest rating among them
		std::string text;                    // the check's words ("" nothing to say)
	};
	Chute ChuteOpening (const vdef::VesselDef &d);

	// ---- [impl18] upper-stage engines: lit by the step that drops the stage below them ----

	/// A kit engine part over a stack decoupler: it must not fire until the step that drops what
	/// hangs below (that step's "Fire" lights it; until then the engine is held off at run time)
	struct UpperEngine {
		std::string engine;                  // the engine part
		std::string decoupler;               // the stack decoupler under its stage (its drop uncovers it)
		std::string cover;                   // what is in front of its nozzle: the adapter it is inside, or the part below
		bool inAdapter = false;              // cover is a hollow part (an interstage adapter) the engine is inside
	};
	std::vector<UpperEngine> UpperEngines (const vdef::VesselDef &d);
	/// The first step that drops a part (its jettison names it or a part it hangs from; -1 none)
	int StepDropping (const vdef::VesselDef &d, const std::string &part);
	/// The first step that fires a part's engines ({"ignite": [the part or one of its thrusters]}; -1 none)
	int StepFiring (const vdef::VesselDef &d, const std::string &part);
	/// Upper engines that fire while covered: no step fires them (so they burn from lift-off,
	/// whatever their group's throttle), or one fires them before the step that drops the stage below
	struct CoveredEngine { UpperEngine e; int fires = -1, drops = -1; std::string text; };
	std::vector<CoveredEngine> CoveredEngines (const vdef::VesselDef &d);
	/// "Fix it": each covered engine fired by the step that drops the stage below it (a step written
	/// for that decoupler first if there is none; its earlier fires taken out). Returns how many
	int FireUpperEngines (vdef::VesselDef &d);

	/// [impl18] The first step that drops a decoupler out of the order they can leave in (DropOrder:
	/// side sets first, then bottom up, the command part's last), in words ("" all in order)
	std::string DropStepsOutOfOrder (const vdef::VesselDef &d);
	/// "Fix it": the steps that drop decouplers put in that order (the other steps keep their
	/// places). True: changed
	bool OrderDropSteps (vdef::VesselDef &d);

	/// [impl18] The attitude propellant (RCS) and how long it lasts: what the jets can draw on at
	/// lift-off, its flow turning steadily about one axis (pitch), and a stage that flies on alone
	/// after a step with no attitude propellant of its own (all of it in the command part's store,
	/// which the climb uses up)
	struct Rcs {
		bool has = false;                    // the ship has attitude jets with a store
		double kg = 0, flow = 0, seconds = 0;// [kg] at lift-off; [kg/s] one axis; [s]
		bool upperNone = false;              // a stage flies on with no attitude store of its own
		std::string stage, step;             // that stage's words, the step after which it flies on
		std::string text;                    // the check's words
	};
	Rcs RcsEndurance (const vdef::VesselDef &d);

	/// [impl18] A propellant store in the player's words, by the parts it is in and what it holds:
	/// "Upper tank (hydrogen)", "Booster 1 of 4 (solid)", "4 bottles (RCS)", "Pod (RCS)"; its id for
	/// a store in no part
	std::string TankName (const vdef::VesselDef &d, const std::string &tank);

} // namespace stages
} // namespace creator

#endif // !__CREATOR_STAGEMODEL_H
