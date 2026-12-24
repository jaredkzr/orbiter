// Ship systems engine: lumped thermal node network, solved implicitly
// (backward Euler, radiation linearised and iterated) so any time step is stable.
#pragma once
#include "Description.h"
#include <functional>
#include <string>
#include <vector>

namespace osys {

class Thermal {
public:
	using NumFn = std::function<double(const std::string&)>;
	using BoolFn = std::function<bool(const std::string&)>;

	void Init(const Description& d);
	// nodeHeatIn: W into a node (powered loads, source waste heat, crew); control: control values;
	// loadPowered: whether a pump/heater load has power.
	void Step(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered);
	double Temp(const std::string& node) const;
	void SetTemp(const std::string& node, double K);
	// Decide each heater's duty (0..1) for the coming step. Short steps (<= 60 s): an on/off
	// thermostat with hysteresis. Longer steps: the duty that ends the step at the set point
	// (two trial solves), so time warp neither swings the cabin nor raises false alerts.
	// baseHeatIn: W into each node from everything but the heaters; available: the heater's
	// load is switched on.
	void PlanHeaters(double dt, const Environment& env, const NumFn& baseHeatIn, const NumFn& control,
		const BoolFn& loadPowered, const BoolFn& available);
	// Set each regulated loop's bypass valve (LoopDesc::regNode) for the coming step. Short steps (<= 60 s):
	// proportional, closed at the set point and open at set + 2 band. Longer steps: the flow that ends the
	// step at set + band (trial solves). nodeHeatIn: W into each node, heaters included.
	void PlanLoops(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered);
	double LoopFlow(const std::string& loop) const;  // 0..1 of the loop's conductance to its radiator; 1 unregulated
	// the node temperatures after dt with this heat input, without changing the state (trial solve)
	std::vector<double> Trial(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered) const;
	int NodeIndex(const std::string& id) const { return Index(id); }
	double HeaterDuty(const std::string& load) const;
	bool HeaterWants(const std::string& load) const { return HeaterDuty(load) > 0; }
	bool SetHeaterWants(const std::string& load, bool on);
	bool SetHeaterDuty(const std::string& load, double duty);
	std::vector<std::string> HeaterLoads() const;
	double AeroFlux(const Environment& env) const;    // stagnation heat flux [W/m²] (Sutton-Graves)
	const std::vector<std::string>& NodeIds() const { return ids; }
	double MaxTemp(const std::string& node) const;    // 0 = no limit

private:
	int Index(const std::string& id) const;
	// advance temperatures T by dt (sub-stepped), without touching the object's state
	void Advance(std::vector<double>& T, double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered) const;
	void SubStep(std::vector<double>& T, double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered) const;

	Description desc;
	std::vector<std::string> ids;
	std::vector<double> T;
	std::vector<double> heaterDuty;  // per desc.heaters
	std::vector<double> heaterPower; // W, from the heater's load
	std::vector<double> loopFlow;    // per desc.loops: the bypass valve (1 = all through the radiator)
};

} // namespace osys
