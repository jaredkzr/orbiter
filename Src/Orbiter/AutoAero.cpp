// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "AutoAero.h"
#include <algorithm>
#include <cmath>

namespace aero {

static const double kPi = 3.14159265358979323846;

// =======================================================================
// silhouettes

namespace {

struct Raster {
	Vector u, v;              // the plane's axes
	double u0 = 0, v0 = 0, h = 1;
	int nu = 0, nv = 0;
	std::vector<unsigned char> m;
	bool at (int i, int j) const { return m[(size_t)j * nu + i] != 0; }
	double U (int i) const { return u0 + (i + 0.5) * h; }
	double V (int j) const { return v0 + (j + 0.5) * h; }
	double Area () const { size_t n = 0; for (unsigned char c : m) n += c; return n * h * h; }
};

// the silhouette of the triangles seen along the plane's normal u x v
Raster Silhouette (const std::vector<Vector> &tri, const Vector &u, const Vector &v, double h)
{
	Raster r;
	r.u = u, r.v = v, r.h = h;
	double umin = 1e30, umax = -1e30, vmin = 1e30, vmax = -1e30;
	for (const Vector &p : tri) {
		double a = dotp (p, u), b = dotp (p, v);
		umin = std::min (umin, a), umax = std::max (umax, a);
		vmin = std::min (vmin, b), vmax = std::max (vmax, b);
	}
	r.u0 = umin - h, r.v0 = vmin - h;
	r.nu = (int)std::ceil ((umax - umin) / h) + 2;
	r.nv = (int)std::ceil ((vmax - vmin) / h) + 2;
	r.m.assign ((size_t)r.nu * r.nv, 0);
	for (size_t k = 0; k + 2 < tri.size(); k += 3) {
		double a[3], b[3];
		for (int q = 0; q < 3; q++) a[q] = dotp (tri[k+q], u), b[q] = dotp (tri[k+q], v);
		double det = (a[1]-a[0])*(b[2]-b[0]) - (a[2]-a[0])*(b[1]-b[0]);
		if (std::fabs (det) < 1e-12) continue; // (edge-on)
		int i0 = std::max (0, (int)std::floor ((std::min ({a[0],a[1],a[2]}) - r.u0) / h - 0.5));
		int i1 = std::min (r.nu-1, (int)std::ceil ((std::max ({a[0],a[1],a[2]}) - r.u0) / h - 0.5));
		int j0 = std::max (0, (int)std::floor ((std::min ({b[0],b[1],b[2]}) - r.v0) / h - 0.5));
		int j1 = std::min (r.nv-1, (int)std::ceil ((std::max ({b[0],b[1],b[2]}) - r.v0) / h - 0.5));
		const double eps = -1e-9;
		for (int j = j0; j <= j1; j++) {
			double y = r.V (j);
			for (int i = i0; i <= i1; i++) {
				if (r.m[(size_t)j * r.nu + i]) continue;
				double x = r.U (i);
				double l1 = ((a[1]-x)*(b[2]-y) - (a[2]-x)*(b[1]-y)) / det;
				double l2 = ((a[2]-x)*(b[0]-y) - (a[0]-x)*(b[2]-y)) / det;
				double l3 = 1.0 - l1 - l2;
				if (l1 >= eps && l2 >= eps && l3 >= eps) r.m[(size_t)j * r.nu + i] = 1;
			}
		}
	}
	return r;
}

// a silhouette as a wing: span along the raster's u, chord along v (v
// forward); strips of the covered span, each with the mean leading edge of
// its columns and the chord of its covered area
struct WingShape {
	std::vector<Strip> strips;
	double S = 0, span = 0, mac = 0, tcentroid = 0;
	double i2s = 0, i2t = 0;  // second moments of area about the origin: sum s^2 dA, t^2 dA
};

WingShape Shape (const Raster &r, int nstrips)
{
	WingShape w;
	std::vector<double> le (r.nu, -1e30), cov (r.nu, 0.0);
	int imin = r.nu, imax = -1;
	double At = 0.0;
	for (int i = 0; i < r.nu; i++)
		for (int j = 0; j < r.nv; j++)
			if (r.at (i, j)) {
				le[i] = std::max (le[i], r.V (j) + 0.5 * r.h);
				cov[i] += r.h;
				imin = std::min (imin, i), imax = std::max (imax, i);
				double dA = r.h * r.h, s = r.U (i), t = r.V (j);
				w.S += dA;
				At += t * dA;
				w.i2s += s * s * dA, w.i2t += t * t * dA;
			}
	if (imax < 0) return w;
	w.tcentroid = At / w.S;
	w.span = (imax - imin + 1) * r.h;
	int ncol = imax - imin + 1;
	int ns = std::max (1, std::min (nstrips, ncol));
	double cc = 0.0, c2 = 0.0;
	for (int k = 0; k < ns; k++) {
		int a = imin + k * ncol / ns, b = imin + (k + 1) * ncol / ns; // columns [a, b)
		double area = 0.0, lesum = 0.0;
		int n = 0;
		for (int i = a; i < b; i++)
			if (cov[i] > 0.0) area += cov[i] * r.h, lesum += le[i], n++;
		if (!n) continue;
		double s0 = r.u0 + a * r.h, s1 = r.u0 + b * r.h, c = area / (s1 - s0), l = lesum / n;
		w.strips.push_back ({ s0, s1, l, l - c });
		cc += c * (s1 - s0), c2 += c * c * (s1 - s0);
	}
	w.mac = cc > 0.0 ? c2 / cc : 0.0;
	return w;
}

} // namespace

// =======================================================================
// vortex lattice: horseshoe vortices on a flat planform (Katz & Plotkin,
// Low-Speed Aerodynamics, 12.3), bound vortex at each panel's quarter chord,
// collocation point at its three-quarter chord, trailing legs downstream

// velocity at p induced by a unit vortex segment p1 -> p2 (Biot-Savart)
static Vector Segment (const Vector &p, const Vector &p1, const Vector &p2)
{
	Vector r1 (p - p1), r2 (p - p2), r0 (p2 - p1);
	Vector c (crossp (r1, r2));
	double c2 = c.length2(), l1 = r1.length(), l2 = r2.length();
	if (c2 < 1e-12 || l1 < 1e-9 || l2 < 1e-9) return Vector (0, 0, 0);
	double k = dotp (r0, r1 / l1 - r2 / l2) / (4.0 * kPi * c2);
	return c * k;
}

void VortexLattice (const std::vector<Strip> &strips, int nc, double *liftSlope, double *tac, double *area)
{
	*liftSlope = 0.0, *tac = 0.0, *area = 0.0;
	if (strips.empty() || nc < 1) return;
	// plane: s along x, t along z, normal y
	struct Panel { Vector a, b, cp; double ds; };
	std::vector<Panel> P;
	double span = 0.0, S = 0.0;
	for (const Strip &st : strips) {
		double c = st.le - st.te;
		if (c <= 0.0) continue;
		span = std::max (span, std::fabs (st.s1 - st.s0));
		S += c * (st.s1 - st.s0);
		for (int k = 0; k < nc; k++) {
			double tf = st.le - k * c / nc, d = c / nc;
			double tb = tf - 0.25 * d, tc = tf - 0.75 * d;
			P.push_back ({ Vector (st.s0, 0, tb), Vector (st.s1, 0, tb), Vector (0.5 * (st.s0 + st.s1), 0, tc), st.s1 - st.s0 });
		}
	}
	size_t n = P.size();
	if (!n || S <= 0.0) return;
	double far = 0.0;
	for (const Strip &st : strips) far = std::max ({ far, std::fabs (st.s0), std::fabs (st.s1), std::fabs (st.le), std::fabs (st.te) });
	far = 1000.0 * std::max (far, 1.0);
	// influence of horseshoe j on collocation point i (normal velocity)
	std::vector<double> M (n * n), g (n, 1.0);
	for (size_t i = 0; i < n; i++)
		for (size_t j = 0; j < n; j++) {
			const Panel &q = P[j];
			Vector af (q.a.x, 0, q.a.z - far), bf (q.b.x, 0, q.b.z - far);
			Vector w (Segment (P[i].cp, af, q.a) + Segment (P[i].cp, q.a, q.b) + Segment (P[i].cp, q.b, bf));
			M[i * n + j] = w.y;
		}
	// solve M g = 1 (unit normal wash: V = 1, alpha = 1 rad), Gauss with partial pivoting
	for (size_t k = 0; k < n; k++) {
		size_t p = k;
		for (size_t i = k + 1; i < n; i++) if (std::fabs (M[i * n + k]) > std::fabs (M[p * n + k])) p = i;
		if (std::fabs (M[p * n + k]) < 1e-14) return;
		if (p != k) {
			for (size_t j = 0; j < n; j++) std::swap (M[k * n + j], M[p * n + j]);
			std::swap (g[k], g[p]);
		}
		for (size_t i = k + 1; i < n; i++) {
			double f = M[i * n + k] / M[k * n + k];
			if (f == 0.0) continue;
			for (size_t j = k; j < n; j++) M[i * n + j] -= f * M[k * n + j];
			g[i] -= f * g[k];
		}
	}
	for (size_t k = n; k-- > 0; ) {
		double s = g[k];
		for (size_t j = k + 1; j < n; j++) s -= M[k * n + j] * g[j];
		g[k] = s / M[k * n + k];
	}
	// lift per panel: rho V Gamma ds (Kutta-Joukowski), at its bound vortex
	double L = 0.0, Lt = 0.0;
	for (size_t j = 0; j < n; j++) L += g[j] * P[j].ds, Lt += g[j] * P[j].ds * P[j].a.z;
	if (L == 0.0) return;
	*liftSlope = std::fabs (2.0 * L / S);
	*tac = Lt / L;
	*area = S;
}

// =======================================================================

bool ComputeAutoAero (const std::vector<Vector> &tri, const std::vector<Vector> *nrm, const AutoAeroOptions &opt, AutoAeroResult *res)
{
	*res = AutoAeroResult();
	if (tri.size() < 3) return false;
	Vector lo (1e30, 1e30, 1e30), hi (-1e30, -1e30, -1e30);
	for (const Vector &p : tri)
		for (int k = 0; k < 3; k++) lo.data[k] = std::min (lo.data[k], p.data[k]), hi.data[k] = std::max (hi.data[k], p.data[k]);
	double ext = std::max ({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
	if (!(ext > 0.0)) return false;
	res->bbmin = lo, res->bbmax = hi;
	double h = ext / std::max (opt.cellsPerSpan, 10.0);

	const Vector X (1,0,0), Y (0,1,0), Z (0,0,1);
	Raster top  = Silhouette (tri, X, Z, h);  // along y: planform (span x, chord z)
	Raster side = Silhouette (tri, Y, Z, h);  // along x: side view (span y, chord z)
	Raster front = Silhouette (tri, X, Y, h); // along z
	res->cs = Vector (side.Area(), top.Area(), front.Area());

	// wetted area: 4 x the mean silhouette (Cauchy), 13 directions (axes,
	// face and body diagonals; each with its opposite, as a silhouette is)
	{
		const double r2 = 1.0 / std::sqrt (2.0), r3 = 1.0 / std::sqrt (3.0);
		const Vector dirs[13] = { X, Y, Z,
			Vector (r2, r2, 0), Vector (r2, -r2, 0), Vector (r2, 0, r2), Vector (r2, 0, -r2), Vector (0, r2, r2), Vector (0, r2, -r2),
			Vector (r3, r3, r3), Vector (r3, r3, -r3), Vector (r3, -r3, r3), Vector (-r3, r3, r3) };
		// (weights: the three families cover the sphere in proportions close
		// to their solid angles, 6:12:8 of 26 cells of a cube's directions)
		const double wfam[3] = { 6.0 / 26.0 / 3.0, 12.0 / 26.0 / 6.0, 8.0 / 26.0 / 4.0 };
		double mean = 0.0;
		for (int k = 0; k < 13; k++) {
			const Vector &d = dirs[k];
			Vector a = std::fabs (d.x) < 0.9 ? crossp (d, X) : crossp (d, Y);
			a.unify ();
			Vector b = crossp (d, a);
			double A = k < 3 ? (k == 0 ? res->cs.x : k == 1 ? res->cs.y : res->cs.z) : Silhouette (tri, a, b, h).Area();
			mean += A * (k < 3 ? wfam[0] : k < 9 ? wfam[1] : wfam[2]);
		}
		res->wetted = 4.0 * mean;
	}

	auto make = [&](const Raster &r, AutoWing &w, double *i2chord, double *i2span) {
		WingShape s = Shape (r, opt.strips);
		*i2chord = s.i2t, *i2span = s.i2s;
		if (s.S <= 0.0) return;
		double a, tac, Svl;
		VortexLattice (s.strips, opt.chordPanels, &a, &tac, &Svl);
		w.S = s.S;
		w.span = s.span;
		w.A = s.span * s.span / s.S;
		w.c = s.mac;
		w.liftSlope = a > 0.0 ? a * Svl / s.S : 0.0; // (per the silhouette's area)
		w.ac = Vector (0, 0, a > 0.0 ? tac : s.tcentroid);
		w.ref = w.ac;
		if (opt.stableMargin >= 0.0) w.ref.z = std::min (w.ac.z, -opt.stableMargin * w.c);
		AIRFOILFLATPLATE &m = w.model;
		m.liftSlope = w.liftSlope;
		m.aspect = w.A;
		// stall: later the slenderer the wing (about 13 deg at A = 6, 20 at 1.5, 35 at 0.6)
		m.stall = std::min (35.0, std::max (12.0, 10.0 + 15.0 / std::max (w.A, 0.1))) * kPi / 180.0;
		m.stallWidth = 4.0 * kPi / 180.0;
		// induced drag: partial leading-edge suction (Raymer 12.6.2), from
		// little on slender wings (the drag is then cl tan a = cl^2/a) to
		// most on wings of aspect ratio 6 and more; e from Raymer's straight
		// wing formula
		{
			double eR = std::min (0.95, std::max (0.5, 1.78 * (1.0 - 0.045 * std::pow (w.A, 0.68)) - 0.64));
			double sfrac = std::min (0.9, std::max (0.3, (w.A - 1.0) / 5.0));
			double K = sfrac / (kPi * w.A * eR) + (1.0 - sfrac) / std::max (w.liftSlope, 0.1);
			m.oswald = std::min (0.95, std::max (0.05, 1.0 / (kPi * w.A * K)));
		}
		m.cd90 = 1.2;
		m.cm0 = 0.0, m.cmSlope = 0.0;
		// separated: the force at the area's centroid (not the lattice's centre)
		m.cpAft = w.c > 0.0 ? std::max (0.0, (w.ref.z - s.tcentroid) / w.c) : 0.0;
	};
	double i2zTop, i2xTop, i2zSide, i2ySide;
	make (top, res->wing, &i2zTop, &i2xTop);
	make (side, res->fin, &i2zSide, &i2ySide);
	if (res->wing.S <= 0.0 && res->fin.S <= 0.0) return false;

	// the base: the silhouette along z of the steeply aft-facing triangles
	if (nrm && nrm->size() * 3 == tri.size()) {
		std::vector<Vector> aft;
		for (size_t k = 0; k < nrm->size(); k++) {
			const Vector &n = (*nrm)[k];
			double l = n.length();
			if (l > 0.0 && n.z < -0.7 * l)
				aft.push_back (tri[3*k]), aft.push_back (tri[3*k+1]), aft.push_back (tri[3*k+2]);
		}
		if (!aft.empty()) res->base = Silhouette (aft, X, Y, h).Area();
	}

	// drag: all of the skin friction and the base drag on the wing (the fin
	// only lifts and, broadside, its plate drag); wave drag from the frontal
	// area
	if (res->wing.S > 0.0) {
		AIRFOILFLATPLATE &m = res->wing.model;
		m.cd0 = (opt.cfe * res->wetted + opt.cbase * res->base) / res->wing.S;
		m.waveCd = opt.waveFrontal * res->cs.z / res->wing.S;
	}
	if (res->fin.S > 0.0) res->fin.model.cd0 = 0.0, res->fin.model.waveCd = 0.0;

	// rotational damping: each element of the silhouettes lifting at the
	// angle its turning gives it, sum dL r = q a w/V sum r^2 dA, in Orbiter's
	// form (modified dynamic pressure 0.5 rho (V+30)^2 times cs.y times
	// rotdrag times w), at the reference speed
	double V = opt.vref, k = V / (V + 30.0);
	double qfac = k * k / (V * std::max (res->cs.y, 1e-6));
	res->rotdrag = Vector (res->wing.liftSlope * i2zTop * qfac,   // pitch: the planform along z
	                       res->fin.liftSlope * i2zSide * qfac,   // yaw: the side view along z
	                       res->wing.liftSlope * i2xTop * qfac);  // roll: the planform along x
	return true;
}

} // namespace aero
