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
	bool HeaterWants(const std::string& load) const;   // thermostat with hysteresis
	bool SetHeaterWants(const std::string& load, bool on);
	std::vector<std::string> HeaterLoads() const;
	double AeroFlux(const Environment& env) const;    // stagnation heat flux [W/m²] (Sutton-Graves)
	const std::vector<std::string>& NodeIds() const { return ids; }
	double MaxTemp(const std::string& node) const;    // 0 = no limit

private:
	int Index(const std::string& id) const;
	void SubStep(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered);

	Description desc;
	std::vector<std::string> ids;
	std::vector<double> T;
	std::vector<bool> heaterOn;  // per desc.heaters
};

} // namespace osys
