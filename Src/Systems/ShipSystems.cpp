// Ship systems engine: ShipSystems.
#include "ShipSystems.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace osys {

namespace {
std::string Num(double v) { char b[40]; std::snprintf(b, sizeof b, "%.17g", v); return b; }

// strict number parse: the whole token, finite
bool ReadNum(std::istringstream& in, double& v)
{
	std::string t;
	if (!(in >> t)) return false;
	char* end = nullptr;
	v = std::strtod(t.c_str(), &end);
	return end && *end == 0 && std::isfinite(v);
}
bool AtEnd(std::istringstream& in) { std::string t; return !(in >> t); }
}

bool ShipSystems::Load(const Description& d, std::string& error)
{
	desc = d;
	controls.clear();
	for (size_t i = 0; i < d.controls.size(); i++) { controls.push_back(0); controls[i] = Clamp((int)i, d.controls[i].initial); }
	stores.Init(d.stores);
	elec.Init(d, stores);
	therm.Init(d);
	cabin.Init(d, stores);
	alerts.Init(d);
	events.clear();
	error.clear();
	return true;
}

int ShipSystems::ControlIndex(const std::string& id) const
{
	for (size_t i = 0; i < desc.controls.size(); i++) if (desc.controls[i].id == id) return (int)i;
	return -1;
}

bool ShipSystems::HasControl(const std::string& id) const { return ControlIndex(id) >= 0; }

double ShipSystems::Control(const std::string& id) const
{
	int i = ControlIndex(id);
	return i >= 0 ? controls[i] : 0;
}

double ShipSystems::Clamp(int i, double v) const
{
	const auto& c = desc.controls[i];
	if (!std::isfinite(v)) v = c.min;
	if (c.positions > 0) v = std::round(v);
	return std::clamp(v, c.min, c.max);
}

bool ShipSystems::Set(int i, double v, double simt, bool log)
{
	double nv = Clamp(i, v);
	if (nv == controls[i]) return true;
	controls[i] = nv;
	if (log) events.push_back({simt, desc.controls[i].id, nv});
	return true;
}

bool ShipSystems::SetControl(const std::string& id, double value, double simt)
{
	int i = ControlIndex(id);
	if (i < 0 || alerts.Crew() == CrewStatus::Incapacitated) return false;
	return Set(i, value, simt, true);
}

bool ShipSystems::ApplyPreset(const std::string& name, double simt)
{
	auto p = desc.presets.find(name);
	if (p == desc.presets.end() || alerts.Crew() == CrewStatus::Incapacitated) return false;
	for (auto& [id, v] : p->second) { int i = ControlIndex(id); if (i >= 0) Set(i, v, simt, false); }
	if (name == "running") elec.StartSourcesNow();
	events.push_back({simt, "@preset:" + name, 0});
	return true;
}

bool ShipSystems::ApplyEvent(const ControlEvent& e)
{
	if (e.id.rfind("@preset:", 0) == 0) return ApplyPreset(e.id.substr(8), e.simt);
	return SetControl(e.id, e.value, e.simt);
}

std::vector<ControlEvent> ShipSystems::TakeEvents()
{
	std::vector<ControlEvent> out;
	out.swap(events);
	return out;
}

void ShipSystems::Step(double simt, double dt, const Environment& env)
{
	(void)simt;
	if (!(dt > 0) || !std::isfinite(dt)) return;

	auto control = [this](const std::string& id) -> double {
		int i = ControlIndex(id);
		return i >= 0 ? controls[i] : 0;
	};
	const std::string& crewNode = cabin.CrewNode();
	auto isHeater = [this](const std::string& load) {
		for (auto& h : desc.heaters) if (h.load == load) return true;
		return false;
	};
	// 1. heaters plan their duty from everything else's heat (last step's loads, crew)
	therm.PlanHeaters(dt, env,
		[&](const std::string& node) { return elec.LoadHeat(node, isHeater) + (node == crewNode ? cabin.CrewHeat() : 0.0); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); },
		[&](const std::string& load) {
			for (auto& l : desc.loads) if (l.id == load) return l.control.empty() || control(l.control) != 0;
			return false;
		});
	// 2. power: a heater's load draws its planned duty; every other load runs full
	elec.Step(dt, env, control, [&](const std::string& load) { return isHeater(load) ? therm.HeaterDuty(load) : 1.0; });

	therm.Step(dt, env,
		[&](const std::string& node) { return elec.LoadHeat(node) + (node == crewNode ? cabin.CrewHeat() : 0.0); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); });

	cabin.Step(dt, env,
		[&](const std::string& node) { return therm.Temp(node); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); });

	AlertInputs in;
	if (!desc.crew.volume.empty()) {
		in.hasCrewVolume = true;
		in.pO2 = cabin.PO2(desc.crew.volume); in.pCO2 = cabin.PCO2(desc.crew.volume);
		in.pressure = cabin.Pressure(desc.crew.volume);
		for (auto& v : desc.volumes) if (v.id == desc.crew.volume) in.cabinTemp = therm.Temp(v.node);
	}
	for (auto& b : desc.buses) in.buses.push_back({b.id, elec.BusPowered(b.id), elec.BusDemand(b.id) > 0});
	for (auto& id : elec.BatteryIds()) in.batteries.push_back({id, elec.BatterySoc(id)});
	in.shedLoads = elec.ShedLoads();
	int o2 = stores.FindKind("o2"), h2 = stores.FindKind("h2");
	if (o2 >= 0 && stores.Capacity(o2) > 0) in.o2Fraction = stores.Mass(o2) / stores.Capacity(o2);
	if (h2 >= 0 && stores.Capacity(h2) > 0) in.h2Fraction = stores.Mass(h2) / stores.Capacity(h2);
	for (auto& n : desc.nodes) if (n.maxTemp > 0) in.nodes.push_back({n.id, therm.Temp(n.id), n.maxTemp});
	alerts.Step(dt, in, failures);
}

std::vector<std::string> ShipSystems::SaveLines() const
{
	std::vector<std::string> out;
	for (size_t i = 0; i < desc.controls.size(); i++) out.push_back("SYS CTRL " + desc.controls[i].id + " " + Num(controls[i]));
	for (size_t i = 0; i < stores.Count(); i++) out.push_back("SYS STORE " + stores.Id((int)i) + " " + Num(stores.Mass((int)i)));
	for (auto& id : elec.BatteryIds()) out.push_back("SYS BAT " + id + " " + Num(elec.BatteryEnergy(id)));
	for (auto& id : elec.GeneratorIds())
		out.push_back("SYS FC " + id + " " + std::to_string((int)elec.FuelCellState(id)) + " " + Num(elec.FuelCellElapsed(id)));
	for (auto& id : therm.NodeIds()) out.push_back("SYS NODE " + id + " " + Num(therm.Temp(id)));
	for (auto& l : therm.HeaterLoads()) out.push_back("SYS HEATER " + l + " " + Num(therm.HeaterDuty(l)));
	for (auto& v : cabin.VolumeIds()) {
		double o2, co2, in, T;
		cabin.GetMoles(v, o2, co2, in, T);
		out.push_back("SYS GAS " + v + " " + Num(o2) + " " + Num(co2) + " " + Num(in) + " " + Num(T));
	}
	out.push_back("SYS CREW " + std::to_string(cabin.CrewCount()) + " " + std::to_string((int)alerts.Crew()) + " " +
		Num(alerts.ImpairTimer()) + " " + Num(alerts.IncapTimer()) + " " + Num(alerts.ClearTimer()));
	return out;
}

bool ShipSystems::ParseLine(const std::string& line)
{
	std::istringstream in(line);
	std::string tag, kind, id;
	if (!(in >> tag >> kind) || tag != "SYS") return false;
	if (kind == "CREW") {
		double count, status, a, b, c;
		if (!ReadNum(in, count) || !ReadNum(in, status) || !ReadNum(in, a) || !ReadNum(in, b) || !ReadNum(in, c) || !AtEnd(in)) return false;
		if (count < 0 || status < 0 || status > 2) return false;
		cabin.SetCrewCount((int)count);
		alerts.SetCrew((CrewStatus)(int)status, a, b, c, status == 2 ? "Crew incapacitated (restored from save)" : "");
		return true;
	}
	if (!(in >> id)) return false;
	double v;
	if (kind == "CTRL") {
		int i = ControlIndex(id);
		if (i < 0 || !ReadNum(in, v) || !AtEnd(in)) return false;
		controls[i] = Clamp(i, v);
		return true;
	}
	if (kind == "STORE") {
		int i = stores.Find(id);
		if (i < 0 || !ReadNum(in, v) || !AtEnd(in) || v < 0) return false;
		stores.SetMass(i, v);
		return true;
	}
	if (kind == "BAT") {
		if (!ReadNum(in, v) || !AtEnd(in)) return false;
		return elec.SetBatteryEnergy(id, v);
	}
	if (kind == "FC") {
		double st, el;
		auto& g = elec.GeneratorIds();
		if (std::find(g.begin(), g.end(), id) == g.end() || !ReadNum(in, st) || !ReadNum(in, el) || !AtEnd(in) || st < 0 || st > 2) return false;
		elec.SetFuelCellState(id, (Electrical::FcState)(int)st, el);
		return true;
	}
	if (kind == "NODE") {
		auto& n = therm.NodeIds();
		if (std::find(n.begin(), n.end(), id) == n.end() || !ReadNum(in, v) || !AtEnd(in)) return false;
		therm.SetTemp(id, v);
		return true;
	}
	if (kind == "HEATER") {
		if (!ReadNum(in, v) || !AtEnd(in)) return false;
		if (v < 0 || v > 1) return false;
		return therm.SetHeaterDuty(id, v);
	}
	if (kind == "GAS") {
		double o2, co2, inert, T;
		if (!ReadNum(in, o2) || !ReadNum(in, co2) || !ReadNum(in, inert) || !ReadNum(in, T) || !AtEnd(in)) return false;
		return cabin.SetMoles(id, o2, co2, inert, T);
	}
	return false;
}

} // namespace osys
