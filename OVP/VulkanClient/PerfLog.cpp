// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "PerfLog.h"
#include "PerfSensors.h"
#include "OrbiterAPI.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>

namespace {
	constexpr const char *DIR = "PerfLog";
	constexpr size_t KEEP = 20, KEEP_OFFSCREEN = 10; // sessions
	constexpr size_t MAX_BYTES = 8 << 20;            // a session's log
	constexpr int MAX_SLOW = 8;                      // detailed records per session
	constexpr double SLOW_RATIO = 1.5;               // ... when an interval's median is this many times the view's level
	constexpr double SLOW_ALWAYS = 33.0;             // [ms] ... or this long whatever the view took before
	constexpr double SLOW_LEAST = 9.0;               // [ms] (shorter frames are not worth one)
	constexpr double SLOW_PAUSE = 60.0;              // [s] between two records

	double Now ()
	{
		return std::chrono::duration<double> (std::chrono::steady_clock::now ().time_since_epoch ()).count ();
	}

	void Put (std::string &s, const char *fmt, ...)
	{
		char b[512];
		va_list ap;
		va_start (ap, fmt);
		vsnprintf (b, sizeof (b), fmt, ap);
		va_end (ap);
		s += b;
	}

	float Pick (std::vector<float> &v, double share) // (the vector is reordered)
	{
		if (v.empty ()) return 0.0f;
		size_t i = std::min (v.size () - 1, (size_t)(share * v.size ()));
		std::nth_element (v.begin (), v.begin () + i, v.end ());
		return v[i];
	}

	// the oldest sessions beyond keep deleted (names sort by time)
	void Rotate (const std::string &prefix, size_t keep)
	{
		std::error_code ec;
		std::vector<std::string> logs, all;
		for (auto &e : std::filesystem::directory_iterator (DIR, ec)) {
			std::string n = e.path ().filename ().string ();
			if (n.compare (0, prefix.size (), prefix)) continue;
			all.push_back (n);
			if (n.size () > 4 && !n.compare (n.size () - 4, 4, ".log")) logs.push_back (n.substr (0, n.size () - 4));
		}
		std::sort (logs.begin (), logs.end ());
		for (size_t i = 0; i + keep < logs.size (); i++)
			for (const std::string &n : all)
				if (!n.compare (0, logs[i].size (), logs[i])) std::filesystem::remove (std::string (DIR) + "/" + n, ec);
	}
}

PerfLog *PerfLog::Open (bool offscreen, const std::string &header)
{
	const char *e = getenv ("ORBITER_VK_PERFLOG");
	if (e && *e == '0') return nullptr;
	std::error_code ec;
	std::filesystem::create_directories (DIR, ec);
	const std::string prefix = offscreen ? "test_" : "perf_"; // (offscreen runs are tests: they don't push out sessions played)
	Rotate (prefix, (offscreen ? KEEP_OFFSCREEN : KEEP) - 1);
	std::unique_ptr<PerfLog> p (new PerfLog);
	time_t t = time (nullptr);
	char when[32];
	strftime (when, sizeof (when), "%Y%m%d-%H%M%S", localtime (&t));
	p->stem = std::string (DIR) + "/" + prefix + when;
	p->file = fopen ((p->stem + ".log").c_str (), "w");
	if (!p->file) return nullptr;
	if (const char *s = getenv ("ORBITER_VK_PERFLOG_S")) p->interval = std::max (0.5, atof (s));
	fprintf (p->file, "# orbiter-perflog 1 %s %s\n", when, header.c_str ());
	fflush (p->file);
	p->ring.resize (RING);
	p->walls.reserve (4096), p->work.reserve (4096);
	p->t0 = p->tStart = Now ();
	PerfSensors::Get ();
	return p.release ();
}

PerfLog::~PerfLog ()
{
	if (writer.valid ()) writer.wait ();
	if (file) fclose (file);
}

void PerfLog::AddTo (std::vector<Sum> &s, const Named &n)
{
	// (the marks come in the same order each frame: the next one is the first guess)
	size_t g = 0;
	for (const auto &m : n) {
		if (g >= s.size () || s[g].name != m.first) {
			g = 0;
			while (g < s.size () && s[g].name != m.first && strcmp (s[g].name, m.first)) g++;
			if (g == s.size ()) s.push_back ({ m.first, 0.0 });
		}
		s[g++].sum += m.second;
	}
}

std::string PerfLog::Top (std::vector<Sum> &s, double frames, size_t n)
{
	std::sort (s.begin (), s.end (), [](const Sum &a, const Sum &b) { return a.sum > b.sum; });
	std::string t;
	for (size_t i = 0; i < s.size () && i < n && s[i].sum / frames >= 0.02; i++) Put (t, "%s%s:%.2f", i ? "," : "", s[i].name, s[i].sum / frames);
	return t;
}

void PerfLog::Add (const Frame &f, uint64_t viewKey)
{
	Rec &r = ring[ringPos];
	ringPos = (ringPos + 1) % RING, ringCount = std::min (RING, ringCount + 1);
	r.simt = f.simt;
	r.wall = (float)f.wall, r.render = (float)f.render, r.fence = (float)f.fence, r.acquire = (float)f.acquire, r.present = (float)f.present, r.pace = (float)f.pace;
	r.blas = f.stats->blas, r.tilesNew = f.stats->tilesNew, r.tilesFreed = f.stats->tilesFreed, r.bufNew = f.stats->bufNew, r.immediate = f.stats->immediate;
	if (walls.empty ()) tStart = Now () - 1e-3 * f.wall;
	double g = 0.0, c = 0.0;
	size_t k = 0;
	for (const auto &m : *f.gpu) { g += m.second; if (k < MARKS) r.m[k++] = { m.first, (float)m.second }; }
	r.nGpu = (uint16_t)k;
	// ("prep terrain" etc.: parts of "prepare", not added again)
	for (const auto &m : *f.cpu) { if (strncmp (m.first, "prep ", 5)) c += m.second; if (k < MARKS) r.m[k++] = { m.first, (float)m.second }; }
	r.nCpu = (uint16_t)(k - r.nGpu);
	r.gpu = (float)g;

	if (walls.empty ()) key = viewKey, mixed = false, simStart = f.simt;
	else if (viewKey != key) mixed = true, key = viewKey;
	simEnd = f.simt;
	if (!f.running) paused++;
	walls.push_back (r.wall);
	work.push_back ((float)std::max (g, c)); // (what the frame needed, without the display's wait)
	if (r.wall >= worst.wall) worst = r;
	AddTo (gpuSum, *f.gpu), AddTo (cpuSum, *f.cpu);
	gpuTotal += g, cpuTotal += c, fence += f.fence, acquire += f.acquire, present += f.present, render += f.render;
	const vkc::FrameStats &s = *f.stats;
	stats.idleWaits += s.idleWaits, stats.idleMs += s.idleMs, stats.immediate += s.immediate;
	stats.bufNew += s.bufNew, stats.bufFree += s.bufFree, stats.imgNew += s.imgNew, stats.memNew += s.memNew, stats.memFree += s.memFree;
	stats.deferred += s.deferred, stats.texUploads += s.texUploads, stats.blas += s.blas, stats.blasTris += s.blasTris;
	stats.wallBuilds += s.wallBuilds, stats.wallMs += s.wallMs;
	stats.tilesNew += s.tilesNew, stats.tilesFreed += s.tilesFreed, stats.meshApplied += s.meshApplied;
	stats.tilesDrawn = s.tilesDrawn, stats.tileMeshes = s.tileMeshes, stats.tileBytes = s.tileBytes, stats.meshPending = s.meshPending, stats.tileDraws = s.tileDraws;
	due = Now () - tStart >= interval;
}

void PerfLog::Write (const View &view, double warp, const Named &lv, uint64_t vram, uint64_t budget)
{
	const double t = Now (), n = (double)std::max<size_t> (1, walls.size ());
	double sum = 0.0;
	for (float w : walls) sum += w;
	const double med = Pick (walls, 0.5), p99 = Pick (walls, 0.99), medWork = Pick (work, 0.5);
	const double cpu = cpuTotal / n, gpu = gpuTotal / n, wall = sum / n;
	std::string s;
	Put (s, "t=%.1f sim=%.1f warp=%g fps=%.1f ms=%.2f med=%.2f p99=%.2f max=%.1f gpu=%.2f cpu=%.2f", t - t0, simEnd, warp, 1e3 / std::max (wall, 1e-3), wall, med, p99, worst.wall, gpu, cpu);
	Put (s, " fence=%.2f acquire=%.2f present=%.2f", fence / n, acquire / n, present / n);
	// what holds the frames up: the display (waiting for its images or at the
	// present call, with work left over), the GPU, the CPU, or neither (time
	// in none of the sections: the process not running)
	const double shown = (acquire + present) / n;
	const char *bound = shown > 0.1 * wall && gpu < 0.9 * wall ? "display" : fence / n > 0.05 * wall || gpu > 0.9 * wall ? "gpu" : cpu > 0.8 * wall ? "cpu" : "none";
	Put (s, " bound=%s%s view=[%s]%s", bound, paused ? " paused" : "", view.text.c_str (), mixed ? " mixed" : "");

	// the core's parts since the last line
	const char *name[32];
	double val[32];
	const int nc = oapiGetCoreStats (name, val, 32);
	Put (s, " | core");
	for (int i = 0; i < nc; i++) {
		if (name[i][0] == '#') { if (val[i] != 0.0) Put (s, " %s=%g", name[i] + 1, val[i]); }
		else if (name[i][0] == '+') { if (haveCore && val[i] > core0[i]) Put (s, " %s=%.1f", name[i] + 1, (val[i] - core0[i]) / n); } // (per frame)
		else if (haveCore && (val[i] - core0[i]) / n >= 0.005) Put (s, " %s:%.2f", name[i], (val[i] - core0[i]) / n);
		core0[i] = val[i];
	}
	haveCore = true;
	s += " | gpu " + Top (gpuSum, n, 10);
	s += " | cpu " + Top (cpuSum, n, 10);
	// the longest frame, with its own longest parts
	{
		std::vector<Sum> g, c;
		for (int i = 0; i < worst.nGpu + worst.nCpu; i++) (i < worst.nGpu ? g : c).push_back ({ worst.m[i].name, worst.m[i].ms });
		Put (s, " | worst at=%.2f gpu=%.1f wait=%.1f ", worst.simt, worst.gpu, worst.fence + worst.acquire + worst.present);
		s += Top (c, 1.0, 4) + " / " + Top (g, 1.0, 3);
	}

	// the machine
	PerfSensors &hw = PerfSensors::Get ();
	auto sens = [&](const char *nm, PerfSensors::Value i, const char *fmt) {
		double x = hw.Read (i);
		if (x > -1e29) Put (s, " %s=", nm), Put (s, fmt, x);
	};
	s += " | hw";
	sens ("sclk", hw.SCLK, "%.0f"), sens ("mclk", hw.MCLK, "%.0f"), sens ("watts", hw.WATTS, "%.0f"), sens ("tj", hw.TJ, "%.0f"), sens ("busy", hw.BUSY, "%.0f"), sens ("ours", hw.GPU_OURS, "%.0f");
	if (hw.Read (hw.THROTTLE) > 0) Put (s, " throttle=%llx", (unsigned long long)hw.Read (hw.THROTTLE));
	sens ("cpumhz", hw.CPU_MHZ, "%.0f"), sens ("cputemp", hw.CPU_TEMP, "%.0f"), sens ("cores", hw.CPU_OURS, "%.1f"), sens ("coresall", hw.CPU_ALL, "%.1f");
	Put (s, " | mem vram=%llu budget=%llu", (unsigned long long)(vram >> 20), (unsigned long long)(budget >> 20));
	sens ("resident", hw.VRAM_OURS, "%.0f"), sens ("evicted", hw.EVICTED, "%.0f"), sens ("gtt", hw.GTT_OURS, "%.0f");
	sens ("card", hw.VRAM_ALL, "%.0f"), sens ("of", hw.VRAM_TOTAL, "%.0f"), sens ("rss", hw.RSS, "%.0f"), sens ("swapped", hw.SWAPPED, "%.0f"), sens ("free", hw.MEM_AVAIL, "%.0f");
	const double mf = hw.Read (hw.MAJFLT), kb = hw.Read (hw.LOGKB);
	if (mf > -1e29) { if (mf > majflt0) Put (s, " diskfaults=%.0f", mf - majflt0); majflt0 = mf; }
	if (kb > -1e29) { if (kb > logkb0 && logkb0 > 0.0) Put (s, " logkb=%.1f", kb - logkb0); logkb0 = kb; }
	{
		std::string o = hw.Others ();
		if (!o.empty ()) s += " others=[" + o + "]";
	}

	// what can grow: made and freed in the interval, then as it is now
	s += " | n";
	auto cnt = [&](const char *nm, uint64_t x) { if (x) Put (s, " %s=%llu", nm, (unsigned long long)x); };
	cnt ("idle", stats.idleWaits);
	if (stats.idleMs > 0.0) Put (s, " idlems=%.1f", stats.idleMs);
	if (stats.wallBuilds) Put (s, " walls=%u wallms=%.0f", stats.wallBuilds, stats.wallMs);
	cnt ("imm", stats.immediate), cnt ("bufnew", stats.bufNew), cnt ("buffree", stats.bufFree), cnt ("imgnew", stats.imgNew), cnt ("memnew", stats.memNew), cnt ("memfree", stats.memFree);
	cnt ("deferred", stats.deferred), cnt ("tex", stats.texUploads), cnt ("blas", stats.blas), cnt ("blastri", stats.blasTris), cnt ("tnew", stats.tilesNew), cnt ("tfreed", stats.tilesFreed), cnt ("mapplied", stats.meshApplied);
	s += " | now";
	cnt ("tdrawn", stats.tilesDrawn), cnt ("tmeshes", stats.tileMeshes), cnt ("tmb", stats.tileBytes >> 20), cnt ("mpending", stats.meshPending), cnt ("tdraws", stats.tileDraws);
	for (const auto &l : lv) if (l.second != 0.0) Put (s, " %s=%g", l.first, l.second);
	s += '\n';

	// slow: well above the level this kind of view had (the median of its
	// first lines), for two lines on end
	std::string why;
	const double nWork = medWork;
	if (!mixed && !paused && walls.size () >= 5) {
		std::vector<float> &l = levels[key];
		double level = 0.0;
		if (l.size () >= 2) { std::vector<float> c (l); level = Pick (c, 0.5); }
		const bool slow = med > SLOW_LEAST && ((level > 0.0 && med > SLOW_RATIO * level) || med > SLOW_ALWAYS);
		if (!slow && l.size () < 6) l.push_back ((float)med);
		slowRun = slow ? slowRun + 1 : 0;
		if (slowRun >= 2 && nSlow < MAX_SLOW && t - slowLast > SLOW_PAUSE && (key != slowKey || med > 1.3 * slowLevel || t - slowLast > 10 * SLOW_PAUSE)) {
			Put (why, "median frame %.1f ms (work %.1f), this view's level %.1f ms", med, nWork, level);
			slowLast = t, slowKey = key, slowLevel = med, nSlow++;
			hw.AskOthers ();
		}
	}
	if (bytes < MAX_BYTES) {
		fwrite (s.data (), 1, s.size (), file);
		if (!why.empty ()) fprintf (file, "# slow%d: %s\n", nSlow, why.c_str ());
		bytes += s.size ();
		if (bytes >= MAX_BYTES) fprintf (file, "# full\n");
		fflush (file);
	}
	if (!why.empty ()) WriteSlow (why + "\n# " + s);

	walls.clear (), work.clear (), gpuSum.clear (), cpuSum.clear ();
	gpuTotal = cpuTotal = fence = acquire = present = render = 0.0;
	paused = 0, stats = vkc::FrameStats (), worst.wall = 0.0f, mixed = false;
	due = false;
}

void PerfLog::WriteSlow (const std::string &why)
{
	// (some hundred frames of text: written on a thread)
	if (writer.valid ()) writer.wait ();
	auto recs = std::make_shared<std::vector<Rec>> ();
	recs->reserve (ringCount);
	for (size_t i = 0; i < ringCount; i++) recs->push_back (ring[(ringPos + RING - ringCount + i) % RING]);
	const std::string path = stem + "_slow" + std::to_string (nSlow) + ".txt";
	writer = std::async (std::launch::async, [recs, path, why] {
		FILE *f = fopen (path.c_str (), "w");
		if (!f) return;
		fprintf (f, "# %s# per frame: sim time, frame [ms], then gpu passes (a frame or two behind) and cpu sections [ms]\n", why.c_str ());
		for (const Rec &r : *recs) {
			fprintf (f, "%.4f %.2f gpu=%.2f pace=%.2f render=%.2f fence=%.2f acquire=%.2f present=%.2f blas=%u tnew=%u tfreed=%u bufnew=%u imm=%u @gpu", r.simt, r.wall, r.gpu, r.pace, r.render, r.fence, r.acquire, r.present, r.blas, r.tilesNew, r.tilesFreed, r.bufNew, r.immediate);
			for (int i = 0; i < r.nGpu + r.nCpu; i++) {
				if (i == r.nGpu) fputs (" @cpu", f);
				if (r.m[i].ms >= 0.005f) fprintf (f, " %s=%.2f", r.m[i].name, r.m[i].ms);
			}
			fputc ('\n', f);
		}
		fclose (f);
	});
}
