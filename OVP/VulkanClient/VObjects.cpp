// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "VObjects.h"
#include "Exposure.h"
#include "WaterFx.h"
#include "CrashFire.h"
#include "Fireball.h"
#include "GfxSettings.h"
#include "ProcSurface.h"
#include "SurfaceQuery.h"
#include "GroundTracks.h"
#include "ScatterAssets.h"
#include "ScatterField.h"
#include "CityField.h"
#include "CityKit.h"
#include "VkMesh.h"
#include "VulkanClient.h"
#include "Particles.h"
#include "PlanetSurface.h"
#include "Atmosphere.h"
#include "Shadows.h"
#include "LegacyTex.h"
#include "TileArchive.h"
#include "Fracture.h"
#include "TornMap.h"
#include "Contrail.h"
#include "ParticleStream.h"
#include "Plasma.h"
#include "ShockWaves.h"
#include "WarpField.h"
#include <map>
#include <thread>
#include <atomic>
#include <random>
#include "VesselAPI.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <set>
#include <tuple>
#include <filesystem>
#include <fstream>
#include <sstream>

// ======================================================================
// VObject

VObject::VObject (OBJHANDLE h, Scene *s)
	: hObj(h), scene(s)
{
	static uint32_t nextId = 1;
	id = nextId++ & 0xffffff; // (exact as a float)
	size = oapiGetSize (hObj);
}

void VObject::Update ()
{
	scene->ObservedPos (hObj, gpos); // (light-time: where its light left it)
	oapiGetRotationMatrix (hObj, &grot);
	VECTOR3 shift;
	MATRIX3 rot;
	if (oapiGetVesselRumble (hObj, &shift, &rot)) gpos += shift, grot = mul (rot, grot); // (its tremble in the air: drawn only)
	camDist = length (gpos - scene->CameraPos());
}

void VObject::SetMotion (const Mat4 *moved) const
{
	const Mat4 was = havePrev ? scene->PrevModelView (prevGpos, prevGrot) : scene->PrevModelView (gpos, grot);
	scene->SetObjectMotion (scene->ModelView (gpos, grot), moved ? was * *moved : was);
}

// ======================================================================
// VVessel

VVessel::VVessel (OBJHANDLE h, Scene *s, bool later)
	: VObject(h, s)
{
	vessel = oapiGetVesselInterface (hObj);
	if (!later) LoadMeshes ();
}

VVessel::~VVessel ()
{
	// (the smoke lives on after the vessel's visual is gone: out of range,
	// or the vessel deleted; its rings are freed when it has faded)
	ParticleSystem *sys = scene->Particles ();
	for (auto *rings : { &smoke, &dust, &mist, &trail })
		for (auto &r : *rings)
			if (sys && r.sys == sys) sys->Release (r);
	for (auto &c : contrails) c.Release (sys);
	water.Release (sys);
	for (ParticleRing *r : { (ParticleRing*)&wake, (ParticleRing*)&flecks })
		if (sys && r->sys == sys) sys->Release (*r);
	StopWalls ();
	// restore animated vertex lists to their default state
	for (auto &it : vtxListDefaults)
		std::copy (it.second.begin(), it.second.end(), it.first);
}

void VVessel::StopWalls ()
{
	if (breakJob) breakJob->drop = true;
	for (auto &j : wallJobs) j->drop = true;
	if (breakJob) std::lock_guard<std::mutex> lk (breakJob->running); // (until it has left the meshes)
	for (auto &j : wallJobs) std::lock_guard<std::mutex> lk (j->running);
	wallJobs.clear (), wallJob.reset (), breakJob.reset ();
	cutMeshes = false;
}

void VVessel::LoadMeshes ()
{
	StopWalls ();
	meshes.clear();
	UINT n = vessel->GetMeshCount();
	meshes.resize (n);
	for (UINT i = 0; i < n; i++)
		InsertMesh (i);
}

bool VVessel::MakeMeshes (bool some)
{
	vessel = oapiGetVesselInterface (hObj);
	auto of = [&] (UINT i) { const char *name = vessel->GetMeshName (i); return std::make_pair (vessel->GetMeshTemplate (i), std::string (name ? name : "")); };
	const UINT n = vessel->GetMeshCount ();
	const auto t0 = std::chrono::steady_clock::now ();
	for (UINT i = (UINT)madeOf.size (); i < n; i++) {
		if (some && std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count () > 2.0) return false;
		InsertMesh (i);
		madeOf.push_back (of (i));
	}
	// (not told of what changed meanwhile: not registered yet)
	meshes.resize (n), madeOf.resize (n);
	for (UINT i = 0; i < n; i++) {
		if (madeOf[i] != of (i)) InsertMesh (i);
		else if (meshes[i].mesh) ReadMeshTransform (i), meshes[i].visMode = vessel->GetMeshVisibilityMode (i);
	}
	madeOf.clear ();
	return true;
}

void VVessel::InsertMesh (UINT idx)
{
	StopWalls (); // (what is being made is of the meshes as they were)
	if (idx >= meshes.size()) meshes.resize (idx + 1);
	MeshRec &rec = meshes[idx];
	rec = MeshRec();
	MESHHANDLE hMesh = vessel->GetMeshTemplate (idx);
	if (!hMesh) {
		const char *name = vessel->GetMeshName (idx);
		if (name) hMesh = oapiLoadMeshGlobal (name);
	}
	if (!hMesh) return;
	VulkanClient *gc = scene->Client();
	rec.mesh = std::make_unique<VkMesh> (gc->Ctx(), gc->TexMgr(), hMesh);
	const char *mname = vessel->GetMeshName (idx);
	std::string meshName = mname ? std::string (mname) : gc->MeshName (hMesh);
	if (!meshName.empty()) rec.mesh->ApplyMaterialConfig (gc->Materials(), meshName);
	ReadMeshTransform (idx);
	rec.visMode = vessel->GetMeshVisibilityMode (idx);
	rec.grpTransform.assign (rec.mesh->nGroup(), Mat4::Identity());
	rec.grpVisible.assign (rec.mesh->nGroup(), 1);
	damageVersion = 0, cutMeshes = false; // (a new mesh: the parts broken off hidden again)
}

void VVessel::ReadMeshTransform (UINT idx)
{
	// [parts] the mesh's offset, rotation and scale (VESSEL::SetMeshTransform)
	MeshRec &rec = meshes[idx];
	MATRIX3 L = _M(1, 0, 0, 0, 1, 0, 0, 0, 1);
	if (!vessel->GetMeshTransform (idx, rec.ofs, L)) vessel->GetMeshOffset (idx, rec.ofs);
	rec.xf = Mat4::FromRotTrans (L, rec.ofs);
	rec.xfInv = rec.xf.AffineInverse ();
	double det = L.m11*(L.m22*L.m33 - L.m23*L.m32) - L.m12*(L.m21*L.m33 - L.m23*L.m31) + L.m13*(L.m21*L.m32 - L.m22*L.m31);
	rec.mirrored = det < 0.0;
	// (a mirror turns the triangles over: drawn with their corners in the other order)
	if (rec.mesh) rec.mesh->SetMirrored (rec.mirrored);
}

MESHHANDLE VVessel::GetMesh (UINT idx)
{
	// device mesh handle (see VESSEL::GetDevMesh)
	return (idx < meshes.size() && meshes[idx].mesh ? (MESHHANDLE)meshes[idx].mesh.get() : NULL);
}

int VVessel::VisEvent (DWORD msg, DWORD_PTR context)
{
	switch (msg) {
	case EVENT_VESSEL_INSMESH:
		InsertMesh ((UINT)context);
		return 1;
	case EVENT_VESSEL_DELMESH:
		StopWalls ();
		wallsDirty = true;
		if ((UINT)context == (UINT)-1) meshes.clear();
		else if ((UINT)context < meshes.size()) meshes[(UINT)context] = MeshRec();
		return 1;
	case EVENT_VESSEL_MESHVISMODE:
		if ((UINT)context < meshes.size())
			meshes[(UINT)context].visMode = vessel->GetMeshVisibilityMode ((UINT)context);
		return 1;
	case EVENT_VESSEL_MESHOFS:
		if ((UINT)context < meshes.size())
			ReadMeshTransform ((UINT)context);
		return 1;
	case EVENT_VESSEL_RESETANIM:
	case EVENT_VESSEL_CLEARANIM:
	case EVENT_VESSEL_DELANIM:
	case EVENT_VESSEL_NEWANIM:
		return 1; // animations are evaluated from their current state every frame
	}
	return 0;
}

void VVessel::Update ()
{
	VObject::Update ();
	UpdateAnimations ();
	UpdateDamage ();
	UpdateTracks ();
	UpdateWaterSpray ();
}

void VVessel::UpdateDamage ()
{
	PrepareTorn ();
	// the triangles of parts broken off are not drawn. A break while it is
	// in view is made on threads (FollowBreak); here what is to be there
	// from the first: the damage of a vessel (or a mesh) new in view, or
	// what is not known ahead of its skin
	DWORD v = oapiGetVesselDamageVersion (hObj);
	if (v != damageVersion && !breakJob && !(cutMeshes && BesideFrames ())) {
		auto c0 = std::chrono::steady_clock::now ();
		MakeBreak (v);
		breakJob->Run ();
		ShowBreak ();
		vkc::Stats ().wallBuilds++, vkc::Stats ().wallMs += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - c0).count ();
	}
	cutMeshes = true;
	if (damageVersion && !wallsDirty) {
		// the walls are made for the vessel as posed: again when it moves
		// (a door opening away from the skin next to it)
		// (only groups at the gaps: not every control surface in flight)
		for (const MeshRec &rec : meshes)
			if (rec.wallPose.size() == rec.grpTransform.size()) {
				for (size_t g = 0; g < rec.wallPose.size() && !wallsDirty; g++)
					if (g < rec.wallWatch.size() && rec.wallWatch[g])
						for (int i = 0; i < 16; i++)
							if (fabs (rec.wallPose[g].m[i] - rec.grpTransform[g].m[i]) > 1e-4) { wallsDirty = true; break; }
			} else if (rec.mesh) wallsDirty = true;
	}
	if (wallJob && wallJob->done) {
		FinishWalls (*wallJob);
		wallJob.reset ();
	}
	wallJobs.erase (std::remove_if (wallJobs.begin (), wallJobs.end (), [] (const std::shared_ptr<WallJob> &j) { return j->done.load (); }), wallJobs.end ());
	double t = oapiGetSysTime ();
	if (wallsDirty && cut && damageVersion && !wallJob && !breakJob && t - wallsBuilt >= 0.2) { // (not every frame while it moves)
		auto c0 = std::chrono::steady_clock::now ();
		wallJob = MakeWalls (cut);
		wallJob->Start ();
		for (size_t m = 0; m < meshes.size(); m++) {
			WatchWalls (m);
			for (uint32_t g : meshes[m].walls.group) if (g < meshes[m].wallWatch.size()) meshes[m].wallWatch[g] = 1;
		}
		wallsDirty = false, wallsBuilt = t;
		vkc::Stats ().wallBuilds++, vkc::Stats ().wallMs += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - c0).count (); // (this thread's part)
	}
}

namespace {
	// the inside of the skin is drawn within about this times the vessel's
	// size of the gaps where parts broke off
	constexpr double INSIDE_REACH = 0.15;

	/// The texture and material of a group of a mesh, to a part
	void SetLook (VkMesh::Part &p, const VkMesh &mesh, uint32_t g)
	{
		const VkMesh::Group &grp = mesh.GetGroup (g);
		p.tex = grp.tex;
		p.mat = mesh.Material (grp.material);
		p.pbr = mesh.PBR (grp.material);
		p.alphaTest = grp.alphaTest;
	}
}

namespace {
	/// Triangles (ids) of a mesh's group as a part with the look of proto,
	/// their vertices shared, placed by P (flip: it mirrors; null: as they
	/// are). inset >= 0: the inside of the skin instead (fracture::AddInside)
	void AddTriangles (const MESHGROUP *mg, const std::vector<DWORD> &ids, const Mat4 *P, bool flip, const VkMesh::Part &proto,
		std::vector<VkMesh::Part> &parts, double inset = -1.0)
	{
		if (ids.empty ()) return;
		static thread_local std::vector<int32_t> at;
		at.assign (mg->nVtx, -1);
		VkMesh::Part p = proto;
		p.vtx.reserve (std::min<size_t> (mg->nVtx, ids.size () * 3));
		p.idx.reserve (ids.size () * 3);
		const VECTOR3 p0 = P ? P->TransformPoint (_V(0, 0, 0)) : _V(0, 0, 0);
		const bool turn = flip != (inset >= 0.0);
		for (DWORD k : ids) {
			const WORD *ix = mg->Idx + k * 3;
			if (ix[0] >= mg->nVtx || ix[1] >= mg->nVtx || ix[2] >= mg->nVtx) continue;
			for (int j = 0; j < 3; j++) {
				const WORD i = ix[turn && j ? 3 - j : j];
				if (at[i] < 0) {
					at[i] = (int32_t)p.vtx.size ();
					NTVERTEX v = mg->Vtx[i];
					if (P) {
						VECTOR3 q = P->TransformPoint (_V(v.x, v.y, v.z)), n = P->TransformPoint (_V(v.nx, v.ny, v.nz)) - p0;
						double l = length (n);
						if (l > 0.0) n /= l;
						v.x = (float)q.x, v.y = (float)q.y, v.z = (float)q.z;
						v.nx = (float)n.x, v.ny = (float)n.y, v.nz = (float)n.z;
					}
					p.vtx.push_back (inset >= 0.0 ? fracture::InsideVertex (v, inset) : v);
				}
				p.idx.push_back ((uint16_t)at[i]);
			}
		}
		if (!p.idx.empty ()) parts.push_back (std::move (p));
	}
}

void VVessel::PrepareTorn ()
{
	DWORD sv = oapiGetVesselStructureVersion (hObj);
	// (the meshes seen from outside may change: the DG-V's airlock with its
	// bay open)
	std::vector<uint8_t> seen (meshes.size());
	for (size_t m = 0; m < meshes.size(); m++) seen[m] = meshes[m].mesh && (meshes[m].visMode & MESHVIS_EXTERNAL);
	if (torn ? torn->Version () == sv && seen == tornSeen : !sv) return;
	torn.reset ();
	tornSeen = std::move (seen);
	if (!sv || vessel->GetPartCount () < 2 || !fracture::CutTriangles ()) return;
	std::vector<TornMap::Mesh> ms (meshes.size());
	for (size_t m = 0; m < meshes.size(); m++) {
		const MeshRec &rec = meshes[m];
		if (rec.mesh && (rec.visMode & MESHVIS_EXTERNAL)) ms[m] = { rec.mesh->Template (), rec.xf, rec.mirrored };
	}
	torn = std::make_shared<TornMap> (hObj, std::move (ms), size, (uint32_t)std::hash<std::string>() (vessel->GetName ()));
}

uint32_t VVessel::FollowBreak ()
{
	const DWORD v = oapiGetVesselDamageVersion (hObj);
	if (!breakJob) {
		if (v == damageVersion || !cutMeshes || !BesideFrames ()) return breaksShown; // (nothing to do, or done in Update)
		if (torn->Version () != oapiGetVesselStructureVersion (hObj)) return breaksShown + 1; // (once its skin is looked at anew)
		auto c0 = std::chrono::steady_clock::now ();
		MakeBreak (v);
		fracture::Later ([w = std::weak_ptr<BreakJob> (breakJob)] { if (auto j = w.lock ()) j->Run (); }, true);
		vkc::Stats ().wallBuilds++, vkc::Stats ().wallMs += std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - c0).count (); // (this thread's part)
	}
	return breaksShown + (v == breakJob->version ? 1 : 2);
}

void VVessel::MakeBreak (DWORD version)
{
	fracture::Timing tim ("vessel, a break asked");
	auto job = std::make_shared<BreakJob> ();
	job->version = version;
	DWORD np = vessel->GetPartCount ();
	job->gone.assign (np, 0);
	for (DWORD k = 0; k < np; k++) {
		PARTINFO pi;
		if (vessel->GetPartInfo (k, &pi) && (pi.flags & PART_HIDDEN)) job->gone[k] = 1;
	}
	job->cut = std::make_shared<CutSkin> ();
	job->cut->mesh.resize (meshes.size());
	job->mesh.resize (meshes.size());
	for (size_t m = 0; m < meshes.size(); m++) {
		const MeshRec &rec = meshes[m];
		if (!rec.mesh) continue;
		BreakJob::Mesh &jm = job->mesh[m];
		const uint32_t ng = rec.mesh->nGroup();
		if (rec.visMode & MESHVIS_EXTERNAL) jm.hm = rec.mesh->Template ();
		jm.xf = rec.xf, jm.mirrored = rec.mirrored, jm.pose = rec.grpTransform;
		jm.pose.resize (ng, Mat4::Identity());
		job->cut->mesh[m].resize (ng);
		for (uint32_t g = 0; g < ng; g++) {
			const VkMesh::Group &vg = rec.mesh->GetGroup (g);
			jm.ntri.push_back (vg.nIndex / 3);
			jm.solid.push_back (!vg.transparent && !(vg.usrFlag & (VkMesh::GRP_HIDDEN | VkMesh::GRP_ADDITIVE)));
			std::vector<BYTE> &mask = job->cut->mesh[m][g].hidden;
			mask.assign (vg.nIndex / 3, 0);
			if (!version || !oapiGetVesselHiddenTriangles (hObj, (UINT)m, g, mask.data(), vg.nIndex / 3)) mask.clear ();
			else job->any = true;
		}
	}
	job->torn = torn;
	job->size = size, job->ctx = scene->Client()->Ctx();
	if (job->any && !torn && fracture::CutTriangles ())
		job->own = std::make_unique<fracture::Field> (hObj, size, (uint32_t)std::hash<std::string>() (vessel->GetName ()));
	job->walls = MakeWalls (job->cut);
	breakJob = std::move (job);
}

void VVessel::ShowBreak ()
{
	fracture::Timing tim ("vessel, a break shown");
	std::shared_ptr<BreakJob> job = std::move (breakJob);
	breakJob.reset ();
	breaksShown++;
	for (size_t m = 0; m < meshes.size() && m < job->cut->mesh.size(); m++) {
		MeshRec &rec = meshes[m];
		if (!rec.mesh) continue;
		for (uint32_t g = 0; g < rec.mesh->nGroup() && g < job->cut->mesh[m].size(); g++) {
			const std::vector<BYTE> &mask = job->cut->mesh[m][g].hidden;
			if (cut && damageVersion && m < cut->mesh.size() && g < cut->mesh[m].size() && cut->mesh[m][g].hidden == mask) continue; // (as it is)
			rec.mesh->SetHiddenTriangles (g, mask.empty() ? nullptr : mask.data());
		}
	}
	tim.Mark ("triangles");
	cut = job->cut, damageVersion = job->version;
	VulkanClient *gc = scene->Client();
	for (size_t m = 0; m < meshes.size(); m++) {
		MeshRec &rec = meshes[m];
		rec.walls = {}, rec.torn = {};
		WatchWalls (m);
		if (m < job->mesh.size()) rec.wallPose = job->mesh[m].pose; // (made for)
		if (!rec.mesh || m >= job->made.size() || !job->made[m].up) continue;
		BreakJob::Made &md = job->made[m];
		for (size_t i = 0; i < md.group.size(); i++)
			if (md.own[i]) SetLook (md.up->look[i], *rec.mesh, md.group[i]);
		rec.torn.mesh = std::make_unique<VkMesh> (gc->Ctx(), gc->TexMgr(), std::move (*md.up));
		rec.torn.group = std::move (md.group);
	}
	tim.Mark ("skin");
	wallJob = job->any ? job->walls : nullptr; // (not for what was there before)
	wallsDirty = false, wallsBuilt = oapiGetSysTime ();
}

void VVessel::WatchWalls (size_t m)
{
	MeshRec &rec = meshes[m];
	rec.wallPose = rec.grpTransform;
	rec.wallWatch.assign (rec.grpTransform.size(), 0);
	if (cut && m < cut->mesh.size())
		for (size_t g = 0; g < cut->mesh[m].size() && g < rec.wallWatch.size(); g++)
			if (!cut->mesh[m][g].hidden.empty()) rec.wallWatch[g] = 1;
}

void VVessel::BreakJob::Run ()
{
	std::lock_guard<std::mutex> lk (running);
	if (!drop && any) {
		if (fracture::CutTriangles ()) Cut ();
		if (!drop) walls->Start (); // (beside this)
		if (!drop) Skin ();
	} else walls->done = true;
	torn.reset ();
	done = true;
}

void VVessel::BreakJob::Cut ()
{
	fracture::Timing tim ("cut groups");
	const DWORD np = (DWORD)gone.size ();
	uint64_t goneSet = 0;
	for (DWORD k = 0; k < np && k < 63; k++) if (gone[k]) goneSet |= 1ull << k;
	if (torn) torn->Wait ();
	if (std::none_of (gone.begin(), gone.end(), [] (uint8_t x) { return x; })) return;
	const fracture::Field &field = torn ? torn->Field () : *own;
	auto shownPart = [&] (int k) { return k < 0 || k >= (int)np || !gone[k]; };
	auto side = [&] (const VECTOR3 &p) { return shownPart (field.PartAt (p)); };
	// the groups with triangles shown and not shown: each triangle cut
	// where the surface passes through it (the vessel's frame, unposed:
	// as the structure was made). The groups cut on threads, each its own
	// lists
	struct Job { size_t m; uint32_t g; MESHGROUP *mg; };
	std::vector<Job> jobs;
	for (size_t m = 0; m < mesh.size(); m++) {
		const Mesh &jm = mesh[m];
		if (!jm.hm || jm.mirrored) continue; // [parts] (a mirrored mesh's triangles are not cut: its parts are whole meshes)
		for (uint32_t g = 0; g < cut->mesh[m].size(); g++) {
			const std::vector<BYTE> &mask = cut->mesh[m][g].hidden;
			if (mask.empty() || !fracture::Cuttable (jm.hm, g)) continue;
			bool shown = std::any_of (mask.begin(), mask.end(), [] (BYTE b) { return b != 1; });
			MESHGROUP *mg = oapiMeshGroup (jm.hm, g);
			if (!shown || !mg || mg->nIdx / 3 != mask.size()) continue;
			jobs.push_back ({ m, g, mg });
		}
	}
	auto cutGroup = [&] (const Job &jb) {
		const uint32_t g = jb.g;
		MESHGROUP *mg = jb.mg;
		CutSkin::Grp &cg = cut->mesh[jb.m][g];
		std::vector<BYTE> &mask = cg.hidden;
		const Mat4 &xf = mesh[jb.m].xf;
		auto sideOf = [&] (const VECTOR3 &p) { return side (xf.TransformPoint (p)); }; // [parts] (the mesh's frame -> the vessel's)
		std::vector<uint8_t> &state = cg.state;
		state.assign (mask.size(), 0);
		const std::vector<uint64_t> *parts = torn ? torn->Parts (jb.m, g) : nullptr;
		if (parts && parts->size() != mask.size()) parts = nullptr;
		for (size_t k = 0; k < mask.size(); k++) {
			// (all of it on one side, as it is shown: nothing to do)
			int r = -1;
			if (parts) {
				const uint64_t in = (*parts)[k];
				if (!in) continue;
				if (in != TornMap::ACROSS) r = !(in & goneSet) ? 0 : !(in & ~goneSet) ? 1 : -1;
				if (r >= 0 && (r == 1) == (mask[k] == 1)) continue;
			}
			NTVERTEX v[3];
			bool ok = true;
			for (int j = 0; j < 3 && ok; j++) {
				WORD i = mg->Idx[k * 3 + j];
				if (i >= mg->nVtx) ok = false;
				else v[j] = mg->Vtx[i];
			}
			if (!ok) continue;
			if (r < 0) {
				if (const fracture::Memo *memo = parts ? torn->Memo (jb.m, g, (uint32_t)k) : nullptr)
					r = fracture::Cut (v, *memo, shownPart, [&] (const VECTOR3 &p) { return field.PartAt (xf.TransformPoint (p)); }, field.Resolution(), cg.keep, cg.lose);
				else r = fracture::Cut (v, _V(0, 0, 0), sideOf, field.Resolution(), cg.keep, cg.lose);
			}
			bool hid = mask[k] == 1;
			if ((r == 0 && !hid) || (r == 1 && hid)) continue; // (as it was)
			if (r != 2) (r ? cg.lose : cg.keep).insert ((r ? cg.lose : cg.keep).end(), v, v + 3);
			state[k] = 1, mask[k] = 1;
		}
	};
	// (with what is known of the skin little is left to cut)
	fracture::Share (jobs.size (), [&] (size_t i) { if (!drop) cutGroup (jobs[i]); }, torn ? 4u : std::max (1u, std::thread::hardware_concurrency ()));
	tim.Mark ("cut");
}

void VVessel::BreakJob::Skin ()
{
	fracture::Timing tim ("vessel, a break");
	// the places near the gaps, where the inside of the skin shows (only
	// there: elsewhere the vessel looks as it did, e.g. through its
	// windows): cells of a grid, wrapped (vessels are a few tens of them)
	const double cell = INSIDE_REACH * size;
	std::vector<uint8_t> gaps (64 * 64 * 64, 0);
	auto at = [] (int64_t x, int64_t y, int64_t z) { return (size_t)((x & 63) << 12 | (y & 63) << 6 | (z & 63)); };
	auto place = [cell] (const VECTOR3 &p, int64_t *k) {
		k[0] = (int64_t)std::floor (p.x / cell), k[1] = (int64_t)std::floor (p.y / cell), k[2] = (int64_t)std::floor (p.z / cell);
	};
	auto addGap = [&] (const VECTOR3 &c) {
		int64_t k[3];
		place (c, k);
		if (gaps[at (k[0], k[1], k[2])] & 2) return;
		gaps[at (k[0], k[1], k[2])] |= 2;
		for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) for (int l = -1; l <= 1; l++) gaps[at (k[0] + i, k[1] + j, k[2] + l)] |= 1;
	};
	auto atGap = [&] (const VECTOR3 &c) {
		int64_t k[3];
		place (c, k);
		return gaps[at (k[0], k[1], k[2])] != 0;
	};
	struct InsideOf { VECTOR3 at; uint32_t src; DWORD tri; }; // (tri: the first corner in keep)
	std::vector<InsideOf> insideOf;                // (pieces kept that may show their inside)
	const std::vector<WallJob::Src> &srcs = walls->srcs;
	auto solid = [&] (const WallJob::Src &s) { return mesh[s.m].solid[s.g] != 0; };
	for (uint32_t src = 0; src < srcs.size(); src++) {
		const WallJob::Src &s = srcs[src];
		const CutSkin::Grp &cg = cut->mesh[s.m][s.g];
		const MESHGROUP *mg = s.mg;
		const Mat4 V = s.xf * s.pose; // (its place: the group's frame -> the vessel's)
		for (DWORD k = 0; k < cg.hidden.size(); k++) {
			if (cg.hidden[k] != 1 || (!cg.state.empty() && cg.state[k])) continue; // (cut: by its pieces)
			const WORD *ix = mg->Idx + k * 3;
			if (ix[0] >= mg->nVtx || ix[1] >= mg->nVtx || ix[2] >= mg->nVtx) continue;
			const NTVERTEX &a = mg->Vtx[ix[0]], &b = mg->Vtx[ix[1]], &c = mg->Vtx[ix[2]];
			addGap (V.TransformPoint (_V((double)a.x + b.x + c.x, (double)a.y + b.y + c.y, (double)a.z + b.z + c.z) / 3.0));
		}
		// the pieces of the triangles cut
		for (int kept = 0; kept < 2; kept++) {
			const std::vector<NTVERTEX> &pc = kept ? cg.keep : cg.lose;
			for (size_t k = 0; k + 2 < pc.size(); k += 3) {
				const NTVERTEX &a = pc[k], &b = pc[k + 1], &c = pc[k + 2];
				VECTOR3 ct = V.TransformPoint (_V((double)a.x + b.x + c.x, (double)a.y + b.y + c.y, (double)a.z + b.z + c.z) / 3.0);
				if (!kept) addGap (ct);
				else if (solid (s)) insideOf.push_back ({ ct, src, (DWORD)k });
			}
		}
	}
	tim.Mark ("gaps");

	// the torn skin (made at a break only: it moves with its groups): the
	// pieces of the triangles cut, on the vessel (their group's texture and
	// material), and the inside of the skin near the gaps
	std::vector<std::vector<DWORD>> whole (srcs.size());   // (the inside: by source)
	std::vector<std::vector<NTVERTEX>> pieces (srcs.size());
	const double ofs = 0.15 * fracture::WallDepth (size);
	for (const InsideOf &io : insideOf) {
		if (!atGap (io.at)) continue;
		const NTVERTEX *v = &cut->mesh[srcs[io.src].m][srcs[io.src].g].keep[io.tri];
		fracture::AddInside (v[0], v[1], v[2], ofs, pieces[io.src]);
	}
	std::vector<std::vector<VkMesh::Part>> parts (srcs.size()); // (of each source)
	std::vector<size_t> inner (srcs.size(), 0);                 // (how many of them, the first, show the inside)
	fracture::Share (srcs.size (), [&] (size_t i) {
		if (drop) return;
		const WallJob::Src &s = srcs[i];
		const CutSkin::Grp &cg = cut->mesh[s.m][s.g];
		const MESHGROUP *mg = s.mg;
		if (solid (s)) { // (the triangles left whole near the gaps)
			const Mat4 V = s.xf * s.pose;
			for (DWORD k = 0; k < mg->nIdx / 3; k++) {
				if ((!cg.state.empty() && cg.state[k]) || (!cg.hidden.empty() && cg.hidden[k] == 1)) continue;
				const WORD *ix = mg->Idx + k * 3;
				if (ix[0] >= mg->nVtx || ix[1] >= mg->nVtx || ix[2] >= mg->nVtx) continue;
				const NTVERTEX &a = mg->Vtx[ix[0]], &b = mg->Vtx[ix[1]], &c = mg->Vtx[ix[2]];
				if (atGap (V.TransformPoint (_V((double)a.x + b.x + c.x, (double)a.y + b.y + c.y, (double)a.z + b.z + c.z) / 3.0))) whole[i].push_back (k);
			}
		}
		AddTriangles (mg, whole[i], nullptr, false, fracture::WallPart (true), parts[i], ofs);
		fracture::AddParts (pieces[i], parts[i], true);
		inner[i] = parts[i].size();
		if (!cg.keep.empty()) fracture::AddParts (cg.keep, parts[i], VkMesh::Part ()); // (its look: ShowBreak)
	});
	tim.Mark ("skin");
	made.resize (mesh.size());
	for (size_t m = 0, i = 0; m < mesh.size() && !drop; m++) {
		std::vector<VkMesh::Part> all;
		for (; i < srcs.size() && srcs[i].m == m; i++) // (the sources: in the order of the meshes)
			for (size_t k = 0; k < parts[i].size(); k++) {
				all.push_back (std::move (parts[i][k]));
				made[m].group.push_back (srcs[i].g), made[m].own.push_back (k >= inner[i]);
			}
		if (!all.empty()) made[m].up = std::make_unique<VkMesh::Upload> (ctx, std::move (all));
	}
	tim.Mark ("buffers");
}

std::shared_ptr<VVessel::WallJob> VVessel::MakeWalls (std::shared_ptr<const CutSkin> of)
{
	auto job = std::make_shared<WallJob> ();
	const TornMap *tm = torn.get ();
	for (size_t m = 0; m < meshes.size() && tm; m++) // (still of these meshes?)
		for (uint32_t g = 0; g < tm->GroupCount (m) && tm; g++)
			if (!meshes[m].mesh || g >= meshes[m].mesh->nGroup() || meshes[m].mesh->GetGroup (g).nIndex / 3 != tm->GroupTriangles (m, g)) tm = nullptr;
	for (size_t m = 0; m < meshes.size() && m < of->mesh.size(); m++) {
		const MeshRec &rec = meshes[m];
		if (!rec.mesh || !(rec.visMode & MESHVIS_EXTERNAL)) continue;
		if (rec.mirrored) continue; // [parts] (no walls in a mirrored mesh: its parts are whole meshes)
		MESHHANDLE hm = rec.mesh->Template ();
		if (!hm) continue;
		for (uint32_t g = 0; g < rec.mesh->nGroup() && g < of->mesh[m].size(); g++) {
			MESHGROUP *mg = oapiMeshGroup (hm, g);
			if (!mg || mg->nIdx / 3 != rec.mesh->GetGroup (g).nIndex / 3) continue;
			const Mat4 &M = g < rec.grpTransform.size() ? rec.grpTransform[g] : Mat4::Identity();
			job->srcs.push_back ({ m, g, mg, rec.xf, M, M.AffineInverse () * rec.xfInv, tm && g < tm->GroupCount (m) ? tm->First (m, g) : SIZE_MAX });
		}
	}
	job->cut = std::move (of);
	if (tm) job->torn = torn;
	job->size = size, job->seed = (uint32_t)std::hash<std::string>() (vessel->GetName ()), job->ctx = scene->Client()->Ctx();
	job->self = job;
	wallJobs.push_back (job);
	return job;
}

void VVessel::WallJob::Start ()
{
	fracture::Later ([w = self] { if (auto j = w.lock ()) j->Run (); });
}

void VVessel::WallJob::Run ()
{
	std::lock_guard<std::mutex> lk (running);
	if (drop) { done = true; return; }
	// the triangles at the tear, by what is known of the skin: those that
	// may share an edge with one lost (all of them, without a map)
	std::vector<uint8_t> near;
	if (torn) {
		std::vector<uint8_t> kind (torn->TriangleCount (), 0);
		for (size_t m = 0; m < cut->mesh.size(); m++)
			for (uint32_t g = 0; g < torn->GroupCount (m); g++) {
				const uint32_t nt = torn->GroupTriangles (m, g);
				uint8_t *k = kind.data() + torn->First (m, g);
				const CutSkin::Grp *cg = g < cut->mesh[m].size() ? &cut->mesh[m][g] : nullptr;
				if (!cg || cg->hidden.size() != nt) { memset (k, 1, nt); continue; }
				const bool state = cg->state.size() == nt;
				for (uint32_t i = 0; i < nt; i++) k[i] = state && cg->state[i] ? 3 : cg->hidden[i] == 1 ? 2 : 1;
			}
		torn->NearCut (kind, near);
	}
	// ... in the vessel's frame as posed
	std::vector<fracture::Tri> tris;
	size_t n = 0;
	for (uint8_t x : near) n += x;
	for (const Src &s : srcs) n += (cut->mesh[s.m][s.g].keep.size () + cut->mesh[s.m][s.g].lose.size ()) / 3;
	tris.reserve (n);
	for (size_t i = 0; i < srcs.size (); i++) {
		const Src &s = srcs[i];
		const CutSkin::Grp &cg = cut->mesh[s.m][s.g];
		const uint8_t *edge = near.empty () || s.first == SIZE_MAX ? nullptr : near.data () + s.first;
		for (DWORD k = 0; k < s.mg->nIdx / 3; k++) {
			if (!cg.state.empty () && cg.state[k]) continue; // (drawn by its pieces)
			if (edge && !edge[k]) continue;
			fracture::Tri t;
			VECTOR3 nm{};
			bool ok = true;
			for (int j = 0; j < 3; j++) {
				WORD x = s.mg->Idx[k * 3 + j];
				if (x >= s.mg->nVtx) { ok = false; break; }
				const NTVERTEX &vx = s.mg->Vtx[x];
				VECTOR3 p = _V(vx.x, vx.y, vx.z);
				t.p[j] = s.xf.TransformPoint (s.pose.TransformPoint (p));
				nm += s.xf.TransformPoint (s.pose.TransformPoint (p + _V(vx.nx, vx.ny, vx.nz))) - t.p[j];
			}
			if (!ok || length (nm) < 1e-9) continue;
			t.n = unit (nm);
			t.src = (uint32_t)i;
			t.kept = cg.hidden.empty () || cg.hidden[k] != 1;
			tris.push_back (t);
		}
		// the pieces of the triangles cut
		if (!cg.state.empty ())
			for (int kept = 0; kept < 2; kept++) {
				const std::vector<NTVERTEX> &pc = kept ? cg.keep : cg.lose;
				for (size_t k = 0; k + 2 < pc.size(); k += 3) {
					fracture::Tri t;
					for (int j = 0; j < 3; j++) t.p[j] = s.xf.TransformPoint (s.pose.TransformPoint (_V(pc[k + j].x, pc[k + j].y, pc[k + j].z)));
					VECTOR3 nm = crossp (t.p[1] - t.p[0], t.p[2] - t.p[0]);
					if (length (nm) < 1e-12) continue;
					VECTOR3 vn = _V(pc[k].nx + pc[k + 1].nx + pc[k + 2].nx, pc[k].ny + pc[k + 1].ny + pc[k + 2].ny, pc[k].nz + pc[k + 1].nz + pc[k + 2].nz);
					t.n = unit (nm);
					if (dotp (t.n, s.xf.TransformPoint (s.pose.TransformPoint (vn)) - s.xf.TransformPoint (s.pose.TransformPoint (_V(0, 0, 0)))) < 0.0) t.n = -t.n;
					t.src = (uint32_t)i;
					t.kept = kept != 0;
					tris.push_back (t);
				}
			}
	}
	fracture::RayFn ray;
	if (torn) ray = [this] (const VECTOR3 &o, const VECTOR3 &d, double reach) { return torn->RayHit (o, d, reach, 1e-3); };
	std::vector<std::vector<NTVERTEX>> walls; // (by source)
	fracture::Walls (tris, fracture::WallDepth (size), 1e-3, seed, walls, ray);
	std::vector<std::vector<VkMesh::Part>> parts (cut->mesh.size());
	made.resize (cut->mesh.size());
	for (size_t s = 0; s < walls.size(); s++) {
		// back to the frame of the group, unposed
		const Mat4 &B = srcs[s].back;
		const VECTOR3 o = B.TransformPoint (_V(0, 0, 0));
		for (NTVERTEX &vx : walls[s]) {
			VECTOR3 p = B.TransformPoint (_V(vx.x, vx.y, vx.z)), n = unit (B.TransformPoint (_V(vx.nx, vx.ny, vx.nz)) - o);
			vx.x = (float)p.x, vx.y = (float)p.y, vx.z = (float)p.z;
			vx.nx = (float)n.x, vx.ny = (float)n.y, vx.nz = (float)n.z;
		}
		if (walls[s].empty()) continue;
		fracture::AddParts (walls[s], parts[srcs[s].m]);
		made[srcs[s].m].group.resize (parts[srcs[s].m].size(), srcs[s].g);
	}
	for (size_t m = 0; m < parts.size(); m++)
		if (!parts[m].empty()) made[m].up = std::make_unique<VkMesh::Upload> (ctx, std::move (parts[m]));
	torn.reset ();
	done = true;
}

void VVessel::FinishWalls (WallJob &job)
{
	VulkanClient *gc = scene->Client();
	for (size_t m = 0; m < meshes.size(); m++) {
		MeshRec &rec = meshes[m];
		rec.walls = {};
		if (m >= job.made.size() || !job.made[m].up) continue;
		rec.walls.mesh = std::make_unique<VkMesh> (gc->Ctx(), gc->TexMgr(), std::move (*job.made[m].up));
		rec.walls.group = std::move (job.made[m].group);
		for (uint32_t g : rec.walls.group) if (g < rec.wallWatch.size()) rec.wallWatch[g] = 1;
	}
}

void VVessel::UpdateTracks ()
{
	// wheels and gear on bare ground near the camera leave tracks
	GroundTracks *gt = scene->Tracks ();
	if (scene->Fires () && camDist < 8000.0) scene->Fires ()->strikes.Touch (scene, hObj, vessel->GetSurfaceRef (), size);
	if (!gt) return;
	DWORD n = std::min (vessel->GetTouchdownPointCount (), (DWORD)3); // (the gear: the first three)
	OBJHANDLE hp = vessel->GetSurfaceRef ();
	PlumeRenderer *pr = scene->Plumes ();
	bool near = camDist < 3000.0 && hp && vessel->GroundContact ();
	for (DWORD i = 0; i < n; i++) {
		TOUCHDOWNVTX tv;
		if (!near || !vessel->GetTouchdownPoint (tv, i)) { gt->NoContact (hObj, (int)i); waterContact[i] = 0; continue; }
		VECTOR3 g, pp;
		vessel->Local2Global (tv.pos, g);
		oapiGetGlobalPos (hp, &pp);
		VECTOR3 up = unit (g - pp);
		// the ground below the point: bare terrain only (not bases or vessels)
		double t = 0.0;
		VECTOR3 vn = scene->ViewDir (up);
		int kind = 0;
		if (pr && pr->rayCast) {
			if (!pr->rayCast (id, scene->ViewPos (g + up), scene->ViewDir (-up), 1.5, t, vn, &kind) || kind != 0) {
				gt->NoContact (hObj, (int)i);
				waterContact[i] = 0;
				continue;
			}
		} else t = 1.0;
		if (vksurf::QueryGlobal (scene, hp, g).IsWater ()) { // (no tracks on water: foam and ripples round the leg)
			gt->NoContact (hObj, (int)i);
			if (WaterFx *wf = scene->Water ()) {
				VECTOR3 hv;
				vessel->GetGroundspeedVector (FRAME_HORIZON, hv);
				double R0 = std::clamp (0.03 * size, 0.4, 1.5);
				if (!waterContact[i] && -hv.y > 0.3) wf->Impulse (hp, g, 2.0 * R0, std::clamp (-hv.y / 3.0, 0.2, 1.0)); // (touching down)
				wf->Feed (hp, ((uint64_t)id << 16) | 0x100 | i, g, R0, std::clamp (0.3 + vessel->GetGroundspeed () / 10.0, 0.3, 1.0), 0.0, WaterFx::Kind::Contact);
			}
			waterContact[i] = 1;
			continue;
		}
		waterContact[i] = 0;
		// no tracks on paved ground: runways (their mesh lies flush with the
		// terrain, which the ray above may hit first), pads, decks
		{
			double lng, lat, rad;
			oapiGlobalToEqu (hp, g, &lng, &lat, &rad);
			if (oapiSurfacePaved (hp, lng, lat)) { gt->NoContact (hObj, (int)i); continue; }
		}
		// (track size from the vessel's size and mass: about 0.15 m wide and
		// 2 cm deep for the delta-glider)
		double hw = std::clamp (0.012 * size, 0.05, 0.4);
		double depth = std::clamp (0.01 * std::cbrt (vessel->GetMass () / 1000.0), 0.008, 0.08);
		gt->Contact (hObj, (int)i, hp, g + up * (1.0 - t), scene->GlobalDir (vn), hw, depth);
	}
}

// ----------------------------------------------------------------------
// Animations
//
// The mesh is stored in the animation's default state. Each component maps
// the animation state onto a progress 0..1 over [state0,state1]; its
// transformation is evaluated for the difference between the current and
// the default progress. Child components inherit the transformation of
// their parents.

namespace {

	double Progress (const ANIMATIONCOMP *c, double state)
	{
		if (c->state1 == c->state0) return state >= c->state0 ? 1.0 : 0.0;
		return std::clamp ((state - c->state0) / (c->state1 - c->state0), 0.0, 1.0);
	}

	Mat4 LocalTransform (const ANIMATIONCOMP *c, double state, double defstate)
	{
		double p = Progress (c, state), p0 = Progress (c, defstate);
		double dp = p - p0;
		MGROUP_TRANSFORM *tr = c->trans;
		if (!tr || dp == 0.0) return Mat4::Identity();
		switch (tr->Type()) {
		case MGROUP_TRANSFORM::ROTATE: {
			auto *rot = static_cast<MGROUP_ROTATE*>(tr);
			double len = length (rot->axis);
			if (len == 0.0) return Mat4::Identity();
			return Mat4::RotationAbout (rot->ref, rot->axis / len, rot->angle * dp);
		}
		case MGROUP_TRANSFORM::TRANSLATE: {
			auto *trn = static_cast<MGROUP_TRANSLATE*>(tr);
			return Mat4::Translation (trn->shift * dp);
		}
		case MGROUP_TRANSFORM::SCALE: {
			auto *scl = static_cast<MGROUP_SCALE*>(tr);
			auto f = [](double s, double prog) { return 1.0 + (s - 1.0) * prog; };
			auto ratio = [&](double s) { double d = f(s, p0); return d != 0.0 ? f(s, p) / d : 1.0; };
			return Mat4::Translation (scl->ref) *
				Mat4::Scale (ratio (scl->scale.x), ratio (scl->scale.y), ratio (scl->scale.z)) *
				Mat4::Translation (-scl->ref);
		}
		default:
			return Mat4::Identity();
		}
	}

} // namespace

void VVessel::UpdateAnimations ()
{
	for (auto &rec : meshes) {
		rec.prevGrpTransform = rec.grpTransform;
		rec.prevXf = rec.haveXf ? rec.frameXf : rec.xf, rec.frameXf = rec.xf, rec.haveXf = true;
		std::fill (rec.grpTransform.begin(), rec.grpTransform.end(), Mat4::Identity());
	}

	ANIMATION *anim = nullptr;
	UINT nanim = vessel->GetAnimPtr (&anim);
	if (!nanim || !anim) return;

	// owning animation of each component (needed for the state of parent components)
	std::unordered_map<const ANIMATIONCOMP*, const ANIMATION*> owner;
	for (UINT a = 0; a < nanim; a++)
		for (UINT c = 0; c < anim[a].ncomp; c++)
			owner[anim[a].comp[c]] = &anim[a];

	std::unordered_map<const ANIMATIONCOMP*, Mat4> compMatrix;
	std::function<Mat4(const ANIMATIONCOMP*)> CompMatrix = [&](const ANIMATIONCOMP *c) -> Mat4 {
		auto it = compMatrix.find (c);
		if (it != compMatrix.end()) return it->second;
		const ANIMATION *a = owner.count (c) ? owner[c] : nullptr;
		Mat4 M = a ? LocalTransform (c, a->state, a->defstate) : Mat4::Identity();
		if (c->parent) M = CompMatrix (c->parent) * M;
		compMatrix[c] = M;
		return M;
	};

	for (UINT a = 0; a < nanim; a++) {
		for (UINT ci = 0; ci < anim[a].ncomp; ci++) {
			const ANIMATIONCOMP *c = anim[a].comp[ci];
			MGROUP_TRANSFORM *tr = c->trans;
			if (!tr || !tr->grp || !tr->ngrp) continue;
			Mat4 M = CompMatrix (c);
			if (tr->mesh == LOCALVERTEXLIST) {
				VECTOR3 *list = (VECTOR3*)tr->grp;
				auto it = vtxListDefaults.find (list);
				if (it == vtxListDefaults.end())
					it = vtxListDefaults.emplace (list, std::vector<VECTOR3> (list, list + tr->ngrp)).first;
				for (UINT k = 0; k < tr->ngrp && k < it->second.size(); k++)
					list[k] = M.TransformPoint (it->second[k]);
			} else if (tr->mesh < meshes.size() && meshes[tr->mesh].mesh) {
				MeshRec &rec = meshes[tr->mesh];
				for (UINT k = 0; k < tr->ngrp; k++) {
					UINT g = tr->grp[k];
					if (g < rec.grpTransform.size())
						rec.grpTransform[g] = M * rec.grpTransform[g];
				}
			}
		}
	}
}

void VVessel::Render (RenderPass pass)
{
	bool internal = scene->CockpitOf (hObj);
	bool vc = internal && oapiCockpitMode() == COCKPIT_VIRTUAL;
	const bool inCabin = scene->CabinOf (vessel);
	bool oldCabin = internal; // (a cockpit of the old kind: no mesh of the ship is a VkMesh::GRP_CABIN one)
	for (const MeshRec &rec : meshes) oldCabin = oldCabin && !(rec.mesh && rec.mesh->IsCabin ());
	Mat4 mv = scene->ModelView (gpos, grot);
	// (all of the fill light, in a hill's shadow and under a sun at the horizon
	// too, not GroundFill: without it a ship was black before a sunlit mountain,
	// however far the camera opened)
	scene->Sunlight (gpos);
	scene->SetObjectGlassGlow (glassGlow[scene->InView ()]);
	if (pass == RenderPass::Depth) SetMotion ();
	SetHeating ();

	// virtual cockpit displays: MFD and HUD surfaces replace the textures of the registered groups
	std::vector<std::vector<GroupTexOverride>> ovr;
	if (vc) {
		ovr.resize (meshes.size());
		VulkanClient *gc = scene->Client();
		for (int i = 0; i < MAXMFD; i++) {
			const VCMFDSPEC *spec = nullptr;
			SURFHANDLE surf = gc->GetVCMFDSurface (i, &spec);
			if (surf && spec && spec->nmesh < meshes.size())
				ovr[spec->nmesh].push_back ({ spec->ngroup, (VkTexture*)surf, false });
			else if (!surf && spec && oldCabin && spec->nmesh < meshes.size())
				ovr[spec->nmesh].push_back ({ spec->ngroup, gc->TexMgr ()->White (), false, true }); // (switched off: an old cockpit's mesh has a white screen there)
		}
		const VCHUDSPEC *hs = nullptr;
		SURFHANDLE hud = gc->GetVCHUDSurface (&hs);
		if (hud && hs && hs->nmesh < meshes.size())
			ovr[hs->nmesh].push_back ({ hs->ngroup, (VkTexture*)hud, true });
	}

	if (pass == RenderPass::Depth) scene->JoinRT (mv);
	for (size_t m = 0; m < meshes.size(); m++) {
		MeshRec &rec = meshes[m];
		if (!rec.mesh) continue;
		bool visible;
		if (!internal)
			visible = (rec.visMode & MESHVIS_EXTERNAL) != 0;
		else
			visible = (rec.visMode & MESHVIS_COCKPIT) || (vc && (rec.visMode & MESHVIS_VC)) || (rec.visMode & MESHVIS_EXTPASS);
		if (!visible) continue;
		scene->SetOldCabin (oldCabin && (rec.visMode & (MESHVIS_COCKPIT | MESHVIS_VC)));
		Mat4 meshMv = mv * rec.xf;
		const bool moved = pass == RenderPass::Depth && rec.haveXf && std::memcmp (rec.prevXf.m, rec.xf.m, sizeof(rec.xf.m)) != 0;
		if (moved) { const Mat4 back = rec.prevXf * rec.xfInv; SetMotion (&back); scene->SetMoved (&rec.prevXf, &rec.xf); } // (VESSEL::SetMeshTransform each frame)
		scene->SetCabin (inCabin && rec.mesh->IsCabin ());
		scene->SetInside (internal);
		// (the hull's heat not on what is only inside: at night a cabin's walls glowed like its nose)
		if (internal) {
			if (rec.visMode & MESHVIS_EXTERNAL) SetHeating ();
			else scene->SetObjectHeat (_V(0, 0, 0), 0.0f);
		}
		scene->DrawMesh (rec.mesh.get(), meshMv, pass, &rec.grpTransform, &rec.grpVisible,
			(m < ovr.size() && !ovr[m].empty()) ? &ovr[m] : nullptr,
			rec.prevGrpTransform.size() == rec.grpTransform.size() ? &rec.prevGrpTransform : nullptr);
		for (const MeshRec::Shell *sh : { &rec.walls, &rec.torn }) {
			if (!sh->mesh) continue;
			WallTransforms (rec, sh->group);
			// (what is hidden from the cockpit, its walls and torn edges too: a lost nose petal's stood black in the windscreen)
			if (internal)
				for (size_t i = 0; i < sh->group.size (); i++)
					if (sh->group[i] < rec.mesh->nGroup () && (rec.mesh->GetGroup (sh->group[i]).usrFlag & VkMesh::GRP_OUTSIDE)) wallVis[i] = false;
			scene->DrawMesh (sh->mesh.get(), meshMv, pass, &wallTf, &wallVis, nullptr, &wallPrevTf);
		}
		if (moved) SetMotion (), scene->SetMoved (nullptr, nullptr);
	}
	if (pass == RenderPass::Depth) scene->FlushRT ();
	static const float noGlow[3] = { 0, 0, 0 };
	scene->SetOldCabin (false);
	scene->SetCabin (false);
	scene->SetInside (false);
	scene->SetObjectGlassGlow (noGlow);
	scene->SetObjectHeat (_V(0, 0, 0), 0.0f);
	if (pass == RenderPass::Transparent) RenderExhaust ();
}

bool VVessel::Carried (const VESSEL *v)
{
	for (DWORD i = 0, n = v->AttachmentCount (true); i < n; i++)
		if (v->GetAttachmentStatus (v->GetAttachmentHandle (true, i))) return true;
	return false;
}

bool VVessel::Sheath (SheathState &s) const
{
	// stagnation-point heat flux (Sutton-Graves, 1 m nose radius) [W/m^2]
	VESSEL *v = oapiGetVesselInterface (hObj);
	VECTOR3 as;
	v->GetAirspeedVector (FRAME_LOCAL, as);
	double spd = length (as), rho = v->GetAtmDensity ();
	s.flux = 1.74e-4 * sqrt (rho) * spd * spd * spd;
	const double T = SheathState::StagnationTemp (spd, v->GetAtmRef ());
	s.level = SheathState::Level (s.flux, T); // (the hull's heating: onset 5e4 W/m^2, a faint one on a 2 km/s suborbital reentry)
	s.glow = SheathState::Glow (s.flux, T);   // (the gas's: from 3e4 W/m^2, about 100 km at orbital speed)
	if (std::max (s.glow, s.level) <= 0.0f || spd <= 0.0) return false;
	s.dirGlobal = mul (grot, as / spd);
	s.speed = spd;
	s.dirView = scene->ViewDir (s.dirGlobal);
	s.refView = scene->ViewDir (mul (grot, std::fabs (as.y / spd) < 0.9 ? _V(0, 1, 0) : _V(0, 0, 1))); // (the vessel's up, or its nose: across the flow)
	return true;
}

void VVessel::SetHeating ()
{
	SheathState s;
	if (!Sheath (s)) {
		scene->SetObjectHeat (_V(0, 0, 0), 0.0f);
		return;
	}
	// (held at night as the gas is, by the direction's length: mesh.frag takes its fourth power)
	scene->SetObjectHeat (s.dirView * pow (SheathState::Hold (scene->displayExposure, 1.0f), 0.25), s.level);
}

void VVessel::DrawPlasma (PlasmaRenderer &pr)
{
	if (reentryLegacy < 0) {
		PlumeRenderer *plumes = scene->Plumes ();
		reentryLegacy = plumes && plumes->config.ReentryLegacy (vessel) ? 1 : 0;
	}
	if (reentryLegacy) return;
	SheathState s;
	if (!Sheath (s) || s.glow <= 0.0f || Carried (vessel)) return; // (the hull hot, the gas dark)
	s.inside = scene->CockpitOf (hObj); // (the gas past its windows)
	s.upView = scene->ViewDir (mul (grot, _V(0, 1, 0)));
	Mat4 mv = scene->ModelView (gpos, grot);
	int i = pr.AddSheath (s, size, mv.TransformPoint (_V(0, 0, 0)), this);
	if (i < 0) return;
	for (size_t m = 0; m < meshes.size(); m++) {
		MeshRec &rec = meshes[m];
		if (!rec.mesh || !(rec.visMode & MESHVIS_EXTERNAL)) continue;
		pr.AddMesh (i, rec.mesh.get(), mv * rec.xf, &rec.grpTransform, &rec.grpVisible);
	}
}

void VVessel::DrawShocks (ShockRenderer &sr)
{
	const double mach = vessel->GetMachNumber (), rho = vessel->GetAtmDensity ();
	if (mach < 0.25 || rho < 0.01 || scene->CockpitOf (hObj)) return;
	VECTOR3 as;
	if (!vessel->GetAirspeedVector (FRAME_LOCAL, as) || length (as) < 50.0) return;
	const double spd = length (as);
	// the air's moisture: near the ground of a world with water, less with
	// height (Contrail.h: this session's)
	OBJHANDLE hp = vessel->GetAtmRef ();
	const ATMCONST *atm = hp ? oapiGetPlanetAtmConstants (hp) : nullptr;
	double wet = 0.0;
	if (atm && atm->O2pp > 0.0)
		wet = (0.45 + 0.55 * contrail::SessionHumidity (hp)) * (1.0 - contrail::Smooth (3e3, 11e3, vessel->GetAltitude ()));
	ShockState s;
	s.mach = mach;
	s.shock = ShockState::ShockOf (mach, rho);
	s.cone = ShockState::ConeOf (mach, wet);
	s.wing = ShockState::WingOf (mach, wet, std::fabs (vessel->GetLift ()) / std::max (9.81 * vessel->GetMass (), 1.0));
	if (std::max ({ s.shock, s.cone, s.wing }) < 0.01f) return;
	s.sinAoA = (float)std::min (std::fabs (as.y) / spd, 1.0);
	s.sunlight = (float)scene->Sunlight (gpos);
	s.dirView = scene->ViewDir (mul (grot, as / spd));
	s.refView = scene->ViewDir (mul (grot, std::fabs (as.y / spd) < 0.9 ? _V(0, 1, 0) : _V(0, 0, 1)));
	Mat4 mv = scene->ModelView (gpos, grot);
	int i = sr.Add (s, size, mv.TransformPoint (_V(0, 0, 0)));
	if (i < 0) return;
	for (MeshRec &rec : meshes)
		if (rec.mesh && (rec.visMode & MESHVIS_EXTERNAL)) sr.AddMesh (i, rec.mesh.get (), mv * rec.xf, &rec.grpTransform, &rec.grpVisible);
}

void VVessel::DrawWarpField (WarpFieldRenderer &wf)
{
	WARPSTATE st;
	if (!oapiGetWarpState (hObj, &st) || st.phase != 2 || st.strength <= 0.0) return;
	const Mat4 mv = scene->ModelView (gpos, grot);
	wf.Add (st.strength, st.speed, size, mv.TransformPoint (_V(0, 0, 0)), scene->ViewDir (st.course), scene->ViewDir (mul (grot, _V(0, 1, 0))), scene->CockpitOf (hObj));
}

double VVessel::LegacyReentry () const
{
	double s = -1.0;
	for (const VkParticleStream *ps : scene->Client ()->ParticleStreams ())
		if (ps->GetKind () == VkParticleStream::Kind::Reentry && ps->Source () == hObj) s = std::max (s, ps->Strength ());
	return s;
}

// The plasma's wake: the shock layer's glowing gas streams off the edge of
// the sheath and closes behind the vessel in a luminous tail some tens of
// vessel lengths long, cooling from the sheath's colour through orange to a
// dull red (ParticleSystem::Emission::ramp); each particle drawn as a streak
// along its motion through the air. Far behind, an afterglow along the path:
// the ionised air recombining for a few seconds, a faint streak kilometres
// long that shows a reentry from afar at night.
namespace {
	// the reentry plasma's wake behind a body moving at airspeed air (global;
	// vel its global velocity) through the air, its outline the ellipsoid of
	// semi-axes ax (local, rotation grot), heated to level (SheathState): the
	// glowing gas streaming off nrim points of the outline and its core
	// (wake), and the afterglow along its path (trail: PlasmaTrails); k: its
	// strength.
	// rateScale: the emissions' share (debris: many pieces at once). Both
	// VVessel (EmitWake) and VDebris (EmitReentry)
	void EmitPlasmaWake (Scene *scene, ParticleSystem *sys, ParticleRing &wake, double &wakeAcc, uint32_t &trail,
		const VECTOR3 &gpos, const MATRIX3 &grot, const VECTOR3 &vel, const VECTOR3 &air, const double ax[3], double k, float level, double dt,
		const int NRIM, double rateScale, double alphaScale = 1.0, double lifeScale = 1.0, double glowSize = 0.0, bool nearWake = true, double kt = -1.0)
	{
		double V = length (air);
		VECTOR3 f = air / V;          // motion through the air (global)
		VECTOR3 airVel = vel - air;   // the air's own velocity
		double len = 2.0 * std::max ({ ax[0], ax[1], ax[2] }); // [m] its length
		VECTOR3 fl = tmul (grot, f);  // (local)
		VECTOR3 u1 = unit (crossp (fl, std::fabs (fl.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0))), u2 = crossp (fl, u1);
		// (the gas leaving the sheath has cooled a little: its colour a step
		// down the sheath's, orange-pink at peak heating)
		float col[3];
		SheathState::Colour (0.7f * level, col);
		col[1] *= 0.85f, col[2] = std::min (1.0f, 0.95f * col[2] + 0.08f); // (a touch pinker: dim orange edges read as brown smoke)
		VkTexture *tex = scene->FireballTexture (5); // (a smooth glow: puffs with structure read as smoke)

		// near: from the outline (pushed a little downstream) and the tail's
		// core; the gas entrained at a fraction of the vessel's speed (a streak
		// of its motion through the air) and left behind, the wake some 15
		// vessel lengths long
		const double ENTRAIN = 0.2;
		static std::minstd_rand rngWake (777);
		double life = std::clamp (15.0 * lifeScale * len / ((1.0 - ENTRAIN) * V), 0.04, 1.0);
		double psize = 0.28 * len;
		// (a streak is drawn centred on its particle: emitted half its length
		// downstream, so that it does not reach ahead of the hull)
		double streak = 0.015;                                       // [s]
		double half = streak * ENTRAIN * V;                          // [m]
		double spacing = std::max (0.2 * psize, 0.2 * half); // (overlapping a lot: one luminous body, not beads)
		double rate = std::min ((1.0 - ENTRAIN) * V / spacing, 1500.0) * (NRIM + 2) * rateScale; // [1/s] all sources
		if (nearWake && sys->Reserve (wake, rate, life, ParticleSystem::Class::PlasmaWake, 0.0, tex, true)) {
			wakeAcc += rate * dt;
			uint32_t n = (uint32_t)wakeAcc;
			wakeAcc -= n;
			// (a share each for the rim's sources, the core the rest: about two)
			uint32_t per = std::max (n / (NRIM + 2), 1u);
			int first = (int)(rngWake () % NRIM);
			for (int j = 0; j <= NRIM && n; j++) {
				int i = j == NRIM ? NRIM : (first + j) % NRIM;
				uint32_t m = i == NRIM ? n : std::min (n, per);
				n -= m;
				VECTOR3 lp;
				if (i < NRIM) {
					double a = (i + 0.5) * 2.0 * PI / NRIM;
					VECTOR3 u = u1 * cos (a) + u2 * sin (a);
					double sup = sqrt ((u.x * ax[0]) * (u.x * ax[0]) + (u.y * ax[1]) * (u.y * ax[1]) + (u.z * ax[2]) * (u.z * ax[2]));
					lp = u * (0.9 * sup);
				} else lp = _V(0, 0, 0);
				VECTOR3 src = gpos + mul (grot, lp) - f * (0.25 * len + half);
				ParticleSystem::Emission e{};
				e.p1 = src, e.p0 = src - vel * dt;
				e.vel = airVel + air * ENTRAIN, e.dir = f;
				e.v0 = 0.0, e.spread = 0.006 * V;
				e.lifetime = life, e.dt = dt;
				e.size = psize * (i == NRIM ? 1.4 : 1.0), e.growth = 0.4 * len / life;
				e.alpha = 0.06 * k * k * alphaScale; // (luminous, not a searchlight: brighter, it took the auto exposure down - the night sky went black)
				e.slowdown = 2.0;
				e.emissive = true, e.tinted = true, e.ramp = true;
				for (int c = 0; c < 3; c++) e.albedo[c] = col[c];
				e.cls = ParticleSystem::Class::PlasmaWake;
				e.streak = (float)streak;
				sys->Emit (wake, e, m);
			}
		}
		// far: the afterglow, at rest in the air - a ribbon along the path
		// (PlasmaTrails), about a piece's width (glowSize), widening behind it
		// (a vessel's, of hundreds of kilometres: ReentryTrails)
		PlasmaTrails *trails = scene->Trails ();
		// (kt: its strength, by the gas's glow - SheathState::glow, from
		// about 100 km at orbital speed; the heating level, k, rises later)
		if (kt < 0.0) kt = k;
		if (glowSize > 0.0 && kt > 0.15 && trails && trails->enabled) {
			PlasmaTrails::Lay l{};
			l.pos = gpos;
			l.airVel = airVel, l.speed = V, l.simt = oapiGetSimTime ();
			l.width = (float)glowSize;
			// (0.35 s, 2.5 km at orbital speed, widening to 2.5 times its width)
			l.life = (float)(0.36 * std::min (1.0, kt * 1.5));
			l.growth = (float)(1.5 * glowSize / l.life);
			// (the puffs it replaces: 0.08 of their colour each, two or three
			// of them overlapping)
			l.alpha = (float)(0.15 * (kt - 0.15) / 0.85 * alphaScale);
			// (the recombining air: the sheath's colour towards red-pink)
			float hc[3];
			SheathState::Colour (level, hc);
			SheathState::TrailColour (hc, l.col);
			l.fadeIn = (float)(2.0 * glowSize);
			trail = trails->Add (trail, l);
		}
	}
}

void VVessel::EmitWake (double dt)
{
	ParticleSystem *sys = scene->Particles ();
	if (reentryLegacy < 0) {
		PlumeRenderer *plumes = scene->Plumes ();
		reentryLegacy = plumes && plumes->config.ReentryLegacy (vessel) ? 1 : 0;
	}
	SheathState sh;
	if (!sys || !sys->enabled || dt <= 0.0 || reentryLegacy == 1 || !Sheath (sh) || Carried (vessel)) return;
	// (an add-on's reentry streams decide when it starts: their amin/amax
	// over the friction power; none: the heating alone)
	double leg = LegacyReentry ();
	double lf = leg < 0.0 ? 1.0 : std::clamp (leg / 0.15, 0.0, 1.0);
	// (the afterglow by the gas's glow, as the plasma volume: not held back
	// by the add-on's streams - the DG's, at 0.017 at 83 km, kept it off
	// while the gas around it glowed brightly)
	double k = sh.level * lf, kt = sh.glow;
	if (std::max (k, kt) < 0.02) return;
	VECTOR3 vel, air;
	vessel->GetGlobalVel (vel);
	if (!vessel->GetAirspeedVector (FRAME_GLOBAL, air)) return;
	double V = length (air);
	if (V < 300.0) return;
	// the vessel as an ellipsoid (semi-axes from its cross sections: an
	// ellipsoid's along x is pi b c, ...), its outline across the flow
	VECTOR3 cs;
	vessel->GetCrossSections (cs);
	cs.x = std::max (cs.x, 0.01), cs.y = std::max (cs.y, 0.01), cs.z = std::max (cs.z, 0.01);
	double ax[3] = { sqrt (cs.y * cs.z / (PI * cs.x)), sqrt (cs.x * cs.z / (PI * cs.y)), sqrt (cs.x * cs.y / (PI * cs.z)) };
	for (double &a : ax) a = std::clamp (a, 0.05 * size, size);
	// (the near wake: the plasma volume's sheets and lee wake, Plasma.cpp;
	// the trail along its path: ReentryTrails)
	EmitFlecks (sh, vel, air, ax, dt);
}

void VVessel::EmitFlecks (const SheathState &sh, const VECTOR3 &vel, const VECTOR3 &air, const double ax[3], double dt)
{
	// sparks: now and then a glowing bit shed by the hull as it heats, a short
	// soft dash carried off by the flow. A sound heat shield: far fewer and
	// fainter than Starship's early flights show, which were losing tiles
	// (torn away at 1.5 km/s they were thin straight scratches across the view)
	// (none from its own cockpit: hard lines across the windows, where only the gas's glow is wanted)
	if (scene->CockpitOf (hObj)) return;
	ParticleSystem *sys = scene->Particles ();
	double V = length (air);
	VECTOR3 f = air / V;
	const double D = std::min ((double)sys->density, 4.0), life = 0.14, rate = 14.0;
	flecks.accum += rate * sh.glow * sh.glow * D * dt / std::max (1.0, oapiGetTimeAcceleration ());
	uint32_t n = (uint32_t)flecks.accum;
	flecks.accum -= n;
	if (!n || !sys->Reserve (flecks, rate * D, life, ParticleSystem::Class::Spark, 0.0, scene->SparkTexture ()))
		return;
	static std::minstd_rand rng (4242);
	std::uniform_real_distribution<double> U (-1.0, 1.0);
	for (uint32_t j = 0; j < n; j++) {
		// (a point of its outline ellipsoid, the windward half more often)
		VECTOR3 u;
		do u = _V(U (rng), U (rng), U (rng)); while (dotp (u, u) > 1.0 || dotp (u, u) < 0.05);
		u = unit (u);
		VECTOR3 fl = tmul (grot, f);
		if (dotp (u, fl) < 0.0 && U (rng) > 0.0) u = u - fl * (2.0 * dotp (u, fl));
		VECTOR3 at = gpos + mul (grot, _V(u.x * ax[0], u.y * ax[1], u.z * ax[2]) * 1.05);
		ParticleSystem::Emission e{};
		e.p1 = at, e.p0 = at - vel * dt;
		e.vel = vel, e.dir = f, e.dt = dt; // (shed downstream)
		e.v0 = 0.012 * V * (1.0 + 0.4 * U (rng)), e.spread = 0.12 * e.v0;
		e.lifetime = life;
		e.size = 0.040 + 0.012 * (U (rng) + 1.0), e.growth = 0.0;
		e.alpha = 0.4 + 0.2 * U (rng);
		e.slowdown = 0.35 * V / 7400.0;
		e.emissive = e.bright = true, e.tinted = true, e.speck = true, e.spherical = true;
		e.albedo[0] = 1.0f, e.albedo[1] = 0.50f, e.albedo[2] = 0.18f;
		e.streak = 0.002f; // (some tens of centimetres)
		e.cls = ParticleSystem::Class::Spark;
		sys->Emit (flecks, e, 1);
	}
}

// ======================================================================
// VDebris

void VDebris::CutPiece (const VESSEL *src, const DEBRISINFO &info, std::vector<PieceCut> &cuts)
{
	// the offset of each group's mesh in the vessel (its frame: where the
	// structure's parts are)
	std::vector<DEBRISGROUP> dgs (info.ngroup);
	std::vector<VECTOR3> vofs (info.ngroup);
	std::vector<Mat4> vxf (info.ngroup, Mat4::Identity ()); // [parts] (the mesh's placement in the vessel)
	std::vector<uint8_t> found (info.ngroup, 0);
	// (the vessel's meshes: found by WarmSource on the main thread when
	// built on a thread - a mesh not loaded yet is loaded there, not here
	// beside the main thread's own calls)
	for (DWORD i = 0; i < info.ngroup; i++) {
		dgs[i] = groups[i].dg;
		if (!groups[i].byTri) continue; // (its own mesh, not a loaded one: none)
		// ([parts] by its index in the vessel, where known: a mesh may be there more than once)
		int mi = dgs[i].mesh;
		if (mi >= 0 && mi < (int)srcMeshes.size() && srcMeshes[mi].hm == dgs[i].hMesh) {
			const SrcMesh &sm = srcMeshes[mi];
			if (!sm.mirrored) vofs[i] = sm.ofs, vxf[i] = sm.xf, found[i] = 1; // (a mirrored mesh's triangles are not cut)
			continue;
		}
		for (const SrcMesh &sm : srcMeshes)
			if (sm.hm == dgs[i].hMesh) { if (!sm.mirrored) vofs[i] = sm.ofs, vxf[i] = sm.xf, found[i] = 1; break; }
	}
	// its parts (not known for pieces from scenarios: those lost where its
	// triangles are)
	const DWORD np = sourceParts;
	mine = info.parts;
	if (!mine)
		for (DWORD i = 0; i < info.ngroup; i++) {
			DEBRISGROUP dg;
			if (!found[i] || !oapiGetDebrisGroup (hObj, i, &dg)) continue;
			for (DWORD k = 0; k + 2 < dg.nvtx; k += 3) {
				VECTOR3 c = (_V(dg.vtx[k].x, dg.vtx[k].y, dg.vtx[k].z) + _V(dg.vtx[k + 1].x, dg.vtx[k + 1].y, dg.vtx[k + 1].z) +
					_V(dg.vtx[k + 2].x, dg.vtx[k + 2].y, dg.vtx[k + 2].z)) / 3.0 - dg.ofs + vofs[i];
				int p = src->GetPartAt (c);
				PARTINFO pi;
				if (p >= 0 && p < 64 && src->GetPartInfo ((DWORD)p, &pi) && (pi.flags & PART_LOST)) mine |= 1ull << p;
			}
		}
	if (!mine) return;
	for (DWORD i = 0; i < info.ngroup; i++)
		if (found[i]) { tornOfs = vofs[i] - dgs[i].ofs; break; }
	std::unique_ptr<fracture::Field> own;
	if (torn) torn->Wait ();
	else own = std::make_unique<fracture::Field> (src->GetHandle (), oapiGetSize (src->GetHandle ()), (uint32_t)std::hash<std::string>() (std::string (info.source)));
	const fracture::Field &field = torn ? torn->Field () : *own;
	auto sideOf = [&] (int k) { return k >= 0 && k < 64 && k < (int)np && ((mine >> k) & 1); };
	auto side = [&] (const VECTOR3 &p) { return sideOf (field.PartAt (p)); };
	// the groups only partly in it: all the triangles of the mesh's group
	// cut where the surface passes through them
	for (DWORD i = 0; i < info.ngroup; i++) {
		const DEBRISGROUP &dg = dgs[i];
		if (!found[i] || !fracture::Cuttable (dg.hMesh, dg.group)) continue;
		MESHGROUP *mg = oapiMeshGroup (dg.hMesh, dg.group);
		if (!mg || mg->nIdx / 3 <= dg.nvtx / 3) continue;
		PieceCut &c = cuts[i];
		c.on = true;
		const std::vector<uint64_t> *in = torn && dg.mesh >= 0 ? torn->Parts (dg.mesh, dg.group) : nullptr;
		if (in && in->size() != mg->nIdx / 3) in = nullptr;
		for (DWORD k = 0; k + 2 < mg->nIdx; k += 3) {
			NTVERTEX v[3];
			bool ok = true;
			for (int j = 0; j < 3 && ok; j++) {
				WORD x = mg->Idx[k + j];
				if (x >= mg->nVtx) ok = false;
				else v[j] = mg->Vtx[x];
			}
			if (!ok) continue;
			const Mat4 &X = vxf[i];
			const uint64_t ps = in ? (*in)[k / 3] : TornMap::ACROSS;
			int r = ps == TornMap::ACROSS || !ps ? -1 : !(ps & ~mine) ? 0 : !(ps & mine) ? 1 : -1; // (all of it in one part)
			if (r < 0) {
				if (const fracture::Memo *memo = in ? torn->Memo (dg.mesh, dg.group, k / 3) : nullptr)
					r = fracture::Cut (v, *memo, sideOf, [&] (const VECTOR3 &p) { return field.PartAt (X.TransformPoint (p)); }, field.Resolution(), c.keep, c.lose);
				else r = fracture::Cut (v, _V(0, 0, 0), [&] (const VECTOR3 &p) { return side (X.TransformPoint (p)); }, field.Resolution(), c.keep, c.lose);
			}
			if (r != 2) (r ? c.gone : c.whole).push_back (k / 3);
		}
		// (in the piece's frame: [parts] placed as the group's mesh is)
		Mat4 P = Mat4::FromRotTrans (dg.lin, dg.ofs);
		VECTOR3 p0 = P.TransformPoint (_V(0, 0, 0));
		for (auto *pc : { &c.keep, &c.lose })
			for (NTVERTEX &x : *pc) {
				VECTOR3 q = P.TransformPoint (_V(x.x, x.y, x.z)), nn = P.TransformPoint (_V(x.nx, x.ny, x.nz)) - p0;
				if (length (nn) > 0.0) nn = unit (nn);
				x.x = (float)q.x, x.y = (float)q.y, x.z = (float)q.z;
				x.nx = (float)nn.x, x.ny = (float)nn.y, x.nz = (float)nn.z;
			}
	}
}

VDebris::VDebris (OBJHANDLE h, Scene *s, DWORD sn, bool deferred)
	: VObject (h, s), serial (sn)
{
	if (deferred) return;
	WarmSource ();
	Build ();
	Finish ();
}

void VDebris::SourceMeshes (const VESSEL *src)
{
	srcMeshes.clear ();
	for (UINT m = 0; m < src->GetMeshCount (); m++) {
		MESHHANDLE hm = src->GetMeshTemplate (m);
		if (!hm)
			if (const char *name = src->GetMeshName (m)) hm = oapiLoadMeshGlobal (name);
		VECTOR3 ofs{};
		MATRIX3 L = _M(1, 0, 0, 0, 1, 0, 0, 0, 1);
		if (!src->GetMeshTransform (m, ofs, L)) src->GetMeshOffset (m, ofs);
		double det = L.m11*(L.m22*L.m33 - L.m23*L.m32) - L.m12*(L.m21*L.m33 - L.m23*L.m31) + L.m13*(L.m21*L.m32 - L.m22*L.m31);
		srcMeshes.push_back ({ hm, ofs, Mat4::FromRotTrans (L, ofs), det < 0.0 });
	}
}

void VDebris::WarmSource ()
{
	if (!oapiGetDebrisInfo (hObj, &made)) return;
	fracture::Timing tim ("piece asked");
	// its groups, their textures and materials (of the vessel's mesh groups)
	hold = oapiHoldDebris (hObj);
	bool all = true;
	groups.resize (made.ngroup);
	for (DWORD i = 0; i < made.ngroup; i++) {
		PieceGroup &pg = groups[i];
		pg.window = false;
		// (by its triangles in the vessel's mesh, or - a mesh made by a
		// module - by its own vertices)
		pg.byTri = oapiGetDebrisTriangles (hObj, i, &pg.dg);
		if (!pg.byTri) {
			all = false;
			if (!oapiGetDebrisGroup (hObj, i, &pg.dg)) pg.dg = {};
		}
		if (MESHGROUP *mg = pg.dg.hMesh ? oapiMeshGroup (pg.dg.hMesh, pg.dg.group) : nullptr) {
			if (mg->MtrlIdx != (DWORD)-1) // (none: the default material)
				if (MATERIAL *m = oapiMeshMaterial (pg.dg.hMesh, mg->MtrlIdx)) pg.base.mat = *m, pg.window = m->diffuse.a < 0.999f;
			if (mg->TexIdx != (DWORD)-1)
				pg.base.tex = (VkTexture*)oapiGetTextureHandle (pg.dg.hMesh, mg->TexIdx + 1);
		}
		pg.base.pbr = PBRParams::FromMaterial (pg.base.mat);
	}
	warm = true;
	if (OBJHANDLE hs = oapiGetVesselByName (made.source))
		if (VESSEL *v = oapiGetVesselInterface (hs)) {
			source = hs;
			v->GetPartAt (_V(0, 0, 0));
			sourceParts = v->GetPartCount ();
			sourceSize = oapiGetSize (hs);
			SourceMeshes (v);
			if (VVessel *vv = dynamic_cast<VVessel*>(scene->GetVisual (hs))) torn = vv->Torn ();
			if (torn && torn->Version () != oapiGetVesselStructureVersion (hs)) torn.reset ();
			free = all && hold && torn && made.parts; // (nothing left to ask the core)
		}
}

void VDebris::Start ()
{
	auto task = std::make_shared<std::packaged_task<void ()>> ([this] { Build (); });
	job = task->get_future ();
	fracture::Later ([task] { (*task) (); }, true);
}

void VDebris::Finish ()
{
	if (job.valid ()) job.wait ();
	finished = true;
	if (hold) oapiReleaseDebris (hold), hold = nullptr;
	groups.clear ();
	if (!built) return;
	fracture::Timing tim ("piece mesh");
	VulkanClient *gc = scene->Client();
	mesh = std::make_unique<VkMesh> (gc->Ctx(), gc->TexMgr(), std::move (*built));
	built.reset ();
	if (wallJob) fracture::Later ([w = std::weak_ptr<WallJob> (wallJob)] { if (auto j = w.lock ()) j->Run (); });
}

void VDebris::WallJob::Run ()
{
	fracture::RayFn ray;
	if (torn) ray = [this] (const VECTOR3 &o, const VECTOR3 &d, double reach) { return torn->RayHit (o + ofs, d, reach, 1e-3, &group); };
	std::vector<std::vector<NTVERTEX>> walls;
	fracture::Walls (tris, depth, 1e-3, seed, walls, ray);
	std::vector<VkMesh::Part> parts;
	for (auto &w : walls) fracture::AddParts (w, parts);
	if (!parts.empty ()) made = std::make_unique<VkMesh::Upload> (ctx, std::move (parts));
	torn.reset ();
	done = true;
}

void VDebris::Build ()
{
	// (no GPU calls, nothing of the client's state; of the core only what
	// WarmSource found and holds, and the global meshes. Not Free: also the
	// core's data of the piece and its vessel, read while the core waits)
	if (!warm) return;
	const DEBRISINFO &info = made;
	OBJHANDLE hSrc = source;
	std::vector<PieceCut> cuts (info.ngroup);
	fracture::Timing tim (info.name);
	if (hSrc && fracture::CutTriangles ()) CutPiece (free ? nullptr : oapiGetVesselInterface (hSrc), info, cuts); // (Free: beside the frames, the vessel may go meanwhile)
	tim.Mark ("cut");
	std::vector<VkMesh::Part> parts;
	std::vector<fracture::Tri> tris;  // (for the walls: those at the tear)
	std::vector<NTVERTEX> inside;     // (of the skin, but not of its windows)
	const double depth = fracture::WallDepth (hSrc ? sourceSize : info.size);
	const double inset = 0.15 * depth;
	// the triangles that may share an edge with one at the tear
	std::vector<uint8_t> atCut, kind;
	if (torn && mine) {
		kind.assign (torn->TriangleCount (), 0);
		for (DWORD i = 0; i < info.ngroup; i++) {
			const DEBRISGROUP &dg = groups[i].dg;
			if (!groups[i].byTri || dg.mesh < 0 || (uint32_t)dg.group >= torn->GroupCount (dg.mesh)) continue;
			uint8_t *k = kind.data () + torn->First (dg.mesh, dg.group);
			const DWORD nt = torn->GroupTriangles (dg.mesh, dg.group);
			if (cuts[i].on) {
				memset (k, 3, nt);
				for (DWORD x : cuts[i].whole) if (x < nt) k[x] = 1;
				for (DWORD x : cuts[i].gone) if (x < nt) k[x] = 2;
			} else
				for (DWORD x = 0; x < dg.nvtx / 3; x++) if (dg.tri[x] < nt) k[dg.tri[x]] = dg.edge && dg.edge[x] > 0.5f ? 3 : 1;
		}
		torn->NearCut (kind, atCut);
	}
	tim.Mark ("near");
	for (DWORD i = 0; i < info.ngroup; i++) {
		const DEBRISGROUP &dg = groups[i].dg;
		const bool byTri = groups[i].byTri, window = groups[i].window;
		if (dg.nvtx < 3) continue;
		MESHGROUP *mg = dg.hMesh ? oapiMeshGroup (dg.hMesh, dg.group) : nullptr;
		if (byTri && !mg) continue;
		const VkMesh::Part &base = groups[i].base;
		// the triangles at the fracture: charred (dark, rough)
		VkMesh::Part charred = base;
		for (float *c : { &charred.mat.diffuse.r, &charred.mat.diffuse.g, &charred.mat.diffuse.b,
		                  &charred.mat.ambient.r, &charred.mat.ambient.g, &charred.mat.ambient.b }) *c *= 0.18f;
		charred.mat.specular = { 0.02f, 0.02f, 0.02f, 1.0f };
		charred.pbr = PBRParams::FromMaterial (charred.mat);
		charred.pbr.roughness = 0.95f;
		charred.pbr.metalness = 0.0f;
		const Mat4 P = Mat4::FromRotTrans (dg.lin, dg.ofs);
		const MATRIX3 &L = dg.lin;
		const bool flip = L.m11*(L.m22*L.m33 - L.m23*L.m32) - L.m12*(L.m21*L.m33 - L.m23*L.m31) + L.m13*(L.m21*L.m32 - L.m22*L.m31) < 0.0;
		// a triangle for the walls, from its three vertices in the piece's frame
		auto addTri = [&] (const VECTOR3 *q, const VECTOR3 &n, bool kept, bool open) {
			if (length (n) < 1e-9) return;
			fracture::Tri t;
			for (int j = 0; j < 3; j++) t.p[j] = q[j];
			t.n = unit (n);
			t.kept = kept, t.open = open;
			tris.push_back (t);
		};
		const VECTOR3 p0 = P.TransformPoint (_V(0, 0, 0));
		const uint8_t *near = nullptr;
		if (!atCut.empty () && dg.mesh >= 0 && (uint32_t)dg.group < torn->GroupCount (dg.mesh) && mg && torn->GroupTriangles (dg.mesh, dg.group) == mg->nIdx / 3)
			near = atCut.data () + torn->First (dg.mesh, dg.group);
		auto addOf = [&] (DWORD k, bool kept, bool open) { // (a triangle of the mesh's group)
			if (near && !near[k]) return;
			VECTOR3 q[3], n{};
			for (int j = 0; j < 3; j++) {
				const WORD ix = mg->Idx[k * 3 + (flip && j ? 3 - j : j)];
				if (ix >= mg->nVtx) return;
				const NTVERTEX &v = mg->Vtx[ix];
				q[j] = P.TransformPoint (_V(v.x, v.y, v.z));
				VECTOR3 m = P.TransformPoint (_V(v.nx, v.ny, v.nz)) - p0;
				double l = length (m);
				if (l > 0.0) n += m / l;
			}
			addTri (q, n, kept, open);
		};
		const PieceCut &cut = cuts[i];
		if (cut.on) { // (its pieces of the triangles cut)
			AddTriangles (mg, cut.whole, &P, flip, base, parts);
			fracture::AddParts (cut.keep, parts, base);
			for (DWORD k : cut.whole) addOf (k, true, false);
			for (DWORD k : cut.gone) addOf (k, false, false);
			for (int kept = 0; kept < 2; kept++) {
				const std::vector<NTVERTEX> &pc = kept ? cut.keep : cut.lose;
				for (size_t k = 0; k + 2 < pc.size(); k += 3) {
					VECTOR3 q[3];
					for (int j = 0; j < 3; j++) q[j] = _V(pc[k + j].x, pc[k + j].y, pc[k + j].z);
					VECTOR3 nm = crossp (q[1] - q[0], q[2] - q[0]);
					double l = length (nm);
					if (l < 1e-12) continue;
					nm /= l;
					if (dotp (nm, _V(pc[k].nx + pc[k + 1].nx + pc[k + 2].nx, pc[k].ny + pc[k + 1].ny + pc[k + 2].ny, pc[k].nz + pc[k + 1].nz + pc[k + 2].nz)) < 0.0) nm = -nm;
					addTri (q, nm, kept != 0, false);
				}
			}
			if (!window) {
				AddTriangles (mg, cut.whole, &P, flip, fracture::WallPart (true), parts, inset);
				for (size_t k = 0; k + 2 < cut.keep.size(); k += 3)
					fracture::AddInside (cut.keep[k], cut.keep[k + 1], cut.keep[k + 2], inset, inside);
			}
			continue;
		}
		const DWORD ntri = dg.nvtx / 3;
		if (byTri) {
			std::vector<DWORD> ids[2]; // (plain, charred)
			for (DWORD k = 0; k < ntri; k++) {
				if (dg.tri[k] * 3 + 2 >= mg->nIdx) continue;
				const bool edge = dg.edge && dg.edge[k] > 0.5f;
				ids[edge].push_back (dg.tri[k]);
				if (dg.edge) addOf (dg.tri[k], true, edge);
			}
			AddTriangles (mg, ids[0], &P, flip, base, parts);
			AddTriangles (mg, ids[1], &P, flip, charred, parts);
			if (!window)
				for (auto &d : ids) AddTriangles (mg, d, &P, flip, fracture::WallPart (true), parts, inset);
			continue;
		}
		std::vector<NTVERTEX> own[2];
		for (DWORD k = 0; k < ntri; k++) {
			const NTVERTEX *v = dg.vtx + k * 3;
			const bool edge = dg.edge && dg.edge[k] > 0.5f;
			own[edge].insert (own[edge].end (), v, v + 3);
			if (dg.edge) {
				VECTOR3 q[3], n{};
				for (int j = 0; j < 3; j++) q[j] = _V(v[j].x, v[j].y, v[j].z), n += _V(v[j].nx, v[j].ny, v[j].nz);
				addTri (q, n, true, edge);
			}
			if (!window) fracture::AddInside (v[0], v[1], v[2], inset, inside);
		}
		fracture::AddParts (own[0], parts, base);
		fracture::AddParts (own[1], parts, charred);
	}
	tim.Mark ("skin");
	fracture::AddParts (inside, parts, true);
	vkc::Context *ctx = scene->Client ()->Ctx ();
	if (!parts.empty ()) built = std::make_unique<VkMesh::Upload> (ctx, std::move (parts));
	tim.Mark ("buffers");
	// walls along the cut edges (as deep as on the vessel it broke off): a
	// few frames later, as the vessel's
	auto job = std::make_shared<WallJob> ();
	job->tris = std::move (tris);
	if (mine) job->torn = std::move (torn);
	torn.reset (); // (done with)
	job->ofs = tornOfs, job->group = std::move (kind), job->depth = depth, job->seed = serial, job->ctx = ctx;
	wallJob = std::move (job);
}

namespace {
	// the fireballs alive (their owners): a ball forming inside one that
	// formed a little earlier joins it (PLAN.md 2.6: spheres overlapping by
	// more than half merge)
	std::vector<VDebris*> &LiveFireballs () { static std::vector<VDebris*> v; return v; }
}

VDebris::~VDebris ()
{
	if (job.valid ()) job.wait ();
	if (hold) oapiReleaseDebris (hold);
	auto &live = LiveFireballs ();
	live.erase (std::remove (live.begin (), live.end (), this), live.end ());
	ParticleSystem *sys = scene->Particles ();
	for (Ring *r : { &fire, &smoke, &sparks, &dust, &frags, &fbFire, &fbSmoke, &fbCore, &fbFlashR, &fbSkirt, &fbSteam, &column, &drift, &quench, &embers, &pwake, &ablate })
		if (r->sys && r->sys == sys) sys->Release (*r); // (retired with r->tex while its particles live; rings idle for long were released already)
	if (trailId && scene->Trails ()) scene->Trails ()->Release (trailId);
	water.Release (sys);
}

void VDebris::Update ()
{
	VObject::Update ();
	hidden = !oapiGetDebrisInfo (hObj, &info) || (info.flags & DEBRIS_HIDDEN);
	if (finished && wallJob && wallJob->done) {
		if (wallJob->made) walls = std::make_unique<VkMesh> (scene->Client ()->Ctx (), scene->Client ()->TexMgr (), std::move (*wallJob->made));
		wallJob.reset ();
	}
	if (!hidden) Effects ();
}

namespace {
	// the fireball of M [kg] of propellant released by a break-up in air
	// (out/fx-explosion/PLAN.md section 5): of the liquid sprayed by a crash
	// only a part mixes with the air and burns in the ball (f_p: 0.35; on
	// the water 0.25, the rest goes into the sea), the rest pools and burns
	// where it fell (CrashFires)
	struct FireballModel {
		double fp, Mp;  // the share burning in the ball, its mass [kg]
		double R;       // [m] its radius (hydrocarbon fireballs: diameter about 5.8 m per cube root of kg)
		double tf;      // [s] its flames' time: bright at 0.25, lifting off at 0.35, burned out by 1.0, gone by 1.3 of it
		double tw;      // [s] the flames of the wreck and of the spill (then smouldering)
		double soot;    // [s] its soot cap visible, rising
		double blast;   // 0: a deflagration (no pressure ring, no condensation cloud - PLAN.md section 3); > 0 reserved for a detonation
	};
	FireballModel FireModel (double M, bool onWater)
	{
		FireballModel m;
		M = std::max (M, 0.0);
		m.fp = onWater ? 0.25 : 0.35;
		m.Mp = m.fp * M;
		m.R = 2.9 * cbrt (m.Mp);
		// (between the BLEVE's M^(1/3) and footage: half a second for a few
		// kilograms, a couple of seconds for tonnes)
		m.tf = std::clamp (0.45 * pow (std::max (m.Mp, 1e-3), 0.2), 0.4, 6.0);
		m.tw = std::clamp (2.0 + 0.4 * cbrt (M), 2.0, 15.0);
		m.soot = 8.0 + 3.0 * cbrt (m.Mp);
		m.blast = 0.0;
		return m;
	}

	double Smooth01 (double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

	// the drag on a small bit of diameter d [m] (density rhoM) moving at V
	// [m/s] through air of density rho, as the particles' slowdown [1/s]
	// (their velocity relaxed towards the air's): 0.5 rho V Cd A / m, Cd 1,
	// A / m of a sphere 3 / (2 rhoM d) - at 7 km/s and 65 km a millimetre's
	// drop loses its speed in a few seconds, a centimetre's chunk in tens
	double HyperDrag (double rho, double V, double d, double rhoM = 2700.0)
	{
		return 0.5 * std::max (rho, 0.0) * std::max (V, 1.0) * 3.0 / (2.0 * rhoM * std::max (d, 1e-5));
	}

	// the air at a point, for an explosion's effects (out/fx-explosion/
	// VACUUM_PLAN.md 3.1): three things that one density threshold (1e-4
	// kg/m^3: a sea-level fireball at 60 km, a vacuum flash at 70, a burning
	// wreck and its smoke on Mars) decided, each continuous and from what it
	// depends on
	struct Air {
		double rho = 0.0, p = 0.0, O2pp = 0.0; // [kg/m^3], [Pa], [Pa]
		/// the drag on its particles, the buoyancy and suspension of its
		/// smoke, by density: 1 at sea level (as engine smoke's,
		/// ParticleSystem::ExhaustDrag), 0.13 on Mars or at 30 km, none in vacuum
		double Drag () const { return std::min (std::sqrt (std::max (rho, 0.0) / 1.225), 3.0); }
		/// what may burn on (0..1) - a fuel spill, burning wreckage and its
		/// smoke, embers - needs the air's oxygen (the burst carries its own
		/// oxidiser): full above 8 kPa of it, none below 1.5 kPa (Earth above
		/// about 18 km; Mars, Venus, Titan)
		double Burn () const { return Smooth01 ((O2pp - 1.5e3) / 6.5e3); }
		/// M [kg] of propellant released here held together as a fireball (1)
		/// or expanding freely (0): where its gas would stop at this pressure
		/// (the sea-level ball's radius times (p0 / p)^(1/3)) against where a
		/// free cloud of it thins out, its optical depth 0.05 (droplets and
		/// ice, about 1 m^2/kg). 7 t: 1 at sea level, at 30 km and on Mars,
		/// 0.67 at 50 km, 0.26 at 60 km, 0 at 70 km
		double Confine (double M) const
		{
			if (p <= 0.0 || M <= 0.0) return 0.0;
			double Req = FireModel (M, false).R * cbrt (101325.0 / std::max (p, 1e-3));
			double Rvis = std::sqrt (KAPPA * M / (PI * 0.05));
			return 1.0 - Smooth01 ((Req / Rvis - 0.5) / 2.5);
		}
		static constexpr double KAPPA = 1.0; // [m^2/kg] the free cloud's extinction per mass (droplets of a millimetre or so; at 2 a DG's cloud hung as a grey veil for over a second)
	};

	// the free cloud of M [kg] of propellant out of the air (VACUUM_PLAN.md
	// 3.3; FireballRenderer, fireball_grid.comp): self-similar - a Gaussian
	// of scale s = s0 + v t, every parcel on at the speed it got; its density
	// falls as 1 / s^3, its column through the centre as 1 / s^2: it thins
	// out by itself, gone at a column depth of 0.06
	struct FreeCloud {
		double s0, v, M;
		double S (double t) const { return s0 + v * std::max (t, 0.0); }
		double Sigma (double t) const { double s = S (t); return Air::KAPPA * M / (5.5683280 * s * s * s); } // (pi^1.5)
		double SEnd () const { return std::sqrt (Air::KAPPA * M / (PI * 0.06)); }
		double TEnd () const { return std::max (SEnd () - s0, 0.0) / std::max (v, 1.0); }
	};
	/// a burst's free cloud: R the radius its propellant's ball would have (2.9 M^1/3), v its speed
	FreeCloud CloudOf (double M, double R, double v) { return FreeCloud{ 0.12 * R, v, M }; }
	/// the air of body hp at global position gpos (none: an airless body, or above its atmosphere)
	Air AirAt (OBJHANDLE hp, const VECTOR3 &gpos)
	{
		Air a;
		const ATMCONST *ac = hp ? oapiGetPlanetAtmConstants (hp) : nullptr;
		if (!ac) return a;
		VECTOR3 bp;
		oapiGetGlobalPos (hp, &bp);
		ATMPARAM atm{};
		oapiGetPlanetAtmParams (hp, length (gpos - bp), &atm); // (by radius)
		a.rho = atm.rho, a.p = atm.p;
		a.O2pp = ac->p0 > 0.0 ? ac->O2pp * atm.p / ac->p0 : 0.0; // (well mixed)
		return a;
	}
}

double VDebris::FireballRadius () const
{
	return FireModel (info.fuel, false).R;
}

bool VDebris::Emit (Ring &r, ParticleSystem::Emission e, uint32_t n, double ringLife, bool burst)
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys || !sys->enabled || !n) return false;
	// the ring for this emission (twice it) and the rate of emissions that
	// recur (n since the last one); grown, shrunk or chained with them,
	// released when idle (ParticleSystem::Reserve)
	double simt = oapiGetSimTime ();
	double gap = r.sys == sys && r.lastEmit > -1e29 ? simt - r.lastEmit : 1e30;
	double rate = burst || e.dt <= 0.0 ? 0.0 : n / std::max (std::max (e.dt, gap), 1e-3);
	// (a burst, or the first of a stream: room for it twice)
	if (!sys->Reserve (r, rate, std::max (e.lifetime, ringLife), ParticleSystem::Resolve (e), rate > 0.0 ? 0.0 : 2.0 * n, r.tex, r.emissive))
		return false;
	// (particle_emit.comp: a particle emitted at fraction f of the step at
	// mix (p0, p1, f) moves on with its velocity for the rest of the step:
	// a source at rest in the global frame moves with the velocity given,
	// e.g. the planet's orbital velocity, from p1 - vel dt to p1)
	if (e.p0.x == e.p1.x && e.p0.y == e.p1.y && e.p0.z == e.p1.z) e.p0 = e.p1 - e.vel * e.dt;
	sys->Emit (r, e, n);
	return true;
}

namespace {
	// velocity of the ground (and the still air) of body hp under global
	// position p (global frame). (Not crossp (omega, r): in Orbiter's
	// left-handed frame that turns the wrong way - the debris' "air" moved
	// at twice the ground's speed, 816 m/s off at the Cape)
	VECTOR3 GroundVelocity (OBJHANDLE hp, const VECTOR3 &p)
	{
		double lng, lat, rad;
		oapiGlobalToEqu (hp, p, &lng, &lat, &rad);
		return oapiGetGroundVector (hp, lng, lat, 3);
	}

	// the fireball's flames slow down in the air [1/s] (they spread about
	// its centre at its size times this)
	constexpr double FIREBALL_SLOWDOWN = 3.0;
	// its centre: braked gently (the fuel travels on with the wreck for the
	// first second) [1/s]
	constexpr double FIREBALL_BRAKE = 1.0;
	// All the burning pieces together keep to a share of the particle pool: a
	// midair break-up's two dozen, falling fast, reserved twice the pool, and
	// the engines' and the ground's dust got none. want: the particles this
	// piece would keep alive; back: the fraction of them it may (by the sum
	// of the frame before)
	struct PoolShare {
		double simt = -1e30, sum = 0.0, last = 0.0;
		double Get (double want, double most, double now) {
			if (now != simt) last = now - simt < 0.5 && now > simt ? sum : 0.0, sum = 0.0, simt = now;
			sum += want;
			return std::min (1.0, most / std::max (std::max (last, sum), 1.0));
		}
	} flameShare, trailShare;
	// a burning piece's flames trail this many times its size behind it
	constexpr double FLAME_LENGTH = 4.0;
}

void VDebris::Effects ()
{
	ParticleSystem *sys = scene->Particles ();
	// (frozen while paused, as the rest of the simulation: the step keeps its
	// last value then, and the particles would pile up without ageing)
	double dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
	if (!sys || !sys->enabled || dt <= 0.0) return;
	double simt = oapiGetSimTime ();
	double D = sys->density, sz = std::pow (D, -1.0 / 3.0);
	VECTOR3 vel;
	oapiGetGlobalVel (hObj, &vel);
	OBJHANDLE hp = oapiGetGbodyByName ((char*)"Earth");
	{   // (the planet below: its atmosphere and up direction)
		double dmin = 1e100;
		for (DWORD i = 0; i < oapiGetGbodyCount(); i++) {
			OBJHANDLE b = oapiGetGbodyByIndex (i);
			VECTOR3 bp;
			oapiGetGlobalPos (b, &bp);
			double d = length (gpos - bp) - oapiGetSize (b);
			if (d < dmin) dmin = d, hp = b;
		}
	}
	VECTOR3 pp;
	oapiGetGlobalPos (hp, &pp);
	VECTOR3 up = unit (gpos - pp);
	double alt = length (gpos - pp) - oapiGetSize (hp);
	// (over the ground, not the mean radius: on high ground a wreck was never
	// at rest - it trailed smoke lying there, and left no scorch mark)
	if (alt < 12e3) {
		if (std::fabs (simt - elevT) > 0.25 || (alt - elev < 300.0 && length (vel - GroundVelocity (hp, gpos)) > 1.0)) {
			double lng, lat, rad;
			oapiGlobalToEqu (hp, gpos, &lng, &lat, &rad);
			vksurf::Point pt = vksurf::Query (scene, hp, lng, lat);
			elev = pt.IsWater () ? 0.0 : pt.elev, elevT = simt;
		}
		alt -= elev;
	}
	ATMPARAM atm{};
	const ATMCONST *ac = oapiGetPlanetAtmConstants (hp);
	if (ac) oapiGetPlanetAtmParams (hp, length (gpos - pp), &atm); // (by radius)
	double rho = ac ? atm.rho : 0.0;
	double drag = ParticleSystem::ExhaustDrag (rho);
	// (the air here as the explosion's effects need it: drag, what burns on,
	// whether a fireball holds together - VACUUM_PLAN.md 3.1)
	Air here = AirAt (hp, gpos);
	double airDrag = here.Drag (), burnOn = here.Burn ();
	if (fire.tex == nullptr) fire.tex = scene->FireballTexture (4), fire.emissive = true; // (ragged flames, coloured by their temperature ramp)
	if (sparks.tex == nullptr) sparks.tex = scene->SparkTexture (), sparks.emissive = true;
	if (smoke.tex == nullptr) smoke.tex = sys->SmokeTexture ();
	if (dust.tex == nullptr) dust.tex = sys->SmokeTexture ();

	// (down on a sea: water, not ground - a splash and steam, no scorch)
	bool onWater = false;
	if (alt < 3.0 * size + 20.0) onWater = vksurf::QueryGlobal (scene, hp, gpos).IsWater ();

	// (born at the sea's surface - a vessel broken up by its impact on the
	// water: the splash is its water state's, below, as each piece hits)

	// the fireball: propellant released as it broke off (if seen then)
	if (!burst && info.fuel > 1.0 && simt - info.created < 0.5) {
		burst = true;
		// (the pieces of one break-up release their propellant together, in
		// one place: one fireball of all of it - the first piece's - not one
		// each. Nine overlapping balls of the shares read as a lumpy pile,
		// and their particles were thinned into fewer, larger ones. Its
		// velocity: theirs, weighted by their propellant - the fuel travels
		// with the pieces, not with the first one)
		static std::vector<std::pair<VDebris*, VECTOR3>> formed; // (where each formed: a step ago)
		static double formedT = -1e30;
		if (simt != formedT) formed.clear (), formedT = simt;
		VECTOR3 p0 = gpos - vel * dt;
		VDebris *own = nullptr;
		// (ORBITER_VK_FIREBALL_NOJOIN=1, testing: a fireball per piece - several at once)
		static const bool noJoin = getenv ("ORBITER_VK_FIREBALL_NOJOIN") && atoi (getenv ("ORBITER_VK_FIREBALL_NOJOIN"));
		// (in vacuum the pieces of one break-up join too: one shell, one
		// flash - five flashes lit the station out white)
		bool later = false; // (joining a ball that formed a step or more ago)
		if (!noJoin)
			for (auto &o : formed) {
				const DEBRISINFO &oi = o.first->info;
				bool same = !strcmp (oi.source, info.source) && std::fabs (oi.created - info.created) < 0.05; // (one break-up)
				if (same || (o.first->fbTf > 0.0 && length (o.second - p0) < std::max (o.first->fbR, FireModel (info.fuel, onWater).R))) { own = o.first; break; }
			}
		// (overlap merging, PLAN.md 2.6: a ball forming within one still
		// growing - under 0.35 t_f old - whose spheres would overlap by more
		// than half (centres closer than half the radii's sum) joins it: its
		// radius grown is eased to the sum's over 0.2 s, not jumped - phase 6)
		// (held together as a fireball, expanding freely, or in thin air both
		// - the share the air holds together a ball, the rest a free cloud:
		// by the air's pressure against the propellant's mass, Air::Confine;
		// VACUUM_PLAN V5)
		double conf = here.Confine (info.fuel);
		bool confined = conf > 0.02;
		if (!own && !noJoin && confined) {
			double Rn = FireModel (info.fuel, onWater).R;
			static const bool fbLog3 = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
			for (VDebris *o : LiveFireballs ()) {
				if (o == this || o->fbTf <= 0.0 || simt - o->fbT0 > 1.3 * o->fbTf) continue;
				double d = length (o->FireballPosNow (simt) - gpos); // (both now: p0 is a step ago, a kilometre off in the global frame)
				if (fbLog3) oapiWriteLogV ("VulkanClient: fireball %s forms %.0f m from %s's ball (R %.0f m, %.2f s old): %s", info.name, d, o->info.name, o->fbR, simt - o->fbT0,
					simt - o->fbT0 > 0.35 * o->fbTf ? "too old to join" : d < 0.5 * (o->fbR + Rn) ? "joins it" : "apart");
				if (simt - o->fbT0 > 0.35 * o->fbTf) continue;
				if (d < 0.5 * (o->fbR + Rn)) { own = o, later = true; break; }
			}
		}
		if (own) {
			own->fbFuel += info.fuel;
			own->fbBreak->fuel += info.fuel;
			fbBreak = own->fbBreak;
			FireballModel m = FireModel (own->fbFuel, own->fbWater);
			if (own->fbTf > 0.0) {
				own->fbRGoal = m.R * own->fbThin, own->fbTf = m.tf / sqrt (own->fbThin);
				if (!later) own->fbR = own->flashR = own->fbRGoal;
			}
			if (own->fbCloudW > 0.0) {
				own->fbCloudR = 2.9 * cbrt (own->fbFuel), own->fbVacVs = std::clamp (3.0 * own->fbCloudR, 20.0, 300.0);
				if (own->fbTf <= 0.0) own->fbR = own->fbRGoal = own->flashR = own->fbCloudR;
			}
			own->fbVel = (own->fbVel * own->fbFuelW + vel * info.fuel) / (own->fbFuelW + info.fuel);
			own->fbFuelW += info.fuel;
			static const bool fbLog2 = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
			if (later && fbLog2) oapiWriteLogV ("VulkanClient: fireball %s joins %s's ball at +%.2f s (overlap): R %.1f -> %.1f m", info.name, own->info.name, simt - own->fbT0, own->fbR, m.R);
		} else {
			fbFuel = info.fuel, fbWater = onWater;
			fbBreak = std::make_shared<BreakUp> ();
			fbBreak->fuel = info.fuel;
			FireballModel m = FireModel (info.fuel, onWater);
			// (in thin air the ball the air holds is larger - its gas expands
			// further before the air holds it, (p0 / p)^1/3 of the sea-level
			// one's at most 2.5, softened: 1.7 at 30 km and on Mars - sooner
			// burned out and thinner; in vacuum all of it flashes: nothing
			// holds it together)
			fbThin = pow (std::min (cbrt (101325.0 / std::max (here.p, 1.0)), 2.5), 0.6);
			fbConf = conf, fbCloudW = conf < 0.98 ? 1.0 - conf : 0.0;
			fbAirRho = std::min (rho / 1.225, 1.0);
			fbCloudR = 2.9 * cbrt (info.fuel);
			double R = confined ? m.R * fbThin : fbCloudR;
			flashT = info.created, flashR = R, flashK = confined ? 3.0 : 10.0;
			// (fbPos: where it was a step ago - Fireball moves it on to now; the
			// global velocities carry Earth's orbit, a kilometre a step)
			fbT0 = simt, fbR = fbRGoal = R, fbPos = p0, fbPosT = simt - dt, fbVel = vel, fbFuelW = info.fuel, fbFlash = true, fbStage = 0;
			fbRise = fbRisen = 0.0;
			fbG = GGRAV * oapiGetMass (hp) / (oapiGetSize (hp) * oapiGetSize (hp)); // (Mars: 3.7 - its rise as sqrt (g R))
			LiveFireballs ().push_back (this);
			fbFlashPos = p0;
			fbTf = confined ? m.tf / sqrt (fbThin) : 0.0;
			if (fbCloudW > 0.0) {
				// (its cloud marched as a volume when large enough on
				// screen - CollectFireballs; else sprites)
				double R = fbCloudR;
				fbVacVs = std::clamp (3.0 * R, 20.0, 300.0);
				fbCloudPos = gpos, fbCloudVel = vel; // (now, not a step ago: the cloud moves on from here - CollectFireballs)
				// (in air it sweeps up, slowed to the air's velocity over tau
				// = M / (0.5 rho V pi s^2), its size half-way: at 7 km/s and 65
				// km a DG's cloud in about 2 s - stripped off behind the pieces
				// as it thins, not carried along with them)
				{
					fbCloudAir = GroundVelocity (hp, gpos);
					FreeCloud c = CloudOf (fbFuel * fbCloudW, R, std::clamp (3.0 * R, 20.0, 300.0));
					double sMid = 0.5 * (c.s0 + c.SEnd ()), Vc = length (vel - fbCloudAir);
					double drag = 0.5 * rho * Vc * PI * sMid * sMid;
					fbCloudTau = drag > 1e-9 ? std::max (c.M / drag, 0.05) : 1e30;
				}
				if (!confined) fbPos = gpos;
				fbUp = up, fbPlanet = hp;
				// on an airless body's ground (VACUUM_PLAN.md 3.5): its cloud
				// cut by the ground and turned along it (fireball_grid.comp), the
				// regolith thrown out on ballistic arcs, a blast halo left on it
				{
					double lng, lat, rad;
					oapiGlobalToEqu (hp, gpos, &lng, &lat, &rad);
					vksurf::Point pt = vksurf::Query (scene, hp, lng, lat);
					double h = rad - oapiGetSize (hp) - (pt.IsWater () ? 0.0 : pt.elev);
					double sEnd = CloudOf (fbFuel * fbCloudW, R, fbVacVs).SEnd ();
					fbCloudGround = h < 1.2 * sEnd ? -h : -1e9;
					static const bool fbLog4 = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
					if (fbLog4) oapiWriteLogV ("VulkanClient: vacuum burst %.1f m above the ground (the cloud's end %.0f m): %s", h, sEnd,
						h < 0.6 * sEnd && airDrag < 0.01 && !pt.IsWater () ? "on it - sheet, regolith, halo" : h < 1.2 * sEnd ? "near it - sheet" : "clear of it");
					if (fbCloudGround > -1e8 && h < 0.6 * sEnd && airDrag < 0.01 && !pt.IsWater ()) {
						VECTOR3 foot = gpos - up * h;
						if (scene->Tracks ()) scene->Tracks ()->BlastHalo (hp, foot, up, 1.2 * sEnd);
						if (!dust.tex) dust.tex = sys->SmokeTexture ();
						// (the regolith: grains in a fast, thin sheet - Particles:
						// dust thrown in vacuum, drawn as streaks - low over the
						// ground, falling back under the body's gravity)
						VECTOR3 ex = crossp (up, fabs (up.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0));
						ex = unit (ex);
						VECTOR3 ey = crossp (up, ex);
						const int K = 24;
						for (int k = 0; k < K; k++) {
							double a = (k + 0.5) * 2.0 * PI / K, el = (12.0 + 18.0 * ((k * 7) % 5) / 4.0) * RAD;
							VECTOR3 rd = ex * cos (a) + ey * sin (a);
							ParticleSystem::Emission e{};
							e.p0 = e.p1 = foot + up * 0.3, e.vel = GroundVelocity (hp, foot), e.dir = -unit (rd * cos (el) + up * sin (el)), e.dt = dt;
							e.v0 = 0.6 * fbVacVs, e.spread = 0.35 * fbVacVs;
							e.lifetime = 8.0;
							e.size = 0.5, e.growth = 0.0;
							e.alpha = 0.7, e.slowdown = 0.0;
							e.tinted = true, e.cold = true, e.ballistic = true;
							vksurf::DustColourGlobal (scene, hp, foot, e.albedo);
							e.cls = ParticleSystem::Class::Dust;
							Emit (dust, e, (uint32_t)std::clamp (cbrt (fbFuel) * 2.0 * D, 6.0 * D, 60.0 * D), 8.0, true);
						}
					}
				}
				double Rs = 1.3 * CloudOf (fbFuel * fbCloudW, R, fbVacVs).SEnd (); // (about its size seen, half-way)
				FireballRenderer *fr = scene->Fireballs ();
				fbVac = fr && fr->WantsVolume (id, Rs, length (gpos - scene->CameraPos ())); // (now, not p0: a step ago, a kilometre off)
				if (!fbVac) VacuumFlash (dt, R, vel);
				static const bool fbLog = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
				if (fbLog) oapiWriteLogV ("VulkanClient: stage vacuum shell: R %.1f m, %.0f m/s, %s; its share %.2f (a ball of the rest: %s, %.1fx)", R, fbVacVs, fbVac ? "volume" : "sprites", fbCloudW, confined ? "yes" : "no", fbThin);
			}
			formed.push_back ({ this, p0 });
		}
		static const bool fbLog = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
		if (fbLog) oapiWriteLogV ("VulkanClient: fireball %s fuel %.0f kg (rho %.2g, p %.3g Pa, O2 %.3g Pa: drag %.3f, burn %.2f, confine %.2f; water %d, v %.1f m/s)%s", info.name, info.fuel, rho, here.p, here.O2pp,
			airDrag, burnOn, here.Confine (info.fuel), (int)onWater, length (vel - GroundVelocity (hp, gpos)), own ? " joins the first" : "");
	}
	// (out of the air: what it throws out, the step after - its pieces joined by then)
	if (fbFlash && fbTf <= 0.0 && fbCloudW > 0.0 && simt > fbT0) {
		fbFlash = false;
		if (scene->Fires ()) {
			CrashBlasts::Source q;
			q.hp = hp, q.pos = fbCloudPos + fbCloudVel * (simt - fbT0), q.vel = fbCloudVel, q.up = up;
			q.height = fbCloudGround > -1e8 ? -fbCloudGround : 1e9;
			q.fuel = fbFuel, q.R = FireModel (fbFuel, false).R, q.tf = 1.5, q.air = airDrag > 0.01 ? airDrag : 0.0, q.burn = 0.0, q.g = fbG;
			q.seed = serial;
			scene->Fires ()->blasts.Add (scene, q);
		}
	}
	// (the volume's soot ball rises on to END_U t_f: FireballRenderer)
	if (fbTf > 0.0 && simt - fbT0 < (fbVolume || fbVolFade > 0.0 ? SootEndU () + 0.05 : 1.35) * fbTf) {
		VECTOR3 air = GroundVelocity (hp, fbPos); // (the air there: turning with the planet)
		bool ignite = fbFlash;
		fbPlanet = hp;
		Fireball (dt, airDrag, up, air, onWater);
		{   // (the ground or the sea below its centre: the volume spreads on it)
			double lng, lat, rad;
			oapiGlobalToEqu (hp, fbPos, &lng, &lat, &rad);
			vksurf::Point pt = vksurf::Query (scene, hp, lng, lat);
			double h = rad - oapiGetSize (hp) - (pt.IsWater () ? 0.0 : pt.elev);
			fbGround = h < 4.0 * fbR ? -h : -1e9;
			if (fbRaise < 0.0) fbRaise = std::clamp (0.7 - h / std::max (fbR, 1.0), 0.0, 0.7);
			static const bool fbLog = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
			double ta = simt - fbT0;
			if (fbLog && floor (ta / 0.5) != floor ((ta - dt) / 0.5))
				oapiWriteLogV ("VulkanClient: fireball at +%.2f s: r %.1f m, centre %.1f m above the surface, rising %.1f m/s", ta, fbRNow, h, dotp (fbVel - air, up));
		}
		// as it ignites (its pieces joined): the fuel spilled where it fell
		// burns on as it lifts off (a fireball formed near the ground or the
		// sea; not one in mid-air)
		if (ignite && !fbFlash && fbTf > 0.0 && scene->Fires () && burnOn > 0.02) { // (it needs the air's oxygen: none on Mars) // (fbTf 0: it joined an older ball at its flash - that one's spill)
			double lng, lat, rad;
			oapiGlobalToEqu (hp, fbPos, &lng, &lat, &rad);
			vksurf::Point pt = vksurf::Query (scene, hp, lng, lat);
			double h = rad - oapiGetSize (hp) - (pt.IsWater () ? 0.0 : pt.elev);
			if (h < std::max (0.5 * fbR, 15.0)) {
				FireballModel m = FireModel (fbFuel, fbWater);
				scene->Fires ()->Add (hp, fbPos - up * h, fbDir, fbV0, fbFuel, m.Mp, fbR, fbT0, 0.5 * fbTf, m.tw, pt.IsWater ());
				// (on the sea: a ring and foam at its foot, by its size - PLAN.md section 3)
				if (pt.IsWater () && scene->Water ())
					scene->Water ()->Impulse (hp, fbPos - up * h, 0.6 * fbR, std::clamp (cbrt (m.Mp) / 12.0, 0.3, 1.0));
			}
		}
	}
	// struck by another body (when it broke off, or since): small bits of
	// it and sparks thrown off (a spray for each blow; a grinding contact
	// sprays again only now and then, or when harder)
	if (frags.tex == nullptr) frags.tex = scene->FragmentTexture ();
	if (info.hitT > hitSeen && info.hit > 12.0 && simt - info.hitT < 0.5) {
		hitSeen = info.hitT;
		if (simt - sprayT > 0.3 || info.hit > 1.5 * sprayV) {
			sprayT = simt, sprayV = info.hit;
			double vAir = length (vel - GroundVelocity (hp, gpos)); // (its speed through the air)
			VECTOR3 hp;
			oapiLocalToGlobal (hObj, &info.hitpos, &hp); // (where it is now)
			Spray (hp, vel, info.hit, airDrag, vAir);
		}
	}

	// on the ground: a scorch mark where it burned or crashed
	if (!scorched && onWater) scorched = true; // (none on water)
	if (!scorched && alt < 3.0 * size + 2.0 && (info.fuel > 1.0 || info.impact > 8.0) && scene->Tracks ()) {
		scorched = true;
		double R = info.fuel > 1.0 ? std::max (0.8 * FireballRadius (), 2.0 * size) : 1.2 * size;
		scene->Tracks ()->Scorch (hp, gpos - up * (alt + 0.0), up, R, 0.04 * R);
	}

	// under the water (a wreck floods and sinks): nothing burns or smokes
	// there - a burning or hot piece going under: a burst of steam
	WATERSTATE ws;
	bool haveWs = onWater && oapiGetDebrisWaterState (hObj, &ws);
	bool under = onWater && ((haveWs && ws.volume > 0.0 && ws.submerged >= 0.95 * ws.volume) || alt < -(size + 1.0));
	if (under && !sunk && !quenched && (burning || info.temp > 700.0) && rho > 1e-4) {
		quenched = true;
		if (!quench.tex) quench.tex = sys->SmokeTexture ();
		static const bool fbLog = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
		if (fbLog) oapiWriteLogV ("VulkanClient: stage %s under at +%.2f s (%s): quench", info.name, simt - info.created, burning ? "burning" : "hot");
		double s = std::max (size, 1.0);
		ParticleSystem::Emission e{};
		VECTOR3 gv = GroundVelocity (hp, gpos);
		e.p0 = e.p1 = gpos - up * alt, e.vel = gv, e.dir = -up, e.dt = dt; // (at the surface above it)
		e.v0 = 3.0, e.spread = 2.0;
		e.lifetime = 2.0;
		e.size = 0.6 * s * sz, e.growth = 0.8 * s * sz;
		e.alpha = 0.45, e.slowdown = 1.5;
		e.tinted = true, e.cold = false;
		e.albedo[0] = e.albedo[1] = e.albedo[2] = 0.85f; // (steam)
		e.cls = ParticleSystem::Class::Steam;
		Emit (quench, e, (uint32_t)std::clamp (8.0 * s * D, 8.0 * D, 120.0 * D), 2.0, true);
	}
	sunk = under;

	// burning: fire and black smoke trailing from it (by the second, and
	// by the distance it moves through the air: an unbroken trail when fast).
	// Its flames seen for the break-up's t_w (the core's burn, longer, keeps
	// it hot), dying down over the last two seconds of it; then it smoulders
	VECTOR3 groundVel = GroundVelocity (hp, gpos); // (the surface below; the air turns with it)
	VECTOR3 airVel = vel - groundVel;
	double airSpd = rho > 1e-6 ? length (airVel) : 0.0;
	// reentering: its plasma sheath - the stagnation-point heat flux
	// (Sutton-Graves, as VVessel::Sheath, its nose radius about half its
	// size: a small piece heats more), its glow, wake and ablation
	{
		double V = length (airVel), rn = std::clamp (0.5 * size, 0.2, 3.0);
		sheathFlux = 1.74e-4 * sqrt (std::max (rho, 0.0) / rn) * V * V * V;
		const double T = SheathState::StagnationTemp (V, hp);
		sheathLevel = SheathState::Level (sheathFlux, T), sheathGlow = SheathState::Glow (sheathFlux, T);
		sheathDir = V > 1.0 ? airVel / V : _V(0, 0, 0);
		sheathSpeed = V;
		if (sheathLevel > 0.0f && V > 300.0 && !sunk) EmitReentry (dt, rho, D, vel, airVel);
	}
	// (a part burned off in reentry, no propellant: the core's burn as it is)
	double tw = fbBreak || info.fuel > 1.0 ? FireModel (fbBreak ? fbBreak->fuel : info.fuel, false).tw : 1e30;
	double flameLeft = std::min (info.burn, tw - (simt - info.created));
	// (flames need the air's oxygen: in vacuum, or in air without it (Mars),
	// the propellant flashes in the burst and is gone; in thin air they are
	// weaker - Air::Burn)
	burning = flameLeft > 0.0 && burnOn > 0.02 && !sunk;
	flameF = burning ? std::min (1.0, flameLeft / 2.0) * burnOn : 0.0;
	bool atRest = alt < 2.0 * size + 3.0 && length (vel - groundVel) < 8.0;
	// (one that burned lies burning on, for half a minute to a minute and a half,
	// lower and lower: seen by its flames - it throws no light, a light for
	// each of two dozen pieces costs more than the rest of the fire)
	double lateF = 0.0;
	if (atRest && !sunk && burnOn > 0.02 && tw < 1e29) {
		double end = 30.0 + 60.0 * fmod (info.serial * 0.618034, 1.0), x = (simt - info.created) / end;
		if (x < 1.0) lateF = 0.6 * std::pow (1.0 - x, 0.7) * std::min (burnOn, 1.0);
	}
	// (the flames stream aft of a flying piece, up from one at rest: the
	// hull glows on that side - Render)
	flameDir = airSpd > 1.0 ? airVel / airSpd : -up;
	if (burning || lateF > 0.0) {
		double f = std::max (flameF, lateF);
		double s = std::max (0.6 * size, 0.5) * (0.55 + 0.45 * std::max (flameF, 1.2 * lateF));
		// (a burning piece's flames at a density of 4 at most - beyond it,
		// larger particles: a midair break-up's two dozen falling pieces
		// at density 8 reserved more of the pool than it has)
		double rate = std::min (3.0 * (45.0 + airSpd / (0.35 * s)), 600.0);
		double Ds = std::min (D, flameF > 0.0 ? 4.0 : 1.5);
		Ds *= flameShare.Get (rate * Ds * 0.7, 20e3, simt);
		double szs = std::pow (Ds, -1.0 / 3.0);
		if (!fire.havePrev) fire.prev = gpos - vel * dt;
		// (tongues streaming off it: three times the flames of a flicker)
		fire.accum += rate * Ds * f * dt;
		uint32_t n = (uint32_t)fire.accum;
		fire.accum -= n;
		if (n) {
			ParticleSystem::Emission e{};
			e.p0 = fire.prev, e.p1 = gpos, e.vel = vel;
			e.dir = flameDir; // (thrown aft, off its windward side; up when at rest)
			e.v0 = 2.0, e.spread = 1.5;
			// (the flames trail a few times its size behind it, however fast)
			e.lifetime = std::clamp (FLAME_LENGTH * s / std::max (airSpd, 1.0), 0.15, 0.7), e.dt = dt;
			e.size = s * szs, e.growth = 0.8 * s * szs;
			e.alpha = 0.8 * f, e.slowdown = std::max (drag, 0.5);
			e.emissive = true, e.ramp = true, e.erode = true;
			// tongues (phase 5): each flame drawn as a streak along its motion
			// through the air - aft of a flying piece, by its speed, up to
			// about three times its size; up from one at rest (gpuparticle.vert)
			e.streak = (float)std::clamp ((1.0 + 1.0 * fmod (simt * 7.3, 1.0)) * s / std::max (airSpd, 2.0), 0.03, 0.4);
			e.cls = ParticleSystem::Class::Fire;
			if (atRest) {
				// (lying: tongues here and there along it, licking up - all from its middle they were a ball)
				uint32_t h = (uint32_t)(simt * 25.0) * 2654435761u + info.serial * 40503u;
				double a = (h >> 8 & 1023) * 6.2831853 / 1024.0, q = (h >> 18 & 1023) / 1024.0;
				VECTOR3 side = unit (crossp (up, fabs (up.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0)));
				e.p1 = gpos + (side * cos (a) + crossp (up, side) * sin (a)) * (0.7 * size * sqrt (q)) - up * std::min (0.5 * alt, 0.3 * size), e.p0 = e.p1 - vel * dt;
				e.size *= 0.45, e.growth = 0.25 * e.size;
				e.v0 = (2.0 + 1.6 * s) * (0.6 + 0.8 * (h >> 4 & 15) / 15.0), e.spread = 0.5;
				e.lifetime = 0.55, e.slowdown = 0.4, e.streak = 0.22f;
			}
			Emit (fire, e, n, 0.7);
		}
		fire.prev = gpos, fire.havePrev = true;
	} else fire.havePrev = false;
	// embers (phase 5): glowing bits carried up by the hot air as its flames
	// die down (the last two seconds of them) and for half of t_w after,
	// fewer and fewer
	{
		double ember = 0.0;
		if (burning) ember = 0.25 + 0.75 * (1.0 - flameF);
		else if (lateF > 0.0) ember = 0.5 * lateF;
		else if (burnEndT > -1e29 && !sunk && burnOn > 0.02) {
			double tail = 0.5 * std::min (tw, 30.0);
			ember = std::max (0.0, 1.0 - (simt - burnEndT) / tail);
		}
		if (ember > 0.01) {
			double s = std::max (0.6 * size, 0.5);
			embers.accum += 18.0 * D * ember * std::min (1.0, 0.5 + 0.5 * s) * dt;
			uint32_t n = (uint32_t)embers.accum;
			embers.accum -= n;
			if (n) {
				if (!embers.tex) embers.tex = scene->SparkTexture (), embers.emissive = true;
				ParticleSystem::Emission e{};
				e.p0 = gpos - vel * dt, e.p1 = gpos, e.vel = vel, e.dir = -up, e.dt = dt;
				e.v0 = 2.5, e.spread = 1.5 + 0.5 * s;
				e.lifetime = 1.2 + 0.8 * ember;
				e.size = 0.07 * sz, e.growth = 0.0;
				e.alpha = 1.0, e.slowdown = std::max (drag, 0.6);
				e.emissive = true, e.ramp = true, e.spherical = true, e.speck = true; // (a pixel at least: seen from afar)
				e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.55f, e.albedo[2] = 0.2f;
				e.streak = 0.04f, e.floats = true;
				e.cls = ParticleSystem::Class::Spark;
				Emit (embers, e, n, 2.0);
			}
		}
	}
	// its smoke: black while it burns (fuel burning on the water smokes
	// black too: steam only from its splash and its quench); a hot piece
	// flying on, its flames out: a thin grey trail, fading as it cools
	// (at rest - afloat, on the ground - its column takes its smoke:
	// WreckSmoke; the trail's puffs drawn as sprites there were black discs)
	double hot = !burning && !sunk && !atRest && burnOn > 0.02 ? std::clamp ((info.temp - 700.0) / 500.0, 0.0, 1.0) : 0.0;
	if ((burning && !atRest) || hot > 0.0) {
		// (by the distance it moves through the air, D puffs every 0.4 of
		// its size - overlapping many times, an unbroken trail however fast
		// it falls; 20 D a second at least while it is slow. Not by a rate
		// capped per second: falling pieces left puffs metres apart, beads -
		// f6 midair. Phase 5: the spacing is the same whatever is left of
		// its flames (the count was scaled by it: beads as they died down);
		// the puffs larger and fainter, so that the band reads as a band,
		// not as a row of discs)
		double s = std::max (0.6 * size, 0.5);
		if (!smoke.havePrev) smoke.prev = gpos - vel * dt;
		// (fewer, larger and thicker ones where many pieces burn at once)
		double rate = (airSpd / (0.4 * s) + 12.0) * D, q = std::max (trailShare.Get (rate * (burning ? 5.0 : 4.0), 50e3, simt), 0.08);
		double puff = 2.5 * s * sz * std::min (std::pow (q, -0.25), 1.7);
		smoke.accum += rate * q * dt;
		uint32_t m = (uint32_t)std::min (smoke.accum, 400.0);
		smoke.accum -= m;
		if (m) {
			ParticleSystem::Emission e{};
			e.p0 = smoke.prev, e.p1 = gpos, e.vel = vel, e.dir = -up;
			// (large, overlapping, little spread: a band widening as it
			// ages; small eroded puffs scattered into dots - f6 midair)
			e.v0 = 0.5, e.spread = 0.4;
			e.lifetime = burning ? 5.0 : 4.0, e.dt = dt;
			// (about a spill's fire, whose column takes the smoke: gone soon, or it hung there in sheets)
			// (and low over the ground: pieces come off a step or two before the spill is known, and those trails hung there longest)
			if (alt < 80.0 || (scene->Fires () && scene->Fires ()->Covers (gpos, 150.0))) e.lifetime = std::clamp (3.0 - (simt - info.created), 0.6, e.lifetime);
			e.size = burning ? puff : 0.6 * puff, e.growth = 1.5 * s * sz;
			e.alpha = burning ? 0.35 * std::max (flameF, 0.3) : 0.12 * hot, e.slowdown = std::max (drag, 0.3);
			e.alpha = 1.0 - std::pow (1.0 - e.alpha, std::min (std::pow (q, -0.5), 3.0));
			e.tinted = true;
			// (a burning piece's trail into the smoke volume (phase 5): as
			// sprites it was a band of round discs, polka dots, however many
			// overlapped (the sum of round things); with D puffs per 0.4 of
			// its size the volume draws an unbroken band at 300 m/s too (the
			// beads of f6 midair were from a rate capped per second). On the
			// water a slow piece's smoke joins the wreck's column and the
			// spill's stem there. A hot piece's faint grey trail stays sprites)
			e.volumetric = burning;
			e.albedo[0] = e.albedo[1] = e.albedo[2] = burning ? 0.08f : 0.35f; // (soot; a hot piece's: grey)
			// (a trail of smoke: keeps its coverage as it ages, thins by
			// opacity - the band erosion; eroded as puffs it broke up)
			e.cls = ParticleSystem::Class::WreckSmoke;
			Emit (smoke, e, m, 5.0);
		}
		smoke.prev = gpos, smoke.havePrev = true;
	} else smoke.havePrev = false;
	// a burning wreck at rest on the ground (or afloat): its smoke rises in
	// a column and drifts off with the wind, for as long as it burns and
	// as it smoulders on for a minute or so (not once it sank)
	if (burning) burnEndT = simt;
	double colStr = burning ? std::clamp (flameF, 0.5, 1.0) : (burnEndT > -1e29 ? exp (-(simt - burnEndT) / 25.0) : 0.0);
	colStr = std::max (colStr, 0.8 * lateF);
	// (not at once: the spill it lies in is known a moment later)
	if (atRest && !sunk && simt - info.created > 3.0 && colStr > 0.08 && burnOn > 0.02 && !(scene->Fires () && scene->Fires ()->Covers (gpos, 150.0))) WreckSmoke (dt, colStr, up, groundVel, onWater);

	// sliding on the ground: sparks (and a gouge); hitting it: dust
	VECTOR3 contact = gpos - up * std::min (alt, 0.7 * size);
	// (by its points of contact: GroundStrikes; in the replay, which has none
	// of them, by its sliding and its blow alone, below)
	bool touching = !(info.flags & DEBRIS_ATREST) && scene->Fires () && scene->Fires ()->strikes.Touch (scene, hObj, hp, size);
	if (touching) info.scrape = info.impact = 0.0;
	if (info.scrape > 3.0) {
		double v = info.scrape;
		sparks.accum += std::min (40.0 * v, 600.0) * D * dt;
		uint32_t n = (uint32_t)sparks.accum;
		sparks.accum -= n;
		if (n) {
			ParticleSystem::Emission e{};
			e.p0 = e.p1 = contact, e.vel = vel, e.dir = -up;
			e.v0 = 0.25 * v, e.spread = 0.35 * v;
			e.lifetime = 0.5, e.dt = dt;
			e.size = 0.06 * sz, e.growth = 0.0;
			e.alpha = 1.0, e.slowdown = 0.5;
			e.emissive = true, e.ballistic = true;
			e.cls = ParticleSystem::Class::Spark;
			Emit (sparks, e, n, 0.5);
		}
		if (GroundTracks *gt = scene->Tracks ()) {
			if (onWater) gt->NoContact (hObj, 0); // (no gouge on water)
			else gt->Contact (hObj, 0, hp, contact, up, 0.25 * size, 0.08);
		}
	} else if (GroundTracks *gt = scene->Tracks ()) gt->NoContact (hObj, 0);
	// (the dust thrown up keeps a little of its speed over the ground: with
	// all of it, it would streak along its path)
	VECTOR3 dustVel = groundVel + (vel - groundVel) * 0.25;
	// (a puff for each blow: one bouncing along at speed hits the ground
	// step after step, a puff each step would be a solid wall of dust)
	bool blow = info.impact > 1.5 && (simt - dustT > 0.3 || info.impact > 1.5 * dustImpact);
	// in the water: its splash, spray and wake, as the water's physics says
	// (a blow on the ground under the water, the seabed: none)
	if (!(info.flags & DEBRIS_ATREST)) {
		if (haveWs || oapiGetDebrisWaterState (hObj, &ws)) water.Update (scene, hp, ws, gpos, vel, size, camDist, 0x8000000000ull | info.serial);
	}
	if (blow && onWater) dustT = simt, dustImpact = info.impact;
	else if (blow && airDrag > 0.01) { // (in air: dust that hangs in it; in vacuum the blow's grains fly on ballistically - Particles: dust thrown in vacuum)
		dustT = simt, dustImpact = info.impact;
		uint32_t n = (uint32_t)std::min (info.impact * 6.0 * D, 400.0);
		ParticleSystem::Emission e{};
		e.p0 = e.p1 = contact, e.vel = dustVel, e.dir = -up;
		// (thrown out at a few metres per second, however hard the blow:
		// the ground gives way, it is not hit like a ball)
		e.v0 = std::min (0.3 * info.impact, 6.0), e.spread = std::min (0.6 * info.impact, 12.0);
		e.lifetime = 4.0, e.dt = dt;
		e.size = 0.8 * size * sz, e.growth = 0.5 * size * sz;
		e.alpha = 0.4, e.slowdown = 1.5 * std::min (airDrag, 1.0);
		e.tinted = true, e.cold = true, e.ballistic = false, e.planar = true, e.volumetric = true;
		vksurf::DustColourGlobal (scene, hp, contact, e.albedo);
		Emit (dust, e, n, 6.0, true); // (one-shot bursts: the ring holds a couple, not a rate)
	} else if (info.scrape > 5.0 && airDrag > 0.01) {
		// sliding fast: a thin trail of dust kicked up behind it
		if (!dust.havePrev) dust.prev = contact - vel * dt;
		dust.accum += std::min (0.4 * info.scrape, 20.0) * D * dt;
		uint32_t n = (uint32_t)dust.accum;
		dust.accum -= n;
		if (n) {
			ParticleSystem::Emission e{};
			e.p0 = dust.prev, e.p1 = contact, e.vel = dustVel, e.dir = -up;
			e.v0 = 0.05 * info.scrape, e.spread = 0.1 * info.scrape;
			e.lifetime = 2.5, e.dt = dt;
			e.size = 0.25 * size * sz, e.growth = 0.3 * size * sz;
			e.alpha = 0.12, e.slowdown = 2.0 * std::min (airDrag, 1.0);
			e.tinted = true, e.cold = true, e.planar = true;
			vksurf::DustColourGlobal (scene, hp, contact, e.albedo);
			Emit (dust, e, n, 6.0);
		}
		dust.prev = contact, dust.havePrev = true;
	}
	if (info.scrape <= 5.0 || blow) dust.havePrev = false;
}

namespace {
	// a puff of the long-lived tier (carried by the wind, fading in over 25 s:
	// particle_common.glsl): the trail encoding in one place (the record's
	// trail flag; before it, slowdown < 0 marked it)
	void LongLived (ParticleSystem::Emission &e, double slowdown)
	{
		e.slowdown = std::abs (slowdown);
		e.trail = true;
	}
}

double VDebris::SootEndU () const { return FireballRenderer::SootEnd (FireModel (fbFuel, fbWater).soot, std::max (fbTf, 1e-3)); }

void VDebris::Fireball (double dt, double airDrag, const VECTOR3 &up, const VECTOR3 &air, bool onWater)
{
	// the fire of the propellant released as it broke off, in air (the
	// stages by its flames' time t_f, FireModel - about 2 s for 7 t):
	// - a white flash as it ignites (its first step, the pieces joined)
	// - grown to its size by 0.25 t_f, drawn out along its path at first
	//   (the fuel thrown on with the wreck), braked gently, its brightest
	// - lifting off from 0.35 t_f (buoyant, some 0.5 sqrt(g R)); its soot
	//   cap from 0.4 t_f, rising on for most of a minute
	// - burned out by t_f: its last flames gone by 1.3 t_f (the spill burns
	//   on where it fell: CrashFires)
	// The flames: billows of mixed sizes out to its rim, cooling to orange
	// and dark red as they age and break up into tongues (the flames'
	// textures by temperature: Scene::FireballTexture); its core: small,
	// bright, short-lived flames near the centre while it burns hard
	// (marched as a volume, FireballRenderer, when large enough on screen:
	// its flames and flash are the volume's, not sprites; the soot cap
	// grows inside it as it burns out and takes over from it)
	ParticleSystem *sys = scene->Particles ();
	double D = sys->density, sz = std::pow (D, -1.0 / 3.0);
	double t = oapiGetSimTime () - fbT0, tf = std::max (fbTf, 1e-3), u = t / tf;
	double R = fbR;
	static const bool fbLog = getenv ("ORBITER_VK_FIREBALL_LOG") != nullptr;
	FireballRenderer *fr = scene->Fireballs ();
	// (its distance from where it is now: fbPos is a step behind here, and
	// the global frame moves 30 km/s with the Earth - a kilometre a step
	// at 1x, ten at 10x: at 10x warp the ball went to sprites - phase 6)
	bool vol = fr && fr->WantsVolume (id, R, length (FireballPosNow (oapiGetSimTime ()) - scene->CameraPos ()));
	if (vol != fbVolume && fbLog) oapiWriteLogV ("VulkanClient: stage fireball at +%.2f s: %s", t, vol ? "volume" : "sprites");
	fbVolume = vol;
	// (the switch cross-faded over 0.35 s: the volume's weight, the sprites
	// at the rest - the sprites build up over their lifetimes, about as
	// long; at its birth no fade - phase 6)
	if (fbVolFade < 0.0) fbVolFade = vol ? 1.0 : 0.0;
	else fbVolFade = std::clamp (fbVolFade + (vol ? 1.0 : -1.0) * dt / 0.35, 0.0, 1.0);
	double spriteW = 1.0 - fbVolFade; // (the sprites' share)
	// (a ball that joined it after it formed: its radius grown eased up)
	if (fbRGoal > fbR) fbR += (fbRGoal - fbR) * (1.0 - exp (-dt / 0.2)), R = fbR;
	fbUp = up;
	// (the flash on its second step - the pieces' shares joined it by then)
	bool flash = fbFlash && t > 0.0;
	if (flash) {
		// overlap merging (PLAN.md 2.6), the whole ball now known: one
		// forming inside an older ball still growing (under 0.35 t_f old),
		// the centres closer than half the sum of the radii, gives it its
		// propellant and is no more (no flash of its own; the older ball's
		// R grown eased up to the sum's) - phase 6
		static const bool noJoin = getenv ("ORBITER_VK_FIREBALL_NOJOIN") && atoi (getenv ("ORBITER_VK_FIREBALL_NOJOIN"));
		double simt = oapiGetSimTime ();
		for (VDebris *o : noJoin ? std::vector<VDebris*> () : LiveFireballs ()) {
			if (o == this || o->fbTf <= 0.0 || o->fbT0 >= fbT0 || simt - o->fbT0 > 0.35 * o->fbTf) continue;
			double d = length (o->FireballPosNow (simt) - FireballPosNow (simt));
			if (d >= 0.5 * (o->fbRGoal + fbR)) continue;
			o->fbFuel += fbFuel;
			if (o->fbBreak && fbBreak && o->fbBreak != fbBreak) o->fbBreak->fuel += fbBreak->fuel;
			FireballModel m = FireModel (o->fbFuel, o->fbWater);
			o->fbRGoal = m.R, o->fbTf = m.tf;
			o->fbVel = (o->fbVel * o->fbFuelW + fbVel * fbFuelW) / (o->fbFuelW + fbFuelW);
			o->fbFuelW += fbFuelW;
			if (fbLog) oapiWriteLogV ("VulkanClient: fireball %s (M %.0f kg) %.0f m from %s's ball (R %.1f m, %.2f s old) joins it (overlap): R -> %.1f m", info.name, fbFuel, d, o->info.name, o->fbRGoal, simt - o->fbT0, m.R);
			fbTf = 0.0, fbFlash = false, flashR = 0.0, fbR = fbRNow = 0.0;
			auto &live = LiveFireballs ();
			live.erase (std::remove (live.begin (), live.end (), this), live.end ());
			return;
		}
		fbFlash = false;
		VECTOR3 rel = fbVel - air;
		fbV0 = length (rel);
		fbDir = fbV0 > 1.0 ? rel / fbV0 : up;
		if (fbLog) {
			FireballModel m = FireModel (fbFuel, fbWater);
			oapiWriteLogV ("VulkanClient: fireball model %s: M %.0f kg, f_p %.2f, M_p %.0f kg: R %.1f m, t_f %.2f s, t_w %.1f s, soot %.0f s; v %.1f m/s (pieces' mean)",
				info.name, fbFuel, m.fp, m.Mp, m.R, m.tf, m.tw, m.soot, fbV0);
			oapiWriteLogV ("VulkanClient: stage fireball at +%.2f s: flash", t);
		}
	}
	if (fbLog) { // (its stages as they pass)
		static const double at[] = { 0.25, 0.35, 0.4, 1.0, 1.3 };
		static const char *what[] = { "full size", "lift-off", "soot cap", "burn-out (no new flames)", "flames gone" };
		while (fbStage < 5 && u >= at[fbStage]) { oapiWriteLogV ("VulkanClient: stage fireball at +%.2f s (u %.2f): %s", t, u, what[fbStage]); fbStage++; }
	}
	// its centre: the air's velocity, its momentum and its buoyant rise.
	// Its momentum (the pieces' thrown on) braked by the air, smoothly; its
	// rise growing from the first (the hot gas buoyant at once, held at
	// first by its spreading on the surface) to some 0.7 sqrt(g R) about
	// its burn-out, slowing after as it draws air in and cools - the cap
	// it hands over to rises on as it did (FireballRenderer::Rise). (Its
	// rise was relaxed to a fixed speed from 0.35 t_f: the momentum braked
	// to a stop first, the ball hung there, then was pushed up - a stall
	// between its burst and its lift-off)
	// (by the air's drag, Air::Drag: 1 at sea level; in thin air (Mars, high
	// up) it carries on and spreads further; its buoyancy (rise) wherever
	// the air holds it together, a little air enough)
	double brake = FIREBALL_BRAKE * airDrag;
	double slow = FIREBALL_SLOWDOWN * airDrag; // (its flames')
	double buoyant = std::min (airDrag / 0.05, 1.0);
	double lift = FireballRenderer::Lift (u);
	{
		VECTOR3 mom = (fbVel - air - up * fbRise) * exp (-brake * dt);
		// (the surface stops it: a ship diving into the sea took its ball under with it)
		double md = dotp (mom, up);
		if (md < 0.0 && fbGround > -1.2 * R) mom -= up * md;
		fbRise = FireballRenderer::Rise (u, R, fbG) * buoyant;
		fbVel = air + mom + up * fbRise;
	}
	fbPos += fbVel * dt;
	// (its smoke taken along by the wind, as the column under it is)
	if (vol && t > 3.5 && fbPlanet)
		fbPos += CrashFires::Wind (fbPlanet, fbPos) * ((1.0 - exp (-(t - 3.5) / 3.0)) * buoyant * dt);
	fbRisen += fbRise * dt;
	fbPosT = oapiGetSimTime ();
	fbFlashPos += air * dt;
	if (flash) {
		// its foot: the surface below it (known from its first step), where
		// its flash is, its skirt pushed out, the sea boils; and the thud of
		// it: the camera near it jolted when the sound arrives (Scene::Jolt).
		// (After the move: fbPos was a step old, a kilometre off in the
		// global frame, which moves with the planet)
		fbFootKnown = fbGround > -1e8;
		fbFoot = fbFootKnown ? fbPos + up * fbGround : fbFlashPos;
		FireballModel m = FireModel (fbFuel, fbWater);
		if (fbPlanet && scene->Fires ()) {
			CrashBlasts::Source q;
			q.hp = fbPlanet, q.pos = fbPos, q.vel = fbVel, q.up = up;
			q.height = fbGround > -1e8 ? -fbGround : 1e4;
			q.fuel = fbFuel, q.R = R, q.tf = tf, q.air = airDrag, q.burn = AirAt (fbPlanet, fbPos).Burn (), q.g = fbG;
			q.onWater = fbWater, q.seed = serial;
			scene->Fires ()->blasts.Add (scene, q);
		}
		if (fbPlanet) scene->Jolt (fbPlanet, fbFoot, cbrt (m.Mp) * std::min (airDrag, 1.0), R); // (the thud carried by the air: weaker in thin air - VACUUM_PLAN V5)
	} else fbFoot += air * dt;
	// its size (FireballRenderer::Radius): its burst slowed by the air, and
	// growing on as it rises (drawing air in) - the envelope never shrinks
	double r = FireballRenderer::Radius (u, R, fbRisen);
	fbRNow = r;
	// drawn out along its path while the fuel is thrown on with the wreck:
	// up to (1 + 0.3 v / 20 m/s) times as long; its length along the path
	// never contracts (fbAlong): it grows across to it as it burns
	// (emitted along a line through its centre: ext, half the extra length)
	double el = std::min (0.3 * fbV0 / 20.0, 1.0) * std::max (0.0, 1.0 - u / 0.5);
	fbAlong = std::max (fbAlong, r * (1.0 + el));
	el = std::max (fbAlong / r - 1.0, 0.0);
	VECTOR3 ext = fbDir * (r * el);
	// its lean: the top of it carried on ahead of its foot by what is left
	// of its momentum (the foot held back by the surface), a quarter of its
	// height ahead at 20 m/s
	{
		VECTOR3 hv = (fbVel - air) - up * dotp (fbVel - air, up);
		double lh = length (hv);
		fbLean = lh > 1e-3 ? hv * (std::min (0.012 * lh, 0.35) / lh * std::min (1.0, 2.0 * lift + 0.3)) : _V(0, 0, 0); // (a third at most: at 60 m/s the ball tipped over)
	}
	// (the volume: its shape now; the vortex ring's turn so far, at about
	// 1.4 sqrt (g / R) once lifted (its surface rolling at about its rise
	// speed): the integral of its lift-off over u)
	fbEl = 1.0 + el, fbLift = lift;
	fbRoll = FireballRenderer::RingTurn (u, tf, R, fbG);
	// (a line source: p0 a step back along its velocity - Emit's convention,
	// the particles at the end of the step spread evenly from -ext to +ext)
	VECTOR3 e0 = fbPos - ext - fbVel * dt, e1 = fbPos + ext;
	if (!fbFire.tex) fbFire.tex = scene->FireballTexture (4), fbFire.emissive = true;
	// the ignition flash (PLAN.md section 3): white, two frames, at its
	// foot - the impact point - under the ball (the volume's own first
	// frames are white-hot too: fireball.frag)
	if (flash) {
		if (!fbFlashR.tex) fbFlashR.tex = scene->FireballTexture (5), fbFlashR.emissive = true; // (a smooth white glow)
		ParticleSystem::Emission e{};
		VECTOR3 at = fbFoot + up * (0.12 * R);
		e.p0 = e.p1 = at, e.vel = air, e.dir = -up, e.dt = dt;
		e.v0 = 0.0, e.spread = 0.1 * R;
		e.lifetime = 0.07;
		e.size = 0.6 * R, e.growth = 0.0;
		e.alpha = 3.0, e.slowdown = 0.0;
		e.emissive = true, e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.98f, e.albedo[2] = 0.93f;
		e.cls = ParticleSystem::Class::Fire;
		Emit (fbFlashR, e, 3, 0.3, true);
	}
	// (the sprites' ball: a few large white-hot sprites over it, gone within a tenth of a second)
	if (flash && !vol) {
		ParticleSystem::Emission e{};
		e.p0 = fbPos - fbVel * dt, e.p1 = fbPos, e.vel = fbVel, e.dir = -up, e.dt = dt;
		e.v0 = 0.0, e.spread = 0.8 * R;
		e.lifetime = 0.1;
		e.size = 0.45 * R, e.growth = 0.4 * R / e.lifetime;
		e.alpha = 4.0, e.slowdown = slow;
		e.emissive = true, e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.97f, e.albedo[2] = 0.9f;
		e.cls = ParticleSystem::Class::Fire;
		Emit (fbFlashR, e, 5, 0.3, true);
	}
	// its skirt (PLAN.md section 3): the air its front pushes out sweeps the
	// surface it formed on - over the sea a low white skirt of spray and
	// mist thrown outward, over the ground a ring of dust in the ground's
	// colour - a ring at its foot moving out with it for half a second
	if (fbFootKnown && t < 0.5 && fbPlanet) {
		double rate = fbWater ? 900.0 : 420.0;
		fbSkirt.accum += rate * D * (1.0 - t / 0.5) * dt;
		uint32_t n = (uint32_t)fbSkirt.accum;
		fbSkirt.accum -= n;
		if (n) {
			if (!fbSkirt.tex) fbSkirt.tex = sys->SmokeTexture ();
			ParticleSystem::Emission e{};
			e.vel = air, e.dt = dt;
			e.v0 = fbWater ? 24.0 : 26.0, e.spread = fbWater ? 7.0 : 10.0;
			e.lifetime = fbWater ? 1.8 : 4.0;
			e.size = (fbWater ? 0.08 : 0.24) * R * sz, e.growth = (fbWater ? 1.5 : 2.2) * e.size / e.lifetime;
			e.alpha = fbWater ? 0.4 : 0.26, e.slowdown = fbWater ? 0.8 : 1.4;
			e.tinted = true, e.cold = true, e.ballistic = fbWater, e.soft = !fbWater; // (dust: a low wall rolling out, no edges to its puffs - a row of cotton balls)
			if (fbWater) e.albedo[0] = 0.9f, e.albedo[1] = 0.93f, e.albedo[2] = 0.96f, e.cls = ParticleSystem::Class::Spray;
			else vksurf::DustColourGlobal (scene, fbPlanet, fbFoot, e.albedo), e.cls = ParticleSystem::Class::Dust;
			VECTOR3 ex = length (fbDir) > 0.5 ? fbDir - up * dotp (fbDir, up) : crossp (up, _V(1, 0, 0));
			if (length (ex) < 0.3) ex = crossp (up, _V(0, 1, 0));
			ex = unit (ex);
			VECTOR3 ey = crossp (up, ex);
			double rs = 1.25 * r + 15.0 * t; // (outside its foot: its billows reach 1.2 r, and it sits 0.7 r up)
			const int K = std::min ((int)n, fbWater ? 8 : 24);
			double a0 = 2.0 * PI * std::fmod (t * 61.803399, 1.0), size0 = e.size; // (turned from step to step: from the same one the first arcs took all of it, a ring on one side)
			for (int k = 0; k < K && n; k++) {
				uint32_t nk = (n + (K - 1 - k)) / (K - k);
				n -= nk;
				double a = a0 + k * 2.0 * PI / K, b = a + 2.0 * PI / K;
				VECTOR3 ra = ex * cos (a) + ey * sin (a), rb = ex * cos (b) + ey * sin (b), rm = unit (ra + rb);
				e.Segment (fbFoot + ra * rs, fbFoot + rb * rs); // (an arc at one time, not a path)
				e.dir = -unit (rm * 0.9 + up * 0.35);
				e.size = size0 * (1.0 + 0.4 * std::sin (17.0 * (a0 + k)));
				Emit (fbSkirt, e, nk, e.lifetime + 0.5);
			}
		}
	}
	// the sea boiling white under it while it burns (steam from its foot)
	if (fbFootKnown && fbWater && u < 1.0) {
		double k = 1.0 - 0.7 * std::clamp ((u - 0.6) / 0.4, 0.0, 1.0);
		fbSteam.accum += 40.0 * D * k * dt;
		uint32_t n = (uint32_t)fbSteam.accum;
		fbSteam.accum -= n;
		if (n) {
			if (!fbSteam.tex) fbSteam.tex = sys->SmokeTexture ();
			VECTOR3 ex = length (fbDir) > 0.5 ? fbDir - up * dotp (fbDir, up) : crossp (up, _V(1, 0, 0));
			if (length (ex) < 0.3) ex = crossp (up, _V(0, 1, 0));
			ex = unit (ex);
			VECTOR3 ey = crossp (up, ex);
			ParticleSystem::Emission e{};
			e.vel = air, e.dir = -up, e.dt = dt;
			e.v0 = 4.0, e.spread = 3.0;
			e.lifetime = 1.6;
			e.size = 0.12 * R * sz, e.growth = 0.1 * R * sz;
			e.alpha = 0.35, e.slowdown = 1.2;
			e.tinted = true;
			e.albedo[0] = e.albedo[1] = e.albedo[2] = 0.85f; // (steam)
			e.cls = ParticleSystem::Class::Steam;
			// (chords across its foot, along its path and across it)
			double w = 1.0 * r;
			uint32_t n1 = (n + 1) / 2;
			e.Segment (fbFoot - ex * w, fbFoot + ex * w);
			Emit (fbSteam, e, n1, 2.0);
			if (n > n1) {
				e.Segment (fbFoot - ey * w, fbFoot + ey * w);
				Emit (fbSteam, e, n - n1, 2.0);
			}
		}
	}
	if (u < 1.0 && spriteW > 0.001) {
		// (dim each and tinted towards orange: they overlap by the dozen.
		// Brighter while it burns hard (the first half), dimmer as it dies)
		// (particles by its size; many smaller ones: a few hundred large
		// ones read as a pile of balls)
		double total = std::clamp (5.5 * R * D, 10.0 * D, 160.0 * D);
		double hard = std::max (1.0 - 1.6 * u, 0.0);
		fbFire.accum += total / tf * dt;
		if (flash) fbFire.accum += 0.25 * total;
		uint32_t n = (uint32_t)fbFire.accum;
		fbFire.accum -= n;
		if (n) {
			ParticleSystem::Emission e{};
			e.p0 = e0, e.p1 = e1, e.vel = fbVel, e.dir = -up, e.dt = dt;
			e.v0 = 0.1 * R, e.spread = (1.2 + 1.2 * u) * r * std::max (slow, 1.0);
			// (its flames die with it: those born late live only to about
			// 1.3 of its time - no orange ball lingering after the fire)
			e.lifetime = std::min (std::max (std::min (0.25 + 0.15 * u, 1.3 - u) * tf, 0.25), (1.3 - u) * tf);
			// (cooling as it burns out: its late flames born darker, a dull red
			// seen through its soot by t_f, not an orange ball to the end)
			double heat = std::clamp (1.0 - (u - 0.3) / 0.9, 0.3, 1.0);
			e.alpha = (0.3 + 0.3 * hard) * (0.5 + 0.5 * heat) * spriteW, e.slowdown = slow;
			e.emissive = true, e.ramp = true, e.erode = true;
			e.tinted = true, e.albedo[0] = (float)sqrt (heat), e.albedo[1] = (float)(0.58 * heat), e.albedo[2] = (float)(0.12 * heat * heat);
			e.cls = ParticleSystem::Class::Fire;
			// (billows of mixed sizes: one size read as a pile of balls)
			uint32_t nb = (n + 1) / 2;
			e.size = (0.3 + 0.12 * u) * r * sz, e.growth = 0.5 * r / e.lifetime * sz;
			Emit (fbFire, e, nb, e.lifetime);
			if (n > nb) {
				e.size = (0.6 + 0.2 * u) * r * sz, e.growth = 0.8 * r / e.lifetime * sz;
				e.alpha *= 0.8;
				Emit (fbFire, e, n - nb, e.lifetime);
			}
		}
		// its core: while it burns hard, small bright flames near its centre
		if (hard > 0.0) {
			fbCore.accum += 0.6 * total / tf * hard * dt;
			if (flash) fbCore.accum += 0.15 * total;
			uint32_t m = (uint32_t)fbCore.accum;
			fbCore.accum -= m;
			if (m) {
				if (!fbCore.tex) fbCore.tex = scene->FireballTexture (4), fbCore.emissive = true;
				ParticleSystem::Emission e{};
				e.p0 = e0, e.p1 = e1, e.vel = fbVel, e.dir = -up, e.dt = dt;
				e.v0 = 0.05 * R, e.spread = 0.5 * r * std::max (slow, 1.0);
				e.lifetime = std::max (0.18 * tf, 0.25);
				e.size = 0.25 * r * sz, e.growth = 0.4 * r / e.lifetime * sz;
				e.alpha = 1.0 * hard * spriteW, e.slowdown = slow;
				e.emissive = true, e.ramp = true, e.erode = true;
				e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.8f, e.albedo[2] = 0.45f; // (hotter: towards yellow-white)
				e.cls = ParticleSystem::Class::Fire;
				Emit (fbCore, e, m, e.lifetime);
			}
		}
	}
	// its soot cap: from its upper half from 0.4 t_f, as it lifts off and
	// burns out, rising on with it for most of a minute and spreading (the
	// stem below it: the spill's, CrashFires)
	// (the volume's own soot goes on as its cap, to SootEnd)
	double uStart = 0.4, uEnd = 1.3;
	if (!vol && u > uStart && u < uEnd) {
		if (!fbSmoke.tex) fbSmoke.tex = sys->SmokeTexture ();
		FireballModel fm = FireModel (fbFuel, fbWater);
		double total = std::clamp (4.0 * R * D, 8.0 * D, 100.0 * D) * fbConf; // (in thin air the ball's share - VACUUM_PLAN V5)
		double w = std::clamp ((u - uStart) / 0.25, 0.0, 1.0);
		double k = w * w * (3.0 - 2.0 * w) * std::min (1.0, (uEnd - u) * 3.0);
		fbSmoke.accum += total / ((uEnd - uStart) * tf) * k * dt;
		uint32_t n = (uint32_t)fbSmoke.accum;
		fbSmoke.accum -= n;
		if (n) {
			ParticleSystem::Emission m{};
			// (its top: wrapping the fire, not hidden in it)
			VECTOR3 top = up * (0.6 * r);
			// (its velocity the ball's - its rise and what is left of its
			// momentum - braked at the rate the ball's rise slows by then,
			// FireballRenderer::Rise: the cap rises on as the ball did, slowing
			// smoothly. Not hot: the particles' own buoyant rise, on top of a
			// fixed brake of 0.5/s, stopped it rising within seconds of taking
			// over from a ball rising at 11 m/s; and spreading as the ball
			// grew, by the air drawn in: Radius)
			m.p0 = fbPos + top - fbVel * dt, m.p1 = fbPos + top, m.vel = fbVel, m.dir = -up, m.dt = dt;
			m.cold = true;
			double capBrake = 0.5 / ((FireballRenderer::RISE_U + u) * tf);
			// (large, little spread: one cap, not a scatter of puffs)
			m.v0 = std::max (0.05 * R, FireballRenderer::ENTRAIN * fbRise), m.spread = 0.3 * r;
			m.lifetime = std::clamp (0.8 * fm.soot, 12.0, 90.0);
			m.size = 0.8 * r * sz, m.growth = 2.0 * R / m.lifetime * sz;
			m.alpha = 0.7, m.slowdown = capBrake * buoyant;
			m.tinted = true, m.volumetric = true;
			m.albedo[0] = m.albedo[1] = m.albedo[2] = 0.07f; // (soot: charcoal, lit on top; on the sea too)
			m.cls = ParticleSystem::Class::FireballSmoke;
			Emit (fbSmoke, m, n, m.lifetime);
		}
	}
}

void VDebris::VacuumFlash (double dt, double R, const VECTOR3 &vel)
{
	// out of the air, small on screen (or the Sprites setting): the free
	// cloud as sprites (VACUUM_PLAN.md 3.3) - nothing holds the propellant
	// together, lifts it or slows it: a white-hot core gone within a tenth
	// of a second, and white streaks of droplets and ice radiating out at
	// the cloud's speeds (three layers: slow and dense inside, fast and thin
	// outside - self-similar, each one's size growing with its distance),
	// coasting, faded out as the cloud thins. (The grey vapour shell before
	// it read as smoke - a cloud lit by the flash, cumulus - f6 iss_t3.1)
	if (!fbFire.tex) fbFire.tex = scene->FireballTexture (4), fbFire.emissive = true;
	if (!fbSmoke.tex) fbSmoke.tex = scene->Particles ()->SmokeTexture ();
	double D = scene->Particles ()->density, sz = std::pow (D, -1.0 / 3.0);
	FreeCloud c = CloudOf (fbFuel * std::max (fbCloudW, 0.05), R, fbVacVs);
	double v = fbVacVs, tEnd = std::max (c.TEnd (), 0.2);
	const int NDIR = 48;
	for (int i = 0; i < NDIR; i++) {
		double z = 1.0 - (i + 0.5) * 2.0 / NDIR, rr = sqrt (std::max (1.0 - z * z, 0.0)), ph = i * 2.39996323;
		VECTOR3 d = _V(rr * cos (ph), z, rr * sin (ph));
		ParticleSystem::Emission e{};
		e.p0 = e.p1 = gpos, e.vel = vel, e.dir = -d, e.dt = dt;
		e.v0 = 0.5 * v, e.spread = 0.2 * v;
		e.lifetime = 0.1;
		e.size = 0.25 * R * sz, e.growth = 0.6 * v * sz;
		e.alpha = 0.6, e.slowdown = fbCloudTau < 1e20 ? 1.0 / fbCloudTau : 0.0; // (in air: slowed as the cloud is)
		e.emissive = true, e.ramp = true;
		e.cls = ParticleSystem::Class::Fire;
		Emit (fbFire, e, 1, e.lifetime, true);
		for (int k = 0; k < 3; k++) {
			double f = 0.6 + 0.5 * k; // (0.6, 1.1, 1.6 of its speed: as far as the volume's cloud is seen)
			ParticleSystem::Emission w (e);
			w.emissive = false, w.ramp = false;
			w.v0 = f * v, w.spread = 0.12 * v;
			w.lifetime = tEnd * (1.0 - 0.2 * k);
			// (each about as wide as its distance from the centre: the 48
			// directions' streaks overlapping twice - smaller and fainter, the
			// cloud did not show at all)
			w.size = 0.35 * R * sz, w.growth = 1.6 * f * v * sz;
			w.alpha = 0.55 - 0.12 * k;
			w.streak = 0.12f; // (drawn out along its motion: radial streaks)
			w.tinted = true, w.cold = true;
			w.albedo[0] = 0.92f, w.albedo[1] = 0.93f, w.albedo[2] = 0.95f; // (droplets and ice: white)
			w.cls = ParticleSystem::Class::Spray;
			Emit (fbSmoke, w, 1, w.lifetime, true);
		}
	}
}

void VDebris::WreckSmoke (double dt, double strength, const VECTOR3 &up, const VECTOR3 &groundVel, bool onWater)
{
	// the smoke of a burning wreck: puffs rising from it (hot smoke rises,
	// particle_update.glsl, some tens of metres over their half minute),
	// and above that, where they have spread, large long-lived puffs
	// carried off by the wind (the trail tier: fading in as the column's
	// fade out)
	ParticleSystem *sys = scene->Particles ();
	double D = sys->density, sz = std::pow (D, -1.0 / 3.0);
	double Rc = std::max (1.2 * size, 3.0);
	// (one column for the pieces lying together: the first of them this
	// frame takes it, the others' smoke is in it)
	static std::vector<VECTOR3> claimed;
	static double claimedT = -1e30;
	double simt = oapiGetSimTime ();
	if (simt != claimedT) claimed.clear (), claimedT = simt;
	for (const VECTOR3 &c : claimed)
		if (length (c - gpos) < 30.0 + 2.0 * Rc) return;
	claimed.push_back (gpos);
	// (afloat too: burning fuel smokes black; as it smoulders, its flames
	// out, a lighter grey - phase 5)
	float alb = (float)(0.09 + 0.22 * (1.0 - std::min (strength, 1.0)));
	if (!column.tex) column.tex = sys->SmokeTexture ();
	if (!drift.tex) drift.tex = sys->SmokeTexture ();
	column.accum += 6.0 * D * dt;
	uint32_t n = (uint32_t)column.accum;
	column.accum -= n;
	if (n) {
		ParticleSystem::Emission e{};
		e.p0 = e.p1 = gpos + up * (0.5 * size), e.vel = groundVel, e.dir = -up, e.dt = dt;
		e.v0 = 3.0, e.spread = 1.5;
		e.lifetime = 35.0;
		e.size = Rc * sz, e.growth = (0.12 * Rc + 0.6) * sz;
		e.alpha = 0.55 * strength, e.slowdown = 0.4;
		e.tinted = true, e.volumetric = true;
		e.albedo[0] = e.albedo[1] = e.albedo[2] = alb;
		e.cls = ParticleSystem::Class::WreckSmoke;
		Emit (column, e, n, e.lifetime);
	}
	drift.accum += 0.6 * D * dt;
	n = (uint32_t)drift.accum;
	drift.accum -= n;
	if (n) {
		ParticleSystem::Emission e{};
		e.p0 = e.p1 = gpos + up * (40.0 + 3.0 * Rc), e.vel = groundVel, e.dir = -up, e.dt = dt;
		e.v0 = 0.5, e.spread = 0.1 * Rc;
		e.lifetime = 240.0;
		e.size = 2.5 * Rc * sz, e.growth = 0.6 * sz;
		e.alpha = 0.45 * strength;
		LongLived (e, 0.3);
		e.tinted = true, e.cold = true, e.volumetric = true;
		e.albedo[0] = e.albedo[1] = e.albedo[2] = alb;
		e.cls = ParticleSystem::Class::WreckSmoke;
		Emit (drift, e, n, e.lifetime);
	}
}

void VDebris::EmitReentry (double dt, double rho, double D, const VECTOR3 &vel, const VECTOR3 &airVel)
{
	// a piece reentering: the wake of its plasma streaming off it and the
	// afterglow along its path (EmitPlasmaWake: as a vessel's, from fewer
	// points, at half the rate - a break-up's dozens of pieces at once), and
	// molten bits ablated off its hot windward side, slowed by their own
	// drag far more than the piece - falling back behind it, a sparkling
	// tail - cooling from white to red
	ParticleSystem *sys = scene->Particles ();
	double k = sheathLevel;
	if (k < 0.02) return;
	if (!pwake.tex) pwake.tex = scene->FireballTexture (5), pwake.emissive = true;
	double r = std::max (0.7 * size, 0.5); // (the shock layer stands off its hull: its sheath a little larger than it)
	double ax[3] = { r, r, r };
	// (its own: brighter and longer than a vessel's for its size - a small
	// body's wake from a dozen particles was invisible - its afterglow a
	// ribbon about its width, PlasmaTrails: in puffs, even densely laid,
	// the trails were beads)
	double gs = std::clamp (1.6 * size, 3.0, 12.0); // (about its width, widening behind it: at 3x its size the trails were hoses)
	// (its near wake some 200 m at 7 km/s, over the afterglow's fade-in
	// behind it - two of its widths - the bright head joining it to its
	// trail)
	// (from 3 points of its outline at a quarter of a vessel's rate - a
	// break-up's twenty pieces at 6 points and half reserved 88 % of the
	// particle pool, every emission thinned by half: beads)
	EmitPlasmaWake (scene, sys, pwake, pwake.accum, trailId, gpos, grot, vel, airVel, ax, k, sheathLevel, dt, 3, 0.25, 5.0, 6.0, gs, true, sheathGlow);
	double V = length (airVel);
	VECTOR3 f = airVel / V;
	ablate.accum += std::min (40.0 + 25.0 * size, 300.0) * k * k * std::min (D, 4.0) * dt;
	uint32_t n = (uint32_t)ablate.accum;
	ablate.accum -= n;
	if (n) {
		if (!ablate.tex) ablate.tex = scene->SparkTexture (), ablate.emissive = true;
		ParticleSystem::Emission e{};
		VECTOR3 at = gpos + f * (0.3 * size); // (its windward side)
		e.p0 = at - vel * dt, e.p1 = at, e.vel = vel, e.dir = f, e.dt = dt; // (thrown back off it)
		e.v0 = 15.0, e.spread = 0.25 * size + 10.0;
		e.lifetime = 0.6 + 0.6 * k;
		e.size = 0.1, e.growth = 0.0;
		e.alpha = 8.0 * k, e.slowdown = HyperDrag (rho, V, 1e-3);
		e.emissive = true, e.ramp = true, e.speck = true, e.spherical = true;
		e.tinted = true, e.albedo[0] = 1.0f, e.albedo[1] = 0.85f, e.albedo[2] = 0.6f;
		e.streak = 0.008f; // (a short exposure's blur: falling back at hundreds of m/s)
		e.cls = ParticleSystem::Class::Spark;
		Emit (ablate, e, n, 1.2);
	}
}

void VDebris::DrawPlasma (PlasmaRenderer &pr)
{
	// a piece reentering: its plasma sheath, as a vessel's (VVessel::DrawPlasma)
	if (!mesh || hidden || sheathGlow <= 0.0f) return;
	SheathState s;
	s.flux = sheathFlux, s.level = sheathLevel, s.glow = sheathGlow;
	s.dirGlobal = sheathDir, s.dirView = scene->ViewDir (sheathDir), s.speed = sheathSpeed;
	{
		VECTOR3 dl = tmul (grot, sheathDir); // (the piece's axis most across the flow)
		s.refView = scene->ViewDir (mul (grot, std::fabs (dl.y) < 0.9 ? _V(0, 1, 0) : _V(0, 0, 1)));
	}
	Mat4 mv = scene->ModelView (gpos, grot);
	int i = pr.AddSheath (s, size, mv.TransformPoint (_V(0, 0, 0)), this);
	pr.AddMesh (i, mesh.get(), mv, nullptr, nullptr);
}

void VDebris::Spray (const VECTOR3 &pos, const VECTOR3 &vel, double v, double airDrag, double airSpeed)
{
	// struck at closing speed v [m/s] at pos (global): fragments of it (lit,
	// tumbling, glinting; drifting on in vacuum) and sparks, thrown out from
	// the struck side, more and faster the harder the blow
	ParticleSystem *sys = scene->Particles ();
	double dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
	if (!sys || dt <= 0.0) return;
	double D = sys->density;
	double s = std::min (v / 100.0, 10.0);                 // (0.12 .. 10)
	double sz = std::clamp (size / 5.0, 0.3, 3.0);         // (bigger pieces: more bits)
	bool air = airDrag > 0.01;
	// (fast through the air - reentering: each bit slowed by its own drag,
	// small ones far more than the pieces - the debris spreads out along the
	// path, the bits falling back behind them; and heated by it: the bits
	// glowing as they fall back - meteors - HyperDrag, sheathLevel)
	double rho = airDrag * airDrag * 1.225;
	bool fast = airSpeed > 300.0 && rho > 1e-7;
	double hot = fast ? std::clamp ((double)sheathLevel / 0.4, 0.0, 1.0) : 0.0;
	VECTOR3 out = length (pos - gpos) > 1e-3 ? unit (pos - gpos) : _V(0, 0, 0);
	ParticleSystem::Emission e{};
	e.p0 = e.p1 = pos, e.vel = vel, e.dir = -out, e.dt = dt;
	e.v0 = std::min (0.15 * v, 150.0), e.spread = std::min (0.5 * v, 400.0);
	// (in air: faded within a few seconds, before they read as a cloud of
	// pebbles; in vacuum they coast on for half a minute, fading as they
	// shrink below a pixel on the screen - gpuparticle.vert - not at a set
	// time: VACUUM_PLAN V3)
	e.lifetime = air ? 4.0 : 30.0;
	e.size = std::clamp (0.02 * size, 0.06, 0.3), e.growth = 0.0;
	e.alpha = 1.0, e.slowdown = 0.4 * std::min (airDrag, 1.0); // (none in vacuum: they coast)
	if (fast) e.slowdown = std::max (e.slowdown, HyperDrag (rho, airSpeed, 0.01)), e.lifetime = 8.0; // (a centimetre's chunk)
	e.tinted = true, e.cold = true, e.speck = true, e.spherical = true;
	e.albedo[0] = 0.8f, e.albedo[1] = 0.74f, e.albedo[2] = 0.6f; // (foil of thermal blankets, bare metal)
	uint32_t nf = (uint32_t)std::clamp ((6.0 + 25.0 * s) * sz * D, 4.0 * D, 120.0 * D);
	// (and some bigger bits, slower: sheets of blanket, bits of panels and struts)
	ParticleSystem::Emission c (e);
	c.size = std::clamp (0.04 * size, 0.25, air ? 1.5 : 0.8), c.v0 *= 0.6, c.spread *= 0.6;
	uint32_t nc = std::max (nf / (air ? 8 : 16), 2u);
	if (fast) c.slowdown = std::max (0.4 * std::min (airDrag, 1.0), HyperDrag (rho, airSpeed, 0.05)); // (a panel's bit, 5 cm)
	Emit (frags, e, nf, e.lifetime, true);
	Emit (frags, c, nc, c.lifetime, true);
	// reentering: as many again of the smallest bits, heated by the flow -
	// glowing white to red as they fall back behind the pieces (drawn as
	// streaks of their motion through the air), a few seconds
	if (hot > 0.0) {
		ParticleSystem::Emission m (e);
		m.cold = false, m.tinted = true, m.emissive = true, m.ramp = true;
		m.albedo[0] = 1.0f, m.albedo[1] = 0.8f, m.albedo[2] = 0.55f;
		m.size = 0.12, m.alpha = 6.0 * hot;
		m.slowdown = HyperDrag (rho, airSpeed, 0.003);
		m.lifetime = 1.5 + 1.5 * hot;
		m.streak = 0.008f;
		m.cls = ParticleSystem::Class::Spark;
		Emit (sparks, m, (uint32_t)std::clamp ((20.0 + 30.0 * s) * sz * D * hot, 6.0 * D, 160.0 * D), m.lifetime, true);
	}

	ParticleSystem::Emission k{};
	k.p0 = k.p1 = pos, k.vel = vel, k.dir = -out, k.dt = dt;
	k.v0 = std::min (0.2 * v, 200.0), k.spread = std::min (0.8 * v, 600.0);
	k.lifetime = air ? 0.5 : 1.5; // (long enough to see them glance off what they meet)
	k.size = 0.1, k.growth = 0.0;
	k.alpha = 20.0, k.slowdown = air ? 3.0 : 0.0; // (white hot: far brighter than sunlit surfaces)
	k.emissive = true, k.speck = true, k.spherical = true;
	k.ramp = !air; // (in vacuum: molten drops cooling as they coast, white to red - not slowed)
	// (reentering: half-millimetre drops in thin air at 7 km/s - slowed by their
	// own drag, not the 3/s of a slow blow at sea level; kept hot by the
	// flow, cooling over a second)
	if (fast) k.slowdown = HyperDrag (rho, airSpeed, 5e-4), k.lifetime = 1.0, k.ramp = true, k.streak = 0.008f;
	k.cls = ParticleSystem::Class::Spark;
	Emit (sparks, k, (uint32_t)std::clamp ((10.0 + 40.0 * s) * D, 8.0 * D, 150.0 * D), k.lifetime, true);

	// a fast blow flashes (the metal vaporised where it struck)
	if (v > 300.0) {
		hitFlashT = oapiGetSimTime (), hitFlashI = std::min (v / 1000.0, 3.0);
		ParticleSystem::Emission f{};
		f.p0 = f.p1 = pos, f.vel = vel, f.dir = -out, f.dt = dt;
		f.v0 = 0.02 * v, f.spread = 0.04 * v;
		f.lifetime = 0.2, f.size = std::min (0.01 * v, 15.0) * pow (D, -1.0 / 3.0), f.growth = 0.04 * v;
		f.alpha = 0.6, f.slowdown = 0.0;
		f.emissive = true;
		Emit (fire, f, (uint32_t)(6.0 * D), 0.3, true);
	}
}

void VDebris::CollectLights (std::vector<LightSource> &lights)
{
	double simt = oapiGetSimTime ();
	auto add = [&](const VECTOR3 &pos, float I, const float col[3], double range, double radius, double sortRange) {
		LightSource l{};
		l.pos = pos, l.dir = _V(0, 0, 1);
		for (int k = 0; k < 3; k++) l.col[k] = I * col[k];
		l.range = range;
		l.att[0] = 1.0, l.att[1] = 0.0, l.att[2] = 1.0 / std::max (range * range * 0.01, 1.0);
		l.spot = false;
		l.owner = id;
		l.shadowOfs = 0.0;
		l.radius = radius, l.sortRange = sortRange;
		lights.push_back (l);
	};
	static const float fireCol[3] = { 1.0f, 0.55f, 0.2f };
	if (fbTf > 0.0 && simt >= fbT0 && simt - fbT0 < 1.3 * fbTf) {
		// the fireball in air: two lights of one source (the RT shadow rays
		// are shared between the lights of one owner: one ray per pixel):
		// - the ball, an extended source (half its radius) at its centre as
		//   drawn (raised above where it formed, rising), brightest at 0.25
		//   t_f - some ten times the sun's light at its surface - then dimming
		//   and reddening as it cools, out by 1.3 t_f
		// - its foot: the flash as it ignites, white-yellow, gone within 0.4
		//   s, and the fire at the surface it formed on while it burns hard
		//   there (the sea and the ground under it, the wreck beside it, lit
		//   from low down before it lifts off)
		double t = simt - fbT0, u = t / fbTf;
		// (flickering as its billows turn over)
		double b = u < 0.25 ? 0.5 + 0.5 * u / 0.25 : pow (std::max (0.0, (1.3 - u) / 1.05), 1.5);
		b *= 1.0 + 0.16 * sin (t * 27.0 + serial) * sin (t * 11.3) + 0.08 * sin (t * 47.0);
		double G = FireballRenderer::NightGain (scene->displayExposure);
		double heat = std::clamp (1.0 - (u - 0.25) / 1.05, 0.0, 1.0);
		double k = std::min (1.0, fbR / 10.0);
		double Ib = k * 14.0 * b;
		float col[3] = { 1.0f, (float)(0.42 + 0.2 * heat), (float)(0.1 + 0.2 * heat) };
		double range = 15.0 * std::max (fbR, 2.0);
		VECTOR3 up = length (fbUp) > 0.5 ? fbUp : _V(0, 1, 0);
		double raise = fbVolume ? std::max (fbRaise, 0.0) * fbRNow : 0.0;
		if (Ib > 0.01) add (fbPos + up * raise, (float)(Ib * G), col, range, 0.5 * fbRNow, range);
		double If = t < 0.4 ? k * 50.0 * exp (-14.0 * t) : 0.0;
		double Ig = fbGround > -1e8 && fbGround > -2.0 * fbR ? k * 8.0 * b * std::max (0.0, 1.0 - u / 0.6) : 0.0;
		if (If + Ig > 0.01) {
			double w = If / (If + Ig);
			float cf[3] = { 1.0f, (float)(0.5 + 0.35 * w), (float)(0.15 + 0.45 * w) };
			// (at the surface below its centre; before the ground is known: where it ignited)
			VECTOR3 foot = fbGround > -1e8 ? fbPos + up * (fbGround + 0.1 * fbRNow) : fbFlashPos;
			add (foot, (float)((If + Ig) * G), cf, range, 0.35 * fbRNow, 0.0);
		}
	} else if (fbTf <= 0.0 && flashR > 0.0 && simt - flashT >= 0.0 && simt - flashT < 1.5) {
		// (out of the air: a dozen times the sun's light up close as it
		// flashes, falling as its core cools - fireball.frag: (1 + t / 0.08)
		// ^-1.2 in temperature - a third by the second frame, gone within a
		// fifth of a second)
		// (phase 4: half of it - the cloud carries the look; at 12 the station was lit out white)
		// (gone below 2 % of its peak, by 0.22 s: down to 0.01 it lived 0.6 s,
		// its shadow rays over the lit ground of the Moon 5-11 ms at 1440p)
		double f = pow (1.0 + (simt - flashT) / 0.08, -3.0);
		float I = (float)(std::min (1.0, flashR / 10.0) * 6.0 * f);
		if (f > 0.02 && I > 0.01f) add (gpos, (float)(I * FireballRenderer::NightGain (scene->displayExposure)), fireCol, 10.0 * std::max (flashR, 2.0), 0.0, 0.0);
	}
	float I = 0.0f;
	double range = 0.0;
	if (simt - hitFlashT < 0.3) { // (a fast blow's flash)
		float b = (float)(hitFlashI * 4.0 * exp (-15.0 * (simt - hitFlashT)));
		if (b > I) I = b, range = 40.0;
	}
	if (burning) {
		// (near the flames about as bright as the sun: the smoke over burning
		// wreckage glows at night, in daylight it stays dark)
		float b = (float)(1.2 * flameF * (0.85 + 0.15 * sin (simt * 23.0) * sin (simt * 7.3)));
		if (b > I) I = b, range = 8.0 * std::max (size, 1.0);
	}
	// (held down in the dark as the fire is: at a night's exposure it lit the
	// smoke over it to a flat white. A point: with a size its rays, jittered
	// over it, were incoherent, the trace 3-5 ms more in a DG-V's crash)
	if (I > 0.01f) add (gpos, (float)(I * FireballRenderer::NightGain (scene->displayExposure)), fireCol, range, 0.0, 0.0);
}

void VDebris::CollectFireballs (FireballRenderer &fr)
{
	// its fireball in air, marched as a volume (VDebris::Fireball decided:
	// large enough on screen), until its soot ball has passed to the smoke
	// volume (END_U t_f). Its age by the simulation time: frozen while paused
	if (fbCloudW > 0.0 && fbVac && fbCloudR > 0.0) {
		// out of the air (or its share in thin air): its free cloud
		// (VACUUM_PLAN.md 3.3), expanding from where it burst (moving on with
		// the pieces), until it has thinned out
		double t = oapiGetSimTime () - fbT0;
		FreeCloud c = CloudOf (fbFuel * fbCloudW, fbCloudR, fbVacVs);
		if (t >= 0.0 && t <= c.TEnd ()) {
		FireballRenderer::Ball b;
		b.owner = id;
		b.vacuum = true;
		b.scale = c.S (t), b.sigma = c.Sigma (t);
		b.r = 2.6 * b.scale;
		b.R = 2.6 * c.SEnd ();
		double tau = fbCloudTau, fall = tau < 1e20 ? tau * (1.0 - exp (-t / tau)) : t;
		b.centre = scene->ViewPos (fbCloudPos + fbCloudAir * t + (fbCloudVel - fbCloudAir) * fall); // (slowed to the air's velocity: fbCloudTau)
		// (z up: on the ground, the ground below its centre - its sheet;
		// it moves on with the pieces, the ground stays: at rest on it, about)
		b.up = scene->ViewDir (fbUp);
		b.axis = scene->ViewDir (crossp (fbUp, fabs (fbUp.x) < 0.9 ? _V(1, 0, 0) : _V(0, 1, 0)));
		b.ground = fbCloudGround > -1e8 ? fbCloudGround - dotp (fbCloudVel - fbCloudAir, fbUp) * t : -1e9; // (the ground's velocity where it burst: fbCloudPos is that point then, not now)
		b.t = t, b.tf = c.TEnd ();
		b.seed = serial * 2654435761u;
		fr.Add (b);
		}
	}
	if (scene->Fires ()) scene->Fires ()->blasts.CollectFireballs (scene, fr), scene->Fires ()->CollectColumns (scene, fr);
	if (fbTf <= 0.0) return;
	if (!fbVolume && fbVolFade <= 0.0) return; // (or fading out to sprites)
	double t = oapiGetSimTime () - fbT0;
	if (t < 0.0 || t > SootEndU () * fbTf || fbRNow <= 0.0) return;
	FireballRenderer::Ball b;
	b.owner = id;
	b.fade = fbVolFade;
	// (formed on the ground or the sea: a ball resting on it, not a dome cut
	// by it - its centre raised to 0.7 r above where it formed, rising on
	// from there)
	double raise = std::max (fbRaise, 0.0) * fbRNow;
	b.centre = scene->ViewPos (fbPos + fbUp * raise);
	b.up = scene->ViewDir (fbUp);
	b.axis = scene->ViewDir (length (fbDir) > 0.5 ? fbDir : fbUp);
	b.r = fbRNow, b.R = fbR;
	b.t = t, b.tf = fbTf;
	b.end = SootEndU ();
	b.elong = fbEl, b.lift = fbLift, b.roll = fbRoll, b.g = fbG;
	b.ext = 1.0 / pow (fbThin, 1.5); // (thin air: spread wider, thinner - VACUUM_PLAN V5)
	b.blend = fbConf; // (and its share of the burst: the rest a free cloud)
	b.lean = scene->ViewDir (fbLean); // (phase 4b meant to pass it and did not: no lean was drawn - phase 4c)
	b.ground = fbGround > -1e8 ? fbGround - raise : -1e9, b.loose = fbGround <= -1e8;
	b.seed = serial * 2654435761u;
	if (scene->Fires ()) {
		VECTOR3 at;
		b.below = scene->Fires ()->Below (fbPos, 6.0 * fbR, at, b.belowR);
		if (b.below > 0.0) b.belowPos = scene->ViewPos (at);
	}
	fr.Add (b);
}

void VDebris::CollectHeat (PlumeRenderer &pr)
{
	// the heat shimmer of its fireball (PLAN.md section 3): the hot air at
	// the ball's surface, by its temperature (the model's, not its drawn
	// brightness: the march's knee holds that), a column of hot air rising
	// 1.5 R above it, and for its first 0.3 s the thin shell of air its
	// front pushed out (a refraction ring); on past its flames while its
	// soot ball is hot (to 2.5 t_f; the site fire's own heat: CrashFires)
	if (fbTf <= 0.0) return;
	double t = oapiGetSimTime () - fbT0;
	if (t < 0.0 || t > 2.5 * fbTf || fbRNow <= 0.0) return;
	double u = t / fbTf, Th, Ts;
	FireballRenderer::ModelTemps (u, Th, Ts);
	PlumeRenderer::HeatSource h;
	VECTOR3 up = length (fbUp) > 0.5 ? fbUp : _V(0, 1, 0);
	double raise = fbVolume ? std::max (fbRaise, 0.0) * fbRNow : 0.0;
	h.pos = scene->ViewPos (fbPos + up * raise);
	h.up = scene->ViewDir (up);
	h.r = 1.1 * fbRNow;
	h.heat = std::clamp ((Th - 1100.0) / 1100.0, 0.0, 1.0) * std::min (1.0, fbR / 5.0) * fbAirRho; // (the air's refraction: none to see in thin air - VACUUM_PLAN V5)
	h.column = 1.5 * fbR;
	h.columnHeat = h.heat * (1.0 - exp (-t / 0.3));
	if (t < 0.3) {
		h.ring = 1.15 * fbRNow + 60.0 * t;
		h.ringW = 0.08 * fbR;
		h.ringA = 1.5 * (1.0 - t / 0.3);
	}
	h.drift = 10.0 * t / fbRNow;
	pr.AddHeat (h);
}

void VDebris::DrawParticles ()
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys) return;
	double simt = oapiGetSimTime ();
	for (const Ring *r : { &drift, &column, &fbSmoke, &smoke, &quench, &fbSteam, &dust, &fbSkirt, &frags, &fire, &fbFire, &fbCore, &fbFlashR, &sparks, &embers, &pwake, &ablate })
		if (r->sys == sys && simt - r->lastEmit < 1.5 * r->life + 0.1)
			sys->Draw (*r, r->tex, r->emissive, scene->FrameSet ()); // (if not released while idle)
	water.Draw (scene);
}

void VDebris::Render (RenderPass pass)
{
	if (!mesh || hidden) return;
	Mat4 mv = scene->ModelView (gpos, grot);
	scene->Sunlight (gpos);
	if (pass == RenderPass::Depth) SetMotion ();
	// hot (burned off, burning): glowing, most on its windward side; a
	// burning piece's hull glows where its flames are (phase 5: the side
	// they stream off, flickering with them), whatever its temperature
	float glow = (float)std::clamp ((info.temp - 900.0) / 700.0, 0.0, 1.0);
	// (reentering: its windward side heated by the flow - as a vessel's sheath)
	bool sheathed = sheathLevel > glow && flameF <= 0.0;
	glow = std::max (glow, sheathLevel);
	if (flameF > 0.0) {
		double simt = oapiGetSimTime ();
		double flick = 0.8 + 0.2 * sin (simt * 19.0 + info.serial) * sin (simt * 5.7);
		glow = std::max (glow, (float)(0.6 * flameF * flick));
	}
	if (glow > 0.0f) {
		// (the side the flames stream off: aft of a flying piece, the top of
		// one at rest - the emission's direction reversed)
		VECTOR3 d = length (flameDir) > 0.5 ? -flameDir : _V(0, 1, 0);
		if (flameF <= 0.0) {
			VECTOR3 v;
			oapiGetGlobalVel (hObj, &v);
			d = length (v) > 1.0 ? unit (v) : _V(0, 1, 0);
		}
		if (sheathed && length (sheathDir) > 0.5) d = sheathDir;
		else if (!sheathed) {
			// (at night's exposure held down as the fire is, and to a dull red:
			// its plates were flat white boxes)
			double D = scene->displayExposure, dark = std::clamp (std::log2 (std::max (D, 1.0)) / 14.0, 0.0, 1.0);
			glow *= (float)std::sqrt (FireballRenderer::NightGain (D) * (1.0 - 0.4 * dark));
		}
		scene->SetObjectHeat (scene->ViewDir (d), glow);
	}
	scene->DrawMesh (mesh.get(), mv, pass);
	if (walls) scene->DrawMesh (walls.get(), mv, pass);
	if (glow > 0.0f) scene->SetObjectHeat (_V(0, 0, 0), 0.0f);
}

void VDebris::RenderShadow (ShadowMap &sm)
{
	if (!mesh || hidden || length (gpos - sm.Centre()) > sm.Radius() + size) return;
	for (const VkMesh *m : { mesh.get(), walls.get() })
		if (m) sm.DrawMesh (m, Mat4::FromRotTrans (grot, gpos - sm.Centre()));
}

void VVessel::RenderShadow (ShadowMap &sm)
{
	if (length (gpos - sm.Centre()) > sm.Radius() + size) return;
	Mat4 model = Mat4::FromRotTrans (grot, gpos - sm.Centre());
	for (auto &rec : meshes)
		if (rec.mesh && (rec.visMode & MESHVIS_EXTERNAL)) {
			sm.DrawMesh (rec.mesh.get(), model * rec.xf, &rec.grpTransform, &rec.grpVisible);
			for (const MeshRec::Shell *sh : { &rec.walls, &rec.torn }) {
				if (!sh->mesh) continue;
				WallTransforms (rec, sh->group);
				sm.DrawMesh (sh->mesh.get(), model * rec.xf, &wallTf, &wallVis);
			}
		}
}

void VVessel::WallTransforms (const MeshRec &rec, const std::vector<uint32_t> &group)
{
	// the walls move with the groups they are cut in
	size_t n = group.size();
	wallTf.resize (n), wallPrevTf.resize (n), wallVis.resize (n);
	for (size_t i = 0; i < n; i++) {
		uint32_t g = group[i];
		wallTf[i] = g < rec.grpTransform.size() ? rec.grpTransform[g] : Mat4::Identity();
		wallPrevTf[i] = g < rec.prevGrpTransform.size() ? rec.prevGrpTransform[g] : wallTf[i];
		wallVis[i] = g < rec.grpVisible.size() ? rec.grpVisible[g] : 1;
	}
}

namespace {
	// beacons as light sources: half intensity at this many beacon radii
	constexpr double BEACON_LIGHT_REACH = 8.0;
	constexpr double BEACON_LIGHT_INTENSITY = 0.8;
	// interior lights seen from outside: intensity factor, range factor, and
	// the emission of the vessel's glass per unit of light
	constexpr double INTERIOR_SPILL = 0.5;
	constexpr double INTERIOR_SPILL_REACH = 4.0;
	constexpr float INTERIOR_GLASS_GLOW = 0.6f;
	constexpr double CABIN_GAS_LIGHT = 25.0; // the reentry plasma's light on its ship's cabin, by the gas's radiance (more than the little its windows let in, or a lit cabin shows none of it)
	// beacons at their real intensity (exposure plan M2) - navigation
	// lights about 40-100 cd, anti-collision strobes 400-2e4 cd at their
	// peak - and their light (BEACON_LIGHT_INTENSITY alone: about 1e6 cd)
	constexpr double BEACON_CANDELA = 500.0;
	constexpr double BEACON_LIGHT_SCALE = 2.5e-3; // (500 cd at about a metre)
	constexpr double JET_POOL = 0.12; // an attitude jet's flash by night: a white surface 1.5 m off is shown not much over this
	constexpr double BEACON_POOL = 0.65; // what it lights by night: a white surface beside it is shown not much over this
	// interior lights spilling through the windows: a lit cabin about 200 lx
	constexpr double INTERIOR_SPILL_SCALE = 3e-3;
	constexpr float STAR_GLOW = 2.0f;             // brightness of the glow around it
	constexpr double STAR_GLOW_SIZE = 6.0;        // glow radius [star radii]
	constexpr double STAR_GLOW_MIN_ANGLE = 0.02;  // minimum glow radius [rad]

	bool BeaconLit (const BEACONLIGHTSPEC *bs, double simt)
	{
		if (!bs->active || !bs->pos || !bs->col) return false;
		return bs->period <= 0.0 || fmod (simt + bs->tofs, bs->period) <= bs->duration;
	}

	// how bright a lit beacon is now: 1; a flash (a tenth of a second or so) comes and goes softly over its time
	double BeaconNow (const BEACONLIGHTSPEC *bs, double simt)
	{
		if (bs->period <= 0.0 || bs->duration > 0.35) return 1.0;
		return sin (PI * std::clamp (fmod (simt + bs->tofs, bs->period) / std::max (bs->duration, 1e-3), 0.0, 1.0));
	}

	// A lamp of a vessel (at pos, its frame) went with the part it was on: the
	// navigation lights of a ship broken up flew on in formation without it
	bool LampLost (const VESSEL *v, const VECTOR3 &pos)
	{
		if (!oapiGetVesselDamageVersion (v->GetHandle ())) return false;
		const int part = v->GetPartAt (pos);
		PARTINFO pi;
		return part >= 0 && v->GetPartInfo ((DWORD)part, &pi) && (pi.flags & PART_HIDDEN);
	}
}

double VVessel::LightExit (const LightEmitter *le)
{
	auto it = lightExit.find (le);
	if (it != lightExit.end()) return it->second;
	VECTOR3 p = le->GetPosition(), d = le->GetDirection();
	double exit = 0.0;
	for (auto &rec : meshes)
		if (rec.mesh && (rec.visMode & MESHVIS_EXTERNAL))
			exit = std::max (exit, rec.mesh->RayExit (rec.xfInv.TransformPoint (p), rec.xfInv.TransformPoint (d) - rec.xfInv.TransformPoint (_V(0, 0, 0)), 2.0 * size));
	if (exit > 0.0) exit += 0.05;
	lightExit[le] = exit;
	return exit;
}

void VVessel::CollectLights (std::vector<LightSource> &lights)
{
	float (&glow)[3] = glassGlow[scene->InView ()];
	glow[0] = glow[1] = glow[2] = 0.0f;
	bool internal = scene->CockpitOf (hObj);
	VECTOR3 cam = scene->CameraPos();
	bool cabin = false;
	if (internal)
		for (const MeshRec &rec : meshes) cabin = cabin || (rec.mesh && rec.mesh->IsCabin ());
	for (DWORD i = 0; i < vessel->LightEmitterCount(); i++) {
		const LightEmitter *le = vessel->GetLightEmitter (i);
		if (!le || !le->IsActive() || LampLost (vessel, le->GetPosition ())) continue;
		int vis = le->GetVisibility();
		// Interior lights seen from outside spill through the windows: a weaker
		// light reaching further, and a glow of the vessel's glass.
		bool spill = !internal && !(vis & LightEmitter::VIS_EXTERNAL);
		if (internal && !(vis & LightEmitter::VIS_COCKPIT)) continue;
		double in = le->GetIntensity();
		// (a lamp a ship has for its engines' light, by their thrust: with the flames)
		if (le->GetType () == LightEmitter::LT_POINT && (vis & LightEmitter::VIS_EXTERNAL) && le->GetIntensityRef ()) in *= flameShown;
		if (in <= 0.0) continue;
		static const bool noSpill = getenv ("ORBITER_VK_SPILL") && !atoi (getenv ("ORBITER_VK_SPILL")); // (ORBITER_VK_SPILL=0: no light out of its rooms, for tests)
		if (spill && noSpill) continue;
		if (spill) in *= INTERIOR_SPILL * INTERIOR_SPILL_SCALE;
		const double shed = in; // (not held: the same from the main view and the probe, which both set the glow)
		// (a cabin seen through its windows: its lamps held as its walls, a metre
		// away and 0.3 bright, would be shown - DeltaGlider V's light the cockpit
		// and the outside; engines' lights and floodlights the outside only)
		if (!internal && (spill || ((vis & LightEmitter::VIS_COCKPIT) && le->GetType () == LightEmitter::LT_POINT))) {
			const COLOUR4 &c = le->GetDiffuseColour ();
			in *= scene->Held (0.3 * in * std::max ({c.r, c.g, c.b}), Scene::HELD_ROOM);
		}
		else if (internal && le->IsEnclosed () && le->GetType () == LightEmitter::LT_SPOT) {
			// (area lights, bay lamps: not in the cockpit's reflections. The probe has no ship in it, so they lit the
			// ground through the hull, and the cabin's metal and panes mirrored that. A photograph has them all)
			if (scene->InProbe () && !scene->InView ()) continue;
			// (the ground a ship's own area lights light, seen from its cockpit, which is exposed for the cabin and
			// the night: held a little under white where it comes into view over the sill - 10 m away, lit from
			// 2.3 m up, 0.3 bright. The bay's lamps stay as they are)
			if (le->IsGroundLight ()) {
				const COLOUR4 &c = le->GetDiffuseColour ();
				in *= scene->Held (0.3 * 2.3 / 1000.0 * in * std::max ({c.r, c.g, c.b}), 0.9);
			}
		}
		const bool inCabin = cabin && vis == LightEmitter::VIS_COCKPIT; // (a lamp of a cabin seen from inside)
		if (inCabin) in *= scene->CockpitGain ();
		else if (internal && !cabin && vis == LightEmitter::VIS_COCKPIT) in *= std::min (0.02 * scene->CockpitGain (), 1.0); // (an older ship's, made for daylight: as bright as sunlight half a metre from it)
		LightSource l{};
		l.owner = id;
		l.cabin = inCabin;
		if (!inCabin && (spill || le->IsEnclosed ())) l.room = (uint64_t)id << 16 | (i + 1);
		l.pos = gpos + mul (grot, le->GetPosition());
		if (le->GetType() == LightEmitter::LT_POINT) {
			const PointLight *pl = (const PointLight*)le;
			l.range = pl->GetRange();
			for (int k = 0; k < 3; k++) l.att[k] = pl->GetAttenuation()[k];
		} else if (le->GetType() == LightEmitter::LT_SPOT) {
			const SpotLight *sl = (const SpotLight*)le;
			l.range = sl->GetRange();
			for (int k = 0; k < 3; k++) l.att[k] = sl->GetAttenuation()[k];
			l.spot = true;
			l.dir = mul (grot, le->GetDirection());
			l.umbra = sl->GetUmbra();
			l.penumbra = sl->GetPenumbra();
			l.shadowOfs = LightExit (le);
		} else {
			continue;
		}
		if (spill) {
			l.range *= INTERIOR_SPILL_REACH;
			l.att[1] /= INTERIOR_SPILL_REACH;
			l.att[2] /= INTERIOR_SPILL_REACH * INTERIOR_SPILL_REACH;
		}
		if (length (l.pos - cam) > l.range + 10e3) continue; // nothing in view can be lit
		const COLOUR4 &c = le->GetDiffuseColour();
		l.col[0] = (float)(c.r * in), l.col[1] = (float)(c.g * in), l.col[2] = (float)(c.b * in);
		if (spill)
			for (int k = 0; k < 3; k++) glow[k] += (float)((&c.r)[k] * shed) * INTERIOR_GLASS_GLOW;
		lights.push_back (l);
	}

	// engine plumes light their surroundings: an extended source of radiance
	// L and side area A gives an irradiance of L A / (pi d^2) farther away
	// (L in units of a sunlit white surface's radiance, E_sun / pi; the
	// irradiance in units of E_sun), up to L right beside it (the light's
	// attenuation is capped at 1: a surface facing a half space of radiance
	// L receives pi times its radiance in physical units, L E_sun here).
	// Three points along the flame share its area, each a sphere of the jet's
	// radius there (lights.glsl: surfaces beside the flame, at grazing
	// angles, lit); with many plumes, the brightest plumes' only (one point
	// at the flame's middle for the others: MAX_LIGHTS)
	const bool engineLight = vkc::Gfx ().engineLight;
	if (engineLight && !plumeLights.empty ()) {
		std::vector<size_t> order (plumeLights.size ());
		for (size_t i = 0; i < order.size (); i++) order[i] = i;
		auto power = [](const PlumeLight &pl) { return pl.area * std::max (pl.col[0], std::max (pl.col[1], pl.col[2])); };
		std::sort (order.begin (), order.end (), [&](size_t a, size_t b) { return power (plumeLights[a]) > power (plumeLights[b]); });
		const size_t POINTS = 15; // (the Shuttle's five engines)
		size_t extended = order.size () * 3 <= POINTS ? order.size () : order.size () < POINTS ? (POINTS - order.size ()) / 2 : 0;
		for (size_t r = 0; r < order.size (); r++) {
			PlumeLight pl = plumeLights[order[r]];
			// (an attitude jet's flash by night: a puff's soft glow on the hull about it. By its strength - a metre and
			// a half off thousands of times what the night is exposed for - it bleached the whole ship amber at each
			// firing, and the exposure shut by three stops for it)
			double soft = 0.0;
			if (pl.jet && !scene->InProbe ()) {
				const double at = pl.area * std::max ({ pl.col[0], pl.col[1], pl.col[2] }) / (PI * 1.5 * 1.5);
				const float h = (float)(1.0 + scene->balanced * (scene->Held (at, JET_POOL) - 1.0));
				for (float &c : pl.col) c *= h;
				soft = 1.0 - h;
			}
			float peak = std::max (pl.col[0], std::max (pl.col[1], pl.col[2]));
			if (peak <= 0.0f || pl.area <= 0.0) continue;
			int np = r < extended ? 3 : 1;
			double area = pl.area / np;
			// (down to 2e-5 of sunlight, about 8 full moons: at night a launch's
			// flames light the ground for kilometres)
			double reach = sqrt (pl.area * peak / (PI * 2e-5));
			for (int k = 0; k < np; k++) {
				int pt = np == 3 ? k : 1;
				LightSource l{};
				l.owner = id;
				l.pos = pl.pos[pt];
				l.range = std::min (reach, 25e3);
				l.sortRange = reach; // (the brightest first: they get the shadowed slots)
				l.radius = pl.radius[pt];
				// (kept while the camera is far beyond the light's reach: the
				// flame lights its own smoke, which is seen from afar; without
				// it the smoke at the flame's end was dark at night and hid the
				// flame from 60 km away. Farther than this the flame is a point)
				if (length (l.pos - cam) > l.range + 150e3) continue;
				l.att[0] = pl.jet ? soft * PI / area : 0.0, l.att[1] = 0.0, l.att[2] = PI / area; // (by night no brighter near a jet than a metre off)
				for (int c = 0; c < 3; c++) l.col[c] = pl.col[c];
				l.smoke = pl.smoke;
				l.flame = true, l.jet = pl.jet, l.lit = pl.lit;
				lights.push_back (l);
			}
			// (the smoke at the flame's end, for the brightest: a point lighting
			// the smoke only - its light on surfaces a hundredth, its share of it
			// for the smoke a hundred times (Scene.cpp: col.w) - the whole flame
			// as seen from the smoke beyond it: its side's area as drawn (the
			// hot part's third fell off within metres))
			if (np == 3 && pl.endSmoke > 0.0f && length (pl.endPos - cam) < std::min (reach, 25e3) + 150e3) {
				const float HULL = 0.01f;
				LightSource l{};
				l.owner = id;
				l.pos = pl.endPos;
				l.range = std::min (reach, 25e3);
				l.sortRange = 0.0; // (no shadowed slot)
				l.radius = pl.endRadius;
				// (near it at most a twelfth of the light: the smoke there
				// dimmer than the flame as drawn - by the smoke share's gain
				// (SmokeShare: 5) it outshone it, the puffs beyond the flame
				// glowing balls)
				l.att[0] = 12.0, l.att[1] = 0.0, l.att[2] = PI / std::max (pl.endArea, area);
				for (int c = 0; c < 3; c++) l.col[c] = pl.col[c] * HULL;
				l.smoke = pl.endSmoke / HULL;
				l.flame = true, l.jet = pl.jet, l.lit = pl.lit;
				lights.push_back (l);
			}
		}
	}

	// the reentry plasma's gas, around the windward hull and streaming off
	// it, lights the vessel and what is near it (seen at night, orange):
	// an extended source as the plumes, the windward side's area, its mean
	// radiance
	SheathState sh;
	if (engineLight && reentryLegacy != 1 && Sheath (sh) && !Carried (vessel)) {
		float rgb[3];
		SheathState::GasColour (sh.glow, rgb);
		float L = sh.Radiance ();
		float peak = L * std::max (rgb[0], std::max (rgb[1], rgb[2]));
		double area = PI * size * size;
		LightSource l{};
		l.owner = id;
		l.pos = gpos + sh.dirGlobal * (0.8 * size);
		l.range = std::min (sqrt (area * peak / 0.002), 5000.0);
		if (peak > 0.0f && length (l.pos - cam) < l.range + 10e3) {
			l.att[0] = 0.0, l.att[1] = 0.0, l.att[2] = PI / area;
			// (not all of it reaches the hull: the layer glows mostly outwards)
			// (at night held as the gas itself is, less: the hull is seen by it)
			const double held = std::min (1.0, 3.5 * SheathState::Hold (scene->displayExposure, sh.glow));
			for (int k = 0; k < 3; k++) l.col[k] = (float)(0.4 * PI * L * held * rgb[k]);
			lights.push_back (l);
			// (and the sheets streaming off its outline: from behind and around
			// it, the leeward side washed with their light)
			l.pos = gpos - sh.dirGlobal * (1.2 * size);
			l.range *= 0.8;
			for (int k = 0; k < 3; k++) l.col[k] *= 0.6f;
			lights.push_back (l);
		}
		// (its own cabin, through the windows: the gas past them, brightest where it comes from; flickering a little)
		if (cabin && !scene->InProbe () && !scene->InView () && scene->RaysInCabin ()) {
			LightSource w{};
			w.owner = id, w.cabin = w.window = true;
			w.pos = cam, w.range = 1e6;
			w.dir = sh.dirGlobal;
			w.att[0] = 1.0;
			const double shown = CABIN_GAS_LIGHT * L * SheathState::Hold (scene->displayExposure, sh.glow) * sh.Buffet (0.07);
			for (int k = 0; k < 3; k++) w.col[k] = (float)(shown * rgb[k]);
			lights.push_back (w);
		}
	}

	// lit beacons also illuminate their surroundings (mainly the vessel itself)
	double simt = oapiGetSimTime ();
	for (DWORD i = 0; ; i++) {
		const BEACONLIGHTSPEC *bs = vessel->GetBeacon (i);
		if (!bs) break;
		if (!BeaconLit (bs, simt) || LampLost (vessel, *bs->pos)) continue;
		LightSource l{};
		l.owner = id;
		l.pos = gpos + mul (grot, *bs->pos);
		// (a small pool in its colour about it: by the exposure of a night hundreds of times white, a navigation light
		// had flooded the wing with pale green, a strobe all of it with white)
		double in = BEACON_LIGHT_INTENSITY * BEACON_LIGHT_SCALE * BeaconNow (bs, simt);
		const double top = std::max ({ bs->col->x, bs->col->y, bs->col->z, 1e-9 });
		const double held = scene->InProbe () ? 1.0 : 1.0 + scene->balanced * (scene->Held (in * top, BEACON_POOL) - 1.0), night = 1.0 - held;
		double reach = BEACON_LIGHT_REACH * bs->size * (1.0 - 0.6 * night); // distance of half intensity
		l.range = 4.0 * reach;
		if (length (l.pos - cam) > l.range + 2e3) continue;
		l.att[0] = 1.0, l.att[1] = 0.0, l.att[2] = 1.0 / (reach * reach);
		for (int k = 0; k < 3; k++) l.col[k] = (float)(top * std::pow ((&bs->col->x)[k] / top, 1.0 + 1.5 * night) * in * held); // (its red and green pale ones: deeper by night)
		lights.push_back (l);
	}
}

namespace {
	// ray (global frame) against meshes in a frame at pos, rot
	template <class Meshes, class Ofs>
	bool MeshesRayHit (const Meshes &meshes, Ofs ofs, const VECTOR3 &pos, const MATRIX3 &rot,
		const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n)
	{
		VECTOR3 lo = tmul (rot, o - pos), ld = tmul (rot, d);
		bool found = false;
		t = maxDist;
		for (auto &m : meshes) {
			const VkMesh *mesh = nullptr;
			Mat4 mx = Mat4::Identity (); // [parts] the mesh's placement (offset, rotation, scale)
			if (!ofs (m, mesh, mx) || !mesh) continue;
			double tm;
			VECTOR3 nm;
			Mat4 mi = mx.AffineInverse ();
			VECTOR3 o0 = mi.TransformPoint (_V(0, 0, 0));
			// (in the mesh's frame; the direction not normalised, so the ray's parameter is the same)
			if (mesh->RayHit (mi.TransformPoint (lo), mi.TransformPoint (ld) - o0, t, tm, nm)) {
				// (the normal back: by the inverse transpose)
				VECTOR3 nv = _V(mi.m[0]*nm.x + mi.m[1]*nm.y + mi.m[2]*nm.z, mi.m[4]*nm.x + mi.m[5]*nm.y + mi.m[6]*nm.z, mi.m[8]*nm.x + mi.m[9]*nm.y + mi.m[10]*nm.z);
				t = tm, n = mul (rot, length (nv) > 0.0 ? unit (nv) : nm), found = true;
			}
		}
		return found;
	}
}

double VVessel::Reach () const
{
	double r = 0.0;
	for (const MeshRec &rec : meshes) {
		if (!rec.mesh || rec.visMode == MESHVIS_NEVER) continue;
		for (uint32_t g = 0; g < rec.mesh->nGroup (); g++) {
			if (g < rec.grpVisible.size() && !rec.grpVisible[g]) continue;
			r = std::max (r, rec.mesh->GroupReach (g, g < rec.grpTransform.size() ? rec.xf * rec.grpTransform[g] : rec.xf));
		}
	}
	return r;
}

bool VVessel::HidesFromCockpit (const VECTOR3 &o, const VECTOR3 &d) const
{
	const VECTOR3 lo = tmul (grot, o - gpos), lf = lo + tmul (grot, d);
	const VCHUDSPEC *hs = nullptr;
	const bool hud = scene->Client ()->GetVCHUDSurface (&hs) && hs;
	for (size_t m = 0; m < meshes.size(); m++) {
		const MeshRec &rec = meshes[m];
		if (!rec.mesh || !(rec.visMode & (MESHVIS_VC | MESHVIS_COCKPIT | MESHVIS_EXTPASS))) continue;
		for (uint32_t g = 0; g < rec.mesh->nGroup (); g++) {
			const VkMesh::Group &grp = rec.mesh->GetGroup (g);
			if (!grp.nIndex || grp.transparent || grp.alphaTest > 0.0f || (grp.usrFlag & (VkMesh::GRP_HIDDEN | VkMesh::GRP_ADDITIVE | VkMesh::GRP_OUTSIDE))) continue;
			if (g < rec.grpVisible.size() && !rec.grpVisible[g]) continue;
			if (hud && hs->nmesh == m && hs->ngroup == g) continue;
			const Mat4 mi = (g < rec.grpTransform.size() ? rec.xf * rec.grpTransform[g] : rec.xf).AffineInverse ();
			const VECTOR3 a = mi.TransformPoint (lo);
			if (rec.mesh->GroupBlocks (g, a, mi.TransformPoint (lf) - a)) return true;
		}
	}
	return false;
}

bool VVessel::RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n)
{
	// (bounding sphere first; animations are not followed)
	VECTOR3 c = gpos - o;
	double along = std::clamp (dotp (c, d), 0.0, maxDist);
	if (length (c - d * along) > size) return false;
	return MeshesRayHit (meshes, [](const MeshRec &r, const VkMesh *&m, Mat4 &xf) {
		if (!(r.visMode & MESHVIS_EXTERNAL)) return false;
		m = r.mesh.get(), xf = r.xf;
		return true;
	}, gpos, grot, o, d, maxDist, t, n);
}

// the share of a flame's light its smoke takes: the flame drawn over its
// light's radiance (PlumeClass::lightRadiance, physical: a solid motor's
// flame some 300 times a sunlit surface, drawn some 5 times). Lit by the
// light's whole radiance, the faintest smoke beside the flame outshone the
// flame (60 times) and, at night with the exposure set by the flame, the
// column below it was white for 200 m, the flame lost in it; photographs
// show the flame, the smoke by it dimmer, its far side dark. (Five times
// the drawn share had been clamped to the whole light for a solid motor:
// the night launch's smoke outshone its flame and set the exposure at
// EV100 18, the pad and sky black, where photographs are taken at 10-12.
// A twentieth of it (exposure plan G4): the flame dominant, the smoke by it
// glowing and darker away from it, the towers seen, EV100 14.4.
// ORBITER_VK_SMOKE_GAIN for tests)
static float SmokeShare (const PlumeInfo &info)
{
	static const double GAIN = getenv ("ORBITER_VK_SMOKE_GAIN") ? atof (getenv ("ORBITER_VK_SMOKE_GAIN")) : 0.05;
	auto lum = [](const float *v) { return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]; };
	double l = lum (info.lightCol);
	return l > 0.0 ? (float)std::clamp (GAIN * lum (info.radiance) / l, 0.0, 1.0) : 1.0f;
}

static double PlumeSquare (double x) { return x * x; }

void VVessel::CollectPlumes (PlumeRenderer &pr)
{
	EmitWake (oapiGetPause () ? 0.0 : oapiGetSimStep ());
	contrailBand = -1;
	DWORD n = vessel->GetExhaustCount ();
	plumeExhaust.assign (n, 0);
	plumeLights.clear ();
	plumePoints.clear ();
	flameShown = 1.0f;
	if (!pr.enabled) return;
	VECTOR3 as;
	vessel->GetAirspeedVector (FRAME_LOCAL, as);
	VECTOR3 wind = scene->ViewDir (mul (grot, -as)); // the air past the vessel
	double pa = vessel->GetAtmPressure (), rho = vessel->GetAtmDensity ();
	// (testing: ORBITER_VK_THRUST_VACUUM=1 keeps the vacuum thrust, the state
	// before E3; ORBITER_VK_THRUST_LOG=1 logs the thrust of the lit exhausts,
	// every 2 s per vessel)
	static const bool thrustVacuum = getenv ("ORBITER_VK_THRUST_VACUUM") && atoi (getenv ("ORBITER_VK_THRUST_VACUUM"));
	static const bool thrustLog = getenv ("ORBITER_VK_THRUST_LOG") && atoi (getenv ("ORBITER_VK_THRUST_LOG"));
	static std::map<uint32_t, double> thrustLogT;
	bool logNow = false;
	if (thrustLog) {
		double simt = oapiGetSimTime ();
		auto it = thrustLogT.find (id);
		if (it == thrustLogT.end () || simt - it->second >= 2.0 || simt < it->second) thrustLogT[id] = simt, logNow = true;
	}
	float sun = (float)scene->Sunlight (gpos);
	double dt = oapiGetPause () ? 0.0 : oapiGetSimStep ();
	static std::mt19937 rng (54321);
	std::uniform_real_distribution<double> uni (0.0, 1.0);
	for (DWORD i = 0; i < n; i++) {
		EXHAUSTSPEC es;
		if (!vessel->GetExhaustSpec (i, &es) || !es.lpos || !es.ldir) continue;
		PlumeOverride o = pr.config.Get (vessel, i);
		PlumeType type = o.type >= 0 ? (PlumeType)o.type : PlumeConfig::Infer (vessel, es.th);
		if (type == PlumeType::Texture) continue; // (the add-on's flame texture)
		plumeExhaust[i] = 1;
		double lvl = vessel->GetExhaustLevel (i);
		// an attitude jet: lit in a flash (a valve opening on gas under
		// pressure), gone within a tenth of a second after it is cut - an
		// autopilot's pulses of a frame or two are seen as short jets, not as
		// a flicker
		const bool jet = type == PlumeType::RCS || type == PlumeType::ColdGas;
		float flash = 1.0f;
		if (jet) {
			if (i >= jets.size ()) jets.resize (n);
			JetState &j = jets[i];
			const double FADE = 0.045, FLASH = 0.05; // [s]
			j.on = lvl > 0.0 ? j.on + dt : 0.0;
			j.level = std::max (std::min (lvl, 1.0), j.level * exp (-dt / FADE));
			if (j.level < 0.02) j.level = 0.0;
			if (lvl > 0.0) flash = (float)(1.0 + 1.2 * exp (-std::max (j.on - dt, 0.0) / FLASH));
			lvl = j.level;
		}
		// (an engine's flame comes to its light over a third of a second, as the exposure has closed for it)
		if (flameLit.size () < n) flameLit.resize (n, 0.0);
		const double sinceLit = flameLit[i];
		flameLit[i] = lvl <= 0.0 ? 0.0 : !flameSeen ? 1.0 : sinceLit + std::min (dt, vkc::FrameDt (oapiGetSysStep ()));
		if (lvl <= 0.0) continue;
		const float shown = jet || type == PlumeType::ColdGas ? 1.0f : (float)exposure::PlumeLit (flameLit[i]);
		flameShown = std::min (flameShown, shown);
		VECTOR3 gd = mul (grot, *es.ldir);
		PlumeDraw pd{};
		VECTOR3 gn = gpos + mul (grot, *es.lpos) - gd * es.lofs;
		pd.pos = scene->ViewPos (gn);
		// (in the frame of the planet's surface: the global frame moves with
		// the planets, a kilometre a frame)
		if (OBJHANDLE sref = vessel->GetSurfaceRef ()) oapiGlobalToLocal (sref, &gn, &pd.gpos), pd.gposSet = true;
		pd.cockpit = jet && scene->CockpitOf (hObj);
		pd.dir = scene->ViewDir (-gd);
		// (the vessel's axis most across the thruster's, picked in its own
		// frame: fixed for the thruster)
		pd.ref = scene->ViewDir (mul (grot, std::fabs (unit (*es.ldir).y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0)));
		pd.wind = wind;
		pd.exitRadius = 0.5 * es.wsize * o.scale;
		pd.length = es.lsize * o.scale * o.length;
		// (an attitude jet's flame texture is short - 0.6 m on the Delta-glider -
		// where photographs of thrusters in space show a cone of several
		// metres: by its spec, the short ones the more, about 1.7 m)
		if (jet && o.length == 1.0f) pd.length *= 1.0 + 2.0 / (1.0 + PlumeSquare (es.lsize));
		pd.level = std::min (1.0, lvl);
		// the thrust: the vacuum rating (the class, 'unknown' when 0) and the
		// fraction the ambient pressure leaves of it, as the core applies it
		// (VESSEL::GetThrusterMax (th, p): Isp and thrust fall linearly with p)
		double th0 = es.th ? vessel->GetThrusterMax0 (es.th) : 0.0;
		double phys = th0 > 0.0 ? std::clamp (vessel->GetThrusterMax (es.th, pa) / th0, 0.0, 2.0) : 1.0;
		pd.thrust = th0;
		pd.exhaustSpeed = es.th ? vessel->GetThrusterIsp0 (es.th) : 0.0;
		pd.delivered = thrustVacuum ? 1.0 : phys;
		pd.ambientPressure = pa;
		pd.airDensity = rho;
		pd.type = type;
		pd.brightness = o.brightness * flash * shown;
		pd.flicker = (float)(1.0 - 0.5 * es.modulate * uni (rng));
		pd.sunlight = sun;
		pd.tint = es.tex ? (VkTexture*)es.tex : nullptr;
		pd.seed = id * 131u + i * 977u;
		if (logNow)
			oapiWriteLogV ("VulkanClient: thrust %s exh %u lvl %.3f F0 %.0f N delivered %.3f (physical %.3f) p %.0f Pa",
				vessel->GetName (), (unsigned)i, pd.level, th0, pd.delivered, phys, pa);
		PlumeInfo info{};
		if (pr.Add (pd, id, &info) >= 0) {
			EmitSmoke (i, (int)type, o, pd, info, dt);
			EmitDust (i, (int)type, pd, dt);
			AddPlumePoint (info, (int)type);
			// (a flame lights its surroundings; cold gas does not glow)
			if (type != PlumeType::ColdGas && !o.noLight) { // (or declared: "light": "none")
				// (the smoke leaving the flame's end lit by it from there: the
				// light points stop at its hot part (HOT_LENGTH), the smoke 100 m
				// on was dark - from afar a dull trail under the flame, and from
				// the ground below, looking up the trail, a dark cloud over it at
				// 40 km. Half of it in dense air: none there, the SRBs' column
				// under their 120 m flames was a dim haze beside the SSMEs' lit
				// steam; all of it, the pad's cloud white)
				double airP = pd.ambientPressure / 101325.0;
				const double END_DENSE = 0.5;
				// (faded in by the height of the flame's end above the ground, over
				// one flame length - where it would end with nothing in the way:
				// none while it reaches the pad, the same at any rate of climb.
				// Switched on as the jet's ray cast left the surface - reaching
				// past the flame, some 100 m below its end - the pad's cloud
				// jumped brighter in a step for each booster; by the end the
				// surface cuts it at, in steps as the rays met the deck or the
				// flame trench, some 5 m apart)
				double lit = 0.0;
				{
					double hEnd = info.length;
					if (OBJHANDLE ref = vessel->GetSurfaceRef ()) {
						VECTOR3 pp, gv;
						oapiGetGlobalPos (ref, &pp);
						vessel->GetGlobalPos (gv);
						VECTOR3 ge = scene->GlobalPos (info.endFree);
						// (the ground under the vessel: its radius there)
						double rGround = length (gv - pp) - vessel->GetAltitude (ALTMODE_GROUND);
						hEnd = length (ge - pp) - rGround;
					}
					double u = std::clamp (hEnd / std::max (info.length, 1.0), 0.0, 1.0);
					lit = u * u * (3.0 - 2.0 * u);
				}
				// (a flame with no smoke of its own - the Delta-glider's - landing
				// on the ground: lit by its splash there, by how hot the gas is
				// where it lands. Faded by the free end's height alone, the dust
				// under it on the pad was dark until the ship had climbed a
				// flame's length; the smoky ones keep their dark pad cloud)
				if (info.hit && o.Apply (PlumeConfig::Class (type)).smokeOpacity <= 0.0f)
					lit = std::max (lit, std::clamp (info.heat * info.coverage, 0.0, 1.0));
				float endSmoke = (float)(SmokeShare (info) * lit * (END_DENSE + (1.0 - END_DENSE) * (1.0 - std::clamp ((airP - 0.3) / 0.3, 0.0, 1.0))));
				PlumeLight pl{ { scene->GlobalPos (info.lightPos[0]), scene->GlobalPos (info.lightPos[1]), scene->GlobalPos (info.lightPos[2]) },
					{ info.lightRadius[0], info.lightRadius[1], info.lightRadius[2] }, { info.lightCol[0], info.lightCol[1], info.lightCol[2] }, info.lightArea, SmokeShare (info),
					scene->GlobalPos (info.end), info.endRadius, 2.0 * info.endRadius * info.length, endSmoke, jet, shown };
				plumeLights.push_back (pl);
			}
		}
		else {
			if (i < smoke.size()) smoke[i].havePrev = false;
			if (i < contrails.size()) contrails[i].Reset ();
		}
	}
	flameSeen = true;
}

// A flame far away, a few pixels across or less, is easily missed by the
// plume's march (half the resolution, a few steps through a thin volume):
// it also draws as a point of light, a soft sprite of a few pixels that
// carries the flame's light: its mean drawn radiance times its solid angle,
// spread over the sprite's pixels (the sprite's profile: a core and a wide
// skirt, about 0.14 of its square in area). It fades out as the volume
// resolves (3 to 10 pixels across), so that the sum stays the same. Drawn
// in the transparent pass, depth-tested: terrain and vessels hide it
void VVessel::AddPlumePoint (const PlumeInfo &info, int type)
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys || info.solid <= 0.0 || type == (int)PlumeType::ColdGas) return;
	const double POINT_HALF = 4.0, PROFILE_AREA = 0.14; // (half size of the sprite [px])
	double pxr = sys->PxPerRad ();
	double sizePx = std::sqrt (info.solid) * pxr;
	double w = 1.0 - std::clamp ((sizePx - 3.0) / 7.0, 0.0, 1.0);
	w = w * w * (3.0 - 2.0 * w);
	if (w <= 0.0) return;
	VECTOR3 vp = info.lightPos[1];
	if (vp.z <= 0.0) return;
	// (peak radiance: the energy over the sprite's area, in pixels)
	double gain = w * info.solid * pxr * pxr / (PROFILE_AREA * 4.0 * POINT_HALF * POINT_HALF);
	float r = (float)(info.radiance[0] * gain), g = (float)(info.radiance[1] * gain), b = (float)(info.radiance[2] * gain);
	float h = (float)(POINT_HALF * vp.z / pxr), x = (float)vp.x, y = (float)vp.y, z = (float)vp.z;
	PVtx q[4] = {
		{ x - h, y - h, z, 0.0f, 0.0f, r, g, b, 1 }, { x + h, y - h, z, 1.0f, 0.0f, r, g, b, 1 },
		{ x + h, y + h, z, 1.0f, 1.0f, r, g, b, 1 }, { x - h, y + h, z, 0.0f, 1.0f, r, g, b, 1 } };
	plumePoints.insert (plumePoints.end (), { q[0], q[1], q[2], q[0], q[2], q[3] });
}

void VVessel::EmitSmoke (DWORD idx, int type, const PlumeOverride &o, const PlumeDraw &pd, const PlumeInfo &info, double dt)
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys || !sys->enabled) return;
	if (idx >= smoke.size()) smoke.resize (idx + 1);
	SmokeRing &r = smoke[idx];
	const PlumeClass c = o.Apply (PlumeConfig::Class ((PlumeType)type)); // (the declared smoke: none, or its colour, opacity, life, trail)
	double air = pd.ambientPressure / 101325.0;
	double t = c.smokeAir1 > c.smokeAir0 ? std::clamp ((air - c.smokeAir0) / (c.smokeAir1 - c.smokeAir0), 0.0, 1.0) : (air > c.smokeAir0 ? 1.0 : 0.0);
	double fade = c.smokeOpacity * t * t * (3.0 - 2.0 * t) * pd.level;
	// the exhaust's water condensing in cold air: a contrail from where the
	// flame ends (Contrail.h: the temperature gate, the session's humidity)
	if (c.contrail > 0.0f && dt > 0.0 && pd.airDensity > 0.0 && vessel->GetAtmRef ()) {
		if (idx >= contrails.size()) contrails.resize (idx + 1);
		OBJHANDLE hp = vessel->GetAtmRef ();
		VECTOR3 csrc = scene->GlobalPos (info.end), cvel, cair;
		vessel->GetGlobalVel (cvel);
		vessel->GetAirspeedVector (FRAME_GLOBAL, cair);
		double cp;
		double cT = contrail::AirTemperature (hp, csrc, &cp);
		contrail::Gate g = contrail::Evaluate (cT, cp, vessel->GetAltitude (), true, contrail::SessionHumidity (hp));
		contrails[idx].tex = scene->FireballTexture (3);
		if (contrailBand < 0) contrailBand = (int)idx;
		contrails[idx].Emit (sys, csrc, cvel, cair, g, std::max (1.5 * info.endRadius, 2.0), c.contrail * pd.level, dt, contrailBand == (int)idx);
	} else if (idx < contrails.size()) contrails[idx].Reset ();
	// (attitude thrusters: no particles. A puff of 0.3 m sprites as they lit
	// drew as a handful of loose dots flying off; the jet itself flashes:
	// CollectPlumes, plume.glsl)
	if (fade < 0.01 || dt <= 0.0 || type == (int)PlumeType::RCS) { r.havePrev = false; return; }
	// the smoke leaves the end of the flame, or spreads from the surface the
	// jet meets
	bool atSurface = info.hit && info.coverage > 0.5;
	VECTOR3 src = scene->GlobalPos (atSurface ? info.hitPos : info.end);
	VECTOR3 flow = scene->GlobalDir (atSurface ? info.hitN : info.endDir);
	VECTOR3 vel;
	vessel->GetGlobalVel (vel);
	// (spreading from the surface the jet meets: at rest with the ground
	// there, not moving with the vessel - climbing away, its velocity threw
	// the pad's smoke up after it)
	VECTOR3 srcVel = vel;
	if (atSurface)
		if (OBJHANDLE hs = vessel->GetSurfaceRef ()) srcVel = GroundVelocity (hs, src);
	VECTOR3 as;
	vessel->GetAirspeedVector (FRAME_LOCAL, as);
	double D = sys->density, sizeScale = std::pow (D, -1.0 / 3.0);
	bool rcs = type == (int)PlumeType::RCS, cold = type == (int)PlumeType::ColdGas;
	// the smoke leaves the end of the flame with some of the jet's speed left,
	// relative to the air, and stops after about 1.5 flame lengths: it follows
	// the flame out of its end instead of the vessel's path
	const double CARRY = 1.5;
	bool jet = !atSurface && !rcs && !cold && c.smokeJet > 0.0f;
	// (a hydrogen engine's free jet: steam, nearly unseen in photographs of
	// launches beside the solid motors' column; where it meets the pad, a
	// cloud. At its full opacity the Shuttle's SSMEs' smoke, born beside the
	// SRB flames' bright part, was a lit streak outshining the SRBs' dark
	// column)
	if (jet && type == (int)PlumeType::Hydrolox) fade *= 0.12;
	double Lf = std::max (info.length, 1.0);
	// (as wide as the flame where it visibly ends: in thin air the flame's
	// bell is far wider than at sea level (its end radius 12 m to 27 m for
	// the Shuttle's SRBs up to 27 km), and the smoke leaving it with it -
	// the same smoke spread wider, its opacity across the trail down as the
	// width goes up. It grew by the square root only, its opacity down by
	// the square: a thin, faint trail behind a flared flame)
	// (Rref: about the jet's end radius at sea level, 6.5 exit radii (the
	// SRBs' 120 m flame); a smaller one, another class's flame, is taken as
	// it is)
	double Rref = 6.5 * pd.exitRadius;
	double Reff = info.endRadius;
	double thinAlt = atSurface || info.endRadius <= Rref ? 1.0 : Rref / info.endRadius;
	double size = 5.0 * Reff * sizeScale;
	double v0 = 40.0 * pd.level;
	// spacing of a third of the particle size along the trail
	double rate = std::clamp ((length (as) + v0) / (0.35 * std::max (size / sizeScale, 0.5)), 6.0, 250.0) * D;
	// (a jet's smoke: an eighth, over the stream's speed from the flame -
	// the jet's on top of the airspeed - each the thinner: the same smoke.
	// A third over the airspeed left two or three puffs a frame for a stream
	// moving 40 m a frame past the vessel (the SRBs at 30 km): a chain of
	// round puffs, each a frame's step on in the next)
	double jetThin = 1.0;
	if (jet) {
		double r1 = std::clamp ((length (as) + c.smokeJet * pd.level) / (0.12 * std::max (size / sizeScale, 0.5)), 6.0, 1000.0) * D;
		jetThin = rate / r1, rate = r1;
	}
	if (atSurface) rate = 120.0 * D; // (a cloud building up around the point)
	r.onTime = r.havePrev ? r.onTime + dt : 0.0;
	if (rcs || cold) {
		// hypergolic jets: a brief puff of unburnt propellant as they light,
		// then nothing lingers in vacuum; cold gas: a faint frosty stream
		rate = (rcs ? (r.onTime < 0.08 ? 250.0 : 0.0) : 40.0) * D * pd.level;
	}
	// (a small engine's thin steam over the ground - the Delta-glider V's
	// hover -: as sprites, a quarter as many and each as dense as four. In
	// the smoke volume, hardly seen, it took 1.3 ms a frame)
	const bool thin = atSurface && !rcs && !cold && c.smokeOpacity <= 0.1f && c.trail <= 0.0f;
	if (thin) rate *= 0.25;
	// (the ring for this rate: without one, no smoke, but the trail below
	// still)
	bool ring = sys->Reserve (r, rate, c.smokeLife, rcs || cold ? ParticleSystem::Class::Puff : thin ? ParticleSystem::Class::Spray : ParticleSystem::Class::EngineSmoke);
	r.accum += rate * dt;
	uint32_t n = (uint32_t)std::max (r.accum, 0.0);
	r.accum -= n;
	if (!r.havePrev) r.prev = src - srcVel * dt;
	if (n && ring) {
		ParticleSystem::Emission e{};
		e.p0 = r.prev, e.p1 = src;
		e.vel = srcVel, e.dir = -flow; // (emitted along -dir)
		// (deflected by a surface: it spreads far along it, carried by the jet,
		// and rises)
		e.v0 = atSurface ? 4.0 : v0;
		e.spread = atSurface ? 1.5 * v0 + 20.0 : 0.6 * v0;
		e.planar = atSurface;
		e.lifetime = c.smokeLife, e.dt = dt;
		e.size = size, e.growth = (jet ? 0.65 : 0.4) * size + 2.0 * sizeScale;
		e.alpha = fade * thinAlt * jetThin * std::min (1.0, 1.3 / (D * sizeScale * sizeScale));
		e.slowdown = atSurface ? 0.8 : ParticleSystem::ExhaustDrag (pd.airDensity);
		if (jet) {
			VECTOR3 asg;
			vessel->GetAirspeedVector (FRAME_GLOBAL, asg);
			e.vel = vel - asg; // (the air's velocity there)
			e.v0 = c.smokeJet * pd.level;
			e.spread = 15.0 + 0.04 * e.v0; // (some 35 m/s: faster, more scattered puffs came apart)
			// (born half as wide again as the flame's end, growing to the size
			// above: born at it - two and a half times the flame's width,
			// scattered by half of that - the flame ended in a ball of smoke
			// several times as wide as itself, in thin air; born as wide as
			// it, the trail seen from the ground was narrower than the flame,
			// whose glow reads wider from afar)
			e.jetSmoke = true;
			e.growth = ParticleSystem::Emission::JET_GROWTH * size;
			e.size = std::min (size, 3.0 * Reff);
			e.slowdown = std::max (e.v0 / (CARRY * Lf), 0.05);
		}
		if (rcs || cold) {
			// (along the jet, spreading within its narrow cone)
			e.v0 = rcs ? 60.0 : 30.0, e.spread = rcs ? 25.0 : 10.0;
			e.size = (rcs ? 0.3 : 0.15) * sizeScale, e.growth = (rcs ? 5.0 : 2.0) * sizeScale;
			e.alpha = (rcs ? 0.2 : 0.05) * pd.level;
		}
		e.tinted = true;
		e.volumetric = !rcs && !cold && !thin;
		e.cls = rcs || cold ? ParticleSystem::Class::Puff : ParticleSystem::Class::EngineSmoke;
		if (thin) { // (veils without an outline, as the spray's mist)
			e.cls = ParticleSystem::Class::Spray;
			e.alpha = 0.45 * (1.0 - pow (1.0 - std::min (e.alpha, 1.0), 4.0));
			e.size *= 1.5, e.growth *= 1.5;
		}
		for (int k = 0; k < 3; k++) e.albedo[k] = c.smokeAlbedo[k];
		sys->Emit (r, e, n);
	}
	// the long trail: where this smoke has spread (its size at about 0.4 of
	// its life), carried on by the wind
	if (!rcs && !cold && c.trail > 0.0f && sys->trails) {
		// (the engine smoke's size at 0.4 of its life, where it has faded for
		// the trail's puffs to take over: of the same width; at least some
		// 100 m for solid motors, from afar their smoke is a column hundreds
		// of metres wide)
		double R = size / sizeScale;
		// (at the pad, or hardly moving: the ground cloud, large puffs; they
		// give way to the narrower column as the vehicle climbs away)
		double speed = length (as), hover = atSurface ? 1.0 : 1.0 - std::clamp ((speed - 40.0) / 100.0, 0.0, 1.0);
		double S0 = std::max (R + (0.4 * R + 2.0) * 0.4 * c.smokeLife, (100.0 + 200.0 * hover) * c.trail);
		// laid where the jet leaves the smoke: some 1.5 flame lengths on along
		// the flow (in the air's frame, where the jet's smoke comes to rest)
		VECTOR3 off = jet ? flow * (0.86 * CARRY * Lf) : _V(0, 0, 0);
		EmitTrail (idx, c, c.trail * fade / std::max (c.smokeOpacity, 1e-3f), src + off, (r.havePrev ? r.prev : src - vel * dt) + off, S0, dt);
	}
	r.prev = src;
	r.havePrev = true;
}

// A launch leaves a trail that stands in the sky for many minutes, from the
// pad up to where the air thins: the smoke spreads, and the wind, of other
// strength and direction in each layer, shears it into a zigzag. The engine
// smoke above is fine and short-lived; this lays large puffs along the path
// through the air (one for every quarter of their size, and a few a second
// when it hardly moves: the cloud at the pad), at rest in the air, which
// take over as that fades. They live about 15 minutes (particle_emit.comp:
// 0.5 to 1.5 of it), grow slowly and thin as they do (ParticleAlpha), and
// drift with the air at their altitude (particle_update.glsl: the wind's
// layers, gentle eddies). strength: 0..1 (PlumeClass::trail, the smoke's
// fading in the thin air and the engine's level)
void VVessel::EmitTrail (DWORD idx, const PlumeClass &c, double strength, const VECTOR3 &src, const VECTOR3 &srcPrev, double S0, double dt)
{
	const double LIFE = 900.0;        // [s]
	ParticleSystem *sys = scene->Particles ();
	if (strength < 0.01 || dt <= 0.0) return;
	if (idx >= trail.size()) trail.resize (idx + 1);
	SmokeRing &r = trail[idx];
	VECTOR3 vel, as;
	vessel->GetGlobalVel (vel);
	vessel->GetAirspeedVector (FRAME_GLOBAL, as);
	double spacing = std::max (0.25 * S0, 20.0);
	double rate = std::min (length (as) / spacing + 2.0, 80.0); // [1/s]
	// (puffs per engine: the ring follows the rate; a solid motor's lays
	// some thousands over the ascent)
	if (!sys->Reserve (r, rate, LIFE, ParticleSystem::Class::Trail)) return;
	r.accum += rate * dt;
	uint32_t n = (uint32_t)std::max (r.accum, 0.0);
	r.accum -= n;
	if (!n) return;
	ParticleSystem::Emission e{};
	e.p0 = srcPrev, e.p1 = src;
	e.vel = vel - as; // (the air's velocity there)
	double sp = length (as);
	e.dir = sp > 1.0 ? as / sp : _V(0, 0, 0);
	e.v0 = 0.0, e.spread = 1.0 + 0.005 * S0; // (a puff does not wander off the column)
	e.lifetime = LIFE, e.dt = dt;
	e.size = S0, e.growth = 4.0;  // (some 4 km across after 15 minutes: turbulent spreading)
	e.alpha = 0.5 * std::min (strength, 1.0);
	e.slowdown = 0.3;             // (it takes on the wind within seconds)
	e.trail = true, e.cls = ParticleSystem::Class::Trail;
	e.tinted = true, e.cold = true; // (cooled: it does not rise)
	e.volumetric = true;
	for (int k = 0; k < 3; k++) e.albedo[k] = c.smokeAlbedo[k];
	sys->Emit (r, e, n);
}

void VVessel::EmitDust (DWORD idx, int type, const PlumeDraw &pd, double dt)
{
	ParticleSystem *sys = scene->Particles ();
	PlumeRenderer *pr = scene->Plumes ();
	if (idx >= dust.size()) dust.resize (idx + 1);
	if (idx >= mist.size()) mist.resize (idx + 1);
	SmokeRing &r = dust[idx];
	// a jet stirs up the ground within a distance growing with the thrust it delivers
	double thrust = pd.DeliveredThrust (); // (in this air: none at Venus' surface, E3)
	if (!pr || !pr->rayCast || dt <= 0.0 || thrust < 1e3 ||
		type == (int)PlumeType::RCS || type == (int)PlumeType::ColdGas || type == (int)PlumeType::Ion) { r.havePrev = false; mist[idx].havePrev = false; return; }
	// (in vacuum the jet expands freely and reaches several times as far:
	// Apollo LMs raised a sheet of dust from some 30 m)
	bool vacuum = pd.ambientPressure <= 100.0;
	double reach = (vacuum ? 11.0 : 2.5) * sqrt (thrust / 1e3);
	double t;
	VECTOR3 vn;
	int kind = 2;
	if (!pr->rayCast (id, pd.pos, unit (pd.dir), reach, t, vn, &kind) || kind == 2) { r.havePrev = false; mist[idx].havePrev = false; return; }
	// (in vacuum: falling off more slowly, the sheet thins towards the reach)
	double strength = vacuum ? (1.0 - t / reach) * (1.0 - 0.5 * t / reach) : (1.0 - t / reach) * (1.0 - t / reach);
	OBJHANDLE hp = vessel->GetSurfaceRef ();
	if (!hp || strength < 0.02) { r.havePrev = false; mist[idx].havePrev = false; return; }
	VECTOR3 hit = scene->GlobalPos (pd.pos + unit (pd.dir) * t);
	VECTOR3 n = scene->GlobalDir (vn);
	// the jet scorches the ground (or a pad) where it is still hot: close to
	// the nozzle, darkening over seconds of firing
	double hot = std::clamp (1.0 - t / (0.25 * reach), 0.0, 1.0);
	bool water = false;
	vksurf::Point sp;
	if (kind == 0) { sp = vksurf::QueryGlobal (scene, hp, hit); water = sp.IsWater (); } // (the drawn water mask)
	// the jet on the water: its footprint pressed flat, chop, rings and foam (WaterFx: the tile shader)
	if (water) if (WaterFx *wf = scene->Water ())
		wf->Feed (hp, ((uint64_t)id << 16) | idx, hit, std::max (1.0, pd.exitRadius + 0.25 * t), sqrt (strength), thrust * strength, WaterFx::Kind::Jet);
	if (!sys || !sys->enabled) { r.havePrev = false; mist[idx].havePrev = false; return; }
	if (hot > 0.0 && !water)
		pr->Scorch (hp, hit, n, std::max (1.0, 0.12 * reach) * (0.7 + 0.3 * hot), 0.08 * hot * hot * dt);
	if (kind == 1) {
		mist[idx].havePrev = false;
		// launch pads: the sound suppression water flashes into steam under
		// large engines, billowing out and rising in great white clouds
		if (thrust < 5e5 || pd.ambientPressure < 5e4) { r.havePrev = false; mist[idx].havePrev = false; return; }
		double life = 25.0;
		double D = sys->density, sizeScale = std::pow (D, -1.0 / 3.0);
		double rate = 60.0 * D * std::min (1.0, strength * 2.0); // [1/s] (the ring: for the rate emitted)
		if (!sys->Reserve (r, rate, life, ParticleSystem::Class::Steam)) { r.havePrev = false; mist[idx].havePrev = false; return; } // (no stale source next time)
		// (at rest with the pad, not moving with the vessel)
		VECTOR3 vel = GroundVelocity (hp, hit);
		VECTOR3 src = hit + n * 2.0;
		if (!r.havePrev) r.prev = src - vel * dt;
		r.accum += rate * dt;
		uint32_t cnt = (uint32_t)r.accum;
		r.accum -= cnt;
		if (cnt) {
			ParticleSystem::Emission e{};
			e.p0 = r.prev, e.p1 = src;
			e.vel = vel, e.dir = -n;
			e.v0 = 6.0, e.spread = 70.0;
			e.planar = true;
			e.lifetime = life, e.dt = dt;
			e.size = 12.0 * sizeScale, e.growth = 3.5 * sizeScale;
			e.alpha = 0.5 * std::min (1.0, 1.3 / (D * sizeScale * sizeScale));
			e.slowdown = 0.6;
			e.tinted = true; // (hot: rises)
			e.volumetric = true;
			e.albedo[0] = e.albedo[1] = e.albedo[2] = 0.97f;
			e.cls = ParticleSystem::Class::Steam;
			sys->Emit (r, e, cnt);
		}
		r.prev = src;
		r.havePrev = true;
		return;
	}
	// water: spray instead of dust
	bool air = pd.ambientPressure > 100.0;
	// the jet's gas turned along the ground blows outward: a wind there that
	// carries the dust (and spray) out while the jet blows (particles.glsl
	// GroundJetWind) - thrown and left in still air, it stopped within a
	// second and lay on the runway. Peak speed by the strength, about the
	// jet's width out; out to a few widths and the thrust's square root (the
	// Delta-glider's some 28 m: out where its dust cloud lies)
	if (air) {
		double r0 = std::max (1.0, pd.exitRadius + 0.25 * t);
		double reachR = 6.0 * r0 + 3.0 * sqrt (thrust * strength / 1e3);
		sys->AddGroundJet (hit, n, 12.0 + 28.0 * strength, r0, reachR, 0.5 + 0.12 * reachR);
	}

	double life = air ? (water ? 2.2 : 6.0) : 2.5; // (a sheet from hovering lingered half a minute at 10 s)
	double D = sys->density, sizeScale = std::pow (D, -1.0 / 3.0);
	double rate = water ? 280.0 * D * std::min (1.0, 0.3 + strength) : (air ? 120.0 : 900.0) * D * std::min (1.0, 0.3 + strength); // [1/s] (spray: many fine droplets, W1)
	ParticleSystem::Class cls = water ? ParticleSystem::Class::Spray : ParticleSystem::Class::Dust;
	if (!sys->Reserve (r, rate, life, cls)) { r.havePrev = false; mist[idx].havePrev = false; return; } // (no stale source next time)
	double radial = air ? 6.0 + 18.0 * strength : 15.0 + 40.0 * strength; // [m/s]
	if (water && air) radial = 8.0 + 22.0 * strength; // (droplets torn off by the jet: thrown out a little faster than dust)
	VECTOR3 vel;
	vessel->GetGlobalVel (vel);
	VECTOR3 src = hit + n * (air ? 0.3 : 0.8); // (in vacuum: clear of the ground, the sheet's particles start a metre across)
	if (!r.havePrev) r.prev = src - GroundVelocity (hp, src) * dt; // (a step back with the ground)
	r.accum += rate * dt;
	uint32_t cnt = (uint32_t)r.accum;
	r.accum -= cnt;
	if (cnt) {
		ParticleSystem::Emission e{};
		e.p0 = r.prev, e.p1 = src;
		// (thrown up from the ground, at rest with it - not with the vessel:
		// climbing away or settling, its velocity would lift the dust or
		// slam it down)
		e.vel = GroundVelocity (hp, src);
		// (spreading along the local horizontal, not the hit's normal: a
		// tilted normal - a crater's wall, the terrain's detail - tilted the
		// whole sheet and threw dust tens of metres up in low gravity, f5
		// moon_t12)
		{
			VECTOR3 pc;
			oapiGetGlobalPos (hp, &pc);
			VECTOR3 vert = unit (src - pc);
			e.dir = -(air ? unit (n + vert * 2.0) : vert);
		}
		if (water) e.v0 = 0.2 * radial, e.spread = 1.8 * radial; // (droplets torn off the surface, thrown out low)
		else e.v0 = air ? 0.12 * radial : 2.0, e.spread = air ? 2.0 * radial : radial; // (low angles; in vacuum they would arc far)
		e.planar = true;
		e.lifetime = life, e.dt = dt;
		// (in air: lit puffs drawn as sprites (dust is never in the smoke
		// volume, which summed many faint ones into a cloud): denser and a
		// little larger, so that the cloud behind a hovering vessel shows)
		double size = air ? 5.0 : 3.0;
		e.size = size * sizeScale, e.growth = (air ? 4.0 : 1.0) * sizeScale;
		e.alpha = (air ? 1.0 : 0.9) * strength * std::min (1.0, 1.3 / (D * sizeScale * sizeScale));
		e.slowdown = air ? 2.0 : 0.0;
		if (water) { // (the sheet of spray: small, quick droplets falling back)
			// (pass 2, W1: a fine, translucent sheet of droplet clusters that stay small - 2.5 m sprites
			// growing to 9 m read as cotton balls of dust - many more of them, so the sheet is as dense)
			e.size = 1.4 * sizeScale, e.growth = 2.2 * sizeScale;
			e.alpha = 0.55 * strength * std::min (1.0, 1.3 / (D * sizeScale * sizeScale));
			e.slowdown = 1.0;
		}
		e.tinted = true, e.cold = true, e.ballistic = true;
		e.volumetric = false; // (ParticleSystem::Queue: dust is sprites)
		if (water) e.albedo[0] = 0.88f, e.albedo[1] = 0.91f, e.albedo[2] = 0.95f;
		else vksurf::DustColourGlobal (scene, hp, hit, e.albedo, &sp);
		// (in vacuum: a dense, low sheet racing out along the ground, the
		// particles streaking along their paths (gpuparticle.vert) and landing
		// within a second or two. Larger grains lofted higher looked like
		// floating rocks against the black sky: left out)
		e.cls = cls;
		sys->Emit (r, e, cnt);
	}
	r.prev = src;
	r.havePrev = true;
	if (!water || !air) { mist[idx].havePrev = false; return; } // (the mist: over water in air only)
	// the mist: fine spray that hangs and drifts over the sheet
	SmokeRing &m = mist[idx];
	double mrate = 40.0 * D * std::min (1.0, 0.3 + strength); // [1/s]
	if (!sys->Reserve (m, mrate, 3.0, ParticleSystem::Class::Spray)) { m.havePrev = false; return; }
	if (!m.havePrev) m.prev = src - GroundVelocity (hp, src) * dt;
	m.accum += mrate * dt;
	uint32_t mc = (uint32_t)m.accum;
	m.accum -= mc;
	if (mc) {
		ParticleSystem::Emission e{};
		e.p0 = m.prev, e.p1 = src;
		e.vel = GroundVelocity (hp, src);
		VECTOR3 pc;
		oapiGetGlobalPos (hp, &pc);
		e.dir = -unit (n + unit (src - pc) * 2.0);
		e.v0 = 0.15 * radial, e.spread = 1.4 * radial;
		e.planar = true;
		e.lifetime = 3.0, e.dt = dt;
		e.size = 3.5 * sizeScale, e.growth = 4.0 * sizeScale;
		e.alpha = 0.25 * strength * std::min (1.0, 1.3 / (D * sizeScale * sizeScale));
		e.slowdown = 2.5;
		e.tinted = true, e.cold = true, e.ballistic = false;
		e.volumetric = false;
		e.albedo[0] = 0.92f, e.albedo[1] = 0.94f, e.albedo[2] = 0.97f;
		e.cls = ParticleSystem::Class::Spray;
		sys->Emit (m, e, mc);
	}
	m.prev = src;
	m.havePrev = true;
}

void VVessel::DrawParticles ()
{
	ParticleSystem *sys = scene->Particles ();
	if (!sys) return;
	double simt = oapiGetSimTime ();
	for (auto *rings : { &smoke, &dust, &mist, &trail })
		for (const SmokeRing &r : *rings)
			if (r.sys == sys && simt - r.lastEmit < 1.5 * r.life + 0.1)
				sys->Draw (r, sys->SmokeTexture (), false, scene->FrameSet ()); // (if not released while idle)
	for (const auto &c : contrails) c.Draw (sys, scene->FrameSet ());
	water.Draw (scene);
	if (wake.sys == sys) sys->Draw (wake, scene->FireballTexture (5), true, scene->FrameSet ()); // (EmitWake)
	if (flecks.sys == sys) sys->Draw (flecks, scene->SparkTexture (), true, scene->FrameSet ());
}

void VVessel::RenderExhaust ()
{
	// (plume volumes: Scene::Render, after the transparent pass)
	if (!plumePoints.empty ()) scene->DrawBillboards (scene->GlowTex (), true, plumePoints.data (), plumePoints.size ());
	// flame billboards: exhaust textures hold the flame strip in u = [0, 1/4]
	// (nozzle at v = 0) and a glow sprite in [1/2, 1] x [0, 1/2]
	DWORD n = vessel->GetExhaustCount ();
	static std::mt19937 rng (12345);
	std::uniform_real_distribution<double> uni (0.0, 1.0);
	std::map<VkTexture*, std::vector<PVtx>> batches;
	for (DWORD i = 0; i < n; i++) {
		if (i < plumeExhaust.size() && plumeExhaust[i] && !scene->InView ()) continue; // (a vessel's camera: no volumes, the plain flames)
		double lvl = vessel->GetExhaustLevel (i);
		if (lvl <= 0.0) continue;
		EXHAUSTSPEC es;
		if (!vessel->GetExhaustSpec (i, &es) || !es.lpos || !es.ldir) continue;
		VECTOR3 gd = mul (grot, *es.ldir);
		VECTOR3 s0 = gpos + mul (grot, *es.lpos) - gd * es.lofs;
		VECTOR3 s1 = s0 - gd * es.lsize;
		float a = (float)(std::min (1.0, lvl) * (1.0 - es.modulate * uni (rng)));
		VECTOR3 vs = scene->ViewPos (s0), ve = scene->ViewPos (s1);
		VECTOR3 axis = ve - vs, mid = (vs + ve) * 0.5;
		VECTOR3 perp = crossp (axis, mid);
		double len = length (perp);
		if (len < 1e-9) continue; // looking straight along the flame
		perp *= 0.5 * es.wsize / len;
		VkTexture *tex = es.tex ? (VkTexture*)es.tex : scene->DefaultExhaustTex ();
		auto &v = batches[tex];
		auto P = [&](const VECTOR3 &p, float u, float t) {
			return PVtx{ (float)p.x, (float)p.y, (float)p.z, u, t, 1.0f, 1.0f, 1.0f, a };
		};
		PVtx q[4] = { P (vs + perp, 0.0f, 0.0f), P (vs - perp, 0.25f, 0.0f), P (ve - perp, 0.25f, 1.0f), P (ve + perp, 0.0f, 1.0f) };
		v.insert (v.end(), { q[0], q[1], q[2], q[0], q[2], q[3] });
		// glow at the nozzle, facing the camera
		float h = (float)es.wsize;
		float x = (float)vs.x, y = (float)vs.y, z = (float)vs.z;
		PVtx g[4] = {
			{ x - h, y - h, z, 0.5f, 0.0f, 1, 1, 1, a }, { x + h, y - h, z, 1.0f, 0.0f, 1, 1, 1, a },
			{ x + h, y + h, z, 1.0f, 0.5f, 1, 1, 1, a }, { x - h, y + h, z, 0.5f, 0.5f, 1, 1, 1, a } };
		v.insert (v.end(), { g[0], g[1], g[2], g[0], g[2], g[3] });
	}
	// beacons: blinking glows
	double simt = oapiGetSimTime ();
	for (DWORD i = 0; ; i++) {
		const BEACONLIGHTSPEC *bs = vessel->GetBeacon (i);
		if (!bs) break;
		if (!BeaconLit (bs, simt) || LampLost (vessel, *bs->pos)) continue;
		VECTOR3 vp = scene->ViewPos (gpos + mul (grot, *bs->pos));
		// keep a minimum apparent size, so that beacons stay visible from afar
		float h = (float)std::max (bs->size, vp.z * 0.002);
		float x = (float)vp.x, y = (float)vp.y, z = (float)vp.z;
		// (a lamp of BEACON_CANDELA, its glow the lens's spread of a point)
		float bg = Scene::PointGlow (BEACON_CANDELA, h);
		bg *= scene->Held (bg, Scene::HELD_LAMP) * (float)BeaconNow (bs, simt);
		float r = (float)bs->col->x * bg, g = (float)bs->col->y * bg, b = (float)bs->col->z * bg;
		PVtx q[4] = {
			{ x - h, y - h, z, 0.0f, 0.0f, r, g, b, 1 }, { x + h, y - h, z, 1.0f, 0.0f, r, g, b, 1 },
			{ x + h, y + h, z, 1.0f, 1.0f, r, g, b, 1 }, { x - h, y + h, z, 0.0f, 1.0f, r, g, b, 1 } };
		auto &v = batches[scene->GlowTex ()];
		v.insert (v.end(), { q[0], q[1], q[2], q[0], q[2], q[3] });
	}
	for (auto &b : batches) scene->DrawBillboards (b.first, true, b.second.data(), b.second.size());
}

// ======================================================================
// VPlanet: lit sphere (textured planets follow with the tile manager)

namespace {
	struct BodyColour { const char *name; float r, g, b; };
	const BodyColour bodyColours[] = {
		{ "Sun",     1.00f, 0.95f, 0.85f },
		{ "Mercury", 0.55f, 0.52f, 0.50f },
		{ "Venus",   0.90f, 0.82f, 0.62f },
		{ "Earth",   0.30f, 0.45f, 0.75f },
		{ "Moon",    0.55f, 0.55f, 0.53f },
		{ "Mars",    0.75f, 0.42f, 0.25f },
		{ "Jupiter", 0.80f, 0.70f, 0.55f },
		{ "Saturn",  0.85f, 0.78f, 0.58f },
		{ "Uranus",  0.62f, 0.82f, 0.88f },
		{ "Neptune", 0.35f, 0.50f, 0.85f },
	};

	// a gas giant's map, for its decks: the (linear) luminance below which
	// its belts lie and above which its zones (the quartiles), and its
	// white (the brightest cloud: the 99th percentile), within 60 degrees
	// of the equator, by area; from RGBA8 (sRGB) maps of w x h texels
	// from pole to pole (e.g. hemispheres)
	void MapLevels (std::initializer_list<const uint8_t*> maps, uint32_t w, uint32_t h, float out[3])
	{
		auto lin = [](uint8_t v) { double c = v / 255.0; return c <= 0.04045 ? c / 12.92 : pow ((c + 0.055) / 1.055, 2.4); };
		double lut[256];
		for (int i = 0; i < 256; i++) lut[i] = lin ((uint8_t)i);
		std::vector<std::pair<float, float>> lw; // luminance, weight
		for (const uint8_t *m : maps)
			for (uint32_t y = 0; y < h; y += 2) {
				double lat = PI05 - PI * (y + 0.5) / h;
				if (fabs (lat) > 60.0 * RAD) continue;
				for (uint32_t x = 0; x < w; x += 2) {
					const uint8_t *p = m + ((size_t)y * w + x) * 4;
					lw.push_back ({ (float)(0.2126 * lut[p[0]] + 0.7152 * lut[p[1]] + 0.0722 * lut[p[2]]), (float)cos (lat) });
				}
			}
		if (lw.empty()) return;
		std::sort (lw.begin(), lw.end());
		double sum = 0.0;
		for (auto &e : lw) sum += e.second;
		const double q[3] = { 0.25, 0.75, 0.99 };
		double acc = 0.0;
		size_t i = 0;
		for (int k = 0; k < 3; k++) {
			for (; i < lw.size() - 1 && acc + lw[i].second < q[k] * sum; i++) acc += lw[i].second;
			out[k] = lw[i].first;
		}
		// (a nearly uniform map: no bands to speak of)
		float mid = 0.5f * (out[0] + out[1]);
		out[0] = std::min (out[0], mid - 0.05f), out[1] = std::max (out[1], mid + 0.05f);
	}
}

VPlanet::VPlanet (OBJHANDLE h, Scene *s, bool star)
	: VObject(h, s), isStar(star)
{
	char name[256];
	oapiGetObjectName (hObj, name, 256);
	colour[0] = colour[1] = colour[2] = 0.5f;
	colour[3] = 1.0f;
	auto iequal = [](const char *a, const char *b) {
		for (; *a && *b; a++, b++)
			if (tolower ((unsigned char)*a) != tolower ((unsigned char)*b)) return false;
		return *a == *b;
	};
	for (auto &bc : bodyColours)
		if (iequal (bc.name, name)) {
			colour[0] = bc.r, colour[1] = bc.g, colour[2] = bc.b;
			break;
		}
	if (!isStar) {
		atmosphere = std::make_unique<Atmosphere> (hObj, scene);
		surface = PlanetSurface::Create (hObj, scene);
		if (surface) clouds = PlanetSurface::Create (hObj, scene, true);
		// (the atmosphere's ground and clouds: at the first Update, the
		// roots of a procedural surface made meanwhile with the other planets')
		LoadLegacyTextures ();
	}
}

VPlanet::~VPlanet ()
{
	TextureManager *tm = scene->Client()->TexMgr();
	tm->Release (globalTex);
	for (auto *t : groundTex) if (t) tm->Release (t);
	tm->Release (ringTex);
	tm->Release (cloudTex);
	if (ringNIdx) {
		vkc::Context *c = scene->Client()->Ctx();
		vkc::Buffer vb = ringVtx, ib = ringIdx;
		c->DeferDestroy ([c, vb, ib]() mutable { c->DestroyBuffer (vb); c->DestroyBuffer (ib); });
	}
}

vksurf::TileProbe *VPlanet::MaskProbe ()
{
	if (!maskProbeInit) {
		maskProbeInit = true; // (once: the ground's layers, never the clouds')
		if (surface && surface->Layers () && surface->Layers ()->mask) {
			char nm[64];
			oapiGetObjectName (hObj, nm, 64);
			maskProbe = std::make_unique<vksurf::TileProbe> (surface->Layers (), vksurf::TileProbe::Layer::Mask, 16, nm);
		}
	}
	return maskProbe.get ();
}

vksurf::TileProbe *VPlanet::SurfProbe ()
{
	if (!surfProbeInit) {
		surfProbeInit = true; // (once: the ground's layers, never the clouds')
		if (surface && surface->Layers () && surface->Layers ()->surf) {
			char nm[64];
			oapiGetObjectName (hObj, nm, 64);
			surfProbe = std::make_unique<vksurf::TileProbe> (surface->Layers (), vksurf::TileProbe::Layer::Surf, 16, nm);
		}
	}
	return surfProbe.get ();
}

void VPlanet::LoadLegacyTextures ()
{
	char name[256], path[512];
	oapiGetObjectName (hObj, name, 256);
	// .tex files live in the Textures directory, or in the planet texture directory
	std::vector<std::string> dirs = { "Textures/" };
	if (scene->Client()->PlanetTexturePath (name, path)) {
		std::string d (path);
		std::replace (d.begin(), d.end(), '\\', '/');
		size_t sl = d.find_last_of ('/');
		if (sl != std::string::npos) dirs.push_back (d.substr (0, sl + 1));
	}
	auto load = [&](const std::string &file, std::vector<std::vector<uint8_t>> &images) {
		for (auto &d : dirs)
			if (legacytex::Read (d + file, images)) return true;
		return false;
	};
	TextureManager *tm = scene->Client()->TexMgr();
	std::vector<std::vector<uint8_t>> images;
	uint32_t w, h;
	std::vector<uint8_t> rgba;

	if (!surface && load (std::string (name) + ".tex", images) && legacytex::GlobalMap (images, w, h, rgba)) {
		globalTex = tm->CreateRGBA (w, h, rgba.data());
		// its hemispheres, for the atmosphere (reflections, the cloud decks' bands)
		if (atmosphere && w >= 2) {
			uint32_t hw = w / 2;
			std::vector<uint8_t> half ((size_t)hw * h * 4);
			for (int k = 0; k < 2; k++) {
				for (uint32_t y = 0; y < h; y++)
					memcpy (half.data() + (size_t)y * hw * 4, rgba.data() + ((size_t)y * w + k * hw) * 4, (size_t)hw * 4);
				groundTex[k] = tm->CreateRGBA (hw, h, half.data());
			}
			atmosphere->SetGround (groundTex[0], groundTex[1], colour);
		}
	}
	// a procedural gas giant (the exoplanets): its map of belts and zones
	if (!surface && !globalTex) {
		auto proc = ProcPlanet::Create (hObj);
		if (proc && proc->Gas ()) {
			w = 2048, h = 1024;
			proc->GasMap ((int)w, (int)h, rgba);
			globalTex = tm->CreateRGBA (w, h, rgba.data());
			if (atmosphere) {
				uint32_t hw = w / 2;
				std::vector<uint8_t> half ((size_t)hw * h * 4);
				for (int k = 0; k < 2; k++) {
					for (uint32_t y = 0; y < h; y++)
						memcpy (half.data() + (size_t)y * hw * 4, rgba.data() + ((size_t)y * w + k * hw) * 4, (size_t)hw * 4);
					groundTex[k] = tm->CreateRGBA (hw, h, half.data());
				}
				atmosphere->SetGround (groundTex[0], groundTex[1], colour);
			}
			oapiWriteLogV ("VulkanClient: procedural gas giant map for %s", name);
		}
	}
	if (!oapiPlanetHasSurface (hObj)) hasDecks = VolumetricClouds::LoadDecks (name, decks);
	if (hasDecks && globalTex) MapLevels ({ rgba.data() }, w, h, decks.mapLevels);
	// a gas giant's decks take their colours from its map: the finest
	// complete level of its surface tiles (up to 6: 4096 x 2048 texels)
	// instead of the level-4 roots, assembled into the two hemispheres
	if (hasDecks && surface && atmosphere && scene->Client()->PlanetTexturePath (name, path)) {
		std::string d (path);
		std::replace (d.begin(), d.end(), '\\', '/');
		while (!d.empty() && d.back() == '/') d.pop_back();
		TileLayer layer (d, TileLayer::SURF);
		std::vector<uint8_t> dds, px;
		int lvl = 6;
		for (; lvl > 4; lvl--) {
			bool all = true;
			for (int a = 0; a < (1 << (lvl - 4)) && all; a++)
				for (int b = 0; b < (1 << (lvl - 3)) && all; b++) all = layer.HasTile (lvl, a, b);
			if (all) break;
		}
		const int nlat = 1 << (lvl - 4), nlng = 1 << (lvl - 3);
		uint32_t T = 0, hw = 0;
		std::vector<uint8_t> half[2];
		bool ok = lvl > 4;
		for (int a = 0; a < nlat && ok; a++)
			for (int b = 0; b < nlng && ok; b++) {
				uint32_t tw, th;
				ok = layer.Read (lvl, a, b, dds) && legacytex::Decode (dds, tw, th, px) && tw == th && (!T || tw == T);
				if (!ok) break;
				if (!T) {
					T = tw, hw = T * nlng / 2;
					for (auto &hm : half) hm.resize ((size_t)hw * T * nlat * 4);
				}
				int k = b / (nlng / 2), x0 = (b % (nlng / 2)) * T;
				for (uint32_t y = 0; y < T; y++)
					memcpy (half[k].data() + (((size_t)(a * T + y) * hw) + x0) * 4, px.data() + (size_t)y * T * 4, (size_t)T * 4);
			}
		if (ok) {
			for (int k = 0; k < 2; k++) groundTex[k] = tm->CreateRGBA (hw, T * nlat, half[k].data());
			MapLevels ({ half[0].data(), half[1].data() }, hw, T * nlat, decks.mapLevels);
			atmosphere->SetGround (groundTex[0], groundTex[1], colour);
			oapiWriteLogV ("VulkanClient: %s's decks coloured from its level-%d map (%u x %u; belts below %.3f, zones above %.3f, white %.3f)",
				name, lvl, 2 * hw, T * nlat, decks.mapLevels[0], decks.mapLevels[1], decks.mapLevels[2]);
		}
	}

	const bool *hasClouds = (const bool*)oapiGetObjectParam (hObj, OBJPRM_PLANET_HASCLOUDS);
	if (!clouds && hasClouds && *hasClouds && load (std::string (name) + "_cloud.tex", images) &&
		legacytex::GlobalMap (images, w, h, rgba)) {
		cloudTex = tm->CreateRGBA (w, h, rgba.data());
		const double *alt = (const double*)oapiGetObjectParam (hObj, OBJPRM_PLANET_CLOUDALT);
		cloudAlt = alt ? *alt : 0.0;
	}

	const bool *hasRings = (const bool*)oapiGetObjectParam (hObj, OBJPRM_PLANET_HASRINGS);
	if (hasRings && *hasRings) {
		// a radial profile (<name>_ring_<size>.dds: one row of 32-bit pixels
		// from the inner to the outer radius), else the legacy texture
		for (int size : { 8192, 4096, 2048 }) {
			for (auto &d : dirs) {
				std::ifstream f (d + name + "_ring_" + std::to_string (size) + ".dds", std::ios::binary);
				std::vector<uint8_t> dds ((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
				if (dds.size() < 128 + 4 * (size_t)size || memcmp (dds.data(), "DDS ", 4)) continue;
				uint32_t hw[2], pf[8];
				memcpy (hw, dds.data() + 12, 8);
				memcpy (pf, dds.data() + 76, 32);
				// (uncompressed 32-bit, B8G8R8A8)
				if (hw[1] != (uint32_t)size || (pf[1] & 0x4) || pf[3] != 32 || pf[4] != 0xff0000) continue;
				rgba.resize (4 * (size_t)size);
				for (int i = 0; i < size; i++) {
					const uint8_t *s = dds.data() + 128 + 4 * i;
					rgba[4*i] = s[2], rgba[4*i+1] = s[1], rgba[4*i+2] = s[0], rgba[4*i+3] = 255;
				}
				ringTex = tm->CreateRGBA (size, 1, rgba.data());
				// (RingLight's profile: 64 bins, linear)
				ringProfile.assign (64 * 3, 0.0f);
				for (int i = 0; i < size; i++)
					for (int c = 0; c < 3; c++)
						ringProfile[3 * (i * 64 / size) + c] += std::pow (rgba[4*i+c] / 255.0f, 2.2f) * 64.0f / size;
				break;
			}
			if (ringTex) break;
		}
		ringPrm[3] = 0.0f;
		if (!ringTex && load (std::string (name) + "_ring.tex", images) && legacytex::Decode (images.back(), w, h, rgba)) {
			ringTex = tm->CreateRGBA (w, h, rgba.data());
			ringPrm[3] = 1.0f;
			// (RingLight: the legacy texture's mean colour at every radius)
			double m[3] = { 0, 0, 0 };
			for (size_t i = 0; i < (size_t)w * h; i++)
				for (int c = 0; c < 3; c++) m[c] += std::pow (rgba[4*i+c] / 255.0, 2.2) * rgba[4*i+3] / 255.0;
			ringProfile.assign (64 * 3, 0.0f);
			for (int i = 0; i < 64; i++)
				for (int c = 0; c < 3; c++) ringProfile[3*i+c] = (float)(m[c] / std::max (1.0, (double)w * h));
		}
		if (ringTex)
			BuildRing (*(const double*)oapiGetObjectParam (hObj, OBJPRM_PLANET_RINGMINRAD),
			           *(const double*)oapiGetObjectParam (hObj, OBJPRM_PLANET_RINGMAXRAD));
	}
}

bool VPlanet::RingLight (const VECTOR3 &at, const VECTOR3 &sunPos, float rgb[3], VECTOR3 &dir) const
{
	// The annulus in patches (64 radii by 96 directions), each a Lambertian
	// reflector of the sunlight at the profile's colour seen from the lit
	// side, a third of it from the other (the light through the rings).
	// Patches in the planet's shadow, or behind the planet from the point,
	// give none. (Lit from the far side, the rings were the brightest thing
	// in the sky of a ship in the planet's shadow, which got none of their
	// light: it was lit only by the ambient level, all round)
	rgb[0] = rgb[1] = rgb[2] = 0.0f;
	dir = _V(0, 0, 0);
	if (ringProfile.size () != 64 * 3 || ringPrm[1] <= ringPrm[0]) return false;
	VECTOR3 pp;
	MATRIX3 R;
	oapiGetGlobalPos (hObj, &pp);
	oapiGetRotationMatrix (hObj, &R);
	const double rad = oapiGetSize (hObj);
	const double ri = ringPrm[0] * rad, ro = ringPrm[1] * rad;
	if (length (at - pp) > 50.0 * ro) return false; // (far: the rings a point, their light nothing)
	VECTOR3 n = mul (R, _V(0, 1, 0));
	VECTOR3 s = unit (sunPos - pp);
	double cosI = std::fabs (dotp (n, s));
	if (cosI < 1e-4) return false; // (edge-on to the sun: unlit)
	double sideSun = dotp (n, s);
	const int NR = 64, NA = 96;
	double dr = (ro - ri) / NR, da = 2.0 * PI / NA;
	double E[3] = { 0, 0, 0 };
	VECTOR3 acc = _V(0, 0, 0);
	for (int i = 0; i < NR; i++) {
		double r = ri + (i + 0.5) * dr;
		const float *c = &ringProfile[3 * i];
		for (int j = 0; j < NA; j++) {
			double a = (j + 0.5) * da;
			VECTOR3 q = pp + mul (R, _V(r * cos (a), 0, r * sin (a)));
			// (in the planet's shadow)
			VECTOR3 v = q - pp;
			double al = dotp (v, s);
			if (al < 0.0 && length (v - s * al) < rad) continue;
			VECTOR3 toQ = q - at;
			double d2 = dotp (toQ, toQ);
			if (d2 < 1.0) continue;
			double d = sqrt (d2);
			VECTOR3 u = toQ / d;
			// (behind the planet: the line from the point to it through the sphere)
			VECTOR3 w = pp - at;
			double tc = dotp (w, u);
			if (tc > 0.0 && tc < d && dotp (w, w) - tc * tc < rad * rad) continue;
			double cosV = std::fabs (dotp (n, u));
			double lit = (dotp (n, at - q) * sideSun > 0.0) ? 1.0 : 0.33; // (seen from the sun's side, or through)
			double f = lit * cosI * cosV * r * dr * da / (PI * d2);
			for (int k = 0; k < 3; k++) E[k] += f * c[k];
			acc += u * (f * (c[0] + c[1] + c[2]));
		}
	}
	if (E[0] + E[1] + E[2] < 1e-6) return false;
	for (int k = 0; k < 3; k++) rgb[k] = (float)E[k];
	dir = unit (acc);
	return true;
}

void VPlanet::BuildRing (double irad, double orad)
{
	// Flat annulus in the equatorial plane (units of the planet radius). The
	// ring texture is laid out for a ring of 16 straight sections: a radial
	// line runs through it from (fo,0) at the outer section corner to (fi,1)
	// at the inner radius. Every radial line of the annulus samples it that
	// way, which keeps the bands circular.
	const double alpha = PI / 16.0;
	double nrad = orad / cos (alpha);
	double fo = 0.5 * (1.0 - orad / nrad), fi = 0.5 * (1.0 - irad / nrad);
	double t0 = (nrad - orad) / (nrad - irad);
	ringPrm[0] = (float)irad, ringPrm[1] = (float)orad, ringPrm[2] = 1.0f;
	ringLegacy[0] = (float)fo, ringLegacy[1] = (float)fi, ringLegacy[2] = (float)nrad;
	const int N = 512;
	std::vector<NTVERTEX> vtx;
	std::vector<uint32_t> idx;
	for (int i = 0; i <= N; i++) {
		double phi = PI2 * i / N, c = cos (phi), s = sin (phi);
		NTVERTEX vo{}, vi{};
		vo.x = (float)(orad * c), vo.z = (float)(orad * s);
		vi.x = (float)(irad * c), vi.z = (float)(irad * s);
		vo.ny = vi.ny = 1.0f;
		vo.tu = (float)(fo + (fi - fo) * t0), vo.tv = (float)t0;
		vi.tu = (float)fi, vi.tv = 1.0f;
		vtx.push_back (vo), vtx.push_back (vi);
	}
	for (int i = 0; i < N; i++) {
		uint32_t a = 2 * i, b = a + 1, c = a + 2, d = a + 3;
		idx.insert (idx.end(), { a, b, c, b, d, c });  // seen from above
		idx.insert (idx.end(), { a, c, b, b, c, d });  // seen from below
	}
	vkc::Context *ctx = scene->Client()->Ctx();
	ringVtx = ctx->CreateDeviceBuffer (vtx.data(), vtx.size() * sizeof(NTVERTEX), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
	ringIdx = ctx->CreateDeviceBuffer (idx.data(), idx.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
	ringNIdx = (uint32_t)idx.size();
}

void VPlanet::RenderRing ()
{
	if (!ringNIdx || !ringTex) return;
	Mat4 mv = scene->ModelView (gpos, grot) * Mat4::Scale (size, size, size);
	scene->DrawRing (ringVtx.buffer, ringIdx.buffer, ringNIdx, mv, ringTex, ringPrm, ringLegacy, false);
}

// ======================================================================
// VBase

namespace {
	constexpr double BASE_VIS_RANGE = 300e3;  // bases closer than this are rendered [m]
	// Ground structures lie on the terrain; they are drawn pulled towards the
	// camera by this fraction of their distance (a uniform scale in view space
	// keeps their screen position), which avoids depth fighting.
	constexpr double GROUND_DEPTH_PULL = 1e-3;
	// a base light's glow (a glare, of the eye or the camera: a size on the
	// image, not in the world): its half size at least and at most these
	// fractions of the image's half height, its own size between (about 1.7
	// and 4.6 pixels in 1080 lines; at a 25 degree aperture what were the
	// angles 0.0015 and 0.004 rad). As angles they grew with the zoom: at a
	// 1 degree aperture runway lights 45 pixels across, a string of pearls.
	constexpr double LIGHT_GLOW_MIN_NDC = 0.0015 * 2.1445, LIGHT_GLOW_MAX_NDC = 0.004 * 2.1445;
	// a floodlight's light: its configured colour (Config/VK/Bases, which
	// also sets its glow's brightness: about 6 for a xenon flood) times this
	// is its irradiance [units of sunlight, 1.27e5 lux] up to a fifth of its
	// range, the inverse square beyond: 6 gives 76 lux at 80 m, the 2 to 5e5
	// cd its glow is drawn with (100 times that until 2026-12-25: grass at
	// 200 to 500 cd/m^2 beside walls at 0.2, no exposure could show both)
	constexpr double FLOOD_IRRADIANCE = 1e-4;
	constexpr double LAMP_MESH_RANGE = 25e3; // the lamps' models drawn to this distance from the base [m]
}

VBase::VBase (OBJHANDLE h, Scene *s) : hBase(h), revision (oapiGetBaseRevision (h)), scene(s)
{
	char nm[256];
	oapiGetObjectName (h, nm, 256);
	name = nm;
	// (its lights' places above the ground: elevation tiles read, on a thread)
	const char *src = oapiGetBaseSourceText (hBase), *own = oapiGetBaseVkLights (hBase);
	heights = std::make_unique<Plain> (hBase, true);
	std::vector<RUNWAYSPEC> rs (oapiGetBaseRunways (hBase, nullptr, 0));
	if (!rs.empty ()) oapiGetBaseRunways (hBase, rs.data (), (DWORD)rs.size ());
	readJob = std::async (std::launch::async, [this, rs, src = std::string (src ? src : ""), own = std::string (own ? own : ""), has = own != nullptr] {
		heights->Y (0.0, 0.0);
		// (and those the core lays the runways on: it finds what they need read, 24 ms at Cape Canaveral)
		for (const RUNWAYSPEC &r : rs) {
			const VECTOR3 d = r.end2 - r.end1;
			const double len = std::hypot (d.x, d.z);
			const int n = std::max (1, (int)std::ceil (len / 100.0));
			if (len > 0.0) for (int i = 0; i <= n; i++) for (double s : { -0.5, 0.5 })
				heights->Y (r.end1.x + d.x * i / n + s * r.width * d.z / len, r.end1.z + d.z * i / n - s * r.width * d.x / len);
		}
		ReadLights (src, has ? &own : nullptr);
	});
}

bool VBase::Make (bool all)
{
	VulkanClient *gc = scene->Client();
	const auto t0 = std::chrono::steady_clock::now ();
	const double ms = std::clamp (14.0 - 1e3 * scene->Elapsed (), 3.0, 8.0); // (more in a frame that has time)
	auto spent = [&] { return !all && std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count () > ms; };
	if (!listed) { // (its files, then the core puts its objects together)
		if (!all && !oapiReadBaseMeshes (hBase, ms, readJob.wait_for (std::chrono::seconds (0)) == std::future_status::ready)) return false;
		if (spent ()) return false;
		MESHHANDLE *bs = nullptr, *as = nullptr;
		DWORD nbs = 0, nas = 0;
		gc->GetBaseStructures (hBase, &bs, &nbs, &as, &nas);
		for (DWORD i = 0; i < nbs; i++) if (bs[i]) toMake.push_back ({ bs[i], false });
		for (DWORD i = 0; i < nas; i++) if (as[i]) toMake.push_back ({ as[i], true });
		listed = true;
		if (spent ()) return false;
	}
	for (; nMade < toMake.size (); ) {
		(toMake[nMade].second ? structures : ground).push_back (std::make_unique<VkMesh> (gc->Ctx(), gc->TexMgr(), toMake[nMade].first));
		nMade++;
		if (spent ()) return false;
	}
	if (readJob.valid ()) {
		if (!all && readJob.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return false;
		readJob.get ();
		if (!lights.empty () || !floods.empty ())
			oapiWriteLogV ("VulkanClient: base %s: %zu lights, %zu floodlights", name.c_str (), lights.size (), floods.size ());
		ReadPads ();
		ReadMarks ();
		if (spent ()) return false;
	}
	if (stage == 0) {
		if (!all && !scene->BaseKitReady ()) return false;
		ReadBuildings ();
		stage++;
		if (spent ()) return false;
	}
	if (stage == 1) {
		ReadTrains ();
		stage++;
		if (spent ()) return false;
	}
	RoadLamps ();
	MakeLamps ();
	ReadRunways ();
	heights.reset (); // (its tiles: the ground may be edited later)
	return true;
}

void VBase::ReadRunways ()
{
	// runways with markings
	DWORD n = oapiGetBaseRunways (hBase, nullptr, 0);
	std::vector<RUNWAYSPEC> rs (n);
	if (n) oapiGetBaseRunways (hBase, rs.data(), n);
	// (a designator: its digits, 0-9 or 10 none, and letter, 0 none, 1 L, 2 C, 3 R: d0 + 11 d1 + 121 letter)
	auto code = [](const char *d) {
		int c[2] = { 10, 10 }, k = 0, l = 0;
		for (const char *p = d; *p && p < d + 4; p++) {
			if (*p >= '0' && *p <= '9' && k < 2) c[k++] = *p - '0';
			else if (*p == 'L' || *p == 'l') l = 1;
			else if (*p == 'C' || *p == 'c') l = 2;
			else if (*p == 'R' || *p == 'r') l = 3;
		}
		return (float)(c[0] + 11 * c[1] + 121 * l);
	};
	for (const RUNWAYSPEC &r : rs) {
		if (r.markings < 0) continue;
		double dx = r.end2.x - r.end1.x, dz = r.end2.z - r.end1.z, len = std::hypot (dx, dz);
		if (len <= 0.0 || r.width <= 0.0) continue;
		RunwayGpu g{};
		float *v = g.v;
		v[0] = (float)r.end1.x, v[1] = (float)r.end1.z, v[2] = (float)(dx / len), v[3] = (float)(dz / len);
		v[4] = (float)len, v[5] = (float)(0.5 * r.width), v[6] = (float)r.overrun[0], v[7] = (float)r.overrun[1];
		v[8] = (float)r.markings, v[9] = (float)r.surface, v[10] = (float)r.concreteEnds;
		v[11] = (float)(runways.size() * 17 + 3);
		v[12] = code (r.desig[0]), v[13] = code (r.desig[1]);
		runways.push_back (g);
	}
}

namespace {
	// PadPavers' mean colour (linear: Utils/runway/make_pavement.py): the
	// pavers' tint is the local ground's colour over it
	constexpr float PAVER_MEAN = 0.331f;
	// a pad's lights at night: green about its perimeter, every PAD_LIGHT_STEP
	// at most; yellow about its touchdown circle (pad.glsl's sizes)
	constexpr double PAD_LIGHT_STEP = 6.0, PAD_PERIM_INSET = 2.0, PAD_TD_RADIUS = 0.6 * 40.0;
}

void VBase::ReadPads ()
{
	DWORD n = oapiGetBasePadCount (hBase);
	for (DWORD i = 0; i < n; i++) {
		PADSPEC ps{};
		if (!oapiGetBasePadSpec (hBase, i, &ps) || !ps.marked) continue;
		PadGpu g{};
		float *v = g.v;
		double c = cos (ps.rot), s = sin (ps.rot);
		v[0] = (float)ps.pos.x, v[1] = (float)ps.pos.z, v[2] = (float)c, v[3] = (float)s;
		v[4] = (float)ps.scale, v[5] = (float)ps.shape, v[6] = (float)ps.number, v[7] = (float)ps.surface;
		v[8] = v[9] = v[10] = 1.0f;
		v[11] = (float)(i * 13 + 5);
		pads.push_back (g);
		// its lights: about the perimeter (the octagon's or the square's edges, inset), about the touchdown circle
		double sc = fabs (ps.scale), h = 40.0 * sc - PAD_PERIM_INSET * sc;
		auto put = [&](double x, double z, const float *col, float size) {
			lights.push_back ({ ps.pos + _V(c * x - s * z, 0.4, s * x + c * z), { col[0], col[1], col[2] }, size, vklamps::PAD });
		};
		const float green[3] = { 0.25f, 1.0f, 0.35f }, yellow[3] = { 1.0f, 0.78f, 0.2f };
		std::vector<std::pair<double, double>> corner;
		if (ps.shape == PADSHAPE_OCTAGON) {
			double t = h * tan (PI / 8.0);
			for (int k = 0; k < 8; k++) {
				double a = PI / 4.0 * k;
				double ca = cos (a), sa = sin (a);
				corner.push_back ({ h * ca - t * sa, h * sa + t * ca });
			}
		} else
			corner = { { h, h }, { -h, h }, { -h, -h }, { h, -h } };
		for (size_t k = 0; k < corner.size (); k++) {
			auto a = corner[k], b = corner[(k + 1) % corner.size ()];
			double len = std::hypot (b.first - a.first, b.second - a.second);
			int m = std::max (1, (int)ceil (len / (PAD_LIGHT_STEP * sc)));
			for (int j = 0; j < m; j++) {
				double f = (double)j / m;
				put (a.first + (b.first - a.first) * f, a.second + (b.second - a.second) * f, green, 0.8f);
			}
		}
		for (int k = 0; k < 16; k++) {
			double a = PI2 * k / 16;
			put (PAD_TD_RADIUS * sc * cos (a), PAD_TD_RADIUS * sc * sin (a), yellow, 0.8f);
		}
	}
}

void VBase::ReadMarks ()
{
	DWORD n = oapiGetBaseGroundMarks (hBase, nullptr, 0);
	std::vector<GROUNDMARKSPEC> s (n);
	if (n) oapiGetBaseGroundMarks (hBase, s.data (), n);
	for (DWORD i = 0; i < n; i++) {
		MarkGpu g{};
		float *v = g.v;
		v[0] = (float)s[i].pos.x, v[1] = (float)s[i].pos.z, v[2] = (float)cos (s[i].dir), v[3] = (float)sin (s[i].dir);
		v[4] = (float)s[i].halfLen, v[5] = (float)s[i].halfWid, v[6] = (float)s[i].type, v[7] = (float)s[i].surface;
		v[8] = v[9] = v[10] = 1.0f;
		v[11] = (float)(i * 11 + 7);
		marks.push_back (g);
	}
}

void VBase::CollectGroundMarks (std::vector<RunwayGpu> &rws, std::vector<PadGpu> &pd, std::vector<MarkGpu> &mk)
{
	rwFirst = (int)rws.size ();
	rwCount = std::max (0, std::min ((int)runways.size (), MAX_RUNWAYS - rwFirst));
	rws.insert (rws.end (), runways.begin (), runways.begin () + rwCount);
	// the pavers' tint: the ground's colour about the base (its tiles read in the background: until then grey)
	if (!padTint && !pads.empty ()) {
		double lng, lat;
		oapiGetBaseEquPos (hBase, &lng, &lat);
		float rgb[3];
		if (vksurf::DustColour (scene, oapiGetBasePlanet (hBase), lng, lat, rgb)) {
			padTint = true;
			for (PadGpu &g : pads)
				for (int k = 0; k < 3; k++) g.v[8 + k] = std::clamp (rgb[k] / PAVER_MEAN, 0.05f, 2.5f);
		}
	}
	padFirst = (int)pd.size ();
	padCount = std::max (0, std::min ((int)pads.size (), MAX_PADS - padFirst));
	pd.insert (pd.end (), pads.begin (), pads.begin () + padCount);
	markFirst = (int)mk.size ();
	markCount = std::max (0, std::min ((int)marks.size (), MAX_MARKS - markFirst));
	mk.insert (mk.end (), marks.begin (), marks.begin () + markCount);
}

VBase::~VBase ()
{
	if (lampTex) scene->ForgetLampMap (lampTex), scene->Client()->TexMgr()->Release (lampTex);
	if (bldBuf.buffer) {
		vkc::Context *c = scene->Client()->Ctx();
		vkc::Buffer b = bldBuf;
		c->DeferDestroy ([c, b]() mutable { c->DestroyBuffer (b); });
	}
}

void VBase::ReadBuildings ()
{
	// (ORBITER_VK_BASE_BUILDINGS=0: the core's geometry, as before - A/B)
	static const bool on = !getenv ("ORBITER_VK_BASE_BUILDINGS") || atoi (getenv ("ORBITER_VK_BASE_BUILDINGS"));
	DWORD n = on ? oapiGetBaseBuildings (hBase, nullptr, 0) : 0;
	if (!n) return;
	std::vector<BASEBUILDINGSPEC> specs (n);
	oapiGetBaseBuildings (hBase, specs.data(), n);
	vkcity::Kit *kit = scene->BaseKit ();
	// where the base stands: an atmosphere (pressurised modules where there is next to none), its soil
	OBJHANDLE hp = oapiGetBasePlanet (hBase);
	const ATMCONST *atm = oapiGetPlanetAtmConstants (hp);
	vkcity::BaseEnv env;
	env.vacuum = !atm || atm->p0 < 10e3;
	char pname[64];
	oapiGetObjectName (hp, pname, 64);
	env.insulated = !strcmp (pname, "Titan");
	{
		double lng, lat;
		oapiGetBaseEquPos (hBase, &lng, &lat);
		float rgb[3];
		vksurf::DustColour (scene, hp, lng, lat, rgb); // (its table's colour while the tiles are read)
		for (int k = 0; k < 3; k++) env.soil[k] = std::clamp (rgb[k], 0.03f, 0.9f);
		if (!strcmp (pname, "Earth")) env.region = vkcity::Kit::BaseRegion (lng, lat);
	}
	std::vector<std::pair<int, vkcity::BInst>> b;
	for (const BASEBUILDINGSPEC &s : specs) {
		vkcity::BInst inst{};
		int shape = kit->MakeBase (s, env, inst);
		b.push_back ({ shape, inst });
	}
	// their lamps at night (doors, airlocks, tunnels' ridges, obstruction lights; floodlights before hangars)
	{
		std::vector<vkcity::BaseLamp> lamps;
		for (auto &x : b) kit->BaseLights (x.first, x.second, lamps);
		size_t nf = 0;
		for (const vkcity::BaseLamp &l : lamps) {
			VECTOR3 p = _V(l.pos[0], l.pos[1], l.pos[2]);
			if (!l.flood) { lights.push_back ({ p, { l.col[0], l.col[1], l.col[2] }, l.size, vklamps::BUILDING }); continue; }
			Flood fl{};
			fl.pos = p, fl.dir = _V(l.dir[0], l.dir[1], l.dir[2]);
			for (int k = 0; k < 3; k++) fl.col[k] = l.col[k];
			fl.range = l.range, fl.umbra = l.umbra * RAD, fl.penumbra = l.penumbra * RAD, fl.kind = vklamps::BLDFLOOD;
			floods.push_back (fl), nf++;
		}
		if (!lamps.empty ()) {
			char nm[256];
			oapiGetObjectName (hBase, nm, 256);
			oapiWriteLogV ("VulkanClient: base %s: %zu lamps of its buildings (%zu floodlights)", nm, lamps.size () - nf, nf);
		}
	}
	std::stable_sort (b.begin(), b.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
	std::vector<vkcity::BInst> inst;
	for (size_t i = 0; i < b.size(); i++) {
		if (bldBatches.empty () || bldBatches.back().shape != b[i].first) bldBatches.push_back ({ b[i].first, (uint32_t)i, 0 });
		bldBatches.back().count++;
		inst.push_back (b[i].second);
	}
	vkc::Context *ctx = scene->Client()->Ctx();
	bldBuf = ctx->CreateBuffer (inst.size() * sizeof(vkcity::BInst), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
	memcpy (bldBuf.mapped, inst.data(), inst.size() * sizeof(vkcity::BInst));
	// the same as a mesh (parts under 16-bit indices)
	std::vector<VkMesh::Part> parts (1);
	for (auto &x : b) {
		if (parts.back().vtx.size() > 60000) parts.emplace_back ();
		VkMesh::Part &p = parts.back();
		kit->Expand (x.first, x.second, p.vtx, p.idx);
	}
	for (auto &p : parts) {
		p.mat.diffuse = { 0.8f, 0.8f, 0.8f, 1.0f };
		p.mat.specular = { 0.05f, 0.05f, 0.05f, 1.0f };
		p.pbr.roughness = 0.85f;
	}
	bldMesh.push_back (std::make_unique<VkMesh> (ctx, scene->Client()->TexMgr(), parts));
	// the core's groups of them: hidden (they stay its collision shapes, and other clients' look)
	for (auto &m : structures) m->AddUserFlagWhere (VkMesh::GRP_BUILDING, VkMesh::GRP_HIDDEN);
	for (auto &m : ground) m->AddUserFlagWhere (VkMesh::GRP_BUILDING, VkMesh::GRP_HIDDEN);
	char name[256];
	oapiGetObjectName (hBase, name, 256);
	oapiWriteLogV ("VulkanClient: base %s: %u buildings drawn by the client (%zu shapes)%s", name, (unsigned)n, bldBatches.size(),
		env.vacuum ? ", pressurised" : "");
}

namespace {
	// a train car's run from one end to the other (Train::MoveCabin, in closed form):
	// from 1 m/s, dx/dt = k x + 1 over the slow zone (x from the end), maxspeed
	// between, the same down to the far end
	struct TrainRun { double k, xa, ta, va, tc, T, D; };
	TrainRun MakeRun (const TRAINSPEC &s)
	{
		TrainRun r{};
		r.D = std::max (s.maxpos - s.minpos, 1.0);
		double zone = s.slowzone - s.minpos;
		r.k = zone > 1e-3 ? (s.maxspeed - 1.0) / zone : 0.0;
		r.xa = std::min (std::max (zone, 0.0), 0.5 * r.D);
		r.ta = r.k > 0.0 ? std::log (1.0 + r.k * r.xa) / r.k : 0.0;
		r.va = r.k > 0.0 ? 1.0 + r.k * r.xa : std::max (s.maxspeed, 1.0);
		r.tc = (r.D - 2.0 * r.xa) / r.va;
		r.T = 2.0 * r.ta + r.tc;
		return r;
	}
	double RunX (const TrainRun &r, double tau) // (distance from the start at time tau of the run)
	{
		auto acc = [&](double t) { return r.k > 0.0 ? std::expm1 (r.k * t) / r.k : t; };
		if (tau < r.ta) return acc (tau);
		if (tau < r.ta + r.tc) return r.xa + r.va * (tau - r.ta);
		return r.D - acc (std::max (r.T - tau, 0.0));
	}
	// the track's frame (Train::SetCabin): x across, y up, z along (yaw ph, pitch th)
	MATRIX3 TrackRot (double ph, double th)
	{
		double cp = cos (ph), sp = sin (ph), ct = cos (th), st = sin (th);
		return _M(cp, -sp * st, sp * ct,  0.0, ct, st,  -sp, -cp * st, cp * ct);
	}
	constexpr double TRAIN_KIT_H = 12.0;        // (the girder's rail height: blender_kit.py TRAIN_H)
	constexpr double BEAM_LEN = 150.0, MBEAM_LEN = 100.0; // (the spans' lengths as made)
}

VBase::Plain::Plain (OBJHANDLE hBase, bool thread): hp (oapiGetBasePlanet (hBase)), R (oapiGetSize (hp))
{
	oapiGetBaseEquPos (hBase, &lng0, &lat0);
	if (thread) tiles.reset (InitTileCache (32), ReleaseTileCache);
}

double VBase::Plain::Y (double x, double z) const
{
	// (the base frame's point on the planet: exact, as Base::Rel_EquPos - the tangent plane at the base)
	double sn = sin (lng0), cn = cos (lng0), st = sin (lat0), ct = cos (lat0);
	double px = R * ct * cn + x * st * cn - z * sn, py = R * st - x * ct, pz = R * ct * sn + x * st * sn + z * cn;
	double lng = atan2 (pz, px), lat = atan2 (py, std::sqrt (px * px + pz * pz));
	auto elev = [this] (double lng, double lat) { return tiles ? oapiSurfaceElevationEx (hp, lng, lat, 0, tiles.get ()) : oapiSurfaceElevation (hp, lng, lat); };
	return elev (lng, lat) - elev (lng0, lat0) + (R - std::sqrt (R * R + x * x + z * z));
}

double VBase::GroundY (double x, double z) const
{
	return heights ? heights->Y (x, z) : Plain (hBase, false).Y (x, z);
}

void VBase::ReadTrains ()
{
	DWORD n = oapiGetBaseTrains (hBase, nullptr, 0);
	if (!n) return;
	std::vector<TRAINSPEC> specs (n);
	oapiGetBaseTrains (hBase, specs.data(), n);
	VulkanClient *gc = scene->Client();
	const char *names[TR_N] = { "BaseKit\\train_hangrail_girder", "BaseKit\\train_hangrail_beam", "BaseKit\\train_hangrail_car",
		"BaseKit\\train_monorail_beam", "BaseKit\\train_monorail_car" };
	for (int i = 0; i < TR_N; i++)
		if (MESHHANDLE h = oapiLoadMeshGlobal (names[i])) trMesh[i] = std::make_unique<VkMesh> (gc->Ctx(), gc->TexMgr(), h);
	const float red[3] = { 1.0f, 0.1f, 0.06f };
	for (const TRAINSPEC &s : specs) {
		Train t{};
		t.s = s;
		VECTOR3 d = s.end2 - s.end1;
		t.len = length (d);
		if (t.len < 1.0) continue;
		t.dir = d / t.len;
		t.ph = atan2 (d.x, d.z), t.th = asin (std::clamp (d.y / t.len, -1.0, 1.0));
		MATRIX3 yaw = TrackRot (t.ph, 0.0), along = TrackRot (t.ph, t.th);
		if (s.type == TRAIN_HANGRAIL) {
			// portals about every 200 m (Train2::Activate), each on the ground there, its legs
			// up to the rail (straight from end to end, height up, as the core's); its two beams between
			int ng = (int)(t.len / 200.0) + 1;
			double span = t.len / ng;
			for (int i = 0; i <= ng; i++) {
				VECTOR3 p = s.end1 + d * ((double)i / ng);
				double rail = p.y + s.height;
				p.y = GroundY (p.x, p.z);
				double f = std::max (rail - p.y + 1.2, 6.0) / (TRAIN_KIT_H + 1.2);
				trStatic.push_back ({ TR_GIRDER, Mat4::FromRotTrans (yaw, p) * Mat4::Scale (1.0, f, 1.0) });
				lights.push_back ({ p + _V(0, (TRAIN_KIT_H + 4.3) * f, 0), { red[0], red[1], red[2] }, 0.8f, vklamps::TRAIN });
				if (i < ng) trStatic.push_back ({ TR_BEAM, Mat4::FromRotTrans (along, s.end1 + d * ((double)i / ng) + _V(0, s.height, 0)) * Mat4::Scale (1.0, 1.0, span / BEAM_LEN) });
			}
		} else {
			// the guideway on the ground: spans between its heights every ~50 m (the core's
			// straight line from end to end would be buried where the ground rises)
			int nb = std::max (1, (int)ceil (t.len / 50.0));
			t.step = t.len / nb;
			for (int i = 0; i <= nb; i++) {
				VECTOR3 p = s.end1 + t.dir * (t.step * i);
				t.gy.push_back (GroundY (p.x, p.z));
			}
			for (int i = 0; i < nb; i++) {
				VECTOR3 p = s.end1 + t.dir * (t.step * i);
				p.y = t.gy[i];
				double rise = t.gy[i + 1] - t.gy[i], hl = t.step * cos (t.th);
				double seg = std::sqrt (hl * hl + rise * rise);
				trStatic.push_back ({ TR_MBEAM, Mat4::FromRotTrans (TrackRot (t.ph, atan2 (rise, hl)), p) * Mat4::Scale (1.0, 1.0, seg / MBEAM_LEN) });
			}
		}
		trains.push_back (t);
		oapiWriteLogV ("VulkanClient:   train %d: %.0f m from (%.1f %.1f %.1f), rail %.1f m up, cars %.0f-%.0f m, %.0f m/s", s.type, t.len,
			s.end1.x, s.end1.y, s.end1.z, s.height, s.minpos, s.maxpos, s.maxspeed);
	}
	for (auto &m : structures) m->AddUserFlagWhere (VkMesh::GRP_TRAIN, VkMesh::GRP_HIDDEN);
	for (auto &m : ground) m->AddUserFlagWhere (VkMesh::GRP_TRAIN, VkMesh::GRP_HIDDEN);
	char name[256];
	oapiGetObjectName (hBase, name, 256);
	oapiWriteLogV ("VulkanClient: base %s: %zu trains drawn by the client", name, trains.size ());
}

void VBase::TrainCars (double t, std::vector<TrainCar> &cars) const
{
	for (const Train &tr : trains) {
		const TRAINSPEC &s = tr.s;
		TrainRun r = MakeRun (s);
		double ph = fmod (std::max (t, 0.0), 2.0 * r.T);
		bool fwd = ph < r.T;
		double d0 = fwd ? s.minpos + RunX (r, ph) : s.maxpos - RunX (r, ph - r.T);
		auto car = [&](double d, double side, double y, bool ahead, int mesh, double lampZ, double lampY) {
			VECTOR3 p = s.end1 + tr.dir * d + _V(cos (tr.ph), 0, -sin (tr.ph)) * side + _V(0, y, 0);
			double th = tr.th;
			if (!tr.gy.empty ()) { // (on the guideway's ground)
				double u = std::clamp (d / tr.step, 0.0, (double)tr.gy.size () - 1.001);
				int i = (int)u;
				p.y = tr.gy[i] + (tr.gy[i + 1] - tr.gy[i]) * (u - i) + y;
				th = atan2 (tr.gy[i + 1] - tr.gy[i], tr.step * cos (tr.th));
			}
			// (its front the way it goes: the white lamps ahead, the red ones behind)
			MATRIX3 R = ahead ? TrackRot (tr.ph, th) : TrackRot (tr.ph + PI, -th);
			cars.push_back ({ mesh, Mat4::FromRotTrans (R, p), lampZ, lampY });
		};
		if (s.type == TRAIN_HANGRAIL) {
			car (d0, 2.5, s.height, fwd, TR_HCAR, 6.05, -2.0);
			car (s.minpos + s.maxpos - d0, -2.5, s.height, !fwd, TR_HCAR, 6.05, -2.0); // (the other: from the far end)
		} else
			car (d0, 0.0, 0.0, fwd, TR_MCAR, 10.05, 2.0);
	}
}

float VBase::BaseHour () const
{
	// the windows' hour: local solar time on Earth; elsewhere the crews' shifts (the mission's clock)
	OBJHANDLE hp = oapiGetBasePlanet (hBase);
	char pname[64];
	oapiGetObjectName (hp, pname, 64);
	if (strcmp (pname, "Earth") != 0) return (float)fmod (oapiGetSimMJD () * 24.0, 24.0);
	OBJHANDLE hSun = scene->Sun ();
	if (!hSun) return 12.0f;
	MATRIX3 Rp;
	oapiGetRotationMatrix (hp, &Rp);
	VECTOR3 gp, sp;
	oapiGetGlobalPos (hp, &gp), oapiGetGlobalPos (hSun, &sp);
	VECTOR3 sun = tmul (Rp, sp - gp);
	double lng, lat;
	oapiGetBaseEquPos (hBase, &lng, &lat);
	return (float)fmod (12.0 + (lng - atan2 (sun.z, sun.x)) * 12.0 / PI + 48.0, 24.0);
}

namespace {
	std::string BaseLower (std::string t) { for (auto &c : t) c = (char)tolower ((unsigned char)c); return t; }
	std::string Trim (const std::string &t)
	{
		size_t a = t.find_first_not_of (" \t\r"), b = t.find_last_not_of (" \t\r");
		return a == std::string::npos ? std::string () : t.substr (a, b - a + 1);
	}
}

void VBase::ReadLights (const std::string &src, const std::string *own)
{
	// the base's configuration: the text it was made from ([basebuilder] a
	// stock base's file, or a save's base - a file found by Name would be the
	// stock one for an edited base, none for a new one)
	auto vec = [](std::istringstream &ss) { VECTOR3 v{}; ss >> v.x >> v.y >> v.z; return v; };
	if (!src.empty ()) {
		std::istringstream f (src);
		std::string line, block;
		VECTOR3 e1{}, e2{};
		double width = 0.0, size = 1.0;
		int count = 0;
		float col[3] = { 1, 1, 1 };
		while (std::getline (f, line)) {
			std::istringstream ss (line);
			std::string tag;
			if (!(ss >> tag)) continue;
			tag = BaseLower (tag);
			if (tag == "runwaylights" || tag == "beaconarray") {
				block = tag, width = 0.0, count = 0, size = 1.0, col[0] = col[1] = col[2] = 1.0f;
			} else if (block.empty ()) {
				continue;
			} else if (tag == "end1") e1 = vec (ss);
			else if (tag == "end2") e2 = vec (ss);
			else if (tag == "width") ss >> width;
			else if (tag == "count") ss >> count;
			else if (tag == "size") ss >> size;
			else if (tag == "col") ss >> col[0] >> col[1] >> col[2];
			else if (tag == "end") {
				VECTOR3 d = e2 - e1;
				double len = length (d);
				if (block == "runwaylights" && len > 0.0) {
					// edge lights every 60 m (white), threshold lights (green, red)
					VECTOR3 u = d / len, side = unit (crossp (u, _V(0, 1, 0))) * (0.5 * width + 2.0);
					for (double t = 0.0; t <= len; t += 60.0)
						for (int k = -1; k <= 1; k += 2)
							lights.push_back ({ e1 + u * t + side * k + _V(0, 6, 0), { 1.0f, 0.95f, 0.8f }, 1.2f, vklamps::RUNWAY });
					for (int k = -8; k <= 8; k++) {
						VECTOR3 a = side * (k / 8.0);
						lights.push_back ({ e1 + a + _V(0, 6, 0), { 0.2f, 1.0f, 0.3f }, 1.2f, vklamps::RUNWAY });
						lights.push_back ({ e2 + a + _V(0, 6, 0), { 1.0f, 0.15f, 0.1f }, 1.2f, vklamps::RUNWAY });
					}
				} else if (block == "beaconarray" && count > 0) {
					for (int i = 0; i < count; i++)
						lights.push_back ({ e1 + d * (count > 1 ? (double)i / (count - 1) : 0.0) + _V(0, 6, 0), { col[0], col[1], col[2] }, (float)size, vklamps::BEACON });
				}
				block.clear ();
			}
		}
	}
	// floodlights (Vulkan client additions): FLOODLIGHT x y z dx dy dz range r g b umbra penumbra [deg]
	// (FLOODLIGHTH: y its height above the ground there);
	// lamps of the bases' kit assets (Utils/BaseKit/kitlights.py): LIGHT x h z r g b size (h above
	// the ground there), LIGHTABS x y z r g b size (base frame: a floating base's)
	// ([basebuilder] a saved base's own lights, else Config/VK/Bases/<Name>.cfg)
	std::unique_ptr<std::istream> fp;
	if (own) fp = std::make_unique<std::istringstream> (*own);
	else {
		std::string vk = std::string ("Config/VK/Bases/") + name + ".cfg";
		for (auto &c : vk) if (c == ' ') c = '_';
		fp = std::make_unique<std::ifstream> (vk);
	}
	std::istream &f = *fp;
	std::string line;
	while (std::getline (f, line)) {
		if (auto c = line.find (';'); c != std::string::npos) line.resize (c);
		std::istringstream ss (line);
		std::string tag;
		if (!(ss >> tag)) continue;
		tag = BaseLower (tag);
		if (tag == "light" || tag == "lightabs") {
			Light l{};
			l.kind = vklamps::LIGHT;
			l.pos = vec (ss);
			ss >> l.col[0] >> l.col[1] >> l.col[2] >> l.size;
			if (!ss) continue;
			if (tag == "light") l.pos.y += GroundY (l.pos.x, l.pos.z); // (h above the ground there)
			lights.push_back (l);
			continue;
		}
		// LAMPROW x1 z1 x2 z2 step h lux r g b: a row of street lamps, h above the ground
		if (tag == "lamprow") {
			double x1, z1, x2, z2, step, h, lux;
			float c[3];
			ss >> x1 >> z1 >> x2 >> z2 >> step >> h >> lux >> c[0] >> c[1] >> c[2];
			if (!ss || step < 5.0 || h < 1.0) continue;
			int m = std::min (std::max (1, (int)(std::hypot (x2 - x1, z2 - z1) / step + 0.5)), 200);
			for (int i = 0; i <= m; i++) {
				double x = x1 + (x2 - x1) * i / m, z = z1 + (z2 - z1) * i / m;
				lights.push_back ({ _V(x, GroundY (x, z) + h, z), { c[0], c[1], c[2] }, 1.0f, vklamps::LIGHT });
				lights.back ().lux = (float)lux;
			}
			continue;
		}
		// LAMPAREA x z dir[deg] length width lux r g b: ground lit evenly from masts about it (dir: of its length, from x to z)
		if (tag == "lamparea") {
			vklamps::GroundArea a{};
			double lux;
			float c[3];
			ss >> a.x >> a.z >> a.dir >> a.halfLen >> a.halfWid >> lux >> c[0] >> c[1] >> c[2];
			if (!ss) continue;
			a.dir *= RAD, a.halfLen *= 0.5, a.halfWid *= 0.5, a.edge = 25.0;
			for (int k = 0; k < 3; k++) a.lux[k] = (float)lux * c[k];
			areas.push_back (a);
			int nu = std::max (1, (int)(a.halfLen / 40.0 + 0.5));
			for (int side = -1; side <= 1; side += 2)
				for (int i = 0; i < nu; i++) {
					double u = a.halfLen * ((2.0 * i + 1.0) / nu - 1.0), v = side * a.halfWid;
					double x = a.x + u * cos (a.dir) - v * sin (a.dir), z = a.z + u * sin (a.dir) + v * cos (a.dir);
					lights.push_back ({ _V(x, GroundY (x, z) + 14.0, z), { c[0], c[1], c[2] }, 1.3f, vklamps::LIGHT });
				}
			continue;
		}
		if (tag != "floodlight" && tag != "floodlighth") continue;
		Flood fl{};
		fl.kind = vklamps::FLOOD;
		fl.pos = vec (ss), fl.dir = vec (ss);
		ss >> fl.range >> fl.col[0] >> fl.col[1] >> fl.col[2] >> fl.umbra >> fl.penumbra;
		if (!ss) continue;
		if (tag == "floodlighth") fl.pos.y += GroundY (fl.pos.x, fl.pos.z); // (FLOODLIGHTH: h above the ground there, as LIGHT)
		fl.dir = unit (fl.dir), fl.umbra *= RAD, fl.penumbra *= RAD;
		floods.push_back (fl);
	}
}

// the lamps' models seen from the camera (groups: which of the mesh's); false: none
bool VBase::LampsShown (std::vector<uint8_t> &groups) const
{
	if (!lampMesh) return false;
	VECTOR3 gpos, cam = scene->CameraPos (), p;
	scene->ObservedPos (hBase, gpos);
	if (length (gpos - cam) > LAMP_MESH_RANGE) return false;
	MATRIX3 grot;
	oapiGetRotationMatrix (hBase, &grot);
	p = tmul (grot, cam - gpos);
	groups.resize (lampSeen.size ());
	for (size_t i = 0; i < lampSeen.size (); i++) groups[i] = lampSeen[i].r <= 0.0 || length (p - lampSeen[i].c) < lampSeen[i].r;
	return true;
}

std::map<OBJHANDLE, VBase::Surveyed> VBase::surveyed;

void VBase::MakeLamps ()
{
	std::vector<vklamps::Lamp> l;
	for (const Light &x : lights) {
		vklamps::Lamp a;
		a.pos = x.pos, a.kind = (vklamps::Kind)x.kind;
		memcpy (a.col, x.col, sizeof(a.col));
		l.push_back (a);
	}
	for (const Flood &x : floods) {
		vklamps::Lamp a;
		a.pos = x.pos, a.dir = x.dir, a.flood = true, a.kind = (vklamps::Kind)x.kind;
		memcpy (a.col, x.col, sizeof(a.col));
		l.push_back (a);
	}
	if (l.empty ()) return;
	std::vector<vklamps::Solid> s;
	for (auto &m : ground) s.push_back ({ m.get (), nullptr });
	for (auto &m : structures) s.push_back ({ m.get (), nullptr });
	for (auto &m : bldMesh) s.push_back ({ m.get (), nullptr });
	for (auto &t : trStatic) if (trMesh[t.first]) s.push_back ({ trMesh[t.first].get (), &t.second });
	// (the survey's rays through the base's meshes and its lamps' models: 15 ms
	// and more, on a thread; until then it has none. Kept for when the base
	// comes into view again, unless it or its ground was edited)
	const Surveyed &k = surveyed[hBase];
	const DWORD tg = oapiGetTerrainEditGeneration (oapiGetBasePlanet (hBase));
	const bool same = k.name == name && k.revision == revision && k.ground == tg && k.asked.size () == l.size () &&
		std::equal (l.begin (), l.end (), k.asked.begin (), [](const vklamps::Lamp &a, const vklamps::Lamp &b) {
			return a.kind == b.kind && a.pos.x == b.pos.x && a.pos.y == b.pos.y && a.pos.z == b.pos.z && !memcmp (a.col, b.col, sizeof(a.col)); });
	lights.swap (askedLights), floods.swap (askedFloods);
	lampJob = std::async (std::launch::async, [same, l, s = std::move (s), known = same ? k.lamps : std::vector<vklamps::Lamp> (), plain = Plain (hBase, true), ctx = scene->Client()->Ctx(),
		sv = Surveyed { name, revision, tg, l, {} }] () mutable {
		LampJob j;
		if (same) l = std::move (known);
		else vklamps::Survey (l, s, [&plain](double x, double z) { return plain.Y (x, z); });
		sv.lamps = l;
		std::vector<VkMesh::Part> parts = vklamps::Build (l, j.seen);
		if (!parts.empty ()) j.mesh = std::make_unique<VkMesh::Upload> (ctx, std::move (parts));
		j.lamps = std::move (l), j.surveyed = std::move (sv);
		return j;
	});
}

void VBase::TakeLamps (bool wait)
{
	if (!lampJob.valid () || !wait && lampJob.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
	LampJob j = lampJob.get ();
	const std::vector<vklamps::Lamp> &l = j.lamps;
	surveyed[hBase] = std::move (j.surveyed);
	lampSeen = std::move (j.seen);
	lights.swap (askedLights), floods.swap (askedFloods);
	const size_t nl = lights.size (), nf = floods.size ();
	std::vector<Light> li;
	std::vector<Flood> fl;
	for (size_t i = 0; i < nl; i++) if (!l[i].drop) li.push_back (lights[i]), li.back ().pos = l[i].pos, li.back ().pull = (float)l[i].pull,
		li.back ().low = vklamps::Enabled () && l[i].pos.y - l[i].top < 1.5 ? (float)std::max (l[i].pos.y - l[i].top, 0.05) : 0.0f;
	for (size_t i = 0; i < nf; i++) if (!l[nl + i].drop) fl.push_back (floods[i]), fl.back ().pos = l[nl + i].pos;
	lights.swap (li), floods.swap (fl);
	if (j.mesh) lampMesh = std::make_unique<VkMesh> (scene->Client()->Ctx(), scene->Client()->TexMgr(), std::move (*j.mesh));
	vklamps::Log (name, l);
}

void VBase::RoadLamps ()
{
	if (!vklamps::MapEnabled ()) return;
	const float WARM[3] = { 1.0f, 0.88f, 0.7f };
	constexpr double STEP = 45.0, HEIGHT = 8.0, BESIDE = 25.0;
	constexpr size_t MOST = 300;
	// (a lamp there already: one that lights the ground, not a warning light)
	auto lampAt = [&](double x, double z) {
		for (const Light &l : lights)
			if (l.kind == vklamps::LIGHT && l.col[2] > 0.35f * l.col[0] && std::hypot (l.pos.x - x, l.pos.z - z) < BESIDE) return true;
		return false;
	};
	size_t made = 0;
	for (const MarkGpu &m : marks) {
		const float *v = m.v; // (centre x, z; cos, sin; half length, half width; type)
		if ((int)v[6] != GROUNDMARK_ROAD) { // the ground about its pieces
			areas.push_back ({ v[0], v[1], atan2 (v[3], v[2]), v[4], v[5], { 4.0f * WARM[0], 4.0f * WARM[1], 4.0f * WARM[2] }, 15.0 });
			continue;
		}
		int n = std::max (1, (int)(2.0 * v[4] / STEP + 0.5));
		for (int i = 0; i < n && made < MOST; i++) {
			double u = v[4] * ((2.0 * i + 1.0) / n - 1.0), s = (i & 1 ? -1.0 : 1.0) * (v[5] + 1.0);
			double x = v[0] + u * v[2] - s * v[3], z = v[1] + u * v[3] + s * v[2];
			if (lampAt (x, z)) continue;
			lights.push_back ({ _V(x, GroundY (x, z) + HEIGHT, z), { WARM[0], WARM[1], WARM[2] }, 1.0f, vklamps::LIGHT });
			lights.back ().lux = 13.0f;
			made++;
		}
	}
	for (const PadGpu &p : pads) {
		const float *v = p.v;
		double h = 40.0 * fabs (v[4]);
		areas.push_back ({ v[0], v[1], atan2 (v[3], v[2]), h, h, { 12.0f, 11.4f, 10.2f }, 20.0 });
	}
}

void VBase::MakeLampMap ()
{
	if (lampJob.valid ()) return;
	// (the walls the floodlights meet: once their meshes can be asked, threads prepare them)
	if (!floods.empty ())
		for (auto *v : { &ground, &structures, &bldMesh })
			for (auto &m : *v) if (!m->HitsReady ()) return;
	lampMapMade = true;
	std::vector<vklamps::GroundLamp> gl;
	for (const Light &l : lights) {
		if (l.kind != vklamps::LIGHT && l.kind != vklamps::BUILDING) continue;
		float hi = std::max (l.col[0], std::max (l.col[1], l.col[2])), lo = std::min (l.col[0], std::min (l.col[1], l.col[2]));
		if (lo < 0.35f * hi) continue; // (warning and marker lights)
		double h = l.pos.y - GroundY (l.pos.x, l.pos.z);
		if (h < 1.0 || h > 16.0) continue; // (on a roof, a mast)
		// (its glow's 2000 cd, thrown wide: 1200 downwards)
		float lux = l.lux > 0.0f ? l.lux : (float)std::min (1200.0 * l.size / (h * h), 16.0);
		gl.push_back ({ l.pos.x, l.pos.z, h, { lux * l.col[0], lux * l.col[1], lux * l.col[2] } });
	}
	// what the floodlit walls throw back: where each flood's beam meets one
	std::vector<vklamps::GroundWall> gw;
	VECTOR3 gp;
	MATRIX3 gr;
	scene->ObservedPos (hBase, gp);
	oapiGetRotationMatrix (hBase, &gr);
	for (const Flood &f : floods) {
		VECTOR3 n;
		double t, reach = f.range / 5.0;
		if (!RayHit (gp + mul (gr, f.pos + f.dir * 1.5), mul (gr, f.dir), 2.0 * reach, t, n)) continue;
		n = tmul (gr, n);
		if (dotp (n, f.dir) > 0.0) n = -n;
		if (n.y > 0.7) continue; // (a floor)
		VECTOR3 p = f.pos + f.dir * (t + 1.5);
		double lux = 1.27e5 * FLOOD_IRRADIANCE * f.col[1] * std::min (1.0, reach * reach / (t * t)), r = std::min (t * tan (0.35 * f.penumbra), 60.0);
		gw.push_back ({ p, n, 0.5 * lux * PI * r * r, std::max (p.y - GroundY (p.x, p.z), 3.0) });
	}
	// (some 1000 x 1000 texels, on a thread)
	lampMapJob = std::async (std::launch::async, [gl = std::move (gl), gw = std::move (gw), areas = areas, plain = Plain (hBase, true)] {
		const auto t0 = std::chrono::steady_clock::now ();
		LampMapJob j;
		vklamps::MakeGroundMap (gl, areas, gw, [&plain](double x, double z) { return plain.Y (x, z); }, j.map);
		if (j.map.n) vklamps::Groups (gl, areas, gw, j.at, j.flux);
		j.lamps = gl.size (), j.walls = gw.size ();
		j.ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ();
		return j;
	});
}

void VBase::TakeLampMap (bool wait)
{
	if (!lampMapJob.valid () || !wait && lampMapJob.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
	LampMapJob j = lampMapJob.get ();
	const vklamps::GroundMap &m = j.map;
	if (!m.n) return;
	lampTex = scene->Client()->TexMgr()->CreateRGBAHalf (m.n, m.n, m.px.data ());
	lampRef = { lampTex, hBase, m.x, m.z, m.size, 0.0f };
	std::copy (j.at, j.at + 4, lampRef.at), std::copy (j.flux, j.flux + 4, lampRef.flux);
	oapiWriteLogV ("VulkanClient: base %s: the ground lit by %zu lamps, %zu areas and %zu floodlit walls (%u texels, %.0f m; %.0f ms)", name.c_str (), j.lamps, areas.size (), j.walls, m.n, m.size, j.ms);
}

void VBase::CollectLampMap (LampMapRef &ref, double &nearest)
{
	if (!vklamps::MapEnabled ()) return;
	float night = NightFactor ();
	if (night <= 0.0f) return;
	VECTOR3 gpos;
	scene->ObservedPos (hBase, gpos);
	double d = length (gpos - scene->CameraPos ());
	if (d > 60e3 || d >= nearest) return;
	const bool now = scene->MakeNow ();
	TakeLamps (now);
	if (!lampMapMade) MakeLampMap ();
	TakeLampMap (now);
	if (!lampTex) return;
	nearest = d;
	ref = lampRef, ref.night = night;
}

bool VBase::Night () const
{
	// lights on when the sun is below a few degrees above the horizon
	return NightFactor () > 0.5f;
}

float VBase::NightFactor () const
{
	// (the sine of the sun's elevation: lit windows fading in from 6 degrees to
	// the horizon, half at 3 - the lights' switch)
	OBJHANDLE hSun = scene->Sun ();
	if (!hSun) return 0.0f;
	VECTOR3 gpos, sp, pp;
	oapiGetGlobalPos (hBase, &gpos);
	oapiGetGlobalPos (hSun, &sp);
	oapiGetGlobalPos (oapiGetBasePlanet (hBase), &pp);
	double s = dotp (unit (gpos - pp), unit (sp - gpos));
	double t = std::clamp ((0.10 - s) / 0.10, 0.0, 1.0);
	return (float)(t * t * (3.0 - 2.0 * t));
}

void VBase::CollectLights (std::vector<LightSource> &out)
{
	if (floods.empty () || !Night ()) return;
	VECTOR3 gpos, cam = scene->CameraPos ();
	MATRIX3 grot;
	scene->ObservedPos (hBase, gpos);
	oapiGetRotationMatrix (hBase, &grot);
	for (const Flood &fl : floods) {
		LightSource l{};
		l.pos = gpos + mul (grot, fl.pos);
		if (length (l.pos - cam) > fl.range + 10e3) continue;
		l.dir = mul (grot, fl.dir);
		l.spot = true;
		l.range = fl.range;
		l.att[0] = 1.0, l.att[1] = 0.0, l.att[2] = 1.0 / (0.04 * fl.range * fl.range);
		l.umbra = fl.umbra, l.penumbra = fl.penumbra;
		for (int k = 0; k < 3; k++) l.col[k] = (float)(FLOOD_IRRADIANCE * fl.col[k]);
		out.push_back (l);
	}
}

void VBase::Render (RenderPass pass)
{
	VECTOR3 gpos;
	MATRIX3 grot;
	scene->ObservedPos (hBase, gpos);
	oapiGetRotationMatrix (hBase, &grot);
	Mat4 mv = scene->ModelView (gpos, grot);
	scene->Sunlight (gpos);
	scene->SetObjectFill (scene->GroundFill (gpos));
	Mat4 pulled = Mat4::Scale (1.0 - GROUND_DEPTH_PULL, 1.0 - GROUND_DEPTH_PULL, 1.0 - GROUND_DEPTH_PULL) * mv;
	scene->SetObjectNight (NightFactor ()); // (night maps: windows lit as it gets dark)
	scene->SetBaseObject (true);
	scene->SetBaseGround (true, rwFirst, rwCount, padFirst, padCount, markFirst, markCount); // (runways, pads, roads, patches: the pavement's grain below their texels; their markings)
	for (auto &m : ground) scene->DrawMesh (m.get(), pulled, pass);
	scene->SetBaseGround (false);
	for (auto &m : structures) scene->DrawMesh (m.get(), mv, pass);
	std::vector<TrainCar> cars;
	if (!trains.empty ()) {
		TrainCars (oapiGetSimTime (), cars);
		for (auto &st : trStatic) if (trMesh[st.first]) scene->DrawMesh (trMesh[st.first].get(), mv * st.second, pass);
		for (auto &c : cars) if (trMesh[c.mesh]) scene->DrawMesh (trMesh[c.mesh].get(), mv * c.model, pass);
	}
	scene->SetObjectNight (1.0f);
	// (its lamps' posts and masts: thinner than a pixel far off)
	std::vector<uint8_t> lampVis;
	if (LampsShown (lampVis)) scene->DrawMesh (lampMesh.get(), mv, pass, nullptr, &lampVis);
	scene->SetBaseObject (false);
	// the generic buildings (drawn by the client)
	if (!bldBatches.empty () && pass != RenderPass::Transparent) {
		vkcity::Kit *kit = scene->BaseKit ();
		float hour = BaseHour ();
		for (const BldBatch &bb : bldBatches) {
			const vkcity::Kit::Range &r = kit->Indices (bb.shape);
			scene->DrawBuildings (kit->VertexBuffer(), kit->IndexBuffer(), r.first, r.count, bldBuf.buffer,
				(VkDeviceSize)bb.first * Scene::BUILDING_INSTANCE, bb.count, pass, mv, kit->Set(), hour, true);
		}
		if (pass == RenderPass::Depth) for (auto &m : bldMesh) scene->AddMeshRT (m.get(), mv, true);
	}
	// lights at night: glows (floodlights larger, and brighter towards their beam)
	if (pass == RenderPass::Transparent && (!lights.empty () || !floods.empty ()) && Night ()) {
		std::vector<PVtx> v;
		auto glow = [&](const VECTOR3 &bp, const float *c, double size, float bright, double pull = 0.0, double low = 0.0) {
			VECTOR3 vp = scene->ViewPos (gpos + mul (grot, bp));
			if (pull > 0.0) vp = vp * (1.0 - std::min (pull / std::max (length (vp), 1e-3), 0.5));
			if (vp.z <= 0.0) return;
			// (a few pixels at least; near, at most a few more: a glare, not a
			// ball of fog metres across in front of the lamp; the same on the
			// image at any zoom)
			double fy = std::max (std::fabs (scene->ProjY ()), 1e-3);
			float h = (float)std::clamp (size, vp.z * LIGHT_GLOW_MIN_NDC / fy, vp.z * LIGHT_GLOW_MAX_NDC / fy);
			// (a lamp low over the ground: its glare a little higher, a few pixels:
			// the ground before it cut its lower half off)
			if (low > 0.0 && 0.9 * h > low) vp += scene->ViewPos (gpos + mul (grot, bp + _V(0, 0.9 * h - low, 0))) - scene->ViewPos (gpos + mul (grot, bp));
			float x = (float)vp.x, y = (float)vp.y, z = (float)vp.z;
			// (bright is the lamp's intensity [cd], the glow its point spread)
			bright = Scene::PointGlow (bright, h);
			bright *= scene->Held (bright, Scene::HELD_LAMP);
			float r = c[0] * bright, g = c[1] * bright, b = c[2] * bright;
			PVtx q[4] = {
				{ x - h, y - h, z, 0.0f, 0.0f, r, g, b, 1 }, { x + h, y - h, z, 1.0f, 0.0f, r, g, b, 1 },
				{ x + h, y + h, z, 1.0f, 1.0f, r, g, b, 1 }, { x - h, y + h, z, 0.0f, 1.0f, r, g, b, 1 } };
			v.insert (v.end(), { q[0], q[1], q[2], q[0], q[2], q[3] });
		};
		// (runway and approach lights about 2000 cd; headlamps
		// towards the viewer about 1000 cd, tail lamps 10; floods 2000 cd
		// side on, 2e5 cd in the beam)
		// (the lamps low over the ground raised a little with the distance, a
		// thousandth of it: under the far terrain's coarser tiles they were lost)
		const VECTOR3 camB = tmul (grot, scene->CameraPos () - gpos);
		// (not in the surroundings a ship reflects: a lamp's few cm as large as the
		// probe's glows are, and seen from the ship alone - the runway about a
		// glider was green all over, from the threshold's lamps beside it)
		const bool small = !scene->InProbe () || scene->InView ();
		for (const Light &l : lights) {
			if (!small) break;
			VECTOR3 p = l.pos;
			if (l.low > 0.0f)
				p.y += std::clamp ((length (p - camB) - 400.0) * 1e-3, 0.0, 5.6);
			glow (p, l.col, l.size, 2000.0f, l.pull, l.low);
		}
		const float carWhite[3] = { 1.0f, 0.95f, 0.85f }, carRed[3] = { 1.0f, 0.1f, 0.06f };
		for (auto &c : cars) { // (the cars' head and tail lamps)
			if (!small) break;
			glow (c.model.TransformPoint (_V(0, c.lampY, c.lampZ)), carWhite, 0.5, 1000.0f);
			glow (c.model.TransformPoint (_V(0, c.lampY, -c.lampZ)), carRed, 0.4, 10.0f);
		}
		VECTOR3 cam = scene->CameraPos ();
		for (const Flood &fl : floods) {
			VECTOR3 toCam = unit (cam - (gpos + mul (grot, fl.pos)));
			double f = dotp (toCam, mul (grot, fl.dir)), facing = std::max (0.0, f);
			// (nothing through its housing, from behind)
			double side = vklamps::Enabled () ? std::clamp ((f + 0.15) / 0.3, 0.0, 1.0) : 1.0;
			if (side > 0.0) glow (fl.pos, fl.col, 3.0 + 6.0 * facing, (float)(2000.0 * side + 2e5 * facing * facing), vklamps::Enabled () ? 0.1 : 0.0);
		}
		scene->DrawBillboards (scene->GlowTex (), true, v.data (), v.size ());
	}
}

bool VBase::RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n)
{
	VECTOR3 gpos;
	MATRIX3 grot;
	scene->ObservedPos (hBase, gpos);
	oapiGetRotationMatrix (hBase, &grot);
	auto get = [](const std::unique_ptr<VkMesh> &p, const VkMesh *&m, Mat4 &xf) { m = p.get(), xf = Mat4::Identity (); return true; };
	double t1, t2;
	VECTOR3 n1, n2;
	bool h1 = MeshesRayHit (ground, get, gpos, grot, o, d, maxDist, t1, n1);
	bool h2 = MeshesRayHit (structures, get, gpos, grot, o, d, h1 ? t1 : maxDist, t2, n2);
	double t3;
	VECTOR3 n3;
	bool h3 = MeshesRayHit (bldMesh, get, gpos, grot, o, d, h2 ? t2 : h1 ? t1 : maxDist, t3, n3);
	if (h3) t = t3, n = n3;
	else if (h2) t = t2, n = n2;
	else if (h1) t = t1, n = n1;
	return h1 || h2 || h3;
}

void VBase::RenderShadow (ShadowMap &sm)
{
	VECTOR3 gpos;
	MATRIX3 grot;
	scene->ObservedPos (hBase, gpos);
	oapiGetRotationMatrix (hBase, &grot);
	Mat4 model = Mat4::FromRotTrans (grot, gpos - sm.Centre());
	for (auto &m : structures) sm.DrawMesh (m.get(), model);
	for (auto &m : bldMesh) sm.DrawMesh (m.get(), model);
	std::vector<uint8_t> lampVis;
	if (LampsShown (lampVis)) sm.DrawMesh (lampMesh.get(), model, nullptr, &lampVis);
	if (!trains.empty ()) {
		for (auto &st : trStatic) if (trMesh[st.first]) sm.DrawMesh (trMesh[st.first].get(), model * st.second);
		std::vector<TrainCar> cars;
		TrainCars (oapiGetSimTime (), cars);
		for (auto &c : cars) if (trMesh[c.mesh]) sm.DrawMesh (trMesh[c.mesh].get(), model * c.model);
	}
}

// ======================================================================

void VPlanet::RenderShadow (ShadowMap &sm)
{
	// terrain casts only into maps near the surface
	if (surface && camDist < size + 50e3) surface->RenderShadow (sm);
	for (auto &b : bases) b->RenderShadow (sm);
	if (gallery) gallery->RenderShadow (sm);
	if (field) field->RenderShadow (sm);
	if (cities) cities->RenderShadow (sm);
}

void VPlanet::UpdateBases ()
{
	DWORD n = oapiGetBaseCount (hObj);
	// [basebuilder] bases edited or deleted: their visuals dropped (an edited
	// base is a new object, its handle may be an old one's address: the
	// revision tells); not touched if gone (the core frees it soon after)
	DWORD gen = oapiGetBaseGeneration (hObj);
	if (gen != baseGen) {
		baseGen = gen;
		coming.reset (); // (begun: from the start again)
		for (auto it = bases.begin (); it != bases.end (); ) {
			OBJHANDLE hb = (*it)->Handle ();
			bool live = false;
			for (DWORD i = 0; i < n && !live; i++) live = oapiGetBaseByIndex (hObj, i) == hb;
			if (live && oapiGetBaseRevision (hb) == (*it)->Revision ()) { ++it; continue; }
			rebuiltBases.push_back ((*it)->Name ());
			it = bases.erase (it);
		}
	}
	if (surface) {
		DWORD tg = oapiGetTerrainEditGeneration (hObj);
		for (; terrainGen < tg; terrainGen++) {
			double lng, lat, r;
			if (oapiGetTerrainEdit (hObj, terrainGen, &lng, &lat, &r)) surface->InvalidateArea (lng, lat, r);
		}
	}
	for (DWORD i = 0; i < n; i++) {
		OBJHANDLE hb = oapiGetBaseByIndex (hObj, i);
		VECTOR3 bp;
		oapiGetGlobalPos (hb, &bp);
		double d = length (bp - scene->CameraPos());
		auto it = std::find_if (bases.begin(), bases.end(), [hb](const auto &b) { return b->Handle() == hb; });
		bool have = it != bases.end();
		if (!have && d < BASE_VIS_RANGE && (coming ? coming->Handle () == hb && (!scene->madeOne || scene->MakeNow ()) : scene->MayMake ())) {
			// (over a few frames, one base after another; an edited one, whose
			// visual before has gone, at once)
			if (!coming) coming = std::make_unique<VBase> (hb, scene);
			auto r = std::find (rebuiltBases.begin (), rebuiltBases.end (), coming->Name ()); // [basebuilder]
			if (!coming->Make (scene->MakeNow () || r != rebuiltBases.end ())) continue;
			bases.push_back (std::move (coming));
			if (r != rebuiltBases.end ()) {
				oapiWriteLogV ("VulkanClient: VBase rebuilt %s", bases.back ()->Name ().c_str ());
				rebuiltBases.erase (r);
			}
		}
		else if (coming && coming->Handle () == hb && d >= BASE_VIS_RANGE) coming.reset (); // (left again)
		else if (have && d > BASE_VIS_RANGE * 1.2)
			bases.erase (it);
	}
	for (auto &b : bases) b->TakeLamps (scene->MakeNow ());
}

void VPlanet::Update ()
{
	if (atmosphere && !groundSet && (!surface || surface->RootsIn ()) && (!clouds || clouds->RootsIn ())) { // (a procedural planet's roots: once they are in)
		groundSet = true;
		atmosphere->SetGround (surface ? surface->RootTexture (0) : nullptr, surface ? surface->RootTexture (1) : nullptr, colour);
		if (clouds) {
			const double *alt = (const double*)oapiGetObjectParam (hObj, OBJPRM_PLANET_CLOUDALT);
			atmosphere->SetClouds (clouds->RootTexture (0), clouds->RootTexture (1), alt ? *alt : 0.0);
		}
	}
	VObject::Update ();
	if (!isStar) UpdateBases ();
	if (surface) surface->Update ();
	if (clouds) clouds->Update ();
}

void VPlanet::RenderSky (int parts)
{
	if (!atmosphere) return;
	if ((parts & SKY_UPDATE) && surface) atmosphere->SetPolarColour (surface->PolarColour ());
	if (parts & SKY_UPDATE) atmosphere->Update ();
	if (parts & SKY_DRAW) atmosphere->RenderSky ();
}

double VPlanet::SkyReach () const
{
	return atmosphere && atmosphere->SkyVisible () ? camDist + atmosphere->AtmRadius () : 0.0;
}

void VPlanet::RenderSkyVeil (float maxDepth)
{
	if (atmosphere) atmosphere->RenderSky (true, maxDepth);
}

bool VPlanet::RayHit (const VECTOR3 &o, const VECTOR3 &d, double maxDist, double &t, VECTOR3 &n)
{
	bool found = false;
	t = maxDist;
	for (auto &b : bases) {
		double tb;
		VECTOR3 nb;
		if (b->RayHit (o, d, t, tb, nb)) t = tb, n = nb, found = true, lastHitKind = 1;
	}
	// the terrain: none where the segment passes clear of the highest the
	// ground could be (the elevations are costly: procedural detail at the
	// finest level; plumes cast their rays every frame)
	if (terrainTop < 0.0) {
		const double *me = (const double*)oapiGetObjectParam (hObj, OBJPRM_PLANET_MAXELEVATION);
		terrainTop = std::max ((me ? std::max (0.0, *me) : 0.0) * 1.1 + 1000.0, 0.01 * size);
	}
	{
		VECTOR3 c = gpos - o;
		double tc = std::clamp (dotp (c, d), 0.0, t);
		if (length (c - d * tc) > size + terrainTop) return found;
	}
	// the ray's altitude over the surface elevation
	auto alt = [this](const VECTOR3 &p) {
		VECTOR3 loc;
		oapiGlobalToLocal (hObj, &p, &loc);
		double rad = length (loc);
		double lng = atan2 (loc.z, loc.x), lat = asin (std::clamp (loc.y / rad, -1.0, 1.0));
		return rad - size - oapiSurfaceElevation (hObj, lng, lat);
	};
	double a0 = alt (o);
	if (a0 < 0.0 || a0 > t) return found; // (beneath, or out of reach)
	const int N = 8;
	double tPrev = 0.0;
	for (int i = 1; i <= N; i++) {
		double ti = t * i / N, ai = alt (o + d * ti);
		if (ai < 0.0) {
			double lo = tPrev, hi = ti;
			for (int k = 0; k < 10; k++) {
				double m = 0.5 * (lo + hi);
				(alt (o + d * m) < 0.0 ? hi : lo) = m;
			}
			t = 0.5 * (lo + hi);
			n = unit (o + d * t - gpos); // (the local vertical)
			lastHitKind = 0;
			return true;
		}
		tPrev = ti;
	}
	return found;
}

void VPlanet::CollectLights (std::vector<LightSource> &lights)
{
	for (auto &b : bases) b->CollectLights (lights);
}

void VPlanet::CollectLampMap (LampMapRef &ref, double &nearest)
{
	for (auto &b : bases) b->CollectLampMap (ref, nearest);
}

void VPlanet::CollectGroundMarks (std::vector<RunwayGpu> &rws, std::vector<PadGpu> &pads, std::vector<MarkGpu> &marks)
{
	for (auto &b : bases) b->CollectGroundMarks (rws, pads, marks);
}

// (a ship as near as the camera has to be for the ground scatter; looked for every second or so)
bool VPlanet::ShipNear ()
{
	if (shipLook-- > 0) return shipNear;
	shipLook = 60;
	shipNear = false;
	VECTOR3 pp, p;
	oapiGetGlobalPos (hObj, &pp);
	for (DWORD i = 0; i < oapiGetVesselCount () && !shipNear; i++) {
		oapiGetGlobalPos (oapiGetVesselByIndex (i), &p);
		shipNear = length (p - pp) < size + 20e3;
	}
	return shipNear;
}

void VPlanet::PrepareFrame ()
{
	vkc::Context *c = scene->Ctx ();
	double t = c->cpuTiming ? c->CpuClock () : 0.0;
	auto part = [&](int i) { if (c->cpuTiming) { double n = c->CpuClock (); scene->prepMs[i] += n - t; t = n; } };
	if (surface) surface->Prepare ();
	part (0);
	// the ground scatter: made when the camera comes near the surface, or
	// ahead when a ship is there (the pilot may switch to it), over some
	// frames: the core reads it on a thread, the client grows its plants on others
	const bool now = scene->MakeNow ();
	if (surface && !fieldInit && (camDist < size + 20e3 || !now && ShipNear ()) && (now || oapiScatterReady (hObj))) {
		fieldInit = true;
		field = std::make_unique<vkscatter::Field> (scene, hObj);
	}
	if (field && field->Make (now) && !field->Active ()) field.reset ();
	if (field) field->Prepare ();
	part (1);
	// the cities: likewise
	if (surface && !citiesInit && camDist < size + 30e3 && (now || oapiScatterReady (hObj) && scene->BaseKitReady ())) { // (the core reads its cities on the scatter's thread)
		citiesInit = true;
		cities = std::make_unique<vkcity::Field> (scene, hObj);
		if (!cities->Active ()) cities.reset ();
	}
	if (cities) cities->Prepare ();
	part (2);
	if (clouds) clouds->Prepare (); // (coverage map of the volumetric clouds)
	part (3);
}

bool VPlanet::WarmUp (bool report)
{
	if (surface) surface->Update ();
	if (clouds) clouds->Update ();
	PrepareFrame ();
	bool busy = (surface && surface->Busy ()) || (clouds && clouds->Busy ()) || (field && field->Busy ()) || (cities && cities->Busy ());
	if (report && busy) {
		char name[64];
		oapiGetObjectName (hObj, name, 64);
		oapiWriteLogV ("VulkanClient: loading held for %s: surface %s (%s); clouds %s; scatter %d, cities %d", name,
			surface && surface->Busy () ? "busy" : "in", surface ? surface->BusyText ().c_str () : "-",
			clouds && clouds->Busy () ? clouds->BusyText ().c_str () : "in", field && field->Busy () ? 1 : 0, cities && cities->Busy () ? 1 : 0);
	}
	return busy;
}

double VPlanet::CloudAlt () const
{
	const double *alt = (const double*)oapiGetObjectParam (hObj, OBJPRM_PLANET_CLOUDALT);
	return alt ? *alt : 0.0;
}

void VPlanet::UpdateGallery ()
{
	// the gallery is on the planet the focus vessel stands on
	if (gallery || !vkscatter::Gallery::Enabled ()) return;
	OBJHANDLE hv = oapiGetFocusObject ();
	if (hv && oapiGetVesselInterface (hv)->GetSurfaceRef () == hObj)
		gallery = std::make_unique<vkscatter::Gallery> (scene, hObj);
}

void VPlanet::Render (RenderPass pass)
{
	if (pass == RenderPass::Depth) {
		SetMotion (); // terrain and bases move with the planet
		// (a star: its disc, a sphere of its own, writes its depth; its tiles' would fight it)
		surfaceDepth = surface && !isStar && !DecksHide () && scene->PixelSize (size, camDist) >= 0.5;
		if (surfaceDepth) surface->RenderDepth ();
		for (auto &b : bases) b->Render (pass);
		UpdateGallery ();
		if (gallery) gallery->Render (pass);
		if (field) field->Render (pass);
		if (cities) cities->Render (pass);
		return;
	}
	if (isStar && !scene->SunAsBody ()) return; // (far: a point of the star field)
	if (isStar && hObj != scene->Sun ()) return; // (the other stars: drawn as near stars, Scene)
	if (pass == RenderPass::Transparent) {
		if (isStar) { RenderGlow (); return; }
		for (auto &b : bases) b->Render (pass);
		if (cities) cities->Render (pass); // (street lamps)
		// (a gas giant's 2D cloud layer: not while its decks are drawn; while
		// they fade in from afar, fading out over them (drawn after them: at
		// full opacity it hid their fade, and vanished at once where it ended))
		float deckOp = hasDecks && scene->CloudsActive () && oapiCameraProxyGbody () == hObj ? scene->VClouds ()->DeckOpacity () : 0.0f;
		if (layerDrawn) layerDrawn = false; // (behind the volumetric clouds)
		else if (clouds && deckOp < 1.0f) {
			clouds->layerAlpha = 1.0f - deckOp;
			// (seen through another planet's sky: that air between the camera
			// and the layer, in place of its own. Drawn before the sky's veil
			// instead, the upscaler left black streaks about the planet)
			clouds->Render (veilAir ? veilAir : atmosphere.get());
		}
		veilAir = nullptr;
		if (scene->PixelSize (size, camDist) >= 0.5) {
			if (cloudTex) {
				// legacy cloud layer: longitude 0 of the map at the -x axis
				double r = size + cloudAlt;
				MATRIX3 R = mul (grot, _M(-1, 0, 0, 0, 1, 0, 0, 0, -1));
				const float white[4] = { 1, 1, 1, 1 };
				scene->DrawGeometry (scene->SphereVtx(), scene->SphereIdx(), scene->SphereNIdx(),
					scene->ModelView (gpos, R) * Mat4::Scale (r, r, r), cloudTex, white, false, true);
			}
			if (!RingsBehindDecks ()) RenderRing (); // (else before the decks: Scene)
		}
		return;
	}
	if (scene->PixelSize (size, camDist) < 0.5) return; // too small to see
	// [basebuilder] M7: a body drawn as a sphere (a gas giant) has its floating
	// bases drawn after it (they were in the depth prepass: the decks' clouds
	// stopped at them, and nothing was drawn there)
	auto floating = [this, pass]() { for (auto &b : bases) b->Render (pass); };
	if (DecksHide ()) { floating (); return; } // (inside a gas giant's clouds: they are all there is, and its bases)
	if (surface) {
		surface->Render (atmosphere.get());
		scene->GpuMark ("terrain");
		for (auto &b : bases) b->Render (pass);
		UpdateGallery ();
		if (gallery) gallery->Render (pass);
		if (field) field->Render (pass);
		scene->GpuMark ("scatter");
		if (cities) cities->Render (pass);
		scene->GpuMark ("cities");
		return;
	}

	// Until planetary surfaces are rendered from terrain tiles, a sphere stands
	// in for the planet. Close to the surface it is drawn with the local surface
	// radius below the camera, and with its pole (where the mesh vertices are
	// densest) pointing at the camera, so that the facets match the surface there.
	double radius = size;
	MATRIX3 R = grot;
	if (globalTex) {
		// whole-sphere map: longitude -180 (left edge) at the mesh's u = 0
		R = mul (grot, _M(-1, 0, 0, 0, 1, 0, 0, 0, -1));
		Mat4 mv = scene->ModelView (gpos, R) * Mat4::Scale (size, size, size);
		const float white[4] = { 1, 1, 1, 1 };
		scene->DrawSphere (mv, white, false, globalTex);
		if (ringNIdx && ringTex) // (the rings' shadow over it)
			scene->DrawRing (scene->SphereVtx(), scene->SphereIdx(), scene->SphereNIdx(), mv, ringTex, ringPrm, ringLegacy, true);
		floating ();
		return;
	}
	if (!isStar && camDist < 2.0 * size) {
		double lng, lat, rad;
		oapiGlobalToEqu (hObj, scene->CameraPos(), &lng, &lat, &rad);
		radius = size + oapiGroundElevation (hObj, lng, lat); // [basebuilder] M7 (not a floating base's deck)
		VECTOR3 up = tmul (grot, scene->CameraPos() - gpos);
		up /= length (up);
		// rotation taking the mesh y axis to 'up'
		VECTOR3 ref = fabs (up.y) < 0.9 ? _V(0, 1, 0) : _V(1, 0, 0);
		VECTOR3 ex = crossp (ref, up);
		ex /= length (ex);
		VECTOR3 ez = crossp (ex, up);
		MATRIX3 Q = { ex.x, up.x, ez.x,
		              ex.y, up.y, ez.y,
		              ex.z, up.z, ez.z };
		R = mul (grot, Q);
	}
	Mat4 mv = scene->ModelView (gpos, R) * Mat4::Scale (radius, radius, radius);
	if (isStar) {
		// the sun's disc is far brighter than any lit surface: its photosphere
		// (star.frag: limb darkening, granulation, spots)
		const float sb = Scene::StarBrightness ();
		float f[3];
		Scene::StarTint (5772.0, f);
		float c[4] = { colour[0] * sb * f[0], colour[1] * sb * f[1], colour[2] * sb * f[2], 1.0f };
		scene->RelShiftColour (gpos, c); // (relativistic view: not in the prepass, shifted here)
		scene->DrawStar (mv, c, 5772.0, radius, 1u);
	} else {
		scene->DrawSphere (mv, colour, false);
		floating ();
	}
}

bool VPlanet::RingsBehindDecks () const
{
	return hasDecks && ringNIdx && scene->CloudsActive () && oapiCameraProxyGbody () == hObj;
}

// The far cloud layer under the volumetric clouds near the camera, before
// they are composited (drawn after them, it covered a near cloud's outline)
void VPlanet::RenderLayerBehindClouds ()
{
	if (!clouds || hasDecks || oapiCameraProxyGbody () != hObj) return;
	clouds->layerAlpha = 1.0f;
	clouds->Render (atmosphere.get ());
	layerDrawn = true;
}

void VPlanet::RenderRingBehindDecks ()
{
	if (RingsBehindDecks () && scene->PixelSize (size, camDist) >= 0.5) RenderRing ();
}

bool VPlanet::DecksHide () const
{
	// (the decks are drawn in the prepass, before the scene: their state
	// is this frame's)
	return hasDecks && scene->CloudsActive () && oapiCameraProxyGbody () == hObj && camDist - size < decks.CloudTop ();
}

void VPlanet::RenderGlow ()
{
	// glow around a star, with a minimum apparent size so that it remains
	// visible when the disc itself is smaller than a pixel
	// (relativistic view: about where the star is seen, round: glare is the optics')
	VECTOR3 vp = scene->RelApparentView (scene->ViewPos (gpos));
	if (vp.z <= 0.0) return;
	double dt = scene->DeckTransmittance (scene->CameraPos (), true); // (deep in a gas giant's clouds: the sun's beam)
	if (dt < 1e-3) return;
	double h = Scene::StarGlowSize (size, vp.z, STAR_GLOW_SIZE, STAR_GLOW_MIN_ANGLE);
	// at its true distance, so that planets in front hide it (reversed float depth)
	float x = (float)vp.x, y = (float)vp.y, z = (float)vp.z, hh = (float)h;
	float gc[3] = { colour[0], colour[1], colour[2] };
	scene->RelShiftColour (gpos, gc); // (relativistic view: as the disc)
	{ // (its corona, seen close: Scene::DrawStarGlow)
		const float sb = Scene::StarBrightness () * (float)dt;
		float f[3];
		Scene::StarTint (5772.0, f);
		const float d[3] = { gc[0] * sb * f[0], gc[1] * sb * f[1], gc[2] * sb * f[2] };
		scene->DrawStarGlow (gpos, grot, d, 5772.0, size, 1u);
	}
	dt *= Scene::StarGlowFade (scene->PixelSize (size, camDist));
	if (dt <= 0.0) return;
	float r = gc[0] * STAR_GLOW * (float)dt, g = gc[1] * STAR_GLOW * (float)dt, b = gc[2] * STAR_GLOW * (float)dt;
	PVtx q[4] = {
		{ x - hh, y - hh, z, 0.0f, 0.0f, r, g, b, 1 }, { x + hh, y - hh, z, 1.0f, 0.0f, r, g, b, 1 },
		{ x + hh, y + hh, z, 1.0f, 1.0f, r, g, b, 1 }, { x - hh, y + hh, z, 0.0f, 1.0f, r, g, b, 1 } };
	PVtx v[6] = { q[0], q[1], q[2], q[0], q[2], q[3] };
	scene->DrawBillboards (scene->GlowTex (), true, v, 6, true);
}

// =======================================================================
// The water's splash, spray and wake (Water W9): WaterSpray, from the core's
// water state

void VVessel::UpdateWaterSpray ()
{
	WATERSTATE ws;
	if (!vessel->GetWaterState (&ws)) return;
	VECTOR3 vel;
	vessel->GetGlobalVel (vel);
	water.Update (scene, vessel->GetSurfaceRef (), ws, gpos, vel, size, camDist, id);
}
