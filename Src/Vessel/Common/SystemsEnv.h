// Ship systems host helpers that need no Orbiter: what a step's environment
// averages to at time warp, and how engine throttles map to reactor demand.
#pragma once

namespace sysenv {

struct V3 { double x = 0, y = 0, z = 0; };

struct StepSunResult {
	double sunlit = 1;    // fraction of the step in sunlight (cylindrical shadow)
	V3 toPlanet;          // mean unit direction from the ship to the planet's centre (global frame)
	double irScale = 0;   // mean (R / r)²: planet IR and albedo fall off with it
};

// The ship's orbit over [0, dt] from its position r and velocity v relative to
// the planet (any fixed frame), propagated on its osculating Kepler orbit
// (straight line if not bound). sunDir: unit vector from the planet to the sun,
// constant over the step. Samples: max(1, min(256, ceil(dt / 30))) mid-points.
StepSunResult StepSun (const V3 &r, const V3 &v, double mu, double bodyRadius, const V3 &sunDir, double dt);

int SamplesFor (double dt);

// A reactor's thrust demand (0..1) from the throttles of the engines it heats:
// its own main engine's level plus its share of the hover and retro flow, in
// units of one main engine's full flow (flow ∝ thrust at one Isp).
double ThrustDemand (double mainLevel, double mainThrust, double hoverLevel, double hoverThrust,
	double retroLevel, double retroThrust, double share);

} // namespace sysenv
