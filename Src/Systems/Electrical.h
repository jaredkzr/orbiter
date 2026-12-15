// Ship systems engine: electrical buses, ties, sources and loads with shedding.
// No breakers, no voltage model: a bus network either carries its loads or sheds them.
#pragma once
#include "Description.h"
#include "Stores.h"
#include <functional>
#include <string>
#include <vector>

namespace osys {

using ControlFn = std::function<double(const std::string&)>;
using LoadGateFn = std::function<double(const std::string&)>; // per load id: 0 off .. 1 full (heater duty)

class Electrical {
public:
	enum class FcState { Off, Starting, On };

	void Init(const Description& d, Stores& stores);
	// One step. Controls are read through `control` (an empty control id means "always on").
	void Step(double dt, const Environment& env, const ControlFn& control);
	// gate: scales each load's power by load id (0 = off; a gated-off load is not "shed")
	void Step(double dt, const Environment& env, const ControlFn& control, const LoadGateFn& gate);

	bool BusPowered(const std::string& bus) const;
	bool LoadPowered(const std::string& load) const;
	double LoadHeat(const std::string& node) const;      // W from powered loads + source waste heat on that node
	double LoadHeat(const std::string& node, const std::function<bool(const std::string&)>& skipLoad) const;
	double BatterySoc(const std::string& id) const;
	double SourceOutput(const std::string& id) const;    // W this step; battery: + discharge, - charge
	double BusDemand(const std::string& bus) const;      // W asked for by switched-on loads
	FcState FuelCellState(const std::string& id) const;  // also for APUs
	double FuelCellElapsed(const std::string& id) const;
	void StartSourcesNow();                               // fuel cells and APUs skip their start time
	std::vector<std::string> ShedLoads() const;           // loads switched on but shed last step
	void SetBatterySoc(const std::string& id, double soc);
	double BatteryEnergy(const std::string& id) const;          // J (exact save state)
	bool SetBatteryEnergy(const std::string& id, double joules);
	void SetFuelCellState(const std::string& id, FcState s, double startElapsed);
	const std::vector<std::string>& BatteryIds() const { return batteryIds; }
	const std::vector<std::string>& GeneratorIds() const { return generatorIds; }

private:
	struct Source { SourceDesc d; int bus; double energyJ = 0; FcState state = FcState::Off; double elapsed = 0; double output = 0; double heat = 0; int store = -1, o2 = -1, h2 = -1; };
	struct Load { LoadDesc d; int bus; bool on = false, powered = false; double power = 0; };
	struct Tie { int a, b; std::string control; };

	int BusIndex(const std::string& id) const;
	const Source* FindSource(const std::string& id) const;
	Source* FindSource(const std::string& id);
	double GeneratorCapacity(const Source& s, double dt) const; // W a fuel cell/APU can give this step
	void Consume(Source& s, double joules);

	Stores* stores = nullptr;
	std::vector<std::string> busIds;
	std::vector<Tie> ties;
	std::vector<Source> sources;
	std::vector<Load> loads;
	std::vector<bool> busPowered;
	std::vector<std::string> batteryIds, generatorIds;
	std::vector<std::pair<std::string, double>> extraHeat; // node -> W (source waste heat)
};

} // namespace osys
