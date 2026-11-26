// Data airfoil models (Src/Orbiter/AirfoilModel.cpp): a table gives the
// values of the equivalent callback to the bit; the stock wings sampled into
// tables follow their callbacks within the tolerances; the flat plate is
// sane; monotone cubic interpolation does not overshoot.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "AirfoilModel.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace aero;
static const double Pi = 3.14159265358979323846;
static const double Rad = Pi / 180.0;

// ---------------------------------------------------------------------------
// The stock airfoil callbacks (copied from their modules, with the SDK's
// drag helpers replaced by the same formulas in AirfoilModel.cpp)

#define oapiGetInducedDrag InducedDrag
#define oapiGetWaveDrag WaveDrag

// DeltaGlider (Src/Vessel/DeltaGlider/DeltaGlider.cpp)
static void DG_VLift (double aoa, double M, double Re, double *cl, double *cm, double *cd)
{
	const int nabsc = 9;
	static const double AOA[nabsc] = {-180*Rad,-60*Rad,-30*Rad, -2*Rad, 15*Rad,20*Rad,25*Rad,60*Rad,180*Rad};
	static const double CL[nabsc]  = {       0,      0,   -0.4,      0,    0.7,     1,   0.8,     0,      0};
	static const double CM[nabsc]  = {       0,      0,  0.014, 0.0039, -0.006,-0.008,-0.010,     0,      0};
	int i;
	for (i = 0; i < nabsc-1 && AOA[i+1] < aoa; i++);
	if (i < nabsc - 1) {
		double f = (aoa - AOA[i]) / (AOA[i + 1] - AOA[i]);
		*cl = CL[i] + (CL[i + 1] - CL[i]) * f;
		*cm = CM[i] + (CM[i + 1] - CM[i]) * f;
	} else {
		*cl = CL[nabsc - 1];
		*cm = CM[nabsc - 1];
	}
	double saoa = sin(aoa);
	double pd = 0.015 + 0.4*saoa*saoa;
	*cd = pd + oapiGetInducedDrag (*cl, 1.5, 0.7) + oapiGetWaveDrag (M, 0.75, 1.0, 1.1, 0.04);
}

static void DG_HLift (double beta, double M, double Re, double *cl, double *cm, double *cd)
{
	int i;
	const int nabsc = 8;
	static const double BETA[nabsc] = {-180*Rad,-135*Rad,-90*Rad,-45*Rad,45*Rad,90*Rad,135*Rad,180*Rad};
	static const double CL[nabsc]   = {       0,    +0.3,      0,   -0.3,  +0.3,     0,   -0.3,      0};
	for (i = 0; i < nabsc-1 && BETA[i+1] < beta; i++);
	if (i < nabsc - 1) *cl = CL[i] + (CL[i + 1] - CL[i]) * (beta - BETA[i]) / (BETA[i + 1] - BETA[i]);
	else *cl = CL[nabsc - 1];
	*cm = 0.0;
	*cd = 0.015 + oapiGetInducedDrag (*cl, 1.5, 0.6) + oapiGetWaveDrag (M, 0.75, 1.0, 1.1, 0.04);
}

// ShuttlePB (Src/Vessel/ShuttlePB/ShuttlePB.cpp)
static void PB_VLift (double aoa, double M, double Re, double *cl, double *cm, double *cd)
{
	static const double clp[] = {
		-0.1,-0.5,-0.4,-0.1,0,0,0,0,0,0,0,0,0,0,-0.2,-0.6,-0.6,-0.4,0.2,0.5,0.9,0.8,0.2,0,0,0,0,0,0,0,0,0,0.1,0.4,0.5,0.3,-0.1,-0.5
	};
	static const double aoa_step = 10.0*Rad;
	double a, fidx, saoa = sin(aoa);
	a = modf((aoa+Pi)/aoa_step, &fidx);
	int idx = (int)(fidx+0.5);
	*cl = clp[idx]*(1.0-a) + clp[idx+1]*a;
	*cm = 0.0;
	*cd = 0.03 + 0.4*saoa*saoa;
	*cd += oapiGetInducedDrag (*cl, 1.0, 0.5);
	*cd += oapiGetWaveDrag (M, 0.75, 1.0, 1.1, 0.04);
}

static void PB_HLift (double aoa, double M, double Re, double *cl, double *cm, double *cd)
{
	static const double clp[] = { 0,0.4,0,-0.4,0,0.4,0,-0.4,0,0.4 };
	static const double aoa_step = 45.0*Rad;
	double a, fidx;
	a = modf((aoa+Pi)/aoa_step, &fidx);
	int idx = (int)(fidx+0.5);
	*cl = clp[idx]*(1.0-a) + clp[idx+1]*a;
	*cm = 0.0;
	*cd = 0.03;
	*cd += oapiGetInducedDrag (*cl, 1.5, 0.6);
	*cd += oapiGetWaveDrag (M, 0.75, 1.0, 1.1, 0.04);
}

// Atlantis (Src/Vessel/Atlantis/Atlantis/Atlantis.cpp)
static void ATL_VLift (double aoa, double M, double Re, double *cl, double *cm, double *cd)
{
	static const double step = Rad*15.0;
	static const double istep = 1.0/step;
	static const int nabsc = 25;
	static const double CL[nabsc] = {0.1, 0.17, 0.2, 0.2, 0.17, 0.1, 0, -0.11, -0.24, -0.38,  -0.5,  -0.5, -0.02, 0.6355,    0.63,   0.46, 0.28, 0.13, 0.0, -0.16, -0.26, -0.29, -0.24, -0.1, 0.1};
	static const double CM[nabsc] = {  0,    0,   0,   0,    0,   0, 0,     0,    0,0.002,0.004, 0.0025,0.0012,      0,-0.0012,-0.0007,    0,    0,   0,     0,     0,     0,     0,    0,   0};
	aoa += Pi;
	int idx = std::max (0, std::min (23, (int)(aoa*istep)));
	double d = aoa*istep - idx;
	*cl = CL[idx] + (CL[idx+1]-CL[idx])*d;
	*cm = CM[idx] + (CM[idx+1]-CM[idx])*d;
	*cd = 0.055 + oapiGetInducedDrag (*cl, 2.266, 0.6);
}

static void ATL_HLift (double beta, double M, double Re, double *cl, double *cm, double *cd)
{
	static const double step = Rad*22.5;
	static const double istep = 1.0/step;
	static const int nabsc = 17;
	static const double CL[nabsc] = {0, 0.2, 0.3, 0.2, 0, -0.2, -0.3, -0.2, 0, 0.2, 0.3, 0.2, 0, -0.2, -0.3, -0.2, 0};
	beta += Pi;
	int idx = std::max (0, std::min (15, (int)(beta*istep)));
	double d = beta*istep - idx;
	*cl = CL[idx] + (CL[idx+1]-CL[idx])*d;
	*cm = 0.0;
	*cd = 0.02 + oapiGetInducedDrag (*cl, 1.5, 0.6);
}

// ---------------------------------------------------------------------------
// a callback built like the stock ones (piecewise linear cl, cm and profile
// drag, induced drag on cl, a Mach drag), and the table equivalent to it

static const int NK = 9;
static const double K_AOA[NK] = {-180*Rad,-60*Rad,-30*Rad, -2*Rad, 15*Rad,20*Rad,25*Rad,60*Rad,180*Rad};
static const double K_CL[NK]  = {       0,      0,   -0.4,      0,    0.7,     1,   0.8,     0,      0};
static const double K_CM[NK]  = {       0,      0,  0.014, 0.0039, -0.006,-0.008,-0.010,     0,      0};
static const double K_CD[NK]  = {   0.015,  0.315,  0.115,  0.015,  0.042, 0.062, 0.086, 0.315,  0.015};
static const int NW = 5;
static const double W_M[NW]  = { 0.0, 0.75, 1.0, 1.1, 5.0 };
static const double W_CD[NW] = { 0.0, 0.0, 0.04, 0.04, 0.009 };

static void TableLike (double aoa, double M, double Re, double *cl, double *cm, double *cd)
{
	int i;
	for (i = 0; i < NK-1 && K_AOA[i+1] < aoa; i++);
	double f = (aoa - K_AOA[i]) / (K_AOA[i + 1] - K_AOA[i]);
	*cl = K_CL[i] + (K_CL[i + 1] - K_CL[i]) * f;
	*cm = K_CM[i] + (K_CM[i + 1] - K_CM[i]) * f;
	double pd = K_CD[i] + (K_CD[i + 1] - K_CD[i]) * f;
	int j;
	for (j = 0; j < NW-1 && W_M[j+1] < M; j++);
	double w;
	if (j == NW-1) w = W_CD[NW-1];
	else {
		double g = (M - W_M[j]) / (W_M[j+1] - W_M[j]);
		if (g < 0.0) g = 0.0;
		w = W_CD[j] + (W_CD[j+1] - W_CD[j]) * g;
	}
	*cd = pd + oapiGetInducedDrag (*cl, 1.5, 0.7) + w;
}

static AIRFOILTABLE TableLikeTable ()
{
	AIRFOILTABLE t;
	t.aoa.assign (K_AOA, K_AOA+NK);
	t.cl.assign (K_CL, K_CL+NK);
	t.cm.assign (K_CM, K_CM+NK);
	t.cd.assign (K_CD, K_CD+NK);
	t.machDragM.assign (W_M, W_M+NW);
	t.machDragCd.assign (W_CD, W_CD+NW);
	t.inducedA = 1.5, t.inducedE = 0.7;
	return t;
}

TEST_CASE ("A table gives the values of the equivalent callback to the bit", "[table]")
{
	AIRFOILTABLE t = TableLikeTable ();
	REQUIRE (TableModel::Validate (t).empty());
	TableModel m (t);
	std::mt19937 rng (7);
	std::uniform_real_distribution<double> ua (-Pi, Pi), um (0.0, 8.0);
	size_t mismatch = 0, n = 0;
	auto check = [&](double a, double M) {
		double r[3], s[3];
		TableLike (a, M, 1e7, &r[0], &r[1], &r[2]);
		m.Eval (a, M, &s[0], &s[1], &s[2]);
		for (int k = 0; k < 3; k++) if (r[k] != s[k]) mismatch++;
		n++;
	};
	for (int i = 0; i < 200000; i++) check (ua (rng), um (rng));
	for (int i = 0; i < NK; i++) for (int j = 0; j < NW; j++) check (K_AOA[i], W_M[j]); // (on the knots)
	check (Pi, 0.0); check (-Pi, 30.0);
	INFO (mismatch << " of " << n*3 << " values differ");
	CHECK (mismatch == 0);

	// and through the airfoil callback a vessel calls
	double cl, cm, cd, rl, rm, rd;
	ModelCoeffFunc (0, 10*Rad, 0.9, 1e6, &m, &cl, &cm, &cd);
	TableLike (10*Rad, 0.9, 1e6, &rl, &rm, &rd);
	CHECK (cl == rl); CHECK (cm == rm); CHECK (cd == rd);
}

TEST_CASE ("The DeltaGlider's lift and moment as a table: the callback's to the bit", "[table]")
{
	// the knots of DG_VLift, with its profile drag 0.015 + 0.4 sin^2 left to a dense drag table
	AIRFOILTABLE t;
	t.aoa.assign (K_AOA, K_AOA+NK); t.cl.assign (K_CL, K_CL+NK); t.cm.assign (K_CM, K_CM+NK);
	t.cd.assign (NK, 0.0);
	TableModel m (t);
	for (double a = -Pi; a <= Pi; a += 0.0013) {
		double r[3], s[3];
		DG_VLift (a, 0.3, 1e7, &r[0], &r[1], &r[2]);
		m.Eval (a, 0.3, &s[0], &s[1], &s[2]);
		REQUIRE (s[0] == r[0]);
		REQUIRE (s[1] == r[1]);
	}
}

TEST_CASE ("A table's Mach axis: bilinear, end values held", "[table]")
{
	AIRFOILTABLE t;
	t.aoa = { -Pi, 0.0, Pi };
	t.mach = { 0.5, 2.0 };
	t.cl = { 0, 0, 0,   0, 1, 0 };   // (Mach 0.5 row, then Mach 2 row)
	t.cm = { 0, 0, 0,   0, 0, 0 };
	t.cd = { 1, 1, 1,   3, 3, 3 };
	REQUIRE (TableModel::Validate (t).empty());
	TableModel m (t);
	double cl, cm, cd;
	m.Eval (0.0, 1.25, &cl, &cm, &cd);
	CHECK_THAT (cl, Catch::Matchers::WithinAbs (0.5, 1e-15));
	CHECK_THAT (cd, Catch::Matchers::WithinAbs (2.0, 1e-15));
	m.Eval (0.5*Pi, 2.0, &cl, &cm, &cd);
	CHECK_THAT (cl, Catch::Matchers::WithinAbs (0.5, 1e-15));
	m.Eval (0.0, 0.0, &cl, &cm, &cd);   // (below the first Mach knot)
	CHECK (cl == 0.0); CHECK (cd == 1.0);
	m.Eval (0.0, 30.0, &cl, &cm, &cd);  // (above the last)
	CHECK (cl == 1.0); CHECK (cd == 3.0);
}

TEST_CASE ("Invalid tables are refused with a reason", "[table]")
{
	AIRFOILTABLE t = TableLikeTable ();
	CHECK (TableModel::Validate (t).empty());
	AIRFOILTABLE u = t; u.aoa[3] = u.aoa[2];
	CHECK (!TableModel::Validate (u).empty());
	u = t; u.cl.pop_back();
	CHECK (TableModel::Validate (u).find ("cl") != std::string::npos);
	u = t; u.mach = { 0.0, 1.0 };       // (values for one Mach row only)
	CHECK (!TableModel::Validate (u).empty());
	u = t; u.machDragCd.pop_back();
	CHECK (!TableModel::Validate (u).empty());
	u = t; u.cd[0] = NAN;
	CHECK (!TableModel::Validate (u).empty());
	u = t; u.interp = 7;
	CHECK (!TableModel::Validate (u).empty());
	u = t; u.aoa.resize (1); u.cl.resize (1); u.cm.resize (1); u.cd.resize (1);
	CHECK (!TableModel::Validate (u).empty());
}

TEST_CASE ("Monotone cubic interpolation: through the knots, no overshoot, continuous slope", "[table]")
{
	AIRFOILTABLE t = TableLikeTable ();
	t.interp = AIRFOIL_INTERP_PCHIP;
	t.machDragM.clear(); t.machDragCd.clear(); t.inducedA = t.inducedE = 0.0;
	TableModel m (t);
	for (int i = 0; i < NK; i++) {
		double cl, cm, cd;
		m.Eval (K_AOA[i], 0.0, &cl, &cm, &cd);
		CHECK_THAT (cl, Catch::Matchers::WithinAbs (K_CL[i], 1e-12));
		CHECK_THAT (cm, Catch::Matchers::WithinAbs (K_CM[i], 1e-12));
	}
	// between two knots the value stays within theirs (monotone data)
	for (int i = 0; i < NK-1; i++) {
		double lo = std::min (K_CL[i], K_CL[i+1]), hi = std::max (K_CL[i], K_CL[i+1]);
		for (int k = 1; k < 100; k++) {
			double a = K_AOA[i] + (K_AOA[i+1] - K_AOA[i]) * k / 100.0, cl, cm, cd;
			m.Eval (a, 0.0, &cl, &cm, &cd);
			CHECK (cl >= lo - 1e-12);
			CHECK (cl <= hi + 1e-12);
		}
	}
	// the slope on both sides of each inner knot agrees (C1)
	for (int i = 1; i < NK-1; i++) {
		double h = 1e-6, l0, l1, r0, r1, cm, cd;
		m.Eval (K_AOA[i] - 2*h, 0.0, &l0, &cm, &cd); m.Eval (K_AOA[i] - h, 0.0, &l1, &cm, &cd);
		m.Eval (K_AOA[i] + h, 0.0, &r0, &cm, &cd);   m.Eval (K_AOA[i] + 2*h, 0.0, &r1, &cm, &cd);
		double sl = (l1 - l0) / h, sr = (r1 - r0) / h;
		INFO ("knot " << i << ": slope " << sl << " left, " << sr << " right");
		CHECK (std::fabs (sl - sr) < 1e-3 * std::max (1.0, std::fabs (sl)));
	}
	// the stall peak stays the table's (no overshoot above cl max)
	double clmax = -1;
	for (double a = 10*Rad; a < 30*Rad; a += 0.01*Rad) {
		double cl, cm, cd;
		m.Eval (a, 0.0, &cl, &cm, &cd);
		clmax = std::max (clmax, cl);
	}
	CHECK (clmax <= 1.0 + 1e-12);
}

TEST_CASE ("Flat plate: lift slope, stall, broadside drag, symmetry, smoothness", "[flatplate]")
{
	AIRFOILFLATPLATE p;      // defaults: stall 15 deg, cd0 0.02, cd90 1.2, e 0.7
	p.waveCd = 0.0;
	REQUIRE (FlatPlateModel::Validate (p).empty());
	double A = 6.0;
	FlatPlateModel m (p, A);
	double a = 2*Pi*A / (2 + std::sqrt (A*A + 4)); // (Helmbold)
	CHECK_THAT (m.LiftSlope(), Catch::Matchers::WithinRel (a, 1e-12));
	double cl, cm, cd, cl2, cm2, cd2;
	m.Eval (0.0, 0.3, &cl, &cm, &cd);
	CHECK_THAT (cl, Catch::Matchers::WithinAbs (0.0, 1e-12));
	CHECK_THAT (cd, Catch::Matchers::WithinAbs (p.cd0, 1e-9));
	m.Eval (5*Rad, 0.3, &cl, &cm, &cd);
	CHECK_THAT (cl, Catch::Matchers::WithinRel (a * 5*Rad, 1e-3));          // attached: linear
	CHECK_THAT (cd, Catch::Matchers::WithinRel (p.cd0 + cl*cl/(Pi*A*0.7), 1e-3)); // + induced drag
	m.Eval (-5*Rad, 0.3, &cl2, &cm2, &cd2);
	CHECK_THAT (cl2, Catch::Matchers::WithinAbs (-cl, 1e-12));             // odd lift, even drag
	CHECK_THAT (cd2, Catch::Matchers::WithinAbs (cd, 1e-12));
	m.Eval (90*Rad, 0.3, &cl, &cm, &cd);
	CHECK_THAT (cl, Catch::Matchers::WithinAbs (0.0, 1e-9));
	CHECK_THAT (cd, Catch::Matchers::WithinAbs (p.cd0 + p.cd90, 1e-9));    // broadside
	// the stall: lift peaks near the stall angle, then drops
	double best = -1, abest = 0;
	for (double x = 0; x < 40*Rad; x += 0.05*Rad) {
		m.Eval (x, 0.3, &cl, &cm, &cd);
		if (cl > best) best = cl, abest = x;
	}
	INFO ("cl max " << best << " at " << abest/Rad << " deg");
	CHECK (std::fabs (abest - p.stall) < 3*Rad);
	CHECK (best > 0.85 * a * p.stall);
	m.Eval (25*Rad, 0.3, &cl, &cm, &cd);
	CHECK (cl < 0.8 * best);
	// smooth over the full circle (no jumps between 0.01 deg steps), and
	// continuous across +-180 deg
	double prev[3];
	m.Eval (-Pi, 0.3, &prev[0], &prev[1], &prev[2]);
	double jump = 0;
	for (double x = -Pi + 0.01*Rad; x <= Pi; x += 0.01*Rad) {
		double c[3];
		m.Eval (x, 0.3, &c[0], &c[1], &c[2]);
		for (int k = 0; k < 3; k++) jump = std::max (jump, std::fabs (c[k] - prev[k]));
		for (int k = 0; k < 3; k++) prev[k] = c[k];
	}
	CHECK (jump < 0.01);
	m.Eval (Pi, 0.3, &cl, &cm, &cd); m.Eval (-Pi, 0.3, &cl2, &cm2, &cd2);
	CHECK_THAT (cl, Catch::Matchers::WithinAbs (cl2, 1e-9));
	CHECK_THAT (cd, Catch::Matchers::WithinAbs (cd2, 1e-9));
	// a stable moment slope, the centre of pressure aft in separated flow
	p.cmSlope = -0.5, p.cpAft = 0.25;
	FlatPlateModel s (p, A);
	s.Eval (5*Rad, 0.3, &cl, &cm, &cd);
	CHECK (cm < 0.0);
	s.Eval (60*Rad, 0.3, &cl, &cm, &cd);
	CHECK (cm < 0.0);
	// wave drag as oapiGetWaveDrag
	p.waveCd = 0.04;
	FlatPlateModel w (p, A);
	m.Eval (3*Rad, 0.3, &cl, &cm, &cd);
	w.Eval (3*Rad, 1.05, &cl2, &cm2, &cd2);
	CHECK_THAT (cd2 - cd, Catch::Matchers::WithinAbs (0.04, 1e-12));
	// zero-lift angle (camber)
	p.aoa0 = -2*Rad;
	FlatPlateModel c (p, A);
	c.Eval (-2*Rad, 0.3, &cl, &cm, &cd);
	CHECK_THAT (cl, Catch::Matchers::WithinAbs (0.0, 1e-3));
	c.Eval (0.0, 0.3, &cl, &cm, &cd);
	CHECK (cl > 0.1);
	// refused: no stall, negative drag
	AIRFOILFLATPLATE b; b.stall = 0;
	CHECK (!FlatPlateModel::Validate (b).empty());
	b = AIRFOILFLATPLATE(); b.cd0 = -1;
	CHECK (!FlatPlateModel::Validate (b).empty());
}

TEST_CASE ("Decimation keeps the kinks of a polyline and nothing else", "[sample]")
{
	std::vector<double> x, y;
	for (int i = 0; i <= 360; i++) {
		x.push_back (i);
		y.push_back (i < 100 ? 0.0 : i < 200 ? (i - 100) * 0.01 : 1.0 - (i - 200) * 0.002);
	}
	std::vector<size_t> k = Decimate (x, { &y }, { 1e-9 });
	REQUIRE (k.size() == 4);
	CHECK (k[0] == 0); CHECK (k[1] == 100); CHECK (k[2] == 200); CHECK (k[3] == 360);
}

struct Stock { const char *name; void (*f)(double, double, double, double*, double*, double*); };

TEST_CASE ("The stock wings sampled into tables follow their callbacks", "[sample]")
{
	const Stock stock[] = {
		{ "DeltaGlider vertical", DG_VLift }, { "DeltaGlider horizontal", DG_HLift },
		{ "ShuttlePB vertical", PB_VLift }, { "ShuttlePB horizontal", PB_HLift },
		{ "Atlantis vertical", ATL_VLift }, { "Atlantis horizontal", ATL_HLift },
	};
	AIRFOILSAMPLING opt;
	for (const Stock &s : stock) {
		AIRFOILTABLE t;
		AIRFOILSAMPLEERR e;
		auto fn = s.f;
		Sample ([fn](double a, double M, double Re, double *cl, double *cm, double *cd) { fn (a, M, Re, cl, cm, cd); }, opt, &t, &e);
		std::printf ("%-24s knots %3zu aoa x %zu Mach, Mach drag %2zu; max err cl %.2e cm %.2e cd %.2e; rms cl %.1e cm %.1e cd %.1e; cl range %.2f, cd range %.3f%s\n",
			s.name, t.aoa.size(), t.mach.size(), t.machDragM.size(), e.cl, e.cm, e.cd, e.clRms, e.cmRms, e.cdRms, e.clRange, e.cdRange,
			e.machAxis ? " (Mach axis)" : "");
		INFO (s.name);
		REQUIRE (TableModel::Validate (t).empty());
		CHECK (!e.machAxis);         // (the stock Mach dependence is a wave drag, the same at every angle)
		CHECK (!e.reDependent);
		CHECK (t.aoa.front() == -Pi);
		CHECK (t.aoa.back() == Pi);
		// within the tolerances on the dense grid; between its points the
		// table may miss a curve by a little more
		CHECK (e.cl <= 2 * opt.tolCl);
		CHECK (e.cm <= 2 * opt.tolCm);
		CHECK (e.cd <= 2 * opt.tolCd);
		CHECK (t.aoa.size() < 400);  // (much sparser than the 1441-point grid: kinks and curvature only)
	}
}

TEST_CASE ("A table sampled from a table airfoil reproduces it", "[sample]")
{
	TableModel src (TableLikeTable ());
	AIRFOILTABLE t;
	AIRFOILSAMPLEERR e;
	AIRFOILSAMPLING opt;
	Sample ([&src](double a, double M, double Re, double *cl, double *cm, double *cd) { src.Eval (a, M, cl, cm, cd); }, opt, &t, &e);
	CHECK (e.cl < 1e-12);
	CHECK (e.cm < 1e-12);
	CHECK (e.cd < 2 * opt.tolCd); // (the induced drag is curved between the knots)
	CHECK (t.machDragM.size() >= 4);
}

TEST_CASE ("A callback whose lift depends on Mach gets a Mach axis", "[sample]")
{
	auto f = [](double a, double M, double Re, double *cl, double *cm, double *cd) {
		double pg = 1.0 / std::sqrt (std::fabs (1.0 - std::min (M, 0.95) * std::min (M, 0.95))); // (Prandtl-Glauert, capped)
		double x = std::max (-15*Rad, std::min (15*Rad, a)); // (kinks on the sampling grid)
		*cl = 3.0 * x * pg;
		*cm = -0.1 * x;
		*cd = 0.02 + 0.5 * std::sin (a) * std::sin (a);
	};
	AIRFOILTABLE t;
	AIRFOILSAMPLEERR e;
	AIRFOILSAMPLING opt;
	opt.machMax = 3.0;
	Sample (f, opt, &t, &e);
	std::printf ("Mach-dependent lift: knots %zu aoa x %zu Mach; max err cl %.2e cm %.2e cd %.2e\n", t.aoa.size(), t.mach.size(), e.cl, e.cm, e.cd);
	CHECK (e.machAxis);
	REQUIRE (t.mach.size() >= 3);
	REQUIRE (TableModel::Validate (t).empty());
	CHECK (e.cl < 0.02);      // (between Mach knots: linear in Mach)
	CHECK (e.cm < 2 * opt.tolCm);
	CHECK (e.cd < 2 * opt.tolCd);
}
