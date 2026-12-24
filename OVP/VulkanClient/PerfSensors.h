// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// What the machine does while the game runs, for the performance logs:
// the GPU's clocks, power, temperatures and throttling, video memory (ours,
// and the whole card's: other programs use it too), our memory and faults,
// the processor's load. Read on a thread of its own (Linux: /proc, amdgpu's
// files; elsewhere nothing is read).
// =======================================================================

#ifndef __PERFSENSORS_H
#define __PERFSENSORS_H

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

class PerfSensors {
public:
	enum Value {
		SCLK, MCLK,          // GPU and memory clock [MHz]
		WATTS, TJ,           // GPU power [W], junction temperature [C]
		BUSY,                // GPU busy, all programs [%]
		THROTTLE,            // the driver's throttle reasons (gpu_metrics: a bit mask as a number)
		VRAM_ALL, VRAM_TOTAL,// video memory in use by all programs, the card's [MB]
		VRAM_OURS, EVICTED,  // ours resident in video memory; ours moved out of it to system memory [MB]
		GTT_OURS,            // our GPU memory in system memory [MB]
		GPU_OURS,            // our share of the GPU's time [%]
		RSS, SWAPPED,        // our resident memory, ours swapped out [MB]
		MAJFLT,              // our major page faults since the start (memory read back from the disk)
		CPU_OURS, CPU_ALL,   // cores' worth of processor time: ours, all programs'
		CPU_MHZ, CPU_TEMP,   // the fastest core's clock [MHz], the processor's temperature [C]
		MEM_AVAIL,           // system memory available [MB]
		LOGKB,               // Orbiter.log's size [KB]
		NVALUE
	};
	static constexpr double NONE = -1e30; // (not read)

	static PerfSensors &Get ();
	double Read (Value i) const { return v[i].load (std::memory_order_relaxed); }
	bool HasGpu () const { return !dev.empty (); }
	/// How often the quick values are read [ms] (the shortest asked for)
	void Period (int ms) { if (ms < period) period = ms; }
	/// The other programs with 50 MB or more of video memory, or using the GPU:
	/// "name pid MB busy%", the largest first (looked up every 30 s, and on request)
	std::string Others ();
	void AskOthers () { askOthers = true; }

private:
	PerfSensors ();
	~PerfSensors ();
	void Loop ();
	void Quick ();
	void Slow ();
	void ScanOthers ();
	std::atomic<double> v[NVALUE];
	std::atomic<bool> quit{ false }, askOthers{ true };
	std::atomic<int> period{ 1000 };
	std::string dev, hwmon, cpuTemp; // directories and files
	std::mutex mtx;
	std::string others;
	std::thread thread;
};

#endif // !__PERFSENSORS_H
