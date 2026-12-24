// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "PerfSensors.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <vector>
#ifndef _WIN32
#include <dirent.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

PerfSensors &PerfSensors::Get ()
{
	static PerfSensors s;
	return s;
}

PerfSensors::~PerfSensors ()
{
	quit = true;
	if (thread.joinable ()) thread.join ();
}

std::string PerfSensors::Others ()
{
	std::lock_guard<std::mutex> lock (mtx);
	return others;
}

#ifdef _WIN32

PerfSensors::PerfSensors () { for (auto &x : v) x = NONE; }
void PerfSensors::Loop () {}
void PerfSensors::Quick () {}
void PerfSensors::Slow () {}
void PerfSensors::ScanOthers () {}

#else

namespace {
	double Now ()
	{
		return std::chrono::duration<double> (std::chrono::steady_clock::now ().time_since_epoch ()).count ();
	}

	double ReadNum (const std::string &path)
	{
		double x = PerfSensors::NONE;
		if (FILE *f = fopen (path.c_str (), "r")) {
			if (fscanf (f, "%lf", &x) != 1) x = PerfSensors::NONE;
			fclose (f);
		}
		return x;
	}
	double Scaled (double x, double s) { return x > -1e29 ? x * s : x; }

	std::string ReadLine (const std::string &path)
	{
		char s[256] = {};
		if (FILE *f = fopen (path.c_str (), "r")) {
			if (!fgets (s, sizeof (s), f)) s[0] = 0;
			fclose (f);
		}
		s[strcspn (s, "\n")] = 0;
		return s;
	}

	// a program's use of the GPU, over its open device files (DRM's fdinfo)
	struct GpuUse { double vram = 0.0, gtt = 0.0, evicted = 0.0, busy = 0.0; bool any = false; }; // [MB], [s]
	GpuUse ReadGpuUse (const std::string &pid, std::set<long> &seen)
	{
		GpuUse u;
		const std::string base = "/proc/" + pid;
		DIR *d = opendir ((base + "/fd").c_str ());
		if (!d) return u; // (another user's)
		while (dirent *e = readdir (d)) {
			char to[64];
			ssize_t n = readlink ((base + "/fd/" + e->d_name).c_str (), to, sizeof (to) - 1);
			if (n < 9 || strncmp (to, "/dev/dri/", 9)) continue;
			FILE *f = fopen ((base + "/fdinfo/" + e->d_name).c_str (), "r");
			if (!f) continue;
			GpuUse a;
			long client = -1;
			char line[160];
			while (fgets (line, sizeof (line), f)) {
				double x;
				if (!strncmp (line, "drm-client-id:", 14)) client = atol (line + 14);
				else if (sscanf (line, "drm-memory-vram: %lf KiB", &x) == 1) a.vram = x / 1024.0;
				else if (sscanf (line, "drm-memory-gtt: %lf KiB", &x) == 1) a.gtt = x / 1024.0;
				else if (sscanf (line, "amd-evicted-vram: %lf KiB", &x) == 1) a.evicted = x / 1024.0;
				else if (sscanf (line, "drm-engine-gfx: %lf ns", &x) == 1 || sscanf (line, "drm-engine-compute: %lf ns", &x) == 1) a.busy += x * 1e-9;
			}
			fclose (f);
			if (client < 0 || !seen.insert (client).second) continue; // (the same one open twice)
			u.vram += a.vram, u.gtt += a.gtt, u.evicted += a.evicted, u.busy += a.busy, u.any = true;
		}
		closedir (d);
		return u;
	}
}

PerfSensors::PerfSensors ()
{
	for (auto &x : v) x = NONE;
	// the first card with an amdgpu hwmon; the processor's temperature
	for (int c = 0; c < 8 && dev.empty (); c++)
		for (int h = 0; h < 16; h++) {
			std::string d = "/sys/class/drm/card" + std::to_string (c) + "/device", m = d + "/hwmon/hwmon" + std::to_string (h);
			if (ReadLine (m + "/name") != "amdgpu") continue;
			dev = d + "/", hwmon = m + "/";
			break;
		}
	for (int h = 0; h < 16; h++) {
		std::string m = "/sys/class/hwmon/hwmon" + std::to_string (h), n = ReadLine (m + "/name");
		if (n == "k10temp" || n == "coretemp") { cpuTemp = m + "/temp1_input"; break; }
	}
	thread = std::thread ([this] { Loop (); });
}

void PerfSensors::Quick ()
{
	if (!dev.empty ()) {
		v[SCLK] = Scaled (ReadNum (hwmon + "freq1_input"), 1e-6);
		v[MCLK] = Scaled (ReadNum (hwmon + "freq2_input"), 1e-6);
		double w = ReadNum (hwmon + "power1_average");
		v[WATTS] = Scaled (w > -1e29 ? w : ReadNum (hwmon + "power1_input"), 1e-6);
		v[TJ] = Scaled (ReadNum (hwmon + "temp2_input"), 1e-3); // (junction)
		v[BUSY] = ReadNum (dev + "gpu_busy_percent");
	}
	if (FILE *f = fopen ("/proc/self/statm", "r")) {
		static const double page = (double)sysconf (_SC_PAGESIZE) / (1 << 20);
		unsigned long long size, rss;
		if (fscanf (f, "%llu %llu", &size, &rss) == 2) v[RSS] = rss * page;
		fclose (f);
	}
}

void PerfSensors::Slow () // (about once a second)
{
	if (!dev.empty ()) {
		v[VRAM_ALL] = Scaled (ReadNum (dev + "mem_info_vram_used"), 1.0 / (1 << 20));
		v[VRAM_TOTAL] = Scaled (ReadNum (dev + "mem_info_vram_total"), 1.0 / (1 << 20));
		// gpu_metrics 1.3 (struct gpu_metrics_v1_3): the ASIC-independent throttle reasons
		if (FILE *f = fopen ((dev + "gpu_metrics").c_str (), "rb")) {
			uint8_t b[256];
			size_t n = fread (b, 1, sizeof (b), f);
			fclose (f);
			uint64_t t = 0;
			if (n >= 120 && b[2] == 1 && b[3] == 3) {
				memcpy (&t, b + 112, 8);
				v[THROTTLE] = (double)t;
			}
		}
	}
	static double lastT = 0.0, lastGpu = 0.0, lastCpu = 0.0, lastAll = 0.0;
	double t = Now (), dt = t - lastT;
	std::set<long> seen;
	GpuUse u = ReadGpuUse ("self", seen);
	if (u.any) {
		v[VRAM_OURS] = u.vram, v[GTT_OURS] = u.gtt, v[EVICTED] = u.evicted;
		if (lastT > 0.0 && dt > 0.0) v[GPU_OURS] = 100.0 * std::max (0.0, u.busy - lastGpu) / dt;
	}
	rusage ru;
	double cpu = 0.0, all = 0.0;
	if (!getrusage (RUSAGE_SELF, &ru)) {
		cpu = ru.ru_utime.tv_sec + ru.ru_stime.tv_sec + 1e-6 * (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec);
		v[MAJFLT] = (double)ru.ru_majflt;
	}
	if (FILE *f = fopen ("/proc/stat", "r")) {
		double x[8] = {};
		if (fscanf (f, "cpu %lf %lf %lf %lf %lf %lf %lf %lf", x, x + 1, x + 2, x + 3, x + 4, x + 5, x + 6, x + 7) == 8)
			all = (x[0] + x[1] + x[2] + x[5] + x[6] + x[7]) / (double)sysconf (_SC_CLK_TCK);
		fclose (f);
	}
	if (lastT > 0.0 && dt > 0.0) v[CPU_OURS] = (cpu - lastCpu) / dt, v[CPU_ALL] = (all - lastAll) / dt;
	lastT = t, lastGpu = u.busy, lastCpu = cpu, lastAll = all;
	double mhz = NONE;
	for (unsigned c = 0; c < std::thread::hardware_concurrency (); c++)
		mhz = std::max (mhz, Scaled (ReadNum ("/sys/devices/system/cpu/cpu" + std::to_string (c) + "/cpufreq/scaling_cur_freq"), 1e-3));
	v[CPU_MHZ] = mhz;
	if (!cpuTemp.empty ()) v[CPU_TEMP] = Scaled (ReadNum (cpuTemp), 1e-3);
	auto field = [](const char *file, const char *name) { // [MB]
		double x = NONE;
		if (FILE *f = fopen (file, "r")) {
			char line[128];
			const size_t n = strlen (name);
			while (fgets (line, sizeof (line), f)) if (!strncmp (line, name, n)) { x = atof (line + n) / 1024.0; break; }
			fclose (f);
		}
		return x;
	};
	v[MEM_AVAIL] = field ("/proc/meminfo", "MemAvailable:");
	v[SWAPPED] = field ("/proc/self/status", "VmSwap:");
	struct stat st;
	if (!stat ("Orbiter.log", &st)) v[LOGKB] = st.st_size / 1024.0;
}

void PerfSensors::ScanOthers ()
{
	static std::map<std::string, std::pair<double, double>> last; // pid: when, its GPU time [s]
	std::map<std::string, std::pair<double, double>> now;
	struct Prog { std::string name, pid; double mb, busy; };
	std::vector<Prog> list;
	std::set<long> seen;
	const std::string self = std::to_string (getpid ());
	DIR *d = opendir ("/proc");
	if (!d) return;
	while (dirent *e = readdir (d)) {
		if (e->d_name[0] < '1' || e->d_name[0] > '9' || self == e->d_name || quit) continue;
		const std::string pid = e->d_name;
		GpuUse u = ReadGpuUse (pid, seen);
		// (compute programs, ROCm: their memory is listed by the kernel's KFD)
		double kfd = 0.0;
		if (DIR *k = opendir (("/sys/class/kfd/kfd/proc/" + pid).c_str ())) {
			while (dirent *g = readdir (k))
				if (!strncmp (g->d_name, "vram_", 5)) kfd += std::max (0.0, ReadNum ("/sys/class/kfd/kfd/proc/" + pid + "/" + g->d_name)) / (1 << 20);
			closedir (k);
		}
		if (!u.any && !(kfd > 0.0)) continue;
		double t = Now (), share = 0.0;
		auto it = last.find (pid);
		if (it != last.end () && t > it->second.first) share = 100.0 * std::max (0.0, u.busy - it->second.second) / (t - it->second.first);
		now[pid] = { t, u.busy };
		if (std::max (u.vram, kfd) >= 50.0 || share >= 1.0) list.push_back ({ ReadLine ("/proc/" + pid + "/comm") + (kfd > 0.0 ? "(compute)" : ""), pid, std::max (u.vram, kfd), share });
	}
	closedir (d);
	last.swap (now);
	std::sort (list.begin (), list.end (), [](const Prog &a, const Prog &b) { return a.mb > b.mb; });
	std::string s;
	for (size_t i = 0; i < list.size () && i < 8; i++) {
		char b[160];
		snprintf (b, sizeof (b), "%s%s %s %.0fMB %.0f%%", i ? "; " : "", list[i].name.c_str (), list[i].pid.c_str (), list[i].mb, list[i].busy);
		s += b;
	}
	std::lock_guard<std::mutex> lock (mtx);
	others = s;
}

void PerfSensors::Loop ()
{
	double tQuick = -1e9, tSlow = -1e9, tOthers = -1e9;
	while (!quit) {
		double t = Now ();
		if (t - tQuick >= 1e-3 * period - 0.005) tQuick = t, Quick ();
		if (t - tSlow >= 1.0) tSlow = t, Slow ();
		if (t - tOthers >= 30.0 || (askOthers && t - tOthers >= 2.0)) tOthers = t, askOthers = false, ScanOthers ();
		std::this_thread::sleep_for (std::chrono::milliseconds (std::min (100, (int)period)));
	}
}

#endif
