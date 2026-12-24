// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Performance log, always on: a line every few seconds (PerfLog/perf_*.log
// beside Orbiter.log, one file per session, the last ones kept) with the
// frame times, where they went on the CPU and the GPU, the machine's state
// and the counts of all that can grow. When the frame time stays well above
// what the same kind of view took earlier in the session, the last few
// hundred frames are written out in detail (perf_*_slowN.txt).
// Read with Utils/PerfLog/perflog.py. ORBITER_VK_PERFLOG=0 turns it off,
// ORBITER_VK_PERFLOG_S=<s> sets the interval.
// =======================================================================

#ifndef __PERFLOG_H
#define __PERFLOG_H

#include "VkContext.h"
#include <future>
#include <map>
#include <string>
#include <utility>
#include <vector>

class PerfLog {
public:
	using Named = std::vector<std::pair<const char*, double>>; // (names: string literals)
	struct Frame {
		double simt, wall;               // [s], [ms] since the last frame
		double render;                   // [ms] the client's part (clbkRenderScene to clbkDisplayFrame)
		double fence, acquire, present;  // [ms] the CPU waiting: for the GPU's frames, the swapchain's image, the present call
		double pace;                     // [ms] between the ends of the GPU's last two frames
		bool running;
		const Named *gpu, *cpu;          // [ms] per pass (a frame or two behind), per section
		const vkc::FrameStats *stats;
	};
	/// What kind of view the frame is of: frame times are compared within one
	struct View {
		uint64_t key = 0;
		std::string text;                // (asked for once a line)
	};
	/// The log of a session (null: switched off, or no file could be made)
	static PerfLog *Open (bool offscreen, const std::string &header);
	~PerfLog ();

	/// a frame was displayed
	void Add (const Frame &f, uint64_t viewKey);
	/// a line is due: Write
	bool Due () const { return due; }
	/// the interval's line; levels: counts as they are now
	void Write (const View &view, double warp, const Named &levels, uint64_t vram, uint64_t budget);

private:
	PerfLog () = default;
	struct Mark { const char *name; float ms; };
	static constexpr size_t MARKS = 160, RING = 400;
	struct Rec {
		double simt;
		float wall, render, fence, acquire, present, pace, gpu;
		uint32_t blas, tilesNew, tilesFreed, bufNew, immediate;
		uint16_t nGpu, nCpu;
		Mark m[MARKS];                   // the GPU's, then the CPU's
	};
	struct Sum { const char *name; double sum; };
	static void AddTo (std::vector<Sum> &s, const Named &n);
	static std::string Top (std::vector<Sum> &s, double frames, size_t n);
	void WriteSlow (const std::string &why);

	std::string stem;                    // the session's file name without ".log"
	FILE *file = nullptr;
	double interval = 5.0;               // [s]
	bool due = false;
	double t0 = 0.0, tStart = 0.0;       // [s] steady clock: the session's start, the interval's
	// the interval
	std::vector<float> walls, work;
	std::vector<Sum> gpuSum, cpuSum;
	double gpuTotal = 0.0, cpuTotal = 0.0, fence = 0.0, acquire = 0.0, present = 0.0, render = 0.0;
	double simStart = 0.0, simEnd = 0.0;
	uint32_t paused = 0;
	vkc::FrameStats stats;               // (added up)
	Rec worst{};
	uint64_t key = 0;
	bool mixed = false;                  // more than one kind of view in it
	std::vector<Rec> ring;
	size_t ringPos = 0, ringCount = 0;
	// the session
	std::map<uint64_t, std::vector<float>> levels; // per view: the first intervals' median frame times [ms]
	int slowRun = 0, nSlow = 0;
	double slowLast = -1e9, slowLevel = 0.0;
	uint64_t slowKey = 0;
	double core0[32] = {};               // oapiGetCoreStats at the last line
	bool haveCore = false;
	double majflt0 = 0.0, logkb0 = 0.0;
	size_t bytes = 0;
	std::future<void> writer;            // (a detailed record being written)
};

#endif // !__PERFLOG_H
