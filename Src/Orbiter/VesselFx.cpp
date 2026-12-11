// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// An engine's look and sound declared on its thruster (VesselFx.h).

#include "VesselFx.h"
#include "Vessel.h"
#include "VesselDef.h"
#include "VesselDefFx.h"
#include "Orbiter.h"
#include "Log.h"
#include "Platform.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>

extern Orbiter *g_pOrbiter;
extern Vessel *g_focusobj;

namespace vfx {

namespace {

std::string Lower (std::string s)
{
	for (auto &c : s) c = (char)tolower((unsigned char)c);
	return s;
}

bool FileExists (const std::string &p)
{
	std::ifstream f(p);
	return f.good();
}

std::map<std::string, std::string> &VoiceCfgs ()
{
	static std::map<std::string, std::string> m;
	return m;
}

// ---- Config/VK/Plumes/<class>.cfg (THRUSTER / EXHAUST rules; the class
// line ReentryLegacy is the Vulkan client's and read there)

struct Rule {
	int group = -1;               // -2: exhaust indices, -1: all, else THGROUP_* (attitude: THGROUP_ATT_PITCHUP)
	std::vector<int> indices;     // empty: all
	PLUMESPEC s{};
};

const std::vector<Rule> &Rules (const std::string &cls)
{
	static std::map<std::string, std::vector<Rule>> cache;
	static std::mutex mx;
	std::lock_guard<std::mutex> lock(mx);
	auto it = cache.find(cls);
	if (it != cache.end()) return it->second;
	std::vector<Rule> &list = cache[cls];
	if (cls.empty()) return list;
	char buf[512];
	snprintf(buf, sizeof(buf), "Config/VK/Plumes/%s.cfg", cls.c_str());
	orbiter::platform::ResolvePathInPlace(buf);
	std::string path = buf;
	std::ifstream f(path);
	std::string line;
	while (std::getline(f, line)) {
		if (auto c = line.find(';'); c != std::string::npos) line.resize(c);
		std::istringstream ss(line);
		std::string tag, tok;
		if (!(ss >> tag)) continue;
		tag = Lower(tag);
		Rule r;
		if (tag == "exhaust") r.group = -2;
		else if (tag == "thruster") {
			if (!(ss >> tok)) continue;
			tok = Lower(tok);
			if (tok == "main") r.group = THGROUP_MAIN;
			else if (tok == "retro") r.group = THGROUP_RETRO;
			else if (tok == "hover") r.group = THGROUP_HOVER;
			else if (tok == "attitude" || tok == "rcs") r.group = THGROUP_ATT_PITCHUP;
			else if (tok == "all") r.group = -1;
			else { LOGOUT_WARN("%s: unknown thruster group %s", path.c_str(), tok.c_str()); continue; }
		} else continue;
		while (ss >> tok) {
			if (isdigit((unsigned char)tok[0])) { r.indices.push_back(atoi(tok.c_str())); continue; }
			std::string key = Lower(tok), val;
			if (!(ss >> val)) break;
			if (key == "type") {
				std::string t = Lower(val);
				bool known = false;
				for (const char *e : vdef::fx::ENGINE_TYPES) if (t == e) known = true;
				if (!known) { LOGOUT_WARN("%s: unknown plume type %s", path.c_str(), val.c_str()); continue; }
				strncpy(r.s.type, t.c_str(), sizeof(r.s.type) - 1);
				r.s.flags |= PLUMEF_TYPE;
			}
			else if (key == "scale") r.s.scale = atof(val.c_str()), r.s.flags |= PLUMEF_SCALE;
			else if (key == "length") r.s.length = atof(val.c_str()), r.s.flags |= PLUMEF_LENGTH;
			else if (key == "brightness") r.s.brightness = atof(val.c_str()), r.s.flags |= PLUMEF_BRIGHTNESS;
			else LOGOUT_WARN("%s: unknown plume setting %s", path.c_str(), tok.c_str());
		}
		list.push_back(r);
	}
	if (!list.empty()) LOGOUT("Plume configuration %s: %d rules", path.c_str(), (int)list.size());
	return list;
}

bool InGroup (VESSEL *v, THGROUP_TYPE g, THRUSTER_HANDLE th, int *idx = nullptr)
{
	DWORD n = v->GetGroupThrusterCount(g);
	for (DWORD i = 0; i < n; i++)
		if (v->GetGroupThruster(g, i) == th) { if (idx) *idx = (int)i; return true; }
	return false;
}

int AttitudeIndex (VESSEL *v, THRUSTER_HANDLE th)
{
	std::vector<THRUSTER_HANDLE> seen;
	for (int g = THGROUP_ATT_PITCHUP; g <= THGROUP_ATT_BACK; g++) {
		DWORD n = v->GetGroupThrusterCount((THGROUP_TYPE)g);
		for (DWORD i = 0; i < n; i++) {
			THRUSTER_HANDLE h = v->GetGroupThruster((THGROUP_TYPE)g, i);
			if (std::find(seen.begin(), seen.end(), h) != seen.end()) continue;
			if (h == th) return (int)seen.size();
			seen.push_back(h);
		}
	}
	return -1;
}

// the class file's settings of exhaust idx (flags 0: none)
PLUMESPEC FileSpec (VESSEL *v, unsigned idx, THRUSTER_HANDLE th)
{
	PLUMESPEC o{};
	const char *cn = v->GetClassName();
	for (const Rule &r : Rules(cn ? cn : "")) {
		bool match;
		if (r.group == -2) match = r.indices.empty() || std::find(r.indices.begin(), r.indices.end(), (int)idx) != r.indices.end();
		else if (r.group == -1) match = true;
		else {
			int i = -1;
			if (r.group == THGROUP_ATT_PITCHUP) i = th ? AttitudeIndex(v, th) : -1;
			else if (th) InGroup(v, (THGROUP_TYPE)r.group, th, &i);
			match = i >= 0 && (r.indices.empty() || std::find(r.indices.begin(), r.indices.end(), i) != r.indices.end());
		}
		if (!match) continue;
		if (r.s.flags & PLUMEF_TYPE) memcpy(o.type, r.s.type, sizeof(o.type));
		if (r.s.flags & PLUMEF_SCALE) o.scale = r.s.scale;
		if (r.s.flags & PLUMEF_LENGTH) o.length = r.s.length;
		if (r.s.flags & PLUMEF_BRIGHTNESS) o.brightness = r.s.brightness;
		o.flags |= r.s.flags;
	}
	return o;
}

// b's flagged fields over a
void Overlay (PLUMESPEC &a, const PLUMESPEC &b)
{
	if (b.flags & PLUMEF_TYPE) memcpy(a.type, b.type, sizeof(a.type));
	if (b.flags & PLUMEF_SCALE) a.scale = b.scale;
	if (b.flags & PLUMEF_LENGTH) a.length = b.length;
	if (b.flags & PLUMEF_BRIGHTNESS) a.brightness = b.brightness;
	if (b.flags & PLUMEF_SMOKE) {
		a.smoke = b.smoke;
		for (int k = 0; k < 3; k++) a.smokeColour[k] = b.smokeColour[k];
		a.smokeOpacity = b.smokeOpacity, a.smokeLife = b.smokeLife, a.smokeTrail = b.smokeTrail;
	}
	if (b.flags & PLUMEF_LIGHT) a.light = b.light;
	a.flags |= b.flags;
}

PLUMESPEC Clean (const PLUMESPEC *s)
{
	PLUMESPEC o{};
	if (!s) return o;
	o = *s;
	o.type[sizeof(o.type) - 1] = '\0';
	if (!(o.flags & PLUMEF_SMOKE)) { o.smoke = 0; for (double &c : o.smokeColour) c = -1; o.smokeOpacity = o.smokeLife = o.smokeTrail = -1; }
	return o;
}

const ThrusterRec *Rec (const Vessel *v, THRUSTER_HANDLE th)
{
	VesselFx *fx = VesselFx::Fx(v);
	if (!fx) return nullptr;
	auto it = fx->th.find(th);
	return it == fx->th.end() ? nullptr : &it->second;
}

bool HasThruster (const Vessel *v, THRUSTER_HANDLE th) { return VesselFx::HasThruster(v, th); }

VECTOR3 Unit (const VECTOR3 &v) { double n = length(v); return n > 0 ? v / n : _V(0, 0, 1); }

} // namespace

// =======================================================================
// VesselFx

VesselFx *VesselFx::Of (Vessel *v, bool create)
{
	if (!v->m_fx && create) v->m_fx = new VesselFx;
	return v->m_fx;
}

VesselFx *VesselFx::Fx (const Vessel *v)
{
	return v ? v->m_fx : nullptr;
}

bool VesselFx::HasThruster (const Vessel *v, THRUSTER_HANDLE th)
{
	return th && std::find(v->m_thruster.begin(), v->m_thruster.end(), (ThrustSpec*)th) != v->m_thruster.end();
}

void Destroy (VesselFx *&fx)
{
	delete fx;
	fx = nullptr;
}

bool VesselFx::LightAlive (const Vessel *v, const LightEmitter *le)
{
	if (!le) return false;
	for (DWORD i = 0; i < v->nemitter; i++) if (v->emitter[i] == le) return true;
	return false;
}

void VesselFx::OnDelThruster (Vessel *v, void *ts)
{
	auto it = th.find((THRUSTER_HANDLE)ts);
	if (it == th.end()) return;
	// (its light reads the thruster's level: it goes with it)
	if (LightAlive(v, it->second.light)) v->DelLightEmitter(it->second.light);
	th.erase(it);
}

void VesselFx::OnClearThrusters (Vessel *v)
{
	for (auto &t : th)
		if (LightAlive(v, t.second.light)) v->DelLightEmitter(t.second.light);
	th.clear();
}

void VesselFx::OnDelExhaust (const EXHAUSTSPEC *es)
{
	exh.erase(es);
}

void VesselFx::OnClearExhausts ()
{
	exh.clear();
}

void VesselFx::StepGimbals (Vessel *v, double dt)
{
	bool any = false;
	for (auto &t : th) if (t.second.hasGimbal) { any = true; break; }
	if (!any) return;

	// the rotation asked for: the attitude groups' levels (autopilots, the
	// keys on a vessel with attitude thrusters) and the manual controls of
	// the vessel in focus, as a torque direction (crossp (F, r), the core's)
	static const VECTOR3 axis[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,-1}, {0,0,1} }; // pitch up/down, yaw left/right, bank left/right
	VECTOR3 T = _V(0, 0, 0);
	const bool manual = v == g_focusobj && v->modIntf.v && (v->attmode & 1);
	for (int g = 0; g < 6; g++) {
		THGROUP_TYPE grp = (THGROUP_TYPE)(THGROUP_ATT_PITCHUP + g);
		double lvl = 0.0;
		for (const ThrustSpec *ts : v->m_thrusterGroupDef[grp].ts)
			lvl = std::max(lvl, std::clamp(ts->level_permanent + ts->level_override, 0.0, 1.0));
		if (v->m_thrusterGroupDef[grp].ts.empty()) // (no thrusters hold the level: the commands kept for the gimbals)
			lvl = std::max(lvl, std::clamp(cmdLevel[g] + cmdStep[g], 0.0, 1.0));
		if (manual) lvl = std::max(lvl, v->modIntf.v->GetManualControlLevel(grp, MANCTRL_ROTMODE));
		T += axis[g] * lvl;
		cmdStep[g] = 0.0;
	}
	// a rotation group without thrusters: the gimbals' moment is the
	// autopilots' (Vessel::max_angular_moment), at the thrust they give now
	for (int g = 0; g < 6; g++) {
		if (!v->m_thrusterGroupDef[THGROUP_ATT_PITCHUP + g].ts.empty()) continue;
		double M = 0.0;
		for (auto &t : th) {
			const ThrusterRec &r = t.second;
			if (!r.hasGimbal) continue;
			const ThrustSpec *ts = (const ThrustSpec*)t.first;
			VECTOR3 m = crossp(ts->ref, axis[g]);
			m -= r.nominal * dotp(m, r.nominal);
			M += ts->maxth0 * std::max(ts->level, 0.05) * sin(r.range) * length(m); // (5% when off: no division by 0)
		}
		v->max_angular_moment[g] = M;
	}
	double Tn = length(T);
	for (auto &t : th) {
		ThrusterRec &r = t.second;
		if (!r.hasGimbal) continue;
		ThrustSpec *ts = (ThrustSpec*)t.first;
		VECTOR3 d0 = r.nominal;
		VECTOR3 target = _V(0, 0, 0);
		double rr = dotp(ts->ref, ts->ref);
		if (Tn > 1e-9 && rr > 1e-6) {
			// a deflection e (across the thrust) turns the thrust F by F e,
			// a torque crossp (F e, r): e = crossp (r, T) / |r|^2 gives the
			// part of T across r (a thruster at the CG turns nothing). The
			// deflection is as large as that part asks for: a command it
			// cannot give (a roll for an engine on the roll axis) adds nothing
			VECTOR3 e = crossp(ts->ref, T) / rr;
			e -= d0 * dotp(e, d0);
			double en = length(e);
			if (en > 1e-9) target = e * (r.range * std::min(1.0, en * sqrt(rr)) / en);
		}
		VECTOR3 step = target - r.defl;
		double sn = length(step), smax = r.rate > 0.0 ? r.rate * dt : 1e30;
		if (sn > smax) step *= smax / sn;
		r.defl += step;
		double a = length(r.defl);
		ts->dir = a > 1e-12 ? Unit(d0 * cos(a) + r.defl * (sin(a) / a)) : d0;
		// the animations it drives: 0.5 nominal, 0 and 1 at full deflection each way
		if ((r.animPitch != (UINT)-1 || r.animYaw != (UINT)-1) && r.range > 0.0) {
			double p, y;
			GimbalAngles(r, p, y);
			if (r.animPitch != (UINT)-1) v->SetAnimation(r.animPitch, std::clamp(0.5 + 0.5 * p / r.range, 0.0, 1.0));
			if (r.animYaw != (UINT)-1) v->SetAnimation(r.animYaw, std::clamp(0.5 + 0.5 * y / r.range, 0.0, 1.0));
		}
	}
}

void VesselFx::GroupCommand (Vessel *v, THGROUP_TYPE g, double level, bool singleStep, bool add)
{
	if (g < THGROUP_ATT_PITCHUP || g > THGROUP_ATT_BANKRIGHT || !std::isfinite(level)) return;
	if (!v->m_thrusterGroupDef[g].ts.empty()) return;
	int i = g - THGROUP_ATT_PITCHUP;
	double &x = singleStep ? cmdStep[i] : cmdLevel[i];
	x = std::clamp(add ? x + level : level, singleStep ? -1.0 : 0.0, 1.0);
}

void GimbalAngles (const ThrusterRec &r, double &pitch, double &yaw)
{
	const VECTOR3 &d0 = r.nominal;
	VECTOR3 ex = _V(1, 0, 0) - d0 * d0.x;
	if (length(ex) < 1e-3) ex = _V(0, 0, 1) - d0 * d0.z;
	VECTOR3 ey = Unit(ex);
	VECTOR3 ep = crossp(d0, ey);
	pitch = dotp(r.defl, ep);
	yaw = dotp(r.defl, ey);
}

// =======================================================================
// Look-ups for the audio

const ThrusterSound *SoundOf (const Vessel *v, THRUSTER_HANDLE th)
{
	const ThrusterRec *r = v ? Rec(v, th) : nullptr;
	return r && r->hasSound ? &r->sound : nullptr;
}

unsigned SoundGen (const Vessel *v)
{
	VesselFx *fx = VesselFx::Fx(v);
	return fx ? fx->soundGen : 0;
}

const SoundDecl *SoundDeclOf (const Vessel *v)
{
	VesselFx *fx = VesselFx::Fx(v);
	return fx && fx->hasSound ? &fx->sound : nullptr;
}

std::string VoiceCfgOf (const std::string &cls)
{
	auto it = VoiceCfgs().find(cls);
	return it == VoiceCfgs().end() ? std::string() : it->second;
}

} // namespace vfx

// =======================================================================
// VESSEL API

using vfx::VesselFx;
using vfx::ThrusterRec;

bool VESSEL::SetThrusterPlume (THRUSTER_HANDLE th, const PLUMESPEC *spec)
{
	if (!vfx::HasThruster(vessel, th)) return false;
	ThrusterRec &r = VesselFx::Of(vessel, true)->th[th];
	r.hasPlume = spec && spec->flags;
	r.plume = vfx::Clean(spec);
	return true;
}

bool VESSEL::SetExhaustPlume (UINT idx, const PLUMESPEC *spec)
{
	if (idx >= vessel->nexhaust) return false;
	VesselFx *fx = VesselFx::Of(vessel, true);
	if (spec && spec->flags) fx->exh[vessel->exhaust[idx]] = vfx::Clean(spec);
	else fx->exh.erase(vessel->exhaust[idx]);
	return true;
}

bool VESSEL::GetExhaustPlume (UINT idx, PLUMESPEC *spec) const
{
	if (!spec || idx >= vessel->nexhaust) return false;
	const EXHAUSTSPEC *es = vessel->exhaust[idx];
	VESSEL *self = const_cast<VESSEL*>(this);
	PLUMESPEC file = vfx::FileSpec(self, idx, es->th);
	PLUMESPEC decl = vfx::Clean(nullptr);
	if (const VesselFx *fx = vessel->m_fx) {
		if (es->th) if (const ThrusterRec *r = vfx::Rec(vessel, es->th)) if (r->hasPlume) vfx::Overlay(decl, r->plume);
		auto it = fx->exh.find(es);
		if (it != fx->exh.end()) vfx::Overlay(decl, it->second);
	}
	*spec = vfx::Clean(nullptr);
	vfx::Overlay(*spec, file);
	if (decl.flags) {
		// (a declaration wins over the class's file: a difference is logged once)
		DWORD both = decl.flags & file.flags;
		if (both) {
			std::string diff;
			if ((both & PLUMEF_TYPE) && strcmp(decl.type, file.type)) diff += std::string(" TYPE ") + file.type + " -> " + decl.type;
			auto num = [&](DWORD f, const char *k, double a, double b) {
				if ((both & f) && std::fabs(a - b) > 1e-9) { char t[96]; snprintf(t, sizeof(t), " %s %g -> %g", k, a, b); diff += t; }
			};
			num(PLUMEF_SCALE, "SCALE", file.scale, decl.scale);
			num(PLUMEF_LENGTH, "LENGTH", file.length, decl.length);
			num(PLUMEF_BRIGHTNESS, "BRIGHTNESS", file.brightness, decl.brightness);
			if (!diff.empty()) {
				static std::set<std::string> logged;
				const char *cn = GetClassName();
				std::string key = std::string(cn ? cn : "") + "/" + std::to_string(idx);
				if (logged.insert(key).second)
					LOGOUT_WARN("Vessel class %s, exhaust %u: the declared plume wins over Config/VK/Plumes/%s.cfg:%s",
						cn ? cn : "?", idx, cn ? cn : "?", diff.c_str());
			}
		}
		vfx::Overlay(*spec, decl);
	}
	return true;
}

bool VESSEL::SetThrusterSound (THRUSTER_HANDLE th, double level, double pitch, const char *file)
{
	if (!vfx::HasThruster(vessel, th)) return false;
	VesselFx *fx = VesselFx::Of(vessel, true);
	fx->soundGen++;
	ThrusterRec &r = fx->th[th];
	r.hasSound = true;
	r.sound.level = std::max(0.0, level);
	r.sound.pitch = std::max(0.01, pitch);
	r.sound.file = file ? file : "";
	return true;
}

bool VESSEL::GetThrusterSound (THRUSTER_HANDLE th, double *level, double *pitch, char *file, int flen) const
{
	const vfx::ThrusterSound *s = vfx::SoundOf(vessel, th);
	if (level) *level = s ? s->level : 1.0;
	if (pitch) *pitch = s ? s->pitch : 1.0;
	if (file && flen > 0) { strncpy(file, s ? s->file.c_str() : "", flen - 1); file[flen - 1] = '\0'; }
	return s != nullptr;
}

LightEmitter *VESSEL::AddThrusterLight (THRUSTER_HANDLE th, const VECTOR3 &pos, double range, double att0, double att1, double att2, COLOUR4 col, double intensity)
{
	if (!vfx::HasThruster(vessel, th)) return nullptr;
	ThrusterRec &r = VesselFx::Of(vessel, true)->th[th];
	if (VesselFx::LightAlive(vessel, r.light)) vessel->DelLightEmitter(r.light);
	float k = (float)intensity;
	COLOUR4 c = {col.r * k, col.g * k, col.b * k, 0};
	COLOUR4 ambi = {0, 0, 0, 0};
	LightEmitter *le = vessel->AddPointLight(pos, range, att0, att1, att2, c, c, ambi);
	if (!le) return nullptr;
	le->SetIntensityRef(&((ThrustSpec*)th)->level); // (the core's own: removed with the thruster, VesselFx::OnDelThruster)
	le->Activate(true);
	r.light = le;
	r.lightIntensity = intensity;
	r.lightCol = col;
	return le;
}

LightEmitter *VESSEL::GetThrusterLight (THRUSTER_HANDLE th, double *intensity, COLOUR4 *col) const
{
	const ThrusterRec *r = vfx::Rec(vessel, th);
	if (!r || !VesselFx::LightAlive(vessel, r->light)) return nullptr;
	if (intensity) *intensity = r->lightIntensity;
	if (col) *col = r->lightCol;
	return r->light;
}

bool VESSEL::SetThrusterGimbal (THRUSTER_HANDLE th, double range, double rate)
{
	if (!vfx::HasThruster(vessel, th)) return false;
	ThrusterRec &r = VesselFx::Of(vessel, true)->th[th];
	ThrustSpec *ts = (ThrustSpec*)th;
	if (r.hasGimbal) ts->dir = r.nominal; // (back to nominal first)
	r.hasGimbal = range > 0.0;
	r.range = std::max(0.0, range);
	r.rate = std::max(0.0, rate);
	r.nominal = vfx::Unit(ts->dir);
	r.defl = _V(0, 0, 0);
	return true;
}

bool VESSEL::SetThrusterGimbalAnim (THRUSTER_HANDLE th, UINT pitchAnim, UINT yawAnim)
{
	if (!vfx::HasThruster(vessel, th)) return false;
	ThrusterRec &r = VesselFx::Of(vessel, true)->th[th];
	r.animPitch = pitchAnim;
	r.animYaw = yawAnim;
	return true;
}

bool VESSEL::GetThrusterGimbalAnim (THRUSTER_HANDLE th, UINT *pitchAnim, UINT *yawAnim) const
{
	const ThrusterRec *r = vfx::Rec(vessel, th);
	if (!r || !r->hasGimbal) return false;
	if (pitchAnim) *pitchAnim = r->animPitch;
	if (yawAnim) *yawAnim = r->animYaw;
	return true;
}

bool VESSEL::GetThrusterGimbalAngles (THRUSTER_HANDLE th, double *pitch, double *yaw) const
{
	const ThrusterRec *r = vfx::Rec(vessel, th);
	if (!r || !r->hasGimbal) return false;
	double p, y;
	vfx::GimbalAngles(*r, p, y);
	if (pitch) *pitch = p;
	if (yaw) *yaw = y;
	return true;
}

bool VESSEL::GetThrusterGimbal (THRUSTER_HANDLE th, double *range, double *rate, double *defl) const
{
	const ThrusterRec *r = vfx::Rec(vessel, th);
	if (!r || !r->hasGimbal) return false;
	if (range) *range = r->range;
	if (rate) *rate = r->rate;
	if (defl) *defl = length(r->defl);
	return true;
}

// =======================================================================
// From a vessel definition (GenericVessel) and back (the exporter)

namespace vfx {

namespace {

PLUMESPEC SpecOf (const vdef::fx::Plume &p)
{
	PLUMESPEC s = Clean(nullptr);
	if (!p.given) return s;
	if (!p.type.empty()) { strncpy(s.type, p.type.c_str(), sizeof(s.type) - 1); s.flags |= PLUMEF_TYPE; }
	if (p.scale) s.scale = *p.scale, s.flags |= PLUMEF_SCALE;
	if (p.length) s.length = *p.length, s.flags |= PLUMEF_LENGTH;
	if (p.brightness) s.brightness = *p.brightness, s.flags |= PLUMEF_BRIGHTNESS;
	if (p.smoke) {
		s.flags |= PLUMEF_SMOKE;
		const vdef::fx::Smoke &m = *p.smoke;
		s.smoke = m.mode == "none" ? PLUMESMOKE_NONE : m.mode == "spec" ? PLUMESMOKE_SPEC : PLUMESMOKE_AUTO;
		if (m.colour) for (int k = 0; k < 3; k++) s.smokeColour[k] = (*m.colour)[k];
		if (m.opacity) s.smokeOpacity = *m.opacity;
		if (m.life) s.smokeLife = *m.life;
		if (m.trail) s.smokeTrail = *m.trail;
	}
	if (!p.light.empty()) s.light = p.light == "none" ? PLUMELIGHT_NONE : PLUMELIGHT_AUTO, s.flags |= PLUMEF_LIGHT;
	return s;
}

vdef::fx::Plume PlumeOf (const PLUMESPEC &s)
{
	vdef::fx::Plume p;
	if (!s.flags) return p;
	p.given = true;
	if (s.flags & PLUMEF_TYPE) p.type = s.type;
	if (s.flags & PLUMEF_SCALE) p.scale = s.scale;
	if (s.flags & PLUMEF_LENGTH) p.length = s.length;
	if (s.flags & PLUMEF_BRIGHTNESS) p.brightness = s.brightness;
	if (s.flags & PLUMEF_SMOKE) {
		vdef::fx::Smoke m;
		m.mode = s.smoke == PLUMESMOKE_NONE ? "none" : s.smoke == PLUMESMOKE_SPEC ? "spec" : "auto";
		if (s.smoke == PLUMESMOKE_SPEC) {
			if (s.smokeColour[0] >= 0) m.colour = vdef::Vec3{s.smokeColour[0], s.smokeColour[1], s.smokeColour[2]};
			if (s.smokeOpacity >= 0) m.opacity = s.smokeOpacity;
			if (s.smokeLife >= 0) m.life = s.smokeLife;
			if (s.smokeTrail >= 0) m.trail = s.smokeTrail;
		}
		p.smoke = m;
	}
	if (s.flags & PLUMEF_LIGHT) p.light = s.light == PLUMELIGHT_NONE ? "none" : "auto";
	return p;
}

int AnimKind (const std::string &k)
{
	return k == "gear" ? AUDIO_ANIM_GEAR : k == "door" ? AUDIO_ANIM_DOOR : k == "motor" ? AUDIO_ANIM_MOTOR : 0;
}

// Config/Sound/<class>.cfg as the audio reads it: tune keys, then "Anim = <index> <kind> [level]"
void ReadSoundFile (const std::string &cls, std::vector<std::pair<std::string, double>> &tune, std::vector<AnimSound> &anims, std::string &path)
{
	char buf[512];
	snprintf(buf, sizeof(buf), "Config/Sound/%s.cfg", cls.c_str());
	orbiter::platform::ResolvePathInPlace(buf);
	path = buf;
	std::ifstream f(path);
	std::string line;
	auto trim = [](std::string x) {
		size_t a = x.find_first_not_of(" \t\r"), b = x.find_last_not_of(" \t\r");
		return a == std::string::npos ? std::string() : x.substr(a, b - a + 1);
	};
	while (std::getline(f, line)) {
		if (auto sc = line.find(';'); sc != std::string::npos) line.resize(sc);
		size_t eq = line.find('=');
		if (eq == std::string::npos) continue;
		std::string key = Lower(trim(line.substr(0, eq))), val = trim(line.substr(eq + 1));
		if (key == "anim") {
			unsigned idx; char kind[32] = ""; double level = 1.0;
			if (sscanf(val.c_str(), "%u %31s %lf", &idx, kind, &level) >= 2)
				if (int k = AnimKind(kind)) anims.push_back({idx, k, level});
		} else {
			for (const char *t : vdef::fx::TUNE_KEYS) if (key == t) tune.emplace_back(key, atof(val.c_str()));
		}
	}
}

} // namespace

void ApplyDef (VESSEL *v, const vdef::VesselDef &def, const std::map<std::string, THRUSTER_HANDLE> &thrusters,
	const std::map<std::string, UINT> &anims, const std::string &defPath,
	const std::function<VECTOR3 (const std::array<double, 3>&)> &P)
{
	const char *cls = def.className.c_str();
	std::string dir = defPath.substr(0, defPath.find_last_of('/'));
	auto beside = [&](const std::string &f) { return FileExists(dir + "/" + f) ? dir + "/" + f : f; };

	// exhausts in creation order: the generic vessel adds them thruster by thruster
	std::map<THRUSTER_HANDLE, std::vector<UINT>> exhausts;
	for (UINT i = 0; i < v->GetExhaustCount(); i++) {
		EXHAUSTSPEC es;
		if (v->GetExhaustSpec(i, &es) && es.th) exhausts[es.th].push_back(i);
	}
	int nPlume = 0, nSound = 0, nLight = 0, nGimbal = 0;
	for (const vdef::Thruster &t : def.thrusters) {
		auto h = thrusters.find(t.id);
		if (h == thrusters.end()) continue;
		THRUSTER_HANDLE th = h->second;
		vdef::fx::ThrusterFx x = vdef::fx::ParseThruster(t);
		if (x.plume.given) { PLUMESPEC s = SpecOf(x.plume); v->SetThrusterPlume(th, &s); nPlume++; }
		const std::vector<UINT> &ex = exhausts[th];
		for (size_t k = 0; k < x.exhaustPlumes.size() && k < ex.size(); k++)
			if (x.exhaustPlumes[k].given) { PLUMESPEC s = SpecOf(x.exhaustPlumes[k]); v->SetExhaustPlume(ex[k], &s); nPlume++; }
		if (x.sound.given) {
			std::string file = x.sound.file.empty() ? "" : beside(x.sound.file);
			v->SetThrusterSound(th, x.sound.level, x.sound.pitch, file.c_str());
			nSound++;
		}
		if (x.light.mode == "spec") {
			const vdef::fx::Light &l = x.light;
			VECTOR3 pos = l.pos ? P(*l.pos) : P(t.pos);
			COLOUR4 col = {(float)l.colour[0], (float)l.colour[1], (float)l.colour[2], 0};
			if (v->AddThrusterLight(th, pos, l.range, l.attenuation[0], l.attenuation[1], l.attenuation[2], col, l.intensity)) nLight++;
		} else if (x.light.mode == "none") {
			// (no flame light either: the plume's)
			PLUMESPEC s = Clean(nullptr);
			if (const ThrusterRec *r = Rec((Vessel*)v->GetHandle(), th)) if (r->hasPlume) s = r->plume;
			s.light = PLUMELIGHT_NONE, s.flags |= PLUMEF_LIGHT;
			v->SetThrusterPlume(th, &s);
		}
		if (x.gimbal.given) {
			v->SetThrusterGimbal(th, x.gimbal.range * RAD, x.gimbal.rate * RAD);
			auto anim = [&](const std::string &id) { auto a = anims.find(id); return id.empty() || a == anims.end() ? (UINT)-1 : a->second; };
			UINT ap = anim(x.gimbal.animPitch), ay = anim(x.gimbal.animYaw);
			if (ap != (UINT)-1 || ay != (UINT)-1) v->SetThrusterGimbalAnim(th, ap, ay);
			nGimbal++;
		}
	}

	// the vessel's sound
	vdef::fx::VesselSound vs = vdef::fx::ParseSound(def);
	if (vs.given) {
		VesselFx *fx = VesselFx::Of((Vessel*)v->GetHandle(), true);
		fx->hasSound = true;
		fx->sound.tune = vs.tune;
		fx->sound.source = defPath;
		if (!vs.voice.empty()) {
			std::string f = FileExists(dir + "/" + vs.voice) ? dir + "/" + vs.voice : "XRSound/" + vs.voice;
			if (!FileExists(f) && FileExists(vs.voice)) f = vs.voice;
			if (!FileExists(f)) LOGOUT_WARN("Vessel class %s: sound/voice: %s not found (beside the definition, or in XRSound/)", cls, vs.voice.c_str());
			fx->sound.voice = f;
			VoiceCfgs()[def.className] = f;
		}
		// (the def wins over Config/Sound/<class>.cfg: say so where both set a key)
		std::vector<std::pair<std::string, double>> ftune;
		std::vector<AnimSound> fanims;
		std::string fpath;
		ReadSoundFile(def.className, ftune, fanims, fpath);
		for (const auto &k : ftune)
			for (const auto &d : vs.tune)
				if (k.first == d.first && k.second != d.second)
					LOGOUT_WARN("Vessel class %s: sound/%s = %g in the definition wins over %s (%g)", cls, d.first.c_str(), d.second, fpath.c_str(), k.second);
		for (const auto &k : fanims)
			for (const vdef::Animation &a : def.animations)
				if (!a.sound.empty() && anims.count(a.id) && anims.at(a.id) == k.anim)
					LOGOUT_WARN("Vessel class %s: animation %s's sound in the definition wins over %s", cls, a.id.c_str(), fpath.c_str());
	}
	if (nPlume + nSound + nLight + nGimbal || vs.given)
		LOGOUT("Vessel class %s: engine look and sound declared: %d plumes, %d sounds, %d lights, %d gimbals%s",
			cls, nPlume, nSound, nLight, nGimbal, vs.given ? ", a sound block" : "");
}

void ExportFx (const VESSEL *cv, vdef::VesselDef &d, std::vector<std::string> &notes)
{
	VESSEL *v = const_cast<VESSEL*>(cv);
	const Vessel *vv = (const Vessel*)v->GetHandle();
	DWORD nth = v->GetThrusterCount();
	std::vector<std::string> lightIds; // lights moved onto thrusters
	if (nth != d.thrusters.size()) { notes.push_back("engine look and sound: the thruster list does not match (not written)"); return; }

	// exhausts as the exporter lists them (those tied to a thruster)
	std::vector<std::vector<UINT>> exhausts(nth);
	for (UINT i = 0; i < v->GetExhaustCount(); i++) {
		EXHAUSTSPEC es;
		if (!v->GetExhaustSpec(i, &es) || !es.th) continue;
		for (DWORD k = 0; k < nth; k++) if (v->GetThrusterHandleByIndex(k) == es.th) { exhausts[k].push_back(i); break; }
	}
	auto same = [](const PLUMESPEC &a, const PLUMESPEC &b) {
		return vdef::fx::PlumeJson(PlumeOf(a)) == vdef::fx::PlumeJson(PlumeOf(b));
	};
	for (DWORD k = 0; k < nth; k++) {
		THRUSTER_HANDLE th = v->GetThrusterHandleByIndex(k);
		vdef::Thruster &t = d.thrusters[k];
		// plume: resolved per exhaust; on the thruster when all agree
		std::vector<PLUMESPEC> ps;
		for (UINT i : exhausts[k]) { PLUMESPEC s; v->GetExhaustPlume(i, &s); ps.push_back(s); }
		bool agree = true;
		for (size_t i = 1; i < ps.size(); i++) if (!same(ps[i], ps[0])) agree = false;
		// (a key that is "auto", the default, is left out, as the canonical writer does)
		auto put = [](vdef::json &bag, const char *k, const vdef::json &j) { if (!vdef::fx::IsAuto(j)) bag[k] = j; };
		if (ps.empty() || agree) {
			put(t.extra, "plume", vdef::fx::PlumeJson(PlumeOf(ps.empty() ? Clean(nullptr) : ps[0])));
		} else {
			for (size_t i = 0; i < ps.size() && i < t.exhausts.size(); i++)
				put(t.exhausts[i].extra, "plume", vdef::fx::PlumeJson(PlumeOf(ps[i])));
		}
		// sound
		vdef::fx::Sound s;
		if (const ThrusterSound *ts = SoundOf(vv, th)) { s.given = true; s.level = ts->level; s.pitch = ts->pitch; s.file = ts->file; }
		put(t.extra, "sound", vdef::fx::SoundJson(s));
		// light
		vdef::fx::Light l;
		double inten = 1.0;
		COLOUR4 col;
		if (const LightEmitter *le = v->GetThrusterLight(th, &inten, &col)) {
			const PointLight *pl = (const PointLight*)le;
			l.mode = "spec";
			l.range = pl->GetRange();
			l.colour = {col.r, col.g, col.b};
			l.intensity = inten;
			VECTOR3 p = le->GetPosition(), r; v->GetThrusterRef(th, r);
			if (length(p - r) > 1e-9) l.pos = vdef::Vec3{p.x, p.y, p.z};
			const double *att = pl->GetAttenuation();
			l.attenuation = {att[0], att[1], att[2]};
			for (DWORD i = 0; i < v->LightEmitterCount(); i++)
				if (v->GetLightEmitter(i) == le) lightIds.push_back("light" + std::to_string(i + 1));
		}
		put(t.extra, "light", vdef::fx::LightJson(l));
		// gimbal (the nominal direction, not the deflected one)
		double range, rate;
		if (v->GetThrusterGimbal(th, &range, &rate)) {
			vdef::fx::Gimbal g;
			g.given = true; g.range = range * DEG; g.rate = rate * DEG;
			t.extra["gimbal"] = vdef::fx::GimbalJson(g);
			if (const ThrusterRec *r = Rec(vv, th)) t.dir = {r->nominal.x, r->nominal.y, r->nominal.z};
		}
	}
	for (const auto &id : lightIds) {
		d.lights.erase(std::remove_if(d.lights.begin(), d.lights.end(), [&](const vdef::Light &l) { return l.id == id; }), d.lights.end());
		notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const std::string &n) { return n.rfind("light " + id + ":", 0) == 0; }), notes.end());
	}

	// the vessel's sound: declared, else Config/Sound/<class>.cfg resolved; the class's XRSound cfg
	vdef::fx::VesselSound vs;
	std::vector<std::pair<std::string, double>> tune;
	std::vector<AnimSound> anims;
	std::string fpath;
	ReadSoundFile(d.className, tune, anims, fpath);
	if (const SoundDecl *sd = SoundDeclOf(vv)) {
		for (const auto &k : sd->tune) {
			auto it = std::find_if(tune.begin(), tune.end(), [&](const std::pair<std::string, double> &x) { return x.first == k.first; });
			if (it != tune.end()) it->second = k.second; else tune.push_back(k);
		}
		for (const auto &a : sd->anims) {
			anims.erase(std::remove_if(anims.begin(), anims.end(), [&](const AnimSound &x) { return x.anim == a.anim; }), anims.end());
			anims.push_back(a);
		}
	}
	vs.tune = tune;
	// (animations' sounds: on the animations, the behaviour lane's "sound" key)
	for (const auto &a : anims) {
		static const char *kind[4] = {"none", "motor", "door", "gear"};
		std::string id = "anim" + std::to_string(a.anim); // (the exporter's ids)
		auto it = std::find_if(d.animations.begin(), d.animations.end(), [&](const vdef::Animation &x) { return x.id == id; });
		if (it == d.animations.end()) { notes.push_back("sound: animation " + std::to_string(a.anim) + " is not exported (its sound is dropped)"); continue; }
		if (it->sound.empty()) { it->sound = kind[std::clamp(a.kind, 0, 3)]; it->soundLevel = a.level; }
	}
	std::string voice = VoiceCfgOf(d.className);
	if (!voice.empty()) {
		std::string base = voice.substr(voice.find_last_of('/') + 1);
		vs.voice = base;
		notes.push_back("sound/voice: " + voice + " (copy it beside the definition, or keep it in XRSound/)");
	} else {
		char buf[512];
		snprintf(buf, sizeof(buf), "XRSound/XRSound-%s.cfg", d.className.c_str());
		orbiter::platform::ResolvePathInPlace(buf);
		if (FileExists(buf)) vs.voice = std::string("XRSound-") + d.className + ".cfg";
	}
	if (!vs.tune.empty() || !vs.voice.empty())
		d.extra["sound"] = vdef::fx::VesselSoundJson(vs);
}

} // namespace vfx
