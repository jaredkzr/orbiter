// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// A vessel's tremble in the air (Rumble.h): what the flow about it gives,
// and the API by which it is drawn
// =======================================================================

#include "Vessel.h"
#include "AirfoilModel.h"
#include "Orbiter.h"
#include "Rumble.h"
#include "Replay.h"
#include "Util.h"
#include <algorithm>

extern TimeData td;

void Vessel::StepRumble ()
{
	Rumble::Air air;
	const bool on = fstatus == FLIGHTSTATUS_FREEFLIGHT && sp.is_in_atm && !attach && !supervessel && !destroyed && !bSurfaceContact && !water.wet;
	if (on && sp.dynp > 1.0) {
		air.limit = rumbleLimit;
		air.mass = mass, air.size = size, air.q = sp.dynp, air.mach = sp.atmM;
		// the wings: a rolling ship's falling one meets the flow at a larger angle
		const Vector &w = sp.airvel_ship;
		const double aoa = atan2 (-w.y, w.z), V = std::max (sp.airspd, 1.0);
		double S = 0.0, sep[2] = {0.0, 0.0};
		for (DWORD i = 0; i < nairfoil; i++) {
			const AirfoilSpec *af = airfoil[i];
			if (af->align == LIFT_HORIZONTAL) continue;
			const double Si = af->S ? af->S : cs.y;
			S += Si;
			const double b = sqrt (std::max (af->A, 0.5) * Si), da = -s1->omega.z * 0.25 * b / V;
			for (int k = 0; k < 2; k++) {
				const double a = aoa + (k ? da : -da);
				double x;
				if (af->model && af->model->Type () == AIRFOILMODEL_FLATPLATE) {
					const AIRFOILFLATPLATE &p = static_cast<const aero::FlatPlateModel*>(af->model.get ())->Params ();
					x = Rumble::Separated (a - p.aoa0, sp.atmM, p.stall, p.stallWidth);
				} else
					x = Rumble::Separated (a, sp.atmM, af->A);
				sep[k] += x * Si;
			}
		}
		air.wing = S;
		if (S > 0.0) air.sep[0] = sep[0] / S, air.sep[1] = sep[1] / S;
		for (DWORD i = 0; i < ndragel; i++) air.device += fabs (*dragel[i]->drag * dragel[i]->factor) * sp.dynp;
		for (DWORD i = 0; i < nctrlsurf; i++)
			if (ctrlsurf[i]->ctrl == AIRCTRL_FLAP) air.device += fabs (ctrlsurf_level[AIRCTRL_FLAP].curr) * ctrlsurf[i]->area * sp.dynp;
	}
	if (!rumble.Active ()) {
		if (!on) return;
		unsigned int h = 2166136261u; // (two ships side by side do not move alike)
		for (const char *c = Name (); *c; c++) h = (h ^ (unsigned char)*c) * 16777619u;
		rumble.Seed (h);
	}
	rumble.Step (air, on, td.Warp (), td.SimT1, td.SimDT);
	if (fstatus == FLIGHTSTATUS_LANDED || attach || supervessel) rumble.Stop ();
}

bool Vessel::RumbleNow (Vector &shift, Matrix &rot) const
{
	const Vessel *p = this; // (what is attached goes with its carrier)
	while (p->attach) p = p->attach->mate;
	if (!p->rumble.Active ()) return false;
	if (const Replay *rp = g_pOrbiter->GetReplay ()) if (rp->Active ()) return false; // (it is not recorded: the live one stands still)
	const Rumble::Motion m = p->rumble.At (td.SimT0);
	const Matrix &R = p->GRot ();
	rot = Rumble::Turn (mul (R, m.th));
	shift = mul (R, m.d);
	if (p != this) { const Vector r (GPos () - p->GPos ()); shift += mul (rot, r) - r; }
	return true;
}

void Vessel::RumbleAccel (double t, const Vector &r, Vector &a, Vector &al) const
{
	const Rumble::Motion m = rumble.At (t);
	a = m.a + crossp (m.tha, r), al = m.tha;
}

DLLEXPORT bool oapiGetVesselRumble (OBJHANDLE hVessel, VECTOR3 *shift, MATRIX3 *rot)
{
	Vector s;
	Matrix q;
	if (!hVessel || ((Body*)hVessel)->Type () != OBJTP_VESSEL || !((const Vessel*)hVessel)->RumbleNow (s, q)) return false;
	*shift = MakeVECTOR3 (s);
	*rot = _M(q.m11, q.m12, q.m13, q.m21, q.m22, q.m23, q.m31, q.m32, q.m33);
	return true;
}

DLLEXPORT void oapiSetVesselLimitBuffet (OBJHANDLE hVessel, double level)
{
	if (hVessel && ((Body*)hVessel)->Type () == OBJTP_VESSEL) ((Vessel*)hVessel)->SetLimitBuffet (level);
}
