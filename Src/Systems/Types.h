// Ship systems engine: basic types shared by every subsystem.
// No Orbiter headers here: the engine builds and runs without the game.
#pragma once
#include <cmath>
#include <map>
#include <string>

namespace osys {

struct Vec3 {
	double x = 0, y = 0, z = 0;
	double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
	double norm() const { return std::sqrt(dot(*this)); }
	Vec3 normalized() const { double n = norm(); return n > 0 ? Vec3{x / n, y / n, z / n} : Vec3{}; }
};

// The world around the ship for one step. Directions are in the ship frame,
// unit length or zero. Fluxes in W/m², pressure Pa, temperature K, density kg/m³.
struct Environment {
	Vec3 sunDir;
	double sunFlux = 0;
	Vec3 planetDir;
	double planetIR = 0;
	double albedoFlux = 0;
	double wallTemp = 0;                     // K, > 0: shut in (a payload bay), walls of this temperature all round
	double atmPressure = 0;
	double atmTemp = 0;
	double atmDensity = 0;
	double atmO2 = 0.21, atmCO2 = 0.0004; // shares of the air outside (the rest inert)
	double airspeed = 0;
	std::map<std::string, double> extraHeat; // W, keyed by thermal node id
	std::map<std::string, double> thrustDemand; // 0..1, keyed by reactor source id: the engines' hot-hydrogen flow asked for
};

constexpr double kSigma = 5.670374e-8;    // Stefan-Boltzmann [W/m²K⁴]
constexpr double kR = 8.314462;           // gas constant [J/mol K]
constexpr double kMolarO2 = 0.031999;     // [kg/mol]
constexpr double kMolarCO2 = 0.04401;
constexpr double kMolarInert = 0.028;
constexpr double kFuseBlown = 0, kFuseSound = 1, kFusePulled = 2; // a fuse's control

} // namespace osys
