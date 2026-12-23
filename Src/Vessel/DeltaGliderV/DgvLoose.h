// The small things in the cabin (Src/Person/Loose): what is kept in the rack on the bulkhead, to take, let go and throw,
// and the mascot on its cord. They fly in the ship's frame, against the rooms' solids (DgvRoam); their meshes are put
// where they are each step.
#pragma once
#include "Orbitersdk.h"
#include "DgvLooseMesh.h"
#include "Solids.h"
#include <string>
#include <vector>

class DgvLoose {
public:
	explicit DgvLoose (VESSEL4 &ship);
	void Create ();                                     // the meshes and the torch's light (clbkSetClassCaps)
	void Show (bool on);                                // in the 3D cockpit only
	void Calm ();                                       // looked at anew after a while: nothing keeps its old speed
	// the eye with its directions; own: the pilot's time [s]
	void Step (const person::Space &rooms, const VECTOR3 &eye, const VECTOR3 &right, const VECTOR3 &up, const VECTOR3 &dir, double own, bool lit);

	int Look (const VECTOR3 &eye, const VECTOR3 &dir, double nearer) const;   // the thing a ray meets before that distance (-1: none)
	int Slot (const VECTOR3 &at) const;                 // the place in the rack there (-1: none)
	std::string Words (int i) const;                    // what a click on it does
	std::string SlotWords (int i) const;
	bool Click (int i, const VECTOR3 &dir);             // takes it; the mascot gets a nudge
	void Keep (double aft);                             // what has got out of the rooms (their aft end) is back in the rack
	bool Return (int i);                                // back into the rack
	int Held () const { return held; }
	void Draw (bool on) { drawn = on ? 1e-6 : 0; }      // the arm drawn back to throw, until let go
	void LetGo (const VECTOR3 &dir);                    // out of the hand: as hard as the arm was drawn back
	void PutBack () { if (held >= 0) Return (held); }

	int Find (const char *id) const;                    // "capybara" too
	bool Out (int i) const { return thing[i].out; }
	VECTOR3 At (int i) const { return _V(thing[i].pose.t.x, thing[i].pose.t.y, thing[i].pose.t.z); }
	const char *Name (int i) const;
	int Count () const { return (int)thing.size (); }
	void Save (FILEHANDLE scn) const;                   // "LOOSE <name> <x y z> <its x axis> <its y axis>"
	bool ParseLine (const char *line);
	UINT Rack () const { return rack; }

private:
	bool Toy (int i) const { return i == (int)dgvloose::KIND.size (); }
	void Stow (int i);
	void Put (bool all);
	VESSEL4 &ship;
	std::vector<person::Loose> thing;                   // KIND, then the mascot
	std::vector<person::Pose> put;
	std::vector<UINT> mesh;
	UINT rack = 0, cord = 0;
	int held = -1;
	double drawn = 0;                                   // [s] the arm has been drawn back
	bool shown = false;
	LightEmitter *beam = nullptr;
};
