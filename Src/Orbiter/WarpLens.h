// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The light bent by a warp drive's field, as it is seen (the Vulkan
// client's WarpField, the HUD's and the map's markers): how strongly, by
// the field and the ship's speed, and where something is seen through it.
// The rays themselves: OVP/VulkanClient/Shaders/warplens.glsl, the same
// source for both.
// =======================================================================

#ifndef __WARPLENS_H
#define __WARPLENS_H

#include <algorithm>
#include <cmath>
#include <vector>

namespace warplens {

	namespace gl { // (what warplens.glsl takes of GLSL)
		struct vec3 {
			float x = 0, y = 0, z = 0;
			vec3 () {}
			vec3 (double a, double b, double c): x ((float)a), y ((float)b), z ((float)c) {}
		};
		struct vec4 {
			float x = 0, y = 0, z = 0, w = 0;
			vec4 () {}
			vec4 (double a, double b, double c, double d): x ((float)a), y ((float)b), z ((float)c), w ((float)d) {}
		};
		inline vec3 operator+ (const vec3 &a, const vec3 &b) { return vec3 (a.x + b.x, a.y + b.y, a.z + b.z); }
		inline vec3 operator- (const vec3 &a, const vec3 &b) { return vec3 (a.x - b.x, a.y - b.y, a.z - b.z); }
		inline vec3 operator* (const vec3 &a, double b) { const float f = (float)b; return vec3 (a.x * f, a.y * f, a.z * f); }
		inline float dot (const vec3 &a, const vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
		inline float length (const vec3 &a) { return std::sqrt (dot (a, a)); }
		inline vec3 normalize (const vec3 &a) { return a * (1.0f / length (a)); }
		inline vec3 cross (const vec3 &a, const vec3 &b) { return vec3 (a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
		inline float clamp (double a, double lo, double hi) { return (float)std::min (std::max (a, lo), hi); }
		inline float max (double a, double b) { return (float)std::max (a, b); }
		inline float pow (double a, double b) { return (float)std::pow (a, b); }
		inline float min (double a, double b) { return (float)std::min (a, b); }
		inline float atan (double a, double b) { return (float)std::atan2 (a, b); }
		using std::sqrt; using std::abs; using std::sin; using std::cos;
#include "../../OVP/VulkanClient/Shaders/warplens.glsl"
	}

	/// The speeds the sky is drawn for [c]: f the field (0..1), s the ship's speed [c]. Art, not
	/// physics: the metric bends nothing about a ship at rest, and a player is to see the field come up.
	/// From outside, never above light speed (no horizon between the ship and who looks at it)
	inline double SpeedOutside (double f, double s)
	{
		return f * (0.385 + 0.385 * (0.45 * s / (s + 0.04) + 0.55 * std::min (1.0, std::log1p (s) / std::log (101.0))));
	}
	/// From the seat: the ship's own speed but for the first few c; beyond SEAT_MAX no more is to be seen
	/// (all that is ahead within half a degree of the nose, in steps too fine for the tables)
	constexpr double SEAT_MAX = 100.0;
	inline double SpeedSeat (double f, double s)
	{
		s = std::min (s, SEAT_MAX);
		return f * (s + (1.12 + 1.55 * s / (s + 0.045)) * std::exp (-s));
	}
	/// The pilot's eye on the course's axis [the wall's units, metres about a DG-V]
	constexpr double SEAT_Z = 5.75;

	/// The table's frame for a camera at cam (the wall's units, the course +z). Seen from outside the
	/// ship's place in the picture is kept: the rays set out where space will have run on by
	/// the time they come to it (the bubble stays about the ship, and not ahead of it)
	inline gl::WlView View (double v, const gl::vec3 &cam, bool seat)
	{
		gl::WlView w;
		w.v = (float)v;
		if (seat) {
			w.cam = gl::vec3 (0, 0, SEAT_Z), w.pole = gl::vec3 (0, 0, 1), w.e1 = gl::vec3 (1, 0, 0), w.reach = 3.14159265f;
			return w;
		}
		const double d = gl::length (cam);
		w.cam = gl::vec3 (cam.x, cam.y, cam.z - d * v);
		w.pole = d > 1e-3 ? cam * (-1.0 / d) : gl::vec3 (0, 0, 1);
		gl::vec3 a = gl::vec3 (0, 0, 1) - w.pole * w.pole.z;
		if (gl::length (a) < 1e-3) a = gl::vec3 (1, 0, 0) - w.pole * w.pole.x;
		w.e1 = gl::normalize (a);
		w.reach = 3.14159265f;
		if (gl::length (w.cam) < gl::WL_OUT) return w;
		// (the widest angle at which a ray still meets the wall)
		const gl::vec3 e2 = gl::cross (w.pole, w.e1);
		const double c0 = gl::dot (w.cam, w.cam) - gl::WL_OUT * gl::WL_OUT;
		auto meets = [&] (double ang, double psi) {
			const gl::vec3 n = w.pole * std::cos (ang) + w.e1 * (std::sin (ang) * std::cos (psi)) + e2 * (std::sin (ang) * std::sin (psi));
			const gl::vec3 u = n + gl::vec3 (0, 0, v);
			const double b = gl::dot (w.cam, u);
			return b < 0.0 && b * b > gl::dot (u, u) * c0;
		};
		const double PI_ = 3.14159265358979;
		double top = 0.0;
		for (int i = 0; i <= 16; i++) {
			const double psi = PI_ * i / 16;
			if (meets (std::min (top * 1.0001 + 1e-6, PI_), psi) || i == 0) {
				double lo = top, hi = PI_; // (the last angle that meets it: by steps, then halved)
				const double step = std::max (0.02, 0.1 * std::asin (std::min (1.0, gl::WL_OUT / d)));
				for (double a1 = top; a1 < PI_; a1 += step) if (meets (a1, psi)) lo = a1;
				hi = std::min (lo + step, PI_);
				for (int k = 0; k < 20; k++) { const double m = 0.5 * (lo + hi); (meets (m, psi) ? lo : hi) = m; }
				top = std::max (top, hi);
			}
		}
		w.reach = (float)std::min (top * 1.01 + 1e-6, PI_);
		return w;
	}

	/// The sky from the seat, all round alike about the course: where its light is seen, by its angle from it
	class SeatSky {
	public:
		explicit SeatSky (const gl::WlView &w)
		{
			for (int i = 0; i < N; i++) {
				const double m = Angle (i);
				const gl::vec4 s = gl::WlTrace (w.cam, gl::vec3 (std::sin (m), 0, std::cos (m)), w.v);
				if (s.w < 0.5f * gl::WL_DARK) break;
				const double a = std::atan2 (std::fabs (s.x), s.z);
				from[n] = n ? std::max (a, from[n-1]) : a, n++;
			}
		}
		/// (x, y, z): a far direction (unit, on the field's axes), then where it is seen. false: its light does
		/// not come in; then where a marker stands for it, in the dark, farther from the course the
		/// farther it is
		bool Seen (double &x, double &y, double &z) const
		{
			const double q = std::hypot (x, y), a = std::atan2 (q, z), last = Angle (std::max (n - 1, 0));
			double m;
			const bool in = n && a <= from[n-1];
			if (!n) m = a; // (nothing comes in at all: where it is)
			else if (in) {
				const int i = std::clamp ((int)(std::lower_bound (from, from + n, a) - from), 1, std::max (n - 1, 1));
				m = Angle (i - 1) + (Angle (i) - Angle (i - 1)) * (from[i] > from[i-1] ? (a - from[i-1]) / (from[i] - from[i-1]) : 0.0);
			} else m = last + (3.14159265358979 - last) * (a - from[n-1]) / std::max (3.14159265358979 - from[n-1], 1e-9);
			const double k = q > 1e-12 ? std::sin (m) / q : 0.0;
			x *= k, y *= k, z = std::cos (m);
			return in;
		}
	private:
		static constexpr int N = 256;
		static double Angle (int i) { const double t = (double)i / (N - 1); return 3.14159265358979 * t * t * t; }
		double from[N] = {};
		int n = 0;
	};

	/// From outside the ship: where something in the sky is seen, the same place the sky's table shows it at
	class OpenSky {
	public:
		explicit OpenSky (const gl::WlView &view): w (view) {}
		/// (x, y, z): a far direction (unit, on the field's axes), then where it is seen. false: none found, left as it was
		bool Seen (double &x, double &y, double &z)
		{
			using gl::vec3;
			const vec3 to (x, y, z);
			if (!(w.v > 0.0f) || std::acos (std::clamp ((double)gl::dot (to, w.pole), -1.0, 1.0)) >= w.reach) return true;
			vec3 n = to;
			if (!Find (n, to)) { // (again from the nearest of a few that are known)
				if (known.empty ()) for (int i = 1; i <= 20; i++) for (int k = 0; k < 24; k++) {
					const double a = w.reach * std::pow (i / 20.5, 1.5), p = 6.28318530718 * (k + 0.5) / 24;
					Known q;
					q.n = gl::normalize (w.pole * std::cos (a) + w.e1 * (std::sin (a) * std::cos (p)) + gl::cross (w.pole, w.e1) * (std::sin (a) * std::sin (p)));
					const gl::vec4 s = gl::WlTrace (w.cam, q.n, w.v);
					q.from = vec3 (s.x, s.y, s.z);
					known.push_back (q);
				}
				bool found = false;
				std::vector<char> tried (known.size (), 0);
				for (int k = 0; k < 4 && !found; k++) {
					int b = -1;
					for (int i = 0; i < (int)known.size (); i++) if (!tried[i] && (b < 0 || gl::dot (known[i].from, to) > gl::dot (known[b].from, to))) b = i;
					tried[b] = 1, n = known[b].n, found = Find (n, to);
				}
				if (!found) return false;
			}
			x = n.x, y = n.y, z = n.z;
			return true;
		}
	private:
		struct Known { gl::vec3 n, from; };
		gl::WlView w;
		std::vector<Known> known;

		// Newton's steps on the sphere from n to where the light comes from to
		bool Find (gl::vec3 &n, const gl::vec3 &to) const
		{
			using gl::vec3; using gl::vec4;
			double err = 1e9;
			for (int i = 0; i < 24; i++) {
				const vec4 s = gl::WlTrace (w.cam, n, w.v);
				const vec3 e = to - vec3 (s.x, s.y, s.z);
				if (s.w < 0.5f * gl::WL_DARK) return false;
				err = gl::length (e);
				if (err < 1e-4) break;
				const vec3 a = gl::normalize (gl::cross (n, std::fabs (n.x) < 0.7f ? vec3 (1, 0, 0) : vec3 (0, 1, 0))), b = gl::cross (n, a);
				const double h = 1e-3;
				const vec4 sa = gl::WlTrace (w.cam, gl::normalize (n + a * h), w.v), sb = gl::WlTrace (w.cam, gl::normalize (n + b * h), w.v);
				const vec3 fa = (vec3 (sa.x, sa.y, sa.z) - vec3 (s.x, s.y, s.z)) * (1.0 / h), fb = (vec3 (sb.x, sb.y, sb.z) - vec3 (s.x, s.y, s.z)) * (1.0 / h);
				const double aa = gl::dot (fa, fa), ab = gl::dot (fa, fb), bb = gl::dot (fb, fb), D = aa * bb - ab * ab, ra = gl::dot (e, fa), rb = gl::dot (e, fb);
				double p = 0.5 * gl::dot (e, a), q = 0.5 * gl::dot (e, b); // (at a fold: towards it)
				if (D > 1e-3 * aa * bb) p = (bb * ra - ab * rb) / D, q = (aa * rb - ab * ra) / D;
				const double l = std::hypot (p, q), m = l > 0.15 ? 0.15 / l : 1.0;
				n = gl::normalize (n + a * (p * m) + b * (q * m));
			}
			return err < 0.01;
		}
	};
} // namespace warplens

#endif // !__WARPLENS_H
