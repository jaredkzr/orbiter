// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// Points on a vessel's skin whose temperature is followed, by where they face the flow (HEATPOINT lines in
// Config/Damage/<class>.cfg, see its README.txt). A point may lie behind parts, or behind other points: nothing heats
// it until one of them is gone, or its cover is opened by the vessel's module. Hotter than it stands, it burns through:
// what is behind it is in the flow then, and the parts it is on are lost.

#ifndef __HEATPOINTS_H
#define __HEATPOINTS_H

#include "Vecmat.h"
#include <functional>
#include <string>
#include <vector>

namespace heatpoints {

	struct Point {
		std::string name;
		Vector pos, normal;          ///< [m] vessel frame; outward
		double radius = 1.0;         ///< [m] the skin's curvature: the sharper, the hotter
		double maxTemp = 1800.0;     ///< [K] it burns through
		double skin = 7.5e3;         ///< [J/(m^2 K)] its heat capacity
		std::vector<std::string> on; ///< the parts it is on, lost as it burns through (gone with any of them)
		std::vector<std::string> behind; ///< parts and points that cover it
	};

	struct State {
		double temp = 0.0;           ///< [K] (0: not reckoned yet)
		bool burnt = false, lost = false, exposed = false, open = false; ///< lost: with a part it was on; open: by the module
	};

	struct Flow {
		double rho = 0.0, speed = 0.0, atmTemp = 0.0;
		Vector dir;                  ///< the way the vessel moves through the air (vessel frame)
	};

	/// The heat flux at a surface facing the flow with this cosine, of a 1 m sphere's stagnation point's
	double Share (double cosine, double radius);

	class Points {
	public:
		void Set (const std::vector<Point> &p);
		bool Empty () const { return pt.empty (); }
		size_t Count () const { return pt.size (); }
		const Point &At (size_t i) const { return pt[i]; }
		State &Now (size_t i) { return st[i]; }
		const State &Now (size_t i) const { return st[i]; }
		/// Heats and cools the points over dt [s]. lost: a part, by name, has broken off.
		/// The point that burns through in the step (the hottest for what it stands; -1: none), if burns
		int Step (double dt, const Flow &f, const std::function<bool (const std::string&)> &lost, bool burns);
		/// The hottest for what it stands: temperature / limit
		double Fraction () const;
		std::string Text () const;               ///< for a scenario
		void Read (const std::string &text);
	private:
		std::vector<Point> pt;
		std::vector<State> st;
		std::string saved;
	};
}

#endif // !__HEATPOINTS_H
