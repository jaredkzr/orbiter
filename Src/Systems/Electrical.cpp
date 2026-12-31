// Ship systems engine: electrical.
#include "Electrical.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace osys {

namespace {
bool On(const ControlFn& control, const std::string& id) { return id.empty() || control(id) != 0; }
bool Pressed(const ControlFn& control, const std::string& id) { return !id.empty() && control(id) != 0; } // (an optional control: none is off)

constexpr double kIdlePower = 0.03;                    // neutron power of a reactor just started
constexpr double kStartDecades = 4.5, kFloor = -6;     // a start climbs from 1e-6 of full power to that
constexpr double kDrumLag = 4;                         // [s] the core's power behind the drums
constexpr double kManualBelow = 60;                    // [s] longer steps run by themselves
constexpr double kCoolTo = 400, kCpHydrogen = 14500;   // [K], [J/kg K]
constexpr double kPropellantTemp = 100, kCoolUse = 0.5; // [K] into the core; the share of the core's excess it takes up
}

void Electrical::Init(const Description& d, Stores& st)
{
	stores = &st;
	busIds.clear(); ties.clear(); sources.clear(); accumulators.clear(); loads.clear(); batteryIds.clear(); generatorIds.clear(); reactorIds.clear();
	for (auto& b : d.buses) busIds.push_back(b.id);
	for (auto& t : d.ties) ties.push_back({BusIndex(t.a), BusIndex(t.b), t.control});
	for (auto& s : d.sources) {
		Source src; src.d = s; src.bus = BusIndex(s.bus);
		if (s.type == SourceType::Battery) { src.energyJ = std::clamp(s.initial, 0.0, 1.0) * s.capacity_Wh * 3600; batteryIds.push_back(s.id); }
		if (s.type == SourceType::FuelCell) { src.o2 = st.FindKind("o2"); src.h2 = st.FindKind("h2"); generatorIds.push_back(s.id); }
		if (s.type == SourceType::Apu) { src.store = st.Find(s.store); generatorIds.push_back(s.id); }
		if (s.type == SourceType::Reactor) {
			reactorIds.push_back(s.id);
			for (auto& n : d.nodes) if (n.id == s.heatNode) src.nodeC = n.capacity;
		}
		sources.push_back(src);
	}
	for (auto& a : d.accumulators) accumulators.push_back({a, BusIndex(a.bus), std::clamp(a.initial, 0.0, 1.0) * a.capacity});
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

// what a panel in the sun, or a plug, gives
static double Given(const SourceDesc& d, const Environment& env)
{
	if (d.type == SourceType::External) return d.maxPower;
	double c = d.normal.dot(env.sunDir);
	if (d.axis.norm() > 0) { const double along = d.axis.dot(env.sunDir); c = env.sunDir.norm() > 0 ? std::sqrt(std::max(0.0, 1 - along * along)) : 0; }
	return d.area * d.efficiency * env.sunFlux * std::max(0.0, c);
}

double Electrical::SourceCapacity(const std::string& id, const Environment& env) const
{
	const Source* s = FindSource(id);
	return s && (s->d.type == SourceType::Solar || s->d.type == SourceType::External) ? Given(s->d, env) : 0;
}

void Electrical::Step(double dt, const Environment& env, const ControlFn& control)
{
	Step(dt, env, control, [](const std::string&) { return 1.0; });
}

void Electrical::Step(double dt, const Environment& env, const ControlFn& control, const LoadGateFn& gate)
{
	Step(dt, env, control, gate, [](const std::string&) { return 0.0; });
}

double Electrical::DecayEnergy(double f, double p0, double top, double t1, double t2)
{
	if (!(t2 > t1) || p0 <= 0 || f <= 0) return 0;
	t1 = std::max(t1, 0.0); top = std::max(top, 0.0);
	auto F = [&](double t) { return std::pow(t, 0.8) - std::pow(t + top, 0.8); }; // ∫ t^-0.2 - (t+T)^-0.2 dt, times 0.8
	return std::max(0.0, f * p0 * (F(t2) - F(t1)) / 0.8);
}

void Electrical::Step(double dt, const Environment& env, const ControlFn& control, const LoadGateFn& gate, const NumFn& nodeTemp)
{
	if (!(dt > 0)) return;

	// 0. reactors: scram, switch, thrust ramp, what each can give this step
	for (auto& s : sources) {
		if (s.d.type != SourceType::Reactor) continue;
		const double T = nodeTemp(s.d.heatNode);
		const bool on = On(control, s.d.control);
		auto stop = [&](RxState to) { if (s.rx == RxState::On) s.since = 0; s.rx = to; s.elapsed = 0; };
		const bool lost = !s.d.lost.empty() && control(s.d.lost) != 0;                             // (broken off with its part: for good)
		const int mode = s.d.mode.empty() ? 1 : (int)std::lround(control(s.d.mode));                // 0 standby, 1 automatic, 2 power, 3 thrust-ready
		const bool inhibited = Pressed(control, s.d.scramInhibit);
		if (s.d.damageTemp > 0 && T > s.d.damageTemp) {                                              // the core wears for good
			const double x = (T - s.d.damageTemp) / 100;
			s.core = std::max(0.0, s.core - dt * x * x / 600);
		}
		if (lost || s.core <= 0) { if (s.rx != RxState::Scrammed) stop(RxState::Scrammed); }
		else if (s.rx == RxState::Scrammed) { if (!on && T < s.d.limitTemp) s.rx = RxState::Off; }   // latched until switched off cool
		else if (s.rx != RxState::Off && (Pressed(control, s.d.scram) || (T >= s.d.scramTemp && !inhibited))) stop(RxState::Scrammed);
		else if (!on) { if (s.rx != RxState::Off) stop(RxState::Off); }
		else if (s.rx == RxState::Off) { s.rx = RxState::Starting; s.elapsed = 0; s.fast = 0; }
		if (s.rx != RxState::On) s.power = kIdlePower;

		// manual drums: the core's power follows them, wanted or not
		s.manual = s.rx == RxState::On && dt <= kManualBelow && Pressed(control, s.d.manual) && !s.d.drums.empty();
		if (s.manual) s.power += (std::clamp(control(s.d.drums), 0.0, 1.0) - s.power) * (1 - std::exp(-dt / kDrumLag));

		double want = 0;
		if (s.rx == RxState::On) { auto it = env.thrustDemand.find(s.d.id); if (it != env.thrustDemand.end() && std::isfinite(it->second)) want = std::clamp(it->second, 0.0, 1.0); }
		if (mode == 0 || mode == 2) want = 0;
		if (s.manual) want = std::min(want, s.power);
		const double ramp = mode == 3 ? s.d.readyRamp : s.d.rampTime;
		if (want > s.thrust) s.thrust = ramp > 0 ? std::min(want, s.thrust + dt / ramp) : want;
		else s.thrust = want;
		s.thrusting = s.thrust > 0.01;

		s.cap = 0;
		if (s.rx == RxState::On) {
			if (s.thrusting) s.cap = s.d.maxPower; // the propellant is the heat sink
			else if (s.manual || inhibited) s.cap = s.d.maxPower; // (no derating: the pilot watches it)
			else if (s.plan >= 0) s.cap = std::min(s.d.maxPower, s.plan);
			else s.cap = s.d.maxPower * std::clamp((s.d.scramTemp - T) / (s.d.scramTemp - s.d.limitTemp), 0.0, 1.0);
			if (s.manual) s.cap = std::min(s.cap, s.power * s.d.maxPower);
			if (mode == 0) s.cap = std::min(s.cap, 0.1 * s.d.maxPower);
		}
		s.extra = s.rx == RxState::On && mode == 3 && !s.thrusting ? s.d.readyHeat : 0;
		// emergency cooling: propellant through the core, until it is cool
		s.coolFlow = 0;
		if (Pressed(control, s.d.cool) && !lost && s.d.coolFlow > 0 && s.nodeC > 0 && T > kCoolTo) {
			const double full = s.d.coolFlow * kCpHydrogen * kCoolUse * (T - kPropellantTemp), room = s.nodeC * (T - kCoolTo) / dt;
			s.coolFlow = s.d.coolFlow * std::min(1.0, room / full);
			s.extra -= std::min(full, room);
		}
	}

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
	for (auto& a : accumulators) a.feed = 0;

	// what each running generator can give this step; generators drawing on the same
	// store share it, so together they never burn more than it holds
	std::vector<double> genCapOf(sources.size(), 0.0);
	for (size_t i = 0; i < sources.size(); i++) {
		const Source& s = sources[i];
		if ((s.d.type == SourceType::FuelCell || s.d.type == SourceType::Apu) && s.state == FcState::On)
			genCapOf[i] = GeneratorCapacity(s, dt);
	}
	auto perJ = [](const Source& s, int store) {
		double r = 0;
		if (s.d.type == SourceType::FuelCell) { if (s.o2 == store) r += s.d.o2PerJ; if (s.h2 == store) r += s.d.h2PerJ; }
		if (s.d.type == SourceType::Apu && s.store == store) r += s.d.fuelPerJ;
		return r;
	};
	for (int st = 0; st < (int)stores->Count(); st++) {
		double draw = 0;
		for (size_t i = 0; i < sources.size(); i++) draw += genCapOf[i] * perJ(sources[i], st) * dt;
		if (draw > stores->Mass(st) && draw > 0) {
			double f = stores->Mass(st) / draw;
			for (size_t i = 0; i < sources.size(); i++) if (perJ(sources[i], st) > 0) genCapOf[i] *= f;
		}
	}
	for (auto& l : loads) {
		double level = std::clamp(gate(l.d.id), 0.0, 1.0);
		l.power = l.d.power * level;
		l.on = l.bus >= 0 && level > 0 && On(control, l.d.control) && On(control, l.d.breaker);
		const double fuse = l.d.fuse.empty() ? kFuseSound : control(l.d.fuse);
		l.blown = l.on && fuse == kFuseBlown;
		l.on = l.on && fuse == kFuseSound;
		l.powered = false;
	}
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
			case SourceType::Solar: case SourceType::External:
				if (On(control, s.d.control))
					solar += Given(s.d, env);
				break;
			case SourceType::FuelCell: case SourceType::Apu:
				if (s.state == FcState::On) { gens.push_back(&s); caps.push_back(genCapOf[&s - &sources[0]]); genCap += caps.back(); }
				break;
			case SourceType::Battery:
				if (On(control, s.d.control)) bats.push_back(&s);
				break;
			case SourceType::Reactor:
				if (s.rx == RxState::On) { gens.push_back(&s); caps.push_back(s.cap); genCap += s.cap; }
				break;
			}
		}
		double supply = solar + genCap;
		// what the batteries can carry for the whole step: rate-limited and energy-limited
		double batAvail = 0, batEnergy = 0;
		for (auto* b : bats) if (b->energyJ > 0) { batAvail += std::min(b->d.maxRate, b->energyJ / dt); batEnergy += b->energyJ; }

		// loads, in shedding order: highest priority number first, later-declared first
		std::vector<Load*> live;
		for (auto& l : loads) if (l.on && inNet(l.bus)) live.push_back(&l);
		std::stable_sort(live.begin(), live.end(), [](const Load* a, const Load* b) { return a->d.priority < b->d.priority; });
		double demand = 0;
		for (auto* l : live) demand += l->power;
		auto shedTo = [&](double limit) {
			while (!live.empty() && demand > limit + 1e-9) { demand -= live.back()->power; live.pop_back(); }
		};

		const size_t liveBefore = live.size();
		shedTo(supply + batAvail);
		const bool shed = live.size() < liveBefore;
		double deficit = std::max(0.0, demand - supply);
		if (deficit <= 0 && shed && batEnergy > 0) {
			// the batteries carry nothing that is left, but loads were shed: they ran on the
			// batteries until those went dry inside the step, and end it dead
			// (only batteries short of energy, not of rate, run dry)
			for (auto* b : bats)
				if (b->energyJ > 0 && b->energyJ / dt < b->d.maxRate) { b->output = b->energyJ / dt; b->energyJ = 0; }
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
		double fromSolar = std::min(solar, toLoads + charge);
		// what the generators have left goes into the accumulators
		double spare = genCap - (toLoads + charge - fromSolar), stored = 0;
		for (auto& a : accumulators) {
			if (!inNet(a.bus) || !On(control, a.d.control)) continue;
			a.feed = std::max(0.0, std::min({a.d.maxRate, (a.d.capacity - a.energyJ) / (a.d.efficiency * dt), spare - stored}));
			a.energyJ = std::min(a.d.capacity, a.energyJ + a.feed * a.d.efficiency * dt);
			stored += a.feed;
		}
		double needGen = toLoads + charge + stored;
		for (auto& s : sources) if (inNet(s.bus) && (s.d.type == SourceType::Solar || s.d.type == SourceType::External) && On(control, s.d.control) && solar > 0)
			s.output = fromSolar * Given(s.d, env) / solar;
		double fromGens = needGen - fromSolar;
		for (size_t g = 0; g < gens.size(); g++) {
			double p = genCap > 0 ? fromGens * caps[g] / genCap : 0;
			gens[g]->output = p;
			double eff = gens[g]->d.efficiency > 0 ? gens[g]->d.efficiency : 1;
			if (gens[g]->d.type == SourceType::Reactor && gens[g]->thrusting)
				gens[g]->heat = gens[g]->d.thrustLeak * gens[g]->thrust * gens[g]->d.maxPower / eff; // the rest leaves with the propellant
			else gens[g]->heat = p * (1 / eff - 1);
			Consume(*gens[g], p * dt);
		}

		bool powered = supply > 0 || std::any_of(bats.begin(), bats.end(), [](Source* b) { return b->energyJ > 0; });
		for (size_t b = 0; b < busIds.size(); b++) if (inNet((int)b)) busPowered[b] = powered;
	}

	// manual drums: the heat made beyond what the converter took
	for (auto& s : sources)
		if (s.manual && !s.thrusting && s.d.efficiency > 0) s.extra += std::max(0.0, (s.power * s.d.maxPower - s.output) / s.d.efficiency);

	// 3. starting generators count up
	for (auto& s : sources) {
		if (s.d.type == SourceType::Reactor || s.state != FcState::Starting) continue;
		s.elapsed += dt;
		if (s.elapsed >= s.d.startTime) s.state = FcState::On;
	}
	// reactors: start clock (needs its bus: drum drives, converter motoring), running time, decay heat
	for (auto& s : sources) {
		if (s.d.type != SourceType::Reactor) continue;
		if (s.rx == RxState::On) {
			s.opTime += dt;
			double thermal = s.output / s.d.efficiency + (s.manual ? std::max(0.0, s.power * s.d.maxPower - s.output) / s.d.efficiency : 0); // power-mode heat only: a burn's own decay heat leaves with the cooldown flow
			s.p0 += (thermal - s.p0) * (1 - std::exp(-dt / 60.0));
			continue;
		}
		s.heat += DecayEnergy(s.d.decayFraction, s.p0, s.opTime, s.since, s.since + dt) / dt;
		s.since += dt;
		if (s.rx == RxState::Starting && s.bus >= 0 && busPowered[s.bus]) {
			if (Pressed(control, s.d.manualStart) && !s.d.drums.empty() && dt <= kManualBelow) {
				// by hand: the drums that hold the power steady open further as it climbs; faster than the limit for 3 s scrams it
				const double done = s.d.startTime > 0 ? s.elapsed / s.d.startTime : 1;
				const double rate = 0.17 * (std::clamp(control(s.d.drums), 0.0, 1.0) - (0.35 + 0.3 * done)); // [decades/s]
				s.fast = rate > 0.08 ? s.fast + dt : 0;
				s.elapsed = std::max(0.0, s.elapsed + rate * dt / kStartDecades * s.d.startTime);
				if (s.fast > 3) { s.rx = RxState::Scrammed; s.elapsed = 0; continue; }
			} else s.elapsed += dt;
			if (s.elapsed >= s.d.startTime) { s.rx = RxState::On; s.elapsed = s.d.startTime; }
		}
	}
}

const Electrical::Accumulator* Electrical::FindAccumulator(const std::string& id) const
{
	for (auto& a : accumulators) if (a.d.id == id) return &a;
	return nullptr;
}

std::vector<std::string> Electrical::AccumulatorIds() const
{
	std::vector<std::string> out;
	for (auto& a : accumulators) out.push_back(a.d.id);
	return out;
}

double Electrical::AccumulatorEnergy(const std::string& id) const { auto* a = FindAccumulator(id); return a ? a->energyJ : 0; }
double Electrical::AccumulatorCapacity(const std::string& id) const { auto* a = FindAccumulator(id); return a ? a->d.capacity : 0; }
double Electrical::AccumulatorFeed(const std::string& id) const { auto* a = FindAccumulator(id); return a ? a->feed : 0; }

bool Electrical::SetAccumulatorEnergy(const std::string& id, double j)
{
	auto* a = const_cast<Accumulator*>(FindAccumulator(id));
	if (!a || !(j >= 0) || j > a->d.capacity) return false;
	a->energyJ = j;
	return true;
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
	for (auto& l : loads) if (l.powered && l.d.heatNode == node) w += l.power;
	for (auto& s : sources) if (s.d.heatNode == node) w += s.heat + s.extra;
	for (auto& c : accumulators) if (c.d.heatNode == node) w += c.feed * (1 - c.d.efficiency);
	return w;
}

double Electrical::LoadHeat(const std::string& node, const std::function<bool(const std::string&)>& skipLoad) const
{
	double w = 0;
	for (auto& l : loads) if (l.powered && l.d.heatNode == node && !skipLoad(l.d.id)) w += l.power;
	for (auto& s : sources) if (s.d.heatNode == node) w += s.heat + s.extra;
	for (auto& c : accumulators) if (c.d.heatNode == node) w += c.feed * (1 - c.d.efficiency);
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
	for (auto& l : loads) if (l.on && l.d.bus == bus) w += l.power;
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
	for (auto& s : sources) {
		if (s.d.type == SourceType::FuelCell || s.d.type == SourceType::Apu) { s.state = FcState::On; s.elapsed = s.d.startTime; }
		// a scram is a heat problem: quick start is not a fix for it
		if (s.d.type == SourceType::Reactor && s.rx != RxState::Scrammed) { s.rx = RxState::On; s.elapsed = s.d.startTime; }
	}
}

Electrical::RxState Electrical::ReactorState(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor ? s->rx : RxState::Off;
}

double Electrical::ReactorElapsed(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor ? s->elapsed : 0;
}

double Electrical::ReactorCapacity(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor ? s->cap : 0;
}

double Electrical::ThrustAvailable(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor ? s->thrust : 0;
}

bool Electrical::ReactorThrusting(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor && s->thrusting;
}

double Electrical::NeutronPower(const std::string& id) const
{
	const Source* s = FindSource(id);
	const double floor = std::pow(10.0, kFloor);
	if (!s || s->d.type != SourceType::Reactor) return floor;
	if (s->rx == RxState::Starting) return std::pow(10.0, kFloor + kStartDecades * (s->d.startTime > 0 ? std::clamp(s->elapsed / s->d.startTime, 0.0, 1.0) : 1));
	if (s->rx == RxState::On) return s->manual ? std::clamp(s->power, floor, 1.0) : std::clamp(std::max({kIdlePower, s->output / std::max(s->d.maxPower, 1.0), s->thrust}), floor, 1.0);
	return s->opTime > 0 ? std::max(floor, kIdlePower * std::exp(-s->since / 80)) : floor; // (the delayed neutrons' 80 s)
}

double Electrical::CoreCondition(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor ? s->core : 1;
}

double Electrical::CoolFlow(const std::string& id) const
{
	const Source* s = FindSource(id);
	return s && s->d.type == SourceType::Reactor ? s->coolFlow : 0;
}

double Electrical::ReactorWaste(const std::string& node) const
{
	double w = 0;
	for (auto& s : sources)
		if (s.d.type == SourceType::Reactor && s.rx == RxState::On && !s.thrusting && s.d.heatNode == node) w += s.heat;
	return w;
}

void Electrical::SetReactorPlan(const std::string& id, double watts)
{
	Source* s = FindSource(id);
	if (s && s->d.type == SourceType::Reactor) s->plan = std::isfinite(watts) ? watts : -1;
}

bool Electrical::GetReactor(const std::string& id, RxSave& out) const
{
	const Source* s = FindSource(id);
	if (!s || s->d.type != SourceType::Reactor) return false;
	out = {(int)s->rx, s->elapsed, s->p0, s->opTime, s->since, s->thrust, s->power, s->core};
	return true;
}

bool Electrical::SetReactor(const std::string& id, const RxSave& in)
{
	Source* s = FindSource(id);
	if (!s || s->d.type != SourceType::Reactor) return false;
	for (double v : {in.elapsed, in.p0, in.opTime, in.since, in.thrust, in.power, in.core}) if (!std::isfinite(v) || v < 0) return false;
	if (in.state < 0 || in.state > 3 || in.thrust > 1 || in.power > 1 || in.core > 1) return false;
	s->rx = (RxState)in.state; s->elapsed = in.elapsed; s->p0 = in.p0; s->opTime = in.opTime; s->since = in.since; s->thrust = in.thrust; s->power = in.power; s->core = in.core;
	s->thrusting = s->thrust > 0.01;
	return true;
}

std::vector<std::string> Electrical::BlownLoads() const
{
	std::vector<std::string> out;
	for (auto& l : loads) if (l.blown) out.push_back(l.d.id);
	return out;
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
