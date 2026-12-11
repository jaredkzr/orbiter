// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Airfoil models of vessel definitions to and from the API's data airfoils
// (see VesselDefAero.h; the keys: Doc/VesselDef.md, "Airfoil models").

#include "VesselDefAero.h"
#include <cmath>

namespace vdef {

static const double kDeg = PI / 180.0; // (as the Lua bindings: the same rounding both ways)

static json Numbers (const std::vector<double> &v, double scale = 1.0, size_t ofs = 0, size_t n = (size_t)-1)
{
	json a = json::array();
	if (n == (size_t)-1) n = v.size() - ofs;
	for (size_t i = 0; i < n; i++) a.push_back(v[ofs + i] * scale);
	return a;
}

static json Coeffs (const AIRFOILTABLE &t, const std::vector<double> &v)
{
	if (t.mach.empty()) return Numbers(v);
	json rows = json::array();
	size_t na = t.aoa.size();
	for (size_t m = 0; m < t.mach.size(); m++) rows.push_back(Numbers(v, 1.0, m * na, na));
	return rows;
}

json AirfoilModelJson (const AIRFOILTABLE &t)
{
	json m = json::object();
	m["type"] = "table";
	if (t.interp == AIRFOIL_INTERP_PCHIP) m["interp"] = "pchip";
	// (degrees to 1e-9: a knot at 165.5 deg is not written 165.49999999999997)
	json deg = json::array();
	for (double a : t.aoa) deg.push_back(std::round(a / kDeg * 1e9) / 1e9);
	m["aoaDeg"] = deg;
	if (!t.mach.empty()) m["mach"] = Numbers(t.mach);
	m["cl"] = Coeffs(t, t.cl);
	m["cm"] = Coeffs(t, t.cm);
	m["cd"] = Coeffs(t, t.cd);
	if (!t.machDragM.empty()) {
		json md = json::object();
		md["mach"] = Numbers(t.machDragM);
		md["cd"] = Numbers(t.machDragCd);
		m["machDrag"] = md;
	}
	if (t.inducedA > 0.0 && t.inducedE > 0.0) {
		json in = json::object();
		in["aspect"] = t.inducedA;
		in["oswald"] = t.inducedE;
		m["induced"] = in;
	}
	return m;
}

json AirfoilModelJson (const AIRFOILFLATPLATE &p)
{
	json m = json::object();
	m["type"] = "flatplate";
	m["liftSlope"] = p.liftSlope; m["aspect"] = p.aspect;
	m["aoa0Deg"] = p.aoa0 / kDeg; m["stallDeg"] = p.stall / kDeg; m["stallWidthDeg"] = p.stallWidth / kDeg;
	m["cd0"] = p.cd0; m["cd90"] = p.cd90; m["oswald"] = p.oswald;
	m["cm0"] = p.cm0; m["cmSlope"] = p.cmSlope; m["cpAft"] = p.cpAft;
	if (p.waveCd > 0.0) {
		json w = json::object();
		w["m1"] = p.waveM1; w["m2"] = p.waveM2; w["m3"] = p.waveM3; w["cd"] = p.waveCd;
		m["wave"] = w;
	} else m["wave"] = false;
	return m;
}

static bool ReadNumbers (const json &j, std::vector<double> &v, double scale, std::string &err, const char *name)
{
	v.clear();
	if (!j.is_array()) { err = std::string(name) + ": an array of numbers expected"; return false; }
	for (const auto &x : j) {
		if (!x.is_number()) { err = std::string(name) + ": an array of numbers expected"; return false; }
		v.push_back(x.get<double>() * scale);
	}
	return true;
}

static bool ReadCoeffs (const json &m, const char *name, std::vector<double> &v, std::string &err)
{
	v.clear();
	auto it = m.find(name);
	if (it == m.end() || !it->is_array() || it->empty()) { err = std::string(name) + ": an array of numbers expected"; return false; }
	if ((*it)[0].is_array()) { // one row per Mach knot
		for (const auto &row : *it) {
			std::vector<double> r;
			if (!ReadNumbers(row, r, 1.0, err, name)) return false;
			v.insert(v.end(), r.begin(), r.end());
		}
		return true;
	}
	return ReadNumbers(*it, v, 1.0, err, name);
}

int AirfoilModelFromJson (const json &m, AIRFOILTABLE &tbl, AIRFOILFLATPLATE &fp, std::string &err)
{
	if (!m.is_object()) { err = "model: an object expected"; return -1; }
	std::string type = m.value("type", "");
	auto num = [&](const json &o, const char *k, double def) {
		auto it = o.find(k);
		return it != o.end() && it->is_number() ? it->get<double>() : def;
	};
	if (type == "table") {
		tbl = AIRFOILTABLE();
		auto a = m.find("aoaDeg");
		if (a == m.end() || !ReadNumbers(*a, tbl.aoa, kDeg, err, "aoaDeg")) { if (err.empty()) err = "aoaDeg: missing"; return -1; }
		if (m.contains("mach") && !ReadNumbers(m["mach"], tbl.mach, 1.0, err, "mach")) return -1;
		std::string interp = m.value("interp", "linear");
		if (interp == "linear") tbl.interp = AIRFOIL_INTERP_LINEAR;
		else if (interp == "pchip") tbl.interp = AIRFOIL_INTERP_PCHIP;
		else { err = "interp: \"linear\" or \"pchip\" expected"; return -1; }
		if (!ReadCoeffs(m, "cl", tbl.cl, err) || !ReadCoeffs(m, "cm", tbl.cm, err) || !ReadCoeffs(m, "cd", tbl.cd, err)) return -1;
		if (m.contains("machDrag")) {
			const json &md = m["machDrag"];
			if (!md.is_object() || !md.contains("mach") || !md.contains("cd")
				|| !ReadNumbers(md["mach"], tbl.machDragM, 1.0, err, "machDrag.mach")
				|| !ReadNumbers(md["cd"], tbl.machDragCd, 1.0, err, "machDrag.cd")) {
				if (err.empty()) err = "machDrag: {\"mach\": [...], \"cd\": [...]} expected";
				return -1;
			}
		}
		if (m.contains("induced") && m["induced"].is_object()) {
			tbl.inducedA = num(m["induced"], "aspect", 0.0);
			tbl.inducedE = num(m["induced"], "oswald", 0.0);
		}
		size_t n = tbl.aoa.size() * (tbl.mach.empty() ? 1 : tbl.mach.size());
		if (tbl.aoa.size() < 2) { err = "aoaDeg: at least 2 knots"; return -1; }
		for (size_t i = 1; i < tbl.aoa.size(); i++)
			if (!(tbl.aoa[i] > tbl.aoa[i-1])) { err = "aoaDeg: must increase strictly"; return -1; }
		if (tbl.cl.size() != n || tbl.cm.size() != n || tbl.cd.size() != n) {
			err = "cl, cm and cd: one value per aoaDeg knot (per Mach row)";
			return -1;
		}
		return AIRFOILMODEL_TABLE;
	}
	if (type == "flatplate") {
		fp = AIRFOILFLATPLATE();
		fp.liftSlope  = num(m, "liftSlope", fp.liftSlope);
		fp.aspect     = num(m, "aspect", fp.aspect);
		fp.aoa0       = num(m, "aoa0Deg", fp.aoa0 / kDeg) * kDeg;
		fp.stall      = num(m, "stallDeg", fp.stall / kDeg) * kDeg;
		fp.stallWidth = num(m, "stallWidthDeg", fp.stallWidth / kDeg) * kDeg;
		fp.cd0        = num(m, "cd0", fp.cd0);
		fp.cd90       = num(m, "cd90", fp.cd90);
		fp.oswald     = num(m, "oswald", fp.oswald);
		fp.cm0        = num(m, "cm0", fp.cm0);
		fp.cmSlope    = num(m, "cmSlope", fp.cmSlope);
		fp.cpAft      = num(m, "cpAft", fp.cpAft);
		auto w = m.find("wave");
		if (w != m.end()) {
			if (w->is_object()) {
				fp.waveM1 = num(*w, "m1", fp.waveM1); fp.waveM2 = num(*w, "m2", fp.waveM2);
				fp.waveM3 = num(*w, "m3", fp.waveM3); fp.waveCd = num(*w, "cd", fp.waveCd);
			} else if (w->is_boolean() && !w->get<bool>()) fp.waveCd = 0.0;
		}
		return AIRFOILMODEL_FLATPLATE;
	}
	err = "model type \"" + type + "\" is not a data model (table, flatplate)";
	return -1;
}

} // namespace vdef
