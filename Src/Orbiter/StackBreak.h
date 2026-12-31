// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Docked stacks and attached payloads in a destructive impact (damage
// model on): a stack (SuperVessel) is a tree of vessels joined by docks;
// the impulses of a step's contacts (ground, vessels, bases) or the water's
// forces load each dock with what it must pass on to the vessels beyond
// it. A dock loaded beyond its strength fails: the stack does not take the
// step's response, comes apart at the failed docks after the update, and
// each piece meets the impact on its own in the next step, where the
// vessel's own damage model (Vessel::UpdateStructuralLoads) takes it.
// A stack hitting the ground in a long step (time acceleration) faster
// than the crash speed comes apart and each piece is destroyed there.
//
// Attached children: a destroyed parent lets its children go (keeping the
// motion they had before the step's contacts; destroyed with it in a long
// step's or a relativistic impact); a child whose attachment is loaded
// beyond its strength is torn loose.
//
// Only impacts load docks: thrust, air and gravity don't (staging, launch).
// A dock's strength: SAFETY x g0 x LOADFACTOR x the mass beyond it (away
// from the stack's heaviest vessel), as a structural joint; a landing on
// the gear alone: at least SAFETY x g0 x LANDING_LF x either side's mass
// (a landing the gear is made for never tears a dock); varied by up to
// STRENGTH_SPREAD. A stack striking the ground faster than
// STACK_CRASH_SPEED other than on its gear comes apart at every dock.
// =======================================================================

#ifndef __STACKBREAK_H
#define __STACKBREAK_H

#include "Vecmat.h"
#include <vector>
#include <string>

class Vessel;
class SuperVessel;
namespace contact { struct Point; struct Body; }
namespace hydro { struct Model; }

class StackBreak {
public:
	/// The contacts of a step on stack sv (body index in pts): its docks'
	/// loads; failed docks are queued and sv->breaking set
	static void ContactLoads (SuperVessel *sv, const std::vector<contact::Point> &pts, int index, double h,
		const std::vector<contact::Body> *pre);

	/// The water's forces of a step on stack sv: partF per component (stack
	/// frame), T the torque about the centre of gravity (Orbiter's sense,
	/// stack frame), entry the closing speed (the loads' low-pass)
	static void WaterLoads (SuperVessel *sv, const std::vector<Vector> &partF, const Vector &T, double entry, double h);

	/// A long step's impact of stack sv faster than the crash speed: all its
	/// docks fail and every piece is destroyed (reason)
	static void Impact (SuperVessel *sv, const char *reason);

	/// Vessel v is being destroyed: its attached children are let go (now,
	/// after the update: keeping the motion they had before the step's
	/// contacts; during the update - a long step's or a relativistic impact -
	/// after it, destroyed with it)
	static void ParentDestroyed (Vessel *v, const char *reason);

	/// The loads of v's attached children: v accelerating at a (vessel frame,
	/// at its centre of gravity, without gravity), turning at w with angular
	/// acceleration alpha; overloaded ones are torn loose
	/// \return true if one struck by another body was torn loose: the forces on the vessel have changed
	static bool AttachmentLoads (Vessel *v, const Vector &a, const Vector &alpha, const Vector &w);

	/// The water model of stack sv (its components' posed hulls about its
	/// centre of gravity; cell and panel parts: the components)
	static const hydro::Model *WaterModel (const SuperVessel *sv);

	/// What was queued in the step: done after the update (PlanetarySystem::FinaliseUpdate)
	static void Execute ();

	/// Vessel v is deleted: nothing queued for it
	static void Forget (const Vessel *v);

	/// [N] strength of a dock carrying msub (the vessels beyond it, away from
	/// the stack's heaviest) against mrest (spread: the dock's variation,
	/// about 1; landing: only the landing gear touched - either side
	/// decelerated at the design landing load is carried too)
	static double DockStrength (double msub, double mrest, double spread = 1.0, bool landing = false);

	/// [m/s] a stack striking the ground (or what is fixed to it) faster than
	/// this, other than on its landing gear, comes apart at every dock: a
	/// crash, which each piece meets on its own
	static constexpr double STACK_CRASH_SPEED = 10.0;

private:
	struct Dock { Vessel *v; int port; };
	struct Doomed { Vessel *v; std::string reason; };
	struct Parent { Vessel *v; std::string reason; };
	static std::vector<Dock> docks;      // docks to release
	static std::vector<Doomed> doomed;   // pieces to destroy once free
	static std::vector<Parent> parents;  // destroyed in the update: their children to destroy
	static void Fail (SuperVessel *sv, const std::vector<int> &sub, const char *what, double over);
	static void ReleaseChildren (Vessel *v, bool destroy, const char *reason, const Vector &dv);
};

#endif // !__STACKBREAK_H
