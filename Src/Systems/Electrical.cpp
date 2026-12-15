// Ship systems engine: electrical.
#include "Electrical.h"
#include <algorithm>
#include <numeric>

namespace osys {

namespace {
bool On(const ControlFn& control, const std::string& id) { return id.empty() || control(id) != 0; }
}

void Electrical::Init(const Description& d, Stores& st)
{
	stores = &st;
	busIds.clear(); ties.clear(); sources.clear(); loads.clear(); batteryIds.clear(); generatorIds.clear();
	for (auto& b : d.buses) busIds.push_back(b.id);
	for (auto& t : d.ties) ties.push_back({BusIndex(t.a), BusIndex(t.b), t.control});
	for (auto& s : d.sources) {
		Source src; src.d = s; src.bus = BusIndex(s.bus);
		if (s.type == SourceType::Battery) { src.energyJ = std::clamp(s.initial, 0.0, 1.0) * s.capacity_Wh * 3600; batteryIds.push_back(s.id); }
		if (s.type == SourceType::FuelCell) { src.o2 = st.FindKind("o2"); src.h2 = st.FindKind("h2"); generatorIds.push_back(s.id); }
		if (s.type == SourceType::Apu) { src.store = st.Find(s.store); generatorIds.push_back(s.id); }
		sources.push_back(src);
	}
	for (auto& l : d.loads) loads.push_back({l, BusIndex(l.bus)});
	busPowered.assign(busIds.size(), false);
}

int Electrical::BusIndex(const std::string& id) const
{
	for (size_t i = 0; i < busIds.size(); i++) if (busIds[i] == id) return (int)i;
	return -1;
}

const Electrical::Source* Electrical::FindSource(const std::string& id) const
{
	for (auto& s : sources) if (s.d.id == id) return &s;
	return nullptr;
}
Electrical::Source* Electrical::FindSource(const std::string& id)
{
	return const_cast<Source*>(static_cast<const Electrical*>(this)->FindSource(id));
}

double Electrical::GeneratorCapacity(const Source& s, double dt) const
{
	double cap = s.d.maxPower;
	if (s.d.type == SourceType::FuelCell) {
		if (s.d.o2PerJ > 0) cap = std::min(cap, stores->Mass(s.o2) / (s.d.o2PerJ * dt));
		if (s.d.h2PerJ > 0) cap = std::min(cap, stores->Mass(s.h2) / (s.d.h2PerJ * dt));
	} else if (s.d.type == SourceType::Apu) {
		if (s.d.fuelPerJ > 0) cap = std::min(cap, stores->Mass(s.store) / (s.d.fuelPerJ * dt));
	}
	return std::max(cap, 0.0);
}

void Electrical::Consume(Source& s, double joules)
{
	auto drain = [&](int store, double kg) {
		stores->Draw(store, kg);
		if (stores->Mass(store) <= 1e-12 * std::max(1.0, stores->Capacity(store))) stores->SetMass(store, 0);
	};
	if (s.d.type == SourceType::FuelCell) {
		drain(s.o2, joules * s.d.o2PerJ);
		drain(s.h2, joules * s.d.h2PerJ);
		if ((s.d.o2PerJ > 0 && stores->Mass(s.o2) <= 0) || (s.d.h2PerJ > 0 && stores->Mass(s.h2) <= 0)) { s.state = FcState::Off; s.elapsed = 0; }
	} else if (s.d.type == SourceType::Apu) {
		drain(s.store, joules * s.d.fuelPerJ);
		if (s.d.fuelPerJ > 0 && stores->Mass(s.store) <= 0) { s.state = FcState::Off; s.elapsed = 0; }
	}
}

void Electrical::Step(double dt, const Environment& env, const ControlFn& control)
{
	if (!(dt > 0)) return;

	// 1. generator states (control off stops at once; on starts if there is something to burn)
	for (auto& s : sources) {
		if (s.d.type != SourceType::FuelCell && s.d.type != SourceType::Apu) continue;
		if (!On(control, s.d.control)) { s.state = FcState::Off; s.elapsed = 0; }
		else if (s.state == FcState::Off && GeneratorCapacity(s, 1.0) > 0) { s.state = FcState::Starting; s.elapsed = 0; }
	}

	// 2. bus networks: union of buses joined by closed ties
	std::vector<int> net(busIds.size());
	std::iota(net.begin(), net.end(), 0);
	auto root = [&](int b) { while (net[b] != b) b = net[b] = net[net[b]]; return b; };
	for (auto& t : ties)
		if (t.a >= 0 && t.b >= 0 && On(control, t.control)) net[root(t.a)] = root(t.b);

	for (auto& s : sources) { s.output = 0; s.heat = 0; }
	for (auto& l : loads) { l.on = l.bus >= 0 && On(control, l.d.control); l.powered = false; }
	busPowered.assign(busIds.size(), false);

	for (size_t n = 0; n < busIds.size(); n++) {
		if (root((int)n) != (int)n) continue;
		auto inNet = [&](int bus) { return bus >= 0 && root(bus) == (int)n; };

		// supply without batteries
		double solar = 0, genCap = 0;
		std::vector<Source*> gens, bats;
		std::vector<double> caps;
		for (auto& s : sources) {
			if (!inNet(s.bus)) continue;
			switch (s.d.type) {
			case SourceType::Solar:
				if (On(control, s.d.control))
					solar += s.d.area * s.d.efficiency * env.sunFlux * std::max(0.0, s.d.normal.dot(env.sunDir));
				break;
			case SourceType::FuelCell: case SourceType::Apu:
				if (s.state == FcState::On) { gens.push_back(&s); caps.push_back(GeneratorCapacity(s, dt)); genCap += caps.back(); }
				break;
			case SourceType::Battery:
				if (On(control, s.d.control)) bats.push_back(&s);
				break;
			}
		}
		double supply = solar + genCap;
		double batRate = 0, batEnergy = 0;
		for (auto* b : bats) if (b->energyJ > 0) { batRate += b->d.maxRate; batEnergy += b->energyJ; }

		// loads, in shedding order: highest priority number first, later-declared first
		std::vector<Load*> live;
		for (auto& l : loads) if (l.on && inNet(l.bus)) live.push_back(&l);
		std::stable_sort(live.begin(), live.end(), [](const Load* a, const Load* b) { return a->d.priority < b->d.priority; });
		double demand = 0;
		for (auto* l : live) demand += l->d.power;
		auto shedTo = [&](double limit) {
			while (!live.empty() && demand > limit + 1e-9) { demand -= live.back()->d.power; live.pop_back(); }
		};

		shedTo(supply + batRate);
		double deficit = std::max(0.0, demand - supply);
		if (deficit * dt > batEnergy) {
			// the batteries run dry inside this step: they give what they hold, then the loads they carried go dead
			for (auto* b : bats) { b->output = b->energyJ / dt; b->energyJ = 0; }
			shedTo(supply);
			deficit = 0;
		} else if (deficit > 0) {
			// share by rate, capped by each battery's energy; refill the remainder
			double left = deficit;
			std::vector<Source*> open;
			for (auto* b : bats) if (b->energyJ > 0) open.push_back(b);
			while (left > 1e-12 && !open.empty()) {
				double rateSum = 0;
				for (auto* b : open) rateSum += b->d.maxRate - b->output;
				if (rateSum <= 0) break;
				std::vector<Source*> next;
				double given = 0;
				for (auto* b : open) {
					double want = left * (b->d.maxRate - b->output) / rateSum;
					double can = std::min(b->d.maxRate - b->output, b->energyJ / dt);
					double g = std::min(want, can);
					b->output += g; b->energyJ -= g * dt; given += g;
					if (b->energyJ > 1e-9 && b->output < b->d.maxRate - 1e-12) next.push_back(b);
				}
				left -= given;
				open.swap(next);
				if (given <= 1e-15) break;
			}
			for (auto* b : bats) if (b->energyJ < 0) b->energyJ = 0;
		}
		for (auto* l : live) l->powered = true;

		// generation: loads first, the surplus charges the batteries
		double toLoads = std::min(demand, supply);
		double surplus = supply - toLoads;
		double charge = 0;
		for (auto* b : bats) {
			if (surplus - charge <= 0) break;
			double room = b->d.capacity_Wh * 3600 - b->energyJ;
			double c = std::min({b->d.maxRate - std::max(0.0, b->output), room / dt, surplus - charge});
			if (c > 0) { b->output -= c; b->energyJ += c * dt; charge += c; }
		}
		double needGen = toLoads + charge;
		double fromSolar = std::min(solar, needGen);
		for (auto& s : sources) if (inNet(s.bus) && s.d.type == SourceType::Solar && On(control, s.d.control) && solar > 0)
			s.output = fromSolar * (s.d.area * s.d.efficiency * env.sunFlux * std::max(0.0, s.d.normal.dot(env.sunDir))) / solar;
		double fromGens = needGen - fromSolar;
		for (size_t g = 0; g < gens.size(); g++) {
			double p = genCap > 0 ? fromGens * caps[g] / genCap : 0;
			gens[g]->output = p;
			double eff = gens[g]->d.efficiency > 0 ? gens[g]->d.efficiency : 1;
			gens[g]->heat = p * (1 / eff - 1);
			Consume(*gens[g], p * dt);
		}

		bool powered = supply > 0 || std::any_of(bats.begin(), bats.end(), [](Source* b) { return b->energyJ > 0; });
		for (size_t b = 0; b < busIds.size(); b++) if (inNet((int)b)) busPowered[b] = powered;
	}

	// 3. starting generators count up
	for (auto& s : sources) {
		if (s.state != FcState::Starting) continue;
		s.elapsed += dt;
		if (s.elapsed >= s.d.startTime) s.state = FcState::On;
	}
}

bool Electrical::BusPowered(const std::string& bus) const
{
	int i = BusIndex(bus);
	return i >= 0 && busPowered[i];
}

bool Electrical::LoadPowered(const std::string& load) const
{
	for (auto& l : loads) if (l.d.id == load) return l.powered;
	return false;
}

double Electrical::LoadHeat(const std::string& node) const
{
	double w = 0;
	for (auto& l : loads) if (l.powered && l.d.heatNode == node) w += l.d.power;
	for (auto& s : sources) if (s.d.heatNode == node) w += s.heat;
	return w;
}

double Electrical::BatterySoc(const std::string& id) const
{
	const Source* s = FindSource(id);
	if (!s || s->d.type != SourceType::Battery || s->d.capacity_Wh <= 0) return 0;
	return s->energyJ / (s->d.capacity_Wh * 3600);
}

double Electrical::SourceOutput(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s ? s->output : 0;
}

double Electrical::BusDemand(const std::string& bus) const
{
	double w = 0;
	for (auto& l : loads) if (l.on && l.d.bus == bus) w += l.d.power;
	return w;
}

Electrical::FcState Electrical::FuelCellState(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s ? s->state : FcState::Off;
}

double Electrical::FuelCellElapsed(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s ? s->elapsed : 0;
}

void Electrical::StartSourcesNow()
{
	for (auto& s : sources)
		if (s.d.type == SourceType::FuelCell || s.d.type == SourceType::Apu) { s.state = FcState::On; s.elapsed = s.d.startTime; }
}

std::vector<std::string> Electrical::ShedLoads() const
{
	std::vector<std::string> out;
	for (auto& l : loads) if (l.on && !l.powered) out.push_back(l.d.id);
	return out;
}

void Electrical::SetBatterySoc(const std::string& id, double soc)
{
	Source* s = FindSource(id);
	if (s && s->d.type == SourceType::Battery) s->energyJ = std::clamp(soc, 0.0, 1.0) * s->d.capacity_Wh * 3600;
}

double Electrical::BatteryEnergy(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Battery ? s->energyJ : 0;
}

bool Electrical::SetBatteryEnergy(const std::string& id, double j)
{
	Source* s = FindSource(id);
	if (!s || s->d.type != SourceType::Battery || j < 0 || j > s->d.capacity_Wh * 3600) return false;
	s->energyJ = j;
	return true;
}

void Electrical::SetFuelCellState(const std::string& id, FcState st, double startElapsed)
{
	Source* s = FindSource(id);
	if (s && (s->d.type == SourceType::FuelCell || s->d.type == SourceType::Apu)) { s->state = st; s->elapsed = std::max(0.0, startElapsed); }
}

} // namespace osys
