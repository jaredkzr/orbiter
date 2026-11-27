// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stacks] Vessel definitions, design 5 M5: a staged ship's "stack" (the
// vessels docked to it at joints, created with it) and its "sequence"
// (the steps the Stage key runs), the staging effects (ignite, shutdown,
// separate, jettison, wait, release, stage, action) and the stack's
// channels (stack:<member>.<channel>, stage:step). Doc/VesselDef.md,
// "Stacks and staging".
//
// Pure data, as VesselDef.h: no Orbiter dependency (the validator, the
// tool and the unit tests use it as well as the runtime, VesselStack.cpp).
// The "stack" and "sequence" keys stay in the definition's extra bag, as
// written; they are read from there.
// =======================================================================

#ifndef __VESSELDEFSTACK_H
#define __VESSELDEFSTACK_H

#include "VesselDef.h"
#include <string>
#include <vector>

namespace vdef {
namespace stack {

struct Member {
	std::string id;                  // one word, not "ship"
	std::string cls;                 // its class ("Ship/S1": Vessels/Ship/S1/vessel.def)
	bool mirror = false;             // (the editor's; at run time a member is placed by its joint, turned, never mirrored)
};

struct JointEnd {
	std::string member;              // "ship" (this vessel) or a member id
	std::string dock;                // the dock's id in that vessel's definition
};

struct Joint {
	std::string id;
	JointEnd a, b;
	double push = 0.5;               // [m/s] separation speed
	double spin = 0.0;               // [deg/s] the leaving piece turned away
};

struct Stack {
	std::vector<Member> members;
	std::vector<Joint> joints;
	bool Empty () const { return members.empty() && joints.empty(); }
	const Member *FindMember (const std::string &id) const;
	const Joint *FindJoint (const std::string &id) const;
};

// One staging effect (in a step's "do", or an action's)
struct Effect {
	std::string op;                  // ignite | shutdown | separate | jettison | wait | release | stage | action
	std::vector<std::string> targets;// members, groups, joints, docks, parts, attachments, an action; stage: "next"
	double seconds = 0.0;            // wait
	double push = -1.0;              // separate, jettison, release: [m/s] (< 0: the joint's or the default)
	double spin = -1.0;              // separate: [deg/s] (< 0: the joint's)
};

struct Step {
	std::string id, label;
	std::string autoWhen;            // a channel expression: the step runs by itself when it holds (while it is due)
	std::string enabledWhen;         // a channel expression: the Stage key does nothing while it does not hold
	std::vector<Effect> effects;
};

// The ops (nullptr-terminated) and whether a name is one
extern const char *const OPS[];
bool IsOp (const std::string &op);

// The definition's stack and sequence, read from its extra bag (findings:
// type errors, by path). True if the definition has either.
bool Read (const VesselDef &def, Stack &stack, std::vector<Step> &steps, std::vector<Finding> *findings = nullptr);

// One effect from its JSON object ({"ignite": ["s1", "bl"]}, {"wait": 2},
// {"jettison": "petal", "push": 2}); false (err) if it is not one
bool ReadEffect (const json &j, Effect &e, std::string &err);

// An action's effect (ActionEffect) written as a staging effect: the op,
// its value as written (the target holds its JSON text) and push / spin in
// the extra bag. Used by VesselDef.cpp's reader and writer.
const char *ActionOp (const json &j);             // the staging op the object names (nullptr: none)
bool FromAction (const ActionEffect &a, Effect &e, std::string &err);
json ActionValue (const ActionEffect &a);         // the value to write back

// A dock used as a joint ("joint": true): no IDS, never offered for docking
bool IsJointDock (const Dock &d);

// The validator's part: the stack, the sequence, joint docks, the staging
// effects of actions (VesselDef.cpp's Validate calls it)
void Validate (const VesselDef &def, std::vector<Finding> &findings);
// one action effect (path: its element path)
void ValidateActionEffect (const VesselDef &def, const ActionEffect &a, const std::string &path, std::vector<Finding> &findings);

// stack:<member>.<channel> and stage:step: 1 known, 0 not (why), -1 not a
// stack channel (CheckChannel goes on)
int CheckChannel (const VesselDef &def, const std::string &name, std::string &why);

} // namespace stack
} // namespace vdef

#endif // !__VESSELDEFSTACK_H
