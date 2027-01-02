// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Orbiter.h"
#include <algorithm>
#include <cmath>
#include "Vesselbase.h"
#include "CoreStats.h"
#include "Sea.h"
#include "Psys.h"
#include "Planet.h"
#include "Astro.h"

using std::max;

extern PlanetarySystem *g_psys;
extern TimeData td;
extern char DBG_MSG[256];


// =======================================================================

void SurfParam::Set (const StateVectors &s, const StateVectors &s_ref, const CelestialBody *_ref,
					 std::vector<ElevationTile> *etilecache, WindPrm *windprm)
{
	// Calculate surface parameters for arbitrary state of object and reference planet

	static const double eps = 1e-4;
	static const double alt_max = 1e5; // for now

	ref = _ref;
	Planet *planet = (ref->Type() == OBJTP_PLANET ? (Planet*)ref : 0);

	Vector Prel = s.pos - s_ref.pos;
	ploc = tmul (s_ref.R, Prel);
	ref->LocalToEquatorial (ploc, lng, lat, rad);
	slng = sin(lng), clng = cos(lng);
	slat = sin(lat), clat = cos(lat);
	alt0 = alt = rad - ref->Size();
	elev = 0.0;
	noGround = false;
	surfnml.Set(0,1,0);
	if (etilecache && alt < alt_max) {
		if (ref->Type() == OBJTP_PLANET) {
			ElevationManager *emgr = ((Planet*)ref)->ElevMgr();
			if (emgr) {
				int reslvl = (int)(32.0-log(max(alt0,100.0))*LOG2);
				elev = emgr->ElevationUnder (lat, lng, alt0, reslvl, etilecache, &surfnml, &elev_lvl); // [basebuilder] M7 (not a deck over it)
				if (elev <= NO_GROUND) elev = 0.0, noGround = true; // [basebuilder] M7 (a gas giant off its decks: over its mean radius, as before)
				alt -= elev;
			}
		}
	}

	Vector Snm (tmul (s.R, Prel));
	Snm.unify(); // planet surface normal below ship in ship's local coords
	pitch = asin (Snm.z);
	if (fabs (Snm.x) > eps || fabs (Snm.y) > eps)
		bank = atan2 (Snm.x, Snm.y);
	else
		bank = 0.0;

	// ground speed
	Vector vrel = s.vel - s_ref.vel;
	double vref = Pi2/ref->RotT() * rad * clat; // speed of a point at vessel position fixed in planet frame
	groundvel_glob.Set (vrel - mul (s_ref.R, Vector(-vref*slng,0.0,vref*clng)));  // ground velocity in global frame
	groundvel_ship.Set (tmul (s.R, groundvel_glob));  // ground velocity in ship frame
	groundspd = groundvel_glob.length();

	// vertical velocity
	vspd = dotp(vrel, Prel.unit());

	// airspeed
	Vector windvel_glob(0,0,0);
	if (planet)
		windvel_glob.Set (mul (s_ref.R, planet->WindVelocity (lng, lat, alt, 1, windprm)));

	airvel_glob.Set (groundvel_glob - windvel_glob);
	airvel_ship.Set (tmul (s.R, airvel_glob));
	airspd = airvel_glob.length();

	// rotation from planet local coords to local horizon
	L2H.Set (-slng, 0, clng,
		     clat*clng, slat, clat*slng,
			 -slat*clng, clat, -slat*slng);

	// map ship's forward axis into local horizon frame
	Vector RZloc = mul(L2H, tmul(s_ref.R, Vector (s.R.m13, s.R.m23, s.R.m33)));
	if (fabs (RZloc.x) > eps || fabs(RZloc.z) > eps)
		dir = atan2 (RZloc.x, RZloc.z);
	else {  // ship is pointing vertically up - take ship's negative y-axis for direction
		Vector RYloc = mul(L2H, tmul(s_ref.R, Vector (-s.R.m12, -s.R.m22, -s.R.m32)));
		dir = atan2 (RYloc.x, RYloc.z);
	}
	if (dir < 0.0) dir += Pi2;

	// atmospheric parameters
	if (is_in_atm = (planet && planet->HasAtmosphere() && rad < planet->AtmRadLimit())) {
		ATMPARAM prm;
		planet->GetAtmParam (alt0, lng, lat, &prm);
		atmT   = prm.T;
		atmp   = prm.p;
		atmrho = prm.rho;
		dynp   = 0.5*atmrho*airspd*airspd;           // dynamic pressure
		atmM   = airspd / planet->AtmSoundSpeed (atmT); // Mach number
	} else {
		atmT = atmp = atmrho = atmM = 0.0;
		dynp = 0.0;
	}
}

// -----------------------------------------------------------------------

double SurfParam::ComputeAltitude(const StateVectors &s, const StateVectors &s_ref, const CelestialBody *_ref,
	std::vector<ElevationTile> *etilecache)
{
	static const double alt_max = 1e5; // for now

	double _lng, _lat, _rad;
	Vector ploc = tmul (s_ref.R, s.pos - s_ref.pos);
	_ref->LocalToEquatorial (ploc, _lng, _lat, _rad);
	double _alt = _rad - _ref->Size();
	if (etilecache && _alt < alt_max && _ref->Type() == OBJTP_PLANET) {
		ElevationManager *emgr = ((Planet*)_ref)->ElevMgr();
		if (emgr) {
			int reslvl = (int)(32.0-log(max(_alt,100.0))*LOG2);
			double elev = emgr->ElevationUnder (_lat, _lng, _alt, reslvl, etilecache);
			if (elev > NO_GROUND) _alt -= elev; // [basebuilder] M7 (a gas giant off its decks)
		}
	}
	return _alt;
}

// -----------------------------------------------------------------------

void SurfParam::SetLanded (double _lng, double _lat, double _alt, double _dir, const Vector &nml, const CelestialBody *_ref, double under)
{
	static const double eps = 1e-6;

	ref = _ref;
	Planet *planet = (ref->Type() == OBJTP_PLANET ? (Planet*)ref : 0);

	lng = _lng;
	lat = _lat;
	alt = _alt;
	rad = ref->Size() + alt + (planet ? planet->ElevationUnder (lng, lat, under) : 0.0);
	alt0 = rad - ref->Size(); // [basebuilder] (set down at run time: the mean-radius altitude was the one from before, off by the planet's motion in the frame - 230 m on the Moon)
	slng = sin(lng), clng = cos(lng), slat = sin(lat), clat = cos(lat);
	ref->EquatorialToLocal (slng, clng, slat, clat, rad, ploc);

	L2H.Set (-slng, 0, clng,
		     clat*clng, slat, clat*slng,
			 -slat*clng, clat, -slat*slng);

	pitch = atan2 (nml.z, nml.y);
	if (fabs (nml.x) > eps || fabs (nml.y) > eps)
		bank = atan2 (nml.x, nml.y);
	else
		bank = 0.0;
	dir = _dir;
	airvel_glob.Set (0,0,0);
	airvel_ship.Set (0,0,0);
	groundvel_glob.Set (0,0,0);
	groundvel_ship.Set (0,0,0);
	airspd = groundspd = 0.0;

	if (is_in_atm = (planet && planet->HasAtmosphere() && rad < planet->AtmRadLimit())) {
		ATMPARAM prm;
		planet->GetAtmParam (rad - ref->Size(), lng, lat, &prm); // (above the mean radius, as in flight: not above the ground, a floating base's deck)
		atmT   = prm.T;
		atmp   = prm.p;
		atmrho = prm.rho;
		atmM   = airspd / planet->AtmSoundSpeed (atmT); // Mach number
	} else {
		atmT = atmp = atmrho = atmM = 0.0;
	}
	dynp = 0.0;
}


// =======================================================================
// class VesselBase
// =======================================================================

VesselBase::VesselBase (): RigidBody ()
{
	etile.resize(2);
}

// =======================================================================

VesselBase::VesselBase (double _mass, double _size, const Vector &_pmi)
: RigidBody (_mass, _size, _pmi)
{
	etile.resize(2);
}

// =======================================================================

void VesselBase::SetDefaultState ()
{
	RigidBody::SetDefaultState ();

	fstatus   = FLIGHTSTATUS_FREEFLIGHT;
	proxybody = 0;
	proxyplanet = 0;
	proxybase = 0;
	bSurfaceContact = false;
	LandingTest.testing = false;
	proxyT    = -(double)rand()*100.0/(double)RAND_MAX - 1.0;
	// distribute update times

	windp.pert_t = 0;
	windp.pert_v.Set(0,0,0);
	windp.pert_v2.Set(0,0,0);
}

// =======================================================================

bool VesselBase::Activate (bool force)
{
	if (fstatus == FLIGHTSTATUS_LANDED || force) {
		fstatus = FLIGHTSTATUS_FREEFLIGHT;
		rpos_base = s0->pos;
		rpos_add.Set (0,0,0);
		rvel_base = s0->vel;
		rvel_add.Set (0,0,0);
		return true;
	} else
		return false;
}

// =======================================================================

void VesselBase::PostUpdate ()
{
	TakePendingLanding ();
	// (free and calm: comes to rest afloat; resting afloat in a new pose: rests anew)
	if (floatPending) {
		floatPending = false;
		if (fstatus == FLIGHTSTATUS_FREEFLIGHT && !IsComponent()) TakeFloat ();
	}
	if (floatRedo) {
		floatRedo = false;
		if (fstatus == FLIGHTSTATUS_LANDED && water.afloat && !IsComponent()) TakeFloat ();
	}
	// Check periodically for proxy-bodies
	// (each step while relativistic: a fast vessel crosses spheres of influence within seconds)
	if (fstatus == FLIGHTSTATUS_FREEFLIGHT && (td.SimT1 > proxyT || Relativistic() || Carried())) {
		UpdateProxies ();
		proxyT = td.SimT1 + 100.0;  // update every 100 seconds
	}

	// Check for surface contact
	bSurfaceContact = (fstatus == FLIGHTSTATUS_LANDED || CheckSurfaceContact());

	// Check for switching to LANDED status
	if (fstatus != FLIGHTSTATUS_LANDED && !IsComponent()) // only top-level vessels perform this check
		CheckLanded ();
}

// =======================================================================

void VesselBase::UpdateSurfParams ()
{
	if (proxybody) sp.Set (s1 ? *s1 : *s0, proxybody->s1 ? *proxybody->s1 : *proxybody->s0, proxybody, &etile, &windp);
}

// =======================================================================

void VesselBase::CheckLanded ()
{
	// (in the water: resting afloat is found by the water's step)
	if (water.near && water.wet) { LandingTest.testing = false; restT = 0.0; return; }
	// [impl18] a vessel that counts as landed once in contact and slower than restSpeed for 3 s (a
	// capsule on a slope creeps on for minutes otherwise, never "landed")
	if (restSpeed > 0.0 && proxybody && proxyplanet) {
		if (bSurfaceContact && !ThrustEngaged() && sp.groundspd < restSpeed && s0->omega.length() < 0.05) restT += td.SimDT;
		else restT = 0.0;
		if (restT > 3.0) {
			restT = 0.0;
			LandingTest.testing = false;
			Vector prel (tmul(proxybody->s0->R, s0->pos - proxybody->s0->pos));
			double lng, lat, rad;
			proxybody->LocalToEquatorial (prel, lng, lat, rad);
			Matrix lrot (s0->R);
			lrot.tpremul (proxyplanet->s0->R);
			InitLanded (proxyplanet, lng, lat, LandedHeading (lng, lat), &lrot, Altitude());
			if (proxybase) proxybase->ReportTouchdown (this, lng, lat);
			return;
		}
	}
	if (LandingTest.testing) {
		if (!bSurfaceContact || ThrustEngaged())
			LandingTest.testing = false;
		else {
			static const double eps = 1e-4;
			Vector prel (tmul(proxybody->s0->R, s0->pos - proxybody->s0->pos)); // vessel position in planet local coords
			double dt = td.SimT0 - LandingTest.testt;
			if (dt < 0.1) return;
			double dst2 = prel.dist2 (LandingTest.surfpos);
			Matrix rrel (s0->R); // (orientation in the planet's frame: its rotation is not the vessel's)
			rrel.tpremul (proxybody->s0->R);
			Quaternion qrel;
			qrel.Set (rrel);
			double dangle = angle (qrel, LandingTest.surfrot);
			LandingTest.surfpos = prel;
			LandingTest.surfrot.Set (qrel);
			if (dst2/dt > 1e-4 || dangle/dt > 1e-4) {
				LandingTest.testt = td.SimT0; // still moving -> reset timer
			} else if (td.SimT0 - LandingTest.testt > 5.0) {
				// heading of landed vessel
				double lng, lat, rad, dir;
				proxybody->LocalToEquatorial (prel, lng, lat, rad);
				dir = LandedHeading (lng, lat);

				double alt = Altitude(); //rad - proxybody->Size();
				Matrix lrot (s0->R);
				lrot.tpremul (proxyplanet->s0->R);
				InitLanded (proxyplanet, lng, lat, dir, &lrot, alt);
				if (proxybase) {
					int pd = proxybase->ReportTouchdown (this, lng, lat);
				}
			}
		}
	} else {
		if (bSurfaceContact && !ThrustEngaged()) {
			LandingTest.testing = true;
			LandingTest.testt = td.SimT0;
			LandingTest.surfpos.Set (tmul(proxybody->s0->R, s0->pos - proxybody->s0->pos));
			Matrix rrel (s0->R); // (in the planet's frame)
			rrel.tpremul (proxybody->s0->R);
			LandingTest.surfrot.Set (rrel);
		}
	}
}

// =======================================================================

double VesselBase::LandedHeading (double lng, double lat) const
{
	static const double eps = 1e-4;
	double dir;
	double slng = sin(lng), clng = cos(lng);
	double slat = sin(lat), clat = cos(lat);
	Matrix L2H (-slng,0,clng, clat*clng,slat,clat*slng, -slat*clng,clat,-slat*slng);
	Vector RZloc = mul(L2H, tmul (proxybody->s0->R, Vector (s0->R.m13, s0->R.m23, s0->R.m33)));
	if (fabs(RZloc.x) > eps || fabs(RZloc.z) > eps)
		dir = atan2(RZloc.x, RZloc.z);
	else {
		Vector RYloc = mul(L2H, tmul(proxybody->s0->R, Vector(-s0->R.m12, -s0->R.m22, -s0->R.m32)));
		dir = atan2(RYloc.x, RYloc.z);
	}
	if (dir < 0.0) dir += Pi2;
	return dir;
}

// =======================================================================

void VesselBase::GetIntermediateMoments (Vector &acc, Vector &tau,
	const StateVectors &state, double tfrac, double dt)
{
}

// ==============================================================

void VesselBase::UpdateProxies ()
{
	DWORD i, ng = g_psys->nGrav();
	double dist2, proxydist2, proxypdist2;
	CelestialBody *grav;
	Planet *pl = 0;

	// Check for closest celestial body and planet
	for (i = 0, proxydist2 = proxypdist2 = 1e100; i < ng; i++) {
		grav = g_psys->GetGravObj(i);
		dist2 = s0->pos.dist2 (grav->s0->pos) - grav->Size(); // distance squared from body surface
		if (dist2 < proxydist2) {
			proxydist2 = dist2;
			proxybody = grav;
		}
		if (grav->Type() == OBJTP_PLANET && dist2 < proxypdist2) {
			proxypdist2 = dist2;
			pl = (Planet*)grav;
		}
	}
	if (pl != proxyplanet) SetProxyplanet (pl);

	// check for closest spaceport and update NAV reception status
	proxybase = 0;
	if (proxyplanet) {
		for (i = 0, proxydist2 = 1e100; i < proxyplanet->nBase(); i++) {
			Base *base = (Base*)proxyplanet->GetBase(i);
			if ((dist2 = s0->pos.dist2 (base->s0->pos)) < proxydist2) {
				proxydist2 = dist2;
				proxybase = base;
			}
		}
	}

	// check for orbit reference body
	double gfrac;
	SetOrbitReference (g_psys->GetDominantGravitySource (s0->pos, gfrac));
}

// ==============================================================

bool VesselBase::SurfaceProximity () const
{
	return sp.alt < 3.0*size;
#ifdef UNDEF
	if (!proxybody) return false;
	//if (bTouchdown) return true;  // TODO
	double rad = proxybody->Size();
	double dist = s0->pos.dist (proxybody->s0->pos);
	double alt = dist-rad-Elevation();
	if (alt < 3.0*size) return true;
	return false;
	// now extrapolate to end of time step
	Vector sp1 = s0->pos + (s0->vel + acc * 0.5*td.SimDT)*td.SimDT;
	dist = sp1.dist (proxybody->s1->pos);
	alt = dist-rad;
	return (alt < 3.0*size);
#endif
}

// ==============================================================

const std::vector<VesselBase::Touch> &VesselBase::Touches () const
{
	static const std::vector<Touch> none;
	return std::fabs (touches_t - td.SimT0) < 1e-6 || touches_t == td.SimT1 ? touches : none;
}

void VesselBase::NoteTouches (const std::vector<contact::Point> &pts, int index, double h, const std::vector<contact::Body> *pre)
{
	if (h <= 0.0) return;
	bool any = false;
	for (const contact::Point &p : pts) if (p.a == index && p.b < 0 && p.ln > 0.0) { any = true; break; }
	if (!any) return;
	touches.clear ();
	touches_t = td.SimT1;
	const contact::Body me = (pre && index >= 0 && index < (int)pre->size ()) ? (*pre)[index] : ContactBody ();
	const StateVectors &s = StartState ();
	const double g = proxybody ? Ggrav * proxybody->Mass () / std::max (s.pos.dist2 (proxybody->GPos ()), 1.0) : 0.0;
	for (const contact::Point &p : pts) {
		if (p.a != index || p.b >= 0 || p.ln <= 0.0) continue;
		Vector v (me.v + crossp (p.ra, me.w) - p.vs);
		Touch t;
		double vn = dotp (v, p.n);
		t.pos = s.pos + p.ra + p.vs * h, t.n = p.n, t.slip = v - p.n * vn;
		t.vn = std::max (-vn - g * h, 0.0);
		t.J = p.ln, t.Jt = std::hypot (p.l1, p.l2);
		t.m = p.Kn > 0.0 ? 1.0 / p.Kn : me.mass;
		t.id = p.id, t.gear = p.id >= 0 && GearPoint (p.id);
		if (touches.size () < MAX_TOUCHES) { touches.push_back (t); continue; }
		// (the strongest of them)
		size_t k = 0;
		for (size_t i = 1; i < touches.size (); i++) if (touches[i].J < touches[k].J) k = i;
		if (t.J > touches[k].J) touches[k] = t;
	}
}

void VesselBase::ResolveContacts (double h)
{
	contact_force.Set (0,0,0);
	contact_moment.Set (0,0,0);
	if (!proxybody || IsComponent() || h <= 0.0 || contact_deferred) return;

	contact_pts.clear();
	corestats::Clock clk;
	CollectGroundContacts (StartState(), StartState(), 0, h, contact_pts);
	clk.End (corestats::GROUND);
	corestats::count[corestats::GROUND_POINTS] += contact_pts.size();
	if (contact_pts.empty()) return;

	std::vector<contact::Body> b (1, ContactBody());
	std::vector<Vector> P, L;
	contact::Solve (contact_pts, b, h, &P, &L);
	clk.End (corestats::GROUND);
	NoteTouches (contact_pts, 0, h, nullptr);
	ContactsResolved (contact_pts, 0, h);
	if (StackBreaking ()) return; // (its docks failed: the pieces meet the ground on their own)
	if (!P[0].length() && !L[0].length() && !b[0].vp.length() && !b[0].wp.length()) return; // (no contact within the step)
	ApplyContactVelocity (b[0], h, true);
	contact_force = tmul (StartState().R, P[0]/h);
	contact_moment = tmul (StartState().R, L[0]/h);
}

// ==============================================================

bool VesselBase::SurfaceImpact ()
{
	if (!proxybody || IsComponent() || proxybody->Type() != OBJTP_PLANET) return false;
	const Planet *pl = (const Planet*)proxybody;
	if (!pl->HasGround()) return false; // [basebuilder] M7 (a gas giant's decks)
	const StateVectors &P0 = *pl->s0, &P1 = *pl->s1;
	if (td.SimDT <= 0.0) return false;
	// the step's path over the ground (planet frame: the ground turns with it)
	Vector p0 (tmul (P0.R, StartState().pos - P0.pos)), p1 (tmul (P1.R, s1->pos - P1.pos));
	Vector dp (p1 - p0);
	double travel = dp.length();
	if (travel <= OBSTACLE_REACH) return false; // (the contacts take it)
	// (the level from the step's start: a long step ends far under a deck it
	// fell onto; a gas giant off its decks: no ground, NO_GROUND, never met)
	const double from = p0.length() - pl->Size();
	auto elev = [&](const Vector &p) {
		double lng, lat, rad;
		pl->LocalToEquatorial (p, lng, lat, rad);
		const ElevationManager *em = pl->ElevMgr();
		return em ? em->ElevationUnder (lat, lng, std::max (from, rad - pl->Size ())) : 0.0;
	};
	double R = pl->Size();
	Vector pi; // (where it hits)
	// (inside the ground from the start and fast: a load let go where its ship
	// was destroyed. It hits there; the contacts, over a long step, would brake
	// it to rest unharmed)
	const double INSIDE_SPEED = 100.0; // [m/s]
	const bool inside = from < 20e3 && travel > INSIDE_SPEED * td.SimDT && from < elev (p0) - size;
	if (inside) pi.Set (p0);
	else {
		// (the step's end far above the ground (an elevation 100 km and more is
		// none's): nothing to look up; a vessel placed parsecs away its elevation NaN)
		if (!(p1.length() < R + 100e3)) return false;
		double rs = R + elev (p1);
		if (!std::isfinite (rs) || !(p1.length() < rs) || !(p0.length() >= rs)) return false; // (above the ground at the end, or below it from the start)
		// where the path meets the terrain's sphere (the end point's elevation)
		double A = dp.length2(), B = 2.0 * dotp (p0, dp), C = p0.length2() - rs * rs;
		double disc = std::max (0.0, B*B - 4.0*A*C);
		double f = std::clamp ((-B - std::sqrt (disc)) / (2.0 * A), 0.0, 1.0);
		pi.Set (p0 + dp * f);
	}
	Vector up (pi.unit());
	// (on the water: its centre at the surface, to float; on the terrain: its size above it)
	double lngi, lati, radi;
	pl->LocalToEquatorial (pi, lngi, lati, radi);
	sea::Sea *sea = pl->GetSea();
	impactWater = sea && sea->Water (lati, lngi);
	Vector ps (up * (R + elev (pi) + (impactWater ? 0.0 : size)));
	Vector g1 (mul (P1.R, ps) + P1.pos);
	Vector g0 (mul (P0.R, ps) + P0.pos);
	Vector gvel ((g1 - g0) / td.SimDT); // (the ground point's velocity)
	Impacted (g1, gvel, travel / td.SimDT);
	return true;
}

void VesselBase::Impacted (const Vector &gpos, const Vector &gvel, double speed)
{
	// at rest on the ground
	s1->pos = gpos, s1->vel = gvel;
	rpos_base = gpos, rpos_add.Set (0, 0, 0);
	rvel_base = gvel, rvel_add.Set (0, 0, 0);
	s1->omega.Set (0, 0, 0);
	acc.Set (0, 0, 0);
	el_valid = false;
	landPending = true;
}

void VesselBase::TakePendingLanding ()
{
	if (!landPending) return;
	landPending = false;
	if (fstatus != FLIGHTSTATUS_FREEFLIGHT || !proxyplanet || IsComponent()) return;
	Vector pl (tmul (proxyplanet->s0->R, s0->pos - proxyplanet->s0->pos));
	double lng, lat, rad;
	proxyplanet->LocalToEquatorial (pl, lng, lat, rad);
	InitLanded (proxyplanet, lng, lat, LandedHeading (lng, lat));
}

// ==============================================================

contact::Body VesselBase::ContactBody () const
{
	contact::Body b;
	b.mass = mass;
	b.pmi = pmi;
	b.R = StartState().R;
	b.v = s1->vel;
	b.w = mul (s0->R, s1->omega);
	return b;
}

// ==============================================================

void VesselBase::ApplyContactVelocity (const contact::Body &b, double h, bool groundFrame)
{
	Vector dv (b.v - s1->vel);
	Vector dw (tmul (StartState().R, b.w) - s1->omega);
	s1->omega += dw;
	s1->Q.Rotate ((dw + tmul (StartState().R, b.wp))*h);
	s1->R.Set (s1->Q);
	rvel_add += dv;
	s1->vel = rvel_base + rvel_add;

	if (groundFrame && proxybody) {
		// new position: moved over the step with the new velocity relative to
		// the ground point under the vessel's centre (so that a vessel at rest
		// stays at rest on the turning planet)
		const StateVectors &P0 = *proxybody->s0, &P1 = *proxybody->s1;
		Vector pl (tmul (P0.R, StartState().pos - P0.pos)); // planet-local position at the start
		double wrot = Pi2 / proxybody->RotT();
		Vector g1 (P1.pos + mul (P1.R, pl));
		Vector vg1 (P1.vel + mul (P1.R, Vector (-pl.z*wrot, 0, pl.x*wrot)));
		rpos_add += (g1 - s1->pos) + (s1->vel - vg1 + b.vp)*h;
	} else {
		rpos_add += (dv + b.vp)*h;
	}
	s1->pos = rpos_base + rpos_add;
}


bool VesselBase::Touching (const void *other) const
{
	return other && contact_vessel == other && td.SimT1 - contact_vessel_t < 0.5;
}
