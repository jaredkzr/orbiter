// Ship systems engine: a ship's systems as described by its JSON file
// (format in Doc/Systems.md). Plain data; the subsystems read it at Init.
#pragma once
#include "Types.h"
#include <map>
#include <string>
#include <vector>

namespace osys {

struct ControlDesc { std::string id; int positions = 0; double min = 0, max = 1, initial = 0; }; // positions 0 = a dial
struct StoreDesc { std::string id, kind; double capacity = 0, initial = 1; };
struct BusDesc { std::string id; };
struct TieDesc { std::string a, b, control; };

enum class SourceType { Battery, FuelCell, Solar, Apu, Reactor, External };   // External: a plug, maxPower while its control is on
struct SourceDesc {
	std::string id; SourceType type = SourceType::Battery;
	std::string bus, control, heatNode, store;
	std::string lost;                                            // reactor: a control set when the part holding it broke off
	double capacity_Wh = 0, maxRate = 0, initial = 1;           // battery
	double maxPower = 0, o2PerJ = 0, h2PerJ = 0, fuelPerJ = 0;   // fuel cell / APU
	double startTime = 0, efficiency = 0.6;
	double area = 0; Vec3 normal, axis;                          // solar (efficiency shared); axis: turns about it after the sun, `normal` unused
	double limitTemp = 0, scramTemp = 0, rampTime = 5, thrustLeak = 0, decayFraction = 0.0622; // reactor (maxPower electric, efficiency, startTime shared)
	// reactor, all optional: the pilot's controls (ids; none: it runs by itself), and what they do
	std::string mode, scram, manual, drums, manualStart, scramInhibit, cool;
	double readyRamp = 1, readyHeat = 0, damageTemp = 0, coolFlow = 0; // [s], [W], [K] (0: never damaged), [kg/s]
};
// a store of energy for one big consumer (flywheels, a capacitor bank): filled, while its control is on, with what the generators
// can give beyond the loads and the batteries' charge; never from a battery, a panel or a plug, and it feeds no bus. maxRate: [W]
// taken from the bus; what of it is not stored (efficiency) warms heatNode
struct AccumulatorDesc { std::string id, bus, control, heatNode; double capacity = 0, maxRate = 0, efficiency = 1, initial = 0; };   // [J]; initial: 0..1
struct LoadDesc { std::string id, bus, control, breaker, fuse, heatNode; double power = 0; int priority = 1; };

struct SurfaceDesc { double area = 0, absorptivity = 0, emissivity = 0; Vec3 normal; };
struct NodeDesc {
	std::string id; double capacity = 0, initial = 293, maxTemp = 0; // maxTemp 0 = no limit
	std::vector<SurfaceDesc> surfaces; double convectionArea = 0, aeroShare = 0;
};
struct ConductorDesc { std::string a, b; double G = 0; };
struct RadiatorDesc { std::string id, node, control, lost; double area = 0, emissivity = 0.9, absorptivity = 0.2, stowedFactor = 0.1; Vec3 normal; };
// regNode/regControl (optional "regulate"): a bypass valve on the loop's last link (its radiator) holds regNode at
// the control's value + regBand: closed at the set point, open at set + 2 band (warp: the flow that ends the step there)
struct LoopDesc { std::string id; std::vector<std::string> nodes; double G = 0; std::string pumpLoad, regNode, regControl; double regBand = 1; };
struct HeaterDesc { std::string node, load, setControl; double band = 1; };

struct VolumeDesc { std::string id, node; double volume = 0, pO2 = 21000, pCO2 = 40, pInert = 80000; };
struct CrewDesc { std::string volume, suits, masks; int count = 0; };   // suits, masks: the controls that say they wear theirs
struct RegulatorDesc { std::string volume, store, load, inhibit; bool inert = false; double setpoint = 21000, maxFlow = 1e-4; };   // inert: tops up that gas, not O2; shut while the control `inhibit` is on
struct ScrubberDesc { std::string volume, load; double rate = 0, filter = 0; };   // filter: [m³/s] of air cleared of smoke
struct LeakDesc { std::string volume; double area = 0; };
struct LinkDesc { std::string a, b, control; double area = 0; }; // b (or a) may be "outside"
struct FanDesc { std::string a, b, load, control; double rate = 0; };   // ventilation: rate [m³/s] each way, while its load is powered and its way is open (control on, if it has one)
struct FireDesc { std::string volume, control, heatNode; double smoke = 0, o2 = 0, heat = 0; };   // as strong as its control says (0..1): smoke [m³/s of dense smoke], oxygen [kg/s], [W]
struct AlarmDesc { std::string id, control, text; bool warning = false; };   // an alert while its control is on

struct Description {
	std::vector<ControlDesc> controls;
	std::vector<StoreDesc> stores;
	std::vector<BusDesc> buses;
	std::vector<TieDesc> ties;
	std::vector<SourceDesc> sources;
	std::vector<AccumulatorDesc> accumulators;
	std::vector<LoadDesc> loads;
	std::vector<NodeDesc> nodes;
	std::vector<ConductorDesc> conductors;
	std::vector<RadiatorDesc> radiators;
	std::vector<LoopDesc> loops;
	std::vector<HeaterDesc> heaters;
	double noseRadius = 1;
	std::vector<VolumeDesc> volumes;
	CrewDesc crew;
	std::vector<RegulatorDesc> regulators;
	std::vector<ScrubberDesc> scrubbers;
	std::vector<LeakDesc> leaks;
	std::vector<LinkDesc> links;
	std::vector<FanDesc> fans;
	std::vector<FireDesc> fires;
	std::vector<AlarmDesc> alarms;
	std::map<std::string, std::map<std::string, double>> presets;           // name -> control -> value
	std::map<std::string, std::map<std::string, double>> alertOverrides;    // code -> level -> threshold
};

// Parse and validate. On failure returns false and sets error to a message
// naming the item and key (e.g. "loads[0].bus: unknown bus 'nope'"). Never throws.
bool LoadDescription(const std::string& jsonText, Description& out, std::string& error);
bool LoadDescriptionFile(const std::string& path, Description& out, std::string& error);

} // namespace osys
