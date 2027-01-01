// Ship systems host (see SystemsHost.h).
#include "SystemsHost.h"
#include "SystemsEnv.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace {
const double kAU = 1.495978707e11;
const double kSolar1AU = 1361.0;     // W/m²
const double kG = 6.67430e-11;
const double kPlanetIR1AU = 237.0;   // W/m² at the surface of an Earth-like planet at 1 AU, scaled by the sun's flux
const double kAlbedo = 0.3;

sysenv::V3 S (const VECTOR3 &a) { return {a.x, a.y, a.z}; }
VECTOR3 O (const sysenv::V3 &a) { return _V(a.x, a.y, a.z); }
bool Starts (const std::string &s, const char *p, std::string &rest)
{
	size_t n = std::strlen(p);
	if (s.compare(0, n, p) != 0) return false;
	rest = s.substr(n);
	return true;
}
}

SystemsHost::SystemsHost (VESSEL4 *vessel): v(vessel) {}

bool SystemsHost::Load (const char *path)
{
	osys::Description d;
	std::string err;
	if (!osys::LoadDescriptionFile(path, d, err) || !sys.Load(d, err)) {
		loadError = std::string(path) + ": " + err;
		oapiWriteLogV("%s: ship systems not loaded (%s); it flies without them", v->GetName(), loadError.c_str());
		active = false;
		return false;
	}
	active = true;
	sys.SetFailuresEnabled(oapiSystemsFailures());
	return true;
}

void SystemsHost::FillEnvironment (osys::Environment &env, double simdt) const
{
	VECTOR3 vpos, vvel, spos, ppos, pvel;
	v->GetGlobalPos(vpos);
	v->GetGlobalVel(vvel);
	// (the star whose light matters here: the Sun, or another system's own)
	double light = 0;
	OBJHANDLE hSun = oapiGetLightSource(vpos, &light);
	if (hSun) oapiGetGlobalPos(hSun, &spos);
	else spos = vpos;
	MATRIX3 R;
	v->GetRotationMatrix(R);
	auto local = [&](const VECTOR3 &g) { VECTOR3 l = tmul(R, g); double n = length(l); return n > 0 ? osys::Vec3{l.x / n, l.y / n, l.z / n} : osys::Vec3{}; };

	VECTOR3 toSun = spos - vpos;
	double flux = kSolar1AU * light;
	env.sunDir = local(toSun);
	env.sunFlux = flux;

	OBJHANDLE hP = v->GetGravityRef();
	if (hP && hSun && oapiGetObjectType(hP) == OBJTP_PLANET) { // (a star or a black hole is no planet warm in the light)
		oapiGetGlobalPos(hP, &ppos);
		oapiGetGlobalVel(hP, &pvel);
		double Rp = oapiGetSize(hP), mu = kG * oapiGetMass(hP);
		VECTOR3 sunFromP = spos - ppos;
		auto st = sysenv::StepSun(S(vpos - ppos), S(vvel - pvel), mu, Rp, S(sunFromP / length(sunFromP)), simdt);
		env.sunFlux = flux * st.sunlit;
		env.planetDir = local(O(st.toPlanet));
		double lightAtP = 0;
		oapiGetLightSource(ppos, &lightAtP);
		double fluxAtP = kSolar1AU * lightAtP;
		env.planetIR = kPlanetIR1AU * (fluxAtP / kSolar1AU) * st.irScale;
		env.albedoFlux = kAlbedo * fluxAtP * st.irScale * st.sunlit;
	}
	env.atmPressure = v->GetAtmPressure();
	env.atmTemp = v->GetAtmTemperature();
	env.atmDensity = v->GetAtmDensity();
	env.airspeed = v->GetAirspeed();
	// what the air outside is made of (in space: none, and no use)
	if (env.atmPressure > 0)
		if (const ATMCONST *atm = oapiGetPlanetAtmConstants(v->GetSurfaceRef()); atm && atm->p0 > 0) {
			env.atmO2 = std::min(1.0, atm->O2pp / atm->p0);
			env.atmCO2 = std::min(1.0 - env.atmO2, atm->CO2pp / atm->p0);
		}
	if (wall > 0) env.sunFlux = env.planetIR = env.albedoFlux = 0, env.wallTemp = wall;
	for (auto &[id, d] : demand_) env.thrustDemand[id] = d;
}

bool SystemsHost::PreStep (double simt, double simdt, double dryMass) { return PreStep (simt, simdt, dryMass, oapiGetFocusObject() == v->GetHandle()); }

bool SystemsHost::PreStep (double simt, double simdt, double dryMass, bool run)
{
	if (!active) return false;
	bool stepped = false;
	if (run && simdt > 0) {
		sys.SetFailuresEnabled(oapiSystemsFailures());
		osys::Environment env;
		FillEnvironment(env, simdt);
		sys.Step(simt, simdt, env);
		sunFlux = env.sunFlux, airO2 = env.atmO2;
		stepped = true;
	}
	v->SetEmptyMass(dryMass + sys.TotalStoreMass());
	FlushEvents();
	return stepped;
}

void SystemsHost::FlushEvents ()
{
	for (auto &e : sys.TakeEvents()) {
		if (!v->Recording()) continue;
		char buf[256];
		std::snprintf(buf, sizeof buf, "%s %.17g", e.id.c_str(), e.value);
		v->RecordEvent("SYS", buf);
	}
}

bool SystemsHost::ParseLine (const char *line)
{
	if (!active || std::strncmp(line, "SYS ", 4) != 0) return false;
	char name[64];
	if (std::sscanf(line, "SYS PRESET %63s", name) == 1) { preset = name; sawLines = true; return true; }
	if (sys.ParseLine(line)) { sawLines = true; return true; }
	oapiWriteLogV("%s: systems line not used: %s", v->GetName(), line);
	return true; // ours, even if it no longer fits the description
}

void SystemsHost::PostCreation ()
{
	if (!active) return;
	double t = oapiGetSimTime();
	if (!preset.empty()) sys.ApplyPreset(preset, t);
	else if (!sawLines) sys.ApplyPreset("running", t);
	sys.TakeEvents(); // how the scenario starts is not a pilot's action
}

void SystemsHost::SaveState (FILEHANDLE scn) const
{
	if (!active) return;
	for (auto &l : sys.SaveLines())
		oapiWriteScenario_string(scn, (char*)"SYS", (char*)l.substr(4).c_str());
}

bool SystemsHost::SetControl (const std::string &id, double value)
{
	if (!active || CrewLocked()) return false;
	bool ok = sys.SetControl(id, value, oapiGetSimTime());
	FlushEvents();
	return ok;
}

bool SystemsHost::Toggle (const std::string &id)
{
	if (!active || !sys.HasControl(id)) return false;
	return SetControl(id, sys.Control(id) != 0 ? 0 : 1);
}

bool SystemsHost::QuickStart ()
{
	if (!active || CrewLocked()) return false;
	bool ok = sys.ApplyPreset("running", oapiGetSimTime());
	FlushEvents();
	return ok;
}

bool SystemsHost::ColdDark ()
{
	if (!active || CrewLocked()) return false;
	bool ok = sys.ApplyPreset("cold", oapiGetSimTime());
	FlushEvents();
	return ok;
}

void SystemsHost::SetDerived (const std::string &id, double value)
{
	if (!active || !sys.HasControl(id)) return;
	char buf[160];
	std::snprintf(buf, sizeof buf, "SYS CTRL %s %.17g", id.c_str(), value);
	sys.ParseLine(buf); // (not logged: the ship derives it, playback derives it again)
}

bool SystemsHost::PlaybackEvent (double simt, const char *type, const char *event)
{
	if (!active || std::strcmp(type, "SYS") != 0) return false;
	char id[128]; double value = 0;
	if (std::sscanf(event, "%127s %lf", id, &value) < 1) return true;
	sys.ApplyEvent({simt, id, value});
	sys.TakeEvents();
	return true;
}

bool SystemsHost::Channel (const std::string &name, double &value) const
{
	std::string id;
	if (name == "sys:active") { value = active ? 1 : 0; return true; }
	if (!active) return false;
	const auto &el = sys.Elec();
	if (Starts(name, "sys:ctrl:", id)) { if (!sys.HasControl(id)) return false; value = sys.Control(id); return true; }
	if (Starts(name, "sys:bus:", id)) { value = el.BusPowered(id) ? 1 : 0; return true; }
	if (Starts(name, "sys:load:", id)) { value = el.LoadPowered(id) ? 1 : 0; return true; }
	if (Starts(name, "sys:rxcap:", id)) { value = el.ReactorCapacity(id); return true; }
	if (Starts(name, "sys:rxout:", id)) { value = el.SourceOutput(id); return true; }
	if (Starts(name, "sys:rxflux:", id)) { value = el.NeutronPower(id); return true; }
	if (Starts(name, "sys:rxcore:", id)) { value = el.CoreCondition(id); return true; }
	if (Starts(name, "sys:rxcool:", id)) { value = el.CoolFlow(id); return true; }
	if (Starts(name, "sys:rxlimit:", id)) { value = sys.TimeToLimit(id); return true; }
	if (Starts(name, "sys:rx:", id)) { value = (double)(int)el.ReactorState(id); return true; }
	if (Starts(name, "sys:thrust:", id)) { value = el.ThrustAvailable(id); return true; }
	if (Starts(name, "sys:bat:", id)) { value = el.BatterySoc(id); return true; }
	if (Starts(name, "sys:acc:", id)) { const double c = el.AccumulatorCapacity(id); value = c > 0 ? el.AccumulatorEnergy(id) / c : 0; return c > 0; }
	if (Starts(name, "sys:accfeed:", id)) { value = el.AccumulatorFeed(id); return el.AccumulatorCapacity(id) > 0; }
	if (Starts(name, "sys:node:", id)) { value = sys.Therm().Temp(id); return value > 0; }
	if (Starts(name, "sys:store:", id)) { int i = sys.Store().Find(id); if (i < 0) return false; value = sys.Store().Mass(i); return true; }
	const std::string vol = sys.Desc().crew.volume;
	if (name == "sys:env:sun") { value = sunFlux; return true; }
	if (name == "sys:env:o2") { value = airO2; return true; }
	if (name == "sys:pO2") { value = sys.Air().PO2(vol); return true; }
	if (name == "sys:pCO2") { value = sys.Air().PCO2(vol); return true; }
	if (Starts(name, "sys:press:", id)) {
		const auto &v = sys.Air().VolumeIds();
		if (std::find(v.begin(), v.end(), id) == v.end()) return false;
		value = sys.Air().Pressure(id); return true;
	}
	if (name == "sys:press") { value = sys.Air().Pressure(vol); return true; }
	if (name == "sys:crew") { value = (double)(int)sys.Warn().Crew(); return true; }
	if (name == "sys:caution") { value = sys.Warn().MasterCaution() ? 1 : 0; return true; }
	if (name == "sys:warning") { value = sys.Warn().MasterWarning() ? 1 : 0; return true; }
	if (name == "sys:alerts") { value = (double)sys.Warn().Active().size(); return true; }
	if (name == "sys:reasonlen") { value = (double)sys.Warn().CrewReason().size(); return true; } // (tests: a reason is given)
	if (name == "sys:failures") { value = sys.FailuresEnabled() ? 1 : 0; return true; }
	if (Starts(name, "sys:alert:", id)) {
		value = 0;
		for (auto &a : sys.Warn().Active())
			if (a.code == id) value = std::max(value, a.level == osys::AlertLevel::Warning ? 2.0 : 1.0);
		return true;
	}
	return false;
}

bool SystemsHost::SetChannel (const std::string &name, double value)
{
	std::string id;
	if (Starts(name, "sys:ctrl:", id)) return SetControl(id, value);
	if (Starts(name, "sys:node:", id)) { // (tests: force a temperature)
		if (!active) return false;
		auto &n = sys.Therm().NodeIds();
		if (std::find(n.begin(), n.end(), id) == n.end()) return false;
		sys.Therm().SetTemp(id, value);
		return true;
	}
	return false;
}

bool SystemsHost::Action (const std::string &name)
{
	std::string id;
	if (name == "quickstart") return QuickStart();
	if (name == "cold") return ColdDark();
	if (Starts(name, "toggle:", id)) return Toggle(id);
	return false;
}

std::string SystemsHost::LockMessage () const
{
	if (!CrewLocked()) return {};
	std::string why = sys.Warn().CrewReason();
	return "Crew incapacitated" + (why.empty() ? std::string() : ": " + why) + ". Flight over. Load a save to continue.";
}
