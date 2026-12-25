// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Where the core's frame time goes, for the graphics client's performance
// log (oapiGetCoreStats): wall time per part, added up since the start
// =======================================================================

#ifndef __CORESTATS_H
#define __CORESTATS_H

#include <chrono>
#include <cstdlib>
#ifdef __linux__
#include <time.h>
#endif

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

	/// ORBITER_CPU_CLOCK=1: the times here and the graphics client's CPU sections are the calling
	/// thread's own CPU time, not the clock's: comparable while other programs take the cores
	/// (waits don't count; the caches and the clock rate are still shared)
	inline bool CpuTime ()
	{
		static const bool on = [] { const char *e = getenv ("ORBITER_CPU_CLOCK"); return e && *e == '1'; } ();
		return on;
	}
	inline double NowMs ()
	{
#ifdef __linux__
		if (CpuTime ()) {
			timespec t;
			clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
			return t.tv_sec * 1e3 + t.tv_nsec * 1e-6;
		}
#endif
		return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now ().time_since_epoch ()).count ();
	}

	/// adds the time since it was made, or since the last part ended, to a part
	class Clock {
	public:
		void End (Part p)
		{
			double t = NowMs ();
			total[p] += t - t0;
			t0 = t;
		}
		void Skip () { t0 = NowMs (); }
	private:
		double t0 = NowMs ();
	};
}

#endif // !__CORESTATS_H
