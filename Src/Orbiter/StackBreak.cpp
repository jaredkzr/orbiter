// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Docked stacks and attached payloads in a destructive impact: see
// StackBreak.h. Also the water of a docked stack (SuperVessel): one model
// of its components' hulls, each cell and panel belonging to its component.
// =======================================================================

#include "StackBreak.h"
#include "SuperVessel.h"
#include "Vessel.h"
#include "Psys.h"
#include "Planet.h"
#include "Sea.h"
#include "ContactSolver.h"
#include "HullWater.h"
#include "Hydro.h"
#include "Structure.h"
#include "Astro.h"
#include "Orbiter.h"
#include "MenuInfoBar.h"
#include "Log.h"
#include <algorithm>
#include <cmath>
#include <functional>

extern PlanetarySystem *g_psys;
extern TimeData td;
extern Vessel *g_focusobj;
extern bool g_bStateUpdate;

std::vector<StackBreak::Dock> StackBreak::docks;
std::vector<StackBreak::Doomed> StackBreak::doomed;
std::vector<StackBreak::Parent> StackBreak::parents;

namespace {

	const double REDOCK_HOLD = 10.0;  // [s] pieces of a stack torn apart don't dock again for this long

	// the docks of a stack as a tree, rooted at its heaviest component
	struct Tree {
		std::vector<int> parent; // (component index; -1: the root)
		std::vector<int> order;  // breadth first from the root
		std::vector<double> m;   // components' masses
		std::vector<double> msub;// mass of each component and those beyond it
		double M = 0.0;
	};

	int Comp (const SubVesselData *vl, DWORD nv, const Vessel *v)
	{
		for (DWORD i = 0; i < nv; i++) if (vl[i].vessel == v) return (int)i;
		return -1;
	}

	// (each dock varied by up to STRENGTH_SPREAD: symmetric boosters don't
	// always fail together; the same for the dock seen from either side)
	double Spread (const std::string &a, const std::string &b)
	{
		const std::string &x = a < b ? a : b, &y = a < b ? b : a;
		size_t hv = std::hash<std::string>{} (x + "|" + y);
		return 1.0 + structure::STRENGTH_SPREAD * (2.0 * (double)(hv % 10007) / 10006.0 - 1.0);
	}
}

// =======================================================================

double StackBreak::DockStrength (double msub, double mrest, double spread, bool landing)
{
	// (as a structural joint: the vessels beyond it accelerated at the design
	// load factor; a landing on the gear: either side decelerated at the
	// design landing load)
	double S = structure::SAFETY * structure::G0 * structure::LOADFACTOR * msub;
	if (landing) S = std::max (S, structure::SAFETY * structure::G0 * structure::LANDING_LF * std::max (msub, mrest));
	return S * spread;
}

// =======================================================================
// The tree of a stack, and the loads on its docks

namespace {

	template<class SV> Tree MakeTree (const SV *sv, const SubVesselData *vl, DWORD nv)
	{
		Tree t;
		t.parent.assign (nv, -2);
		t.m.resize (nv);
		int root = 0;
		for (DWORD i = 0; i < nv; i++) {
			t.m[i] = vl[i].vessel->Mass ();
			t.M += t.m[i];
			if (t.m[i] > t.m[root]) root = (int)i;
		}
		t.parent[root] = -1;
		t.order.push_back (root);
		for (size_t k = 0; k < t.order.size(); k++) {
			const Vessel *v = vl[t.order[k]].vessel;
			for (DWORD n = 0; n < v->nDock (); n++) {
				const Vessel *mt = v->DockMate (n);
				int c = mt ? Comp (vl, nv, mt) : -1;
				if (c < 0 || t.parent[c] != -2) continue;
				t.parent[c] = t.order[k];
				t.order.push_back (c);
			}
		}
		for (DWORD i = 0; i < nv; i++) if (t.parent[i] == -2) t.parent[i] = -1, t.order.push_back ((int)i); // (not reached: none)
		t.msub = t.m;
		for (size_t k = t.order.size(); k-- > 0; ) {
			int c = t.order[k];
			if (t.parent[c] >= 0) t.msub[t.parent[c]] += t.msub[c];
		}
		return t;
	}

	// the components beyond component c (c with them)
	std::vector<int> Beyond (const Tree &t, int c)
	{
		std::vector<int> sub (1, c);
		for (size_t k = 0; k < sub.size(); k++)
			for (size_t j = 0; j < t.parent.size(); j++)
				if (t.parent[j] == sub[k]) sub.push_back ((int)j);
		return sub;
	}
}

void StackBreak::Fail (SuperVessel *sv, const std::vector<int> &sub, const char *what, double over)
{
	// every dock between the components of sub and the others
	std::vector<char> in (sv->nv, 0);
	for (int c : sub) in[c] = 1;
	std::string names;
	for (int c : sub) {
		Vessel *v = sv->vlist[c].vessel;
		for (DWORD n = 0; n < v->ndock; n++) {
			Vessel *mt = v->dock[n]->mate;
			int k = mt ? Comp (sv->vlist, sv->nv, mt) : -1;
			if (k < 0 || in[k]) continue;
			docks.push_back ({v, (int)n});
			if (!names.empty()) names += ", ";
			names += std::string (v->Name()) + " - " + mt->Name();
		}
	}
	if (names.empty()) return;
	sv->breaking = true;
	LOGOUT ("Stack torn apart in %s: %s (%.1f\xC3\x97 the dock's strength) at %.2f s", what, names.c_str(), over, td.SimT1);
}

void StackBreak::ContactLoads (SuperVessel *sv, const std::vector<contact::Point> &pts, int index, double h,
	const std::vector<contact::Body> *pre)
{
	if (!structure::DamageEnabled() || h <= 0.0 || sv->nv < 2 || sv->breaking || index < 0) return;
	const DWORD nv = sv->nv;
	const StateVectors &S = sv->StartState();
	const double M = sv->mass;
	if (M <= 0.0) return;

	// the impulses on the stack (nothing touched: no loads)
	bool any = false;
	for (const contact::Point &p : pts)
		if ((p.a == index || p.b == index) && (p.ln > 0.0 || p.l1 != 0.0 || p.l2 != 0.0)) { any = true; break; }
	if (!any) return;

	// components: centres (global axes, about the stack's centre of gravity)
	// and the bounding spheres of their hulls (a point is given to the
	// component whose hull it lies nearest)
	struct Sph { Vector c; double r; int comp; };
	std::vector<Sph> sph;
	std::vector<Vector> rc (nv);
	for (DWORD c = 0; c < nv; c++) {
		const SubVesselData &sd = sv->vlist[c];
		rc[c] = mul (S.R, sd.rpos - sv->cg);
		const std::vector<collision::Hull> &hl = sd.vessel->Hulls();
		for (const collision::Hull &hu : hl)
			sph.push_back ({rc[c] + mul (S.R, mul (sd.rrot, hu.centre)), hu.radius, (int)c});
		if (hl.empty()) sph.push_back ({rc[c], sd.vessel->Size(), (int)c});
	}
	auto compAt = [&](const Vector &r) {
		int best = 0;
		double bd = 1e100;
		for (const Sph &s : sph) {
			double d = r.dist (s.c) - s.r;
			if (d < bd) bd = d, best = s.comp;
		}
		return best;
	};

	// as Vessel::ContactsResolved: the impulse and the crush stroke's share
	// of it in the step. Also: the stack's speed into the ground (or what
	// rests on it) at each point, before the contacts (its new state is
	// still the propagated one); and whether only its landing gear touched
	std::vector<Vector> Jc (nv);
	Vector P, Lm;
	bool grounded = false, gearOnly = true;
	double wsum = 0.0, wim = 0.0, Fblow = 0.0, crash = 0.0;
	const Vector v0 (sv->s1->vel), w0 (mul (S.R, sv->s1->omega));
	for (const contact::Point &p : pts) {
		if (p.a != index && p.b != index) continue;
		Vector J (p.n*p.ln + p.t1*p.l1 + p.t2*p.l2);
		Vector r (p.a == index ? p.ra : p.rb);
		if (p.a != index) J = -J;
		P += J;
		Lm += crossp (J, r);  // (Orbiter's moment: crossp (F, r))
		Jc[compAt (r)] += J;
		int o = p.a == index ? p.b : p.a;
		if (o < 0 && (p.ln || p.l1 || p.l2)) grounded = true;
		bool touched = p.ln > 0.0 || p.l1 != 0.0 || p.l2 != 0.0;
		bool gear = o < 0 && p.id >= 0 && p.id < 3 && p.k > 0.0; // (a touchdown point of the gear triangle, sprung)
		if (touched && !gear) {
			gearOnly = false;
			if (o < 0) crash = std::max (crash, -dotp (v0 + crossp (r, w0) - p.vs, p.n));
		}
		double w = J.length(), im = 1.0 / M;
		if (o >= 0 && pre && o < (int)pre->size() && (*pre)[o].mass > 0.0) {
			im += 1.0 / (*pre)[o].mass;
			if (p.a >= 0 && p.b >= 0 && p.a < (int)pre->size() && p.b < (int)pre->size() && w > 0.0) {
				const contact::Body &A = (*pre)[p.a], &B = (*pre)[p.b];
				double vn = -dotp (A.v + crossp (p.ra, A.w) - B.v - crossp (p.rb, B.w), p.n);
				if (vn > 0.0) Fblow = std::max (Fblow, vn * vn / (2.0 * structure::CRUSH_STROKE * im));
			}
		}
		wsum += w, wim += w * im;
	}
	double J = P.length();
	if (J <= 0.0) return;
	// a crash: everything apart (each piece meets the ground on its own)
	if (crash > STACK_CRASH_SPEED) {
		Tree t = MakeTree (sv, sv->vlist, nv);
		for (DWORD c = 0; c < nv; c++)
			if (t.parent[c] >= 0) Fail (sv, Beyond (t, (int)c), "a crash", crash / STACK_CRASH_SPEED);
		if (sv->breaking) {
			char detail[256];
			snprintf (detail, sizeof (detail), "Docks torn apart in a crash at %.1f m/s", crash);
			for (DWORD c = 0; c < nv; c++)
				if (sv->vlist[c].vessel == g_focusobj) { flightevent::Post (flightevent::WARNING, "Stack broke apart", detail); break; }
		}
		return;
	}
	double g = grounded && sv->proxybody ? Ggrav * sv->proxybody->Mass() / std::max (S.pos.dist2 (sv->proxybody->GPos()), 1.0) : 0.0;
	double dv = J * (wsum > 0.0 ? wim / wsum : 1.0 / M);
	double sr = std::min (1.0, std::max ({h * dv / (2.0 * structure::CRUSH_STROKE), M * g * h / J, Fblow * h / J}));

	// the stack's rigid response, and what each dock must pass on
	const Vector &pmi = sv->pmi;
	Vector l (tmul (S.R, Lm));
	Vector dW (mul (S.R, Vector (l.x / (M * pmi.x), l.y / (M * pmi.y), l.z / (M * pmi.z))));
	Vector dV (P / M);
	Tree t = MakeTree (sv, sv->vlist, nv);
	std::vector<Vector> L (nv);
	for (DWORD c = 0; c < nv; c++) L[c] = (dV + crossp (rc[c], dW)) * t.m[c] - Jc[c];
	for (size_t k = t.order.size(); k-- > 0; ) {
		int c = t.order[k];
		if (t.parent[c] >= 0) L[t.parent[c]] += L[c];
	}
	double worst = 0.0;
	std::vector<int> failed;
	for (DWORD c = 0; c < nv; c++) {
		int pa = t.parent[c];
		if (pa < 0) continue;
		double F = L[c].length() * sr / h;
		double Sx = DockStrength (t.msub[c], t.M - t.msub[c], Spread (sv->vlist[c].vessel->Name(), sv->vlist[pa].vessel->Name()), gearOnly);
		double over = F / Sx;
		if (over > 1.0) failed.push_back ((int)c), worst = std::max (worst, over);
	}
	if (failed.empty()) return;
	for (int c : failed) Fail (sv, Beyond (t, c), "an impact", worst);
	if (sv->breaking) {
		// (the speed of the blow: the stack's velocity change at the contacts)
		char detail[256];
		snprintf (detail, sizeof (detail), "Docks torn apart in an impact at %.1f m/s", dv);
		for (DWORD c = 0; c < nv; c++)
			if (sv->vlist[c].vessel == g_focusobj) { flightevent::Post (flightevent::WARNING, "Stack broke apart", detail); break; }
	}
}

void StackBreak::WaterLoads (SuperVessel *sv, const std::vector<Vector> &partF, const Vector &T, double entry, double h)
{
	const DWORD nv = sv->nv;
	if (!structure::DamageEnabled() || h <= 0.0 || nv < 2 || partF.size() != nv) { sv->water_Xf.clear(); return; }
	const double M = sv->mass;
	if (M <= 0.0 || sv->breaking) return;
	// (stack frame) the water's acceleration of the stack, and what each
	// component must be given beyond the water's force on it
	Vector F;
	for (const Vector &f : partF) F += f;
	Vector a (F / M);
	const Vector &pmi = sv->pmi;
	Vector alpha (T.x / (M * pmi.x), T.y / (M * pmi.y), T.z / (M * pmi.z));
	Tree t = MakeTree (sv, sv->vlist, nv);
	// low-passed as Vessel::WaterLoads: a blow spread over the stroke
	double k = std::min (1.0, h * std::max (entry, 0.5) / Vessel::WATER_STROKE);
	if (sv->water_Xf.size() != nv) sv->water_Xf.assign (nv, Vector (0, 0, 0));
	std::vector<Vector> L (nv);
	for (DWORD c = 0; c < nv; c++) {
		Vector r (sv->vlist[c].rpos - sv->cg);
		Vector X ((a + crossp (r, alpha)) * t.m[c] - partF[c]);
		sv->water_Xf[c] += (X - sv->water_Xf[c]) * k;
		L[c] = sv->water_Xf[c];
	}
	for (size_t q = t.order.size(); q-- > 0; ) {
		int c = t.order[q];
		if (t.parent[c] >= 0) L[t.parent[c]] += L[c];
	}
	double worst = 0.0;
	std::vector<int> failed;
	for (DWORD c = 0; c < nv; c++) {
		int pa = t.parent[c];
		if (pa < 0) continue;
		double Sx = DockStrength (t.msub[c], t.M - t.msub[c], Spread (sv->vlist[c].vessel->Name(), sv->vlist[pa].vessel->Name()), false);
		double over = L[c].length() / Sx;
		if (over > 1.0) failed.push_back ((int)c), worst = std::max (worst, over);
	}
	if (failed.empty()) return;
	for (int c : failed) Fail (sv, Beyond (t, c), "the water", worst);
	if (sv->breaking) {
		sv->water_Xf.clear();
		char detail[256];
		snprintf (detail, sizeof (detail), "Docks torn apart hitting the water at %.1f m/s", entry);
		for (DWORD c = 0; c < nv; c++)
			if (sv->vlist[c].vessel == g_focusobj) { flightevent::Post (flightevent::WARNING, "Stack broke apart", detail); break; }
	}
}

void StackBreak::Impact (SuperVessel *sv, const char *reason)
{
	for (DWORD c = 0; c < sv->nv; c++) {
		Vessel *v = sv->vlist[c].vessel;
		for (DWORD n = 0; n < v->ndock; n++)
			if (v->dock[n]->mate) docks.push_back ({v, (int)n});
		doomed.push_back ({v, reason ? reason : "destroyed"});
	}
	sv->breaking = true;
	LOGOUT ("Stack of %s (%d vessels) %s: torn apart, every piece destroyed", sv->vlist[0].vessel->Name(), (int)sv->nv, reason);
}

// =======================================================================
// Attached children

void StackBreak::ParentDestroyed (Vessel *v, const char *reason)
{
	bool any = false;
	for (DWORD j = 0; j < v->ncattach; j++) if (v->cattach[j]->mate) any = true;
	if (!any) return;
	if (g_bStateUpdate) { // (a long step's or a relativistic impact: set down where it hit)
		parents.push_back ({v, reason ? reason : "destroyed"});
		return;
	}
	// (after the update: what the parent's contacts took off it this step,
	// the children - carried, not stopped by them - keep)
	const StateVectors &s = *v->s0;
	ReleaseChildren (v, false, reason, v->vel_pre - s.vel);
}

void StackBreak::ReleaseChildren (Vessel *v, bool destroy, const char *reason, const Vector &dv)
{
	for (DWORD j = 0; j < v->ncattach; j++) {
		AttachmentSpec *as = v->cattach[j];
		Vessel *c = as->mate;
		if (!c) continue;
		if (!v->DetachChild (as, 0.0)) continue;
		LOGOUT ("%s let go of %s (%s)", v->Name(), c->Name(), destroy ? "destroyed with it" : "its parent destroyed");
		if (destroy) {
			ReleaseChildren (c, true, reason, Vector (0, 0, 0));
			c->Destroy (reason);
		} else if (dv.length2() > 0.0 && std::isfinite (dv.x + dv.y + dv.z)) {
			c->AddVelocity (dv);
		}
	}
}

bool StackBreak::AttachmentLoads (Vessel *v, const Vector &a, const Vector &alpha, const Vector &w)
{
	bool struck = false;
	if (!v->ncattach || v->destroyed) return struck;
	for (DWORD j = 0; j < v->ncattach; j++) {
		AttachmentSpec *as = v->cattach[j];
		Vessel *c = as->mate;
		if (!c) continue;
		const Vector Fc (c->attach_Fc), tc (c->attach_tc);
		c->attach_Fc.Set (0,0,0), c->attach_tc.Set (0,0,0);
		double m = 0.0, I[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
		c->AccumulatePayload (Vector (0,0,0), Matrix (1,0,0, 0,1,0, 0,0,1), m, I);
		if (m <= 0.0) continue;
		Vector r (c->attach_rpos - v->dmg.cg);
		Vector ac (a + crossp (r, alpha) + crossp (crossp (r, w), w));
		// (what holds it: what moves it, less what other bodies press on it)
		const Vector Q (Fc - ac * m); // (what it presses on the vessel with)
		double L = Q.length();
		// (a carrier built for more than the default has latches to match: six tenths of it, so that they give before it does)
		const double lf = v->StructureReady() ? std::max (structure::LOADFACTOR, 0.6 * v->Structure().LoadFactor()) : structure::LOADFACTOR;
		double S = structure::SAFETY * structure::G0 * lf * m * Spread (v->Name(), c->Name());
		if (L <= S) continue;
		// torn loose: keeping the share of the step's change of velocity
		// the attachment could not pass on
		Vector dv ((v->vel_pre - v->s0->vel) * (1.0 - S / L));
		char cbuf[256];
		snprintf (cbuf, sizeof (cbuf), "%s: %s torn loose at %.1f g (%.1f\xC3\x97 the attachment's strength)", v->Name(), c->Name(), ac.length() / structure::G0, L / S);
		LOGOUT ("%s", cbuf);
		if (v == g_focusobj || c == g_focusobj) {
			char detail[256];
			snprintf (detail, sizeof (detail), "%s, from %s at %.1f g", c->Name(), v->Name(), ac.length() / structure::G0);
			flightevent::Post (flightevent::WARNING, "Payload torn loose", detail);
		}
		const double M = v->mass, share = 1.0 - S / L;
		const Vector Iv (v->pmi * M);
		const Matrix rrot (c->attach_rrot);
		if (!v->DetachChild (as, 0.0)) continue;
		if (Fc.length2() > 0.0 && v->mass > 0.0 && !v->supervessel && !v->attach) {
			// struck itself: the vessel took no more of the blow than the
			// attachment's strength, and gives back what it was given with the
			// payload fast to it; the payload has the rest (the whole impulse
			// of the contacts, not the share of it taken as force in the step)
			const double hJ = td.SimDT / std::max (v->contact_sr, 1e-6);
			const Vector Qs (Q * (S / L)), was (Fc * (hJ / M));
			const Vector dV (Qs * (hJ / v->mass) - was), dC ((Fc - Qs) * (hJ / m) - was);
			const Vector back (tc.x / Iv.x, tc.y / Iv.y, tc.z / Iv.z), own (tmul (rrot, tc - crossp (Fc, r)));
			const Vector Ic (c->pmi * c->mass);
			const Vector dwV (back * (-share * hJ)), dwC (Vector (own.x / Ic.x, own.y / Ic.y, own.z / Ic.z) * (share * hJ) + tmul (rrot, dwV));
			if (std::isfinite (dV.x + dV.y + dV.z + dC.x + dC.y + dC.z + dwV.x + dwV.y + dwV.z + dwC.x + dwC.y + dwC.z)) {
				v->AddVelocity (mul (v->s0->R, dV));
				c->AddVelocity (mul (v->s0->R, dC));
				v->s0->omega += dwV, c->s0->omega += dwC;
			}
			// (and its parts' loads: what the attachment still pressed on it with)
			if (v->part_Fc.size()) v->part_Fc[0] += Qs - Fc;
			if (v->part_tc.size()) v->part_tc[0] -= tc * share;
			v->contact_tau -= tc * share;
			struck = true;
		} else if (dv.length2() > 0.0 && std::isfinite (dv.x + dv.y + dv.z)) c->AddVelocity (dv);
	}
	return struck;
}

// =======================================================================
// After the update

void StackBreak::Execute ()
{
	if (docks.empty() && doomed.empty() && parents.empty()) return;
	std::vector<Dock> dk;
	std::vector<Doomed> dm;
	std::vector<Parent> pa;
	dk.swap (docks), dm.swap (doomed), pa.swap (parents);

	// the docks: released without a push, each piece keeping the stack's
	// motion at its place
	std::vector<std::pair<Vessel*,Vessel*>> apart;
	for (const Dock &d : dk) {
		Vessel *v = d.v;
		if (!g_psys->isVessel (v) || d.port < 0 || (DWORD)d.port >= v->ndock) continue;
		Vessel *mt = v->dock[d.port]->mate;
		if (!mt || !v->supervessel) continue;
		DWORD mport = v->dock[d.port]->matedock;
		g_psys->UndockVessel (v->supervessel, v, d.port, 0.0);
		mt->UnregisterDocking (mport);
		v->UnregisterDocking (d.port);
		v->undock_t = mt->undock_t = td.SimT0 + REDOCK_HOLD;
		if (v->bFRrecord) v->FRecorder_SaveEventInt ("UNDOCK", d.port);
		apart.push_back ({v, mt});
	}
	// (the pieces overlap where they were joined: no contacts between them
	// until they are apart, as a released payload)
	for (auto &pr : apart) {
		VesselBase *a = pr.first->supervessel ? (VesselBase*)pr.first->supervessel : (VesselBase*)pr.first;
		VesselBase *b = pr.second->supervessel ? (VesselBase*)pr.second->supervessel : (VesselBase*)pr.second;
		if (a != b) g_psys->Collider().Released (a, b);
	}

	// pieces destroyed where they hit (a long step's impact), with their payloads
	for (const Doomed &d : dm) {
		Vessel *v = d.v;
		if (!g_psys->isVessel (v) || v->destroyed || v->supervessel || v->attach) continue;
		ReleaseChildren (v, true, d.reason.c_str(), Vector (0, 0, 0));
		v->Destroy (d.reason.c_str());
	}
	// payloads of vessels destroyed in the update: with them
	for (const Parent &p : pa) {
		if (!g_psys->isVessel (p.v)) continue;
		ReleaseChildren (p.v, true, p.reason.c_str(), Vector (0, 0, 0));
	}
}

void StackBreak::Forget (const Vessel *v)
{
	docks.erase (std::remove_if (docks.begin(), docks.end(), [v](const Dock &d) { return d.v == v; }), docks.end());
	doomed.erase (std::remove_if (doomed.begin(), doomed.end(), [v](const Doomed &d) { return d.v == v; }), doomed.end());
	parents.erase (std::remove_if (parents.begin(), parents.end(), [v](const Parent &p) { return p.v == v; }), parents.end());
}

// =======================================================================
// The water of a stack

const hydro::Model *StackBreak::WaterModel (const SuperVessel *sv)
{
	// Each vessel's own water model (posed, without its lost parts; made
	// and kept by the vessel, so a piece torn off has it at once) in the
	// stack's frame about its centre of gravity, its cells keeping their
	// vessel's size; cells and panels belong to the vessels (parts: the
	// components). Joined again when one of them is made anew, or the
	// stack or its centre of gravity changes.
	const DWORD nv = sv->nv;
	if (!nv) return nullptr;
	std::vector<const hydro::Model*> ms (nv);
	uint64_t key = 1469598103934665603ull;
	auto mix = [&](uint64_t x) { key = (key ^ x) * 1099511628211ull; };
	auto q = [](double x) { return (uint64_t)(int64_t)llround (x * 1000.0); };
	mix (nv);
	for (DWORD c = 0; c < nv; c++) {
		const SubVesselData &sd = sv->vlist[c];
		// (as the vessel has it: not made anew for each pose - a docked
		// orbiter's engines gimballing would make it every few steps)
		const Vessel *v = sd.vessel;
		bool cur = v->water_model && v->water_model_gen == v->hull_gen && v->water_model_dmg == v->DamageVersion();
		ms[c] = cur ? v->water_model.get() : v->WaterModel ();
		mix ((uint64_t)(uintptr_t)ms[c]);
		mix (ms[c] ? (uint64_t)ms[c]->cells.size() * 131 + ms[c]->panels.size() : 0);
		mix (q (sd.rpos.x)); mix (q (sd.rpos.y)); mix (q (sd.rpos.z));
		mix (q (sd.rrot.m11)); mix (q (sd.rrot.m12)); mix (q (sd.rrot.m21)); mix (q (sd.rrot.m33));
	}
	mix (q (sv->cg.x)); mix (q (sv->cg.y)); mix (q (sv->cg.z));
	if (sv->water_cg && key == sv->water_key) return sv->water_cg.get();
	hydro::Model m;
	m.h = 1e10;
	double wv = 0.0;
	Vector wc;
	for (DWORD c = 0; c < nv; c++) {
		const hydro::Model *mc = ms[c];
		if (!mc || mc->Empty()) continue;
		const SubVesselData &sd = sv->vlist[c];
		auto place = [&](const Vector &p) { return mul (sd.rrot, p) + sd.rpos - sv->cg; };
		m.h = std::min (m.h, mc->h);
		for (const hydro::Cell &x : mc->cells) {
			hydro::Cell y (x);
			y.c = place (x.c);
			y.s = x.s > 0.0 ? x.s : mc->h;
			y.part = (int)c;
			m.cells.push_back (y);
			double v = y.w * y.s * y.s * y.s;
			wv += v, wc += y.c * v;
			m.radius = std::max (m.radius, y.c.length() + y.s);
		}
		for (const hydro::Panel &x : mc->panels) {
			hydro::Panel y (x);
			y.c = place (x.c);
			y.n = mul (sd.rrot, x.n);
			y.part = (int)c;
			m.panels.push_back (y);
			m.area += y.area;
			m.radius = std::max (m.radius, y.c.length() + y.size);
		}
		m.length = std::max (m.length, mc->length);
	}
	if (m.cells.empty()) { // (no hulls at all: a sphere of its size)
		m = hydro::Sphere (Vector (0, 0, 0), 0.5 * sv->size);
		for (hydro::Cell &x : m.cells) x.part = 0;
		for (hydro::Panel &x : m.panels) x.part = 0;
	} else {
		m.volume = wv;
		m.centroid = wv > 0.0 ? wc / wv : Vector (0, 0, 0);
		// (its extent: the longest of its vessels', or its own span)
		double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
		for (const hydro::Cell &x : m.cells)
			for (int k = 0; k < 3; k++) lo[k] = std::min (lo[k], x.c.data[k]), hi[k] = std::max (hi[k], x.c.data[k]);
		for (int k = 0; k < 3; k++) m.length = std::max (m.length, hi[k] - lo[k]);
	}
	bool first = !sv->water_cg;
	sv->water_cg = std::make_unique<hydro::Model> (std::move (m));
	sv->water_key = key;
	if (first) LOGOUT ("Water model of the stack of %s (%d vessels): %.1f m3 in %d cells, %d panels",
		sv->vlist[0].vessel->Name(), (int)nv, sv->water_cg->volume, (int)sv->water_cg->cells.size(), (int)sv->water_cg->panels.size());
	return sv->water_cg.get();
}

// =======================================================================
// SuperVessel: the hooks

void SuperVessel::ContactsResolved (const std::vector<contact::Point> &pts, int index, double h, const std::vector<contact::Body> *pre)
{
	StackBreak::ContactLoads (this, pts, index, h, pre);
}

void SuperVessel::Impacted (const Vector &gpos, const Vector &gvel, double speed)
{
	VesselBase::Impacted (gpos, gvel, speed);
	double crash = impactWater ? Vessel::WATER_CRASH_SPEED : Vessel::CRASH_SPEED;
	char cbuf[256];
	snprintf (cbuf, sizeof (cbuf), "hit %s at %.0f m/s", proxybody ? proxybody->Name() : "the ground", speed);
	if (structure::DamageEnabled() && speed > crash && nv > 1) {
		landPending = false; // (not set down: its pieces are destroyed there, as a lone vessel)
		StackBreak::Impact (this, cbuf);
	} else {
		LOGOUT ("Stack of %s %s: set down (a step of %.1f s)", nv ? vlist[0].vessel->Name() : "?", cbuf, td.SimDT);
	}
}

void SuperVessel::HydroStep (double h)
{
	// (docks torn apart by the water: the stack does not take the step's
	// water; its pieces meet it on their own in the next step)
	Vector rpa (rpos_add), rva (rvel_add);
	StateVectors s;
	s.Set (*s1);
	VesselBase::HydroStep (h);
	if (breaking) {
		rpos_add = rpa, rvel_add = rva;
		s1->Set (s);
	}
	// the components: within reach of the water (their elements under it
	// lose their air), the wetting itself shown by the one nearest the
	// wetted surface's centre (spray, splashdown)
	int wetc = -1;
	if (water.wet) {
		double bd = 1e100;
		for (DWORD c = 0; c < nv; c++) {
			double d = (s1->pos + mul (s1->R, vlist[c].rpos - cg)).dist (water.contact);
			if (d < bd) bd = d, wetc = (int)c;
		}
	}
	for (DWORD c = 0; c < nv; c++) {
		Vessel *v = vlist[c].vessel;
		if ((int)c == wetc) v->water = water, v->water_vel = water_vel;
		else {
			bool near = water.near;
			v->water = WaterState ();
			v->water.near = near;
		}
	}
}

const hydro::Model *SuperVessel::WaterModel () const
{
	return StackBreak::WaterModel (this);
}

void SuperVessel::WaterLoads (const hydro::Result &r, double h)
{
	// (the torque in Orbiter's sense: the water's is crossp (r, F))
	StackBreak::WaterLoads (this, r.partF, -r.T, r.entrySpeed, h);
}

void SuperVessel::TakeFloat ()
{
	// calm in the water: at rest afloat as it is (its pieces' equilibrium
	// together is where it has settled)
	if (!proxyplanet || fstatus != FLIGHTSTATUS_FREEFLIGHT || !nv) return;
	Vector pl (tmul (proxyplanet->s0->R, s0->pos - proxyplanet->s0->pos));
	double lng, lat, rad;
	proxyplanet->LocalToEquatorial (pl, lng, lat, rad);
	InitLanded (proxyplanet, lng, lat, LandedHeading (lng, lat));
	water.afloat = true;
	water.near = true;
	LOGOUT ("Stack of %s rests afloat at %.1f s", vlist[0].vessel->Name(), td.SimT1);
}
