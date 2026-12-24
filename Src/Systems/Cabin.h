// Ship systems engine: cabin atmosphere. Gas volumes hold moles of O2, CO2 and an
// inert fill; the crew breathe; regulators add O2 and inert gas, a scrubber removes CO2;
// leaks and valve links move gas between volumes and the outside.
#pragma once
#include "Description.h"
#include "Stores.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace osys {

class Cabin {
public:
	using NumFn = std::function<double(const std::string&)>;
	using BoolFn = std::function<bool(const std::string&)>;

	void Init(const Description& d, Stores& stores);
	// temp: thermal node temperature [K]; control: control values; loadPowered: regulator/scrubber power.
	void Step(double dt, const Environment& env, const NumFn& temp, const NumFn& control, const BoolFn& loadPowered);
	double PO2(const std::string& vol) const;
	double PCO2(const std::string& vol) const;
	double PInert(const std::string& vol) const;
	double Pressure(const std::string& vol) const;
	double Smoke(const std::string& vol) const;                    // 0 clear .. 1 dense
	bool SetSmoke(const std::string& vol, double density);
	double FireHeat(const std::string& node) const;                // W from what burns, by the last step
	double CrewHeat() const;                 // W, into the crew volume's thermal node
	const std::string& CrewNode() const { return crewNode; }
	int CrewCount() const { return crew; }
	void SetCrewCount(int n) { crew = n < 0 ? 0 : n; }
	// A meal by hand [person days]: out of the store now, and that much less of what the crew eat by themselves. Returns what there was
	double Eat(double personDays);
	double Fed() const { return fed; }       // eaten ahead [person days]
	void SetFed(double personDays) { fed = personDays > 0 && personDays < 1e3 ? personDays : 0; }
	void SetGas(const std::string& vol, double pO2, double pCO2, double pInert); // at the volume's current temperature
	const std::vector<std::string>& VolumeIds() const { return ids; }
	// exact state for save lines
	bool GetMoles(const std::string& vol, double& nO2, double& nCO2, double& nInert, double& T) const;
	bool SetMoles(const std::string& vol, double nO2, double nCO2, double nInert, double T);

	static constexpr double kO2PerPersonDay = 0.84;  // kg (NASA BVAD)
	static constexpr double kCO2PerPersonDay = 1.0;  // kg
	static constexpr double kHeatPerPerson = 100;    // W

private:
	struct Vol { VolumeDesc d; double nO2 = 0, nCO2 = 0, nInert = 0, T = 294, smoke = 0; };   // smoke: density x volume [m³]
	int Index(const std::string& id) const;
	double P(const Vol& v, double n) const { return n * kR * v.T / v.d.volume; }
	void Flow(Vol* a, Vol* b, double area, double dt, const Environment& env); // b == nullptr: outside

	Stores* stores = nullptr;
	Description desc;
	std::vector<std::string> ids;
	std::vector<Vol> vols;
	int crew = 0, crewVol = -1;
	double fed = 0;
	std::map<std::string, double> fireHeat;
	std::string crewNode;
};

} // namespace osys
