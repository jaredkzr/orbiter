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

const char *LogicStateTypeName (LogicState::Type t)
{
	switch (t) {
	case LogicState::INT: return "int";
	case LogicState::BOOL: return "bool";
	case LogicState::STRING: return "string";
	default: return "number";
	}
}

const LogicState *Logic::FindState (const std::string &id) const
{
	for (const auto &s : state) if (s.id == id) return &s;
	return nullptr;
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
	if (j.contains("state") && !j["state"].is_null()) {
		if (!j["state"].is_array()) err("logic/state", "must be an array");
		else {
			std::set<std::string> ids;
			for (size_t i = 0; i < j["state"].size(); i++) {
				const json &s = j["state"][i];
				std::string p = "logic/state/#" + std::to_string(i);
				if (!s.is_object()) { err(p, "must be an object"); continue; }
				LogicState st;
				if (!s.contains("id") || !s["id"].is_string()) { err(p + "/id", "missing (a string)"); continue; }
				st.id = s["id"].get<std::string>();
				p = "logic/state/" + st.id;
				if (!IsName(st.id)) err(p + "/id", "must be a name (letters, digits, _; not starting with a digit)");
				if (!ids.insert(st.id).second) err(p, "duplicate id");
				std::string type = s.contains("type") && s["type"].is_string() ? s["type"].get<std::string>() : "number";
				if (s.contains("type") && !s["type"].is_string()) err(p + "/type", "must be a string");
				if (type == "number") st.type = LogicState::NUMBER;
				else if (type == "int") st.type = LogicState::INT;
				else if (type == "bool") st.type = LogicState::BOOL;
				else if (type == "string") st.type = LogicState::STRING;
				else err(p + "/type", "unknown type \"" + type + "\" (number, int, bool, string)");
				if (s.contains("default") && !s["default"].is_null()) {
					const json &d = s["default"];
					switch (st.type) {
					case LogicState::NUMBER:
						if (!d.is_number() || !std::isfinite(d.get<double>())) err(p + "/default", "must be a number");
						else st.num = d.get<double>();
						break;
					case LogicState::INT:
						if (!d.is_number_integer()) err(p + "/default", "must be an integer");
						else st.num = (double)d.get<long long>();
						break;
					case LogicState::BOOL:
						if (!d.is_boolean()) err(p + "/default", "must be true or false");
						else st.num = d.get<bool>() ? 1 : 0;
						break;
					case LogicState::STRING:
						if (!d.is_string()) err(p + "/default", "must be a string");
						else {
							st.str = d.get<std::string>();
							if (st.str.find_first_of("\r\n") != std::string::npos) err(p + "/default", "must be one line");
						}
						break;
					}
				}
				if (s.contains("saved") && !s["saved"].is_null()) {
					if (!s["saved"].is_boolean()) err(p + "/saved", "must be true or false");
					else st.saved = s["saved"].get<bool>();
				}
				for (auto k = s.begin(); k != s.end(); ++k)
					if (k.key() != "id" && k.key() != "type" && k.key() != "default" && k.key() != "saved")
						warn(p + "/" + k.key(), "unknown key: kept, not used");
				out.state.push_back(st);
			}
		}
	}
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
	if (lg.present && lg.script.empty() && lg.state.empty())
		f.push_back({Finding::INFO, "logic", "neither a script nor state: the block does nothing"});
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

std::string LogicStateValueText (const LogicState &s, double num, const std::string &str)
{
	char buf[64];
	switch (s.type) {
	case LogicState::INT: snprintf(buf, sizeof(buf), "%.0f", num); return buf;
	case LogicState::BOOL: return num != 0 ? "1" : "0";
	case LogicState::STRING: return str;
	default: snprintf(buf, sizeof(buf), "%.17g", num); return buf;
	}
}

} // namespace vdef
