// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Creator mode: the parts kit's catalogue (Kit.h): reading Parts/<Kit>/.

#include "Kit.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace creator {
namespace kit {

namespace {
	std::string Str (const json &j, const char *k)
	{
		return j.is_object () && j.contains (k) && j[k].is_string () ? j[k].get<std::string> () : std::string ();
	}
	double Num (const json &j, const char *k, double def = 0)
	{
		return j.is_object () && j.contains (k) && j[k].is_number () ? j[k].get<double> () : def;
	}
	bool ReadJson (const fs::path &p, json &out, std::string &err)
	{
		std::ifstream f (p, std::ios::binary);
		if (!f) { err = p.string () + ": cannot be read"; return false; }
		std::stringstream ss;
		ss << f.rdbuf ();
		try { out = json::parse (ss.str ()); }
		catch (const std::exception &e) { err = p.string () + ": " + e.what (); return false; }
		return true;
	}
}

const Size *Type::FindSize (const std::string &sid) const
{
	for (const Size &s : sizes) if (s.id == sid) return &s;
	return nullptr;
}

bool Type::HasLook (const std::string &look) const
{
	if (looks.empty ()) return look.empty ();
	for (const auto &l : looks) if (l.first == look) return true;
	return false;
}

void Catalogue::AddKit (const std::string &kitId, const json &kj)
{
	KitInfo k;
	k.id = kitId;
	k.title = Str (kj, "title");
	k.author = Str (kj, "author");
	k.version = (int)Num (kj, "version");
	k.data = kj;
	for (KitInfo &o : kits) if (o.id == kitId) { o = k; return; }
	kits.push_back (k);
}

bool Catalogue::AddType (const std::string &kitId, const json &pf, std::string *err)
{
	auto fail = [&](const std::string &s) { if (err) *err = s; return false; };
	if (!pf.is_object ()) return fail ("not a JSON object");
	Type t;
	t.kit = kitId;
	t.id = Str (pf, "type");
	if (t.id.empty ()) return fail ("no \"type\"");
	t.title = Str (pf, "title");
	if (t.title.empty ()) t.title = t.id;
	t.category = Str (pf, "category");
	t.cls = Str (pf, "class");
	t.surface = Str (pf, "surface");
	t.family = Str (pf, "family");
	t.version = (int)Num (pf, "version");
	if (pf.contains ("looks") && pf["looks"].is_object ())
		for (auto it = pf["looks"].begin (); it != pf["looks"].end (); ++it)
			t.looks.emplace_back (it.key (), it.value ().is_string () ? it.value ().get<std::string> () : it.key ());
	if (!pf.contains ("sizes") || !pf["sizes"].is_array () || pf["sizes"].empty ()) return fail (t.id + ": no sizes");
	for (const json &s : pf["sizes"]) {
		Size z;
		z.id = Str (s, "id");
		if (z.id.empty ()) return fail (t.id + ": a size without an id");
		z.title = Str (s, "title");
		if (z.title.empty ()) z.title = z.id;
		z.diameter = Num (s, "diameter");
		z.length = Num (s, "length");
		z.burn = Num (s, "burn"); // [m2a]
		t.sizes.push_back (z);
	}
	// [m2a] fictional (the type's, or its family's) - the title says so wherever it is shown - and
	// an engine's throttle range (the type's, else its family's)
	json fam = json::object ();
	if (const KitInfo *k = FindKit (kitId)) if (k->data.contains ("families") && k->data["families"].contains (t.family)) fam = k->data["families"][t.family];
	t.fictional = pf.value ("fictional", false) || fam.value ("fictional", false);
	if (t.fictional) {
		std::string lo = t.title;
		std::transform (lo.begin (), lo.end (), lo.begin (), [](unsigned char c) { return (char)std::tolower (c); });
		if (lo.find ("fictional") == std::string::npos) t.title += " (fictional)";
	}
	json tr = pf.contains ("throttle") ? pf["throttle"] : fam.value ("throttle", json ());
	if (tr.is_array () && tr.size () == 2 && tr[0].is_number () && tr[1].is_number ()) t.throttleMin = tr[0].get<double> (), t.throttleMax = tr[1].get<double> ();
	t.data = pf;
	for (Type &o : types) if (o.kit == kitId && o.id == t.id) { o = t; return true; }
	types.push_back (t);
	return true;
}

bool Catalogue::Load (const std::string &root, std::vector<std::string> *problems)
{
	kits.clear ();
	types.clear ();
	std::error_code ec;
	fs::path pdir = fs::path (root) / "Parts";
	if (!fs::is_directory (pdir, ec)) return false;
	std::vector<fs::path> kdirs;
	for (const auto &e : fs::directory_iterator (pdir, ec)) if (e.is_directory ()) kdirs.push_back (e.path ());
	std::sort (kdirs.begin (), kdirs.end ());
	for (const fs::path &kd : kdirs) {
		std::string kid = kd.filename ().string ();
		json kj = json::object ();
		std::string err;
		if (fs::exists (kd / "kit.json", ec)) {
			if (!ReadJson (kd / "kit.json", kj, err)) { if (problems) problems->push_back (err); kj = json::object (); }
		}
		// [cockpit] the kit's panel layouts (pods' default panels): panels.json beside kit.json
		if (fs::exists (kd / "panels.json", ec)) {
			json pj;
			if (ReadJson (kd / "panels.json", pj, err) && pj.contains ("layouts")) kj["panelLayouts"] = pj["layouts"];
			else if (problems) problems->push_back (err.empty () ? (kd / "panels.json").string () + ": no layouts" : err);
		}
		AddKit (kid, kj);
		std::vector<fs::path> files;
		for (const auto &e : fs::directory_iterator (kd, ec))
			if (e.is_regular_file () && e.path ().extension () == ".part") files.push_back (e.path ());
		std::sort (files.begin (), files.end ());
		for (const fs::path &f : files) {
			json pf;
			if (!ReadJson (f, pf, err)) { if (problems) problems->push_back (err); continue; }
			if (!AddType (kid, pf, &err) && problems) problems->push_back (f.string () + ": " + err);
		}
	}
	return !types.empty ();
}

const KitInfo *Catalogue::FindKit (const std::string &id) const
{
	for (const KitInfo &k : kits) if (k.id == id) return &k;
	return nullptr;
}

const Type *Catalogue::Find (const std::string &key) const
{
	size_t s = key.find ('/');
	std::string k = s == std::string::npos ? "Stock" : key.substr (0, s);
	std::string id = s == std::string::npos ? key : key.substr (s + 1);
	for (const Type &t : types) if (t.kit == k && t.id == id) return &t;
	return nullptr;
}

json Catalogue::Entry (const Type &t, const std::string &size, const std::string &look0) const
{
	const json &sizes = t.data["sizes"];
	for (const json &s : sizes) {
		if (Str (s, "id") != size) continue;
		json e = s;
		std::string look = look0.empty () ? t.DefaultLook () : look0;
		if (e.contains ("perLook") && e["perLook"].is_array ()) {
			for (const json &k : e["perLook"]) {
				if (!k.is_string ()) continue;
				std::string key = k.get<std::string> ();
				if (!e.contains (key) || !e[key].is_object ()) continue;
				json v = e[key];
				if (v.contains (look)) e[key] = v[look];
				else if (!v.empty ()) e[key] = v.begin ().value (); // (a look this key does not list: the first)
			}
			e.erase ("perLook");
		}
		if (!look.empty ()) e["look"] = look;
		return e;
	}
	return json ();
}

json Catalogue::Family (const Type &t, const json &entry) const
{
	std::string f = Str (entry, "family");
	if (f.empty ()) f = t.family;
	if (f.empty ()) return json ();
	const KitInfo *k = FindKit (t.kit);
	if (!k || !k->data.contains ("families") || !k->data["families"].contains (f)) return json ();
	return k->data["families"][f];
}

double Catalogue::Density (const std::string &kitId, const std::string &prop) const
{
	const KitInfo *k = FindKit (kitId);
	if (!k || !k->data.contains ("propellants")) return 0;
	return Num (k->data["propellants"], prop.c_str ());
}

} // namespace kit
} // namespace creator
