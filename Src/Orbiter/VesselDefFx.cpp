// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The engine look and sound keys of a vessel definition (VesselDefFx.h).

#include "VesselDefFx.h"
#include <cmath>
#include <set>

namespace vdef {
namespace fx {

const char *const ENGINE_TYPES[10] = {
	"ion", "plasma", "hydrolox", "methalox", "kerolox", "hypergolic", "solid", "rcs", "coldgas", "texture"
};
const char *const TUNE_KEYS[9] = {
	"engine_level", "engine_pitch", "rumble", "whine", "crackle", "rcs_level", "rcs_pitch", "air_level", "contact_level"
};

namespace {

struct Out {
	std::vector<Finding> *f;
	void Add (Finding::Level l, const std::string &p, const std::string &m) { if (f) f->push_back({l, p, m}); }
	void Error (const std::string &p, const std::string &m) { Add(Finding::ERROR, p, m); }
	void Warn (const std::string &p, const std::string &m) { Add(Finding::WARNING, p, m); }
	void Info (const std::string &p, const std::string &m) { Add(Finding::INFO, p, m); }
};

bool Num (const json &o, const char *k, const std::string &path, Out &out, double &v)
{
	if (!o.contains(k)) return false;
	if (!o[k].is_number()) { out.Error(path + "/" + k, "must be a number"); return false; }
	v = o[k].get<double>();
	return true;
}

bool Str (const json &o, const char *k, const std::string &path, Out &out, std::string &v)
{
	if (!o.contains(k)) return false;
	if (!o[k].is_string()) { out.Error(path + "/" + k, "must be a string"); return false; }
	v = o[k].get<std::string>();
	return true;
}

bool Vec (const json &o, const char *k, const std::string &path, Out &out, Vec3 &v)
{
	if (!o.contains(k)) return false;
	const json &a = o[k];
	if (!a.is_array() || a.size() != 3 || !a[0].is_number() || !a[1].is_number() || !a[2].is_number()) {
		out.Error(path + "/" + k, "must be [x, y, z]");
		return false;
	}
	v = {a[0].get<double>(), a[1].get<double>(), a[2].get<double>()};
	return true;
}

void Unknown (const json &o, std::initializer_list<const char*> known, const std::string &path, Out &out)
{
	for (auto it = o.begin(); it != o.end(); ++it) {
		bool k = false;
		for (const char *n : known) if (it.key() == n) k = true;
		if (!k) out.Warn(path + "/" + it.key(), "unknown key: kept, not used");
	}
}

bool KnownType (const std::string &t)
{
	for (const char *e : ENGINE_TYPES) if (t == e) return true;
	return false;
}

json V (const Vec3 &v) { return json::array({v[0], v[1], v[2]}); }

Plume ParsePlumeImpl (const json &j, const std::string &path, Out &out)
{
	Plume p;
	if (j.is_null()) return p;
	if (j.is_string()) {
		if (j.get<std::string>() != "auto") out.Error(path, "must be \"auto\" or an object");
		return p;
	}
	if (!j.is_object()) { out.Error(path, "must be \"auto\" or an object"); return p; }
	p.given = true;
	Unknown(j, {"type", "scale", "length", "brightness", "smoke", "light"}, path, out);
	if (Str(j, "type", path, out, p.type) && p.type != "auto" && !KnownType(p.type)) {
		std::string list;
		for (const char *e : ENGINE_TYPES) list += std::string(list.empty() ? "" : ", ") + e;
		out.Warn(path + "/type", "\"" + p.type + "\" is not an engine type of the Vulkan client (" + list + "): it infers one");
	}
	if (p.type == "auto") p.type.clear();
	double v;
	if (Num(j, "scale", path, out, v)) { if (v <= 0) out.Error(path + "/scale", "must be > 0"); p.scale = v; }
	if (Num(j, "length", path, out, v)) { if (v <= 0) out.Error(path + "/length", "must be > 0"); p.length = v; }
	if (Num(j, "brightness", path, out, v)) { if (v < 0) out.Error(path + "/brightness", "must be >= 0"); p.brightness = v; }
	if (j.contains("smoke")) {
		const json &s = j["smoke"];
		std::string sp = path + "/smoke";
		Smoke sm;
		if (s.is_string()) {
			sm.mode = s.get<std::string>();
			if (sm.mode != "auto" && sm.mode != "none") out.Error(sp, "must be \"auto\", \"none\" or an object");
		} else if (s.is_object()) {
			sm.mode = "spec";
			Unknown(s, {"colour", "opacity", "life", "trail"}, sp, out);
			Vec3 c;
			if (Vec(s, "colour", sp, out, c)) {
				for (double x : c) if (x < 0 || x > 1) { out.Error(sp + "/colour", "components within 0..1"); break; }
				sm.colour = c;
			}
			if (Num(s, "opacity", sp, out, v)) { if (v < 0 || v > 1) out.Error(sp + "/opacity", "must be within 0..1"); sm.opacity = v; }
			if (Num(s, "life", sp, out, v)) { if (v <= 0) out.Error(sp + "/life", "must be > 0"); sm.life = v; }
			if (Num(s, "trail", sp, out, v)) { if (v < 0) out.Error(sp + "/trail", "must be >= 0"); sm.trail = v; }
		} else out.Error(sp, "must be \"auto\", \"none\" or an object");
		p.smoke = sm;
	}
	if (Str(j, "light", path, out, p.light) && p.light != "auto" && p.light != "none")
		out.Error(path + "/light", "must be \"auto\" or \"none\" (a light of its own: the thruster's \"light\")");
	return p;
}

} // namespace

Plume ParsePlume (const json &j, const std::string &path, std::vector<Finding> *findings)
{
	Out out{findings};
	return ParsePlumeImpl(j, path, out);
}

ThrusterFx ParseThruster (const Thruster &t, std::vector<Finding> *findings)
{
	Out out{findings};
	ThrusterFx x;
	std::string p = "thrusters/" + t.id;
	const json &e = t.extra;
	if (e.contains("plume")) x.plume = ParsePlumeImpl(e["plume"], p + "/plume", out);
	for (size_t i = 0; i < t.exhausts.size(); i++) {
		const json &ee = t.exhausts[i].extra;
		x.exhaustPlumes.push_back(ee.contains("plume") ? ParsePlumeImpl(ee["plume"], p + "/exhausts/#" + std::to_string(i) + "/plume", out) : Plume());
	}
	if (e.contains("sound")) {
		const json &s = e["sound"];
		std::string sp = p + "/sound";
		if (s.is_object()) {
			x.sound.given = true;
			Unknown(s, {"level", "pitch", "file"}, sp, out);
			if (Num(s, "level", sp, out, x.sound.level) && x.sound.level < 0) out.Error(sp + "/level", "must be >= 0");
			if (Num(s, "pitch", sp, out, x.sound.pitch) && x.sound.pitch <= 0) out.Error(sp + "/pitch", "must be > 0");
			Str(s, "file", sp, out, x.sound.file);
		} else if (!(s.is_string() && s.get<std::string>() == "auto") && !s.is_null())
			out.Error(sp, "must be \"auto\" or an object");
	}
	if (e.contains("light")) {
		const json &l = e["light"];
		std::string lp = p + "/light";
		if (l.is_string()) {
			x.light.mode = l.get<std::string>();
			if (x.light.mode != "auto" && x.light.mode != "none") out.Error(lp, "must be \"auto\", \"none\" or an object");
		} else if (l.is_object()) {
			x.light.mode = "spec";
			Unknown(l, {"range", "colour", "intensity", "pos", "attenuation"}, lp, out);
			if (Num(l, "range", lp, out, x.light.range) && x.light.range <= 0) out.Error(lp + "/range", "must be > 0");
			if (Vec(l, "colour", lp, out, x.light.colour))
				for (double c : x.light.colour) if (c < 0) { out.Error(lp + "/colour", "components must be >= 0"); break; }
			if (Num(l, "intensity", lp, out, x.light.intensity) && x.light.intensity < 0) out.Error(lp + "/intensity", "must be >= 0");
			Vec3 v;
			if (Vec(l, "pos", lp, out, v)) x.light.pos = v;
			if (Vec(l, "attenuation", lp, out, x.light.attenuation))
				for (double c : x.light.attenuation) if (c < 0) { out.Error(lp + "/attenuation", "coefficients must be >= 0"); break; }
		} else if (!l.is_null()) out.Error(lp, "must be \"auto\", \"none\" or an object");
	}
	if (e.contains("gimbal")) {
		const json &g = e["gimbal"];
		std::string gp = p + "/gimbal";
		if (g.is_object()) {
			x.gimbal.given = true;
			Unknown(g, {"range", "rate", "anim"}, gp, out);
			if (!Num(g, "range", gp, out, x.gimbal.range)) out.Error(gp + "/range", "missing (the largest deflection [deg])");
			else if (x.gimbal.range < 0 || x.gimbal.range > 45) out.Error(gp + "/range", "must be within 0..45 deg");
			if (Num(g, "rate", gp, out, x.gimbal.rate) && x.gimbal.rate < 0) out.Error(gp + "/rate", "must be >= 0");
			if (g.contains("anim")) {
				const json &a = g["anim"];
				std::string ap = gp + "/anim";
				if (a.is_object()) {
					Unknown(a, {"pitch", "yaw"}, ap, out);
					Str(a, "pitch", ap, out, x.gimbal.animPitch);
					Str(a, "yaw", ap, out, x.gimbal.animYaw);
				} else if (a.is_string()) { // (stage 2's single id: the pitch)
					x.gimbal.animPitch = a.get<std::string>();
					out.Warn(ap, "a single animation is read as the pitch: write {\"pitch\": ..., \"yaw\": ...}");
				} else if (!a.is_null()) out.Error(ap, "must be {\"pitch\": <animation>, \"yaw\": <animation>}");
			}
		} else if (!g.is_null()) out.Error(gp, "must be null or an object");
	}
	return x;
}

VesselSound ParseSound (const VesselDef &def, std::vector<Finding> *findings)
{
	Out out{findings};
	VesselSound s;
	if (!def.extra.contains("sound")) return s;
	const json &j = def.extra["sound"];
	if (!j.is_object()) { out.Error("sound", "must be an object"); return s; }
	s.given = true;
	for (auto it = j.begin(); it != j.end(); ++it) {
		const std::string &k = it.key();
		std::string p = "sound/" + k;
		bool tune = false;
		for (const char *t : TUNE_KEYS) if (k == t) tune = true;
		if (tune) {
			if (!it->is_number()) { out.Error(p, "must be a number"); continue; }
			double v = it->get<double>();
			if (v < 0 || v > 10) out.Error(p, "must be within 0..10 (a factor; 1: as usual)");
			s.tune.emplace_back(k, v);
		} else if (k == "voice") {
			if (!it->is_string()) out.Error(p, "must be a file name (an XRSound cfg)");
			else s.voice = it->get<std::string>();
		} else if (k == "animations") {
			out.Warn(p, "not used: an animation's sound is its own \"sound\" and \"soundLevel\" (animations[])");
		} else out.Warn(p, "unknown key: kept, not used");
	}
	return s;
}

void Validate (const VesselDef &def, std::vector<Finding> &findings)
{
	Out out{&findings};
	for (const Thruster &t : def.thrusters) {
		ThrusterFx x = ParseThruster(t, &findings);
		std::string p = "thrusters/" + t.id;
		bool anyPlume = x.plume.given;
		for (const Plume &e : x.exhaustPlumes) anyPlume |= e.given;
		if (anyPlume && t.exhausts.empty())
			out.Info(p + "/plume", "the thruster has no exhausts: nothing is drawn for it");
		if (x.gimbal.given) {
			if (!x.gimbal.animPitch.empty() && !def.FindAnimation(x.gimbal.animPitch))
				out.Error(p + "/gimbal/anim/pitch", "no animation \"" + x.gimbal.animPitch + "\"");
			if (!x.gimbal.animYaw.empty() && !def.FindAnimation(x.gimbal.animYaw))
				out.Error(p + "/gimbal/anim/yaw", "no animation \"" + x.gimbal.animYaw + "\"");
		}
	}
	ParseSound(def, &findings);
}

json PlumeJson (const Plume &p)
{
	if (!p.given) return "auto";
	json o = json::object();
	if (!p.type.empty()) o["type"] = p.type;
	if (p.scale) o["scale"] = *p.scale;
	if (p.length) o["length"] = *p.length;
	if (p.brightness) o["brightness"] = *p.brightness;
	if (p.smoke) {
		const Smoke &s = *p.smoke;
		if (s.mode != "spec") o["smoke"] = s.mode;
		else {
			json so = json::object();
			if (s.colour) so["colour"] = V(*s.colour);
			if (s.opacity) so["opacity"] = *s.opacity;
			if (s.life) so["life"] = *s.life;
			if (s.trail) so["trail"] = *s.trail;
			o["smoke"] = so;
		}
	}
	if (!p.light.empty()) o["light"] = p.light;
	return o.empty() ? json("auto") : o;
}

json SoundJson (const Sound &s)
{
	if (!s.given) return "auto";
	json o = json::object();  // (defaults left out: {} is a declared sound as synthesized)
	if (s.level != 1.0) o["level"] = s.level;
	if (s.pitch != 1.0) o["pitch"] = s.pitch;
	if (!s.file.empty()) o["file"] = s.file;
	return o;
}

json LightJson (const Light &l)
{
	if (l.mode != "spec") return l.mode;
	const Light def;           // (defaults left out: {} is a white light of range 200)
	json o = json::object();
	if (l.range != def.range) o["range"] = l.range;
	if (l.colour != def.colour) o["colour"] = V(l.colour);
	if (l.intensity != def.intensity) o["intensity"] = l.intensity;
	if (l.pos) o["pos"] = V(*l.pos);
	if (l.attenuation != def.attenuation) o["attenuation"] = V(l.attenuation);
	return o;
}

json GimbalJson (const Gimbal &g)
{
	if (!g.given) return nullptr;
	json o = json::object();
	o["range"] = g.range;
	if (g.rate != Gimbal().rate) o["rate"] = g.rate;
	if (!g.animPitch.empty() || !g.animYaw.empty()) {
		json a = json::object();
		if (!g.animPitch.empty()) a["pitch"] = g.animPitch;
		if (!g.animYaw.empty()) a["yaw"] = g.animYaw;
		o["anim"] = a;
	}
	return o;
}

json VesselSoundJson (const VesselSound &s)
{
	json o = json::object();
	for (const auto &t : s.tune) o[t.first] = t.second;
	if (!s.voice.empty()) o["voice"] = s.voice;
	return o;
}

} // namespace fx
} // namespace vdef
