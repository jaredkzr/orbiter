// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "Parallel.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace {
	class Pool {
	public:
		explicit Pool (unsigned n) { for (unsigned i = 1; i < n; i++) threads.emplace_back ([this] { Run (); }); }
		~Pool ()
		{
			{ std::lock_guard<std::mutex> lk (m); stop = true; }
			cv.notify_all ();
			for (auto &t : threads) t.join ();
		}
		void For (size_t n_, size_t grain_, const std::function<void (size_t, size_t)> &fn_)
		{
			{
				std::lock_guard<std::mutex> lk (m);
				fn = &fn_, n = n_, grain = grain_, next = 0;
				job++;
			}
			cv.notify_all ();
			Work (fn_, n_, grain_);
			// (those that took it up done; one waking later finds none)
			std::unique_lock<std::mutex> lk (m);
			fn = nullptr;
			done.wait (lk, [this] { return !busy; });
		}
		std::mutex use; // (one loop at a time)
	private:
		void Work (const std::function<void (size_t, size_t)> &f, size_t cnt, size_t g)
		{
			for (size_t i; (i = next.fetch_add (g)) < cnt; ) f (i, std::min (cnt, i + g));
		}
		void Run ()
		{
			size_t seen = 0;
			std::unique_lock<std::mutex> lk (m);
			for (;;) {
				cv.wait (lk, [&] { return stop || job != seen; });
				if (stop) return;
				seen = job;
				if (!fn) continue;
				busy++;
				const auto *f = fn;
				const size_t cnt = n, g = grain;
				lk.unlock ();
				Work (*f, cnt, g);
				lk.lock ();
				if (!--busy) done.notify_all ();
			}
		}
		std::vector<std::thread> threads;
		std::mutex m;
		std::condition_variable cv, done;
		const std::function<void (size_t, size_t)> *fn = nullptr;
		size_t n = 0, grain = 1, job = 0;
		int busy = 0;
		std::atomic<size_t> next{ 0 };
		bool stop = false;
	};
}

static thread_local bool alone = false;
static thread_local Pool *team = nullptr;

parallel::Team::Team (unsigned n): before (team) { team = new Pool (n); }

parallel::Team::~Team () { delete team, team = (Pool*)before; }

void parallel::Alone () { alone = true; }

void parallel::For (size_t n, size_t grain, const std::function<void (size_t, size_t)> &fn)
{
	grain = std::max<size_t> (grain, 1);
	if (n > grain && team) { team->For (n, grain, fn); return; }
	if (n > grain && !alone) {
		static Pool pool (std::min (8u, std::max (2u, std::thread::hardware_concurrency () / 2)));
		std::unique_lock<std::mutex> one (pool.use, std::try_to_lock);
		if (one.owns_lock ()) { pool.For (n, grain, fn); return; }
	}
	if (n) fn (0, n);
}
