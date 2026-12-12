// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [stages] A ship held on a launch stand in flight (StandHold.h).

#include "StandHold.h"
#include "Vessel.h"
#include "SuperVessel.h"
#include "VesselStack.h"
#include "Planet.h"
#include "Psys.h"
#include "Log.h"
#include "MenuInfoBar.h" // [impl16] (flightevent: the banners)
#include <cmath>
#include <cstring>
#include <vector>

extern PlanetarySystem *g_psys;

namespace {
	// the vessels held together: the ship, or its docked composite's
	std::vector<Vessel*> Together (Vessel *s)
	{
		std::vector<Vessel*> out;
		if (SuperVessel *sv = s->SuperStruct ()) {
			for (int i = 0; i < sv->nVessel (); i++) out.push_back (sv->GetVessel (i));
		} else out.push_back (s);
		return out;
	}
}

StandHold::StandHold (VESSEL4 *ship, const std::string &standName): v (ship), stand (standName)
{
}

bool StandHold::ParseLine (const char *line, std::string &name)
{
	char key[32] = "", id[256] = "";
	if (sscanf (line, " %31s %255s", key, id) != 2 || strcmp (key, "STAND")) return false;
	name = id;
	return true;
}

bool StandHold::Place ()
{
	Vessel *s = (Vessel*)v->GetHandle ();
	OBJHANDLE hs = oapiGetVesselByName ((char*)stand.c_str());
	Vessel *st = hs && g_psys && g_psys->isVessel ((Vessel*)hs) ? (Vessel*)hs : nullptr;
	Planet *pl = s->proxyplanet;
	if (!st || !pl) { LOGOUT_WARN ("Vessel %s: no launch stand \"%s\" (or no planet): not held", s->Name (), stand.c_str()); return false; }
	VESSEL *svi = st->GetModuleInterface ();
	if (svi->AttachmentCount (false) == 0) { LOGOUT_WARN ("Vessel %s: the stand %s has no attachment point to hold it at", s->Name (), stand.c_str()); return false; }
	VECTOR3 ap, ad, ar;
	svi->GetAttachmentParams (svi->GetAttachmentHandle (false, 0), ap, ad, ar);
	Vector H (st->GPos () + mul (st->GRot (), Vector (ap.x, ap.y, ap.z))); // the stand's hold point
	Vector up ((H - pl->GPos ()).unit ());
	// the lowest touchdown points (the first three, the gear, of each vessel held;
	// those level with the lowest, within 5 cm: a core and its boosters standing
	// on one plane stand on their middle)
	std::vector<Vessel*> vs = Together (s);
	std::vector<std::pair<Vector, double>> pts;
	double hmin = 1e30;
	for (Vessel *c : vs)
		for (DWORD k = 0; k < c->ntouchdown_vtx && k < 3; k++) {
			Vector p (c->GPos () + mul (c->GRot (), c->touchdown_vtx[k].pos));
			double hgt = dotp (p - H, up);
			pts.push_back ({ p, hgt });
			hmin = std::min (hmin, hgt);
		}
	if (pts.empty ()) { LOGOUT_WARN ("Vessel %s: no touchdown points to stand on the stand with", s->Name ()); return false; }
	Vector G (0, 0, 0);
	int n = 0;
	for (const auto &p : pts) if (p.second < hmin + 0.05) G += p.first - up * (p.second - hmin), n++;
	G /= (double)n;
	// moved as one so that their middle is on the hold point, turned as they are
	SuperVessel *sv = s->SuperStruct ();
	Vector C ((sv ? sv->GPos () : s->GPos ()) + (H - G));
	double lng, lat, rad;
	pl->GlobalToEquatorial (C, lng, lat, rad);
	double cgelev = rad - pl->Size () - pl->ElevationUnder (lng, lat, rad - pl->Size ()); // [basebuilder] M7 (its own level)
	Matrix hrot (sv ? sv->GRot () : s->GRot ());
	hrot.tpremul (pl->GRot ());
	if (sv) {
		if (!sv->proxybody) sv->proxybody = sv->proxyplanet = pl; // (a composite made just now has none yet)
		sv->InitLanded (pl, lng, lat, sv->LandedHeading (lng, lat), &hrot, cgelev, false);
	} else s->InitLanded (pl, lng, lat, s->LandedHeading (lng, lat), &hrot, cgelev);
	LOGOUT ("Vessel %s: set on the launch stand %s (%s, %.2f m up: its lowest points on the stand's top)", s->Name (), stand.c_str(),
		sv ? "the docked stack" : "alone", cgelev);
	return true;
}

void StandHold::SetHold (bool on)
{
	held = on;
	for (Vessel *c : Together ((Vessel*)v->GetHandle ())) c->standHold = on;
}

void StandHold::PostCreation ()
{
	if (Place ()) SetHold (true);
}

void StandHold::PostStep (double simt, double simdt)
{
	if (!held) return;
	Vessel *s = (Vessel*)v->GetHandle ();
	std::vector<Vessel*> vs = Together (s);
	for (Vessel *c : vs) c->standHold = true; // (a member docked since)
	// [impl16] held until released: by the step that releases the stand, else by the first step of
	// its sequence, else (no sequence) by Space - never by the thrust alone
	bool released = spaced;
	if (VesselStack *stk = s->StackRt ()) {
		if (stk->ReleasesStand ()) released = stk->StandReleased ();
		else if (stk->Steps () > 0) released = stk->Due () > 0 || stk->Running ();
	}
	// the thrust along the vertical against the weight held
	Planet *pl = s->proxyplanet;
	if (!pl) return;
	Vector up ((s->GPos () - pl->GPos ()).unit ());
	double F = 0.0, m = 0.0;
	for (Vessel *c : vs) {
		VECTOR3 T;
		c->GetModuleInterface ()->GetThrustVector (T);
		F += dotp (mul (c->GRot (), Vector (T.x, T.y, T.z)), up);
		m += c->Mass ();
	}
	double r = (s->GPos () - pl->GPos ()).length ();
	double W = m * GGRAV * pl->Mass () / (r * r);
	if (!released) {
		over = 0.0;
		// (the thrust holds the weight, and the stand still holds it: said once)
		if (F >= W && !waiting && oapiGetFocusObject () == v->GetHandle ()) {
			waiting = true;
			flightevent::Post (flightevent::INFO, "Held by the launch stand", nullptr, "Space", "Release from the stand", 5.0);
		}
		return;
	}
	over = F >= W ? over + simdt : 0.0;
	if (over < RELEASE_DELAY) return;
	SetHold (false);
	LOGOUT ("Vessel %s: released by the launch stand %s (thrust %.2f of the weight for %.1f s)", s->Name (), stand.c_str(), W > 0 ? F / W : 0.0, over);
}

bool StandHold::ConsumeKey (DWORD key, bool down, char *kstate)
{
	// [impl16] Space lets go of a ship whose sequence does not (none, or no steps)
	if (!held || spaced || !down || key != OAPI_KEY_SPACE || KEYMOD_CONTROL (kstate) || KEYMOD_ALT (kstate) || KEYMOD_SHIFT (kstate)) return false;
	Vessel *s = (Vessel*)v->GetHandle ();
	if (VesselStack *stk = s->StackRt ()) if (stk->Steps () > 0) return false;
	spaced = true;
	LOGOUT ("Vessel %s: Space releases it from the launch stand %s", s->Name (), stand.c_str());
	flightevent::Post (flightevent::INFO, "Released from the stand", "it lifts off once the thrust passes its weight", nullptr, nullptr, 3.0);
	return true;
}

void StandHold::SaveState (FILEHANDLE scn)
{
	if (!held) return;
	char line[300];
	snprintf (line, sizeof(line), "  STAND %s", stand.c_str());
	oapiWriteLine (scn, line);
}
