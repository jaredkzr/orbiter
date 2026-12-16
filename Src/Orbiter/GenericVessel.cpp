// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// GenericVessel: a vessel class built by the core from its definition file
// Vessels/<Class>/vessel.def (Doc/VesselDef.md), with no module. Stage 1 of
// the vessel definition plan: a static vessel (mass from parts, tanks,
// thrusters and groups, exhaust, particle streams, docks, attachments, one
// touchdown set, lights, body aero, control surfaces, animations, camera).
// Every element is kept in an id -> handle table; the scenario state is
// written by id (TANK, THRUST) with the definition's hash (DEFHASH).
// Stage 2: the behaviour (channels, animations run by the core, actions on
// keys, recorded and played back, ANIM / SWITCH / STATE lines, bindings to
// drag, touchdown sets, docks and lights) is GenericBehaviour.cpp's.

#include "GenericVessel.h"
#include "GenericVesselLogic.h" // [logic]
#include "Orbiter.h"
#include "Vessel.h"
#include "VesselDef.h"
#include "VesselDefAero.h"
#include "VesselFx.h" // (fx lane)
#include "VesselDefExpr.h"
#include "GenericBehaviour.h"
#include "GenericParts.h" // [parts]
#include "CollisionHull.h" // [aero] (the parts' silhouettes)
#include "Mesh.h"
#include "VesselStack.h" // [stacks]
#include "VesselDefStack.h" // [stacks]
#include "StandHold.h" // [stages]
#include "GenericPanel.h" // [panels]
#include "Creator/TechLevel.h" // [r19] (accfix C: a ship's tech level, from its definition alone)
#include "Log.h"
#include "Platform.h"
#include "Psys.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

extern Orbiter *g_pOrbiter;
extern PlanetarySystem *g_psys;

using namespace vdef;

namespace {

VECTOR3 V (const Vec3 &v) { return _V(v[0], v[1], v[2]); }
VECTOR3 Unit (const Vec3 &v)
{
	double n = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
	return n > 0 ? _V(v[0]/n, v[1]/n, v[2]/n) : _V(0, 0, 1);
}

bool FileExists (const std::string &p)
{
	std::ifstream f(p);
	return f.good();
}

WORD VisMode (const std::string &s)
{
	WORD m = 0;
	std::stringstream ss(s);
	std::string t;
	while (std::getline(ss, t, '+')) {
		if (t == "external") m |= MESHVIS_EXTERNAL;
		else if (t == "cockpit") m |= MESHVIS_COCKPIT;
		else if (t == "always") m |= MESHVIS_ALWAYS;
		else if (t == "vc") m |= MESHVIS_VC;
		else if (t == "extpass") m |= MESHVIS_EXTPASS;
	}
	return m;
}

PARTICLESTREAMSPEC SpecOf (const StreamSpec &s)
{
	PARTICLESTREAMSPEC p;
	memset(&p, 0, sizeof(p));
	p.srcsize = s.size; p.srcrate = s.rate; p.v0 = s.v0; p.srcspread = s.spread;
	p.lifetime = s.lifetime; p.growthrate = s.growth; p.atmslowdown = s.atmSlowdown;
	p.ltype = (s.lighting == "diffuse" ? PARTICLESTREAMSPEC::DIFFUSE : PARTICLESTREAMSPEC::EMISSIVE);
	static const char *lm[] = {"flat", "lin", "sqrt", "plin", "psqrt"};
	p.levelmap = PARTICLESTREAMSPEC::LVL_LIN;
	for (int i = 0; i < 5; i++) if (s.levelMap == lm[i]) p.levelmap = (PARTICLESTREAMSPEC::LEVELMAP)i;
	p.lmin = s.lmin; p.lmax = s.lmax;
	static const char *am[] = {"flat", "plin", "plog"};
	p.atmsmap = PARTICLESTREAMSPEC::ATM_FLAT;
	for (int i = 0; i < 3; i++) if (s.atmMap == am[i]) p.atmsmap = (PARTICLESTREAMSPEC::ATMSMAP)i;
	p.amin = s.amin; p.amax = s.amax;
	if (!s.texture.empty()) p.tex = oapiRegisterParticleTexture((char*)s.texture.c_str());
	return p;
}

// [r19] (accfix C, M1) A Creator spaceplane starts with its control surfaces connected to the stick (AFCMODE 7), as the
// stock DG's scenarios start it: a Real or Future ship marked a spaceplane (creator.kind) or with an elevator. A Legacy
// ship keeps Orbiter's start whatever it is marked (off: Alt+Num / connects them) [fix 1: the ruling]
bool SurfacesOnAtStart (const VesselDef &def)
{
	if (creator::tech::Of(def) == creator::tech::LEGACY) return false;
	auto c = def.extra.find("creator");
	if (c != def.extra.end() && c->is_object() && c->value("kind", std::string()) == "spaceplane") return true;
	for (const Surface &s : def.aero.surfaces) if (s.type == "elevator") return true;
	return false;
}

// [r19] (accfix C, B3) The rotational damping of a Real or Future ship whose definition gives none (aero.body.rotDrag).
// Orbiter's airfoils feel no rotation (each reads the angle of attack at the centre of gravity), so a ship's damping is
// its rotDrag alone; the stock ships set theirs by hand (the DG's 0.10 0.13 0.04, Atlantis's 0.43 0.43 0.29), and a ship of
// parts flew on the core's 0.01: undamped, the frame-held aerodynamic moments (Vessel::GetIntermediateMoments) pumped
// its pitch and yaw at a 30 fps step into the swings and the flat spin of design 19's acceptance entry. So a level ship's
// rotation is damped as its calibration ship's is, for its inertia (the same rate of decay at the same dynamic
// pressure): Future the stock DG's, Real Atlantis's -
//   rotDrag_k = ref_k x (ref cs.y / cs.y) x (pmi_k x mass) / (ref pmi_k x ref mass)
// (the core's damping moment: dynamic pressure x cs.y x rotDrag x the rate). Legacy ships keep the core's. Set once, from
// the whole ship: after a part is lost the core scales the cross sections but this rotDrag stays (a damaged ship is a
// little under-damped)
bool LevelRotDrag (const VesselDef &def, const MassProps &mp, double csy, Vec3 &rd)
{
	using creator::tech::Level;
	const Level lv = creator::tech::Of(def);
	if (lv == creator::tech::LEGACY || def.aero.body.rotDrag || !(csy > 0) || !(mp.mass > 0)) return false;
	struct Ref { double rd[3], csy, pmi[3], mass; };
	static const Ref DG = { {0.10, 0.13, 0.04}, 186.9, {15.5, 22.1, 7.7}, 11000.0 };   // (Src/Vessel/DeltaGlider: empty)
	static const Ref AT = { {0.43, 0.43, 0.29}, 389.1, {78.2, 82.1, 10.7}, 77564.3 };  // (Src/Vessel/Atlantis: the orbiter, empty)
	const Ref &r = lv == creator::tech::FUTURE ? DG : AT;
	for (int k = 0; k < 3; k++)
		rd[k] = r.rd[k] * (r.csy / csy) * (mp.pmi[k] * mp.mass) / (r.pmi[k] * r.mass);
	return true;
}

} // namespace

// =======================================================================

class GenericVessel: public VESSEL4 {
public:
	GenericVessel (OBJHANDLE hVessel, int flightmodel, VesselDef &&d, const std::string &path)
	: VESSEL4 (hVessel, flightmodel), def (std::move(d)), defPath (path)
	{
		hash = Hash (def);
		ResolvePartFrames (def, &owners); // [parts] (positions in a part's frame -> the design frame; [m0] which part each is on)
		// [parts] "inertia": "auto": from the part's hulls
		mp = ComputeMassProps (def, [this](const Part &p, Vec3 &c, Mat3 &I) {
			std::string name = p.mesh.empty() ? std::string() : MeshName (p.mesh);
			bool ok = generic_parts::PartInertia (p, name, c, I);
			if (!ok) LOGOUT_WARN ("Vessel class %s: part %s: \"inertia\": \"auto\" has no solid to come from (no mesh or hulls): a point mass",
				def.className.c_str(), p.id.c_str());
			return ok;
		});
	}

	void clbkSetClassCaps (FILEHANDLE cfg) override;
	void clbkSaveState (FILEHANDLE scn) override;
	void clbkLoadStateEx (FILEHANDLE scn, void *status) override;
	void clbkPostCreation () override;
	void clbkPostStep (double simt, double simdt, double mjd) override;
	int clbkConsumeBufferedKey (DWORD key, bool down, char *kstate) override;
	bool clbkPlaybackEvent (double simt, double event_t, const char *event_type, const char *event) override;

	generic_vessel::Behaviour *GetBehaviour () { return behaviour.get(); }
	const VesselDef &GetDef () const { return def; } // [stacks]
	int MeshIndexOf (const std::string &part) const { auto it = meshIdx.find(part); return it == meshIdx.end() ? -1 : (int)it->second; } // [gizmo19]
	VesselStack *GetStack () { return stack.get(); } // [stacks]

	// ---- [logic] the logic script's hooks (GenericVesselLogic.cpp; the
	// logic lane). One call each; the post-creation, post-step and key
	// calls are in the behaviour's callbacks below, after the behaviour.
	void clbkPreStep (double simt, double simdt, double mjd) override
	{
		// [m2a] an engine lit below its lowest level runs at it (a kit engine's throttle range)
		for (const auto &m : minLevel) {
			double l = GetThrusterLevel(m.first);
			if (l > 0.0 && l < m.second) SetThrusterLevel(m.first, m.second);
		}
		UpdatePartDrag(); // [aero]
		UpdateFeeds(); // [impl13]
		UpdateDefaultTank(); // [impl18]
		if (stack) stack->PreStep(simdt); // [r19] (a crossfeed's feed tank filled for the coming step)
		if (logic) logic->PreStep(simt, simdt, mjd);
	}
	int clbkNavProcess (int mode) override { return logic ? logic->NavProcess(mode) : mode; }
	bool clbkDrawHUD (int mode, const HUDPAINTSPEC *hps, oapi::Sketchpad *skp) override
	{ bool r = VESSEL4::clbkDrawHUD(mode, hps, skp); if (logic) logic->DrawHUD(mode, hps, skp); return r; }
	void clbkRenderHUD (int mode, const HUDPAINTSPEC *hps, SURFHANDLE hTex) override
	{ VESSEL4::clbkRenderHUD(mode, hps, hTex); if (logic) logic->RenderHUD(mode, hps, hTex); }
	int clbkConsumeDirectKey (char *kstate) override { return logic ? logic->ConsumeDirectKey(kstate) : 0; }
	void clbkDockEvent (int dock, OBJHANDLE mate) override { if (logic) logic->DockEvent(dock, mate); }
	~GenericVessel () { panels.reset(); stack.reset(); } // [stacks] (before the definition it reads) [panels]
	int clbkGeneric (int msgid, int prm, void *context) override { return logic ? logic->Generic(msgid, prm, context) : 0; }

	// ---- [panels] the cockpit: the first view in the glass cockpit, the 2D panels (GenericPanel.cpp)
	bool clbkLoadGenericCockpit () override
	{
		VESSEL4::clbkLoadGenericCockpit();
		if (panels && panels->ApplyFirstView()) return true;
		if (def.cockpit.cameraPos) SetCameraOffset(P(*def.cockpit.cameraPos));
		if (def.cockpit.cameraDir) SetCameraDefaultDirection(Unit(*def.cockpit.cameraDir));
		return true;
	}
	bool clbkLoadPanel2D (int id, PANELHANDLE hPanel, DWORD viewW, DWORD viewH) override { return panels && panels->Load(id, hPanel, viewW, viewH); }
	bool clbkPanelMouseEvent (int id, int event, int mx, int my, void *context) override { return panels && panels->Mouse(id, event, mx, my, context); }
	bool clbkPanelRedrawEvent (int id, int event, SURFHANDLE surf, void *context) override { return panels && panels->Redraw(id, event, surf, context); }

private:
	// a design-frame position, about the centre of gravity
	VECTOR3 P (const Vec3 &v) const { return _V(v[0] - mp.cg[0], v[1] - mp.cg[1], v[2] - mp.cg[2]); }
	std::string MeshName (const std::string &mesh) const;
	void BuildAnimations ();
	// [m0] elements given in a part's frame: pinned to their parts (the core
	// stops thrusters, control surfaces and docks on a lost part by it), and
	// what the core does not do when the part is lost (airfoils removed,
	// docks undocked, attachments let go, lights out: UpdateLost)
	int PartIndex (const std::string &id) const;
	std::vector<std::string> PartChain (const std::string &id) const; // the part and those above it
	void PinElements ();
	void UpdateLost ();
	void PartLost (int part);
	// [aero] the parts' own drag, shielded along the ship's axis (generic_parts::Exposure) by
	// every part ahead, on this ship and on the ships docked to it (a stack); each part's
	// frontal drag acts on the stack's centre-of-gravity station (frontal pressure makes no
	// pitching moment: the bodies' and wings' airfoils carry those). Made again when the
	// docked set, a lost part or the stack's centre of gravity (0.25 m) changes.
	struct PartDragEl { int part; double factor; Vec3 at; bool refGiven; };
	std::vector<PartDragEl> partDrag;
	std::vector<generic_parts::Silhouette> partShape; // by part index: the hulls about the cg (vessel frame)
	std::string partDragSig;
	void UpdatePartDrag ();
	void AddDrag (const double *value, double factor, const VECTOR3 &at, int part);
	vdef::ElementParts owners;
	std::vector<char> partLost;          // by the definition's part index
	std::vector<int> partSlot;           // its part of the structure (-2: not looked up, -1: none)
	std::map<std::string, int> lightPart;// light id -> part index
	std::vector<int> dragPart;           // as aero.dragElements

	VesselDef def;
	std::string defPath, hash;
	MassProps mp;
	bool surfacesOn = false; // [r19] (accfix C, M1) the class starts with its control surfaces on (SurfacesOnAtStart)

	// id -> handle tables
	std::map<std::string, UINT> meshIdx;          // part id -> mesh index
	std::map<std::string, PROPELLANT_HANDLE> tankH;
	std::map<std::string, THRUSTER_HANDLE> thrusterH;
	std::vector<std::pair<THRUSTER_HANDLE, double>> minLevel; // [m2a] (thrusters.minLevel)
	struct TankParts { PROPELLANT_HANDLE h; std::vector<int> parts; std::string id; };
	std::vector<TankParts> tankParts;  // [impl13] the parts each store is in (by the definition's part index)
	std::vector<std::pair<THRUSTER_HANDLE, std::vector<PROPELLANT_HANDLE>>> feeds; // [impl13] (thrusters' "feed")
	bool TankGone (PROPELLANT_HANDLE h) const;
	void UpdateFeeds ();
	void UpdateDefaultTank (); // [impl18] (the instruments' main propellant: what the main engines draw from)
	std::map<std::string, UINT> animIdx;
	std::map<std::string, AIRFOILHANDLE> airfoilH;
	std::map<std::string, CTRLSURFHANDLE> surfaceH;
	std::map<std::string, DOCKHANDLE> dockH;
	std::map<std::string, ATTACHMENTHANDLE> attachH;
	std::map<std::string, BEACONLIGHTSPEC*> beaconH;
	std::map<std::string, LightEmitter*> lightH;
	std::map<std::string, THGROUP_HANDLE> userGroupH;
	std::map<std::string, std::string> meshFile;  // part id -> mesh file path (for group labels)

	// storage the API keeps pointers to
	std::deque<BEACONLIGHTSPEC> beaconSpec;
	std::deque<VECTOR3> vecStore;
	std::deque<std::vector<UINT>> groupStore;
	std::vector<std::unique_ptr<MGROUP_TRANSFORM>> transforms;
	std::deque<double> dragValue;
	std::deque<double> partDragValue; // [parts] (each part's drag element: 1)
	std::deque<double> levelValue;   // exhaust and stream levels driven by channels
	std::vector<generic_vessel::LevelSlot> levelSlots;

	std::unique_ptr<generic_vessel::Behaviour> behaviour; // (stage 2: made at the end of clbkSetClassCaps)

	// [logic] the logic script (none without a logic block); it reads and
	// writes the behaviour's channels
	struct Channels: generic_vessel::ChannelSource {
		GenericVessel *gv;
		bool GetChannel (const std::string &n, double &x) override { return gv->behaviour && gv->behaviour->Channel(n, x); }
		bool SetChannel (const std::string &n, double x) override { return gv->behaviour && gv->behaviour->SetChannel(n, x); }
	} logicChannels;
	std::unique_ptr<generic_vessel::VesselLogic> logic;
	std::unique_ptr<VesselStack> stack; // [stacks] the stack and the sequence (VesselStack.cpp; none without)
	std::unique_ptr<StandHold> standClamp; // [stages] held on a launch stand (StandHold.cpp; a STAND line)
	std::unique_ptr<generic_vessel::Panels> panels; // [panels] views and 2D panels (none without cockpit.views or panels)
};

std::string GenericVessel::MeshName (const std::string &mesh) const
{
	// beside the definition first, then Meshes/
	std::string dir = defPath.substr(0, defPath.find_last_of('/'));
	if (FileExists(dir + "/" + mesh + ".msh")) {
		std::string rel = "../" + dir + "/" + mesh; // (mesh names are relative to Meshes/)
		if (FileExists(g_pOrbiter->MeshPath(rel.c_str()))) return rel;
	}
	if (FileExists(g_pOrbiter->MeshPath(mesh.c_str()))) return mesh;
	return "";
}

void GenericVessel::clbkSetClassCaps (FILEHANDLE cfg)
{
	const char *cls = def.className.c_str();

	// ---- body
	if (def.size) SetSize(*def.size);
	if (def.clipRadius) SetClipRadius(*def.clipRadius);
	if (def.albedo) SetAlbedoRGB(V(*def.albedo));
	SetEnableFocus(def.meta.focusable);
	SetEmptyMass(mp.mass);
	SetPMI(_V(mp.pmi[0], mp.pmi[1], mp.pmi[2]));

	// ---- meshes ([parts] placed by position, rotation and scale; a mirror
	// part's the mirror image of its source's)
	for (const Part &p : def.parts) {
		const Part &d = DataOf(def, p);
		if (d.mesh.empty()) continue;
		std::string name = MeshName(d.mesh);
		if (name.empty()) {
			LOGOUT_ERR("Vessel class %s: part %s: mesh %s not found (Vessels/%s or Meshes/); the part has no mesh", cls, p.id.c_str(), d.mesh.c_str(), cls);
			continue;
		}
		Placement pl = PlacementOf(def, p);
		VECTOR3 ofs = P(pl.pos);
		UINT idx = AddMesh(name.c_str(), &ofs);
		SetMeshVisibilityMode(idx, VisMode(d.visibility));
		if (pl.mirrored || pl.scale != 1.0 || d.rot != Vec3{0, 0, 0}) {
			const Mat3 &R = pl.rot;
			if (!SetMeshTransform(idx, ofs, _M(R[0], R[1], R[2], R[3], R[4], R[5], R[6], R[7], R[8]), pl.scale))
				LOGOUT_WARN("Vessel class %s: part %s: the mesh transform was refused", cls, p.id.c_str());
		}
		if (d.collision == "none") vessel->SetMeshCollision(idx, 1);
		else if (d.collision == "hulls") {
			std::vector<std::vector<Vector>> hl;
			for (const auto &h : d.hulls) {
				hl.emplace_back();
				for (const Vec3 &q : h) hl.back().push_back(Vector(q[0], q[1], q[2]));
			}
			vessel->SetMeshCollision(idx, 2, &hl);
		}
		meshIdx[p.id] = idx;
		meshFile[p.id] = g_pOrbiter->MeshPath(name.c_str());
	}
	// [parts] the part tree as the structure (its joints break), when it has
	// two parts or more with mass and a mesh; else the automatic parts
	{
		structure::Explicit ex;
		std::map<std::string, unsigned> mi(meshIdx.begin(), meshIdx.end());
		if (generic_parts::MakeStructure(def, mp, mi, ex)) {
			vessel->SetExplicitStructure(&ex);
			LOGOUT("Vessel class %s: structure from the part tree (%d parts)", cls, (int)ex.parts.size());
		} else vessel->SetExplicitStructure(nullptr);
	}

	// ---- tanks
	for (const Tank &t : def.tanks)
		tankH[t.id] = CreatePropellantResource(t.capacity, t.capacity * t.initial, t.efficiency);
	// [impl13] the parts a store is in ("from": a kit tank's part; the attitude store's parts):
	// when they are all gone (jettisoned, broken off), its propellant went with them
	for (const Tank &t : def.tanks) {
		auto f = t.extra.find("from");
		if (f == t.extra.end()) continue;
		std::vector<int> parts;
		if (f->is_string()) parts.push_back(PartIndex(f->get<std::string>()));
		else if (f->is_array()) for (const auto &x : *f) if (x.is_string()) parts.push_back(PartIndex(x.get<std::string>()));
		parts.erase(std::remove(parts.begin(), parts.end(), -1), parts.end());
		if (!parts.empty()) tankParts.push_back({ tankH[t.id], parts, t.id });
	}

	// ---- thrusters, their flames and streams
	for (const Thruster &t : def.thrusters) {
		PROPELLANT_HANDLE ph = t.tank.empty() || !tankH.count(t.tank) ? NULL : tankH[t.tank]; // [r19] (a docked member's tank "<member>/<tank>": the stack feeds it)
		THRUSTER_HANDLE th = t.ispRef
			? CreateThruster(P(t.pos), Unit(t.dir), t.thrust, ph, t.isp, *t.ispRef, t.pRef)
			: CreateThruster(P(t.pos), Unit(t.dir), t.thrust, ph, t.isp);
		thrusterH[t.id] = th;
		if (t.minLevel > 0) minLevel.push_back({ th, t.minLevel }); // [m2a]
		{ // [impl13] "feed": the tanks it draws from in turn (the first not empty, nor gone)
			auto f = t.extra.find("feed");
			std::string xm, xt; // [r19] (a crossfed engine's feed is the stack's: VesselStack)
			if (f != t.extra.end() && f->is_array() && f->size() > 1 && !vdef::SplitMemberTank(t.tank, xm, xt)) {
				std::vector<PROPELLANT_HANDLE> l;
				for (const auto &x : *f) if (x.is_string() && tankH.count(x.get<std::string>())) l.push_back(tankH[x.get<std::string>()]);
				if (l.size() > 1) feeds.push_back({ th, l });
			}
		}
		for (const Exhaust &e : t.exhausts) {
			EXHAUSTSPEC es;
			memset(&es, 0, sizeof(es));
			es.th = th;
			VECTOR3 pos, ldir;
			if (e.pos) { pos = P(*e.pos); es.lpos = &pos; es.flags |= EXHAUST_CONSTANTPOS; }
			if (e.dir) { VECTOR3 u = Unit(*e.dir); ldir = -u; es.ldir = &ldir; es.flags |= EXHAUST_CONSTANTDIR; }
			es.lsize = e.length; es.wsize = e.width; es.lofs = e.offset; es.modulate = e.modulate;
			if (!e.texture.empty()) es.tex = oapiRegisterExhaustTexture((char*)e.texture.c_str());
			if (!e.level.empty()) { // (driven by a channel expression: the behaviour writes the slot)
				levelValue.push_back(0.0);
				es.level = &levelValue.back();
				levelSlots.push_back({e.level, "thrusters/" + t.id + "/exhausts/#" + std::to_string(&e - t.exhausts.data()) + "/level", es.level,
					owners.thrusters.count(t.id) ? PartIndex(owners.thrusters[t.id]) : -1}); // ([m0] its part)
			}
			AddExhaust(&es); // (copies the position and direction)
		}
		for (const Stream &s : t.streams) {
			PARTICLESTREAMSPEC ps = SpecOf(s.spec);
			if (!s.level.empty()) { // (driven by a channel expression: a stream of its own, at a fixed place)
				levelValue.push_back(0.0);
				levelSlots.push_back({s.level, "thrusters/" + t.id + "/streams/#" + std::to_string(&s - t.streams.data()) + "/level", &levelValue.back(),
					owners.thrusters.count(t.id) ? PartIndex(owners.thrusters[t.id]) : -1}); // ([m0] its part)
				VECTOR3 out = s.dir ? Unit(*s.dir) : -Unit(t.dir); // (the outflow direction)
				AddParticleStream(&ps, s.pos ? P(*s.pos) : P(t.pos), out, &levelValue.back());
				continue;
			}
			if (s.dir) LOGOUT_WARN("Vessel class %s: thruster %s: a stream's fixed direction is not supported (it follows the thruster; give it a \"level\" to fix it)", cls, t.id.c_str());
			if (s.pos) AddExhaustStream(th, P(*s.pos), &ps);
			else AddExhaustStream(th, &ps);
		}
	}

	// ---- thruster groups
	auto group = [&](const std::vector<std::string> &ids, THGROUP_TYPE type) -> THGROUP_HANDLE {
		if (ids.empty()) return NULL;
		std::vector<THRUSTER_HANDLE> h;
		for (const auto &id : ids) h.push_back(thrusterH[id]);
		return CreateThrusterGroup(h.data(), (int)h.size(), type);
	};
	group(def.groups.main, THGROUP_MAIN);
	group(def.groups.retro, THGROUP_RETRO);
	group(def.groups.hover, THGROUP_HOVER);
	for (int i = 0; i < 12; i++) {
		auto it = def.groups.rcs.find(RCS_GROUPS[i]);
		if (it != def.groups.rcs.end()) group(it->second, (THGROUP_TYPE)(THGROUP_ATT_PITCHUP + i));
	}
	for (const auto &u : def.groups.user) userGroupH[u.first] = group(u.second, THGROUP_USER);

	// ---- animations (before the control surfaces, which drive them)
	BuildAnimations();

	// ---- aero
	for (const Airfoil &a : def.aero.airfoils) {
		AIRFOILTABLE tbl;
		AIRFOILFLATPLATE fp;
		std::string err;
		AIRFOIL_ORIENTATION align = (a.orientation == "horizontal" ? LIFT_HORIZONTAL : LIFT_VERTICAL);
		int kind = AirfoilModelFromJson(a.model, tbl, fp, err);
		AIRFOILHANDLE h = NULL;
		if (a.model.value("type", "") == "lua") continue; // [logic] a function of the logic script: made by the logic
		if (kind == AIRFOILMODEL_TABLE) h = CreateAirfoilTable(align, P(a.ref), tbl, a.chord, a.area, a.aspect, &err);
		else if (kind == AIRFOILMODEL_FLATPLATE) h = CreateAirfoilFlatPlate(align, P(a.ref), fp, a.chord, a.area, a.aspect, &err);
		if (h) airfoilH[a.id] = h;
		else LOGOUT_WARN("Vessel class %s: airfoil %s is not created: %s", cls, a.id.c_str(), err.c_str());
	}
	static const char *ctrl[6] = {"elevator", "rudder", "aileron", "flap", "elevatortrim", "ruddertrim"};
	static const char *axes[5] = {"auto", "+y", "-y", "+x", "-x"};
	for (const Surface &s : def.aero.surfaces) {
		int type = 0, axis = 0;
		for (int i = 0; i < 6; i++) if (s.type == ctrl[i]) type = i;
		for (int i = 0; i < 5; i++) if (s.axis == axes[i]) axis = i;
		UINT anim = s.anim.empty() || !animIdx.count(s.anim) ? (UINT)-1 : animIdx[s.anim];
		surfaceH[s.id] = CreateControlSurface3((AIRCTRL_TYPE)type, s.area, s.dcl, P(s.ref), axis, s.delay, anim);
	}
	for (const DragElement &e : def.aero.dragElements) {
		dragPart.push_back(owners.dragElements.count(e.id) ? PartIndex(owners.dragElements[e.id]) : -1); // [m0]
		dragValue.push_back(e.value);
		AddDrag(&dragValue.back(), e.factor, P(e.ref), dragPart.back());
	}
	// [parts] each part's own drag (at its ref, the part's frame; default its
	// centre of gravity): lost with the part
	// [aero] shielded by the parts ahead, for every ship (made in UpdatePartDrag: the first step)
	partShape.assign(def.parts.size(), {});
	for (size_t i = 0; i < def.parts.size(); i++) {
		const Part &p = def.parts[i], &d = DataOf(def, p);
		Placement pl = PlacementOf(def, p);
		auto add = [&](const std::vector<Vec3> &pts) {
			std::vector<Vec3> h;
			for (const Vec3 &q : pts) { VECTOR3 v = P(pl.Apply(q)); h.push_back(Vec3{v.x, v.y, v.z}); }
			if (!h.empty()) partShape[i].hulls.push_back(std::move(h));
		};
		if (d.collision == "hulls") for (const auto &h : d.hulls) add(h);
		else if (d.collision != "none" && !d.mesh.empty()) {
			std::string name = MeshName(d.mesh);
			if (const Mesh *mesh = name.empty() ? nullptr : g_pOrbiter->LoadMeshGlobal(name.c_str()))
				for (const collision::Hull &h : collision::MeshHulls(name, *mesh)) {
					std::vector<Vec3> pts;
					for (const Vector &q : h.v) pts.push_back(Vec3{q.x, q.y, q.z});
					add(pts);
				}
		}
		if (!d.drag || d.drag->cw * d.drag->area <= 0) continue;
		Vec3 ref = d.drag->ref ? pl.Apply(*d.drag->ref) : mp.partCg[i];
		VECTOR3 at = P(ref);
		partDrag.push_back({(int)i, d.drag->cw * d.drag->area, Vec3{at.x, at.y, at.z}, d.drag->ref.has_value()});
	}
	const BodyAero &b = def.aero.body;
	if (b.cw) SetCW((*b.cw)[0], (*b.cw)[1], (*b.cw)[2], (*b.cw)[3]);
	if (b.wingAspect) SetWingAspect(*b.wingAspect);
	if (b.wingEffectiveness) SetWingEffectiveness(*b.wingEffectiveness);
	if (b.crossSections) SetCrossSections(V(*b.crossSections));
	if (b.rotDrag) SetRotDrag(V(*b.rotDrag));
	else { // [r19] (accfix C, B3) a Real or Future ship: damped as its level's calibration ship (LevelRotDrag)
		VECTOR3 cs;
		GetCrossSections(cs);
		Vec3 rd;
		if (LevelRotDrag(def, mp, cs.y, rd)) SetRotDrag(V(rd));
	}
	if (b.pitchMomentScale) SetPitchMomentScale(*b.pitchMomentScale);
	if (b.yawMomentScale) SetYawMomentScale(*b.yawMomentScale);
	if (b.trimScale) SetTrimScale(*b.trimScale);
	// [r19] (accfix C, M1) a Creator spaceplane: its control surfaces on from the start (a scenario's AFCMODE line, read
	// after this, still decides; clbkSaveState writes "AFCMODE 0" when they were switched off, so that it stays so)
	surfacesOn = SurfacesOnAtStart(def);
	if (surfacesOn) SetADCtrlMode(7);

	// ---- gear: the first touchdown set (the behaviour chooses by `when`
	// once the vessel's state is known: GenericBehaviour.cpp)
	if (!def.gear.sets.empty()) {
		const TouchdownSet &s = def.gear.sets[0];
		std::vector<TOUCHDOWNVTX> v(s.points.size());
		for (size_t i = 0; i < v.size(); i++) {
			const TouchdownPoint &p = s.points[i];
			v[i].pos = P(p.pos); v[i].stiffness = p.stiffness; v[i].damping = p.damping;
			v[i].mu = p.mu; v[i].mu_lng = p.muLng;
		}
		SetTouchdownPoints(v.data(), (DWORD)v.size());
	}
	if (def.gear.wheelBrake) SetMaxWheelbrakeForce(*def.gear.wheelBrake);
	if (def.gear.nosewheelSteering) SetNosewheelSteering(*def.gear.nosewheelSteering);

	// ---- docks, attachments
	for (const vdef::Dock &d : def.docks) {
		DOCKHANDLE h = CreateDock(P(d.pos), Unit(d.dir), Unit(d.rot));
		if (d.ids) {
			EnableIDS(h, true);
			if (d.idsChannel) SetIDSChannel(h, (DWORD)*d.idsChannel);
		}
		dockH[d.id] = h;
		if (vdef::stack::IsJointDock(d)) oapiSetAutoCapture(h, false); // [stacks] a joint: never captures (only its stack docks it)
	}
	for (const Attachment &a : def.attachments)
		attachH[a.id] = CreateAttachment(a.toParent, P(a.pos), Unit(a.dir), Unit(a.rot), a.tag.c_str(), a.loose);

	// ---- lights
	for (const vdef::Light &l : def.lights) {
		if (l.type == "beacon") {
			vecStore.push_back(P(l.pos));
			VECTOR3 *pos = &vecStore.back();
			vecStore.push_back(V(l.colour));
			VECTOR3 *col = &vecStore.back();
			DWORD shape = l.shape == "diffuse" ? BEACONSHAPE_DIFFUSE : l.shape == "star" ? BEACONSHAPE_STAR : BEACONSHAPE_COMPACT;
			beaconSpec.push_back({shape, pos, col, l.size, l.falloff, l.period, l.duration, l.tofs, l.on});
			AddBeacon(&beaconSpec.back());
			beaconH[l.id] = &beaconSpec.back();
		} else {
			COLOUR4 dc = {(float)l.diffuse[0], (float)l.diffuse[1], (float)l.diffuse[2], (float)l.diffuse[3]};
			COLOUR4 sc = {(float)l.specular[0], (float)l.specular[1], (float)l.specular[2], (float)l.specular[3]};
			COLOUR4 ac = {(float)l.ambient[0], (float)l.ambient[1], (float)l.ambient[2], (float)l.ambient[3]};
			LightEmitter *le = l.type == "spot"
				? AddSpotLight(P(l.pos), Unit(l.dir), l.range, l.attenuation[0], l.attenuation[1], l.attenuation[2], l.umbra * RAD, l.penumbra * RAD, dc, sc, ac)
				: AddPointLight(P(l.pos), l.range, l.attenuation[0], l.attenuation[1], l.attenuation[2], dc, sc, ac);
			if (!le) continue;
			le->SetIntensity(l.intensity);
			le->SetVisibility(l.visibility == "cockpit" ? LightEmitter::VIS_COCKPIT : l.visibility == "always" ? LightEmitter::VIS_ALWAYS : LightEmitter::VIS_EXTERNAL);
			le->Activate(l.on);
			lightH[l.id] = le;
		}
	}

	// ---- (fx lane) engine look, sound, lights and gimbals declared on the thrusters (VesselFx.cpp)
	vfx::ApplyDef(this, def, thrusterH, animIdx, defPath, [this](const Vec3 &v) { return P(v); });

	// ---- cockpit
	if (def.cockpit.cameraPos) SetCameraOffset(P(*def.cockpit.cameraPos));
	if (def.cockpit.cameraDir) SetCameraDefaultDirection(Unit(*def.cockpit.cameraDir));

	// ---- behaviour (stage 2)
	generic_vessel::Tables tb{&animIdx, &tankH, &thrusterH, &dockH, &beaconH, &lightH, &userGroupH, &dragValue, &levelSlots, mp.cg};
	partLost.assign(def.parts.size(), 0); // [m0]
	for (const auto &l : owners.lights) lightPart[l.first] = PartIndex(l.second);
	tb.partLost = &partLost; tb.lightPart = &lightPart; tb.dragPart = &dragPart;
	behaviour.reset(new generic_vessel::Behaviour(this, def, tb));
	behaviour->SetClassCaps();
	// ---- [logic] the logic block: the script, its "lua" airfoils and actions
	{
		generic_vessel::LogicIds ids;
		using LI = generic_vessel::LogicIds;
		LI::Copy(thrusterH, ids.thrusters); LI::Copy(tankH, ids.tanks); LI::Copy(dockH, ids.docks);
		LI::Copy(attachH, ids.attachments); LI::Copy(airfoilH, ids.airfoils); LI::Copy(surfaceH, ids.surfaces);
		LI::Copy(beaconH, ids.beacons); LI::Copy(lightH, ids.lights);
		LI::Copy(userGroupH, ids.userGroups); LI::CopyIdx(animIdx, ids.anims); LI::CopyIdx(meshIdx, ids.meshes);
		for (int i = 0; i < 3; i++) ids.cg[i] = mp.cg[i];
		logicChannels.gv = this;
		logic = generic_vessel::VesselLogic::Create(this, def, defPath, ids, &logicChannels);
		if (logic) behaviour->luaAction = [this](const std::string &fn, const std::string &action, bool playback) {
			logic->RunAction(fn, action, playback); };
		for (const auto &x : ids.airfoils) airfoilH[x.first] = (AIRFOILHANDLE)x.second;
	}

	// ---- [stacks] the stack and the sequence (VesselStack.cpp)
	stack.reset(VesselStack::Create(this, def, {&thrusterH, &dockH, &attachH, &userGroupH, &owners.thrusters, &tankH})); // ([impl18] which part each thruster is on) [r19] (the tanks: a crossfed engine's own)
	if (stack) {
		behaviour->stackChannel = [this](const std::string &n, double &x) { return stack->Channel(n, x); };
		behaviour->stackSetChannel = [this](const std::string &n, double x) { return stack->SetChannel(n, x); };
		behaviour->stackEffect = [this](const ActionEffect &e, bool playback) { stack->Effect(e, playback); };
	}

	// ---- [panels] the seat views and the 2D panels (GenericPanel.cpp): the first view is the cockpit camera
	if (def.cockpit.extra.contains("views") || def.cockpit.extra.contains("panels")) {
		panels = std::make_unique<generic_vessel::Panels>(this, def, behaviour.get(), mp.cg);
		panels->ApplyFirstView();
	}

	// [impl18] no wheels (a capsule, a lander): at rest in contact below 1 m/s it counts as landed
	if (!def.gear.wheelBrake && !def.gear.nosewheelSteering) vessel->restSpeed = 1.0;
	LOGOUT("Vessel class %s: built from %s (%d parts, %d tanks, %d thrusters; empty mass %g kg, CG [%g %g %g])",
		cls, defPath.c_str(), (int)def.parts.size(), (int)def.tanks.size(), (int)def.thrusters.size(),
		mp.mass, mp.cg[0], mp.cg[1], mp.cg[2]);
}

// [m0] elements in a part's frame --------------------------------------

int GenericVessel::PartIndex (const std::string &id) const
{
	for (size_t i = 0; i < def.parts.size(); i++) if (def.parts[i].id == id) return (int)i;
	return -1;
}

std::vector<std::string> GenericVessel::PartChain (const std::string &id) const
{
	std::vector<std::string> c;
	for (const Part *p = def.FindPart(id); p && c.size() <= def.parts.size(); p = p->parent.empty() ? nullptr : def.FindPart(p->parent))
		c.push_back(p->id);
	return c;
}

void GenericVessel::PinElements ()
{
	if (owners.Empty()) return;
	for (const auto &x : owners.thrusters) { auto h = thrusterH.find(x.first); if (h != thrusterH.end()) vessel->PinElementPart(h->second, PartChain(x.second)); }
	for (const auto &x : owners.docks) { auto h = dockH.find(x.first); if (h != dockH.end()) vessel->PinElementPart(h->second, PartChain(x.second)); }
	for (const auto &x : owners.attachments) { auto h = attachH.find(x.first); if (h != attachH.end()) vessel->PinElementPart(h->second, PartChain(x.second)); }
	for (const auto &x : owners.surfaces) { auto h = surfaceH.find(x.first); if (h != surfaceH.end()) vessel->PinElementPart(h->second, PartChain(x.second)); }
}

void GenericVessel::UpdateLost ()
{
	if (owners.Empty() || !vessel->DamageVersion()) return; // (nothing broken off: the structure need not exist)
	if (partSlot.size() != def.parts.size()) partSlot.assign(def.parts.size(), -2);
	const structure::Model &sm = vessel->Structure();
	for (size_t i = 0; i < def.parts.size(); i++) {
		if (partSlot[i] == -2) {
			partSlot[i] = -1;
			for (const std::string &n : PartChain(def.parts[i].id)) { int j = sm.PartNamed(n); if (j >= 0) { partSlot[i] = j; break; } }
		}
		bool lost = partSlot[i] > 0 && vessel->PartLost(partSlot[i]);
		if (lost && !partLost[i]) { partLost[i] = 1; PartLost((int)i); }
	}
}

// [aero] a vessel's definition ship (nullptr: another kind)
static GenericVessel *AsGeneric (VESSEL *v)
{
	return v && v->Version() >= 2 ? dynamic_cast<GenericVessel*>(static_cast<VESSEL2*>(v)) : nullptr;
}

// a drag element on a part: pinned to it, so the core counts it lost with that part and no other
// (a part's drag acts at the stack's centre-of-gravity station, inside some other part - by its
// position the core would take it for that part's: a radial booster's decoupler near the axis
// took the whole core's drag with it when it was jettisoned)
void GenericVessel::AddDrag (const double *value, double factor, const VECTOR3 &at, int part)
{
	const void *e = vessel->CreateVariableDragElement(value, factor, Vector(at.x, at.y, at.z));
	if (part >= 0 && part < (int)def.parts.size()) vessel->PinElementPart(e, PartChain(def.parts[part].id));
}

// [aero] the parts' own drag: shielded along the axis by the stack's parts ahead
void GenericVessel::UpdatePartDrag ()
{
	if (partDrag.empty()) return;
	// the docked set (through every dock) and its centre of gravity, in this ship's frame
	MATRIX3 Rs; VECTOR3 ps;
	GetRotationMatrix(Rs); GetGlobalPos(ps);
	std::vector<VESSEL*> set{this};
	for (size_t k = 0; k < set.size(); k++)
		for (UINT d = 0; d < set[k]->DockCount(); d++) {
			OBJHANDLE h = set[k]->GetDockStatus(set[k]->GetDockHandle(d));
			VESSEL *v = h ? oapiGetVesselInterface(h) : nullptr;
			if (v && std::find(set.begin(), set.end(), v) == set.end()) set.push_back(v);
		}
	double M = 0; VECTOR3 c{0, 0, 0};
	std::ostringstream sig;
	for (VESSEL *v : set) {
		VECTOR3 pv; v->GetGlobalPos(pv);
		double m = v->GetMass();
		c += tmul(Rs, pv - ps) * m, M += m;
		sig << (const void *)v->GetHandle() << ':';
		if (GenericVessel *g = AsGeneric(v)) for (char l : g->partLost) sig << (int)l;
		sig << ';';
	}
	if (M > 0) c /= M;
	sig << std::lround(c.z / 0.25);
	if (sig.str() == partDragSig) return;
	partDragSig = sig.str();
	// the silhouettes: this ship's parts, then the docked ships' (moved into this frame)
	std::vector<generic_parts::Silhouette> sil;
	for (size_t i = 0; i < partShape.size(); i++) sil.push_back(i < partLost.size() && partLost[i] ? generic_parts::Silhouette{} : partShape[i]);
	for (VESSEL *v : set) {
		GenericVessel *g = v == this ? nullptr : AsGeneric(v);
		if (!g) continue;
		MATRIX3 Rg; VECTOR3 pg;
		g->GetRotationMatrix(Rg); g->GetGlobalPos(pg);
		for (size_t i = 0; i < g->partShape.size(); i++) {
			if (i < g->partLost.size() && g->partLost[i]) continue;
			generic_parts::Silhouette s;
			for (const auto &h : g->partShape[i].hulls) {
				s.hulls.emplace_back();
				for (const Vec3 &q : h) { VECTOR3 w = tmul(Rs, mul(Rg, _V(q[0], q[1], q[2])) + pg - ps); s.hulls.back().push_back(Vec3{w.x, w.y, w.z}); }
			}
			sil.push_back(std::move(s));
		}
	}
	std::vector<double> f = generic_parts::Exposure(sil);
	// made again: the definition's drag elements as they were, the parts' at their exposure
	ClearVariableDragElements();
	for (size_t i = 0; i < def.aero.dragElements.size() && i < dragValue.size(); i++)
		AddDrag(&dragValue[i], def.aero.dragElements[i].factor, P(def.aero.dragElements[i].ref), i < dragPart.size() ? dragPart[i] : -1);
	partDragValue.clear();
	double front = 0, all = 0;
	for (const PartDragEl &e : partDrag) {
		bool lost = e.part < (int)partLost.size() && partLost[e.part];
		double x = lost ? 0.0 : f[e.part];
		partDragValue.push_back(x);
		VECTOR3 at = e.refGiven ? _V(e.at[0], e.at[1], e.at[2]) : _V(e.at[0], e.at[1], c.z);
		AddDrag(&partDragValue.back(), e.factor, at, e.part);
		front += e.factor * x, all += lost ? 0.0 : e.factor;
	}
	LOGOUT("Vessel %s: the parts' drag (cw x area) %.3f m^2 of %.3f, shielded along the axis (%d ships docked)", GetName(), front, all, (int)set.size() - 1);
}

bool GenericVessel::TankGone (PROPELLANT_HANDLE h) const
{
	for (const TankParts &tp : tankParts) {
		if (tp.h != h) continue;
		for (int p : tp.parts) if (p >= (int)partLost.size() || !partLost[p]) return false;
		return true;
	}
	return false;
}

// [impl13] a thruster drawing from several tanks in turn: from the first not empty, nor gone
void GenericVessel::UpdateFeeds ()
{
	for (const auto &f : feeds) {
		PROPELLANT_HANDLE cur = GetThrusterResource(f.first);
		if (cur && GetPropellantMass(cur) > 0 && !TankGone(cur)) continue;
		for (PROPELLANT_HANDLE h : f.second)
			if (GetPropellantMass(h) > 0 && !TankGone(h)) { if (h != cur) SetThrusterResource(f.first, h); break; }
	}
}

// [impl18] the panel's MAIN PROP gauge shows the default tank: the one the main engines draw from
// (the burning one with the most thrust; none burning: the strongest that still has its tank), not
// the first store made (a kit ship's pod RCS store)
void GenericVessel::UpdateDefaultTank ()
{
	DWORD n = GetGroupThrusterCount(THGROUP_MAIN);
	if (!n || tankH.size() < 2) return;
	PROPELLANT_HANDLE best = nullptr;
	double bestBurn = 0.0, bestMax = 0.0;
	for (DWORD i = 0; i < n; i++) {
		THRUSTER_HANDLE th = GetGroupThruster(THGROUP_MAIN, i);
		PROPELLANT_HANDLE r = th ? GetThrusterResource(th) : nullptr;
		if (!r || TankGone(r) || GetPropellantMass(r) <= 0.0) continue;
		double F = GetThrusterMax0(th), burn = GetThrusterLevel(th) * F;
		if (burn > bestBurn || (bestBurn <= 0.0 && burn <= 0.0 && F > bestMax)) best = r, bestBurn = std::max(bestBurn, burn), bestMax = std::max(bestMax, F);
	}
	if (best && best != GetDefaultPropellantResource()) SetDefaultPropellantResource(best);
}

void GenericVessel::PartLost (int part)
{
	const std::string &id = def.parts[part].id;
	LOGOUT("Vessel %s (%s): part %s lost: the elements on it stop", GetName(), def.className.c_str(), id.c_str());
	auto on = [&](const std::map<std::string, std::string> &m, const std::string &el) {
		auto it = m.find(el);
		return it != m.end() && PartIndex(it->second) == part;
	};
	for (const vdef::Light &l : def.lights) {
		if (!on(owners.lights, l.id)) continue;
		auto b = beaconH.find(l.id); if (b != beaconH.end()) b->second->active = false;
		auto e = lightH.find(l.id); if (e != lightH.end()) e->second->Activate(false);
	}
	for (const Airfoil &a : def.aero.airfoils) {
		if (!on(owners.airfoils, a.id)) continue;
		auto h = airfoilH.find(a.id);
		if (h != airfoilH.end()) { DelAirfoil(h->second); airfoilH.erase(h); }
	}
	for (size_t i = 0; i < def.aero.dragElements.size() && i < dragValue.size(); i++)
		if (i < dragPart.size() && dragPart[i] == part) dragValue[i] = 0.0;
	// [impl13] a store whose parts have all gone: its propellant went with them
	for (const TankParts &tp : tankParts) {
		if (std::find(tp.parts.begin(), tp.parts.end(), part) == tp.parts.end() || !TankGone(tp.h)) continue;
		double m = GetPropellantMass(tp.h);
		if (m > 0) LOGOUT("Vessel %s: tank %s went with its part (%.0f kg of propellant)", GetName(), tp.id.c_str(), m);
		SetPropellantMass(tp.h, 0.0);
	}
	for (const vdef::Dock &d : def.docks) {
		if (!on(owners.docks, d.id)) continue;
		auto h = dockH.find(d.id);
		if (h == dockH.end() || !GetDockStatus(h->second)) continue;
		for (UINT k = 0; k < DockCount(); k++) if (GetDockHandle(k) == h->second) { Undock(k); break; }
	}
	for (const Attachment &a : def.attachments) {
		if (!on(owners.attachments, a.id)) continue;
		auto h = attachH.find(a.id);
		if (h == attachH.end()) continue;
		OBJHANDLE mate = GetAttachmentStatus(h->second);
		if (!mate) continue;
		if (!a.toParent) DetachChild(h->second);
		else if (VESSEL *pv = oapiGetVesselInterface(mate)) // (the parent lets go of us)
			for (DWORD k = 0; k < pv->AttachmentCount(false); k++) {
				ATTACHMENTHANDLE ph = pv->GetAttachmentHandle(false, k);
				if (pv->GetAttachmentStatus(ph) == GetHandle()) { pv->DetachChild(ph); break; }
			}
	}
}

void GenericVessel::BuildAnimations ()
{
	std::map<std::string, ANIMATIONCOMPONENT_HANDLE> compH;
	struct Pending { UINT anim; const AnimComponent *c; };
	std::vector<Pending> pending;
	for (const Animation &a : def.animations) {
		UINT ai = CreateAnimation(a.initial);
		animIdx[a.id] = ai;
		for (const AnimComponent &c : a.components) pending.push_back({ai, &c});
	}
	// parents before children (a parent may come later in the file)
	while (!pending.empty()) {
		size_t before = pending.size();
		for (size_t i = 0; i < pending.size(); ) {
			const AnimComponent &c = *pending[i].c;
			if (!c.parent.empty() && !compH.count(c.parent)) { i++; continue; }
			UINT mesh = (UINT)-1;
			bool ok = true;
			if (!c.part.empty()) {
				auto m = meshIdx.find(c.part);
				if (m == meshIdx.end()) ok = false; // (its mesh is missing: logged)
				else mesh = m->second;
			}
			if (ok) {
				groupStore.emplace_back(c.groups.begin(), c.groups.end());
				std::vector<UINT> &g = groupStore.back();
				if (!c.groupLabels.empty()) { // mesh group LABELs: from the part's mesh file
					static std::map<std::string, std::map<std::string, int>> labelCache;
					const std::string &file = meshFile[c.part];
					auto lc = labelCache.find(file);
					if (lc == labelCache.end()) lc = labelCache.emplace(file, ReadMeshGroupLabels(file)).first;
					for (const auto &l : c.groupLabels) {
						auto gi = lc->second.find(l);
						if (gi != lc->second.end()) g.push_back((UINT)gi->second);
						else LOGOUT_WARN("Vessel class %s: animation component of part %s: the mesh %s has no group labelled \"%s\"",
							def.className.c_str(), c.part.c_str(), file.c_str(), l.c_str());
					}
				}
				UINT *gp = g.empty() ? nullptr : g.data();
				MGROUP_TRANSFORM *t;
				if (c.type == "rotate") t = new MGROUP_ROTATE(mesh, gp, (UINT)g.size(), V(c.ref), Unit(c.axis), (float)(c.angle * RAD));
				else if (c.type == "scale") t = new MGROUP_SCALE(mesh, gp, (UINT)g.size(), V(c.ref), V(c.scale));
				else t = new MGROUP_TRANSLATE(mesh, gp, (UINT)g.size(), V(c.shift));
				transforms.emplace_back(t);
				ANIMATIONCOMPONENT_HANDLE parent = c.parent.empty() ? NULL : compH[c.parent];
				ANIMATIONCOMPONENT_HANDLE h = AddAnimationComponent(pending[i].anim, c.range[0], c.range[1], t, parent);
				if (!c.id.empty()) compH[c.id] = h;
			}
			pending.erase(pending.begin() + i);
		}
		if (pending.size() == before) break; // (unresolved parents: the validator reports them)
	}
}

void GenericVessel::clbkSaveState (FILEHANDLE scn)
{
	VESSEL4::clbkSaveState(scn); // (the core's lines, without PRPLEVEL and THLEVEL: see Vessel::idState)
	char line[256];
	snprintf(line, sizeof(line), "  DEFHASH %s", hash.c_str());
	oapiWriteLine(scn, line);
	if (surfacesOn && !GetADCtrlMode()) oapiWriteLine(scn, (char*)"  AFCMODE 0"); // [r19] (accfix C, M1) (switched off: the core writes only a mode that is on)
	for (const Tank &t : def.tanks) {
		snprintf(line, sizeof(line), "  TANK %s %.6g", t.id.c_str(), GetPropellantMass(tankH[t.id]) / std::max(t.capacity, 1e-30));
		if (t.capacity > 0) oapiWriteLine(scn, line);
	}
	for (const Thruster &t : def.thrusters) {
		double lvl = vessel->m_thruster.empty() ? 0.0 : ((ThrustSpec*)thrusterH[t.id])->level_permanent;
		if (lvl == 0.0) continue;
		snprintf(line, sizeof(line), "  THRUST %s %.6g", t.id.c_str(), lvl);
		oapiWriteLine(scn, line);
	}
	if (behaviour) behaviour->SaveState(scn); // ANIM, SWITCH, STATE
	if (stack) stack->SaveState(scn); // [stacks] STACK, STACK_LIT, STACK_SHIP, STAGE_STEP
	if (standClamp) standClamp->SaveState(scn); // [stages] STAND
	if (logic) logic->SaveState(scn); // [logic] the script's own lines (savestate)
}

void GenericVessel::clbkLoadStateEx (FILEHANDLE scn, void *status)
{
	VESSELSTATUS2 *vs = (VESSELSTATUS2*)status;
	std::vector<VESSELSTATUS2::FUELSPEC> fuel;
	std::vector<VESSELSTATUS2::THRUSTSPEC> thrust;
	const char *cls = def.className.c_str();
	char *line;
	while (oapiReadScenario_nextline(scn, line)) {
		char key[32] = "", id[128] = "";
		double v = 0;
		int n = sscanf(line, " %31s %127s %lf", key, id, &v);
		if (n >= 2 && !strcmp(key, "DEFHASH")) {
			if (hash != id)
				LOGOUT_WARN("Vessel %s (%s): the class definition changed since the scenario was saved (DEFHASH %s, now %s): its state is applied by id",
					GetName(), cls, id, hash.c_str());
		} else if (n == 3 && !strcmp(key, "TANK")) {
			DWORD i = 0;
			bool found = false;
			for (; i < def.tanks.size(); i++) if (def.tanks[i].id == id) { found = true; break; }
			if (found) fuel.push_back({i, v});
			else LOGOUT_WARN("Vessel %s (%s): no tank \"%s\" in the definition (line skipped)", GetName(), cls, id);
		} else if (n == 3 && !strcmp(key, "THRUST")) {
			DWORD i = 0;
			bool found = false;
			for (; i < def.thrusters.size(); i++) if (def.thrusters[i].id == id) { found = true; break; }
			if (found) thrust.push_back({i, v});
			else LOGOUT_WARN("Vessel %s (%s): no thruster \"%s\" in the definition (line skipped)", GetName(), cls, id);
		} else if (behaviour && behaviour->ParseLine(line)) { // (ANIM, SWITCH, STATE, an animation's legacy key)
		} else if (stack && stack->ParseLine(line)) { // [stacks] (STACK, STACK_LIT, STACK_SHIP, STAGE_STEP)
		} else if (std::string sn; StandHold::ParseLine(line, sn)) { // [stages] STAND <stand>
			standClamp.reset(new StandHold(this, sn));
		} else if (logic && logic->LoadStateLine(line)) { // [logic] the script's own lines (loadstate)
		} else {
			ParseScenarioLineEx(line, status); // (the core's lines, the old index lines too)
		}
	}
	// [kit] [catalogue] A tank the scenario does not name by id (TANK <id>) keeps the definition's
	// `initial` fill - also when the scenario has no tank line at all. The core's VS_FUELRESET (every
	// tank a scenario does not list is emptied) is the classic PRPLEVEL convention: it still holds when
	// the scenario has such an index line. Vessels without a definition never come here.
	if (!vs->nfuel) vs->flag &= ~VS_FUELRESET;
	// (the id lines after any PRPLEVEL / THLEVEL index lines: they win)
	if (!fuel.empty()) {
		VESSELSTATUS2::FUELSPEC *f = new VESSELSTATUS2::FUELSPEC[vs->nfuel + fuel.size()];
		for (DWORD i = 0; i < vs->nfuel; i++) f[i] = vs->fuel[i];
		for (size_t i = 0; i < fuel.size(); i++) f[vs->nfuel + i] = fuel[i];
		if (vs->nfuel) delete []vs->fuel;
		vs->fuel = f;
		vs->nfuel += (DWORD)fuel.size();
	}
	if (!thrust.empty()) {
		VESSELSTATUS2::THRUSTSPEC *t = new VESSELSTATUS2::THRUSTSPEC[vs->nthruster + thrust.size()];
		for (DWORD i = 0; i < vs->nthruster; i++) t[i] = vs->thruster[i];
		for (size_t i = 0; i < thrust.size(); i++) t[vs->nthruster + i] = thrust[i];
		if (vs->nthruster) delete []vs->thruster;
		vs->thruster = t;
		vs->nthruster += (DWORD)thrust.size();
	}
}

void GenericVessel::clbkPostCreation ()
{
	PinElements (); // [m0]
	UpdateLost ();
	if (behaviour) behaviour->PostCreation();
	if (logic) logic->PostCreation(); // [logic]
	if (stack) stack->PostCreation(); // [stacks] (the members made and docked, or found)
	if (standClamp) standClamp->PostCreation(); // [stages] (set on the stand, held)
}

void GenericVessel::clbkPostStep (double simt, double simdt, double mjd)
{
	UpdateLost (); // [m0]
	if (behaviour) behaviour->PostStep(simt, simdt);
	if (logic) logic->PostStep(simt, simdt, mjd); // [logic]
	if (stack) stack->PostStep(simt, simdt); // [stacks] the sequence, the stages following the ship
	if (standClamp) standClamp->PostStep(simt, simdt); // [stages] (released once it lifts)
}

int GenericVessel::clbkConsumeBufferedKey (DWORD key, bool down, char *kstate)
{
	if (behaviour && behaviour->ConsumeBufferedKey(key, down, kstate)) return 1;
	if (stack && stack->ConsumeKey(key, down, kstate)) return 1; // [stacks] the Stage key (Space)
	if (standClamp && standClamp->ConsumeKey(key, down, kstate)) return 1; // [impl16] (no sequence: Space lets go of the stand)
	return logic ? logic->ConsumeBufferedKey(key, down, kstate) : 0; // [logic] after the definition's actions
}

bool GenericVessel::clbkPlaybackEvent (double simt, double event_t, const char *event_type, const char *event)
{
	if (stack && stack->PlaybackEvent(event_type, event)) return true; // [stacks] (JETTISON)
	return behaviour ? behaviour->PlaybackEvent(event_type, event) : false;
}

// =======================================================================

namespace generic_vessel {

// The GenericVessel's behaviour, if hVessel is one
static Behaviour *Of (OBJHANDLE hVessel)
{
	if (!hVessel || !g_psys || !g_psys->isVessel((Vessel*)hVessel)) return nullptr;
	Vessel *vs = (Vessel*)hVessel;
	if (!vs->DefCreated()) return nullptr;
	return static_cast<GenericVessel*>(vs->GetModuleInterface())->GetBehaviour();
}

bool GetChannel (OBJHANDLE hVessel, const char *name, double &value)
{
	Behaviour *b = Of(hVessel);
	return b && name && b->Channel(name, value);
}

bool SetChannel (OBJHANDLE hVessel, const char *name, double value)
{
	Behaviour *b = Of(hVessel);
	return b && name && b->SetChannel(name, value);
}

bool RunAction (OBJHANDLE hVessel, const char *id)
{
	Behaviour *b = Of(hVessel);
	return b && id && b->RunAction(id);
}

std::vector<std::string> ArmedActions (OBJHANDLE hVessel)
{
	Behaviour *b = Of(hVessel);
	return b ? b->ArmedWords() : std::vector<std::string>();
}

bool KeyHelp (OBJHANDLE hVessel, std::vector<std::pair<std::string, std::string>> &rows)
{
	Behaviour *b = Of(hVessel);
	if (!b) return false;
	rows = b->KeyHelp();
	if (VesselStack *st = static_cast<GenericVessel*>(((Vessel*)hVessel)->GetModuleInterface())->GetStack()) st->KeyHelp(rows); // [stacks]
	return true;
}

// [stacks] a definition vessel's definition
const VesselDef *DefOf (OBJHANDLE hVessel)
{
	if (!hVessel || !g_psys || !g_psys->isVessel((Vessel*)hVessel)) return nullptr;
	Vessel *vs = (Vessel*)hVessel;
	if (!vs->DefCreated()) return nullptr;
	return &static_cast<GenericVessel*>(vs->GetModuleInterface())->GetDef();
}

int PartMeshIndex (OBJHANDLE hVessel, const std::string &part) // [gizmo19]
{
	if (!DefOf(hVessel)) return -1;
	return static_cast<GenericVessel*>(((Vessel*)hVessel)->GetModuleInterface())->MeshIndexOf(part);
}

static std::map<std::string, std::string> &ClassOverrides () // [basebuilder]
{
	static std::map<std::string, std::string> m;
	return m;
}

void SetClassOverride (const std::string &cls, const std::string &defPath)
{
	ClassOverrides ()[cls] = defPath;
}

void ClearClassOverrides ()
{
	ClassOverrides ().clear ();
}

bool HasClassOverride (const std::string &cls, std::string *defPath)
{
	auto it = ClassOverrides ().find (cls);
	if (it == ClassOverrides ().end ()) return false;
	if (defPath) *defPath = it->second;
	return true;
}

std::string DefPath (const char *classname)
{
	if (!classname || !*classname) return "";
	{
		std::string ov;
		if (HasClassOverride (classname, &ov)) return ov; // [basebuilder] (a world's snapshot of the design)
		// (a member class of a staged ship, "Cls/S1": in its ship's snapshot)
		std::string cls (classname);
		size_t sl = cls.find ('/');
		if (sl != std::string::npos && HasClassOverride (cls.substr (0, sl), &ov)) {
			std::string m = (std::filesystem::path (ov).parent_path () / cls.substr (sl + 1) / "vessel.def").generic_string ();
			if (FileExists (m.c_str ())) return m;
		}
	}
	char buf[512];
	snprintf(buf, sizeof(buf), "Vessels/%s/vessel.def", classname);
	orbiter::platform::ResolvePathInPlace(buf);
	if (FileExists(buf)) return std::string(buf);
	// further folders of definitions, ORBITER_VESSEL_PATH (':' or ';' between them;
	// relative to the Orbiter folder): the tests' own (TestVessels), kept out of
	// Vessels/ so that only real ships are listed and installed
	static const std::vector<std::string> extra = [] {
		std::vector<std::string> dirs;
		const char *e = getenv("ORBITER_VESSEL_PATH");
		std::string s = e ? e : "", d;
		std::stringstream ss(s);
		while (std::getline(ss, d, s.find(';') != std::string::npos ? ';' : ':')) {
			while (!d.empty() && (d.back() == '/' || d.back() == '\\')) d.pop_back();
			if (d.empty()) continue;
			std::error_code ec; // (a mesh beside a definition is named relative to Meshes/: the folder must be relative)
			if (std::filesystem::path(d).is_absolute()) d = std::filesystem::relative(d, std::filesystem::current_path(ec), ec).generic_string();
			if (!d.empty()) dirs.push_back(d);
		}
		return dirs;
	}();
	for (const auto &dir : extra) {
		snprintf(buf, sizeof(buf), "%s/%s/vessel.def", dir.c_str(), classname);
		orbiter::platform::ResolvePathInPlace(buf);
		if (FileExists(buf)) return std::string(buf);
	}
	return std::string();
}

// [creator] the editor's unsaved definitions, by file
static std::map<std::string, std::string> &DefOverrides ()
{
	static std::map<std::string, std::string> m;
	return m;
}

void SetDefOverride (const std::string &defpath, const std::string &text)
{
	if (text.empty()) DefOverrides().erase(defpath);
	else DefOverrides()[defpath] = text;
}

VESSEL *Create (OBJHANDLE hVessel, int flightmodel, const std::string &defpath)
{
	VesselDef def;
	std::vector<Finding> f;
	auto ov = DefOverrides().find(defpath); // [creator]
	bool ok = ov != DefOverrides().end() ? Parse(ov->second, def, f) : ParseFile(defpath, def, f);
	if (ok) Validate(def, f);
	for (const auto &x : f)
		if (x.level == Finding::ERROR) LOGOUT_ERR("%s: %s", defpath.c_str(), ToString(x).c_str());
		else if (x.level == Finding::WARNING) LOGOUT_WARN("%s: %s", defpath.c_str(), ToString(x).c_str());
		else LOGOUT_FINE("%s: %s", defpath.c_str(), ToString(x).c_str());
	if (!ok || HasErrors(f)) {
		LOGOUT_ERR("%s: the vessel definition has errors; the vessel is created without it", defpath.c_str());
		return nullptr;
	}
	return new GenericVessel(hVessel, flightmodel, std::move(def), defpath);
}

void Destroy (VESSEL *v)
{
	delete static_cast<GenericVessel*>(v);
}

} // namespace generic_vessel

// The API (OrbiterAPI.h): a definition vessel's channels and actions; a module
// vessel answers them through clbkGeneric (VMSG_CHANNEL_GET/SET, VMSG_ACTION)
static VESSEL3 *ModuleVessel (OBJHANDLE hVessel)
{
	if (!hVessel || !g_psys || !g_psys->isVessel((Vessel*)hVessel)) return nullptr;
	Vessel *vs = (Vessel*)hVessel;
	if (vs->DefCreated()) return nullptr;
	VESSEL *v = vs->GetModuleInterface();
	return v && v->Version() >= 2 ? (VESSEL3*)v : nullptr;
}

DLLEXPORT bool oapiVesselChannel (OBJHANDLE hVessel, const char *name, double *value)
{
	double v = 0;
	if (!generic_vessel::GetChannel(hVessel, name, v)) {
		VESSEL3 *m = ModuleVessel(hVessel);
		if (!m || !name) return false;
		VESSELCHANNEL c = { name, 0.0 };
		if (m->clbkGeneric(VMSG_CHANNEL_GET, 0, &c) != 1) return false;
		v = c.value;
	}
	if (value) *value = v;
	return true;
}

DLLEXPORT bool oapiSetVesselChannel (OBJHANDLE hVessel, const char *name, double value)
{
	if (generic_vessel::SetChannel(hVessel, name, value)) return true;
	VESSEL3 *m = ModuleVessel(hVessel);
	if (!m || !name) return false;
	VESSELCHANNEL c = { name, value };
	return m->clbkGeneric(VMSG_CHANNEL_SET, 0, &c) == 1;
}

DLLEXPORT bool oapiVesselAction (OBJHANDLE hVessel, const char *action)
{
	if (generic_vessel::RunAction(hVessel, action)) return true;
	VESSEL3 *m = ModuleVessel(hVessel);
	return m && action && m->clbkGeneric(VMSG_ACTION, 0, (void*)action) == 1;
}
