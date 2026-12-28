// Loose things among solids: a pen let go, a toy on a cord. Each is a few balls held stiffly together that fly, tumble,
// bounce, slide and come to rest against a Space. No Orbiter; the frame is the Space's, which may itself speed up and turn
// (Field). Things do not touch each other.
#pragma once
#include "Solids.h"
#include <vector>

namespace person {

// what the frame does to everything in it. With `turn` w a point r fixed outside moves by -(w x r) in the frame
struct Field {
	Vec weight;                // [m/s2] at the pivot: free fall is 0; on the ground (0, -9.81, 0)
	Vec turn, turnRate;        // [rad/s], [rad/s2] of the frame, about the pivot
	Vec pivot;
	double air = 1;            // of the air that slows them: 1 at sea level, 0 in a vacuum
};

struct Ball { Vec at; double r = 0.01; };

struct Loose {
	std::vector<Ball> shape;   // in its own frame, the centre of mass at 0
	double gyr = 0.02;         // [m] radius of gyration
	double bounce = 0.35, rub = 0.45, drag = 0.25;   // drag [1/s] in air
	Pose pose;                 // where it is
	Vec speed, spin;           // [m/s], [rad/s]
	bool out = false;          // false: stowed, not moved
	bool corded = false;       // on a cord from `hook` to its own point `eye`
	Vec hook, eye;
	double cord = 0.1;
	bool held = false;         // goes to `hand`, as far as the solids let it
	Vec hand;
	bool passes = false;       // touches nothing (drawn out of what keeps it)
	bool rests = false;        // came to rest (set by Step)
	double hit = 0;            // [m/s] the hardest knock of the last Step (for a sound)

	double calm = 0;           // (Step's own) [s] nearly still
	double taut = 0;           // [m/s2] what pulls at its cord
	Vec restField;
	Pose calmAt;               // where it was when it last went anywhere
};

void StepLoose (Loose &q, const Space &around, const Field &f, double dt);
Vec FieldAt (const Field &f, const Vec &at, const Vec &speed);   // [m/s2] what something there, moving so, feels

} // namespace person
