// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Where the core's frame time goes, for the graphics client's performance
// log (oapiGetCoreStats): wall time per part, added up since the start
// =======================================================================

#ifndef __CORESTATS_H
#define __CORESTATS_H

#include <chrono>

namespace corestats {

	enum Part { PRE, CELESTIALS, VESSELS, DEBRIS, CONTACTS, FINALISE, RECORD, POST, PREDICT, PANELS, SOUND,
		GROUND, WATER, // (within vessels, debris and contacts: the ground's contacts looked for and solved, the water's forces)
		NPART };
	inline const char *const NAME[NPART] = { "pre-step", "planets", "vessels", "debris", "contacts", "finalise", "replay record", "post-step", "predictor", "panels", "sound", "ground contacts", "water" };
	inline double total[NPART] = {}; // [ms] (main thread)

	/// how often, added up since the start: ground contact points solved, water sub-steps (they grow with the step's length)
	enum Count { GROUND_POINTS, WATER_STEPS, NCOUNT };
	inline const char *const COUNTNAME[NCOUNT] = { "+groundpoints", "+watersteps" };
	inline double count[NCOUNT] = {};

	/// adds the time since it was made, or since the last part ended, to a part
	class Clock {
	public:
		void End (Part p)
		{
			auto t = std::chrono::steady_clock::now ();
			total[p] += std::chrono::duration<double, std::milli> (t - t0).count ();
			t0 = t;
		}
		void Skip () { t0 = std::chrono::steady_clock::now (); }
	private:
		std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now ();
	};
}

#endif // !__CORESTATS_H
