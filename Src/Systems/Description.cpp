// Ship systems engine: JSON description loader and validation.
#include "Description.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

using json = nlohmann::json;

namespace osys {
namespace {

struct DescError { std::string msg; };

[[noreturn]] void Fail(const std::string& where, const std::string& what) { throw DescError{where + ": " + what}; }

const json* Find(const json& o, const char* key) { auto it = o.find(key); return it == o.end() ? nullptr : &*it; }

double Num(const json& o, const std::string& where, const char* key, double def, bool required = false)
{
	const json* v = Find(o, key);
	if (!v) { if (required) Fail(where + "." + key, "missing"); return def; }
	if (!v->is_number()) Fail(where + "." + key, "must be a number");
	return v->get<double>();
}

// a number with a lower bound (inclusive, or exclusive when `above` is set)
double NumMin(const json& o, const std::string& where, const char* key, double def, double min, bool above, bool required = false)
{
	double v = Num(o, where, key, def, required);
	if (!std::isfinite(v) || (above ? !(v > min) : !(v >= min)))
		Fail(where + "." + key, std::string("must be ") + (above ? "> " : ">= ") + std::to_string(min).substr(0, std::to_string(min).find('.')));
	return v;
}

// a whole number in [min, max]
int Int(const json& o, const std::string& where, const char* key, int def, int min, int max)
{
	double v = Num(o, where, key, def);
	if (!(v >= min && v <= max) || v != std::floor(v))
		Fail(where + "." + key, "must be a whole number from " + std::to_string(min) + " to " + std::to_string(max));
	return (int)v;
}

double Efficiency(const json& o, const std::string& where, double def)
{
	double v = Num(o, where, "efficiency", def);
	if (!(v > 0 && v <= 1)) Fail(where + ".efficiency", "must be in (0, 1]");
	return v;
}

const json& Section(const json& j, const char* key)
{
	static const json emptyObj = json::object();
	const json* v = Find(j, key);
	if (!v) return emptyObj;
	if (!v->is_object()) Fail(key, "must be an object");
	return *v;
}

std::string Str(const json& o, const std::string& where, const char* key, bool required = false)
{
	const json* v = Find(o, key);
	if (!v) { if (required) Fail(where + "." + key, "missing"); return {}; }
	if (!v->is_string()) Fail(where + "." + key, "must be a string");
	return v->get<std::string>();
}

Vec3 Vec(const json& o, const std::string& where, const char* key)
{
	const json* v = Find(o, key);
	if (!v) return {};
	if (!v->is_array() || v->size() != 3 || !(*v)[0].is_number() || !(*v)[1].is_number() || !(*v)[2].is_number())
		Fail(where + "." + key, "must be [x,y,z]");
	return Vec3{(*v)[0].get<double>(), (*v)[1].get<double>(), (*v)[2].get<double>()}.normalized();
}

const json& Arr(const json& o, const char* key, const std::string& where)
{
	static const json empty = json::array();
	const json* v = Find(o, key);
	if (!v) return empty;
	if (!v->is_array()) Fail(where.empty() ? key : where + "." + key, "must be an array");
	return *v;
}

std::string At(const char* list, size_t i) { std::ostringstream s; s << list << "[" << i << "]"; return s.str(); }

// a set of ids of one kind, rejecting duplicates
struct Ids {
	const char* kind; std::set<std::string> ids;
	void Add(const std::string& where, const std::string& id) {
		if (id.empty()) Fail(where + ".id", "missing");
		if (!ids.insert(id).second) Fail(where + ".id", std::string("duplicate ") + kind + " '" + id + "'");
	}
	void Need(const std::string& where, const char* key, const std::string& id, bool optional = false) const {
		if (id.empty()) { if (optional) return; Fail(where + "." + key, "missing"); }
		if (!ids.count(id)) Fail(where + "." + key, std::string("unknown ") + kind + " '" + id + "'");
	}
};

void Parse(const json& j, Description& d)
{
	if (!j.is_object()) Fail("description", "must be a JSON object");
	if (Num(j, "description", "format", 0, true) != 1) Fail("description.format", "only format 1 is known");

	Ids controls{"control"}, stores{"store"}, buses{"bus"}, sources{"source"}, accumulators{"accumulator"}, loads{"load"},
		nodes{"node"}, radiators{"radiator"}, loops{"loop"}, volumes{"volume"};

	for (size_t i = 0; i < Arr(j, "controls", "").size(); i++) {
		const json& o = j["controls"][i]; std::string w = At("controls", i);
		ControlDesc c; c.id = Str(o, w, "id", true); controls.Add(w, c.id);
		c.positions = Int(o, w, "positions", 0, 0, 1000);
		if (c.positions > 0) { c.min = 0; c.max = c.positions - 1; }
		else { c.min = Num(o, w, "min", 0); c.max = Num(o, w, "max", 1); }
		c.initial = Num(o, w, "initial", c.min);
		d.controls.push_back(c);
	}
	for (size_t i = 0; i < Arr(j, "stores", "").size(); i++) {
		const json& o = j["stores"][i]; std::string w = At("stores", i);
		StoreDesc s; s.id = Str(o, w, "id", true); stores.Add(w, s.id);
		s.kind = Str(o, w, "kind"); if (s.kind.empty()) s.kind = "generic";
		s.capacity = NumMin(o, w, "capacity", 0, 0, false, true); s.initial = Num(o, w, "initial", 1);
		d.stores.push_back(s);
	}

	// thermal nodes first: other sections refer to them
	const json& th = Section(j, "thermal");
	for (size_t i = 0; i < Arr(th, "nodes", "thermal").size(); i++) {
		const json& o = th["nodes"][i]; std::string w = "thermal." + At("nodes", i);
		NodeDesc n; n.id = Str(o, w, "id", true); nodes.Add(w, n.id);
		n.capacity = NumMin(o, w, "capacity", 0, 0, true, true); n.initial = NumMin(o, w, "initial", 293, 0, true);
		n.maxTemp = Num(o, w, "maxTemp", 0);
		n.convectionArea = NumMin(o, w, "convectionArea", 0, 0, false); n.aeroShare = NumMin(o, w, "aeroShare", 0, 0, false);
		for (size_t k = 0; k < Arr(o, "surfaces", w).size(); k++) {
			const json& so = o["surfaces"][k]; std::string sw = w + "." + At("surfaces", k);
			SurfaceDesc s; s.area = NumMin(so, sw, "area", 0, 0, false, true);
			s.absorptivity = Num(so, sw, "absorptivity", 0.5); s.emissivity = Num(so, sw, "emissivity", 0.8);
			s.normal = Vec(so, sw, "normal");
			n.surfaces.push_back(s);
		}
		d.nodes.push_back(n);
	}

	const json& el = Section(j, "electrical");
	for (size_t i = 0; i < Arr(el, "buses", "electrical").size(); i++) {
		const json& o = el["buses"][i]; std::string w = At("buses", i);
		BusDesc b; b.id = Str(o, w, "id", true); buses.Add(w, b.id); d.buses.push_back(b);
	}
	for (size_t i = 0; i < Arr(el, "ties", "electrical").size(); i++) {
		const json& o = el["ties"][i]; std::string w = At("ties", i);
		TieDesc t; t.a = Str(o, w, "a"); t.b = Str(o, w, "b"); t.control = Str(o, w, "control");
		buses.Need(w, "a", t.a); buses.Need(w, "b", t.b); controls.Need(w, "control", t.control, true);
		d.ties.push_back(t);
	}
	for (size_t i = 0; i < Arr(el, "sources", "electrical").size(); i++) {
		const json& o = el["sources"][i]; std::string w = At("sources", i);
		SourceDesc s; s.id = Str(o, w, "id", true); sources.Add(w, s.id);
		std::string type = Str(o, w, "type", true);
		if (type == "battery") s.type = SourceType::Battery;
		else if (type == "fuelcell") s.type = SourceType::FuelCell;
		else if (type == "solar") s.type = SourceType::Solar;
		else if (type == "apu") s.type = SourceType::Apu;
		else if (type == "reactor") s.type = SourceType::Reactor;
		else if (type == "external") s.type = SourceType::External;
		else Fail(w + ".type", "unknown source type '" + type + "'");
		s.bus = Str(o, w, "bus"); buses.Need(w, "bus", s.bus);
		s.control = Str(o, w, "control"); controls.Need(w, "control", s.control, true);
		s.heatNode = Str(o, w, "heatNode"); nodes.Need(w, "heatNode", s.heatNode, true);
		switch (s.type) {
		case SourceType::Battery:
			s.capacity_Wh = NumMin(o, w, "capacity_Wh", 0, 0, false, true); s.maxRate = NumMin(o, w, "maxRate", 0, 0, false, true);
			s.initial = Num(o, w, "initial", 1); break;
		case SourceType::FuelCell:
			s.maxPower = NumMin(o, w, "maxPower", 0, 0, false, true); s.o2PerJ = NumMin(o, w, "o2PerJ", 0, 0, false, true);
			s.h2PerJ = NumMin(o, w, "h2PerJ", 0, 0, false, true); s.startTime = NumMin(o, w, "startTime", 0, 0, false);
			s.efficiency = Efficiency(o, w, 0.6); break;
		case SourceType::Solar:
			s.area = NumMin(o, w, "area", 0, 0, false, true); s.efficiency = Efficiency(o, w, 0.28);
			if (Find(o, "axis")) s.axis = Vec(o, w, "axis"); else s.normal = Vec(o, w, "normal");
			break;
		case SourceType::External:
			s.maxPower = NumMin(o, w, "maxPower", 0, 0, false, true); break;
		case SourceType::Apu:
			s.maxPower = NumMin(o, w, "maxPower", 0, 0, false, true); s.fuelPerJ = NumMin(o, w, "fuelPerJ", 0, 0, false, true);
			s.store = Str(o, w, "store"); stores.Need(w, "store", s.store);
			s.startTime = NumMin(o, w, "startTime", 0, 0, false); s.efficiency = Efficiency(o, w, 0.3); break;
		case SourceType::Reactor:
			if (s.heatNode.empty()) Fail(w + ".heatNode", "missing (a reactor needs its core node)");
			s.lost = Str(o, w, "lost"); controls.Need(w, "lost", s.lost, true);
			s.maxPower = NumMin(o, w, "maxPower", 0, 0, false, true);
			s.efficiency = Efficiency(o, w, 0.25);
			if (s.efficiency >= 1) Fail(w + ".efficiency", "must be below 1 for a reactor");
			s.startTime = NumMin(o, w, "startTime", 240, 0, false);
			s.limitTemp = NumMin(o, w, "limitTemp", 0, 0, true, true);
			s.scramTemp = NumMin(o, w, "scramTemp", 0, 0, true, true);
			if (!(s.scramTemp > s.limitTemp)) Fail(w + ".scramTemp", "must be above limitTemp");
			s.rampTime = NumMin(o, w, "rampTime", 5, 0, false);
			s.thrustLeak = NumMin(o, w, "thrustLeak", 0, 0, false);
			s.decayFraction = NumMin(o, w, "decayFraction", 0.0622, 0, false);
			for (auto& [key, id] : {std::pair<const char*, std::string*>{"modeControl", &s.mode}, {"scramControl", &s.scram}, {"manualControl", &s.manual},
				{"drumControl", &s.drums}, {"manualStartControl", &s.manualStart}, {"scramInhibitControl", &s.scramInhibit}, {"coolControl", &s.cool}}) {
				*id = Str(o, w, key); controls.Need(w, key, *id, true);
			}
			s.readyRamp = NumMin(o, w, "readyRamp", 1, 0, false);
			s.readyHeat = NumMin(o, w, "readyHeat", 0, 0, false);
			s.damageTemp = NumMin(o, w, "damageTemp", 0, 0, false);
			s.coolFlow = NumMin(o, w, "coolFlow", 0, 0, false);
			break;
		}
		d.sources.push_back(s);
	}
	for (size_t i = 0; i < Arr(el, "accumulators", "electrical").size(); i++) {
		const json& o = el["accumulators"][i]; std::string w = At("accumulators", i);
		AccumulatorDesc a; a.id = Str(o, w, "id", true); accumulators.Add(w, a.id);
		a.bus = Str(o, w, "bus"); buses.Need(w, "bus", a.bus);
		a.control = Str(o, w, "control"); controls.Need(w, "control", a.control, true);
		a.heatNode = Str(o, w, "heatNode"); nodes.Need(w, "heatNode", a.heatNode, true);
		a.capacity = NumMin(o, w, "capacity", 0, 0, true, true); a.maxRate = NumMin(o, w, "maxRate", 0, 0, false, true);
		a.efficiency = Efficiency(o, w, 1); a.initial = Num(o, w, "initial", 0);
		d.accumulators.push_back(a);
	}
	for (size_t i = 0; i < Arr(el, "loads", "electrical").size(); i++) {
		const json& o = el["loads"][i]; std::string w = At("loads", i);
		LoadDesc l; l.id = Str(o, w, "id", true); loads.Add(w, l.id);
		l.bus = Str(o, w, "bus"); buses.Need(w, "bus", l.bus);
		l.control = Str(o, w, "control"); controls.Need(w, "control", l.control, true);
		l.breaker = Str(o, w, "breaker"); controls.Need(w, "breaker", l.breaker, true);
		l.fuse = Str(o, w, "fuse"); controls.Need(w, "fuse", l.fuse, true);
		l.heatNode = Str(o, w, "heatNode"); nodes.Need(w, "heatNode", l.heatNode, true);
		l.power = NumMin(o, w, "power", 0, 0, false, true); l.priority = Int(o, w, "priority", 1, 0, 1000);
		d.loads.push_back(l);
	}

	for (size_t i = 0; i < Arr(th, "conductors", "thermal").size(); i++) {
		const json& o = th["conductors"][i]; std::string w = "thermal." + At("conductors", i);
		ConductorDesc c; c.a = Str(o, w, "a"); c.b = Str(o, w, "b"); c.G = NumMin(o, w, "G", 0, 0, false, true);
		nodes.Need(w, "a", c.a); nodes.Need(w, "b", c.b); d.conductors.push_back(c);
	}
	for (size_t i = 0; i < Arr(th, "radiators", "thermal").size(); i++) {
		const json& o = th["radiators"][i]; std::string w = "thermal." + At("radiators", i);
		RadiatorDesc r; r.id = Str(o, w, "id", true); radiators.Add(w, r.id);
		r.node = Str(o, w, "node"); nodes.Need(w, "node", r.node);
		r.control = Str(o, w, "control"); controls.Need(w, "control", r.control, true);
		r.lost = Str(o, w, "lost"); controls.Need(w, "lost", r.lost, true);
		r.area = NumMin(o, w, "area", 0, 0, false, true); r.emissivity = NumMin(o, w, "emissivity", 0.9, 0, false);
		r.absorptivity = Num(o, w, "absorptivity", 0.2);
		r.stowedFactor = NumMin(o, w, "stowedFactor", 0.1, 0, false); r.normal = Vec(o, w, "normal");
		d.radiators.push_back(r);
	}
	for (size_t i = 0; i < Arr(th, "loops", "thermal").size(); i++) {
		const json& o = th["loops"][i]; std::string w = "thermal." + At("loops", i);
		LoopDesc l; l.id = Str(o, w, "id", true); loops.Add(w, l.id);
		const json& ns = Arr(o, "nodes", w);
		for (size_t k = 0; k < ns.size(); k++) {
			if (!ns[k].is_string()) Fail(w + ".nodes", "must be node ids");
			l.nodes.push_back(ns[k].get<std::string>()); nodes.Need(w, "nodes", l.nodes.back());
		}
		l.G = NumMin(o, w, "G", 0, 0, false, true);
		l.pumpLoad = Str(o, w, "pumpLoad"); loads.Need(w, "pumpLoad", l.pumpLoad, true);
		if (o.contains("regulate")) {
			const json& r = o["regulate"]; std::string wr = w + ".regulate";
			if (!r.is_object()) Fail(wr, "must be an object");
			l.regNode = Str(r, wr, "node", true); nodes.Need(wr, "node", l.regNode);
			l.regControl = Str(r, wr, "setControl", true); controls.Need(wr, "setControl", l.regControl);
			l.regBand = NumMin(r, wr, "band", 1, 0, true);
			if (l.nodes.size() < 2) Fail(w + ".nodes", "a regulated loop needs at least two nodes");
		}
		d.loops.push_back(l);
	}
	for (size_t i = 0; i < Arr(th, "heaters", "thermal").size(); i++) {
		const json& o = th["heaters"][i]; std::string w = "thermal." + At("heaters", i);
		HeaterDesc h; h.node = Str(o, w, "node"); nodes.Need(w, "node", h.node);
		h.load = Str(o, w, "load"); loads.Need(w, "load", h.load);
		h.setControl = Str(o, w, "setControl"); controls.Need(w, "setControl", h.setControl);
		h.band = NumMin(o, w, "band", 1, 0, false);
		d.heaters.push_back(h);
	}
	d.noseRadius = NumMin(th, "thermal", "noseRadius", 1, 0, true);

	const json& cb = Section(j, "cabin");
	for (size_t i = 0; i < Arr(cb, "volumes", "cabin").size(); i++) {
		const json& o = cb["volumes"][i]; std::string w = "cabin." + At("volumes", i);
		VolumeDesc v; v.id = Str(o, w, "id", true);
		if (v.id == "outside") Fail(w + ".id", "'outside' is reserved");
		volumes.Add(w, v.id);
		v.node = Str(o, w, "node"); nodes.Need(w, "node", v.node);
		v.volume = NumMin(o, w, "volume", 0, 0, true, true);
		v.pO2 = NumMin(o, w, "pO2", 21000, 0, false); v.pCO2 = NumMin(o, w, "pCO2", 40, 0, false); v.pInert = NumMin(o, w, "pInert", 80000, 0, false);
		d.volumes.push_back(v);
	}
	if (const json* c = Find(cb, "crew")) {
		std::string w = "cabin.crew";
		d.crew.volume = Str(*c, w, "volume"); volumes.Need(w, "volume", d.crew.volume);
		d.crew.count = Int(*c, w, "count", 0, 0, 1000);
		d.crew.suits = Str(*c, w, "suits"); controls.Need(w, "suits", d.crew.suits, true);
		d.crew.masks = Str(*c, w, "masks"); controls.Need(w, "masks", d.crew.masks, true);
	}
	for (size_t i = 0; i < Arr(cb, "regulators", "cabin").size(); i++) {
		const json& o = cb["regulators"][i]; std::string w = "cabin." + At("regulators", i);
		RegulatorDesc r; r.volume = Str(o, w, "volume"); volumes.Need(w, "volume", r.volume);
		r.store = Str(o, w, "store"); stores.Need(w, "store", r.store);
		r.load = Str(o, w, "load"); loads.Need(w, "load", r.load, true);
		r.setpoint = NumMin(o, w, "setpoint", 21000, 0, false); r.maxFlow = NumMin(o, w, "maxFlow", 1e-4, 0, false);
		r.inhibit = Str(o, w, "inhibit"); controls.Need(w, "inhibit", r.inhibit, true);
		const std::string gas = Str(o, w, "gas");
		if (gas == "inert") r.inert = true; else if (!gas.empty() && gas != "o2") Fail(w + ".gas", "'" + gas + "' is not o2 or inert");
		d.regulators.push_back(r);
	}
	for (size_t i = 0; i < Arr(cb, "scrubbers", "cabin").size(); i++) {
		const json& o = cb["scrubbers"][i]; std::string w = "cabin." + At("scrubbers", i);
		ScrubberDesc s; s.volume = Str(o, w, "volume"); volumes.Need(w, "volume", s.volume);
		s.load = Str(o, w, "load"); loads.Need(w, "load", s.load, true);
		s.rate = NumMin(o, w, "rate", 0, 0, false, true); s.filter = NumMin(o, w, "filter", 0, 0, false);
		d.scrubbers.push_back(s);
	}
	for (size_t i = 0; i < Arr(cb, "leaks", "cabin").size(); i++) {
		const json& o = cb["leaks"][i]; std::string w = "cabin." + At("leaks", i);
		LeakDesc l; l.volume = Str(o, w, "volume"); volumes.Need(w, "volume", l.volume);
		l.area = NumMin(o, w, "area", 0, 0, false, true);
		d.leaks.push_back(l);
	}
	for (size_t i = 0; i < Arr(cb, "links", "cabin").size(); i++) {
		const json& o = cb["links"][i]; std::string w = "cabin." + At("links", i);
		LinkDesc l; l.a = Str(o, w, "a"); l.b = Str(o, w, "b");
		if (l.a != "outside") volumes.Need(w, "a", l.a);
		if (l.b != "outside") volumes.Need(w, "b", l.b);
		if (l.a == l.b) Fail(w, "a link needs two different ends");
		l.control = Str(o, w, "control"); controls.Need(w, "control", l.control, true);
		l.area = NumMin(o, w, "area", 0, 0, false, true);
		d.links.push_back(l);
	}
	for (size_t i = 0; i < Arr(cb, "fans", "cabin").size(); i++) {
		const json& o = cb["fans"][i]; std::string w = "cabin." + At("fans", i);
		FanDesc f; f.a = Str(o, w, "a"); f.b = Str(o, w, "b");
		volumes.Need(w, "a", f.a); volumes.Need(w, "b", f.b);
		if (f.a == f.b) Fail(w, "a fan needs two different volumes");
		f.load = Str(o, w, "load"); loads.Need(w, "load", f.load, true);
		f.control = Str(o, w, "control"); controls.Need(w, "control", f.control, true);
		f.rate = NumMin(o, w, "rate", 0, 0, false, true);
		d.fans.push_back(f);
	}
	for (size_t i = 0; i < Arr(cb, "fires", "cabin").size(); i++) {
		const json& o = cb["fires"][i]; std::string w = "cabin." + At("fires", i);
		FireDesc f; f.volume = Str(o, w, "volume"); volumes.Need(w, "volume", f.volume);
		f.control = Str(o, w, "control"); controls.Need(w, "control", f.control);
		f.heatNode = Str(o, w, "heatNode"); nodes.Need(w, "heatNode", f.heatNode, true);
		f.smoke = NumMin(o, w, "smoke", 0, 0, false); f.o2 = NumMin(o, w, "o2", 0, 0, false); f.heat = NumMin(o, w, "heat", 0, 0, false);
		d.fires.push_back(f);
	}
	for (size_t i = 0; i < Arr(cb, "alarms", "cabin").size(); i++) {
		const json& o = cb["alarms"][i]; std::string w = "cabin." + At("alarms", i);
		AlarmDesc a; a.id = Str(o, w, "id", true); a.text = Str(o, w, "text");
		a.control = Str(o, w, "control"); controls.Need(w, "control", a.control);
		a.warning = Int(o, w, "warning", 0, 0, 1) != 0;
		d.alarms.push_back(a);
	}

	if (const json* p = Find(j, "presets")) {
		if (!p->is_object()) Fail("presets", "must be an object");
		for (auto it = p->begin(); it != p->end(); ++it) {
			std::string w = "presets." + it.key();
			if (!it->is_object()) Fail(w, "must be an object of control values");
			auto& m = d.presets[it.key()];
			for (auto c = it->begin(); c != it->end(); ++c) {
				controls.Need(w, "control", c.key());
				if (!c->is_number()) Fail(w + "." + c.key(), "must be a number");
				m[c.key()] = c->get<double>();
			}
		}
	}
	if (const json* a = Find(j, "alerts")) {
		if (!a->is_object()) Fail("alerts", "must be an object");
		for (auto it = a->begin(); it != a->end(); ++it) {
			std::string w = "alerts." + it.key();
			if (!it->is_object()) Fail(w, "must be an object of thresholds");
			for (auto c = it->begin(); c != it->end(); ++c) {
				if (!c->is_number()) Fail(w + "." + c.key(), "must be a number");
				d.alertOverrides[it.key()][c.key()] = c->get<double>();
			}
		}
	}
}

} // namespace

bool LoadDescription(const std::string& jsonText, Description& out, std::string& error)
{
	try {
		json j = json::parse(jsonText);
		Description d;
		Parse(j, d);
		out = std::move(d);
		error.clear();
		return true;
	} catch (const DescError& e) {
		error = e.msg;
	} catch (const json::exception& e) {
		error = std::string("JSON: ") + e.what();
	} catch (const std::exception& e) {
		error = e.what();
	}
	return false;
}

bool LoadDescriptionFile(const std::string& path, Description& out, std::string& error)
{
	std::ifstream f(path);
	if (!f) { error = "cannot open " + path; return false; }
	std::stringstream ss; ss << f.rdbuf();
	if (!LoadDescription(ss.str(), out, error)) { error = path + ": " + error; return false; }
	return true;
}

} // namespace osys
