// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "AirfoilModel.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace aero {

static const double kPi = 3.14159265358979323846;

double InducedDrag (double cl, double A, double e)
{
	return (cl*cl)/(kPi*A*e);   // (as oapiGetInducedDrag)
}

double WaveDrag (double M, double M1, double M2, double M3, double cmax)
{
	// (as oapiGetWaveDrag)
	if (M < M1) return 0.0;
	if (M < M2) return cmax * (M-M1)/(M2-M1);
	if (M < M3) return cmax;
	return cmax * std::sqrt ((M3*M3-1.0)/(M*M-1.0));
}

// the interval of x holding v: i with x[i] < v <= x[i+1], and the fraction
// f in it (the stock callbacks' search and expression, so that a table with
// their knots gives their values to the bit); below the first knot f = 0,
// beyond the last i = n-1 (the end value held)
static inline size_t Locate (const double *x, size_t n, double v, double &f)
{
	size_t i = (size_t)(std::lower_bound (x+1, x+n, v) - x) - 1;
	if (i >= n-1) { f = 0.0; return n-1; }
	f = (v - x[i]) / (x[i+1] - x[i]);
	if (f < 0.0) f = 0.0;
	return i;
}

// =======================================================================
// TableModel

std::string TableModel::Validate (const AIRFOILTABLE &t)
{
	auto increasing = [](const std::vector<double> &x) {
		for (size_t i = 0; i < x.size(); i++) {
			if (!std::isfinite (x[i])) return false;
			if (i && !(x[i] > x[i-1])) return false;
		}
		return true;
	};
	auto finite = [](const std::vector<double> &v) {
		for (double d : v) if (!std::isfinite (d)) return false;
		return true;
	};
	if (t.aoa.size() < 2) return "aoa: at least 2 knots needed";
	if (!increasing (t.aoa)) return "aoa: knots must be finite and strictly increasing";
	size_t n = t.aoa.size() * (t.mach.empty() ? 1 : t.mach.size());
	if (!t.mach.empty() && !increasing (t.mach)) return "mach: knots must be finite and strictly increasing";
	if (t.cl.size() != n) return "cl: " + std::to_string (t.cl.size()) + " values, " + std::to_string (n) + " expected";
	if (t.cm.size() != n) return "cm: " + std::to_string (t.cm.size()) + " values, " + std::to_string (n) + " expected";
	if (t.cd.size() != n) return "cd: " + std::to_string (t.cd.size()) + " values, " + std::to_string (n) + " expected";
	if (!finite (t.cl) || !finite (t.cm) || !finite (t.cd)) return "cl, cm, cd: values must be finite";
	if (t.interp != AIRFOIL_INTERP_LINEAR && t.interp != AIRFOIL_INTERP_PCHIP) return "interp: linear or pchip";
	if (t.machDragM.size() != t.machDragCd.size()) return "machDrag: as many drag values as Mach knots needed";
	if (!increasing (t.machDragM)) return "machDrag: Mach knots must be finite and strictly increasing";
	if (!finite (t.machDragCd)) return "machDrag: values must be finite";
	if (!(t.inducedA >= 0.0) || !(t.inducedE >= 0.0) || !std::isfinite (t.inducedA) || !std::isfinite (t.inducedE)) return "induced: aspect and oswald must be >= 0";
	return std::string();
}

// knot slopes of a monotone piecewise cubic (Fritsch-Carlson, with the
// shape-preserving end conditions of Fritsch & Butland / Moler's pchip)
static void PchipSlopes (const double *x, const double *y, size_t n, double *d)
{
	if (n == 2) { d[0] = d[1] = (y[1]-y[0])/(x[1]-x[0]); return; }
	std::vector<double> h(n-1), del(n-1);
	for (size_t k = 0; k < n-1; k++) h[k] = x[k+1]-x[k], del[k] = (y[k+1]-y[k])/h[k];
	for (size_t k = 1; k < n-1; k++) {
		if (del[k-1] * del[k] <= 0.0) d[k] = 0.0;
		else {
			double w1 = 2.0*h[k] + h[k-1], w2 = h[k] + 2.0*h[k-1];
			d[k] = (w1 + w2) / (w1/del[k-1] + w2/del[k]);
		}
	}
	auto end = [](double h0, double h1, double del0, double del1) {
		double d = ((2.0*h0 + h1)*del0 - h0*del1) / (h0 + h1);
		if (d * del0 <= 0.0) return 0.0;
		if (del0 * del1 <= 0.0 && std::fabs (d) > 3.0*std::fabs (del0)) return 3.0*del0;
		return d;
	};
	d[0] = end (h[0], h[1], del[0], del[1]);
	d[n-1] = end (h[n-2], h[n-3], del[n-2], del[n-3]);
}

TableModel::TableModel (const AIRFOILTABLE &tbl): t(tbl)
{
	na = t.aoa.size();
	nm = t.mach.empty() ? 1 : t.mach.size();
	if (t.interp == AIRFOIL_INTERP_PCHIP) {
		dcl.resize (na*nm), dcm.resize (na*nm), dcd.resize (na*nm);
		for (size_t r = 0; r < nm; r++) {
			PchipSlopes (t.aoa.data(), t.cl.data() + r*na, na, dcl.data() + r*na);
			PchipSlopes (t.aoa.data(), t.cm.data() + r*na, na, dcm.data() + r*na);
			PchipSlopes (t.aoa.data(), t.cd.data() + r*na, na, dcd.data() + r*na);
		}
	}
}

inline double TableModel::Row (const std::vector<double> &v, const std::vector<double> &d, size_t row, size_t i, double f, double h) const
{
	const double *y = v.data() + row*na;
	if (i == na-1) return y[i];   // (beyond the last knot)
	if (d.empty()) return y[i] + (y[i+1] - y[i]) * f;   // (the stock callbacks' expression)
	const double *s = d.data() + row*na;
	double f2 = f*f, f3 = f2*f;
	return (2.0*f3 - 3.0*f2 + 1.0)*y[i] + (f3 - 2.0*f2 + f)*h*s[i] + (3.0*f2 - 2.0*f3)*y[i+1] + (f3 - f2)*h*s[i+1];
}

void TableModel::Eval (double aoa, double M, double *cl, double *cm, double *cd) const
{
	double f;
	size_t i = Locate (t.aoa.data(), na, aoa, f);
	double h = i < na-1 ? t.aoa[i+1] - t.aoa[i] : 0.0;
	if (nm == 1) {
		*cl = Row (t.cl, dcl, 0, i, f, h);
		*cm = Row (t.cm, dcm, 0, i, f, h);
		*cd = Row (t.cd, dcd, 0, i, f, h);
	} else {
		double g;
		size_t j = Locate (t.mach.data(), nm, M, g);
		if (j == nm-1) j--, g = 1.0; // (beyond the last Mach knot: its row)
		double l0 = Row (t.cl, dcl, j, i, f, h), l1 = Row (t.cl, dcl, j+1, i, f, h);
		double m0 = Row (t.cm, dcm, j, i, f, h), m1 = Row (t.cm, dcm, j+1, i, f, h);
		double d0 = Row (t.cd, dcd, j, i, f, h), d1 = Row (t.cd, dcd, j+1, i, f, h);
		*cl = l0 + (l1 - l0) * g;
		*cm = m0 + (m1 - m0) * g;
		*cd = d0 + (d1 - d0) * g;
	}
	// (in the stock callbacks' order: profile + induced + wave)
	if (t.inducedA > 0.0 && t.inducedE > 0.0)
		*cd += InducedDrag (*cl, t.inducedA, t.inducedE);
	if (!t.machDragM.empty()) {
		if (t.machDragM.size() == 1) *cd += t.machDragCd[0];
		else {
			double g;
			size_t j = Locate (t.machDragM.data(), t.machDragM.size(), M, g);
			*cd += j == t.machDragM.size()-1 ? t.machDragCd[j] : t.machDragCd[j] + (t.machDragCd[j+1] - t.machDragCd[j]) * g;
		}
	}
}

// =======================================================================
// FlatPlateModel

std::string FlatPlateModel::Validate (const AIRFOILFLATPLATE &p)
{
	const double v[] = { p.liftSlope, p.aspect, p.aoa0, p.stall, p.stallWidth, p.cd0, p.cd90, p.oswald, p.cm0, p.cmSlope, p.cpAft, p.waveM1, p.waveM2, p.waveM3, p.waveCd };
	for (double d : v) if (!std::isfinite (d)) return "flat plate: values must be finite";
	if (p.liftSlope < 0.0) return "liftSlope: must be >= 0 (0: from the aspect ratio)";
	if (p.aspect < 0.0) return "aspect: must be >= 0 (0: the airfoil's)";
	if (!(p.stall > 0.0)) return "stall: must be > 0";
	if (!(p.stallWidth > 0.0)) return "stallWidth: must be > 0";
	if (!(p.oswald > 0.0)) return "oswald: must be > 0";
	if (p.cd0 < 0.0 || p.cd90 < 0.0) return "cd0, cd90: must be >= 0";
	if (p.waveCd > 0.0 && !(p.waveM1 < p.waveM2 && p.waveM2 <= p.waveM3 && p.waveM3 > 1.0)) return "wave drag: needs M1 < M2 <= M3, M3 > 1";
	return std::string();
}

FlatPlateModel::FlatPlateModel (const AIRFOILFLATPLATE &prm, double Aairfoil): p(prm)
{
	A = p.aspect > 0.0 ? p.aspect : Aairfoil;
	if (p.liftSlope > 0.0) a = p.liftSlope;
	else if (A > 0.0) a = 2.0*kPi*A / (2.0 + std::sqrt (A*A + 4.0)); // (Helmbold: thin-wing slope reduced by the finite span)
	else a = 2.0*kPi;
	k = 4.0 / p.stallWidth;
}

// logistic 1/(1+e^-z), without overflow
static inline double Logistic (double z)
{
	if (z >= 0.0) return 1.0 / (1.0 + std::exp (-z));
	double e = std::exp (z);
	return e / (1.0 + e);
}

void FlatPlateModel::Eval (double aoa, double M, double *cl, double *cm, double *cd) const
{
	double x = aoa - p.aoa0;          // (from zero lift, in -pi .. pi)
	if (x > kPi) x -= 2.0*kPi; else if (x < -kPi) x += 2.0*kPi;
	// attached share of the flow: 1 between the stall angles, 0 beyond (the
	// blend of Beard & McLain, Small Unmanned Aircraft, 4.2, in a form
	// without overflow)
	// (separation centred half a stallWidth beyond the stall angle: the
	// lift peaks at about the stall angle)
	double s = p.stall + 0.5*p.stallWidth;
	double w = Logistic (k*(s - x)) * Logistic (k*(s + x));
	double cla = a * x;
	double sa = std::sin (aoa), ca = std::cos (aoa);
	double CN = p.cd90 * sa;          // (flat plate in separated flow: normal force)
	*cl = w*cla + (1.0-w)*CN*ca;
	*cd = p.cd0 + (1.0-w)*CN*sa;
	if (A > 0.0) *cd += w * InducedDrag (cla, A, p.oswald);
	if (p.waveCd > 0.0) *cd += WaveDrag (M, p.waveM1, p.waveM2, p.waveM3, p.waveCd);
	*cm = w*(p.cm0 + p.cmSlope*x) - (1.0-w)*p.cpAft*CN;
}

// =======================================================================

void ModelCoeffFunc (VESSEL *v, double aoa, double M, double Re, void *context, double *cl, double *cm, double *cd)
{
	((const Model*)context)->Eval (aoa, M, cl, cm, cd);
}

// =======================================================================
// Sampling

std::vector<size_t> Decimate (const std::vector<double> &x, const std::vector<const std::vector<double>*> &ys, const std::vector<double> &tol)
{
	size_t n = x.size();
	std::vector<size_t> keep;
	if (!n) return keep;
	keep.push_back (0);
	if (n == 1) return keep;
	// greedy: from the last knot, the farthest next knot that keeps every
	// sample between within tolerance
	auto fits = [&](size_t i0, size_t i1) {
		double dx = x[i1] - x[i0];
		for (size_t c = 0; c < ys.size(); c++) {
			const std::vector<double> &y = *ys[c];
			double y0 = y[i0], dy = y[i1] - y0;
			for (size_t k = i0+1; k < i1; k++)
				if (std::fabs (y0 + dy * ((x[k] - x[i0]) / dx) - y[k]) > tol[c]) return false;
		}
		return true;
	};
	size_t i0 = 0;
	while (i0 < n-1) {
		size_t j = i0 + 1;
		while (j+1 < n && fits (i0, j+1)) j++;
		keep.push_back (j);
		i0 = j;
	}
	return keep;
}

void Sample (const CoeffFn &f, const AIRFOILSAMPLING &opt, AIRFOILTABLE *out, AIRFOILSAMPLEERR *err)
{
	const double tol[3] = { opt.tolCl, opt.tolCm, opt.tolCd };
	const double Re = opt.Re;

	// the dense grid of angle of attack, -pi .. pi
	size_t n = std::max<size_t> (8, (size_t)std::ceil (2.0*kPi / std::max (opt.step, 1e-4)));
	std::vector<double> x(n+1);
	for (size_t i = 0; i <= n; i++) x[i] = -kPi + 2.0*kPi * (double)i / (double)n;
	x[n] = kPi;
	n = x.size();
	auto eval = [&](const std::vector<double> &a, double M, std::vector<double> *c) {
		for (int k = 0; k < 3; k++) c[k].resize (a.size());
		for (size_t i = 0; i < a.size(); i++) f (a[i], M, Re, &c[0][i], &c[1][i], &c[2][i]);
	};

	// Mach probes: dense through the transonic range
	std::vector<double> Mp;
	double machMax = std::max (opt.machMax, 0.0);
	for (double M = 0.0; M < machMax - 1e-9; ) {
		Mp.push_back (M);
		M += (M < 0.7 - 1e-9 ? 0.05 : M < 1.5 - 1e-9 ? 0.005 : M < 3.0 - 1e-9 ? 0.02 : M < 10.0 - 1e-9 ? 0.1 : 0.5);
		M = std::round (M * 1e6) * 1e-6;
	}
	Mp.push_back (machMax);

	// the base: Mach 0, on the dense grid
	std::vector<double> c0[3];
	eval (x, 0.0, c0);

	// probes of the Mach dependence, every 4th dense angle
	std::vector<double> xp;
	std::vector<size_t> ip;
	for (size_t i = 0; i < n; i += 4) xp.push_back (x[i]), ip.push_back (i);
	if (ip.back() != n-1) xp.push_back (x[n-1]), ip.push_back (n-1);
	size_t izero = 0;
	for (size_t k = 0; k < xp.size(); k++) if (std::fabs (xp[k]) < std::fabs (xp[izero])) izero = k;
	std::vector<std::vector<double>> P[3]; // P[c][m][k]
	for (int c = 0; c < 3; c++) P[c].resize (Mp.size());
	double dl = 0.0, dm = 0.0, sep = 0.0;
	std::vector<double> dd(Mp.size());
	for (size_t m = 0; m < Mp.size(); m++) {
		std::vector<double> c[3];
		eval (xp, Mp[m], c);
		for (int k = 0; k < 3; k++) P[k][m] = c[k];
		dd[m] = c[2][izero] - c0[2][ip[izero]];
		for (size_t k = 0; k < xp.size(); k++) {
			dl = std::max (dl, std::fabs (c[0][k] - c0[0][ip[k]]));
			dm = std::max (dm, std::fabs (c[1][k] - c0[1][ip[k]]));
			sep = std::max (sep, std::fabs (c[2][k] - c0[2][ip[k]] - dd[m]));
		}
	}
	bool machAxis = !(dl <= 0.25*tol[0] && dm <= 0.25*tol[1] && sep <= 0.25*tol[2]);
	bool machDrag = false;
	for (double d : dd) if (std::fabs (d) > 0.25*tol[2]) machDrag = true;

	AIRFOILTABLE t;
	t.interp = AIRFOIL_INTERP_LINEAR;
	if (!machAxis) {
		std::vector<size_t> ka = Decimate (x, { &c0[0], &c0[1], &c0[2] }, { tol[0], tol[1], tol[2] });
		for (size_t i : ka) {
			t.aoa.push_back (x[i]);
			t.cl.push_back (c0[0][i]), t.cm.push_back (c0[1][i]), t.cd.push_back (c0[2][i]);
		}
		if (machDrag) {
			std::vector<size_t> km = Decimate (Mp, { &dd }, { 0.5*tol[2] });
			for (size_t m : km) t.machDragM.push_back (Mp[m]), t.machDragCd.push_back (dd[m]);
		}
	} else {
		// Mach knots: linear in Mach within tolerance at every probe angle
		std::vector<std::vector<double>> chan;
		for (int c = 0; c < 3; c++)
			for (size_t k = 0; k < xp.size(); k++) {
				std::vector<double> v(Mp.size());
				for (size_t m = 0; m < Mp.size(); m++) v[m] = P[c][m][k];
				chan.push_back (std::move (v));
			}
		std::vector<const std::vector<double>*> pc;
		std::vector<double> pt;
		for (size_t q = 0; q < chan.size(); q++) pc.push_back (&chan[q]), pt.push_back (0.5*tol[q / xp.size()]);
		std::vector<size_t> km = Decimate (Mp, pc, pt);
		// angle knots: within tolerance at every Mach knot
		std::vector<std::vector<double>> rows[3];
		for (size_t m : km) {
			std::vector<double> c[3];
			eval (x, Mp[m], c);
			t.mach.push_back (Mp[m]);
			for (int k = 0; k < 3; k++) rows[k].push_back (std::move (c[k]));
		}
		std::vector<const std::vector<double>*> ac;
		std::vector<double> at;
		for (int k = 0; k < 3; k++)
			for (auto &r : rows[k]) ac.push_back (&r), at.push_back (tol[k]);
		std::vector<size_t> ka = Decimate (x, ac, at);
		for (size_t i : ka) t.aoa.push_back (x[i]);
		for (size_t m = 0; m < km.size(); m++)
			for (size_t i : ka) {
				t.cl.push_back (rows[0][m][i]);
				t.cm.push_back (rows[1][m][i]);
				t.cd.push_back (rows[2][m][i]);
			}
	}

	if (err) {
		AIRFOILSAMPLEERR e;
		e.machAxis = machAxis;
		TableModel tm (t);
		// the Mach numbers checked: the knots (of the axis or the drag) and
		// half-way between, at most 40, and Mach 0
		std::vector<double> Mk = machAxis ? t.mach : t.machDragM;
		std::vector<double> Mc { 0.0 };
		for (size_t m = 0; m < Mk.size(); m++) {
			Mc.push_back (Mk[m]);
			if (m+1 < Mk.size()) Mc.push_back (0.5*(Mk[m] + Mk[m+1]));
		}
		if (Mc.size() > 40) {
			std::vector<double> s;
			for (size_t m = 0; m < 40; m++) s.push_back (Mc[m * (Mc.size()-1) / 39]);
			Mc = s;
		}
		size_t nf = (n-1) * 25;
		double sum[3] = { 0, 0, 0 }, lo[3] = { 1e300, 1e300, 1e300 }, hi[3] = { -1e300, -1e300, -1e300 };
		size_t cnt = 0;
		for (double M : Mc) {
			size_t stride = (M == 0.0 ? 1 : 5); // (finest at Mach 0)
			for (size_t i = 0; i <= nf; i += stride) {
				double a = -kPi + 2.0*kPi * (double)i / (double)nf;
				double r[3], s[3];
				f (a, M, Re, &r[0], &r[1], &r[2]);
				tm.Eval (a, M, &s[0], &s[1], &s[2]);
				for (int k = 0; k < 3; k++) {
					double d = std::fabs (s[k] - r[k]);
					sum[k] += d*d;
					lo[k] = std::min (lo[k], r[k]), hi[k] = std::max (hi[k], r[k]);
				}
				e.cl = std::max (e.cl, std::fabs (s[0] - r[0]));
				e.cm = std::max (e.cm, std::fabs (s[1] - r[1]));
				e.cd = std::max (e.cd, std::fabs (s[2] - r[2]));
				cnt++;
			}
		}
		e.clRms = std::sqrt (sum[0] / cnt), e.cmRms = std::sqrt (sum[1] / cnt), e.cdRms = std::sqrt (sum[2] / cnt);
		e.clRange = hi[0] - lo[0], e.cdRange = hi[2] - lo[2];
		// another Reynolds number: different?
		for (double R : { Re * 0.01, Re * 100.0 })
			for (size_t k = 0; k < xp.size(); k++) {
				double r[3];
				f (xp[k], 0.0, R, &r[0], &r[1], &r[2]);
				for (int c = 0; c < 3; c++)
					if (std::fabs (r[c] - c0[c][ip[k]]) > tol[c]) e.reDependent = true;
			}
		*err = e;
	}
	*out = std::move (t);
}

} // namespace aero
