// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// VesselDef: parse, validate and write vessel definitions (see VesselDef.h,
// Doc/VesselDef.md).

#include "VesselDef.h"
#include "VesselDefLogic.h"
#include "VesselDefFx.h" // (fx lane)
#include "VesselDefExpr.h"
#include "VesselDefStack.h"
#include "VesselDefCockpit.h" // [panels] // [stacks]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

namespace vdef {

const char *const RCS_GROUPS[12] = {
	"pitchup", "pitchdown", "yawleft", "yawright", "bankleft", "bankright",
	"right", "left", "up", "down", "forward", "back"
};

std::string ToString (const Finding &f)
{
	static const char *lvl[3] = { "error", "warning", "info" };
	std::string s = lvl[f.level];
	if (!f.path.empty()) s += " [" + f.path + "]";
	return s + ": " + f.message;
}

bool HasErrors (const std::vector<Finding> &f)
{
	for (const auto &x : f) if (x.level == Finding::ERROR) return true;
	return false;
}

bool BodyAero::Empty () const
{
	return !cw && !wingAspect && !wingEffectiveness && !crossSections && !rotDrag
		&& !pitchMomentScale && !yawMomentScale && !trimScale && extra.empty();
}

const Part *VesselDef::FindPart (const std::string &id) const
{
	for (const auto &p : parts) if (p.id == id) return &p;
	return nullptr;
}
const Tank *VesselDef::FindTank (const std::string &id) const
{
	for (const auto &t : tanks) if (t.id == id) return &t;
	return nullptr;
}
const Thruster *VesselDef::FindThruster (const std::string &id) const
{
	for (const auto &t : thrusters) if (t.id == id) return &t;
	return nullptr;
}
const Animation *VesselDef::FindAnimation (const std::string &id) const
{
	for (const auto &a : animations) if (a.id == id) return &a;
	return nullptr;
}
const Switch *VesselDef::FindSwitch (const std::string &id) const
{
	for (const auto &s : switches) if (s.id == id) return &s;
	return nullptr;
}
const Action *VesselDef::FindAction (const std::string &id) const
{
	for (const auto &a : actions) if (a.id == id) return &a;
	return nullptr;
}

// =====================================================================
// Reading

namespace {

struct Ctx {
	std::vector<Finding> &f;
	bool ok = true;
	void Error (const std::string &path, const std::string &msg) { f.push_back({Finding::ERROR, path, msg}); ok = false; }
	void Warn (const std::string &path, const std::string &msg) { f.push_back({Finding::WARNING, path, msg}); }
	void Info (const std::string &path, const std::string &msg) { f.push_back({Finding::INFO, path, msg}); }
};

std::string Join (const std::string &a, const std::string &b)
{
	return a.empty() ? b : a + "/" + b;
}

// one JSON object being read: known keys are taken, the rest is "extra"
class Obj {
public:
	Obj (const json &j, std::string path, Ctx &c): j(j), path(std::move(path)), c(c) {}

	bool Has (const char *k) const { return j.contains(k); }
	const json *Get (const char *k) { used.insert(k); auto it = j.find(k); return it == j.end() ? nullptr : &*it; }
	std::string P (const char *k) const { return Join(path, k); }

	bool Num (const char *k, double &v, bool req = false) {
		const json *x = Get(k);
		if (!x || x->is_null()) { if (req) c.Error(P(k), "missing (a number)"); return false; }
		if (!x->is_number()) { c.Error(P(k), "must be a number"); return false; }
		v = x->get<double>();
		if (!std::isfinite(v)) { c.Error(P(k), "must be finite"); return false; }
		return true;
	}
	bool Num (const char *k, std::optional<double> &v) {
		double d; if (Num(k, d)) { v = d; return true; } return false;
	}
	bool Int (const char *k, int &v, bool req = false) {
		const json *x = Get(k);
		if (!x || x->is_null()) { if (req) c.Error(P(k), "missing (an integer)"); return false; }
		if (!x->is_number_integer()) { c.Error(P(k), "must be an integer"); return false; }
		v = x->get<int>();
		return true;
	}
	bool Bool (const char *k, bool &v) {
		const json *x = Get(k);
		if (!x || x->is_null()) return false;
		if (!x->is_boolean()) { c.Error(P(k), "must be true or false"); return false; }
		v = x->get<bool>();
		return true;
	}
	bool Str (const char *k, std::string &v, bool req = false) {
		const json *x = Get(k);
		if (!x || x->is_null()) { if (req) c.Error(P(k), "missing (a string)"); return false; }
		if (!x->is_string()) { c.Error(P(k), "must be a string"); return false; }
		v = x->get<std::string>();
		return true;
	}
	template<size_t N> bool Arr (const char *k, std::array<double, N> &v, bool req = false) {
		const json *x = Get(k);
		if (!x || x->is_null()) { if (req) c.Error(P(k), "missing (an array of " + std::to_string(N) + " numbers)"); return false; }
		return ArrOf(*x, P(k), v);
	}
	template<size_t N> bool Arr (const char *k, std::optional<std::array<double, N>> &v) {
		std::array<double, N> a; if (Arr(k, a)) { v = a; return true; } return false;
	}
	template<size_t N> bool ArrOf (const json &x, const std::string &p, std::array<double, N> &v) {
		if (!x.is_array() || x.size() != N) { c.Error(p, "must be an array of " + std::to_string(N) + " numbers"); return false; }
		for (size_t i = 0; i < N; i++) {
			if (!x[i].is_number()) { c.Error(p, "must be an array of " + std::to_string(N) + " numbers"); return false; }
			v[i] = x[i].get<double>();
		}
		return true;
	}
	bool StrList (const char *k, std::vector<std::string> &v) {
		const json *x = Get(k);
		if (!x || x->is_null()) return false;
		return StrListOf(*x, P(k), v);
	}
	bool StrListOf (const json &x, const std::string &p, std::vector<std::string> &v) {
		if (!x.is_array()) { c.Error(p, "must be an array of strings"); return false; }
		for (const auto &e : x) {
			if (!e.is_string()) { c.Error(p, "must be an array of strings"); return false; }
			v.push_back(e.get<std::string>());
		}
		return true;
	}
	// array of objects; f(object, path) for each
	void List (const char *k, const std::function<void(const json &, const std::string &)> &fn) {
		const json *x = Get(k);
		if (!x || x->is_null()) return;
		if (!x->is_array()) { c.Error(P(k), "must be an array"); return; }
		for (size_t i = 0; i < x->size(); i++) {
			const json &e = (*x)[i];
			// the path names the element by its id where it has one
			std::string p = P(k) + "/";
			if (e.is_object() && e.contains("id") && e["id"].is_string()) p += e["id"].get<std::string>();
			else p += "#" + std::to_string(i);
			if (!e.is_object()) { c.Error(p, "must be an object"); continue; }
			fn(e, p);
		}
	}
	bool Sub (const char *k, const std::function<void(const json &, const std::string &)> &fn) {
		const json *x = Get(k);
		if (!x || x->is_null()) return false;
		if (!x->is_object()) { c.Error(P(k), "must be an object"); return false; }
		fn(*x, P(k));
		return true;
	}
	json Rest () const {
		json r = json::object();
		for (auto it = j.begin(); it != j.end(); ++it)
			if (!used.count(it.key())) r[it.key()] = it.value();
		return r;
	}

	const json &j;
	std::string path;
	Ctx &c;
	std::set<std::string> used;
};

void ReadMeta (const json &j, const std::string &p, Ctx &c, Meta &m)
{
	Obj o(j, p, c);
	o.Str("title", m.title);
	o.Str("description", m.description);
	o.Str("author", m.author);
	o.Str("thumbnail", m.thumbnail);
	o.StrList("tags", m.tags);
	o.Bool("focusable", m.focusable);
	m.extra = o.Rest();
}

void ReadPart (const json &j, const std::string &p, Ctx &c, Part &x)
{
	Obj o(j, p, c);
	for (auto it = j.begin(); it != j.end(); ++it) x.given.push_back(it.key());
	o.Str("id", x.id, true);
	o.Str("parent", x.parent);
	o.Sub("attach", [&](const json &a, const std::string &ap) { // [parts]
		Obj ao(a, ap, c);
		std::string to;
		if (ao.Str("to", to, true)) {
			if (!x.parent.empty() && x.parent != to) c.Error(ap + "/to", "differs from \"parent\" (\"" + x.parent + "\")");
			x.parent = to;
		}
		ao.Str("node", x.attachNode);
		ao.Str("at", x.attachAt);
		x.attachObj = true;
		x.attachExtra = ao.Rest(); // (unknown keys of attach: kept)
	});
	o.Str("mirrorOf", x.mirrorOf);
	o.Str("mesh", x.mesh);
	o.Arr("pos", x.pos);
	o.Arr("rot", x.rot);
	o.Num("scale", x.scale);
	o.List("nodes", [&](const json &e, const std::string &ep) {
		Node n; Obj no(e, ep, c);
		no.Str("id", n.id, true);
		no.Arr("pos", n.pos, true);
		no.Arr("dir", n.dir);
		no.Arr("up", n.up);
		no.Num("size", n.size);
		n.extra = no.Rest();
		x.nodes.push_back(std::move(n));
	});
	o.Str("visibility", x.visibility);
	o.Num("mass", x.mass);
	o.Arr("cg", x.cg);
	if (const json *in = o.Get("inertia")) {
		if (in->is_string()) {
			if (in->get<std::string>() == "auto") x.inertiaAuto = true;
			else c.Error(o.P("inertia"), "must be \"auto\" or an array of 3 numbers");
		} else if (!in->is_null()) {
			Vec3 v; if (o.ArrOf(*in, o.P("inertia"), v)) x.inertia = v;
		}
	}
	if (const json *co = o.Get("collision")) {
		if (co->is_string()) {
			x.collision = co->get<std::string>();
			if (x.collision != "auto" && x.collision != "none") c.Error(o.P("collision"), "must be \"auto\", \"none\" or {\"hulls\": [...]}");
		} else if (co->is_object()) {
			x.collision = "hulls";
			Obj ho(*co, o.P("collision"), c);
			const json *hl = ho.Get("hulls");
			if (!hl || !hl->is_array() || hl->empty()) c.Error(ho.P("hulls"), "must be an array of hulls (each an array of points)");
			else for (size_t i = 0; i < hl->size(); i++) {
				std::string hp = ho.P("hulls") + "/#" + std::to_string(i);
				const json &h = (*hl)[i];
				if (!h.is_array() || h.empty()) { c.Error(hp, "must be an array of points"); continue; }
				std::vector<Vec3> pts;
				for (const json &q : h) { Vec3 v; if (ho.ArrOf(q, hp, v)) pts.push_back(v); }
				x.hulls.push_back(std::move(pts));
			}
			x.collisionExtra = ho.Rest();
		} else if (!co->is_null()) c.Error(o.P("collision"), "must be \"auto\", \"none\" or {\"hulls\": [...]}");
	}
	if (const json *dr = o.Get("drag")) {
		if (dr->is_string()) {
			if (dr->get<std::string>() != "auto") c.Error(o.P("drag"), "must be \"auto\" or {\"cw\", \"area\"}");
		} else if (dr->is_object()) {
			PartDrag d; Obj d_(*dr, o.P("drag"), c);
			d_.Num("cw", d.cw, true); d_.Num("area", d.area, true); d_.Arr("ref", d.ref);
			d.extra = d_.Rest();
			x.drag = d;
		} else if (!dr->is_null()) c.Error(o.P("drag"), "must be \"auto\" or {\"cw\", \"area\"}");
	}
	o.Sub("structure", [&](const json &st, const std::string &sp) {
		Obj so(st, sp, c);
		so.Num("strength", x.structure.strength);
		so.Num("loadFactor", x.structure.loadFactor);
		so.Num("maxTemp", x.structure.maxTemp);
		so.Bool("leaf", x.structure.leaf);
		x.structure.extra = so.Rest();
	});
	x.extra = o.Rest();
}

void ReadTank (const json &j, const std::string &p, Ctx &c, Tank &x)
{
	Obj o(j, p, c);
	o.Str("id", x.id, true);
	o.Num("capacity", x.capacity, true);
	o.Num("efficiency", x.efficiency);
	o.Num("initial", x.initial);
	x.extra = o.Rest();
}

void ReadStreamSpec (const json &j, const std::string &p, Ctx &c, StreamSpec &s)
{
	Obj o(j, p, c);
	o.Num("size", s.size); o.Num("rate", s.rate); o.Num("v0", s.v0); o.Num("spread", s.spread);
	o.Num("lifetime", s.lifetime); o.Num("growth", s.growth); o.Num("atmSlowdown", s.atmSlowdown);
	o.Str("lighting", s.lighting); o.Str("levelMap", s.levelMap);
	o.Num("lmin", s.lmin); o.Num("lmax", s.lmax);
	o.Str("atmMap", s.atmMap); o.Num("amin", s.amin); o.Num("amax", s.amax);
	o.Str("texture", s.texture);
	s.extra = o.Rest();
}

void ReadThruster (const json &j, const std::string &p, Ctx &c, Thruster &x)
{
	Obj o(j, p, c);
	o.Str("id", x.id, true);
	o.Str("part", x.part); // [m0]
	o.Arr("pos", x.pos, true);
	o.Arr("dir", x.dir, true);
	o.Num("thrust", x.thrust, true);
	o.Num("isp", x.isp, true);
	o.Num("ispRef", x.ispRef);
	o.Num("pRef", x.pRef);
	o.Num("minLevel", x.minLevel); // [m2a]
	o.Str("tank", x.tank);
	o.List("exhausts", [&](const json &e, const std::string &ep) {
		Exhaust ex; Obj eo(e, ep, c);
		eo.Num("length", ex.length, true); eo.Num("width", ex.width, true);
		eo.Arr("pos", ex.pos); eo.Arr("dir", ex.dir);
		eo.Num("offset", ex.offset); eo.Num("modulate", ex.modulate);
		eo.Str("texture", ex.texture);
		eo.Str("level", ex.level);
		ex.extra = eo.Rest();
		x.exhausts.push_back(std::move(ex));
	});
	o.List("streams", [&](const json &e, const std::string &ep) {
		Stream st; Obj so(e, ep, c);
		so.Arr("pos", st.pos); so.Arr("dir", st.dir);
		if (!so.Sub("spec", [&](const json &sj, const std::string &sp) { ReadStreamSpec(sj, sp, c, st.spec); }))
			c.Error(so.P("spec"), "missing (an object)");
		so.Str("level", st.level);
		st.extra = so.Rest();
		x.streams.push_back(std::move(st));
	});
	x.extra = o.Rest();
}

void ReadGroups (const json &j, const std::string &p, Ctx &c, Groups &g)
{
	Obj o(j, p, c);
	o.StrList("main", g.main);
	o.StrList("retro", g.retro);
	o.StrList("hover", g.hover);
	o.Sub("rcs", [&](const json &r, const std::string &rp) {
		Obj ro(r, rp, c);
		for (const char *k : RCS_GROUPS) {
			std::vector<std::string> v;
			if (ro.StrList(k, v)) g.rcs[k] = v;
		}
		json rest = ro.Rest();
		for (auto it = rest.begin(); it != rest.end(); ++it)
			c.Error(Join(rp, it.key()), "not an RCS group (pitchup, pitchdown, yawleft, yawright, bankleft, bankright, right, left, up, down, forward, back)");
	});
	o.Sub("user", [&](const json &u, const std::string &up) {
		for (auto it = u.begin(); it != u.end(); ++it) {
			std::vector<std::string> v;
			Obj dummy(u, up, c);
			if (dummy.StrListOf(it.value(), Join(up, it.key()), v)) g.user.emplace_back(it.key(), v);
		}
	});
	g.extra = o.Rest();
}

void ReadAero (const json &j, const std::string &p, Ctx &c, Aero &a)
{
	Obj o(j, p, c);
	o.List("airfoils", [&](const json &e, const std::string &ep) {
		Airfoil af; Obj ao(e, ep, c);
		ao.Str("id", af.id, true);
		ao.Str("part", af.part); // [m0]
		ao.Str("orientation", af.orientation);
		ao.Arr("ref", af.ref, true);
		ao.Num("chord", af.chord, true); ao.Num("area", af.area, true); ao.Num("aspect", af.aspect, true);
		const json *m = ao.Get("model");
		if (!m) c.Error(ao.P("model"), "missing (an object with a \"type\")");
		else if (!m->is_object() || !m->contains("type") || !(*m)["type"].is_string()) c.Error(ao.P("model"), "must be an object with a \"type\"");
		else af.model = *m;
		af.extra = ao.Rest();
		a.airfoils.push_back(std::move(af));
	});
	o.List("surfaces", [&](const json &e, const std::string &ep) {
		Surface s; Obj so(e, ep, c);
		so.Str("id", s.id, true); so.Str("part", s.part); so.Str("type", s.type, true); // ([m0] part)
		so.Num("area", s.area, true); so.Num("dcl", s.dcl, true);
		so.Arr("ref", s.ref, true);
		so.Str("axis", s.axis); so.Num("delay", s.delay); so.Str("anim", s.anim);
		s.extra = so.Rest();
		a.surfaces.push_back(std::move(s));
	});
	o.List("dragElements", [&](const json &e, const std::string &ep) {
		DragElement d; Obj d_(e, ep, c);
		d_.Str("id", d.id, true); d_.Str("part", d.part); d_.Num("factor", d.factor, true); d_.Arr("ref", d.ref, true); // ([m0] part)
		d_.Str("channel", d.channel); d_.Num("value", d.value);
		d.extra = d_.Rest();
		a.dragElements.push_back(std::move(d));
	});
	o.Sub("body", [&](const json &b, const std::string &bp) {
		Obj bo(b, bp, c);
		bo.Arr("cw", a.body.cw);
		bo.Num("wingAspect", a.body.wingAspect);
		bo.Num("wingEffectiveness", a.body.wingEffectiveness);
		bo.Arr("crossSections", a.body.crossSections);
		bo.Arr("rotDrag", a.body.rotDrag);
		bo.Num("pitchMomentScale", a.body.pitchMomentScale);
		bo.Num("yawMomentScale", a.body.yawMomentScale);
		bo.Num("trimScale", a.body.trimScale);
		a.body.extra = bo.Rest();
	});
	a.extra = o.Rest();
}

void ReadGear (const json &j, const std::string &p, Ctx &c, Gear &g)
{
	Obj o(j, p, c);
	o.List("sets", [&](const json &e, const std::string &ep) {
		TouchdownSet s; Obj so(e, ep, c);
		so.Str("id", s.id, true);
		so.Str("when", s.when);
		bool nws; if (so.Bool("nosewheelSteering", nws)) s.nosewheelSteering = nws;
		const json *pts = so.Get("points");
		if (!pts) c.Error(so.P("points"), "missing (an array of points)");
		else if (!pts->is_array()) c.Error(so.P("points"), "must be an array of points");
		else for (size_t i = 0; i < pts->size(); i++) {
			std::string pp = so.P("points") + "/#" + std::to_string(i);
			if (!(*pts)[i].is_object()) { c.Error(pp, "must be an object"); continue; }
			TouchdownPoint t; Obj to((*pts)[i], pp, c);
			to.Str("part", t.part); // [parts]
			to.Arr("pos", t.pos, true);
			to.Num("stiffness", t.stiffness, true); to.Num("damping", t.damping, true);
			to.Num("mu", t.mu); to.Num("muLng", t.muLng);
			t.extra = to.Rest();
			s.points.push_back(std::move(t));
		}
		s.extra = so.Rest();
		g.sets.push_back(std::move(s));
	});
	o.Num("wheelBrake", g.wheelBrake);
	bool b; if (o.Bool("nosewheelSteering", b)) g.nosewheelSteering = b;
	g.extra = o.Rest();
}

void ReadLight (const json &j, const std::string &p, Ctx &c, Light &l)
{
	Obj o(j, p, c);
	o.Str("id", l.id, true);
	o.Str("part", l.part); // [m0]
	o.Str("type", l.type, true);
	o.Arr("pos", l.pos, true);
	if (o.Has("on") && o.j["on"].is_string()) o.Str("on", l.onWhen); // (a channel expression)
	else o.Bool("on", l.on);
	if (l.type == "beacon") {
		o.Str("shape", l.shape); o.Arr("colour", l.colour);
		o.Num("size", l.size); o.Num("falloff", l.falloff);
		o.Num("period", l.period); o.Num("duration", l.duration); o.Num("tofs", l.tofs);
	} else {
		if (l.type == "spot") { o.Arr("dir", l.dir, true); o.Num("umbra", l.umbra); o.Num("penumbra", l.penumbra); }
		o.Num("range", l.range); o.Arr("attenuation", l.attenuation);
		o.Arr("diffuse", l.diffuse); o.Arr("specular", l.specular); o.Arr("ambient", l.ambient);
		if (o.Has("intensity") && o.j["intensity"].is_string()) o.Str("intensity", l.intensityChannel);
		else o.Num("intensity", l.intensity);
		o.Str("visibility", l.visibility);
	}
	l.extra = o.Rest();
}

void ReadAnimation (const json &j, const std::string &p, Ctx &c, Animation &a)
{
	Obj o(j, p, c);
	o.Str("id", a.id, true);
	o.Num("initial", a.initial);
	o.Num("start", a.start);
	o.Num("duration", a.duration);
	o.Bool("loop", a.loop);
	o.Str("sound", a.sound);
	o.Num("soundLevel", a.soundLevel);
	o.Str("legacyKey", a.legacyKey);
	o.List("components", [&](const json &e, const std::string &ep) {
		AnimComponent k; Obj ko(e, ep, c);
		ko.Str("id", k.id); ko.Str("part", k.part);
		if (const json *g = ko.Get("groups")) {
			if (!g->is_array()) c.Error(ko.P("groups"), "must be an array of mesh group labels or indices");
			else for (const auto &gi : *g) {
				if (gi.is_string()) { k.groupLabels.push_back(gi.get<std::string>()); continue; }
				if (!gi.is_number_integer() || gi.get<int>() < 0) { c.Error(ko.P("groups"), "must be an array of mesh group labels (strings) or indices (integers >= 0)"); break; }
				k.groups.push_back(gi.get<int>());
			}
		}
		ko.Str("type", k.type, true);
		if (k.type == "rotate") { ko.Arr("ref", k.ref, true); ko.Arr("axis", k.axis, true); ko.Num("angle", k.angle, true); }
		else if (k.type == "translate") ko.Arr("shift", k.shift, true);
		else if (k.type == "scale") { ko.Arr("ref", k.ref, true); ko.Arr("scale", k.scale, true); }
		std::array<double, 2> r{0, 1};
		if (ko.Arr("range", r)) { k.range[0] = r[0]; k.range[1] = r[1]; }
		ko.Str("parent", k.parent);
		k.extra = ko.Rest();
		a.components.push_back(std::move(k));
	});
	a.extra = o.Rest();
}

void ReadSwitch (const json &j, const std::string &p, Ctx &c, Switch &w)
{
	Obj o(j, p, c);
	o.Str("id", w.id, true);
	o.Str("label", w.label);
	o.Num("initial", w.initial);
	o.Int("positions", w.positions);
	w.extra = o.Rest();
}

void ReadState (const json &j, const std::string &p, Ctx &c, State &s)
{
	Obj o(j, p, c);
	o.Str("id", s.id, true);
	o.Str("label", s.label);
	o.Str("type", s.type);
	if (o.Has("initial") && o.j["initial"].is_boolean()) { bool b = false; o.Bool("initial", b); s.initial = b ? 1 : 0; }
	else o.Num("initial", s.initial);
	o.Bool("saved", s.saved);
	s.extra = o.Rest();
}

void ReadEffect (const json &j, const std::string &p, Ctx &c, ActionEffect &e)
{
	Obj o(j, p, c);
	if (const char *sop = stack::ActionOp(j)) { // [stacks] a staging effect (VesselDefStack.cpp): its value kept as written
		e.op = sop;
		e.target = o.Get(sop)->dump();
		e.extra = o.Rest();
		return;
	}
	static const char *ops[] = {"toggle", "set", "play", "stop", "thrusterGroup", "lua"};
	for (const char *op : ops) {
		if (!o.Has(op)) continue;
		if (!e.op.empty()) { c.Error(p, std::string("one of toggle, set, play, stop, thrusterGroup, lua per effect (also \"") + op + "\")"); break; }
		e.op = op;
		o.Str(op, e.target, true);
	}
	if (e.op.empty()) c.Error(p, "needs one of toggle, set, play, stop, thrusterGroup, lua");
	o.Num("value", e.value);
	o.Num("add", e.add);
	if (o.Has("level")) o.Num("level", e.value); // (thrusterGroup: "level" is "value")
	e.extra = o.Rest();
}

void ReadAction (const json &j, const std::string &p, Ctx &c, Action &a)
{
	Obj o(j, p, c);
	o.Str("id", a.id, true);
	o.Str("label", a.label);
	if (const json *k = o.Get("key")) {
		if (k->is_string()) a.keys.push_back(k->get<std::string>());
		else o.StrListOf(*k, o.P("key"), a.keys);
	}
	if (const json *d = o.Get("do")) {
		if (d->is_object()) { ActionEffect e; ReadEffect(*d, o.P("do"), c, e); a.effects.push_back(std::move(e)); }
		else if (d->is_array()) {
			a.doList = true;
			for (size_t i = 0; i < d->size(); i++) {
				std::string ep = o.P("do") + "/#" + std::to_string(i);
				if (!(*d)[i].is_object()) { c.Error(ep, "must be an object"); continue; }
				ActionEffect e; ReadEffect((*d)[i], ep, c, e); a.effects.push_back(std::move(e));
			}
		} else c.Error(o.P("do"), "must be an object or an array of objects");
	} else c.Error(o.P("do"), "missing (what the action does)");
	o.Str("enabledWhen", a.enabledWhen);
	o.Str("event", a.event);
	a.extra = o.Rest();
}

} // namespace

bool Parse (const std::string &text, VesselDef &def, std::vector<Finding> &findings)
{
	def = VesselDef();
	Ctx c{findings};
	json j;
	try {
		j = json::parse(text, nullptr, true, true); // (comments allowed)
	} catch (const json::parse_error &e) {
		c.Error("", std::string("JSON syntax: ") + e.what());
		return false;
	}
	if (!j.is_object()) { c.Error("", "the definition must be a JSON object"); return false; }

	Obj o(j, "", c);
	if (!o.Int("format", def.format, true)) return false;
	if (def.format < 1 || def.format > FORMAT_VERSION) {
		c.Error("format", "format " + std::to_string(def.format) + " is not supported (this build reads 1.." + std::to_string(FORMAT_VERSION) + ")");
		return false;
	}
	o.Str("class", def.className, true);
	o.Sub("meta", [&](const json &x, const std::string &p) { ReadMeta(x, p, c, def.meta); });
	o.StrList("requires", def.requires_);
	o.Num("size", def.size);
	o.Num("clipRadius", def.clipRadius);
	o.Arr("albedo", def.albedo);
	o.List("parts", [&](const json &x, const std::string &p) { Part v; ReadPart(x, p, c, v); def.parts.push_back(std::move(v)); });
	o.List("tanks", [&](const json &x, const std::string &p) { Tank v; ReadTank(x, p, c, v); def.tanks.push_back(std::move(v)); });
	o.List("thrusters", [&](const json &x, const std::string &p) { Thruster v; ReadThruster(x, p, c, v); def.thrusters.push_back(std::move(v)); });
	o.Sub("groups", [&](const json &x, const std::string &p) { ReadGroups(x, p, c, def.groups); });
	o.Sub("aero", [&](const json &x, const std::string &p) { ReadAero(x, p, c, def.aero); });
	o.Sub("gear", [&](const json &x, const std::string &p) { ReadGear(x, p, c, def.gear); });
	o.List("docks", [&](const json &x, const std::string &p) {
		Dock d; Obj d_(x, p, c);
		d_.Str("id", d.id, true); d_.Str("part", d.part); d_.Arr("pos", d.pos, true); // ([m0] part)
		d_.Arr("dir", d.dir); d_.Arr("rot", d.rot); // (dir default [0,0,1], rot [0,1,0])
		d_.Bool("ids", d.ids);
		int ch; if (d_.Int("idsChannel", ch)) d.idsChannel = ch;
		d_.Str("requires", d.requires_);
		d.extra = d_.Rest();
		def.docks.push_back(std::move(d));
	});
	o.List("attachments", [&](const json &x, const std::string &p) {
		Attachment a; Obj a_(x, p, c);
		a_.Str("id", a.id, true); a_.Str("part", a.part); a_.Bool("toParent", a.toParent); // ([m0] part)
		a_.Arr("pos", a.pos, true); a_.Arr("dir", a.dir); a_.Arr("rot", a.rot); // (dir default [0,0,1], rot [0,1,0])
		a_.Str("tag", a.tag); a_.Bool("loose", a.loose);
		a.extra = a_.Rest();
		def.attachments.push_back(std::move(a));
	});
	o.List("lights", [&](const json &x, const std::string &p) { Light v; ReadLight(x, p, c, v); def.lights.push_back(std::move(v)); });
	o.List("animations", [&](const json &x, const std::string &p) { Animation v; ReadAnimation(x, p, c, v); def.animations.push_back(std::move(v)); });
	o.List("switches", [&](const json &x, const std::string &p) { Switch v; ReadSwitch(x, p, c, v); def.switches.push_back(std::move(v)); });
	o.List("states", [&](const json &x, const std::string &p) { State v; ReadState(x, p, c, v); def.states.push_back(std::move(v)); });
	o.List("actions", [&](const json &x, const std::string &p) { Action v; ReadAction(x, p, c, v); def.actions.push_back(std::move(v)); });
	o.Sub("cockpit", [&](const json &x, const std::string &p) {
		Obj co(x, p, c);
		co.Sub("camera", [&](const json &cam, const std::string &cp) {
			Obj ca(cam, cp, c);
			ca.Str("part", def.cockpit.cameraPart); // [m0]
			ca.Arr("pos", def.cockpit.cameraPos); ca.Arr("dir", def.cockpit.cameraDir);
			def.cockpit.cameraExtra = ca.Rest();
		});
		def.cockpit.extra = co.Rest();
	});
	def.extra = o.Rest();
	return c.ok;
}

bool ParseFile (const std::string &path, VesselDef &def, std::vector<Finding> &findings)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) { findings.push_back({Finding::ERROR, "", "cannot open " + path}); return false; }
	std::stringstream ss; ss << f.rdbuf();
	return Parse(ss.str(), def, findings);
}

// =====================================================================
// [parts] Placements
Vec3 Placement::Apply (const Vec3 &p) const
{
	return { pos[0] + lin[0]*p[0] + lin[1]*p[1] + lin[2]*p[2],
	         pos[1] + lin[3]*p[0] + lin[4]*p[1] + lin[5]*p[2],
	         pos[2] + lin[6]*p[0] + lin[7]*p[1] + lin[8]*p[2] };
}

Vec3 Placement::Unapply (const Vec3 &p) const
{
	// (rot^T (p - pos) / scale: rot is orthonormal, mirrored or not)
	Vec3 q{p[0] - pos[0], p[1] - pos[1], p[2] - pos[2]};
	return { (rot[0]*q[0] + rot[3]*q[1] + rot[6]*q[2]) / scale,
	         (rot[1]*q[0] + rot[4]*q[1] + rot[7]*q[2]) / scale,
	         (rot[2]*q[0] + rot[5]*q[1] + rot[8]*q[2]) / scale };
}

Vec3 Placement::ApplyDir (const Vec3 &d) const
{
	return { rot[0]*d[0] + rot[1]*d[1] + rot[2]*d[2],
	         rot[3]*d[0] + rot[4]*d[1] + rot[5]*d[2],
	         rot[6]*d[0] + rot[7]*d[1] + rot[8]*d[2] };
}

Vec3 Placement::UnapplyDir (const Vec3 &d) const // [m0]
{
	return { rot[0]*d[0] + rot[3]*d[1] + rot[6]*d[2],
	         rot[1]*d[0] + rot[4]*d[1] + rot[7]*d[2],
	         rot[2]*d[0] + rot[5]*d[1] + rot[8]*d[2] };
}

namespace {
Mat3 MatMul (const Mat3 &a, const Mat3 &b)
{
	Mat3 r{};
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++)
			for (int k = 0; k < 3; k++) r[i*3 + j] += a[i*3 + k] * b[k*3 + j];
	return r;
}
Mat3 Transpose (const Mat3 &a) { return {a[0], a[3], a[6], a[1], a[4], a[7], a[2], a[5], a[8]}; }
const Mat3 MIRROR{-1, 0, 0, 0, 1, 0, 0, 0, 1}; // (in the x = 0 plane)
}

Mat3 RotationDeg (const Vec3 &r)
{
	const double D = 3.14159265358979323846 / 180.0;
	double cx = std::cos(r[0]*D), sx = std::sin(r[0]*D), cy = std::cos(r[1]*D), sy = std::sin(r[1]*D), cz = std::cos(r[2]*D), sz = std::sin(r[2]*D);
	Mat3 Rx{1, 0, 0, 0, cx, -sx, 0, sx, cx};
	Mat3 Ry{cy, 0, sy, 0, 1, 0, -sy, 0, cy};
	Mat3 Rz{cz, -sz, 0, sz, cz, 0, 0, 0, 1};
	return MatMul(Rz, MatMul(Ry, Rx));
}

bool FromLinear (const Mat3 &L, Vec3 &r, double &scale)
{
	double det = L[0]*(L[4]*L[8] - L[5]*L[7]) - L[1]*(L[3]*L[8] - L[5]*L[6]) + L[2]*(L[3]*L[7] - L[4]*L[6]);
	if (det <= 0) return false;
	scale = std::cbrt(det);
	Mat3 R;
	for (int i = 0; i < 9; i++) R[i] = L[i] / scale;
	Mat3 RtR = MatMul(Transpose(R), R);
	for (int i = 0; i < 9; i++) if (std::fabs(RtR[i] - (i % 4 == 0 ? 1.0 : 0.0)) > 1e-6) return false;
	const double D = 180.0 / 3.14159265358979323846;
	// (R = Rz Ry Rx: R31 = -sin y, R32 = cos y sin x, R33 = cos y cos x, R21 = sin z cos y, R11 = cos z cos y)
	double sy = std::max(-1.0, std::min(1.0, -R[6]));
	r[1] = std::asin(sy) * D;
	if (std::fabs(sy) < 0.999999) {
		r[0] = std::atan2(R[7], R[8]) * D;
		r[2] = std::atan2(R[3], R[0]) * D;
	} else { // (gimbal lock: x and z turn about one axis)
		r[0] = std::atan2(-R[5], R[4]) * D;
		r[2] = 0;
	}
	for (double &a : r) if (std::fabs(a) < 1e-9) a = 0;
	return true;
}

const Part &DataOf (const VesselDef &def, const Part &p)
{
	if (p.mirrorOf.empty()) return p;
	const Part *s = def.FindPart(p.mirrorOf);
	return (s && s->mirrorOf.empty()) ? *s : p;
}

Placement PlacementOf (const VesselDef &def, const Part &p)
{
	const Part &d = DataOf(def, p);
	Placement pl;
	pl.pos = d.pos;
	pl.rot = RotationDeg(d.rot);
	pl.scale = d.scale > 0 ? d.scale : 1.0;
	if (&d != &p) { // (the mirror image of its source)
		pl.pos[0] = -pl.pos[0];
		pl.rot = MatMul(MIRROR, pl.rot);
		pl.mirrored = true;
	}
	for (int i = 0; i < 9; i++) pl.lin[i] = pl.rot[i] * pl.scale;
	return pl;
}

void ResolvePartFrames (VesselDef &def, ElementParts *owners)
{
	// (a part that does not exist: the validator reports it; left in the design frame)
	auto frame = [&](std::string &part, Placement &pl) {
		if (part.empty()) return false;
		const Part *p = def.FindPart(part);
		if (p) pl = PlacementOf(def, *p);
		return p != nullptr;
	};
	for (TouchdownSet &s : def.gear.sets)
		for (size_t k = 0; k < s.points.size(); k++) {
			TouchdownPoint &t = s.points[k];
			Placement pl;
			if (frame(t.part, pl)) {
				t.pos = pl.Apply(t.pos);
				if (owners) owners->touchdown[{s.id, (int)k}] = t.part;
			}
			t.part.clear();
		}
	// [m0] the other elements: positions placed, directions turned (a mirror
	// part's elements as mirror images)
	auto place = [](const Placement &pl, Vec3 &v) { v = pl.Apply(v); };
	auto turn = [](const Placement &pl, Vec3 &v) { v = pl.ApplyDir(v); };
	auto placeJ = [](const Placement &pl, json &o, const char *k, bool dir) { // (a vector inside an extra bag)
		if (!o.is_object() || !o.contains(k)) return;
		json &a = o[k];
		if (!a.is_array() || a.size() != 3 || !a[0].is_number() || !a[1].is_number() || !a[2].is_number()) return;
		Vec3 v{a[0].get<double>(), a[1].get<double>(), a[2].get<double>()};
		v = dir ? pl.ApplyDir(v) : pl.Apply(v);
		a = json::array({v[0], v[1], v[2]});
	};
	for (Thruster &t : def.thrusters) {
		Placement pl;
		if (frame(t.part, pl)) {
			place(pl, t.pos); turn(pl, t.dir);
			for (Exhaust &e : t.exhausts) { if (e.pos) place(pl, *e.pos); if (e.dir) turn(pl, *e.dir); }
			for (Stream &e : t.streams) { if (e.pos) place(pl, *e.pos); if (e.dir) turn(pl, *e.dir); }
			if (t.extra.contains("light")) placeJ(pl, t.extra["light"], "pos", false); // (fx: the engine's light)
			if (owners) owners->thrusters[t.id] = t.part;
		}
		t.part.clear();
	}
	for (Dock &d : def.docks) {
		Placement pl;
		if (frame(d.part, pl)) { place(pl, d.pos); turn(pl, d.dir); turn(pl, d.rot); if (owners) owners->docks[d.id] = d.part; }
		d.part.clear();
	}
	for (Attachment &a : def.attachments) {
		Placement pl;
		if (frame(a.part, pl)) { place(pl, a.pos); turn(pl, a.dir); turn(pl, a.rot); if (owners) owners->attachments[a.id] = a.part; }
		a.part.clear();
	}
	for (Light &l : def.lights) {
		Placement pl;
		if (frame(l.part, pl)) { place(pl, l.pos); turn(pl, l.dir); if (owners) owners->lights[l.id] = l.part; }
		l.part.clear();
	}
	for (Airfoil &a : def.aero.airfoils) {
		Placement pl;
		if (frame(a.part, pl)) { place(pl, a.ref); if (owners) owners->airfoils[a.id] = a.part; }
		a.part.clear();
	}
	for (Surface &a : def.aero.surfaces) {
		Placement pl;
		if (frame(a.part, pl)) { place(pl, a.ref); if (owners) owners->surfaces[a.id] = a.part; }
		a.part.clear();
	}
	for (DragElement &a : def.aero.dragElements) {
		Placement pl;
		if (frame(a.part, pl)) { place(pl, a.ref); if (owners) owners->dragElements[a.id] = a.part; }
		a.part.clear();
	}
	{
		Placement pl;
		if (frame(def.cockpit.cameraPart, pl)) {
			if (def.cockpit.cameraPos) place(pl, *def.cockpit.cameraPos);
			else def.cockpit.cameraPos = pl.pos; // (the part's origin)
			if (def.cockpit.cameraDir) turn(pl, *def.cockpit.cameraDir);
			if (owners) owners->camera = def.cockpit.cameraPart;
		}
		def.cockpit.cameraPart.clear();
	}
}

VesselDef Resolved (const VesselDef &def)
{
	VesselDef r = def;
	ResolvePartFrames(r);
	return r;
}

// =====================================================================
// Mass properties

MassProps ComputeMassProps (const VesselDef &def, const AutoInertia &autoInertia)
{
	MassProps m;
	size_t n = def.parts.size();
	std::vector<Mat3> I(n, Mat3{});  // each part's inertia per unit mass about its cg (design axes)
	m.partCg.assign(n, Vec3{});
	for (size_t i = 0; i < n; i++) {
		const Part &p = def.parts[i];
		const Part &d = DataOf(def, p);
		Placement pl = PlacementOf(def, p);
		Vec3 cen{}; Mat3 Ia{};
		bool autoOk = d.inertiaAuto && autoInertia && autoInertia(d, cen, Ia);
		Vec3 c = pl.pos;
		Vec3 ac = autoOk ? pl.Apply(cen) : pl.pos; // (the solid's centroid)
		if (d.cg) c = pl.Apply(*d.cg); // (the part's frame)
		else if (autoOk) c = ac;
		m.partCg[i] = c;
		if (d.inertia) {
			Mat3 D{(*d.inertia)[0], 0, 0, 0, (*d.inertia)[1], 0, 0, 0, (*d.inertia)[2]};
			I[i] = MatMul(pl.rot, MatMul(D, Transpose(pl.rot)));
		} else if (autoOk) {
			Mat3 R = MatMul(pl.rot, MatMul(Ia, Transpose(pl.rot)));
			double s2 = pl.scale * pl.scale;
			for (int k = 0; k < 9; k++) R[k] *= s2;
			// (about the given cg, if not the centroid)
			double r[3] = {c[0] - ac[0], c[1] - ac[1], c[2] - ac[2]}, r2 = r[0]*r[0] + r[1]*r[1] + r[2]*r[2];
			for (int a = 0; a < 3; a++)
				for (int b = 0; b < 3; b++) R[a*3 + b] += (a == b ? r2 : 0.0) - r[a]*r[b];
			I[i] = R;
		}
		m.mass += d.mass;
		for (int k = 0; k < 3; k++) m.cg[k] += d.mass * c[k];
	}
	if (m.mass <= 0) return m;
	for (int k = 0; k < 3; k++) m.cg[k] /= m.mass;
	Mat3 T{};
	for (size_t i = 0; i < n; i++) {
		double pm = DataOf(def, def.parts[i]).mass;
		const Vec3 &c = m.partCg[i];
		double d[3] = {c[0] - m.cg[0], c[1] - m.cg[1], c[2] - m.cg[2]}, d2 = d[0]*d[0] + d[1]*d[1] + d[2]*d[2];
		for (int a = 0; a < 3; a++)
			for (int b = 0; b < 3; b++)
				T[a*3 + b] += pm * (I[i][a*3 + b] + (a == b ? d2 : 0.0) - d[a]*d[b]);
	}
	for (int k = 0; k < 3; k++) m.pmi[k] = T[k*4] / m.mass;
	// (the products dropped: xy, yz, zx, as positive products sum m x y)
	m.offdiag = {-T[1] / m.mass, -T[5] / m.mass, -T[6] / m.mass};
	return m;
}

// =====================================================================
// Validation

namespace {

double Len (const Vec3 &v) { return std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]); }
Vec3 Sub (const Vec3 &a, const Vec3 &b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
Vec3 Cross (const Vec3 &a, const Vec3 &b) { return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}; }
double Dot (const Vec3 &a, const Vec3 &b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

template<class T> void UniqueIds (const std::vector<T> &v, const std::string &kind, Ctx &c)
{
	std::set<std::string> seen;
	for (size_t i = 0; i < v.size(); i++) {
		const std::string &id = v[i].id;
		std::string p = kind + "/" + (id.empty() ? "#" + std::to_string(i) : id);
		if (id.empty()) c.Error(p, "has no id");
		else if (!seen.insert(id).second) c.Error(p, "duplicate id \"" + id + "\"");
	}
}

bool OneOf (const std::string &s, std::initializer_list<const char *> l)
{
	for (const char *x : l) if (s == x) return true;
	return false;
}

} // namespace

void Validate (const VesselDef &def, std::vector<Finding> &findings)
{
	Ctx c{findings};

	if (def.className.empty()) c.Error("class", "is empty");
	for (const auto &r : def.requires_)
		c.Error("requires", "this build does not provide \"" + r + "\"");
	if (def.size && *def.size <= 0) c.Error("size", "must be > 0");
	if (!def.size) c.Info("size", "not given: the default (10 m) is used");

	// ids
	UniqueIds(def.parts, "parts", c);
	UniqueIds(def.tanks, "tanks", c);
	UniqueIds(def.thrusters, "thrusters", c);
	UniqueIds(def.aero.airfoils, "aero/airfoils", c);
	UniqueIds(def.aero.surfaces, "aero/surfaces", c);
	UniqueIds(def.aero.dragElements, "aero/dragElements", c);
	UniqueIds(def.gear.sets, "gear/sets", c);
	UniqueIds(def.docks, "docks", c);
	UniqueIds(def.attachments, "attachments", c);
	UniqueIds(def.lights, "lights", c);
	UniqueIds(def.animations, "animations", c);
	UniqueIds(def.switches, "switches", c);
	UniqueIds(def.states, "states", c);
	UniqueIds(def.actions, "actions", c);
	// channel expressions
	auto expr = [&](const std::string &path, const std::string &text) {
		std::string why;
		if (!text.empty() && !CheckExpr(def, text, why)) c.Error(path, why);
	};

	// parts: one tree
	int nroot = 0;
	for (const auto &p : def.parts) {
		std::string pp = "parts/" + p.id;
		if (p.id.find_first_of(" \t\r\n") != std::string::npos) c.Error(pp, "a part's id is one word (scenarios name lost parts by it: PART_LOST <id>)");
		if (p.parent.empty()) nroot++;
		else if (!def.FindPart(p.parent)) c.Error(pp + (p.attachObj ? "/attach/to" : "/parent"), "no part \"" + p.parent + "\"");
		else if (p.parent == p.id) c.Error(pp + "/parent", "a part cannot be attached to itself");
		// [parts] mirror images: of a part that is not one itself; they take everything from it
		const Part &d = DataOf(def, p);
		if (!p.mirrorOf.empty()) {
			const Part *s = def.FindPart(p.mirrorOf);
			if (!s) c.Error(pp + "/mirrorOf", "no part \"" + p.mirrorOf + "\"");
			else if (s == &p) c.Error(pp + "/mirrorOf", "a part cannot mirror itself");
			else if (!s->mirrorOf.empty()) c.Error(pp + "/mirrorOf", "\"" + p.mirrorOf + "\" is a mirror image itself: mirror its source");
			for (const std::string &k : p.given)
				if (!OneOf(k, {"id", "mirrorOf", "parent", "attach"}) && OneOf(k, {"mesh", "pos", "rot", "scale", "nodes", "visibility", "mass", "cg",
					"inertia", "collision", "drag", "structure"}))
					c.Error(pp + "/" + k, "a mirror image takes \"" + k + "\" from the part it mirrors");
		}
		if (p.mass < 0) c.Error(pp + "/mass", "must be >= 0");
		if (!(p.scale > 0)) c.Error(pp + "/scale", "must be > 0");
		if (p.mirrorOf.empty()) {
			if (p.mass > 0 && !p.inertia && !p.inertiaAuto) c.Warn(pp + "/inertia", "not given: the part counts as a point mass");
			if (p.inertiaAuto && p.mesh.empty() && p.collision != "hulls") c.Warn(pp + "/inertia", "\"auto\" needs a mesh or collision hulls: the part counts as a point mass");
		}
		if (p.inertia) for (double v : *p.inertia) if (v < 0) { c.Error(pp + "/inertia", "moments must be >= 0"); break; }
		{
			std::stringstream vs(p.visibility);
			std::string tok;
			bool good = !p.visibility.empty();
			while (std::getline(vs, tok, '+'))
				if (!OneOf(tok, {"external", "cockpit", "vc", "always", "never", "extpass"})) good = false;
			if (!good) c.Error(pp + "/visibility", "unknown visibility \"" + p.visibility + "\" (flags external, cockpit, always, vc, never, extpass joined by '+')");
		}
		// [parts] nodes: unique ids, a direction
		UniqueIds(p.nodes, pp + "/nodes", c);
		for (const Node &n : p.nodes) {
			std::string np = pp + "/nodes/" + n.id;
			if (Len(n.dir) < 1e-9) c.Error(np + "/dir", "must not be zero");
			if (n.up && Len(*n.up) < 1e-9) c.Error(np + "/up", "must not be zero");
			else if (n.up && Len(n.dir) > 1e-9 && std::fabs(Dot(*n.up, n.dir)) > 1e-3 * Len(*n.up) * Len(n.dir)) c.Warn(np + "/up", "is not perpendicular to dir");
			if (n.size && *n.size <= 0) c.Error(np + "/size", "must be > 0");
		}
		// [parts] attachment: to a node of the parent; its own node there meets it
		if (!p.attachNode.empty() && p.parent.empty()) c.Error(pp + "/attach/node", "an attachment node needs a part to attach to");
		if (!p.attachAt.empty() && p.attachNode.empty()) c.Error(pp + "/attach/at", "its own node needs the parent's node (attach.node)");
		if (const Part *par = def.FindPart(p.parent)) {
			const Part &pd = DataOf(def, *par);
			const Node *pn = nullptr, *own = nullptr;
			for (const Node &n : pd.nodes) if (n.id == p.attachNode) pn = &n;
			for (const Node &n : d.nodes) if (n.id == p.attachAt) own = &n;
			if (!p.attachNode.empty() && !pn) c.Error(pp + "/attach/node", "part \"" + p.parent + "\" has no node \"" + p.attachNode + "\"");
			if (!p.attachAt.empty() && !own) c.Error(pp + "/attach/at", "the part has no node \"" + p.attachAt + "\"");
			if (pn && own) { // (they meet: same place, facing each other)
				Placement a = PlacementOf(def, *par), b = PlacementOf(def, p);
				Vec3 pa = a.Apply(pn->pos), pb = b.Apply(own->pos);
				double gap = Len(Sub(pa, pb));
				if (gap > 0.01) {
					char buf[64]; snprintf(buf, sizeof(buf), "%.3g m", gap);
					c.Warn(pp + "/attach", std::string("its node \"") + p.attachAt + "\" is " + buf + " from \"" + p.parent + "\"'s node \"" + p.attachNode + "\"");
				}
				Vec3 da = a.ApplyDir(pn->dir), db = b.ApplyDir(own->dir);
				if (Len(da) > 1e-9 && Len(db) > 1e-9 && Dot(da, db) / (Len(da) * Len(db)) > -0.999)
					c.Warn(pp + "/attach", "its node \"" + p.attachAt + "\" does not face \"" + p.parent + "\"'s node \"" + p.attachNode + "\" (directions opposite)");
			}
		}
		// [parts] collision, drag, structure
		if (p.collision == "hulls")
			for (size_t i = 0; i < p.hulls.size(); i++)
				if (p.hulls[i].empty()) c.Error(pp + "/collision/hulls/#" + std::to_string(i), "has no points");
		if (p.collision == "hulls" && p.mesh.empty() && p.mirrorOf.empty()) c.Error(pp + "/collision", "collision hulls need the part to have a mesh (they go with it)");
		if (p.drag && (p.drag->cw < 0 || p.drag->area < 0)) c.Error(pp + "/drag", "cw and area must be >= 0");
		if (p.structure.strength && *p.structure.strength <= 0) c.Error(pp + "/structure/strength", "must be > 0");
		if (p.structure.loadFactor && *p.structure.loadFactor <= 0) c.Error(pp + "/structure/loadFactor", "must be > 0");
		if (p.structure.maxTemp && *p.structure.maxTemp <= 0) c.Error(pp + "/structure/maxTemp", "must be > 0");
		if (p.parent.empty() && (p.structure.strength || p.structure.loadFactor)) c.Warn(pp + "/structure", "the root part has no joint: strength and loadFactor are not used");
	}
	if (def.parts.empty()) c.Error("parts", "a vessel needs at least one part");
	else if (nroot != 1) c.Error("parts", "exactly one part must be the root (no parent); found " + std::to_string(nroot));
	for (const auto &p : def.parts) { // cycles
		std::set<std::string> seen{p.id};
		const Part *q = &p;
		while (q && !q->parent.empty()) {
			if (!seen.insert(q->parent).second) { c.Error("parts/" + p.id + "/parent", "the part tree has a cycle"); break; }
			q = def.FindPart(q->parent);
		}
	}
	// [parts] touchdown points in a part's frame
	for (const auto &s : def.gear.sets)
		for (size_t k = 0; k < s.points.size(); k++)
			if (!s.points[k].part.empty() && !def.FindPart(s.points[k].part))
				c.Error("gear/sets/" + s.id + "/points/#" + std::to_string(k) + "/part", "no part \"" + s.points[k].part + "\"");
	// [m0] elements in a part's frame
	{
		auto partRef = [&](const std::string &path, const std::string &part) {
			if (!part.empty() && !def.FindPart(part)) c.Error(path + "/part", "no part \"" + part + "\"");
		};
		for (const auto &t : def.thrusters) partRef("thrusters/" + t.id, t.part);
		for (const auto &d : def.docks) partRef("docks/" + d.id, d.part);
		for (const auto &a : def.attachments) partRef("attachments/" + a.id, a.part);
		for (const auto &l : def.lights) partRef("lights/" + l.id, l.part);
		for (const auto &a : def.aero.airfoils) partRef("aero/airfoils/" + a.id, a.part);
		for (const auto &a : def.aero.surfaces) partRef("aero/surfaces/" + a.id, a.part);
		for (const auto &a : def.aero.dragElements) partRef("aero/dragElements/" + a.id, a.part);
		partRef("cockpit/camera", def.cockpit.cameraPart);
	}
	MassProps mp = ComputeMassProps(def);
	bool anyAuto = false;
	for (const auto &p : def.parts) if (DataOf(def, p).inertiaAuto) anyAuto = true;
	if (!def.parts.empty() && mp.mass <= 0) c.Error("parts", "the empty mass (the sum of the parts' masses) must be > 0");
	if (mp.mass > 0) {
		if (!anyAuto) for (double v : mp.pmi) if (v <= 0) { c.Warn("parts", "a principal moment of inertia is zero: give the parts inertia"); break; }
		double imax = std::max({mp.pmi[0], mp.pmi[1], mp.pmi[2]});
		for (double v : mp.offdiag) if (std::fabs(v) > 0.05 * imax) {
			c.Info("parts", "the parts' layout has products of inertia that Orbiter's diagonal inertia drops");
			break;
		}
	}
	if (anyAuto) c.Info("parts", "\"inertia\": \"auto\" is computed from the parts' hulls at load (the validator counts those parts as point masses)");

	// tanks
	for (const auto &t : def.tanks) {
		std::string p = "tanks/" + t.id;
		if (t.capacity < 0) c.Error(p + "/capacity", "must be >= 0");
		if (t.efficiency <= 0) c.Error(p + "/efficiency", "must be > 0");
		if (t.initial < 0 || t.initial > 1) c.Error(p + "/initial", "must be within 0..1");
	}

	// thrusters
	for (const auto &t : def.thrusters) {
		std::string p = "thrusters/" + t.id;
		if (Len(t.dir) < 1e-9) c.Error(p + "/dir", "must not be zero");
		else if (std::fabs(Len(t.dir) - 1.0) > 1e-3) c.Info(p + "/dir", "is not a unit vector (it is normalised)");
		if (t.thrust < 0) c.Error(p + "/thrust", "must be >= 0");
		if (t.isp < 0) c.Error(p + "/isp", "must be > 0");
		else if (t.isp == 0 && !t.tank.empty()) c.Warn(p + "/isp", "is 0: Orbiter uses its default Isp (5e4 m/s) instead");
		if (t.ispRef && (*t.ispRef <= 0 || *t.ispRef > t.isp)) c.Error(p + "/ispRef", "must be > 0 and no more than isp");
		if (t.pRef <= 0) c.Error(p + "/pRef", "must be > 0");
		if (t.minLevel < 0 || t.minLevel > 1) c.Error(p + "/minLevel", "must be in 0..1"); // [m2a]
		if (t.tank.empty()) c.Warn(p + "/tank", "no tank: the thruster gives no thrust");
		else if (!def.FindTank(t.tank)) {
			// [r19] a docked member's tank (crossfeed): the member must be in the stack (its tank is the member's to have)
			std::string mem, tid;
			bool member = false;
			if (SplitMemberTank(t.tank, mem, tid)) {
				member = StackHasMember(def, mem);
				if (!member) c.Error(p + "/tank", "no member \"" + mem + "\" in the stack (\"" + t.tank + "\": a member's tank)");
			} else c.Error(p + "/tank", "no tank \"" + t.tank + "\"");
		}
		for (size_t i = 0; i < t.exhausts.size(); i++) {
			const Exhaust &e = t.exhausts[i];
			std::string ep = p + "/exhausts/#" + std::to_string(i);
			if (e.length <= 0 || e.width <= 0) c.Error(ep, "length and width must be > 0");
			if (e.dir && Len(*e.dir) < 1e-9) c.Error(ep + "/dir", "must not be zero");
			if (e.modulate < 0 || e.modulate > 1) c.Error(ep + "/modulate", "must be within 0..1");
			expr(ep + "/level", e.level);
		}
		for (size_t i = 0; i < t.streams.size(); i++) {
			const StreamSpec &s = t.streams[i].spec;
			std::string sp = p + "/streams/#" + std::to_string(i) + "/spec";
			if (!OneOf(s.lighting, {"emissive", "diffuse"})) c.Error(sp + "/lighting", "must be emissive or diffuse");
			if (!OneOf(s.levelMap, {"flat", "lin", "sqrt", "plin", "psqrt"})) c.Error(sp + "/levelMap", "must be flat, lin, sqrt, plin or psqrt");
			if (!OneOf(s.atmMap, {"flat", "plin", "plog"})) c.Error(sp + "/atmMap", "must be flat, plin or plog");
			if (s.size <= 0 || s.rate < 0 || s.lifetime <= 0) c.Error(sp, "size and lifetime must be > 0, rate >= 0");
			expr(p + "/streams/#" + std::to_string(i) + "/level", t.streams[i].level);
		}
	}

	// groups
	auto checkGroup = [&](const std::string &p, const std::vector<std::string> &ids) {
		std::set<std::string> seen;
		for (const auto &id : ids) {
			if (!def.FindThruster(id)) c.Error(p, "no thruster \"" + id + "\"");
			else if (!seen.insert(id).second) c.Error(p, "thruster \"" + id + "\" is listed twice");
		}
	};
	checkGroup("groups/main", def.groups.main);
	checkGroup("groups/retro", def.groups.retro);
	checkGroup("groups/hover", def.groups.hover);
	for (const auto &g : def.groups.rcs) checkGroup("groups/rcs/" + g.first, g.second);
	for (const auto &g : def.groups.user) checkGroup("groups/user/" + g.first, g.second);
	if (!def.thrusters.empty() && def.groups.rcs.empty())
		c.Info("groups/rcs", "no RCS groups: attitude control by thrusters is not available");
	else if (!def.groups.rcs.empty()) {
		const char *rot[6] = {"pitchup", "pitchdown", "yawleft", "yawright", "bankleft", "bankright"};
		for (const char *r : rot)
			if (!def.groups.rcs.count(r) || def.groups.rcs.at(r).empty())
				c.Warn(std::string("groups/rcs/") + r, "empty: no rotation control about this axis");
	}
	// main thrust line vs the centre of gravity
	if (mp.mass > 0 && !def.groups.main.empty()) {
		Vec3 F{0, 0, 0}, T{0, 0, 0};
		const VesselDef rdef = Resolved(def); // ([m0] in the design frame)
		for (const auto &id : def.groups.main) {
			const Thruster *t = rdef.FindThruster(id);
			if (!t || Len(t->dir) < 1e-9) continue;
			double n = Len(t->dir);
			Vec3 f{t->dir[0]/n*t->thrust, t->dir[1]/n*t->thrust, t->dir[2]/n*t->thrust};
			Vec3 tq = Cross(Sub(t->pos, mp.cg), f);
			for (int i = 0; i < 3; i++) { F[i] += f[i]; T[i] += tq[i]; }
		}
		double fn = Len(F);
		if (fn > 0) {
			double arm = Len(T) / fn; // [m] offset of the thrust line from the CG
			double rad = def.size ? *def.size : 10.0;
			if (arm > 0.02 * rad)
				c.Warn("groups/main", "the main thrust line misses the centre of gravity by " + std::to_string(arm) + " m: it turns the vessel");
		}
	}

	// aero
	std::set<std::string> anims;
	for (const auto &a : def.animations) anims.insert(a.id);
	for (const auto &a : def.aero.airfoils) {
		std::string p = "aero/airfoils/" + a.id;
		if (!OneOf(a.orientation, {"vertical", "horizontal"})) c.Error(p + "/orientation", "must be vertical or horizontal");
		if (a.chord <= 0 || a.area < 0 || a.aspect <= 0) c.Error(p, "chord and aspect must be > 0, area >= 0 (0: the cross sections)");
		std::string type = a.model.value("type", "");
		std::string mp = p + "/model";
		if (type == "table") {
			auto nums = [](const json &j) {
				if (!j.is_array()) return false;
				for (const auto &x : j) if (!x.is_number()) return false;
				return true;
			};
			const json &m = a.model;
			size_t na = 0, rows = 1;
			if (!m.contains("aoaDeg") || !nums(m["aoaDeg"]) || m["aoaDeg"].size() < 2) c.Error(mp + "/aoaDeg", "an array of at least 2 angles [deg]");
			else {
				na = m["aoaDeg"].size();
				for (size_t i = 1; i < na; i++)
					if (!(m["aoaDeg"][i].get<double>() > m["aoaDeg"][i-1].get<double>())) { c.Error(mp + "/aoaDeg", "must increase strictly"); break; }
			}
			if (m.contains("mach")) { if (!nums(m["mach"]) || m["mach"].empty()) c.Error(mp + "/mach", "an array of Mach numbers"); else rows = m["mach"].size(); }
			for (const char *k : {"cl", "cm", "cd"}) {
				if (!m.contains(k) || !m[k].is_array()) { c.Error(mp + "/" + k, "missing (an array)"); continue; }
				const json &v = m[k];
				bool ok = rows == 1 ? (nums(v) && v.size() == na) : (v.size() == rows);
				if (ok && rows > 1) for (const auto &r : v) if (!nums(r) || r.size() != na) ok = false;
				if (!ok && na) c.Error(mp + "/" + k, rows == 1 ? "one value per aoaDeg knot" : "one row per Mach knot, one value per aoaDeg knot each");
			}
			if (m.contains("interp") && m["interp"] != "linear" && m["interp"] != "pchip") c.Error(mp + "/interp", "linear or pchip");
		} else if (type == "flatplate") {
			// (every key optional)
		} else if (type == "callback") c.Warn(mp, "a module's coefficient function, not captured: the airfoil is not created");
		else if (type == "lua") {} // (a function of the logic script: ValidateLogic)
		else c.Error(mp + "/type", "unknown model type \"" + type + "\" (table, flatplate)");
	}
	for (const auto &s : def.aero.surfaces) {
		std::string p = "aero/surfaces/" + s.id;
		if (!OneOf(s.type, {"elevator", "rudder", "aileron", "flap", "elevatortrim", "ruddertrim"})) c.Error(p + "/type", "unknown control surface type \"" + s.type + "\"");
		if (!OneOf(s.axis, {"auto", "+x", "-x", "+y", "-y"})) c.Error(p + "/axis", "must be auto, +x, -x, +y or -y");
		if (s.area <= 0) c.Error(p + "/area", "must be > 0");
		if (s.delay < 0) c.Error(p + "/delay", "must be >= 0");
		if (!s.anim.empty() && !anims.count(s.anim)) c.Error(p + "/anim", "no animation \"" + s.anim + "\"");
	}
	for (const auto &d : def.aero.dragElements)
		expr("aero/dragElements/" + d.id + "/channel", d.channel);
	if (!def.aero.airfoils.empty() && def.aero.body.cw)
		c.Info("aero/body/cw", "the vessel has airfoils: the legacy drag coefficients are not used in flight");

	// gear
	for (size_t i = 0; i < def.gear.sets.size(); i++) {
		const TouchdownSet &s = def.gear.sets[i];
		std::string p = "gear/sets/" + s.id;
		if (s.when != "default") expr(p + "/when", s.when);
		if (i > 0 && (s.when.empty() || s.when == "default") && def.gear.sets.size() > 1) {
			bool earlierDefault = false;
			for (size_t k = 0; k < i; k++) if (def.gear.sets[k].when.empty() || def.gear.sets[k].when == "default") earlierDefault = true;
			if (earlierDefault) c.Warn(p + "/when", "a second set without a condition is never used");
		}
		if (s.points.size() < 3) { c.Error(p + "/points", "needs at least 3 points"); continue; }
		auto at = [&](const TouchdownPoint &t) { // ([parts] in the design frame)
			const Part *pp = t.part.empty() ? nullptr : def.FindPart(t.part);
			return pp ? PlacementOf(def, *pp).Apply(t.pos) : t.pos;
		};
		Vec3 n = Cross(Sub(at(s.points[1]), at(s.points[0])), Sub(at(s.points[2]), at(s.points[0])));
		if (Len(n) < 1e-6) c.Error(p + "/points", "the first three points must not be in a line");
		for (size_t k = 0; k < s.points.size(); k++)
			if (s.points[k].stiffness <= 0 || s.points[k].damping < 0) {
				c.Error(p + "/points/#" + std::to_string(k), "stiffness must be > 0 and damping >= 0");
				break;
			}
	}
	if (def.gear.sets.empty()) c.Info("gear", "no touchdown points: Orbiter's default three are used");

	// docks and attachments
	for (const auto &d : def.docks) {
		std::string p = "docks/" + d.id;
		if (Len(d.dir) < 1e-9 || Len(d.rot) < 1e-9) c.Error(p, "dir and rot must not be zero");
		else if (std::fabs(Dot(d.dir, d.rot)) > 1e-3 * Len(d.dir) * Len(d.rot)) c.Error(p, "dir and rot must be perpendicular");
		if (d.idsChannel && (*d.idsChannel < 0 || *d.idsChannel > 639)) c.Error(p + "/idsChannel", "must be within 0..639");
		expr(p + "/requires", d.requires_);
	}
	for (const auto &a : def.attachments) {
		std::string p = "attachments/" + a.id;
		if (Len(a.dir) < 1e-9 || Len(a.rot) < 1e-9) c.Error(p, "dir and rot must not be zero");
		else if (std::fabs(Dot(a.dir, a.rot)) > 1e-3 * Len(a.dir) * Len(a.rot)) c.Error(p, "dir and rot must be perpendicular");
		if (a.tag.size() > 7) c.Error(p + "/tag", "at most 7 characters");
	}
	if (def.docks.empty()) c.Info("docks", "no docking ports");

	// lights
	for (const auto &l : def.lights) {
		std::string p = "lights/" + l.id;
		if (!OneOf(l.type, {"beacon", "point", "spot"})) { c.Error(p + "/type", "must be beacon, point or spot"); continue; }
		expr(p + "/on", l.onWhen);
		expr(p + "/intensity", l.intensityChannel);
		if (l.type == "beacon") {
			if (!OneOf(l.shape, {"compact", "diffuse", "star"})) c.Error(p + "/shape", "must be compact, diffuse or star");
			if (l.size <= 0) c.Error(p + "/size", "must be > 0");
		} else {
			if (l.range <= 0) c.Error(p + "/range", "must be > 0");
			if (!OneOf(l.visibility, {"external", "cockpit", "always"})) c.Error(p + "/visibility", "must be external, cockpit or always");
			if (l.type == "spot" && (l.umbra < 0 || l.penumbra < l.umbra || l.penumbra > 180)) c.Error(p, "spot cone: 0 <= umbra <= penumbra <= 180 deg");
		}
	}

	// animations
	for (const auto &a : def.animations) {
		std::string p = "animations/" + a.id;
		std::set<std::string> cids;
		for (const auto &k : a.components) if (!k.id.empty() && !cids.insert(k.id).second) c.Error(p, "duplicate component id \"" + k.id + "\"");
		if (a.duration && *a.duration < 0) c.Error(p + "/duration", "must be >= 0 [s]");
		if (a.start && (*a.start < 0 || *a.start > 1)) c.Error(p + "/start", "must be within 0..1");
		if (!a.sound.empty() && !OneOf(a.sound, {"motor", "door", "gear", "none"})) c.Error(p + "/sound", "must be motor, door, gear or none");
		if (a.soundLevel < 0) c.Error(p + "/soundLevel", "must be >= 0");
		for (char ch : a.legacyKey) if (ch == ' ' || ch == '\t') { c.Error(p + "/legacyKey", "one word"); break; }
		for (size_t i = 0; i < a.components.size(); i++) {
			const AnimComponent &k = a.components[i];
			std::string kp = p + "/components/" + (k.id.empty() ? "#" + std::to_string(i) : k.id);
			if (!OneOf(k.type, {"rotate", "translate", "scale"})) c.Error(kp + "/type", "must be rotate, translate or scale");
			if (!k.part.empty() && !def.FindPart(k.part)) c.Error(kp + "/part", "no part \"" + k.part + "\"");
			if (!k.part.empty() && def.FindPart(k.part) && DataOf(def, *def.FindPart(k.part)).mesh.empty()) c.Error(kp + "/part", "the part has no mesh");
			if (k.type == "rotate" && Len(k.axis) < 1e-9) c.Error(kp + "/axis", "must not be zero");
			if (!k.groupLabels.empty() && k.part.empty()) c.Error(kp + "/groups", "group labels need a part (whose mesh has them)");
			if (k.range[0] < 0 || k.range[1] > 1 || k.range[0] >= k.range[1]) c.Error(kp + "/range", "must be 0 <= from < to <= 1");
			if (!k.parent.empty()) {
				// parents: any component of any animation
				bool found = false;
				for (const auto &a2 : def.animations) for (const auto &k2 : a2.components) if (k2.id == k.parent) found = true;
				if (!found) c.Error(kp + "/parent", "no component \"" + k.parent + "\"");
			}
		}
	}

	// switches
	for (const auto &w : def.switches) {
		std::string p = "switches/" + w.id;
		if (w.positions < 2) c.Error(p + "/positions", "must be >= 2");
		else if (w.initial < 0 || w.initial > w.positions - 1) c.Error(p + "/initial", "must be within 0.." + std::to_string(w.positions - 1));
	}

	// states
	for (const auto &st : def.states) {
		std::string p = "states/" + st.id;
		if (!OneOf(st.type, {"number", "int", "bool"})) c.Error(p + "/type", "must be number, int or bool");
		else if (st.type == "bool" && st.initial != 0 && st.initial != 1) c.Error(p + "/initial", "a bool is 0 or 1 (false or true)");
		else if (st.type == "int" && st.initial != std::floor(st.initial)) c.Error(p + "/initial", "an int has no fraction");
	}

	// actions
	{
		std::set<std::string> states;
		for (const auto &st : States(def)) states.insert(st.id);
		std::map<std::string, std::string> keyOwner; // key label -> action
		for (const auto &a : def.actions) {
			std::string p = "actions/" + a.id;
			expr(p + "/enabledWhen", a.enabledWhen);
			for (const auto &k : a.keys) {
				Key key; std::string err;
				if (!ParseKey(k, key, err)) { c.Error(p + "/key", err); continue; }
				std::string lbl = KeyLabel(key);
				if (const char *fn = OrbiterKeyFunction(key))
					c.Warn(p + "/key", lbl + " is Orbiter's key for " + fn + ": the vessel's action takes it from Orbiter while the vessel has the focus");
				auto it = keyOwner.find(lbl);
				if (it != keyOwner.end()) c.Warn(p + "/key", lbl + " is also action \"" + it->second + "\"'s key: only the first one listed runs");
				else keyOwner[lbl] = a.id;
			}
			for (const char ch : a.event) if (ch == ' ' || ch == '\t') { c.Error(p + "/event", "one word"); break; }
			for (size_t i = 0; i < a.effects.size(); i++) {
				const ActionEffect &e = a.effects[i];
				std::string ep = p + "/do" + (a.doList ? "/#" + std::to_string(i) : "");
				if (e.op.empty()) continue; // (reported)
				if (e.op == "thrusterGroup") {
					static const char *std_[] = {"main", "retro", "hover"};
					bool found = false;
					for (const char *g : std_) if (e.target == g) found = true;
					for (const char *g : RCS_GROUPS) if (e.target == g) found = true;
					for (const auto &u : def.groups.user) if (e.target == u.first) found = true;
					if (!found) c.Error(ep + "/thrusterGroup", "no thruster group \"" + e.target + "\"");
					if (!e.value && !e.add) c.Error(ep, "needs a level (or add)");
					if (e.value && (*e.value < 0 || *e.value > 1)) c.Error(ep + "/level", "must be within 0..1");
					continue;
				}
				if (e.op == "lua") continue; // (a function of the logic script: ValidateLogic)
				if (stack::IsOp(e.op)) { stack::ValidateActionEffect(def, e, ep, findings); continue; } // [stacks]
				std::string t = e.target;
				if (t.compare(0, 7, "switch:") == 0) {
					if (!def.FindSwitch(t.substr(7))) c.Error(ep, "no switch \"" + t.substr(7) + "\"");
					if (e.op == "play" || e.op == "stop") c.Error(ep, e.op + " runs an animation, not a switch");
				} else if (t.compare(0, 6, "state:") == 0) {
					if (!states.count(t.substr(6))) c.Error(ep, "no state \"" + t.substr(6) + "\"");
					if (e.op == "play" || e.op == "stop") c.Error(ep, e.op + " runs an animation, not a state");
				} else if (t.compare(0, 9, "thruster:") == 0 || t.compare(0, 6, "group:") == 0 || t.compare(0, 5, "tank:") == 0
					|| t.compare(0, 4, "nav:") == 0) { // ([panels] nav:<mode>: 0 or 1)
					std::string why;
					if (!CheckChannel(def, t, why)) c.Error(ep, why);
					if (e.op == "play" || e.op == "stop") c.Error(ep, e.op + " runs an animation, not a level");
					if (e.op == "set" && e.value && (*e.value < 0 || *e.value > 1)) c.Error(ep + "/value", "a level or fill is within 0..1");
				} else {
					if (t.compare(0, 5, "anim:") == 0) t = t.substr(5);
					if (!def.FindAnimation(t)) c.Error(ep, "no animation \"" + t + "\"");
				}
				if (e.op == "set" && !e.value) c.Error(ep, "set needs a value");
				if (e.op == "set" && e.value && (e.target.find(':') == std::string::npos || e.target.compare(0, 5, "anim:") == 0) && (*e.value < 0 || *e.value > 1))
					c.Error(ep + "/value", "an animation's state is within 0..1");
			}
		}
	}

	// the logic block (and the "lua" airfoil models and actions): VesselDefLogic.cpp
	ValidateLogic(def, findings);

	// [m0] the editor's keys (design 5, 7.6): no runtime meaning, kept as
	// written; checked for their shape only, so they draw no "unknown key" note
	{
		auto vec3 = [](const json &j) {
			return j.is_array() && j.size() == 3 && j[0].is_number() && j[1].is_number() && j[2].is_number();
		};
		// "from": the part (or parts) that made an element
		auto from = [&](const std::string &path, const json &extra) {
			auto it = extra.find("from");
			if (it == extra.end()) return;
			std::vector<std::string> ids;
			if (it->is_string()) ids.push_back(it->get<std::string>());
			else if (it->is_array()) {
				for (const auto &x : *it) {
					if (!x.is_string()) { c.Error(path + "/from", "must be a part id or a list of part ids"); return; }
					ids.push_back(x.get<std::string>());
				}
			} else { c.Error(path + "/from", "must be a part id or a list of part ids"); return; }
			for (const auto &id : ids)
				if (!def.FindPart(id)) c.Warn(path + "/from", "no part \"" + id + "\" (the element was made by a part no longer there)");
		};
		for (const auto &p : def.parts) {
			std::string pp = "parts/" + p.id;
			from(pp, p.extra);
			if (p.extra.contains("kit")) {
				const json &k = p.extra["kit"];
				if (!k.is_object()) c.Error(pp + "/kit", "must be an object ({type, size, ...} or {shape, params, ...})");
				else {
					if (!k.contains("type") && !k.contains("shape")) c.Warn(pp + "/kit", "names neither a kit part \"type\" nor a \"shape\"");
					if (k.contains("edited") && !k["edited"].is_array()) c.Error(pp + "/kit/edited", "must be a list of the keys edited by hand");
				}
			}
			if (p.attachExtra.contains("surface")) {
				const json &sf = p.attachExtra["surface"];
				if (!sf.is_object() || !sf.contains("pos") || !vec3(sf["pos"]) || !sf.contains("normal") || !vec3(sf["normal"]))
					c.Error(pp + "/attach/surface", "must be {\"pos\": [x, y, z], \"normal\": [x, y, z]} (the parent's frame)");
				else if (Len({sf["normal"][0].get<double>(), sf["normal"][1].get<double>(), sf["normal"][2].get<double>()}) < 1e-9)
					c.Error(pp + "/attach/surface/normal", "must not be zero");
				if (p.parent.empty()) c.Error(pp + "/attach/surface", "a surface attachment needs a part to attach to");
			}
		}
		for (const auto &x : def.tanks) from("tanks/" + x.id, x.extra);
		for (const auto &x : def.thrusters) from("thrusters/" + x.id, x.extra);
		for (const auto &x : def.docks) from("docks/" + x.id, x.extra);
		for (const auto &x : def.attachments) from("attachments/" + x.id, x.extra);
		for (const auto &x : def.lights) from("lights/" + x.id, x.extra);
		for (const auto &x : def.animations) from("animations/" + x.id, x.extra);
		for (const auto &x : def.switches) from("switches/" + x.id, x.extra);
		for (const auto &x : def.states) from("states/" + x.id, x.extra);
		for (const auto &x : def.actions) from("actions/" + x.id, x.extra);
		for (const auto &x : def.gear.sets) from("gear/sets/" + x.id, x.extra);
		for (const auto &x : def.aero.surfaces) from("aero/surfaces/" + x.id, x.extra);
		for (const auto &x : def.aero.dragElements) from("aero/dragElements/" + x.id, x.extra);
		for (const auto &x : def.aero.airfoils) {
			std::string ap = "aero/airfoils/" + x.id;
			from(ap, x.extra);
			if (x.extra.contains("generated")) {
				const json &g = x.extra["generated"];
				if (!g.is_string() || !OneOf(g.get<std::string>(), {"shape", "parts"}))
					c.Warn(ap + "/generated", "the editor writes \"shape\" or \"parts\"");
			}
		}
		// (meta's stageColour and guide are the editor's own: any value)
	}

	// sections this build keeps but does not use yet
	static const char *deferred[] = {"structure", "hydro", "collision", "plumes"};
	for (auto it = def.extra.begin(); it != def.extra.end(); ++it) {
		if (it.key() == "sound") continue; // (fx lane: VesselDefFx)
		bool known = false;
		for (const char *d : deferred) if (it.key() == d) known = true;
		if (it.key() == "logic") continue; // (ValidateLogic)
		if (it.key() == "stack" || it.key() == "sequence") continue; // [stacks] (stack::Validate)
		if (known) c.Info(it.key(), "reserved for a later stage: kept, not used by this build");
		else c.Warn(it.key(), "unknown key: kept, not used");
	}
	fx::Validate(def, findings); // (fx lane: engine look and sound keys, VesselDefFx.cpp)
	stack::Validate(def, findings); // [stacks] the stack, the sequence, joint docks (VesselDefStack.cpp)
	cockpit::Validate(def, findings); // [panels] views and panels (VesselDefCockpit.cpp)
}

// =====================================================================
// Writing

namespace {

json V (const Vec3 &v) { return json::array({v[0], v[1], v[2]}); }
json V (const Vec4 &v) { return json::array({v[0], v[1], v[2], v[3]}); }

// unknown keys after the known ones, sorted
void Extra (json &o, const json &extra)
{
	std::vector<std::string> keys;
	for (auto it = extra.begin(); it != extra.end(); ++it) if (!o.contains(it.key())) keys.push_back(it.key());
	std::sort(keys.begin(), keys.end());
	for (const auto &k : keys) o[k] = extra[k];
}

json StreamSpecJson (const StreamSpec &s)
{
	json o = json::object();
	o["size"] = s.size; o["rate"] = s.rate; o["v0"] = s.v0; o["spread"] = s.spread;
	o["lifetime"] = s.lifetime; o["growth"] = s.growth; o["atmSlowdown"] = s.atmSlowdown;
	o["lighting"] = s.lighting; o["levelMap"] = s.levelMap;
	if (s.levelMap == "plin" || s.levelMap == "psqrt") { o["lmin"] = s.lmin; o["lmax"] = s.lmax; }
	o["atmMap"] = s.atmMap;
	if (s.atmMap != "flat") { o["amin"] = s.amin; o["amax"] = s.amax; }
	if (!s.texture.empty()) o["texture"] = s.texture;
	Extra(o, s.extra);
	return o;
}

} // namespace

json ToJson (const VesselDef &d)
{
	json o = json::object();
	o["format"] = d.format;
	o["class"] = d.className;
	{
		json m = json::object();
		if (!d.meta.title.empty()) m["title"] = d.meta.title;
		if (!d.meta.description.empty()) m["description"] = d.meta.description;
		if (!d.meta.author.empty()) m["author"] = d.meta.author;
		if (!d.meta.thumbnail.empty()) m["thumbnail"] = d.meta.thumbnail;
		if (!d.meta.tags.empty()) m["tags"] = d.meta.tags;
		if (!d.meta.focusable) m["focusable"] = false;
		Extra(m, d.meta.extra);
		if (!m.empty()) o["meta"] = m;
	}
	if (!d.requires_.empty()) o["requires"] = d.requires_;
	if (d.size) o["size"] = *d.size;
	if (d.clipRadius) o["clipRadius"] = *d.clipRadius;
	if (d.albedo) o["albedo"] = V(*d.albedo);

	json parts = json::array();
	for (const auto &p : d.parts) {
		json x = json::object();
		x["id"] = p.id;
		// [parts] the attachment: "attach" with a node (or as given), else "parent"
		if (!p.parent.empty() && (p.attachObj || !p.attachNode.empty() || !p.attachAt.empty())) {
			json a = json::object();
			a["to"] = p.parent;
			if (!p.attachNode.empty()) a["node"] = p.attachNode;
			if (!p.attachAt.empty()) a["at"] = p.attachAt;
			Extra(a, p.attachExtra);
			x["attach"] = a;
		} else if (!p.parent.empty()) x["parent"] = p.parent;
		if (!p.mirrorOf.empty()) { // (a mirror image: the rest is its source's)
			x["mirrorOf"] = p.mirrorOf;
			Extra(x, p.extra);
			parts.push_back(x);
			continue;
		}
		if (!p.mesh.empty()) x["mesh"] = p.mesh;
		if (p.pos != Vec3{0, 0, 0}) x["pos"] = V(p.pos);
		if (p.rot != Vec3{0, 0, 0}) x["rot"] = V(p.rot);
		if (p.scale != 1.0) x["scale"] = p.scale;
		if (!p.nodes.empty()) {
			json l = json::array();
			for (const Node &n : p.nodes) {
				json y = json::object();
				y["id"] = n.id; y["pos"] = V(n.pos);
				if (n.dir != Vec3{0, 0, 1}) y["dir"] = V(n.dir);
				if (n.up) y["up"] = V(*n.up);
				if (n.size) y["size"] = *n.size;
				Extra(y, n.extra);
				l.push_back(y);
			}
			x["nodes"] = l;
		}
		if (p.visibility != "external") x["visibility"] = p.visibility;
		if (p.mass != 0.0) x["mass"] = p.mass;
		// (cg: the part's origin by default - unless "auto" takes the hulls' centroid)
		if (p.cg && (*p.cg != Vec3{0, 0, 0} || p.inertiaAuto)) x["cg"] = V(*p.cg);
		if (p.inertia) x["inertia"] = V(*p.inertia);
		else if (p.inertiaAuto) x["inertia"] = "auto";
		if (p.collision == "none") x["collision"] = "none";
		else if (p.collision == "hulls") {
			json hl = json::array();
			for (const auto &h : p.hulls) {
				json q = json::array();
				for (const Vec3 &v : h) q.push_back(V(v));
				hl.push_back(q);
			}
			json co = json::object();
			co["hulls"] = hl;
			Extra(co, p.collisionExtra);
			x["collision"] = co;
		}
		if (p.drag) {
			json dr = json::object();
			dr["cw"] = p.drag->cw; dr["area"] = p.drag->area;
			if (p.drag->ref) dr["ref"] = V(*p.drag->ref);
			Extra(dr, p.drag->extra);
			x["drag"] = dr;
		}
		if (!p.structure.Empty()) {
			json st = json::object();
			if (p.structure.strength) st["strength"] = *p.structure.strength;
			if (p.structure.loadFactor) st["loadFactor"] = *p.structure.loadFactor;
			if (p.structure.maxTemp) st["maxTemp"] = *p.structure.maxTemp;
			if (p.structure.leaf) st["leaf"] = true;
			Extra(st, p.structure.extra);
			x["structure"] = st;
		}
		Extra(x, p.extra);
		parts.push_back(x);
	}
	o["parts"] = parts;

	if (!d.tanks.empty()) {
		json a = json::array();
		for (const auto &t : d.tanks) {
			json x = json::object();
			x["id"] = t.id; x["capacity"] = t.capacity;
			if (t.efficiency != 1.0) x["efficiency"] = t.efficiency;
			if (t.initial != 1.0) x["initial"] = t.initial;
			Extra(x, t.extra);
			a.push_back(x);
		}
		o["tanks"] = a;
	}

	if (!d.thrusters.empty()) {
		json a = json::array();
		for (const auto &t : d.thrusters) {
			json x = json::object();
			x["id"] = t.id;
			if (!t.part.empty()) x["part"] = t.part; // [m0]
			x["pos"] = V(t.pos); x["dir"] = V(t.dir);
			x["thrust"] = t.thrust; x["isp"] = t.isp;
			if (t.ispRef) { x["ispRef"] = *t.ispRef; if (t.pRef != Thruster().pRef) x["pRef"] = t.pRef; }
			if (t.minLevel > 0) x["minLevel"] = t.minLevel; // [m2a]
			if (!t.tank.empty()) x["tank"] = t.tank;
			if (!t.exhausts.empty()) {
				json ea = json::array();
				for (const auto &e : t.exhausts) {
					json ex = json::object();
					ex["length"] = e.length; ex["width"] = e.width;
					if (e.pos) ex["pos"] = V(*e.pos);
					if (e.dir) ex["dir"] = V(*e.dir);
					if (e.offset != 0.0) ex["offset"] = e.offset;
					if (e.modulate != 0.0) ex["modulate"] = e.modulate;
					if (!e.texture.empty()) ex["texture"] = e.texture;
					if (!e.level.empty()) ex["level"] = e.level;
					Extra(ex, e.extra);
					ea.push_back(ex);
				}
				x["exhausts"] = ea;
			}
			if (!t.streams.empty()) {
				json sa = json::array();
				for (const auto &s : t.streams) {
					json sx = json::object();
					if (s.pos) sx["pos"] = V(*s.pos);
					if (s.dir) sx["dir"] = V(*s.dir);
					sx["spec"] = StreamSpecJson(s.spec);
					if (!s.level.empty()) sx["level"] = s.level;
					Extra(sx, s.extra);
					sa.push_back(sx);
				}
				x["streams"] = sa;
			}
			Extra(x, t.extra);
			a.push_back(x);
		}
		o["thrusters"] = a;
	}

	if (!d.groups.Empty()) {
		json g = json::object();
		if (!d.groups.main.empty()) g["main"] = d.groups.main;
		if (!d.groups.retro.empty()) g["retro"] = d.groups.retro;
		if (!d.groups.hover.empty()) g["hover"] = d.groups.hover;
		if (!d.groups.rcs.empty()) {
			json r = json::object();
			for (const char *k : RCS_GROUPS) { auto it = d.groups.rcs.find(k); if (it != d.groups.rcs.end()) r[k] = it->second; }
			g["rcs"] = r;
		}
		if (!d.groups.user.empty()) {
			json u = json::object();
			for (const auto &p : d.groups.user) u[p.first] = p.second;
			g["user"] = u;
		}
		Extra(g, d.groups.extra);
		o["groups"] = g;
	}

	if (!d.aero.Empty()) {
		json a = json::object();
		if (!d.aero.airfoils.empty()) {
			json l = json::array();
			for (const auto &f : d.aero.airfoils) {
				json x = json::object();
				x["id"] = f.id;
				if (!f.part.empty()) x["part"] = f.part; // [m0]
				x["orientation"] = f.orientation; x["ref"] = V(f.ref);
				x["chord"] = f.chord; x["area"] = f.area; x["aspect"] = f.aspect;
				x["model"] = f.model;
				Extra(x, f.extra);
				l.push_back(x);
			}
			a["airfoils"] = l;
		}
		if (!d.aero.surfaces.empty()) {
			json l = json::array();
			for (const auto &s : d.aero.surfaces) {
				json x = json::object();
				x["id"] = s.id;
				if (!s.part.empty()) x["part"] = s.part; // [m0]
				x["type"] = s.type; x["area"] = s.area; x["dcl"] = s.dcl; x["ref"] = V(s.ref);
				if (s.axis != "auto") x["axis"] = s.axis;
				if (s.delay != 1.0) x["delay"] = s.delay;
				if (!s.anim.empty()) x["anim"] = s.anim;
				Extra(x, s.extra);
				l.push_back(x);
			}
			a["surfaces"] = l;
		}
		if (!d.aero.dragElements.empty()) {
			json l = json::array();
			for (const auto &e : d.aero.dragElements) {
				json x = json::object();
				x["id"] = e.id;
				if (!e.part.empty()) x["part"] = e.part; // [m0]
				x["factor"] = e.factor; x["ref"] = V(e.ref);
				if (!e.channel.empty()) x["channel"] = e.channel;
				if (e.value != 0.0) x["value"] = e.value;
				Extra(x, e.extra);
				l.push_back(x);
			}
			a["dragElements"] = l;
		}
		if (!d.aero.body.Empty()) {
			const BodyAero &b = d.aero.body;
			json x = json::object();
			if (b.cw) x["cw"] = V(*b.cw);
			if (b.wingAspect) x["wingAspect"] = *b.wingAspect;
			if (b.wingEffectiveness) x["wingEffectiveness"] = *b.wingEffectiveness;
			if (b.crossSections) x["crossSections"] = V(*b.crossSections);
			if (b.rotDrag) x["rotDrag"] = V(*b.rotDrag);
			if (b.pitchMomentScale) x["pitchMomentScale"] = *b.pitchMomentScale;
			if (b.yawMomentScale) x["yawMomentScale"] = *b.yawMomentScale;
			if (b.trimScale) x["trimScale"] = *b.trimScale;
			Extra(x, b.extra);
			a["body"] = x;
		}
		Extra(a, d.aero.extra);
		o["aero"] = a;
	}

	if (!d.gear.sets.empty() || d.gear.wheelBrake || d.gear.nosewheelSteering || !d.gear.extra.empty()) {
		json g = json::object();
		if (!d.gear.sets.empty()) {
			json l = json::array();
			for (const auto &s : d.gear.sets) {
				json x = json::object();
				x["id"] = s.id;
				if (!s.when.empty()) x["when"] = s.when;
				if (s.nosewheelSteering) x["nosewheelSteering"] = *s.nosewheelSteering;
				json pts = json::array();
				for (const auto &p : s.points) {
					json t = json::object();
					if (!p.part.empty()) t["part"] = p.part; // [parts]
					t["pos"] = V(p.pos); t["stiffness"] = p.stiffness; t["damping"] = p.damping;
					if (p.mu != TouchdownPoint().mu) t["mu"] = p.mu;
					if (p.muLng != TouchdownPoint().muLng) t["muLng"] = p.muLng;
					Extra(t, p.extra);
					pts.push_back(t);
				}
				x["points"] = pts;
				Extra(x, s.extra);
				l.push_back(x);
			}
			g["sets"] = l;
		}
		if (d.gear.wheelBrake) g["wheelBrake"] = *d.gear.wheelBrake;
		if (d.gear.nosewheelSteering) g["nosewheelSteering"] = *d.gear.nosewheelSteering;
		Extra(g, d.gear.extra);
		o["gear"] = g;
	}

	if (!d.docks.empty()) {
		json l = json::array();
		for (const auto &k : d.docks) {
			json x = json::object();
			x["id"] = k.id;
			if (!k.part.empty()) x["part"] = k.part; // [m0]
			x["pos"] = V(k.pos);
			if (k.dir != Vec3{0, 0, 1}) x["dir"] = V(k.dir);
			if (k.rot != Vec3{0, 1, 0}) x["rot"] = V(k.rot);
			if (k.ids) x["ids"] = true;
			if (k.idsChannel) x["idsChannel"] = *k.idsChannel;
			if (!k.requires_.empty()) x["requires"] = k.requires_;
			Extra(x, k.extra);
			l.push_back(x);
		}
		o["docks"] = l;
	}

	if (!d.attachments.empty()) {
		json l = json::array();
		for (const auto &a : d.attachments) {
			json x = json::object();
			x["id"] = a.id;
			if (!a.part.empty()) x["part"] = a.part; // [m0]
			if (a.toParent) x["toParent"] = true;
			x["pos"] = V(a.pos);
			if (a.dir != Vec3{0, 0, 1}) x["dir"] = V(a.dir);
			if (a.rot != Vec3{0, 1, 0}) x["rot"] = V(a.rot);
			if (!a.tag.empty()) x["tag"] = a.tag;
			if (a.loose) x["loose"] = true;
			Extra(x, a.extra);
			l.push_back(x);
		}
		o["attachments"] = l;
	}

	if (!d.lights.empty()) {
		json l = json::array();
		for (const auto &s : d.lights) {
			json x = json::object();
			x["id"] = s.id;
			if (!s.part.empty()) x["part"] = s.part; // [m0]
			x["type"] = s.type; x["pos"] = V(s.pos);
			if (s.type == "beacon") {
				const Light def;
				if (s.shape != def.shape) x["shape"] = s.shape;
				if (s.colour != def.colour) x["colour"] = V(s.colour);
				if (s.size != def.size) x["size"] = s.size;
				if (s.falloff != def.falloff) x["falloff"] = s.falloff;
				if (s.period != 0.0) { x["period"] = s.period; x["duration"] = s.duration; x["tofs"] = s.tofs; }
			} else {
				const Light def;
				if (s.type == "spot") {
					x["dir"] = V(s.dir);
					if (s.umbra != def.umbra) x["umbra"] = s.umbra;
					if (s.penumbra != def.penumbra) x["penumbra"] = s.penumbra;
				}
				if (s.range != def.range) x["range"] = s.range;
				if (s.attenuation != def.attenuation) x["attenuation"] = V(s.attenuation);
				if (s.diffuse != def.diffuse) x["diffuse"] = V(s.diffuse);
				if (s.specular != def.specular) x["specular"] = V(s.specular);
				if (s.ambient != def.ambient) x["ambient"] = V(s.ambient);
				if (!s.intensityChannel.empty()) x["intensity"] = s.intensityChannel;
				else if (s.intensity != 1.0) x["intensity"] = s.intensity;
				if (s.visibility != "external") x["visibility"] = s.visibility;
			}
			if (!s.onWhen.empty()) x["on"] = s.onWhen;
			else if (!s.on) x["on"] = false;
			Extra(x, s.extra);
			l.push_back(x);
		}
		o["lights"] = l;
	}

	if (!d.animations.empty()) {
		json l = json::array();
		for (const auto &a : d.animations) {
			json x = json::object();
			x["id"] = a.id;
			if (a.initial != 0.0) x["initial"] = a.initial;
			if (a.start) x["start"] = *a.start;
			if (a.duration) x["duration"] = *a.duration;
			if (a.loop) x["loop"] = true;
			if (!a.sound.empty()) x["sound"] = a.sound;
			if (a.soundLevel != 1.0) x["soundLevel"] = a.soundLevel;
			if (!a.legacyKey.empty()) x["legacyKey"] = a.legacyKey;
			json cl = json::array();
			for (const auto &k : a.components) {
				json y = json::object();
				if (!k.id.empty()) y["id"] = k.id;
				if (!k.part.empty()) y["part"] = k.part;
				if (!k.groups.empty() || !k.groupLabels.empty()) {
					json g = json::array();
					for (int i : k.groups) g.push_back(i);
					for (const auto &l : k.groupLabels) g.push_back(l);
					y["groups"] = g;
				}
				y["type"] = k.type;
				if (k.type == "rotate") { y["ref"] = V(k.ref); y["axis"] = V(k.axis); y["angle"] = k.angle; }
				else if (k.type == "translate") y["shift"] = V(k.shift);
				else if (k.type == "scale") { y["ref"] = V(k.ref); y["scale"] = V(k.scale); }
				if (k.range[0] != 0.0 || k.range[1] != 1.0) y["range"] = json::array({k.range[0], k.range[1]});
				if (!k.parent.empty()) y["parent"] = k.parent;
				Extra(y, k.extra);
				cl.push_back(y);
			}
			x["components"] = cl;
			Extra(x, a.extra);
			l.push_back(x);
		}
		o["animations"] = l;
	}

	if (!d.switches.empty()) {
		json l = json::array();
		for (const auto &w : d.switches) {
			json x = json::object();
			x["id"] = w.id;
			if (!w.label.empty()) x["label"] = w.label;
			if (w.initial != 0.0) x["initial"] = w.initial;
			if (w.positions != 2) x["positions"] = w.positions;
			Extra(x, w.extra);
			l.push_back(x);
		}
		o["switches"] = l;
	}

	if (!d.states.empty()) {
		json l = json::array();
		for (const auto &st : d.states) {
			json x = json::object();
			x["id"] = st.id;
			if (!st.label.empty()) x["label"] = st.label;
			if (st.type != "number") x["type"] = st.type;
			if (st.initial != 0.0) x["initial"] = st.initial;
			if (!st.saved) x["saved"] = false;
			Extra(x, st.extra);
			l.push_back(x);
		}
		o["states"] = l;
	}

	if (!d.actions.empty()) {
		json l = json::array();
		for (const auto &a : d.actions) {
			json x = json::object();
			x["id"] = a.id;
			if (!a.label.empty()) x["label"] = a.label;
			if (a.keys.size() == 1) x["key"] = a.keys[0];
			else if (!a.keys.empty()) x["key"] = a.keys;
			json dl = json::array();
			for (const auto &e : a.effects) {
				json y = json::object();
				if (stack::IsOp(e.op)) y[e.op] = stack::ActionValue(e); // [stacks] (its value as written)
				else y[e.op.empty() ? std::string("toggle") : e.op] = e.target;
				if (e.value) y[e.op == "thrusterGroup" ? "level" : "value"] = *e.value;
				if (e.add) y["add"] = *e.add;
				Extra(y, e.extra);
				dl.push_back(y);
			}
			if (a.doList || dl.size() != 1) x["do"] = dl;
			else x["do"] = dl[0];
			if (!a.enabledWhen.empty()) x["enabledWhen"] = a.enabledWhen;
			if (!a.event.empty()) x["event"] = a.event;
			Extra(x, a.extra);
			l.push_back(x);
		}
		o["actions"] = l;
	}

	if (!d.cockpit.Empty()) {
		json c = json::object();
		if (d.cockpit.cameraPos || d.cockpit.cameraDir || !d.cockpit.cameraPart.empty() || !d.cockpit.cameraExtra.empty()) {
			json cam = json::object();
			if (!d.cockpit.cameraPart.empty()) cam["part"] = d.cockpit.cameraPart; // [m0]
			if (d.cockpit.cameraPos) cam["pos"] = V(*d.cockpit.cameraPos);
			if (d.cockpit.cameraDir) cam["dir"] = V(*d.cockpit.cameraDir);
			Extra(cam, d.cockpit.cameraExtra);
			c["camera"] = cam;
		}
		Extra(c, d.cockpit.extra);
		o["cockpit"] = c;
	}

	Extra(o, d.extra);
	return o;
}

namespace {

bool Scalar (const json &j) { return !j.is_object() && !j.is_array(); }

void DumpTo (const json &j, std::string &out, int indent)
{
	std::string pad(indent * 2, ' ');
	std::string pad1((indent + 1) * 2, ' ');
	if (j.is_object()) {
		if (j.empty()) { out += "{}"; return; }
		out += "{\n";
		size_t i = 0;
		for (auto it = j.begin(); it != j.end(); ++it, ++i) {
			out += pad1 + json(it.key()).dump() + ": ";
			DumpTo(it.value(), out, indent + 1);
			out += (i + 1 < j.size() ? ",\n" : "\n");
		}
		out += pad + "}";
	} else if (j.is_array()) {
		if (j.empty()) { out += "[]"; return; }
		// a short list of scalars on one line
		bool flat = std::all_of(j.begin(), j.end(), Scalar);
		if (flat) {
			std::string line = "[";
			for (size_t i = 0; i < j.size(); i++) line += (i ? ", " : "") + j[i].dump();
			line += "]";
			if (line.size() + indent * 2 <= 100) { out += line; return; }
			// a long list of numbers (an airfoil table): wrapped, several a line
			out += "[\n" + pad1;
			size_t col = pad1.size();
			for (size_t i = 0; i < j.size(); i++) {
				std::string item = j[i].dump() + (i + 1 < j.size() ? "," : "");
				if (col > pad1.size() && col + 1 + item.size() > 100) { out += "\n" + pad1; col = pad1.size(); }
				else if (col > pad1.size()) { out += " "; col++; }
				out += item; col += item.size();
			}
			out += "\n" + pad + "]";
			return;
		}
		out += "[\n";
		for (size_t i = 0; i < j.size(); i++) {
			out += pad1;
			DumpTo(j[i], out, indent + 1);
			out += (i + 1 < j.size() ? ",\n" : "\n");
		}
		out += pad + "]";
	} else {
		out += j.dump();
	}
}

} // namespace

std::string Dump (const json &j)
{
	std::string s;
	DumpTo(j, s, 0);
	s += "\n";
	return s;
}

std::string Write (const VesselDef &def)
{
	return Dump(ToJson(def));
}

bool WriteFile (const std::string &path, const VesselDef &def)
{
	std::ofstream f(path, std::ios::binary);
	if (!f) return false;
	f << Write(def);
	return (bool)f;
}

std::string HashText (const std::string &text)
{
	uint64_t h = 0xcbf29ce484222325ull;
	for (unsigned char ch : text) { h ^= ch; h *= 0x100000001b3ull; }
	char buf[17];
	snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)h);
	return buf;
}

std::string Hash (const VesselDef &def)
{
	return HashText(Write(def));
}

} // namespace vdef

// [r19] a docked member's tank, "<member>/<tank>" (crossfeed)
namespace vdef {
bool SplitMemberTank (const std::string &tank, std::string &member, std::string &id)
{
	size_t k = tank.find('/');
	if (k == std::string::npos || k == 0 || k + 1 >= tank.size() || tank.find('/', k + 1) != std::string::npos) return false;
	member = tank.substr(0, k), id = tank.substr(k + 1);
	return true;
}

bool StackHasMember (const VesselDef &def, const std::string &member)
{
	auto st = def.extra.find("stack");
	if (st == def.extra.end() || !st->is_object() || !st->contains("members") || !(*st)["members"].is_array()) return false;
	for (const auto &m : (*st)["members"]) if (m.is_object() && m.value("id", std::string()) == member) return true;
	return false;
}

bool StackLaunch (const VesselDef &def)
{
	auto st = def.extra.find("stack");
	if (st == def.extra.end() || !st->is_object()) return false;
	auto mem = st->find("members");
	if (mem == st->end() || !mem->is_array() || mem->empty()) return false;
	auto q = def.extra.find("sequence");
	if (q == def.extra.end() || !q->is_array()) return false;
	for (const auto &step : *q) {
		if (!step.is_object()) continue;
		json d = step.value("do", json());
		if (d.is_object()) d = json::array({ d });
		if (!d.is_array()) continue;
		bool drops = false;
		for (const auto &e : d) {
			if (!e.is_object()) continue;
			auto r = e.find("release");
			if (r != e.end()) {
				if (r->is_string() && r->get<std::string>() == "stand") return true;
				if (r->is_array()) for (const auto &t : *r) if (t.is_string() && t.get<std::string>() == "stand") return true;
			}
			if (e.contains("separate") || e.contains("jettison")) drops = true;
			else if (e.contains("ignite") && !drops) return true; // (its lift-off: lit before anything leaves)
		}
		if (drops) return false; // (something dropped first: launched from a carrier, not from the ground)
	}
	return false;
}
} // namespace vdef
