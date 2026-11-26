// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The logic of a generic vessel: GenericVesselLogic.h, Doc/VesselDef.md
// ("Logic"). Stage 3 of the vessel definition plan.
//
// The interpreter. One per vessel, from LuaInline (oapiCreateInterpreter):
// the vessel API of LuaInterpreter and oapi_init.lua, as a ScriptVessel's.
// The hooks are called directly on the Orbiter thread (as ScriptVessel
// does); the interpreter's own thread stays idle (no per-frame hand-off:
// a logic script has no background jobs).
//
// Sandbox. The script and the modules it requires run in an environment
// table of their own, never in the interpreter's globals.
// - Restricted (the default): the base functions (no load, loadstring,
//   loadfile, dofile, getfenv, setfenv, module), math, string, table,
//   coroutine, os.time/clock/date/difftime, the vector and matrix
//   libraries, bit, term, vessel, audio, xrsound, the API's constant tables
//   and helpers (_V, Class, ...), and oapi without its file and session
//   functions (openfile, closefile, savescenario, save_scenario,
//   save_surface, replay_export, open_help, exit). No io, debug, package,
//   proc (frame skipping), run, run_global. require loads modules from the
//   vessel's folder only (Vessels/<Class>/<name>.lua), as source (a binary
//   chunk can break out of any environment). vi:export_def (writes a file)
//   is removed from this interpreter's vessel methods. Each call into the
//   script is limited in instructions (ORBITER_LOGIC_MAXSTEPS, millions;
//   default 50) and the interpreter in memory (ORBITER_LOGIC_MAXMEM, MB;
//   default 64): a runaway call fails as a Lua error.
// - Full (ORBITER_LOGIC_ACCESS=full, for local development): the
//   environment reads through to the interpreter's globals (io, os,
//   require, package, debug, ...); no limits.
//
// Channels. channel(name) asks the vessel's channel source (when the
// behaviour work sets one), then the built-in names resolved here: state:<id>,
// anim:<id>, thruster:<id>, group:<name>, tank:<id> (fill 0..1), and the
// flight values landed, alt, dynp, mach, airspeed, groundspeed, aoa.

#include "GenericVesselLogic.h"
#include "VesselDef.h"
#include "VesselDefLogic.h"
#include "Log.h"
#include "VesselAPI.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <vector>
extern "C" {
#include <lua/lua.h>
#include <lua/lualib.h>
#include <lua/lauxlib.h>
}

using namespace vdef;

namespace generic_vessel {

namespace {

const char *REGKEY = "vdef.logic";   // the registry's pointer to the Impl
const int HOOK_EVERY = 10000;        // instructions between budget checks

// Builds the script's environment (run with the interpreter's globals).
// Arguments: full access (bool), the vessel's folder. Returns the
// environment and the loader of source chunks into it.
const char *PRELUDE = R"LUA(
local full, dir = ...
local G = _G
local function copy (t) local c = {} for k, v in pairs(t) do c[k] = v end return c end
local env
if full then
	env = setmetatable({}, {__index = G})
else
	env = {}
	for _, k in ipairs({"assert", "error", "ipairs", "next", "pairs", "pcall", "xpcall", "select",
		"tonumber", "tostring", "type", "unpack", "rawequal", "rawget", "rawset", "setmetatable",
		"getmetatable", "print", "_VERSION", "gcinfo", "collectgarbage"}) do env[k] = G[k] end
	for _, k in ipairs({"math", "string", "table", "coroutine", "vec", "mat", "bit", "term",
		"vessel", "audio", "xrsound"}) do
		if type(G[k]) == "table" then env[k] = copy(G[k]) end
	end
	env.os = {time = os.time, clock = os.clock, date = os.date, difftime = os.difftime}
	env.oapi = copy(G.oapi)
	for _, k in ipairs({"exit", "openfile", "closefile", "savescenario", "save_scenario",
		"save_surface", "replay_export", "open_help"}) do env.oapi[k] = nil end
	-- the API's constant tables and values (THGROUP, OAPI_KEY, PI, ...)
	for k, v in pairs(G) do
		if type(k) == "string" and k:match("^[A-Z][A-Z0-9_]*$") then
			env[k] = type(v) == "table" and copy(v) or v
		end
	end
	for _, k in ipairs({"_V", "_M", "_R", "_COLOUR4", "_RGB", "Class", "scenario_lines",
		"scenario_line_match", "simplecopy", "ktable"}) do env[k] = G[k] end
end
env._G = env

-- source chunks only, into the environment
local function loadtext (path)
	local f = io.open(path, "rb")
	if not f then return nil, "cannot open " .. path end
	local s = f:read("*a")
	f:close()
	if s:sub(1, 1) == "\27" then return nil, path .. ": a compiled chunk (only source is loaded)" end
	local fn, err = loadstring(s, "@" .. path)
	if not fn then return nil, err end
	setfenv(fn, env)
	return fn
end

-- modules beside the definition: require("name") or require("sub.name")
local loaded = {}
env.require = function (name)
	if type(name) ~= "string" or not name:match("^[%w_]+$") and not name:match("^[%w_]+[%w_%.]*[%w_]$") or name:find("%.%.") then
		error("require: a module name beside the definition (letters, digits, _ and .)", 2)
	end
	if loaded[name] ~= nil then return loaded[name] end
	local fn, err = loadtext(dir .. "/" .. (name:gsub("%.", "/")) .. ".lua")
	if not fn then
		if full then return G.require(name) end
		error("require: " .. err, 2)
	end
	local r = fn(name)
	if r == nil then r = true end
	loaded[name] = r
	return r
end
return env, loadtext
)LUA";

int Traceback (lua_State *L)
{
	lua_getfield(L, LUA_GLOBALSINDEX, "debug");
	if (!lua_istable(L, -1)) { lua_pop(L, 1); return 1; }
	lua_getfield(L, -1, "traceback");
	lua_pushvalue(L, 1);
	lua_pushinteger(L, 2);
	lua_call(L, 2, 1);
	return 1;
}

void PushVector (lua_State *L, double x, double y, double z)
{
	lua_createtable(L, 0, 3);
	lua_pushnumber(L, x); lua_setfield(L, -2, "x");
	lua_pushnumber(L, y); lua_setfield(L, -2, "y");
	lua_pushnumber(L, z); lua_setfield(L, -2, "z");
}

void PushHps (lua_State *L, const HUDPAINTSPEC *hps)
{
	lua_createtable(L, 0, 6);
	lua_pushnumber(L, hps->W); lua_setfield(L, -2, "W");
	lua_pushnumber(L, hps->H); lua_setfield(L, -2, "H");
	lua_pushnumber(L, hps->CX); lua_setfield(L, -2, "CX");
	lua_pushnumber(L, hps->CY); lua_setfield(L, -2, "CY");
	lua_pushnumber(L, hps->Scale); lua_setfield(L, -2, "Scale");
	lua_pushnumber(L, hps->Markersize); lua_setfield(L, -2, "Markersize");
}

// as LuaInterpreter's: one userdata per sketchpad, kept in the registry
void PushSketchpad (lua_State *L, oapi::Sketchpad *skp)
{
	lua_pushlightuserdata(L, skp);
	lua_gettable(L, LUA_REGISTRYINDEX);
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		oapi::Sketchpad **p = (oapi::Sketchpad**)lua_newuserdata(L, sizeof(oapi::Sketchpad*));
		*p = skp;
		luaL_getmetatable(L, "SKP.vtable");
		lua_setmetatable(L, -2);
		lua_pushlightuserdata(L, skp);
		lua_pushvalue(L, -2);
		lua_settable(L, LUA_REGISTRYINDEX);
	}
}

double EnvNumber (const char *name, double def)
{
	const char *s = getenv(name);
	if (!s || !*s) return def;
	char *end;
	double v = strtod(s, &end);
	return end != s && v > 0 ? v : def;
}

} // namespace

// =======================================================================

struct LuaAirfoil {
	VesselLogic::Impl *d;
	std::string fn;
	int ref;
	int nerr = 0;
};

struct VesselLogic::Impl {
	VesselLogic *self = nullptr;
	VESSEL *v = nullptr;
	std::string cls, dir;
	vdef::Logic lg;
	std::vector<double> num;              // state values (lg.state order)
	std::vector<std::string> str;
	LogicIds ids;
	std::map<std::string, THGROUP_TYPE> groupType;
	std::map<std::string, THGROUP_HANDLE> userGroup;

	// the interpreter (a script only)
	INTERPRETERHANDLE hInterp = 0;
	lua_State *L = nullptr;
	int envRef = LUA_NOREF;
	bool restricted = true;
	bool live = false;                    // the script loaded; hooks are called
	bool hookOn[HOOK_COUNT] = {};
	int nerr[HOOK_COUNT] = {};
	long long steps = 0, maxSteps = 0;   // instructions in this call, the limit
	// the interpreter's memory: its allocator, wrapped (restricted: a limit
	// while the script runs; an allocation over it fails as a Lua error)
	struct Alloc {
		lua_Alloc f = nullptr;
		void *ud = nullptr;
		long long used = 0, limit = 0;
		bool enforce = false;
	} mem;
	static void *LimitAlloc (void *ud, void *ptr, size_t osize, size_t nsize);
	std::deque<LuaAirfoil> airfoils;

	int StateIndex (const std::string &id) const
	{
		for (size_t i = 0; i < lg.state.size(); i++) if (lg.state[i].id == id) return (int)i;
		return -1;
	}
	const char *Name () const { return v ? v->GetName() : "?"; }

	void Error (const char *where, const char *msg);
	bool Begin (int hook);              // pushes the hook's function: false if none
	bool End (int hook, int nargs, int nres);
	bool PCall (const char *where, int nargs, int nres, int *errcount);

	bool InitInterpreter (const std::string &scriptPath, const vdef::VesselDef &def);
	void PushIds ();
	void MakeLuaAirfoils (const vdef::VesselDef &def);
	static void AirfoilCoeff (VESSEL *v, double aoa, double M, double Re, void *context, double *cl, double *cm, double *cd);
};

namespace {

VesselLogic::Impl *ImplOf (lua_State *L)
{
	lua_getfield(L, LUA_REGISTRYINDEX, REGKEY);
	VesselLogic::Impl *d = (VesselLogic::Impl*)lua_touserdata(L, -1);
	lua_pop(L, 1);
	return d;
}

// the instructions of a call (restricted environment)
void CountHook (lua_State *L, lua_Debug *)
{
	VesselLogic::Impl *d = ImplOf(L);
	if (!d) return;
	d->steps += HOOK_EVERY;
	if (d->maxSteps && d->steps > d->maxSteps)
		luaL_error(L, "logic: more than %d million instructions in one call (ORBITER_LOGIC_MAXSTEPS)", (int)(d->maxSteps / 1000000));
}

// ---- state: the script's `state` table (state.mode, state.mode = 2)

int StateGet (lua_State *L)
{
	VesselLogic::Impl *d = (VesselLogic::Impl*)lua_touserdata(L, lua_upvalueindex(1));
	const char *id = luaL_checkstring(L, 2);
	int i = d->StateIndex(id);
	if (i < 0) return luaL_error(L, "state: no \"%s\" in the definition's logic.state", id);
	switch (d->lg.state[i].type) {
	case LogicState::BOOL: lua_pushboolean(L, d->num[i] != 0); break;
	case LogicState::STRING: lua_pushstring(L, d->str[i].c_str()); break;
	default: lua_pushnumber(L, d->num[i]);
	}
	return 1;
}

int StateSet (lua_State *L)
{
	VesselLogic::Impl *d = (VesselLogic::Impl*)lua_touserdata(L, lua_upvalueindex(1));
	const char *id = luaL_checkstring(L, 2);
	int i = d->StateIndex(id);
	if (i < 0) return luaL_error(L, "state: no \"%s\" in the definition's logic.state", id);
	const LogicState &s = d->lg.state[i];
	switch (s.type) {
	case LogicState::NUMBER:
		if (lua_type(L, 3) != LUA_TNUMBER) return luaL_error(L, "state.%s: a number expected", id);
		d->num[i] = lua_tonumber(L, 3);
		break;
	case LogicState::INT: {
		double x = lua_type(L, 3) == LUA_TNUMBER ? lua_tonumber(L, 3) : NAN;
		if (!(x == std::floor(x))) return luaL_error(L, "state.%s: an integer expected", id);
		d->num[i] = x;
		} break;
	case LogicState::BOOL:
		if (lua_type(L, 3) != LUA_TBOOLEAN) return luaL_error(L, "state.%s: true or false expected", id);
		d->num[i] = lua_toboolean(L, 3) ? 1 : 0;
		break;
	case LogicState::STRING: {
		if (lua_type(L, 3) != LUA_TSTRING) return luaL_error(L, "state.%s: a string expected", id);
		std::string v = lua_tostring(L, 3);
		if (v.find_first_of("\r\n") != std::string::npos) return luaL_error(L, "state.%s: one line expected", id);
		d->str[i] = v;
		} break;
	}
	return 0;
}

// ---- channel(name) / channel(name, value)

int ChannelFn (lua_State *L)
{
	VesselLogic::Impl *d = (VesselLogic::Impl*)lua_touserdata(L, lua_upvalueindex(1));
	std::string name = luaL_checkstring(L, 1);
	if (lua_gettop(L) >= 2) {
		double x;
		if (lua_isboolean(L, 2)) x = lua_toboolean(L, 2) ? 1 : 0;
		else x = luaL_checknumber(L, 2);
		if (!d->self->SetChannel(name, x)) return luaL_error(L, "channel: \"%s\" does not exist or is read-only", name.c_str());
		return 0;
	}
	double x;
	if (d->self->GetChannel(name, x)) lua_pushnumber(L, x);
	else lua_pushnil(L);
	return 1;
}

// ---- a beacon of the definition (ids.beacons.<id>.active = true)

int BeaconGet (lua_State *L)
{
	BEACONLIGHTSPEC *b = (BEACONLIGHTSPEC*)lua_touserdata(L, lua_upvalueindex(1));
	std::string k = luaL_checkstring(L, 2);
	if (k == "active") lua_pushboolean(L, b->active);
	else if (k == "size") lua_pushnumber(L, b->size);
	else if (k == "falloff") lua_pushnumber(L, b->falloff);
	else if (k == "period") lua_pushnumber(L, b->period);
	else if (k == "duration") lua_pushnumber(L, b->duration);
	else if (k == "tofs") lua_pushnumber(L, b->tofs);
	else lua_pushnil(L);
	return 1;
}

int BeaconSet (lua_State *L)
{
	BEACONLIGHTSPEC *b = (BEACONLIGHTSPEC*)lua_touserdata(L, lua_upvalueindex(1));
	std::string k = luaL_checkstring(L, 2);
	if (k == "active") b->active = lua_toboolean(L, 3) != 0;
	else if (k == "size") b->size = luaL_checknumber(L, 3);
	else if (k == "falloff") b->falloff = luaL_checknumber(L, 3);
	else if (k == "period") b->period = luaL_checknumber(L, 3);
	else if (k == "duration") b->duration = luaL_checknumber(L, 3);
	else if (k == "tofs") b->tofs = luaL_checknumber(L, 3);
	else return luaL_error(L, "beacon: no field \"%s\" (active, size, falloff, period, duration, tofs)", k.c_str());
	return 0;
}

} // namespace

// =======================================================================
// Calls into the script

void VesselLogic::Impl::Error (const char *where, const char *msg)
{
	LOGOUT_ERR("Vessel %s (%s): logic %s: %s", Name(), cls.c_str(), where, msg ? msg : "(no message)");
}

void *VesselLogic::Impl::LimitAlloc (void *ud, void *ptr, size_t osize, size_t nsize)
{
	Alloc *a = (Alloc*)ud;
	long long grow = (long long)nsize - (long long)osize;
	if (grow > 0 && a->enforce && a->limit && a->used + grow > a->limit) return nullptr;
	void *p = a->f(a->ud, ptr, osize, nsize);
	if (p || nsize == 0) a->used += grow;
	return p;
}

bool VesselLogic::Impl::PCall (const char *where, int nargs, int nres, int *errcount)
{
	int base = lua_gettop(L) - nargs;
	lua_pushcfunction(L, Traceback);
	lua_insert(L, base);
	bool inner = mem.enforce;  // (a call made while the script runs: counts for the outer one)
	if (!inner) steps = 0;
	mem.enforce = true;        // (the memory limit only while the script runs: outside, a failed allocation would abort)
	int res = lua_pcall(L, nargs, nres, base);
	mem.enforce = inner;
	lua_remove(L, base);
	if (res == 0) return true;
	int n = errcount ? ++*errcount : 1;
	if (n <= 3) {
		const char *msg = lua_tostring(L, -1);
		Error(where, msg);
		if (n == 1) {
			char title[256];
			snprintf(title, sizeof(title), "Vessel logic error (%s)", Name());
			oapiAddNotification(OAPINOTIF_ERROR, title, msg ? msg : "");
		}
		if (n == 3) LOGOUT_WARN("Vessel %s (%s): logic %s: further errors are not logged", Name(), cls.c_str(), where);
	}
	lua_pop(L, 1);
	// (memory over the limit that a collection does not free: the script stops)
	if (mem.limit && mem.used > mem.limit * 9 / 10) {
		lua_gc(L, LUA_GCCOLLECT, 0);
		if (mem.used > mem.limit * 9 / 10) {
			live = false;
			LOGOUT_ERR("Vessel %s (%s): logic: the script keeps its memory near the limit (ORBITER_LOGIC_MAXMEM); it is stopped", Name(), cls.c_str());
		}
	}
	return false;
}

bool VesselLogic::Impl::Begin (int hook)
{
	if (!live || !hookOn[hook]) return false;
	lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
	lua_getfield(L, -1, LOGIC_HOOK_NAMES[hook]);
	lua_remove(L, -2);
	if (lua_isfunction(L, -1)) return true;
	lua_pop(L, 1);
	return false;
}

bool VesselLogic::Impl::End (int hook, int nargs, int nres)
{
	return PCall(LOGIC_HOOK_NAMES[hook], nargs, nres, &nerr[hook]);
}

// ---- Lua airfoils ({"type": "lua", "fn": name}): the script's function
// fn(hVessel, aoa, M, Re) -> cl, cm, cd (as a ScriptVessel's)

void VesselLogic::Impl::AirfoilCoeff (VESSEL *v, double aoa, double M, double Re, void *context, double *cl, double *cm, double *cd)
{
	LuaAirfoil *a = (LuaAirfoil*)context;
	Impl *d = a->d;
	*cl = *cm = *cd = 0.0;
	if (!d->live) return;
	lua_State *L = d->L;
	int top = lua_gettop(L);
	lua_rawgeti(L, LUA_REGISTRYINDEX, a->ref);
	lua_pushlightuserdata(L, v->GetHandle());
	lua_pushnumber(L, aoa);
	lua_pushnumber(L, M);
	lua_pushnumber(L, Re);
	std::string where = "airfoil function " + a->fn;
	if (d->PCall(where.c_str(), 4, 3, &a->nerr)) {
		*cl = lua_tonumber(L, -3);
		*cm = lua_tonumber(L, -2);
		*cd = lua_tonumber(L, -1);
	}
	lua_settop(L, top);
}

void VesselLogic::Impl::MakeLuaAirfoils (const vdef::VesselDef &def)
{
	for (const vdef::Airfoil &a : def.aero.airfoils) {
		if (!a.model.is_object() || a.model.value("type", "") != "lua") continue;
		std::string fn = a.model.value("fn", "");
		bool ok = false;
		if (live) {
			lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
			lua_getfield(L, -1, fn.c_str());
			lua_remove(L, -2);
			if (lua_isfunction(L, -1)) {
				airfoils.push_back({this, fn, luaL_ref(L, LUA_REGISTRYINDEX)});
				AIRFOIL_ORIENTATION align = (a.orientation == "horizontal" ? LIFT_HORIZONTAL : LIFT_VERTICAL);
				VECTOR3 ref = _V(a.ref[0] - ids.cg[0], a.ref[1] - ids.cg[1], a.ref[2] - ids.cg[2]);
				AIRFOILHANDLE h = v->CreateAirfoil3(align, ref, AirfoilCoeff, &airfoils.back(), a.chord, a.area, a.aspect);
				if (h) { ids.airfoils[a.id] = h; ok = true; }
			} else lua_pop(L, 1);
		}
		if (!ok) LOGOUT_WARN("Vessel %s (%s): airfoil %s is not created: the logic script has no function \"%s\"%s",
			Name(), cls.c_str(), a.id.c_str(), fn.c_str(), live ? "" : " (the script did not load)");
	}
}

// ---- the environment's tables

void VesselLogic::Impl::PushIds ()
{
	lua_newtable(L); // ids
	auto handles = [&](const char *name, const std::map<std::string, const void*> &m) {
		lua_newtable(L);
		for (const auto &x : m) { lua_pushlightuserdata(L, (void*)x.second); lua_setfield(L, -2, x.first.c_str()); }
		lua_setfield(L, -2, name);
	};
	auto indices = [&](const char *name, const std::map<std::string, int> &m) {
		lua_newtable(L);
		for (const auto &x : m) { lua_pushnumber(L, x.second); lua_setfield(L, -2, x.first.c_str()); }
		lua_setfield(L, -2, name);
	};
	handles("thrusters", ids.thrusters);
	handles("tanks", ids.tanks);
	handles("docks", ids.docks);
	handles("attachments", ids.attachments);
	handles("airfoils", ids.airfoils);
	handles("surfaces", ids.surfaces);
	indices("anims", ids.anims);
	indices("meshes", ids.meshes);
	// groups: the standard ones by type (THGROUP.*), user groups by handle
	lua_newtable(L);
	for (const auto &g : groupType) { lua_pushnumber(L, g.second); lua_setfield(L, -2, g.first.c_str()); }
	for (const auto &g : userGroup) { lua_pushlightuserdata(L, g.second); lua_setfield(L, -2, g.first.c_str()); }
	lua_setfield(L, -2, "groups");
	// lights: the API's light emitter objects (vi:get_lightemitter)
	lua_newtable(L);
	for (const auto &x : ids.lights) {
		for (DWORD i = 0; i < v->LightEmitterCount(); i++) {
			if (v->GetLightEmitter(i) != x.second) continue;
			lua_getfield(L, LUA_GLOBALSINDEX, "vessel");
			lua_getfield(L, -1, "get_interface");
			lua_remove(L, -2);
			lua_pushlightuserdata(L, v->GetHandle());
			if (lua_pcall(L, 1, 1, 0) == 0) {
				lua_getfield(L, -1, "get_lightemitter");
				lua_insert(L, -2);
				lua_pushnumber(L, i);
				if (lua_pcall(L, 2, 1, 0) == 0) lua_setfield(L, -2, x.first.c_str());
				else lua_pop(L, 1);
			} else lua_pop(L, 1);
			break;
		}
	}
	lua_setfield(L, -2, "lights");
	// beacons: tables whose fields are the beacon's (active, size, ...)
	lua_newtable(L);
	for (const auto &x : ids.beacons) {
		lua_newtable(L);
		lua_createtable(L, 0, 2);
		lua_pushlightuserdata(L, (void*)x.second);
		lua_pushcclosure(L, BeaconGet, 1);
		lua_setfield(L, -2, "__index");
		lua_pushlightuserdata(L, (void*)x.second);
		lua_pushcclosure(L, BeaconSet, 1);
		lua_setfield(L, -2, "__newindex");
		lua_setmetatable(L, -2);
		lua_setfield(L, -2, x.first.c_str());
	}
	lua_setfield(L, -2, "beacons");
}

bool VesselLogic::Impl::InitInterpreter (const std::string &path, const vdef::VesselDef &def)
{
	hInterp = oapiCreateInterpreter();
	L = hInterp ? oapiGetLua(hInterp) : nullptr;
	if (!L) {
		LOGOUT_ERR("Vessel %s (%s): logic: no Lua interpreter (LuaInline)", Name(), cls.c_str());
		return false;
	}
	lua_pushlightuserdata(L, this);
	lua_setfield(L, LUA_REGISTRYINDEX, REGKEY);

	const char *acc = getenv("ORBITER_LOGIC_ACCESS");
	restricted = !(acc && !strcmp(acc, "full"));

	// the environment
	if (luaL_loadbuffer(L, PRELUDE, strlen(PRELUDE), "=vessel logic prelude") != 0) {
		Error("prelude", lua_tostring(L, -1));
		lua_pop(L, 1);
		return false;
	}
	lua_pushboolean(L, !restricted);
	lua_pushstring(L, dir.c_str());
	if (!PCall("prelude", 2, 2, nullptr)) return false;
	int loader = luaL_ref(L, LUA_REGISTRYINDEX); // (pops the loader)
	envRef = luaL_ref(L, LUA_REGISTRYINDEX);     // (pops the environment)

	if (restricted) {
		// (writes a file anywhere)
		luaL_getmetatable(L, "VESSEL.vtable");
		if (lua_istable(L, -1)) { lua_pushnil(L); lua_setfield(L, -2, "export_def"); }
		lua_pop(L, 1);
		maxSteps = (long long)(EnvNumber("ORBITER_LOGIC_MAXSTEPS", 50) * 1e6);
		lua_sethook(L, CountHook, LUA_MASKCOUNT, HOOK_EVERY);
		mem.f = lua_getallocf(L, &mem.ud);
		mem.used = (long long)lua_gc(L, LUA_GCCOUNT, 0) * 1024 + lua_gc(L, LUA_GCCOUNTB, 0);
		mem.limit = (long long)(EnvNumber("ORBITER_LOGIC_MAXMEM", 64) * 1048576.0);
		lua_setallocf(L, LimitAlloc, &mem);
	}

	// vi, ids, state, channel, def
	lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
	lua_getfield(L, LUA_GLOBALSINDEX, "vessel");
	lua_getfield(L, -1, "get_interface");
	lua_remove(L, -2);
	lua_pushlightuserdata(L, v->GetHandle());
	if (!PCall("vi", 1, 1, nullptr)) { lua_pop(L, 1); return false; }
	lua_setfield(L, -2, "vi");
	PushIds();
	lua_setfield(L, -2, "ids");
	lua_newtable(L); // state
	lua_createtable(L, 0, 2);
	lua_pushlightuserdata(L, this);
	lua_pushcclosure(L, StateGet, 1);
	lua_setfield(L, -2, "__index");
	lua_pushlightuserdata(L, this);
	lua_pushcclosure(L, StateSet, 1);
	lua_setfield(L, -2, "__newindex");
	lua_setmetatable(L, -2);
	lua_setfield(L, -2, "state");
	lua_pushlightuserdata(L, this);
	lua_pushcclosure(L, ChannelFn, 1);
	lua_setfield(L, -2, "channel");
	lua_newtable(L); // def
	lua_pushstring(L, cls.c_str()); lua_setfield(L, -2, "class");
	lua_pushstring(L, dir.c_str()); lua_setfield(L, -2, "dir");
	PushVector(L, ids.cg[0], ids.cg[1], ids.cg[2]); lua_setfield(L, -2, "cg");
	lua_pushboolean(L, restricted); lua_setfield(L, -2, "restricted");
	lua_setfield(L, -2, "def");
	lua_pop(L, 1); // (the environment)

	// the script (its top level: functions and constants)
	lua_rawgeti(L, LUA_REGISTRYINDEX, loader);
	lua_pushstring(L, path.c_str());
	bool ok = PCall("loading", 1, 2, nullptr);
	luaL_unref(L, LUA_REGISTRYINDEX, loader);
	if (!ok) return false;
	if (lua_isnil(L, -2)) {
		Error("loading", lua_tostring(L, -1));
		lua_pop(L, 2);
		return false;
	}
	lua_pop(L, 1);
	if (!PCall(lg.script.c_str(), 0, 0, nullptr)) return false;

	// the hooks it lists, and the functions it has
	lua_rawgeti(L, LUA_REGISTRYINDEX, envRef);
	for (int i = 0; i < HOOK_COUNT; i++) {
		lua_getfield(L, -1, LOGIC_HOOK_NAMES[i]);
		bool has = lua_isfunction(L, -1);
		lua_pop(L, 1);
		if (lg.hooks[i] && !has)
			LOGOUT_WARN("Vessel %s (%s): logic: hook \"%s\" is listed, but %s has no function %s", Name(), cls.c_str(), LOGIC_HOOK_NAMES[i], lg.script.c_str(), LOGIC_HOOK_NAMES[i]);
		else if (!lg.hooks[i] && has)
			LOGOUT_WARN("Vessel %s (%s): logic: %s has a function %s, but logic.hooks does not list it: not called", Name(), cls.c_str(), lg.script.c_str(), LOGIC_HOOK_NAMES[i]);
		hookOn[i] = lg.hooks[i] && has;
	}
	lua_pop(L, 1);
	return true;
}

// =======================================================================
// VesselLogic

VesselLogic::VesselLogic (): d(new Impl) { d->self = this; }

VesselLogic::~VesselLogic ()
{
	if (d->L) {
		if (d->Begin(HOOK_DESTROY)) d->End(HOOK_DESTROY, 0, 0);
		d->live = false;
		for (auto &a : d->airfoils) luaL_unref(d->L, LUA_REGISTRYINDEX, a.ref);
		lua_sethook(d->L, nullptr, 0, 0);
		if (d->mem.f) lua_setallocf(d->L, d->mem.f, d->mem.ud); // (the interpreter outlives this)
		lua_pushnil(d->L);
		lua_setfield(d->L, LUA_REGISTRYINDEX, REGKEY);
	}
	if (d->hInterp) oapiDelInterpreter(d->hInterp);
}

std::unique_ptr<VesselLogic> VesselLogic::Create (VESSEL *v, const vdef::VesselDef &def, const std::string &defPath, LogicIds &ids)
{
	std::vector<Finding> f;
	vdef::Logic lg;
	bool ok = ParseLogic(def, lg, f);
	if (!lg.present) return nullptr;
	if (!ok) {
		for (const auto &x : f) if (x.level == Finding::ERROR) LOGOUT_ERR("%s: %s", defPath.c_str(), ToString(x).c_str());
		LOGOUT_ERR("%s: the logic block has errors; the vessel has no logic", defPath.c_str());
		return nullptr;
	}
	std::unique_ptr<VesselLogic> lgc(new VesselLogic);
	Impl *d = lgc->d.get();
	d->v = v;
	d->cls = def.className;
	d->dir = defPath.substr(0, defPath.find_last_of('/'));
	d->lg = lg;
	d->ids = ids;
	for (const auto &s : lg.state) { d->num.push_back(s.num); d->str.push_back(s.str); }

	// thruster groups by name
	d->groupType["main"] = THGROUP_MAIN;
	d->groupType["retro"] = THGROUP_RETRO;
	d->groupType["hover"] = THGROUP_HOVER;
	for (int i = 0; i < 12; i++) d->groupType[RCS_GROUPS[i]] = (THGROUP_TYPE)(THGROUP_ATT_PITCHUP + i);
	{
		// (user groups: GenericVessel makes them in the definition's order,
		// the vessel's only user groups at this point)
		DWORD k = 0;
		for (const auto &u : def.groups.user) {
			if (u.second.empty()) continue;
			THGROUP_HANDLE h = v->GetUserThrusterGroupHandleByIndex(k++);
			if (h) d->userGroup[u.first] = h;
		}
	}

	if (!lg.script.empty()) {
		std::string path = d->dir + "/" + lg.script;
		std::ifstream fs(path);
		if (!fs.good()) LOGOUT_ERR("Vessel %s (%s): logic: script %s not found", d->Name(), d->cls.c_str(), path.c_str());
		else {
			fs.close();
			d->live = d->InitInterpreter(path, def);
			if (!d->live) LOGOUT_ERR("Vessel %s (%s): logic: %s did not load; the vessel runs without its script", d->Name(), d->cls.c_str(), path.c_str());
			else LOGOUT("Vessel %s (%s): logic %s loaded (%s environment, %d KB)", d->Name(), d->cls.c_str(), lg.script.c_str(),
				d->restricted ? "restricted" : "full-access", lua_gc(d->L, LUA_GCCOUNT, 0));
		}
	}
	d->MakeLuaAirfoils(def);
	ids = d->ids; // (with the Lua airfoils)
	if (d->live) {
		// (ids.airfoils with the Lua ones)
		lua_rawgeti(d->L, LUA_REGISTRYINDEX, d->envRef);
		lua_getfield(d->L, -1, "ids");
		lua_getfield(d->L, -1, "airfoils");
		for (const auto &x : d->ids.airfoils) { lua_pushlightuserdata(d->L, (void*)x.second); lua_setfield(d->L, -2, x.first.c_str()); }
		lua_pop(d->L, 3);
	}
	if (d->Begin(HOOK_SETCLASSCAPS)) d->End(HOOK_SETCLASSCAPS, 0, 0);
	return lgc;
}

bool VesselLogic::HasScript () const { return d->live; }

// ---- callbacks

void VesselLogic::PostCreation ()
{
	if (d->Begin(HOOK_POSTCREATION)) d->End(HOOK_POSTCREATION, 0, 0);
}

void VesselLogic::PreStep (double simt, double simdt, double mjd)
{
	if (!d->Begin(HOOK_PRESTEP)) return;
	lua_pushnumber(d->L, simt); lua_pushnumber(d->L, simdt); lua_pushnumber(d->L, mjd);
	d->End(HOOK_PRESTEP, 3, 0);
}

void VesselLogic::PostStep (double simt, double simdt, double mjd)
{
	if (!d->Begin(HOOK_POSTSTEP)) return;
	lua_pushnumber(d->L, simt); lua_pushnumber(d->L, simdt); lua_pushnumber(d->L, mjd);
	d->End(HOOK_POSTSTEP, 3, 0);
}

int VesselLogic::NavProcess (int mode)
{
	if (!d->Begin(HOOK_NAVPROCESS)) return mode;
	lua_pushnumber(d->L, mode);
	if (!d->End(HOOK_NAVPROCESS, 1, 1)) return mode; // (the default autopilots take over)
	int r = lua_isnumber(d->L, -1) ? (int)lua_tonumber(d->L, -1) : mode;
	lua_pop(d->L, 1);
	return r;
}

void VesselLogic::DrawHUD (int mode, const HUDPAINTSPEC *hps, oapi::Sketchpad *skp)
{
	if (!d->Begin(HOOK_DRAWHUD)) return;
	lua_pushnumber(d->L, mode);
	PushHps(d->L, hps);
	PushSketchpad(d->L, skp);
	d->End(HOOK_DRAWHUD, 3, 0);
}

void VesselLogic::RenderHUD (int mode, const HUDPAINTSPEC *hps, SURFHANDLE hTex)
{
	if (!d->Begin(HOOK_RENDERHUD)) return;
	lua_pushnumber(d->L, mode);
	PushHps(d->L, hps);
	lua_pushlightuserdata(d->L, hTex);
	d->End(HOOK_RENDERHUD, 3, 0);
}

int VesselLogic::ConsumeBufferedKey (DWORD key, bool down, char *kstate)
{
	if (!d->Begin(HOOK_CONSUMEBUFFEREDKEY)) return 0;
	lua_pushnumber(d->L, key);
	lua_pushboolean(d->L, down);
	lua_pushlightuserdata(d->L, kstate);
	if (!d->End(HOOK_CONSUMEBUFFEREDKEY, 3, 1)) return 0;
	int r = lua_toboolean(d->L, -1) ? 1 : 0;
	lua_pop(d->L, 1);
	return r;
}

int VesselLogic::ConsumeDirectKey (char *kstate)
{
	if (!d->Begin(HOOK_CONSUMEDIRECTKEY)) return 0;
	lua_pushlightuserdata(d->L, kstate);
	if (!d->End(HOOK_CONSUMEDIRECTKEY, 1, 1)) return 0;
	int r = lua_toboolean(d->L, -1) ? 1 : 0;
	lua_pop(d->L, 1);
	return r;
}

void VesselLogic::DockEvent (int dock, OBJHANDLE mate)
{
	if (!d->Begin(HOOK_DOCKEVENT)) return;
	DOCKHANDLE h = d->v->GetDockHandle((UINT)dock);
	const char *id = nullptr;
	for (const auto &x : d->ids.docks) if (x.second == h) id = x.first.c_str();
	if (id) lua_pushstring(d->L, id); else lua_pushnil(d->L);
	if (mate) lua_pushlightuserdata(d->L, mate); else lua_pushnil(d->L);
	lua_pushnumber(d->L, dock);
	d->End(HOOK_DOCKEVENT, 3, 0);
}

int VesselLogic::Generic (int msgid, int prm, void *context)
{
	if (msgid == VMSG_PARTLOST && context) {
		if (!d->Begin(HOOK_PARTLOST)) return 0;
		const PARTLOSTINFO *pi = (const PARTLOSTINFO*)context;
		lua_createtable(d->L, 0, 4);
		lua_pushnumber(d->L, pi->part); lua_setfield(d->L, -2, "part");
		lua_pushnumber(d->L, pi->nparts); lua_setfield(d->L, -2, "nparts");
		lua_pushnumber(d->L, pi->mass); lua_setfield(d->L, -2, "mass");
		if (pi->hDebris) { lua_pushlightuserdata(d->L, pi->hDebris); lua_setfield(d->L, -2, "debris"); }
		d->End(HOOK_PARTLOST, 1, 0);
	} else if (msgid == VMSG_SPLASHDOWN && context) {
		if (!d->Begin(HOOK_SPLASHDOWN)) return 0;
		const WATERSTATE *ws = (const WATERSTATE*)context;
		lua_createtable(d->L, 0, 6);
		lua_pushnumber(d->L, ws->entrySpeed); lua_setfield(d->L, -2, "entrySpeed");
		lua_pushnumber(d->L, ws->slamMax); lua_setfield(d->L, -2, "slamMax");
		lua_pushnumber(d->L, ws->accMax); lua_setfield(d->L, -2, "accMax");
		lua_pushnumber(d->L, ws->submerged); lua_setfield(d->L, -2, "submerged");
		lua_pushboolean(d->L, ws->afloat); lua_setfield(d->L, -2, "afloat");
		lua_pushboolean(d->L, ws->flooded); lua_setfield(d->L, -2, "flooded");
		d->End(HOOK_SPLASHDOWN, 1, 0);
	}
	return 0;
}

// ---- scenario state

void VesselLogic::SaveState (FILEHANDLE scn)
{
	for (size_t i = 0; i < d->lg.state.size(); i++) {
		const LogicState &s = d->lg.state[i];
		if (!s.saved) continue;
		std::string line = "  STATE " + s.id;
		std::string val = LogicStateValueText(s, d->num[i], d->str[i]);
		if (!val.empty()) line += " " + val;
		oapiWriteLine(scn, (char*)line.c_str());
	}
	if (d->Begin(HOOK_SAVESTATE)) {
		lua_pushlightuserdata(d->L, scn);
		d->End(HOOK_SAVESTATE, 1, 0);
	}
}

bool VesselLogic::LoadStateLine (const char *line)
{
	const char *p = line;
	while (*p == ' ' || *p == '\t') p++;
	if (!strncmp(p, "STATE", 5) && (p[5] == ' ' || p[5] == '\t')) {
		p += 5;
		while (*p == ' ' || *p == '\t') p++;
		const char *e = p;
		while (*e && *e != ' ' && *e != '\t') e++;
		std::string id(p, e);
		int i = d->StateIndex(id);
		if (i >= 0) {
			while (*e == ' ' || *e == '\t') e++;
			std::string val(e);
			while (!val.empty() && (val.back() == ' ' || val.back() == '\t' || val.back() == '\r' || val.back() == '\n')) val.pop_back();
			const LogicState &s = d->lg.state[i];
			bool ok = true;
			if (s.type == LogicState::STRING) d->str[i] = val;
			else if (s.type == LogicState::BOOL) {
				if (val == "1" || val == "true") d->num[i] = 1;
				else if (val == "0" || val == "false") d->num[i] = 0;
				else ok = false;
			} else {
				char *end;
				double x = strtod(val.c_str(), &end);
				if (end == val.c_str() || *end || !std::isfinite(x) || (s.type == LogicState::INT && x != std::floor(x))) ok = false;
				else d->num[i] = x;
			}
			if (!ok) LOGOUT_WARN("Vessel %s (%s): STATE %s: \"%s\" is not a valid %s (the default is kept)",
				d->Name(), d->cls.c_str(), id.c_str(), val.c_str(), LogicStateTypeName(s.type));
			return true;
		}
		// (not a declared state: someone else's, or gone from the definition)
	}
	if (!d->Begin(HOOK_LOADSTATE)) return false;
	lua_pushstring(d->L, line);
	if (!d->End(HOOK_LOADSTATE, 1, 1)) return false;
	bool r = lua_toboolean(d->L, -1) != 0;
	lua_pop(d->L, 1);
	return r;
}

// ---- declared state

bool VesselLogic::HasState (const std::string &id) const { return d->StateIndex(id) >= 0; }

bool VesselLogic::GetState (const std::string &id, double &value) const
{
	int i = d->StateIndex(id);
	if (i < 0 || d->lg.state[i].type == LogicState::STRING) return false;
	value = d->num[i];
	return true;
}

bool VesselLogic::SetState (const std::string &id, double value)
{
	int i = d->StateIndex(id);
	if (i < 0 || !std::isfinite(value)) return false;
	switch (d->lg.state[i].type) {
	case LogicState::STRING: return false;
	case LogicState::INT: value = std::round(value); break;
	case LogicState::BOOL: value = value != 0 ? 1 : 0; break;
	default: break;
	}
	d->num[i] = value;
	return true;
}

bool VesselLogic::GetStateText (const std::string &id, std::string &value) const
{
	int i = d->StateIndex(id);
	if (i < 0) return false;
	value = LogicStateValueText(d->lg.state[i], d->num[i], d->str[i]);
	return true;
}

// ---- channels (the built-in names; a channel source first)

bool VesselLogic::GetChannel (const std::string &name, double &x)
{
	if (channels && channels->GetChannel(name, x)) return true;
	VESSEL *v = d->v;
	size_t c = name.find(':');
	if (c != std::string::npos) {
		std::string ns = name.substr(0, c), id = name.substr(c + 1);
		if (ns == "state") return GetState(id, x);
		if (ns == "anim") { auto it = d->ids.anims.find(id); if (it == d->ids.anims.end()) return false; x = v->GetAnimation((UINT)it->second); return true; }
		if (ns == "thruster") { auto it = d->ids.thrusters.find(id); if (it == d->ids.thrusters.end()) return false; x = v->GetThrusterLevel((THRUSTER_HANDLE)it->second); return true; }
		if (ns == "tank") {
			auto it = d->ids.tanks.find(id);
			if (it == d->ids.tanks.end()) return false;
			double m = v->GetPropellantMaxMass((PROPELLANT_HANDLE)it->second);
			x = m > 0 ? v->GetPropellantMass((PROPELLANT_HANDLE)it->second) / m : 0;
			return true;
		}
		if (ns == "group") {
			auto t = d->groupType.find(id);
			if (t != d->groupType.end()) { x = v->GetThrusterGroupLevel(t->second); return true; }
			auto u = d->userGroup.find(id);
			if (u != d->userGroup.end()) { x = v->GetThrusterGroupLevel(u->second); return true; }
		}
		return false;
	}
	if (name == "landed") { x = (v->GetFlightStatus() & 1) ? 1 : 0; return true; }
	if (name == "alt") { x = v->GetAltitude(); return true; }
	if (name == "dynp") { x = v->GetDynPressure(); return true; }
	if (name == "mach") { x = v->GetMachNumber(); return true; }
	if (name == "airspeed") { x = v->GetAirspeed(); return true; }
	if (name == "groundspeed") { x = v->GetGroundspeed(); return true; }
	if (name == "aoa") { x = v->GetAOA(); return true; }
	return false;
}

bool VesselLogic::SetChannel (const std::string &name, double x)
{
	if (channels && channels->SetChannel(name, x)) return true;
	if (!std::isfinite(x)) return false;
	VESSEL *v = d->v;
	size_t c = name.find(':');
	if (c == std::string::npos) return false;
	std::string ns = name.substr(0, c), id = name.substr(c + 1);
	if (ns == "state") return SetState(id, x);
	if (ns == "anim") { auto it = d->ids.anims.find(id); if (it == d->ids.anims.end()) return false; return v->SetAnimation((UINT)it->second, std::min(1.0, std::max(0.0, x))); }
	if (ns == "thruster") { auto it = d->ids.thrusters.find(id); if (it == d->ids.thrusters.end()) return false; v->SetThrusterLevel((THRUSTER_HANDLE)it->second, std::min(1.0, std::max(0.0, x))); return true; }
	if (ns == "tank") {
		auto it = d->ids.tanks.find(id);
		if (it == d->ids.tanks.end()) return false;
		PROPELLANT_HANDLE h = (PROPELLANT_HANDLE)it->second;
		v->SetPropellantMass(h, std::min(1.0, std::max(0.0, x)) * v->GetPropellantMaxMass(h));
		return true;
	}
	if (ns == "group") {
		double l = std::min(1.0, std::max(0.0, x));
		auto t = d->groupType.find(id);
		if (t != d->groupType.end()) { v->SetThrusterGroupLevel(t->second, l); return true; }
		auto u = d->userGroup.find(id);
		if (u != d->userGroup.end()) { v->SetThrusterGroupLevel(u->second, l); return true; }
	}
	return false;
}

} // namespace generic_vessel
