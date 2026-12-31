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
	enum class RxState { Off, Starting, On, Scrammed };
	using NumFn = std::function<double(const std::string&)>;
	struct RxSave { int state = 0; double elapsed = 0, p0 = 0, opTime = 0, since = 0, thrust = 0, power = 0.03, core = 1; }; // a reactor's whole state

	void Init(const Description& d, Stores& stores);
	// One step. Controls are read through `control` (an empty control id means "always on").
	void Step(double dt, const Environment& env, const ControlFn& control);
	// gate: scales each load's power by load id (0 = off; a gated-off load is not "shed")
	void Step(double dt, const Environment& env, const ControlFn& control, const LoadGateFn& gate);
	// nodeTemp: thermal node temperatures at the start of the step (reactor derate and scram)
	void Step(double dt, const Environment& env, const ControlFn& control, const LoadGateFn& gate, const NumFn& nodeTemp);

	bool BusPowered(const std::string& bus) const;
	bool LoadPowered(const std::string& load) const;
	double LoadHeat(const std::string& node) const;      // W from powered loads + source waste heat on that node
	double LoadHeat(const std::string& node, const std::function<bool(const std::string&)>& skipLoad) const;
	double BatterySoc(const std::string& id) const;
	double SourceOutput(const std::string& id) const;    // W this step; battery: + discharge, - charge
	double SourceCapacity(const std::string& id, const Environment& env) const; // W a solar panel or a plug could give, switched on
	double BusDemand(const std::string& bus) const;      // W asked for by switched-on loads
	FcState FuelCellState(const std::string& id) const;  // also for APUs
	double FuelCellElapsed(const std::string& id) const;
	void StartSourcesNow();                               // fuel cells and APUs skip their start time
	std::vector<std::string> BlownLoads() const;          // loads switched on whose fuse has blown (its control at 0)
	std::vector<std::string> ShedLoads() const;           // loads switched on but shed last step
	void SetBatterySoc(const std::string& id, double soc);
	double BatteryEnergy(const std::string& id) const;          // J (exact save state)
	bool SetBatteryEnergy(const std::string& id, double joules);
	void SetFuelCellState(const std::string& id, FcState s, double startElapsed);
	const std::vector<std::string>& BatteryIds() const { return batteryIds; }
	std::vector<std::string> AccumulatorIds() const;
	double AccumulatorEnergy(const std::string& id) const;      // J
	double AccumulatorCapacity(const std::string& id) const;    // J
	double AccumulatorFeed(const std::string& id) const;        // W taken from its bus last step
	bool SetAccumulatorEnergy(const std::string& id, double joules);   // also what its consumer has left in it
	const std::vector<std::string>& GeneratorIds() const { return generatorIds; }

	// reactors (bimodal: power when idling, hot hydrogen when thrusting)
	RxState ReactorState(const std::string& id) const;
	double ReactorElapsed(const std::string& id) const;   // s into its start-up
	double ReactorCapacity(const std::string& id) const;  // W electric it could give this step
	double ThrustAvailable(const std::string& id) const;  // 0..1 of full engine flow this step
	bool ReactorThrusting(const std::string& id) const;
	double ReactorWaste(const std::string& node) const;   // W of power-mode waste heat on a node last step (online reactors)
	void SetReactorPlan(const std::string& id, double watts); // cap on electric output for the next step; < 0 = none
	bool GetReactor(const std::string& id, RxSave& out) const;
	bool SetReactor(const std::string& id, const RxSave& in);
	const std::vector<std::string>& ReactorIds() const { return reactorIds; }
	// energy [J] of decay heat between t1 and t2 seconds after shutdown (Way-Wigner, exact integral)
	double NeutronPower(const std::string& id) const;     // fraction of full power, 1e-6 .. 1 (a logarithmic needle's)
	double CoreCondition(const std::string& id) const;    // 1 sound .. 0 ruined
	double CoolFlow(const std::string& id) const;         // kg/s of propellant the emergency cooling used last step
	static double DecayEnergy(double fraction, double p0, double opTime, double t1, double t2);

private:
	struct Source {
		SourceDesc d; int bus; double energyJ = 0; FcState state = FcState::Off; double elapsed = 0; double output = 0; double heat = 0; int store = -1, o2 = -1, h2 = -1;
		// reactor: state, power before shutdown (thermal, a 60 s average), time run, time since shutdown, thrust, this step's cap, planned cap
		RxState rx = RxState::Off; double p0 = 0, opTime = 0, since = 0, thrust = 0, cap = 0, plan = -1; bool thrusting = false;
		// neutron power under manual drums (fraction), core condition, extra heat (idle surplus +, emergency cooling -), its flow,
		// how long a manual start has been too fast, the node's heat capacity
		double power = 0.03, core = 1, extra = 0, coolFlow = 0, fast = 0, nodeC = 0; bool manual = false;
	};
	struct Accumulator { AccumulatorDesc d; int bus; double energyJ = 0, feed = 0; };
	struct Load { LoadDesc d; int bus; bool on = false, powered = false, blown = false; double power = 0; };
	struct Tie { int a, b; std::string control; };

	int BusIndex(const std::string& id) const;
	const Accumulator* FindAccumulator(const std::string& id) const;
	const Source* FindSource(const std::string& id) const;
	Source* FindSource(const std::string& id);
	double GeneratorCapacity(const Source& s, double dt) const; // W a fuel cell/APU can give this step
	void Consume(Source& s, double joules);

	Stores* stores = nullptr;
	std::vector<std::string> busIds;
	std::vector<Tie> ties;
	std::vector<Source> sources;
	std::vector<Accumulator> accumulators;
	std::vector<Load> loads;
	std::vector<bool> busPowered;
	std::vector<std::string> batteryIds, generatorIds, reactorIds;
	std::vector<std::pair<std::string, double>> extraHeat; // node -> W (source waste heat)
};

} // namespace osys
