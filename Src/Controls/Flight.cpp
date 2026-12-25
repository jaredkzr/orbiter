// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Flight.h"
#include <algorithm>
#include <cmath>

namespace controls {

namespace {
	const double RAD = 3.14159265358979 / 180;
	const double REST = 0.05 * RAD;               // [rad/s] slower than this: at rest, the attitude is taken
	const double BAND = 0.02 * RAD;               // [rad] no thrusters inside this ...
	const double SLOW = 0.005 * RAD;              // [rad/s] ... if it turns slower than this
	const double FASTEST = 5 * RAD;               // [rad/s] on the way back

	double &At (Vec &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
	double At (const Vec &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

	/// The turn, in the ship's axes, that is still needed to reach ref. (A ship turning with w moves a
	/// point r on it by r x w: Orbiter's sign.)
	Vec Error (const Mat &now, const Mat &ref)
	{
		double q[3][3];                            // now^T ref
		for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) {
			q[i][j] = 0;
			for (int k = 0; k < 3; k++) q[i][j] += now.m[k][i] * ref.m[k][j];
		}
		// sine of the angle times the axis, then the angle itself, so that it holds for large ones
		Vec e {0.5 * (q[1][2] - q[2][1]), 0.5 * (q[2][0] - q[0][2]), 0.5 * (q[0][1] - q[1][0])};
		const double s = std::sqrt (e.x*e.x + e.y*e.y + e.z*e.z), c = 0.5 * (q[0][0] + q[1][1] + q[2][2] - 1);
		if (s < 1e-9) {
			if (c > 0) return Vec ();
			return Vec {3.14159, 0, 0};               // (upside down exactly: any axis will do)
		}
		const double f = std::atan2 (s, c) / s;
		return Vec {e.x * f, e.y * f, e.z * f};
	}
}

Vec AttitudeHold::Step (const Mat &rot, const Vec &omega, const Vec &accel, const Vec &pilot, double dt)
{
	Vec out = pilot;
	if (!on || dt <= 0) return out;
	const bool turning = pilot.x || pilot.y || pilot.z;
	if (turning) has = false;
	else if (!has) {
		bool rest = true;
		for (int i = 0; i < 3; i++) if (At (accel, i) > 0 && std::fabs (At (omega, i)) > REST) rest = false;
		if (rest) ref = rot, has = true;
	}
	const Vec err = has ? Error (rot, ref) : Vec ();
	for (int i = 0; i < 3; i++) {
		const double a = At (accel, i), w = At (omega, i), e = At (err, i);
		if (At (pilot, i) || a <= 0) continue;
		if (has && std::fabs (e) < BAND && std::fabs (w) < SLOW) continue;
		// the speed at which half of the thrust still stops it in time; never more than half of the way in one step
		double want = std::min ({std::sqrt (a * std::fabs (e)), 0.5 * std::fabs (e) / dt, std::fabs (e), FASTEST});
		if (e < 0) want = -want;
		At (out, i) = std::clamp ((want - w) / (a * dt), -1.0, 1.0);
	}
	return out;
}

Command Fly (const Table &t, const char *kstate, const Table::Context &c, const Levels &now, bool fine, double dt)
{
	return Fly (t.HeldNow (kstate, c), !t.HasKey ("retro_up"), now, fine, dt);
}

Command Fly (const std::vector<const Function*> &held, bool lever, const Levels &now, bool fine, double dt)
{
	Command r;
	r.main = now.main, r.retro = now.retro, r.hover = now.hover, r.trim = now.trim;
	auto is = [&](const char *id) { return std::any_of (held.begin (), held.end (), [id](const Function *x) { return x->id == id; }); };
	auto pair = [&](const char *minus, const char *plus) { return (is (plus) ? 1.0 : 0.0) - (is (minus) ? 1.0 : 0.0); };

	const double full = fine ? FINE : 1.0;
	auto axis = [&](const char *minus, const char *plus, const char *fineMinus, const char *finePlus) {
		const double v = pair (minus, plus) * full;
		return v ? v : pair (fineMinus, finePlus) * FINE;
	};
	r.turn = Vec {axis ("pitch_down", "pitch_up", "fine_pitch_down", "fine_pitch_up"),
		axis ("yaw_right", "yaw_left", "fine_yaw_right", "fine_yaw_left"),
		axis ("roll_left", "roll_right", "fine_roll_left", "fine_roll_right")};
	r.move = Vec {axis ("move_left", "move_right", "fine_left", "fine_right"),
		axis ("move_down", "move_up", "fine_down", "fine_up"),
		axis ("move_back", "move_forward", "fine_back", "fine_forward")};

	const double step = THROTTLE_RATE * dt, th = pair ("throttle_down", "throttle_up") * step;
	if (!lever) r.main += th;                      // the retros have keys of their own
	else if (th > 0) {                             // one lever for both
		if (r.retro > 0) r.retro -= th, r.main = 0;
		else r.main += th;
	} else if (th < 0) {
		if (r.main > 0) r.main += th, r.retro = 0;
		else r.retro -= th;
	}
	r.retro += pair ("retro_down", "retro_up") * step;
	r.hover += pair ("hover_down", "hover_up") * step;
	r.main = std::clamp (r.main, 0.0, 1.0), r.retro = std::clamp (r.retro, 0.0, 1.0), r.hover = std::clamp (r.hover, 0.0, 1.0);
	r.mainFull = is ("main_held"), r.retroFull = is ("retro_held");

	r.trim = std::clamp (r.trim + pair ("trim_down", "trim_up") * TRIM_RATE * dt, -1.0, 1.0);
	const bool both = is ("brakes");
	r.brake[0] = both || is ("brake_left") ? 1 : 0, r.brake[1] = both || is ("brake_right") ? 1 : 0;
	return r;
}

bool Press (const std::string &id, Levels &now)
{
	if (id == "throttle_full") now.main = 1, now.retro = 0;
	else if (id == "throttle_cut") now.main = now.retro = 0;
	else if (id == "trim_zero") now.trim = 0;
	else return false;
	return true;
}

} // namespace controls
