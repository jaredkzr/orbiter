// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License
// [basebuilder] Live base edits (BaseEdit.h).

#include "BaseEdit.h"
#include <fstream>
#include "BaseKit.h"
#include "Builder.h"
#include "Base.h"
#include "Planet.h"
#include "Psys.h"
#include "Vessel.h"
#include "SuperVessel.h"
#include "Camera.h"
#include "Pane.h"
#include "DlgMgr.h"
#include "Orbiter.h"
#include "Log.h"
#include "OrbiterAPI.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <sstream>

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern Camera *g_camera;
extern Pane *g_pane;
extern Vessel *g_focusobj;

namespace baseedit {

namespace {

const int GRAVE_FRAMES = 3; // (frames an old base is kept: the client drops its visual meanwhile)

bool IsPad (const basetext::Object &o)
{
	std::string k (o.keyword);
	for (char &c : k) c = (char)std::toupper ((unsigned char)c);
	return k.compare (0, 4, "LPAD") == 0;
}

/// the pads of a base's text, in their order (as Base::Load numbers them): x, z
std::vector<std::pair<double, double>> Pads (const basetext::Doc &d)
{
	std::vector<std::pair<double, double>> v;
	for (const basetext::Object &o : d.objects) {
		if (!IsPad (o)) continue;
		double x = 0.0, z = 0.0, r;
		basetext::Place (o, x, z, r);
		v.push_back ({ x, z });
	}
	return v;
}

bool MeshExists (const basetext::Object &o)
{
	std::string k (o.keyword);
	for (char &c : k) c = (char)std::toupper ((unsigned char)c);
	if (k != "MESH") return true;
	for (const std::string &l : o.lines) {
		std::istringstream is (l);
		std::string w, f;
		is >> w;
		if (w != "FILE") continue;
		std::getline (is, f);
		size_t a = f.find_first_not_of (" \t");
		if (a == std::string::npos) return false;
		f = f.substr (a, f.find_last_not_of (" \t\r") - a + 1);
		std::replace (f.begin (), f.end (), '\\', '/');
		std::error_code ec;
		return std::filesystem::exists (g_pOrbiter->MeshPath (f.c_str ()), ec);
	}
	return false;
}

/// a runway's lights (a RUNWAYLIGHTS object along the same ends: -1 none, or not a runway)
int Lights (const basetext::Doc &d, int rwy)
{
	auto upper = [](std::string k) { for (char &c : k) c = (char)std::toupper ((unsigned char)c); return k; };
	if (upper (d.objects[rwy].keyword) != "RUNWAY") return -1;
	double x, z, r;
	if (!basetext::Place (d.objects[rwy], x, z, r)) return -1;
	for (int i = 0; i < (int)d.objects.size (); i++) {
		if (upper (d.objects[i].keyword) != "RUNWAYLIGHTS") continue;
		double lx, lz, lr;
		if (basetext::Place (d.objects[i], lx, lz, lr) && std::hypot (lx - x, lz - z) < 0.01 && std::fabs (lr - r) < 0.01) return i;
	}
	return -1;
}

Result Fail (const std::string &why)
{
	Result r;
	r.err = why;
	return r;
}

void Refused (const std::string &base, const std::string &why)
{
	LOGOUT_WARN ("Base edit: %s not changed: %s", base.c_str (), why.c_str ());
	oapiAddNotification (OAPINOTIF_WARNING, "Base not changed", (base + ": " + why).c_str ());
}

} // namespace

bool Editor::Lookup (Planet *pl, const std::string &name, State &out) const
{
	auto it = states.find ({ pl, name });
	if (it != states.end ()) {
		if (it->second.deleted) return false;
		out = it->second;
		return true;
	}
	for (auto &s : states) // (renamed: its old name is gone)
		if (s.first.first == pl && s.second.liveName == name) return false;
	Base *b = pl ? pl->GetBase (name.c_str ()) : nullptr;
	if (!b) return false;
	out = State ();
	out.pl = pl;
	out.liveName = out.name = name;
	out.text = b->SourceText ();
	out.vk = b->VkLightsText ();
	out.stock = b->Stock ();
	return true;
}

bool Editor::Find (Planet *pl, const std::string &name, State &s, std::string *err) const
{
	if (!Lookup (pl, name, s)) { if (err) *err = "there is no base called " + name; return false; }
	basetext::Doc d;
	std::string perr;
	if (!basetext::Parse (s.text, d, &perr)) { if (err) *err = "its text cannot be edited (" + perr + ")"; return false; }
	return true;
}

void Editor::Store (const State &s)
{
	Key k (s.pl, s.name);
	if (!states.count (k)) order.push_back (k);
	states[k] = s;
}

bool Editor::PadsKept (const State &s, const basetext::Doc &d, std::string &err) const
{
	if (s.liveName.empty ()) return true;
	const Base *b = s.pl->GetBase (s.liveName.c_str ());
	if (!b) return true;
	std::vector<std::pair<double, double>> pads = Pads (d);
	for (DWORD k = 0; k < b->nPad (); k++) {
		const LpadSpec *ps = b->PadStatus ((int)k);
		if (!ps->status) continue;
		bool found = false;
		for (const auto &p : pads)
			if (std::hypot (p.first - ps->relpos.x, p.second - ps->relpos.z) <= PAD_MATCH) found = true;
		if (!found) {
			err = std::string ("a ship is ") + (ps->status == 1 ? "on" : "cleared to land on") + " pad " + std::to_string (k + 1);
			return false;
		}
	}
	return true;
}

Result Editor::Commit (State &s, const basetext::Doc &d0)
{
	s.reset = false; // (an edit after a reset: made from text again)
	basetext::Doc d (d0);
	std::string err;
	builder::Normalise (d, g_pOrbiter->Kit ()); // [basebuilder] M9 (a launch mount's pad goes with it, a walkway with its aerostats: before the checks)
	if (!PadsKept (s, d, err)) return Fail (err);
	// [basebuilder] M7: a floating base keeps an aerostat, its pieces on the decks, which follow the aerostats
	builder::Check dk = builder::DeckCheck (d, g_pOrbiter->Kit ());
	if (dk.v == builder::BAD) return Fail (dk.why);
	// (nor a deck from under a landed ship: a script removing or moving its aerostat)
	if (basetext::Floating (d) && !s.liveName.empty ())
		if (const Base *b = s.pl->GetBase (s.liveName.c_str ()); b && b->Floating ()) {
			basetext::Doc od;
			basetext::Parse (s.text, od);
			const std::vector<basetext::Deck> was = basetext::Decks (od), now = builder::AerostatDecks (d);
			basetext::Doc dn (d);
			basetext::SyncDecks (dn);
			const std::vector<basetext::Strip> wasS = basetext::Strips (od), nowS = basetext::Strips (dn); // [basebuilder] M9 (walkways)
			for (DWORD i = 0; i < g_psys->nVessel (); i++) {
				const Vessel *v = g_psys->GetVessel (i);
				const SurfParam *sp = v->GetSurfParam ();
				if (!sp || sp->ref != s.pl || v->Destroyed ()) continue;
				if (std::fabs (sp->alt0 - b->Elevation ()) > v->Size () + 50.0) continue; // (not at its decks' level)
				Vector p (tmul (b->GRot (), v->GPos () - b->GPos ()));
				auto on = [&](const std::vector<basetext::Deck> &ds) {
					for (const basetext::Deck &k : ds) if (std::hypot (p.x - k.x, p.z - k.z) <= k.r) return true;
					return false;
				};
				auto onS = [&](const std::vector<basetext::Strip> &ss) { // (within half its width of its line, between its ends)
					for (const basetext::Strip &k : ss) {
						double dx = k.x1 - k.x0, dz = k.z1 - k.z0, L2 = dx * dx + dz * dz;
						if (L2 <= 0.0) continue;
						double t = ((p.x - k.x0) * dx + (p.z - k.z0) * dz) / L2;
						if (t >= 0.0 && t <= 1.0 && std::hypot (p.x - k.x0 - t * dx, p.z - k.z0 - t * dz) <= 0.5 * k.w) return true;
					}
					return false;
				};
				// (a ship resting on a walkway is not landed by its status: by its height, any)
				if (onS (wasS) && !onS (nowS) && !on (now)) return Fail (std::string ("a ship is on that walkway: ") + v->Name ());
				if (v->GetStatus () == FLIGHTSTATUS_LANDED && on (was) && !on (now)) return Fail (std::string ("a ship is on that deck: ") + v->Name ());
			}
		}
	basetext::SyncDecks (d);
	char size[32];
	snprintf (size, sizeof (size), "%.0f", std::max (200.0, std::ceil (basetext::Footprint (d))));
	basetext::SetHeader (d, "Size", size);
	s.text = basetext::Write (d);
	// its kit pieces' lamps where its pieces now are (a stock base's lights: its file's, the first time)
	std::string vk = s.vk;
	if (vk.empty () && s.stock) {
		std::string fn = "Config/VK/Bases/" + s.name + ".cfg";
		for (char &c : fn) if (c == ' ') c = '_';
		std::ifstream f (fn, std::ios::binary);
		std::stringstream ss;
		ss << f.rdbuf ();
		vk = ss.str ();
	}
	s.vk = basekit::SetKitLights (vk, d, g_pOrbiter->Kit ());
	Result r;
	r.ok = true;
	return r;
}

Result Editor::CreateBase (Planet *pl, const std::string &name, double lng, double lat, double altitude)
{
	if (!pl) return Fail ("no planet");
	if (altitude < 0.0 && !pl->HasSurface ()) return Fail (std::string (pl->Name ()) + " has no surface: only a floating base");
	std::string n (name);
	n.erase (0, n.find_first_not_of (" \t"));
	n.erase (n.find_last_not_of (" \t") + 1);
	if (n.empty ()) return Fail ("a base needs a name");
	if (n.find_first_of ("\r\n:") != std::string::npos) return Fail ("a base's name cannot contain : or a line break");
	if (Exists (pl, n)) return Fail ("there is already a base called " + n);
	Key k (pl, n);
	auto it = states.find (k);
	if (it != states.end () && !it->second.deleted) return Fail ("there is already a base called " + n);
	State s;
	s.pl = pl;
	s.name = n;
	s.text = altitude >= 0.0 ? basetext::NewFloatingBase (n, lng * DEG, lat * DEG, altitude) : basetext::NewBase (n, lng * DEG, lat * DEG);
	if (it != states.end ()) { // (deleted, then made again: one swap)
		s.liveName = it->second.liveName;
		s.stock = it->second.stock;
		it->second = s;
	} else {
		states[k] = s;
		order.push_back (k);
	}
	Result r;
	r.ok = true;
	return r;
}

Result Editor::DeleteBase (Planet *pl, const std::string &name)
{
	std::string err;
	State s;
	if (!Find (pl, name, s, &err)) return Fail (err);
	if (const Base *b = s.liveName.empty () ? nullptr : pl->GetBase (s.liveName.c_str ()))
		for (DWORD k = 0; k < b->nPad (); k++)
			if (b->PadStatus ((int)k)->status)
				return Fail ("a ship is on pad " + std::to_string (k + 1));
	if (s.liveName.empty ()) { // (made in this frame: never made)
		Key k (pl, name);
		order.erase (std::remove (order.begin (), order.end (), k), order.end ());
		states.erase (k);
	} else {
		s.deleted = true;
		Store (s);
	}
	Result r;
	r.ok = true;
	return r;
}

Result Editor::RenameBase (Planet *pl, const std::string &name, const std::string &newName)
{
	std::string err;
	State s;
	if (!Find (pl, name, s, &err)) return Fail (err);
	if (s.stock) return Fail ("a stock base keeps its name");
	std::string n (newName);
	n.erase (0, n.find_first_not_of (" \t"));
	n.erase (n.find_last_not_of (" \t") + 1);
	if (n.empty ()) return Fail ("a base needs a name");
	if (n.find_first_of ("\r\n:") != std::string::npos) return Fail ("a base's name cannot contain : or a line break");
	if (n == name) { Result r; r.ok = true; return r; }
	if (Exists (pl, n)) return Fail ("there is already a base called " + n);
	basetext::Doc d;
	basetext::Parse (s.text, d);
	basetext::SetHeader (d, "Name", n);
	Result r = Commit (s, d);
	if (!r.ok) return r;
	s.name = n;
	Key from (pl, name), to (pl, n);
	if (states.erase (from)) std::replace (order.begin (), order.end (), from, to);
	else order.push_back (to);
	states[to] = s;
	return r;
}

Result Editor::AddObject (Planet *pl, const std::string &base, const basetext::Object &o)
{
	std::string err;
	State s;
	if (!Find (pl, base, s, &err)) return Fail (err);
	if (!MeshExists (o)) return Fail ("there is no such mesh");
	basetext::Doc d;
	basetext::Parse (s.text, d);
	d.objects.push_back (o);
	Result r = Commit (s, d);
	if (r.ok) r.index = (int)d.objects.size () - 1, Store (s);
	return r;
}

Result Editor::MoveObject (Planet *pl, const std::string &base, int index, double x, double z, double rotDeg)
{
	std::string err;
	State s;
	if (!Find (pl, base, s, &err)) return Fail (err);
	basetext::Doc d;
	basetext::Parse (s.text, d);
	if (index < 0 || index >= (int)d.objects.size ()) return Fail ("there is no object " + std::to_string (index));
	if (!basetext::WalkwayTag (d.objects[index]).empty ()) return Fail ("a walkway follows its aerostats"); // [basebuilder] M9
	double ox, oz, orot;
	if (!basetext::Place (d.objects[index], ox, oz, orot)) return Fail ("that object cannot be moved");
	int lights = Lights (d, index);
	basetext::SetPlace (d.objects[index], x, z, rotDeg);
	if (lights >= 0) basetext::SetPlace (d.objects[lights], x, z, rotDeg); // (a runway's lights go with it)
	Result r = Commit (s, d);
	if (r.ok) r.index = index, Store (s);
	return r;
}

Result Editor::RemoveObject (Planet *pl, const std::string &base, int index)
{
	std::string err;
	State s;
	if (!Find (pl, base, s, &err)) return Fail (err);
	basetext::Doc d;
	basetext::Parse (s.text, d);
	if (index < 0 || index >= (int)d.objects.size ()) return Fail ("there is no object " + std::to_string (index));
	const std::string tag = basetext::WalkwayTag (d.objects[index]);
	if (!tag.empty ()) { // [basebuilder] M9 (a walkway goes whole)
		d.objects.erase (std::remove_if (d.objects.begin (), d.objects.end (), [&](const basetext::Object &o) { return basetext::WalkwayTag (o) == tag; }), d.objects.end ());
		Result r = Commit (s, d);
		if (r.ok) Store (s);
		return r;
	}
	int lights = Lights (d, index);
	if (lights > index) d.objects.erase (d.objects.begin () + lights);
	d.objects.erase (d.objects.begin () + index);
	if (lights >= 0 && lights < index) d.objects.erase (d.objects.begin () + lights);
	Result r = Commit (s, d);
	if (r.ok) Store (s);
	return r;
}

Result Editor::AddWalkway (Planet *pl, const std::string &base, int i, int j)
{
	std::string err;
	State s;
	if (!Find (pl, base, s, &err)) return Fail (err);
	basetext::Doc d;
	basetext::Parse (s.text, d);
	double x[2], z[2], rot;
	int ij[2] = { i, j };
	for (int k = 0; k < 2; k++)
		if (ij[k] < 0 || ij[k] >= (int)d.objects.size () || !basetext::IsAerostat (d.objects[ij[k]]) || !basetext::Place (d.objects[ij[k]], x[k], z[k], rot))
			return Fail ("object " + std::to_string (ij[k]) + " is not an aerostat");
	if (i == j) return Fail ("a walkway joins two aerostats");
	std::vector<basetext::Object> w;
	if (!basetext::MakeWalkway (d, { x[0], z[0], basetext::DECK_RADIUS, 0.0 }, { x[1], z[1], basetext::DECK_RADIUS, 0.0 }, w, &err)) return Fail (err);
	const int first = (int)d.objects.size ();
	for (const basetext::Object &o : w) d.objects.push_back (o);
	Result r = Commit (s, d);
	if (r.ok) r.index = first, Store (s);
	return r;
}

Result Editor::SetObjects (Planet *pl, const std::string &base, const std::vector<basetext::Object> &objs)
{
	std::string err;
	State s;
	if (!Find (pl, base, s, &err)) return Fail (err);
	for (const basetext::Object &o : objs) if (!MeshExists (o)) return Fail ("there is no such mesh");
	basetext::Doc d;
	basetext::Parse (s.text, d);
	d.objects = objs;
	s.reset = false;
	Result r = Commit (s, d);
	if (r.ok) Store (s);
	return r;
}

Result Editor::ResetBase (Planet *pl, const std::string &name)
{
	std::string err;
	State s;
	if (!Find (pl, name, s, &err)) return Fail (err);
	if (!s.stock) return Fail ("not a stock base");
	Planet::StockFile sf;
	if (!pl->StockBaseFile (name, sf)) return Fail ("no stock file for " + name);
	std::ifstream f (g_pOrbiter->ConfigPath (sf.path.c_str ()), std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf ();
	basetext::Doc d;
	if (!f || !basetext::Parse (ss.str (), d)) return Fail ("its stock file cannot be read");
	if (!PadsKept (s, d, err)) return Fail (err);
	s.text = ss.str ();
	s.vk.clear ();
	s.reset = true;
	s.file = sf.path, s.flng = sf.lng, s.flat = sf.lat;
	Store (s);
	Result r;
	r.ok = true;
	return r;
}

bool Editor::Objects (Planet *pl, const std::string &base, std::vector<basetext::Object> &out)
{
	State s;
	if (!Lookup (pl, base, s)) return false;
	basetext::Doc d;
	basetext::Parse (s.text, d);
	out = d.objects;
	return true;
}

void Editor::Fixup (Planet *pl, const Base *old, Base *nw)
{
	// ships: their proxy base, landing target, nav receivers (indices into
	// the planet's list, which changed)
	for (DWORD i = 0; i < g_psys->nVessel (); i++) g_psys->GetVessel (i)->BaseReplaced (old, nw);
	for (size_t i = 0; i < g_psys->nSuperVessel (); i++) g_psys->GetSuperVessel (i)->BaseReplaced (old, nw);
	if (nw && !old) // (a base made: ships in flight look for their nearest base again)
		for (DWORD i = 0; i < g_psys->nVessel (); i++) g_psys->GetVessel (i)->BaseAdded (pl);
	if (old) {
		// nav senders that go with the old base
		for (DWORD i = 0; i < old->nVOR (); i++) g_psys->BroadcastVessel (MSG_KILLNAVSENDER, (void*)old->VOR (i));
		for (DWORD i = 0; i < old->NavMgr ().nNav (); i++) g_psys->BroadcastVessel (MSG_KILLNAVSENDER, (void*)old->NavMgr ().GetNav (i));
		g_psys->Collider ().ForgetBase (old);
		if (g_camera && g_camera->Target () == old) {
			if (nw) g_camera->Attach (nw, 1);
			else if (g_focusobj) g_camera->Attach (g_focusobj, 1);
		}
		if (g_pane) g_pane->DelBase (old);
		if (g_pOrbiter->DlgMgr ()) g_pOrbiter->DlgMgr ()->BroadcastMessage (MSG_KILLBASE, (void*)old);
	}
	for (const Hook &h : hooks) h (pl, old, nw);
}

void Editor::Ground (Planet *pl, const Base *old, const Base *nw)
{
	// ships landed on ground that changed (the levelling, a pad's level): set down on it again
	for (const Base *b : { old, nw }) {
		if (!b) continue;
		double lng, lat;
		b->EquPos (lng, lat);
		double r = 1.5 * (b->FootprintRadius () + 300.0) + 1000.0;
		for (DWORD i = 0; i < g_psys->nVessel (); i++) g_psys->GetVessel (i)->GroundEdited (pl, lng, lat, r);
	}
}

void Editor::ApplyOne (State &s)
{
	Planet *pl = s.pl;
	Base *live = s.liveName.empty () ? nullptr : pl->GetBase (s.liveName.c_str ());
	const std::string &shown = s.liveName.empty () ? s.name : s.liveName;
	if (live)
		for (DWORD k = 0; k < live->nPad (); k++)
			if (live->PadStatus ((int)k)->status && s.deleted) { Refused (shown, "a ship is on pad " + std::to_string (k + 1)); return; }
	if (s.deleted) {
		if (!live) return;
		pl->ReplaceBase (live, nullptr);
		pl->BaseGround (live, nullptr);
		Ground (pl, live, nullptr);
		Fixup (pl, live, nullptr);
		graveyard.push_back ({ live, GRAVE_FRAMES });
		LOGOUT ("Base edit: %s deleted", shown.c_str ());
		return;
	}
	if (s.name != s.liveName) {
		const Base *other = pl->GetBase (s.name.c_str (), true);
		if (other && other != live) { Refused (shown, "there is already a base called " + s.name); return; }
	}
	std::istringstream text (s.text);
	std::vector<char> fn (s.file.begin (), s.file.end ());
	fn.push_back ('\0');
	Base *nw = s.reset ? new Base (fn.data (), pl, s.flng, s.flat) // (as the planet made it: stock, not from text)
		: new Base (s.name.c_str (), pl, text, s.vk, s.stock);
	if (live) nw->AdoptInterimHulls (*live); // (until its own are made)
	// ships on the old base's pads: on the new base's pad at the same place and of the same reach
	std::vector<std::pair<int, int>> moves; // (old pad, new pad)
	if (live)
		for (DWORD k = 0; k < live->nPad (); k++) {
			const LpadSpec *ps = live->PadStatus ((int)k);
			if (!ps->status) continue;
			int m = -1;
			for (DWORD j = 0; j < nw->nPad () && m < 0; j++) {
				const LpadSpec *ns = nw->PadStatus ((int)j);
				if (std::hypot (ns->relpos.x - ps->relpos.x, ns->relpos.z - ps->relpos.z) <= PAD_MATCH &&
					std::fabs (nw->PadReach (j) - live->PadReach (k)) < 0.5) m = (int)j;
			}
			if (m < 0) { delete nw; Refused (shown, "a ship is on pad " + std::to_string (k + 1)); return; }
			moves.push_back ({ (int)k, m });
		}
	if (live) pl->ReplaceBase (live, nw);
	else if (!pl->AddBase (nw)) { delete nw; Refused (shown, "there is already a base called " + s.name); return; }
	pl->BaseGround (live, nw);
	if (pl->ElevMgr ()) pl->ElevMgr ()->BeginAreaEdit ();
	nw->Setup ();
	if (pl->ElevMgr ()) pl->ElevMgr ()->EndAreaEdit ();
	nw->BeginStateUpdate ();
	nw->Update (true);
	nw->EndStateUpdate ();
	for (const auto &mv : moves) {
		const LpadSpec *ps = live->PadStatus (mv.first);
		nw->SetPadStatus (mv.second, ps->status, ps->vessel);
		if (Vessel *v = dynamic_cast<Vessel*> (ps->vessel)) // (its pad number, the pads renumbered)
			if (v->PortNo () == (DWORD)mv.first) v->SetPadNo ((DWORD)mv.second);
	}
	Ground (pl, live, nw);
	Fixup (pl, live, nw);
	if (live) graveyard.push_back ({ live, GRAVE_FRAMES });
	LOGOUT ("Base edit: %s %s (%d objects)", s.name.c_str (), live ? "changed" : "made", (int)nw->nObj ());
}

void Editor::Apply ()
{
	std::vector<Key> keys;
	keys.swap (order);
	std::map<Key, State> st;
	st.swap (states);
	for (const Key &k : keys) {
		auto it = st.find (k);
		if (it != st.end ()) ApplyOne (it->second);
	}
	for (auto it = graveyard.begin (); it != graveyard.end ();) {
		if (--it->second > 0) { ++it; continue; }
		it->first->ReleaseContents (); // (a shell kept: handles to it stay readable)
		retired.push_back (it->first);
		it = graveyard.erase (it);
	}
}

void Editor::Clear ()
{
	states.clear ();
	order.clear ();
	for (auto &g : graveyard) { g.first->DestroyDeviceObjects (); delete g.first; }
	graveyard.clear ();
	for (Base *b : retired) delete b;
	retired.clear ();
}

} // namespace baseedit
