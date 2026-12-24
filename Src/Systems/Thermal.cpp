// Ship systems engine: thermal.
#include "Thermal.h"
#include <algorithm>
#include <cmath>

namespace osys {

namespace {
constexpr double kMinT = 3, kMaxT = 5000;
constexpr double kMaxSub = 600;  // accuracy, not stability
constexpr int kIterations = 4;   // re-linearise radiation about the new temperatures

// Solve A x = b in place (dense, partial pivoting). n is small (<= a few dozen nodes).
void Solve(std::vector<double>& A, std::vector<double>& b, int n)
{
	for (int c = 0; c < n; c++) {
		int p = c;
		for (int r = c + 1; r < n; r++) if (std::fabs(A[r * n + c]) > std::fabs(A[p * n + c])) p = r;
		if (p != c) { for (int k = 0; k < n; k++) std::swap(A[c * n + k], A[p * n + k]); std::swap(b[c], b[p]); }
		double piv = A[c * n + c];
		if (piv == 0) continue;
		for (int r = c + 1; r < n; r++) {
			double f = A[r * n + c] / piv;
			if (f == 0) continue;
			for (int k = c; k < n; k++) A[r * n + k] -= f * A[c * n + k];
			b[r] -= f * b[c];
		}
	}
	for (int r = n - 1; r >= 0; r--) {
		double s = b[r];
		for (int k = r + 1; k < n; k++) s -= A[r * n + k] * b[k];
		b[r] = A[r * n + r] != 0 ? s / A[r * n + r] : 0;
	}
}
} // namespace

void Thermal::Init(const Description& d)
{
	desc = d;
	ids.clear(); T.clear();
	for (auto& n : d.nodes) { ids.push_back(n.id); T.push_back(std::clamp(n.initial, kMinT, kMaxT)); }
	heaterDuty.assign(d.heaters.size(), 0.0);
	heaterPower.assign(d.heaters.size(), 0.0);
	loopFlow.assign(d.loops.size(), 1.0);
	for (size_t h = 0; h < d.heaters.size(); h++)
		for (auto& l : d.loads) if (l.id == d.heaters[h].load) heaterPower[h] = l.power;
}

int Thermal::Index(const std::string& id) const
{
	for (size_t i = 0; i < ids.size(); i++) if (ids[i] == id) return (int)i;
	return -1;
}

double Thermal::Temp(const std::string& node) const { int i = Index(node); return i >= 0 ? T[i] : 0; }
void Thermal::SetTemp(const std::string& node, double K) { int i = Index(node); if (i >= 0 && std::isfinite(K)) T[i] = std::clamp(K, kMinT, kMaxT); }
double Thermal::MaxTemp(const std::string& node) const { int i = Index(node); return i >= 0 ? desc.nodes[i].maxTemp : 0; }

double Thermal::HeaterDuty(const std::string& load) const
{
	for (size_t h = 0; h < desc.heaters.size(); h++) if (desc.heaters[h].load == load) return heaterDuty[h];
	return 0;
}

bool Thermal::SetHeaterDuty(const std::string& load, double duty)
{
	for (size_t h = 0; h < desc.heaters.size(); h++)
		if (desc.heaters[h].load == load && std::isfinite(duty)) { heaterDuty[h] = std::clamp(duty, 0.0, 1.0); return true; }
	return false;
}

void Thermal::PlanHeaters(double dt, const Environment& env, const NumFn& baseHeatIn, const NumFn& control,
	const BoolFn& loadPowered, const BoolFn& available)
{
	if (!(dt > 0)) return;
	constexpr double kBangBang = 60;
	for (size_t h = 0; h < desc.heaters.size(); h++) {
		const auto& hd = desc.heaters[h];
		if (!available(hd.load)) { heaterDuty[h] = 0; continue; }
		double t = Temp(hd.node), set = control(hd.setControl);
		if (dt <= kBangBang || heaterPower[h] <= 0) {
			if (t < set - hd.band) heaterDuty[h] = 1;
			else if (t > set + hd.band) heaterDuty[h] = 0;
			else heaterDuty[h] = heaterDuty[h] > 0 ? 1 : 0;
			continue;
		}
		// trial solves with this heater off and full on (the others at their current duty)
		int node = Index(hd.node);
		auto heat = [&](double self) {
			return [&, self](const std::string& n) {
				double w = baseHeatIn(n);
				for (size_t k = 0; k < desc.heaters.size(); k++)
					if (desc.heaters[k].node == n) w += (k == h ? self : heaterDuty[k]) * heaterPower[k];
				return w;
			};
		};
		std::vector<double> off = T, on = T;
		Advance(off, dt, env, heat(0.0), control, loadPowered);
		Advance(on, dt, env, heat(1.0), control, loadPowered);
		double span = on[node] - off[node];
		heaterDuty[h] = span > 1e-9 ? std::clamp((set - off[node]) / span, 0.0, 1.0) : (off[node] < set ? 1.0 : 0.0);
	}
}

double Thermal::LoopFlow(const std::string& loop) const
{
	for (size_t l = 0; l < desc.loops.size(); l++) if (desc.loops[l].id == loop) return loopFlow[l];
	return 0;
}

void Thermal::PlanLoops(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered)
{
	if (!(dt > 0) || !std::isfinite(dt)) return;
	constexpr double kProportional = 60;
	for (size_t l = 0; l < desc.loops.size(); l++) {
		const auto& ld = desc.loops[l];
		if (ld.regNode.empty()) continue;
		int node = Index(ld.regNode);
		double set = control(ld.regControl), band = ld.regBand;
		if (dt <= kProportional) { loopFlow[l] = std::clamp((T[node] - set) / (2 * band), 0.0, 1.0); continue; }
		// trial solves with the valve shut and wide open; then the secant on the bracket (the response is not linear)
		double target = set + band;
		auto end = [&](double f) { double keep = loopFlow[l]; loopFlow[l] = f; std::vector<double> t = T; Advance(t, dt, env, nodeHeatIn, control, loadPowered); loopFlow[l] = keep; return t[node]; };
		double t0 = end(0), t1 = end(1);
		if (t1 >= target) { loopFlow[l] = 1; continue; }   // (even wide open it ends above: all through the radiator)
		if (t0 <= target) { loopFlow[l] = 0; continue; }
		// (regula falsi, Illinois: the bracket always shrinks from both sides)
		double a = 0, b = 1, ta = t0 - target, tb = t1 - target, f = 0.5;
		int side = 0;
		for (int k = 0; k < 16; k++) {
			f = std::clamp(a + ta / (ta - tb) * (b - a), 0.0, 1.0);
			double tf = end(f) - target;
			if (std::fabs(tf) < 0.01) break;
			if (tf > 0) { a = f; ta = tf; if (side == 1) tb *= 0.5; side = 1; }
			else { b = f; tb = tf; if (side == -1) ta *= 0.5; side = -1; }
		}
		loopFlow[l] = f;
	}
}

std::vector<double> Thermal::Trial(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered) const
{
	std::vector<double> t = T;
	if (dt > 0 && std::isfinite(dt) && !ids.empty()) Advance(t, dt, env, nodeHeatIn, control, loadPowered);
	return t;
}

bool Thermal::SetHeaterWants(const std::string& load, bool on) { return SetHeaterDuty(load, on ? 1.0 : 0.0); }

std::vector<std::string> Thermal::HeaterLoads() const
{
	std::vector<std::string> out;
	for (auto& h : desc.heaters) out.push_back(h.load);
	return out;
}

double Thermal::AeroFlux(const Environment& env) const
{
	if (env.atmDensity <= 0 || env.airspeed <= 0) return 0;
	double rn = desc.noseRadius > 0 ? desc.noseRadius : 1;
	return 1.7415e-4 * std::sqrt(env.atmDensity / rn) * env.airspeed * env.airspeed * env.airspeed;
}

void Thermal::Step(double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered)
{
	if (!(dt > 0) || !std::isfinite(dt) || ids.empty()) return;
	Advance(T, dt, env, nodeHeatIn, control, loadPowered);
}

void Thermal::Advance(std::vector<double>& Tv, double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered) const
{
	int n = (int)std::ceil(dt / kMaxSub);
	for (int i = 0; i < n; i++) SubStep(Tv, dt / n, env, nodeHeatIn, control, loadPowered);
}

void Thermal::SubStep(std::vector<double>& T, double dt, const Environment& env, const NumFn& nodeHeatIn, const NumFn& control, const BoolFn& loadPowered) const
{
	const int n = (int)ids.size();
	std::vector<double> fixed(n, 0.0), conv(n, 0.0), emit(n, 0.0); // W in; hA [W/K]; εσA [W/K⁴]

	const double aero = AeroFlux(env), wall = kSigma * std::pow(std::max(0.0, env.wallTemp), 4);
	const bool air = env.atmPressure > 1;
	const double h = air ? 2 + 10 * std::sqrt(std::max(0.0, env.atmDensity) * std::max(env.airspeed, 1.0) / 1.225) : 0;
	for (int i = 0; i < n; i++) {
		const auto& nd = desc.nodes[i];
		for (const auto& s : nd.surfaces) {
			double sunCos = std::max(0.0, s.normal.dot(env.sunDir));
			double planetCos = std::max(0.0, s.normal.dot(env.planetDir));
			fixed[i] += s.area * s.absorptivity * (env.sunFlux * sunCos + env.albedoFlux * planetCos);
			fixed[i] += s.area * s.emissivity * (env.planetIR * planetCos + wall);
			emit[i] += s.emissivity * kSigma * s.area;
		}
		if (air && nd.convectionArea > 0) { conv[i] = h * nd.convectionArea; fixed[i] += conv[i] * env.atmTemp; }
		fixed[i] += nd.aeroShare * aero;
		fixed[i] += nodeHeatIn(ids[i]);
		auto it = env.extraHeat.find(ids[i]);
		if (it != env.extraHeat.end()) fixed[i] += it->second;
	}
	for (const auto& r : desc.radiators) {
		int i = Index(r.node);
		if (i < 0) continue;
		double f = (r.control.empty() || control(r.control) != 0) ? 1.0 : r.stowedFactor;
		if (!r.lost.empty()) f *= 1.0 - std::clamp(control(r.lost), 0.0, 1.0); // (the share of its panels broken off)
		emit[i] += f * r.emissivity * kSigma * r.area;
		fixed[i] += f * r.emissivity * wall * r.area;
		fixed[i] += f * r.area * r.absorptivity * env.sunFlux * std::max(0.0, r.normal.dot(env.sunDir));
	}

	// conductances: fixed conductors plus pumped loops
	std::vector<double> G(n * n, 0.0);
	auto link = [&](int a, int b, double g) { if (a >= 0 && b >= 0 && a != b) { G[a * n + b] += g; G[b * n + a] += g; } };
	for (const auto& c : desc.conductors) link(Index(c.a), Index(c.b), c.G);
	for (size_t li = 0; li < desc.loops.size(); li++) {
		const auto& l = desc.loops[li];
		if (l.pumpLoad.empty() || loadPowered(l.pumpLoad))
			for (size_t k = 0; k + 1 < l.nodes.size(); k++) {
				bool valved = !l.regNode.empty() && k + 2 == l.nodes.size(); // (the bypass: the last link, to the radiator)
				link(Index(l.nodes[k]), Index(l.nodes[k + 1]), valved ? l.G * loopFlow[li] : l.G);
			}
	}

	const std::vector<double> T0 = T;
	std::vector<double> Tk = T;
	std::vector<double> A(n * n), b(n);
	for (int it = 0; it < kIterations; it++) {
		for (int i = 0; i < n; i++) {
			double C = desc.nodes[i].capacity / dt;
			double t3 = Tk[i] * Tk[i] * Tk[i];
			// radiation linearised about Tk: -e(Tk⁴ + 4Tk³(T - Tk)) = 3eTk⁴ - 4eTk³ T
			double diag = C + conv[i] + 4 * emit[i] * t3;
			b[i] = C * T0[i] + fixed[i] + 3 * emit[i] * t3 * Tk[i];
			for (int j = 0; j < n; j++) {
				A[i * n + j] = (i == j) ? 0 : -G[i * n + j];
				diag += (i == j) ? 0 : G[i * n + j];
			}
			A[i * n + i] = diag;
		}
		Solve(A, b, n);
		for (int i = 0; i < n; i++) Tk[i] = std::isfinite(b[i]) ? std::clamp(b[i], kMinT, kMaxT) : T0[i];
	}
	T = Tk;
}

} // namespace osys
