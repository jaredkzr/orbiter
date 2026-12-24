// Out of the seat: the DG-V's rooms as solids for a person (Src/Person), its hatches and furniture where they are now,
// and the things in them that can be used. The cockpit (DgvCockpit) gives it keys and pointer and puts the camera at Eye ().
#pragma once
#include "DgvCabin.h"
#include "Mover.h"
#include "Things.h"
#include <memory>
#include <string>

class DeltaGliderV;

class DgvRoam {
public:
	explicit DgvRoam (DeltaGliderV &ship) : ship (ship) {}
	void Enter (const VECTOR3 &eye);                    // out of a seat, to stand (or float) here
	bool Ready () const { return solids != nullptr; }
	const person::Space &Rooms ();                      // the rooms as they are now (also from a seat: made when first asked for)
	VECTOR3 Eye () const;
	void Ask (const person::Vec &way) { wish = way; }   // until the next step (ship's frame, by its length 0..1)
	void Step (double dt);
	void Push (const VECTOR3 &by) { if (mover) mover->Push ({by.x, by.y, by.z}); }
	bool Walks () const { return walks; }              // held to the floor by weight; else it floats

	// what a ray from the eye meets: a thing in reach, or a part of the ship (its point)
	struct Seen { const person::Thing *thing = nullptr; dgvcabin::Part part = dgvcabin::NPART; VECTOR3 at = {0, 0, 0}; double dist = -1; };
	Seen Look (const VECTOR3 &dir) const;
	OBJHANDLE Module () const;                          // the living module aboard, joined to the cabin (null: none)
	bool InWay (dgvcabin::Part p) const;                // a hatch cannot shut: the person is in it

private:
	void Build ();
	void Doors ();                                      // everything that moves, to where it is
	void Offer ();                                      // what can be done with the things now
	DeltaGliderV &ship;
	std::unique_ptr<person::Solids> solids;
	std::unique_ptr<person::Mover> mover;
	person::Things things;
	int body[dgvcabin::NPART] = {}, noseEnd = -1, bayEnd = -1;
	person::Vec wish;
	bool walks = false;
	double load = 0;                                    // [g] felt, downwards through the floor; smoothed
	dgvcabin::Doors doors;
	dgvcabin::Furniture rooms;
	bool module = false;
};
