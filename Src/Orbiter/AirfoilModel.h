// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Data airfoil models: an airfoil's coefficients as data (a table over the
// angle of attack and Mach number, or a parametric flat plate) instead of a
// callback function, so that they can be saved, read back and edited.
//
// A data airfoil is an ordinary airfoil of the AirfoilCoeffFuncEx kind
// whose callback is aero::ModelCoeffFunc and whose context is the model:
// the vessel's force code treats it exactly as a callback airfoil.
//
// No dependencies on the rest of the core (unit-tested on its own:
// Tests/Aero.Airfoils.cpp).
// =======================================================================

#ifndef __AIRFOILMODEL_H
#define __AIRFOILMODEL_H

#include "OrbiterAPI.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace aero {

/// The coefficients at an angle of attack [rad] and Mach number
class Model {
public:
	virtual ~Model () {}
	virtual int Type () const = 0; ///< AIRFOILMODEL_TABLE or AIRFOILMODEL_FLATPLATE
	virtual void Eval (double aoa, double M, double *cl, double *cm, double *cd) const = 0;
};

/// AIRFOILTABLE: interpolated along the angle of attack (linear or monotone
/// cubic) and Mach (linear), end values held outside the knots
class TableModel: public Model {
public:
	explicit TableModel (const AIRFOILTABLE &t); ///< t must be valid (Validate)
	int Type () const override { return AIRFOILMODEL_TABLE; }
	void Eval (double aoa, double M, double *cl, double *cm, double *cd) const override;
	const AIRFOILTABLE &Table () const { return t; }
	/// what is wrong with a table (empty: nothing)
	static std::string Validate (const AIRFOILTABLE &t);
private:
	AIRFOILTABLE t;
	size_t na, nm;
	std::vector<double> dcl, dcm, dcd; // knot slopes along aoa (PCHIP), same layout as the values
	double Row (const std::vector<double> &v, const std::vector<double> &d, size_t row, size_t i, double f, double h) const;
};

/// AIRFOILFLATPLATE (see OrbiterAPI.h for the formulas)
class FlatPlateModel: public Model {
public:
	/// A: the airfoil's aspect ratio (used where p.aspect is 0)
	FlatPlateModel (const AIRFOILFLATPLATE &p, double A);
	int Type () const override { return AIRFOILMODEL_FLATPLATE; }
	void Eval (double aoa, double M, double *cl, double *cm, double *cd) const override;
	const AIRFOILFLATPLATE &Params () const { return p; }
	static std::string Validate (const AIRFOILFLATPLATE &p);
	double LiftSlope () const { return a; }  ///< resolved lift slope [1/rad]
	double Aspect () const { return A; }     ///< resolved aspect ratio
private:
	AIRFOILFLATPLATE p;
	double A, a, k; // aspect ratio, lift slope, blend steepness [1/rad]
};

/// the airfoil callback of a data airfoil (context: the Model)
void ModelCoeffFunc (VESSEL *v, double aoa, double M, double Re, void *context, double *cl, double *cm, double *cd);

/// the formulas of oapiGetInducedDrag and oapiGetWaveDrag (here, so that this
/// file needs nothing else from the core)
double InducedDrag (double cl, double A, double e);
double WaveDrag (double M, double M1, double M2, double M3, double cmax);

/// an airfoil's coefficients: aoa [rad], Mach, Reynolds number
typedef std::function<void(double aoa, double M, double Re, double *cl, double *cm, double *cd)> CoeffFn;

/// Sample an airfoil into a linear table (knots chosen so that the table
/// follows it within the tolerances on a dense grid), and measure how well
/// it does on a finer one. Mach: none if the airfoil does not depend on it;
/// a Mach drag (machDragM/Cd) if only the drag does, by the same amount at
/// every angle; otherwise a Mach axis.
void Sample (const CoeffFn &f, const AIRFOILSAMPLING &opt, AIRFOILTABLE *out, AIRFOILSAMPLEERR *err);

/// the knots (indices into x, first and last included) of a polyline through
/// the samples ys[c][i] at x[i] that stays within tol[c] of every sample
std::vector<size_t> Decimate (const std::vector<double> &x, const std::vector<const std::vector<double>*> &ys, const std::vector<double> &tol);

} // namespace aero

#endif // !__AIRFOILMODEL_H
