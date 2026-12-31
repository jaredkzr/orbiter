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
	coreRate.clear();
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
	// 0. regulated loops set their bypass valves (heaters at their current duty, as last step)
	therm.PlanLoops(dt, env,
		[&](const std::string& node) { return elec.LoadHeat(node) + cabin.FireHeat(node) + (node == crewNode ? cabin.CrewHeat() : 0.0); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); });
	// 1. heaters plan their duty from everything else's heat (last step's loads, crew)
	therm.PlanHeaters(dt, env,
		[&](const std::string& node) { return elec.LoadHeat(node, isHeater) + cabin.FireHeat(node) + (node == crewNode ? cabin.CrewHeat() : 0.0); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); },
		[&](const std::string& load) {
			for (auto& l : desc.loads) if (l.id == load) return (l.control.empty() || control(l.control) != 0) && (l.breaker.empty() || control(l.breaker) != 0) && (l.fuse.empty() || control(l.fuse) == kFuseSound);
			return false;
		});
	// 2. reactors: at long steps, the electric output whose waste heat ends the step on the derate line
	PlanReactors(dt, env,
		[&](const std::string& node) { return elec.LoadHeat(node) - elec.ReactorWaste(node) + cabin.FireHeat(node) + (node == crewNode ? cabin.CrewHeat() : 0.0); },
		control);
	// 3. power: a heater's load draws its planned duty; every other load runs full
	elec.Step(dt, env, control, [&](const std::string& load) { return isHeater(load) ? therm.HeaterDuty(load) : 1.0; },
		[&](const std::string& node) { return therm.Temp(node); });

	std::map<std::string, double> before;
	for (auto& s : desc.sources) if (s.type == SourceType::Reactor) before[s.id] = therm.Temp(s.heatNode);
	therm.Step(dt, env,
		[&](const std::string& node) { return elec.LoadHeat(node) + cabin.FireHeat(node) + (node == crewNode ? cabin.CrewHeat() : 0.0); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); });

	for (auto& s : desc.sources) if (s.type == SourceType::Reactor) {
		double& r = coreRate[s.id];
		r += ((therm.Temp(s.heatNode) - before[s.id]) / dt - r) * (1 - std::exp(-dt / 20));
	}

	cabin.Step(dt, env,
		[&](const std::string& node) { return therm.Temp(node); },
		control,
		[&](const std::string& load) { return elec.LoadPowered(load); });

	AlertInputs in;
	if (!desc.crew.volume.empty()) {
		in.hasCrewVolume = true;
		in.suited = !desc.crew.suits.empty() && control(desc.crew.suits) != 0;
		in.pO2 = cabin.PO2(desc.crew.volume); in.pCO2 = cabin.PCO2(desc.crew.volume);
		in.pressure = cabin.Pressure(desc.crew.volume);
		in.masked = !desc.crew.masks.empty() && control(desc.crew.masks) != 0;
		in.smoke = cabin.Smoke(desc.crew.volume);
		for (auto& v : desc.volumes) if (v.id == desc.crew.volume) in.cabinTemp = therm.Temp(v.node);
	}
	for (auto& b : desc.buses) in.buses.push_back({b.id, elec.BusPowered(b.id), elec.BusDemand(b.id) > 0});
	for (auto& id : elec.BatteryIds()) in.batteries.push_back({id, elec.BatterySoc(id)});
	in.shedLoads = elec.ShedLoads();
	in.blownLoads = elec.BlownLoads();
	for (auto& a : desc.alarms) if (control(a.control) != 0) in.alarms.push_back({a.id, a.warning ? AlertLevel::Warning : AlertLevel::Caution, a.text});
	int o2 = stores.FindKind("o2"), h2 = stores.FindKind("h2"), n2 = stores.FindKind("n2");
	if (n2 >= 0 && stores.Capacity(n2) > 0) in.n2Fraction = stores.Mass(n2) / stores.Capacity(n2);
	if (o2 >= 0 && stores.Capacity(o2) > 0) in.o2Fraction = stores.Mass(o2) / stores.Capacity(o2);
	if (h2 >= 0 && stores.Capacity(h2) > 0) in.h2Fraction = stores.Mass(h2) / stores.Capacity(h2);
	for (auto& n : desc.nodes) if (n.maxTemp > 0) in.nodes.push_back({n.id, therm.Temp(n.id), n.maxTemp});
	bool onBattery = false;
	for (auto& id : elec.BatteryIds()) if (elec.SourceOutput(id) > 1e-6) onBattery = true;
	for (auto& s : desc.sources) {
		if (s.type != SourceType::Reactor) continue;
		auto st = elec.ReactorState(s.id);
		bool hot = st == Electrical::RxState::On && !elec.ReactorThrusting(s.id) && therm.Temp(s.heatNode) > s.limitTemp;
		const bool inhibited = !s.scramInhibit.empty() && control(s.scramInhibit) != 0;
		in.reactors.push_back({s.id, (int)st, hot, onBattery, inhibited, s.damageTemp > 0 && therm.Temp(s.heatNode) > s.damageTemp, elec.CoreCondition(s.id) <= 0});
	}
	alerts.Step(dt, in, failures);
}

double ShipSystems::TimeToLimit(const std::string& reactor) const
{
	auto r = coreRate.find(reactor);
	if (r == coreRate.end() || elec.ReactorState(reactor) != Electrical::RxState::On || r->second < 1e-4) return -1;
	for (auto& s : desc.sources) if (s.id == reactor) return std::max(0.0, (s.limitTemp - therm.Temp(s.heatNode)) / r->second);
	return -1;
}

void ShipSystems::PlanReactors(double dt, const Environment& env, const Thermal::NumFn& baseHeat, const Thermal::NumFn& control)
{
	constexpr double kPlanAbove = 60; // shorter steps derate from the node temperature directly
	std::vector<const SourceDesc*> rx;
	for (auto& s : desc.sources) {
		if (s.type != SourceType::Reactor) continue;
		elec.SetReactorPlan(s.id, -1);
		auto it = env.thrustDemand.find(s.id);
		bool thrust = it != env.thrustDemand.end() && it->second > 0.01;
		if (dt > kPlanAbove && elec.ReactorState(s.id) == Electrical::RxState::On && !thrust) rx.push_back(&s);
	}
	if (rx.empty()) return;
	auto powered = [&](const std::string& load) { return elec.LoadPowered(load); };
	auto trial = [&](const std::vector<double>& P) {
		return therm.Trial(dt, env, [&](const std::string& node) {
			double w = baseHeat(node);
			for (size_t k = 0; k < rx.size(); k++) if (rx[k]->heatNode == node) w += P[k] * (1 / rx[k]->efficiency - 1);
			return w;
		}, control, powered);
	};
	// The end-of-step core temperature T(P) against electric output P, and the derate line
	// P = Pmax (scram - T) / (scram - limit). Trial solves at zero and full output bracket the
	// crossing; T(P) is not linear (radiation), so refine on the segment that holds it.
	const size_t n = rx.size();
	std::vector<double> lo(n, 0.0), hi(n), P(n);
	for (size_t k = 0; k < n; k++) hi[k] = rx[k]->maxPower;
	auto Tlo = trial(lo), Thi = trial(hi);
	std::vector<double> tLo(n), tHi(n);
	for (size_t k = 0; k < n; k++) { int i = therm.NodeIndex(rx[k]->heatNode); tLo[k] = Tlo[i]; tHi[k] = Thi[i]; }
	auto cross = [&](size_t k) {
		const SourceDesc& s = *rx[k];
		double band = s.scramTemp - s.limitTemp, dP = hi[k] - lo[k];
		double slope = dP > 1e-9 ? std::max(0.0, tHi[k] - tLo[k]) / dP : 0;
		double p = s.maxPower * (s.scramTemp - tLo[k] + slope * lo[k]) / (band + s.maxPower * slope);
		return std::clamp(p, lo[k], hi[k]);
	};
	for (int it = 0; it < 3; it++) {
		for (size_t k = 0; k < n; k++) P[k] = cross(k);
		if (it == 2) break;
		auto Tm = trial(P);
		for (size_t k = 0; k < n; k++) {
			const SourceDesc& s = *rx[k];
			double t = Tm[therm.NodeIndex(s.heatNode)];
			double derate = s.maxPower * std::clamp((s.scramTemp - t) / (s.scramTemp - s.limitTemp), 0.0, 1.0);
			if (derate < P[k]) { hi[k] = P[k]; tHi[k] = t; } else { lo[k] = P[k]; tLo[k] = t; }
		}
	}
	for (size_t k = 0; k < n; k++) elec.SetReactorPlan(rx[k]->id, P[k]);
}

std::vector<std::string> ShipSystems::SaveLines() const
{
	std::vector<std::string> out;
	for (size_t i = 0; i < desc.controls.size(); i++) out.push_back("SYS CTRL " + desc.controls[i].id + " " + Num(controls[i]));
	for (size_t i = 0; i < stores.Count(); i++) out.push_back("SYS STORE " + stores.Id((int)i) + " " + Num(stores.Mass((int)i)));
	for (auto& id : elec.BatteryIds()) out.push_back("SYS BAT " + id + " " + Num(elec.BatteryEnergy(id)));
	for (auto& id : elec.AccumulatorIds()) out.push_back("SYS ACC " + id + " " + Num(elec.AccumulatorEnergy(id)));
	for (auto& id : elec.GeneratorIds())
		out.push_back("SYS FC " + id + " " + std::to_string((int)elec.FuelCellState(id)) + " " + Num(elec.FuelCellElapsed(id)));
	for (auto& id : elec.ReactorIds()) {
		Electrical::RxSave r;
		elec.GetReactor(id, r);
		out.push_back("SYS RX " + id + " " + std::to_string(r.state) + " " + Num(r.elapsed) + " " + Num(r.p0) + " " +
			Num(r.opTime) + " " + Num(r.since) + " " + Num(r.thrust) + " " + Num(r.power) + " " + Num(r.core));
	}
	for (auto& id : therm.NodeIds()) out.push_back("SYS NODE " + id + " " + Num(therm.Temp(id)));
	for (auto& l : therm.HeaterLoads()) out.push_back("SYS HEATER " + l + " " + Num(therm.HeaterDuty(l)));
	for (auto& v : cabin.VolumeIds()) {
		double o2, co2, in, T;
		cabin.GetMoles(v, o2, co2, in, T);
		out.push_back("SYS GAS " + v + " " + Num(o2) + " " + Num(co2) + " " + Num(in) + " " + Num(T));
		if (cabin.Smoke(v) > 0) out.push_back("SYS SMOKE " + v + " " + Num(cabin.Smoke(v)));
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
	if (kind == "ACC") return ReadNum(in, v) && AtEnd(in) && elec.SetAccumulatorEnergy(id, v);
	if (kind == "FC") {
		double st, el;
		auto& g = elec.GeneratorIds();
		if (std::find(g.begin(), g.end(), id) == g.end() || !ReadNum(in, st) || !ReadNum(in, el) || !AtEnd(in) || st < 0 || st > 2) return false;
		elec.SetFuelCellState(id, (Electrical::FcState)(int)st, el);
		return true;
	}
	if (kind == "RX") {
		double st;
		Electrical::RxSave r;
		if (!ReadNum(in, st) || !ReadNum(in, r.elapsed) || !ReadNum(in, r.p0) || !ReadNum(in, r.opTime) || !ReadNum(in, r.since) ||
			!ReadNum(in, r.thrust) || st != std::floor(st)) return false;
		in >> std::ws;
		if (!in.eof() && (!ReadNum(in, r.power) || !ReadNum(in, r.core) || !AtEnd(in))) return false; // (older saves end here)
		r.state = (int)st;
		return elec.SetReactor(id, r);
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
	if (kind == "SMOKE") return ReadNum(in, v) && AtEnd(in) && cabin.SetSmoke(id, v);
	if (kind == "GAS") {
		double o2, co2, inert, T;
		if (!ReadNum(in, o2) || !ReadNum(in, co2) || !ReadNum(in, inert) || !ReadNum(in, T) || !AtEnd(in)) return false;
		return cabin.SetMoles(id, o2, co2, inert, T);
	}
	return false;
}

} // namespace osys
