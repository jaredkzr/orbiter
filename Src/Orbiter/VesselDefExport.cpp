// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The vessel definition exporter (plan stage 0): any live vessel, written as
// a vessel definition (Doc/VesselDef.md) through the vessel's getters.
// What the getters cannot give (a module's behaviour, values bound by
// pointer, airfoil coefficient functions) is listed in the notes.

#include "Vessel.h"
#include "VesselDef.h"
#include <functional>
#include "VesselDefAero.h"
#include "VesselFx.h" // (fx lane)
#include "VesselDefExpr.h"
#include "Orbiter.h"
#include "Log.h"
#include "Config.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <set>
#include <sstream>

using namespace vdef;

extern Orbiter *g_pOrbiter;

namespace {

Vec3 V3 (const VECTOR3 &v) { return {v.x, v.y, v.z}; }

// values stored as float in Orbiter (animation angles, ...): 7 digits
double Round7 (double v)
{
	if (v == 0.0 || !std::isfinite(v)) return v;
	double e = std::floor(std::log10(std::fabs(v)));
	double s = std::pow(10.0, 6.0 - e);
	return std::round(v * s) / s;
}
Vec3 Round7 (const Vec3 &v) { return {Round7(v[0]), Round7(v[1]), Round7(v[2])}; }

std::string VisName (WORD m)
{
	// '+'-joined flags (Doc/VesselDef.md): external, cockpit, vc, extpass;
	// always = external+cockpit, never = none
	if (!(m & ~MESHVIS_EXTPASS)) return (m & MESHVIS_EXTPASS) ? "never+extpass" : "never";
	std::string s;
	auto add = [&](const char *f) { if (!s.empty()) s += "+"; s += f; };
	if ((m & MESHVIS_ALWAYS) == MESHVIS_ALWAYS) add("always");
	else if (m & MESHVIS_EXTERNAL) add("external");
	else if (m & MESHVIS_COCKPIT) add("cockpit");
	if (m & MESHVIS_VC) add("vc");
	if (m & MESHVIS_EXTPASS) add("extpass");
	return s;
}

StreamSpec StreamSpecOf (const PARTICLESTREAMSPEC &p)
{
	static const char *lm[] = {"flat", "lin", "sqrt", "plin", "psqrt"};
	static const char *am[] = {"flat", "plin", "plog"};
	StreamSpec s;
	s.size = p.srcsize; s.rate = p.srcrate; s.v0 = p.v0; s.spread = p.srcspread;
	s.lifetime = p.lifetime; s.growth = p.growthrate; s.atmSlowdown = p.atmslowdown;
	s.lighting = (p.ltype == PARTICLESTREAMSPEC::DIFFUSE ? "diffuse" : "emissive");
	s.levelMap = ((unsigned)p.levelmap < 5 ? lm[p.levelmap] : "lin");
	s.lmin = p.lmin; s.lmax = p.lmax;
	s.atmMap = ((unsigned)p.atmsmap < 3 ? am[p.atmsmap] : "flat");
	s.amin = p.amin; s.amax = p.amax;
	return s;
}

// [parts] a mesh's rotation and scale as its part's rot and scale
void ExportMeshTransform (bool xf, const double *L, Part &p, UINT i, const std::function<void(const std::string &)> &note)
{
	if (!xf) return;
	Mat3 lin{L[0], L[1], L[2], L[3], L[4], L[5], L[6], L[7], L[8]};
	if (!FromLinear(lin, p.rot, p.scale)) {
		p.rot = Vec3{0, 0, 0}, p.scale = 1.0;
		note("mesh " + std::to_string(i) + ": a mirrored transform (written unmirrored: give the part mirrorOf by hand)");
	}
}

} // namespace

bool VESSEL::ExportDefinition (const char *path, char *notes, int nlen) const
{
	const Vessel *v = vessel;
	VesselDef d;
	std::vector<std::string> nc; // not captured
	auto note = [&](const std::string &s) { nc.push_back(s); };

	d.className = v->ClassName() ? v->ClassName() : GetName();
	d.meta.title = d.className;
	d.meta.description = "Exported from a live " + d.className + " vessel.";
	d.meta.focusable = GetEnableFocus();
	d.size = GetSize();
	if (GetClipRadius() > 0.0) d.clipRadius = GetClipRadius();
	{
		Vector a = v->Albedo();
		if (a.x != 1.0 || a.y != 1.0 || a.z != 1.0) d.albedo = Vec3{a.x, a.y, a.z};
	}
	if (!v->modIntf.coreCreated)
		note("behaviour: the module's code (keys, autopilots, panels, MFD modes, HUD, saved state, per-step logic) is not data");

	// ---- parts: the whole vessel's mass in the root, one part per mesh
	VECTOR3 pmi; GetPMI(pmi);
	std::vector<std::string> meshPart(v->nmesh); // mesh index -> part id
	std::vector<std::map<int, std::string>> meshLabels(v->nmesh); // mesh index -> its group labels (by group index)
	{
		Part core;
		core.id = "core";
		core.mass = GetEmptyMass();
		core.cg = Vec3{0, 0, 0};
		core.inertia = V3(pmi);
		bool rootMesh = false;
		int nextra = 0;
		for (UINT i = 0; i < v->nmesh; i++) {
			const Vessel::MeshList *ml = v->meshlist[i];
			if (!ml) continue;
			std::string name = ml->meshname;
			if (name.empty() && ml->hMesh) {
				const char *fn = oapiGetMeshFilename(ml->hMesh);
				if (fn && *fn) name = fn;
			}
			if (name.empty()) {
				note("mesh " + std::to_string(i) + ": made in code (no file name)");
				continue;
			}
			std::string vis = VisName(ml->vismode);
			{ // (animations name groups by LABEL where the mesh file has them)
				for (const auto &l : ReadMeshGroupLabels(g_pOrbiter->MeshPath(name.c_str())))
					if (!meshLabels[i].count(l.second)) meshLabels[i][l.second] = l.first;
			}
			if (!rootMesh) {
				core.mesh = name; core.pos = V3(ml->meshofs); core.visibility = vis;
				ExportMeshTransform(ml->meshxf, ml->meshlin.data, core, i, note); // [parts]
				meshPart[i] = core.id;
				rootMesh = true;
			} else {
				Part p;
				p.id = "mesh" + std::to_string(++nextra);
				p.parent = "core";
				p.mesh = name; p.pos = V3(ml->meshofs); p.visibility = vis;
				ExportMeshTransform(ml->meshxf, ml->meshlin.data, p, i, note); // [parts]
				meshPart[i] = p.id;
				d.parts.push_back(p);
			}
		}
		{ // (the vessel's centre of gravity, the origin, in the core part's frame; left out at its default, the part's origin)
			Placement pl;
			pl.pos = core.pos, pl.rot = RotationDeg(core.rot), pl.scale = core.scale;
			for (int k = 0; k < 9; k++) pl.lin[k] = pl.rot[k] * pl.scale;
			Vec3 c = pl.Unapply(Vec3{0, 0, 0});
			for (double &x : c) if (std::fabs(x) < 1e-12) x = 0.0;
			if (c == Vec3{0, 0, 0}) core.cg.reset();
			else core.cg = c;
		}
		d.parts.insert(d.parts.begin(), core);
	}

	// ---- tanks
	std::map<PROPELLANT_HANDLE, std::string> tankId;
	for (DWORD i = 0; i < GetPropellantCount(); i++) {
		PROPELLANT_HANDLE ph = GetPropellantHandleByIndex(i);
		Tank t;
		t.id = "tank" + std::to_string(i);
		t.capacity = GetPropellantMaxMass(ph);
		t.efficiency = GetPropellantEfficiency(ph);
		tankId[ph] = t.id;
		d.tanks.push_back(t);
	}
	if (d.tanks.size() == 1) { d.tanks[0].id = "main"; tankId.begin()->second = "main"; }

	// ---- thrusters, named by their first group
	DWORD nth = GetThrusterCount();
	std::vector<std::string> thPrefix(nth, "th");
	auto thIndex = [&](THRUSTER_HANDLE th) -> int {
		for (DWORD i = 0; i < nth; i++) if (GetThrusterHandleByIndex(i) == th) return (int)i;
		return -1;
	};
	static const char *stdGroup[3] = {"main", "retro", "hover"};
	std::vector<std::pair<std::string, std::vector<int>>> groupIdx; // group name -> thruster indices
	for (int g = THGROUP_MAIN; g <= THGROUP_ATT_BACK; g++) {
		std::vector<int> idx;
		for (DWORD k = 0; k < GetGroupThrusterCount((THGROUP_TYPE)g); k++) {
			int i = thIndex(GetGroupThruster((THGROUP_TYPE)g, k));
			if (i >= 0) idx.push_back(i);
		}
		std::string name = g < 3 ? stdGroup[g] : std::string("rcs.") + RCS_GROUPS[g - THGROUP_ATT_PITCHUP];
		groupIdx.emplace_back(name, idx);
	}
	for (DWORD u = 0; u < GetUserThrusterGroupCount(); u++) {
		THGROUP_HANDLE h = GetUserThrusterGroupHandleByIndex(u);
		std::vector<int> idx;
		for (DWORD k = 0; k < GetGroupThrusterCount(h); k++) {
			int i = thIndex(GetGroupThruster(h, k));
			if (i >= 0) idx.push_back(i);
		}
		groupIdx.emplace_back("user.user" + std::to_string(u + 1), idx);
	}
	{
		std::vector<bool> named(nth, false);
		for (const auto &g : groupIdx)
			for (int i : g.second) if (!named[i]) {
				named[i] = true;
				thPrefix[i] = g.first.rfind("rcs.", 0) == 0 ? "rcs" : g.first.rfind("user.", 0) == 0 ? "user" : g.first;
			}
	}
	std::vector<std::string> thId(nth);
	{
		std::map<std::string, int> count, seen;
		for (DWORD i = 0; i < nth; i++) count[thPrefix[i]]++;
		for (DWORD i = 0; i < nth; i++) {
			const std::string &p = thPrefix[i];
			thId[i] = count[p] == 1 ? p : p + std::to_string(++seen[p]);
		}
	}
	for (DWORD i = 0; i < nth; i++) {
		THRUSTER_HANDLE th = GetThrusterHandleByIndex(i);
		Thruster t;
		t.id = thId[i];
		VECTOR3 p, dr; GetThrusterRef(th, p); GetThrusterDir(th, dr);
		t.pos = V3(p); t.dir = V3(dr);
		t.thrust = GetThrusterMax0(th);
		t.isp = GetThrusterIsp0(th);
		double ispRef = GetThrusterIsp(th, 101.4e3);
		if (std::fabs(ispRef - t.isp) > 1e-9 * t.isp) { t.ispRef = ispRef; t.pRef = 101.4e3; }
		PROPELLANT_HANDLE ph = GetThrusterResource(th);
		if (ph) t.tank = tankId[ph];
		d.thrusters.push_back(t);
	}

	// exhaust flames
	for (DWORD i = 0; i < v->nexhaust; i++) {
		const EXHAUSTSPEC *es = v->exhaust[i];
		int ti = es->th ? thIndex(es->th) : -1;
		if (ti < 0) { note("exhaust " + std::to_string(i) + ": not tied to a thruster (its level is a module variable)"); continue; }
		const ThrustSpec *ts = (const ThrustSpec*)es->th;
		Exhaust e;
		e.length = es->lsize; e.width = es->wsize;
		if (es->lpos != &ts->ref) {
			e.pos = V3(*es->lpos);
			if (!(es->flags & EXHAUST_CONSTANTPOS)) note("exhaust " + std::to_string(i) + ": position follows a module variable (captured as at export)");
		}
		if (es->ldir != &ts->dir) {
			e.dir = Vec3{-es->ldir->x, -es->ldir->y, -es->ldir->z};
			if (!(es->flags & EXHAUST_CONSTANTDIR)) note("exhaust " + std::to_string(i) + ": direction follows a module variable (captured as at export)");
		}
		if (es->level != &ts->level) note("exhaust " + std::to_string(i) + ": level bound to a module variable, not to its thruster");
		e.offset = es->lofs; e.modulate = es->modulate;
		if (es->tex) note("exhaust " + std::to_string(i) + ": custom texture (a handle; its name is not known)");
		d.thrusters[ti].exhausts.push_back(e);
	}

	// particle streams
	for (DWORD i = 0; i < GetParticleStreamCount(); i++) {
		PARTICLESTREAMINFO pi;
		GetParticleStreamInfo(i, pi);
		std::string tag = "particle stream " + std::to_string(i);
		if (pi.kind == 3) continue; // the default reentry stream: every vessel has it
		if (pi.kind == 2) { note(tag + ": a custom reentry stream (no slot in format 1)"); continue; }
		int ti = (pi.kind == 0 && pi.th) ? thIndex(pi.th) : -1;
		if (ti < 0) { note(tag + ": level bound to a module variable, not to a thruster"); continue; }
		Stream s;
		if (pi.fixedPos) s.pos = V3(pi.pos);
		if (pi.fixedDir) s.dir = V3(pi.dir);
		s.spec = StreamSpecOf(pi.spec);
		if (pi.spec.tex) note(tag + ": custom texture (a handle; its name is not known)");
		d.thrusters[ti].streams.push_back(s);
	}

	// ---- groups
	for (const auto &g : groupIdx) {
		std::vector<std::string> ids;
		for (int i : g.second) ids.push_back(thId[i]);
		if (ids.empty()) continue;
		if (g.first == "main") d.groups.main = ids;
		else if (g.first == "retro") d.groups.retro = ids;
		else if (g.first == "hover") d.groups.hover = ids;
		else if (g.first.rfind("rcs.", 0) == 0) d.groups.rcs[g.first.substr(4)] = ids;
		else d.groups.user.emplace_back(g.first.substr(5), ids);
	}

	// ---- animations (before the control surfaces, which name them)
	ANIMATION *anim;
	UINT nanim = GetAnimPtr(&anim);
	std::map<const ANIMATIONCOMP*, std::string> compId;
	for (UINT i = 0; i < nanim; i++)
		for (UINT j = 0; j < anim[i].ncomp; j++)
			if (anim[i].comp[j]->parent)
				compId[anim[i].comp[j]->parent] = ""; // named below
	for (UINT i = 0; i < nanim; i++)
		for (UINT j = 0; j < anim[i].ncomp; j++)
			if (compId.count(anim[i].comp[j])) compId[anim[i].comp[j]] = "anim" + std::to_string(i) + "." + std::to_string(j);
	for (UINT i = 0; i < nanim; i++) {
		Animation a;
		a.id = "anim" + std::to_string(i);
		a.initial = anim[i].defstate;
		if (anim[i].state != anim[i].defstate) a.start = anim[i].state; // (the state as at export)
		for (UINT j = 0; j < anim[i].ncomp; j++) {
			const ANIMATIONCOMP *ac = anim[i].comp[j];
			const MGROUP_TRANSFORM *tr = ac->trans;
			std::string tag = "animation " + a.id + " component " + std::to_string(j);
			if (!tr) { note(tag + ": no transform"); continue; }
			AnimComponent k;
			auto it = compId.find(ac);
			if (it != compId.end()) k.id = it->second;
			if (tr->mesh == LOCALVERTEXLIST) {
				note(tag + ": moves a module's vertex list (e.g. an exhaust or light position), not a mesh");
				continue;
			}
			if (tr->mesh < meshPart.size() && !meshPart[tr->mesh].empty()) k.part = meshPart[tr->mesh];
			else if (tr->mesh != (UINT)-1) { note(tag + ": its mesh " + std::to_string(tr->mesh) + " is not in the definition"); continue; }
			if (tr->grp) for (UINT g = 0; g < tr->ngrp; g++) {
				// a group's LABEL if its mesh file has one (stable across mesh edits), else its index
				const std::map<int, std::string> *ml = tr->mesh < meshLabels.size() ? &meshLabels[tr->mesh] : nullptr;
				auto li = ml ? ml->find((int)tr->grp[g]) : std::map<int, std::string>::const_iterator();
				if (ml && li != ml->end()) k.groupLabels.push_back(li->second);
				else k.groups.push_back((int)tr->grp[g]);
			}
			switch (tr->Type()) {
			case MGROUP_TRANSFORM::ROTATE: {
				const MGROUP_ROTATE *r = (const MGROUP_ROTATE*)tr;
				k.type = "rotate"; k.ref = V3(r->ref); k.axis = Round7(V3(r->axis)); k.angle = Round7(r->angle * DEG);
				} break;
			case MGROUP_TRANSFORM::TRANSLATE:
				k.type = "translate"; k.shift = V3(((const MGROUP_TRANSLATE*)tr)->shift);
				break;
			case MGROUP_TRANSFORM::SCALE: {
				const MGROUP_SCALE *s = (const MGROUP_SCALE*)tr;
				k.type = "scale"; k.ref = V3(s->ref); k.scale = V3(s->scale);
				} break;
			default:
				note(tag + ": an empty (null) transform");
				k.type = "translate"; k.shift = {0, 0, 0};
			}
			k.range[0] = ac->state0; k.range[1] = ac->state1;
			if (ac->parent) {
				auto p = compId.find(ac->parent);
				if (p != compId.end()) k.parent = p->second;
			}
			a.components.push_back(k);
		}
		d.animations.push_back(a);
	}
	if (nanim) note("animations: components and states as at export; what moves them (keys, speeds, logic: the def's duration and actions) is the module's code");

	// ---- aero
	// (a Lua vessel's airfoil functions are sampled too: they run in the
	// vessel's interpreter, whose thread is idle while a script or the
	// Orbiter thread holds the turn. Sampling ScriptPB once crashed: its
	// functions failed at -pi and LuaInterpreter's AirfoilFunc then broke
	// the interpreter's stack - both fixed)
	for (DWORD i = 0; i < GetAirfoilCount(); i++) {
		AIRFOILHANDLE h = GetAirfoilHandle(i);
		AIRFOILINFO info;
		if (!GetAirfoilInfo(h, &info)) continue;
		Airfoil a;
		a.id = "airfoil" + std::to_string(i);
		if (info.align == FORCE_AND_MOMENT) {
			note("airfoil " + a.id + ": a force-and-moment airfoil (CreateAirfoil4) has no slot");
			continue;
		}
		a.orientation = (info.align == LIFT_HORIZONTAL ? "horizontal" : "vertical");
		a.ref = V3(info.ref); a.chord = info.c; a.area = info.S; a.aspect = info.A;
		AIRFOILTABLE tbl;
		AIRFOILFLATPLATE fp;
		if (info.model == AIRFOILMODEL_TABLE && GetAirfoilTable(h, &tbl)) a.model = AirfoilModelJson(tbl);
		else if (info.model == AIRFOILMODEL_FLATPLATE && GetAirfoilFlatPlate(h, &fp)) a.model = AirfoilModelJson(fp);
		else {
			// a callback: sampled into a table (exact at its knots; the
			// aero work's default tolerances)
			AIRFOILSAMPLEERR err;
			if (SampleAirfoil(h, &tbl, 0, &err)) {
				a.model = AirfoilModelJson(tbl);
				json smp = json::object();
				smp["from"] = "callback";
				smp["maxErr"] = json::object({{"cl", Round7(err.cl)}, {"cm", Round7(err.cm)}, {"cd", Round7(err.cd)}});
				if (err.reDependent) smp["reDependent"] = true;
				a.extra["sampled"] = smp;
				char buf[256];
				snprintf(buf, sizeof(buf), "airfoil %s: its coefficient function sampled into a table of %d knots (largest differences cl %.1e, cm %.1e, cd %.1e%s)",
					a.id.c_str(), (int)tbl.aoa.size(), err.cl, err.cm, err.cd, err.reDependent ? "; it depends on the Reynolds number, which the table drops" : "");
				note(buf);
			} else {
				a.model = json::object();
				a.model["type"] = "callback";
				a.model["captured"] = false;
				note("airfoil " + a.id + ": coefficients are a function that could not be sampled"
					+ " (geometry kept; model \"callback (not captured)\")");
			}
		}
		d.aero.airfoils.push_back(a);
	}
	static const char *ctrlName[6] = {"elevator", "rudder", "aileron", "flap", "elevatortrim", "ruddertrim"};
	static const char *axisName[5] = {"auto", "+y", "-y", "+x", "-x"};
	std::map<std::string, int> surfCount;
	for (DWORD i = 0; i < GetControlSurfaceCount(); i++) {
		AIRCTRL_TYPE type; double area, dcl, delay; VECTOR3 ref; int axis; UINT an;
		GetControlSurfaceParams(GetControlSurfaceHandleByIndex(i), &type, &area, &dcl, &ref, &axis, &delay, &an);
		Surface s;
		s.type = ((unsigned)type < 6 ? ctrlName[type] : "elevator");
		s.id = s.type + std::to_string(++surfCount[s.type]);
		s.area = area; s.dcl = dcl; s.ref = V3(ref);
		s.axis = ((unsigned)axis < 5 ? axisName[axis] : "auto");
		s.delay = delay;
		if (an != (UINT)-1 && an < nanim) s.anim = "anim" + std::to_string(an);
		d.aero.surfaces.push_back(s);
	}
	for (auto &s : d.aero.surfaces) // single surfaces of a type: no number
		if (surfCount[s.type] == 1) s.id = s.type;
	for (DWORD i = 0; i < GetVariableDragElementCount(); i++) {
		DragElement e;
		e.id = "drag" + std::to_string(i);
		VECTOR3 ref; const double *val;
		GetVariableDragElement(i, &e.factor, &ref, &val);
		e.ref = V3(ref);
		e.value = val ? *val : 0.0;
		d.aero.dragElements.push_back(e);
		note("drag element " + e.id + ": driven by a module variable (value at export " + std::to_string(e.value) + " kept)");
	}
	{
		BodyAero &b = d.aero.body;
		double zp, zn, x, y; GetCW(zp, zn, x, y);
		b.cw = Vec4{zp, zn, x, y};
		b.wingAspect = GetWingAspect();
		b.wingEffectiveness = GetWingEffectiveness();
		VECTOR3 cs; GetCrossSections(cs); b.crossSections = V3(cs);
		VECTOR3 rd; GetRotDrag(rd); b.rotDrag = V3(rd);
		b.pitchMomentScale = GetPitchMomentScale();
		b.yawMomentScale = GetYawMomentScale();
		b.trimScale = GetTrimScale();
	}

	// ---- gear
	{
		TouchdownSet s;
		s.id = "default";
		for (DWORD i = 0; i < GetTouchdownPointCount(); i++) {
			TOUCHDOWNVTX t; GetTouchdownPoint(t, i);
			TouchdownPoint p;
			p.pos = V3(t.pos); p.stiffness = t.stiffness; p.damping = t.damping; p.mu = t.mu; p.muLng = t.mu_lng;
			s.points.push_back(p);
		}
		if (!s.points.empty()) d.gear.sets.push_back(s);
		d.gear.wheelBrake = GetMaxWheelbrakeForce();
		if (!v->modIntf.coreCreated) note("gear: the touchdown points as at export (a module may switch them, e.g. with the gear)");
	}

	// ---- docks
	for (UINT i = 0; i < DockCount(); i++) {
		DOCKHANDLE h = GetDockHandle(i);
		vdef::Dock k;
		k.id = "dock" + std::to_string(i + 1);
		VECTOR3 p, dr, r; GetDockParams(h, p, dr, r);
		k.pos = V3(p); k.dir = V3(dr); k.rot = V3(r);
		NAVHANDLE ids = GetIDS(h);
		if (ids) { k.ids = true; k.idsChannel = (int)oapiGetNavChannel(ids); }
		d.docks.push_back(k);
	}

	// ---- attachments
	for (int tp = 1; tp >= 0; tp--)
		for (DWORD i = 0; i < AttachmentCount(tp != 0); i++) {
			ATTACHMENTHANDLE h = GetAttachmentHandle(tp != 0, i);
			Attachment a;
			a.id = (tp ? "parent" : "child") + std::to_string(i + 1);
			a.toParent = (tp != 0);
			VECTOR3 p, dr, r; GetAttachmentParams(h, p, dr, r);
			a.pos = V3(p); a.dir = V3(dr); a.rot = V3(r);
			const char *id = GetAttachmentId(h);
			if (id) a.tag = id;
			a.loose = ((const AttachmentSpec*)h)->loose;
			d.attachments.push_back(a);
		}

	// ---- lights
	static const char *shapeName[3] = {"compact", "diffuse", "star"};
	for (DWORD i = 0; ; i++) {
		const BEACONLIGHTSPEC *b = GetBeacon(i);
		if (!b) break;
		vdef::Light l;
		l.id = "beacon" + std::to_string(i + 1);
		l.type = "beacon";
		l.shape = (b->shape < 3 ? shapeName[b->shape] : "compact");
		if (b->pos) l.pos = V3(*b->pos);
		if (b->col) l.colour = V3(*b->col);
		l.size = b->size; l.falloff = b->falloff; l.period = b->period; l.duration = b->duration; l.tofs = b->tofs;
		l.on = b->active;
		d.lights.push_back(l);
	}
	if (!d.lights.empty()) note("beacons: position, colour and on/off as at export (a module may move or switch them)");
	for (DWORD i = 0; i < LightEmitterCount(); i++) {
		const LightEmitter *le = GetLightEmitter(i);
		vdef::Light l;
		std::string tag;
		if (le->GetType() == LightEmitter::LT_POINT) { l.type = "point"; l.id = "light" + std::to_string(i + 1); }
		else if (le->GetType() == LightEmitter::LT_SPOT) {
			l.type = "spot"; l.id = "light" + std::to_string(i + 1);
			const SpotLight *sl = (const SpotLight*)le;
			l.umbra = Round7(sl->GetUmbra() * DEG); l.penumbra = Round7(sl->GetPenumbra() * DEG);
		} else { note("light emitter " + std::to_string(i) + ": type " + std::to_string((int)le->GetType()) + " has no slot"); continue; }
		l.pos = V3(le->GetPosition());
		l.dir = V3(le->GetDirection());
		const PointLight *pl = (const PointLight*)le;
		l.range = pl->GetRange();
		const double *att = pl->GetAttenuation();
		l.attenuation = {att[0], att[1], att[2]};
		const COLOUR4 &cd = le->GetDiffuseColour(), &cs = le->GetSpecularColour(), &ca = le->GetAmbientColour();
		l.diffuse = Vec4{Round7(cd.r), Round7(cd.g), Round7(cd.b), Round7(cd.a)};
		l.specular = Vec4{Round7(cs.r), Round7(cs.g), Round7(cs.b), Round7(cs.a)};
		l.ambient = Vec4{Round7(ca.r), Round7(ca.g), Round7(ca.b), Round7(ca.a)};
		l.intensity = le->GetIntensity();
		l.visibility = le->GetVisibility() == LightEmitter::VIS_COCKPIT ? "cockpit" : le->GetVisibility() == LightEmitter::VIS_ALWAYS ? "always" : "external";
		l.on = le->IsActive();
		std::string lt = "light " + l.id;
		d.lights.push_back(l);
		note(lt + ": position, direction and intensity as at export (a module may bind them to variables)");
	}

	// ---- cockpit
	{
		VECTOR3 co; GetCameraOffset(co);
		VECTOR3 cd; GetCameraDefaultDirection(cd);
		d.cockpit.cameraPos = V3(co);
		d.cockpit.cameraDir = V3(cd);
	}

	// ---- (fx lane) engine look and sound on the thrusters; the vessel's sound (VesselFx.cpp)
	vfx::ExportFx(this, d, nc);

	// ---- checks and output
	std::vector<Finding> f;
	Validate(d, f);
	for (const auto &x : f)
		if (x.level == Finding::ERROR) note("validation: " + ToString(x));

	std::string text = Write(d);
	bool ok = false;
	{
		std::error_code ec;
		std::filesystem::path parent = std::filesystem::path(path).parent_path();
		if (!parent.empty()) std::filesystem::create_directories(parent, ec);
		FILE *fp = fopen(path, "wb");
		if (fp) {
			ok = fwrite(text.data(), 1, text.size(), fp) == text.size();
			fclose(fp);
		}
	}
	LOGOUT("Vessel definition of %s (%s) exported to %s: %s, %d items not captured", GetName(), d.className.c_str(), path,
		ok ? "ok" : "FAILED", (int)nc.size());
	for (const auto &s : nc) LOGOUT("  not captured: %s", s.c_str());

	if (notes && nlen > 0) {
		std::string all;
		for (const auto &s : nc) all += s + "\n";
		strncpy(notes, all.c_str(), nlen - 1);
		notes[nlen - 1] = '\0';
	}
	return ok;
}
