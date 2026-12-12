// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "BaseKit.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace basekit {

std::string Lower (std::string s)
{
	for (char &c : s) c = (char)std::tolower ((unsigned char)c);
	return s;
}

static bool Numbers (std::istringstream &ss, double *v, int n)
{
	for (int i = 0; i < n; i++) if (!(ss >> v[i])) return false;
	std::string rest;
	return !(ss >> rest);
}

bool Catalogue::Parse (const std::string &text, std::string *err)
{
	std::vector<Piece> out;
	std::map<std::string, std::string> body, cls;
	std::string def;
	Piece *cur = nullptr;
	auto fail = [&](int line, const std::string &why) {
		if (err) *err = "line " + std::to_string (line) + ": " + why;
		return false;
	};
	std::istringstream in (text);
	std::string line;
	int n = 0;
	while (std::getline (in, line)) {
		n++;
		if (!line.empty () && line.back () == '\r') line.pop_back ();
		size_t c = line.find (';');
		if (c != std::string::npos) line.erase (c);
		std::istringstream ss (line);
		std::string key;
		if (!(ss >> key)) continue;
		std::string K = key;
		std::transform (K.begin (), K.end (), K.begin (), [](unsigned char ch) { return (char)std::toupper (ch); });
		if (!cur) {
			if (K == "PIECE") {
				std::string mesh, rest;
				if (!(ss >> mesh) || (ss >> rest)) return fail (n, "PIECE takes one mesh name");
				out.push_back (Piece ());
				cur = &out.back ();
				cur->mesh = mesh;
			} else if (K == "VARIANT_BODY" || K == "VARIANT_CLASS") {
				std::string a, b, rest;
				if (!(ss >> a >> b) || (ss >> rest)) return fail (n, key + " takes a name and a variant");
				(K == "VARIANT_BODY" ? body : cls)[Lower (a)] = b;
			} else if (K == "VARIANT_DEFAULT") {
				std::string rest;
				if (!(ss >> def) || (ss >> rest)) return fail (n, "VARIANT_DEFAULT takes a variant");
			} else return fail (n, "unknown keyword " + key);
			continue;
		}
		if (K == "END") { cur = nullptr; continue; }
		if (K == "NAME") {
			std::string rest;
			std::getline (ss >> std::ws, rest);
			if (rest.empty ()) return fail (n, "NAME without a name");
			cur->name = rest;
		} else if (K == "CATEGORY") {
			std::string rest;
			if (!(ss >> cur->category) || (ss >> rest)) return fail (n, "CATEGORY takes one word");
		} else if (K == "GROUP") {
			std::string rest;
			if (!(ss >> cur->group >> cur->variant) || (ss >> rest)) return fail (n, "GROUP takes a group and a variant");
		} else if (K == "BOX") {
			double v[6];
			if (!Numbers (ss, v, 6)) return fail (n, "BOX takes six numbers");
			std::copy (v, v + 3, cur->lo), std::copy (v + 3, v + 6, cur->hi);
			cur->hasBox = true;
		} else if (K == "LIGHT") {
			double v[7];
			if (!Numbers (ss, v, 7)) return fail (n, "LIGHT takes seven numbers");
			cur->lights.push_back ({ v[0], v[1], v[2], v[3], v[4], v[5], v[6] });
		} else return fail (n, "unknown keyword " + key);
	}
	if (cur) return fail (n, "PIECE " + cur->mesh + " without END");
	std::map<std::string, size_t> idx;
	for (size_t i = 0; i < out.size (); i++) {
		if (idx.count (Lower (out[i].mesh))) return fail (n, "PIECE " + out[i].mesh + " twice");
		idx[Lower (out[i].mesh)] = i;
	}
	pieces = std::move (out);
	index = std::move (idx);
	byBody = std::move (body);
	byClass = std::move (cls);
	defVariant = def;
	return true;
}

bool Catalogue::Load (const std::string &path, std::string *err)
{
	std::ifstream f (path, std::ios::binary);
	if (!f) {
		if (err) *err = "cannot read " + path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf ();
	if (!Parse (ss.str (), err)) {
		if (err) *err = path + ": " + *err;
		return false;
	}
	return true;
}

const Piece *Catalogue::Find (const std::string &mesh) const
{
	auto it = index.find (Lower (mesh));
	return it == index.end () ? nullptr : &pieces[it->second];
}

std::string Catalogue::Resolve (const std::string &group, const std::string &body, const std::string &surfaceClass) const
{
	auto mesh = [&](const std::string &variant) -> std::string {
		for (const Piece &p : pieces)
			if (p.group == group && p.variant == variant) return p.mesh;
		return "";
	};
	auto b = byBody.find (Lower (body));
	if (b != byBody.end ()) { std::string m = mesh (b->second); if (!m.empty ()) return m; }
	if (!surfaceClass.empty ()) {
		auto c = byClass.find (Lower (surfaceClass));
		if (c != byClass.end ()) { std::string m = mesh (c->second); if (!m.empty ()) return m; }
	}
	return mesh (defVariant);
}

} // namespace basekit
