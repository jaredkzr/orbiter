// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The logic block of a vessel definition: read and checked (VesselDefLogic.h).

#include "VesselDefLogic.h"
#include <cmath>
#include <cstdio>
#include <set>

namespace vdef {

const char *const LOGIC_HOOK_NAMES[HOOK_COUNT] = {
	"setclasscaps", "postcreation", "prestep", "poststep",
	"navprocess", "drawhud", "renderhud", "consumebufferedkey",
	"consumedirectkey", "savestate", "loadstate", "dockevent",
	"partlost", "splashdown", "destroy"
};

int LogicHookIndex (const std::string &name)
{
	for (int i = 0; i < HOOK_COUNT; i++) if (name == LOGIC_HOOK_NAMES[i]) return i;
	return -1;
}

namespace {

// a Lua identifier (state ids are fields of the script's `state` table and
// words of a scenario line; airfoil functions are names in the script)
bool IsName (const std::string &s)
{
	if (s.empty() || !(isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
	for (char c : s) if (!(isalnum((unsigned char)c) || c == '_')) return false;
	return true;
}

// a file beside the definition: a relative path without ".." that stays in
// the vessel's folder
bool IsLocalFile (const std::string &s)
{
	if (s.empty() || s[0] == '/' || s[0] == '\\' || s.find(':') != std::string::npos) return false;
	if (s.find("..") != std::string::npos) return false;
	for (char c : s) if (!(isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' || c == '/')) return false;
	return true;
}

} // namespace

bool ParseLogic (const VesselDef &def, Logic &out, std::vector<Finding> &f)
{
	out = Logic();
	auto it = def.extra.find("logic");
	if (it == def.extra.end() || it->is_null()) return true;
	out.present = true;
	bool ok = true;
	auto err = [&](const std::string &p, const std::string &m) { f.push_back({Finding::ERROR, p, m}); ok = false; };
	auto warn = [&](const std::string &p, const std::string &m) { f.push_back({Finding::WARNING, p, m}); };
	const json &j = *it;
	if (!j.is_object()) { err("logic", "must be an object"); return false; }

	if (j.contains("script") && !j["script"].is_null()) {
		if (!j["script"].is_string()) err("logic/script", "must be a string");
		else {
			out.script = j["script"].get<std::string>();
			if (!IsLocalFile(out.script)) err("logic/script", "must be a file in the vessel's folder (a relative path, no \"..\")");
		}
	}
	if (j.contains("hooks") && !j["hooks"].is_null()) {
		if (!j["hooks"].is_array()) err("logic/hooks", "must be an array of hook names");
		else for (const auto &h : j["hooks"]) {
			if (!h.is_string()) { err("logic/hooks", "must be an array of hook names"); continue; }
			std::string n = h.get<std::string>();
			int k = LogicHookIndex(n);
			if (k < 0) {
				std::string names;
				for (int i = 0; i < HOOK_COUNT; i++) names += (i ? ", " : "") + std::string(LOGIC_HOOK_NAMES[i]);
				err("logic/hooks", "unknown hook \"" + n + "\" (" + names + ")");
				continue;
			}
			if (out.hooks[k]) warn("logic/hooks", "\"" + n + "\" listed twice");
			out.hooks[k] = true;
			out.hookList.push_back(n);
		}
	}
	if (j.contains("state"))
		warn("logic/state", "no longer read: declare state in the top-level \"states\" list (the script uses it as state.<id>)");
	for (auto k = j.begin(); k != j.end(); ++k)
		if (k.key() != "script" && k.key() != "hooks" && k.key() != "state")
			warn("logic/" + k.key(), "unknown key: kept, not used");
	if (out.script.empty() && !out.hookList.empty())
		err("logic/hooks", "hooks need a script (logic.script)");
	return ok;
}

void ValidateLogic (const VesselDef &def, std::vector<Finding> &f)
{
	Logic lg;
	ParseLogic(def, lg, f);
	if (lg.present && lg.script.empty())
		f.push_back({Finding::INFO, "logic", "no script: the block does nothing"});
	// actions whose effect is a function of the logic script
	for (const auto &a : def.actions)
		for (size_t i = 0; i < a.effects.size(); i++) {
			const ActionEffect &e = a.effects[i];
			if (e.op != "lua") continue;
			std::string p = "actions/" + a.id + "/do" + (a.doList ? "/#" + std::to_string(i) : "");
			if (!IsName(e.target)) f.push_back({Finding::ERROR, p + "/lua", "the name of a function of the logic script"});
			if (lg.script.empty()) f.push_back({Finding::ERROR, p, "a \"lua\" effect needs a logic script (logic.script)"});
		}
	// airfoils whose coefficients are a function of the logic script
	for (const auto &a : def.aero.airfoils) {
		if (!a.model.is_object() || a.model.value("type", "") != "lua") continue;
		std::string p = "aero/airfoils/" + a.id + "/model";
		if (!a.model.contains("fn") || !a.model["fn"].is_string() || !IsName(a.model["fn"].get<std::string>()))
			f.push_back({Finding::ERROR, p + "/fn", "missing (the name of a function of the logic script)"});
		if (lg.script.empty())
			f.push_back({Finding::ERROR, p, "a \"lua\" model needs a logic script (logic.script)"});
	}
}

} // namespace vdef
