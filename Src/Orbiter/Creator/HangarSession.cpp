// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the hangar's session (Orbiter::RunCreator, RunHangar), the
// ship held in it and respawned after each edit, the drop test and the
// test fire, the ship's picture, the flights started from the hangar, and
// the mesh's geometry for picking and the overlays.
// =======================================================================

#include "Hangar.h"
#include "RefImages.h" // [refimg19]
#include "Stages.h" // [stages]
#include "KitSession.h" // [catalogue]
#include "Tech.h" // [r19]
#include "GuideModel.h" // [r19] (a spaceplane)
#include "PartsAero.h" // [guided] (Fix it: Balance it for me)
#include "Kit.h" // [guided]
#include "Build.h" // [build]
#include "CockpitUI.h" // [cockpit]
#include "FlightsUI.h" // [flights]
#include "Orbiter.h"
#include "Vessel.h"
#include "Psys.h"
#include "Camera.h"
#include "GraphicsAPI.h"
#include "DlgMgr.h"
#include "Mesh.h"
#include "CollisionHull.h"
#include "GenericVessel.h"
#include "GenericParts.h" // [m0] ("inertia": "auto" as the runtime's)
#include "Log.h"
#include "Hydro.h"
#include "TimeData.h"
#include "Util.h"
#include "FlightLog.h" // [flightlog]
#include "Pane.h" // [cockpit] (the MFDs a flight ends with)
#include "Mfd.h" // [cockpit]
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <sstream>

namespace fs = std::filesystem;

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;
extern Vessel *g_focusobj;
extern TimeData td;
extern Camera *g_camera;
extern Pane *g_pane; // [cockpit]

namespace creator {
void Reframe (const Vector &pivotWas, double distWas, double phiWas, double thtWas); // [impl18] (below); [camera19] the direction kept

namespace {
	// where the hangar stands: the KSC apron in the morning; or in orbit
	constexpr double HANGAR_MJD = 51981.6008401528;
	constexpr double HANGAR_LNG = -80.6756450, HANGAR_LAT = 28.5225700, HANGAR_HDG = 153.89;
	constexpr double ORBIT_MJD = 51982.5292925579;
	const char *ORBIT_STATE =
		"  RPOS 3626158.96 4307928.18 -3325004.36\n"
		"  RVEL 6623.108 -3432.497 2656.884\n"
		"  AROT -52.67 -56.93 90.32\n";
	// the 3/4 view (Locked camera: angles in the ship's frame) [deg]
	constexpr double VIEW_PHI = 165.0, VIEW_THT = 30.0;
	constexpr double UPRIGHT_DIST = 1.35, UPRIGHT_THT = 12.0; // [m0] (the upright view: further off, lower)
	constexpr double DROP_HEIGHT = 1.0;  // [m] the drop test lets go this far above where it stood
	constexpr double DROP_MAX = 15.0;    // [s] the drop test gives up after this
	constexpr double FIRE_TIME = 3.0;    // [s] a test fire
	// (a free state set at the ground's height meets Orbiter's ground handling,
	// which sets it on the bare terrain - under a base's flattened ground: a
	// little above, it is free)
	constexpr double FIRE_LIFT = 0.5;    // [m] a test fire holds the ship this far above where it stood
	constexpr double RESET_LIFT = 0.2;   // [m] and back where it stood, from this far above

	std::unique_ptr<HangarDlg> &Dlg () { static std::unique_ptr<HangarDlg> d; return d; }
	std::string &Last () { static std::string s; return s; }

	Vector V (const Vec3 &a) { return Vector (a[0], a[1], a[2]); }

	std::string ShipName () { return "HANGAR-" + std::to_string (H().serial); }

	// Where the ship stands, in its planet's turning frame: a free state made
	// from it at any time is the ship at rest on that spot now. (Setting a
	// landed state again puts the ship on the bare terrain's elevation,
	// under a base's flattened ground; and a free state kept from earlier is
	// elsewhere: the Earth turns.)
	struct Anchor {
		Body *body = nullptr;
		Vector p, v;      // position, velocity relative to the body, in its frame
		Matrix R;         // the ship's attitude in the body's frame
	} anchor;

	void CaptureAnchor (Vessel *ship)
	{
		VESSEL *vi = ship->GetModuleInterface ();
		anchor.body = (Body*)vi->GetSurfaceRef ();
		if (!anchor.body) return;
		const Matrix &Rb = anchor.body->GRot ();
		anchor.p = tmul (Rb, ship->GPos () - anchor.body->GPos ());
		anchor.v = tmul (Rb, ship->GVel () - anchor.body->GVel ());
		anchor.R = transp (Rb) * ship->GRot ();
	}

	bool AnchoredState (VESSELSTATUS2 &s, double up = 0)
	{
		if (!anchor.body) return false;
		memset (&s, 0, sizeof(s));
		s.version = 2;
		s.rbody = (OBJHANDLE)anchor.body;
		const Matrix &Rb = anchor.body->GRot ();
		Vector p = mul (Rb, anchor.p), v = mul (Rb, anchor.v);
		p += p.unit () * up;
		s.rpos = _V(p.x, p.y, p.z);
		s.rvel = _V(v.x, v.y, v.z);
		EulerAngles (Rb * anchor.R, s.arot);
		s.status = 0;
		return true;
	}

	void Status (const std::string &s, bool error = false)
	{
		Hangar &h = H();
		h.status = s, h.statusError = error, h.statusT = 0;
		if (error) LOGOUT_WARN ("Creator: %s", s.c_str());
		else LOGOUT ("Creator: %s", s.c_str());
	}

	// ---- the ship's geometry (design frame), made again when its meshes change ----
	struct Geometry {
		std::string key;
		std::vector<Vector> tri;                       // triangles, three points each
		std::vector<std::pair<std::string, size_t>> from; // [gizmo19] each part's first point in tri (in order)
		std::vector<collision::Hull> hulls;
		std::vector<std::pair<Vector, Vector>> creases;
	};
	Geometry &Geo ()
	{
		static Geometry g;
		const vdef::VesselDef &def = H().doc.def;
		std::string key;
		for (const auto &p : def.parts)
			key += p.mesh + "@" + std::to_string (p.pos[0]) + "," + std::to_string (p.pos[1]) + "," + std::to_string (p.pos[2])
				+ "/" + std::to_string (p.rot[0]) + "," + std::to_string (p.rot[1]) + "," + std::to_string (p.rot[2]) + "/" + std::to_string (p.scale) + p.mirrorOf +  + ";";
		if (key == g.key) return g;
		g = Geometry ();
		g.key = key;
		std::string dir = H().doc.Dir ();
		for (const auto &p : def.parts) {
			if (p.mesh.empty()) continue;
			std::string name;
			std::error_code ec;
			if (fs::exists (dir + "/" + p.mesh + ".msh", ec)) name = "../" + dir + "/" + p.mesh; // (as GenericVessel names it)
			else name = p.mesh;
			if (!fs::exists (g_pOrbiter->MeshPath (name.c_str()), ec)) continue;
			const Mesh *mesh = g_pOrbiter->LoadMeshGlobal (name.c_str());
			if (!mesh) continue;
			g.from.push_back ({ p.id, g.tri.size () }); // [gizmo19]
			// (the part's placement: offset, and rotation and scale [parts])
			vdef::Placement pl = vdef::PlacementOf (def, p);
			bool plain = pl.lin == vdef::Mat3{ 1, 0, 0, 0, 1, 0, 0, 0, 1 };
			auto at = [&](double x, double y, double z) { Vec3 q = pl.Apply (Vec3{ x, y, z }); return Vector (q[0], q[1], q[2]); };
			for (DWORD gi = 0; gi < mesh->nGroup(); gi++) {
				const GroupSpec *gs = const_cast<Mesh*>(mesh)->GetGroup (gi);
				if (!gs || (gs->UsrFlag & collision::GRP_HIDDEN)) continue;
				for (DWORD k = 0; k + 2 < gs->nIdx; k += 3)
					for (int j = 0; j < 3; j++) {
						const NTVERTEX &v = gs->Vtx[gs->Idx[k + j]];
						g.tri.push_back (at (v.x, v.y, v.z));
					}
			}
			for (const collision::Hull &hh : collision::MeshHulls (name, *mesh)) {
				if (plain) { g.hulls.push_back (collision::Offset (hh, V(p.pos))); continue; }
				std::vector<Vector> pts;
				for (const Vector &q : hh.v) pts.push_back (at (q.x, q.y, q.z));
				g.hulls.push_back (collision::MakeHull (pts));
			}
		}
		// (the hulls' creases: edges between faces at an angle; the rest is noise)
		for (const collision::Hull &hh : g.hulls) {
			std::map<std::pair<int, int>, Vector> seen;
			for (const convex::Face &fc : hh.f)
				for (size_t i = 0; i < fc.idx.size(); i++) {
					int a = fc.idx[i], b = fc.idx[(i + 1) % fc.idx.size()];
					std::pair<int, int> k (std::min (a, b), std::max (a, b));
					auto it = seen.find (k);
					if (it == seen.end ()) seen[k] = fc.n;
					else if (dotp (it->second, fc.n) < std::cos (25.0 * RAD)) g.creases.push_back ({ hh.v[a], hh.v[b] });
				}
		}
		return g;
	}

	double ViewTht () { return (CameraUpright () ? UPRIGHT_THT : VIEW_THT) * RAD; } // [m0]

	// the camera at the ship (Locked: angles in its frame; [m0] Upright:
	// Free, up the local vertical, angles about it)
	void SetView (double rd, double phi, double tht)
	{
		Vessel *v = Ship ();
		if (!v) return;
		oapiCameraAttach ((OBJHANDLE)v, 0);
		CameraMode_Track m;
		m.SetTrackMode (CameraUpright () ? CameraMode_Track::TM_FREE : CameraMode_Track::TM_LOCKED);
		m.SetPosition (rd, phi, tht);
		oapiSetCameraMode (m);
	}

	// the hangar's scenario (a session of its own; not saved)
	std::string HangarScenario ()
	{
		Hangar &h = H();
		std::error_code ec;
		fs::create_directories ("Config/Creator", ec);
		std::string path = fs::absolute ("Config/Creator/Hangar.scn", ec).string ();
		std::ofstream o (path);
		std::string name = ShipName ();
		o << "; Creator mode's hangar (Src/Orbiter/Creator): written each time it opens\n"
		  << "BEGIN_ENVIRONMENT\n  System Sol\n  Date MJD " << std::to_string (h.env == ORBIT ? ORBIT_MJD : HANGAR_MJD) << "\nEND_ENVIRONMENT\n\n"
		  << "BEGIN_FOCUS\n  Ship " << name << "\nEND_FOCUS\n\n"
		  << "BEGIN_CAMERA\n  TARGET " << name << "\n  MODE Extern\n  POS 2.60 " << VIEW_PHI << " " << VIEW_THT
		  << "\n  TRACKMODE TargetRelative\n  FOV 40.00\nEND_CAMERA\n\n"
		  << "BEGIN_SHIPS\n";
		// [stages] the ship (the stack's preview, or the member edited), its tanks; on the pad its stand
		stages::ScenarioShips (o, name, ORBIT_STATE, HANGAR_LNG, HANGAR_LAT, HANGAR_HDG);
		o << "END_SHIPS\n";
		return o.good () ? path : std::string ();
	}

	// the ship's tank lines, all at a fuel fraction
	std::string TankLines (const vdef::VesselDef &def, double fuel)
	{
		std::string s;
		char buf[128];
		for (const auto &t : def.tanks) {
			snprintf (buf, sizeof(buf), "  TANK %s %.3f\n", t.id.c_str(), fuel);
			s += buf;
		}
		return s;
	}
}

Hangar &H ()
{
	static Hangar h;
	return h;
}

const std::string &LastClass () { return Last (); }

namespace { bool inFlight = false; } // (a flight from the hangar is running)

bool FlightFromHangar ()
{
	return inFlight && H().backToHangar;
}

const std::string &ShipsDir ()
{
	static const std::string d = [] {
		const char *e = getenv ("ORBITER_CREATOR_DIR");
		std::string s = e && *e ? e : "Vessels";
		while (!s.empty() && s.back() == '/') s.pop_back ();
		return s;
	}();
	return d;
}

void RequestHangar (const std::string &cls, Env env)
{
	Hangar &h = H();
	h.cls = cls, h.env = env, h.requested = true, h.envRemembered = false;
}

void RequestHangar (const std::string &cls)
{
	RequestHangar (cls, GROUND);
	H().envRemembered = true;
}

namespace {
	const char *const STANCE_NAMES[3] = { "ground", "orbit", "pad" }; // (as Env)
	std::string StanceFile () { return (std::filesystem::path (H().doc.Dir ()) / "hangar.cfg").string (); }
}

void SaveStance ()
{
	Hangar &h = H();
	if (h.doc.readOnly || h.doc.Dir ().empty ()) return; // (the stock examples' folders are left alone)
	std::ofstream o (StanceFile (), std::ios::trunc);
	o << "Stance " << STANCE_NAMES[h.env] << "\n";
}

static void ReadStance ()
{
	Hangar &h = H();
	std::ifstream in (StanceFile ());
	std::string key, val;
	while (in >> key >> val)
		if (key == "Stance") for (int i = 0; i < 3; i++) if (val == STANCE_NAMES[i]) h.env = (Env)i;
}

bool Requested ()
{
	static bool envChecked = false;
	if (!envChecked) { // (tests: ORBITER_CREATOR_HANGAR=<Class>[:orbit], at start)
		envChecked = true;
		if (const char *e = getenv ("ORBITER_CREATOR_HANGAR")) {
			std::string s (e);
			if (!s.empty()) {
				size_t k = s.find (':');
				RequestHangar (s.substr (0, k), k != std::string::npos && s.substr (k + 1) == "orbit" ? ORBIT
					: k != std::string::npos && s.substr (k + 1) == "pad" ? PAD : GROUND); // [stages] (:pad)
			}
		}
	}
	return H().requested;
}

Vessel *Ship ()
{
	Hangar &h = H();
	if (!h.ship || !g_psys) return nullptr;
	for (DWORD i = 0; i < g_psys->nVessel(); i++)
		if ((OBJHANDLE)g_psys->GetVessel (i) == h.ship) return g_psys->GetVessel (i);
	h.ship = nullptr;
	return nullptr;
}

vdef::AutoInertia AutoInertia ()
{
	// [m0] the parts' solids as the runtime finds them (GenericVessel: the
	// mesh beside the definition, else in Meshes/; GenericParts::PartInertia),
	// each mesh's once
	return [](const vdef::Part &p, Vec3 &c, vdef::Mat3 &I) {
		struct Solid { bool ok; Vec3 c; vdef::Mat3 I; };
		static std::map<std::string, Solid> cache;
		std::string name;
		if (!p.mesh.empty()) {
			std::error_code ec;
			std::string dir = H().doc.Dir ();
			if (fs::exists (dir + "/" + p.mesh + ".msh", ec)) name = "../" + dir + "/" + p.mesh;
			else if (fs::exists (g_pOrbiter->MeshPath (p.mesh.c_str()), ec)) name = p.mesh;
		}
		if (p.collision == "hulls" || name.empty()) return generic_parts::PartInertia (p, name, c, I); // (given hulls: cheap)
		auto it = cache.find (name);
		if (it == cache.end()) {
			Solid s{};
			s.ok = generic_parts::PartInertia (p, name, s.c, s.I);
			it = cache.emplace (name, s).first;
		}
		c = it->second.c, I = it->second.I;
		return it->second.ok;
	};
}

Vec3 Cg ()
{
	// [m0] with the "inertia": "auto" parts' solids, as the runtime's CG (the
	// vessel frame's origin): the marks sit where the ship's elements are
	Vec3 c;
	if (stages::SpawnCg (c)) return c; // [stages] (the stack's preview held: its CG)
	return vdef::ComputeMassProps (H().doc.def, AutoInertia ()).cg;
}

bool CameraUpright ()
{
	Hangar &h = H();
	if (h.camUpright >= 0) return h.camUpright != 0;
	// (by itself: on the ground, a ship standing on its tail - its z axis
	// near the local vertical - is seen upright; else in its own axes)
	// (decided once a session, so a drop test that tips it does not turn the view)
	if (h.env == ORBIT) return (h.camUpright = 0) != 0; // [stages] (the pad too)
	Vessel *v = Ship ();
	if (!v || !v->ProxyBody ()) return false;
	Vector up = (v->GPos () - v->ProxyBody ()->GPos ()).unit ();
	h.camUpright = std::fabs (dotp (mul (v->GRot (), Vector (0, 0, 1)), up)) > 0.7 ? 1 : 0;
	return h.camUpright != 0;
}

void SetCameraUpright (bool upright)
{
	Hangar &h = H();
	h.camUpright = upright ? 1 : 0;
	FrameShip ();
	h.keepInView = 3; // [camera19]
}

void PanView (const Vector &d)
{
	if (g_camera) g_camera->SetPivot (g_camera->Pivot () + d);
}

// [impl16] the checks for engines that have nothing they can burn (grouped by what they need and
// what the tanks hold), in the player's words
namespace {
	std::string FuelWords (const std::string &k)
	{
		if (k == "fusion") return "fusion fuel";
		if (k == "solid") return "solid fuel";
		return k;
	}
	std::vector<Check> UnfedChecks (const vdef::VesselDef &d, const std::vector<kit::Unfed> &un)
	{
		std::vector<Check> out;
		std::set<size_t> done;
		for (size_t i = 0; i < un.size (); i++) {
			if (done.count (i)) continue;
			std::vector<std::string> parts;
			for (size_t j = i; j < un.size (); j++)
				if (un[j].needs == un[i].needs && un[j].tankHolds == un[i].tankHolds && un[j].has == un[i].has) {
					done.insert (j);
					if (std::find (parts.begin (), parts.end (), un[j].part) == parts.end ()) parts.push_back (un[j].part);
				}
			const kit::Unfed &u = un[i];
			std::string who = parts.size () > 1 ? std::to_string (parts.size ()) + " engines have" : stages::PartName (d, u.part) + " has";
			std::string why;
			if (!u.tank.empty () && !u.tankHolds.empty ())
				why = "it burns " + FuelWords (u.needs) + ", but its tank (" + u.tank + ") holds " + FuelWords (u.tankHolds);
			else if (u.has.empty ()) why = "it burns " + FuelWords (u.needs) + ", and no tank feeds it";
			else {
				std::string h;
				for (size_t k = 0; k < u.has.size (); k++) h += (k ? (k + 1 == u.has.size () ? " and " : ", ") : "") + FuelWords (u.has[k]);
				why = "it burns " + FuelWords (u.needs) + ", the tanks hold " + h;
			}
			if (parts.size () > 1) { size_t k = why.find ("it burns"); if (k == 0) why.replace (0, 8, "they burn"); }
			Check c;
			c.level = Check::ERROR;
			c.text = who + " no propellant it can burn: " + why + ". Left out of the thrust and delta-v.";
			c.guided = c.text + " Set the tanks to " + FuelWords (u.needs) + " (Fix it), or use another engine.";
			c.path = "parts/" + u.part;
			c.fix = "feed-engines";
			out.push_back (c);
		}
		return out;
	}
}

void Changed ()
{
	Hangar &h = H();
	if (InFrame ()) { h.changedPending = true; return; } // [impl17] (the panels hold the checks and the stages' model: remade at the frame's end)
	h.changedPending = false;
	h.checks = RunChecks (h.doc.def, AutoInertia ());
	if (guide::Spaceplane (h.doc.def)) { // [r19] the guide's balance step: the margin the checks show (with the parts' solids)
		partsaero::Balance b = partsaero::Check (h.doc.def, AutoInertia ());
		h.balanced = b.valid && b.share >= partsaero::BALANCED ? 1 : 0;
	} else h.balanced = -1;
	for (const tech::Tip &t : tech::FutureOnReal (h.doc.def, kit::Installed ())) { // [r19] Future tech on a Real ship: a tip, not a warning
		Check c{ Check::TIP, t.text, "parts/" + t.part };
		c.guided = t.text;
		h.checks.push_back (c);
	}
	// [impl16] engines with nothing they can burn: an error, and left out of the thrust and delta-v
	std::vector<kit::Unfed> unfed = kit::UnfedEngines (h.doc.def, kit::Installed ());
	if (unfed.empty ()) h.fig = ComputeFigures (h.doc.def, AutoInertia ());
	else {
		vdef::VesselDef fd = h.doc.def;
		for (const kit::Unfed &u : unfed)
			for (auto &t : fd.thrusters) if (t.id == u.thruster) { t.tank.clear (); t.extra.erase ("feed"); }
		for (auto *g : { &fd.groups.main, &fd.groups.hover, &fd.groups.retro })
			g->erase (std::remove_if (g->begin (), g->end (), [&](const std::string &id) {
				for (const kit::Unfed &u : unfed) if (u.thruster == id) return true;
				return false; }), g->end ());
		h.fig = ComputeFigures (fd, AutoInertia ());
		for (Check &c : UnfedChecks (h.doc.def, unfed)) h.checks.insert (h.checks.begin (), c);
	}
	stages::Changed (); // [stages] (the stages' model, its checks)
	if (!Exists (h.doc.def, h.sel)) h.sel = Selection ();
	h.respawn = true;
}

void Edited ()
{
	build::BeforeCommit (); // [build] (a kit ship's edited fields tagged)
	if (H().doc.Commit ()) Changed ();
}

void Undo ()
{
	Hangar &h = H();
	if (InFrame ()) { h.undoPending++; return; } // [impl17] (undo replaces the definition: at the frame's end)
	if (h.doc.CanUndo ()) { h.doc.Undo (); Changed (); }
}

void Redo ()
{
	Hangar &h = H();
	if (InFrame ()) { h.undoPending--; return; }
	if (h.doc.CanRedo ()) { h.doc.Redo (); Changed (); }
}

// ---- [impl17] autosave: the drafts --------------------------------------------

namespace {
	void Autosave (bool on)
	{
		for (Document *d : stages::Docs ()) d->autosave = on && !d->readOnly;
	}

	// the offer's answer (asked in the panels: done after them)
	void AfterPanelsDraft ()
	{
		Hangar &h = H();
		if (!h.draftAnswer) return;
		int a = h.draftAnswer;
		h.draftAnswer = 0;
		h.draftOffer = false;
		if (a < 0) {
			DiscardDrafts ();
			Autosave (true);
			Status ("Unsaved changes discarded");
			return;
		}
		// the ship's draft first (its stack may name other members), then the members' own
		stages::ActivateShip (true); // (H().doc the ship's)
		std::string text, err;
		std::time_t when;
		int n = 0;
		if (h.doc.FindDraft (text, when)) {
			if (h.doc.Restore (text, err)) n++;
			else { Status (err, true); return; }
			stages::Open (); // (the members of the stack as restored)
		}
		for (Document *d : stages::Docs ())
			if (d != &h.doc && d->FindDraft (text, when)) {
				if (d->Restore (text, err)) n++;
				else LOGOUT_WARN ("Creator: %s: %s", d->path.c_str (), err.c_str ());
			}
		Autosave (true);
		Changed ();
		Status (n ? "Unsaved changes restored: Save keeps them" : "No unsaved changes to restore");
	}
}

void OpenDrafts ()
{
	Hangar &h = H();
	h.draftOffer = false, h.draftAnswer = 0, h.draftTime = 0;
	for (Document *d : stages::Docs ()) {
		std::string text;
		std::time_t when = 0;
		if (d->FindDraft (text, when)) {
			h.draftOffer = true;
			h.draftTime = std::max (h.draftTime, when);
		} else if (!d->readOnly) d->RemoveDraft (); // (none, or older than the file or the same: nothing to offer)
	}
	if (h.draftOffer) LOGOUT ("Creator: unsaved changes of %s found (autosaved): offered back", h.cls.c_str ());
	Autosave (!h.draftOffer);
}

void DiscardDrafts ()
{
	for (Document *d : stages::Docs ()) if (!d->readOnly) d->RemoveDraft ();
}

void AfterPanels ()
{
	Hangar &h = H();
	if (InFrame ()) return;
	for (; h.undoPending > 0; h.undoPending--) Undo ();
	for (; h.undoPending < 0; h.undoPending++) Redo ();
	stages::AfterPanels (); // [stages] (another definition in hand, the bench)
	if (h.changedPending) Changed ();
	AfterPanelsDraft (); // (the restore offer's answer)
}

// =======================================================================
// The session

void SessionStarted ()
{
	Hangar &h = H();
	flightlog::SessionStarted (); // [flightlog] (a hangar flight's recording begins)
	if (!h.inSession || !g_pOrbiter || !g_pOrbiter->DlgMgr ()) return;
	h.ship = g_focusobj ? (OBJHANDLE)g_focusobj : nullptr;
	h.heldValid = false;
	h.hold = Hangar::HELD;
	h.fireT = 0;
	Dlg ().reset (new HangarDlg ());
	g_pOrbiter->DlgMgr ()->AddEntry (Dlg ().get ());
	g_pOrbiter->DlgMgr ()->SetExclusive (Dlg ().get ());
	Dlg ()->SetFlyStart (DefaultFlyStart (h.doc.def)); // [r19] (a stack launch: the pad; a spaceplane: the runway; task 6.4 fix 1: again as the card opens)
	stages::SessionStarted (); // [stages] (on the pad: the stand takes the ship)
	h.camUpright = -1; // [m0] (chosen by itself until the user picks)
	FrameShip ();
}

namespace {
	// [r19] (task 6.6) the local vertical in the ship's frame (a unit vector; 0 0 0 with no body)
	Vector Up (Vessel *v)
	{
		if (!v || !v->ProxyBody ()) return Vector ();
		return tmul (v->GRot (), (v->GPos () - v->ProxyBody ()->GPos ()).unit ());
	}

	// after the step: the hold, the drop test, the test fire, the picture's frames
	void Step ()
	{
		Hangar &h = H();
		Vessel *v = Ship ();
		h.statusT += td.SysDT;
		if (!v) return;
	}

	// after the frame: a respawn asked for, the picture's next stage
	void AfterFrame ()
	{
		Hangar &h = H();
		// (the hold works here, after the frame, as the user interface's calls
		// do: in the step, between the update and its end, a landed ship's
		// and its planet's states are not of one time, and a state set there
		// lands it 230 m off)
		if (Vessel *v = Ship ()) {
			VESSEL *vi = v->GetModuleInterface ();
			// where it stands, once it stands - and again each step it stands
			// held (the ground under it may come later: a base's flattened
			// ground, finer elevation tiles)
			if (h.hold == Hangar::HELD && h.fireT <= 0 && (h.env == GROUND ? (vi->GetFlightStatus () & 1) != 0 : !h.heldValid)) {
				memset (&h.held, 0, sizeof(h.held));
				h.held.version = 2;
				vi->GetStatusEx (&h.held);
				CaptureAnchor (v);
				if (!h.heldValid) {
					// floating? (the waterline overlay)
					double y, th, ph;
					h.floatKnown = true;
					h.floats = v->FloatTrim (y, th, ph);
					h.floatDepth = y, h.floatPitch = th, h.floatRoll = ph;
				}
				h.heldValid = true;
			}
			// the test fire: the group burns, the ship is put back each step
			if (h.fireT > 0) {
				static const THGROUP_TYPE grp[3] = { THGROUP_MAIN, THGROUP_HOVER, THGROUP_RETRO };
				h.fireT -= td.SimDT;
				if (h.heldValid && !stages::OnStand ()) { // [stages] (on the stand: it holds the ship)
					// (put back each step: on the ground, just above where it stood,
					// at rest on the turning Earth (the anchor); in orbit, where the
					// fire started)
					VESSELSTATUS2 s = h.fireState;
					if (h.env == GROUND) AnchoredState (s, FIRE_LIFT);
					s.flag = 0;
					vi->DefSetStateEx (&s);
				}
				vi->SetThrusterGroupLevel (grp[h.fireGroup], h.fireT > 0 ? 1.0 : 0.0);
				if (h.fireT <= 0) { h.fireT = 0; ResetHold (); }
			}
			// the drop test: settled when at rest on the ground
			if (h.hold == Hangar::DROPPING) {
				h.dropT += td.SimDT;
				VECTOR3 vel, vr;
				vi->GetGroundspeedVector (FRAME_HORIZON, vel);
				vi->GetAngularVel (vr);
				bool still = length (vel) < 0.05 && length (vr) < 0.01 && (vi->GetFlightStatus () & 1 || vi->GetAltitude (ALTMODE_GROUND) < 50);
				h.settleT = still ? h.settleT + td.SimDT : 0;
				if (h.settleT > 1.0 || h.dropT > DROP_MAX) {
					char buf[200];
					double pitch = vi->GetPitch () * DEG, bank = vi->GetBank () * DEG;
					if (h.dropT > DROP_MAX) snprintf (buf, sizeof(buf), "Still moving after %.0f s", DROP_MAX);
					// [r19] (task 6.6) tipped: turned from how it stood (was: pitched over 45 deg or banked 30 - a rocket on its
					// tail, pitched 90, "tipped over" as it stood)
					else if (dotp (Up (v), h.dropUp) < std::cos (30.0 * RAD)) snprintf (buf, sizeof(buf), "Tipped over: pitch %.0f°, bank %.0f°", pitch, bank);
					else snprintf (buf, sizeof(buf), "Settled in %.1f s: the CG %.2f m above the ground, pitch %.1f°, bank %.1f°",
						h.dropT, vi->GetAltitude (ALTMODE_GROUND), pitch, bank);
					h.dropResult = buf;
					h.hold = Hangar::SETTLED;
					h.settleT = 0;
					Status (buf);
				}
			} else if (h.hold == Hangar::SETTLED) {
				h.settleT += td.SimDT;
				if (h.settleT > 4.0) ResetHold (); // (then back where it stood)
			}
		}
		// the picture: set the view, let it settle, a frame without the user interface, back
		if (h.shot) {
			h.shot++;
			if (h.shot == 2 && h.shotFixed) {
				h.camDist = oapiCameraTargetDist ();
				FrameShip (2.4); // ([m0] upright: framed as such)
			}
			if (h.shot == 40) h.hideUi = true; // (the next frame is drawn without it)
			if (h.shot == 41) {
				// (960 x 540 JPEG, as the stock definitions' pictures)
				std::string file = h.doc.Dir () + "/" + PICTURE;
				std::error_code ec;
				fs::remove (file, ec);
				fs::remove (h.doc.Dir () + "/thumbnail.png", ec); // (an older full-window picture)
				oapi::GraphicsClient *gc = g_pOrbiter->GetGraphicsClient ();
				if (!gc || !gc->clbkSaveFrameScaled (file.c_str(), PICTURE_W, PICTURE_H, 0.85f)) h.shotFailed = true;
			}
			if (h.shot >= 43) {
				h.hideUi = false;
				h.shot = 0;
				if (h.shotFixed && h.camDist > 0) {
					Vessel *v = Ship ();
					if (v) SetView (h.camDist / std::max (1.0, v->Size ()), VIEW_PHI * RAD, ViewTht ());
				}
				if (h.shotFailed) Status ("This graphics client cannot take pictures", true);
				else Status ("Picture taken: " + h.doc.Dir () + "/" + PICTURE);
				h.shotFailed = false;
			}
		}
		stages::AfterFrame (); // [stages] (a test of the steps)
		if (!h.respawn) return;
		h.respawn = false;
		std::vector<vdef::Finding> f;
		vdef::Validate (h.doc.def, f);
		if (vdef::HasErrors (f) && !build::Empty ()) { // [build] (no part yet: the stand-in is held)
			for (const auto &x : f)
				if (x.level == vdef::Finding::ERROR) { Status ("Not respawned: " + vdef::ToString (x), true); break; }
			return;
		}
		stages::SetOverrides (); // [stages] (every definition's unsaved text; the stack's preview)
		kit::BakeShapes (h.doc.def, h.doc.Dir ()); // [shapes] (a shape's mesh on disk before the ship is made)
		Vessel *old = Ship ();
		VESSELSTATUS2 vs;
		memset (&vs, 0, sizeof(vs));
		vs.version = 2;
		if (h.heldValid && (h.env == GROUND || h.hold != Hangar::HELD || h.fireT > 0)) vs = h.held;
		else if (old) old->GetModuleInterface ()->GetStatusEx (&vs);
		else return;
		vs.flag = 0;
		vs.nfuel = vs.nthruster = vs.ndockinfo = 0;
		vs.fuel = nullptr, vs.thruster = nullptr, vs.dockinfo = nullptr;
		stages::BeforeSpawn ((OBJHANDLE)old, vs); // [stages] (a test's stack gone; back where it stood)
		double dist = oapiCameraTargetDist ();
		Vector pivot = g_camera ? g_camera->Pivot () : Vector (); // [impl18]
		double phi = oapiCameraAzimuth (), tht = oapiCameraPolar (); // [camera19] (the view's direction kept)
		h.serial++;
		OBJHANDLE nv = oapiCreateVesselEx (ShipName ().c_str(), stages::SpawnClass ().c_str(), &vs); // [stages] (the member edited)
		if (!nv) { Status ("Could not respawn the ship", true); return; }
		stages::AfterSpawn (nv); // [stages] (on the stand)
		if (old && stages::OnStand ()) { // [gizmo19] (made from a landed state, the new ship stood turned until the stand took it: the
			// view was set up from that and turned half round; it starts as the old one stood)
			VECTOR3 ar;
			old->GetModuleInterface ()->GetGlobalOrientation (ar);
			((Vessel*)nv)->GetModuleInterface ()->SetGlobalOrientation (ar);
		}
		oapiSetFocusObject (nv);
		if (old) oapiDeleteVessel ((OBJHANDLE)old, nv);
		h.ship = nv;
		h.hold = Hangar::HELD;
		h.fireT = 0;
		h.heldValid = false;
		Reframe (pivot, dist, phi, tht); // [impl18] (was: the old distance and pivot - after an undo it framed empty space)
		h.keepInView = 3; // [camera19] (once the camera has moved there: framed again if the ship is out of view)
	}
}

namespace {
	Vector framedMid;          // [impl18] the pivot the view was framed about (the box's middle from the CG; 0: the CG)
	// the ship's middle from its CG, as the view frames it (upright: its box's; in its axes: the CG)
	Vector ViewMid ()
	{
		Vector lo, hi;
		if (!CameraUpright () || !(stages::ViewBox (lo, hi) || ShipBox (lo, hi))) return Vector ();
		Vec3 cg = Cg ();
		return (lo + hi) * 0.5 - Vector (cg[0], cg[1], cg[2]);
	}
}

void FrameShip (double rd)
{
	if (g_camera) g_camera->SetPivot (Vector ()); // [m0] (panned: back to the ship)
	framedMid = Vector ();
	// [m0] upright (a rocket on its tail): about the middle of its box, from
	// further off and lower, so all of its height is in view
	Vector lo, hi;
	if (CameraUpright () && (stages::ViewBox (lo, hi) || ShipBox (lo, hi))) { // [stages] (the whole stack)
		framedMid = ViewMid ();
		if (g_camera) g_camera->SetPivot (framedMid);
		SetView (rd * UPRIGHT_DIST, VIEW_PHI * RAD, UPRIGHT_THT * RAD);
		return;
	}
	SetView (rd, VIEW_PHI * RAD, VIEW_THT * RAD);
}

// [impl18] after a respawn (an undo, a part removed or added, a stance changed): the view kept on the
// ship - the pivot moved with the ship's middle (and its CG), the pan the user made about it kept
// while it is still on the ship; the distance kept, but never further than to frame it all
void Reframe (const Vector &pivotWas, double distWas, double phiWas, double thtWas)
{
	Vessel *v = Ship ();
	if (!v || !g_camera) return;
	Vector mid = ViewMid ();
	Vector pan = pivotWas - framedMid;
	double size = std::max (1.0, v->Size ());
	if (pan.length () > size) pan = Vector ();
	framedMid = mid;
	g_camera->SetPivot (mid + pan);
	double rd = distWas > 0 ? distWas / size : 2.6;
	rd = std::min (rd, (CameraUpright () ? UPRIGHT_DIST : 1.0) * 6.0);
	SetView (rd, phiWas, thtWas); // [camera19] (was the 3/4 view's direction: each edit turned the view)
}

void ResetHold ()
{
	Hangar &h = H();
	Vessel *v = Ship ();
	h.hold = Hangar::HELD;
	h.settleT = h.dropT = 0;
	if (!v || !h.heldValid) return;
	VESSEL *vi = v->GetModuleInterface ();
	vi->SetThrusterGroupLevel (THGROUP_MAIN, 0);
	vi->SetThrusterGroupLevel (THGROUP_HOVER, 0);
	vi->SetThrusterGroupLevel (THGROUP_RETRO, 0);
	if (stages::OnStand ()) return; // [stages] (the stand holds it where it stood)
	VESSELSTATUS2 s = h.held;
	if (h.env == ORBIT) { if (h.fireState.version == 2) s = h.fireState; }
	else AnchoredState (s, RESET_LIFT); // (just above where it stood, at rest: it settles on its points)
	s.flag = 0;
	vi->DefSetStateEx (&s);
}

void DropTest ()
{
	Hangar &h = H();
	Vessel *v = Ship ();
	if (!v || !h.heldValid || h.env != GROUND) return;
	VESSEL *vi = v->GetModuleInterface ();
	// (now - the Earth turns: a state from earlier is elsewhere - as a free
	// state: the global attitude, at rest on the turning Earth, up 1 m)
	VESSELSTATUS2 s;
	h.dropUp = Up (v); // [r19] (task 6.6: as it stood)
	if (!AnchoredState (s, DROP_HEIGHT)) return;
	vi->DefSetStateEx (&s);
	h.hold = Hangar::DROPPING;
	h.dropT = h.settleT = 0;
	h.dropResult.clear ();
	Status ("Drop test: released 1 m above where it stood");
}

void TestFire (int group)
{
	Hangar &h = H();
	if (!Ship () || !h.heldValid) return;
	if (h.hold != Hangar::HELD) ResetHold ();
	h.fireGroup = group;
	h.fireT = FIRE_TIME;
	memset (&h.fireState, 0, sizeof(h.fireState));
	h.fireState.version = 2;
	Ship ()->GetModuleInterface ()->GetStatusEx (&h.fireState);
}

bool Save ()
{
	Hangar &h = H();
	if (h.doc.readOnly) { Status ("An example ship: duplicate it to change it", true); return false; }
	kit::BeforeSave (); // [catalogue] (the kit's values copied into the ship)
	// [refimg19] Shape mode's reference images into each ship's folder (<ship>/ref/), their paths its own: [4.4 fix1]
	// before any definition is written, the one in hand and a staged ship's others alike
	for (Document *d : stages::Docs ()) {
		if (!d || d->readOnly) continue;
		vdef::json ex = d->def.extra;
		std::string note;
		bool ok = refimg::CopyIntoShip (ex, d->Dir (), note);
		if (ex != d->def.extra) {
			d->def.extra = ex;
			if (d == &h.doc) Edited (); else d->Commit ();
		}
		if (!ok) printf ("Creator: save: %s: %s\n", d->path.c_str (), note.c_str ());
	}
	if (!stages::Active ().empty ()) { // [stages] a member's definition in hand: it and every other written (the ship's picture kept)
		if (!stages::SaveStack (false)) return false; // [B1] (every changed definition checked before any is written)
		Status ("Saved " + h.doc.path + " and the ship's other definitions");
		return true;
	}
	if (h.doc.def.meta.thumbnail != PICTURE) { // (none yet, or an older thumbnail.png)
		h.doc.def.meta.thumbnail = PICTURE;
		Edited ();
	}
	// [B1] the ship's definition and every changed member's, checked before any is written (an error: none
	// written, the work in the drafts, "Not saved: ...", the checks list open)
	if (!stages::SaveStack (true)) return false;
	Last () = h.cls;
	Status ("Saved " + h.doc.path);
	TakePicture (true);
	return true;
}

void TakePicture (bool fixed)
{
	Hangar &h = H();
	if (h.shot) return;
	h.shot = 1;
	h.shotFixed = fixed;
}

bool AeroFromShape (double margin)
{
	Hangar &h = H();
	Vessel *v = Ship ();
	if (!v) return false;
	AUTOAERO aa;
	if (!v->GetModuleInterface ()->GetAutoAero (&aa, margin)) { Status ("Could not work out the aerodynamics from the shape", true); return false; }
	Vec3 cg = Cg ();
	vdef::Aero &ae = h.doc.def.aero;
	ae.airfoils.clear ();
	auto add = [&](const AUTOAEROWING &w, const char *id, const char *orient) {
		if (w.S <= 0) return;
		vdef::Airfoil a;
		a.id = id, a.orientation = orient;
		a.ref = { w.ref.x + cg[0], w.ref.y + cg[1], w.ref.z + cg[2] };
		a.chord = w.c, a.area = w.S, a.aspect = w.A;
		const AIRFOILFLATPLATE &p = w.model;
		a.model = vdef::json::object ();
		a.model["type"] = "flatplate";
		a.model["liftSlope"] = p.liftSlope; a.model["aspect"] = p.aspect; a.model["aoa0Deg"] = p.aoa0 * DEG;
		a.model["stallDeg"] = p.stall * DEG; a.model["stallWidthDeg"] = p.stallWidth * DEG;
		a.model["cd0"] = p.cd0; a.model["cd90"] = p.cd90; a.model["oswald"] = p.oswald;
		a.model["cm0"] = p.cm0; a.model["cmSlope"] = p.cmSlope; a.model["cpAft"] = p.cpAft;
		if (p.waveCd > 0) a.model["wave"] = { {"m1", p.waveM1}, {"m2", p.waveM2}, {"m3", p.waveM3}, {"cd", p.waveCd} };
		else a.model["wave"] = false;
		a.extra["generated"] = "shape"; // [creator] (made from the shape: made again when it changes)
		ae.airfoils.push_back (a);
	};
	add (aa.wing, "wing", "vertical");
	add (aa.fin, "fin", "horizontal");
	ae.body.crossSections = Vec3{ aa.cs.x, aa.cs.y, aa.cs.z };
	ae.body.rotDrag = Vec3{ aa.rotdrag.x, aa.rotdrag.y, aa.rotdrag.z };
	h.doc.def.aero.extra.erase ("margin"); // (an older editor's: the margin is fixed now)
	Edited ();
	char buf[128];
	snprintf (buf, sizeof(buf), "Aerodynamics from the shape: wing %.1f m², fin %.1f m²", aa.wing.S, aa.fin.S);
	Status (buf);
	return true;
}

bool GearFromHulls (vdef::TouchdownSet &s)
{
	const Geometry &g = Geo ();
	if (g.hulls.empty() && g.tri.empty()) return false;
	Vector lo (1e30, 1e30, 1e30), hi (-1e30, -1e30, -1e30);
	auto grow = [&](const Vector &p) {
		lo.x = std::min (lo.x, p.x), lo.y = std::min (lo.y, p.y), lo.z = std::min (lo.z, p.z);
		hi.x = std::max (hi.x, p.x), hi.y = std::max (hi.y, p.y), hi.z = std::max (hi.z, p.z);
	};
	if (!g.hulls.empty()) { for (auto &hh : g.hulls) for (auto &p : hh.v) grow (p); }
	else for (auto &p : g.tri) grow (p);
	std::string id = s.id;
	s = GearFromBounds (Vec3{ lo.x, lo.y, lo.z }, Vec3{ hi.x, hi.y, hi.z }, std::max (1.0, ComputeFigures (H().doc.def).full));
	s.id = id;
	return true;
}

// [guided] the checks' "Fix it"
const char *FixWords (const std::string &fix)
{
	if (fix == "main-group") return "Put the engines that push forward in the main group";
	if (fix == "add-tank") return "Add a tank and feed the engines from it";
	if (fix == "auto-rcs") return "Make the attitude groups from the thrusters (Auto RCS)";
	if (fix == "balance") return "Balance it for me";
	if (fix == "aero-shape") return "Aerodynamics from the ship's shape";
	if (fix == "gear-hulls") return "Touchdown points from the ship's shape";
	if (fix == "camera") return "A cockpit camera near the nose";
	if (fix == "picture") return "Take the picture now";
	if (fix == "release-step") return "Add a first step: release the stand"; // [impl13]
	if (fix == "feed-engines") return "Fill the tanks with what the engines burn"; // [impl16]
	if (fix == "write-steps") return "Write the steps from the decouplers"; // [impl16]
	if (fix == "reroot") return "Make the command part the ship's first part"; // [impl16]
	if (fix == "fire-engines") return "Light it when the stage below drops"; // [impl18]
	if (fix == "order-steps") return "Drop the stages from the bottom up"; // [impl18]
	if (fix == "aim-engines") return "Point the main engines through the centre of gravity"; // [accfixB]
	return "Fix it";
}

bool ApplyFix (const std::string &fix)
{
	Hangar &h = H();
	vdef::VesselDef &d = h.doc.def;
	if (h.doc.readOnly) { Status ("An example ship: Duplicate it to change it", true); return false; }
	std::string said;
	if (fix == "main-group") {
		std::set<std::string> rcs;
		for (const auto &g : d.groups.rcs) rcs.insert (g.second.begin (), g.second.end ());
		std::vector<std::string> fwd;
		for (const auto &t : d.thrusters) {
			if (rcs.count (t.id) || std::find (d.groups.hover.begin (), d.groups.hover.end (), t.id) != d.groups.hover.end ()) continue;
			double n = std::sqrt (t.dir[0] * t.dir[0] + t.dir[1] * t.dir[1] + t.dir[2] * t.dir[2]);
			if (n > 0 && t.dir[2] / n > 0.5) fwd.push_back (t.id);
		}
		if (fwd.empty ()) { Status ("No thruster pushes forward (+z): place one, or turn it", true); return false; }
		d.groups.main = fwd;
		said = std::to_string (fwd.size ()) + " engine" + (fwd.size () > 1 ? "s" : "") + " in the main group";
	} else if (fix == "add-tank") {
		vdef::Tank t;
		t.id = NewId (d, Kind::TANK, "main");
		Figures fg = ComputeFigures (d, AutoInertia ());
		t.capacity = std::max (100.0, std::round (fg.dry * 0.5 / 10) * 10);
		d.tanks.push_back (t);
		int n = 0;
		for (auto &th : d.thrusters) if (th.tank.empty ()) { th.tank = t.id; n++; }
		char b[128];
		snprintf (b, sizeof (b), "A tank of %.0f kg, feeding %d thruster%s", t.capacity, n, n == 1 ? "" : "s");
		said = b;
	} else if (fix == "auto-rcs") {
		int n = AutoRcs (d, AutoInertia ());
		if (n <= 0) { Status ("No thrusters to make attitude groups from: add some (Thrusters, +)", true); return false; }
		said = "Attitude groups made from the thrusters";
	} else if (fix == "balance") {
		if (!partsaero::BalanceForMe (d, kit::Installed (), said, AutoInertia ())) { Status (said, true); return false; }
	} else if (fix == "aero-shape") {
		return AeroFromShape ();
	} else if (fix == "gear-hulls") {
		vdef::TouchdownSet *s = nullptr;
		for (auto &g : d.gear.sets) if (g.when.empty () || g.when == "default") { s = &g; break; }
		vdef::TouchdownSet made;
		made.id = s ? s->id : "gear";
		if (!GearFromHulls (made)) { Status ("The ship has no shape to stand on yet", true); return false; }
		if (s) *s = made; else d.gear.sets.push_back (made);
		said = "Touchdown points from the ship's shape";
	} else if (fix == "camera") {
		Vector lo, hi;
		if (!ShipBox (lo, hi)) { Status ("The ship has no shape yet", true); return false; }
		d.cockpit.cameraPos = Vec3{ 0.5 * (lo.x + hi.x), lo.y + 0.75 * (hi.y - lo.y), lo.z + 0.85 * (hi.z - lo.z) };
		d.cockpit.cameraDir = Vec3{ 0, 0, 1 };
		said = "A cockpit camera near the nose (Systems: Cockpit camera moves it)";
	} else if (fix == "picture") {
		TakePicture (true);
		return true;
	} else if (fix == "release-step") { // [impl13] a first step that only lets go of the launch stand
		vdef::json &q = d.extra["sequence"];
		if (!q.is_array ()) q = vdef::json::array ();
		std::set<std::string> ids;
		for (const auto &st : q) if (st.is_object ()) ids.insert (st.value ("id", std::string ()));
		std::string id = "release";
		for (int k = 2; ids.count (id); k++) id = "release" + std::to_string (k);
		q.insert (q.begin (), vdef::json{ { "id", id }, { "label", "Release from the stand" }, { "do", vdef::json{ { "release", "stand" } } } });
		said = "A first step: Space releases the stand, the next Space runs the rest";
	} else if (fix == "feed-engines") { // [impl16]
		std::map<std::string, const vdef::VesselDef*> mem; // [r19] (the stack's members: an engine may burn a docked member's tank)
		for (const auto &p : stages::M ().pieces) if (p.def && &p != &stages::M ().pieces.front ()) mem[p.id] = p.def;
		int n = kit::FeedEngines (d, kit::Installed (), mem);
		if (n <= 0) { Status ("No tank beside those engines can hold what they burn: put one of their kind on the same stage", true); return false; }
		said = std::to_string (n) + " tank" + (n > 1 ? "s" : "") + " now hold what the engines burn";
	} else if (fix == "write-steps") { // [impl16]
		int n = stages::AddMissingDropSteps (d);
		if (n <= 0) { Status ("Every decoupler that splits the ship already leaves in a step", true); return false; }
		said = std::to_string (n) + " step" + (n > 1 ? "s" : "") + " written from the decouplers (Stages shows them)";
	} else if (fix == "fire-engines") { // [impl18] upper engines lit by the step that drops the stage below them
		int n = stages::FireUpperEngines (d);
		if (n <= 0) { Status ("No engine fires while covered", true); return false; }
		said = std::to_string (n) + " engine" + (n > 1 ? "s" : "") + " now held until the stage below drops (Stages shows the Fire)";
	} else if (fix == "aim-engines") { // [accfixB] (B2) the liquid engines that lift it off canted: the thrust through the CG
		const bool ok = kit::AimEngines (d, kit::Installed (), &said, AutoInertia ());
		printf ("Creator: fix aim-engines: %s\n", said.c_str ());
		if (!ok) { Status (said, true); return false; }
	} else if (fix == "order-steps") { // [impl18]
		if (!stages::OrderDropSteps (d)) { Status ("The drop steps are already in order", true); return false; }
		said = "The stages drop from the bottom up now (Stages shows the order)";
	} else if (fix == "reroot") { // [impl16]
		std::string cmd, err;
		for (const auto &p : d.parts) if (stages::IsCommandKind (stages::PartKind (d, p.id))) { cmd = p.id; break; }
		if (cmd.empty ()) { Status ("The ship has no pod or probe core", true); return false; }
		vdef::VesselDef was = d;
		if (!kit::Reroot (d, kit::Installed (), cmd, &err)) { Status ("Not done: " + err, true); return false; }
		said = "The " + stages::PartName (d, cmd) + " is now the ship's first part: what is below a decoupler leaves";
		stages::UpdateDecouplerSequence (was, d); // (the steps from the decouplers, if the sequence is the editor's own)
	} else return false;
	Edited ();
	Status (said);
	return true;
}

bool PickMesh (const Vector &org, const Vector &dir, Vector &hit, Vector &normal)
{
	return PickMesh (org, dir, std::string (), hit, normal);
}

bool PickMesh (const Vector &org, const Vector &dir, const std::string &only, Vector &hit, Vector &normal)
{
	const Geometry &g = Geo ();
	double best = 1e30;
	size_t f = 0, skipTo = 0; // [gizmo19] (hidden parts' triangles passed through)
	for (size_t i = 0; i + 2 < g.tri.size(); i += 3) {
		while (f < g.from.size () && g.from[f].second <= i) {
			size_t end = f + 1 < g.from.size () ? g.from[f + 1].second : g.tri.size ();
			skipTo = build::Hidden (g.from[f].first) || (!only.empty () && g.from[f].first != only) ? end : skipTo; // ([accfixB] only: that part's)
			f++;
		}
		if (i < skipTo) continue;
		const Vector &a = g.tri[i], &b = g.tri[i + 1], &c = g.tri[i + 2];
		// (Moeller-Trumbore)
		Vector e1 = b - a, e2 = c - a, p = crossp (dir, e2);
		double det = dotp (e1, p);
		if (std::fabs (det) < 1e-12) continue;
		double inv = 1.0 / det;
		Vector t = org - a;
		double u = dotp (t, p) * inv;
		if (u < 0 || u > 1) continue;
		Vector q = crossp (t, e1);
		double w = dotp (dir, q) * inv;
		if (w < 0 || u + w > 1) continue;
		double d = dotp (e2, q) * inv;
		if (d > 1e-4 && d < best) {
			best = d;
			hit = org + dir * d;
			normal = crossp (e1, e2).unit ();
			if (dotp (normal, dir) > 0) normal = -normal;
		}
	}
	return best < 1e30;
}

bool MeshBox (const std::string &meshName, MeshInfo &info)
{
	Mesh mesh;
	{
		std::ifstream ifs (g_pOrbiter->MeshPath (meshName.c_str()));
		if (!ifs) return false;
		ifs >> mesh;
	}
	bool any = false;
	Vector lo (1e30, 1e30, 1e30), hi (-1e30, -1e30, -1e30);
	info.triangles = 0;
	for (DWORD gi = 0; gi < mesh.nGroup(); gi++) {
		const GroupSpec *gs = mesh.GetGroup (gi);
		if (!gs || (gs->UsrFlag & collision::GRP_HIDDEN)) continue;
		info.triangles += gs->nIdx / 3;
		for (DWORD k = 0; k < gs->nVtx; k++) {
			const NTVERTEX &v = gs->Vtx[k];
			lo.x = std::min (lo.x, (double)v.x), lo.y = std::min (lo.y, (double)v.y), lo.z = std::min (lo.z, (double)v.z);
			hi.x = std::max (hi.x, (double)v.x), hi.y = std::max (hi.y, (double)v.y), hi.z = std::max (hi.z, (double)v.z);
			any = true;
		}
	}
	if (!any) return false;
	info.lo = { lo.x, lo.y, lo.z };
	info.hi = { hi.x, hi.y, hi.z };
	info.volume = 0;
	for (const collision::Hull &hh : collision::MeshHulls (meshName, mesh)) info.volume += hh.volume;
	return true;
}

bool ShipBox (Vector &lo, Vector &hi)
{
	const Geometry &g = Geo ();
	if (g.tri.empty()) return false;
	lo = Vector (1e30, 1e30, 1e30), hi = Vector (-1e30, -1e30, -1e30);
	for (const Vector &p : g.tri) {
		lo.x = std::min (lo.x, p.x), lo.y = std::min (lo.y, p.y), lo.z = std::min (lo.z, p.z);
		hi.x = std::max (hi.x, p.x), hi.y = std::max (hi.y, p.y), hi.z = std::max (hi.z, p.z);
	}
	return true;
}

std::vector<std::string> MeshGroups ()
{
	std::vector<std::string> out;
	const vdef::VesselDef &def = H().doc.def;
	if (def.parts.empty() || def.parts[0].mesh.empty()) return out;
	std::string dir = H().doc.Dir (), mesh = def.parts[0].mesh;
	std::error_code ec;
	std::string file = fs::exists (dir + "/" + mesh + ".msh", ec) ? dir + "/" + mesh + ".msh" : std::string (g_pOrbiter->MeshPath (mesh.c_str()));
	std::ifstream in (file);
	std::string line, label;
	while (std::getline (in, line)) {
		if (line.compare (0, 5, "LABEL") == 0) {
			label = line.substr (5);
			label.erase (0, label.find_first_not_of (" \t"));
			while (!label.empty() && (label.back() == '\r' || label.back() == ' ')) label.pop_back ();
		} else if (line.compare (0, 4, "GEOM") == 0) {
			out.push_back (label);
			label.clear ();
		}
	}
	return out;
}

const std::vector<std::pair<Vector, Vector>> &HullCreases ()
{
	return Geo ().creases;
}

void HullSection (const Vector &n, double d, std::vector<std::pair<Vector, Vector>> &segs)
{
	segs.clear ();
	for (const collision::Hull &hh : Geo ().hulls)
		for (const convex::Face &fc : hh.f) {
			Vector pts[2]; int k = 0;
			for (size_t i = 0; i < fc.idx.size() && k < 2; i++) {
				const Vector &a = hh.v[fc.idx[i]], &b = hh.v[fc.idx[(i + 1) % fc.idx.size()]];
				double da = dotp (n, a) - d, db = dotp (n, b) - d;
				if (da * db < 0) pts[k++] = a + (b - a) * (da / (da - db));
			}
			if (k == 2) segs.push_back ({ pts[0], pts[1] });
		}
}

bool Waterline (Vector &n, double &d)
{
	Hangar &h = H();
	if (!h.floatKnown || !h.floats) return false;
	// (floating: body -> local R = Rx (pitch) Rz (roll); the water's up in the body frame)
	Matrix R = hydro::TrimMatrix (h.floatPitch, h.floatRoll);
	n = tmul (R, Vector (0, 1, 0));
	Vec3 cg = Cg ();
	d = -h.floatDepth + dotp (n, Vector (cg[0], cg[1], cg[2]));
	return true;
}

// =======================================================================
// Flights

// [cockpit] The MFDs a flight from the hangar starts with: as the pilot last had them (KeepMfds),
// else Orbit on the left and Surface on the right (as a ship's glass cockpit and panel MFDs show)
namespace { std::string &KeptMfds () { static std::string s; return s; } }

std::string FlightMfds ()
{
	if (!KeptMfds ().empty ()) return KeptMfds ();
	return "BEGIN_MFD Left\n  TYPE Orbit\nEND_MFD\n\nBEGIN_MFD Right\n  TYPE Surface\nEND_MFD\n\n";
}

void KeepMfds ()
{
	if (!FlightFromHangar () || !g_pane) return;
	std::ostringstream o;
	for (int i = 0; i < 2; i++) // (the left and right MFDs: the glass cockpit's and a panel's)
		if (Instrument *in = g_pane->MFD (i)) { in->Write (o); o << "\n"; }
	if (!o.str ().empty ()) KeptMfds () = o.str ();
}

bool WriteFlight (const std::string &cls, const vdef::VesselDef &def, Env env, int where, double fuel, std::string &rel, std::string &err)
{
	std::error_code ec;
	fs::create_directories ("Scenarios/Creator", ec);
	rel = "Creator/" + cls;
	std::string path = "Scenarios/" + rel + ".scn";
	std::ofstream o (path);
	if (!o) { err = "cannot write " + path; return false; }
	std::string title = def.meta.title.empty () ? cls : def.meta.title;
	static const char *place[6] = { "where it stood in the hangar", "on the runway at Cape Canaveral", "on a pad at Cape Canaveral",
		"in a 300 km orbit", "at Brighton Beach on the Moon", "on the sea off Cape Canaveral" };
	if (where == 0 && env == ORBIT) where = 3;
	if (where == 0 && env == PAD) where = 2; // [stages] (here: the pad)
	bool orbit = where == 3;
	// [flightlog] (test automation: ORBITER_CREATOR_FLIGHT_SCRIPT=<script> flies it - a test's pilot pressing keys)
	const char *script = getenv ("ORBITER_CREATOR_FLIGHT_SCRIPT");
	std::string scriptLine = script && *script ? std::string ("  Script ") + script + "\n" : std::string ();
	o << "BEGIN_DESC\n" << title << ": a test flight from the hangar (creator mode), " << place[where] << ".\nEND_DESC\n\n"
	  << "BEGIN_ENVIRONMENT\n  System Sol\n  Date MJD " << std::to_string (orbit ? ORBIT_MJD : HANGAR_MJD) << "\n" << scriptLine << "END_ENVIRONMENT\n\n"
	  << "BEGIN_FOCUS\n  Ship " << cls << "\nEND_FOCUS\n\n"
	  // [impl13] the user's choice: behind and above, looking along the path (Chase), the surface HUD
	  // on (shown in the cockpit, F1) - not the top-down Locked view that hid the attitude
	  << "BEGIN_CAMERA\n  TARGET " << cls << "\n  MODE Extern\n  POS 2.60 " << VIEW_PHI << " 20.00\n  TRACKMODE Chase\n  FOV 50.00\nEND_CAMERA\n\n"
	  << "BEGIN_HUD\n  TYPE Surface\nEND_HUD\n\n"
	  << FlightMfds () // [cockpit] (working MFDs: the last flight's, else Orbit and Surface)
	  << "BEGIN_SHIPS\n";
	// [stages] from the pad: on the launch stand, as the pad hangar shows it (StandHold.h: held until it lifts)
	const std::string stand = cls + "-LaunchStand";
	if (where == 2) o << stand << ":LaunchStand\n  STATUS Landed Earth\n  BASE Cape Canaveral:1\n  HEADING 0\nEND\n";
	o << cls << ":" << cls << "\n";
	switch (where) {
	case 0: o << "  STATUS Landed Earth\n  POS " << HANGAR_LNG << " " << HANGAR_LAT << "\n  HEADING " << HANGAR_HDG << "\n"; break;
	case 1: o << "  STATUS Landed Earth\n  POS -80.6825040 28.5968040\n  HEADING 330.01\n"; break; // (SLF runway 33, as Mission 1's DG)
	case 2: { // [stages] (the stand)
		// [accfixA] at pad 1's place, not "BASE": a ship a scenario lands on a base's pad is refuelled there (Orbiter's
		// "Refuel on pads": the Fly card's fuel was lost, 83 % became 100 %); the stand sets it on its top either way
		OBJHANDLE e = oapiGetGbodyByName ((char*)"Earth");
		OBJHANDLE b = e ? oapiGetBaseByName (e, (char*)"Cape Canaveral") : nullptr;
		double lng, lat;
		char pos[96];
		if (b && oapiGetBasePadEquPos (b, 0, &lng, &lat, nullptr)) snprintf (pos, sizeof(pos), "  POS %.7f %.7f\n", lng * DEG, lat * DEG);
		else snprintf (pos, sizeof(pos), "  BASE Cape Canaveral:1\n"); // (no session: the launcher's page, the tanks full)
		o << "  STATUS Landed Earth\n" << pos << "  HEADING 0\n  STAND " << stand << "\n";
		break;
	}
	case 3: o << "  STATUS Orbiting Earth\n" << ORBIT_STATE; break;
	case 4: o << "  STATUS Landed Moon\n  BASE Brighton Beach:1\n  HEADING 0\n"; break;
	default: o << "  STATUS Landed Earth\n  POS -80.4000000 28.5000000\n  HEADING 90.00\n"; break; // (the Atlantic, 25 km offshore)
	}
	o << TankLines (def, fuel) << "END\nEND_SHIPS\n";
	if (!o.good ()) { err = "cannot write " + path; return false; }
	return true;
}

int FlyStart () { return Dlg () ? Dlg ()->FlyStart () : -1; } // [r19]

int DefaultFlyStart (const vdef::VesselDef &def)
{
	// [r19] (task 6.4) a stack launch: the launch pad, on the stand (WriteFlight's case 2), upright; a spaceplane the runway,
	// Cape Canaveral SLF 33 (case 1; design 19, 7.6); [accfixA] a ship the player launches level the runway too
	return tech::FlyStartDefault (def);
}

bool Fly (int where, double fuel)
{
	Hangar &h = H();
	stages::ActivateShip (true); // [stages] (the ship flies, its stack with it) [impl17] (now: Fly is clicked in the panels)
	if (stages::Dirty () || h.doc.def.meta.thumbnail != PICTURE) {
		if (h.doc.readOnly) { Status ("An example ship: it flies as it was saved", false); }
		else if (!Save ()) return false;
	}
	{ // [B1] (an error: it does not fly - as Save does not write it)
		std::string fe = FirstError (h.doc.def);
		if (!fe.empty ()) { Status ("Not saved: " + fe, true); h.openChecks = true; return false; }
	}
	std::string rel, err;
	if (!WriteFlight (h.cls, h.doc.def, h.env, where, fuel, rel, err)) { Status (err, true); return false; }
	std::error_code ec;
	h.flight = fs::absolute ("Scenarios/" + rel + ".scn", ec).string ();
	h.outcome = Hangar::FLY;
	flightsui::Flown (where, fuel); // [flights] (Fly again; back here, Flights shows the flight)
	return true;
}

} // namespace creator

// =======================================================================
// The session loop's part (Orbiter members: OrbiterPosix.cpp's Run calls
// RunCreator when the hangar is asked for)

#ifndef _WIN32
void Orbiter::RunCreator ()
{
	using namespace creator;
	Hangar &h = H();
	h.requested = false;
	// the ship's definition
	std::string path = generic_vessel::DefPath (h.cls.c_str());
	std::string err;
	if (path.empty() || !h.doc.Load (path, err)) {
		LOGOUT_ERR ("Creator: no definition for class %s (%s)", h.cls.c_str(), err.c_str());
		return;
	}
	static const char *examples[] = { "DGDef", "ShuttlePBDef", "HSTDef" };
	h.doc.readOnly = std::find_if (std::begin (examples), std::end (examples), [&](const char *e) { return h.cls == e; }) != std::end (examples);
	h.sel = Selection ();
	if (h.envRemembered) ReadStance (); // [impl13] (where it stood the last time)
	h.envRemembered = false;
	SaveStance ();
	Changed ();
	stages::Open (); // [stages] (its members' definitions, the stages' model)
	OpenDrafts (); // [impl17] (autosaved changes offered back; autosave on)
	kit::Opened (); // [catalogue] (a newer kit's values offered)
	build::Opened (); // [build] (a ship from parts opens in Build)
	flightsui::Opened (); // [flights] (back from a flight: Flights shows it)
	h.respawn = false;
	Last () = h.cls;
	for (;;) {
		if (!RunHangar ()) {
			if (h.outcome == Hangar::MOVE && !bFastExit && !bExitRequested) continue; // [stages] (the hangar moved: open again there)
			break;  // (left, or the application ends)
		}
		// a flight from the hangar, then back to it
		inFlight = true;
		stages::FlightOverrides (); // [stages] (the ship flies as written: not the stack's preview the hangar held)
		flightlog::Arm (h.cls, h.doc.Dir ()); // [flightlog] (each session from here on: a recorded flight)
		RunSession (h.flight);
		std::string next;
		while (!(next = TakeRelaunch ()).empty() && !bFastExit && !bExitRequested) RunSession (next); // (Restart, quickload)
		flightlog::Disarm (); // [flightlog]
		inFlight = false;
		if (bFastExit || bExitRequested || !h.backToHangar) break;
		printf ("Creator: back in the hangar\n");
		flightsui::Opened (); // [impl13] (the list read again, the flight just flown shown: not only at the hangar's first opening)
	}
	stages::ActivateShip (); // [stages]
	stages::ClearOverrides ();
	generic_vessel::SetDefOverride (h.doc.path, "");
	printf ("Creator: left the hangar\n");
}

bool Orbiter::RunHangar ()
{
	using namespace creator;
	Hangar &h = H();
	std::string scn = HangarScenario ();
	if (scn.empty()) { LOGOUT_ERR ("Creator: cannot write the hangar's scenario"); return false; }
	stages::SetOverrides (); // [stages] (every definition's unsaved text; the stack's preview)
	ApplyVideoSettings ();
	h.outcome = Hangar::STAY;
	h.inSession = true;
	h.confirmLeave = false;
	bBackdrop = true; // (not saved, no flight input, no overlays: the backdrop's rules)
	Launch (scn.c_str());
	printf ("Creator: hangar open (%s)\n", h.cls.c_str());
	while (bSession && (h.outcome == Hangar::STAY || (h.shot && h.outcome != Hangar::QUIT))) { // (a picture being taken: finished first)
		if (BeginTimeStep (bRunning)) {
			UpdateWorld ();
			Step ();
			EndTimeStep (bRunning); // (window events)
			if (!bSession) break;
			platformKbuf.clear (); // (keys go to the editor)
			Render3DEnvironment ();
			AfterFrame ();
		}
		if (bPlatformClose) {
			bPlatformClose = false;
			h.outcome = Hangar::QUIT;
		}
	}
	if (!bSession && h.outcome == Hangar::STAY) h.outcome = Hangar::QUIT; // (e.g. --maxframes)
	if (pDlgMgr && Dlg ()) {
		pDlgMgr->SetExclusive (nullptr);
		pDlgMgr->DelEntry (Dlg ().get ());
	}
	if (g_camera) g_camera->SetPivot (Vector ()); // [m0] (the hangar's pan)
	if (bSession) {
		PreCloseSession ();
		CloseSession ();
	}
	Dlg ().reset ();
	build::Close (); // [build] (the bin's pictures)
	cockpitui::Close (); // [cockpit] (the bench's picture)
	bBackdrop = false;
	h.inSession = false;
	h.ship = nullptr;
	if (h.outcome == Hangar::QUIT) bExitRequested = true;
	return h.outcome == Hangar::FLY;
}
#endif
