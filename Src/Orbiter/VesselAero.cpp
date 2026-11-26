// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Data airfoils (AirfoilModel.h) on a vessel: creation, replacement of an
// airfoil's coefficients, enumeration, read-back, evaluation and sampling;
// the VESSEL API for them.
// =======================================================================

#include "Vessel.h"
#include "AirfoilModel.h"
#include "AutoAero.h"
#include "Mesh.h"
#include "Log.h"
#include "Util.h"

// =======================================================================
// Vessel

AirfoilSpec *Vessel::CreateAirfoil (AIRFOIL_ORIENTATION align, const Vector &ref, std::shared_ptr<const aero::Model> model, double c, double S, double A)
{
	if (!model || (align != LIFT_VERTICAL && align != LIFT_HORIZONTAL)) return 0;
	AirfoilSpec *af = CreateAirfoil (align, ref, (AirfoilCoeffFuncEx)aero::ModelCoeffFunc, (void*)model.get(), c, S, A);
	af->model = std::move (model);
	return af;
}

bool Vessel::SetAirfoilModel (AirfoilSpec *af, std::shared_ptr<const aero::Model> model)
{
	if (!model || !IsAirfoil (af) || af->align == FORCE_AND_MOMENT) return false;
	af->version = 1;
	af->cf      = (AirfoilCoeffFunc)aero::ModelCoeffFunc;
	af->context = (void*)model.get();
	af->model   = std::move (model);
	return true;
}

bool Vessel::IsAirfoil (const AirfoilSpec *af) const
{
	if (!af) return false;
	for (DWORD i = 0; i < nairfoil; i++)
		if (airfoil[i] == af) return true;
	return false;
}

bool Vessel::EvalAirfoil (const AirfoilSpec *af, double aoa, double M, double Re, double *cl, double *cm, double *cd) const
{
	if (!IsAirfoil (af)) return false;
	// (as Vessel::UpdateAerodynamicForces calls it)
	switch (af->version) {
	case 0:
		af->cf (aoa, M, Re, cl, cm, cd);
		return true;
	case 1:
		((AirfoilCoeffFuncEx)af->cf)(modIntf.v, aoa, M, Re, af->context, cl, cm, cd);
		return true;
	default: // (FORCE_AND_MOMENT: six coefficients over three angles)
		return false;
	}
}

void Vessel::AirfoilEdited (AirfoilSpec *af, DWORD flag)
{
	if (!af->model) return;
	if (flag & 0x02) { // a callback in place of the model
		af->model.reset();
		af->context = 0;
		af->version = 0;
	} else if ((flag & 0x10) && af->model->Type() == AIRFOILMODEL_FLATPLATE) {
		// (a flat plate of the airfoil's aspect ratio follows it)
		auto fp = std::static_pointer_cast<const aero::FlatPlateModel> (af->model);
		if (fp->Params().aspect <= 0.0) SetAirfoilModel (af, std::make_shared<aero::FlatPlateModel> (fp->Params(), af->A));
	}
}

// =======================================================================
// VESSEL API

static std::shared_ptr<const aero::Model> MakeTable (const AIRFOILTABLE &tbl, std::string *err)
{
	std::string e = aero::TableModel::Validate (tbl);
	if (err) *err = e;
	if (!e.empty()) return 0;
	return std::make_shared<aero::TableModel> (tbl);
}

static std::shared_ptr<const aero::Model> MakeFlatPlate (const AIRFOILFLATPLATE &fp, double A, std::string *err)
{
	std::string e = aero::FlatPlateModel::Validate (fp);
	if (err) *err = e;
	if (!e.empty()) return 0;
	return std::make_shared<aero::FlatPlateModel> (fp, A);
}

AIRFOILHANDLE VESSEL::CreateAirfoilTable (AIRFOIL_ORIENTATION align, const VECTOR3 &ref, const AIRFOILTABLE &tbl, double c, double S, double A, std::string *err) const
{
	auto m = MakeTable (tbl, err);
	if (!m) { LOGOUT_WARN ("CreateAirfoilTable (%s): %s", vessel->Name(), aero::TableModel::Validate (tbl).c_str()); return 0; }
	return (AIRFOILHANDLE)vessel->CreateAirfoil (align, MakeVector (ref), m, c, S, A);
}

AIRFOILHANDLE VESSEL::CreateAirfoilFlatPlate (AIRFOIL_ORIENTATION align, const VECTOR3 &ref, const AIRFOILFLATPLATE &fp, double c, double S, double A, std::string *err) const
{
	auto m = MakeFlatPlate (fp, A, err);
	if (!m) { LOGOUT_WARN ("CreateAirfoilFlatPlate (%s): %s", vessel->Name(), aero::FlatPlateModel::Validate (fp).c_str()); return 0; }
	return (AIRFOILHANDLE)vessel->CreateAirfoil (align, MakeVector (ref), m, c, S, A);
}

bool VESSEL::SetAirfoilTable (AIRFOILHANDLE hAirfoil, const AIRFOILTABLE &tbl, std::string *err) const
{
	auto m = MakeTable (tbl, err);
	return m && vessel->SetAirfoilModel ((AirfoilSpec*)hAirfoil, m);
}

bool VESSEL::SetAirfoilFlatPlate (AIRFOILHANDLE hAirfoil, const AIRFOILFLATPLATE &fp, std::string *err) const
{
	AirfoilSpec *af = (AirfoilSpec*)hAirfoil;
	if (!vessel->IsAirfoil (af)) { if (err) *err = "not an airfoil of this vessel"; return false; }
	auto m = MakeFlatPlate (fp, af->A, err);
	return m && vessel->SetAirfoilModel (af, m);
}

DWORD VESSEL::GetAirfoilCount () const
{
	return vessel->AirfoilCount();
}

AIRFOILHANDLE VESSEL::GetAirfoilHandle (DWORD idx) const
{
	return (AIRFOILHANDLE)vessel->GetAirfoil (idx);
}

bool VESSEL::GetAirfoilInfo (AIRFOILHANDLE hAirfoil, AIRFOILINFO *info) const
{
	const AirfoilSpec *af = (const AirfoilSpec*)hAirfoil;
	if (!vessel->IsAirfoil (af) || !info) return false;
	info->align = af->align;
	info->ref   = MakeVECTOR3 (af->ref);
	info->c     = af->c;
	info->S     = af->S;
	info->A     = af->A;
	info->model = af->model ? af->model->Type() : AIRFOILMODEL_CALLBACK;
	return true;
}

bool VESSEL::GetAirfoilTable (AIRFOILHANDLE hAirfoil, AIRFOILTABLE *tbl) const
{
	const AirfoilSpec *af = (const AirfoilSpec*)hAirfoil;
	if (!vessel->IsAirfoil (af) || !tbl || !af->model || af->model->Type() != AIRFOILMODEL_TABLE) return false;
	*tbl = static_cast<const aero::TableModel*>(af->model.get())->Table();
	return true;
}

bool VESSEL::GetAirfoilFlatPlate (AIRFOILHANDLE hAirfoil, AIRFOILFLATPLATE *fp) const
{
	const AirfoilSpec *af = (const AirfoilSpec*)hAirfoil;
	if (!vessel->IsAirfoil (af) || !fp || !af->model || af->model->Type() != AIRFOILMODEL_FLATPLATE) return false;
	*fp = static_cast<const aero::FlatPlateModel*>(af->model.get())->Params();
	return true;
}

bool VESSEL::EvalAirfoil (AIRFOILHANDLE hAirfoil, double aoa, double M, double Re, double *cl, double *cm, double *cd) const
{
	double l, m, d;
	if (!vessel->EvalAirfoil ((const AirfoilSpec*)hAirfoil, aoa, M, Re, &l, &m, &d)) return false;
	if (cl) *cl = l;
	if (cm) *cm = m;
	if (cd) *cd = d;
	return true;
}

bool VESSEL::SampleAirfoil (AIRFOILHANDLE hAirfoil, AIRFOILTABLE *tbl, const AIRFOILSAMPLING *opt, AIRFOILSAMPLEERR *err) const
{
	const AirfoilSpec *af = (const AirfoilSpec*)hAirfoil;
	if (!vessel->IsAirfoil (af) || af->align == FORCE_AND_MOMENT || !tbl) return false;
	AIRFOILSAMPLING o;
	if (opt) o = *opt;
	Vessel *v = vessel;
	aero::Sample ([v, af](double aoa, double M, double Re, double *cl, double *cm, double *cd) {
		v->EvalAirfoil (af, aoa, M, Re, cl, cm, cd);
	}, o, tbl, err);
	return true;
}

bool VESSEL::GetAutoAero (AUTOAERO *aa, double stableMargin) const
{
	if (!aa) return false;
	std::vector<Vector> tri, nrm;
	vessel->ExternalTriangles (tri, &nrm);
	aero::AutoAeroResult r;
	aero::AutoAeroOptions opt;
	opt.stableMargin = stableMargin;
	if (!aero::ComputeAutoAero (tri, &nrm, opt, &r)) return false;
	auto wing = [](const aero::AutoWing &w, AUTOAEROWING &o) {
		o.ref = MakeVECTOR3 (w.ref);
		o.ac = MakeVECTOR3 (w.ac);
		o.c = w.c, o.S = w.S, o.A = w.A;
		o.model = w.model;
	};
	*aa = AUTOAERO();
	wing (r.wing, aa->wing);
	wing (r.fin, aa->fin);
	aa->cs = MakeVECTOR3 (r.cs);
	aa->rotdrag = MakeVECTOR3 (r.rotdrag);
	aa->wetted = r.wetted;
	aa->base = r.base;
	return true;
}

// =======================================================================

void Vessel::ExternalTriangles (std::vector<Vector> &tri, std::vector<Vector> *nrm) const
{
	tri.clear();
	if (nrm) nrm->clear();
	std::vector<ExtGroup> eg;
	ExternalGroups (eg);
	for (const ExtGroup &g : eg) {
		const GroupSpec *grp = (const GroupSpec*)g.grp;
		for (DWORD k = 0; k + 2 < grp->nIdx; k += 3) {
			const WORD *i = grp->Idx + k;
			if (i[0] >= grp->nVtx || i[1] >= grp->nVtx || i[2] >= grp->nVtx) continue;
			Vector n;
			for (int q = 0; q < 3; q++) {
				const NTVERTEX &v = grp->Vtx[i[q]];
				tri.push_back (Vector (v.x, v.y, v.z) + g.ofs);
				n += Vector (v.nx, v.ny, v.nz);
			}
			if (nrm) nrm->push_back (n); // (outward: as the vertex normals)
		}
	}
}
