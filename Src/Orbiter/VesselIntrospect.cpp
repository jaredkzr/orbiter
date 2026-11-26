// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Getters for a vessel's definition that the API lacked (fork additions,
// plan item C11): airfoils by index, control surfaces, variable drag
// elements, particle streams, the wheel brake force. Used by the
// definition exporter (VesselDefExport.cpp), tools and the Lua bindings.

#include "Vessel.h"
#include "Util.h"

DWORD VESSEL::GetAirfoilCount () const
{
	return vessel->nairfoil;
}

AIRFOILHANDLE VESSEL::GetAirfoilHandleByIndex (DWORD idx) const
{
	return idx < vessel->nairfoil ? (AIRFOILHANDLE)vessel->airfoil[idx] : NULL;
}

bool VESSEL::GetAirfoilOrientation (AIRFOILHANDLE hAirfoil, AIRFOIL_ORIENTATION &align) const
{
	for (DWORD i = 0; i < vessel->nairfoil; i++)
		if ((AIRFOILHANDLE)vessel->airfoil[i] == hAirfoil) {
			align = vessel->airfoil[i]->align;
			return true;
		}
	return false;
}

DWORD VESSEL::GetControlSurfaceCount () const
{
	return vessel->nctrlsurf;
}

CTRLSURFHANDLE VESSEL::GetControlSurfaceHandleByIndex (DWORD idx) const
{
	return idx < vessel->nctrlsurf ? (CTRLSURFHANDLE)vessel->ctrlsurf[idx] : NULL;
}

bool VESSEL::GetControlSurfaceParams (CTRLSURFHANDLE hCtrlSurf, AIRCTRL_TYPE *type, double *area, double *dCl,
	VECTOR3 *ref, int *axis, double *delay, UINT *anim) const
{
	for (DWORD i = 0; i < vessel->nctrlsurf; i++) {
		const CtrlsurfSpec *cs = vessel->ctrlsurf[i];
		if ((CTRLSURFHANDLE)cs != hCtrlSurf) continue;
		if (type) *type = cs->ctrl;
		if (area) *area = cs->area;
		if (dCl) *dCl = cs->dCl;
		if (ref) *ref = MakeVECTOR3 (cs->ref);
		if (axis) *axis = cs->axis;
		// (the response delay is kept per control type, not per surface)
		if (delay) *delay = vessel->ctrlsurf_level[cs->ctrl].delay;
		if (anim) *anim = cs->anim;
		return true;
	}
	return false;
}

DWORD VESSEL::GetVariableDragElementCount () const
{
	return vessel->ndragel;
}

bool VESSEL::GetVariableDragElement (DWORD idx, double *factor, VECTOR3 *ref, const double **drag) const
{
	if (idx >= vessel->ndragel) return false;
	const DragElementSpec *de = vessel->dragel[idx];
	if (factor) *factor = de->factor;
	if (ref) *ref = MakeVECTOR3 (de->ref);
	if (drag) *drag = de->drag;
	return true;
}

DWORD VESSEL::GetParticleStreamCount () const
{
	return (DWORD)vessel->psrec.size();
}

bool VESSEL::GetParticleStreamInfo (DWORD idx, PARTICLESTREAMINFO &info) const
{
	if (idx >= vessel->psrec.size()) return false;
	info = vessel->psrec[idx].info;
	return true;
}

double VESSEL::GetMaxWheelbrakeForce () const
{
	return vessel->max_wbrake_F;
}
