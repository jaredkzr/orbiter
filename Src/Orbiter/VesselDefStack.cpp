// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [stacks] A staged ship's stack and sequence, the staging effects and
// the stack's channels: reading and checking (VesselDefStack.h).

#include "VesselDefStack.h"
#include "VesselDefExpr.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace vdef {
namespace stack {

const char *const OPS[] = {"ignite", "shutdown", "separate", "jettison", "wait", "release", "stage", "action", nullptr};

bool IsOp (const std::string &op)
{
	for (int i = 0; OPS[i]; i++) if (op == OPS[i]) return true;
	return false;
}

const Member *Stack::FindMember (const std::string &id) const
{
	for (const auto &m : members) if (m.id == id) return &m;
	return nullptr;
}

const Joint *Stack::FindJoint (const std::string &id) const
{
	for (const auto &j : joints) if (j.id == id) return &j;
	return nullptr;
}

namespace {

bool OneWord (const std::string &s)
{
	return !s.empty() && s.find_first_of(" \t\r\n") == std::string::npos;
}

bool SplitEnd (const std::string &s, JointEnd &e)
{
	size_t c = s.find(':');
	if (c == std::string::npos || c == 0 || c + 1 >= s.size()) return false;
	e.member = s.substr(0, c);
	e.dock = s.substr(c + 1);
	return OneWord(e.member) && OneWord(e.dock);
}

void Add (std::vector<Finding> *f, Finding::Level l, const std::string &p, const std::string &m)
{
	if (f) f->push_back({l, p, m});
}

// a string or an array of strings
bool Strings (const json &j, std::vector<std::string> &out)
{
	if (j.is_string()) { out.push_back(j.get<std::string>()); return true; }
	if (!j.is_array() || j.empty()) return false;
	for (const auto &x : j) {
		if (!x.is_string()) return false;
		out.push_back(x.get<std::string>());
	}
	return true;
}

std::string ElemPath (const char *list, const json &x, size_t i)
{
	std::string p = std::string(list) + "/";
	if (x.is_object() && x.contains("id") && x["id"].is_string()) return p + x["id"].get<std::string>();
	return p + "#" + std::to_string(i);
}

} // namespace

const char *ActionOp (const json &j)
{
	if (!j.is_object()) return nullptr;
	for (int i = 0; OPS[i]; i++) if (j.contains(OPS[i])) return OPS[i];
	return nullptr;
}

bool ReadEffect (const json &j, Effect &e, std::string &err)
{
	e = Effect();
	if (!j.is_object()) { err = "an effect is an object"; return false; }
	for (int i = 0; OPS[i]; i++) {
		if (!j.contains(OPS[i])) continue;
		if (!e.op.empty()) { err = std::string("one staging effect per object (\"") + e.op + "\" and \"" + OPS[i] + "\")"; return false; }
		e.op = OPS[i];
	}
	if (e.op.empty()) { err = "not a staging effect (ignite, shutdown, separate, jettison, wait, release, stage, action)"; return false; }
	const json &v = j[e.op];
	if (e.op == "wait") {
		if (!v.is_number()) { err = "wait: a time in seconds"; return false; }
		e.seconds = v.get<double>();
		if (!std::isfinite(e.seconds) || e.seconds < 0) { err = "wait: a time >= 0 [s]"; return false; }
	} else if (e.op == "stage" || e.op == "action") {
		if (!v.is_string()) { err = e.op + ": a string"; return false; }
		e.targets.push_back(v.get<std::string>());
	} else if (e.op == "jettison" && v.is_array() && v.empty()) {
		// [impl16] a jettison nothing is picked for yet (the editor's new effect): it drops nothing
		// (a warning, CheckEffect); an error would stop the ship being spawned, and the picker with it
	} else if (!Strings(v, e.targets)) {
		err = e.op + ": an id or a list of ids";
		return false;
	}
	for (const char *k : {"push", "spin"}) {
		if (!j.contains(k)) continue;
		if (!j[k].is_number() || !std::isfinite(j[k].get<double>()) || j[k].get<double>() < 0) { err = std::string(k) + ": a number >= 0"; return false; }
		(k[0] == 'p' ? e.push : e.spin) = j[k].get<double>();
	}
	if (j.contains("spin") && e.op != "separate") { err = "spin: only with separate"; return false; }
	if (j.contains("push") && e.op != "separate" && e.op != "jettison" && e.op != "release") { err = "push: only with separate, jettison or release"; return false; }
	return true;
}

bool FromAction (const ActionEffect &a, Effect &e, std::string &err)
{
	json j = a.extra.is_object() ? a.extra : json::object();
	json v = json::parse(a.target, nullptr, false);
	if (v.is_discarded()) { err = "unreadable value"; return false; }
	j[a.op] = v;
	return ReadEffect(j, e, err);
}

json ActionValue (const ActionEffect &a)
{
	json v = json::parse(a.target, nullptr, false);
	return v.is_discarded() ? json(a.target) : v;
}

bool IsJointDock (const Dock &d)
{
	auto it = d.extra.find("joint");
	return it != d.extra.end() && it->is_boolean() && it->get<bool>();
}

bool Read (const VesselDef &def, Stack &stack, std::vector<Step> &steps, std::vector<Finding> *f)
{
	stack = Stack();
	steps.clear();
	bool any = false;
	auto si = def.extra.find("stack");
	if (si != def.extra.end()) {
		any = true;
		const json &s = *si;
		if (!s.is_object()) Add(f, Finding::ERROR, "stack", "must be an object {members, joints}");
		else {
			if (s.contains("members")) {
				const json &ml = s["members"];
				if (!ml.is_array()) Add(f, Finding::ERROR, "stack/members", "must be an array");
				else for (size_t i = 0; i < ml.size(); i++) {
					const json &x = ml[i];
					std::string p = ElemPath("stack/members", x, i);
					if (!x.is_object()) { Add(f, Finding::ERROR, p, "must be an object {id, class}"); continue; }
					Member m;
					if (x.contains("id") && x["id"].is_string()) m.id = x["id"].get<std::string>();
					else Add(f, Finding::ERROR, p + "/id", "missing (a string)");
					if (x.contains("class") && x["class"].is_string()) m.cls = x["class"].get<std::string>();
					else Add(f, Finding::ERROR, p + "/class", "missing (a string)");
					if (x.contains("mirror")) {
						if (x["mirror"].is_boolean()) m.mirror = x["mirror"].get<bool>();
						else Add(f, Finding::ERROR, p + "/mirror", "must be true or false");
					}
					for (auto it = x.begin(); it != x.end(); ++it)
						if (it.key() != "id" && it.key() != "class" && it.key() != "mirror") Add(f, Finding::WARNING, p + "/" + it.key(), "unknown key: kept, not used");
					stack.members.push_back(m);
				}
			}
			if (s.contains("joints")) {
				const json &jl = s["joints"];
				if (!jl.is_array()) Add(f, Finding::ERROR, "stack/joints", "must be an array");
				else for (size_t i = 0; i < jl.size(); i++) {
					const json &x = jl[i];
					std::string p = ElemPath("stack/joints", x, i);
					if (!x.is_object()) { Add(f, Finding::ERROR, p, "must be an object {id, a, b, push, spin}"); continue; }
					Joint jt;
					if (x.contains("id") && x["id"].is_string()) jt.id = x["id"].get<std::string>();
					else Add(f, Finding::ERROR, p + "/id", "missing (a string)");
					for (const char *k : {"a", "b"}) {
						JointEnd &e = k[0] == 'a' ? jt.a : jt.b;
						if (!x.contains(k) || !x[k].is_string()) Add(f, Finding::ERROR, p + "/" + k, "missing (\"<member>:<dock id>\", \"ship:<dock id>\" for this vessel)");
						else if (!SplitEnd(x[k].get<std::string>(), e)) Add(f, Finding::ERROR, p + "/" + k, "must be \"<member>:<dock id>\" (\"ship:<dock id>\" for this vessel)");
					}
					for (const char *k : {"push", "spin"}) {
						if (!x.contains(k)) continue;
						if (!x[k].is_number() || !std::isfinite(x[k].get<double>()) || x[k].get<double>() < 0) Add(f, Finding::ERROR, p + "/" + k, "must be a number >= 0");
						else (k[0] == 'p' ? jt.push : jt.spin) = x[k].get<double>();
					}
					for (auto it = x.begin(); it != x.end(); ++it)
						if (it.key() != "id" && it.key() != "a" && it.key() != "b" && it.key() != "push" && it.key() != "spin")
							Add(f, Finding::WARNING, p + "/" + it.key(), "unknown key: kept, not used");
					stack.joints.push_back(jt);
				}
			}
			for (auto it = s.begin(); it != s.end(); ++it)
				if (it.key() != "members" && it.key() != "joints") Add(f, Finding::WARNING, "stack/" + it.key(), "unknown key: kept, not used");
		}
	}
	auto qi = def.extra.find("sequence");
	if (qi != def.extra.end()) {
		any = true;
		const json &q = *qi;
		if (!q.is_array()) Add(f, Finding::ERROR, "sequence", "must be an array of steps");
		else for (size_t i = 0; i < q.size(); i++) {
			const json &x = q[i];
			std::string p = ElemPath("sequence", x, i);
			if (!x.is_object()) { Add(f, Finding::ERROR, p, "must be an object {id, label, auto, enabledWhen, do}"); continue; }
			Step st;
			auto str = [&](const char *k, std::string &v, bool req) {
				if (!x.contains(k)) { if (req) Add(f, Finding::ERROR, p + "/" + k, "missing (a string)"); return; }
				if (!x[k].is_string()) Add(f, Finding::ERROR, p + "/" + k, "must be a string");
				else v = x[k].get<std::string>();
			};
			str("id", st.id, true);
			str("label", st.label, false);
			str("auto", st.autoWhen, false);
			str("enabledWhen", st.enabledWhen, false);
			if (!x.contains("do")) Add(f, Finding::ERROR, p + "/do", "missing (what the step does)");
			else {
				const json &d = x["do"];
				std::vector<const json*> list;
				if (d.is_object()) list.push_back(&d);
				else if (d.is_array()) for (const auto &e : d) list.push_back(&e);
				else Add(f, Finding::ERROR, p + "/do", "must be an object or an array of objects");
				for (size_t k = 0; k < list.size(); k++) {
					Effect e;
					std::string err;
					std::string ep = p + "/do" + (d.is_array() ? "/#" + std::to_string(k) : "");
					if (ReadEffect(*list[k], e, err)) {
						for (auto it = list[k]->begin(); it != list[k]->end(); ++it)
							if (!IsOp(it.key()) && it.key() != "push" && it.key() != "spin") Add(f, Finding::WARNING, ep + "/" + it.key(), "unknown key: kept, not used");
						st.effects.push_back(e);
					} else Add(f, Finding::ERROR, ep, err);
				}
			}
			for (auto it = x.begin(); it != x.end(); ++it)
				if (it.key() != "id" && it.key() != "label" && it.key() != "auto" && it.key() != "enabledWhen" && it.key() != "do")
					Add(f, Finding::WARNING, p + "/" + it.key(), "unknown key: kept, not used");
			steps.push_back(st);
		}
	}
	return any;
}

namespace {

bool IsShipGroup (const VesselDef &def, const std::string &g)
{
	if (g == "main" || g == "retro" || g == "hover") return true;
	for (const auto &u : def.groups.user) if (u.first == g) return true;
	return false;
}

const Dock *FindDock (const VesselDef &def, const std::string &id)
{
	for (const auto &d : def.docks) if (d.id == id) return &d;
	return nullptr;
}

void CheckEffect (const VesselDef &def, const Stack &stack, bool hasSteps, bool inStep, const Effect &e,
	const std::string &p, std::vector<Finding> &f)
{
	auto err = [&](const std::string &m) { f.push_back({Finding::ERROR, p, m}); };
	if (e.op == "ignite" || e.op == "shutdown") {
		for (const auto &t : e.targets)
			if (t != "ship" && !stack.FindMember(t) && !IsShipGroup(def, t) && !def.FindThruster(t) && !def.FindPart(t)) // [impl18] (an engine: a thruster, or a part's)
				err(e.op + ": \"" + t + "\" is not a stack member, \"ship\", a thruster group of this vessel (main, retro, hover, a user group), a thruster nor a part");
	} else if (e.op == "separate") {
		for (const auto &t : e.targets)
			if (!stack.FindJoint(t) && !FindDock(def, t)) err("separate: no joint nor dock \"" + t + "\"");
	} else if (e.op == "jettison") {
		if (e.targets.empty()) f.push_back({Finding::WARNING, p, "jettison: no part picked yet (it drops nothing)"}); // [impl16]
		for (const auto &t : e.targets) {
			const Part *pt = def.FindPart(t);
			if (!pt) { err("jettison: no part \"" + t + "\""); continue; }
			const Part &d = DataOf(def, *pt);
			if (pt->parent.empty()) err("jettison: \"" + t + "\" is the root part");
			else if (d.mesh.empty() || d.mass <= 0) err("jettison: part \"" + t + "\" needs a mesh and a mass to leave as a piece (it is part of the one above it)");
		}
	} else if (e.op == "wait") {
		if (!inStep) f.push_back({Finding::WARNING, p, "wait: only a sequence step waits; in an action it does nothing"});
	} else if (e.op == "release") {
		for (const auto &t : e.targets) {
			if (t == "stand") continue; // [impl13] the launch stand (StandHold: it lets go once a step has run and the thrust holds the weight)
			bool found = false;
			for (const auto &a : def.attachments) if (a.id == t) found = true;
			if (!found) err("release: no attachment \"" + t + "\"");
		}
	} else if (e.op == "stage") {
		if (inStep) err("stage: a step cannot run the sequence (only actions and the Stage key do)");
		else if (e.targets.empty() || e.targets[0] != "next") err("stage: \"next\" (the step now due)");
		else if (!hasSteps) err("stage: the vessel has no sequence");
	} else if (e.op == "action") {
		if (!inStep) err("action: only a sequence step runs an action");
		else if (e.targets.empty() || !def.FindAction(e.targets[0])) err("action: no action \"" + (e.targets.empty() ? std::string() : e.targets[0]) + "\"");
	}
}

} // namespace

void Validate (const VesselDef &def, std::vector<Finding> &f)
{
	Stack stack;
	std::vector<Step> steps;
	if (!Read(def, stack, steps, &f)) return;

	// members
	std::set<std::string> ids;
	for (const auto &m : stack.members) {
		std::string p = "stack/members/" + m.id;
		if (m.id.empty()) continue; // (reported)
		if (!OneWord(m.id) || m.id.find('.') != std::string::npos || m.id.find(':') != std::string::npos)
			f.push_back({Finding::ERROR, p + "/id", "one word without '.' or ':' (channels name it: stack:<member>.<channel>)"});
		if (m.id == "ship") f.push_back({Finding::ERROR, p + "/id", "\"ship\" is this vessel's name in joints"});
		if (!ids.insert(m.id).second) f.push_back({Finding::ERROR, p, "duplicate member id"});
		if (m.id == "main" || m.id == "retro" || m.id == "hover") f.push_back({Finding::ERROR, p + "/id", "\"" + m.id + "\" is a thruster group's name (ignite and shutdown name both)"});
		if (m.cls.empty()) f.push_back({Finding::ERROR, p + "/class", "must not be empty"});
		else if (m.cls == def.className) f.push_back({Finding::ERROR, p + "/class", "a member of its own class (it would make itself again)"});
	}

	// joints: ends, docks used once, a tree reaching every member from the ship
	std::set<std::string> jids, used;
	std::map<std::string, std::vector<std::string>> adj;
	for (const auto &j : stack.joints) {
		std::string p = "stack/joints/" + j.id;
		if (!j.id.empty() && !jids.insert(j.id).second) f.push_back({Finding::ERROR, p, "duplicate joint id"});
		if (!j.id.empty() && FindDock(def, j.id)) f.push_back({Finding::WARNING, p, "a joint and a dock of the same id: separate \"" + j.id + "\" is the joint"});
		bool ok = true;
		for (const JointEnd *e : {&j.a, &j.b}) {
			if (e->member.empty()) { ok = false; continue; } // (reported)
			std::string ep = p + "/" + (e == &j.a ? "a" : "b");
			if (e->member == "ship") {
				const Dock *d = FindDock(def, e->dock);
				if (!d) { f.push_back({Finding::ERROR, ep, "this vessel has no dock \"" + e->dock + "\""}); ok = false; }
				else if (!IsJointDock(*d)) f.push_back({Finding::WARNING, ep, "dock \"" + e->dock + "\" is not marked \"joint\": true (it is offered for docking)"});
			} else if (!stack.FindMember(e->member)) { f.push_back({Finding::ERROR, ep, "no member \"" + e->member + "\""}); ok = false; }
			if (!used.insert(e->member + ":" + e->dock).second) f.push_back({Finding::ERROR, ep, "dock " + e->member + ":" + e->dock + " is in two joints"});
		}
		if (j.a.member == j.b.member && !j.a.member.empty()) { f.push_back({Finding::ERROR, p, "joins a vessel to itself"}); ok = false; }
		if (ok) adj[j.a.member].push_back(j.b.member), adj[j.b.member].push_back(j.a.member);
	}
	{
		std::set<std::string> seen{"ship"};
		std::vector<std::string> todo{"ship"};
		size_t edges = 0;
		while (!todo.empty()) {
			std::string x = todo.back();
			todo.pop_back();
			for (const auto &y : adj[x]) {
				edges++;
				if (seen.insert(y).second) todo.push_back(y);
			}
		}
		for (const auto &m : stack.members)
			if (!m.id.empty() && !seen.count(m.id))
				f.push_back({Finding::WARNING, "stack/members/" + m.id, "no joint joins it to the ship: it is created apart, not docked"});
		if (edges / 2 > seen.size() - 1) f.push_back({Finding::WARNING, "stack/joints", "the joints make a loop: the stack is docked as a tree (a joint is left out)"});
	}

	// the sequence
	std::set<std::string> sids;
	for (const auto &s : steps) {
		std::string p = "sequence/" + s.id;
		if (!s.id.empty() && (!OneWord(s.id) || s.id == "end")) f.push_back({Finding::ERROR, p + "/id", "one word, not \"end\" (the scenario names the step due: STAGE_STEP <id>)"});
		if (!s.id.empty() && !sids.insert(s.id).second) f.push_back({Finding::ERROR, p, "duplicate step id"});
		std::string why;
		if (!CheckExpr(def, s.autoWhen, why)) f.push_back({Finding::ERROR, p + "/auto", why});
		if (!CheckExpr(def, s.enabledWhen, why)) f.push_back({Finding::ERROR, p + "/enabledWhen", why});
		if (s.effects.empty()) f.push_back({Finding::WARNING, p + "/do", "the step does nothing"});
		for (size_t k = 0; k < s.effects.size(); k++)
			CheckEffect(def, stack, !steps.empty(), true, s.effects[k], p + "/do/#" + std::to_string(k), f);
	}
	if (!steps.empty()) {
		bool stageAction = false;
		for (const auto &a : def.actions) for (const auto &e : a.effects) if (e.op == "stage") stageAction = true;
		if (!stageAction) f.push_back({Finding::INFO, "sequence", "no action runs it: the Stage key (Space) does"});
	}
}

void ValidateActionEffect (const VesselDef &def, const ActionEffect &a, const std::string &path, std::vector<Finding> &f)
{
	Effect e;
	std::string err;
	if (!FromAction(a, e, err)) { f.push_back({Finding::ERROR, path, err}); return; }
	Stack stack;
	std::vector<Step> steps;
	Read(def, stack, steps, nullptr);
	CheckEffect(def, stack, !steps.empty(), false, e, path, f);
}

int CheckChannel (const VesselDef &def, const std::string &name, std::string &why)
{
	if (name == "stage:step") {
		if (def.extra.contains("sequence")) return 1;
		why = "channel \"stage:step\": the vessel has no sequence";
		return 0;
	}
	if (name.compare(0, 10, "crossfeed:") == 0) { // [r19] whether a thruster burns a docked member's tank now (VesselStack)
		std::string mem, tid;
		const Thruster *t = def.FindThruster(name.substr(10));
		if (t && SplitMemberTank(t->tank, mem, tid)) return 1;
		why = "channel \"" + name + "\": crossfeed:<thruster> names a thruster burning a member's tank (\"tank\": \"<member>/<tank>\")";
		return 0;
	}
	if (name.compare(0, 6, "stack:") != 0) return -1;
	std::string rest = name.substr(6);
	size_t dot = rest.find('.');
	if (dot == std::string::npos || dot == 0 || dot + 1 >= rest.size()) {
		why = "channel \"" + name + "\": stack:<member>.<channel> (e.g. stack:s1.tank:main)";
		return 0;
	}
	Stack stack;
	std::vector<Step> steps;
	Read(def, stack, steps, nullptr);
	if (!stack.FindMember(rest.substr(0, dot))) {
		why = "channel \"" + name + "\": no stack member \"" + rest.substr(0, dot) + "\"";
		return 0;
	}
	return 1; // (the member's own channel is checked when it flies: its definition is its own)
}

} // namespace stack

namespace {
	// [r19] (task 6.4) the steps lift the ship off: a step releases the launch stand, or lights engines before any step
	// drops anything ([accfixA] apart from the members: LiftsOff)
	bool StepsLiftOff (const std::vector<stack::Step> &steps)
	{
		for (const auto &step : steps) {
			bool drops = false;
			for (const auto &e : step.effects) {
				if (e.op == "release") {
					for (const auto &t : e.targets) {
						if (t == "stand") return true; // (let go of the launch stand: it lifts off)
						drops = true;                  // (an attachment let go: something leaves)
					}
				} else if ((e.op == "separate" || e.op == "jettison") && !e.targets.empty ()) drops = true;
				else if (e.op == "ignite" && !drops) return true; // (lit before anything leaves: its lift-off)
			}
			if (drops) return false; // (something dropped first: launched from a carrier, not from the ground)
		}
		return false;
	}
}

namespace {
	// [accfixA] the steps' parse, kept by what it reads (extra.sequence and extra.stack): the hangar asks the rule each
	// frame (its figures, the Fly card) - parsed again only when the steps or the stack change
	struct LiftMemo { json seq, stack; bool members = false, lifts = false, used = false; };
	const LiftMemo &Lift (const VesselDef &def)
	{
		static thread_local LiftMemo memo[4];
		static thread_local int next = 0;
		static const json none;
		auto at = [&](const char *k) -> const json & { auto it = def.extra.find (k); return it == def.extra.end () ? none : *it; };
		const json &seq = at ("sequence"), &stk = at ("stack");
		for (const LiftMemo &m : memo) if (m.used && m.seq == seq && m.stack == stk) return m;
		LiftMemo &m = memo[next];
		next = (next + 1) % 4;
		stack::Stack st;
		std::vector<stack::Step> steps;
		stack::Read (def, st, steps);
		m.seq = seq, m.stack = stk, m.used = true;
		m.members = !st.members.empty ();
		m.lifts = StepsLiftOff (steps);
		return m;
	}
}

// [r19] (task 6.4) VesselDef.h: a stack launch, from the steps as the stack runs them (stack::Read's effects)
bool StackLaunch (const VesselDef &def)
{
	const LiftMemo &m = Lift (def);
	return m.members && m.lifts;
}

// [accfixA] VesselDef.h: the sequence lifts the ship off, whatever its stages
bool LiftsOff (const VesselDef &def) { return Lift (def).lifts; }

} // namespace vdef
