// Ship systems engine: cabin atmosphere.
#include "Cabin.h"
#include <algorithm>
#include <cmath>

namespace osys {

namespace {
constexpr double kCd = 0.6;   // orifice discharge coefficient
constexpr double kDay = 86400;
}

void Cabin::Init(const Description& d, Stores& st)
{
	stores = &st;
	desc = d;
	ids.clear(); vols.clear();
	for (auto& v : d.volumes) {
		Vol x; x.d = v; x.T = 294;
		double k = v.volume / (kR * x.T);
		x.nO2 = std::max(0.0, v.pO2) * k; x.nCO2 = std::max(0.0, v.pCO2) * k; x.nInert = std::max(0.0, v.pInert) * k;
		ids.push_back(v.id); vols.push_back(x);
	}
	crew = d.crew.count;
	crewVol = Index(d.crew.volume);
	crewNode = crewVol >= 0 ? vols[crewVol].d.node : std::string();
}

int Cabin::Index(const std::string& id) const
{
	for (size_t i = 0; i < ids.size(); i++) if (ids[i] == id) return (int)i;
	return -1;
}

double Cabin::PO2(const std::string& v) const { int i = Index(v); return i >= 0 ? P(vols[i], vols[i].nO2) : 0; }
double Cabin::PCO2(const std::string& v) const { int i = Index(v); return i >= 0 ? P(vols[i], vols[i].nCO2) : 0; }
double Cabin::PInert(const std::string& v) const { int i = Index(v); return i >= 0 ? P(vols[i], vols[i].nInert) : 0; }
double Cabin::Pressure(const std::string& v) const
{
	int i = Index(v);
	return i >= 0 ? P(vols[i], vols[i].nO2 + vols[i].nCO2 + vols[i].nInert) : 0;
}
double Cabin::Smoke(const std::string& v) const { int i = Index(v); return i >= 0 ? vols[i].smoke / vols[i].d.volume : 0; }
bool Cabin::SetSmoke(const std::string& v, double density)
{
	int i = Index(v);
	if (i < 0 || !(density >= 0) || !std::isfinite(density)) return false;
	vols[i].smoke = density * vols[i].d.volume;
	return true;
}
double Cabin::FireHeat(const std::string& node) const { auto i = fireHeat.find(node); return i == fireHeat.end() ? 0 : i->second; }

bool Cabin::GetMoles(const std::string& v, double& o2, double& co2, double& in, double& T) const
{
	int i = Index(v);
	if (i < 0) return false;
	o2 = vols[i].nO2; co2 = vols[i].nCO2; in = vols[i].nInert; T = vols[i].T;
	return true;
}

bool Cabin::SetMoles(const std::string& v, double o2, double co2, double in, double T)
{
	int i = Index(v);
	if (i < 0 || o2 < 0 || co2 < 0 || in < 0 || !(T > 3)) return false;
	vols[i].nO2 = o2; vols[i].nCO2 = co2; vols[i].nInert = in; vols[i].T = T;
	return true;
}

double Cabin::CrewHeat() const { return crewVol >= 0 ? crew * kHeatPerPerson : 0; }

void Cabin::SetGas(const std::string& v, double pO2, double pCO2, double pInert)
{
	int i = Index(v);
	if (i < 0 || !std::isfinite(pO2) || !std::isfinite(pCO2) || !std::isfinite(pInert)) return;
	double k = vols[i].d.volume / (kR * vols[i].T);
	vols[i].nO2 = std::max(0.0, pO2) * k; vols[i].nCO2 = std::max(0.0, pCO2) * k; vols[i].nInert = std::max(0.0, pInert) * k;
}

// Orifice flow between a and b (or the outside), integrated exactly for a
// first-order approach to equal pressure, so a long step equalises without overshoot.
void Cabin::Flow(Vol* a, Vol* b, double area, double dt, const Environment& env)
{
	if (area <= 0) return;
	const bool vac = env.atmPressure <= 0;
	const double outT = env.atmTemp > 0 ? env.atmTemp : 288;
	double na = a->nO2 + a->nCO2 + a->nInert;
	double pa = P(*a, na);
	double pb = b ? P(*b, b->nO2 + b->nCO2 + b->nInert) : (vac ? 0 : env.atmPressure);
	double dp = pa - pb;
	if (std::fabs(dp) < 1e-9) return;

	// moles that would have to move a -> b for equal pressure
	double ka = kR * a->T / a->d.volume;
	double kb = b ? kR * b->T / b->d.volume : 0;
	double neq = dp / (ka + kb);

	// upstream state sets the flow rate
	const bool fromA = dp > 0;
	double fracO2, fracCO2, molar, rho;
	auto mix = [&](double o2, double co2, double inert, double T, double p) {
		double n = o2 + co2 + inert;
		if (n <= 0) { fracO2 = fracCO2 = 0; molar = kMolarInert; rho = 0; return; }
		fracO2 = o2 / n; fracCO2 = co2 / n;
		molar = fracO2 * kMolarO2 + fracCO2 * kMolarCO2 + (1 - fracO2 - fracCO2) * kMolarInert;
		rho = p * molar / (kR * T);
	};
	if (fromA) mix(a->nO2, a->nCO2, a->nInert, a->T, pa);
	else if (b) mix(b->nO2, b->nCO2, b->nInert, b->T, pb);
	else { fracO2 = env.atmO2; fracCO2 = env.atmCO2; molar = fracO2 * kMolarO2 + fracCO2 * kMolarCO2 + (1 - fracO2 - fracCO2) * kMolarInert; rho = pb * molar / (kR * outT); }
	if (rho <= 0) return;
	double ndot = kCd * area * std::sqrt(2 * rho * std::fabs(dp)) / molar; // mol/s
	double tau = std::fabs(neq) / ndot;
	double moved = neq * (1 - std::exp(-dt / tau)); // signed, a -> b

	double m = std::fabs(moved);
	Vol* from = fromA ? a : b;
	Vol* into = fromA ? b : a;
	if (from && from->smoke > 0) {                         // (smoke goes with the air)
		const double s = from->smoke * std::min(1.0, m / (from->nO2 + from->nCO2 + from->nInert));
		from->smoke -= s;
		if (into) into->smoke += s;
	}
	double dO2 = m * fracO2, dCO2 = m * fracCO2, dIn = m - dO2 - dCO2;
	auto take = [](Vol* v, double o2, double co2, double in) {
		v->nO2 = std::max(0.0, v->nO2 - o2); v->nCO2 = std::max(0.0, v->nCO2 - co2); v->nInert = std::max(0.0, v->nInert - in);
	};
	auto give = [](Vol* v, double o2, double co2, double in) { v->nO2 += o2; v->nCO2 += co2; v->nInert += in; };
	if (fromA) { take(a, dO2, dCO2, dIn); if (b) give(b, dO2, dCO2, dIn); }
	else { if (b) take(b, dO2, dCO2, dIn); give(a, dO2, dCO2, dIn); }
}

double Cabin::Eat(double personDays)
{
	const double got = stores && personDays > 0 ? stores->Draw(stores->FindKind("food"), personDays) : 0;
	fed += got;
	return got;
}

void Cabin::Step(double dt, const Environment& env, const NumFn& temp, const NumFn& control, const BoolFn& loadPowered)
{
	if (!(dt > 0) || vols.empty()) return;

	// gas follows its thermal node's temperature (moles kept: pressure scales with T)
	for (auto& v : vols) {
		double t = temp(v.d.node);
		v.T = (std::isfinite(t) && t > 3) ? t : 294;
	}

	if (crewVol >= 0 && crew > 0) {
		Vol& v = vols[crewVol];
		if (!desc.crew.suits.empty() && control(desc.crew.suits) != 0)          // (in their suits: on the ship's oxygen, what they breathe out stays in them)
			stores->Draw(stores->FindKind("o2"), crew * kO2PerPersonDay / kDay * dt);
		else {
			if (!desc.crew.masks.empty() && control(desc.crew.masks) != 0) stores->Draw(stores->FindKind("o2"), crew * kO2PerPersonDay / kDay * dt);   // (from the ship's oxygen, out into the cabin)
			else v.nO2 = std::max(0.0, v.nO2 - crew * kO2PerPersonDay / kDay * dt / kMolarO2);
			v.nCO2 += crew * kCO2PerPersonDay / kDay * dt / kMolarCO2;
		}
		const double eaten = crew * dt / kDay, ahead = std::min(fed, eaten);
		fed -= ahead;
		if (eaten > ahead) stores->Draw(stores->FindKind("food"), eaten - ahead);
	}
	fireHeat.clear();
	for (auto& f : desc.fires) {                           // (it burns as the oxygen lets it: at a normal share fully, below half of that not at all)
		int i = Index(f.volume);
		const double level = i < 0 ? 0 : std::clamp(control(f.control), 0.0, 1.0) * std::clamp(P(vols[i], vols[i].nO2) / 10500 - 1, 0.0, 1.0);
		if (level <= 0) continue;
		Vol& v = vols[i];
		const double burnt = std::min(v.nO2, level * f.o2 * dt / kMolarO2);
		v.nO2 -= burnt, v.nCO2 += burnt, v.smoke += level * f.smoke * dt;
		if (!f.heatNode.empty()) fireHeat[f.heatNode] += level * f.heat;
	}
	for (auto& r : desc.regulators) {
		int i = Index(r.volume);
		if (i < 0 || !(r.load.empty() || loadPowered(r.load)) || (!r.inhibit.empty() && control(r.inhibit) != 0)) continue;
		Vol& v = vols[i];
		double& gas = r.inert ? v.nInert : v.nO2;
		const double molar = r.inert ? kMolarInert : kMolarO2;
		double needMol = (r.setpoint - P(v, gas)) * v.d.volume / (kR * v.T);
		if (needMol <= 0) continue;
		double kg = std::min(needMol * molar, r.maxFlow * dt);
		kg = stores->Draw(stores->Find(r.store), kg);
		gas += kg / molar;
	}
	for (auto& s : desc.scrubbers) {
		int i = Index(s.volume);
		if (i < 0 || !(s.load.empty() || loadPowered(s.load))) continue;
		Vol& v = vols[i];
		v.nCO2 = std::max(0.0, v.nCO2 - s.rate * dt / kMolarCO2);
		v.smoke *= std::exp(-s.filter * dt / v.d.volume);
	}
	for (auto& l : desc.leaks) {
		int i = Index(l.volume);
		if (i >= 0) Flow(&vols[i], nullptr, l.area, dt, env);
	}
	for (auto& l : desc.links) {
		if (!(l.control.empty() || control(l.control) != 0)) continue;
		int a = l.a == "outside" ? -1 : Index(l.a), b = l.b == "outside" ? -1 : Index(l.b);
		if (a < 0 && b < 0) continue;
		if (a < 0) Flow(&vols[b], nullptr, l.area, dt, env);
		else Flow(&vols[a], b >= 0 ? &vols[b] : nullptr, l.area, dt, env);
	}
	for (auto& v : vols) if (v.smoke < 1e-9 * v.d.volume) v.smoke = 0;   // (far below what a small fire adds in one short step)
	// ventilation: as much air each way, so each gas nears an equal concentration (exact, for long steps)
	for (auto& f : desc.fans) {
		int a = Index(f.a), b = Index(f.b);
		if (a < 0 || b < 0 || !(f.load.empty() || loadPowered(f.load)) || !(f.control.empty() || control(f.control) != 0)) continue;
		const double va = vols[a].d.volume, vb = vols[b].d.volume;
		const double part = (1 - std::exp(-f.rate * (1 / va + 1 / vb) * dt)) * va * vb / (va + vb);
		for (auto n : {&Vol::nO2, &Vol::nCO2, &Vol::nInert, &Vol::smoke}) {
			const double moved = (vols[a].*n / va - vols[b].*n / vb) * part;
			vols[a].*n -= moved; vols[b].*n += moved;
		}
	}
}

} // namespace osys
