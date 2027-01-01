// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The faint tremble of a vessel in the air: separated flow at the stall
// (different on the two wings), the re-entry, the speed of sound, and what
// stands out into a fast flow. A sum of sines of the simulation time under
// slow envelopes, on an entry with single jolts every 2 to 5 s: zero on
// average, the same at any frame rate (but for what a slow one cannot show),
// no energy and no drift of its own.
//
// It moves the vessel as it is drawn, and what sits in it, about its
// physical state (oapiGetVesselRumble), which knows nothing of it: the
// trajectory, the control laws, the contacts and the recordings are as
// without it.
//
// No dependencies on the rest of the core but Vecmat (Tests/Vessel.Rumble.cpp).
// =======================================================================

#ifndef __RUMBLE_H
#define __RUMBLE_H

#include "Vecmat.h"

class Rumble {
public:
	struct Air { // the vessel in the flow
		double mass = 1.0, size = 10.0; // [kg], [m]
		double q = 0.0, mach = 0.0;     // dynamic pressure [Pa], Mach number
		double wing = 0.0;              // wing area [m^2]
		double sep[2] = {0.0, 0.0};     // separated share of the flow, left and right wing
		double device = 0.0;            // the drag of gear, flaps, airbrakes, doors [N]
		double limit = 0.0;             // a flight computer's own warning, short of the stall: a share of a full one's buffet
	};
	struct Motion { // of the point p of the vessel: d + cross (th, p); its axes
		Vector d, th;   // displacement [m], rotation [rad]
		Vector v, thv;  // their rates
		Vector a, tha;  // and accelerations
	};

	/// a vessel's own pattern
	void Seed (unsigned int s) { seed = s; }
	/// a step to time t, dt long; on: free in the air, neither docked nor on the ground; warp: time acceleration
	void Step (const Air &air, bool on, double warp, double t, double dt);
	bool Active () const { return heave[0] + heave[1] + rest + entry + roll[0] + roll[1] > 1e-8; }
	/// at time t (about the last step's end)
	Motion At (double t) const;
	void Stop () { heave[0] = heave[1] = rest = entry = roll[0] = roll[1] = 0.0; }

	/// the share of separated flow of a wing whose coefficients are a callback's: by its angle of attack and aspect ratio
	static double Separated (double aoa, double mach, double aspect);
	/// ... of one with a stall angle of its own: a light buffet from 5 degrees before it (aoa: from zero lift) [rad]
	static double Separated (double aoa, double mach, double stall, double width);

	/// the rotation by |th| about th: p goes to p + cross (th, p) for a small one
	static Matrix Turn (const Vector &th);

private:
	unsigned int seed = 1;
	double fs = 1.0;                    // the ship's frequencies: lower for a larger one
	double frame = 1.0 / 60.0;          // [s] between two pictures
	double arm = 6.0;                   // [m] pitch and yaw against the heave
	double heave[2] = {0.0, 0.0};       // rms by the two wings [m]
	double entry = 0.0;                 // the re-entry: 1 at its peak
	double rest = 0.0;                  // rms by the speed of sound and what stands out [m]
	double roll[2] = {0.0, 0.0};        // wing nibble, rms [rad]
};

#endif // !__RUMBLE_H
