// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// The camera's exposure, from the light at the place. Before a frame is drawn
// its exposure is worked out from what is known to give light there: the star,
// planets, lamps and the sky on the ship and at the camera, engine flames, a
// star's disc in the view. Where the camera looks does not matter to it. The
// meter of the picture (adapt.comp) corrects it only: half a stop by day; by
// night, where most lamps are in no list, it closes the exposure as far as it
// asks for. No graphics here: Tests/VulkanExposure.cpp runs it as it is.
// All exposures are log2 of the factor from scene units (1: a white surface in
// the sunlight at 1 AU) to the display (1: white).

#ifndef __EXPOSURE_H
#define __EXPOSURE_H

#include <algorithm>
#include <cmath>

namespace exposure {

/// What the exposure is worked out from, for one frame
struct Light {
	double place = 0.0;     ///< the luminance the light at the ship or the camera gives a mean surface (Scene::cameraLit, subjectLit)
	double flames = 0.0;    ///< the same, of what engine flames light in the view (Scene::flamesSeen)
	double disc = 0.0;      ///< a star's disc: the exposure for its own light
	double discShare = 0.0; ///< ... how far it is in the view (0..1)
	double gas = 0.0;       ///< a ship in the glowing gas of its reentry (0..1)
	bool hole = false;      ///< a black hole's disc in the view: the meter alone
	double asked = 0.0;     ///< the exposure the picture's meter asks for (some frames old)
	bool metered = false;   ///< ... and there is one
	double dt = 0.0;        ///< since the last frame [s]
	bool cut = false;       ///< another place, or the first frames: at once
};

struct Style {
	double over = 1.0;       ///< so many stops over what an incident-light meter gives
	double nightStep = 0.2;  ///< shown so many stops darker for each stop the light is below EV100 10
	double open = 17.52;     ///< the exposure for the night sky: no further open
	double openGas = 16.0;   ///< ... in the gas of a reentry
	double darkest = -40.0;
};

/// A value led to its target without a jump in its speed (a critically damped spring)
struct Follow {
	double x = 0.0, v = 0.0;
	/// w: its rate [1/s]; most: its speed at most [stops/s]
	void Step (double target, double w, double most, double dt)
	{
		// (in steps of at most 1/120 s: the same at any frame rate)
		const int n = std::max (1, (int)std::ceil (std::min (dt, 0.5) * 120.0));
		const double h = std::min (dt, 0.5) / n;
		for (int i = 0; i < n; i++) {
			const double d = x - target, e = std::exp (-w * h), c = v + w * d;
			double nx = target + (d + c * h) * e;
			v = (v - w * c * h) * e;
			if (std::fabs (nx - x) > most * h) nx = x + std::copysign (most * h, nx - x), v = std::copysign (most, nx - x);
			// (not past it)
			if ((nx - target) * d < 0.0) nx = target, v = 0.0;
			x = nx;
		}
	}
	void Set (double target) { x = target, v = 0.0; }
};

/// The exposure for a place whose light gives a mean surface the luminance lit
inline double Anchor (double lit, const Style &s)
{
	const double l = std::log2 (std::max (lit, 1e-30));
	return std::clamp (std::log2 (12.5 / 120.0) - l + s.over - s.nightStep * std::clamp (-8.3 - l, 0.0, 12.0), s.darkest, s.open);
}

class Automatic {
public:
	/// the exposure of the frame about to be drawn
	double Step (const Light &l, const Style &s)
	{
		const double gas = s.open + std::clamp (l.gas, 0.0, 1.0) * (s.openGas - s.open);
		const double amb = std::min (Anchor (l.place, s), gas);
		day = Smooth ((8.0 - amb) / 4.0);
		// (flames: by day they are bright things in a sunlit picture; by night what
		// they light sets the exposure, no darker than the sunlight would)
		const double sunlit = std::log2 (12.5 / 120.0) + 3.07 - 0.2;
		const double fl = l.flames > 0.0 ? std::max (Anchor (l.flames, s), sunlit) : amb;
		const double lead = (1.0 - day) * std::min (fl - amb, 0.0), g = std::clamp (-lead / 3.0, 0.0, 1.0);
		const double up = Mix (Mix (1.5, 0.4, day), 3.0, g), down = Mix (Mix (30.0, 0.5, day), 2.5, g);
		double t = l.metered ? std::clamp (l.asked - (amb + lead), -down, up) : 0.0;
		if (l.hole && l.metered) t = l.asked - (amb + lead);
		// (just closed for a flame: the meter still sees the picture before it, and had opened the exposure again)
		hold = lead < lastLead - 0.3 ? 0.5 : std::max (hold - l.dt, 0.0), lastLead = lead;
		if (hold > 0.0 && !l.hole) t = std::min (t, trim.x);
		// (a star's disc: exposed for its own light, whatever else is there)
		const double share = Smooth (l.discShare), disc = share * std::min (l.disc - (amb + lead + t), 0.0);
		if (l.cut) {
			// (six tenths of the way each frame: what is drawn for an earlier exposure is metered some frames late)
			base.Set (amb), drop.Set (lead + disc), trim.Set (trim.x + 0.6 * (t - trim.x));
			return Now ();
		}
		base.Step (amb, amb < base.x ? 14.0 : 7.0, amb < base.x ? 60.0 : 24.0, l.dt);
		// (closing for a flame or a star within a few frames: Scene lights a flame a moment after, PlumeLit)
		drop.Step (lead + disc, lead + disc < drop.x ? 60.0 : 5.0, lead + disc < drop.x ? 240.0 : 16.0, l.dt);
		trim.Step (t, l.hole ? 6.0 : t < trim.x ? Mix (8.0, 3.0, day) : Mix (5.0, 2.5, day), 20.0, l.dt);
		return Now ();
	}
	double Now () const { return base.x + drop.x + trim.x; }
	/// what the light at the place alone allows, led as the exposure is
	double Place () const { return base.x; }
	/// how far it is day there (0..1)
	double Day () const { return day; }
	/// how far flames or a star's disc close the exposure (0..1: three stops and more)
	double Closed () const { return Smooth (-drop.x / 3.0); }
private:
	static double Mix (double a, double b, double t) { return a + (b - a) * t; }
	static double Smooth (double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
	Follow base, drop, trim;
	double day = 0.0, lastLead = 0.0, hold = 0.0;
};

/// A flame just lit is shown its full light over a third of a second, after
/// the exposure has closed for it: no white frame. t: since it was lit [s]
inline double PlumeLit (double t)
{
	const double x = std::clamp ((t - 0.07) / 0.33, 0.0, 1.0);
	return std::max (x * x * (3.0 - 2.0 * x), 1e-10);
}

} // namespace exposure

#endif // !__EXPOSURE_H
