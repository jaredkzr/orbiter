// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

#include "Model.h"
#include "PartsAero.h" // [shape-edit]
#include "TechLevel.h" // [accfixA] (tech::StackLaunch)
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

namespace creator {

namespace {
	using vdef::VesselDef;
	Vec3 Sub (const Vec3 &a, const Vec3 &b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
	Vec3 Add (const Vec3 &a, const Vec3 &b) { return { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
	Vec3 Mul (const Vec3 &a, double f) { return { a[0] * f, a[1] * f, a[2] * f }; }
	double Dot (const Vec3 &a, const Vec3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
	Vec3 Cross (const Vec3 &a, const Vec3 &b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
	double Len (const Vec3 &a) { return std::sqrt (Dot (a, a)); }
	Vec3 Unit (const Vec3 &a) { double l = Len (a); return l > 0 ? Mul (a, 1.0 / l) : Vec3{ 0, 0, 1 }; }
	constexpr double G0 = 9.80665;

	template <typename T> bool HasId (const std::vector<T> &v, const std::string &id)
	{
		return std::any_of (v.begin(), v.end(), [&](const T &e) { return e.id == id; });
	}

	// the thrust a thruster gives at sea level [N] (its Isp falls with pressure)
	double SeaLevelThrust (const vdef::Thruster &t)
	{
		if (t.ispRef && t.isp > 0) return t.thrust * (*t.ispRef / t.isp); // (Orbiter: the thrust falls with the Isp; pRef ~ sea level)
		return t.thrust;
	}
}

// =======================================================================
// Selection

Selection SelectionOf (const std::string &path)
{
	std::vector<std::string> seg;
	std::stringstream ss (path);
	std::string s;
	while (std::getline (ss, s, '/')) seg.push_back (s);
	Selection r;
	if (seg.empty()) return r;
	const std::string &a = seg[0];
	std::string id = seg.size() > 1 ? seg[1] : "";
	if (a == "meta" || a == "class" || a == "format" || a == "size" || a == "requires") r.kind = Kind::GENERAL;
	else if (a == "parts") r.kind = Kind::MASS;
	else if (a == "cockpit") r.kind = Kind::CAMERA;
	else if (a == "tanks") r.kind = Kind::TANK, r.id = id;
	else if (a == "thrusters") r.kind = Kind::THRUSTER, r.id = id;
	else if (a == "groups") r.kind = Kind::GROUPS;
	else if (a == "gear") {
		r.kind = Kind::GEAR;
		if (id == "sets" && seg.size() > 2) {
			r.id = seg[2];
			if (seg.size() > 4 && seg[3] == "points" && seg[4].size() > 1 && seg[4][0] == '#') r.point = atoi (seg[4].c_str() + 1);
		}
	}
	else if (a == "docks") r.kind = Kind::DOCK, r.id = id;
	else if (a == "attachments") r.kind = Kind::ATTACH, r.id = id;
	else if (a == "aero") r.kind = Kind::AERO;
	else if (a == "lights") r.kind = Kind::LIGHT, r.id = id;
	else if (a == "sound") r.kind = Kind::SOUND;
	else if (a == "animations") r.kind = Kind::ANIM, r.id = id;
	else if (a == "actions" || a == "switches" || a == "states") r.kind = Kind::ACTION, r.id = a == "actions" ? id : "";
	else r.kind = Kind::GENERAL;
	return r;
}

bool Exists (const VesselDef &def, const Selection &s)
{
	switch (s.kind) {
	case Kind::TANK: return HasId (def.tanks, s.id);
	case Kind::THRUSTER: return HasId (def.thrusters, s.id);
	case Kind::GEAR: {
		if (s.id.empty()) return true;
		for (const auto &g : def.gear.sets)
			if (g.id == s.id) return s.point < (int)g.points.size();
		return false;
	}
	case Kind::DOCK: return HasId (def.docks, s.id);
	case Kind::ATTACH: return HasId (def.attachments, s.id);
	case Kind::LIGHT: return HasId (def.lights, s.id);
	case Kind::ANIM: return s.id.empty() || HasId (def.animations, s.id);
	case Kind::ACTION: return s.id.empty() || HasId (def.actions, s.id);
	default: return true;
	}
}

// =======================================================================
// [impl17] A frame of panels: definitions replaced in it kept to its end

namespace {
	struct Retired {
		std::unique_ptr<VesselDef> def;
		std::string text; // (strict: as it was retired)
	};
	int g_frames = 0;
	std::vector<Retired> g_retired;
	int g_strict = -1; // (-1: not read yet)

	bool FreeRetired ()
	{
		bool ok = true;
		for (const Retired &r : g_retired)
			if (!r.text.empty () && vdef::Write (*r.def) != r.text) ok = false;
		g_retired.clear ();
		if (!ok && g_strict == 1) {
			fprintf (stderr, "Creator: STRICT: a panel wrote into a definition replaced earlier in the frame "
				"(the edit is lost: it held a reference across the edit that replaced it)\n");
			fflush (stderr);
			abort ();
		}
		return ok;
	}
}

void BeginFrame () { g_frames++; }

bool EndFrame ()
{
	if (g_frames > 0 && --g_frames == 0) return FreeRetired ();
	return true;
}

bool InFrame () { return g_frames > 0; }

bool Strict ()
{
	if (g_strict < 0) {
#ifndef NDEBUG
		g_strict = 1;
#else
		const char *e = getenv ("ORBITER_CREATOR_STRICT");
		g_strict = e && *e && *e != '0' ? 1 : 0;
#endif
	}
	return g_strict >= 1;
}

void SetStrict (int mode) { g_strict = mode; }

void ReplaceDef (VesselDef &def, VesselDef &&d)
{
	if (g_frames > 0) {
		// (moved out whole: the parts, elements and json the panels point into keep their addresses)
		Retired r;
		r.def = std::make_unique<VesselDef> (std::move (def));
		if (Strict ()) r.text = vdef::Write (*r.def);
		g_retired.push_back (std::move (r));
	}
	def = std::move (d);
}

// =======================================================================
// The document

bool Document::Load (const std::string &p, std::string &err)
{
	std::vector<vdef::Finding> f;
	VesselDef d;
	if (!vdef::ParseFile (p, d, f)) {
		err = "cannot read " + p;
		for (const auto &x : f) if (x.level == vdef::Finding::ERROR) { err += ": " + vdef::ToString (x); break; }
		return false;
	}
	path = p;
	ReplaceDef (def, std::move (d));
	current = saved = vdef::Write (def);
	undo.clear (), redo.clear ();
	return true;
}

void Document::Set (const std::string &text)
{
	std::vector<vdef::Finding> f;
	VesselDef d;
	if (vdef::Parse (text, d, f)) ReplaceDef (def, std::move (d));
	bool changed = text != current;
	current = text;
	if (changed) Autosave ();
}

bool Document::Commit ()
{
	std::string t = vdef::Write (def);
	if (t == current) return false;
	undo.push_back (current);
	if (undo.size() > 200) undo.erase (undo.begin());
	redo.clear ();
	current = t; // (def stays as it is: the inspector holds pointers into it this frame)
	Autosave ();
	return true;
}

bool Document::Amend ()
{
	std::string t = vdef::Write (def);
	if (t == current) return false;
	current = t;
	return true;
}

void Document::Revert ()
{
	Set (current);
}

void Document::Undo ()
{
	if (undo.empty()) return;
	redo.push_back (current);
	std::string t = undo.back ();
	undo.pop_back ();
	Set (t);
}

void Document::Redo ()
{
	if (redo.empty()) return;
	undo.push_back (current);
	std::string t = redo.back ();
	redo.pop_back ();
	Set (t);
}

bool Document::Save (std::string &err)
{
	if (readOnly) { err = "an example ship: duplicate it to change it"; return false; }
	std::string tmp = path + ".tmp";
	{
		std::ofstream o (tmp, std::ios::binary);
		o << current;
		if (!o.good()) { err = "cannot write " + tmp; return false; }
	}
	if (std::rename (tmp.c_str(), path.c_str()) != 0) { err = "cannot replace " + path; return false; }
	saved = current;
	RemoveDraft (); // [impl17]
	return true;
}

bool Document::SaveChecked (std::string &err)
{
	if (readOnly) { err = "an example ship: duplicate it to change it"; return false; }
	std::string e = Problem ();
	if (!e.empty ()) {
		WriteDraft (); // (the work kept: Restore offers it when the ship is opened again)
		err = "Not saved: " + e;
		return false;
	}
	return Save (err);
}

std::string Document::Problem () const
{
	VesselDef d;
	std::vector<vdef::Finding> f;
	if (!vdef::Parse (current, d, f)) { std::string e = FirstError (f); return e.empty () ? std::string ("its file cannot be read back") : e; } // (the reader's)
	return FirstError (d);
}

bool SaveAll (const std::vector<std::pair<std::string, Document *>> &docs, std::string &err, bool forceFirst)
{
	std::vector<std::pair<std::string, Document *>> out; // (what would be written)
	for (size_t i = 0; i < docs.size (); i++) {
		Document *d = docs[i].second;
		if (!d || d->readOnly || ((i > 0 || !forceFirst) && !d->Dirty ())) continue;
		out.push_back (docs[i]);
	}
	for (const auto &x : out) {
		std::string e = x.second->Problem ();
		if (e.empty ()) continue;
		for (const auto &y : out) y.second->KeepDraft (); // (none written: every one's work kept)
		err = "Not saved: " + (x.first.empty () ? std::string () : x.first + ": ") + e;
		return false;
	}
	for (const auto &x : out)
		if (!x.second->Save (err)) { err = (x.first.empty () ? std::string () : x.first + ": ") + err; return false; }
	return true;
}

std::string FirstError (const VesselDef &def)
{
	std::vector<vdef::Finding> f;
	vdef::Validate (def, f);
	return FirstError (f);
}

std::string FirstError (const std::vector<vdef::Finding> &f)
{
	for (const auto &x : f)
		if (x.level == vdef::Finding::ERROR) {
			std::string m = x.message;
			if (!m.empty ()) m[0] = (char)std::toupper ((unsigned char)m[0]);
			return m + (x.path.empty () ? std::string () : " (in " + x.path + ")");
		}
	return std::string ();
}

std::string Document::Dir () const
{
	size_t k = path.find_last_of ('/');
	return k == std::string::npos ? std::string (".") : path.substr (0, k);
}

// ---- [impl17] autosave ------------------------------------------------------

std::string Document::DraftPath () const
{
	if (path.empty ()) return "";
	size_t k = path.find_last_of ('/');
	std::string file = k == std::string::npos ? path : path.substr (k + 1);
	return file == "vessel.def" ? Dir () + "/draft.def" : path + ".draft";
}

void Document::Autosave ()
{
	if (!autosave || readOnly || path.empty ()) return;
	if (current == saved) { RemoveDraft (); return; }
	WriteDraft ();
}

void Document::WriteDraft ()
{
	if (readOnly || path.empty () || current == saved) return;
	std::string d = DraftPath (), tmp = d + ".tmp";
	{
		std::ofstream o (tmp, std::ios::binary | std::ios::trunc);
		o << current;
		o.flush ();
		if (!o.good ()) { o.close (); std::remove (tmp.c_str ()); return; }
	}
	if (std::rename (tmp.c_str (), d.c_str ()) != 0) std::remove (tmp.c_str ());
}

void Document::RemoveDraft () const
{
	std::string d = DraftPath ();
	if (d.empty ()) return;
	std::error_code ec;
	std::filesystem::remove (d, ec);
	std::filesystem::remove (d + ".tmp", ec);
}

bool Document::FindDraft (std::string &text, std::time_t &when) const
{
	namespace fs = std::filesystem;
	std::string d = DraftPath ();
	std::error_code ec;
	if (d.empty () || readOnly || !fs::is_regular_file (d, ec)) return false;
	fs::file_time_type td = fs::last_write_time (d, ec);
	if (ec) return false;
	fs::file_time_type tf = fs::last_write_time (path, ec);
	if (!ec && td < tf) return false; // (the file saved after it: an old draft)
	std::ifstream in (d, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf ();
	text = ss.str ();
	if (text.empty () || text == saved) return false;
	// (the file clock's time to the system clock's)
	auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration> (td - fs::file_time_type::clock::now () + std::chrono::system_clock::now ());
	when = std::chrono::system_clock::to_time_t (sys);
	return true;
}

bool Document::Restore (const std::string &text, std::string &err)
{
	std::vector<vdef::Finding> f;
	VesselDef d;
	if (!vdef::Parse (text, d, f)) {
		err = "the unsaved changes cannot be read";
		for (const auto &x : f) if (x.level == vdef::Finding::ERROR) { err += ": " + vdef::ToString (x); break; }
		return false;
	}
	ReplaceDef (def, std::move (d));
	std::string t = vdef::Write (def);
	if (t == current) return true;
	undo.push_back (current);
	redo.clear ();
	current = t;
	Autosave ();
	return true;
}

// =======================================================================
// Figures

Figures ComputeFigures (const VesselDef &def0, const vdef::AutoInertia &autoInertia, bool speeds)
{
	Figures fg;
	const VesselDef def = vdef::Resolved (def0); // [m0] (elements in a part's frame: placed)
	vdef::MassProps mp = vdef::ComputeMassProps (def, autoInertia);
	fg.dry = mp.mass;
	fg.cg = mp.cg;
	for (const auto &t : def.tanks) fg.fuel += t.capacity;
	fg.full = fg.dry + fg.fuel;

	// (axis: the part of the thrust that counts, -1 all of it)
	auto group = [&](const std::vector<std::string> &ids, int axis, double &twr, bool &has) {
		double f = 0;
		for (const auto &id : ids)
			if (const vdef::Thruster *t = def.FindThruster (id))
				if (!t->tank.empty()) f += SeaLevelThrust (*t) * (axis < 0 ? 1.0 : std::max (0.0, Unit (t->dir)[axis]));
		has = f > 0;
		twr = fg.full > 0 ? f / (fg.full * G0) : 0;
	};
	group (def.groups.main, -1, fg.twrMain, fg.hasMain);
	group (def.groups.hover, 1, fg.twrHover, fg.hasHover);

	// main engines: delta-v (their tanks burnt), centre of thrust
	double tsum = 0, msum = 0;
	std::set<std::string> tanks;
	Vec3 c{}, F{};
	for (const auto &id : def.groups.main) {
		const vdef::Thruster *t = def.FindThruster (id);
		if (!t || t->thrust <= 0) continue;
		tsum += t->thrust;
		if (t->isp > 0) msum += t->thrust / t->isp;
		if (!t->tank.empty()) tanks.insert (t->tank);
		auto fd = t->extra.find ("feed"); // [impl13] (the tanks it draws from in turn)
		if (fd != t->extra.end () && fd->is_array ()) for (const auto &x : *fd) if (x.is_string ()) tanks.insert (x.get<std::string> ());
		c = Add (c, Mul (t->pos, t->thrust));
		F = Add (F, Mul (Unit (t->dir), t->thrust));
	}
	if (tsum > 0) {
		double burn = 0;
		for (const auto &t : def.tanks) if (tanks.count (t.id)) burn += t.capacity;
		double isp = msum > 0 ? tsum / msum : 0;
		if (fg.full > burn && burn > 0) fg.dv = isp * std::log (fg.full / (fg.full - burn));
		fg.hasCot = true;
		fg.cot = Mul (c, 1.0 / tsum);
		fg.cotDir = Unit (F);
		fg.cotOffset = Len (Cross (Sub (fg.cg, fg.cot), fg.cotDir));
	}

	// the wings' centre of lift: the vertical (lift) airfoils, by area
	double asum = 0, chord = 0;
	Vec3 l{};
	for (const auto &a : def.aero.airfoils) {
		if (a.orientation != "vertical") continue;
		double w = a.area > 0 ? a.area : 1.0;
		asum += w;
		l = Add (l, Mul (a.ref, w));
		chord += a.chord * w;
	}
	if (asum > 0) {
		fg.hasCol = true;
		fg.col = Mul (l, 1.0 / asum);
		fg.colMargin = fg.cg[2] - fg.col[2];
		fg.colChord = chord / asum;
	}
	{ // [shape-edit] "From the parts": the neutral point (lift slope and area weighted) and the wings' mean chord
		partsaero::Balance b = partsaero::Check (def0, autoInertia);
		if (b.valid && b.pitch.valid) {
			fg.hasCol = true;
			fg.col = Vec3{ fg.cg[0], fg.cg[1], b.pitch.np };
			fg.colMargin = b.pitch.margin;
			fg.colChord = b.pitch.ref;
		}
	}
	// [accfixA] a stack launch flies as a rocket: no stall, rotation or landing speed ("n/a"; the orbiter alone after
	// separation is a later stage's)
	if (speeds && !tech::StackLaunch (def0)) { // [r19] (task 8.2) stall, rotation and landing speeds
		partsaero::Speeds sp = partsaero::AirSpeeds (def, fg.full, fg.dry);
		fg.hasSpeeds = sp.valid;
		fg.vStall = sp.stall, fg.vTakeoff = sp.takeoff, fg.vLanding = sp.landing;
		// [r19] (accfix C, M2) and whether the elevators can raise the nose by then (the main wheels far ahead of the lift)
		fg.vTakeoffLift = sp.takeoff;
		fg.vRotate = sp.valid ? partsaero::RotateSpeed (def, fg.full, fg.cg) : 0.0;
		if (fg.vRotate == partsaero::ROTATE_NEVER) fg.vTakeoff = partsaero::ROTATE_NEVER;
		else fg.vTakeoff = std::max (fg.vTakeoff, fg.vRotate);
	}
	return fg;
}

// =======================================================================
// [impl13] How fast it turns

Authority ComputeAuthority (const VesselDef &def0, const vdef::AutoInertia &autoInertia)
{
	Authority a;
	const VesselDef def = vdef::Resolved (def0);
	vdef::MassProps mp = vdef::ComputeMassProps (def, autoInertia);
	double full = mp.mass;
	for (const auto &t : def.tanks) full += t.capacity * t.initial;
	if (full <= 0) return a;
	// (the moments of inertia, tanks full: the structure's per unit mass, times the full mass)
	double I[3] = { mp.pmi[0] * full, mp.pmi[1] * full, mp.pmi[2] * full };
	const double QUARTER = 1.5707963267948966;
	auto turn = [&](double torque, int ax) { return torque > 0 && I[ax] > 0 ? 2.0 * std::sqrt (QUARTER / (torque / I[ax])) : 0.0; };
	// RCS: each axis's two groups, the weaker one (a group's torque about that axis, signed sum)
	static const char *G[3][2] = { { "pitchup", "pitchdown" }, { "yawleft", "yawright" }, { "bankleft", "bankright" } };
	for (int ax = 0; ax < 3; ax++) {
		double least = -1;
		for (int k = 0; k < 2; k++) {
			auto it = def.groups.rcs.find (G[ax][k]);
			double tq = 0;
			if (it != def.groups.rcs.end ())
				for (const auto &id : it->second)
					if (const vdef::Thruster *t = def.FindThruster (id)) {
						if (t->tank.empty ()) continue;
						Vec3 F = Mul (Unit (t->dir), t->thrust), r = Sub (t->pos, mp.cg);
						tq += Cross (r, F)[ax];
					}
			tq = std::fabs (tq);
			least = least < 0 ? tq : std::min (least, tq);
		}
		a.rcs[ax] = turn (least, ax);
	}
	// the main engines' gimbals: their thrust across the axis at the largest deflection, at the
	// arm from the centre of gravity (pitch about x, yaw about y)
	double tg = 0;
	for (const auto &id : def.groups.main)
		if (const vdef::Thruster *t = def.FindThruster (id)) {
			auto g = t->extra.find ("gimbal");
			if (g == t->extra.end () || !g->is_object ()) continue;
			double range = g->value ("range", 0.0) * QUARTER / 90.0;
			Vec3 d = Unit (t->dir), r = Sub (t->pos, mp.cg);
			double along = r[0] * d[0] + r[1] * d[1] + r[2] * d[2];
			tg += SeaLevelThrust (*t) * std::sin (range) * std::fabs (along);
		}
	a.gimbal[0] = turn (tg, 0), a.gimbal[1] = turn (tg, 1);
	return a;
}

// =======================================================================
// [impl13] The first step on a launch pad

using vdef::json;
bool PadFirstStepOk (const VesselDef &def, std::string *firstLabel)
{
	auto q = def.extra.find ("sequence");
	if (q == def.extra.end () || !q->is_array () || q->empty () || !(*q)[0].is_object ()) return true; // (no sequence: let go at once)
	const json &st = (*q)[0];
	if (firstLabel) *firstLabel = st.value ("label", st.value ("id", std::string ("step 1")));
	json d = st.value ("do", json ());
	if (d.is_object ()) d = json::array ({ d });
	if (!d.is_array ()) return true;
	for (const json &e : d) {
		if (!e.is_object ()) continue;
		if (e.contains ("ignite")) return true;  // (lighting the engines: what lifts it off the stand)
		auto r = e.find ("release");
		if (r != e.end ()) {
			if (r->is_string () && r->get<std::string> () == "stand") return true;
			if (r->is_array ()) for (const json &t : *r) if (t.is_string () && t.get<std::string> () == "stand") return true;
		}
	}
	// (a first step that only waits, or runs an action, drops nothing either)
	for (const json &e : d) if (e.is_object () && (e.contains ("jettison") || e.contains ("separate"))) return false;
	return true;
}

// [impl16] The step that releases the launch stand ({"release": "stand"}); -1 none
int PadReleaseStep (const VesselDef &def)
{
	auto q = def.extra.find ("sequence");
	if (q == def.extra.end () || !q->is_array ()) return -1;
	for (size_t i = 0; i < q->size (); i++) {
		const json &st = (*q)[i];
		json d = st.is_object () ? st.value ("do", json ()) : json ();
		if (d.is_object ()) d = json::array ({ d });
		if (!d.is_array ()) continue;
		for (const json &e : d) {
			if (!e.is_object () || !e.contains ("release")) continue;
			const json &r = e["release"];
			if (r.is_string () && r.get<std::string> () == "stand") return (int)i;
			if (r.is_array ()) for (const json &t : r) if (t.is_string () && t.get<std::string> () == "stand") return (int)i;
		}
	}
	return -1;
}

// =======================================================================
// Checks

std::vector<Check> RunChecks (const VesselDef &def0, const vdef::AutoInertia &autoInertia)
{
	std::vector<Check> out;
	std::vector<vdef::Finding> f;
	vdef::Validate (def0, f);
	const VesselDef def = vdef::Resolved (def0); // [m0] (elements in a part's frame: placed)
	for (const auto &x : f) {
		Check::Level l = x.level == vdef::Finding::ERROR ? Check::ERROR : x.level == vdef::Finding::WARNING ? Check::WARNING : Check::TIP;
		if (x.path == "gear" && def.gear.sets.empty()) continue; // (said below, in the editor's words)
		if (x.path == "groups/rcs" && def.groups.rcs.empty()) continue;
		// (the editor's own marks: aerodynamics made from the shape, and its margin)
		if (x.path == "aero/margin" || (x.path.size () > 10 && x.path.compare (x.path.size () - 10, 10, "/generated") == 0)) continue;
		std::string msg = x.message;
		if (!msg.empty()) msg[0] = (char)toupper ((unsigned char)msg[0]);
		// [impl13] (the file's warnings and notes - unused keys, how a value is computed - are the
		// Full level's; an error stops the ship, and is said at both)
		Check c{ l, msg, x.path };
		c.dev = l != Check::ERROR;
		if (l == Check::ERROR) c.guided = "The ship's file has a problem the editor cannot show: " + x.message + " (Full shows where)";
		out.push_back (c);
	}
	Figures fg = ComputeFigures (def, autoInertia, false); // ([r19] task 8.2 fix 1: no speeds - the checks do not use them)
	// ([guided] fix; [impl13] guided: the Guided level's words)
	auto add = [&](Check::Level l, const std::string &t, const std::string &p, const char *fix = "", const std::string &guided = std::string ()) {
		Check c{ l, t, p, fix };
		c.guided = guided;
		out.push_back (c);
	};

	if (def.thrusters.empty()) add (Check::TIP, "No engines yet: add a thruster (Thrusters, +)", "thrusters", "", "It has no engines yet: pick one in the bin (Engines)");
	else {
		if (def.groups.main.empty() && def.groups.hover.empty()) add (Check::TIP, "No main or hover engines: put a thruster in the main group", "groups/main", "main-group", "Its engines do not answer the throttle keys: none is a main engine");
		if (def.tanks.empty()) add (Check::ERROR, "No tanks: the engines have nothing to burn", "tanks", "add-tank", "The engines have nothing to burn: add a tank");
		if (def.groups.rcs.empty()) add (Check::TIP, "No attitude thrusters (RCS): Groups, Auto RCS fills them from the thrusters", "groups/rcs", "auto-rcs", "Nothing turns it with the engines off: no attitude thrusters (RCS)");
	}
	if (!def.thrusters.empty ()) { // [impl13] how fast it turns: pitch, yaw and roll in plain words
		Authority au = ComputeAuthority (def0, autoInertia);
		static const char *AX[3] = { "pitch", "yaw", "roll" };
		auto secs = [](double t) { char b[32]; if (t <= 0) return std::string ("none"); snprintf (b, sizeof (b), t < 10 ? "%.1f s" : "%.0f s", t); return std::string (b); };
		std::string r = "RCS " + std::string (AX[0]) + " " + secs (au.rcs[0]) + ", " + AX[1] + " " + secs (au.rcs[1]) + ", " + AX[2] + " " + secs (au.rcs[2]);
		bool gim = au.gimbal[0] > 0;
		std::string g = gim ? "; with the engines burning, their gimbals: pitch and yaw " + secs (au.gimbal[0]) : std::string ();
		double worst = 0; int weak = -1;
		for (int ax = 0; ax < 3; ax++) {
			double best = au.rcs[ax];
			if (ax < 2 && au.gimbal[ax] > 0) best = best > 0 ? std::min (best, au.gimbal[ax]) : au.gimbal[ax];
			double w = best > 0 ? best : 1e9;
			if (w > worst) worst = w, weak = ax;
		}
		const double SLOW = 60.0; // [s] a quarter turn slower than this: hard to fly
		Check::Level lv = worst > SLOW ? Check::WARNING : Check::TIP;
		std::string what = "Turning it a quarter turn, tanks full: " + r + g;
		std::string plain = "How fast it turns (a quarter turn, tanks full): " + r + g + ".";
		if (worst > SLOW && weak >= 0) {
			plain += worst >= 1e9 ? std::string (" Nothing turns it in ") + AX[weak] + ": add RCS blocks (x4) far from its centre"
				: std::string (" It turns slowly in ") + AX[weak] + ": more RCS blocks, further from the centre (for roll: further out from the axis)";
			what += worst >= 1e9 ? std::string ("; nothing turns it in ") + AX[weak] : std::string ("; slow in ") + AX[weak];
		}
		add (lv, what, "groups/rcs", "", plain);
	}
	if (fg.hasHover && fg.twrHover < 1.0)
		add (Check::WARNING, "The hover engines cannot lift it on Earth (thrust/weight " + std::to_string (fg.twrHover).substr (0, 4) + ")", "groups/hover", "", "The hover engines cannot lift it off the ground on Earth");
	{ // [flights] a node holds one part, or a hollow part (an interstage adapter) and the part inside it, which must fit in it
		std::map<std::pair<std::string, std::string>, std::vector<const vdef::Part *>> on;
		for (const vdef::Part &p : def.parts) if (!p.parent.empty () && !p.attachNode.empty ()) on[{ p.parent, p.attachNode }].push_back (&p);
		for (auto &kv : on) {
			if (kv.second.size () < 2) continue;
			auto hollow = [&](const vdef::Part *p) { const vdef::Part &d = vdef::DataOf (def, *p); return d.extra.contains ("kit") && d.extra["kit"].value ("hollow", false); };
			const vdef::Part *a = kv.second[0], *b = kv.second[1];
			if (kv.second.size () > 2 || hollow (a) == hollow (b)) {
				add (Check::WARNING, "\"" + a->id + "\" and \"" + b->id + "\" are both on node \"" + kv.first.second + "\" of \"" + kv.first.first + "\": only a hollow part (an interstage adapter) may share a node, with the part inside it", "parts/" + b->id);
				continue;
			}
			const vdef::Part *ad = hollow (a) ? a : b, *in = hollow (a) ? b : a;
			vdef::json ins = vdef::DataOf (def, *ad).extra["kit"].value ("inside", vdef::json::object ());
			double ra = ins.value ("clearRadiusAft", 0.0), rf = ins.value ("clearRadiusFwd", 0.0), len = ins.value ("length", 0.0);
			double r = std::max (ra, rf);
			if (r <= 0 || len <= 0) continue;
			vdef::Placement pa = vdef::PlacementOf (def, *ad), pi = vdef::PlacementOf (def, *in);
			// [impl18] the inside part's mount: its node on the shared node is the interface, flush with the
			// adapter's ring there - its flange is not "inside" (it made the tester's engine "not fit" by a
			// few centimetres at the top while the numbers said it fitted)
			const vdef::Part &ind = vdef::DataOf (def, *in);
			double mountR = 0;
			Vec3 mountAt{ 0, 0, 0 };
			bool mount = false;
			for (const auto &n : ind.nodes)
				if (n.id == in->attachAt || (in->attachAt.empty () && !mount)) { mountR = 0.5 * n.size.value_or (0.0), mountAt = pa.Unapply (pi.Apply (n.pos)), mount = true; }
			// (the clear radius narrows from the aft ring to the forward one)
			double worstR = 0, over = 0, zlo = 1e30, zhi = -1e30, overAt = 0;
			for (const auto &h : ind.hulls)
				for (const Vec3 &q : h) {
					Vec3 l = pa.Unapply (pi.Apply (q));
					double rr = std::hypot (l[0], l[1]), u = std::clamp (l[2] / len, 0.0, 1.0);
					zlo = std::min (zlo, l[2]), zhi = std::max (zhi, l[2]);
					if (mount && std::fabs (l[2] - mountAt[2]) < 0.3 && rr <= mountR + 0.03) continue; // (its mount flange)
					worstR = std::max (worstR, rr);
					double o = rr - (ra + (rf - ra) * u);
					if (o > over) over = o, overAt = l[2];
				}
			double longer = (mount ? mountAt[2] - zlo : zhi - zlo) - len; // (below its mount: out of the adapter's aft end)
			if (over > 0.02 || longer > 0.05) {
				char buf[256];
				snprintf (buf, sizeof (buf), "\"%s\" does not fit inside \"%s\": %.2f m across and %.2f m long, the adapter clears %.2f m and %.2f m", in->id.c_str (), ad->id.c_str (), 2 * worstR, zhi - zlo, 2 * r, len);
				// [impl16] what the adapter expects ([impl18] where the part goes instead, by node)
				bool engine = false;
				for (const auto &t : def.thrusters)
					if (t.part == in->id || (t.extra.contains ("from") && t.extra["from"] == vdef::json (in->id))) engine = true;
				std::string other; // (the adapter's node away from the one it shares)
				for (const auto &n : vdef::DataOf (def, *ad).nodes) if (n.id != ad->attachAt) { other = n.id; break; }
				char g[768];
				if (engine)
					snprintf (g, sizeof (g), "The engine \"%s\" is too wide for the interstage adapter \"%s\" it hangs in: %.2f m across %s, where the adapter's inside is %.2f m. "
						"Pick a larger adapter (its size: [ and ]) or a smaller engine",
						in->id.c_str (), ad->id.c_str (), 2 * (over + ra + (rf - ra) * std::clamp (overAt / len, 0.0, 1.0)),
						overAt > 0.5 * len ? "near its top" : "at its bell", 2 * (ra + (rf - ra) * std::clamp (overAt / len, 0.0, 1.0)));
				else
					snprintf (g, sizeof (g), "\"%s\" is on node \"%s\" of \"%s\", inside the interstage adapter \"%s\", where only an engine (a vacuum bell) goes. "
						"Put \"%s\" on the adapter's node \"%s\" instead%s",
						in->id.c_str (), kv.first.second.c_str (), kv.first.first.c_str (), ad->id.c_str (), in->id.c_str (), other.empty () ? "aft" : other.c_str (),
						(", and the engine on node \"" + kv.first.second + "\" inside the adapter").c_str ());
				add (Check::WARNING, buf, "parts/" + in->id, "", g);
			}
		}
	}
	partsaero::Balance bal = partsaero::Check (def, autoInertia); // [shape-edit] the balance check ("From the parts")
	if (bal.valid) {
		if (bal.state == "unstable") add (Check::WARNING, bal.text + " (Balance it for me: Aerodynamics)", "aero/balance", "balance");
		else if (bal.state == "marginal") add (Check::TIP, bal.text, "aero/balance");
	} else if (fg.hasCol && fg.colMargin < 0)
		add (Check::WARNING, "The lift acts ahead of the CG: unstable in pitch (move the wings' reference aft, or the CG forward)", "aero", "", "In the air it flips nose over tail: its wings lift ahead of its centre of mass");

	if (def.aero.airfoils.empty())
		add (Check::TIP, "No aerodynamics: it will not fly in air (Aerodynamics: choose a model)", "aero", "aero-shape", "No wings: in the air it has its parts' drag but no lift (a rocket needs none)");
	if (def.gear.sets.empty()) add (Check::TIP, "No touchdown points: it rests on Orbiter's default three (Gear, From the mesh)", "gear", "gear-hulls", "Nothing to stand on: on the ground it rests on three points under its centre");
	else {
		// the first set without a condition is the one it stands on: the CG
		// over its footprint (the first three points)?
		const vdef::TouchdownSet *s = nullptr;
		for (const auto &g : def.gear.sets) if (g.when.empty() || g.when == "default") { s = &g; break; }
		if (!s) s = &def.gear.sets[0];
		if (s->points.size() >= 3) {
			const Vec3 &a = s->points[0].pos, &b = s->points[1].pos, &c = s->points[2].pos;
			double area = 0.5 * Len (Cross (Sub (b, a), Sub (c, a)));
			double side = std::max ({ Len (Sub (b, a)), Len (Sub (c, b)), Len (Sub (a, c)) });
			if (area > 1e-6 && area < 0.02 * side * side)
				add (Check::WARNING, "Touchdown points 1, 2 and 3 are nearly in a line: it may tip over", "gear/sets/" + s->id, "", "It may fall over on the ground: its feet are nearly in a line");
			// [impl13] the CG over the triangle, seen along its normal (the ground's up when it stands on
			// these three: a plane's points across y, a tail-sitter's across z - not always the x-z plane)
			Vec3 nrm = Cross (Sub (b, a), Sub (c, a));
			auto turnOf = [&](const Vec3 &p, const Vec3 &q) { Vec3 x = Cross (Sub (q, p), Sub (fg.cg, p)); return x[0] * nrm[0] + x[1] * nrm[1] + x[2] * nrm[2]; };
			double d1 = turnOf (a, b), d2 = turnOf (b, c), d3 = turnOf (c, a);
			bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
			if (area > 1e-6 && neg && pos)
				add (Check::WARNING, "The CG is outside touchdown points 1, 2 and 3: it tips over on the ground", "gear/sets/" + s->id, s->extra.contains ("from") ? "" : "gear-hulls",
					"It falls over when it stands on the ground: its centre of mass is not over its feet");
		}
	}
	{ // [impl13] on a launch pad the stand holds the ship until Space runs the first step: a first step
		// that drops something would drop it on the pad
		std::string first;
		// [impl16] (the user's rule: the stand holds a rocket until a step releases it; a rocket: main
		// engines and no wings, which flies from the pad)
		bool rocket = fg.hasMain && def.aero.airfoils.empty ();
		if (rocket && !tech::LevelLaunch (def0) && PadReleaseStep (def0) < 0 && PadFirstStepOk (def0, &first)) { // ([accfixA] fix 2: level, no stand)
			bool none = first.empty ();
			add (Check::WARNING, "From a launch pad the stand holds it until a step releases it: add a first step that releases the stand ({\"release\": \"stand\"})",
				"sequence", "release-step",
				none ? "On a launch pad the stand holds the rocket until you release it: add a first step, \"Release from the stand\" (Space)"
					: "On a launch pad the stand holds the rocket until you release it: add a first step, \"Release from the stand\" (Space); now Space's first step, \"" + first + "\", lets it go");
		}
		if (!tech::LevelLaunch (def0) && !PadFirstStepOk (def0, &first)) // ([accfixA] launched level, from the runway: no stand)
			add (Check::WARNING, "From a launch pad the stand holds it until Space runs the first step, here \"" + first
				+ "\": add a first step that releases the stand ({\"release\": \"stand\"})", "sequence", "release-step",
				"On a launch pad, Space lets go of the stand - and its first step, \"" + first + "\", runs at the same time. "
				"Add a first step that only releases the stand");
	}
	// [accfixA] a ship that would launch upright whose main engines push across its axis (a root turned by hand): it is
	// not stood up on its tail (it would lie on its back) - said, not changed
	if (tech::UprightLaunch (def0) && tech::ThrustOffAxis (def0)) {
		const std::string tip = "The main engines don't push along the ship's axis: turn the root in Build so they point down the tail";
		add (Check::TIP, tip, def0.parts.empty () ? std::string ("groups/main") : "parts/" + def0.parts[0].id, "", tip);
	}
	// [accfixB] (B2) a stack launch whose lift-off thrust misses the CG: it turns as it leaves the stand. The fix-it cants the
	// liquid engines that lift it off (kit::AimEngines) - offered, never applied unasked
	if (tech::ThrustLineChecked (def0) && !tech::AimableEngines (def0).empty ()) { // ([accfixB] fix 1: one ship, not a stack of members)
		Vec3 miss, dir;
		if (tech::LiftThrustMiss (def0, miss, dir, autoInertia) && Len (miss) > tech::THRUST_MISS_TIP) {
			char b[256];
			snprintf (b, sizeof (b), "At lift-off the thrust passes %.2f m from the centre of gravity: the stack turns as it rises", Len (miss));
			add (Check::TIP, b, "groups/main", "aim-engines",
				std::string (b) + ". Cant the main engines so their thrust goes through it (Fix it), or move the parts");
		}
	}
	if (def.docks.empty()) add (Check::TIP, "No docking port", "docks", "", "It cannot dock: no docking port");
	if (!def.cockpit.cameraPos && !def.cockpit.extra.contains ("views")) add (Check::TIP, "No cockpit camera: the cockpit view is at the CG", "cockpit", "camera", "The cockpit view is at its centre of mass: no seat for the camera yet"); // ([cockpit] views: the first is the camera)
	if (def.meta.thumbnail.empty()) add (Check::TIP, "No picture yet: taken with the next Save", "meta/thumbnail", "picture", "No picture of it yet: Save takes one");

	std::stable_sort (out.begin(), out.end(), [](const Check &a, const Check &b) { return a.level < b.level; });
	return out;
}

// =======================================================================
// Edits

namespace {
	bool Used (const VesselDef &def, Kind kind, const std::string &id)
	{
		switch (kind) {
		case Kind::TANK: return HasId (def.tanks, id);
		case Kind::THRUSTER: return HasId (def.thrusters, id);
		case Kind::GEAR: return HasId (def.gear.sets, id);
		case Kind::DOCK: return HasId (def.docks, id);
		case Kind::ATTACH: return HasId (def.attachments, id);
		case Kind::LIGHT: return HasId (def.lights, id);
		case Kind::ANIM: return HasId (def.animations, id);
		case Kind::ACTION: return HasId (def.actions, id);
		default: return false;
		}
	}
	// base1, base2, ...: the first free
	std::string Numbered (const VesselDef &def, Kind kind, const std::string &base)
	{
		for (int i = 1; ; i++) {
			std::string id = base + std::to_string (i);
			if (!Used (def, kind, id)) return id;
		}
	}
}

std::string NewId (const VesselDef &def, Kind kind, const std::string &base)
{
	if (!base.empty() && !Used (def, kind, base)) return base;
	return Numbered (def, kind, base);
}

std::string TwinId (const VesselDef &def, Kind kind, const std::string &id)
{
	auto swap = [](std::string s, const char *a, const char *b) {
		size_t k = s.find (a);
		if (k != std::string::npos) return s.replace (k, strlen (a), b);
		k = s.find (b);
		if (k != std::string::npos) return s.replace (k, strlen (b), a);
		return std::string ();
	};
	for (auto p : { std::make_pair ("_l", "_r"), std::make_pair ("left", "right"), std::make_pair ("Left", "Right") }) {
		std::string t = swap (id, p.first, p.second);
		if (!t.empty()) return NewId (def, kind, t);
	}
	// a trailing number: the next free one
	size_t k = id.find_last_not_of ("0123456789");
	std::string base = id.substr (0, k + 1);
	return base.empty() ? NewId (def, kind, id + "_m") : Numbered (def, kind, base);
}

int AutoRcs (VesselDef &def0, const vdef::AutoInertia &autoInertia)
{
	const VesselDef def = vdef::Resolved (def0); // [m0] (elements in a part's frame: placed)
	vdef::MassProps mp = vdef::ComputeMassProps (def, autoInertia);
	std::set<std::string> big (def.groups.main.begin(), def.groups.main.end());
	big.insert (def.groups.retro.begin(), def.groups.retro.end());
	big.insert (def.groups.hover.begin(), def.groups.hover.end());
	std::map<std::string, std::vector<std::string>> g;
	int n = 0;
	for (const auto &t : def.thrusters) {
		if (big.count (t.id)) continue;
		Vec3 d = Unit (t.dir), r = Sub (t.pos, mp.cg);
		Vec3 tq = Cross (r, d); // (per newton) [m]
		double tmax = std::max ({ std::fabs (tq[0]), std::fabs (tq[1]), std::fabs (tq[2]) });
		bool any = false;
		// rotation: about each axis where it turns well enough (as the stock ships, a
		// thruster may serve two axes)
		static const char *rot[3][2] = { { "pitchdown", "pitchup" }, { "yawright", "yawleft" }, { "bankleft", "bankright" } };
		for (int a = 0; a < 3; a++)
			if (std::fabs (tq[a]) > 0.05 && std::fabs (tq[a]) >= 0.25 * tmax) {
				// (tau_x < 0: pitch up; tau_y < 0: yaw left; tau_z > 0: bank left)
				g[rot[a][tq[a] > 0 ? 0 : 1]].push_back (t.id);
				any = true;
			}
		// translation: along the axis it pushes along
		static const char *tr[3][2] = { { "right", "left" }, { "up", "down" }, { "forward", "back" } };
		for (int a = 0; a < 3; a++)
			if (std::fabs (d[a]) > 0.7) { g[tr[a][d[a] > 0 ? 0 : 1]].push_back (t.id); any = true; }
		if (any) n++;
	}
	def0.groups.rcs.clear ();
	for (auto &e : g) def0.groups.rcs[e.first] = e.second;
	return n;
}

double EstimateMass (const MeshInfo &m)
{
	double v = m.volume;
	if (v <= 0) v = 0.3 * (m.hi[0] - m.lo[0]) * (m.hi[1] - m.lo[1]) * (m.hi[2] - m.lo[2]);
	double kg = DENSITY * v;
	// (rounded: 2 significant digits)
	if (kg <= 0) return 1000;
	double e = std::pow (10.0, std::floor (std::log10 (kg)) - 1);
	return std::round (kg / e) * e;
}

vdef::TouchdownSet GearFromBounds (const Vec3 &lo, const Vec3 &hi, double mass)
{
	vdef::TouchdownSet s;
	s.id = "gear";
	double len = hi[2] - lo[2], w = hi[0] - lo[0], cx = 0.5 * (lo[0] + hi[0]);
	// stiffness: settles 5 cm under its weight on Earth; damping: about critical / 2
	double k = std::max (1e3, mass * G0 / (3 * 0.05));
	double d = std::max (1e2, std::sqrt (k * mass / 3.0));
	auto pt = [&](double x, double z, double mu, double muLng) {
		vdef::TouchdownPoint p;
		p.pos = { x, lo[1], z };
		p.stiffness = std::round (k), p.damping = std::round (d), p.mu = mu, p.muLng = muLng;
		return p;
	};
	s.points.push_back (pt (cx, lo[2] + 0.85 * len, 1.6, 0.1));
	s.points.push_back (pt (cx - 0.3 * w, lo[2] + 0.3 * len, 3.0, 0.2));
	s.points.push_back (pt (cx + 0.3 * w, lo[2] + 0.3 * len, 3.0, 0.2));
	return s;
}

vdef::VesselDef Starter (const std::string &cls, const std::string &title, const std::string &mesh,
	const MeshInfo &m, double mass)
{
	VesselDef d;
	d.className = cls;
	d.meta.title = title;
	d.meta.description = "Made in the hangar from " + mesh + ".msh.";
	Vec3 ext = Sub (m.hi, m.lo), c = Mul (Add (m.lo, m.hi), 0.5);
	d.size = 0.5 * std::max ({ ext[0], ext[1], ext[2] });
	vdef::Part p;
	p.id = "core";
	p.mesh = mesh;
	p.mass = mass;
	p.cg = c;
	// (a box's moments per unit mass, a little less: mass is thinner at the ends)
	p.inertia = Vec3{ 0.7 * (ext[1] * ext[1] + ext[2] * ext[2]) / 12.0,
	                  0.7 * (ext[0] * ext[0] + ext[2] * ext[2]) / 12.0,
	                  0.7 * (ext[0] * ext[0] + ext[1] * ext[1]) / 12.0 };
	for (double &v : *p.inertia) v = std::round (v * 100) / 100;
	d.parts.push_back (p);
	d.gear.sets.push_back (GearFromBounds (m.lo, m.hi, mass));
	d.cockpit.cameraPos = Vec3{ c[0], m.lo[1] + 0.75 * ext[1], m.lo[2] + 0.85 * ext[2] };
	d.cockpit.cameraDir = Vec3{ 0, 0, 1 };
	return d;
}

bool ValidClassName (const std::string &cls)
{
	if (cls.empty() || cls.size() > 60) return false;
	for (char ch : cls)
		if (!isalnum ((unsigned char)ch) && ch != '_' && ch != '-') return false;
	return true;
}

} // namespace creator
