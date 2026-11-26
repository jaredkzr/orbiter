// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Lua: data airfoils (VesselAPI.h: CreateAirfoilTable, CreateAirfoilFlatPlate,
// GetAirfoilInfo, SampleAirfoil, ...). A model is a table in the shape of the
// vessel definition's aero.airfoils[].model (angles in degrees there):
//
//   { type="table", interp="linear"|"pchip", aoaDeg={...}, mach={...},
//     cl={...}, cm={...}, cd={...},           -- with mach: one row per Mach knot, {{...},{...}}
//     machDrag={mach={...}, cd={...}}, induced={aspect=, oswald=} }
//   { type="flatplate", liftSlope=, aspect=, aoa0Deg=, stallDeg=, stallWidthDeg=,
//     cd0=, cd90=, oswald=, cm0=, cmSlope=, cpAft=, wave={m1=, m2=, m3=, cd=} }

#define INTERPRETER_IMPLEMENTATION
#include "Interpreter.h"
#include "VesselAPI.h"
#include <string>

/***
Data airfoils
@section vessel_mtd_airfoilmodel
*/

static const double kDeg = PI / 180.0;

// a list of numbers at idx (relative to the stack top: idx < 0), times scale
static bool ReadNumbers (lua_State *L, int idx, std::vector<double> &v, double scale, std::string *err, const char *name)
{
	v.clear();
	if (!lua_istable (L, idx)) { *err = std::string (name) + ": list of numbers expected"; return false; }
	int n = (int)lua_objlen (L, idx);
	for (int i = 1; i <= n; i++) {
		lua_rawgeti (L, idx, i);
		if (!lua_isnumber (L, -1)) { lua_pop (L, 1); *err = std::string (name) + "[" + std::to_string (i) + "]: number expected"; return false; }
		v.push_back (lua_tonumber (L, -1) * scale);
		lua_pop (L, 1);
	}
	return true;
}

// a coefficient field: flat, or one row per Mach knot (nested)
static bool ReadCoeffs (lua_State *L, int t, const char *name, std::vector<double> &v, std::string *err)
{
	lua_getfield (L, t, name);
	bool ok = true;
	v.clear();
	if (lua_istable (L, -1) && lua_objlen (L, -1) > 0) {
		lua_rawgeti (L, -1, 1);
		bool nested = lua_istable (L, -1);
		lua_pop (L, 1);
		if (nested) {
			int n = (int)lua_objlen (L, -1);
			for (int i = 1; i <= n && ok; i++) {
				std::vector<double> row;
				lua_rawgeti (L, -1, i);
				ok = ReadNumbers (L, lua_gettop (L), row, 1.0, err, name);
				lua_pop (L, 1);
				v.insert (v.end(), row.begin(), row.end());
			}
		} else ok = ReadNumbers (L, lua_gettop (L), v, 1.0, err, name);
	} else { *err = std::string (name) + ": list of numbers expected"; ok = false; }
	lua_pop (L, 1);
	return ok;
}

static double FieldNumber (lua_State *L, int t, const char *name, double def)
{
	lua_getfield (L, t, name);
	double v = lua_isnumber (L, -1) ? lua_tonumber (L, -1) : def;
	lua_pop (L, 1);
	return v;
}

// a model table at idx: type AIRFOILMODEL_TABLE (tbl) or AIRFOILMODEL_FLATPLATE (fp); -1 on error
static int ReadModel (lua_State *L, int idx, AIRFOILTABLE &tbl, AIRFOILFLATPLATE &fp, std::string *err)
{
	if (idx < 0) idx = lua_gettop (L) + idx + 1;
	if (!lua_istable (L, idx)) { *err = "model: table expected"; return -1; }
	lua_getfield (L, idx, "type");
	std::string type = lua_isstring (L, -1) ? lua_tostring (L, -1) : "";
	lua_pop (L, 1);
	if (type == "table") {
		tbl = AIRFOILTABLE();
		lua_getfield (L, idx, "aoaDeg");
		bool ok = ReadNumbers (L, lua_gettop (L), tbl.aoa, kDeg, err, "aoaDeg");
		lua_pop (L, 1);
		if (!ok) return -1;
		lua_getfield (L, idx, "mach");
		if (!lua_isnil (L, -1)) ok = ReadNumbers (L, lua_gettop (L), tbl.mach, 1.0, err, "mach");
		lua_pop (L, 1);
		if (!ok) return -1;
		if (!ReadCoeffs (L, idx, "cl", tbl.cl, err) || !ReadCoeffs (L, idx, "cm", tbl.cm, err) || !ReadCoeffs (L, idx, "cd", tbl.cd, err)) return -1;
		lua_getfield (L, idx, "interp");
		std::string interp = lua_isstring (L, -1) ? lua_tostring (L, -1) : "linear";
		lua_pop (L, 1);
		if (interp == "linear") tbl.interp = AIRFOIL_INTERP_LINEAR;
		else if (interp == "pchip") tbl.interp = AIRFOIL_INTERP_PCHIP;
		else { *err = "interp: 'linear' or 'pchip' expected"; return -1; }
		lua_getfield (L, idx, "machDrag");
		if (lua_istable (L, -1)) {
			int t = lua_gettop (L);
			lua_getfield (L, t, "mach");
			ok = ReadNumbers (L, lua_gettop (L), tbl.machDragM, 1.0, err, "machDrag.mach");
			lua_pop (L, 1);
			if (ok) {
				lua_getfield (L, t, "cd");
				ok = ReadNumbers (L, lua_gettop (L), tbl.machDragCd, 1.0, err, "machDrag.cd");
				lua_pop (L, 1);
			}
		}
		lua_pop (L, 1);
		if (!ok) return -1;
		lua_getfield (L, idx, "induced");
		if (lua_istable (L, -1)) {
			tbl.inducedA = FieldNumber (L, lua_gettop (L), "aspect", 0.0);
			tbl.inducedE = FieldNumber (L, lua_gettop (L), "oswald", 0.0);
		}
		lua_pop (L, 1);
		return AIRFOILMODEL_TABLE;
	}
	if (type == "flatplate") {
		fp = AIRFOILFLATPLATE();
		fp.liftSlope  = FieldNumber (L, idx, "liftSlope", fp.liftSlope);
		fp.aspect     = FieldNumber (L, idx, "aspect", fp.aspect);
		fp.aoa0       = FieldNumber (L, idx, "aoa0Deg", fp.aoa0 / kDeg) * kDeg;
		fp.stall      = FieldNumber (L, idx, "stallDeg", fp.stall / kDeg) * kDeg;
		fp.stallWidth = FieldNumber (L, idx, "stallWidthDeg", fp.stallWidth / kDeg) * kDeg;
		fp.cd0        = FieldNumber (L, idx, "cd0", fp.cd0);
		fp.cd90       = FieldNumber (L, idx, "cd90", fp.cd90);
		fp.oswald     = FieldNumber (L, idx, "oswald", fp.oswald);
		fp.cm0        = FieldNumber (L, idx, "cm0", fp.cm0);
		fp.cmSlope    = FieldNumber (L, idx, "cmSlope", fp.cmSlope);
		fp.cpAft      = FieldNumber (L, idx, "cpAft", fp.cpAft);
		lua_getfield (L, idx, "wave");
		if (lua_istable (L, -1)) {
			int t = lua_gettop (L);
			fp.waveM1 = FieldNumber (L, t, "m1", fp.waveM1);
			fp.waveM2 = FieldNumber (L, t, "m2", fp.waveM2);
			fp.waveM3 = FieldNumber (L, t, "m3", fp.waveM3);
			fp.waveCd = FieldNumber (L, t, "cd", fp.waveCd);
		} else if (lua_isboolean (L, -1) && !lua_toboolean (L, -1)) fp.waveCd = 0.0; // (wave=false: none)
		lua_pop (L, 1);
		return AIRFOILMODEL_FLATPLATE;
	}
	*err = "model.type: 'table' or 'flatplate' expected";
	return -1;
}

static void PushNumbers (lua_State *L, const double *v, size_t n, double scale = 1.0)
{
	lua_createtable (L, (int)n, 0);
	for (size_t i = 0; i < n; i++) {
		lua_pushnumber (L, v[i] * scale);
		lua_rawseti (L, -2, (int)i + 1);
	}
}

static void PushCoeffs (lua_State *L, const AIRFOILTABLE &t, const std::vector<double> &v)
{
	size_t na = t.aoa.size();
	if (t.mach.empty()) { PushNumbers (L, v.data(), v.size()); return; }
	lua_createtable (L, (int)t.mach.size(), 0);
	for (size_t m = 0; m < t.mach.size(); m++) {
		PushNumbers (L, v.data() + m*na, na);
		lua_rawseti (L, -2, (int)m + 1);
	}
}

static void PushTable (lua_State *L, const AIRFOILTABLE &t)
{
	lua_newtable (L);
	lua_pushstring (L, "table"); lua_setfield (L, -2, "type");
	lua_pushstring (L, t.interp == AIRFOIL_INTERP_PCHIP ? "pchip" : "linear"); lua_setfield (L, -2, "interp");
	PushNumbers (L, t.aoa.data(), t.aoa.size(), 1.0 / kDeg); lua_setfield (L, -2, "aoaDeg");
	if (!t.mach.empty()) { PushNumbers (L, t.mach.data(), t.mach.size()); lua_setfield (L, -2, "mach"); }
	PushCoeffs (L, t, t.cl); lua_setfield (L, -2, "cl");
	PushCoeffs (L, t, t.cm); lua_setfield (L, -2, "cm");
	PushCoeffs (L, t, t.cd); lua_setfield (L, -2, "cd");
	if (!t.machDragM.empty()) {
		lua_newtable (L);
		PushNumbers (L, t.machDragM.data(), t.machDragM.size()); lua_setfield (L, -2, "mach");
		PushNumbers (L, t.machDragCd.data(), t.machDragCd.size()); lua_setfield (L, -2, "cd");
		lua_setfield (L, -2, "machDrag");
	}
	if (t.inducedA > 0.0 && t.inducedE > 0.0) {
		lua_newtable (L);
		lua_pushnumber (L, t.inducedA); lua_setfield (L, -2, "aspect");
		lua_pushnumber (L, t.inducedE); lua_setfield (L, -2, "oswald");
		lua_setfield (L, -2, "induced");
	}
}

static void PushFlatPlate (lua_State *L, const AIRFOILFLATPLATE &p)
{
	lua_newtable (L);
	lua_pushstring (L, "flatplate"); lua_setfield (L, -2, "type");
	auto num = [L](const char *k, double v) { lua_pushnumber (L, v); lua_setfield (L, -2, k); };
	num ("liftSlope", p.liftSlope);
	num ("aspect", p.aspect);
	num ("aoa0Deg", p.aoa0 / kDeg);
	num ("stallDeg", p.stall / kDeg);
	num ("stallWidthDeg", p.stallWidth / kDeg);
	num ("cd0", p.cd0);
	num ("cd90", p.cd90);
	num ("oswald", p.oswald);
	num ("cm0", p.cm0);
	num ("cmSlope", p.cmSlope);
	num ("cpAft", p.cpAft);
	lua_newtable (L);
	num ("m1", p.waveM1); num ("m2", p.waveM2); num ("m3", p.waveM3); num ("cd", p.waveCd);
	lua_setfield (L, -2, "wave");
}

// pushes the model of an airfoil ({type="callback"} for a callback)
static void PushModel (lua_State *L, VESSEL *v, AIRFOILHANDLE h, int type)
{
	AIRFOILTABLE t;
	AIRFOILFLATPLATE p;
	if (type == AIRFOILMODEL_TABLE && v->GetAirfoilTable (h, &t)) PushTable (L, t);
	else if (type == AIRFOILMODEL_FLATPLATE && v->GetAirfoilFlatPlate (h, &p)) PushFlatPlate (L, p);
	else {
		lua_newtable (L);
		lua_pushstring (L, "callback"); lua_setfield (L, -2, "type");
	}
}

/***
Creates an airfoil whose coefficients are data: a table or a flat plate.

The model is a table in the shape of the vessel definition's model of an
airfoil (angles in degrees):

	{ type="table", interp="linear"|"pchip", aoaDeg={...}, cl={...}, cm={...}, cd={...},
	  mach={...},                        -- optional; then cl, cm, cd hold one row per Mach knot
	  machDrag={mach={...}, cd={...}},   -- optional drag over Mach
	  induced={aspect=1.5, oswald=0.7} } -- optional induced drag on cl
	{ type="flatplate", liftSlope=, aspect=, aoa0Deg=, stallDeg=, stallWidthDeg=, cd0=, cd90=,
	  oswald=, cm0=, cmSlope=, cpAft=, wave={m1=, m2=, m3=, cd=} }  -- all optional

@function create_airfoil_model
@tparam int orientation LIFT.VERTICAL or LIFT.HORIZONTAL
@param ref (<i><b>@{types.vector|vector}</b></i>) centre of pressure in vessel coordinates [<b>m</b>]
@tparam table model the coefficients' model
@tparam number c chord length [m]
@tparam number S wing area [m&sup2;]
@tparam number A wing aspect ratio
@treturn handle airfoil handle (nil and a message if the model is not valid)
@see vessel:set_airfoil_model, vessel:get_airfoil_info
*/
int Interpreter::v_create_airfoil_model (lua_State *L)
{
	static const char *funcname = "create_airfoil_model";
	AssertMtdMinPrmCount (L, 7, funcname);
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	AIRFOIL_ORIENTATION ao = (AIRFOIL_ORIENTATION)(int)luamtd_tointeger_safe (L, 2, funcname);
	VECTOR3 ref = luamtd_tovector_safe (L, 3, funcname);
	double c = luamtd_tonumber_safe (L, 5, funcname);
	double S = luamtd_tonumber_safe (L, 6, funcname);
	double A = luamtd_tonumber_safe (L, 7, funcname);
	AIRFOILTABLE t;
	AIRFOILFLATPLATE p;
	std::string err;
	int type = ReadModel (L, 4, t, p, &err);
	AIRFOILHANDLE h = 0;
	if (ao != LIFT_VERTICAL && ao != LIFT_HORIZONTAL) err = "orientation: LIFT.VERTICAL or LIFT.HORIZONTAL expected";
	else if (type == AIRFOILMODEL_TABLE) h = v->CreateAirfoilTable (ao, ref, t, c, S, A, &err);
	else if (type == AIRFOILMODEL_FLATPLATE) h = v->CreateAirfoilFlatPlate (ao, ref, p, c, S, A, &err);
	if (!h) {
		lua_pushnil (L);
		lua_pushstring (L, err.c_str());
		return 2;
	}
	lua_pushlightuserdata (L, h);
	return 1;
}

/***
Gives an existing airfoil (callback or data) a data model as its coefficients.

Its orientation, centre of pressure, chord, area and aspect ratio are kept.
@function set_airfoil_model
@tparam handle hAirfoil airfoil handle
@tparam table model the coefficients' model (see @{create_airfoil_model})
@treturn bool true (nil and a message if the handle or model is not valid)
*/
int Interpreter::v_set_airfoil_model (lua_State *L)
{
	static const char *funcname = "set_airfoil_model";
	AssertMtdMinPrmCount (L, 3, funcname);
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	AIRFOILHANDLE h = (AIRFOILHANDLE)luamtd_tolightuserdata_safe (L, 2, funcname);
	AIRFOILTABLE t;
	AIRFOILFLATPLATE p;
	std::string err;
	int type = ReadModel (L, 3, t, p, &err);
	bool ok = false;
	if (type == AIRFOILMODEL_TABLE) ok = v->SetAirfoilTable (h, t, &err);
	else if (type == AIRFOILMODEL_FLATPLATE) ok = v->SetAirfoilFlatPlate (h, p, &err);
	if (!ok) {
		if (err.empty()) err = "not a lift/drag airfoil of this vessel";
		lua_pushnil (L);
		lua_pushstring (L, err.c_str());
		return 2;
	}
	lua_pushboolean (L, 1);
	return 1;
}

/***
Returns the number of the vessel's airfoils.
@function get_airfoil_count
@treturn int number of airfoils
*/
int Interpreter::v_get_airfoil_count (lua_State *L)
{
	static const char *funcname = "get_airfoil_count";
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	lua_pushnumber (L, v->GetAirfoilCount ());
	return 1;
}

/***
Returns the handle of an airfoil by index.
@function get_airfoil
@tparam int idx airfoil index (0-based, in creation order)
@treturn handle airfoil handle (nil if idx is out of range)
*/
int Interpreter::v_get_airfoil (lua_State *L)
{
	static const char *funcname = "get_airfoil";
	AssertMtdMinPrmCount (L, 2, funcname);
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	int idx = luamtd_tointeger_safe (L, 2, funcname);
	AIRFOILHANDLE h = idx >= 0 ? v->GetAirfoilHandle ((DWORD)idx) : 0;
	if (h) lua_pushlightuserdata (L, h);
	else lua_pushnil (L);
	return 1;
}

/***
Returns an airfoil's definition.
@function get_airfoil_info
@tparam handle hAirfoil airfoil handle
@treturn table align (LIFT.*), ref (vector), c, S, A, model (see @{create_airfoil_model}; {type="callback"} for a callback); nil if the handle is not valid
*/
int Interpreter::v_get_airfoil_info (lua_State *L)
{
	static const char *funcname = "get_airfoil_info";
	AssertMtdMinPrmCount (L, 2, funcname);
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	AIRFOILHANDLE h = (AIRFOILHANDLE)luamtd_tolightuserdata_safe (L, 2, funcname);
	AIRFOILINFO info;
	if (!v->GetAirfoilInfo (h, &info)) { lua_pushnil (L); return 1; }
	lua_newtable (L);
	lua_pushnumber (L, info.align); lua_setfield (L, -2, "align");
	lua_pushvector (L, info.ref); lua_setfield (L, -2, "ref");
	lua_pushnumber (L, info.c); lua_setfield (L, -2, "c");
	lua_pushnumber (L, info.S); lua_setfield (L, -2, "S");
	lua_pushnumber (L, info.A); lua_setfield (L, -2, "A");
	PushModel (L, v, h, info.model); lua_setfield (L, -2, "model");
	return 1;
}

/***
Evaluates an airfoil's coefficients.
@function eval_airfoil
@tparam handle hAirfoil airfoil handle
@tparam number aoa angle of attack (slip angle for LIFT.HORIZONTAL) [rad]
@tparam number M Mach number
@tparam[opt] number Re Reynolds number (default 1e7)
@treturn number cl, cm, cd (nil if the handle is not valid)
*/
int Interpreter::v_eval_airfoil (lua_State *L)
{
	static const char *funcname = "eval_airfoil";
	AssertMtdMinPrmCount (L, 4, funcname);
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	AIRFOILHANDLE h = (AIRFOILHANDLE)luamtd_tolightuserdata_safe (L, 2, funcname);
	double aoa = luamtd_tonumber_safe (L, 3, funcname);
	double M = luamtd_tonumber_safe (L, 4, funcname);
	double Re = lua_isnumber (L, 5) ? lua_tonumber (L, 5) : 1e7;
	double cl, cm, cd;
	if (!v->EvalAirfoil (h, aoa, M, Re, &cl, &cm, &cd)) { lua_pushnil (L); return 1; }
	lua_pushnumber (L, cl);
	lua_pushnumber (L, cm);
	lua_pushnumber (L, cd);
	return 3;
}

/***
Samples an airfoil (callback or data) into a table model.

The airfoil itself is not changed (@{set_airfoil_model} does that).
@function sample_airfoil
@tparam handle hAirfoil airfoil handle
@tparam[opt] table opt stepDeg (dense grid, default 0.25), tolCl, tolCm, tolCd (default 1e-4, 1e-5, 1e-4), machMax (default 30), Re (default 1e7)
@treturn table model (type "table"; see @{create_airfoil_model})
@treturn table how well it follows the airfoil: cl, cm, cd (largest difference), clRms, cmRms, cdRms, clRange, cdRange, machAxis, reDependent
*/
int Interpreter::v_sample_airfoil (lua_State *L)
{
	static const char *funcname = "sample_airfoil";
	AssertMtdMinPrmCount (L, 2, funcname);
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	AIRFOILHANDLE h = (AIRFOILHANDLE)luamtd_tolightuserdata_safe (L, 2, funcname);
	AIRFOILSAMPLING opt;
	if (lua_istable (L, 3)) {
		opt.step    = FieldNumber (L, 3, "stepDeg", opt.step / kDeg) * kDeg;
		opt.tolCl   = FieldNumber (L, 3, "tolCl", opt.tolCl);
		opt.tolCm   = FieldNumber (L, 3, "tolCm", opt.tolCm);
		opt.tolCd   = FieldNumber (L, 3, "tolCd", opt.tolCd);
		opt.machMax = FieldNumber (L, 3, "machMax", opt.machMax);
		opt.Re      = FieldNumber (L, 3, "Re", opt.Re);
	}
	AIRFOILTABLE t;
	AIRFOILSAMPLEERR e;
	if (!v->SampleAirfoil (h, &t, &opt, &e)) { lua_pushnil (L); return 1; }
	PushTable (L, t);
	lua_newtable (L);
	auto num = [L](const char *k, double x) { lua_pushnumber (L, x); lua_setfield (L, -2, k); };
	num ("cl", e.cl); num ("cm", e.cm); num ("cd", e.cd);
	num ("clRms", e.clRms); num ("cmRms", e.cmRms); num ("cdRms", e.cdRms);
	num ("clRange", e.clRange); num ("cdRange", e.cdRange);
	lua_pushboolean (L, e.machAxis); lua_setfield (L, -2, "machAxis");
	lua_pushboolean (L, e.reDependent); lua_setfield (L, -2, "reDependent");
	return 2;
}

/***
Derives aerodynamics from the vessel's shape (a prototype).

Nothing is applied to the vessel. To fly with it: create the two airfoils
(LIFT.VERTICAL with wing, LIFT.HORIZONTAL with fin) with create_airfoil_model,
and set_crosssections(cs), set_rotdrag(rotdrag).
@function get_autoaero
@tparam[opt] number margin stable margin: reference points at least this far aft of the CG [mean chords] (default 0.03; < 0: at the shape's aerodynamic centres)
@treturn table wing, fin (each: ref, ac (the shape's aerodynamic centre), c, S, A, model (a flatplate model)), cs, rotdrag (vectors), wetted, base (numbers); nil if the vessel has no external mesh
*/
int Interpreter::v_get_autoaero (lua_State *L)
{
	static const char *funcname = "get_autoaero";
	VESSEL *v = lua_tovessel_safe (L, 1, funcname);
	double margin = lua_isnumber (L, 2) ? lua_tonumber (L, 2) : 0.03;
	AUTOAERO aa;
	if (!v->GetAutoAero (&aa, margin)) { lua_pushnil (L); return 1; }
	lua_newtable (L);
	auto wing = [L](const AUTOAEROWING &w) {
		lua_newtable (L);
		lua_pushvector (L, w.ref); lua_setfield (L, -2, "ref");
		lua_pushvector (L, w.ac); lua_setfield (L, -2, "ac");
		lua_pushnumber (L, w.c); lua_setfield (L, -2, "c");
		lua_pushnumber (L, w.S); lua_setfield (L, -2, "S");
		lua_pushnumber (L, w.A); lua_setfield (L, -2, "A");
		PushFlatPlate (L, w.model); lua_setfield (L, -2, "model");
	};
	wing (aa.wing); lua_setfield (L, -2, "wing");
	wing (aa.fin); lua_setfield (L, -2, "fin");
	lua_pushvector (L, aa.cs); lua_setfield (L, -2, "cs");
	lua_pushvector (L, aa.rotdrag); lua_setfield (L, -2, "rotdrag");
	lua_pushnumber (L, aa.wetted); lua_setfield (L, -2, "wetted");
	lua_pushnumber (L, aa.base); lua_setfield (L, -2, "base");
	return 1;
}
