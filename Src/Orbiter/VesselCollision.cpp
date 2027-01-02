// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "VesselCollision.h"
#include "CoreStats.h"
#include "Celbody.h"
#include "Planet.h"
#include "Base.h"
#include "TimeData.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "Psys.h"

extern PlanetarySystem *g_psys;

extern TimeData td;

namespace {
	const double FRICTION = 0.4;        // friction coefficient between vessels
	// two free docking ports closer than PORT_RANGE, approaching each other
	// within the docking limits (speed, alignment, PORT_OFFSET off each
	// other's axis): no contacts within PORT_CLEARANCE of them (the vessels
	// are docking; too fast or askew, they collide)
	const double PORT_RANGE = 5.0;      // [m]
	const double PORT_OFFSET = 1.0;     // [m]
	const double PORT_CLEARANCE = 1.5;  // [m]
	const double PORT_FACE_R = 1.0;     // [m] radius of a docking port's face (refused: the faces meet)
	const double RESTITUTION = 0.3;     // vessels bumping into each other part again (not at rest on each other)
	// a payload let go is apart from its vessel once nothing of the two has
	// overlapped for this long [s]
	const double APART_T = 1.0;
	// a piece broken off a vessel, not apart from it after SETTLE_T [s],
	// moving slower than SETTLE_V [m/s] against it: pushed out of it at
	// PUSH_OUT [m/s] at most
	const double SETTLE_T = 1.0;
	const double SETTLE_V = 0.5;
	const double PUSH_OUT = 0.5;

	// bounding sphere of a vessel's hulls (about its centre of gravity)
	double HullRadius (const std::vector<collision::HullRef> &hl, const Vector &cg)
	{
		double r = 0.0;
		for (const auto &h : hl)
			r = std::max (r, (h.pos + mul (h.R, h.hull->centre) - cg).length() + h.hull->radius + collision::SKIN);
		return r;
	}

	// two placed hulls apart along the line between their centres by more than
	// margin (their cores farther apart than margin and both skins, GJK's
	// tolerance aside): convex::Collide finds no contact, at the cost of two
	// support points instead of GJK's iterations
	bool ApartAlong (const convex::Placed &a, const convex::Placed &b, const Vector &ca, const Vector &cb, double margin)
	{
		Vector d (cb - ca);
		double l = d.length();
		if (!(l > 1e-9)) return false;
		d /= l;
		double gap = dotp (b.Support (-d), d) - dotp (a.Support (d), d);
		return gap > margin + a.skin + b.skin + 1e-6;
	}

	// relative speed of two bodies' furthest points (bound)
	double SpeedBound (VesselBase *a, VesselBase *b, double ra, double rb)
	{
		return (a->GVel() - b->GVel()).length() + a->AngularVelocity().length()*ra + b->AngularVelocity().length()*rb;
	}
}

// ==============================================================

void VesselCollider::Begin (const std::vector<VesselBase*> &bodies, double h)
{
	pairs.clear();
	basePairs.clear();
	dynamic.clear();
	if (h <= 0.0) return;

	// candidates: vessels with hulls, moving or at rest on the ground
	struct Cand { VesselBase *v; double r; bool dyn; };
	std::vector<Cand> cand;
	// (releases of vessels that no longer exist, or are attached, docked)
	releases.erase (std::remove_if (releases.begin(), releases.end(), [&](const Release &r) {
		bool fa = false, fb = false;
		for (VesselBase *v : bodies) {
			if (v->IsComponent()) continue;
			if (v == r.a) fa = true;
			if (v == r.b) fb = true;
		}
		return !fa || !fb || r.clear; }), releases.end());

	for (VesselBase *v : bodies) {
		v->contact_deferred = false;
		if (v->IsComponent()) continue;
		bool dyn = v->fstatus == FLIGHTSTATUS_FREEFLIGHT && !v->InPlayback();
		if (!dyn && v->fstatus != FLIGHTSTATUS_LANDED) continue;
		double r = v->CollisionRadius();
		if (r < 0.0) continue;
		const Vector &p = v->s0->pos;
		if (!std::isfinite (p.x) || !std::isfinite (p.y) || !std::isfinite (p.z)) continue; // (a state gone bad: near nothing)
		cand.push_back ({v, r, dyn});
	}

	for (size_t i = 0; i < cand.size(); i++)
		for (size_t j = i+1; j < cand.size(); j++) {
			const Cand &a = cand[i], &b = cand[j];
			if (!a.dyn && !b.dyn) continue;
			// (a relativistic vessel: a step reaches millions of km; contacts
			// can't resolve such passes; its impacts on bodies: RelFlight.cpp)
			if (a.v->Relativistic() || b.v->Relativistic() || a.v->Carried() || b.v->Carried()) continue;
			double d = a.v->s0->pos.dist (b.v->s0->pos);
			double reach = a.r + b.r + SpeedBound (a.v, b.v, a.r, b.r)*h + 0.1;
			if (!(d <= reach)) continue; // (also a state gone bad: not paired with every vessel)
			// (the contacts take the paths over the step as straight. Where gravity
			// bends them apart by more than the vessels' size within it - at a high
			// time acceleration, vessels on different orbits - they say nothing of
			// a meeting: ships left in orbit "collided" across a planet, and were
			// thrown out of their orbits)
			if (d > a.r + b.r && h > 1.0) {
				double bend = 0.5 * (g_psys->Gacc (a.v->s0->pos) - g_psys->Gacc (b.v->s0->pos)).length() * h * h;
				if (bend > a.r + b.r) continue;
			}
			pairs.push_back ({a.v, b.v});
			for (const Cand *c : {&a, &b})
				if (c->dyn && std::find (dynamic.begin(), dynamic.end(), c->v) == dynamic.end()) {
					dynamic.push_back (c->v);
					c->v->contact_deferred = true;
				}
		}

	// moving vessels near the structures of surface bases
	for (const Cand &c : cand) {
		if (!c.dyn || !c.v->proxybody || c.v->proxybody->Type() != OBJTP_PLANET || c.v->Relativistic() || c.v->Carried()) continue;
		const Planet *pl = (const Planet*)c.v->proxybody;
		for (DWORD i = 0; i < pl->nBase(); i++) {
			const Base *b = pl->GetBase (i);
			double reach = c.r + c.v->GVel().dist (b->GVel())*h + 0.1;
			if (reach - c.r > VesselBase::OBSTACLE_REACH) continue; // (a step this long can't resolve structures: as Vessel's obstacles)
			// (cheap test with the base's size first: its hulls are made when first needed)
			// (written so that a NaN distance fails: it would pair the vessel with every base)
			if (!(c.v->s0->pos.dist (b->GPos()) <= b->Size() + 2e3 + reach)) continue;
			if (b->CollisionHulls().empty() || !(c.v->s0->pos.dist (b->GPos()) <= b->CollisionRadius() + reach)) continue;
			basePairs.push_back ({c.v, b});
			if (std::find (dynamic.begin(), dynamic.end(), c.v) == dynamic.end()) {
				dynamic.push_back (c.v);
				c.v->contact_deferred = true;
			}
		}
	}
}

// ==============================================================

void VesselCollider::Resolve (double h)
{
	if (pairs.empty() && basePairs.empty()) return;

	// bodies: the moving vessels of the pairs; positions relative to the
	// first of them (precision)
	const Vector O (dynamic[0]->StartState().pos);
	std::map<VesselBase*, int> index;
	std::vector<contact::Body> bodies;
	for (VesselBase *v : dynamic) {
		index[v] = (int)bodies.size();
		bodies.push_back (v->ContactBody());
	}

	std::vector<contact::Point> pts;
	std::vector<VesselBase*> owner; // (points against a vessel at rest: that vessel)
	// their ground contacts
	corestats::Clock clk;
	for (VesselBase *v : dynamic)
		if (v->proxybody) v->CollectGroundContacts (v->StartState(), v->StartState(), index[v], h, pts);
	clk.End (corestats::GROUND);
	corestats::count[corestats::GROUND_POINTS] += pts.size();

	// velocity of a point of a vessel at rest on the ground (global position g)
	auto LandedVel = [](VesselBase *v, const Vector &g) {
		const CelestialBody *cb = v->proxybody;
		if (!cb) return v->s1->vel;
		Vector pl (tmul (cb->s0->R, g - cb->s0->pos));
		double wrot = Pi2 / cb->RotT();
		return cb->s1->vel + mul (cb->s1->R, Vector (-pl.z*wrot, 0, pl.x*wrot));
	};

	// contacts between the hulls of each pair
	std::vector<collision::HullRef> ha, hb;
	std::vector<Vector> ca, cb;
	std::vector<collision::Port> pa, pb;
	std::vector<Vector> excl;
	std::vector<bool> landed;
	for (const Pair &pr : pairs) {
		VesselBase *A = pr.a, *B = pr.b;
		ha.clear(); hb.clear();
		A->CollectHulls (A->StartState(), ha);
		B->CollectHulls (B->StartState(), hb);

		// (no contacts close to free docking ports approaching each other)
		pa.clear(); pb.clear(); excl.clear();
		A->CollectFreePorts (A->StartState(), pa);
		B->CollectFreePorts (B->StartState(), pb);
		for (const collision::Port &p : pa)
			for (const collision::Port &q : pb) {
				if (p.pos.dist (q.pos) > PORT_RANGE || collision::DockCapture (p, q, PORT_OFFSET)) continue;
				excl.push_back (p.pos - O), excl.push_back (q.pos - O);
			}

		double ra = HullRadius (ha, A->StartState().pos), rb = HullRadius (hb, B->StartState().pos);
		double margin = SpeedBound (A, B, ra, rb)*h + 0.05;
		// (only the hulls that reach the other vessel's bounding sphere)
		auto Near = [&](std::vector<collision::HullRef> &hl, const Vector &c, double r) {
			hl.erase (std::remove_if (hl.begin(), hl.end(), [&](const collision::HullRef &x) {
				return (x.pos + mul (x.R, x.hull->centre)).dist (c) > x.hull->radius + collision::SKIN + r + margin; }), hl.end());
		};
		Near (ha, B->StartState().pos, rb);
		Near (hb, A->StartState().pos, ra);
		bool dynA = index.count (A) > 0, dynB = index.count (B) > 0;
		Vector cgA (A->StartState().pos - O), cgB (B->StartState().pos - O);

		// (a payload released from the other: hull pairs overlapping since)
		Release *rel = nullptr;
		for (Release &r : releases)
			if ((r.a == A && r.b == B) || (r.a == B && r.b == A)) rel = &r;
		if (rel && rel->piece && !rel->settled && td.SimT0 - rel->t > SETTLE_T && SpeedBound (A, B, ra, rb) < SETTLE_V)
			rel->settled = true;
		if (rel && rel->closing && !rel->settled && dotp (rel->b == B ? B->GVel() - A->GVel() : A->GVel() - B->GVel(), rel->dir) < -0.1)
			rel->settled = true; // [stacks] (a separated stage closing in along its joint at > 0.1 m/s: they collide, pushed apart slowly)
		bool touching = false;

		// contacts of hull x (of vessel X) with hull y (of vessel Y)
		convex::Manifold mf;
		auto Test = [&](VesselBase *X, const collision::HullRef &x, bool dynX, const Vector &cgX, const Vector &cx,
		                VesselBase *Y, const collision::HullRef &y, bool dynY, const Vector &cgY, const Vector &cy) {
			convex::Placed px{x.hull, x.R, x.pos - O, collision::SKIN}, py{y.hull, y.R, y.pos - O, collision::SKIN};
			if (ApartAlong (px, py, cx, cy, margin)) return;
			if (!convex::Collide (px, py, margin, mf)) return;
			if (rel) {
				// (released from each other: no contacts while any parts touch)
				for (int k = 0; k < mf.npt; k++) if (mf.sep[k] < collision::SKIN) touching = true;
				if (!rel->settled) return;
				// [stacks] (a stage closing in again along the joint: only faces that meet
				// along it - the joint's own; parts nested at the joint, an engine bell in
				// an interstage, would only push them sideways or hold them together)
				if (rel->closing && std::fabs (dotp (mf.n, rel->dir)) < 0.7) return;
			}
			for (int k = 0; k < mf.npt; k++) {
				const Vector &g = mf.pt[k];        // the point (relative to O)
				bool skip = false;
				for (const Vector &e : excl) if (g.dist (e) < PORT_CLEARANCE) { skip = true; break; }
				if (skip) continue;
				contact::Point p;
				p.C = rel ? std::max (mf.sep[k], -PUSH_OUT * h) : mf.sep[k]; // (a piece settled in its vessel: slowly out)
				p.k = p.c = 0.0;
				p.mu1 = p.mu2 = FRICTION;
				p.e = rel ? 0.0 : RESTITUTION;
				p.warm = nullptr;
				p.what = contact::VESSEL;
				if (dynX) {
					p.a = index[X], p.ra = g - cgX, p.n = mf.n;   // (out of y, towards x)
					p.onA = x.aboard, p.onB = y.aboard;
					if (dynY) p.b = index[Y], p.rb = g - cgY;
					else      p.b = -1, p.vs = LandedVel (Y, g + O);
				} else {    // (X at rest: the contact acts on Y)
					p.a = index[Y], p.ra = g - cgY, p.n = -mf.n;
					p.onA = y.aboard;
					p.b = -1, p.vs = LandedVel (X, g + O);
				}
				contact::Tangents (p.n, Vector(1,0,0), p.t1, p.t2);
				owner.resize (pts.size(), nullptr);
				pts.push_back (p);
				owner.push_back (!dynX ? X : !dynY ? Y : nullptr);
			}
		};
		// (the hulls' bounding spheres first: their centres relative to O once
		// per pair of vessels, not for each pair of hulls)
		ca.resize (ha.size()), cb.resize (hb.size());
		for (size_t i = 0; i < ha.size(); i++) ca[i] = (ha[i].pos - O) + mul (ha[i].R, ha[i].hull->centre);
		for (size_t j = 0; j < hb.size(); j++) cb[j] = (hb[j].pos - O) + mul (hb[j].R, hb[j].hull->centre);
		for (size_t i = 0; i < ha.size(); i++)
			for (size_t j = 0; j < hb.size(); j++) {
				if (ca[i].dist (cb[j]) > ha[i].hull->radius + hb[j].hull->radius + 2.0*collision::SKIN + margin) continue;
				Test (A, ha[i], dynA, cgA, ca[i], B, hb[j], dynB, cgB, cb[j]);
			}
		if (rel && touching) rel->touched = td.SimT0;
		if (rel && !touching && (rel->piece || rel->closing || td.SimT0 - rel->touched > APART_T))
			rel->clear = true; // (apart: they collide from now on)

		// (two ports facing each other, docking refused - too fast, askew: their
		// faces meet. The hulls of a docking ring and an adapter leave room for
		// one in the other - for docking - and a refused glider slid on into
		// the station through the port)
		for (const collision::Port &pp : pa)
			for (const collision::Port &qq : pb) {
				Vector d (qq.pos - pp.pos);
				if (d.length() > PORT_RANGE || dotp (pp.dir, qq.dir) > -0.5) continue;
				if (!collision::DockCapture (pp, qq, PORT_OFFSET)) continue; // (docking: no contact)
				double sep = dotp (d, pp.dir);                       // (along A's port axis: < 0 into each other)
				double off = (d - pp.dir * sep).length();
				if (off > PORT_FACE_R || sep > margin + collision::SKIN) continue;
				if (!dynA && !dynB) continue;
				Vector g ((pp.pos + qq.pos) * 0.5 - O);
				contact::Point p;
				p.C = sep;
				p.k = p.c = 0.0;
				p.mu1 = p.mu2 = FRICTION;
				p.e = RESTITUTION;
				p.warm = nullptr;
				p.what = contact::VESSEL;
				if (dynA) {
					p.a = index[A], p.ra = g - cgA, p.n = -pp.dir; // (out of B, towards A)
					if (dynB) p.b = index[B], p.rb = g - cgB;
					else      p.b = -1, p.vs = LandedVel (B, g + O);
				} else {
					p.a = index[B], p.ra = g - cgB, p.n = pp.dir;
					p.b = -1, p.vs = LandedVel (A, g + O);
				}
				contact::Tangents (p.n, Vector(1,0,0), p.t1, p.t2);
				owner.resize (pts.size(), nullptr);
				pts.push_back (p);
				owner.push_back (!dynA ? A : !dynB ? B : nullptr);
			}
	}

	// contacts with base structures (fixed to the turning ground)
	for (const BasePair &bp : basePairs) {
		VesselBase *A = bp.v;
		const Base *B = bp.base;
		ha.clear();
		A->CollectHulls (A->StartState(), ha);
		double ra = HullRadius (ha, A->StartState().pos);
		const Vector cgA (A->StartState().pos - O);
		const CelestialBody *cb = A->proxybody;
		double wrot = Pi2 / cb->RotT();
		double margin = ((A->GVel() - B->GVel()).length() + A->AngularVelocity().length()*ra)*h + 0.05;
		convex::Manifold mf;
		for (const collision::Hull &y : B->CollisionHulls()) {
			Vector cy (B->GPos() + mul (B->GRot(), y.centre));
			if (cy.dist (A->StartState().pos) > y.radius + ra + collision::SKIN + margin) continue;
			auto key = std::make_pair ((const VesselBase*)A, (const void*)&y);
			bool wasInside = inside.count (key) > 0;
			bool touching = false;
			for (const auto &x : ha) {
				convex::Placed px{x.hull, x.R, x.pos - O, collision::SKIN}, py{&y, B->GRot(), B->GPos() - O, 0.0};
				Vector cx (px.pos + mul (x.R, x.hull->centre));
				if (cx.dist (cy - O) > x.hull->radius + y.radius + collision::SKIN + margin) continue;
				if (!convex::Collide (px, py, margin, mf)) continue;
				for (int k = 0; k < mf.npt; k++) {
					if (mf.sep[k] < collision::SKIN) touching = true;
					// (deep in it when first met: placed inside, not driven in)
					if (!wasInside && mf.sep[k] < -0.2) { inside.insert (key); wasInside = true; }
				}
				if (wasInside) continue;
				for (int k = 0; k < mf.npt; k++) {
					const Vector &g = mf.pt[k];
					contact::Point p;
					p.C = mf.sep[k];
					p.k = p.c = 0.0;
					p.mu1 = p.mu2 = FRICTION;
					p.warm = nullptr;
					p.what = contact::STRUCTURE;
					p.a = index[A], p.ra = g - cgA, p.n = mf.n; // (out of the structure)
					p.onA = x.aboard;
					p.b = -1;
					Vector pl (tmul (cb->s0->R, g + O - cb->s0->pos));
					p.vs = cb->s1->vel + mul (cb->s1->R, Vector (-pl.z*wrot, 0, pl.x*wrot));
					contact::Tangents (p.n, Vector(1,0,0), p.t1, p.t2);
					owner.resize (pts.size(), nullptr);
					pts.push_back (p);
					owner.push_back (nullptr);
				}
			}
			if (wasInside && !touching) inside.erase (key); // (clear of it: collides from now on)
		}
	}

	std::vector<Vector> P, L;
	std::vector<contact::Body> pre (bodies); // (the velocities before)
	contact::Solve (pts, bodies, h, &P, &L);
	// (docked stacks first: one whose docks fail in the step (StackBreak.h)
	// takes none of its contacts' response, nor do the bodies it touched -
	// nor their loads: its pieces meet them on their own in the next step)
	std::vector<char> skip (bodies.size(), 0);
	for (VesselBase *v : dynamic)
		if (v->IsStack ()) v->ContactsResolved (pts, index[v], h, &pre);
	for (VesselBase *v : dynamic) {
		if (!v->StackBreaking ()) continue;
		int i = index[v];
		skip[i] = 1;
		for (const contact::Point &p : pts) {
			if (p.a == i && p.b >= 0) skip[p.b] = 1;
			if (p.b == i && p.a >= 0) skip[p.a] = 1;
		}
	}
	for (VesselBase *v : dynamic)
		if (!v->IsStack () && !skip[index[v]]) v->NoteTouches (pts, index[v], h, &pre), v->ContactsResolved (pts, index[v], h, &pre);
	// (who touches whom: the Docking MFD shows a vessel pressed against its target)
	for (size_t k = 0; k < pts.size(); k++) {
		const contact::Point &p = pts[k];
		if (p.ln <= 0.0 || p.a < 0) continue;
		VesselBase *a = dynamic[p.a];
		VesselBase *b = p.b >= 0 ? dynamic[p.b] : (k < owner.size() ? owner[k] : nullptr);
		if (!b) continue;
		a->contact_vessel = b, a->contact_vessel_t = td.SimT1;
		b->contact_vessel = a, b->contact_vessel_t = td.SimT1;
	}

	for (VesselBase *v : dynamic) {
		int i = index[v];
		const contact::Body &b = bodies[i];
		bool touched = P[i].length() || L[i].length() || b.vp.length() || b.wp.length();
		v->contact_force = tmul (v->StartState().R, P[i]/h);
		v->contact_moment = tmul (v->StartState().R, L[i]/h);
		if (!touched || skip[i]) continue;
		// (close to a planet's surface: positions relative to the turning ground)
		bool ground = v->proxybody && v->sp.alt < 2.0*v->Size() + 1e3;
		v->ApplyContactVelocity (bodies[i], h, ground);
		v->ContactStateChanged ();
	}

	// vessels at rest that were hit become dynamic
	for (size_t k = 0; k < owner.size(); k++)
		if (owner[k] && pts[k].ln > 0.0) owner[k]->WakeFromContact ();

	for (VesselBase *v : dynamic) v->contact_deferred = false;
}

// ==============================================================

void VesselCollider::Released (VesselBase *parent, VesselBase *payload, bool piece, const Vector *apart)
{
	if (!parent || !payload || parent == payload) return;
	Release r;
	r.a = parent, r.b = payload, r.piece = piece, r.t = r.touched = td.SimT0;
	if (apart && apart->length() > 0.0) r.closing = true, r.dir = apart->unit(); // [stacks]
	releases.push_back (r);
}

void VesselCollider::ForgetBase (const Base *base)
{
	// (vessels inside a part of its structure: those parts are gone; a part
	// of the new base met overlapping is passed through until apart, as at load)
	const std::vector<collision::Hull> &h = base->CollisionHullsIfReady ();
	if (!h.empty ()) {
		const void *a = h.data (), *b = h.data () + h.size ();
		for (auto it = inside.begin(); it != inside.end(); )
			it = (it->second >= a && it->second < b) ? inside.erase (it) : std::next (it);
	}
	basePairs.clear ();
}

void VesselCollider::Forget (VesselBase *v)
{
	releases.erase (std::remove_if (releases.begin(), releases.end(), [v](const Release &r) { return r.a == v || r.b == v; }), releases.end());
	for (auto it = inside.begin(); it != inside.end(); ) it = it->first == v ? inside.erase (it) : std::next (it);
	pairs.clear(), basePairs.clear(), dynamic.clear();
}
