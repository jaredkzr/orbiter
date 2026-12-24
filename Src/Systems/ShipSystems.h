// Ship systems engine: one ship's systems. Owns the subsystems, steps them in
// order, takes control changes (logged as events for replay) and saves state.
#pragma once
#include "Alerts.h"
#include "Cabin.h"
#include "Description.h"
#include "Electrical.h"
#include "Stores.h"
#include "Thermal.h"
#include <string>
#include <vector>

namespace osys {

struct ControlEvent { double simt; std::string id; double value; }; // id "@preset:<name>" = a preset

class ShipSystems {
public:
	bool Load(const Description& d, std::string& error);
	// order: electrical -> thermal (heat from loads, sources, crew) -> cabin -> alerts
	void Step(double simt, double dt, const Environment& env);

	// Clamps to the control's range (positions round). Logs an event when the value changes.
	// False for an unknown id, or while the crew is incapacitated.
	bool SetControl(const std::string& id, double value, double simt);
	double Control(const std::string& id) const;
	bool HasControl(const std::string& id) const;
	// Sets the preset's controls; "running" also starts generators at once (quick start).
	// Never changes stores, temperatures, gas or crew. Logged as one "@preset:<name>" event.
	bool ApplyPreset(const std::string& name, double simt);
	bool ApplyEvent(const ControlEvent& e);   // replay: a preset event or a control change
	std::vector<ControlEvent> TakeEvents();

	void SetFailuresEnabled(bool on) { failures = on; }
	bool FailuresEnabled() const { return failures; }
	double TotalStoreMass() const { return stores.TotalMass(); }

	// "SYS CTRL <id> <v>", "SYS STORE <id> <kg>", "SYS BAT <id> <J>", "SYS FC <id> <state> <elapsed>",
	// "SYS RX <id> <state 0..3> <elapsed> <p0> <opTime> <since> <thrust> [<power> <core>]",
	// "SYS NODE <id> <K>", "SYS HEATER <load> <duty 0..1>", "SYS GAS <vol> <nO2> <nCO2> <nInert> <T>",
	// "SYS SMOKE <vol> <density>" (if there is any),
	// "SYS CREW <count> <status> <impairT> <incapT> <clearT>"
	std::vector<std::string> SaveLines() const;
	bool ParseLine(const std::string& line); // false, and no change, for anything it does not recognise

	// Seconds until the reactor's core reaches its derate temperature at the rate it warms now; < 0: not warming.
	double TimeToLimit(const std::string& reactor) const;

	Electrical& Elec() { return elec; }             const Electrical& Elec() const { return elec; }
	Thermal& Therm() { return therm; }              const Thermal& Therm() const { return therm; }
	Cabin& Air() { return cabin; }                  const Cabin& Air() const { return cabin; }
	Alerts& Warn() { return alerts; }               const Alerts& Warn() const { return alerts; }
	Stores& Store() { return stores; }              const Stores& Store() const { return stores; }
	const Description& Desc() const { return desc; }

private:
	int ControlIndex(const std::string& id) const;
	double Clamp(int i, double v) const;
	bool Set(int i, double v, double simt, bool log);
	void PlanReactors(double dt, const Environment& env, const Thermal::NumFn& baseHeat, const Thermal::NumFn& control);

	Description desc;
	std::vector<double> controls;
	Stores stores;
	Electrical elec;
	Thermal therm;
	Cabin cabin;
	Alerts alerts;
	std::vector<ControlEvent> events;
	std::map<std::string, double> coreRate;   // K/s, smoothed over 20 s, by reactor
	bool failures = false;
};

} // namespace osys
