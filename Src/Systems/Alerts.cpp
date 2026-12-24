// Ship systems engine: alerts and crew status.
#include "Alerts.h"
#include <algorithm>
#include <cctype>
#include <cstdio>

namespace osys {

namespace {
std::string Upper(std::string s) { for (auto& c : s) c = (char)std::toupper((unsigned char)c); return s; }
std::string Fmt(const char* f, double v) { char b[64]; std::snprintf(b, sizeof b, f, v); return b; }
}

void Alerts::Init(const Description& d)
{
	overrides = d.alertOverrides;
	active.clear();
	crew = CrewStatus::Nominal; reason.clear();
	impairT = incapT = clearT = 0;
}

double Alerts::Get(const std::string& code, const char* level, double def) const
{
	auto c = overrides.find(code);
	if (c == overrides.end()) return def;
	auto l = c->second.find(level);
	return l == c->second.end() ? def : l->second;
}

bool Alerts::MasterCaution() const
{
	return std::any_of(active.begin(), active.end(), [](const Alert& a) { return a.level == AlertLevel::Caution; });
}
bool Alerts::MasterWarning() const
{
	return std::any_of(active.begin(), active.end(), [](const Alert& a) { return a.level == AlertLevel::Warning; });
}

void Alerts::SetCrew(CrewStatus s, double i, double c, double r, const std::string& why)
{
	crew = s; impairT = std::max(0.0, i); incapT = std::max(0.0, c); clearT = std::max(0.0, r); reason = why;
}

void Alerts::Step(double dt, const AlertInputs& in, bool failuresEnabled)
{
	if (!(dt > 0)) return;
	active.clear();
	bool impair = false, incap = false;
	std::string why;

	if (in.hasCrewVolume && !in.suited) {
		struct Check { const char* code; double value; Limits lim; std::string reasonText; bool breathed = false; };
		const Check checks[] = {
			{"O2_LOW", in.pO2, {19000, 16000, 14000, 10000, true, "CABIN O2 LOW"}, Fmt("Cabin O2 fell to %.1f kPa", in.pO2 / 1000), true},
			{"CO2_HIGH", in.pCO2, {700, 1000, 2000, 4000, false, "CABIN CO2 HIGH"}, Fmt("Cabin CO2 reached %.1f kPa", in.pCO2 / 1000), true},
			{"PRESS_LOW", in.pressure, {70000, 55000, 40000, 25000, true, "CABIN PRESS LOW"}, Fmt("Cabin pressure fell to %.0f kPa", in.pressure / 1000)},
			{"SMOKE", in.smoke, {0.03, 0.12, 0.6, 1.5, false, "SMOKE IN CABIN"}, "Smoke filled the cabin", true},
			{"CABIN_HOT", in.cabinTemp, {303, 308, 313, 320, false, "CABIN TEMP HIGH"}, Fmt("Cabin temperature reached %.0f C", in.cabinTemp - 273.15)},
			{"CABIN_COLD", in.cabinTemp, {287, 283, 278, 270, true, "CABIN TEMP LOW"}, Fmt("Cabin temperature fell to %.0f C", in.cabinTemp - 273.15)},
		};
		for (const auto& c : checks) {
			double ca = Get(c.code, "caution", c.lim.caution), wa = Get(c.code, "warning", c.lim.warning);
			double im = Get(c.code, "impair", c.lim.impair), ic = Get(c.code, "incapacitate", c.lim.incap);
			auto past = [&](double t) { return c.lim.below ? c.value < t : c.value > t; };
			if (past(wa)) active.push_back({c.code, AlertLevel::Warning, c.lim.text});
			else if (past(ca)) active.push_back({c.code, AlertLevel::Caution, c.lim.text});
			if (in.masked && c.breathed) continue;
			if (past(ic)) { if (!incap) why = c.reasonText; incap = true; }
			if (past(im)) { if (!impair && !incap) why = c.reasonText; impair = true; }
		}
	}
	active.insert(active.end(), in.alarms.begin(), in.alarms.end());
	for (const auto& id : in.blownLoads) active.push_back({"FUSE:" + id, AlertLevel::Caution, Upper(id) + " FUSE"});
	for (const auto& b : in.buses)
		if (!b.powered && b.demand) active.push_back({"BUS_DEAD:" + b.id, AlertLevel::Warning, "BUS " + Upper(b.id) + " DEAD"});
	for (const auto& id : in.shedLoads)
		active.push_back({"LOAD_SHED:" + id, AlertLevel::Caution, Upper(id) + " NO POWER"});
	for (const auto& [id, soc] : in.batteries) {
		double ca = Get("BAT_LOW", "caution", 0.25), wa = Get("BAT_LOW", "warning", 0.10);
		if (soc < wa) active.push_back({"BAT_LOW:" + id, AlertLevel::Warning, "BATTERY " + Upper(id) + " LOW"});
		else if (soc < ca) active.push_back({"BAT_LOW:" + id, AlertLevel::Caution, "BATTERY " + Upper(id) + " LOW"});
	}
	auto supply = [&](const char* code, double f, const char* text) {
		if (f < 0) return;
		if (f < Get(code, "warning", 0.05)) active.push_back({code, AlertLevel::Warning, text});
		else if (f < Get(code, "caution", 0.20)) active.push_back({code, AlertLevel::Caution, text});
	};
	supply("O2_STORE_LOW", in.o2Fraction, "O2 SUPPLY LOW");
	supply("H2_STORE_LOW", in.h2Fraction, "H2 SUPPLY LOW");
	supply("N2_STORE_LOW", in.n2Fraction, "N2 SUPPLY LOW");
	for (const auto& n : in.nodes) {
		if (n.maxTemp <= 0) continue;
		if (n.temp > n.maxTemp) active.push_back({"NODE_HOT:" + n.id, AlertLevel::Warning, Upper(n.id) + " HOT"});
		else if (n.temp > n.maxTemp - 10) active.push_back({"NODE_HOT:" + n.id, AlertLevel::Caution, Upper(n.id) + " HOT"});
	}

	for (const auto& r : in.reactors) {
		const std::string name = "REACTOR " + Upper(r.id);
		if (r.ruined) { active.push_back({"RX_FAILED:" + r.id, AlertLevel::Warning, name + " CORE FAILURE"}); continue; }
		if (r.damage) active.push_back({"RX_DAMAGE:" + r.id, AlertLevel::Warning, name + " CORE INTEGRITY"});
		if (r.inhibited) active.push_back({"RX_INHIBIT:" + r.id, AlertLevel::Caution, name + " SCRAM INHIBITED"});
		if (r.state == 3) active.push_back({"RX_SCRAM:" + r.id, AlertLevel::Warning, name + " SCRAM"});
		else if (r.state == 1) active.push_back({"RX_START:" + r.id, AlertLevel::Caution, name + " START"});
		else if (r.state == 2 && r.hot) active.push_back({"RX_HOT:" + r.id, AlertLevel::Caution, name + " HOT"});
		else if (r.state == 0 && r.offOnBattery) active.push_back({"RX_OFF:" + r.id, AlertLevel::Caution, name + " OFF"});
	}

	// crew escalation, only with the failures option on
	if (!failuresEnabled || crew == CrewStatus::Incapacitated) return;
	if (impair || incap) {
		clearT = 0;
		impairT += dt;
		incapT = incap ? incapT + dt : 0;
		if (incapT >= kIncapAfter) { crew = CrewStatus::Incapacitated; reason = why; }
		else if (impairT >= kImpairAfter && crew == CrewStatus::Nominal) { crew = CrewStatus::Impaired; reason = why; }
	} else {
		impairT = incapT = 0;
		if (crew == CrewStatus::Impaired) {
			clearT += dt;
			if (clearT >= kRecoverAfter) { crew = CrewStatus::Nominal; reason.clear(); clearT = 0; }
		}
	}
}

} // namespace osys
