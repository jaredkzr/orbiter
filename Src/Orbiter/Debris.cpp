// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Debris.h"
#include "Parallel.h"
#include "GroundCull.h"
#include "Psys.h"
#include "Planet.h"
#include "Element.h"
#include "elevmgr.h"
#include "Mesh.h"
#include "Orbiter.h"
#include "Log.h"
#include "HullWater.h"
#include "Sea.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <tuple>
#include <map>

extern PlanetarySystem *g_psys;
extern Orbiter *g_pOrbiter;
extern TimeData td;
extern bool g_bStateUpdate;

namespace {
	const double CD = 1.0;          // drag coefficient (tumbling; without panels)
	// aerodynamic panels: at most MAXPANELS, each a flat plate whose
	// normal force coefficient rises as 2 pi sin(alpha) up to PLATE_CN; skin
	// friction PLATE_CF (torn, rough). Each side of a skin counts half (a
	// closed shell, a wing: both sides, together one plate)
	const int MAXPANELS = 64;
	const double PLATE_CN = 1.2;
	const double PLATE_CF = 0.02;
	// in one step the air changes its velocity by at most this fraction,
	// its turning by at most MAX_DOMEGA [rad/s] (stiff for light pieces)
	const double MAX_DV = 0.5;
	const double MAX_DOMEGA = 1.0;
	// [rad/s] the fastest a piece tumbles
	const double MAX_SPIN = 50.0;
	const double FRICTION = 0.6;    // with the ground
	const double REST_SPEED = 0.05; // [m/s] slower than this (and turning slower than REST_OMEGA) ...
	const double REST_OMEGA = 0.02; // [rad/s]
	const double REST_TIME = 2.0;   // [s] ... for this long: at rest
}

Debris::Geometry::Geometry (std::vector<Group> &&_groups, const std::vector<std::vector<Vector>> &parts, const Vector &_cg, bool _refill)
: groups (std::move (_groups)), cg (_cg), refill (_refill)
{
	// its second moments about the vessel's origin (a thin shell, as the
	// structure's mass is shared out by area)
	for (const Group &g : groups)
		for (size_t k = 0; k + 2 < g.vtx.size(); k += 3) {
			Vector p[3];
			for (int i = 0; i < 3; i++) p[i] = Vector (g.vtx[k+i].x, g.vtx[k+i].y, g.vtx[k+i].z);
			double a = 0.5 * crossp (p[1]-p[0], p[2]-p[0]).length();
			Vector sum (p[0] + p[1] + p[2]);
			area0 += a;
			for (int j = 0; j < 3; j++)
				S0[j] += a / 12.0 * (p[0].data[j]*p[0].data[j] + p[1].data[j]*p[1].data[j] + p[2].data[j]*p[2].data[j] + sum.data[j]*sum.data[j]);
		}

	// the triangles about the centre of gravity; area and moments of
	// inertia (a thin shell of uniform density)
	double S[3] = {0,0,0};
	for (Group &g : groups) {
		g.vofs = g.ofs;
		g.ofs -= cg;
		for (NTVERTEX &v : g.vtx) v.x -= (float)cg.x, v.y -= (float)cg.y, v.z -= (float)cg.z;
		for (size_t k = 0; k + 2 < g.vtx.size(); k += 3) {
			Vector p[3];
			for (int i = 0; i < 3; i++) p[i] = Vector (g.vtx[k+i].x, g.vtx[k+i].y, g.vtx[k+i].z);
			double a = 0.5 * crossp (p[1]-p[0], p[2]-p[0]).length();
			area += a;
			Vector sum (p[0] + p[1] + p[2]);
			for (int j = 0; j < 3; j++) // (the integral of x_j^2 over the triangle)
				S[j] += a / 12.0 * (p[0].data[j]*p[0].data[j] + p[1].data[j]*p[1].data[j] + p[2].data[j]*p[2].data[j] + sum.data[j]*sum.data[j]);
		}
	}
	if (area > 0.0) pmi.Set ((S[1]+S[2])/area, (S[0]+S[2])/area, (S[0]+S[1])/area);
	else pmi.Set (0.1, 0.1, 0.1);
	for (int j = 0; j < 3; j++) pmi.data[j] = std::max (pmi.data[j], 1e-3);

	// a convex hull for each part
	for (const std::vector<Vector> &pp : parts) {
		if (pp.empty()) continue;
		std::vector<Vector> q (pp);
		for (Vector &x : q) x -= cg;
		hulls.push_back (collision::MakeHull (q));
	}
	for (const collision::Hull &h : hulls)
		hullBound = std::max (hullBound, h.centre.length() + h.radius + collision::SKIN);
	size = std::max (hullBound, 0.1);
	MakePanels ();
	if (hulls.empty()) hullBound = -1.0; // (no collisions)
	if (refill)
		for (Group &g : groups) g.vtx.clear (), g.vtx.shrink_to_fit ();
}

const std::vector<Debris::Group> &Debris::Geometry::Groups () const
{
	std::call_once (filled, [this] {
		if (!refill) return;
		for (Group &g : groups) {
			const GroupSpec *grp = const_cast<Mesh*>(g.mesh)->GetGroup (g.group);
			if (!grp) continue;
			Group at; // (placed as it was made: in the vessel's frame, then about cg)
			at.ofs = g.vofs, at.lin = g.lin, at.xf = g.xf;
			g.vtx.reserve (g.tris.size() * 3);
			for (DWORD k : g.tris)
				for (int j = 0; j < 3; j++) {
					NTVERTEX v = Place (grp->Vtx[grp->Idx[3*k + Corner (at, j)]], at);
					v.x -= (float)cg.x, v.y -= (float)cg.y, v.z -= (float)cg.z;
					g.vtx.push_back (v);
				}
		}
	});
	return groups;
}

const hydro::Model &Debris::Geometry::Water () const
{
	std::call_once (wet, [this] {
		water = std::make_unique<hydro::Model> (hulls.empty() ? hydro::Sphere (Vector (0, 0, 0), 0.5 * size) : hydro::Build (hulls, nullptr));
	});
	return *water;
}

Debris::Debris (const std::string &_name, const std::string &_source, double m, const Vector &cg,
	const StateVectors &s, std::shared_ptr<const Geometry> _geom)
: VesselBase (m, 1.0, Vector (1,1,1)), source (_source), geom (std::move (_geom)), hulls (geom->hulls), panels (geom->panels)
{
	VesselBase::SetDefaultState ();
	name = _name;
	created_t = td.SimT1;
	static DWORD next = 0;
	serial = ++next;
	area = geom->area;
	pmi = geom->pmi;
	hullBound = geom->hullBound;
	size = geom->size;

	// the state of the vessel's point at cg
	el = new Elements;
	cbody = 0;
	Vector r (mul (s.R, cg));
	s0->pos = s.pos + r;
	s0->vel = s.vel + mul (s.R, crossp (cg, s.omega));
	s0->R.Set (s.R);
	s0->Q.Set (s.Q);
	s0->omega.Set (s.omega);
	if (s1 != s0) s1->Set (*s0);
	rpos_base = s0->pos, rpos_add.Set (0,0,0);
	rvel_base = s0->vel, rvel_add.Set (0,0,0);
	bOrbitStabilised = false;
	gfielddata.ngrav = 0;
	g_psys->ScanGFieldSources (&s0->pos, this, &gfielddata);
	acc = g_psys->Gacc (s0->pos, this, &gfielddata);
	UpdateProxies ();
	cpos = s0->pos - cbody->GPos();
	cvel = s0->vel - cbody->GVel();
	UpdateSurfParams ();
}

Debris::~Debris ()
{
}

void Debris::Ignite (double f, double burnTime)
{
	fuel = f;
	this->burnTime = burnTime;
	burnEnd = td.SimT1 + burnTime;
	temp0 = std::max (temp0, 1200.0), tempT = td.SimT1;
}

double Debris::BurnLeft () const
{
	return std::max (0.0, burnEnd - td.SimT0);
}

double Debris::Temp () const
{
	// (cooling with a time constant of 30 s towards the air's temperature;
	// out of the air by radiation only: 90 s; burning: at least 1000 K)
	bool air = sp.is_in_atm && sp.atmT > 0.0;
	double Ta = air ? sp.atmT : 250.0;
	double T = temp0 > Ta ? Ta + (temp0 - Ta) * exp (-(td.SimT0 - tempT) / (air ? 30.0 : 90.0)) : Ta;
	return BurnLeft() > 0.0 ? std::max (T, 1000.0) : T;
}

void Debris::SetHit (double v, const Vector &local)
{
	if (hitT == td.SimT1 && v <= hit) return; // (the hardest of the step)
	hit = v, hitT = td.SimT1, hitPos = local;
}

void Debris::ContactsResolved (const std::vector<contact::Point> &pts, int index, double h, const std::vector<contact::Body> *pre)
{
	// struck by another body: the closing speed (fragments, sparks)
	if (pre && index >= 0 && index < (int)pre->size()) {
		for (const contact::Point &p : pts) {
			if (p.a != index && p.b != index) continue;
			bool isA = p.a == index;
			int o = isA ? p.b : p.a;
			if (o < 0 || o >= (int)pre->size()) continue;
			const contact::Body &me = (*pre)[index], &ot = (*pre)[o];
			const Vector &r = isA ? p.ra : p.rb, &ro = isA ? p.rb : p.ra;
			double v = fabs (dotp ((me.v + crossp (r, me.w)) - (ot.v + crossp (ro, ot.w)), p.n));
			if (v > 1.0) SetHit (v, tmul (s0->R, r));
		}
	}

	// the fastest sliding contact (sparks) and the impact (dust)
	scrape = impact = 0.0;
	double Jn = 0.0;
	for (const contact::Point &p : pts) {
		if (p.a != index || p.b >= 0 || p.ln <= 0.0) continue;
		Vector v (s1->vel + mul (s1->R, crossp (tmul (s1->R, p.ra), s1->omega)) - p.vs);
		Vector vt (v - p.n * dotp (v, p.n));
		scrape = std::max (scrape, vt.length());
		Jn += p.ln;
	}
	impact = Jn / mass;
}

void Debris::AddVelocity (const Vector &dv)
{
	if (fstatus == FLIGHTSTATUS_LANDED) wake = true;
	if (g_bStateUpdate && s1 != s0) {
		rvel_add += dv;
		s1->vel = rvel_base + rvel_add;
	} else {
		rvel_add += dv;
		s0->vel = rvel_base + rvel_add;
	}
	cvel += dv;
}

// =======================================================================

void Debris::Geometry::MakePanels ()
{
	// the triangles merged by where they are and which way they face
	// (cells of a grid, and the six directions), fewer if too many
	panels.clear();
	double cell = std::max (size, 0.1) * 0.5;
	for (int pass = 0; pass < 6; pass++, cell *= 1.6) {
		std::map<std::tuple<int,int,int,int>, std::pair<Vector, Vector>> acc; // (area-weighted centre, vector area)
		std::map<std::tuple<int,int,int,int>, double> amass;
		for (const Group &g : groups)
			for (size_t k = 0; k + 2 < g.vtx.size(); k += 3) {
				Vector p[3], vn;
				for (int i = 0; i < 3; i++) {
					p[i] = Vector (g.vtx[k+i].x, g.vtx[k+i].y, g.vtx[k+i].z);
					vn += Vector (g.vtx[k+i].nx, g.vtx[k+i].ny, g.vtx[k+i].nz);
				}
				Vector an (crossp (p[1]-p[0], p[2]-p[0]) * 0.5);
				double a = an.length();
				if (a < 1e-9 || vn.length() < 1e-9) continue;
				if (dotp (an, vn) < 0.0) an = -an; // (outward: as the vertex normals)
				Vector c ((p[0] + p[1] + p[2]) / 3.0), u (an / a);
				int axis = 0;
				for (int j = 1; j < 3; j++) if (std::fabs (u.data[j]) > std::fabs (u.data[axis])) axis = j;
				int dir = axis * 2 + (u.data[axis] < 0.0 ? 1 : 0);
				auto key = std::make_tuple ((int)std::floor (c.x / cell), (int)std::floor (c.y / cell), (int)std::floor (c.z / cell), dir);
				auto &e = acc[key];
				e.first += c * a, e.second += an;
				amass[key] += a;
			}
		if ((int)acc.size() > MAXPANELS && pass < 5) continue;
		for (auto &it : acc) {
			double a = it.second.second.length(), am = amass[it.first];
			if (a < 1e-9 || am <= 0.0) continue;
			panels.push_back ({ it.second.first / am, it.second.second / a, 0.5 * a }); // (each side half)
		}
		break;
	}

	// only the outside meets the air: a piece's panels (with its insides:
	// a cabin, a tunnel, the far skin) shown to the axes no more than its
	// hulls are (the outside)
	if (!panels.empty() && !hulls.empty()) {
		double ph = 0.0, pp = 0.0;
		for (const collision::Hull &h : hulls)
			for (const convex::Face &f : h.f) {
				Vector s;
				for (size_t i = 1; i + 1 < f.idx.size(); i++)
					s += crossp (h.v[f.idx[i]] - h.v[f.idx[0]], h.v[f.idx[i+1]] - h.v[f.idx[0]]);
				double fa = 0.5 * s.length();
				ph += fa * (std::fabs (f.n.x) + std::fabs (f.n.y) + std::fabs (f.n.z));
			}
		for (const Panel &p : panels)
			pp += 2.0 * p.a * (std::fabs (p.n.x) + std::fabs (p.n.y) + std::fabs (p.n.z));
		if (pp > ph && pp > 0.0) {
			double k = ph / pp;
			for (Panel &p : panels) p.a *= k;
		}
	}
}

void Debris::UpdateBodyForces ()
{
	Fdrag.Set (0,0,0);
	Mdrag.Set (0,0,0);
	if (fstatus != FLIGHTSTATUS_FREEFLIGHT || !proxybody || !sp.is_in_atm || sp.atmrho <= 0.0) return;
	double v = sp.airspd;
	if (v < 1e-3) return;
	double h = td.SimDT;
	if (!panels.empty()) {
		// each panel a flat plate in the air it meets (the piece's motion
		// and its turning): lift, drag and the torques that make it tumble
		// (and damp its tumbling)
		double q = 0.5 * sp.atmrho;
		Vector vb (tmul (s0->R, sp.airvel_glob)), w (s0->omega), F, M;
		for (const Panel &p : panels) {
			Vector vp (vb + crossp (w, p.c));
			double vl = vp.length();
			if (vl < 1e-6) continue;
			Vector u (vp / vl);
			double s = dotp (p.n, u);  // (sin of the angle of attack)
			double cn = std::copysign (std::min (2.0 * Pi * std::fabs (s), PLATE_CN), s);
			Vector f (p.n * (-0.5 * q * vl * vl * p.a * cn));        // (pressure, normal to it)
			f += (u - p.n * s) * (-0.5 * q * vl * vl * p.a * PLATE_CF); // (friction, along it)
			F += f;
			M += crossp (p.c, f);
		}
		// (not more than the air can do in a step: stiff for light pieces)
		if (h > 0.0) {
			double fmax = MAX_DV * mass * v / h, fl = F.length();
			if (fl > fmax) F *= fmax / fl;
			double I = mass * std::min ({pmi.x, pmi.y, pmi.z});
			double mmax = I * (MAX_DOMEGA + 0.5 * w.length()) / h, ml = M.length();
			if (ml > mmax) M *= mmax / ml;
		}
		Fdrag = mul (s0->R, F);
		Mdrag = M;
		return;
	}
	double A = std::max (0.25 * area, 1e-4); // (mean cross section of a closed surface)
	double F = 0.5 * sp.atmrho * v * v * CD * A;
	if (h > 0.0) F = std::min (F, 0.5 * mass * v / h); // (no reversal within the step)
	Fdrag = sp.airvel_glob * (-F / v);

	// tumbling damped by the air
	double w = s0->omega.length();
	if (w > 0.0) {
		double M = 0.05 * sp.atmrho * v * A * size * size * w;
		double I = mass * std::min ({pmi.x, pmi.y, pmi.z});
		if (h > 0.0) M = std::min (M, 0.5 * I * w / h);
		Mdrag = s0->omega * (-M / w);
	}
}

void Debris::GetIntermediateMoments (Vector &acc, Vector &tau, const StateVectors &state, double tfrac, double dt)
{
	RigidBody::GetIntermediateMoments (acc, tau, state, tfrac, dt); // (gravity)
	acc += Fdrag / mass;
	tau += Mdrag / mass;
}

// =======================================================================

void Debris::SetRestState ()
{
	Planet *P = proxyplanet;
	P->LocalToGlobal_t1 (sp.ploc, s1->pos);
	double vground = Pi2 * sp.rad * sp.clat / P->RotT();
	s1->vel.Set (mul (P->s1->R, Vector (-vground*sp.slng, 0.0, vground*sp.clng)) + P->s1->vel);
	s1->R.Set (land_rot);
	s1->R.premul (P->s1->R);
	s1->Q.Set (s1->R);
	s1->omega.Set (0,0,0);
	acc = P->Acceleration() + (P->s1->pos - s1->pos) * (vground * Pi2 / (sp.rad * P->RotT()));
	el_valid = false;
}

void Debris::Update (bool force)
{
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT) {
		RigidBody::Update (force);
		// (a piece tumbles at most at MAX_SPIN: faster is the inheritance of
		// a numerical runaway, and its long steps diverge)
		double w = s1->omega.length ();
		if (w > MAX_SPIN) s1->omega *= MAX_SPIN / w;
		// (a state gone non-finite: the step undone, the piece taken away at
		// the end of the step; a NaN position passes every proximity test
		// and buries the contact solver in the hulls of every base)
		auto bad = [](const Vector &v) { return !std::isfinite (v.x) || !std::isfinite (v.y) || !std::isfinite (v.z); };
		if (bad (s1->pos) || bad (s1->vel) || bad (s1->omega)) {
			s1->Set (*s0);
			if (bad (s1->pos) || bad (s1->vel)) s1->pos = s0->pos, s1->vel.Set (0,0,0); // (s0 too: at least finite numbers)
			s1->omega.Set (0,0,0);
			if (!diverged) LOGOUT ("Debris of %s: its state diverged; removed", source.c_str());
			diverged = true;
		}
	} else if (fstatus == FLIGHTSTATUS_LANDED && proxyplanet) {
		SetRestState ();
		if (wake) { // (hit: moving again)
			fstatus = FLIGHTSTATUS_FREEFLIGHT;
			rpos_base = s1->pos, rpos_add.Set (0,0,0);
			rvel_base = s1->vel, rvel_add.Set (0,0,0);
			restTime = 0.0;
		}
	}
	wake = false;
	if (proxybody && fstatus != FLIGHTSTATUS_LANDED) UpdateSurfParams ();
	cpos = s1->pos - cbody->s1->pos;
	cvel = s1->vel - cbody->s1->vel;
}

void Debris::PostUpdate ()
{
	TakePendingLanding ();
	// (proxy bodies checked periodically, as for vessels)
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT && td.SimT1 > proxyCheckT) {
		UpdateProxies ();
		proxyCheckT = td.SimT1 + 100.0;
	}

	// (fallen through the ground - a long step at high time acceleration: lost
	// there; it kept the time acceleration capped, "flying" deep underground)
	// (under water, the ground is the seabed)
	double floorDepth = 0.0;
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT && proxyplanet && sp.alt < 0.0)
		if (sea::Sea *sea = proxyplanet->GetSea()) {
			sea::Point p = sea->At (sp.lat, sp.lng);
			if (p.water) floorDepth = std::max (0.0, p.datum - p.seabed);
		}
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT && proxyplanet && !proxyplanet->GetGasGiant () && sp.alt < -std::max (100.0, 2.0 * size) - floorDepth && !diverged) { // (a gas giant has no ground)
		LOGOUT ("Debris of %s: below the ground; removed", source.c_str());
		diverged = true;
	}

	// at rest: still on the ground for a while
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT) {
		bool still = false;
		// (afloat: calm on the water a while, it rests there, off the swell)
		if (floatPending) { floatPending = false; still = true; restTime = REST_TIME + 1.0; }
		else if (touching && proxyplanet) {
			const Planet *P = proxyplanet;
			Vector pl (tmul (P->s0->R, s0->pos - P->s0->pos));
			double wrot = Pi2 / P->RotT();
			Vector vg (P->s0->vel + mul (P->s0->R, Vector (-pl.z*wrot, 0, pl.x*wrot)));
			still = s0->vel.dist (vg) < REST_SPEED && s0->omega.length() < REST_OMEGA;
		}
		restTime = still ? restTime + td.SimDT : 0.0;
		if (restTime > REST_TIME) {
			Matrix lrot (s0->R);
			lrot.tpremul (proxyplanet->s0->R);
			InitLanded (proxyplanet, 0.0, 0.0, 0.0, &lrot);
		}
	}
}

void Debris::InitLanded (Planet *planet, double, double, double, const Matrix *hrot, double, bool)
{
	// (at rest where it is)
	proxybody = proxyplanet = planet;
	sp.ploc = tmul (planet->s0->R, s0->pos - planet->s0->pos);
	planet->LocalToEquatorial (sp.ploc, sp.lng, sp.lat, sp.rad);
	sp.slng = sin (sp.lng), sp.clng = cos (sp.lng), sp.slat = sin (sp.lat), sp.clat = cos (sp.lat);
	if (hrot) land_rot.Set (*hrot);
	else {
		land_rot.Set (s0->R);
		land_rot.tpremul (planet->s0->R);
	}
	fstatus = FLIGHTSTATUS_LANDED;
	bSurfaceContact = true;
	double vground = Pi2 * sp.rad * sp.clat / planet->RotT();
	s0->vel.Set (mul (planet->s0->R, Vector (-vground*sp.slng, 0.0, vground*sp.clng)) + planet->s0->vel);
	s0->omega.Set (0,0,0);
	rvel_base = s0->vel, rvel_add.Set (0,0,0);
	rpos_base = s0->pos, rpos_add.Set (0,0,0);
	if (s1 != s0) s1->Set (*s0);
	cpos = s0->pos - cbody->GPos();
	cvel = s0->vel - cbody->GVel();
	el_valid = false;
}

void Debris::ContactStateChanged ()
{
	if (proxybody) UpdateSurfParams ();
	if (cbody) {
		cpos = s1->pos - cbody->s1->pos;
		cvel = s1->vel - cbody->s1->vel;
	}
}

// =======================================================================

void Debris::CollectHulls (const StateVectors &s, std::vector<collision::HullRef> &hl) const
{
	for (const collision::Hull &h : hulls)
		hl.push_back ({&h, s.R, s.pos});
}

void Debris::CollectGroundContacts (const StateVectors &s, const StateVectors &sb, int body, double h,
	std::vector<contact::Point> &pts) const
{
	touching = false;
	if (!proxybody || hulls.empty()) return;
	if (proxybody->Type() == OBJTP_PLANET && !((const Planet*)proxybody)->HasGround()) return; // (gas giants: their decks only)
	if (proxybody->Type() == OBJTP_BLACKHOLE) return; // (no surface)
	const StateVectors &P0 = *proxybody->s0, &P1 = *proxybody->s1;
	double alt = s.pos.dist (P0.pos) - proxybody->Size();
	double margin = (sp.groundspd + s.omega.length()*hullBound)*h + 0.05;
	if (alt - sp.elev > hullBound + margin + 1e3) return; // (no danger of surface contact)

	ElevationManager *emgr = (proxybody->Type() == OBJTP_PLANET ? ((Planet*)proxybody)->ElevMgr() : 0);
	int reslvl = 1;
	if (emgr) reslvl = (int)(32.0-log(std::max(alt,100.0))*LOG2);
	double wrot = Pi2 / proxybody->RotT();

	// the vertices of the hulls (with their skin) against the terrain
	const GroundCull cull (emgr ? (const Planet*)proxybody : nullptr, P0, s, reslvl, margin);
	static std::vector<GroundCull::Point> near;
	near.clear ();
	for (const collision::Hull &hull : hulls) cull.Add (hull, near);
	cull.Look (proxybody, 1e30, sp.alt0, Name (), near);
	for (const GroundCull::Point &q : near) {
		if (q.C < 0.02) touching = true;
		contact::Point p;
		p.a = body, p.b = -1;
		p.ra = q.pg - sb.pos;
		p.n = mul (P0.R, q.n);
		contact::Tangents (p.n, Vector (1,0,0), p.t1, p.t2);
		p.vs = P1.vel + mul (P1.R, Vector (-q.pl.z*wrot, 0, q.pl.x*wrot));
		p.C = q.C;
		p.k = p.c = 0.0;
		p.mu1 = p.mu2 = FRICTION;
		p.warm = nullptr;
		pts.push_back (p);
	}
}

// =======================================================================
// Scenarios

void Debris::Write (std::ostream &os) const
{
	for (const Group &g : geom->Bare ())
		if (!g.mesh || !g.mesh->GetName() || !g.mesh->GetName()[0]) return; // (a mesh made by a module: not written)
	os << "PIECE " << name << '\n';
	os << "  SOURCE " << source << '\n';
	os << std::setprecision (10) << "  MASS " << mass << '\n';
	if (parts) os << "  PARTS " << parts << '\n';
	auto mat = [&](const Matrix &R) {
		for (int i = 0; i < 9; i++) os << ' ' << R.data[i];
		os << '\n';
	};
	if (AtRest() && proxyplanet) {
		os << "  REST " << proxyplanet->Name() << ' ' << sp.ploc.x << ' ' << sp.ploc.y << ' ' << sp.ploc.z << '\n';
		os << "  LROT";
		mat (land_rot);
	} else if (cbody) {
		Vector p (GPos() - cbody->GPos()), v (GVel() - cbody->GVel());
		os << "  STATE " << cbody->Name() << ' ' << p.x << ' ' << p.y << ' ' << p.z << ' ' << v.x << ' ' << v.y << ' ' << v.z << '\n';
		os << "  ROT";
		mat (s0->R);
		os << "  VROT " << s0->omega.x << ' ' << s0->omega.y << ' ' << s0->omega.z << '\n';
	}
	for (const Group &g : geom->Bare ()) {
		os << "  GROUP " << g.mesh->GetName() << ' ' << g.group << ' ' << g.ofs.x << ' ' << g.ofs.y << ' ' << g.ofs.z;
		if (g.xf) { // [parts] the mesh's rotation times scale
			os << " L";
			for (int i = 0; i < 9; i++) os << ' ' << g.lin.data[i];
		}
		// (triangle indices, runs as a-b)
		for (size_t i = 0; i < g.tris.size(); ) {
			size_t j = i;
			while (j + 1 < g.tris.size() && g.tris[j+1] == g.tris[j] + 1) j++;
			os << ' ' << g.tris[i];
			if (j > i) os << '-' << g.tris[j];
			i = j + 1;
		}
		os << '\n';
	}
	for (const collision::Hull &h : hulls) {
		os << "  HULL " << h.v.size();
		for (const Vector &v : h.v) os << ' ' << v.x << ' ' << v.y << ' ' << v.z;
		os << '\n';
	}
	os << "END\n";
}

NTVERTEX Debris::Place (const NTVERTEX &v, const Group &g)
{
	NTVERTEX x = v;
	if (g.xf) {
		Vector p (mul (g.lin, Vector (v.x, v.y, v.z)) + g.ofs);
		Vector n (mul (g.lin, Vector (v.nx, v.ny, v.nz)));
		// (a mirror keeps outward normals outward; only the corners' order is turned over)
		double l = n.length ();
		if (l > 0.0) n /= l;
		x.x = (float)p.x, x.y = (float)p.y, x.z = (float)p.z;
		x.nx = (float)n.x, x.ny = (float)n.y, x.nz = (float)n.z;
	} else
		x.x += (float)g.ofs.x, x.y += (float)g.ofs.y, x.z += (float)g.ofs.z;
	return x;
}

Debris *Debris::Read (std::istream &is, const std::string &name)
{
	std::string line, source, ref;
	double m = 0.0;
	uint64_t parts = 0;
	bool rest = false, state = false;
	Vector p, v, w;
	Matrix R (1,0,0, 0,1,0, 0,0,1);
	std::vector<Group> groups;
	std::vector<std::vector<Vector>> hullPts;
	while (std::getline (is, line)) {
		std::istringstream ss (line);
		std::string tok;
		if (!(ss >> tok)) continue;
		if (tok == "END") break;
		if (tok == "SOURCE") ss >> source;
		else if (tok == "MASS") ss >> m;
		else if (tok == "PARTS") ss >> parts;
		else if (tok == "REST") { ss >> ref >> p.x >> p.y >> p.z; rest = true; }
		else if (tok == "STATE") { ss >> ref >> p.x >> p.y >> p.z >> v.x >> v.y >> v.z; state = true; }
		else if (tok == "ROT" || tok == "LROT") { for (int i = 0; i < 9; i++) ss >> R.data[i]; }
		else if (tok == "VROT") ss >> w.x >> w.y >> w.z;
		else if (tok == "GROUP") {
			Group g;
			std::string meshname;
			ss >> meshname >> g.group >> g.ofs.x >> g.ofs.y >> g.ofs.z;
			{ // [parts] "L m11 .. m33": the mesh's rotation times scale
				std::streampos at = ss.tellg ();
				std::string l;
				if (ss >> l && l == "L") {
					for (int i = 0; i < 9; i++) ss >> g.lin.data[i];
					g.xf = true;
				} else ss.clear (), ss.seekg (at);
			}
			g.mesh = g_pOrbiter->LoadMeshGlobal (meshname.c_str());
			GroupSpec *grp = g.mesh ? const_cast<Mesh*>(g.mesh)->GetGroup (g.group) : nullptr;
			if (!grp) { LOGOUT_WARN ("Debris %s: no group %u in mesh %s", name.c_str(), (unsigned)g.group, meshname.c_str()); return nullptr; }
			std::string run;
			while (ss >> run) {
				unsigned a = 0, b = 0;
				int n = sscanf (run.c_str(), "%u-%u", &a, &b);
				if (n < 1) continue;
				if (n < 2) b = a;
				for (unsigned k = a; k <= b && 3*k+2 < grp->nIdx; k++) {
					g.tris.push_back (k);
					for (int j = 0; j < 3; j++)
						g.vtx.push_back (Place (grp->Vtx[grp->Idx[3*k + Corner (g, j)]], g));
				}
			}
			groups.push_back (std::move (g));
		}
		else if (tok == "HULL") {
			size_t n = 0;
			ss >> n;
			std::vector<Vector> pts (n);
			for (Vector &x : pts) ss >> x.x >> x.y >> x.z;
			hullPts.push_back (std::move (pts));
		}
	}
	CelestialBody *cb = g_psys->GetGravObj (ref.c_str());
	if (!cb || m <= 0.0 || (!rest && !state)) return nullptr;
	StateVectors s;
	if (rest) { // (on the turning ground)
		s.pos = cb->GPos() + mul (cb->GRot(), p);
		s.vel = cb->GVel();
		s.R.Set (cb->GRot());
		s.R.postmul (R);
	} else {
		s.pos = cb->GPos() + p, s.vel = cb->GVel() + v;
		s.R.Set (R);
		s.omega = w;
	}
	s.Q.Set (s.R);
	Debris *d = new Debris (name, source, m, Vector (0,0,0), s, std::make_shared<Geometry> (std::move (groups), hullPts, Vector (0,0,0), false));
	d->SetParts (parts);
	if (rest && cb->Type() == OBJTP_PLANET) d->InitLanded ((Planet*)cb, 0.0, 0.0, 0.0, &R);
	return d;
}

// =======================================================================
// In the water: a broken piece is flooded; it displaces only its
// structure (FLOOD_DENSITY), and sinks unless it is very light

namespace { const double FLOOD_DENSITY = 2700.0; } // [kg/m^3] (aluminium)

void Debris::StartWaterModel ()
{
	if (water_model || water_job.valid()) return;
	water_job = std::async (std::launch::async, [g = geom] { parallel::Team t (3); g->Water (); }); // (the step keeps its own threads)
}

const hydro::Model *Debris::WaterModel () const
{
	if (water_model) return water_model.get();
	auto m = std::make_shared<hydro::Model> (geom->Water ()); // (StartWaterModel's, waited for, if it is being made)
	double vs = mass / FLOOD_DENSITY;
	if (m->volume > vs && m->volume > 0.0) {
		double k = vs / m->volume;
		for (hydro::Cell &c : m->cells) c.w *= k;
		m->volume = vs;
	}
	water_model = m;
	return water_model.get();
}
