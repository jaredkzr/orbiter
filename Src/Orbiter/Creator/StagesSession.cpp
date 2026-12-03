// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [stages] Creator mode: a staged ship in the hangar (Stages.h) - its
// documents, what the hangar holds, the pad and its launch stand, the
// tests of steps in the orbit hangar.
// =======================================================================

#include "Stages.h"
#include "Build.h" // [build]
#include "Orbiter.h"
#include "Vessel.h"
#include "VesselStack.h"
#include "Psys.h"
#include "Mesh.h"
#include "CollisionHull.h"
#include "GenericVessel.h"
#include "Log.h"
#include "TimeData.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>

namespace fs = std::filesystem;

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern TimeData td;

namespace creator {
namespace stages {

namespace {
	const char *STAND_CLASS = "LaunchStand";
	const char *STAND_NAME = "HANGAR-STAND";

	struct Entry {
		std::string cls;
		Document doc;          // (the active one's is in H().doc)
		bool loaded = false;
	};

	struct State {
		Bench bench = SYSTEMS;
		int full = -1;         // (-1: not read yet)
		std::vector<Entry> entries; // [0] the ship
		int active = 0;
		Model model;
		// what is held
		vdef::VesselDef spawnDef;
		bool spawnPreview = false;
		Vec3 previewCg{};
		// the tests
		enum Mode { HELD, REAL } mode = HELD;
		bool testing = false, ran = false;
		int single = -1, next = 0;
		double testT = 0, idle = 0;
		float throttle = 1.0f;     // the tests' throttle (an ignition step burns at it)
		bool burnPending = false;  // the step run ignites: a brief burn once its effects are done
		double burnLeft = 0;       // [s] the brief burn's time left
		std::string status;
		bool fromValid = false, backPending = false;
		VESSELSTATUS2 from;
		size_t debris0 = 0;
		// the pieces' boxes (design frame of the ship), by the model's description
		std::string boxKey;
		std::vector<std::pair<Vec3, Vec3>> boxes; // by piece
		// [impl17] asked for in the panels' frame, done at its end (AfterPanels): another
		// definition in hand swaps the documents (a panel's references would follow the swap)
		struct Ask { bool bench; Bench b; std::string cls; };
		std::vector<Ask> asked;
	};
	State &S () { static State s; return s; }

	Document *DocAt (int i)
	{
		State &s = S();
		if (i < 0 || i >= (int)s.entries.size ()) return nullptr;
		if (i == s.active) return &H().doc;
		return s.entries[i].loaded ? &s.entries[i].doc : nullptr;
	}
	int IndexOf (const std::string &cls)
	{
		State &s = S();
		for (size_t i = 0; i < s.entries.size (); i++) if (s.entries[i].cls == cls) return (int)i;
		return -1;
	}
	void Status (const std::string &t, bool error = false)
	{
		Hangar &h = H();
		h.status = t, h.statusError = error, h.statusT = 0;
		if (error) LOGOUT_WARN ("Creator: %s", t.c_str());
		else LOGOUT ("Creator: %s", t.c_str());
	}
	std::string DirOf (const std::string &path)
	{
		size_t k = path.find_last_of ('/');
		return k == std::string::npos ? std::string (".") : path.substr (0, k);
	}
	// a member's mesh as named from the ship's folder (beside its definition), else as it is (Meshes/)
	std::string MeshFromShip (const std::string &member, const std::string &mesh)
	{
		const Model &m = S().model;
		int p = m.PieceOf (member);
		if (p < 0) return mesh;
		Document *d = DocAt (IndexOf (m.pieces[p].cls));
		Document *ship = DocAt (0);
		if (!d || !ship) return mesh;
		std::error_code ec;
		std::string dir = DirOf (d->path);
		if (!fs::exists (dir + "/" + mesh + ".msh", ec)) return mesh;
		std::string rel = fs::path (dir).lexically_relative (DirOf (ship->path)).generic_string ();
		return rel.empty () || rel == "." ? mesh : rel + "/" + mesh;
	}
	// a piece's mesh as GenericVessel names it (beside the definition, then Meshes/)
	std::string MeshName (const std::string &defPath, const std::string &mesh)
	{
		std::error_code ec;
		std::string dir = DirOf (defPath);
		if (fs::exists (dir + "/" + mesh + ".msh", ec)) return "../" + dir + "/" + mesh;
		return mesh;
	}
	Vessel *VesselByName (const std::string &n)
	{
		OBJHANDLE h = oapiGetVesselByName ((char*)n.c_str());
		return h ? (Vessel*)h : nullptr;
	}
	std::string Hex (size_t v) { char b[32]; snprintf (b, sizeof(b), "%016zx", v); return b; }
	std::string ConfigPath () { return "Config/Creator/Creator.cfg"; }
}

// =======================================================================
// The rail's state

Bench GetBench () { return S().bench; }
void SetBench (Bench b)
{
	State &s = S();
	if (InFrame () && ((b == STAGES && s.active != 0) || !s.asked.empty ())) { s.asked.push_back ({ true, b, "" }); return; } // [impl17] (it swaps the documents: at the frame's end)
	if (b == STAGES && s.active != 0) ActivateShip (); // (the stages are the ship's)
	s.bench = b;
}

bool Full ()
{
	State &s = S();
	if (s.full < 0) {
		s.full = 0;
		std::ifstream in (ConfigPath ());
		std::string k, v;
		while (in >> k >> v) if (k == "Level") s.full = v == "Full" ? 1 : 0;
	}
	return s.full == 1;
}

void SetFull (bool full)
{
	State &s = S();
	s.full = full ? 1 : 0;
	std::error_code ec;
	fs::create_directories ("Config/Creator", ec);
	std::ofstream o (ConfigPath ());
	o << "Level " << (full ? "Full" : "Guided") << "\n";
}

// =======================================================================
// The documents

void Open ()
{
	State &s = S();
	Hangar &h = H();
	s.entries.clear ();
	s.active = 0;
	s.mode = State::HELD, s.testing = false, s.backPending = false, s.fromValid = false;
	Entry ship;
	ship.cls = h.cls, ship.loaded = true;
	s.entries.push_back (std::move (ship));
	vdef::stack::Stack st;
	std::vector<vdef::stack::Step> steps;
	vdef::stack::Read (h.doc.def, st, steps, nullptr);
	for (const auto &mb : st.members) {
		if (IndexOf (mb.cls) >= 0) continue;
		Entry e;
		e.cls = mb.cls;
		std::string path = generic_vessel::DefPath (mb.cls.c_str()), err;
		if (!path.empty () && e.doc.Load (path, err)) {
			e.loaded = true;
			e.doc.readOnly = h.doc.readOnly;
		} else LOGOUT_WARN ("Creator: member class %s: %s", mb.cls.c_str(), path.empty () ? "no definition" : err.c_str());
		s.entries.push_back (std::move (e));
	}
	s.bench = st.members.empty () && steps.empty () ? SYSTEMS : STAGES;
	Changed ();
	LogTree ("opened");
}

bool Staged () { return S().model.Staged (); }
const Model &M () { return S().model; }

void Changed ()
{
	State &s = S();
	Hangar &h = H();
	if (InFrame ()) { h.changedPending = true; return; } // [impl17] (the panels hold the model: remade at the frame's end, with the checks)
	if (s.entries.empty ()) return;
	Document *ship = DocAt (0);
	if (!ship) return;
	std::map<std::string, const vdef::VesselDef*> mem;
	vdef::stack::Stack st;
	std::vector<vdef::stack::Step> steps;
	vdef::stack::Read (ship->def, st, steps, nullptr);
	for (const auto &mb : st.members)
		if (Document *d = DocAt (IndexOf (mb.cls))) mem[mb.id] = &d->def;
	s.model = Build (ship->def, mem);
	// (an edit ends a test: back to the held preview)
	if (s.mode == State::REAL) { s.mode = State::HELD; s.testing = false; s.backPending = true; s.status.clear (); }
	// the stages' checks with the others
	for (const StageCheck &c : Checks (s.model)) {
		Check k;
		k.level = c.level == 0 ? Check::ERROR : c.level == 1 ? Check::WARNING : Check::TIP;
		k.text = c.text, k.path = c.path, k.fix = c.fix; // ([impl16] fix)
		h.checks.push_back (k);
	}
	std::stable_sort (h.checks.begin (), h.checks.end (), [](const Check &a, const Check &b) { return a.level < b.level; });
}

void Activate (const std::string &cls, bool now)
{
	State &s = S();
	if (now) s.asked.clear (); // [impl17] (what was asked before it in the frame: superseded)
	int i = cls.empty () ? 0 : IndexOf (cls);
	if (i < 0 || i == s.active || !s.entries[i].loaded) return;
	if (InFrame () && !now) { s.asked.push_back ({ false, s.bench, cls }); return; } // [impl17] (the panels hold references into H().doc: swapped at the frame's end)
	Hangar &h = H();
	std::swap (h.doc, s.entries[s.active].doc);
	std::swap (h.doc, s.entries[i].doc);
	s.active = i;
	h.sel = Selection ();
	if (i != 0 && s.bench == STAGES) s.bench = SYSTEMS;
	creator::Changed (); // (checks, figures; respawned as the member alone, or the ship)
}

void ActivateShip (bool now) { Activate ("", now); }

void AfterPanels ()
{
	State &s = S();
	if (InFrame ()) return;
	std::vector<State::Ask> asked;
	asked.swap (s.asked);
	for (const State::Ask &a : asked)
		if (a.bench) SetBench (a.b);
		else Activate (a.cls);
}

std::vector<Document*> Docs ()
{
	State &s = S();
	std::vector<Document*> out;
	if (s.entries.empty ()) { out.push_back (&H().doc); return out; }
	for (size_t i = 0; i < s.entries.size (); i++)
		if (Document *d = DocAt ((int)i)) out.push_back (d);
	return out;
}

const std::string &Active ()
{
	static const std::string none;
	State &s = S();
	return s.active == 0 || s.active >= (int)s.entries.size () ? none : s.entries[s.active].cls;
}

bool Dirty ()
{
	State &s = S();
	for (size_t i = 0; i < s.entries.size (); i++)
		if (Document *d = DocAt ((int)i)) if (d->Dirty () && !d->readOnly) return true;
	return H().doc.Dirty () && !H().doc.readOnly;
}

bool SaveOthers ()
{
	State &s = S();
	for (size_t i = 0; i < s.entries.size (); i++) {
		if ((int)i == s.active) continue;
		Document *d = DocAt ((int)i);
		if (!d || !d->Dirty () || d->readOnly) continue;
		std::string err;
		if (!d->SaveChecked (err)) { Status (err, true); H().openChecks = true; return false; } // [B1]
		generic_vessel::SetDefOverride (d->path, "");
		LOGOUT ("Creator: saved %s", d->path.c_str());
	}
	LogTree ("saved");
	return true;
}

bool SaveStack (bool forceActive)
{
	State &s = S();
	Hangar &h = H();
	std::vector<std::pair<std::string, Document *>> docs;
	bool staged = s.entries.size () > 1;
	docs.push_back ({ staged && s.active >= 0 && s.active < (int)s.entries.size () ? s.entries[s.active].cls : std::string (), &h.doc });
	for (size_t i = 0; i < s.entries.size (); i++) {
		if ((int)i == s.active) continue;
		if (Document *d = DocAt ((int)i)) docs.push_back ({ s.entries[i].cls, d });
	}
	std::vector<bool> was;
	for (const auto &x : docs) was.push_back (x.second->Dirty () || (forceActive && x.second == &h.doc));
	std::string err;
	if (!SaveAll (docs, err, forceActive)) { Status (err, true); h.openChecks = true; return false; }
	for (size_t i = 0; i < docs.size (); i++) {
		if (!was[i]) continue;
		generic_vessel::SetDefOverride (docs[i].second->path, "");
		if (i > 0) LOGOUT ("Creator: saved %s", docs[i].second->path.c_str());
	}
	LogTree ("saved");
	return true;
}

Document *DocOf (const std::string &cls) { return DocAt (cls.empty () ? 0 : IndexOf (cls)); }

// =======================================================================
// What the hangar holds

void SetOverrides ()
{
	State &s = S();
	Hangar &h = H();
	if (build::Empty ()) { // [build] (a ship with no part yet: an invisible stand-in is held)
		vdef::VesselDef def = build::StandIn ();
		generic_vessel::SetDefOverride (h.doc.path, vdef::Write (def));
		s.spawnDef = def;
		s.spawnPreview = false;
		return;
	}
	if (s.entries.empty ()) { // (not opened through Open: v1's rule)
		generic_vessel::SetDefOverride (h.doc.path, h.doc.Dirty () ? h.doc.Text () : std::string ());
		s.spawnDef = h.doc.def;
		s.spawnPreview = false;
		return;
	}
	for (size_t i = 0; i < s.entries.size (); i++)
		if (Document *d = DocAt ((int)i)) generic_vessel::SetDefOverride (d->path, d->Dirty () ? d->Text () : std::string ());
	s.spawnPreview = false;
	s.spawnDef = h.doc.def;
	if (s.mode == State::REAL) return; // (the real stack: as written)
	vdef::VesselDef def;
	bool changed = false;
	if (s.active == 0 && (s.model.Staged () || !s.model.steps.empty ())) {
		def = Preview (s.model, MeshFromShip, h.env == PAD);
		std::vector<vdef::Finding> f;
		vdef::Validate (def, f);
		if (vdef::HasErrors (f)) {
			for (const auto &x : f) if (x.level == vdef::Finding::ERROR) { LOGOUT_WARN ("Creator: the stack's preview: %s", vdef::ToString (x).c_str()); break; }
			def = h.doc.def; // (the ship alone, without its stack: nothing is made)
			def.extra.erase ("stack");
			def.extra.erase ("sequence");
		}
		changed = s.spawnPreview = true;
	} else if (h.env == PAD) {
		def = h.doc.def;
		AddStandAttachment (def);
		changed = true;
	}
	if (!changed) return;
	generic_vessel::SetDefOverride (h.doc.path, vdef::Write (def));
	s.spawnDef = def;
	if (s.spawnPreview) s.previewCg = vdef::ComputeMassProps (def, AutoInertia ()).cg;
}

void ClearOverrides ()
{
	State &s = S();
	for (size_t i = 0; i < s.entries.size (); i++)
		if (Document *d = DocAt ((int)i)) generic_vessel::SetDefOverride (d->path, "");
	generic_vessel::SetDefOverride (H().doc.path, "");
}

void FlightOverrides ()
{
	State &s = S();
	Hangar &h = H();
	for (size_t i = 0; i < s.entries.size (); i++)
		if (Document *d = DocAt ((int)i)) generic_vessel::SetDefOverride (d->path, d->Dirty () ? d->Text () : std::string ());
	generic_vessel::SetDefOverride (h.doc.path, h.doc.Dirty () ? h.doc.Text () : std::string ());
}

std::string SpawnClass ()
{
	State &s = S();
	if (s.active > 0 && s.active < (int)s.entries.size ()) return s.entries[s.active].cls;
	return H().cls;
}

const vdef::VesselDef &SpawnDef () { return S().spawnDef; }

bool CardIsStack ()
{
	State &s = S();
	return s.active == 0 && s.model.Staged () && s.mode == State::HELD;
}

const Figures &CardFigures (const Figures &own)
{
	State &s = S();
	if (!CardIsStack ()) return own;
	// the whole stack on the pad: its mass, its delta-v (vacuum) and its TWR at lift-off (the burn on paper)
	static Figures f;
	f = own;
	const Model &m = s.model;
	f.dry = f.fuel = 0;
	for (const auto &p : m.pieces) if (p.placed && p.def) f.dry += p.dry, f.fuel += p.fuel;
	f.full = m.burn.padMass > 0 ? m.burn.padMass : f.dry + f.fuel;
	f.dv = m.burn.dvVac;
	f.hasMain = !m.burn.phases.empty ();
	f.twrMain = m.burn.twrLiftoff;
	return f;
}

bool SpawnCg (Vec3 &cg)
{
	State &s = S();
	if (!s.spawnPreview || s.mode == State::REAL) return false;
	cg = s.previewCg;
	return true;
}

namespace {
	// each piece's box from its parts' meshes (design frame of the ship)
	const std::vector<std::pair<Vec3, Vec3>> &Boxes ()
	{
		State &s = S();
		const Model &m = s.model;
		std::string key = Describe (m);
		for (const auto &p : m.pieces) if (p.def) for (const auto &q : p.def->parts) key += q.mesh + ";";
		if (key == s.boxKey) return s.boxes;
		s.boxKey = key;
		s.boxes.assign (m.pieces.size (), { Vec3{ 1e30, 1e30, 1e30 }, Vec3{ -1e30, -1e30, -1e30 } });
		static std::map<std::string, std::pair<Vec3, Vec3>> meshBox;
		for (size_t i = 0; i < m.pieces.size (); i++) {
			const Piece &P = m.pieces[i];
			Document *doc = DocAt (IndexOf (P.cls));
			if (!P.def || !P.placed || !doc) continue;
			vdef::VesselDef r = vdef::Resolved (*P.def);
			auto grow = [&](const Vec3 &q) {
				Vec3 g = P.T.Apply (q);
				for (int k = 0; k < 3; k++) {
					s.boxes[i].first[k] = std::min (s.boxes[i].first[k], g[k]);
					s.boxes[i].second[k] = std::max (s.boxes[i].second[k], g[k]);
				}
			};
			for (const auto &p : r.parts) {
				const vdef::Part &d = vdef::DataOf (r, p);
				if (d.mesh.empty ()) continue;
				std::string name = MeshName (doc->path, d.mesh);
				auto it = meshBox.find (name);
				if (it == meshBox.end ()) {
					std::pair<Vec3, Vec3> b{ Vec3{ 1e30, 1e30, 1e30 }, Vec3{ -1e30, -1e30, -1e30 } };
					std::error_code ec;
					if (fs::exists (g_pOrbiter->MeshPath (name.c_str()), ec))
						if (const Mesh *mesh = g_pOrbiter->LoadMeshGlobal (name.c_str()))
							for (DWORD gi = 0; gi < mesh->nGroup (); gi++) {
								const GroupSpec *gs = const_cast<Mesh*>(mesh)->GetGroup (gi);
								if (!gs || (gs->UsrFlag & collision::GRP_HIDDEN)) continue;
								for (DWORD k = 0; k < gs->nVtx; k++) {
									const NTVERTEX &v = gs->Vtx[k];
									double c[3] = { v.x, v.y, v.z };
									for (int a = 0; a < 3; a++) b.first[a] = std::min (b.first[a], c[a]), b.second[a] = std::max (b.second[a], c[a]);
								}
							}
					it = meshBox.emplace (name, b).first;
				}
				const auto &b = it->second;
				if (b.first[0] > b.second[0]) continue;
				vdef::Placement pl = vdef::PlacementOf (r, p);
				for (int c = 0; c < 8; c++)
					grow (pl.Apply (Vec3{ c & 1 ? b.second[0] : b.first[0], c & 2 ? b.second[1] : b.first[1], c & 4 ? b.second[2] : b.first[2] }));
			}
			if (s.boxes[i].first[0] > s.boxes[i].second[0]) { // (no mesh: a ball of its size)
				double r0 = P.def->size ? *P.def->size : 2.0;
				grow (Vec3{ -r0, -r0, -r0 }), grow (Vec3{ r0, r0, r0 });
			}
		}
		return s.boxes;
	}
}

bool PieceBox (int piece, Vec3 &lo, Vec3 &hi)
{
	const auto &b = Boxes ();
	if (piece < 0 || piece >= (int)b.size () || b[piece].first[0] > b[piece].second[0]) return false;
	lo = b[piece].first, hi = b[piece].second;
	return true;
}

bool ViewBox (Vector &lo, Vector &hi)
{
	State &s = S();
	if (!s.spawnPreview || s.mode == State::REAL) return false;
	const auto &b = Boxes ();
	lo = Vector (1e30, 1e30, 1e30), hi = Vector (-1e30, -1e30, -1e30);
	bool any = false;
	for (const auto &x : b) {
		if (x.first[0] > x.second[0]) continue;
		lo.x = std::min (lo.x, x.first[0]), lo.y = std::min (lo.y, x.first[1]), lo.z = std::min (lo.z, x.first[2]);
		hi.x = std::max (hi.x, x.second[0]), hi.y = std::max (hi.y, x.second[1]), hi.z = std::max (hi.z, x.second[2]);
		any = true;
	}
	// (framed a little low: the sequence strip covers the view's foot; on the pad the stand under it too)
	if (any) lo.z -= 0.2 * (hi.z - lo.z) + (H().env == PAD ? 7.0 : 0.0);
	return any;
}

bool BeforeSpawn (OBJHANDLE old, VESSELSTATUS2 &vs)
{
	State &s = S();
	// the old ship's stack members (a test's real stack): deleted with it
	if (old && g_psys) {
		std::string pre = std::string (((Vessel*)old)->Name ()) + "-";
		for (DWORD i = 0; i < g_psys->nVessel (); i++) {
			Vessel *v = g_psys->GetVessel (i);
			if (v != (Vessel*)old && !strncmp (v->Name (), pre.c_str(), pre.size ())) oapiDeleteVessel ((OBJHANDLE)v);
		}
	}
	if (!s.backPending) return false;
	s.backPending = false;
	// the pieces the test jettisoned
	if (g_psys) while (g_psys->nDebris () > s.debris0) g_psys->DelDebris (g_psys->GetDebris (g_psys->nDebris () - 1));
	if (!s.fromValid) return false;
	vs = s.from;
	vs.flag = 0;
	vs.nfuel = vs.nthruster = vs.ndockinfo = 0;
	vs.fuel = nullptr, vs.thruster = nullptr, vs.dockinfo = nullptr;
	return true;
}

namespace {
	void AttachToStand (OBJHANDLE ship)
	{
		Vessel *st = VesselByName (STAND_NAME);
		if (!st || !ship) return;
		VESSEL *sv = st->GetModuleInterface (), *cv = ((Vessel*)ship)->GetModuleInterface ();
		if (sv->AttachmentCount (false) == 0) return;
		ATTACHMENTHANDLE pa = sv->GetAttachmentHandle (false, 0), ca = nullptr;
		for (DWORD i = 0; i < cv->AttachmentCount (true); i++) {
			ATTACHMENTHANDLE a = cv->GetAttachmentHandle (true, i);
			const char *id = cv->GetAttachmentId (a);
			if (id && !strcmp (id, "STAND")) ca = a;
		}
		if (!ca) { LOGOUT_WARN ("Creator: the ship has no stand attachment"); return; }
		if (sv->GetAttachmentStatus (pa)) sv->DetachChild (pa); // [build] (the ship it held before a respawn: let go first, or deleting it breaks the new one's hold)
		if (!sv->AttachChild (ship, pa, ca)) LOGOUT_WARN ("Creator: the stand could not take the ship");
		else LOGOUT ("Creator: the ship stands on the launch stand");
	}
}

void AfterSpawn (OBJHANDLE nv)
{
	State &s = S();
	Hangar &h = H();
	if (h.env == PAD && s.mode == State::HELD) AttachToStand (nv);
	if (s.mode == State::REAL && nv) if (VesselStack *st = ((Vessel*)nv)->StackRt ()) st->HoldAuto (true);
}

void ScenarioShips (std::ostream &o, const std::string &name, const char *orbitState, double lng, double lat, double hdg)
{
	Hangar &h = H();
	SetOverrides ();
	char buf[160];
	if (h.env == PAD) // (the stand, on pad 1; the ship is attached to it when the session starts)
		o << STAND_NAME << ":" << STAND_CLASS << "\n  STATUS Landed Earth\n  BASE Cape Canaveral:1\n  HEADING 0\nEND\n";
	o << name << ":" << SpawnClass () << "\n";
	if (h.env == ORBIT) o << "  STATUS Orbiting Earth\n" << orbitState;
	else if (h.env == PAD) o << "  STATUS Landed Earth\n  BASE Cape Canaveral:1\n  HEADING 0\n";
	else {
		snprintf (buf, sizeof(buf), "  STATUS Landed Earth\n  POS %.7f %.7f\n  HEADING %.2f\n", lng, lat, hdg);
		o << buf;
	}
	// (its tanks as the definition fills them; [catalogue] a definition's vessel now starts so without TANK lines too)
	for (const auto &t : SpawnDef ().tanks) {
		snprintf (buf, sizeof(buf), "  TANK %s %.3f\n", t.id.c_str(), t.initial);
		o << buf;
	}
	o << "END\n";
}

void SessionStarted ()
{
	State &s = S();
	Hangar &h = H();
	s.mode = State::HELD, s.testing = false, s.backPending = false, s.status.clear ();
	if (h.env == PAD) AttachToStand (h.ship);
}

bool OnStand ()
{
	return H().env == PAD && S().mode == State::HELD;
}

void MoveTo (Env env)
{
	Hangar &h = H();
	if (h.env == env) return;
	h.env = env;
	SaveStance (); // [impl13] (the next visit opens here too)
	h.outcome = Hangar::MOVE;
}

// =======================================================================
// Tests

bool CanTest (std::string &why)
{
	State &s = S();
	Hangar &h = H();
	if (s.model.steps.empty ()) { why = "The ship has no sequence yet"; return false; }
	if (h.env != ORBIT) { why = "Tests run in the orbit hangar, where the pieces really part and drift: move the hangar to orbit (top right)"; return false; }
	if (s.active != 0) { why = "Back to the ship first"; return false; }
	return true;
}

void StartTest (int step)
{
	State &s = S();
	Hangar &h = H();
	std::string why;
	if (!CanTest (why)) { Status (why, true); return; }
	Vessel *v = Ship ();
	if (!v) return;
	if (s.mode == State::HELD) {
		memset (&s.from, 0, sizeof(s.from));
		s.from.version = 2;
		v->GetModuleInterface ()->GetStatusEx (&s.from);
		s.fromValid = true;
		s.debris0 = g_psys ? g_psys->nDebris () : 0;
	} else s.backPending = false;
	s.mode = State::REAL;
	s.testing = true;
	s.single = step, s.next = 0, s.ran = false;
	s.burnPending = false, s.burnLeft = 0;
	s.testT = s.idle = 0;
	s.status = "The real stack: made and docked";
	h.respawn = true;
	h.fireT = 0;
	h.hold = Hangar::HELD;
	LOGOUT ("Creator: test: %s", step < 0 ? "the sequence" : ("step " + std::to_string (step + 1)).c_str());
}

void EndTest ()
{
	State &s = S();
	if (s.mode != State::REAL) return;
	s.mode = State::HELD;
	s.testing = false;
	s.backPending = true;
	s.status.clear ();
	H().respawn = true;
}

bool Testing () { return S().mode == State::REAL; }
float &TestThrottle () { return S().throttle; }
const std::string &TestStatus () { return S().status; }

void AfterFrame ()
{
	State &s = S();
	if (s.mode != State::REAL || !s.testing) return;
	Vessel *v = Ship ();
	if (!v) return;
	s.testT += td.SimDT;
	VesselStack *st = v->StackRt ();
	if (!st) { if (s.testT > 2) { s.status = "Nothing to run: the ship has no sequence"; s.testing = false; } return; }
	if (s.testT < 1.0) return; // (the stack made; a moment before the first step)
	auto label = [&](int i) {
		const auto &steps = s.model.steps;
		std::string l = i >= 0 && i < (int)steps.size () ? (steps[i].label.empty () ? steps[i].id : steps[i].label) : std::string ();
		return "Step " + std::to_string (i + 1) + " of " + std::to_string (st->Steps ()) + ": " + l;
	};
	auto apart = [&]() {
		int n = 0;
		std::string pre = std::string (v->Name ()) + "-";
		for (DWORD i = 0; i < g_psys->nVessel (); i++) {
			Vessel *x = g_psys->GetVessel (i);
			if (strncmp (x->Name (), pre.c_str(), pre.size ())) continue;
			if (!(x->SuperStruct () && x->SuperStruct () == v->SuperStruct ())) n++;
		}
		return n;
	};
	if (st->Running ()) { s.idle = 0; return; }
	// an ignition step: its engines at the set throttle for BURN_TIME, then shut down
	// (the stages lit follow the ship's throttle; pieces apart keep theirs: all cut)
	auto ignites = [&](int i) {
		if (i < 0 || i >= (int)s.model.steps.size ()) return false;
		for (const auto &e : s.model.steps[i].effects) if (e.op == "ignite") return true;
		return false;
	};
	if (s.burnPending) {
		s.burnPending = false;
		v->GetModuleInterface ()->SetThrusterGroupLevel (THGROUP_MAIN, s.throttle);
		s.burnLeft = BURN_TIME;
		LOGOUT ("Creator: test: a %.0f s burn at %.0f %% throttle", BURN_TIME, s.throttle * 100.0);
		return;
	}
	if (s.burnLeft > 0) {
		s.burnLeft -= td.SimDT;
		if (s.burnLeft > 0) return;
		std::string pre = std::string (v->Name ()) + "-";
		for (DWORD i = 0; i < g_psys->nVessel (); i++) {
			Vessel *x = g_psys->GetVessel (i);
			if (x != v && strncmp (x->Name (), pre.c_str(), pre.size ())) continue;
			VESSEL *xi = x->GetModuleInterface ();
			for (THGROUP_TYPE g : { THGROUP_MAIN, THGROUP_RETRO, THGROUP_HOVER }) xi->SetThrusterGroupLevel (g, 0.0);
		}
		LOGOUT ("Creator: test: the burn ends");
		s.idle = 0;
	}
	s.idle += td.SimDT;
	if (s.single >= 0) {
		if (!s.ran) {
			if (st->RunStep (s.single)) { s.status = label (s.single); s.burnPending = ignites (s.single) && s.throttle > 0; LOGOUT ("Creator: test: %s", s.status.c_str()); }
			s.ran = true, s.idle = 0;
		} else if (s.idle > 4.0) {
			s.testing = false;
			int n = apart ();
			s.status = label (s.single) + (n ? ": " + std::to_string (n) + (n > 1 ? " pieces have" : " piece has") + " left the ship" : std::string (": nothing left the ship"));
			LOGOUT ("Creator: test done: %s", s.status.c_str());
		}
		return;
	}
	if (s.next < st->Steps () && (s.next == 0 || s.idle > 2.5)) {
		if (st->RunStep (s.next)) { s.status = label (s.next); s.burnPending = ignites (s.next) && s.throttle > 0; LOGOUT ("Creator: test: %s", s.status.c_str()); }
		s.next++;
		s.idle = 0;
	} else if (s.next >= st->Steps () && s.idle > 3.0) {
		s.testing = false;
		int n = apart ();
		s.status = "The sequence ran: " + std::to_string (n + 1) + (n ? " vessels apart" : " vessel");
		LOGOUT ("Creator: test done: %s", s.status.c_str());
	}
}

void LogTree (const char *when)
{
	const Model &m = S().model;
	if (!m.Staged () && m.steps.empty ()) return;
	std::string d = Describe (m);
	LOGOUT ("Creator: stages tree %s %s (%d groups, %d pieces, %d steps)", when, Hex (std::hash<std::string> () (d)).c_str(),
		(int)m.groups.size (), (int)m.pieces.size (), (int)m.steps.size ());
}

} // namespace stages
} // namespace creator
